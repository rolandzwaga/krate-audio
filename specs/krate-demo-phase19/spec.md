# Feature Specification: Krate Demo Phase 19: Rollout to the Remaining Instruments

**Spec slug:** `krate-demo-phase19`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 19 (:1791-1819). Decisions log: Q11 (Profundum and Seraphis came first), Q14 (the
two effects are Phase 20), Q15 (a non-automatable writable parameter is set at once, never ramped), S1 (no AI inside), S4 (validation is
the only gate), R-OPT (:26-34, the Presentation API is an optional Windows build). Dependency Graph: Phase 19 needs 17 and 18.
**Plan sections read** (`specs/ai_vst_demo_production_system_plan.md`): §2 goal 13 (:46); addendum §12 (:1811-1826, clause :1823), §13 (:1828-1851), §14.2
(:1867-1877, scroll-to-element :1872), §14.6 (:1908-1921), §15 Phase E (:1975-1982), §16 (:1984-1999).
**Depends on:**
- Phase 17 (`specs/krate-demo-phase17/spec.md`, "P17"): the shared helper, the conformance probe, the lint and the implementer's guide.
- Phase 18 (`specs/krate-demo-phase18/spec.md`, "P18"): the onboarding pattern, `coveredElements`, the pattern of lane M18, the
  exceptions list.
- Through them: Phase 2 (contract 1.0), Phase 5 (demo host), Phase 6 (metadata), Phase 8 (pack), Phase 10 (engine), Phase 12
  (presentation actions), Phases 11 and 13 (the API on Profundum and Seraphis, "P11" and "P13").
- Phases 25, 22 and 23: planned, and built before this phase (FR-060).

**External tools:** the roadmap names none for this phase. No library is added.
**Status:** DRAFT. Specification only, no implementation. The open questions are decided (see "Clarifications"); the Vorago slice still
needs the user's explicit yes (FR-059). Krate Demo is a Windows application
(user ruling 2026-12-15).
**Date:** 2026-12-27. Verified against `feat/krate-demo` at `327992412`.

---

## Clarifications

### Session 2026-12-27

These are the main loop's recommended answers, taken under the user's blanket approval of 2026-12-25 ("assume I use all your recommended
answers"). They are **not** specific rulings of the user, and the user can overrule each one. The exception is Q3 (Vorago): the blanket
approval does not count there; the user confirmed it on 2026-12-27.

- Q1: Is this one phase or several? → A: one spec, built and closed in six slices (shared work, then Vorago, Gradus, Innexus, Membrum,
  Ruinae). Each slice can be closed alone. [FR-060, FR-061, SC-035]
- Q2: Where does Innexus get its sound from? → A: `startPreset` in the run configuration, a preset saved with a sample loaded. No
  absolute path of the user's machine is committed. [FR-037, FR-029, SC-029, SC-030, SC-035]
- Q3: May Vorago's ON build add the presentation interface to its frozen controller? → **User ruling of 2026-12-27:** A,
  yes ("Yes, special build only"), in the ON build only, which is never installed or published. `plugins/vorago/CLAUDE.md` ("Closed at 1.0.0") demands the user's own
  ruling. The user's explicit yes is a precondition that the main loop checks before the Vorago slice; the other four plugin slices do not
  depend on it; when the answer is no, Vorago stays on the lint baseline. [FR-002, FR-059, SC-002, SC-034]
- Q4: May Ruinae's page switches be tabs? → A: yes, with a clearer text of PD20: a hidden, non-automatable, unsaved switch that the
  processor does not use may be a tab, set without a host edit. This includes the modulation source dropdown, whose entries can be selected
  but not highlighted. [FR-014, FR-022, FR-052, SC-005, SC-006, SC-025]
- Q5: How are Membrum's 2,240 per-pad parameters carried? → A: parameter families. The sidecar describes each of the 70 pad parameters
  once, with the pads as instances; the catalog lists the family once with the default of each pad; generator and validator expand it.
  New optional members in the sidecar, snapshot and catalog, and new text in FORMAT.md. [FR-054, FR-055, SC-012, SC-032]
- Q6: How does a demonstration select another Membrum pad? → A: the sidecar may map a hidden, writable parameter when it says so
  explicitly. Selected Pad is changed with `set_parameter`, and UI Mode is set again where a control depends on it. The generator rule of
  Phase 6 FR-024 changes. [FR-056, FR-013, FR-044, SC-031, SC-032]
- Q7: May a demonstration set the hidden step parameters of Gradus and Ruinae? → C: yes, all step parameters of both, through the opt-in
  of Q6, carried as families as in Q5 so that the catalogs stay small. [FR-057, FR-044, SC-031, SC-032]
- Q8: May the validator know, after a preset is loaded, the values that decide which controls show? → B: the snapshot records, for each
  factory preset, the values of the parameters named in `shownWhile`, read from the running plugin when the metadata is generated. The
  validator then knows the condition after an entry preset or `load_preset`, and the catalog tells the author. Snapshot and catalog gain
  an optional member. [FR-058, FR-029, SC-011, SC-033]

## Overview

Two of the nine Krate plugins can be demonstrated today: Profundum and Seraphis. This phase adds the other five instruments: **Vorago,
Gradus, Innexus, Membrum and Ruinae**. Each one gets the Presentation API through the shared helper, a metadata sidecar, an authoring
pack and one smoke demo file that runs to a valid recording on the real plugin.

Profundum and Seraphis have simple editors: every view exists from the moment the editor opens. The five new ones do not. Reading their
code gave six needs that the shared parts cannot serve yet:

| Need | Where | Answered by |
|---|---|---|
| A scroll container | Gradus's piano roll | DS5, section B |
| Views that VSTGUI destroys and builds again while the editor is open | Ruinae (10 switch containers), Membrum, Gradus | DS4, section B |
| Elements that show only while a parameter has a certain value | all but Vorago | DS3, section C |
| More than one browser or overlay in an editor | Ruinae, Membrum, Innexus | DS6, section B |
| Step markers, displays and buttons that the plugin feeds through output parameters | Gradus, Ruinae, Innexus | DS8, section D |
| A sound source: without one the plugin is silent | Innexus | DS9, section D, FR-037 |

Each is solved once, in a shared part, and never as a special case for one plugin.

**What exists afterwards**
1. The conformance probe is green in the tests of seven plugins, and the lint baseline holds only `disrumpo` and `iterum`.
2. `scroll_to` works on a product plugin.
3. Five sidecars, five committed snapshots, five example sets and five recorded smoke demos.
4. A list of exceptions: what each plugin needed, and which refinement or reason answers it.

## Scope and non-goals

**In scope:** the four components of roadmap :1799-1808 for the five instruments, and the refinements they need in the helper, the
probe, the sidecar and catalog, the validator and the demo host. That includes parameter families, the opt-in for hidden parameters and
the preset values of conditions (section H).

**The application contains no AI:** no model call, no speech service, no MCP server. Nothing here adds one.

**Not in this phase:**
- The effects Iterum and Disrumpo, an audio input source, the plugin kind in the metadata (instrument or effect), and panels that move
  over time as `expand` / `collapse` (Phase 20).
- An authoring trial with an LLM, a final MP4, voice files. The roadmap asks for "a valid recording" (:1813), not for a finished
  video. A pack is exported and checked, not tried.
- New demo formats (Phase 22), a new highlight look (Phase 23), MIDI controllers (Phase 25).
- Recording a plugin's MIDI output. The host records audio; Gradus is heard through its own audition voice.
- A change to a demo-file member or action. `demo-file.schema.json` stays as it is.
- Any new plugin parameter, state byte, preset, `editor.uidesc` change or `process()` change in any plugin.
- A Presentation API contract version other than 1.0. Two texts of the contract are made clearer (DS2, FR-052).
- Bugs of the published editors that this work finds. They are written down in `compliance.md`, and the user decides.

## Terms

- **ON, OFF:** a build with the CMake option `KRATE_PRESENTATION_API` on or off (`CMakeLists.txt:145`, default OFF). Published plugins
  are OFF. The **ON tree** is `build/krate-demo-probes`, with both install switches (`VSTWORK_COPY_TO_VST3_FOLDER`,
  `VSTWORK_INSTALL_PRESETS`) OFF. The **OFF tree** of the lanes is a tree of its own, also with both install switches OFF.
- **Helper, probe, guide:** `plugins/shared/src/presentation/helper/`, `tests/test_helpers/presentation_conformance_probe.h`,
  `specs/krate-demo/contracts/presentation-implementers-guide.md`.
- **Conditional element:** an element whose view shows only while a plugin parameter has one of certain values.
- **Start preset:** a preset file that the run configuration names and that is loaded before the first segment (FR-037).
- **Flush:** one `process()` call with zero samples and no audio buses while processing is stopped. The host does it today when values
  were set while stopped (`apps/krate-demo/host/src/process_loop.cpp:839-869`).
- **Rebuilt view:** a view inside a `UIViewSwitchContainer`. VSTGUI destroys it when the container switches and builds a new one later.
- **Smoke demo file:** the hand-written demonstration of one plugin that this phase records.
- **Phase base:** the last commit before the build stage of this phase.
- **<P>:** each of the five plugins in turn.

## Decisions of this spec

- **DS1. One spec, built in six slices.** Slice 0 is the shared work. Then one slice per plugin, in this order: Vorago (no new need; only with the user's yes, FR-059),
  Gradus (scroll, rebuilt views, output parameters), Innexus (conditional elements, overlay, sound source), Membrum (parameter mode
  switch, two browsers), Ruinae (everything, and the largest editor: 386 control tags, 4480 lines). Each slice can be closed alone: it is
  closed when its plugin's rows in the SC table pass (slice 0: the shared rows).
- **DS2. The contract stays 1.0 and the schema of a plugin stays static.** The wire types, the lock file and the method list do not
  change. An element that is not on screen at the moment stays in the schema. Listing elements dynamically would make the catalog,
  which is written before a demonstration, wrong during it.
- **DS3. A condition is data in the sidecar.** The contract derives `visible` and `available` from parents and tab selection only, and
  the plugin cannot tell an author beforehand when a conditional element shows. So the sidecar says it (`shownWhile`), as P18 did with
  `coveredElements`; the validator uses it; and the plugin itself refuses at run time with the existing reason `element_not_shown`.
  - **An unknown value is refused.** After a preset is loaded the validator cannot know the parameter's value. S4 makes validation the
    only gate, so it reports an error then, and the fix hint says to set the parameter first. One extra action is cheaper than a lost
    recording. After a factory preset (an entry preset or `load_preset`) the values recorded in the snapshot are known (DS16). A start preset has the same effect on every segment (FR-029).
- **DS4. The helper binds again when views are rebuilt.** Today it binds once over the frame and keeps raw view pointers. For a rebuilt
  view that is a use after free. The helper must follow the lifetime of the views it holds, as Ruinae's own `CachedViewRegistry` does
  (`plugins/ruinae/src/controller/cached_view_registry.h:6-20`).
- **DS5. Scroll containers are served by the helper, not by Gradus.** The plugin names its `CScrollView` in its table; the helper
  scrolls. Gradus's roll is one custom view that is higher than the visible part, so the table can also name a **part of a view**, whose
  rectangle the plugin computes.
- **DS6. In-frame popups are one mechanism.** Today a table can have one preset browser. Ruinae and Membrum have two browsers each,
  and Innexus, Membrum and Ruinae have the full-frame envelope overlay (`plugins/shared/src/ui/adsr_expanded_overlay.h:29`). All of them
  cover the frame until they are closed, so all are `popup` elements with `open` and `close`. The table can name several; at most one popup is open, as today.
  Ruinae's settings drawer slides for 160 ms (`plugins/ruinae/src/controller/controller_settings.cpp:22`) and closes on a click beside
  it, so it is a popup too, with an operation that stays `pending` until the slide has ended.
- **DS7. A switch that is a real plugin parameter is never a `tab`** (contract PD20, `presentation-api.md:565`). That covers Membrum's
  UI Mode and Selected Pad, Gradus's Source Mode and Ruinae's type menus: a demonstration changes them with `set_parameter`, and they
  are `control` elements. Ruinae's four page switches look the same in code but are not audio parameters: they are hidden, cannot be
  automated and are never saved (`plugins/ruinae/src/controller/controller.cpp:171-202`). PD20 gets a text that says so (FR-052): a hidden,
    non-automatable, unsaved switch that the processor does not use may be a tab, set without a host edit.
  - One of the four, the modulation source, is a dropdown and no strip (`plugins/ruinae/resources/editor.uidesc:2480-2484`). Its ten entries have no
    place on screen while the menu is closed. They are still tabs, because choosing one is choosing a page, but they offer `select` only. The
    dropdown itself is a `popup` that can be opened and highlighted. The contract allows a tab with fewer actions (`presentation-api.md:201-206`).
- **DS8. The demo host passes output parameters on to the editor.** Today it gives the plugin none
  (`apps/krate-demo/host/src/process_loop.cpp:609`), so in a recording the step markers of Gradus
  (`plugins/gradus/src/processor/processor.cpp:261-287`) and of Ruinae (`plugins/ruinae/src/processor/processor.cpp:566-614`) would stand
  still, and the Memory Capture and Memory Recall buttons of Innexus would stay on after they were used: the processor sets them back to off
  the same way (`plugins/innexus/src/processor/processor.cpp:928-935`, :1024-1031). Every normal host passes these values on. Profundum and Seraphis write no output parameter, so nothing changes for them.
- **DS9. Innexus gets a sound source through a start preset.** Its factory presets hold settings and no analysis. With Input Source on
  Sample and no analysis loaded the plugin writes silence (`plugins/innexus/src/processor/processor.cpp:838-843`, :1085). Loading a
  state that names a sample file does start the analysis (`plugins/innexus/src/processor/processor_state.cpp:475-478`), and a factory
  preset loaded afterwards leaves that analysis in place (the comment "A state without residual frames leaves the analysis as it is" in the
  same file). So a project may name a `.vstpreset` that is loaded before the first segment (FR-037).
  - **Waiting alone is not enough.** The analysis runs in the background, and only `process()` puts its result in place
    (`processor.cpp:514-515`, :2318-2359). It then also overwrites four envelope parameters and sets the envelope amount to 1 (:2334-2350). The
    engine applies states, presets and entry parameters while processing is stopped (`apps/krate-demo/src/engine/segment.ts:656-738`), so without a
    flush the analysis would arrive in the first block of the take and overwrite what the segment had set. So the host makes a flush after each wait.
  - **The values are then not the defaults.** The envelope values come from the sample. So the start preset cannot be limited to state outside
    the parameters, and the validator treats every parameter as unknown at the start of each segment (FR-029).
- **DS10. Nothing is installed.** All builds of this phase use trees with both install switches OFF. The roadmap says the user unloads each plugin
  "before the build that installs it" (:1817); there is no such build, so the user need not unload anything. A build that would
  install goes to the user first.
- **DS11. Sharing the test session.** P17 left it open whether the plugins' test sessions become one class (its Review note 5). The five new
  plugins share one, in `tests/test_helpers/`. Profundum's and Seraphis's own classes stay as they are.
- **DS12. CI gets a job of its own for the five plugins.** `native-windows` has a 60-minute limit and builds two plugins; P17 and P18
  both record the limit as a known risk. A new job `native-plugins-windows` builds and tests each of the five in a leg of its own. `native-windows`
  stays as it is.
- **DS14. Membrum's per-pad parameters and the step parameters are families** (FR-054, FR-055), so that sidecar and catalog stay small.
- **DS15. A hidden, writable parameter can be mapped, when the sidecar says so** (FR-056). Used for Membrum's Selected Pad and for the
  step parameters of Gradus and Ruinae (FR-057). Never for Ruinae's page switches.
- **DS16. The snapshot records what each factory preset does to the parameters of the conditions** (FR-058).
- **DS13. This phase starts after Phase 18 is closed, and after Phases 25, 22 and 23 are built** (FR-061). On 2026-12-27 its lanes H18, T18, V18, A18, P18, U18 and C18 are open, and its
  lane B18 is valid only until something changes under `plugins/`, `dsp/` or the host. This phase changes both.

## The five plugins

What was read, and what follows. Parameter counts and the element tables are made in the plan stage, from the running plugin.

| | Vorago | Gradus | Innexus | Membrum | Ruinae |
|---|---|---|---|---|---|
| Version | 1.1.3 | 1.12.0 | 1.1.4 | 1.1.3 | 1.3.0 |
| Editor (design units) | 1100 x 760 | 1100 x 816 | 800 x 1035 | 1280 x 800 | 1400 x 800 |
| Control tags in `editor.uidesc` | 108 | 67 | 95 | 80 | 386 |
| Preset files | 43 | 60 | 54 | 20 kits | 168 |
| Tabs | 7 pages (`CSegmentButton`) | 9 lanes (`LaneTabBar`) | none | none | 4 main tabs, 3 view switches |
| Rebuilt views | none | 1 container | none | 1 container, 120 ms fade | 10 containers, one with a 120 ms fade |
| Scroll container | none | 1 (`editor.uidesc:728`) | none | none | none |
| In-frame popups | preset browser | preset browser | preset browser, envelope overlay | kit browser, pad browser, envelope overlay | preset browser, arp preset browser, envelope overlay, settings drawer |
| Audio inputs (not used) | none | none | sidechain | none | sidechain |
| Sound without help | yes, slow | only with the audition voice on | **no** | yes | yes |

- **Vorago** fits the helper as it is. It is a drone instrument, so its notes start slowly and ring long; P18's `audibleWindowMs` 0
  exists for that.
- **Gradus** sends MIDI and has a small audition voice (`processor.cpp:46-52`). The voice is off by default and never saved
  (`plugins/gradus/src/plugin_ids.h:552-554`, `src/parameters/component_state.h:22`), so each segment must switch it on. The lane bar has
  nine lanes, not eight (`src/ui/lane_constants.h:10`; `lane_tab_bar.h`, `kTabLabels`), and it is plain UI state. The roll is 1152 units high (48
  rows of 24, C2 to B5, `src/ui/piano_roll_view_logic.h:41-51`) inside a window of 620, and shows only while Source Mode (parameter
  3741) is Sequencer. The roadmap's "two `CScrollView`" are two lines of a text search; one is a comment (`editor.uidesc:662`).
- **Innexus** shows and hides containers with `setVisible` for the input source, the exciter, the resonator and the latency mode
  (`src/controller/controller_view_sync.cpp:138`, :184, :230, :283, :352, :358).
- **Membrum** has two automatable parameters that change what the editor shows: UI Mode (`kUiModeId` 280) and Selected Pad
  (`kSelectedPadId` 260) (`src/plugin_ids.h:146`, :160; `src/controller/controller.cpp:310-321`). A kit carries the mode, so loading a kit can change it. All 32
  pads are drawn by one view (`src/ui/pad_grid_view.h:112`).
- **Ruinae** has views that follow the type of oscillator A and B, filter, distortion and delay, the four view switches, and about 30 groups that
  follow Sync, Mono/Poly, modulation type and similar parameters (`src/controller/controller_view_sync.cpp:251-432`).

---

## Functional requirements

### A. Each plugin implements the contract

- **FR-001.** Each of the five plugins MUST implement contract v1.0 through the helper: an element table, the element texts and an editor
  adapter, as Seraphis does (`plugins/seraphis/src/controller/presentation_schema.*`, `presentation_parameter_texts.h`,
  `plugins/seraphis/src/ui/presentation_adapter.*`). A plugin has no presentation machinery of its own. [roadmap :1799; `CLAUDE.md`
  "Every Plugin with the Presentation API Uses the Shared Helper"]
- **FR-002.** All presentation code of a plugin lies under its `src/controller/` or `src/ui/`, inside `#if KRATE_PRESENTATION_API`, in its
  own namespace. The processor, the parameters, the state and the presets have none. With the option OFF nothing new is compiled or
  linked. Vorago is under this requirement only with the user's yes (FR-059). [R-OPT]
- **FR-003.** Every view of the editor that a person can operate, that has a tooltip or that shows the plugin's sound MUST be an element,
  or be named in the plugin's short list with a reason. The probe's frame walker holds this. In each rebuilt template the same rule holds
  for the views that it brings. [add. §16; P17 FR-059]
- **FR-004.** Identifiers follow the guide's pattern `<area>.<parameter ID with . as _>` and are reviewed before the listing is committed.
  The semantic parameter IDs are fixed in the same review and used word for word by the schema and the sidecar. The record is
  `evidence/identifier-review-<p>.md`. [guide §5; P13 FR-019]
- **FR-005.** Each plugin commits its schema listing as `plugins/<p>/tests/data/presentation-schema.r1.txt`, `schemaRevision` 1. [guide §6]
- **FR-006.** A control with one parameter names it in `relatedParameters`. A view that edits more than 16 parameters (the contract's
  limit) names the ones that apply to the whole view, such as a lane's length and speed, and its description says what else it edits. Each such
  view is an entry in the exceptions list. This touches the lane editors of Gradus and Ruinae and Membrum's pad grid.
- **FR-007.** Requests of the API send no host edit, change no parameter that the processor uses, and leave the state bytes equal.
  [contract "The rules (FR-036)"; add. §12]
- **FR-008.** Each plugin calls `Krate::TestSupport::checkPresentationConformance` in a registered test
  `<Plugin>_PresentationConformance` and leaves `tools/lint-plugin-presentation-baseline.json` in the same step. [roadmap :1799-1800]
- **FR-009.** The five plugins' tests share one session class in `tests/test_helpers/` (DS11). It opens the editor on a frame that is
  never shown, redirects the settings folder (`scoped_settings_dir.h`) and seeds the update state, so that no editor asks the update
  server.
  - It also gives every preset manager of the plugin temporary user and factory folders before the editor opens. Opening a browser otherwise creates
    `Documents/Krate Audio/<plugin>` and reads `ProgramData` (`plugins/shared/src/preset/preset_manager.cpp:597-605`, :124-135), and
    `scoped_settings_dir.h` redirects neither. The seams exist: `replacePresetManagerForTest` in Vorago, Gradus, Innexus and Ruinae,
    `kitPresetManagerForTest` and `padPresetManagerForTest` in Membrum (`plugins/membrum/src/controller/controller.h:151`, :157). The factory folder
    holds a few preset files of the test, so that a browser has something to list. No presentation case reads the system folders.
  - Every presentation case ends with three checks: the seeded file is unchanged, the temporary preset folders hold exactly what the test put there, and
    no other file was written.

**Elements that are special in one plugin:**

- **FR-010. Vorago.** The seven pages are tabs. The tabs' group is the page strip; selecting one takes the path of a click. Everything
  else is a control, a menu, a region, a tooltip or the preset browser. The transport interface is added in the ON build only, and only after the user's
  explicit yes (FR-059).
- **FR-011. Gradus.** The nine lanes are tabs of one group: `DetailStrip::selectLane` is what a click calls. The knobs and strips that
  appear with one lane (`controller_verify_view.cpp:1132-1166`) are children of that lane's tab. The strum time knob and the strum direction menu appear
  with two lanes, Chord and Inversion (:1143-1147). An element has one parent, so each of the two views has **two elements**, one under each
  tab, with identifiers of their own (`lane_chord.…`, `lane_inversion.…`), the same parameter and labels that name the lane. At most one of the
  two is visible, by the contract's own rule, so the validator can judge both (FR-022). The piano roll's `CScrollView` is a
  `scroll_container`; its four octaves, C2 to C5 with 288 units each, are regions inside it.
- **FR-012. Innexus.** The envelope overlay and the preset browser are popups. The two modulator panels use one template twice, so their
  rows are told apart by the container they are in.
- **FR-013. Membrum.** UI Mode and Selected Pad are controls and never tabs (DS7). A demonstration selects a pad with
  `set_parameter` on Selected Pad (FR-056). A control of the editor that shows the selected pad's value has in its identifier the pad-independent
  ID of the parameter's family, names no single pad's parameter in `relatedParameters`, and says in its description which family it edits for
  the selected pad. The elements of the two mode templates are conditional on UI Mode.
  The kit browser, the pad browser and the filter envelope overlay are popups. The 32 pads are regions that are parts of the grid view
  (FR-019), so that a demonstration can point at one pad.
- **FR-014. Ruinae.** The four main tabs and the entries of the modulation source, filter and distortion view switches are tabs, in four groups
  (DS7, PD20 as FR-052 words it). Selecting one sets the switch on the controller without an edit message to the host: the VSTGUI listener that sends one is
  not used. The main tabs, filter and distortion switches are strips with a segment for each entry. The modulation source switch is a dropdown with
  ten entries: they are the dropdown tabs of FR-022, with `select` only, and the dropdown is a `popup` element beside them. The five type menus
  are controls, and the views they bring are conditional elements. Three buttons open one envelope
  overlay, so the overlay is one popup per envelope, and at most one is open.

### B. The shared helper and the probe

- **FR-015. Scroll containers.** The helper MUST accept rows of type `scroll_container` and the action `scroll_to`:
  - `scroll_to` scrolls the nearest scroll container above the element until the element is in view. When it already is, nothing moves and
    the operation succeeds (`presentation-api.md:209`, :387).
  - An element that is higher than the visible part is shown from its top.
  - `scrollFraction` is reported from the live view, `{vertical, horizontal}`, 0 to 1, and cannot be set.
  - `reset_presentation_state` scrolls each container to its start. A person's scrolling is reported by the first drain after it.
  - `completed` is reported only after the view has been read back.
- **FR-016. Clipping.** The shown part of an element inside a scroll container is cut to the container's visible part. A highlight is drawn
  only on that part. An element that is scrolled out of view answers `highlight` and `show_tooltip` with `element_not_shown`; `scroll_to` is what brings
  it back.
- **FR-017. Rebuilt views.** The helper MUST notice when a view it has bound is destroyed and when a new one is built, on every path: a
  host's parameter change, a preset, a click, the end of a fade. After that no pointer to the old view is left, and the row is bound to the
  new view before the next request is answered.
  - A highlight or tooltip on a destroyed view ends, and the state event says so. It does not come back with the new view.
  - An open menu or popup that belongs to a destroyed view closes first.
- **FR-018. Fades.** A tab whose page fades in (120 ms in Ruinae) reports `pending` until the page's views are bound and the fade has
  ended, then `completed`. A request for an element on a page that is still fading waits for it, within its own `timeoutMs`.
- **FR-019. A part of a view.** A row can take its rectangle from a function of the adapter: a rectangle inside one view, in that view's
  own coordinates. It is used for the octaves of the roll and for the pads. The rectangle never leaves the plugin.
- **FR-020. Not shown is not missing.** A view can be absent at the moment because a parameter hides it or because its page is not selected.
  - A parameter hides it: the answer is `action_execution_failed` with the reason `element_not_shown`.
  - A tab above it is not selected: the answer is `element_unavailable`, as the contract says for every element under an unselected tab.
  - `view_not_bound` stays for a table row that is wrong. The table marks the rows that can be absent and says in which template they are; a test
    fails for a marked row that no template brings.
- **FR-021. Several in-frame popups.** A table can name several popups that are views in the frame (DS6): browsers, overlays, a
  drawer that slides. The adapter opens and closes one by name and says whether it is closed, opening, open or closing. An operation is
  `pending` while it moves. At most one popup is open, counting menus. A save dialog is never offered, and a popup's own buttons are no
  elements.
- **FR-022. More kinds of tabs.** `selectedSegment` and `selectSegment` of the adapter already take a group name. The helper MUST also accept:
  - tabs whose place is a segment of a custom view (Gradus's `LaneTabBar`), with a rectangle by FR-019;
  - tabs that are the entries of a dropdown (Ruinae's modulation source). Such a tab offers `select` and nothing else, has no rectangle and no
    tooltip, and its row names the dropdown. The table check refuses the row when it asks for more. The dropdown is an element of its own;
  - two rows for one view, when the two rows lie under two different tabs of one group, so that at most one of them is visible (Gradus's
    strum controls). The table names the pair, and the table check refuses any other two rows that name each other.
- **FR-023.** Each new ability is first tested in `shared_tests` on a made-up table and made-up views, before a plugin uses it: scroll,
  clipping, rebuild in each of the four ways of FR-017, a fade, a part of a view, three popups, a sliding popup, and the three kinds of tabs and rows of
  FR-022. [guide §9]
- **FR-024. The probe** MUST learn the same shapes. A hook sets a condition: it takes the element, sets the parameter as a host would, and
  sets it back. The probe then runs every check on conditional elements too, and also checks that such an element answers
  `element_not_shown` while the condition does not hold.
  - The probe's `audio.parameters` check compares all parameters before and after the sweep
    (`tests/test_helpers/presentation_conformance_threading.h:89-102`). Values that the hook changes itself are set back before that comparison.
  - Ruinae's four page switches are left out of that comparison by an explicit list in the hooks. The probe refuses a listed ID that is not
    hidden or that can be automated.
- **FR-025.** Profundum, Seraphis and the fixture behave as before: their schema listings are byte-equal, and their presentation cases pass without a
  changed assertion.

### C. Conditional elements in the metadata

- **FR-026. The sidecar member.** The sidecar schema gains the optional member `shownWhile`: a closed list of
  `{ "elementIds": [...], "parameterId": <semantic ID>, "values": [<value name>, ...] }`. It means: those elements, and everything inside
  them, show only while the parameter has one of the values. An element named in two entries shows only while both hold. The order of the
  entries has no meaning, and an absent member stays absent, so no existing sidecar hash changes. [P18 DS4 is the model]
- **FR-027. The generator** copies the member into the authoring view and refuses the snapshot, naming the identifier, when an element is
  not in the presentation schema, a parameter is not in the sidecar, a parameter is continuous or read-only, a value name is not one of
  the parameter's values, or two entries name the same element and the same parameter. Without a presentation schema the member is left
  out and the report says so.
- **FR-028. The catalog.** Each element carries the optional member `shownWhile`, the list of its own conditions with value names. The
  catalog's completeness check compares it with the snapshot.
- **FR-029. The validator** MUST report `element_unavailable` for a presentation action on an element whose condition does not hold at
  that time, or whose parameter value is unknown then. The rules for the value:
  - it is known exactly when the existing known-value model knows it: "Known start values" of `FORMAT.md`, in code `resolveSegment`
    (`apps/krate-demo/src/validator/timeline.ts:147-164`). So ramps and conditions never disagree. In that model a segment starts with the defaults,
    each set, ramp and sweep makes one value known, and three things forget **all** values: an entry preset, a `load_preset`, and an instant set of
    a parameter that cannot be automated. For conditions only, an entry preset or a `load_preset` then makes known the values that the
    snapshot records for that preset (FR-058);
  - in addition it is unknown while a ramp or a sweep of that parameter runs;
  - **with a start preset (FR-037) every parameter is unknown at the start of every segment,** exactly as after an entry preset. An untouched condition is then
    refused (until the file sets the value or loads a factory preset with a recorded one), and a ramp on an untouched parameter gets its start at run time instead of the catalog default. `validate` reads this from the project's run
    configuration; the validated demo carries it, and the compiler, the narration plan and the engine take it from there, so that all four
    uses of `resolveSegment` agree. The report says that a start preset is in use;
  - the finding names the parameter and the values that show the element, and says "set it first" when the value is unknown.
- **FR-030. A change that hides.** When an action changes a parameter so that a highlighted element disappears, the engine expects that highlight to end
  and does not treat its event as an error.
- **FR-031.** In the same step the rule text and fix hint in `src/validator/rules.ts`, the `### presentation` section of `FORMAT.md` and
  "Reading the elements" in `AUTHORING.md` MUST say it, with the invented plugin of those texts. In `FORMAT.md` "Entry state" (:1258) and
  "Known start values" (:1245) change too: both say today that a segment starts from the plugin's defaults. They MUST say that a project can have a
  start preset, that each segment then starts from that state, and that no value is known until the file sets it. Every committed example of every
  plugin still validates. [cross-cutting "the format specification and the schema move together"]
- **FR-032.** Without `shownWhile` and without `startPreset` every result is what it is today: sidecar hash, authoring view, catalog, report, compiled plan, execution log. The changed rule text
  is the one exception.

### D. The demo host and the run configuration

- **FR-033. Output parameters.** The demo host MUST give the plugin an output parameter list, and pass the last value of each changed
  parameter of a block to the controller on the UI thread. [DS8]
  - The audio thread allocates nothing and takes no lock for it. When the UI falls behind, newer values replace older ones.
  - Such a value is not a host edit, is not sent to the application, and changes no host-protocol message.
  - A plugin that writes none, such as Profundum or Seraphis, runs as before.
- **FR-034. What the host does not do.** It activates event input 0 and audio output 0 only (`plugin_session.cpp:321-339`) and gives no
  output event list (`process_loop.cpp:611`). Gradus, Ruinae (`processor.cpp:258`) and Membrum (extra outputs) must run that way. The plugins
  already test for a missing event list (`plugins/gradus/src/processor/processor.cpp:555`, `plugins/ruinae/src/processor/processor.cpp:258`, :371). No plugin code changes for it.
- **FR-035. Tempo.** The host's transport plays from the start at the configured tempo with valid musical time
  (`process_loop.cpp:1702-1709`), which Gradus and Ruinae's arpeggiator need. This phase uses it and changes nothing.
- **FR-036. Run configurations are data.** Each plugin has `evidence/projects/<p>/run-configuration.json` with 48 kHz, 256 samples,
  stereo, the editor's own size as video size, the update-check seed of that plugin, and `audibleWindowMs` 0 where lane M19 shows that
  the per-note check fails. The files' bytes are kept by a `-text` line in `.gitattributes`.
- **FR-037. The start preset.** The run configuration gains the optional member
  `startPreset`: `{ "relativePath": <a .vstpreset in the project>, "settleMs": <0 to 60000>, "dependsOn": [<files in the project>] }`. `dependsOn` is optional.
  - **Loading.** After the host has opened a session, the engine loads the preset with `preset.load`, waits `settleMs`, and captures the state with a flush. This state
    is the baseline of the session, both for the engine and for the host adapter's `resetToKnownState` (`apps/krate-demo/src/host/adapter.ts:304-308`). The adapter keeps the
    state it read when the plugin was loaded, so the engine registers the new one with the existing `registerBaseline` (:368-370). The same happens in every later host session of the run.
  - **The flush.** `state.capture` gains the optional parameter `flush`. When it is true and processing is stopped, the host makes the flush also when no value is
    waiting; today it returns early then (`process_loop.cpp:841`). While processing runs the parameter changes nothing. Without it the method does what it does today.
  - **Every reset.** Applying the baseline builds the plugin anew, and the plugin then analyses the sample again. So the wait and the flush belong to the reset itself, wherever it
    is made: before each attempt, after the run-time reads of ramp starts, in the cleanup, and before a second validation. Only after that are the entry preset and the entry
    parameters applied, so the finished analysis cannot overwrite them.
  - **Knowing that it has settled.** The host cannot ask a plugin whether it is still working. The engine captures the first baseline twice, one `settleMs` apart. When the two
    differ, the run ends before any recording with `start_state_unsettled`. A plugin that needs more than twice the time is not caught by this, and neither is a
    preset that was saved with the finished result already in it, because its state then does not change. So lane M19
    measures the time, and `settleMs` is at least three times the measured one.
  - **Files.** Every path must stay inside the project. A missing file, a file outside the project or a start preset that is no `.vstpreset` is refused by name before the plugin
    starts. A preset of another plugin is refused by the host (`foreign_class`), and the run ends before any recording.
  - **Inputs.** `dependsOn` names the files that the preset itself reads, such as a sample. The hashes of the preset and of these files are part of the run's inputs and
    stand in the execution log, so a changed file makes a recording stale. The application cannot look into a preset, so it does not notice a file that the author did not list.
  - Nothing names Innexus: the member is for any plugin that needs a state that its factory presets do not have.
  - Its text says that a preset with a sample holds that sample's absolute path, so the project works only in that folder of that machine.
  - **No absolute path of the user's machine is committed:** not in a run configuration, a project file, an example, a fixture or a record. The
    preset and its sample are made by the lane in the project folder and are not in the repository.

### E. Sidecars, packs and smoke demo files

- **FR-038.** Each `plugins/<p>/demo/metadata.json` MUST validate against the sidecar schema and cover: every parameter that is not
  hidden (Membrum's per-pad ones as families, FR-054), the hidden ones that FR-056 and FR-057 opt in, every factory preset with a description and at least one use case, every page, and at least one feature per page or, without
  pages, per section of the manual that describes controls. Every element that a parameter which is no tab can hide is named by a `shownWhile`
  entry, itself or through an element around it. When `shownWhile` cannot say the condition, because the parameter is continuous, read-only, or hidden and not mapped, or because it is
  the selected pad's member of a family, the element
  is an entry in the exceptions list, and a scenario hint tells the author not to point at it or when it shows. A hidden parameter without the opt-in of FR-056 is refused by the generator (`src/metadata/join.ts`, `joinParameters`). [roadmap :1801; P18 FR-004, FR-005]
- **FR-039.** Every statement in a sidecar has a source: the plugin's `MANUAL.md`, its preset generator's definitions, its presentation
  schema, or this phase's onset record. `evidence/records/sidecar-review-<p>.md` has one row per parameter, page, preset, feature and hint, with
  file and line. [P18 FR-005]
- **FR-040.** The scenario hints state what an author cannot see in the lists. At least:
  - Vorago: notes start slowly and ring long, and which parameters shorten them;
  - Gradus: switch the audition voice on in every segment; its steps follow the tempo; set Source Mode to Sequencer to see the roll; a roll
    step is a rest until it is set, and the step parameters can be set;
  - Innexus: it needs a sound source, how the project gives it one, and that no parameter value is known at the start of a segment then;
  - Membrum: which note plays which pad; loading a kit can change the UI Mode; Selected Pad chooses the pad that the panel shows, and setting it
    makes all known values unknown, so set UI Mode again;
  - Ruinae: which types show which controls; set a type after loading a preset before pointing at its controls.
- **FR-041.** Membrum's `presetRoot` is its preset folder with the 20 kits; pad presets are not listed. Presets whose name starts with "Init" are listed and
  described as a starting point. A plugin's preset list is what the generator finds, unedited.
- **FR-042.** The snapshot of each plugin is committed, unedited, in `apps/krate-demo/tests/fixtures/demo-files/<p>/` with a `README.md` that gives its
  SHA-256, commit and command. `tests/host-real/metadata-<p>.test.ts` makes it again through the real host and compares, with
  the variable `KRATE_DEMO_<P>_VST3`. [P18 FR-008, FR-009]
- **FR-043.** `apps/krate-demo/authoring/examples/<p>/` has one example for each action kind that the plugin's catalog supports and one
  `walkthrough.json`. Each validates with 0 errors, 0 warnings and 0 review items, because `export-pack` refuses otherwise. `export-pack` validates with
  the default run configuration (`apps/krate-demo/src/authoring/build-pack.ts:102`), so the examples of Innexus MUST also validate as in a project with a start preset. The unchanged
  `export-pack` writes the pack. Gradus's set has the first `action-presentation-scroll_to.json` of a product plugin. [roadmap :1801]
- **FR-044.** Each `walkthrough.json` is the plugin's **smoke demo file**. It has one or two segments, 15 to 45 s in total, notes that can be heard, one
  parameter change on a visible control, one preset, one highlight and one page or popup. In addition:
  - Gradus: the roll is shown, scrolled to an octave that is out of view at the start, and the octave is highlighted; pitch and rest step
    parameters are set with `set_parameter`, so that the roll holds a phrase that is seen and heard;
  - Membrum: UI Mode is changed with `set_parameter`, and an element of the new mode is highlighted; another pad is selected with `set_parameter`
    on Selected Pad, and UI Mode is set again before the next element that depends on it;
  - Innexus: a factory preset is loaded after the start preset, and is heard;
  - Ruinae: two main tabs, and one conditional element after its type was set;
  - Vorago: two pages.
- **FR-045.** The smoke files have narration texts, because the schema asks for them, and no voice files. A run without a voice takes its
  timing from the text.

### F. Exceptions

- **FR-046.** `evidence/exceptions.md` lists every need of a plugin that the shared parts did not serve, in the form of P18's list: ID,
  plugin, what differs, where it showed, resolution (`data`, `contract`, `accepted` or `deferred`), files, evidence, status. An entry is written
  **before** the change it names. The rows known today are in "Exceptions known now". [roadmap :1805-1808]
- **FR-047.** A deferred entry names its reason and the phase or the decision that would take it up. A resolution is never code that asks which
  plugin is running: `tools/lint-demo-plugin-names.js` stays green.

### G. Rules, documents and CI

- **FR-048. Nothing else moved.** For each of the five plugins: no parameter, no state byte and no preset changes; `process()` is
  untouched; the editor looks the same with no highlight active. The OFF build of each plugin is what it was: with the option's blocks
  left out, its sources equal those of the phase base. [roadmap :1814-1815; P11's set]
- **FR-049.** `tools/check-presentation-absent.js` finds nothing in the OFF bundle of each plugin and finds the interface in its ON bundle.
- **FR-050. CI.** `demo-ci.yml` gains the job `native-plugins-windows` on `windows-2022` with the path filters and the configuration of `native-windows`: one leg per
  plugin, `fail-fast` off, 60 minutes each. A leg builds the plugin, its tests and the demo host ON, checks the warnings and the bundle, runs the presentation, ui, lifecycle
  and controller cases in a seeded profile, and runs `metadata-<p>.test.ts`. The five snapshots and examples also run in `orchestrator-windows`, inside
  its existing steps.
- **FR-051.** The profile wrapper of P17 (`specs/krate-demo-phase17/evidence/test-profile.mjs:23`) seeds two plugins. This phase has a wrapper of its own that
  seeds all seven. The older one stays, because closed records name it.
- **FR-052. Documents.** In the step that changes the behaviour:
  - the guide: §9's row for scroll containers goes, and sections for scroll containers, rebuilt views, parts of views, several popups, conditional elements, and the kinds of tabs and rows of FR-022 come;
  - `presentation-api.md`: the "Proved by" rows that `scroll_to` closes, and the clearer text of PD20: the rule is about parameters that a
    host can see; a hidden, non-automatable, unsaved switch that the processor does not use may be a tab, set without a host edit; a dropdown's
    entries can be such tabs, selected but not highlighted;
  - the five leaf `CLAUDE.md` files: a short presentation section, as in `plugins/seraphis/CLAUDE.md`; for Vorago also one sentence at
    the frozen interface set (only when the user said yes, FR-059);
  - the roadmap's Phase 19 lines about Gradus's two scroll views and about unloading plugins are corrected with the date.
- **FR-053.** `compliance.md` states:
  - `scroll_to` (add. §14.2) is proved on a product plugin, Gradus;
  - add. §14.6 item 1 ("at least one Krate plugin implements the complete initial Presentation API"): with Gradus's `scroll_container` the product plugins together have all
    eight element types and all ten actions. Phase 13 left the item open for the eighth type only (`specs/krate-demo-phase13/compliance.md:154-156`), and roadmap :1521
    counts by "every element type the two plugins have". On that basis the item is **closed**. The statement also says that no single plugin has all eight;
  - Phase E (add. §15) stays open until Phase 20;
  - which exceptions were deferred.

### H. Parameter families, hidden parameters and preset values

- **FR-054. Parameter families.** The sidecar schema gains an optional member for parameter families. A family describes a parameter once
  (name, description and the other semantic facts) and lists its instances, each with the VST ID and the semantic ID it gets. Membrum has one
  family for each of its 70 pad parameters, with the 32 pads as instances. Snapshot and catalog gain an optional member of their own: the
  catalog lists a family **once**, with the pattern of its instance IDs, the instances and the default of each instance, and lists no instance
  as a single entry. Without families every file and result is as today.
- **FR-055. Expansion.** Generator and validator MUST expand a family. A demo file names an instance by its expanded semantic ID, and
  `demo-file.schema.json` does not change. Every rule then holds for the instance as for a single parameter: an unknown instance is refused with
  the nearest names, and the compiler, narration plan and engine get the same answer as the validator. The join of Phase 6 FR-023 and FR-025 holds
  per instance: every dump entry that must be mapped is mapped exactly once, by a single entry or by one instance, and drift is checked per
  instance. The generator refuses the snapshot, naming the family and instance, when instances differ in type, step count, value names, unit,
  display format, automatability or read-only flag, or when an expanded ID equals another ID. `FORMAT.md` says what a family is and how an
  instance is written, with the invented plugin of its texts.
- **FR-056. Hidden parameters by opt-in.** This changes the generator rule of Phase 6 FR-024. A sidecar parameter or family may map a hidden
  dump entry when it says so explicitly; it is then in both views and can be addressed like any other parameter. Without that statement a hidden
  entry is refused as `hidden_parameter_mapped`, and hidden entries that nobody maps stay left out and are listed in the report. The statement
  is refused on a read-only parameter and on one that is not hidden. Membrum's Selected Pad is mapped this way. It cannot be automated, so it
  is set at once, never ramped, and the set forgets all known values (FR-029): a file sets UI Mode again before it uses an element that depends
  on it. Ruinae's four page switches are never mapped.
- **FR-057. Step parameters.** The sidecars of Gradus and Ruinae MUST map **all** their writable step parameters, the step values of every
  sequencer lane and the pitches and rests of Gradus's piano roll, through the opt-in of FR-056 where hidden, and carry them as families of
  FR-054, so that the catalogs stay small. The clarification scan counted 320 in Gradus and at least 256 in Ruinae; the plan takes the numbers
  from the running plugin. No hidden playhead is mapped. A visible read-only
  one (Gradus's "MIDI Delay Playhead", 3740) is mapped as a single read-only entry, because Phase 6 FR-025 asks for every visible parameter (the main loop's
  reading of 2026-12-27; the user can overrule it). A demonstration can set each of the mapped step parameters.
- **FR-058. What a factory preset shows.** When the metadata is generated, the generator MUST load each factory preset into the running plugin
  and record, for every parameter named in `shownWhile`, its value name after the load. Snapshot and catalog gain an optional member for this,
  beside each preset. A value that the preset does not determine (it differs with the state before the load) is not recorded and stays unknown.
  The validator uses the recorded values after an entry preset or a `load_preset` of that preset, for conditions only; ramp starts are read at
  run time as today. A later set, or anything that forgets all values, replaces them. The catalog thereby tells the author what each preset
  shows. Without `shownWhile` nothing is recorded and no preset is loaded for it. `FORMAT.md` says this in "Known start values".

### I. Order of work

- **FR-059. Vorago needs the user's own yes.** Before the Vorago slice starts, the main loop MUST ask the user whether Vorago's ON build may add
  the presentation interface to its frozen controller, and records the answer with its date in `evidence/vorago-ruling.md`. The blanket
  approval of 2026-12-25 does not count. **The user said yes on 2026-12-27;** the record is there. No Vorago source changes without a recorded yes. The plan and tasks are written for a yes. When the
  answer is no or there is none: the Vorago slice (its API, sidecar, snapshot, examples, smoke demo, lanes, CI leg and `CLAUDE.md` section) is
  left out; Vorago stays on the lint baseline; wherever this spec says five plugins it then means the other four, and counts that include
  Vorago shrink accordingly (the settings seed of FR-051 stays at seven); and E12 is recorded as deferred.
- **FR-060. Slices.** The work is one spec in six slices: shared work, Vorago, Gradus, Innexus, Membrum, Ruinae. Each slice can be closed
  alone. Everything that several plugins share (helper, probe, metadata, validator, host, test session, CI job, profile wrapper) is in slice 0,
  and no task of the Gradus, Innexus, Membrum or Ruinae slice depends on a task of the Vorago slice.
- **FR-061. First task.** Phases 25, 22 and 23 are built before this phase. The first task MUST check what they changed in the files and
  contracts that this spec names, find code by name and not by the line numbers here, and record the findings in `evidence/base-check.md`; a
  finding that contradicts an FR goes to the user before code is written.

---

## Exceptions known now

| ID | Plugin | What differs | Resolution |
|---|---|---|---|
| E1 | Gradus | A scroll container, whose content is one high custom view | contract: helper (FR-015, FR-016, FR-019) |
| E2 | Ruinae, Membrum, Gradus | Views are destroyed and rebuilt while the editor is open | contract: helper (FR-017, FR-018, FR-020) |
| E3 | all but Vorago | Elements show only for some parameter values | contract: `shownWhile` (section C) |
| E4 | Ruinae, Membrum, Innexus | Two browsers, overlays, a sliding drawer | contract: helper (FR-021) |
| E5 | Ruinae | Page switches are hidden parameters | contract text PD20 (FR-052) |
| E6 | Membrum | UI Mode and Selected Pad are automatable parameters, and a kit carries the mode | data: controls and `shownWhile` (FR-013, FR-029) |
| E7 | Gradus, Ruinae, Innexus | Step markers, displays and the way back to off of Innexus's Memory Capture and Recall come through output parameters, which the demo host drops | contract: demo host (FR-033) |
| E8 | Innexus | Silent without an analysis, which runs in the background and lands only in `process()` | contract: start preset with a wait and a flush (FR-037) |
| E9 | Gradus | Audition voice off by default and never saved | data: hint and examples (FR-040, FR-044) |
| E10 | Gradus | Its real output is MIDI, which is not recorded | deferred: no roadmap phase records MIDI; the user decides whether one should |
| E11 | Gradus, Ruinae, Membrum | A view edits more than 16 parameters | accepted: the view names the ones that apply to all of it (FR-006) |
| E12 | Vorago | Its controller's interface set is frozen since 1.0.0 | user ruling of 2026-12-27: yes, ON build only (FR-059) |
| E13 | Gradus | The MIDI Delay lane editor scrolls its own drawing sideways and is no `CScrollView` | deferred: the lane is one element, and `scroll_to` is not offered inside it, until a demonstration needs it |
| E14 | Innexus, Ruinae | A sidechain input that nothing feeds | deferred: Phase 20 adds the audio input source |
| E15 | Innexus | A sample is loaded with a file dialog or by dropping a file | accepted: neither can be an API action, which opens no native window |
| E16 | Ruinae | One page switch is a dropdown, whose entries have no place on screen | contract: helper, tabs with `select` only (FR-014, FR-022) |
| E17 | Gradus | The strum controls show with two lanes, and an element has one parent | contract: helper, two elements for one view (FR-011, FR-022) |
| E18 | Membrum | 2,240 per-pad parameters (32 pads x 70) | contract: parameter families (FR-054, FR-055) |
| E19 | Membrum, Gradus, Ruinae | Selected Pad and the step parameters are hidden | contract: opt-in for hidden writable parameters (FR-056, FR-057) |
| E20 | all with conditions | The values that a preset gives the conditions are not known from data | contract: recorded preset values (FR-058) |

---

## Success criteria

Test names are proposals; `<Plugin>` is each of the five names. Gates run sharded through `tools/run-gate.js` in the seeded profile of FR-051.

- **SC-001.** `<Plugin>_PresentationConformance` in `<p>_tests` (Catch2, ON tree): 0 findings, and the report lists `scroll.in_view` as run in
  `gradus_tests`. [FR-001, FR-003, FR-007, FR-008, FR-024]
- **SC-002.** `node tools/lint-plugin-presentation.js` and its `--self-test` exit 0 with a baseline of exactly `["disrumpo", "iterum"]`; without the user's yes of FR-059, of
  exactly `["disrumpo", "iterum", "vorago"]`. [FR-008, FR-059]
- **SC-003.** `<Plugin>_PresentationSchemaMatchesEditor`: the schema equals the committed listing. Every row is bound, in one of three classes that the test takes from the table:
  a row in no rebuilt template when the editor opens; a row in a template that a tab chooses after that tab, and the tabs above it, were selected; a row in a template that a
  parameter chooses when the parameter has a listed value and its tabs are selected. The test walks all tabs and all conditions, and the set of rows that were never bound is
  empty. The number of elements by type is in the test. [FR-003 to FR-006, FR-010 to FR-014, FR-020]
- **SC-004.** `Gradus_PresentationScrollTo`: Source Mode is set to Sequencer as a host would. For each of the four octaves, starting from the top and from
  the bottom: after `completed` the octave is wholly inside the visible 620 units, read from the live view, and `scrollFraction` equals the live view's offset within 0.001. A
  second request moves nothing. `reset_presentation_state` gives a fraction of 0. A highlight on an octave that is out of view fails with
  `element_not_shown`. In Live mode `scroll_to` fails with `element_not_shown` and nothing crashes. [FR-011, FR-015, FR-016, FR-020]
- **SC-005.** `shared_tests`, tag `[presentation][helper]`: one case for each shape of FR-023, all green, each with a made-up table. The rebuild cases
  destroy the bound view in four ways, and the next request is answered on the new view. For FR-022: a tab group on a custom view; a tab group of a dropdown, where `select` works and
  `highlight` is refused as `unsupported_action`; two rows for one view under two tabs, where exactly the one under the selected tab is visible; and one table for each refusal of the table
  check. [FR-015 to FR-023]
- **SC-006.** `Ruinae_PresentationRebuiltViews`: all 12 changes from one main tab to another, and each entry of the three view switches, the ten of the dropdown among them. The operation is `pending` during the fade
  and `completed` only when the target's elements are bound. During all of it the host receives 0 edits, the state bytes are equal, and only the declared page switches
  have other values. [FR-014, FR-017, FR-018, FR-024]
- **SC-007.** `Ruinae_PresentationConditions`, `Membrum_PresentationConditions`, `Innexus_PresentationConditions`, `Gradus_PresentationConditions`, with the entries read from
  the plugin's sidecar file. Three parts, each with 0 differences: [FR-020, FR-026, FR-038]
  - **What the sidecar says is true.** For each `shownWhile` entry the test selects the tabs above the element and sets every other condition of the element, its own and those of the
    elements around it, to a listed value. Then it runs through all values of the entry's parameter: the elements show in the live editor for exactly the listed ones.
  - **Both conditions count.** Ruinae: a control of the Phaser rate group with Phaser Sync off shows with modulation type Phaser, and answers `element_not_shown` with another type
    (`plugins/ruinae/resources/editor.uidesc:2593`, :2615).
  - **The sidecar is complete.** From the defaults, and again with each entry's listed values set, on every page: the test gives every parameter that is not a declared page switch, the read-only
    ones included, each of its values (a continuous one 0, 0.5 and 1). Every element that appears or disappears is named by an entry for that parameter or lies inside such an element, or
    stands in the test's short list, whose rows are entries in the exceptions list. So a forgotten condition is red.
- **SC-008.** `<Plugin>_PresentationPopups` in Innexus, Membrum and Ruinae: every browser and overlay opens and closes through the API; opening one closes another; a person's closing is
  reported; no preset is loaded or saved. The preset managers return the temporary folders of FR-009 as their user and factory folders, and those folders are unchanged at the end. For Ruinae's drawer `completed` comes only when its rectangle has reached its end position. [FR-009, FR-012 to FR-014, FR-021]
- **SC-009.** Lane A19: the presentation and lifecycle cases of the five plugins and of `shared_tests` under AddressSanitizer: 0 reports. The cases include 200 rounds of
  switching a rebuilt container and closing the editor while requests arrive. [FR-017]
- **SC-010.** `<Plugin>_PresentationTexts` in `<p>_tests`: `checkElementTable` gives 0 problems (identifier form, label of 1 to 64 characters, description of at most 512), and the identifier of each control with one parameter is its area plus that parameter's semantic ID. `check-phase19.mjs` compares the identifiers of
  `evidence/identifier-review-<p>.md` with the committed listing: 0 differences in both directions. [FR-004]
- **SC-011.** vitest, in `apps/krate-demo`: the refusals of FR-027 one by one; the catalog member; the engine rule of FR-030; and a table of validator cases for FR-029, where each row is asked for a
  condition **and** for a ramp start: untouched; after `entry.parameters`; after a set; during and after a ramp and a sweep; after an entry preset; after `load_preset` (both with and without a recorded value, SC-033); after an instant set of another
  parameter that cannot be automated; and with a start preset, untouched (`element_unavailable`, and a ramp whose start is read at run time) and after a set (accepted). The compiler, the narration
  plan and the engine give the same answer as the validator for the start-preset rows. All green. [FR-026, FR-027, FR-028, FR-029, FR-030]
- **SC-012.** `node --test` contract tests: sidecar, authoring view, snapshot and catalog accept `shownWhile` and refuse each malformed form; the run configuration does the same for `startPreset`, the execution log and the report for their new
  members, and `state.capture` for `flush`. Every committed file from before this phase still validates, and the hashes of the committed sidecars, snapshots and catalogs of Profundum, Seraphis and the fixture are
  unchanged. A script on the model of `specs/krate-demo-phase18/evidence/unchanged-outputs.mjs` runs the phase base and the working tree on the reference files of the three: authoring view, `catalog.json`,
  validation report, compiled plan and the deterministic view of the execution log are byte-identical after the listed rule texts are replaced. [FR-026, FR-032, FR-037]
- **SC-013.** vitest: every example in `FORMAT.md` and every file in `authoring/examples/` validates with 0 errors, 0 warnings and 0 review items, and a pack is exported for each of the seven plugins.
  The examples of Innexus validate the same way with a start preset in the run configuration. A test finds the words "start preset" in the two passages of `FORMAT.md` that FR-031 names. [FR-031, FR-043, FR-044]
- **SC-014.** `krate_demo_host_tests` (Catch2), with a test double that writes output parameters in every block: its controller gets them on the UI thread; the last value of a block wins; with a stalled UI thread
  the audio is not disturbed and the newest value arrives. [FR-033]
  - Allocations: the existing detector counts 0 on the audio thread over at least 1000 such blocks.
  - Locks: `host-source-rules.test.mjs` passes, with every new file of this path in its `AUDIO_LOOP_FILES` and a planted lock in such a file found.
  - Messages: one scripted session runs with the test double writing output parameters and once more with it writing none. The two lists of messages, names and contents without the times, are equal.
- **SC-015.** Lane M19, for each plugin: `metadata-<p>.test.ts` passes against the committed snapshot; `onsets.json` has a row for each preset and one for the default sound (for Innexus on top of the
  start preset, for Gradus with the audition voice on). The default sound passes the check that the run configuration uses, and so do at least 90 % of the presets, rounded up; each other preset is named in the
  exceptions list and in its own description. If either is missed, the lane exits 1 and the main loop asks the user; the floor, the window and the 90 % are not lowered. The note that the lane plays
  is in `lane-data.json`; for Membrum it is a note that a pad of every kit answers. For Innexus the record also has the measured settling time, and `settleMs` is at least three times that. [FR-036, FR-037, FR-041, FR-042]
- **SC-016.** Lane R19, for each plugin: `validate` reports 0 errors, 0 warnings and 0 review items for the smoke demo file, `run` exits 0, and every segment has a recording that the capture checks accept, with audio where a note is played. The main loop judges the
  frames, and every line of `judgement.md` says yes: each highlight is on the right control, no old highlight is left, and the editor is whole. For Gradus one frame shows the scrolled octave highlighted, and two frames
  show the step marker at different steps. [roadmap :1812-1813; FR-033, FR-034, FR-035, FR-036, FR-037, FR-044, FR-045]
- **SC-017.** `<Plugin>_PresetStatePaths`, `<Plugin>_ProcessAllocatesNothing`, the zoom, roster and editor-lifecycle cases are green in both trees, and the whole suites pass with the per-push filter in the OFF tree. [FR-048]
- **SC-018.** `<Plugin>_BlockRate_ReferenceFingerprint` is run by name in both trees; `node tools/compare-block-rate-fingerprints.js` exits 0 for each plugin. [FR-048]
- **SC-019.** A source check (`node --test`) resolves the option as OFF and compares the five plugins and `plugins/shared` with the phase base: 0 differences. The diff is empty for each plugin's
  `resources/`, `src/processor/`, `src/parameters/`, `src/preset/`, `src/plugin_ids.h`, `CHANGELOG.md` and `version.json`, and for `dsp/`, `presentation_contract.h`, the codec and `demo-file.schema.json`. A difference that turns out to be
  unavoidable goes to the user before it is made. [FR-002, FR-048]
- **SC-020.** Lane B19: `check-presentation-absent.js` exits 1 on each ON bundle and 0 on each OFF bundle; `tools/pluginval.exe --strictness-level 5` exits 0 on all ten; the listings of the system VST3 folders and of
  `ProgramData\Krate Audio` are the same before and after. [FR-048, FR-049]
- **SC-021.** Lane S19, for each plugin: the lane builds `<p>_tests` in both trees from the commit under test, a clean work tree is a precondition, and it records the hashes of the two programs. Then
  `node tools/gen-screenshots.js <p> --no-build --build-dir <tree> --out <scratch>` runs three times, back to back: OFF, ON, OFF. When the two OFF renders differ, the machine changed the pixels, as in Phase 13
  (`specs/krate-demo-phase13/evidence/lanes.md:130`): the lane exits 2 with "NO RESULT, repeat the run". Otherwise ON equals OFF in every image, tolerance 0. `git status --porcelain plugins/<p>/images/` is
  empty before and after. [FR-048]
- **SC-022.** Zero compiler warnings (`tools/check-build-warnings.js`), each from a build with emptied object folders:
  - (a) in the gate, by an agent: the five `<p>_tests` and `shared_tests` in both trees, `krate_demo_host`, `krate_demo_host_tests` and the fixture with its tests in the ON tree. clang-tidy is clean on the changed files
    with `-Target shared`, each of the five plugins, and `krate-demo`;
  - (b) in lane B19: the ten bundle builds. [FR-048]
- **SC-023.** These exit 0 and no baseline grows: `lint-presentation-api-guard.js`, `lint-plugin-editor-baseline.js`, `lint-plugin-state-paths.js`, `lint-audio-thread-allocations.js`,
  `lint-process-allocation-probe.js`, `lint-block-rate-probe.js`, `lint-option-menu-popup.js`, `lint-odr.js`, `lint-demo-no-ai.js`, `lint-demo-plugin-names.js`, `lint-serial-test-runs.js`. [FR-047, FR-048]
- **SC-024.** `profundum_tests`, `seraphis_tests` and `krate_demo_fixture_tests`, tag `[presentation]`: green, no assertion changed, three schema listings byte-equal. [FR-025]
- **SC-025.** `check-phase19.mjs` (`node --test` for its own rules) reads the evidence and the documents: [FR-039, FR-040, FR-046, FR-047, FR-052, FR-053]
  - `exceptions.md`: each entry has a resolution of the four kinds, no entry is open, each deferred one has a reason;
  - the sidecar reviews: each statement has a source line that exists;
  - the scenario hints name what FR-040 asks for, by the catalog's IDs and names. Vorago: the IDs of the parameters that shorten a note. Gradus: the ID of the audition voice, the ID of Source Mode and its value
    Sequencer, and the word "tempo". Innexus: "start preset", and the ID of Input Source. Membrum: the ID of UI Mode, the ID of Selected Pad, and a note number for at least one pad of each kind. Ruinae: the IDs of all five type menus;
  - `compliance.md`: the four statements of FR-053;
  - the documents of FR-052 outside the guide: `presentation-api.md` names Gradus's test in the "Proved by" rows of `scroll_to` and has the text of PD20 of FR-052, with its four conditions (hidden, not automatable, unsaved, not used by the processor) and the dropdown entries; each of the five `CLAUDE.md` files has the presentation
    section; the two Phase 19 lines of the roadmap have their dated correction.
- **SC-026.** The guide's own test, copied from `specs/krate-demo-phase17/evidence/guide.test.mjs` into this phase, finds every hook, shape and file that the guide names. [FR-052]
- **SC-027.** CI, on the roadmap's pull request: the five legs of `native-plugins-windows` and the jobs `native-windows` and `orchestrator-windows` are green, each leg within 60 minutes; `ci.yml` job
  `build-windows` finds no presentation code in the nine published bundles. Status until then: PENDING-CI. [FR-049, FR-050]
- **SC-028.** `test-profile.test.mjs` of this phase: the wrapper seeds seven plugins, and a run that changes or removes any one of the seven files is red. [FR-009, FR-051]
- **SC-029.** vitest, scripted host and fake clock, no plugin, for the start preset: [FR-037]
  - the order of the calls is load, wait, capture with flush, wait, capture with flush, and nothing else before the first segment; two different captures end the run with `start_state_unsettled`, 0 recordings;
  - after each reset, in an attempt, after the run-time reads, in the cleanup, before a second validation and in a second host session, the wait and the flush come before the entry preset and the entry parameters;
  - each refusal by name, with 0 host starts: preset missing, preset outside the project (`..`, an absolute path, a link that leads out), no `.vstpreset`, a file of `dependsOn` missing or outside the project;
  - `foreign_class` from the host ends the run by that name, 0 recordings;
  - one changed byte in the preset, and one in a file of `dependsOn`, makes `run --resume` record the segment again; unchanged files keep it;
  - without the member the list of host calls equals the one of the phase base.
- **SC-030.** The flush, in two test programs that agents build. [FR-037, DS9]
  - `krate_demo_host_tests`, with a test double that finishes a job in the background and takes the result over in `process()` only: `state.capture` with `flush` has the result, without it does not; `flush` while processing runs changes
    nothing.
  - `Innexus_StartStateSettles` in `innexus_tests`, with the real processor and a WAV that the test writes to a temporary folder: after the load, the finished analysis and one call with zero samples, the state has the analysis data and the detected
    envelope. The same state applied to a new processor, with the same two steps, gives equal bytes. An envelope attack set after that keeps its value through the first block with samples. The control without the zero-sample call is part of the
    case: there the first block overwrites it.
- **SC-031.** vitest, no host, for each of the five plugins: [FR-038, FR-041, FR-043, FR-044]
  - the sidecar has exactly the numbers of parameters, pages and presets that the plan states; 0 presets without a description or a use case; 0 pages, or listed sections of the manual for a plugin without pages, without a feature;
  - Membrum: 70 families of 32 instances each and no per-pad parameter as a single entry, and Selected Pad is mapped with the opt-in; Gradus and Ruinae:
    every writable step parameter is in a family, their number is the one that the plan states, and no hidden playhead and no page switch is mapped;
  - the set of example files equals the set of action kinds that the committed catalog supports, plus `walkthrough.json`;
  - the compiled `walkthrough.json` has one or two segments, 15 to 45 s in total, and every item of FR-044, the plugin's own included.

- **SC-032.** vitest and `node --test`, on the invented plugin, for families and the opt-in: a family of several instances is listed once in the
  catalog with a default per instance and no instance as a single entry; a demo file that sets, ramps and conditions on an instance by its expanded
  ID validates and compiles as for a single parameter; an unknown instance is refused with the nearest names; one case for each refusal of FR-055
  and FR-056; a hidden parameter with the opt-in is in both views and can be set; a non-automatable one forgets all known values; without families and
  opt-in the outputs equal those of SC-012. SC-012's contract tests also accept the new members and refuse each malformed form. [FR-054, FR-055,
  FR-056, FR-057]
- **SC-033.** vitest, with a scripted host: the generator loads each preset and records the values of the `shownWhile` parameters; a value that
  differs with the state before the load is not recorded; without `shownWhile` no preset is loaded for it. The validator accepts an action on a
  conditional element after an entry preset or `load_preset` whose recorded value shows it, refuses it when the recorded value hides it or none is
  recorded, and forgets the values as FR-029 says; a ramp start after a preset is still read at run time; the catalog carries the values. The
  metadata test of lane M19 makes the recorded values again on the real plugin. [FR-029, FR-058]
- **SC-034.** `check-phase19.mjs`: either `evidence/vorago-ruling.md` holds the user's yes, quoted and dated, or the diff from the phase base is empty
  under `plugins/vorago/`, the lint baseline holds `vorago`, and E12 is deferred. [FR-059]
- **SC-035.** `check-phase19.mjs`: `evidence/base-check.md` has a row for each of Phases 25, 22 and 23; `tasks.md` has no dependency of a task of
  another plugin slice on a Vorago task, and each slice has its own closing task; no file that the phase commits under
  `specs/krate-demo-phase19/`, `apps/krate-demo/authoring/examples/`, `apps/krate-demo/tests/fixtures/` or a plugin's `demo/` holds an absolute path
  of a user folder or of a demo project. [FR-037, FR-060, FR-061]

---

## Lanes that need the user or the main loop

No agent runs a lane, and none is in a gate. The main loop runs the scripts one at a time, alone on the machine, one plugin at a time. Exit 0 is a pass, 1 a
failed check or an open judgement, 2 a failed precondition with nothing started. `evidence/lanes.md` has an entry for each. `records/` means `specs/krate-demo-phase19/evidence/records/`.

| Lane | Who | What the user does first | What is run | Record |
|---|---|---|---|---|
| B19, bundles and pluginval | main loop | Nothing. The script checks first that both install switches are OFF in both trees | For one plugin at a time: a capped build of its bundle ON and OFF and of `krate_demo_host`, the warning check, the bundle check, pluginval at strictness 5 on both bundles by path in a redirected profile, the listings before and after | `records/lane-b19-<p>/` (SC-020, SC-022 (b)) |
| A19, AddressSanitizer | main loop | Nothing | A capped build of the test programs in `build-asan`, install switches OFF, then the cases of SC-009 | `records/lane-a19/` |
| M19, metadata and onsets | main loop | Nothing. No window opens and nothing plays on a sound device | `lane-m19.mjs <data file>`, P18's lane M18 with two additions: it loads the run configuration's start preset first, with the wait and the flush of FR-037, and sets the parameters that `lane-data.json` names (Gradus's audition voice) before each note. For a start preset it also measures the settling time: captures with a flush after rising waits, until they equal the one after 60 s | `evidence/projects/<p>/records/`: `lane-m19/` and `onsets.json`, the committed snapshot (SC-015) |
| R19, smoke recordings | main loop on the user's desktop | **Unlocks the desktop, turns notifications off, leaves mouse and keyboard alone** for five short recordings. No voice files | `init`, `metadata`, `validate`, `run` for each plugin; then the main loop judges the frames | `records/lane-r19-<p>/`: hashes, logs, frames, `judgement.md` (SC-016) |
| S19, screenshots | main loop | Nothing. The images go to a scratch folder | A capped build of the five `<p>_tests` in both trees, then `tools/gen-screenshots.js` OFF, ON, OFF and the pixel comparison | `records/lane-s19/` (SC-021) |
| CI | **user** | Opens the one pull request of the roadmap | `demo-ci.yml`, `ci.yml` | Log lines in `compliance.md` (SC-027) |

- **Order.** Phase 18 closed; Phases 25, 22 and 23 built; the check of FR-061. Slice 0 in code. Then for each plugin (Vorago only after the yes of
  FR-059): code, B19, M19, sidecar corrections, R19. At the end A19, S19 and CI. A finding of M19 changes
  the sidecar, so M19's snapshot step runs again before R19.
- **One heavy job at a time:** builds with `-m:2`, gates with `--share 4`, clang-tidy with `-Jobs 4`.
- **The user need not unload a plugin** (DS10). If a build that installs becomes necessary, the main loop says which plugin, and waits until the user has unloaded it.
- **The source of Innexus's sound** in lanes M19 and R19 is made by the lane: a short WAV with a harmonic tone, written by a script into the project folder, and a `.vstpreset` that a hidden case of `innexus_tests` writes by naming that WAV to the real processor
  and saving its state at once, before the analysis is in it. So a finished analysis shows as a change of the captured state, which is what M19's measurement and `start_state_unsettled` look at. Neither file is in the repository,
  because the preset holds a path of this machine. The committed run configuration names both by their paths in the project, the WAV under `dependsOn`.
- **Media.** No recording enters the repository, and no record names a folder of the user.
- **Not needed:** an authoring trial, voice files, the CPU lane (`process()` of no plugin changes; the host's audio-thread work is checked by SC-014).

## Contracts

| Schema | Version | Change here | Writer | Reader | Where the version is checked |
|---|---|---|---|---|---|
| Presentation API wire (`urn:krate-demo:presentation:v1:*`) | 1.0 | none; the lock file stays equal. Text only (FR-052) | each plugin through the shared codec | demo host, probe | `negotiate_presentation_version` |
| Five new presentation schemas | `schemaRevision` 1 | new | each plugin through the helper | demo host, snapshot | the request guards; Phase 12's comparison with the live plugin |
| Sidecar, authoring view, snapshot (`urn:krate-demo:plugin-metadata:v1:*`) | 1 | optional members `shownWhile`, parameter families, the hidden opt-in (sidecar) and recorded preset values (snapshot) | the sidecar by hand, the snapshot by `krate-demo metadata` | generator, validator, engine | `src/metadata/sidecar.ts`, `snapshot.ts` |
| Catalog | 1 | optional element member `shownWhile`; parameter families; recorded preset values | `export-pack` | the LLM outside; the pack tests | the catalog's schema check |
| Run configuration (`urn:krate-demo:run-configuration:v1`) | 1 | optional member `startPreset` | by hand | engine, validator | `src/engine/run-configuration.ts` |
| Validation report | 1 | optional member that says a start preset is in use (FR-029) | validator | engine, the author | as today |
| Execution log | 1 | optional member with the hashes of the start preset and its `dependsOn` files (FR-037) | engine | `--resume`, status | `src/engine/execution-log.ts` |
| Demo file | 1 | **none**. `FORMAT.md` changes in text only: when a conditional element can be addressed, what a start preset does to the entry state and the known values (FR-031), families (FR-055) and preset values (FR-058) | the LLM outside | validator | unchanged |
| Host protocol | 1 | `state.capture` gains the optional parameter `flush` (FR-037). No method and no notification is added, so `host-protocol.lock.json` stays equal. Output parameters stay inside the host (FR-033) | application | host | `host.ready`; an older host refuses the parameter |
| `tools/lint-plugin-presentation-baseline.json` | none, a list | five names fewer | by hand, only shorter | the lint | the lint refuses unknown shapes and names |

The versions stay 1 because new optional members in closed schemas do not change what an old file means (P18 DS4). An old application refuses a file with the new member by name instead of ignoring it.

## Safety

- **Where plugins are loaded from.** Tests build the controller and the processor in process. Lanes and CI load bundles from a build tree by an absolute path. Never from a system VST3 folder.
- **Installing.** No build of this phase installs anything (DS10). Lanes B19 and A19 read both install switches first and refuse otherwise, and compare the listings of the system folders afterwards.
- **Settings.** Every presentation case redirects the settings folder and seeds the update state; every run of a test program goes through the wrapper of FR-051. The remembered zoom is only ever the seeded one.
- **Files written.** Tests write to a temporary folder. Demo projects of the lanes lie in `F:/tmp/krate-demo-phase19/<p>/`. Preset browsers open in tests on temporary preset folders (FR-009) and never load, save or delete a preset.
- **Reading files.** The API never opens a file. Innexus reads only the sample that the project's own start preset names. The paths of the run configuration must stay inside the project (FR-037, SC-029).
- **Stopping.** The host ends its notes (panic) before it stops the process, and the application ends a host that does not answer, as in Phase 5. Gradus and Ruinae also get the notes of a held arpeggio ended that way, because the panic releases the input notes.
- **Never:** simulated mouse or keyboard input, a shown window in a gate, a native dialog, a write to ProgramData, a system plug-in folder or the user's settings, a plugin bundle built by an agent.
- **Coordinates.** Parts of a view (FR-019) and scroll offsets stay inside the plugin and its tests. No coordinate is in the API, the sidecar, the catalog, the demo file or the host protocol.
- **Network and AI.** The application opens no connection. No model call, speech service or MCP server is added.

## Edge cases

| Case | Behaviour |
|---|---|
| Action on an element whose condition does not hold | The validator refuses it with `element_unavailable` and names the parameter and its values. At run time the plugin answers `element_not_shown` (FR-020, FR-029) |
| The same after a preset was loaded, after an instant set of a parameter that cannot be automated, or in a project with a start preset | Refused as unknown; the hint says to set the parameter first (DS3, FR-029). After a factory preset the recorded values are known (FR-058) |
| Ramp on an untouched parameter in a project with a start preset | Accepted; its start is read from the plugin at run time (FR-029) |
| Action on an element whose tab is not selected | `element_unavailable`, as today, also when the view does not exist (FR-020) |
| `highlight` on an entry of Ruinae's modulation source dropdown | `unsupported_action`; the dropdown itself can be highlighted (FR-022) |
| A preset or an automation switches a container while one of its elements is highlighted | The highlight ends with an event. No pointer to the old view is left (FR-017) |
| A request arrives during a 120 ms fade | It waits for the end of the fade within its `timeoutMs` (FR-018) |
| The editor closes during a fade, a slide or a scroll | The operation ends with `editor_closed` |
| `scroll_to` on an element that is in no scroll container | Not offered in that element's action list, so it is refused as `unsupported_action` |
| A person scrolls, or changes a page, during a recording | Reported by the next drain. The user is asked to leave the mouse alone (lane R19) |
| Two popups wanted at once | The second closes the first; one is open at most (FR-021) |
| Two editor windows of one controller | The one opened last is served, as in P17 |
| Unknown element, parameter, preset or pattern in a demo file | The validator refuses, with the nearest names (Phase 7) |
| Ramp on a parameter that cannot be automated | Refused (Q15); an instant set is allowed |
| `set_parameter` on one of Ruinae's page switches | Impossible: a hidden parameter is in the catalog only by opt-in, and page switches are never mapped (FR-056) |
| Gradus with the audition voice off | A silent take: `audio_invalid`. The hint and the examples prevent it |
| Innexus without a start preset | A silent take: `audio_invalid` |
| The sample is gone | Listed in `dependsOn`: refused by name before the plugin starts. Not listed: a silent take, `audio_invalid` |
| The sample was replaced | Listed: the recordings are stale (FR-037). Not listed: not noticed |
| `settleMs` shorter than the analysis | Refused as `start_state_unsettled` when the analysis ends within twice that time. Longer than that, it would land in the take; so lane M19 measures the time, and `settleMs` is at least three times it |
| Start preset missing, outside the project or for another plugin | Refused before recording (FR-037) |
| A sidecar condition that the plugin no longer follows | SC-007 is red |
| Snapshot older than the plugin, or a changed schema | Phase 6's drift report and Phase 12's comparison refuse it |
| A plugin with no output event list and no active extra buses | Runs (FR-034) |
| Plugin crash or hang during a replay; notes left on after an abort | Contained by the demo host, which is a process of its own (Phase 5) |
| Recorder not running; voice file missing or of the wrong length | Phase 9 refuses the first. The second cannot occur: this phase uses no voice files |
| Contract version that a plugin does not know | Refused at negotiation |
| OFF build in the demo host | `kNoInterface`; the catalog then lists no element |

## Existing repo pieces

| File | Reuse or change |
|---|---|
| `plugins/shared/src/presentation/helper/` | Change: `presentation_element_table.cpp:103` (served types), `presentation_element_table.h:49` (where a tab's place comes from), `presentation_provider.cpp:1060-1120`, :1154 (scroll, not shown), `presentation_editor_adapter.h:27-46` (popups by name, part of a view), the binding code |
| `plugins/shared/src/presentation/presentation_contract.h`, the codec, `vst3/` | Reuse, unchanged; `ScrollFraction` is there already (:281) |
| `plugins/shared/tests/test_presentation_helper.cpp` | Change: the made-up shapes of FR-023 |
| `plugins/shared/src/ui/adsr_expanded_overlay.h:44-46` | Reuse: `open`, `close`, `isOpen` |
| `tests/test_helpers/presentation_conformance_run.h:85-125`, `_sweep.h`, `_threading.h:89-112` | Change: the condition hook, the list of page switches. `scroll.in_view` exists already (:242) |
| `tests/test_helpers/presentation_conformance_probe.h`, `scoped_settings_dir.h` | Reuse |
| `apps/krate-demo/fixture-plugin/src/fixture_controller.cpp:216-246`, :730-739 | Reuse as the model of a scroll area; the fixture stays independent of the helper |
| `plugins/seraphis/src/controller/presentation_*`, `src/ui/presentation_adapter.*`, `CMakeLists.txt:63`, `tests/CMakeLists.txt:194` | Models for the five plugins |
| `plugins/{vorago,gradus,innexus,membrum,ruinae}/src/controller/controller.{h,cpp}`, `CMakeLists.txt`, `tests/CMakeLists.txt` | Change only inside `#if KRATE_PRESENTATION_API` or its CMake twin |
| `plugins/gradus/src/ui/detail_strip.h:75`, `lane_tab_bar.h`, `piano_roll_view_logic.h:41-51` | Reuse, unchanged |
| `plugins/ruinae/src/controller/cached_view_registry.h` | Model for following a view's lifetime |
| `plugins/ruinae/src/controller/controller_settings.cpp`, `controller.cpp:881-949`, `controller_presets.cpp:170` | Reuse: drawer, envelope overlay, arp browser |
| `plugins/membrum/src/controller/controller.cpp:87-88`, :912-950, :1228-1285 | Reuse: the two browsers and the overlay |
| `plugins/shared/src/ui/preset_overlays.h` | Reuse: browsers by index in a frame |
| `apps/krate-demo/contracts/plugin-metadata/{sidecar,authoring-view}.schema.json`, `contracts/catalog/catalog.schema.json` | Change: `shownWhile`, beside `coveredElements` (authoring view :41, sidecar :52) and the element member `coveredWhileExpanded` (catalog :82) |
| `apps/krate-demo/src/metadata/{sidecar,generate,presentation-check,diff}.ts`, `src/authoring/{catalog,complete}.ts` | Change: copy, check and list the member |
| `apps/krate-demo/src/metadata/{join,drift,types}.ts`, `generate.ts` | Change: families, the hidden opt-in, recorded preset values (section H) |
| `apps/krate-demo/src/validator/{presentation-state,presentation-walk,rules,tables}.ts` | Change: the condition in `visibleIn`; today the walk knows tabs and panels only (`presentation-state.ts:41`, :140) |
| `apps/krate-demo/src/validator/{timeline,gate,host-profile}.ts`, `src/cli/validate.ts`, `src/engine/{compile,narration-plan}.ts` | Change: the known values with a start preset (FR-029). `resolveSegment` has four callers: `semantic.ts:38`, `compile.ts:357`, `narration-plan.ts:45`, `segment.ts:405` |
| `apps/krate-demo/contracts/execution/run-configuration.schema.json`, `src/engine/run-configuration.ts`, `src/engine/{run,segment,cleanup,execution-log}.ts`, `src/host/adapter.ts` | Change: `startPreset`: the baseline (`segment.ts:339-347`, `adapter.ts:254`, :368), the reset (`segment.ts:703-713`, `cleanup.ts:162`, `run.ts:333`), `--resume` (`run.ts:549-553`) |
| `apps/krate-demo/contracts/host-protocol/state-capture.schema.json`, `host/src/host_methods.cpp:544-556`, `process_loop.cpp:839-869` | Change: the parameter `flush` |
| `plugins/innexus/src/processor/processor.cpp:514-515`, :2318-2369 | Reuse, unchanged: the analysis is taken over at the start of a `process()` call, also of one with zero samples |
| `apps/krate-demo/host/src/process_loop.cpp:609` | Change: the output parameter list and its way to the UI thread |
| `apps/krate-demo/authoring/{FORMAT,AUTHORING}.md` | Change (FR-031) |
| `specs/krate-demo-phase18/evidence/lane-m18.mjs`, `lane-common.mjs` | Models for lane M19. M18 itself stays: it knows no start preset and sets no parameter, so Innexus and Gradus would be measured as silent |
| `specs/krate-demo-phase17/evidence/{test-profile,off-tree,lane-b17-build,lane-a17-asan}.mjs`, `guide.test.mjs` | Models |
| `tools/lint-plugin-presentation-baseline.json` | Change: from seven names to two |
| `tools/gen-screenshots.js`, `tools/check-presentation-absent.js`, `tools/check-build-warnings.js`, `tools/compare-block-rate-fingerprints.js` | Reuse, unchanged |
| `.github/workflows/demo-ci.yml`, `tools/hooks/guard-ci-gates.js`, `.gitattributes` | Change (FR-036, FR-050) |

## New components

Names are proposals; the plan may change them.

| File | Purpose |
|---|---|
| `plugins/<p>/src/controller/presentation_schema.*`, `presentation_parameter_texts.h`, `plugins/<p>/src/ui/presentation_adapter.*` | Table, texts and adapter of each plugin (FR-001) |
| `plugins/<p>/tests/unit/presentation/` | The conformance case with its hooks, and the plugin's own cases |
| `plugins/<p>/tests/data/presentation-schema.r1.txt` | The committed listing (FR-005) |
| `tests/test_helpers/presentation_test_session.h` | The shared session of the five plugins (DS11), with the temporary preset folders (FR-009) |
| `plugins/innexus/tests/unit/processor/start_state_test.cpp` | `Innexus_StartStateSettles` (SC-030) and the hidden case that writes the start preset for the lanes |
| `plugins/<p>/demo/metadata.json` | The sidecar |
| `apps/krate-demo/authoring/examples/<p>/` | Examples and the smoke demo file |
| `apps/krate-demo/tests/fixtures/demo-files/<p>/`, `tests/host-real/metadata-<p>.test.ts` | Snapshot and its test |
| `specs/krate-demo-phase19/evidence/` | `lanes.md`, the scripts for B19, A19, M19, R19 and S19, `off-tree.mjs`, `test-profile.mjs`, `unchanged-outputs.mjs`, `check-phase19.mjs`, their tests, `exceptions.md`, the identifier and sidecar reviews |
| `specs/krate-demo-phase19/evidence/projects/<p>/` | `acceptance-<p>.json`, `run-configuration.json`, `lane-data.json`, `manual.html` and `records/`. One folder per plugin, because the lane writes its records beside the data file |

## Review notes

For the challenge step. Each point is decided above; these are the places where a decision could be wrong.

1. **DS8 changes the demo host although no roadmap line asks for it.** Without it the five recordings are valid, but an arpeggiator is shown with markers that stand still. It is an exception in the sense of roadmap
   :1805, found by reading. The host change stays inside the host.
2. **DS3 refuses an unknown value.** A warning would be milder. An example with a warning is refused by `export-pack` anyway, and a run that fails costs minutes.
3. **The condition is written by hand in the sidecar and tested against the live plugin** (SC-007). It could come from the plugin instead, but that would need contract 1.1.
4. **Ruinae's sidecar is large.** Its catalog must fit into a chat together with the format text and the manual (1140 lines). The plan measures the size of the pack; when it is too large, texts become shorter, and parameters are not left out.
5. **FR-018 lets a request wait for a fade.** The alternative, refusing it, would make a file that is correct fail by chance.
6. **SC-020 runs pluginval on OFF bundles too,** although SC-019 shows that they did not change. The roadmap names pluginval in its outcome.
7. **DS12 adds runner time:** five legs instead of one longer job. They run only on the one pull request and on `main`.
8. **The host cannot know that a plugin has finished its background work.** FR-037 compares two captures and relies on a measured time with a factor of three. A question to the plugin would need a new interface in the published processor, which this
   phase must not touch.
9. **A start preset makes every parameter unknown,** also those it leaves at their defaults. The alternative, a start preset that must leave all parameters at their defaults, is not possible for Innexus: the finished analysis itself sets five of them (DS9).
10. **Two elements for one view (FR-011).** The alternative, one top-level element whose lane is only in a hint, would let the validator accept a file that the plugin refuses, against S4.

**Resolved in the challenge round.** All issues of the first challenge round are applied; none was rejected. Two suggestions were met in another way:
- SC-015 no longer cites FR-038. SC-031 checks the content of the sidecars.
- "A sample that is gone" becomes a refusal by name only for files listed in `dependsOn`, because the application cannot read a plugin's preset.
