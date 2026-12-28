# Implementation Plan: Krate Demo Phase 13: Panel Coverage on a Second Krate Plugin (Seraphis)

**Spec:** `specs/krate-demo-phase13/spec.md` (reviewed 2026-12-25). **Date:** 2026-12-25.
**Verified against** `feat/krate-demo` at `cc9928aec`. **Pattern:** `specs/krate-demo-phase11/plan.md` and the code it led to.

## 0. How to read this plan

- FR, SC and DS numbers are the spec's. **P11** marks a number of Phase 11. **PDn** is a decision of this plan (§12).
- Paths without a prefix are relative to `plugins/seraphis/`. "Contract" is
  `specs/krate-demo/contracts/presentation-api.md`, v1.0.
- "As in Profundum" means: write Seraphis' own copy of the named file's logic, in namespace `Seraphis`. No file of
  Profundum is changed, moved or included (DS13, FR-003).
- The order of the code tasks is in §7.4: the VSTGUI faults and the panel come first, because the rest builds on them.

**What this plan found that the spec states differently.** The first task (T001) corrects these lines in the spec.

| Spec | What the code says | Used here |
|---|---|---|
| Lane A13: "Capped RelWithDebInfo build" | A Visual Studio tree of this repo has no RelWithDebInfo: the VST3 SDK and VSTGUI reset the configurations to Debug;Release in their own directories, so `ENABLE_ASAN` adds `/Zi` to Release (`CMakeLists.txt:177-181`) | A13 builds **Release** with `/Zi`, as Phase 11's `asan-lifecycle.mjs` does (P11 PD10) |
| SC-034: "The commits of this phase change nothing in ..." | Phase 16 is being built on the same branch (`specs/krate-demo-phase16/evidence/records/start.md`) and touches `apps/krate-demo/`. A diff from the phase base to HEAD would show its files too | Inside `apps/krate-demo/` the scope check leaves out the commits that name another phase. Everywhere else it takes the whole diff, whatever the commits are called (PD13) |
| FR-026: a collapse hides the tooltip of "such an element", one inside the drawer. SC-010: a tooltip on `drawer.handle` stays | The handle and the tab strip are children of the drawer (`editor.uidesc:277-300`) and still show in the collapsed strip | A collapse hides a tooltip only when its element will no longer show (§3.5) |
| FR-032: `open` "removes a hidden leftover first and opens a new one" | Removing the browser from the frame inside a tick is not safe: a file dialog of the browser can be on the stack (§3.9) | `open` shows the hidden browser again. The frame still holds exactly one (PD8) |
| SC-029: a drawer that reports a position it has not reached "shows in the picture" | The capture needs a pause of 300 ms so that the window has painted (W11, `lane-w11-window.mjs:51`) | The picture shows a drawer that is still wrong after the pause. A shorter delay is caught by SC-008 only (§10) |

**The two VSTGUI faults of FR-064, checked for Seraphis:**

| Fault | Does Seraphis have it? | The code that shows it | Repair |
|---|---|---|---|
| 1. A segment strip keeps drawing the old segment after a selection set from code | **No** | Seraphis has no `CSegmentButton` (a search of `resources/editor.uidesc` and `src/` finds none). Its tab strip is an `IconSegmentButton` (`editor.uidesc:294`). That class keeps no copy of the selection: `draw` calls `getSelectedSegment()` each time (`plugins/shared/src/ui/icon_segment_button.h:192-201`), and that function computes the index from the control's value (:171-177). `CSegmentButton` marks its segment only in `valueChanged` (`extern/vst3sdk/vstgui4/vstgui/lib/controls/csegmentbutton.cpp:81`) | None. Setting the value and calling `invalid()` is enough. SC-011 renders the strip offscreen all the same, so a later change of the class is noticed |
| 2. The generic option menu leaves out an opaque background | **Yes** | The menu's list is a transparent container that takes the theme's background colour (`extern/vst3sdk/vstgui4/vstgui/lib/platform/common/genericoptionmenu.cpp:542`). `CViewContainer::drawBackgroundRect` fills only when the container is not transparent or the colour's alpha is not 255 (`cviewcontainer.cpp:784`). Seraphis' `panel` is `#202038ff` (`editor.uidesc:29`) | `PresentationMenus::installTheme` limits the theme's background alpha to 254, inside `#if KRATE_PRESENTATION_API` (§3.7). SC-024 and SC-043 prove it, red first |

---

## 1. Summary

- **Plugin code.** Ten pairs of files under `src/controller/presentation_*` and `src/ui/presentation_*`, all inside
  `#if KRATE_PRESENTATION_API`, plus guarded additions to `controller.{h,cpp}`. The structure is Profundum's: a service
  owns the transport adapter, a provider with the queue and the snapshot, and an editor facade that is the only class that
  touches views.
- **What is new against Profundum:** a panel; rectangles that are read live and cut to what the drawer leaves visible;
  overlays that follow the drawer or are not drawn; the `element_not_shown` refusal; a preset browser that is created when
  it opens; and one served editor out of possibly two.
- **Orchestrator code.** One pure function in `apps/krate-demo/src/engine/presentation-tracker.ts` (FR-063).
- **Tests.** 28 presentation criteria as cases in `seraphis_tests`, compiled only when the option is ON; the amended roster
  test; Vitest cases for the engine; one `node --test` file for sources and documents.
- **CI.** Three edits in job `native-windows` of `demo-ci.yml`.
- **No** new executable, package, schema, host method, parameter, state byte or uidesc change.

---

## 2. Architecture

### 2.1 Files

| File | Change |
|---|---|
| `src/controller/controller.{h,cpp}` | guarded additions (§3.1) |
| `src/controller/presentation_schema.{h,cpp}` | new: element table, schema, capabilities (§3.2) |
| `src/controller/presentation_parameter_texts.h` | new: 107 parameter texts (§3.2) |
| `src/controller/presentation_view_state.h` | new: the compact view state (§3.3) |
| `src/controller/presentation_operations.{h,cpp}` | new: records and queue (§3.4) |
| `src/controller/presentation_provider.{h,cpp}` | new: checks, tick, events (§3.5) |
| `src/controller/presentation_service.{h,cpp}` | new: ownership, lifetime, served editor (§3.6) |
| `src/controller/presentation_test_seams.{h,cpp}` | new: clock, drawer seam, lock and thread counters (§3.10) |
| `src/ui/presentation_menus.{h,cpp}` | new: option menus and their theme (§3.7) |
| `src/ui/presentation_bindings.{h,cpp}` | new: rows to live views, live rectangles, shown parts (§3.8) |
| `src/ui/presentation_overlays.{h,cpp}` | new: the two overlay views (§3.9) |
| `src/ui/presentation_editor.{h,cpp}` | new: the editor facade (§3.9) |
| `CMakeLists.txt`, `tests/CMakeLists.txt` | ON blocks (§8.1) |
| `tests/unit/presentation/*` | new (§7.1) |
| `tests/data/presentation-schema.r1.txt` | new: the committed listing (§4) |
| `tests/unit/controller/custom_view_test.cpp` | the roster test only (FR-057, §7.3) |
| `CLAUDE.md` | the roster amendment and a presentation section (FR-056, FR-057) |
| `apps/krate-demo/src/engine/presentation-tracker.ts` and two unit test files | FR-063 (§3.11) |
| `.github/workflows/demo-ci.yml`, and the gate mirror if its lint asks | §8.4 |
| `specs/krate-demo/contracts/presentation-api.md` | "Proved by" rows and :871-872 (§4) |
| `specs/Krate-demo-roadmap.md` | one line in Phase 18, one note at :1370 (FR-061, FR-062) |
| `specs/krate-demo-phase13/evidence/*`, `compliance.md` | §7.3, §10 |

### 2.2 Who owns what

```
Controller ── unique_ptr<PresentationService>          (never null in an ON build)
                 ├─ PresentationTestSeams              set before start(); kept across stop()
                 ├─ PresentationProvider               from initialize to terminate
                 ├─ PresentationControllerAdapter      refers to the provider; destroyed first
                 ├─ UI::PresentationEditor             while an editor is served
                 │     ├─ PresentationBindings         row → view and its container chain
                 │     ├─ PresentationMenus            listener on the 14 option menus
                 │     └─ overlay records              the frame owns the overlay views
                 ├─ CVSTGUITimer, 10 ms                while an editor is served
                 └─ VST3Editor* served_                compared in willClose, never dereferenced there
```

### 2.3 Threads and locks

| Piece | Thread |
|---|---|
| `invokePresentationOperation` (all eleven operations) | any non-audio thread; checks, queues or answers from the snapshot, and returns |
| `setPresentationEventReceiver` | plugin UI thread; any other thread gets `kResultFalse` (shared adapter) |
| service `start`, `stop`, `editorOpened`, `editorClosing`, the timer | plugin UI thread |
| every view change, every event | plugin UI thread, in the tick; at `editorOpened`, `editorClosing` and `stop` directly |
| audio thread | nothing. No presentation header is included by `src/processor/` (checked, §7.3) |
| lanes: `krate_demo_host.exe` | its main loop calls the transport and pumps the window messages (Phase 5) |

Three locks, all `PresentationTrackedMutex`, taken in this order and never held while a view changes or an event is sent:
1. the service's lifetime lock, shared around a transport call and exclusive while `stop()` destroys the adapter;
2. the provider's operations lock (queue and records);
3. the provider's snapshot lock (state, `editorOpen`, `schemaGeneration`).

`snapshot_.editorOpen` changes only with locks 2 and 3 both held, so an operation admitted against an open editor is queued
before a close ends the queue. This is Profundum's scheme (`plugins/profundum/src/controller/presentation_provider.h:169-175`).

### 2.4 One tick

`PresentationProvider::onUiTick`, 10 ms, ignored when it is entered again from a nested message loop:

1. send terminal events that still wait;
2. `editor_->refresh()`: overlays to their element's current shown part (§3.9);
3. report what changed without an operation (user, second editor's handle, closed browser), after the clean-up it requires
   (§3.5);
4. end pending `open`s that were cancelled or timed out, closing the menu first;
5. complete pending `open`s whose menu is fully drawn;
6. apply the queued operations in identifier order; each publishes the snapshot, then its state events, then its terminal
   event;
7. remove highlights whose time is over.

After every step that runs a receiver, the tick checks that the editor is still there.

### 2.5 Shown part (DS8, DS9)

One pure function, in design coordinates:

```
shownPart(element, insideDrawer, drawer) =
    insideDrawer ? element ∩ drawer                            // the pages are cut off at y 700 while collapsed
                 : element with bottom = min(bottom, drawer.top)
empty result (width or height ≤ 0) = the element does not show
```

- `insideDrawer` is true for the drawer itself and for every view below it: the handle, the strip, the seven pages.
- The same function gives all numbers of the spec: 99 page elements empty while collapsed (the pages start 30 units below
  the drawer's top, `editor.uidesc:305`, and the collapsed drawer is 30 units high); the six covered elements empty while
  open (Gravity and Dissolve start at y 518, Entropy at 556, the edit controls at 636 and 638; the open drawer's top is
  420); the constellation 1000 × 388 (32 to 420) while open.
- A tab's rectangle is its segment of the strip: the strip's width divided by the number of segments, which is what
  `computeSegmentRects` does (`icon_segment_button.h:884-894`).

### 2.6 What each cause does, in order

| Cause | Order of the view changes | Order of the state events |
|---|---|---|
| `collapse` | close the open popup when its row is on one of the seven pages; hide the tooltip when its element will no longer show; move; handle value; overlays | popup, tooltip, `expanded` |
| `expand` | hide the tooltip when its element will be covered; move; handle value; overlays | tooltip, `expanded` |
| `select` | close the popup of the page that is left; hide its tooltip; clear its highlights; switch the page; strip value | popup, tooltip, highlights, the tab change |
| user collapses, expands or changes page | seen at the next tick, after the move; the same clean-up runs then | the same, without an `operationId` |
| `reset` | popup, tooltip, all highlights, page 0, collapse, handle value | popup, tooltip, highlights, page, `expanded` |

The order is held by one function, `describe` (§3.5), for every cause.

---

## 3. Modules

### 3.1 `src/controller/controller.{h,cpp}`: guarded additions

`controller.h`:

```cpp
class Controller : public Steinberg::Vst::EditControllerEx1,
                   public VSTGUI::VST3EditorDelegate,
                   public Steinberg::Vst::IDataExchangeReceiver
#if KRATE_PRESENTATION_API
                 , public Krate::Plugins::Presentation::IPresentationTransport
#endif
{
public:
#if KRATE_PRESENTATION_API
    Controller();
    ~Controller() override;   // both out of line: PresentationService is incomplete here
    Steinberg::tresult PLUGIN_API invokePresentationOperation(const Steinberg::char8* operationName,
        const Steinberg::char8* request, Steinberg::int32 requestBytes, Steinberg::IBStream* response) override;
    Steinberg::tresult PLUGIN_API setPresentationEventReceiver(Steinberg::FUnknown* receiver) override;
    /// Opens the preset browser in `frame` and caches it: `hidden`, a closed browser of that frame, or, when that is
    /// nullptr, a new one made as togglePresetBrowser does. nullptr = not possible.
    Krate::Plugins::PresetBrowserView* openPresetBrowserIn(VSTGUI::CFrame& frame,
                                                           Krate::Plugins::PresetBrowserView* hidden);
    /// Drops the cached pointer when it is `view`. The view stays in its frame, closed and hidden.
    void forgetPresetBrowser(const Krate::Plugins::PresetBrowserView* view) noexcept;
private:
    friend struct PresentationTestAccess;               // defined only in plugins/seraphis/tests
    std::unique_ptr<PresentationService> presentation_; // never null
public:
#else
    Controller() = default;
    ~Controller() override = default;
#endif
    ...
    DEFINE_INTERFACES
        DEF_INTERFACE(Steinberg::Vst::IDataExchangeReceiver)
#if KRATE_PRESENTATION_API
        DEF_INTERFACE(Krate::Plugins::Presentation::IPresentationTransport)
#endif
    END_DEFINE_INTERFACES(EditControllerEx1)
```

| Hook | Where | Why there |
|---|---|---|
| `presentation_->start()` | last statement of `initialize` before `return kResultOk` (:131-133) | everything the editor needs exists |
| `presentation_->stop()` | first statement of `terminate` (:154) | ends calls and operations before the base class goes |
| `presentation_->editorOpened(editor)` | last statement of `didOpen` (:404) | the page and the tree are complete; the update check has read its seed |
| `presentation_->editorClosing(editor)` | first statement of `willClose` (:407) | frame, menus and browser are still alive. The parameter's name, commented out today, is named in the ON branch only |
| `if (presentation_->presetBrowserOpening()) { return; }` | in `togglePresetBrowser`, before the browser is created (:474) | closes an open menu. When the served frame holds a hidden browser, opens that one and returns true, so that no second one is created; else false |

- `editorOpened` and `editorClosing` take a pointer and do nothing for `nullptr` or an editor without a frame, so
  `Seraphis_MultiEditor_RefcountGatesCorrectly`, which passes `nullptr`, is unaffected (FR-051).
- For a new browser `openPresetBrowserIn` repeats the four construction lines of `togglePresetBrowser` (:476-484). They are not factored out,
  because the OFF text must stay the phase base's (SC-040).
- With the option OFF the class has the same members, bases and defaulted functions as today.

### 3.2 `presentation_schema.{h,cpp}` and `presentation_parameter_texts.h`

```cpp
namespace Seraphis {
namespace Presentation = Krate::Plugins::Presentation;

/// Where a view lies. Page0..Page6 are the drawer's pages in the order of DrawerContainer::tabPage.
enum class ViewPlace : std::uint8_t { Surface, Drawer, Page0, Page1, Page2, Page3, Page4, Page5, Page6 };
enum class ViewKeyKind : std::uint8_t { ControlTag, SessionTag, ViewType };
/// Views without a tag, found by their C++ class.
enum class ViewType : std::uint8_t { None, CloudView, DrawerContainer, ZoomOptionMenu, UpdateCheckButton };

struct ViewKey {            // never leaves the plugin
    ViewPlace place;
    ViewKeyKind kind;
    std::int32_t tag;       // ControlTag: a ParamID; SessionTag: edit_sub_controller.h:64-78
    ViewType type;
};

struct PresentationRow {
    std::string_view id;
    Presentation::ElementType type;
    std::string_view parent;               // "" = none
    std::string_view label, description;   // "" = the text of `parameter`
    std::int32_t parameter;                // VST ID, -1 = none; at most one per view (FR-013)
    int segment;                           // tabs: page number and segment of the strip; else -1
    bool hasTooltip;
    ViewKey key;
};

inline constexpr std::size_t kNumPresentationRows = 128;      // 1 panel, 7 tabs, 96 controls, 15 popups, 9 regions
inline constexpr std::size_t kNumPresentationTooltips = 117;
inline constexpr std::size_t kNumPresentationElements = 245;
inline constexpr std::int64_t kPresentationSchemaRevision = 1;

[[nodiscard]] std::span<const PresentationRow> presentationRows() noexcept;
/// The rows with a tooltip, in row order: element 128 + i is the tooltip of row tooltipRows()[i].
[[nodiscard]] std::span<const std::uint16_t> tooltipRows() noexcept;
/// An element's own row, or its parent's for a tooltip.
[[nodiscard]] std::size_t rowOfElement(std::size_t element) noexcept;
[[nodiscard]] std::optional<std::size_t> findPresentationElement(std::string_view id) noexcept;
[[nodiscard]] Presentation::PresentationSchema buildPresentationSchema(std::int64_t generation);
[[nodiscard]] Presentation::PresentationCapabilities presentationCapabilities();
}
```

- Row order: `drawer`, the seven tabs in strip order, then header, macros, `cloud_view`, `drawer.*`, the pages in strip order,
  `editor.update_check`; inside an area in the order of `editor.uidesc`. The order is part of the listing.
- Profundum maps a tooltip to its row by subtraction, because its rows without a tooltip come first. Here the ones without
  are spread out (`header.preset_browser`, `cloud_view.constellation`, `editor.update_check`), hence `hasTooltip` and an index
  that is built once from the table at compile time (PD3). `static_assert`s hold the three counts.
- **The key is unique:** no parameter tag appears twice in one place. The three repeated tags (1008, 1204, 1430) are once on
  the surface and once on a page (`editor.uidesc:202-204`). `editor.uidesc` has no `uidesc-label` at all, so Profundum's
  anchors cannot be used, and none is added.
- `ViewType` uses C++ classes, not `custom-view-name`: the update button is the shared
  `Krate::Plugins` class that `createSharedEditorView` returns, the zoom menu is `Krate::Plugins::ZoomOptionMenu`
  (`plugins/shared/src/ui/zoom_control_view.h:110`). Both have tag -1.
- `presentation_parameter_texts.h`: `struct PresentationParameterText { std::int32_t parameter; std::string_view semanticId,
  title, description; }` and one `constexpr` array of 107 entries in the order of Appendix A. The two elements of a
  three-times-two parameter share title and description; the header one adds in its row's own description that it is the
  header's switch.
- The sentences of FR-017 about the open drawer are string constants used by the seven rows and the constellation's row,
  so they are worded once: "The open drawer covers it: it cannot be shown while the drawer is open. Collapse the drawer
  first."
- `presentationCapabilities()`: the nine of FR-009, plugin `seraphis`, styles `{demo_focus}`, `maxHighlights` 8.

### 3.3 `presentation_view_state.h`

```cpp
enum class HighlightMark : std::uint8_t { None, Persistent, Timed };

struct PresentationViewState {   // plain, comparable, about 150 bytes
    int page = 0;
    bool expanded = false;
    int openPopup = -1;          // row, the browser included
    int tooltip = -1;            // row of the tooltip's parent
    std::array<HighlightMark, kNumPresentationRows> highlights{};
    friend bool operator==(const PresentationViewState&, const PresentationViewState&) = default;
};

[[nodiscard]] bool elementVisible(std::size_t element, const PresentationViewState&) noexcept;
[[nodiscard]] bool elementAvailableFor(std::size_t element, Presentation::ActionType, const PresentationViewState&) noexcept;
[[nodiscard]] Presentation::ElementState elementState(std::size_t element, const PresentationViewState&);
```

- `elementVisible`: every tab above the element is selected. `expanded` is never read there (FR-021). `select` on a tab is
  always available.
- The panel carries `expanded`; a tab `selected`; a popup `open`; a tooltip `tooltipVisible`; everything but a tooltip
  `highlighted` when it has one.
- The state document has no `selectedTab`, because no tab lacks a parent (DS2).

### 3.4 `presentation_operations.{h,cpp}`

Seraphis' own copy of Profundum's tracker (`plugins/profundum/src/controller/presentation_operations.h`): the request variant,
`QueuedOperation`, `TerminalEvent`, and `PresentationOperations` with `begin`, `recordFailed`, `enqueue`, `takeQueued`,
`requestCancel`, `cancelRequested`, `end`, `setPending`, `cancelAll`, `find`, `notEnded`, `takeUnsentTerminals`, `nextId`. The
rules are P11 PD4, PD6, PD14 and PD17: one mutex, identifiers that go on across `terminate` and `initialize`, 256 open, the
last 256 ended kept, and every waiting terminal event sent also when its record is gone.

### 3.5 `presentation_provider.{h,cpp}`

`PresentationProvider final : public Presentation::IPresentationProvider`. Public side as Profundum's
(`presentation_provider.h:42-79`): the eleven operations, `onEditorOpened(UI::PresentationEditor&)`, `onEditorClosing()`,
`shutdown()`, `onUiTick()`, `nextOperationId()`, and the private `raiseSchemaGeneration()` that only a test calls (FR-046).

What differs:

```cpp
[[nodiscard]] std::optional<PresentationError> changeViews(std::size_t row, ActionType action,
                                                           std::optional<std::int64_t> durationMs);
[[nodiscard]] std::optional<PresentationError> moveDrawer(bool open);           // Expand, Collapse, reset
[[nodiscard]] std::optional<PresentationError> selectPage(int page);
[[nodiscard]] bool cleanUpFor(const PresentationViewState& view);               // false = a menu did not close
```

**The order of checks for one change, on the UI thread, at its turn** (FR-037, FR-040):

1. the element is available now, else `element_unavailable`;
2. its row is bound, else `action_execution_failed` / `view_not_bound`;
3. the contract's no-op rule: what already holds succeeds. A `highlight` with the same persistence is a no-op; with
   `durationMs` it restarts the expiry;
4. `highlight` only: capacity, else `too_many_highlights`. Undrawn highlights count (FR-035);
5. `highlight`, `open`, `show_tooltip` only: the shown part is not empty, else `action_execution_failed` /
   `element_not_shown`;
6. the change itself.

**`moveDrawer(open)`:**

```
collapse: if described_.openPopup is a row on one of the seven pages: closePopup(); NotClosed → popup_not_closed, stop
          if described_.tooltip's element has no shown part with the drawer at kCollapsedRect: hideTooltip()
expand:   if described_.tooltip's element has no shown part with the drawer at kOpenRect: hideTooltip()
editor_->setDrawerOpen(open)          false → action_execution_failed, reason panel_not_moved
```

- `setDrawerOpen` is also called when the drawer is already there. It changes nothing then except the handle's value, which a
  user's tab click leaves wrong (spec, Review note 8). No state event follows, because the state is equal (PD5).
- "On one of the seven pages" is `ViewKey::place` from `Page0` to `Page6`. The preset browser and the two header menus are on
  the surface, so a collapse leaves them open.
- The tooltip rule is `!editor_->isShownWith(row, open)` in both directions, the same question that `cleanUpFor` asks after a
  user's collapse. So a tooltip on `drawer.handle` or on the tab strip stays, whoever collapses the drawer (SC-010).

**`cleanUpFor(view)`** runs in step 3 of the tick before anything is described, with `view` = what the views show now. It
closes a menu, hides a tooltip and clears highlights of a page that is no longer selected (contract, "Visibility"), then
closes a drawer menu when `view.expanded` is false, then hides a tooltip whose element has no shown part. Highlights that
are merely not shown stay (DS10). The user's change stands even when a menu does not close.

**`describe(events, view, operationId)`** sends the difference between what was reported and `view` in six steps: popup
closed; tooltip hidden; highlights; page; `expanded`; popup or tooltip that shows now. Each step reports the changed
elements in schema order with the contract's extra `selected_tab_changed` and `element_visibility_changed` events, as
Profundum's `describeStep` does.

**Reset:** `closePopup`, `hideTooltip`, all highlights off, `selectPage(0)` when needed, then always `moveDrawer(false)`;
its error is the first one met. The last step also runs on a collapsed drawer, because the handle can be wrong there: a
user's tab click opens the drawer and leaves the handle at 0, and the handle click that then collapses it sets it to 1. It is
`completed` only after `setDrawerOpen(false)` has read `kCollapsedRect` back (FR-038).

**Errors.** Every code is the contract's. Reasons used: `popup_not_shown`, `popup_not_closed`, `closed_by_user`,
`superseded`, `editor_closed`, `view_not_bound`, `selected_only_true`, `property_not_applicable`, `reentrant_call`,
`too_many_pending_operations`, and the two of this spec, `panel_not_moved` and `element_not_shown`. The contract keeps
`reason` a free text, so no schema changes.

An exception inside a tick step (out of memory) ends that operation with `action_execution_failed`; nothing leaves the
timer callback.

### 3.6 `presentation_service.{h,cpp}`

```cpp
class PresentationService {
public:
    explicit PresentationService(Controller&) noexcept;
    ~PresentationService();
    void start();                                          // initialize
    void stop() noexcept;                                  // terminate
    void editorOpened(VSTGUI::VST3Editor* editor);         // didOpen
    void editorClosing(VSTGUI::VST3Editor* editor) noexcept;   // willClose
    [[nodiscard]] bool presetBrowserOpening() noexcept;    // true = a hidden browser was opened again
    Steinberg::tresult invoke(const Steinberg::char8* name, const Steinberg::char8* request, Steinberg::int32 bytes,
                              Steinberg::IBStream* response) noexcept;   // any non-audio thread
    Steinberg::tresult setReceiver(Steinberg::FUnknown* receiver) noexcept;
};
```

- **`editorOpened`**: nothing for `nullptr`, for an editor without a frame, or before `start`. An editor that is still served
  is released first (`closePopup`, then `releaseEditor`). Then a new facade, `provider_->onEditorOpened`, the timer,
  `served_ = editor`.
- **`editorClosing`**: nothing unless `editor == served_`. Closing the editor that is not served therefore changes no
  presentation object. The controller's own `willClose` then closes the served editor's preset browser, as in the published
  plugin; the next tick finds it closed and reports it (FR-051).
- **`stop`**, in the order of P11 FR-045: refuse new calls; close an open menu (an open browser stays for `willClose`);
  release the editor, which ends its operations; shut the provider down; take the receiver away; then, under the exclusive
  lifetime lock, destroy adapter and provider. A later `willClose` finds `served_ == nullptr`.
- `invoke` returns `kNotInitialized` before `start` and after `stop`, checked before and after taking the shared lock.

### 3.7 `src/ui/presentation_menus.{h,cpp}`

Seraphis' own copy of `PresentationMenus` (`plugins/profundum/src/ui/presentation_menus.h`): `makeMenuTheme(description)`,
`addMenu`, `installTheme`, `open`, `close`, `openRow`, `fullyDrawn`, and the three `IOptionMenuListener` callbacks. Its only
base is `VSTGUI::OptionMenuListenerAdapter`.

- Theme: background `panel`, text `text`, selected row, disabled text, title and separator `accent`, selected text `panel`,
  font `label-font`. `installTheme` limits the background's alpha to 254 (fault 2, §0) and does nothing without a platform
  frame.
- Opening uses `COptionMenu::popup` with a completion callback, so `lint-option-menu-popup.js` stays green.
- Closing goes through the modal session (P11 DS6): the identifier is learnt in `onOptionMenuPrePopup` with a probe session,
  because `CFrame` numbers sessions with a counter (`extern/vst3sdk/vstgui4/vstgui/lib/cframe.cpp:1046-1072`) and ends only the
  topmost one (:1075-1092). A wrong identifier gives `popup_not_closed`, never a wrong success.
- **The zoom menu is not one of the 14** (PD6). It is a region without `open`, and it belongs to the user, like the SDK's
  right-click menu. It is drawn in the frame too, since the theme is the frame's. It is neither reported nor closed by the
  API; an API menu opens above it. This is what `open` and `close` already do for an unknown modal view, and SC-026 covers
  both kinds.

### 3.8 `src/ui/presentation_bindings.{h,cpp}`

```cpp
namespace Seraphis::UI {
struct BoundView {
    VSTGUI::CView* view = nullptr;                              // a tab: the strip
    std::vector<const VSTGUI::CViewContainer*> containers;      // from the frame's child down to the view's parent
    int segment = -1;                                           // tabs
    bool insideDrawer = false;
};

class PresentationBindings {
public:
    static PresentationBindings bind(VSTGUI::CFrame& frame, std::span<const PresentationRow> rows = presentationRows());
    [[nodiscard]] const BoundView* find(std::size_t row) const noexcept;   // nullptr = view_not_bound
    [[nodiscard]] DrawerContainer* drawer() const noexcept;                // of this frame, never controller.drawer_
    [[nodiscard]] VSTGUI::CRect liveRect(std::size_t row) const;           // design coordinates, read now
    [[nodiscard]] VSTGUI::CRect shownPart(std::size_t row) const;
    [[nodiscard]] VSTGUI::CRect shownPart(std::size_t row, const VSTGUI::CRect& drawerRect) const;
    [[nodiscard]] std::vector<std::size_t> unboundRows() const;            // for the tests
};
/// Pure; §2.5.
[[nodiscard]] VSTGUI::CRect cutToShown(const VSTGUI::CRect& element, bool insideDrawer, const VSTGUI::CRect& drawer) noexcept;
}
```

- `bind` walks the frame's tree once, when the editor opens. It carries the place (surface, drawer, page n by
  `DrawerContainer::tabPage` order) and the container chain, and skips any `PresetBrowserView`. A row binds only when exactly
  one view matches.
- `liveRect` adds the top-left corners of the chain to the view's rectangle each time. The chain is stored because the views
  of a frame without a window have no parent to ask. Zoom and content scale live in the frame's transform, so these are
  design coordinates at every scale.
- The views are owned by the frame, which outlives the bindings: the facade is destroyed in `willClose` or `stop`.

### 3.9 `src/ui/presentation_overlays.{h,cpp}` and `src/ui/presentation_editor.{h,cpp}`

`presentation_overlays.h` declares the phase's only two view classes, `PresentationHighlightView final : public VSTGUI::CView`
and `PresentationTooltipView final : public VSTGUI::CView` (FR-057), and the pure `layoutTooltip(text, element, area, look)`.
Look, spacing and wrapping are Profundum's: 2-unit `#40E0FF` outline inside the rectangle; tooltip gap 2, padding 6, frame 1,
text width at most 320, lines from `wrapDescriptionLines` (`plugins/shared/src/ui/preset_description_layout.h`). Both views are
mouse-disabled.

```cpp
class PresentationEditor {
public:
    PresentationEditor(Controller&, VSTGUI::VST3Editor&, const PresentationTestSeams&);  // the editor has a frame
    ~PresentationEditor();                     // overlays off, listeners off; closePopup() has been called
    void refresh();                            // every overlay to its element's current shown part
    [[nodiscard]] PresentationViewState readState() const;
    [[nodiscard]] bool isBound(std::size_t row) const noexcept;
    [[nodiscard]] bool isShown(std::size_t row) const;
    [[nodiscard]] bool isShownWith(std::size_t row, bool drawerOpen) const;
    [[nodiscard]] bool setDrawerOpen(bool open);       // false = the target rectangle was not reached
    void selectPage(int page);
    [[nodiscard]] bool openPopup(std::size_t row);     // false = popup_not_shown
    MenuCloseResult closePopup();                      // the open menu or the preset browser
    [[nodiscard]] bool openMenuFullyDrawn() const;
    void setHighlight(std::size_t row, HighlightMark mark);
    void showTooltip(std::size_t row);
    void hideTooltip();
};
```

- **State.** `page` = `drawer->activeTab()`. `expanded` = `drawer->isOpen()` and `getViewSize() == kOpenRect`. `openPopup` = the
  listener's row, or the browser's row when a `PresetBrowserView` of this frame says `isOpen()`. Tooltip and highlights from
  the records of what is in the frame.
- **`setDrawerOpen`** calls `DrawerContainer::setOpen(open)` (skipped when the seam holds the drawer), reads the
  drawer back, sets the handle's value with `invalid()`, calls `refresh()`, and returns whether `getViewSize()` equals the
  constant for `open`. The handle's value comes from what was read, not from `open`: 1 when `expanded` holds by the rule
  above, else 0. So the chevron is right after `panel_not_moved` too (FR-025). `setValue` calls no listener, so no
  `toggleDrawer` follows.
  - The area that a collapse uncovers is redrawn: `CView::setViewSize` invalidates the old rectangle first when
    `kDirtyCallAlwaysOnMainThread` is set (`cview.cpp:1003-1012`), and `VST3Editor::init` sets it
    (`extern/vst3sdk/vstgui4/vstgui/plugin-bindings/vst3editor.cpp:452-455`). Nothing is added for it. W13's frame 9 shows it.
- **`selectPage`** calls `DrawerContainer::setActiveTab(page)`, sets the strip's value to `page / 6` and invalidates it. It never
  opens the drawer (DS7).
- **`refresh`** compares each overlay's rectangle with its element's shown part. Different and not empty: `setViewSize`,
  `setVisible(true)`, `invalid()` for the old and the new area. Empty: `setVisible(false)`; the record stays. The tooltip is laid
  out again when its element or the design area changed. Nine comparisons per tick when nothing moves.
- **Tooltip texts** of all rows are read once in the constructor (PD4). Only the strip and the slot selector need it: they
  replace and clear their attribute under the mouse (`icon_segment_button.h:266`, :903-911). One rule for all rows is
  simpler than an exception for two.
- **Drawing order**, bottom to top: the editor, highlights, the tooltip, the preset browser, an open menu's modal view. A browser is
  in the frame only after its first opening, so the insertion point is looked up each time: a highlight goes before the
  tooltip, else before the browser, open or hidden, else before `CFrame::getModalView()`, else at the end. A tooltip skips the first of
  these.
- **The preset browser** is found by scanning the served frame's children, never through `presetBrowserView_` (DS12).
  - **No code of this phase removes a browser from a frame.** The Import button runs a file selector
    (`preset_browser_view.cpp:415-440`). On Windows it blocks in `fileDialog->Show(parent)` and calls the callback afterwards
    on the same stack (`winfileselector.cpp:251`, :306). The dialog pumps messages, and the tick is a thread timer
    (`wintimer.cpp:38`), so ticks run while `onImportClicked` is on the stack. The tick's own re-entry guard does not see
    that, because the outer frame is a mouse handler.
  - Holding a reference to a removed browser would not be enough. After the click `CViewContainer::onMouseDownEvent` still
    reads `pV`, a reference into the frame's child list (`cviewcontainer.cpp:1041`, :1074), and `removeView` has erased that
    list node (:604).
  - Close: `close()`, then `forgetPresetBrowser`. The view stays in the frame, closed and hidden, as after its own close
    button, and is destroyed with the frame. Because the controller has forgotten it, the Presets button works with one
    click afterwards, through `presetBrowserOpening()`.
  - Open: `controller.openPresetBrowserIn(frame, hidden)` with the hidden browser of this frame or `nullptr`;
    `popup_not_shown` when the result is null or not open. A hidden one is opened after `onCategoryTabChanged(-1)`, so it
    starts on "All" with nothing selected, like a new one. A search text or a dialog that the user left in it is still
    there, as in every Krate plugin that keeps its browser.
  - So while the Import dialog is open, a `close`, a reset, an `open` and a second editor's `editorOpened` only hide or show
    the browser. When the dialog returns, its callback refreshes the list of a living view. `editorClosing` and `stop` have
    nothing to release: the frame owns the view. A host that closes the editor while the dialog is open destroys the
    browser with its frame, in the published plugin too; this phase does not change that.

### 3.10 `presentation_test_seams.{h,cpp}`

As Profundum's, with one more member:

```cpp
struct PresentationTestSeams {
    std::function<std::chrono::steady_clock::time_point()> clock;              // empty = steady_clock::now
    std::function<void(const Presentation::OperationRecord&)> onOperationEnded; // empty = nothing
    bool holdDrawer = false;                                                   // setDrawerOpen moves nothing (SC-008)
};
```

`PresentationLockProbe`, `PresentationTrackedMutex`, `PresentationUiThreadCheck` and `ScopedExpectedUiThreadViolation` are in
namespace `Seraphis`. The names are the same as Profundum's in another namespace, so there is no clash; T001 records the
search (ODR rule).

### 3.11 `apps/krate-demo/src/engine/presentation-tracker.ts` (FR-063)

The constructor receives the index today and ignores it (`_index`). It is kept now, and one pure function is added:

```ts
/**
 * True when all that changed is that the element's highlight went, while a panel or section above it is collapsed: the
 * highlight was not drawn, so no pixel moves (specs/krate-demo-phase13/spec.md FR-063).
 */
function onlyHiddenHighlightRemoved(
  index: PresentationIndex, states: ReadonlyMap<string, PresentationElementState>, elementId: string,
  before: PresentationElementState | undefined, after: PresentationElementState | undefined,
): boolean {
  if (before?.highlighted === undefined || after === undefined || after.highlighted !== undefined) return false;
  if (COMPARED.some((p) => p !== 'highlighted' && differs(before, after, p))) return false;
  return index.ancestors(elementId).some((id) => states.get(id)?.expanded === false);
}
```

- `COMPARED` is the list `resync` builds inline today: `PROPERTIES` plus `visible` and `available`.
- `onEvents`: an event of an operation adds the operation to the visible ones when `shows(before, state)` and not
  `onlyHiddenHighlightRemoved(index, states, ...)`. `states` is the engine's map before this event, so a reset that first
  removes the highlights of an expanded panel and then collapses it still counts.
- `resync`: the same condition per element, with the map from before the resync.
- `index.ancestors` never contains the element itself, so removing the panel's own highlight counts as today.
- `segment.ts`, the validator, the capture check, all schemas and `FORMAT.md` stay as they are.

---

## 4. Contracts

| Schema | Version | Change | Where the version is checked |
|---|---|---|---|
| Presentation API types and wire | 1.0 | none; `apps/krate-demo/contracts/presentation/v1.lock.json` has no diff | `negotiate_presentation_version` (SC-001) |
| Seraphis' presentation schema | `schemaRevision` 1, `schemaGeneration` 1 | new | request guards (SC-004); from Phase 18 the comparison with the catalog |
| Appendix A's parameter IDs | part of the listing | new | SC-003; Phase 12 FR-019 later |
| demo file, catalog, host protocol, `FORMAT.md` | unchanged | none | none |

No JSON Schema fragment and no JSON-RPC method is added. An example of what Seraphis sends for the panel, valid under the
contract's schema:

```json
{ "id": "drawer", "type": "panel", "label": "Drawer",
  "description": "The pull-up drawer with the seven pages of deep parameters. While open it covers Gravity, Dissolve, Entropy, EDIT, Blend A to B and Tilt dB/oct. Clear a highlight on anything that opening or closing the drawer hides before the drawer moves.",
  "actions": ["expand", "collapse", "highlight", "clear_highlight"], "default": { "expanded": false } }
```

**The listing** `tests/data/presentation-schema.r1.txt` has Profundum's block format (P11 PD13): a header with the revision,
then one block per element in schema order with ID, type, parent, label, description, actions, related parameters and
default. The hidden case `Seraphis_PresentationSchemaListingWrite` (`[.][presentation-listing]`) writes it to the path in
`SERAPHIS_PRESENTATION_LISTING_OUT`; a person or agent reads it, reviews it (below) and copies it into place. No test writes
into the source tree.

**The review** (FR-019) happens before the copy: `evidence/identifier-review.md` has one table for the 245 element
identifiers, one for the 107 parameter IDs, and a verdict with a reason for each of the contract's eight checklist lines
(:808-825).

**`presentation-api.md`** (FR-054): only names of cases are added.

| "Proved by" row | Seraphis case | SC |
|---|---|---|
| FR-011 | `Seraphis_PresentationDiscovery` | SC-001 |
| FR-012, FR-020 | `Seraphis_PresentationStateAndEvents` | SC-020 |
| FR-014, FR-018, FR-035 | `Seraphis_PresentationHighlightLifecycle` | SC-014 |
| FR-015 | `Seraphis_PresentationSetState` | SC-022 |
| FR-016, FR-032, FR-034 | `Seraphis_PresentationOperations` | SC-025 |
| FR-017, FR-033 | `Seraphis_PresentationPendingOpen` | SC-023 |
| FR-019, FR-049 | `Seraphis_PresentationResetAndRestore` | SC-021 |
| FR-028, FR-039 | `Seraphis_PresentationStateAndEvents` | SC-020 |
| FR-029 | `Seraphis_PresentationErrors` | SC-006 |
| FR-031 | `Seraphis_PresentationPanel` | SC-008 |
| FR-036 | `Seraphis_PresentationChangesNoParameter` | SC-030 |
| FR-037 | `Seraphis_PresentationTabSelection` | SC-011 |
| FR-038 | `Seraphis_PresentationOptionMenus`, `Seraphis_PresentationTooltips` | SC-016, SC-019 |
| FR-040 | `Seraphis_PresentationThreads` | SC-031 |
| FR-043 to FR-045 | `Seraphis_PresentationLifecycle` | SC-026 |
| FR-048 | `Seraphis_PresentationSchemaRevision` | SC-004 |

The line at :871-872 gains: "On Seraphis: `Seraphis_PresentationPanel`, SC-008 of `specs/krate-demo-phase13/spec.md`."

---

## 5. Dependencies

Nothing is added. What the phase uses, all vendored or already pinned:

| Dependency | Version | Used for | Verified in |
|---|---|---|---|
| VST3 SDK with VSTGUI | submodule `extern/vst3sdk`, `v3.7.3_build_20-19-g3cdf9ca` | menus, modal sessions, view sizes, dirty rectangles | `vstgui4/vstgui/lib/cframe.cpp:1046-1092`; `cview.cpp:1003-1021`; `cviewcontainer.cpp:336-355`, :776-804; `platform/common/genericoptionmenu.cpp:542-600`; `controls/csegmentbutton.cpp:81`; `plugin-bindings/vst3editor.cpp:452-455` |
| `krate_presentation_vst3` | contract 1.0 | contract types, codec, transport adapter | `plugins/shared/CMakeLists.txt:188-199` |
| nlohmann/json | as fetched by the root `CMakeLists.txt`; no new fetch | request documents in the tests, linked PRIVATE to `seraphis_tests` as `profundum_tests` does (`plugins/profundum/tests/CMakeLists.txt:194`) | used, not changed |
| Catch2 | as fetched by the root `CMakeLists.txt` | the cases | used, not changed |
| TypeScript 6.0.3, Vitest 5.1.2, Node ^24.12.0 | `apps/krate-demo/package.json` | FR-063 | only APIs already in the code |
| Node built-ins (`node:test`, `node:child_process`, `node:fs`) | Node 24 | evidence scripts; they import the host session's `.ts` files directly, as `specs/krate-demo-phase5/evidence/lane-w5-window.mjs:51` does | in use |
| FFmpeg with `ddagrab` | 9.1 on the lane machine | lane W13 | the arguments of `apps/krate-demo/probes/capture/ffmpeg-probe.mjs:91`, proven by `specs/krate-demo/probes/results.md` P1-15 and P3-09 |
| pluginval | `tools/pluginval.exe` | lanes B13, U13 | in use |

No model SDK, speech SDK, MCP library, OBS or input library.

---

## 6. Safety

1. **Loading.** Gate cases build the controller in process and load no bundle. Lanes load
   `build/krate-demo-probes/VST3/Release/Seraphis.vst3` or the OFF bundle in its own tree, by path. `openHostSession` refuses a
   system folder before it starts the host (`apps/krate-demo/src/host/adapter.ts:704`).
2. **Settings, inside a presentation case.** `PresentationSession` (§7.1) is the only presentation test code that creates a
   controller or an editor. It redirects the settings folder (`tests/test_helpers/scoped_settings_dir.h`), writes
   `Krate Audio/Seraphis/update_state.json` with `last_check_epoch` = now before `initialize`, keeps the zoom in memory, and
   points the preset manager at temporary folders (`controller.h:200`). Its destructor checks the seed and the folder (SC-039).
3. **Settings, around every run.** The existing editor cases redirect nothing. Every process that runs `seraphis_tests` in
   either tree, or loads Seraphis' bundle, therefore starts through `evidence/test-profile.mjs`: a fresh `APPDATA`,
   `LOCALAPPDATA` and `USERPROFILE` under `F:/tmp/krate-demo-phase13/`, seeded with `seedUpdateState(appData, 'Seraphis', now)`
   (`apps/krate-demo/probes/driver/launch-env.mjs:102`). A changed seed makes the run red with `GATE RED settings: ...`.
4. **Written files.** Tests: a temporary folder. Lanes: `F:/tmp/krate-demo-phase13/` and `evidence/records/`.
   `gen-screenshots.js` always gets `--out`. Each script deletes only folders it made itself, by full name.
5. **The never-shown window** has no `WS_VISIBLE`, is never passed to `ShowWindow` and lies outside the desktop (P11 PD12).
   In-process events go to `CFrame::dispatchEvent`; nothing is posted to Windows.
6. **Stopping.** Gates start no host. W13 ends each session with `shutdown()`, which releases notes, closes the editor and ends
   the process; the session's own kill is the fallback, and `finally` always reaches one of them. W13 plays no note.
   SC-031 releases its notes before it stops its render loop.
7. **Installing.** Only U13's OFF bundle build, after the user unloaded the plugin and `--plugin-unloaded` was given. A13, B13
   and U13's base tree check `VSTWORK_COPY_TO_VST3_FOLDER` and `VSTWORK_INSTALL_PRESETS` in the CMake cache first.
8. **The user's repository is only read.** U13's base checkout is a clone with its own configuration. No script of this phase
   runs `git config`, `git submodule` or `git worktree` in the repository itself, and U13 compares the repository's
   `.git/config` byte for byte before and after.
9. **Never in a test:** operating-system input, a shown window, the network, ProgramData, a system plug-in folder, a bundle
   target built by an agent.
10. **No position leaves the plugin.** The facade's rectangles are private. SC-007 searches every document for coordinates,
   tag numbers and class names.

---

## 7. Test plan

### 7.1 Files

All new C++ tests lie in `tests/unit/presentation/`, namespace `SeraphisTest`, executable `seraphis_tests`, compiled only when
the option is ON. No new executable, so the allocation-override and SIMD-pin rules for new test executables do not apply.

| File | Content |
|---|---|
| `presentation_test_window.{h,cpp}` | the never-shown parent window, `pumpUntil(predicate, 10 s)`; the only file with `windows.h`. As in Profundum's file (`presentation_test_window.cpp:26-30`), a static initialiser calls `CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)`, never uninitialised, so COM is up before any case initialises VSTGUI: VSTGUI creates its WIC factory once, at that moment, and in-frame menus need it |
| `presentation_session.{h,cpp}` | `PresentationSession`, `SessionEditor { Real, Headless, None }`, transport calls and typed helpers, events, edits, clock, zoom and content scale, `drain()`; and **a second editor**: `openSecondEditor()`, `closeEditor(which)`, `frame(which)` |
| `presentation_test_access.{h,cpp}` | `PresentationTestAccess`: seams, tick count, `raiseSchemaGeneration`, `rebind`, stored menu session |
| `presentation_oracle.{h,cpp}` | expected rectangles, expected shown parts, state and events, from the live views, never from the code under test |
| `presentation_conformance_checks.{h,cpp}` | the six checks of P11 §7.1 plus `checkPanel`, against `ConformanceHooks`; no Seraphis header (FR-059) |
| `*_test.cpp` | the cases of §7.2 |

```cpp
/// Expand and collapse of each panel in the schema: the state event before the terminal event, `expanded` in the state
/// at that moment, a repeated request without a state event, and `visible` of the panel's children unchanged by both.
void checkPanel(const ConformanceHooks& hooks);
```

`checkPanel` finds the panels in the schema, so it does nothing special for Seraphis. It is new, because no product plugin
had a panel before.

**Running them:** the command of the spec's "Success criteria", through `evidence/test-profile.mjs`, with
`--base <phase base> --share 4`. A case above 15 s in its first run is split into cases with the SC's name plus a suffix, as
Phase 11 did for menus and tooltips; none is tagged `[long]` or `[wallclock]`.

### 7.2 The cases

Tags `[seraphis][presentation]`; SC-026 to SC-028 and `Seraphis_PresentationPresetBrowserNested` also `[lifecycle]`. Lane: native, run by agents. Every sub-check of the
Phase 11 counterpart applies too (spec, table before SC-001).

| SC (FR) | Case | File | How it asserts |
|---|---|---|---|
| SC-001 (007-010) | `Seraphis_PresentationDiscovery` | `presentation_schema_test.cpp` | `checkDiscovery`; the report field by field; both with and without an editor |
| SC-002 (011-016) | `Seraphis_PresentationSchemaMatchesEditor` | same | table to tree and tree to table; seeded with `rebind` on a table with one wrong key and with one row left out |
| SC-003 (013, 017) | `Seraphis_PresentationRelatedParameters` | same | the 107 IDs against the VST IDs of the bound views and against `getParameterInfo` titles; seeded one-character difference |
| SC-004 (018, 039) | `Seraphis_PresentationSchemaRevision` | same | listing equal; file set; both guards; seeded missing and surplus file |
| SC-005 (017) | `Seraphis_PresentationElementText` | same | lengths, forbidden text with a seeded hit per rule; labels from the live strip, handle and toggle; the covered set computed from live rectangles, then compared with the rows that hold the sentence |
| SC-006 (010, 021, 039) | `Seraphis_PresentationErrors` | `presentation_errors_test.cpp` | `checkErrors`; ten codes; the seven precedence pairs; state equal after each |
| SC-007 (039) | `Seraphis_PresentationBounds` | same | `checkBounds` with Seraphis' tag numbers and class names as forbidden text |
| SC-008 (011, 020, 024, 025) | `Seraphis_PresentationPanel` | `presentation_panel_test.cpp` | `checkPanel`; seven pages; the receiver reads the live view and queries the state inside `action_completed`; the handle's value after every change; `holdDrawer` gives `panel_not_moved` for `expand` and for `collapse`, and the handle's value still agrees with the real drawer; a tab press that opens the drawer, a handle press that collapses it, then a reset: no state event, and the handle's value is 0 |
| SC-009 (022) | `Seraphis_PresentationPanelByUser` | same | value set and `valueChanged()` on the live handle and strip, one drain, exact events without `operationId` |
| SC-010 (026, 027) | `Seraphis_PresentationPanelSideEffects` | same | 12 menus, tooltips of page elements, 8 highlights; exact event order; the mouse-down through `CFrame::dispatchEvent`. Arms of their own: a tooltip on `drawer.handle` and one on a tab of the strip stay, in the frame and in the state, without an event, after a collapse by the API and after one by the user; a header menu and the browser stay open |
| SC-011 (012, 029, 030), SC-043 (1) | `Seraphis_PresentationTabSelection` | `presentation_tabs_test.cpp` | 42 changes × 2 drawer positions; page visibility, strip value, state; `getViewSize()` of the drawer is the same before and after each of the 84. On each of the five pages that have a menu, with the drawer open: menu open, tooltip shown, highlight set, then the page is left once by a `select` and once by a user-side change. The event list is compared exactly: popup, tooltip, highlight, then the tab change, all with the `operationId` of the `select` and before its terminal event, or all without one. One offscreen render of the strip per target page: the accent colour in the new segment, not in the old |
| SC-012 (028, 034) | `Seraphis_PresentationHighlightRects` | `presentation_highlight_test.cpp` | groups of 8; drawer positions × 5 zoom steps × 3 scales; 0.01 units, 0.05 px; hit test with and without the overlay |
| SC-013 (021, 028, 037) | `Seraphis_PresentationNotShown` | same | the refused sets equal the oracle's sets of 99 and 6; no-op rules with the test clock; equal renders around `clear_highlight` |
| SC-014 (035) | `Seraphis_PresentationHighlightLifecycle` | same | test clock; overlay count in the frame 0 after each clear |
| SC-015 (032, 034) | `Seraphis_PresentationHighlightPixels` | same | two offscreen renders with P11 SC-033's tolerances; no digest |
| SC-016 (031, 033) | `Seraphis_PresentationOptionMenus` | `presentation_menus_test.cpp` | 14 menus: pending, drawn, in frame, closed, one at a time, stale session, 0 edits |
| SC-017 (031) | `Seraphis_PresentationMenuPicks` | same | `CDataBrowser` row and Return through `dispatchEvent`; one edit triple; six followers including a collapse |
| SC-018 (032) | `Seraphis_PresentationPresetBrowser`, `Seraphis_PresentationPresetBrowserNested` | `presentation_popup_test.cpp` | API and own button; one `open` after the own close; exactly one browser in the frame after every step; child order, also for an overlay added while the browser was hidden; the Presets button opens with one press after an API close; folder listing equal. **Nested:** a test view added to the open browser gets a mouse-down through `CFrame::dispatchEvent`. Its handler sends `close`, `open` and a reset and pumps the message loop until all three have `completed`, as the loop of the Import dialog would, and returns. The test view has not been destroyed meanwhile, the browser is still the same child of the frame, closed, and `onSearchTextChanged("")` on it works. A13 runs it under AddressSanitizer |
| SC-019 (016, 028, 036) | `Seraphis_PresentationTooltips` | `presentation_tooltip_test.cpp` | 117 texts against the parsed `editor.uidesc`; placement; hover event on strip and slot bar first |
| SC-020 (020, 022, 044, 045) | `Seraphis_PresentationStateAndEvents` | `presentation_state_test.cpp` | `checkStateEqualsViews`, `checkEventRules`; script of host and user steps; exact event list; no `selectedTab` in the raw document |
| SC-021 (023, 038) | `Seraphis_PresentationResetAndRestore` | same | 56 start states; 14 round trips in the same and in a new editor |
| SC-022 (037, 040) | `Seraphis_PresentationSetState` | same | one section per bullet; every result compared |
| SC-023 (041) | `Seraphis_PresentationPendingOpen` | `presentation_popup_test.cpp` | six followers, each through both operations; timeout and cancel; no menu left, 0 edits |
| SC-024, SC-043 (2) (042, 064) | `Seraphis_PresentationLook` | `presentation_tooltip_test.cpp` | theme fields one by one; renders within 8 of 255; background RGB of `panel`, alpha 254. **Red first**: recorded once with the alpha limit left out |
| SC-025 (044, 046) | `Seraphis_PresentationOperations`, `Seraphis_PresentationSchemaChanged` | `presentation_state_test.cpp` | the 257th; 256 records; identifiers across editors and across `terminate` / `initialize`; the raw `schema_changed` document |
| SC-026 (010, 031, 049, 050, 052) | `Seraphis_PresentationLifecycle` | `presentation_lifecycle_test.cpp` | `checkLifecycle`; both `terminate` paths; `onOperationEnded` sees the open operation once; menu at close; headless `popup_not_shown`; a section with the zoom menu and one with a menu shown as the SDK shows its right-click menu, open while the API opens and closes a menu and while the editor closes |
| SC-027 (051) | `Seraphis_PresentationTwoEditors` | `presentation_two_editors_test.cpp` | each bullet of the spec; views of both frames compared |
| SC-028 (007, 052) | `Seraphis_PresentationDestroyDuringRequests` | `presentation_lifecycle_test.cpp` | 200 and 50 rounds; the held response stream; reference count |
| SC-030 (004, 024, 043) | `Seraphis_PresentationChangesNoParameter` | `presentation_threads_test.cpp` | all values and state bytes; `editMessageSendCountForTest` |
| SC-031 (047, 048) | `Seraphis_PresentationThreads` | same | 1,000 operations; both counters with seeded negatives; 20 cloud frames during the run |
| SC-039 (053) | the session's destructor, and `Seraphis_PresentationSessionIsolation` | `presentation_lifecycle_test.cpp` | the pure comparison, called on a changed seed and on an extra file |

### 7.3 Proofs outside the presentation cases

| SC | Lane | How |
|---|---|---|
| SC-009, SC-027 (existing cases) | native | `Seraphis_DrawerTab_ClickOpensACollapsedDrawer` and `Seraphis_MultiEditor_RefcountGatesCorrectly` are in the full runs of SC-032, both trees |
| FR-057 | native | `Seraphis_Phase11_ViewSurface_IsExactlyThreePlusSubController`, amended below, both trees |
| SC-028, sanitizer half | lane A13 | §10 |
| SC-029 | lane W13 | §10 |
| SC-032, SC-033, SC-035 (warnings) | native, by an agent, alone | `evidence/off-tree.mjs` (below) |
| SC-034 | tooling | the seven lints; the scope check of `phase13-sources.test.mjs` (PD13) |
| SC-035 (tidy) | tooling | reconfigure `build/windows-ninja` so that the new files are in its database, then the spec's command |
| SC-036, SC-037 | lanes B13, U13 | §10 |
| SC-038 | CI | §8.4 |
| SC-040 | orchestrator (`node --test`) | `evidence/phase13-sources.test.mjs` |
| SC-041 | orchestrator (Vitest) | below |
| SC-042 | lanes B10, C10, B11, B12, C12 | §10 |

**The roster test** keeps arms 1 and 2 as they are, except that arm 2 leaves out headers named `presentation_*`. A new
section, "arm 3", scans exactly those headers with the same parser:
- exactly two clauses with the base `VSTGUI::CView`: `PresentationHighlightView` and `PresentationTooltipView`;
- every other base is `VSTGUI::OptionMenuListenerAdapter`;
- the first directive after `#pragma once` is `#if KRATE_PRESENTATION_API`, its `#endif` is the last line of code, and nothing
  else stands outside;
- one seeded corpus per rule that must fail: a third view class, another base, a line outside the guard.

It reads files, so it runs in the OFF tree too, where the classes are not compiled.

**`evidence/off-tree.mjs`** follows `specs/krate-demo-phase11/evidence/lane-o11-off-tree.mjs`:
1. refuses unless `build/windows-x64-release` is OFF and `build/krate-demo-probes` is ON with installs OFF;
2. for each tree: removes the object folders of `seraphis_core` and `seraphis_tests` there (by full name), makes one capped
   build of `seraphis_tests`, checks the log with `tools/check-build-warnings.js`, and requires that it names
   `controller.cpp`;
3. runs SC-032's filter in each tree through the profile wrapper, and requires the two named cases in the shard logs;
4. runs `Seraphis_BlockRate_ReferenceFingerprint` by name in each tree with `BLOCK_RATE_FINGERPRINT_DIR` set to a scratch
   folder, and compares the two files.

**SC-041.** Cases go into `apps/krate-demo/tests/unit/engine-presentation-tracker.test.ts` (the rule itself, each bullet,
`resync` included) and `engine-presentation-visible-changes.test.ts` (the take's `visibleChanges` entries through the
engine). Its schema has a panel already; a tab and a control below it are added for "two levels below". They are written
first and their red run on the unchanged engine is recorded in `evidence/records/sc-041-red.md`.

**`phase13-sources.test.mjs`**, one test per rule of SC-040, each called first on a seeded negative in memory:
- the OFF text of every file of `src/` that exists at the phase base: `#if KRATE_PRESENTATION_API` blocks resolved as OFF,
  comments and white space removed, then compared with `git show <phase base>:<file>`;
- the include, Win32, `SendInput` and window-message rules; no presentation header under `src/processor/`;
- no presentation test, the window helper included, calls `ShowWindow` or passes `WS_VISIBLE` (pattern:
  `phase11-sources.test.mjs:154`);
- no guarded file calls `IPlatformFrame::showTooltip` (pattern: `callsPlatformTooltip`, :131);
- only `presentation_session.{h,cpp}` creates a controller or an editor (pattern: `sessionProblems`, :176). The rule also fails
  when it finds no creation there, because then it proves nothing;
- no `.cpp` file under `src/` and no `src/controller/presentation_*.h` declares a class with a view base: `VSTGUI::CView`, any
  other `VSTGUI::C...` class or `Krate::Plugins::ArcKnob` (DS11). The roster test reads only the headers of `src/ui/`. Seeded
  negatives: one of each file kind;
- of the files under `tests/` that exist at the phase base, only `tests/unit/controller/custom_view_test.cpp` and
  `tests/CMakeLists.txt` differ, and in the first only the roster case and its own helpers (today :1636-2107) (SC-032). Seeded
  negatives: a changed assertion in another file, and one in another case of the same file;
- no product call of `raiseSchemaGeneration`, `rebind` or `holdDrawer`;
- every declared conformance check is called in a listed case;
- Appendix A and the listing in both directions; the review file; the "Proved by" names; the lock file;
- `compliance.md`, `CLAUDE.md` and the two roadmap edits hold what FR-054 to FR-062 ask;
- the listing files after the closing commit; the scope list of SC-034 and the commit subjects, by the three rules of PD13.

### 7.4 Order: failing test first

1. T001: `records/start.md` (phase base, starting status, ODR search), the spec corrections of §0. It stops when
   `plugins/`, `apps/krate-demo/`, `tools/` or `.github/` holds an uncommitted change.
2. FR-063, on its own: tests red, change, green.
3. Test window, session with a controller that has no provider, schema table: SC-001 to SC-005 red, then green. The review and
   the listing.
4. The drawer: `checkPanel` and SC-008 red against a facade whose `setDrawerOpen` does nothing.
5. Menus and look (SC-024 red without the alpha limit), then highlights, tooltips, browser, set-state, pending opens.
6. Lifecycle, two editors, threads, sweep.
7. The roster amendment: red as soon as `presentation_overlays.h` exists, because the old arm 2 counts five views.
8. Documents, CI, `off-tree.mjs`, lints, tidy.

### 7.5 FRs without a case of their own

FR-001 to FR-003, FR-005 and FR-006: SC-034, SC-036, SC-037, SC-040. FR-019, FR-054 to FR-062: SC-040. FR-058: SC-038.
FR-059: the include rule and the "called" rule of SC-040. FR-065: SC-042.

---

## 8. Build integration

### 8.1 CMake

`plugins/seraphis/CMakeLists.txt`, between `krate_plugin_core(...)` (ends :60) and `smtg_add_vst3plugin` (:62):

```cmake
# Krate Demo (user ruling R-OPT): the Presentation API, Windows presentation builds only.
if(KRATE_PRESENTATION_API)
    target_sources(seraphis_core PRIVATE src/controller/presentation_schema.h ... src/ui/presentation_editor.cpp)
    target_link_libraries(seraphis_core PUBLIC krate_presentation_vst3)   # PUBLIC: controller.h's layout depends on it
endif()
```

`plugins/seraphis/tests/CMakeLists.txt`, between `catch_discover_tests` (:190) and `krate_test_pch` (:193):

```cmake
if(KRATE_PRESENTATION_API)
    target_sources(seraphis_tests PRIVATE unit/presentation/... )
    target_link_libraries(seraphis_tests PRIVATE nlohmann_json::nlohmann_json)
    target_compile_definitions(seraphis_tests PRIVATE SERAPHIS_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
endif()
```

- Test files are wrapped with `tools/wrap-test-unity.js`, except `presentation_test_window.cpp`: a file without the marker is
  left out of the unity batches (`cmake/KrateTestUnity.cmake:74-82`), so the macros of `windows.h` reach no other file.
- The root `CMakeLists.txt` does not change. No new target, so no install rule.

### 8.2 Trees

| Tree | Option | Installs | Used for |
|---|---|---|---|
| `build/krate-demo-probes` | ON | OFF | presentation gate, ON half of SC-032, B13, W13 |
| `build/windows-x64-release` | OFF, never ON | ON | `seraphis_tests` by agents; the bundle only in U13 |
| `build/windows-ninja` | ON | OFF | clang-tidy |
| `build-asan` | ON | OFF | A13 |
| the base checkout's own tree | OFF | OFF | U13 |

Every build is capped: `-- -m:2 /nr:false`. One heavy job at a time.

### 8.3 Scripts and tools

- `package.json`, the clang-tidy scripts and the scan roots do not change. `run-clang-tidy.ps1` (:251-262) and `.sh`
  (:188-189) have a `seraphis` target over `src` and `tests`; `tools/affected-tests.js:49` and `tools/tidy-changed-files.js:40`
  already scan `plugins/`, and `header-consumers.js` uses the same graph.
- Gate lanes: **native** (`seraphis_tests`, `[presentation]` in the ON tree; the full filter once in each tree through
  `off-tree.mjs`), **orchestrator** (`npm run typecheck`, `npm run lint`, the engine's Vitest files; `node --test` on the
  evidence folder's `*.test.mjs`), **tooling** (lints, warnings, tidy).

### 8.4 CI, `demo-ci.yml`, job `native-windows`

1. "Build native targets" (:272-280): add `Seraphis seraphis_tests`; the notice names it.
2. "Presentation bundle check positive control" (:295-303): add `Seraphis.vst3` to the loop; the notice names it.
3. A new step "Run Seraphis editor and presentation tests" after Profundum's (:332-345), the same script with
   `APPDATA: ${{ runner.temp }}/seraphis-profile`, the seed under `Krate Audio/Seraphis`, a seed copy of its own name, `--out`
   to a folder of its own, and the filter
   `"[presentation]$T,[ui]$T,[lifecycle]$T,[controller]$T,[cloud_view]$T,[drawer]$T"`. The exclusions stand in every part,
   because Catch2 binds them to their own part. It carries `# gate-all-ok: CI, six tag groups`.

The job's 60 minutes stay. `tools/lint-gate-mirrors-ci.js` is run after the edit; the mirror in
`tools/hooks/guard-ci-gates.js` changes only if it asks. The evidence tests are not a CI step, as in Phase 11.

| SC | Job that proves it |
|---|---|
| SC-038, ON | `demo-ci.yml` `native-windows` |
| SC-038, no presentation code in the published bundle | `ci.yml` `build-windows` (:713-758, `seraphis` is already in its list :732) |
| SC-032, OFF, again | `ci.yml` `test-windows`, as today |

---

## 9. Plugin-side changes

- **Seraphis only**, the files of §2.1. Profundum, `plugins/shared` and `dsp` do not change.
- **`editor.uidesc`: no change**, so no XSLT transform. Every row can be found with today's tags, classes and pages (§3.2). If
  a task finds one that cannot, it stops and reports.
- **No** parameter, state byte, preset, processor, engine or DSP change. `drawer_container.*` and `edit_sub_controller.*` are
  not touched.
- **Lints that must stay green:** the seven of SC-034. `Seraphis_Phase11_UsesNoPlatformApi` scans the new `src/ui/` files as
  they are; `getPlatformFrame` is none of its tokens.
- **Can the published look change?** No: with the option OFF none of it is compiled. Lane U13 proves it by pixels. The images
  under `plugins/seraphis/images/` are not regenerated.

---

## 10. Lanes that need the user or the main loop

No agent runs one, and none is in a gate. Every script writes `records/lane-<id>/result.json` with HEAD, phase base, steps,
hashes, `passed` and `lastLine`; it exits 0 (passed), 1 (a check failed) or 2 (nothing started) and refuses on a busy machine.
`evidence/lanes.md` has an entry for each. The scripts' pure rules have tests beside them (`lane-*.test.mjs`), which are in the
orchestrator gate.

`evidence/lane-common.mjs` re-exports Phase 10's helpers and defines this phase's records folder, `phaseBase()` and
`requireLaneRecord(name, head)`. `evidence/test-profile.mjs` is Phase 11's wrapper with the plugin name `Seraphis` and the root
`F:/tmp/krate-demo-phase13`; Phase 11's own file has `Profundum` as a constant (`test-profile.mjs:19`) and is not changed. So
the lanes use `cappedBuild`, `runLogged`, `warningCheck` and `bundleCheck` of Phase 11's `lane-b11-build.mjs`, but not its
`runProfiled` or `pluginvalRun`, which start with Profundum's profile.

| Lane | First | Script | What it does | Record |
|---|---|---|---|---|
| **A13** | nothing else running | `lane-a13-asan.mjs` | configures `build-asan` (VS 2022, `ENABLE_ASAN` and the option ON, installs OFF), capped **Release** build of `seraphis_tests` with `/Zi`, `[presentation][lifecycle]` through `run-gate.js` and the profile; 0 AddressSanitizer reports and the listed number of cases. As Phase 11's `asan-lifecycle.mjs` does (:9-17), it checks the cache switches after the configure and that the Release project writes a program database, and it puts the directory of the tree's `cl.exe`, which holds `clang_rt.asan_dynamic-x86_64.dll`, first on PATH for the build and for the runs. Without that the build fails, because `catch_discover_tests` starts the executable | `records/lane-a13/` |
| **B13** | code committed; installs OFF | `lane-b13-build.mjs` | capped build of `Seraphis` and `krate_demo_host`; `check-presentation-absent.js` exits 1; pluginval strictness 5 by path with a profile; hashes; the system VST3 folder's listing equal before and after | `records/lane-b13/` |
| **W13** | the user has unlocked the desktop and turned notifications off; B13 passed for HEAD; FFmpeg; `npm ci` in `apps/krate-demo` | `lane-w13-window.mjs`, then `--judge` | below | `records/lane-w13/`: `result.json`, events, 38 frames, `judgement.md` |
| **U13** | **the user unloads Seraphis from every host**; `--plugin-unloaded` | `lane-u13-off.mjs` | below | `records/lane-u13/` |
| **B10, C10, B11, B12, C12** | the phase is committed; each lane's own preconditions; the user's desktop session for C10 and C12 | the scripts of Phases 10, 11 and 12, unchanged, in this order | B10 and C10 record with the changed engine; B11 first, because B12 refuses when `plugins/` changed after B11's record (`lane-b12-build.mjs:49`) | their own `records/` folders |
| **CI** | **the user** opens the one roadmap pull request | none | §8.4 | job log lines in `compliance.md` |

Order: code, A13, B13, W13, U13, then B10, C10, B11, B12, C12, then CI. **Records are committed after a group of lanes, not
between them**, because a build lane's record counts only for the HEAD it names.

**W13.** Per zoom step (100, 150), one session:
1. `openHostSession` (`apps/krate-demo/src/host/index.ts`) with the build-tree bundle, Seraphis' processor class ID, an empty
   preset map, a one-entry parameter map (Master Gain, ID 0), and two seeds under `Krate Audio/Seraphis/`:
   `update_state.json` with `sessionStartKeys: ['last_check_epoch']`, and `ui_state.json` with the zoom. The session itself
   puts `APPDATA` and `USERPROFILE` into its marked folder. The shape is lane W5's
   (`specs/krate-demo-phase5/evidence/lane-w5-window.mjs:85-96`).
2. `captureState()`, then `presentation.openEditor(title)`, content scale 1, `measureWindow`: the client area must be
   1000 × 700 times the zoom. The host keeps its editor window topmost (`editor_window.cpp:198-201`).
3. Discovery through `presentationApi`: version, `panel_expansion`, 245 elements.
4. The table `FRAMES`: 19 entries `{ slug, shows, steps, cleanup }` in the order of SC-029. For each step: request,
   `waitForOperation`, and the terminal event seen in `onEvent`. Then the capture (`ddagrab`, cropped to the client area),
   and only then the next request, a state query of step 5 included. Clean-up steps run after the capture.
5. Per `expand` and `collapse`: the state event before the terminal event, the same `operationId`, no state event without one.
   **State queries** through `presentationApi.getState` (`apps/krate-demo/src/host/presentation-api.ts:45`), each after the
   step's capture, or right after its terminal event when the step has none. `drawer` must report `expanded` true after the
   first `expand`, false after the `collapse`, true after the second `expand` and false after the reset. After each `select`
   the selected page must report `selected: true` and the other six `false`; after the reset that page is `page.cloud`. The
   answers go into `result.json`; a mismatch or an error answer fails the lane.
6. Reset, frame 19 and its state query, `captureState()` equal to the first one, `shutdown()` with the outcome `stopped`, seeds unchanged.
7. `judgement.md` lists the 38 frames with their question. The main loop answers; `--judge` passes the lane only when every
   answer is yes.

A pause of 300 ms before each capture lets the window paint, as in W11. **It makes W13 blind to a short delay:** a drawer that
reaches its rectangle up to 300 ms after `completed` gives a correct frame. W13 proves that the drawer is right on the real
window and that nothing of the old position remains. That `completed` never comes before the move is proven only by SC-008,
which reads the live rectangle inside the event receiver. `lanes.md` says both.

**U13.**
1. Refuses without `--plugin-unloaded`, when a Krate plugin is loaded, or when the work drive has too little free space for
   the base tree (the script states the number it measured from the ON tree).
2. Base checkout: a **clone with a configuration of its own**, never a linked worktree, without the network:
   - `git clone --shared --no-checkout F:/projects/iterum F:/tmp/krate-demo-phase13/base`, then in the clone
     `git checkout --detach <phase base>`. `--shared` neither copies nor hard-links an object of the repository.
   - In the clone: `git submodule init`, `git config submodule.extern/vst3sdk.url file:///F:/projects/iterum/extern/vst3sdk`,
     `git -c protocol.file.allow=always submodule update`. The same in `base/extern/vst3sdk` for its seven submodules, each with
     `file:///F:/projects/iterum/extern/vst3sdk/<name>`.
   - The lane requires that `git submodule status` in the clone's SDK names the same seven commits as in the repository, and
     that the repository's `.git/config` is byte-equal to what it was before the clone. It compares the file again at the
     end. A difference fails the lane.
   - Tried out for this plan on 2026-12-25 with `cc9928aec`: the seven commits were the same, `.git/config` was unchanged, and
     the checkout took 917 MB and about two minutes.
   - The recipe of `specs/krate-demo/probes/records/SC-030/local.md` is not used: its `git config` in a linked worktree writes
     into the repository's own `.git/config`. Its first use is still there: `submodule.extern/vst3sdk.url` is
     `F:/projects/iterum/extern/vst3sdk`, where `.gitmodules` has the address on GitHub. `lanes.md` notes it, so that the main
     loop tells the user. No script and no agent repairs it.

   The clone is configured OFF with both install switches OFF and with `FETCHCONTENT_SOURCE_DIR_<NAME>` for each `<name>-src` folder
   of `build/windows-x64-release/_deps`, so nothing is downloaded. Capped build of `seraphis_tests` only.
3. Capped builds: `Seraphis` and `seraphis_tests` OFF, `seraphis_tests` ON.
4. Bundle check exits 0; pluginval strictness 5 with a profile.
5. Without a build in between: base, OFF, ON, base again. Base uses its checkout's own `tools/gen-screenshots.js`; all four
   get `--no-build`, `--build-dir`, `--out` and a profile.
6. The two base renders must be equal, else exit 2 and "repeat the run". Then OFF against base and ON against base,
   difference 0 (`compareFolders` of Phase 11's `lane-u11-off.mjs:117`).
7. Deletes the one folder it made, `F:/tmp/krate-demo-phase13/base`, by its full name, and compares `.git/config` again.

Not needed: an authoring trial, voice files, the CPU lane.

---

## 11. Risks

| # | Risk | Mitigation |
|---|---|---|
| R1 | A drawer element is reported as moved before the picture shows it | the rectangle is read back before `completed`; SC-008 checks it inside the event receiver, which is the only proof. W13 shows only a drawer that is still wrong 300 ms later (§10) |
| R2 | An overlay stays behind when the drawer moves | `setDrawerOpen` refreshes at once; every tick refreshes; SC-012 and SC-013 |
| R3 | The user's change and an API request meet in one tick | the tick first reports outside changes, then applies; one `describe` order for all |
| R4 | Closing the unserved editor leaves a dangling view | the facade holds only views of the served frame and is destroyed before that frame; the browser belongs to its frame, and the controller forgets it at an API close; SC-027 and A13 |
| R5 | A request destroys the preset browser while its Import dialog is open, with one of its functions on the stack | no code of this phase removes a browser (§3.9, PD8); the nested case of SC-018, also in A13. The published `togglePresetBrowser` still removes one (`controller.cpp:466-473`): with two editors, the first one's Presets button can do that under the dialog of the second. That is a fault of the published plugin; `compliance.md` notes it beside the follow-ups of FR-060 |
| R6 | The first capture-relevant picture after a collapse shows remains of the page | VSTGUI invalidates the old rectangle (§3.9); W13 frame 9 is judged for it |
| R7 | The menu theme changes the zoom menu and the right-click menu too | intended and written down (PD6, plugin `CLAUDE.md`); SC-026 |
| R8 | 128 × 2 × 5 × 3 rectangles or 56 resets take too long | groups of 8 stay shown across scales; split by the 15 s rule |
| R9 | FR-063 hides a real picture change | it needs all three: only the highlight differs, it was removed, a container above is collapsed; SC-041 has each counter-case |
| R10 | Phase 16's commits land in between and confuse the scope checks | only its commits under `apps/krate-demo/` are left out, and only when they name it (PD13); T001 stops on uncommitted changes of others |
| R11 | `native-windows` runs over 60 minutes | seen on the pull request; splitting the job is a follow-up (spec, Review note 6) |
| R12 | The two base renders of U13 differ | exit 2, repeat; it is a statement about the machine, not about the code |
| R13 | The base tree of U13 fills the work drive | the free-space check in step 1; only one test target is built; the folder is deleted at the end |
| R14 | `HEAD`-bound lane records expire through a commit | the order and the commit rule of §10 |
| R15 | Someone edits the editor and not the table | SC-002 in CI and the rule in the plugin's `CLAUDE.md` |

---

## 12. Plan decisions and open questions

- **PD1.** The class structure is Profundum's, copied into namespace `Seraphis`. Two equal structures are what Phase 17 needs to
  extract the common part.
- **PD2.** A view is found by its place and its tag or class, because Seraphis' editor description has no labels and stays
  unchanged.
- **PD3.** The tooltips are derived from a flag per row and an index built at compile time.
- **PD4.** All tooltip texts are read once when the editor opens, not only the two that change under the mouse.
- **PD5.** `expand` and `collapse` always set the handle's value, also when the drawer is already there. That repairs a wrong
  chevron after a user's tab click and sends no event.
- **PD6.** The zoom menu is treated like the SDK's right-click menu: drawn in the frame, not reported, not closed by the API.
  FR-033 counts the 14 menus and the browser only.
- **PD7.** Availability, binding, no-op, capacity, shown part, change: the order in which one change is judged (§3.5). Capacity
  comes before `element_not_shown`, because the contract has it as its eighth check and the other is a failure of the
  execution.
- **PD8.** An API `close` hides the preset browser, as its own button does and as on Profundum, and makes the controller forget
  it. An API `open` or the Presets button shows the hidden one again. Removing it in the tick is not safe, because its Import
  dialog can be on the stack (§3.9). The API still never causes the two-click quirk of the published editor.
- **PD9.** Fault 1 does not exist here; the strip is still rendered in SC-011. Fault 2 is repaired with alpha 254.
- **PD10.** A13 uses Release with `/Zi` (§0).
- **PD11.** CI runs six tag groups in a step of their own, not the whole suite a second time.
- **PD12.** `checkPanel` is added to the conformance checks. Phase 17 takes it over for every plugin that has a panel.
- **PD13.** Commits of this phase have the words `phase 13` in their subject. Earlier phases did not always do that
  (`62dcef7db`, `3bf063c49`), so the scope check does not rely on it. It covers the range from the phase base to the closing
  commit, found as in `phase11-sources.test.mjs:61-73`; while that does not exist, to HEAD plus the working tree, minus the
  untracked files that `records/start.md` lists. Three rules:
  1. **Outside `apps/krate-demo/`** the whole diff counts, whatever a commit's subject says. A path of SC-034's list in it is
     red.
  2. **Inside `apps/krate-demo/`** a commit that names another phase and not this one is left out. Every other commit, one
     that names no phase included, may change only `src/engine/` and `tests/`.
  3. A commit that touches `plugins/seraphis/`, `specs/krate-demo-phase13/` or `apps/krate-demo/src/engine/` without `phase 13`
     in its subject is red. The main loop checks the subject before it commits.

  Seeded negatives: an unmarked commit that changes `drawer_container.cpp` (rules 1 and 3), an unmarked one that changes
  `plugins/shared/src/` (rule 1), an unmarked one that changes `apps/krate-demo/src/cli/` (rule 2), and one that names phase 16
  and changes `apps/krate-demo/src/engine/` (rule 3).
- **PD14.** Lane W13 uses the product host's session API and not the Phase 1 spike that W11 used, because the roadmap asks for
  the demo host.

**Open questions:** none.
