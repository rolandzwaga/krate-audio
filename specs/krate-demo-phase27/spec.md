# Feature Specification: Krate Demo Phase 27: Every Editor Window on Its Own

**Spec slug:** `krate-demo-phase27`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 27 (:2005-2050), cited below as "R"; edges :2070, :2094-2101.
**Plan sections read:** none. This phase is a roadmap addition of 2026-12-27. The Plan Coverage Matrix has no row for it, and the plan
(`specs/ai_vst_demo_production_system_plan.md`) says nothing about it.
**Depends on:** Phase 17 (the shared presentation helper and its probe, "P17") and Phase 18 ("P18"). P18 must be closed first, because its lanes are valid only
for the plugins as they were built (FR-061). Phases 19 and 20 ("P19", "P20") come after this phase.
**External tools:** none. Facts about the VST3 SDK and VSTGUI cite the vendored source.
**Platforms:** Windows, macOS and Linux (R, "This phase changes the published plugins"). The ruling "Windows only" does not reach this phase. Agents build and
test on Windows only. The other two systems are PENDING-CI on the one roadmap pull request.
**Status:** DRAFT, clarified. Specification only, no implementation.
**Date:** 2026-12-27. Verified against `feat/krate-demo` at `bc8af0d2f`. Line numbers are of that commit; the build finds code by name (FR-062).

---

## Overview

The VST3 interface lets a host open two editor windows of one plugin instance. No DAW is known to do it today: the one confirmed case is Steinberg's test host,
`editorhost --secondWindow` (looked up on 2026-12-28). The user keeps the support on purpose, so that the plugins are ready for a host that does. Both windows share one controller. A controller that keeps one pointer to "the" view, one listener or
one timer drives the window that opened last, freezes the other one, or uses what the other one has already freed.

The two crashes and the preset browser are already fixed (commits `1dc43ed35` and `089fc1c0c`). Still open: in Iterum, Disrumpo, Ruinae, Innexus, Gradus, Membrum
and Vorago the displays of one window freeze after the other one closes, and some buttons act on the wrong window.

This phase fixes the whole class, once, for every plugin:

1. **A strategy**: what exists once per controller, what exists once per window, what is never shared between instances (section "The strategy").
2. **One shared solution** in `plugins/shared/`. A plugin declares its views and says what each shows. It writes no bookkeeping.
3. **Nine plugins on it**: seven move, Seraphis and Profundum are brought to the final form.
4. **A shared probe** in every plugin's tests: two windows, either one closed first, and two instances.
5. **Lint rules** that find the class in source text, in CI and in the commit gate, with an empty baseline at the end.
6. **A check with two real windows** of each plugin, run once as a lane of the main loop (FR-068).

A user with one window open sees no difference.

## Scope and non-goals

**In scope:** the controllers, sub-controllers and views of the nine plugins, `plugins/shared/`, their tests, one new lint, one new rule of an existing lint, the
documents that describe the rule, the two-window check program (FR-068), and editor bugs of another class that are found here (FR-067).

**Not in this phase:**
- A new feature, or a change in the look of an editor (R, "Does NOT").
- A change of the Presentation API: contract, schemas, listings and elements stay (R). Code behind `KRATE_PRESENTATION_API` changes only where a name it uses has moved.
- A parameter, a state byte, a preset, a `process()` change, or an `editor.uidesc` change. **This spec names no `editor.uidesc` change, so the diff of all nine is empty.**
- A release of any plugin. The user bumped the versions of all nine on 2026-12-28; a later fix of this phase goes under that version while it is unreleased.
- Per-window code of P19 and P20. They build on the result.
- The two window rules of the presentation helper: the editor opened last is served, and opening a second one closes the menus of the first
  (`plugins/seraphis/CLAUDE.md`, "Presentation API"; `specs/krate-demo-phase19/spec.md:754`).
- A fix of an editor bug of another class that needs a change this phase forbids. It is written down in `compliance.md`, and the user decides (FR-067).

## Clarifications

### Session 2026-12-27

The answers below are the main loop's recommended answers, taken under the user's blanket approval of 2026-12-25 ("assume I use all your recommended answers"). They are
not specific rulings; the user can still overrule each one. The phase itself is a specific user ruling of 2026-12-27: all seven plugins, a generic solution shared
across plugins and instances, and lint rules that detect this type of bug where possible.

- Q1: Which page, tab or slot does a second window start on? -> A: a second or reopened window starts on the page, tab or slot chosen last in any window. With one window nothing changes. [FR-013, FR-026, FR-030, SC-005]
- Q2: Does copy and paste of lane steps work between two windows of one instance? -> A: yes, one lane clipboard per plugin instance. Ruinae empties it when its last window closes, Gradus keeps it, both as today with one window. Confirmed by the user on 2026-12-28. [FR-022, FR-024, SC-005]
- Q3: When a tab that is a hidden parameter changes in one window, does the other change too? -> A: both windows follow it, as today. No parameter code changes. [FR-014, FR-060, SC-008, SC-018]
- Q4: Does each Seraphis window keep its own morph slot? -> A: yes, and an edit goes to the slot its window shows. The present test that expects the same slot in both windows is changed. [FR-030, FR-049, SC-005]
- Q5: What happens to an editor bug found here that has nothing to do with two windows? -> A: it is fixed in this phase, failing test first, with an `Unreleased` changelog entry. A fix that needs a change this phase forbids (parameters, state, `process()`, `editor.uidesc`, the look) is written down and the user decides. [FR-067, FR-057, SC-019]
- Q6: Is there also a check with two real windows? -> B: an automatic check. A small test program opens two real windows of one instance of each plugin from the build folder, closes them in both orders, and checks that nothing crashes and that the remaining window still redraws. Nothing is installed. It is a lane of the main loop with its own success criterion; it needs the user's screen for a few minutes, so the main loop asks before it starts. What exists is looked at first and reused (the SDK's hosting classes, `krate_demo_host`, the editor test helpers); the program is a development tool for Windows and is never published. This differs from the scan's recommendation (a manual checklist for the user), because the user wants autonomous work and it is not known whether their host can open two windows of one instance. [FR-068, FR-069, SC-020]

## Terms

- **Window:** one open `VSTGUI::VST3Editor`. **Instance:** one plugin in the host, with one processor and one controller.
- **Staying window:** the one still open after the other has closed.
- **First open / last close:** the moments when the number of windows of a controller goes from 0 to 1 and from 1 to 0.
- **Live view:** a view that shows a parameter, state, processor data or session state, whether VSTGUI binds it or the controller drives it.
- **The seven:** Iterum, Disrumpo, Ruinae, Innexus, Gradus, Membrum, Vorago.

---

## The strategy

This section is binding for every FR below. It is what R :2023-2025 asks to be decided before any plugin changes.

### S1. One owner and one lifetime for each kind of thing

| Kind | Exists | Owner | Lives |
|---|---|---|---|
| Parameters and their values | once per controller | the SDK's parameter container | initialize to terminate |
| Component state and mirrors of it (for example `cachedVoiceRoutes_`, `speedCurveData_`, `slotMirror_`, `shapeShadowStorage_`) | once per controller | controller | initialize to terminate |
| Data that arrives from the processor (FIFOs, cached frames, pending meters, dirty flags) and its transport state | once per controller | controller | initialize to terminate; **reset only at first open or last close, exactly where one window resets it today** |
| The message "an editor is open" to the processor | once per controller | shared solution, counted | sent at first open and at last close |
| The preset manager, the update checker, MIDI learn, stateless bridges (Disrumpo's `crossoverDragBridge_`) | once per controller | controller | initialize to terminate |
| Parameter logic that is no display (Disrumpo's `NodeSelectionController`) | once per controller | shared solution | first open to last close |
| The copy/paste clipboard of the lanes | once per controller (DS4) | controller | as today for one window |
| The tick that refreshes the windows | one timer per controller, serving every window | shared solution | first open to last close |
| View pointers | once per window | shared solution | until the view is deleted or the window closes, whichever is first |
| Overlays, popups, browsers, dialogs | once per window | the window's frame | the window |
| Listeners and parameter watchers that act on views | once per window | shared solution | the window |
| Timers that move one window's views (the drawer animation of Ruinae) | once per window | the window's set | the window |
| Selection and other session state of the interface: page, tab, selected lane, selected slot, drawer, the envelope shown in an overlay | once per window (R :2024) | the window's set | the window; its start value is DS3 (FR-013) |
| Anything mutable that two instances could both reach | **never** (`static` or global) | none | none, except the exceptions of FR-046 |

### S2. The rules that follow

1. **Never "the" editor.** Code that acts because of a click acts on the window of the control that was clicked. Code that acts because of a parameter, a state or data
   acts on **every** window.
2. **Data is taken once and given to all.** What a tick consumes (`viewDirtyFlags_`, `pendingMeters_`) is consumed once, and the same value goes to every window in that tick.
3. **A pointer dies with its view.** A `UIViewSwitchContainer` deletes and rebuilds views while the window stays open, so clearing at window close is not enough.
4. **Closing one window touches only that window.** Whatever is per controller is released at last close.
5. **A window that opens late shows the present:** parameters, state and selections at once, and the data from the processor at its first tick. It never waits for the next change.
6. **Two valid patterns, no third:** a slot in the window's set, or a look-up in the window's own frame at the moment of use (as `preset_overlays.h` does). A cached pointer in the controller is neither.

### S3. What an instance may share with another

Nothing that can change. A process holds several instances of one plugin, and static data in the module is common to all of them. The allowed shapes are constants, view
creator objects, and the registered exceptions of FR-046, each with its reason in the source.

---

## Decisions this spec makes (DS)

- **DS1. The shared solution is built from what is there.** `PerEditorViews` (`plugins/shared/src/ui/per_editor_views.h`) stays the store of one set per window. Ruinae's
  `CachedViewRegistry` (`plugins/ruinae/src/controller/cached_view_registry.h`), which nulls a pointer when its view is deleted, becomes a shared part of it. New are the
  counted open and close, the tick, the owned watchers and the guard over all frames.
- **DS2. The plugin declares, the shared solution keeps the books.** In a plugin's controller remain: a struct of slots with their selection values, the functions that fill
  it, and the functions that show something in one window. No plugin file contains a clear list, a `stopPolling`, a first/last count or a timer for the tick.
- **DS3. Selection is per window (R :2024). A window starts with the selection last chosen in any window of that controller.** That is what one window does today: Vorago's `activePage_`,
  Profundum's `activePage_` and `activeTab_`, and Seraphis' `selectedSlot_` live in the controller and outlast the window
  (`plugins/vorago/src/controller/controller.h:169`, `plugins/profundum/src/controller/controller.h:458-459`, `plugins/seraphis/src/controller/controller.h:500`). Selections
  that start anew today (Gradus' lane, both drawers) still start anew. So the controller keeps one "last chosen" value for each remembered selection, which only a new window reads (FR-013).
  An ON build of Profundum still starts every editor on MAIN / SECTIONS.
- **DS4. The clipboard stays once per controller.** Copy in one window and paste in the other works, and both windows show the paste entry as available. Ruinae clears it at close today
  (`controller.cpp:766`); it clears at last close. Gradus keeps it.
- **DS5. What is a parameter is common.** Disrumpo's band tabs, modulation panel, expanded bands and selected node, Membrum's selected pad and UI mode (Simple / Advanced), and Ruinae's main tabs and view switches are
  parameters. Both windows follow them, also when a panel makes both windows change size (FR-014).
- **DS6. One tick timer per controller**, as Profundum has it (`editorSyncTimer_`, `controller.h:454`). Each plugin keeps its present interval. A view that owns a timer of its own (`CloudView`, `EcosystemView`,
  `PadGridView`, `UpdateBannerView`) keeps it: view and timer are per window already.
- **DS7. The probe compares with a single window.** The expected picture is not written down by hand. It is what one window shows after the same events. That also proves
  that single-window behaviour is unchanged.
- **DS8. A new lint, and one new rule in the present editor lint.** The source-text rules go to `tools/lint-plugin-editor-windows.js`. "The tests call the probe" becomes rule 9 of
  `tools/lint-plugin-editor-baseline.js`, next to its rules 4, 7 and 8 of the same kind.
- **DS9. The names in this spec are proposals.** The plan may choose others. The behaviour is not a proposal.

---

## Functional requirements

### A. The shared solution

All in `plugins/shared/src/ui/`, C++20 and VSTGUI only, UI thread only, no platform code.

- **FR-001. One set per window.** A plugin declares a struct of slots. The shared solution makes one per window at the first call that names the window. That call comes before
  `didOpen`: VSTGUI builds the views in `enableEditing`, and calls `didOpen` after it (`extern/vst3sdk/vstgui4/vstgui/plugin-bindings/vst3editor.cpp:1330`, :1365). [R :2026-2028; S1]
- **FR-002. Slots that empty themselves.** A slot holds a view pointer, single or in an array, and is null from the moment VSTGUI deletes the view. Assigning a new view forgets the old one, so
  the late deletion of an outgoing template leaves the new pointer alone. A slot also holds an interface that a view implements (`IArpLane`, nine in Gradus). There is no fixed number of slots. [S2.3; `cached_view_registry.h`]
- **FR-003. Open and close.** The controller forwards `didOpen` and `willClose` in one line each; in Seraphis, Profundum and Vorago `willClose` closes the preset browser of that window in a line of its own before it (`base-check.md` Q1). The shared solution then: at first open runs the plugin's first-open function, starts the tick
  and creates the per-controller parameter logic; at every open runs the plugin's function for that window and shows the present state; at every close runs the plugin's function for that window while its views still exist, releases that
  window's watchers and listeners, and forgets the set; at last close stops the tick, releases the parameter logic and runs the plugin's last-close function. [S1, S2.4, S2.5]
- **FR-004. Unpaired calls.** `willClose` without `didOpen`, twice, or for an unknown editor changes nothing for other windows and never makes the count negative. `terminate()` with windows still
  open releases everything, as `tests/test_helpers/terminate_with_editor_open_probe.h` checks today. A set made for an editor whose `open` failed (`vst3editor.cpp:1330-1335`: no `didOpen`, no `willClose`) holds only null slots, is not a window, and is
  replaced by a fresh one, with default selection, when an editor with the same address appears. A null editor is a key like any other, as headless tests use it. [S2.4]
- **FR-005. The tick.** One timer while at least one window is open. Each tick calls the plugin's per-controller function once, then the per-window function for each window. A window that closes or
  opens another during a tick is allowed. A test can call the tick without a run loop, because `Timer::create` answers null in a bare Linux test. [S1, S2.2]
- **FR-006. Watchers.** One shared kind replaces the visibility classes of Iterum and Disrumpo that hold `VST3Editor**`, `SpectrumDisplay**` or `SweepIndicator**`: it watches one parameter for
  one window and calls a function with that window's set. It is owned by the set, stops listening before its window's views go, and ignores an update that was already queued. When it is destroyed, no dependent and no reference is left.
  Today Iterum and Disrumpo assign `new X(...)` to an `IPtr` (`plugins/iterum/src/controller/controller.cpp:888-948`, `plugins/disrumpo/src/controller/controller.cpp:1143-1272`), and `IPtr::operator=(I*)` adds a reference
  (`extern/vst3sdk/pluginterfaces/base/smartpointer.h`), so each opening leaks one object. When a second window replaces a watcher that was never deactivated, the old one stays registered for good. [S1, S2.4]
- **FR-007. Control listeners.** A listener that the controller puts on a control is owned by that window's set and is taken off when the control is deleted, as `WatchedControl`
  (`plugins/shared/src/ui/watched_control.h`) does for sub-controllers. [S1]
- **FR-008. The invalidation guard** covers every open window. It replaces the three private copies (`plugins/iterum/src/controller/controller.h:268`, `plugins/disrumpo/src/controller/controller.h:526`,
  `plugins/ruinae/src/controller/controller.h:496`), which hide only the frame of `activeEditor_`. A window that opens or closes while the guard is active ends visible or closed, never hidden. [S2.1]
- **FR-009. The update banner.** The shared solution keeps the banner of each window and starts and stops its polling. `createSharedEditorView` and the rules of root `CLAUDE.md` for it stay valid in what they ask for: every editor has the check, and its banner is polled while it is open. Who calls the polling changes (plan PC6), and the bullet in `CLAUDE.md` with it. An update that is
  found appears in every window at the next poll of its banner, and a dismissal in one window hides the banner of every other window at that banner's next poll. The poll interval stays 500 ms. A one-line test seam in `UpdateBannerView` runs one poll, because `onPollTimer` is private and a test has no run loop. [S1]
- **FR-010. The window of a control.** A click handler gets the window's set from the editor that VSTGUI passed when the control or its sub-controller was made (`createCustomView`, `verifyView`, `createSubController`). For a control that was made without an editor, one shared function finds the set
  from the control's frame. A click that belongs to no window of this controller does nothing. The frame alone is not enough: `CView::getFrame()` is null until the view is attached (`extern/vst3sdk/vstgui4/vstgui/lib/cview.cpp:452`, :1137), and in a headless test it never is. [S2.1]
- **FR-011. Newest window.** `newest()` and `newestEditor()` keep their meaning, because the presentation code of Profundum and Seraphis uses them. They are for presentation code and test seams only; lint rule W6 holds that. [R "Does NOT"]
- **FR-012. Its own tests** in `shared_tests`, tag `[editor-windows]`: each FR above, both close orders, three windows, a view that is deleted and rebuilt while the window stays open, an outgoing view that is deleted after its successor was assigned (the order of an animated template switch), a window closed from inside a tick, and open/close 200 times with no dependent left
  (`UpdateHandler::countDependencies`, `extern/vst3sdk/base/source/updatehandler.h:115`). [R :2026]
- **FR-013. Start value of a remembered selection.** A second or reopened window starts on the page, tab or slot chosen last in any window of that controller. A pick in one window moves no other window. With one window nothing
  changes: what is remembered today over close and reopen still is, and what starts anew today (Gradus' lane, both drawers) still does (DS3). [R :2024; Q1]
- **FR-014. A tab that is a parameter is common.** Where a page, tab or view switch is a registered parameter, hidden or not (DS5), both windows follow a change made in either, as today. No parameter code changes: registration,
  parameter ids and the binding of these controls stay. FR-013 and the per-window selection of S1 do not apply to them. [Q3]

### B. The seven plugins

For every plugin: each cached view, listener, watcher and per-window value named here moves into the window's set; `activeEditor_`, `updateBannerView_` and every clear list in `willClose` disappear; and the
probe of section D is green. The lists are not the limit: the rules of S2 hold for everything in the plugin.

**Defect ids.** Each thing that is wrong today has an id (IT-1 and so on). The brackets after it say what shows it red on the unfixed code: `probe` (cases of FR-041 and FR-044) or a named case of SC-005. FR-047 and SC-002 use these ids. A line without an id is a requirement, not a defect.

- **FR-020. Iterum** (`plugins/iterum/src/controller/controller.cpp`: `didOpen` :849, `willClose` :1048).
  - The eight visibility watchers and the tap editor bridge (`controller.h:193-240`) become per window.
  - **IT-1** [probe]: any close deactivates and drops all of them (:1057-1088). The controls of the staying window are no longer shown and hidden.
  - **IT-2** [probe]: the watchers look at `&activeEditor_` (:888-948), so while two windows are open only the one opened last follows. A parameter that the tap editor shows, and `syncAllViews`, must reach every window.
  - **IT-3** [probe, FR-044]: `tapEditor()` (:1178) searches `activeEditor_`. Reset (:1167) in window 1 works on the tap editor of window 2, and does nothing after any window has closed. The tap editor is found in the window concerned.
  - **IT-4** [`Iterum_ClosedWindowsLeaveNoWatcher`]: the leak of FR-006.
- **FR-021. Disrumpo** (`didOpen` :1125, `willClose` :1387).
  - **DI-1** [probe]: every close sets `editorClosing_` (`controller.h:336`, `controller.cpp:1390`), stops the editor timer and nulls `activeEditor_`; :1593 and :1629 then drop all data for the staying window. The flag rejects processor data only when no window is open.
  - **DI-2** [probe]: the views and watchers below exist once. A second window replaces them, and any close drops them.
  - `spectrumDisplay_`, `sweepIndicator_`, `morphPads_`, `dynamicNodeSelectors_` and the band, expand, bias, band count, crossover, spectrum mode, modulation panel and sweep watchers (`controller.h:310-316`, :401-461, :491) become per window.
  - The meters, modulation sliders and spectrum of every window get the data of one tick. `pendingMeters_` is taken once (:1361, :1378).
  - **DI-3** [`Disrumpo_SecondWindowKeepsTheData`]: opening a second window resets the data state (`spectrumDataAvailable_`, `pendingMeters_`, `lastMeterTick_`, :1126-1131). It must not, and it must not restart the analysis of the first. The Tier 3 fallback state ends at last close.
  - **DI-4** [`Disrumpo_ClosedWindowsLeaveNoWatcher`]: the leak of FR-006.
  - `NodeSelectionController` exists once per band while a window is open (S1). Two of them would write the same parameters twice.
  - The parameter of the modulation panel opens the panel and asks for the new size in every window (DS5).
- **FR-022. Ruinae** (`didOpen` :470, `willClose` :749).
  - The about 60 cached views (`controller.h:339-600`) become slots, and `CachedViewRegistry` goes to the shared solution.
  - **RU-1** [probe]: a second window overwrites every pointer, so the first one freezes at once. Closing the second one clears all of them and stops the timer (:749-765), and the first one never follows again.
  - **RU-2** [probe, FR-044]: the envelope overlay is made only when none exists (`if (frame && !adsrExpandedOverlay_)`, :516), so Expand in window 2 opens the overlay in window 1. Each window has its own, and which envelope it shows (`expandedEnvType_`, `adsrExpandedEnv_`) is per window.
  - **RU-3** [probe, FR-044]: there is one drawer state and one animation, so the settings button of window 1 moves the drawer of window 2. Each window has its own drawer, animation and trails (`settingsDrawerOpen_`, `settingsAnimTimer_`, `laneTrailStates_`, `lastPolledSteps_`, `lastSkipCodes_`).
  - **RU-4** [probe, FR-044]: the pattern buttons and the pattern menu in `valueChanged`, and copy and paste of a lane (`controller_arp.cpp:93-145`), act on the views of the window opened last. They act on those of their own window.
  - **RU-5** [`Ruinae_EditorStateMessages`]: every open sends `EditorState` 1, and the close of the newest sends 0 while another window is open. The processor then stops publishing the skipped arp steps
    (`plugins/ruinae/src/processor/processor.cpp:586`). It gets 1 at first open and 0 at last close. The processor does not change.
  - The clipboard is one per controller (DS4). After a copy the paste entry is enabled in every window and in one that opens later. The clipboard is cleared at last close; today it is cleared when the newest window closes (:766).
  - Voice routes that arrive by message reach the modulation grid of every window. The gesture guards (`suppressModMatrixSync_`, `openGridGestureId_`) stay correct when window 1 drags and window 2 follows.
- **FR-023. Innexus** (`createCustomView` :947, `didOpen` :1091, `willClose` :1156).
  - The display views, the sample label, container and drop overlay, the envelope display and its overlay, and the six knob containers (`controller.h:224-284`) become per window.
  - **IN-1** [probe]: a second window overwrites the pointers of the display views. Any close nulls all of them, stops the timer and resets the data state (:1156-1207).
  - **IN-2** [probe]: the six containers are looked up only while the pointer is null (`controller_view_sync.cpp:150`, :196, :243, :297, :321), so a second window's containers are never shown or hidden.
  - **IN-3** [probe, FR-044]: the envelope overlay is made only when none exists (`if (!adsrExpandedOverlay_)`, :1130), so Expand in window 2 opens it in window 1.
  - **IN-4** [not shown red; see the reason]: any close removes `sampleDropOverlay_`, the overlay of the window opened last (:1173-1178), so when the first window closes, the second one loses file drop. Reason: the removal asks `getFrame()`, which is null in a headless editor (FR-010), so the
    unfixed code does not reach it in a test. `Innexus_DropTargetPerWindow` proves the fixed form.
  - `sharedDisplay_`, `dataExchangeActive_`, `fallbackTickCounter_`, `lastProcessedFrameCounter_` and `staleTickCount_` are data state, advanced once per tick. The first three are reset at last close, as today; the last
    two are reset at no open and no close, as today (S1, DS7). [corrected after the base check, `base-check.md` part 1: main loop, 2026-12-28, under the user's blanket approval of 2026-12-25; the user may overrule]
  - `modInstanceCounter_`, which numbers the two modulator sub-controllers, counts per window.
- **FR-024. Gradus** (`didOpen` :355, `willClose` :385).
  - The nine lanes, `ringDisplay_`, `ringDataBridge_`, `detailStrip_`, the contextual knobs and labels, `pinFlagStrip_`, `pianoRollView_` and `markovEditor_` (`controller.h:174-285`) become per window. The present `SpeedCurveViews` set joins them.
  - **GR-1** [probe]: a second window overwrites every one of these pointers (`constructArpLanes()`, :361), so the first one freezes at once.
  - **GR-2** [probe]: any close stops `viewSyncTimer_` and nulls every lane and view, whichever window closes (:385-432). The staying window freezes.
  - **GR-3** [probe, FR-044]: copy and paste of a lane read and paint the lanes of the window opened last (`controller_arp.cpp:88-136`), and only that window gets the paste entry enabled.
  - The clipboard is one per controller (DS4). After a copy the paste entry is enabled in every window and in one that opens later. Gradus never clears it.
  - `viewDirtyFlags_` is read once per tick and given to every window.
  - Lane building (`controller_verify_view.cpp:693-705`, :870-906, :995) wires the views of the window being built, not of the newest one.
- **FR-025. Membrum** (`createCustomView` :716, `verifyView` :961, `didOpen` :1194, `willClose` :1313).
  - `padGridView_`, `kitMetersView_`, the labels, both envelope displays, the morph pad and its controls, the Output Bus selector, the size knob and label, and the two inline browsers become per window. `viewWillDelete` in the controller goes away with the slots.
  - **ME-1** [probe]: a second window overwrites these pointers, so the first one freezes at once.
  - **ME-2** [probe]: `willClose` ignores its editor argument (:1313). Any close stops `pollTimer_`, nulls every pointer and ends the context-only dimming, so the staying window freezes.
  - **ME-3** [probe, FR-044]: the filter envelope overlay is made only when none exists (:1259), so the Expand button (:912-921) of window 2 opens the one of window 1. Each window has its own.
  - **ME-4** [`Membrum_RefreshFromAnotherThread`]: any close drops the queued refreshes and forgets the UI thread (:1334-1335). With `activeEditor_` null, a refresh that another thread asks for is then applied on that thread while a window is open (`controller_view_sync.cpp:81-95`).
  - The context-only dimming, `setContextParamDependency`, `uiThreadId_` and `pendingViewRefresh_` last until last close. A refresh asked for from another thread is queued while any window is open.
  - The meters and pad glow of one tick reach every window. The countdown of the preset status text runs once per tick, and the text shows in every window.
- **FR-026. Vorago** (`didOpen` :324, `willClose` :352).
  - `ecosystemView_`, `gravityKnob_` and `gravityLabel_` (`controller.h:161-166`) become per window; `registerGravityViews` gets the window from the sub-controller, which already has its editor (`plugins/vorago/src/ui/panel_sub_controller.h`).
  - **VO-1** [probe]: a second window overwrites these pointers, so Gravity in the first one no longer follows the anchor mode.
  - **VO-2** [probe]: any close removes the dependent on the anchor mode (:355), and Gravity no longer follows it in the staying window. The mode is watched while any window is open.
  - The page is per window (DS3); a new window starts on the page chosen last (FR-013). The controller's interface set stays as it is.

### C. Seraphis, Profundum and the shared views

- **FR-030. Seraphis and Profundum** take the final form where theirs differs: slots instead of raw pointers in `EditorViews`, no `stopPolling`, no `forget`, no count of their own (`editorOpenCount_`; `stopEditorSyncTimer`). The page, tab and selected slot become per window (DS3); a new window starts on the ones chosen last (FR-013).
  The Seraphis gate message still goes out only at first open and last close. A gesture in one window survives the close of the other. [R :2029-2030]
  - **The slot of Seraphis changes on purpose.** Today a slot picked in one window shows in both (`setSelectedSlot`, `plugins/seraphis/src/controller/controller.cpp:595-608`), and a test asserts it. R :2024 puts selection once per window, so that rule is superseded: the other window keeps its slot. The test edit is in FR-049.
  - Each edit message carries the slot of the window of its control (today `owner_->selectedSlot()`, `plugins/seraphis/src/ui/edit_sub_controller.cpp:160`, :173, :190). The slot message (kind 6) still goes out once per pick. The processor does not change: it only ends a blend with that message and keeps the number for a test (`processor.cpp:4123-4126`).
- **FR-031. No static in the pickers.** `OscillatorTypeSelector` and `LfoShapeSelector` keep `static inline ... sOpenInstance_` (`plugins/shared/src/ui/oscillator_type_selector.h:1037`, `lfo_shape_selector.h:944`), so opening a picker in one Ruinae instance closes the
  picker of another. "Only one open at a time" becomes a rule inside one frame. [R :2024-2025; S3]
- **FR-032. The parts already right stay:** the preset overlays, the zoom, Disrumpo's keyboard handlers and drag bridge, and the sub-controllers that VSTGUI makes per window. They move into the shared form only where a lint rule asks for it.

### D. The probe

- **FR-040. One shared probe** in `tests/test_helpers/editor_windows_probe.h`, proposed name `Krate::TestSupport::checkEditorWindows(hooks)`. It is headless and portable, and models its editor on `ProbeEditor` in `tests/test_helpers/preset_browser_probe.h`. A plugin gives hooks:
  how to make a controller, two different component states, how to deliver processor data and in which steps, how to tick, how to describe a custom view as text, which of its views show processor data, its window-local actions, and named exclusions with a reason. [R :2031-2033]
- **FR-059. The probe builds every page.** The frame of a headless editor has no platform window: `CFrame::open` returns before it attaches anything (`extern/vst3sdk/vstgui4/vstgui/lib/cframe.cpp:206-209`). So a `UIViewSwitchContainer` stays **empty** and does not follow its control
  (`extern/vst3sdk/vstgui4/vstgui/uidescription/uiviewswitchcontainer.cpp:166-172`), and two empty pages would compare as equal. The `editor.uidesc` files have 19 of them: Ruinae 10, Disrumpo 6, Iterum, Gradus and Membrum 1 each. The other four plugins have none; pages that a plugin shows and hides itself are changed through its hooks.
  - The probe finds every such container, also inside a page it has just built, and steps it through **all** its templates with `setCurrentViewIndex`, in both windows and in the references, as `plugins/iterum/tests/unit/vst/editor_panels_test.cpp` does.
  - The index always agrees with the value of the control that rules the container, by the rule of `UIDescriptionViewSwitchController::valueChanged` (same file). When an event or a state load changes that value, the probe steps the container too.
  - The events of FR-041 run on every page. Each page of each container is visited once; the combinations of all containers are not.
  - A container that is empty at a comparison is the finding `page_not_built`.
- **FR-041. Case 1, two windows.** For each order (first window closes first, second window closes first, neither closes). The same events also go to the **reference**: a second controller that only ever has **one** window.
  1. Open two windows. Run the events with both open. Both windows equal the reference.
  2. Close one. Run the events again. The staying window equals the reference.
  3. **The events, and when to compare.** Every registered writable parameter goes to another value; then a state load; then each delivery of processor data; then each page. After **each** of these: tick, flush the queued updates, compare: 0 differences. After that the parameters go back to their first values, tick, flush, compare again.
     A comparison made only at the first values does not count, because a display that froze at its opening value passes it.
  4. Open a second window again. It equals the one window of a **second reference**: a controller that had the same events with one window, and whose window is closed and opened again at this moment. What starts anew in a new window (drawers, trails, Gradus' lane) is right in both by this definition, and no view is excluded for it.
     Compare at once, before any tick, everything except the views that show processor data. Then deliver the same processor data to both, tick once, and compare everything (S2.5). The second delivery is needed because a first open resets that data in the reference (S1).
  5. Close all, open one. It equals the second reference.

  A lane copy is not an event of this case, because Ruinae's clipboard ends at last close; SC-005 tests it by name.
- **FR-042. What is compared.** For each view in tree order: class, rectangle, visibility, alpha, mouse enabled, value and range, text, tooltip, menu entries, and for custom views the plugin's description. The tree includes the overlays in the frame. A finding names the window, the event, the path of the view and both values.
- **FR-043. Nothing passes empty.** This holds for each view **instance**, by its path in the tree, not for each class.
  - Every instance of a custom view class, every control with a tag, and every view that FR-020 to FR-026 and FR-030 name (untagged labels too: the hooks give their paths) must change at least once in the **reference** run, at a comparison where a value is moved. One that does not is the finding `view_never_moved`.
  - The only way out is the exclusion list. An entry has the form `<path>: shows only <what>`, and it is allowed only for a view that shows no parameter, state, processor data or session state: a logo, the version label, a button with a fixed face. **A live view is never excluded**; when no event moves one, the plugin's hooks get an event that does.
  - Every custom view class has a description. The test prints the checked and the excluded instances.
- **FR-044. Window-local actions.** For each action that a plugin lists (expand, drawer, page that is no parameter (FR-014), lane, reset, paste, picker), performed in window 1 with window 2 open and the other way round: the effect is in the window of the control, and in the other window only what a parameter or common data changes. Sending the edits to the host happens once.
- **FR-045. Case 2, two instances.** Two controllers with one window each. Every event on instance 1 leaves the snapshot of instance 2 unchanged. A popup open in one stays open when one opens in the other. Closing the window or terminating instance 1 leaves instance 2 following its own events. [R :2032-2033]
- **FR-047. Red first.** Before a plugin of the seven is changed, its probe case and its named cases run against its unfixed code. **Every defect id of that plugin is red there**, by the probe or by the named case that its brackets give, and the probe itself has at least one finding in every plugin. Only test files and a tick seam
  (`...ForTest`, one line that calls the present tick) may have been added. The output is kept. An id that a headless test cannot show red is named with its reason in `compliance.md`; today that is IN-4 only. A plugin whose probe is green on unfixed code has a probe that is too weak, and is not changed until it is red. [R :2041]
- **FR-048. The probe finds planted defects.** `shared_tests` runs it on a small made-up controller with one defect at a time: (1) a single view pointer; (2) a watcher replaced by the second window; (3) a timer stopped by any close; (4) data given to one window only; (5) an overlay made only once; (6) a click that
  acts on the newest window; (7) a static shared by two instances; (8) a view that never moves; (9) a view frozen at its opening value; (10) a page container that stays empty. Each gives its own finding, and the version without defects gives none.
- **FR-049. In every plugin.** `<Plugin>_EditorWindows` and `<Plugin>_TwoInstances` in the nine test programs, tag `[editor-windows]`. They are too large for the nightly Valgrind run, which starts the `[lifecycle]` cases of nine programs one after another at 50 to 80 times native cost, in one step of 60 minutes (`.github/workflows/valgrind-nightly.yml`).
  So a third case, `<Plugin>_EditorWindowsShort`, tags `[editor-windows][lifecycle]`, does both close orders with one state load, one delivery of processor data, one tick and the first page only. The full cases run under AddressSanitizer every night with the full suites (`sanitizers-nightly.yml`). No workflow changes.
  - The present two-window cases of Profundum and Seraphis (`editor_windows_test.cpp`), Disrumpo and Gradus keep their assertions, **with one exception:** `Seraphis_SlotBarShowsTheSelectedSlot` (`plugins/seraphis/tests/unit/controller/editor_windows_test.cpp:198-205`) asserts "a slot picked in one window shows in both".
    Superseded by R :2024 (FR-030), its last lines become: the other window keeps its slot, one slot message goes out, and a window opened after that starts on the slot chosen last. The edit is recorded in `evidence/test-edits.md` with the old and the new lines.

### E. The lints

- **FR-050. `tools/lint-plugin-editor-windows.js`**, Node.js, no dependency, walks every directory below `plugins/` with a `CMakeLists.txt`. A new plugin is checked from its first push. [R :2034-2037]
  **UI code**, for W3 and W5, is exactly these folders with their subfolders: `plugins/<p>/src/{controller,ui,update}` and `plugins/shared/src/{ui,display,midi,platform,preset,update}`. W1, W2 and W4 look at the controller classes in `plugins/<p>/src/controller`, W6 at all of `plugins/<p>/src` and `plugins/shared/src`.

  | Rule | Finds |
  |---|---|
  | W1 | A raw pointer to a view, an editor or a frame, single or in a container, as a member of a controller class. View classes are found from the source: whatever derives from a VSTGUI view, and an interface that such a class implements |
  | W2 | A timer, a control listener or a parameter watcher as a member of a controller class, outside the shared solution |
  | W3 | A pointer to a pointer to an editor or view, anywhere in UI code |
  | W4 | In `didOpen` or `willClose`: an assignment to a member, a clear, stop or reset of a member, or an editor argument that is unnamed or cast to `void` |
  | W5 | A `static` or namespace-scope variable in UI code that is not constant, or that is a constant pointer or handle to an object that can change |
  | W6 | `newest()` or `newestEditor()` outside a `KRATE_PRESENTATION_API` block and outside a `...ForTest` function |

- **FR-046. Exceptions** carry `editor-window-ok: <reason>` on the line or the line above. A marker without a reason, and one that no rule needs, are violations. These are all the statics that can change in the folders of W5 today, apart from the two of FR-031, and they are expected to stay:

  | Below `plugins/shared/src/` | What it is | Why it may be common to all instances |
  |---|---|---|
  | `ui/editor_zoom_store.cpp:25`, :30 | the in-memory flag and the map of zoom steps | test mode only; the zoom is per computer |
  | `ui/x11_frame_lifecycle.cpp:23` | the open X11 frames of the module | the X11 connection is one per module |
  | `ui/host_run_loop_bridge.cpp:118` | the bridge to the host's run loop (Linux) | VSTGUI takes one run loop per module |
  | `display/shared_display_bridge.cpp:11` | finds a processor by instance number | the look-up table itself |
  | `preset/preset_manager.cpp:96` | counter of state request ids | the ids must differ in the whole process |
  | `update/libcurl_fetch.cpp:72`, :73 | libcurl, loaded once (Linux) | a library is loaded once per process |

  Every further marker is listed with its reason in `compliance.md`.
- **FR-051. Baseline.** `tools/lint-plugin-editor-windows-baseline.json` starts with today's hits, only shrinks (an unlisted hit fails, and so does an entry without a hit), and is **empty** when the phase closes. [R :2042]
- **FR-052. Self-test.** `--self-test` makes a fixture plugin and plants one defect per rule, in the shapes that this repo really had (for W1 also an array and an interface pointer; for W5 `static inline` in a class). Each is found by its rule alone. The clean fixture and the allowed shapes give nothing.
- **FR-053. Rule 9 of `lint-plugin-editor-baseline.js`:** a registered test of the plugin calls `checkEditorWindows(`, with a case in its self-test. From this phase on no plugin is without it.
- **FR-054. Wiring.** Both forms of the new lint run in `ci.yml`, job `generated-artifacts`, and in `tools/hooks/guard-ci-gates.js`; `lint-gate-mirrors-ci.js` checks that the two agree.
- **FR-055. What no lint can see**, stated in the header of the lint and in the `vst-guide` skill. The probe covers each:

  | Blind spot | Covered by |
  |---|---|
  | A view captured by a lambda or a callback | FR-041, and AddressSanitizer (SC-009) |
  | The wrong window chosen at run time, through correct-looking code | FR-044 |
  | An overlay or listener made only when none exists | FR-041 |
  | Data consumed by the first window that asks | FR-041 step 1 |
  | A gate or count that any close resets, outside `willClose` | FR-041 step 2 |
  | State shared through an object that both windows hold | FR-041, FR-045 |
  | A static inside vendored code | FR-045 |
  | A static outside the folders of W5: the audio, state and preset code of a plugin, and `plugins/shared/src/{parameters,processor,presentation}` (in `presentation/`: seven test counters of the ON build, `helper/presentation_test_seams.cpp:17-47`) | FR-045 |

### F. Documents

- **FR-056. Root `CLAUDE.md`**, the bullet "And per-window views" (:155): the strategy in short, the shared solution by name, the probe and the lint. **The `vst-guide` skill:** `THREAD-SAFETY.md` ("Integration in Controller", "willClose() Order of Operations") and Pitfall 11 of `PITFALLS.md` teach today what
  this phase removes: `activeEditor_`, single watcher members and three-point clearing. They are replaced by the final form with one worked example. The leaf `CLAUDE.md` files are corrected where a sentence becomes untrue (Seraphis "Teardown discipline", Profundum "Sync timer"). [R :2038]
- **FR-057. Changelogs.** Every fix of this phase is listed under `[Unreleased]` in the `CHANGELOG.md` of its plugin, in words for the user: what froze or acted in the wrong window, and that it is fixed. A leak or a risk of a crash counts as a fix. A fix in `plugins/shared` is listed in every plugin that it reaches.
  A plugin gets no entry only when nothing was fixed in it, and `compliance.md` says so. The fixes of FR-067 are listed the same way. In `version.json` only the version changes (user, 2026-12-28), and the changelog names it. [R :2046]
- **FR-058. For Phases 19 and 20.** `evidence/moved-names.md` lists every member and function that this phase removed or renamed and that the specs, plans or tasks of P19 and P20 name (for example `specs/krate-demo-phase20/plan.md:585`), with its replacement. Their own base checks read it.

### G. Nothing else moved

- **FR-060. Empty diffs.** From the phase base to the end, the diff is empty for these paths, where they exist. [R :2044-2046]
  - Each plugin: `resources/` (with `editor.uidesc` and the presets), `src/processor/`, `src/engine/`, `src/dsp/`, `src/voice_pool/`, `src/parameters/`, `src/state/`, `src/state_codec.h`, `src/preset/`, `src/plugin_ids.h`, `version.json` (apart from the version, user 2026-12-28) and `images/`.
  - Shared: `dsp/`, `plugins/shared/src/{processor,parameters,midi,preset}`, apart from the one marker comment of FR-046 in `preset_manager.cpp`; and `plugins/shared/src/presentation/`, apart from renames that `moved-names.md` lists.

  The controller registers the same parameters, writes the same controller state and implements the same interfaces, and the processor writes the same component state (FR-065).
- **FR-061. Order.** No code of this phase is written, and no build is started for it, before Phase 18 is recorded as closed. The probe, the lint and their tests are code too. Phase 18's builds are valid only until "something changes under `plugins/`, `dsp/`, `cmake/`, `extern/`, `apps/krate-demo/host/` or in `CMakeLists.txt`,
  or another build replaces a binary" (`specs/krate-demo-phase18/evidence/lanes.md:98`). The phase base is taken after that. [R :2050]
- **FR-062. First task.** It checks the names and facts of this spec against the phase base, and records the differences in `evidence/base-check.md`. One that contradicts an FR goes to the user before code is written.
- **FR-063. Build order.** The state fingerprint cases (FR-065); shared solution with its tests; probe with its planted defects; the seven red runs (FR-047) and the lint with its first baseline; then one plugin at a time or in file-disjoint lanes; then Seraphis and Profundum; then documents and the two-window check program (FR-068); then the lanes. Each plugin is a commit of its own that leaves everything green.
- **FR-064. Every run has a profile of its own.** Every start of a plugin's code in this phase goes through `specs/krate-demo-phase27/evidence/test-profile.mjs`: each gate, each red run, each single case, `tools/gen-screenshots.js`, and pluginval. Opening an editor starts the update check (`checkForUpdate(false)`; it runs when the last check is older than 24 h,
  `plugins/shared/src/update/update_checker.cpp:36-45`), and most older editor cases do not redirect the settings folder. The script is Phase 17's wrapper (`specs/krate-demo-phase17/evidence/test-profile.mjs`), which seeds Profundum and Seraphis only, with **all nine** plugins seeded and its root in `F:/tmp/krate-demo-phase27`.
  It redirects `APPDATA`, `LOCALAPPDATA` and `USERPROFILE`, and it is red when a seeded file changed, because then an update check ran.
- **FR-065. State fingerprint.** A hidden case `<Plugin>_StateFingerprint` in each of the nine test programs writes to a file: every registered parameter in order (id, title, units, step count, flags, default), and the bytes of `Controller::getState` and of `Processor::getState`, for the default state and for one factory preset. These cases are the first
  commit of the phase and touch test files only. That commit is the **comparison base**: the lane script checks that `plugins/*/src`, `plugins/shared/src` and `dsp/` are the same there as at the phase base. Lane S27 compares the files of both ends byte for byte. [R :2044]

### H. Editor bugs of another class

- **FR-067. Fixed here, red first.** An editor bug found in this phase that has nothing to do with two windows is fixed in this phase. A test that fails on the unfixed code is written and run first, its red line is kept
  (`evidence/red/`), the same test is green after the fix, and the fix is listed under `[Unreleased]` in the changelog of each plugin that it reaches (FR-057). A fix that needs a change this phase forbids (a parameter, a state byte,
  `process()`, `editor.uidesc`, the look, or any other path of FR-060) is **not made**: the bug is written down in `compliance.md` with what the fix would need, and the user decides. No rule of FR-060 is relaxed for such a fix. [Q5]

### I. The check with two real windows

- **FR-068. The program.** A small test program opens two **real** (shown, native) editor windows of one instance of a plugin, loaded by path from the published bundle in the build folder. It runs each of the nine plugins in both close orders
  (first window closes first, second window closes first): open both; change something both editors show and see both redraw; close one; change it again and see that **the remaining window still redraws** (its picture after the change differs
  from its picture before it); close the other; end the process normally. It is red for a crash, a hang (a time limit), a window that does not open, a bundle that does not load, a window that does not redraw, or a run that was left out:
  a pass is 18 of 18 runs, never a skip. It simulates no mouse or keyboard. It installs nothing and writes nothing to a system plug-in folder, `ProgramData` or the user's settings; it runs inside the profile of FR-064. [Q6]
- **FR-069. A development tool.** The program is for Windows only and is never published: it is in no plugin bundle, installer, release or site, and is not built by default for macOS or Linux. Before it is written, what exists is looked at
  and reused where it fits: the SDK's hosting classes (`extern/vst3sdk/public.sdk/source/vst/hosting/`, the `editorhost` sample), `krate_demo_host` (`apps/krate-demo/host/`) and the editor test helpers (`tests/test_helpers/`). The plan records
  what was looked at, what is reused and why the rest is not. FR-060 and FR-061 apply to it. [Q6]

---

## Success criteria

Test names are proposals. Catch2 cases run through `node tools/run-gate.js` in `build/windows-x64-release`, inside the profile of FR-064. An agent runs everything that is not named as a lane or as CI, and builds test programs only, never a bundle.

- **SC-001. The probe is green in nine plugins.** `<Plugin>_EditorWindows` and `<Plugin>_TwoInstances` in `plugin_tests`, `disrumpo_tests`, `ruinae_tests`, `innexus_tests`, `gradus_tests`, `membrum_tests`, `vorago_tests`, `seraphis_tests` and `profundum_tests`: 0 findings, in all three orders. [R :2041; FR-041 to FR-045, FR-049]
- **SC-002. Red on unfixed code.** `evidence/red/<plugin>.txt` for each of the seven: the command, the commit, and **a red line for every defect id of that plugin** in FR-020 to FR-026, from the probe or from the named case that the id gives. At least one line per plugin is a finding of the probe. An id without a red line is named with its reason in `compliance.md` (FR-047; today IN-4 only).
  The same cases are green after the fix with no assertion, hook or exclusion loosened in between (the diff of the probe files is recorded). [R :2041; FR-047]
- **SC-003. The probe is not blind.** `Shared_EditorWindowsProbe_FindsPlantedDefects` in `shared_tests`: each of the 10 defects of FR-048 gives its own finding, and 0 findings without a defect. In all nine plugins `view_never_moved` and `page_not_built` are 0. No excluded instance is a live view; the list that the test prints is copied into `compliance.md` with the reasons. [FR-043, FR-048, FR-059]
- **SC-004. The shared solution.** `shared_tests`, tag `[editor-windows]`: a case for each of FR-001 to FR-011. One case opens and closes 200 times with up to three windows, in an order drawn from a **fixed seed**; seed and step number are printed on a red. After the last close 0 dependents of the controller's parameters are left and 0 watcher objects live.
  After every step the solution wants a tick exactly when a window is open. On Windows and macOS the timer object exists exactly then too; in a bare Linux test there is never one (FR-005), so it is not checked there. [FR-012]
- **SC-005. What the picture does not show.** These named cases are green. [FR-008, FR-009, FR-021 to FR-025, FR-030, FR-031, DS3, DS4]

  | Case | For | Exact result |
  |---|---|---|
  | `Shared_UpdateBannersInEveryWindow` | FR-009 | An `UpdateChecker` with its own `fetchJson` (no network) finds an update. After the next poll of each banner both show it. After a dismissal in window 1, the next poll of the other banner hides it |
  | `Shared_BulkLoadGuardCoversEveryWindow` | FR-008 | Both frames are hidden during the load and visible after it. A window opened or closed in between ends visible or closed |
  | `Shared_PickerStaysOpenInAnotherInstance` | FR-031 | For both selectors: a popup open in instance 1 stays open when one opens in instance 2. In one frame the first one closes |
  | `Iterum_ClosedWindowsLeaveNoWatcher`, `Disrumpo_ClosedWindowsLeaveNoWatcher` | IT-4, DI-4 | After 10 rounds of opening two windows and closing both, each watched parameter has as many dependents as before the first |
  | `Disrumpo_SecondWindowKeepsTheData` | DI-3 | Meter data that arrived before window 2 opens is in the meters of window 1 after the next tick, and its spectrum analysis goes on |
  | `Disrumpo_NodeChangeWritesOnce` | FR-021 | With two windows a node change writes each parameter once |
  | `Disrumpo_ModPanelInEveryWindow` | FR-021, DS5 | One change of the parameter shows the panel in both windows, and each editor asks its own host window for the new size |
  | `Ruinae_EditorStateMessages` | RU-5 | Open A, open B, close A, close B sends exactly `1, 0`. The same when B closes first |
  | `Ruinae_GridDragIsOneGesture` | FR-022 | An amount drag of n steps in window 1 gives the host one `beginEdit`, n `performEdit`, one `endEdit`. After the drag the grid of window 2 shows the last value |
  | `Innexus_DropTargetPerWindow` | IN-4 | The drop overlay of each window returns a drop target of its own (`getDropTarget()` called directly), and still does after the other window has closed, in both orders |
  | `Membrum_RefreshFromAnotherThread` | ME-4 | After one of two windows closed, a refresh asked for from a second thread changes no view on that thread. The next tick applies it in the staying window |
  | `Seraphis_GateMessages` | FR-030 | Open A, open B, close A, close B sends exactly `on, off` |
  | `Seraphis_GestureOutlivesTheOtherWindow` | FR-030 | A gesture begun in A, with B closed in the middle, sends its later values and its end once |
  | `Vorago_`, `Profundum_`, `Seraphis_LastChosenSelection` | FR-026, FR-030, DS3 | A pick (page; page and tab; slot) in window 1 leaves window 2 as it is. A window opened after that starts on the pick. In an ON build Profundum starts on MAIN / SECTIONS instead |
  | `Gradus_`, `Ruinae_ClipboardAcrossWindows` | DS4 | After a copy in window 1 the paste entry is enabled in both, and a paste in window 2 writes the copied values there. The clipboard survives the close of one window. After the last close it is empty in Ruinae and kept in Gradus |
  | `Gradus_`, `Ruinae_`, `Seraphis_NewWindowStartsAnew` | DS3 | With another lane chosen, or the drawer open, in window 1, a new window starts on the first lane, or with its drawer closed |
- **SC-006. The lint.** `node tools/lint-plugin-editor-windows.js` and `--self-test` exit 0, and `tools/lint-plugin-editor-windows-baseline.json` holds no entry. The self-test finds every planted defect by its own rule. The markers in the tree are those of FR-046 and those listed in `compliance.md`. [R :2042; FR-050 to FR-052]
- **SC-007. The lints run.** `node tools/lint-plugin-editor-baseline.js` with rule 9, its `--self-test`, and `node tools/lint-gate-mirrors-ci.js` exit 0. In CI: `ci.yml`, job `generated-artifacts`. PENDING-CI. [FR-053, FR-054]
- **SC-008. Nothing else moved.** [R :2044; FR-060]
  - `git diff --stat <phase base>` over the paths of FR-060 is empty, for all nine plugins and `dsp/`.
  - These cases are green: `<Plugin>_PresetStatePaths`, `<Plugin>_ProcessAllocatesNothing`, `<Plugin>_EditorZoom`, `<Plugin>_PresetBrowserPerEditor`, the lifecycle cases, and `approval_tests`, with `git diff` of the approval references empty.
  - Lane S27: the file of `<Plugin>_StateFingerprint` (FR-065) from the comparison base and from the end of the phase is byte-equal, for all nine plugins.
  - The per-push filter of the nine programs, `approval_tests` and `shared_tests` is green, for the cases that the change reaches.
- **SC-009. Memory safety.** Lane A27: the cases tagged `[editor-windows]`, `[lifecycle]`, `[preset-browser]`, `[preset browser]`, `[zoom]` or `[ui]`, each without `[.]`, `[long]` and the timing tags, of all ten test programs (the nine and `shared_tests`) under AddressSanitizer: 0 reports. [R :2043]
  - Both spellings are real tags: the nine `<Plugin>_PresetBrowserPerEditor` cases carry `[preset-browser]`, and older Ruinae cases `[preset browser]`.
  - The record lists the selected case names. The script is red when one of the ten programs selects no case, or when `<Plugin>_EditorWindows`, `<Plugin>_EditorWindowsShort`, `<Plugin>_TwoInstances`, `<Plugin>_PresetBrowserPerEditor` or `<Plugin>_EditorZoom` of any plugin is missing from the shard logs.
  - The run is made with `KRATE_PRESENTATION_API=OFF`, because that is the published code. The ON code of Profundum and Seraphis has SC-012.
- **SC-010. pluginval.** Lane P27: `tools/pluginval.exe --strictness-level 5` exits 0 on each of the nine **published** bundles, by path from the OFF tree. The script reads `KRATE_PRESENTATION_API`, `VSTWORK_COPY_TO_VST3_FOLDER` and `VSTWORK_INSTALL_PRESETS` back as OFF, and `tools/check-presentation-absent.js` exits 0 on the nine bundles.
  The listings of the system VST3 folders and of `ProgramData\Krate Audio` are the same before and after. [R :2045]
- **SC-011. Screenshots.** Lane S27: the images of `tools/gen-screenshots.js` for each plugin, made from the comparison base, from the end of the phase and from the base again. It passes only when both base renders are byte-equal and the end render equals them in every pixel, tolerance 0. When the two base renders differ, the result is `NO RESULT` and the lane runs again, as in Phase 13's lane U13.
  `plugins/<p>/images/` is untouched. [R :2045]
- **SC-012. Presentation code still works.** In the ON tree `build/krate-demo-probes`, with the profile of FR-064: the `[presentation]` cases of `profundum_tests`, `seraphis_tests`, `krate_demo_fixture_tests` and `shared_tests` are green, no assertion is changed, and both `presentation-schema.r1.txt` files are byte-equal to the base. `SC-001` and the SC-005 cases of these two plugins are also green in that tree. [R "Does NOT"; FR-011]
- **SC-013. Warnings and lints.** 0 compiler warnings (`tools/check-build-warnings.js`), clang-tidy clean on the changed files. These exit 0 and no baseline grows: `lint-odr.js`, `lint-option-menu-popup.js`, `lint-plugin-state-paths.js`, `lint-presentation-api-guard.js`, `lint-plugin-presentation.js`, `lint-audio-thread-allocations.js`,
  `lint-allocation-probes.js`, `lint-apple-globals.js`, `wrap-test-unity.js --check`, `lint-serial-test-runs.js`, `lint-test-scope.js`.
- **SC-014. macOS and Linux.** On the roadmap's pull request, `ci.yml`: `build-macos`, `test-macos`, `build-linux` and `test-linux` green with SC-001, SC-003 and SC-004 in their logs, and the Windows jobs too. After the merge, the first nightly runs of `sanitizers-nightly.yml` and `valgrind-nightly.yml` are green. PENDING-CI. [R :2019-2020]
- **SC-015. Documents.** `node --test` over `evidence/check-phase27.mjs`: `CLAUDE.md` and the `vst-guide` files name the shared solution, the probe and the lint, and hold no example with `activeEditor_`; the blind spots of FR-055 are in the lint header and in the skill; each changelog has an entry under `[Unreleased]` for every defect id of its plugin that was fixed, or a line in `compliance.md` that nothing was fixed in it, and one for every fix of FR-067 that reaches it; no `version.json` differs from the base; each name in
  `moved-names.md` exists in P19 or P20 and its replacement exists in the source. [R :2038, :2046; FR-056 to FR-058, FR-067]
- **SC-016. Run time.** Lane S27 runs each `<Plugin>_EditorWindows` and `<Plugin>_TwoInstances` case alone, in Release, on the idle machine, and records its time: at most 5 s each, and at most 20 s for the four cases of Disrumpo (user ruling, 2026-12-28: their time is the plugin's and VSTGUI's own work). A longer one is split by close order until each part is under it; no event, page or view is dropped for it. This is a recorded reading, not an assertion in a test. [FR-049; SC-014]
- **SC-017. No run touched the user's settings.** Every gate, red run and lane of this phase was started through the wrapper of FR-064: its command is in the record, and no record ends with `GATE RED settings`. [FR-064]
- **SC-018. A parameter tab is common.** With two windows, a change of the tab in one shows the same tab in the other: Ruinae's main tabs and view switches, Disrumpo's band tabs and modulation panel, and Membrum's Simple / Advanced.
  The cases `Ruinae_`, `Disrumpo_` and `Membrum_ParameterTabsInBothWindows` are green, in both directions. [FR-014]
- **SC-019. Other editor bugs.** `compliance.md` lists every editor bug of another class that was found, or says that none was. Each has either its red line, the green of the same test and its changelog entry, or the forbidden change its fix
  would need, marked as waiting for the user. [FR-067]
- **SC-020. Two real windows.** Lane W27: the program of FR-068 exits 0 with 18 of 18 runs passed (nine plugins, two close orders), on the nine published bundles of the OFF tree. The record names each run, its bundle path and its result. The run is a lane of the main loop: the main loop asks the user before it starts, and the script does not start without a yes (exit 2 otherwise).
  The listings of the system VST3 folders and of `ProgramData\Krate Audio` are the same before and after, and no file of the program is in a bundle. [FR-068, FR-069]

---

## Lanes that need the user or the main loop

No agent runs one of these, and none is in a gate. The main loop runs the scripts one at a time and alone on the machine. Exit 0 is a pass, 1 a failed check, 2 a missing precondition with nothing started. Each has an entry in `evidence/lanes.md`. `records/` means `specs/krate-demo-phase27/evidence/records/`.

| Lane | Who | What the user does first | What is run | Record |
|---|---|---|---|---|
| A27, AddressSanitizer | main loop | Nothing | The script configures `build-asan` with `ENABLE_ASAN` ON and the three switches OFF, and reads all four back. (`KRATE_PRESENTATION_API` is ON there today; Phase 17's lane A17 sets it again by itself.) Then a capped build of the ten test programs (configuration `Release`, which carries `/Zi` under `ENABLE_ASAN`, root `CMakeLists.txt:176-180`; a Visual Studio tree of this repo has no `RelWithDebInfo`) and the cases of SC-009 through the profile and `run-gate.js` | `records/lane-a27/` (SC-009) |
| P27, bundles and pluginval | main loop | Nothing: nothing is installed, so no plugin need be unloaded | The script configures the **OFF tree** `F:/tmp/krate-demo-phase27/off`, as Phase 17's lane B17 did, and reads the three switches back. The listings, a capped build of the nine published bundles, `check-presentation-absent.js`, pluginval on each by path through the profile, the listings again | `records/lane-p27/` (SC-010) |
| W27, two real windows | main loop, after asking the user | Says yes to the run and leaves the screen free for a few minutes | The script builds the program of FR-068 and runs it on the nine published bundles of P27's OFF tree, by path, through the profile, with the listings before and after | `records/lane-w27/` (SC-020) |
| S27, comparison with the base | main loop | Nothing. The images go to a scratch folder | The script clones the comparison base (FR-065), without the network, into `F:/tmp/krate-demo-phase27/base`, which must not exist, with a build folder inside it that has the three switches OFF. A capped build of the nine test programs there and in the OFF tree. Then, through the profile: the state fingerprints and `tools/gen-screenshots.js`, each base, end, base; and the run times of SC-016. It deletes both folders after a pass | `records/lane-s27/` (SC-008, SC-011, SC-016) |
| CI | **user** | Opens the one pull request of the roadmap | `ci.yml`; after the merge the nightly runs | log lines in `compliance.md` (SC-007, SC-014) |

- **The three switches** are `KRATE_PRESENTATION_API`, `VSTWORK_COPY_TO_VST3_FOLDER` and `VSTWORK_INSTALL_PRESETS`. No present tree has all three OFF: `build/windows-x64-release` installs, and `build/krate-demo-probes`, `build/windows-ninja` and `build-asan` have the presentation code in (their `CMakeCache.txt`). So P27 and S27 name their own.
- **S27 calls `gen-screenshots.js` always with `--no-build`, `--build-dir` and `--out`.** Without them it builds in `build/windows-x64-release` and overwrites `plugins/<p>/images/`.
- **Order:** all plugins committed, A27, P27, W27, S27, CI. A red A27 sends the plugin back, and the lane runs again for that plugin only. W27 runs before S27, which deletes the OFF tree.
- **W27 asks first.** It shows windows on the user's screen, so the main loop asks before it starts and does not start without a yes (exit 2 otherwise).
- **If a build that installs is ever needed,** the main loop names the plugin, asks the user to unload it in the host, and waits.
- **One heavy job at a time:** builds with `-m:2`, gates with `--share 4`, clang-tidy with `-Jobs 4`.
- **Not needed, with the reason:** the CPU lane (`process()` does not change); the metadata, recording and trial lanes of Krate Demo (no application file, schema or element changes); voice files.
- **What stays open without a real host.** The tests open headless editors. Lane W27 adds two real windows, for crashes, both close orders and redraw only: native drag and drop, focus, mouse and keyboard input with two windows, and two windows inside a host, are not exercised. In the headless tests a template container that switches by itself through its control, and the animated switch, are not exercised either: the probe steps the containers (FR-059), and FR-012 tests the order of deletion
  that an animated switch has. Both are code of the SDK that this phase does not change. The shared solution uses the same VSTGUI calls as today for them. No SC claims more.

## Contracts

No versioned schema is added or changed. The demo file, `FORMAT.md`, sidecar, snapshot, catalog, host protocol, Presentation API (1.0) and the presentation listings stay as they are. No component state version and no controller state changes.

| Agreement | Kind | Change |
|---|---|---|
| Delegate hooks of `VST3EditorDelegate` in each controller | C++ | same functions, bodies forwarded to the shared solution |
| `PerEditorViews` | shared C++ | kept, with slots and lifetime added; `newest()` and `newestEditor()` unchanged (FR-011) |
| `EditorState` message of Ruinae | message, controller to processor | same bytes, sent only at first open and last close |
| `tools/lint-plugin-editor-windows-baseline.json` | a list | new, only shrinks, ends empty |

## Safety

- **No plugin is loaded from a system folder.** Tests build controllers in process. Lanes P27 and W27 load bundles from the build tree by absolute path.
- **Nothing is installed.** Lanes A27, P27 and S27 configure their own trees, read both install switches back as OFF before they build, and refuse otherwise. The switches are ON by default (`cmake/KratePlugin.cmake:371`, :409), so an agent never builds a bundle target.
- **Settings.** The probe redirects the settings folder with `tests/test_helpers/scoped_settings_dir.h`, because opening an editor reads the remembered zoom, and gives preset managers the temporary folders of `temp_preset_dirs.h`. The older editor cases do not, so every run of this phase also has the profile of FR-064. No run reads or writes the user's zoom, presets or `ProgramData`.
- **No network.** Opening an editor starts the update check. The probe seeds `update_state.json` in its redirected folder, and the wrapper of FR-064 seeds it for all nine plugins, so that the 24 h cooldown is running and no request leaves the machine. The wrapper is red when a check ran.
- **No shown window, no simulated mouse or keyboard, no native dialog** in any test. Actions call the control's own functions. The one exception to "no shown window" is lane W27 (FR-068), which is no test of a gate and runs only after the user agreed.
- **Threads.** Everything here runs on the UI thread. The two places where another thread can enter, Disrumpo's data callback and Membrum's refresh queue, keep their atomics, and no lock is added on the audio thread.
- **Files.** Evidence goes to `specs/krate-demo-phase27/evidence/`, scratch to one folder `F:/tmp/krate-demo-phase27/`, which is the only one the scripts delete. No record names a folder of the user.

## Edge cases

| Case | Behaviour |
|---|---|
| The first window closes first, or the second | The same result for the staying window. Tested in both orders |
| Three windows, the middle one closes | The other two go on |
| A window closes while an overlay, popup, browser or menu is open in it | It closes with the window. Overlays in other windows stay |
| A window closes during a drag in the other window | The gesture goes on, and its `endEdit` still comes |
| A window closes during a drag in itself | The edit ends as it does today with one window |
| A parameter update is queued when its window closes | It is dropped for that window and shown in the others |
| A template switch deletes views while the window stays open | The slots are empty at once, and filled again by the new template |
| The outgoing template is deleted after the new one was built (an animated switch) | The new pointers stay. Tested in `shared_tests` (FR-012); a headless editor does not animate |
| A window opens in the middle of a state load | It shows the finished state. The guard leaves no window hidden |
| Processor data arrives with no window open | Kept or dropped exactly as today |
| Processor data arrives between the close of one window and the next tick | The staying window shows it |
| The host has neither DataExchange nor messages (Tier 3 fallback in Disrumpo and Innexus) | Both windows show the data. The fallback ends at last close |
| Two windows at different zoom steps, or of different size | Each keeps its own. Everything is computed from the window's own frame |
| Disrumpo's modulation panel is opened in window 1 | It is a parameter: both windows open it, and each asks its own host window for the size |
| Membrum's Simple / Advanced button in window 1 | A parameter: both windows rebuild their page, and no slot points at the old one. The probe steps the container (FR-059) |
| A preset is loaded from the browser in window 1 | Every window shows it. The browser names in Membrum change in both |
| Two windows show different slots (Seraphis) or lanes (Gradus) | An edit goes to the slot or lane of its own window |
| `didOpen` with a null editor (headless tests) | Handled as a window with no frame |
| The host calls `terminate()` with windows open | Everything is released, and a later `willClose` does nothing |
| An editor is destroyed without being opened | Its set holds no pointer, and it is not counted |
| Two instances of one plugin, or of two plugins that share views | No influence on each other |
| Linux without a run loop (bare tests) | No timer exists. The tests tick by hand |

---

## Existing repo pieces

| File | Use here |
|---|---|
| `plugins/shared/src/ui/per_editor_views.h` (:20-73) | Extend: the store of one set per window |
| `plugins/ruinae/src/controller/cached_view_registry.h` (:28-130) | Move to `plugins/shared` and generalise into slots; the Ruinae file goes |
| `plugins/shared/src/ui/preset_overlays.h` | Reuse: the look-up pattern (S2.6). Unchanged |
| `plugins/shared/src/ui/watched_control.h` | Reuse for FR-007 |
| `plugins/shared/src/ui/update_banner_view.h` | Reuse; the polling is started by the shared solution. Change: one test seam that runs a poll (FR-009) |
| `plugins/shared/src/ui/krate_vst3_editor.h` | Reuse: the editor class of all nine plugins |
| `plugins/shared/src/ui/oscillator_type_selector.h` (:398, :705-744, :1037), `lfo_shape_selector.h` (:330, :630-666, :944) | Change: FR-031 |
| `plugins/iterum/src/controller/` `controller.{h,cpp}`, `visibility_controller.h` | Change: FR-020 |
| `plugins/disrumpo/src/controller/` `controller.{h,cpp}`, `visibility_controllers.h` | Change: FR-021 |
| `plugins/ruinae/src/controller/` `controller.{h,cpp}`, `controller_{verify_view,view_sync,mod_matrix,adsr,arp,settings,presets}.cpp` | Change: FR-022 |
| `plugins/innexus/src/controller/` `controller.{h,cpp}`, `controller_{view_sync,adsr}.cpp` | Change: FR-023 |
| `plugins/gradus/src/controller/` `controller.{h,cpp}`, `controller_{verify_view,view_sync,arp}.cpp` | Change: FR-024 |
| `plugins/membrum/src/controller/` `controller.{h,cpp}`, `controller_view_sync.cpp` | Change: FR-025 |
| `plugins/vorago/src/controller/controller.{h,cpp}`, `src/ui/panel_sub_controller.{h,cpp}` | Change: FR-026 |
| `plugins/seraphis/src/controller/controller.{h,cpp}` (`EditorViews` :479-489), `plugins/profundum/src/controller/controller.{h,cpp}` (`EditorViews` :439-452) and their sub-controllers | Change: FR-030 |
| `tests/test_helpers/preset_browser_probe.h`, `editor_lifecycle_harness.h`, `editor_zoom_probe.h`, `terminate_with_editor_open_probe.h` | Reuse: headless editor, initialisation, model for the hooks |
| `tests/test_helpers/scoped_settings_dir.h`, `temp_preset_dirs.h` | Reuse: redirected folders |
| `plugins/{profundum,seraphis}/tests/unit/controller/editor_windows_test.cpp` | Keep the assertions, apart from the slot assertion of Seraphis (FR-049); the probe case joins them |
| `specs/krate-demo-phase17/evidence/test-profile.mjs`, `specs/krate-demo-phase13/evidence/lane-u13-off.mjs`, `specs/krate-demo-phase17/evidence/lane-b17-build.mjs` | Model for FR-064, S27 and P27. Unchanged |
| `tools/lint-plugin-editor-baseline.js` (rules :21-46) | Extend: rule 9 |
| `tools/hooks/guard-ci-gates.js` (:58-61), `.github/workflows/ci.yml` (job `generated-artifacts` :174, step :233) | Extend: FR-054 |
| `tools/gen-screenshots.js`, `tools/check-build-warnings.js`, `tools/run-gate.js` | Reuse, unchanged |
| `extern/vst3sdk/public.sdk/source/vst/hosting/`, `extern/vst3sdk/public.sdk/samples/vst-hosting/editorhost`, `apps/krate-demo/host/src/editor_window.{h,cpp}` | Look at first and reuse for FR-068 (FR-069) |
| `CLAUDE.md` (:155), `.claude/skills/vst-guide/THREAD-SAFETY.md`, `PITFALLS.md` (Pitfall 11) | Change: FR-056 |

## New components

| Component | Place |
|---|---|
| The shared solution: slots, counted open and close, tick, watchers, guard, window of a control | `plugins/shared/src/ui/` (proposed `editor_windows.h`, `view_slot.h`, `window_watcher.h`) |
| Its tests | `plugins/shared/tests/` |
| The probe, and the case with planted defects | `tests/test_helpers/editor_windows_probe.h`, `plugins/shared/tests/` |
| `<Plugin>_EditorWindows`, `<Plugin>_EditorWindowsShort`, `<Plugin>_TwoInstances`, `<Plugin>_StateFingerprint`, and the named cases of SC-005 and SC-018 | `plugins/<p>/tests/unit/controller/editor_windows_test.cpp`, and the matching folder in Iterum (`unit/vst/`) and Gradus (`unit/ui/`) |
| The lint and its baseline | `tools/lint-plugin-editor-windows.js`, `tools/lint-plugin-editor-windows-baseline.json` |
| The two-window check program (FR-068) | a development tool outside `plugins/`; the plan names the place |
| Evidence | `specs/krate-demo-phase27/evidence/`: `base-check.md`, `red/`, `test-edits.md`, `moved-names.md`, `lanes.md`, `records/`, `check-phase27.mjs`, `test-profile.mjs`, the lane scripts |

---

## Review notes

All review issues are applied. These points differ from what an issue proposed:

- **Page containers.** One issue counted a `UIViewSwitchContainer` in Vorago, Seraphis and Profundum too. Their `editor.uidesc` files have none (0 elements of that class); the counts in FR-059 are of elements.
- **AddressSanitizer filter.** Two issues proposed different filters for SC-009. The wider one is used, with the checks of both.
- **Red for every defect.** IN-4 (Innexus) has no red line, because a headless editor cannot reach the faulty code. SC-002 names it instead of claiming it.
- **`preset_manager.cpp`.** One issue wants an empty diff of `plugins/shared/src/preset`, another a marker on the static in it. FR-060 allows that one comment.
- **Presentation code under AddressSanitizer.** SC-009 runs the published (OFF) code only, with the reason. The ON code is tested without AddressSanitizer in SC-012.
