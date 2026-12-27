# Implementation Plan: Krate Demo Phase 19: Rollout to the Remaining Instruments

**Spec:** `specs/krate-demo-phase19/spec.md` (reviewed; its "Clarifications" are planning assumptions of the main loop, not rulings of the user)
**Date:** 2026-12-27. Read against `feat/krate-demo` at `47f75fba2`.
**Status:** DRAFT, revised after the first challenge round (Review notes). Nothing is implemented, built or run, except one reading of the five plugins' parameter lists (3.12).

## 0. Reading guide

Paths without a prefix are below `apps/krate-demo/`. `H/` is `plugins/shared/src/presentation/helper/`, `TH/` is `tests/test_helpers/`, `EV/` is
`specs/krate-demo-phase19/evidence/`, `P17/` and `P18/` are the `evidence/` folders of those phases, `VG/` is `extern/vst3sdk/vstgui4/vstgui/`.
`<p>` is a plugin's folder name, `<P>` its class name. PDn is a plan decision (section 13).

Line numbers are those of `47f75fba2`. Phases 25, 22 and 23 are built first and move many of them, so a task finds code by name (FR-061).

| You want | Read |
|---|---|
| What is built, and in which order | 1, 8.6 |
| Helper: scroll, rebuilt views, popups, tabs | 3.1 to 3.5 |
| Probe and shared test session | 3.6, 3.7 |
| `shownWhile`, families, hidden opt-in, preset values | 3.8 to 3.10 |
| Start preset and host changes | 3.11, 3.13 |
| Parameter numbers of the five plugins | 3.12 |
| Each plugin's table and special cases | 3.14 |
| Schemas and versions | 4 |
| The test behind an FR or SC | 7 |
| What the main loop and the user do | 10 |

### 0.1 Preconditions of the build stage

1. Phase 18 is closed and Phases 25, 22 and 23 are built. Task 1 checks this and returns `blocked` when one is missing (FR-061).
2. The Vorago slice starts only when `EV/vorago-ruling.md` holds the user's own yes (FR-059). Nothing else waits for it.
3. **The workflow's cleanup must not run early.** `node tools/clean-test-output.js --apply` runs when a stage closes
   (`.claude/workflows/krate-demo-phase.js:899-907`) and deletes `F:/tmp` and every build tree except three, so also `build/krate-demo-probes` and this phase's OFF
   tree. It is not run before the last lane of Phase 18 and the last lane of this phase have passed.

### 0.2 Corrections to the spec that this plan makes

None changes a requirement. Numbers 1 to 3 and 8 touch the wording of an FR or SC, so they are also in section 13 as questions.

1. **One read-only playhead of Gradus must be mapped.** FR-057 and SC-031 say that no read-only playhead is mapped. Gradus's "MIDI Delay Playhead" (3740) is
   read-only but **not hidden** (`plugins/gradus/src/parameters/arpeggiator_params.h`, about :1293-1300). The Phase 6 join demands every visible entry. So the
   rule is read as "no hidden read-only parameter is mapped", and 3740 is a single read-only entry.
2. **A hidden playhead without the read-only flag.** Gradus's 3811 "Seq Note Playhead" is registered hidden and automatable, not read-only (same file, about :1388-1393). It is not mapped.
   The sidecar test names it, so that "every writable step parameter" does not include it.
3. **The number of step parameters is higher than the scan's.** Gradus has 320 *hidden* writable step parameters, as the scan counted, and 256 visible ones (pins and the MIDI Delay lane): 576
   in total. Ruinae has 288. All are families.
4. **Every switch container fades, not only the ones that say so.** `UIViewSwitchContainer` has a default `animationTime` of 120 ms, and the creator changes it only when
   the attribute is present (`VG/uidescription/uiviewswitchcontainer.h`; `uiviewswitchcontainercreator.cpp:121-124`). `animation-time` stands in Ruinae's
   main container (`plugins/ruinae/resources/editor.uidesc:4368`) and Membrum's (:367); the others fade as well. The helper asks the container, not the table.
5. **Innexus follows a condition up to 30 ms late.** Its visibility is set from a 30 ms display timer (`plugins/innexus/src/controller/controller_view_sync.cpp`,
   about :362), not from `setParamNormalized`. Together with the host's drain an element can appear some 40 ms after the parameter was set. So the helper waits a
   short time before it says `element_not_shown` (3.4).
6. **Gradus's speed curve controls depend on something that is no parameter.** Eight curve editors, eight depth knobs, a label and a menu show only while the lane's curve is
   switched on (`plugins/gradus/src/controller/controller.cpp:506-538`), and that switch is stored in the plugin state, not in a parameter. `shownWhile` cannot say it. New exception
   E21: resolution `accepted`, with a scenario hint (FR-038).
7. **`src/ui/` does not exist in Innexus and Ruinae.** Their adapters lie in `src/controller/`, which FR-002 allows.
8. **`manual.html` has no lane in the spec's table.** `EV/projects/<p>/manual.html` is made by `tools/gen-site.js`, as in lane W18. Here it is the step `--manual` of
   lane M19 (section 10).
9. **`tests/unit/interfaces.test.ts` pins types that this phase extends**, as in Phase 18. The edits are listed in `EV/test-edits.md`.
10. **An older host does not refuse `flush`.** The spec's Contracts table says so (row "Host protocol"), but the host never looks at the parameters of `state.capture`
    (`host/src/host_methods.cpp:219-220`, :544), so an old `krate_demo_host.exe` would ignore the flag without a word, and the analysis would land in the take (DS9). The host therefore announces
    the ability in its capabilities, and the application checks it before a recording (3.11, 4.1). The first task corrects that table row.

---

## 1. Summary

The phase has one shared slice and five plugin slices.

**Slice 0, shared:**

- **Helper.** New row members and two new sources of a rectangle; a watcher that follows the life of bound views; requests that wait for a fade, a slide or a late
  parameter; named popups; `scroll_to`.
- **Probe and test session.** A condition hook, a list of page switches, new checks with seeded negatives; one session class for the five plugins.
- **Metadata and validator.** `shownWhile`, `parameterFamilies`, `mapsHiddenParameter`, `conditionValues`. A pure module replays the values of a segment and answers "which value
  has this parameter now, or is it unknown".
- **Engine.** `startPreset`: checked before the host starts, loaded, settled, compared, and part of every reset.
- **Host.** An output parameter list with its way to the UI thread, and `flush` in `state.capture`.
- **CI job, documents, evidence scripts.**

**Each plugin slice:** table, texts and adapter behind `KRATE_PRESENTATION_API`; identifier review; conformance and special tests; sidecar; lanes B19 and M19; examples and smoke
demo; lane R19; closing task.

**What does not change:** the demo file's schema, the Presentation API 1.0 wire, any `process()`, parameter, preset, state byte or `editor.uidesc`. No npm package or library is added.

**Size.** Ruinae is by far the largest: 747 mapped parameters, 168 presets, 18 tabs, ten rebuilt containers. Its catalog is estimated at about 850 KB pretty-printed, against 333 KB for the
largest one today. Risk K1.

---

## 2. Architecture

### 2.1 How a condition flows

```
plugins/<p>/demo/metadata.json   shownWhile, parameterFamilies, mapsHiddenParameter
        | src/metadata/sidecar.ts (shape) -> generate.ts (checks against dump + presentation schema)
        |                                 -> condition-sampling.ts (loads each factory preset in the host)
        v
snapshot (authoring view)        shownWhile, parameterFamilies, presets[].conditionValues
        |-> src/authoring/catalog.ts -> catalog.json: element.shownWhile, family once, preset.conditionValues
        |-> src/validator: indexCatalog expands families
        |       resolveSegment (known values, start mode)
        |       condition-values.ts (value name per action, or unknown)
        |       presentation-walk.ts (need: set_parameter)
        v
ValidatedDemo -> src/engine/compile.ts -> plan with the highlights that a change may end
```

The plugin never sees `shownWhile`. It decides from its live views, and SC-007 proves that both say the same.

### 2.2 How a start preset flows

```
run-configuration.json: startPreset
   -> validate: reads the member, marks the context "start values unknown"
   -> run: start-preset.ts checks paths and hashes            (no host yet)
        openSession -> host can flush? hashes still the same?
                    -> start-state.ts: loadPresetFile -> wait -> capture(flush) -> wait -> capture(flush)
                       equal? registerBaseline(state, { settleMs }) : start_state_unsettled
        each attempt: demo file, preset and dependsOn hashed again
        every resetToKnownState() = apply baseline -> wait -> capture(flush)
        an abort ends any of these waits; the session is then closed, not reset
```

### 2.3 Threads and processes

| Piece | Thread |
|---|---|
| Table, model, checks | any; immutable after construction |
| Adapter, bindings, watcher, provider, overlays | plugin UI thread |
| Transport entry point | any thread; the existing queue hands over to the UI thread at the 10 ms tick |
| `OutputParams::publishFromAudio` and the list given to the plugin | audio thread: no allocation, no lock |
| `OutputParams::drainOnUi`, `state.capture {flush}` | the host's UI thread |
| Decision to post a drain | the host's writer thread, as today (`host/src/process_loop.cpp:1174-1177`) |
| Orchestrator | the Node process, single-threaded |

No presentation operation runs on the audio thread, waits for it or blocks it.

---

## 3. Modules

### 3.1 `H/presentation_element_table.{h,cpp}`: new row members

All new members have defaults, so the tables of Profundum and Seraphis compile unchanged and their schema listings stay byte-equal.

```cpp
enum class RectSource : std::uint8_t { OwnView, StripSegment, UnionOfChildren, PartOfView, DropdownEntry };

enum class TemplateChoice : std::uint8_t { ByTab, ByParameter };

/// A template of a UIViewSwitchContainer: its views are built when it is chosen and destroyed afterwards.
struct RebuiltTemplate {
    std::string_view name;                          // as in the container's template-names
    TemplateChoice choice = TemplateChoice::ByTab;  // what chooses it
};

struct ElementRow {
    // ... every member of today, unchanged and in the same order ...
    bool showsByParameter = false;      // a parameter or the plugin's state can hide it while its tabs are selected
    std::string_view builtIn;           // "" or the RebuiltTemplate that brings the view
    std::string_view framePopup;        // popups that are a view of the frame: the adapter's name for it
    std::string_view dropdown;          // DropdownEntry: the identifier of the popup that lists this entry
    std::string_view pairedWith;        // the other row for the same view, under another tab of the same group
};

struct ElementTable {
    // ... as today ...
    std::span<const RebuiltTemplate> templates;
};
```

- **Derived, in `ElementModel`:** `[[nodiscard]] bool canBeHidden(std::size_t row) const` is true when the row or an ancestor has `showsByParameter`, or lies in a `ByParameter`
  template. `[[nodiscard]] std::optional<std::size_t> scrollContainerAround(std::size_t row) const` gives the nearest one. Both are computed once.
- **`isPresetBrowser` stays** for the two older plugins. A row with `framePopup` uses the functions of 3.2; a row may not have both.
- **Actions per element.** `actionsOf(type, capabilities)` (`presentation_element_table.cpp:206`) and the provider's `offersAction` (`presentation_provider.cpp:572`) become one function
  `actionsOfRow(const ElementModel&, std::size_t row)`: the list of today, plus `scroll_to` only for a row below a scroll container, and only `select` for a dropdown entry.
- **Served types** (`isServedRowType`, :102-104) gain `ScrollContainer`.
- **`kMaxRowParameters` stays 7** (PD3).

New refusals, appended to `TableRule` so that today's order stays:

| Rule | Refused |
|---|---|
| `TemplateUnknown` | `builtIn` names no declared template |
| `PartWithoutView` | `PartOfView` without a key |
| `DropdownEntryInvalid` | a dropdown entry that is no tab, has a tooltip or a key, or whose `dropdown` is no popup |
| `PairInvalid` | `pairedWith` is not mutual, the keys differ, or the rows do not lie under two different tabs of one group |
| `FramePopupInvalid` | `framePopup` on a row that is no popup, twice the same name, or together with `isPresetBrowser` |
| `ScrollWithoutContainer` | a table that offers the capability `ScrollToElement` and has no scroll container, or the reverse |

### 3.2 `H/presentation_editor_adapter.h`: additions

```cpp
enum class FramePopupState : std::uint8_t { Closed, Opening, Open, Closing };

class EditorAdapter {
    // ... every function of today, unchanged ...

    // Views of the frame that cover it until they are closed: browsers, overlays, a sliding drawer. By the row's name.
    [[nodiscard]] virtual FramePopupState framePopupState(std::string_view /*name*/) const { return FramePopupState::Closed; }
    [[nodiscard]] virtual VSTGUI::CView* framePopupView(std::string_view /*name*/) const { return nullptr; }
    virtual void showFramePopup(std::string_view /*name*/) {}
    virtual void hideFramePopup(std::string_view /*name*/) {}

    /// A part of `view`, in that view's own coordinates. Empty = it has no place now. UI thread.
    [[nodiscard]] virtual VSTGUI::CRect partOfView(std::string_view /*element*/, const VSTGUI::CView& /*view*/) const { return {}; }
};
```

`selectedSegment` and `selectSegment` keep their form; a group name is the identifier of the tabs' parent. **The tabs of a group share one parent** (`TabGroup`), so each of Ruinae's four switches needs a
parent element of its own. The names avoid `begin, open, close, apply, reset, update, stop` and the like, because `tools/lint-audio-thread-allocations.js` resolves an unknown call by its name alone.

### 3.3 `H/presentation_view_watch.{h,cpp}` (new) and `presentation_bindings.*`: rebuilt views

```cpp
/// Follows every view of the served frame. A listener of the frame's containers and of the bound views.
/// UI thread only. It owns no view.
class ViewWatch final : private VSTGUI::ViewContainerListenerAdapter, private VSTGUI::ViewListenerAdapter {
public:
    using ViewGone = std::function<void(VSTGUI::CView* view)>;
    ViewWatch(VSTGUI::CFrame& frame, ViewGone onGone);  // calls watchContainers(frame)
    ~ViewWatch() override;                              // stops listening to everything that is still alive
    /// Listens to `root` and to every container below it. One that is watched already stays as it is.
    void watchContainers(VSTGUI::CViewContainer& root);
    void watchBoundView(VSTGUI::CView& view);
    [[nodiscard]] bool takeRebuilt() noexcept;          // true once after views were added or removed
};
```

- **SDK classes:** `ViewListenerAdapter` and `ViewContainerListenerAdapter` (`VG/lib/iviewlistener.h:83`, :108), `viewWillDelete` (:33), `viewContainerViewAdded` (:70), `viewContainerViewRemoved` (:72).
- **When a bound view goes** (`viewWillDelete`, or removed from its parent): the binding of its rows is cleared in the callback, before VSTGUI frees it. The view's highlight, tooltip and open menu end; the next drain
  reports it. The highlight does not return with the new view.
- **When views were added:** a flag is set. `PresentationBindings::rebindRows(frame, model)` walks the frame again **before the next request is answered and at the start of a tick**. The callback itself binds
  nothing, because VSTGUI is still building.
- **Containers that are built later** are watched too. A container's listener hears of its direct children only (`VG/lib/cviewcontainer.cpp:522-524`), and a template is complete, inner containers included, before it is
  added. So `viewContainerViewAdded` calls `watchContainers` on the added view at once. That is early enough: an inner `UIViewSwitchContainer` gets its own content only when it is attached
  (`VG/uidescription/uiviewswitchcontainer.cpp:166-173`), which is after this callback. `rebindRows` calls `watchContainers(frame)` again. Without this, Ruinae's type containers would be unwatched after the first change of a main tab.
- **Listeners are taken off** in `viewWillDelete` of the container itself, both the view's and the container's, because VSTGUI asserts that none is left (`VG/lib/cview.cpp:247`, `VG/lib/cviewcontainer.cpp:164`). A set of the
  watched containers keeps one from being registered twice.
- **The walk stays the one of today** (`bindRows`), so a row binds by the same key rules. Rows with `pairedWith` bind to the same view.
- **A menu or popup on a destroyed view** closes first, through the existing `closePopupHiddenIn` (`presentation_provider.cpp:1237`).

**What shows.** `shownPart` (`presentation_bindings.h:52`) also:

- returns nothing when a view or a view around it is invisible;
- cuts the rectangle to the visible part of the scroll container (`CScrollView::getVisibleClientRect`, `VG/lib/cscrollview.cpp:421`);
- takes the rectangle of `PartOfView` from the adapter and moves it by the view's own place.

**A fade.** `[[nodiscard]] bool containerIsSettled(const CView& view)`: a `UIViewSwitchContainer` with more than one child, or whose child has an alpha below its end value, is still moving. During the exchange animation the old and the new view
are both children (`VG/lib/animation/animations.cpp:102-137`); without one VSTGUI calls `removeAll(); addView(view)`. `KratePluginsShared` links `vstgui` only
(`plugins/shared/CMakeLists.txt:117-121`), so the helper links `vstgui_uidescription` itself (8.2).

### 3.4 `H/presentation_provider.*`: requests that wait

Today only an option menu can keep an operation `pending` (`PendingOpen`, `presentation_provider.cpp:814-945`). It becomes one general form:

```cpp
/// What an operation still waits for. UI thread only.
struct PendingWork {
    enum class Kind : std::uint8_t { MenuDrawn, FramePopupMoved, PageSettled, ElementShown };
    Kind kind = Kind::MenuDrawn;
    std::size_t row = 0;
    std::optional<Clock::time_point> deadline;     // the request's timeoutMs
    std::optional<Clock::time_point> graceUntil;   // ElementShown
};
```

| Kind | Starts when | Ends |
|---|---|---|
| `MenuDrawn` | as today | as today |
| `FramePopupMoved` | `open` or `close` of a frame popup | `Open` or `Closed`; the state is read at each tick |
| `PageSettled` | `select` of a tab whose container fades, or any request for an element below a fading container | the container is settled and the rows are bound again; then the request runs, or `select` completes |
| `ElementShown` | an action on a row with `canBeHidden` that does not show now | it shows (the action runs), or `kShownGrace` (100 ms) is over: `element_not_shown` |

- **The grace is behaviour that no FR asks for** (PD13). FR-020 only names the final answer. Its tests are in the SC-005 row.
- **Why the grace.** A `set_parameter` and the highlight that follows at the same cursor time reach the editor on two ways. The parameter goes through the audio block, the mirror drain and, in Innexus, a 30 ms
  timer. Without the grace a file that the validator accepted would fail by chance. The longest case, 100 ms grace and 120 ms fade, stays below the 300 ms of
  `LIMITS.settleMs` (`src/validator/limits.ts:11`), in which a concurrent action must finish.
- **Only rows that can be hidden wait.** Profundum and Seraphis have none, so their answers are the same in the same tick.
- **Order of the refusals:** an unselected tab above it: `element_unavailable` (as today). The tabs are selected, the row can be hidden and does not show: `element_not_shown`. It cannot be hidden and has no view:
  `view_not_bound`, which is a table error.
- **A timeout** ends the operation as the contract says for `timeoutMs`; `editor_closed` as today.
- **`scroll_to`** (`ScrollTo` is `notOfferedError` today, :1154-1158): take the element's rectangle **relative to the top left of the visible part**; when it is higher than the visible part keep its top and cut its height to that
  part, and the same for the width and its left edge; call `CScrollView::makeRectVisible`; read the view back; complete only when the rectangle is inside.
  - `makeRectVisible` compares with (0, 0, visible width, visible height) and moves nothing when the rectangle lies in it (`VG/lib/cscrollview.cpp:662-675`). Scrolling moves the content's views themselves (:146), so a view's own
    rectangle in the scroll container already is relative to the visible part. For a deeper view the helper goes through frame coordinates.
- **`scrollFraction`**: `vertical = offset.y / (content height − visible height)`, `horizontal = −offset.x / (content width − visible width)`. The signs differ because VSTGUI stores them so (`VG/lib/cscrollview.cpp:884`, :898).
  An axis that cannot scroll gives 0, never −0. Read at every state request from `getScrollOffset`, `getContainerSize` and `getVisibleClientRect` (`cscrollview.h:73-92`). The last reported value is in the view state, so a
  person's scrolling is a change in the next drain.
- **Reset** (`resetViews`, :1267): also `resetScrollOffset` (`VG/lib/cscrollview.cpp:734`) for each container, closes every frame popup, and waits for the pages like any `select`.
- **One popup at a time:** opening one closes the open one first and waits for its slide.

### 3.5 Files, build, helper tests

`plugins/shared/CMakeLists.txt:205-215` gains `presentation_view_watch.cpp`. Tests in `shared_tests`: `test_presentation_helper_scroll.cpp`, `_rebuild.cpp`, `_popups.cpp`, `_tabs.cpp`, all with made-up tables on
`presentation_helper_editor.{h,cpp}`, which gains a scroll view that scrolls on both axes, a switch container with two templates, one of which holds a second switch container, a sliding view and a dropdown (FR-023).

**An opened frame.** The made-up editor is a `CFrame` that is never opened, so its views are not attached (`plugins/shared/tests/presentation_helper_editor.h:10-11`). There no fade can happen: a switch container animates only when it is
attached (`VG/uidescription/uiviewswitchcontainer.cpp:56`) and otherwise swaps at once. In-frame popups and menus need a platform frame as well. So:

- `MadeUpEditor` gains `openOn(NeverShownParentWindow&)`. The cases for fades, slides, popups, menus and nested switch containers use it; the older cases stay without a window.
- The window is the shared pair `TH/presentation_test_window.{h,cpp}` (new), after `plugins/seraphis/tests/unit/presentation/presentation_test_window.{h,cpp}`: a window that is never shown, `pumpUntil`, and `CoInitializeEx` before
  `main()`, which VSTGUI's in-frame menus need. `windows.h` is in the `.cpp` only. The header has an opaque `void*` handle.
- The `.cpp` is compiled once into each test program that uses it and carries no unity wrapper; `cmake/KrateTestUnity.cmake` then compiles it alone. The copies of Profundum and Seraphis stay (DS11).
- The provider's own times stay on the injected clock. Only VSTGUI's animation runs in real time, and `pumpUntil` waits for its end.
- **The fade case first asserts that the container has two children** while it moves. Otherwise it would pass without a fade.
- **Nested containers:** the case rebuilds the outer container, then the inner one, and requires the inner row to bind again both times.

### 3.6 The probe (`TH/presentation_conformance_*.h`)

New optional hooks in `PresentationConformanceHooks`:

```cpp
/// FR-024. Makes a conditional element show, as a host would set the parameters of its own conditions and of those
/// around it, and returns what sets them back. Returns only after the editor has followed the values.
/// Empty function in return = this element has no condition. Called on the UI thread.
std::function<std::function<void()>(const std::string& elementId)> satisfyCondition;
/// VST IDs of page switches that a tab moves. Refused unless hidden and not automatable.
std::vector<std::uint32_t> pageSwitches;
std::function<std::optional<bool>(std::uint32_t id)> isHiddenAndNotAutomatable;
```

New checks in `kConformanceChecks` (`presentation_conformance_run.h:215`), each with a seeded negative in `fixture-plugin/tests/fixture_conformance_negatives_*`:

| Check | Due when | Finds |
|---|---|---|
| `conditions.not_shown` | the hook is set | a conditional element that answers something else than `element_not_shown` while its condition does not hold |
| `conditions.shown` | the hook is set | one that does not serve its actions while it holds |
| `scroll.fraction` | a scroll container is offered | a fraction that is not in 0 to 1, or is not 0 after a reset |
| `audio.page_switches` | the list is not empty | a listed ID that is not hidden or can be automated |

**The walk of the schema group visits conditions too** (FR-003, FR-024). `visitPlaces` goes to the default place, each tab and each panel position today (`TH/presentation_conformance_schema.h:86-103`), so it never sees a template that a
parameter chooses: a forgotten control there would stay unnoticed, and the template's elements would be reported as "no view of the editor shows the element" (:238-240).

- After today's places it goes through the elements that no place has shown yet. For each it calls `satisfyCondition`. With an empty answer nothing is visited. Otherwise it selects the element's tabs (`goInto`), walks, and
  sets the values back.
- The condition comes before the tabs, because a tab can itself lie under a condition.
- Elements that such a place has shown are skipped afterwards. So there is one place per template and tab, not one per element.
- What these walks see is compared like every other place: a view without an element or a reason is a finding. An element, and an entry of the caller's list, counts as shown when any place shows it.
- A template without a row would never be visited. SC-003 therefore refuses one that has neither a row nor a reason.
- **Two seeded negatives:** a view without an element that is there only while a condition holds, and a conditional element whose view never appears. The hooks of the test make both, so the fixture's own schema stays as it is (FR-025).

**The walker** (`TH/presentation_frame_walker.h`) gets two ways to show, `ShownAs::PartOfView` and `ShownAs::DropdownEntry`. Today each element of a shared view is given all parameters of that view (`presentation_conformance_schema.h`,
`addElements`). With one of the two new ways an element has the parameters of its own list entry, so a pad names none while the grid names Selected Pad. A part may share its view only with the view's own element and other parts,
an entry only with its dropdown. A popup may be shown by a plain container, as Ruinae's drawer is one (`plugins/ruinae/src/controller/controller.h:477`).

- The sweep calls `satisfyCondition` before an element's checks and the returned function after them. The value is back before `audio.parameters` compares
  (`presentation_conformance_threading.h:89-102`), and that check leaves out `pageSwitches`.
- The frozen names in `presentation_conformance_run.h` stay; members are only added. The fixture stays independent of the helper.
- `scroll.in_view` exists (:242) and becomes due for Gradus.

### 3.7 `TH/presentation_test_session.h` (new): one session for five plugins

```cpp
namespace Krate::TestSupport {
/// What a plugin's test gives the shared session. All functions run on the UI (test) thread.
template <typename Controller, typename Processor>
struct PresentationSessionTraits {
    std::string pluginFolder;                                          // "Gradus": the settings folder and the seed
    std::function<void(Controller&, const TempPresetDirs&)> usePresetFolders;
    std::filesystem::path editorDescription;
    std::vector<std::filesystem::path> testPresets;                    // copied into factory()
};

template <typename Controller, typename Processor>
class PresentationTestSession {
public:
    explicit PresentationTestSession(PresentationSessionTraits<Controller, Processor> traits);
    ~PresentationTestSession();                       // closes the editor, terminates, then checks (see below)
    [[nodiscard]] bool openEditor();                  // on a NeverShownParentWindow; never without a platform frame
    void closeEditor();
    void setParameterAsHost(std::uint32_t id, double normalized);  // controller + one processed block
    [[nodiscard]] Controller& controller();
    [[nodiscard]] Processor& processor();
    [[nodiscard]] PresentationConformanceHooks conformanceHooks();  // the common ones; the plugin adds its own
    [[nodiscard]] std::vector<std::string> filesWritten() const;    // [] = only the test's own files exist
};
}
```

- Built from `scoped_settings_dir.h`, `temp_preset_dirs.h` and the seams that FR-009 names. `checkFoldersUntouched()` runs at the end of each case: the seed is byte-equal, the preset folders hold only the test's files.
- The window and `pumpUntil` come from `TH/presentation_test_window.{h,cpp}` (3.5). The session header includes no Win32 header; each of the five test programs compiles the `.cpp` once. When `attached` is refused, `openEditor` returns
  false and the case fails. It never falls back to an editor without a platform frame, where menus and popups are refused.
- `pumpUntil` runs the message loop of the test thread, because VSTGUI's animation, the drawer's 16 ms timer and Innexus's 30 ms timer need it. It is bounded and never a fixed sleep.
- Profundum's and Seraphis's own sessions stay as they are (DS11).

### 3.8 Metadata: `src/metadata/`

**Types** (`types.ts`):

```ts
export interface ShownWhile { readonly elementIds: readonly string[]; readonly parameterId: string; readonly values: readonly string[] }
export interface ConditionValue { readonly parameterId: string; readonly value: string }

/** The facts of a DemoParameter that all instances share: everything but id, name and default. */
export interface DemoParameterFamily extends Omit<DemoParameter, 'id' | 'name' | 'defaultNormalizedValue'> {
  readonly id: string;                       // usable in the texts of pages, features and hints, never in a demo file
  readonly name: string;
  readonly instanceIdPattern: string;        // "{instance}.material"
  readonly instances: readonly { readonly key: string; readonly name: string; readonly defaultNormalizedValue: number }[];
}
```

The snapshot's authoring view gets `parameterFamilies?`, `shownWhile?` and `presets[].conditionValues?`. The adapter view lists every instance as an ordinary entry with its VST ID (limit 4096, `plugin-metadata.schema.json:78`; Membrum needs
2249), so nothing that reads the adapter view changes.

**Sidecar** (`sidecar.ts`), all optional; an absent member stays absent, so no existing `contentHash` moves:

```json
"parameterFamilies": [{
  "id": "pad.material", "name": "Material", "title": "Material", "description": "...",
  "instanceIdPattern": "{instance}.material",
  "instances": [{ "key": "pad_01", "name": "Pad 1", "vstId": 1000, "title": "Pad 1 Material" }]
}],
"shownWhile": [{ "elementIds": ["osc_a.wavetable"], "parameterId": "osc_a.type", "values": ["Wavetable"] }]
```

- An ID in a demo file is the pattern with `{instance}` replaced: `pad_01.material`, `velocity_lane.step_01`, `markov.from_1_to_2`. These forms pass the identifier rule of
  `contracts/presentation/common.schema.json:5-14` (no three digits in a row, no `[xywh]` with digits, segments start with a letter).
- `mapsHiddenParameter: true` stands on a parameter or on a family.

**`families.ts` (new, pure):**

```ts
export interface ExpandedParameter { readonly parameter: SidecarParameter; readonly familyId: string; readonly key: string }
export function expandFamilies(families: readonly SidecarFamily[]):
  | { readonly ok: true; readonly instances: readonly ExpandedParameter[] }
  | { readonly ok: false; readonly refusals: readonly MetadataRefusal[] };
export function sharedFacts(family: SidecarFamily, entries: readonly ParameterDumpEntry[]): readonly MetadataRefusal[];
```

`join.ts` (`joinParameters`), `drift.ts` (`driftFindings`), `references.ts` and `diff.ts` work on the expanded list. Refusals by name:

| Code | When |
|---|---|
| `family_instances_differ` | type, step count, value names, unit, display format, automatability or read-only flag differ; names family, instance and fact |
| `family_id_duplicate` | an expanded ID equals another ID, or a family ID equals a parameter ID |
| `hidden_parameter_mapped` | as today, without the opt-in |
| `hidden_opt_in_not_needed` | the opt-in on a parameter that is not hidden, or is read-only |
| `condition_element_unknown`, `condition_parameter_unknown`, `condition_parameter_unsuitable` (continuous or read-only), `condition_value_unknown`, `condition_duplicate` | FR-027, one each |
| `condition_value_ambiguous` | the parameter has two values of the same name: a condition could not say which one (today a warning of the join, an error for a condition) |

**Without a presentation schema** (FR-027) `shownWhile` is left out of the snapshot, the report has the line `shownWhile left out: the plugin has no presentation schema`, as for `coveredElements` (`generate.ts:296`, :419), and
`sampleConditions` is not called, although the sidecar has the member. `parameterFamilies` do not depend on the schema and stay.

**`condition-sampling.ts` (new):** called by `generate.ts` in its "sampling" session, only when the snapshot gets a `shownWhile`.

```ts
export async function sampleConditions(host: HostAdapter, presets: readonly PresetFile[], parameters: readonly ConditionParameter[],
  clock: Clock): Promise<ReadonlyMap<string, readonly ConditionValue[]>>;
```

For each preset: load it, read the parameters; then set each condition parameter to another of its values, load the preset again and read again. Equal readings are recorded. Different ones are left out,
as "the preset does not determine it". One load costs a state change and no audio. The four plugins with conditions have 302 presets, so 604 loads in all. The session's `presetMap` is empty today
(`generate.ts:96`), so the sampling session gets the map of the presets found.

### 3.9 Catalog and pack: `src/authoring/`

- `catalog.ts`: `parameterFamilies` beside `parameters`, each family once; `shownWhile` on an element, only its own conditions; `conditionValues` on a preset. Absent when empty.
- `complete.ts`: compares all three with the snapshot, as it does for `coveredWhileExpanded`.
- `tables.ts`, `src/validator/catalog.ts` (`indexCatalog`): expand families, so `catalog.parameters` holds every instance. The family ID is kept in its own set: a demo file that uses one is refused as `unknown_parameter`, and the nearest names are
  instances of it.
- `build-pack.ts:102` validates the examples with the default run configuration. It stays so. The Innexus examples are written so that they also validate with a start preset (FR-043).

### 3.10 Validator: known values and conditions

**`timeline.ts`.** `resolveSegment` gets a required fifth parameter, so that `tsc` finds all four callers:

```ts
/** What is known before the segment's own entry: the snapshot's defaults, or nothing (a start preset). */
export type SegmentStart = 'defaults' | 'unknown';
export function resolveSegment(segment: DemoFileSegment, index: number, catalog: CatalogIndex, release: ReleaseModel,
  start: SegmentStart): ResolvedSegment;
```

With `'unknown'` the map of known values starts empty. A ramp on an untouched parameter then has no known start, which is the case that exists today after an entry preset, and its start is read at run time
(`resolveStartValues`, `src/engine/segment.ts`). Callers: `src/validator/semantic.ts:38`, `src/engine/compile.ts:357`, `narration-plan.ts:45`, `segment.ts:405`.

The type and the parameter come with the conditions; until the start preset is built, every caller passes `'defaults'` (8.6, S3 and S4).

**`gate.ts`.** `ValidationContext` gains `readonly startPreset?: boolean`; `ValidatedDemo` gains `readonly segmentStart: SegmentStart`, set by the gate only. Compiler, narration plan and engine read it from there. The
report gets `startPreset: true` only when it is in use.

**`condition-values.ts` (new, pure):**

```ts
export type KnownValue = { readonly known: true; readonly value: string } | { readonly known: false };
/** The value name of each condition parameter just before each action of the segment, and after the entry. */
export function conditionValues(input: {
  readonly segment: DemoFileSegment; readonly resolved: ResolvedSegment; readonly catalog: CatalogIndex;
  readonly start: SegmentStart; readonly parameterIds: ReadonlySet<string>;
}): { readonly afterEntry: ReadonlyMap<string, KnownValue>; readonly beforeAction: readonly ReadonlyMap<string, KnownValue>[] };
```

It replays the same events as `resolveSegment` in file order. It differs in three points, which FR-029 names: a factory preset makes its `conditionValues` known after it has forgotten everything; a value is unknown while a ramp or sweep of it runs
(`t < endMs`, from `resolved.transitions`); and it answers in value names. A table test runs both over one list of cases, so that they cannot drift apart.

**`presentation-state.ts`, `presentation-walk.ts`.** `PresentationIndex` gains `conditionsOf(id)`: the conditions of the element and of every element around it. `visibleIn` gets the values and a fourth `need`:

```ts
| { readonly ok: false; readonly need: 'set_parameter'; readonly elementId: string; readonly parameterId: string;
    readonly values: readonly string[]; readonly isUnknown: boolean }
```

Order: tabs, panels, covers, conditions. The walk drops a highlight when a condition stops holding or becomes unknown, as it does for tabs. `too_many_highlights` then counts right.

**`rules.ts`, `tables.ts`.** The rule stays `element_unavailable`. The finding names the parameter and the values; when the value is unknown the hint begins "set it first".

**Engine (FR-030).** `src/engine/compile.ts` stores, per action that changes a parameter or loads a preset, the highlighted elements that it can hide: `mayEndHighlights?: readonly string[]`. `presentation-tracker.ts` accepts their end after
that action, with or without an event, and still reports any other change as unexpected.

### 3.11 The start preset: `src/engine/`, `src/host/`

**`run-configuration.ts`:**

```ts
export interface StartPreset { readonly relativePath: string; readonly settleMs: number; readonly dependsOn?: readonly string[] }
```

**`start-preset.ts` (new).** Runs in `preconditions` of `run.ts`, before a host starts:

```ts
export interface StartPresetInputs { readonly path: string; readonly sha256: string; readonly settleMs: number;
  readonly dependsOn: readonly { readonly relativePath: string; readonly sha256: string }[] }
export async function readStartPreset(projectDir: string, start: StartPreset, fs: EngineFs):
  Promise<{ readonly ok: true; readonly inputs: StartPresetInputs } | { readonly ok: false; readonly reason: StartPresetRefusal; readonly file: string }>;
export type StartPresetRefusal = 'start_preset_missing' | 'start_preset_outside_project' | 'start_preset_not_a_preset'
  | 'start_preset_dependency_missing' | 'start_preset_dependency_outside_project';
/** The first file whose bytes no longer have the recorded hash, or that is gone; null: all are as they were. */
export async function changedStartFile(projectDir: string, inputs: StartPresetInputs, fs: EngineFs): Promise<string | null>;
```

A path is judged by its real path (`fs.realpath`), so `..`, an absolute path and a link that leads out are all refused. "Not a preset" is the file's extension and its `VST3` header, read by the existing `readPresetHeader` in `src/metadata/presets.ts`.

**The files are hashed again** with `changedStartFile`, because the host opens the preset by its path in every session and the plugin reads the sample again on every reset. It runs before each `loadPresetFile` and in step 0 of each
attempt, beside the rehash of the demo file (`segment.ts:392-399`, and :1811-1817 before a retry). A difference ends the run with `start_preset_changed`, as `demo_file_changed` does, and names the file. So a log never names a
hash that its recording was not made from.

**`start-state.ts` (new):**

```ts
export async function settleStartState(host: HostAdapter, inputs: StartPresetInputs, clock: Clock, signal: AbortSignal):
  Promise<{ readonly ok: true; readonly baseline: StateBlob } | { readonly ok: false; readonly reason: 'start_state_unsettled' | 'aborted' }>;
```

Exactly: `loadPresetFile`, wait, `captureState({ flush: true })`, wait, `captureState({ flush: true })`, compare, `registerBaseline(second, { settleMs })`. The baseline capture that `openSession` makes today (`segment.ts:339-347`) is skipped then.

**`openSession` first asks whether the host can flush.** It reads `stateCaptureFlush` from the `host.ready` event that it keeps already (`segment.ts:346`), so no call is added. When the member is missing, the run ends with
`host_flush_unsupported` before the preset is loaded. The text says to build the host again. Refusals leave `openSession` as the existing `SessionRefused`; `run.ts:343-348` reports every rejection as `host_start_failed` today and passes the
reason of a `SessionRefused` on instead.

**Adapter** (`src/host/types.ts`, `adapter.ts`):

```ts
captureState(options?: { readonly flush?: boolean }): Promise<StateBlob>;
registerBaseline(state: StateBlob, settle?: { readonly settleMs: number }): void;
/** Loads a .vstpreset by path. Only the engine's start state uses it: a demo file names presets by ID. */
loadPresetFile(path: string): Promise<void>;
/** With `settle`: rejects with `settle_aborted` when `signal` ends the wait. The plugin's state is then not the baseline. */
resetToKnownState(options?: { readonly signal?: AbortSignal }): Promise<void>;
```

`captureState({ flush: true })` and `registerBaseline` with `settle` throw `HostAdapterError('unsupported')` when the capabilities of `host.ready` have no `stateCaptureFlush`. So no other caller can send a flag that the host ignores.

`resetToKnownState()` (`adapter.ts:304-308`) applies the baseline and, when `settle` was given, waits and makes one capture with a flush. So the wait and the flush are in **one** place, and the attempt's reset, the run-time reads, the cleanup
(`cleanup.ts`, `stateReset`) and the second validation (`run.ts:333`) all get them. `captureState({})` without the option sends `{}`, byte-equal to today.

**Stopping a wait.** `Clock` has timers and no wait that can be ended (`src/host/clock.ts`), and the adapter does not know the run's control. So:

```ts
// src/host/clock.ts: built on clock.setTimeout; an abort clears the timer
export function waitFor(clock: Clock, ms: number, signal?: AbortSignal): Promise<'elapsed' | 'aborted'>;
// src/engine/control.ts, RunControl: aborted by requestAbort, never by requestPause
readonly abortSignal: AbortSignal;
```

- Every caller of `resetToKnownState` in the engine, and `settleStartState`, gets `ctx.control.abortSignal`.
- **During the first settle wait** (`openSession`): the host is shut down, no session is entered, the run ends as `aborted`, 0 recordings.
- **During the reset of an attempt or of a second validation:** `settle_aborted` is a requested stop (`StopRequested`), not `entry_state_failed`. The attempt's cleanup runs.
- **The cleanup after an abort makes no settled reset.** With a start preset and an aborted signal, the steps clear, panic, end capture, stop, presentation reset and close editor run as today. `stateReset` is `skipped` with the
  detail "the run was aborted; the session ends", and the session is ended with `host.shutdown()`, not killed. The same holds when the abort comes during the cleanup's own wait. Nothing needs that state: after an abort no
  attempt follows. `endSessions` (`run.ts:593-620`) makes no second cleanup for an ended session.
- **A pause does not end a wait.** The session is used again after `continue`, so its reset must be complete. The pause takes effect after the wait, at most `settleMs` later.
- Without a start preset nothing of this applies, and an abort does what it does today.

**Execution log and `--resume`.** `execution-log.ts` writes `startPreset?: { relativePath, sha256, settleMs, dependsOn }` with the hashes. The comparison of `run.ts:549-553` includes them; a difference makes the segment stale. Without the member the
log is as today.

### 3.12 Parameter numbers

Read on 2026-12-27 from the five plugins through `krate_demo_host.exe`, with the bundles of 2026-12-17 in `build/windows-x64-release`, a redirected settings folder and no editor. **These are the numbers that SC-031 checks.**

**They are read again from today's code, without a bundle.** The bundles above are old, and no agent builds a plugin bundle. So the first task of each plugin slice adds two cases to `<p>_tests`, which agents build in the ON tree
(`build/krate-demo-probes`), on a shared reader `TH/parameter_list.h` (slice 0):

- `<P>_ParameterNumbers`, `plugins/<p>/tests/unit/presentation/parameter_numbers_test.cpp`: makes the real controller, reads `getParameterCount` and `getParameterInfo` as the host does (`host/src/parameter_dump.cpp:55-57`), and compares
  with literals: registered, hidden, hidden and read-only, and the instances of each family.
- `<P>_WriteParameterList`, hidden (`[.][parameter-list]`): writes each parameter's ID, title, flags, step count, unit, default and value names to the file that an environment variable names. It is the data that the sidecar is written from.
- When a number differs from this table, the task returns `blocked` with the difference. The main loop then corrects the table before the sidecar is written. Vorago's cases wait for the yes, like every file of that slice.
- Lane M19 later joins the sidecar with the dump of a fresh bundle.

| | Vorago | Gradus | Innexus | Membrum | Ruinae |
|---|---|---|---|---|---|
| Registered | 110 | 728 | 90 | 2319 | 819 |
| Hidden | 2 | 329 | 0 | 71 | 360 |
| **Mapped in total** | **108** | **719** | **90** | **2249** | **747** |
| single entries | 108 | 94 | 90 | 9 | 403 |
| families | 0 | 19 | 0 | 70 | 16 |
| instances | 0 | 625 | 0 | 2240 | 344 |
| Step parameters in families | none | 576 | none | none | 288 |
| Metadata pages | 7 | 9 | 0 | 0 | 18 |
| Presets | 43 | 60 | 54 | 20 | 168 |

- **Gradus:** 18 step families of 32 (320 hidden: velocity, gate, pitch, modifier, ratchet, condition, chord, inversion, roll pitch, roll rest; 256 visible: pins, and seven of the MIDI Delay lane) and the 49 cells of the Markov
  matrix (3447 to 3495). Singles include 3740 (0.2, 1). Not mapped: eight hidden read-only playheads and 3811.
- **Membrum:** 70 families of 32 pads; ID = 1000 + 128 × pad + offset. Singles: the eight visible globals and Selected Pad (opt-in). Not mapped: 70 hidden proxies.
- **Ruinae:** 9 step families of 32 (eight arpeggiator lanes, trance gate 668 to 699) and 7 families of the modulation matrix with 8 slots. Not mapped: 28 hidden read-only ones, 36 Bezier points, Gain Compensation (2205), 3510 to 3512 and the four page
  switches (10016, 10017, 10019, 10023).
- **Vorago:** Sustain Pedal and Channel Pressure are hidden and not mapped.
- Every family has one shape over its instances today, so `family_instances_differ` is not raised by real data. Only Membrum's defaults differ by instance.

**Manual sections that describe controls** (FR-038, SC-031), for the two plugins without pages. Each needs at least one feature that names its anchor in `documentationSectionIds`:

| Plugin | Sections of `MANUAL.md` (`##`) with controls | Without |
|---|---|---|
| Innexus, 15 | Header; Musical Control; Oscillator / Residual; Memory; Stereo / Detune; Evolution Engine; Modulators; Multi-Source Blend; Exciter; Resonator Bank; Sympathetic Resonance; Harmonic Physics; Analysis Feedback; ADSR Envelope; Voice Mode | Introduction; Signal Flow; Analysis Display; Presets; Tips & Techniques |
| Membrum, 14 | Pad Grid; Selected Pad Panel; Macros; Body Models; Exciters; Phase 8 Modal Augmentations; Parallel Layers (Phase 7); Tone Shaper; Unnatural Zone; Routing; Kit Browser & Pad Browser; Voices; Coupling; Master & Meter | Introduction; Signal Flow; Interface Overview; Factory Kits; Performance Notes; Cross-Platform; Tips & Tricks |

`metadata-<p>-sidecar.test.ts` holds both columns and requires that together they are exactly the `##` headings of the manual, so a new section is noticed. The anchors come from the test's `pandocIdentifier`, as in
`metadata-seraphis-sidecar.test.ts:118-132`.

### 3.13 The demo host

**Output parameters.** `host/src/output_params.{h,cpp}` (new):

```cpp
/// The list the plugin writes to in one block: one value per parameter, the last one wins. Never grows.
class LastValueChanges final : public Vst::IParameterChanges { /* addParameterData: binary search by ParamID */ };

/// Audio thread to UI thread, latest value only.
class OutputParams {
public:
    void configure(std::span<const Vst::ParamID> dumpIds);       // UI thread, allocates; never while audio runs
    [[nodiscard]] Vst::IParameterChanges* listForBlock() noexcept;              // audio: emptied before each block
    void publishFromAudio() noexcept;                                           // audio: after process()
    void dropFromAudio(std::int32_t dumpIndex) noexcept;                        // audio: the host sets this parameter now
    std::uint32_t drainOnUi(PluginUiCalls& ui);                                 // UI: setParamNormalized, values handed on
    [[nodiscard]] bool hasWork() const noexcept;                                // writer thread
};
```

- One slot per dumped parameter: `std::atomic<double> value` and `std::atomic<bool> isNew`, with `static_assert` on `is_always_lock_free`. A parameter that the plugin did not list is ignored: `addParameterData` returns `nullptr`.
- `RunResources::allocate` sets `r->data.outputParameterChanges` (`process_loop.cpp:609`, `nullptr` today). `r.processor->process(r.data)` (:1730) is followed by `publishFromAudio()`.
- **Order against the host's own values.** Innexus sets Memory Capture back to off right after the host has set it to on. `drainOnUi` (:931) drains the mirror first, then the output values, so "off" wins. When the host sets the parameter
  again later, the audio thread calls `dropFromAudio` before it pushes to the mirror, so an old "off" cannot overwrite the new "on".
- **Both rules have a case of their own** in `host/tests/output_params_test.cpp`, because every other case passes without them: (1) the host sets a parameter to 1 and the double writes 0 to it in the same block: the controller ends
  at 0; (2) the UI thread is held, the double writes 0, and the host sets 1 in a later block: the controller ends at 1.
- The writer's condition (:1174) also asks `hasWork()`; the last drain after a run takes what is left.
- Values go to `PluginUiCalls::setParamNormalized` only: no `performEdit`, no log line per value, no message to the application.
- `output_params.h` and `.cpp` join `AUDIO_LOOP_FILES` (`host/tests/host-source-rules.test.mjs:24-27`), with a planted allocation and a planted lock that the test must find.

**Flush.** `flushStoppedLive()` (:839-869) becomes `flushStoppedLive(bool evenWhenEmpty)`. Its early return keeps the run-state test and skips the "nothing is waiting" test when asked. It passes a local `LastValueChanges` and hands the values to the controller, so a button that
goes back in a flush goes back in the editor too. `HostMethods::stateCapture(const json& params)` (`host_methods.cpp:544`) reads `flush`; a value that is no boolean is refused like every other wrong parameter. While processing runs `flush` changes nothing.
`HostMethods::capabilities()` (:250) gains `"stateCaptureFlush": true`, beside `slate`.

Phase 25 changes the same function: it sends only values that were not flushed yet and returns when there is none. The flag must pass that return as well. Row 1 of `base-check.md`.

### 3.14 The five plugins

**Common to all** (model `plugins/seraphis/`):

| File | Content |
|---|---|
| `src/controller/presentation_schema.{h,cpp}` | `[[nodiscard]] const ElementTable& presentationTable();` with constexpr row builders; the templates of the table |
| `src/controller/presentation_parameter_texts.h` | `constexpr std::array<ParameterText, N>`; semantic IDs as in the sidecar |
| `src/ui/` or `src/controller/presentation_adapter.{h,cpp}` | `class PresentationAdapter final : public EditorAdapter`, made with `(Controller&, VSTGUI::CFrame&)` |
| `src/controller/controller.{h,cpp}` | inside `#if KRATE_PRESENTATION_API`: the service member, the interface macro, attach in `didOpen`, detach in `willClose`, shutdown in `terminate` |
| `CMakeLists.txt` | `if(KRATE_PRESENTATION_API)`: `target_sources(<p>_core PRIVATE ...)`, `target_link_libraries(<p>_core PUBLIC krate_presentation_helper)` |
| `tests/unit/presentation/` | `presentation_conformance_test.cpp`, `presentation_schema_test.cpp`, `presentation_views_test.cpp` and the plugin's own |
| `tests/data/presentation-schema.r1.txt` | the listing |

`krate_plugin_core` makes the core target in Vorago, Gradus, Innexus and Ruinae; Membrum's `membrum_core` is written by hand (`plugins/membrum/CMakeLists.txt`, about :162-193). Gradus's controller has no
interface macro block today, so its ON build gets one.

The five adapters change only what an editor click changes, and never call `performEdit`.

**Vorago** (after the yes only)

- Seven tabs `StripSegment` of the page strip, one group at the top level. `selectSegment` sets the strip's value and calls the sub-controller's `valueChanged`, the path of a click: `setActivePage` and
  `applyPage` (`plugins/vorago/src/ui/panel_sub_controller.cpp:142`, :184). The strip has a session tag (9100), so there is no edit.
- All other elements are inside their page: 108 controls and menus, the ecosystem view as a region, one frame popup `preset_browser`.
- No condition, no rebuilt view.

**Gradus**

- **Lanes.** Nine tabs with `PartOfView` on the `LaneTabBar`: segment i is `i × width / 9`. A test asks the bar's own hit test for the middle of each segment. `selectSegment` calls `DetailStrip::selectLane` (`plugins/gradus/src/ui/detail_strip.h:75`), whose callback
  also shows the lane's controls.
- **Lane controls** (`controller_verify_view.cpp:1132-1166`) are children of their tab: swing and jitter in every lane; velocity curve in Velocity; transpose, pin note, range and pin strip in Pitch; decay and sub-swing in Ratchet. The strum
  time knob and direction menu are pairs in Chord and Inversion.
- **Roll.** `roll` is a `scroll_container` in the template `PianoRollContent` (`ByParameter`, Source Mode). Inside: `roll.octave_c2` to `roll.octave_c5` with `PartOfView` on the roll view: 48 rows of 24 units, highest pitch first
  (`piano_roll_view_logic.h:41-51`), 288 units each. The adapter computes the rectangle with that file's functions.
- **Other conditions:** the Markov editor shows for one value of Arp Mode (`controller_view_sync.cpp:311`): a `shownWhile` entry. The speed curve controls: E21, `showsByParameter = true` without an entry.
- The ring display and the lane editors are regions with the lane's length and speed as parameters (E11). The MIDI Delay lane is one element (E13).

**Innexus**

- No tabs. Two frame popups: `preset_browser`, `envelope_overlay`.
- **Conditions**, all with `showsByParameter` and a `shownWhile` entry: sample load (Input Source: Sample); feedback and latency mode (Input Source: Sidechain); impact and bow panels (Exciter Type); modal and waveguide panels (Resonance Type)
  (`controller_view_sync.cpp:138`, :184, :230, :283-284, :352, :358).
- The two modulator panels come from one template. Their rows are told apart by `EnclosingPlace::childOfContainer`.
- `SampleDropOverlayView` covers the frame and is transparent. It is in the plugin's short list with the reason "receives dropped files only" (E15).

**Membrum**

- No tabs. Three frame popups: `kit_browser`, `pad_browser` (each its own in-frame browser) and `envelope_overlay`.
- **Pad grid:** `pad_grid`, a `control` on the whole `PadGridView`, with `relatedParameters` = Selected Pad: a click on a pad edits that parameter (`plugins/membrum/src/controller/controller.cpp:766-777`), so this is the
  element of FR-013 for it. Its description says that the grid also switches pads on and off and gives 32 pads of parameters (FR-006, E11).
- **Pads:** 32 regions `pad_grid.pad_01` to `pad_32` below it, `PartOfView` on the grid: 4 rows of 8, without parameters. A test compares each rectangle's middle with `PadGridView::padIndexFromPoint`.
- **Modes:** the templates `SelectedPadSimple` and `SelectedPadAdvanced`, both `ByParameter` (UI Mode). A control that both templates have is two elements (`pad_simple.…`, `pad_advanced.…`), each in its template; the keys differ by the enclosing container.
- Controls that edit a value of the selected pad name the family in their description and no parameter in `relatedParameters` (FR-013). That does not touch the two controls with a parameter of their own, UI Mode's toggle and
  `pad_grid`; `Membrum_PresentationSchemaMatchesEditor` asserts the parameter of both by name.
- Conditions that follow a value of the selected pad cannot be said (FR-038). Today pad controls are dimmed, not hidden, so none is expected; SC-007 decides.

**Ruinae**

- **Four tab groups, four parents:**

| Parent | Tabs | Kind | Switch |
|---|---|---|---|
| top level | Sound, Mod, FX, Seq | `StripSegment` | `kMainTabTag` 10023 |
| `filter` | General, Type-specific | `StripSegment` | `kFilterViewModeTag` 10016 |
| `distortion` | General, Type-specific | `StripSegment` | `kDistortionViewModeTag` 10017 |
| `modulation_sources` | ten sources | `DropdownEntry`, dropdown `modulation_sources.menu` | `kModSourceViewModeTag` 10019 |

  (`plugins/ruinae/src/plugin_ids.h:1298-1318`)
- **Selecting** calls `Controller::setParamNormalized(switch, value)` directly. That updates the control and the container through VSTGUI's parameter listener (`VG/plugin-bindings/vst3editor.cpp:174-239`) and sends nothing to the host.
- **Rebuilt templates:** the four main tabs, two filter, two distortion and ten source templates are `ByTab`. The templates of oscillator A and B (10 each), filter type (13), distortion type (two containers, 7 each) and delay type (5) are `ByParameter`.
- **Conditions:** the type menus; Sync for LFO 1 and 2, Chaos, Sample & Hold, Random, delay, phaser, flanger, chorus, trance gate and arpeggiator rate (free or note value); modulation type (four values); Voice Mode (poly or mono); the two Euclidean switches
  (`controller_view_sync.cpp:86`, :251-403). Each is one `shownWhile` entry per group, with the group as an element.
- **Frame popups:** `preset_browser`, `arp_browser`, `envelope_overlay_amp`, `_filter`, `_mod` (one overlay view; the state is "open and showing that envelope"), `settings_drawer`. The drawer's state comes from `settingsDrawerTargetOpen_`, `settingsDrawerOpen_` and the progress
  (`controller_settings.cpp:15-76`); `Opening` and `Closing` last 160 ms.
- The adapter reads these members through a small accessor inside `#if KRATE_PRESENTATION_API` in `controller.h`.

### 3.15 Sidecars, examples, smoke demos

- `plugins/<p>/demo/metadata.json`: written by hand from the sources that FR-039 names, with the numbers of 3.12. The instance lists of families are data and may be filled in by a scratch script from the written parameter list; the
  texts are written once per family.
- **`presetRoot` (FR-041)** is `../resources/presets`, for Membrum `../resources/presets/Kit Presets`, so that it finds the 20 kits and the category is the folder below it (`src/metadata/presets.ts`, `treeFacts`). The sidecar test checks the
  value and the number of files that it finds.
- **"Init" presets (FR-041)** are listed, and their description has the words "starting point". The sidecar test checks this for each preset whose name has the word "Init"; today that is only Vorago's `- Init -`.
- **Snapshot README (FR-042):** `lane-m19.mjs` writes `README.md` beside the snapshot, with SHA-256, commit and command, as lane M18 did (`tests/fixtures/demo-files/seraphis/README.md`). `EV/phase19-data.test.mjs` compares the hash in it
  with the file.
- **Example sets:** the set of files is derived from the committed catalog, so it is written after lane M19. Names as in Phase 18 (`action-<type>[-<action>].json`, `walkthrough.json`).
- **Smoke demos:** the items of FR-044. In Gradus the phrase is set with `roll.pitch.step_NN` and `roll.rest.step_NN`; a non-automatable parameter of a condition (Selected Pad, Arp Markov Preset) forgets every known value, so what depends on it is set after it.
- **No smoke demo opens a preset browser.** In a host session `PROGRAMDATA` is the machine's own (`src/host/adapter.ts`, `sessionEnv`), and a browser lists the presets installed there
  (`plugins/shared/src/platform/preset_paths.cpp:37-39`), so the picture would depend on the user's installation. Innexus and Membrum have no tabs and open `envelope_overlay` for FR-044's "page or popup". The test of the compiled walkthrough
  refuses an `open` of `preset_browser`, `arp_browser`, `kit_browser` or `pad_browser`. The single-action examples may open one; no lane records them.
- **Innexus:** every condition that the examples use is set in the file itself, so that they validate with and without a start preset.
- `EV/projects/<p>/run-configuration.json`: 48000 Hz, 256 samples, stereo, the editor's size, the seed `Krate Audio/<P>/update_state.json` with `sessionStartKeys`, as in `P18/projects/seraphis/run-configuration.json`. Vorago starts with `audibleWindowMs` 0. Innexus names `startPreset`
  with `start/innexus-start.vstpreset` and `dependsOn: ["start/tone.wav"]`; both files are made by the lane and are not committed.

### 3.16 Evidence scripts (`EV/`)

| File | Exports, use | Model |
|---|---|---|
| `lane-common.mjs` | re-exports Phase 17's and 18's helpers; `SCRATCH_19 = F:/tmp/krate-demo-phase19`, `phaseBase19`, `readLaneData19` | `P18/lane-common.mjs` |
| `test-profile.mjs` | the wrapper for seven plugins: seeds, runs, compares every seed | `P17/test-profile.mjs:23` |
| `off-tree.mjs` | the OFF configure and gate; the fingerprint comparison of both trees | `P17/off-tree.mjs` |
| `lane-b19.mjs <data>` | bundles ON and OFF, warnings, `check-presentation-absent.js`, pluginval, listings | `P17/lane-b17-build.mjs` |
| `lane-a19.mjs` | the ASan build and the cases of SC-009; `REQUIRED_CASES` must have run | `P17/lane-a17-asan.mjs` |
| `lane-m19.mjs <data> [--manual] [--snapshot]` | P18's M18 plus start preset, prepared parameters, settling time | `P18/lane-m18.mjs` |
| `lane-r19.mjs <data>`, `--judge` | `init`, `metadata`, `validate`, `run`, frames; then the judgement | `P18/lane-h18.mjs` |
| `lane-s19.mjs` | OFF, ON, OFF screenshots and the pixel comparison | new |
| `source-off.test.mjs` | SC-019: resolves the option as OFF and compares with the phase base | Phase 17's source check |
| `unchanged-outputs.mjs` | SC-012: base against work tree for Profundum, Seraphis and the fixture | `P18/unchanged-outputs.mjs` |
| `check-phase19.mjs` | SC-010, SC-025, SC-034, SC-035 | `P18/check-phase18.mjs` |
| `guide.test.mjs` | SC-026 | `P17/guide.test.mjs` |
| `phase19-data.test.mjs` | FR-036, FR-042: run configurations, lane data and snapshot READMEs. A plugin whose slice has not begun is skipped by name; the closing task needs 0 skipped, or only Vorago without the yes | `P18/phase18-data.test.mjs` |

Exit codes: 0 pass, 1 a failed check or an open judgement, 2 a failed precondition with nothing started.

---

## 4. Contracts

### 4.1 Changed schemas

All versions stay 1: only optional members are added to closed schemas (P18 DS4). Phase 23 raises the demo file to schema version 2 before this phase; nothing here depends on that number.

| Schema | Added | Version checked in |
|---|---|---|
| `contracts/plugin-metadata/authoring-view.schema.json` | `shownWhile`, `parameterFamilies`, `presets[].conditionValues` | `src/metadata/snapshot.ts` |
| `contracts/plugin-metadata/sidecar.schema.json` | `shownWhile`, `parameterFamilies` (with `vstId`), `mapsHiddenParameter` | `src/metadata/sidecar.ts` |
| `contracts/catalog/catalog.schema.json` | element `shownWhile`, `parameterFamilies`, preset `conditionValues` | the pack's schema check |
| `contracts/execution/run-configuration.schema.json` | `startPreset` | `src/engine/run-configuration.ts` |
| `contracts/execution/execution-log.schema.json` | `startPreset` with hashes; the new reasons of 5 in the list of `precondition_failed` (:247) | `src/engine/execution-log.ts` |
| `contracts/execution/run-record.schema.json` | the same reasons (:94) | the run record's reader |
| `contracts/validation-report/validation-report.schema.json` | `startPreset: true` | the report reader |
| `contracts/host-protocol/state-capture.schema.json` | request parameter `flush` | the capability below |
| `contracts/host-protocol/host-ready.schema.json`, `host-capabilities.schema.json` | optional capability `stateCaptureFlush` | `openSession` and the adapter (3.11) |

**Why a capability.** The protocol number stays 1, and an older host ignores an unknown parameter without a word (0.2, 10). The optional `slate` member is the pattern (`host-ready.schema.json:64`): a host without it is refused by
name before a recording. The type `HostCapabilities` (`src/host/types.ts`) gets the member as well. A run without `startPreset` never asks for it, so an older host still serves it.

```json
"stateCaptureFlush": { "$comment": "state.capture takes flush (specs/krate-demo-phase19/plan.md 3.11). Optional: an older host omits it.", "const": true }
```

Fragments:

```json
"shownWhile": {
  "description": "Elements that show only while a parameter has one of the named values (Krate Demo Phase 19, FR-026). Optional.",
  "type": "array", "minItems": 1, "maxItems": 1024,
  "items": {
    "type": "object", "additionalProperties": false, "required": ["elementIds", "parameterId", "values"],
    "properties": {
      "elementIds": { "type": "array", "minItems": 1, "maxItems": 256, "uniqueItems": true, "items": { "$ref": "#/$defs/id" } },
      "parameterId": { "$ref": "#/$defs/id" },
      "values": { "type": "array", "minItems": 1, "maxItems": 256, "uniqueItems": true, "items": { "type": "string", "minLength": 1, "maxLength": 128 } }
    }
  }
}
```

```json
"startPreset": {
  "type": "object", "additionalProperties": false, "required": ["relativePath", "settleMs"],
  "properties": {
    "relativePath": { "type": "string", "minLength": 1, "maxLength": 1024, "pattern": "^(?![A-Za-z]:|[\\\\/]).*\\.vstpreset$" },
    "settleMs": { "type": "integer", "minimum": 0, "maximum": 60000 },
    "dependsOn": { "type": "array", "maxItems": 64, "uniqueItems": true, "items": { "type": "string", "minLength": 1, "maxLength": 1024, "pattern": "^(?![A-Za-z]:|[\\\\/])" } }
  }
}
```

A family has `id`, `name`, `description`, `instanceIdPattern` (must hold `{instance}` once), `instances` (1 to 128) and the shared members of a parameter; at most 128 families.

**`state.capture`** (JSON-RPC over the existing pipe):

```json
{ "jsonrpc": "2.0", "protocol": 1, "id": 12, "method": "state.capture", "params": { "flush": true } }
{ "jsonrpc": "2.0", "protocol": 1, "id": 12, "result": { "component": { "base64": "..." }, "controller": { "base64": "..." }, "lastBlock": null } }
```

The envelope and the result are those of today (`state-capture.schema.json`, shortened here); only `params` changes from an empty object to one with the optional boolean. No method and no notification is added, so `host-protocol.lock.json` stays equal.

### 4.2 Texts that move with the schemas

`demo-file.schema.json` does not change. What the validator accepts changes twice, and each time **the same task** changes the texts, so that no gate between them sees a rule that the author's text does not state:

| Task | Validator | Texts, in the same task |
|---|---|---|
| S3, families and conditions | instance IDs are known; an action on a conditional element can be refused; recorded preset values are known | `authoring/FORMAT.md`: `### presentation` (conditional elements), a new short section on parameter families, "Known start values" (recorded preset values, what forgets a value). `authoring/AUTHORING.md`: "Reading the elements" and how to read a family. `src/validator/rules.ts` |
| S4, start preset | `segmentStart: 'unknown'` can be reached | `FORMAT.md`: "Entry state" and "Known start values" (a project can have a start preset, each segment starts from it, no value is known until the file sets it) |

Both use the invented plugin, pin the reports again when their text changed (`npm run pin:reports`) and extend `tests/unit/format-doc.test.ts`. After each of the two these still validate: every fenced example of `FORMAT.md`, the example sets of Profundum and Seraphis, `tests/fixtures/demo-files/**`, the committed trial files.

### 4.3 `lane-data.json`, version 1

Phase 18's members, without `coveredHighlight`, plus:

```json
{ "schemaVersion": 1, "generationTest": "tests/host-real/metadata-gradus.test.ts",
  "snapshotFolder": "apps/krate-demo/tests/fixtures/demo-files/gradus",
  "demonstration": "apps/krate-demo/authoring/examples/gradus/walkthrough.json",
  "note": 60, "prepareParameters": [{ "parameterId": "audition.enabled", "value": 1 }],
  "judgeFrames": [{ "segmentId": "roll", "question": "The scrolled octave is highlighted" }] }
```

Semantic IDs in this section and in 3.14 are examples; the identifier review fixes them.

---

## 5. Error model

| Where | Error | Meaning, and what happens |
|---|---|---|
| Plugin, request | `element_unavailable` | a tab above is not selected |
| Plugin, operation | `action_execution_failed`, reason `element_not_shown` | hidden by a parameter, or scrolled out of view, still so after the grace |
| | reason `view_not_bound` | an error of the table |
| | `unsupported_action` | `scroll_to` outside a scroll container; anything but `select` on a dropdown entry |
| | `editor_closed` | during a fade, slide or scroll |
| Generator | the codes of 3.8 | no snapshot is written; each names the identifier |
| Validator | `element_unavailable`, need `set_parameter` | names the parameter and its values; "set it first" when unknown |
| | `unknown_parameter` | also for a family ID; nearest instance names |
| Engine, before the host | the five `start_preset_*` codes of 3.11 | exit as for a wrong run configuration; 0 host starts |
| Engine, before a load or an attempt | `start_preset_changed` | the preset or a file of `dependsOn` is not the one that was hashed; names it; ends the run |
| Engine, before the preset is loaded | `host_flush_unsupported` | the host has no `stateCaptureFlush`; the text says to build it again; 0 recordings |
| Engine, before recording | `start_state_unsettled` | the two captures differ; the text says to raise `settleMs` |
| Adapter | `settle_aborted` | an abort ended the wait of a reset; the engine treats it as a requested stop, never as a failure |
| | `foreign_class` | from the host; category `host_start_failed` |
| Host | refused parameter | `flush` is no boolean |

New engine reasons join `PreconditionReason` in `src/engine/categories.ts` and get a fix text in `src/engine/errors.ts`; none is retried, because a repeat gives the same answer. `settle_aborted` joins `HostErrorName` (`src/host/errors.ts`).

---

## 6. Dependencies

Nothing is added.

| Tool | Version | Docs |
|---|---|---|
| Node.js | `^24.12.0` (`package.json` engines) | https://nodejs.org/docs/latest-v24.x/api/test.html , /fs.html |
| ajv | 8.20.0 | https://ajv.js.org/json-schema.html |
| typescript, vitest, eslint | 6.0.3, 5.1.2, 10.17.0 | as pinned in `apps/krate-demo/package.json` |
| FFmpeg (lane R19) | 9.1 | https://ffmpeg.org/documentation.html |
| pluginval (lane B19) | `tools/pluginval.exe` | in the repository |
| VST3 SDK: `IParameterChanges`, `IParamValueQueue`, `ProcessData` | vendored | `extern/vst3sdk/pluginterfaces/vst/ivstparameterchanges.h`, `ivstaudioprocessor.h` |
| VSTGUI: `CScrollView`, `UIViewSwitchContainer`, view listeners | vendored | `VG/lib/cscrollview.cpp:421`, :662, :696, :734; `VG/uidescription/uiviewswitchcontainer.cpp`; `VG/lib/iviewlistener.h:21-120` |
| Catch2, nlohmann_json | as in the tree | already linked by Seraphis's tests |

No model SDK, speech SDK or MCP library; `tools/lint-demo-no-ai.js` stays green.

---

## 7. Test plan

Lanes of proof: **ORCH** = vitest and `node --test` in `apps/krate-demo`; **NATIVE** = Catch2 through `tools/run-gate.js`, always inside `EV/test-profile.mjs`; **EVID** = `node --test` on the evidence scripts; **TOOLING** = lints and
clang-tidy; B19 to CI = section 10. Every test is written first and seen red.

Tags in the C++ tests: `[<p>][presentation]`, plus `[ui]` and `[lifecycle]` where they fit. No case needs `[wallclock]` or `[long]`: waits are bounded by the injected clock or by a finished animation, and no assertion measures time. A case
that costs more than 15 s is split by tab. Hidden: `Innexus_WriteStartPreset` (`[.][start-preset]`), which lane M19 runs, and `<P>_WriteParameterList` (`[.][parameter-list]`, 3.12), which an agent runs by name. No new C++ test executable is
added; each existing one keeps its own allocation overrides and SIMD pin.

### 7.1 Success criteria

| SC | Test | How it decides | Lane |
|---|---|---|---|
| 001 | `<P>_PresentationConformance`, `plugins/<p>/tests/unit/presentation/presentation_conformance_test.cpp` | `checkPresentationConformance` with 0 findings; in Gradus `scroll.in_view` is among the checks that ran. The walk visits the conditions as well (3.6); its two seeded negatives, a view without an element and an element without a view, each only under a condition, are in `fixture_conformance_negatives_schema_test.cpp` | NATIVE |
| 002 | `node tools/lint-plugin-presentation.js`, `--self-test` | exit 0; the baseline equals the expected list | TOOLING |
| 003 | `<P>_PresentationSchemaMatchesEditor`, `presentation_schema_test.cpp` | listing equal; the three classes from `builtIn` and the template's `choice`; the set "never bound" is empty; counts by type as literals; the declared templates are exactly the names in the `template-names` of `editor.uidesc`; each has a row or a reason in the short list (Gradus's `EmptyContent`), and every row of a template was seen in it | NATIVE |
| 004 | `Gradus_PresentationScrollTo`, `presentation_scroll_test.cpp` | reads `getVisibleClientRect` and the offset from the live `CScrollView`; 4 octaves from top and bottom; second request: offset unchanged; Live mode | NATIVE |
| 005 | `shared_tests`, `test_presentation_helper_{scroll,rebuild,popups,tabs}.cpp`, `[presentation][helper]` | one case per shape of FR-023; four ways to rebuild (parameter, preset, click, end of fade); an inner container that is rebuilt after its outer one; the fade with two children seen; scrolling and fractions on both axes; one table per new `TableRule`. **The grace**, on the injected clock: a `showsByParameter` row that shows within it is highlighted and the operation completes; one that stays hidden is `pending` until the grace is over and then ends with `element_not_shown`; an unmarked row is answered in the same tick. In `innexus_tests`, `Innexus_PresentationLateCondition` sets Exciter Type as a host and highlights a control of the new panel at once, without pumping in between: `completed` | NATIVE |
| 006 | `Ruinae_PresentationRebuiltViews` | 12 tab changes, 2 + 2 + 10 entries; `pending` seen before `completed`; the recording component handler counts 0 edits; state bytes equal; only the four switches differ | NATIVE |
| 007 | `<P>_PresentationConditions` (Ruinae, Membrum, Innexus, Gradus) | reads `plugins/<p>/demo/metadata.json`; the three parts of the spec; also, in both directions: `canBeHidden(row)` is true exactly when an entry names the row or an element around it, or the row or an element around it is in the short list. So a row in a `ByParameter` template needs no flag of its own | NATIVE |
| 008 | `<P>_PresentationPopups` (Innexus, Membrum, Ruinae) | open, close, one at a time, a person's close; the preset manager's folders are the temporary ones; the drawer's rectangle at `completed` | NATIVE |
| 009 | the presentation and lifecycle cases, and `<P>_PresentationRebuildStorm` (200 rounds; Gradus, Membrum, Ruinae) | 0 ASan reports, every required case ran | A19 |
| 010 | `<P>_PresentationTexts`; `check-phase19.mjs` | `checkElementTable` empty; identifier = area + semantic ID; review equals listing | NATIVE, EVID |
| 011 | `tests/unit/metadata-conditions.test.ts`, `validator-conditions.test.ts`, `engine-presentation-conditions.test.ts` | one case per refusal; a sidecar with `shownWhile` and a plugin without a presentation schema: member left out, report line there, 0 preset loads; the table of FR-029, each row asked for a condition and for a ramp start; compiler, narration plan and engine against the validator | ORCH |
| 012 | `contracts/*/*.test.mjs`; `unchanged-outputs.mjs` | accept, and refuse each malformed form; hashes equal; byte-equal outputs against the base | ORCH, EVID |
| 013 | `format-doc.test.ts`, `authoring-examples-<p>.test.ts`, `authoring-pack-<p>.test.ts` | 0 errors, warnings, review items; pack written to a temporary folder; Innexus twice; the words "start preset" in both passages | ORCH |
| 014 | `krate_demo_host_tests`: `host/tests/output_params_test.cpp`; `alloc_test.cpp`; `host-source-rules.test.mjs` | the double writes several values per block; last wins; a held UI thread; host and plugin write one parameter in the same block, and the host writes it again after a held "off" (the two cases of 3.13); 1000 blocks with 0 allocations; two message lists equal; planted lock found | NATIVE, ORCH |
| 015 | `lane-m19.mjs`, `metadata-<p>.test.ts` | the bars of the spec, not lowered | M19 |
| 016 | `lane-r19.mjs`, `--judge` | every line of `judgement.md` says yes | R19 |
| 017 | existing cases, two runs. **ON tree** (`run-gate.js --bin build/krate-demo-probes/bin/Release`): `<P>_PresetStatePaths`, `<P>_ProcessAllocatesNothing`, the zoom, roster and editor-lifecycle cases, by filter. **OFF tree:** the same cases, then the whole suites with the per-push filter | green in both, no assertion changed | NATIVE |
| 018 | `off-tree.mjs --fingerprints` runs `<P>_BlockRate_ReferenceFingerprint` by name | `compare-block-rate-fingerprints.js` exits 0 | NATIVE |
| 019 | `source-off.test.mjs` | 0 differences | EVID |
| 020 | `lane-b19.mjs` | exit codes and equal listings | B19 |
| 021 | `lane-s19.mjs` | tolerance 0; OFF against OFF first | S19 |
| 022 | `tools/check-build-warnings.js`; clang-tidy | 0 warnings after emptied object folders | NATIVE, TOOLING, B19 |
| 023 | the eleven lints | exit 0, no baseline grows | TOOLING |
| 024 | `[presentation]` in `profundum_tests`, `seraphis_tests`, `krate_demo_fixture_tests` | green, listings byte-equal | NATIVE |
| 025 | `check-phase19.mjs` and its test | one planted defect per sentence | EVID |
| 026 | `EV/guide.test.mjs` | every hook, shape and file the guide names exists | EVID |
| 027 | CI: `native-plugins-windows` (five legs), `native-windows`, `orchestrator-windows`; `ci.yml` `build-windows` | green, each leg within 60 min; until then PENDING-CI | CI |
| 028 | `test-profile.test.mjs` | seven seeds; one changed or removed seed is red, for each of the seven | EVID |
| 029 | `tests/unit/engine-start-preset.test.ts`, `start-preset-files.test.ts` | the list of calls of the scripted host with a fake clock; refusals with 0 host starts; resume with one changed byte; a host without `stateCaptureFlush`: `host_flush_unsupported`, no preset loaded, 0 recordings, and the adapter refuses the flag; a preset and a `dependsOn` file that change between two attempts, and before a second session: `start_preset_changed`; an abort during the first settle wait, during an attempt's reset and during the cleanup's own wait: 0 further recordings, no fake time passes after the abort, `stateReset` skipped, the host shut down and not killed; a pause during a wait: the wait ends normally and the run goes on after `continue` | ORCH |
| 030 | `host/tests/state_flush_test.cpp`; `Innexus_StartStateSettles` in `plugins/innexus/tests/unit/processor/start_state_test.cpp` | with and without flush; the control without the zero-sample call overwrites the attack | NATIVE |
| 031 | `tests/unit/metadata-<p>-sidecar.test.ts`, `authoring-examples-<p>.test.ts` | the numbers of 3.12 as literals; each page, and for Innexus and Membrum each manual section listed in 3.12, has at least one feature; `presetRoot` and the "Init" texts (3.15); file set = action kinds of the catalog; the compiled walkthrough, which opens no preset browser | ORCH |
| 032 | `tests/unit/metadata-families.test.ts`, `validator-families.test.ts` | the invented plugin; one case per refusal | ORCH |
| 033 | `tests/unit/metadata-condition-sampling.test.ts`, `validator-conditions.test.ts` | a scripted host whose preset leaves one parameter alone | ORCH, M19 |
| 034, 035 | `check-phase19.mjs` | ruling or empty diff; base check, slices, no path of a user folder | EVID |

### 7.2 Functional requirements without a row of their own

| FR | Proof |
|---|---|
| 002 | SC-019, `lint-presentation-api-guard.js` |
| 006 | SC-003 (parameters in the listing), E11 in SC-025 |
| 007 | SC-001 (`audio.*` checks), SC-006 |
| 009 | the end check of the shared session in every case; SC-028 |
| 018 | SC-005 fade case, SC-006 |
| 034, 035 | R19 (a take of Gradus, Membrum and Ruinae with audio); no code |
| 036 | `EV/phase19-data.test.mjs`: each run configuration validates, its seed names the plugin, its file bytes equal the committed ones |
| 039 | SC-025; the reviewer opens the cited lines |
| 041 | `metadata-<p>-sidecar.test.ts`: `presetRoot`, the number of files it finds, "starting point" in each "Init" description |
| 042 | SC-015 makes the snapshot again; `EV/phase19-data.test.mjs`: the README's SHA-256 equals the committed file's |
| 040 | SC-025 |
| 045 | SC-016: the runs have no voice files |
| 046, 047, 053 | SC-025 |

### 7.3 Edits of existing tests

Assertions keep their meaning; each edit is listed in `EV/test-edits.md` with its reason:

- `tests/unit/interfaces.test.ts`: the pinned types and export lists of 3.8 to 3.11;
- callers of `resolveSegment` in tests: the fifth argument `'defaults'`;
- `tests/unit/format-doc.test.ts`: new passages;
- pinned reports whose hint text changes (`npm run pin:reports`);
- fake host and scripted host: `loadPresetFile`, `flush`, `settle`, `signal`, and the capability `stateCaptureFlush`, which a case can leave out;
- `TH/presentation_conformance_run.h`: new members and checks, no old check changed;
- `TH/presentation_conformance_schema.h`: `visitPlaces` and `lookAtEveryPlace` also visit the conditions (3.6). Without the hook the places are those of today, so nothing changes for the two older plugins and the fixture;
- `TH/presentation_frame_walker.h`: the two new ways to show; the old four keep their meaning.

### 7.4 Tests of the evidence scripts

Each uses a temporary folder and seams instead of a host, plugin or FFmpeg. One planted defect per rule of SC-020, 021, 025, 028, 034 and 035. A text scan of the scripts finds no plugin folder name outside the list of data files.

---

## 8. Build integration

### 8.1 `package.json`

No new script. The new files fall under the globs of `test`, `test:contracts` and `test:host`; `contract-globs.test.ts` checks this.

### 8.2 CMake

- `plugins/shared/CMakeLists.txt`: one source in `krate_presentation_helper`, and `vstgui_uidescription` as a PRIVATE link, because the helper asks for `UIViewSwitchContainer`.
- `plugins/shared/tests/CMakeLists.txt`, in its `if(KRATE_PRESENTATION_API)` block (:138-146): the four test files, `tests/test_helpers/presentation_test_window.cpp` and `vstgui_uidescription`. The window file also joins the five plugins'
  test programs. It has no unity wrapper, so it is compiled alone.
- `plugins/{vorago,gradus,innexus,membrum,ruinae}/CMakeLists.txt`: the block of 3.14. `tests/CMakeLists.txt` of each: the presentation sources inside `if(KRATE_PRESENTATION_API)`, `nlohmann_json::nlohmann_json` and the test data folder, before `krate_test_pch` and
  `krate_test_unity`, as in `plugins/seraphis/tests/CMakeLists.txt`, about :193-216.
- `host/CMakeLists.txt` and `host/tests`: `output_params.cpp` and two test files.
- **ON tree** (agents configure it only when it is missing):

```
"/c/Program Files/CMake/bin/cmake.exe" -S . -B build/krate-demo-probes -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DSMTG_CXX_STANDARD=20 -DVSTWORK_BUILD_TESTS=ON -DVSTWORK_BUILD_KRATE_DEMO_PROBES=ON -DKRATE_PRESENTATION_API=ON -DVSTWORK_COPY_TO_VST3_FOLDER=OFF -DVSTWORK_INSTALL_PRESETS=OFF -DGIT_EXECUTABLE="C:/Program Files/Git/cmd/git.exe"
```

- **OFF tree** `build/krate-demo-off19`: the same with `-DKRATE_PRESENTATION_API=OFF`.
- Agents build test programs, host and fixture with `-m:2`, never a bundle target of a plugin.

### 8.3 clang-tidy

Every target exists in both scripts: `shared`, the five plugins, and `krate-demo` for the host and the fixture. No scan root is added. Runs analyse changed files only: `./tools/run-clang-tidy.ps1 -Target <t> -BuildDir build/windows-ninja -Jobs 4`. The database must
have the option ON, or the new files are not in it; the task checks that and names the configure command when it is not.

### 8.4 CI: `.github/workflows/demo-ci.yml`

New job, copied from `native-windows` (checkout, FetchContent cache, MSVC, ccache restore only, Ninja configure with the same options), with the same pinned action hashes:

```yaml
  native-plugins-windows:
    name: Native plugins (${{ matrix.plugin }})
    runs-on: windows-2022
    timeout-minutes: 60
    strategy:
      fail-fast: false
      matrix:
        include:
          - { plugin: gradus,  bundle: Gradus,  variable: KRATE_DEMO_GRADUS_VST3 }
          - { plugin: innexus, bundle: Innexus, variable: KRATE_DEMO_INNEXUS_VST3 }
          - { plugin: membrum, bundle: Membrum, variable: KRATE_DEMO_MEMBRUM_VST3 }
          - { plugin: ruinae,  bundle: Ruinae,  variable: KRATE_DEMO_RUINAE_VST3 }
```

Steps of a leg: build `<Bundle> <plugin>_tests krate_demo_host`; `check-build-warnings.js`; `check-presentation-absent.js` must exit 1 on the ON bundle; the profile with a seeded `update_state.json`, then `run-gate.js --scope all --filter "[presentation]$T,[ui]$T,[lifecycle]$T,[controller]$T"`
with its `# gate-all-ok:` reason, then `cmp` of the seed; `npm ci`; `npm run test:host -- tests/host-real/metadata-<plugin>.test.ts`. The exclusions `$T` stand in every comma part, as in the Seraphis step. Each step prints one notice or error.

- `native-windows` gets no plugin of this phase. It proves the helper, host and fixture cases of SC-005, 014, 024 and 030 (host half).
- `orchestrator-windows` picks up all new vitest and contract tests in its existing steps.
- `tools/hooks/guard-ci-gates.js` (:126-139): no new command; the task confirms that its globs reach the new tests. `EV/*.test.mjs` are local, as in Phases 16 to 18.
- **The Vorago leg is added only with a recorded yes.** Slice 0 writes the job with the four plugins above. The Vorago slice adds `{ plugin: vorago, bundle: Vorago, variable: KRATE_DEMO_VORAGO_VST3 }` after `EV/vorago-ruling.md` holds the
  yes. Without an answer the leg would build a Vorago without presentation code, and its bundle check would be red (FR-059). SC-027 then counts four legs.
- The job is written, not pushed. **PENDING-CI:** SC-027.

### 8.5 `.gitattributes`

`specs/krate-demo-phase19/evidence/projects/** -text`, with a comment line. The other new files fall under lines that exist.

### 8.6 Order of work

One heavy job at a time: `-m:2`, `run-gate.js --share 4`, clang-tidy `-Jobs 4`. Tasks inside a row touch different files.

| Group | Work | Gate |
|---|---|---|
| **S0** | base check (`base-check.md`: rows for Phases 25, 22 and 23), the row "Host protocol" of the spec's Contracts table (0.2, 10), phase base, `exceptions.md` with E1 to E21, `lane-common.mjs`, `test-profile.mjs`, `off-tree.mjs`. The numbers of 3.12 are not read here but in each plugin's slice | EVID |
| **S1** | the test window (3.5) first; helper: table and adapter (3.1, 3.2); then watcher and bindings (3.3); then provider (3.4). One after another: shared files | NATIVE: `shared_tests`, then SC-024 |
| **S2** | walker and probe with fixture negatives; then the shared session and `TH/parameter_list.h` | NATIVE |
| **S3** | in parallel to S1: schemas and types in one task; then families, conditions and sampling in the generator; the catalog's members; then **one task** for `indexCatalog`, the validator, `rules.ts`, `FORMAT.md`, `AUTHORING.md`, the pinned reports and `format-doc.test.ts` (4.2, first row); then the engine tracker | ORCH |
| **S4** | host: output parameters; flush and its capability. Adapter and engine: hashes, settling, stopping. Last **one task** that lets `validate` and `run` use `segmentStart: 'unknown'` and changes the start-preset passages of `FORMAT.md` with their test (4.2, second row) | NATIVE, ORCH |
| **S5** | guide and `presentation-api.md`; `unchanged-outputs.mjs`; `phase19-data.test.mjs`; CI job with four legs; lane scripts; roadmap lines | ORCH, EVID, TOOLING |
| **S6** | closing task of slice 0 | all of the above, scoped |
| **V** | Vorago slice, only after the yes; also its leg in the CI job | as below |
| **G, I, M, R** | per plugin: (1) the parameter cases of 3.12, `blocked` when a number differs; then the identifier review; (2) table, texts, adapter, controller block, CMake; (3) conformance, schema, texts tests, and the plugin's own; the named cases of SC-017 in the ON tree; baseline entry removed; (4) sidecar with its review and test, run configuration and lane data with `phase19-data.test.mjs`; SC-007; (5) `blocked` until B19 and M19 are recorded; (6) corrections, snapshot case, the snapshot's README checked, examples, smoke demo; (7) `blocked` until R19; (8) closing task, with SC-017 in the OFF tree | NATIVE, ORCH, EVID, TOOLING |
| **Z** | `unchanged-outputs.mjs` again, `source-off.test.mjs`, `check-phase19.mjs`, `compliance.md`; the main loop runs A19 and S19 | EVID |

- `plugins/gradus` to `ruinae` are file-disjoint, so table and sidecar work of two plugins may be written side by side. Builds are not.
- A task that waits for a lane looks at the record files itself and returns `blocked` with the list of what is missing. On resume the cached answer counts as done, so the tasks after it look again.
- The Gradus slice comes before Innexus, Membrum and Ruinae because it proves scroll and rebuilt views in the smallest editor.
- A test gate runs only what the change reaches: `run-gate.js` scopes itself; the suites of Profundum and Seraphis run after a helper change with `--filter '[presentation]'` parts only.

---

## 9. Plugin-side changes

| Plugin | Files | `editor.uidesc` | Default look |
|---|---|---|---|
| all five | 3.14; `CLAUDE.md` section; `demo/metadata.json`; tests | **no change**, so no XSLT is needed | cannot change: with no highlight the overlay draws nothing; SC-021 proves it |
| Gradus | an ON-only interface block in the controller header | none | |
| Ruinae | an ON-only accessor for drawer and overlay state | none | |
| shared | `H/` only; `plugins/shared/src/ui/` is not touched | none | |

- The rows bind by control tag, `custom-view-name`, `uidesc-label`, view class and enclosing place. When a view cannot be told apart that way, the task uses a class test or the child index, and **not** a new label. If neither works, it stops: a
  `uidesc` change is outside this phase and goes to the user.
- Processor, parameters, state, presets, `plugin_ids.h`, `resources/`, `version.json` and `CHANGELOG.md` have an empty diff (SC-019).
- Lints that must stay green: the eleven of SC-023, and `lint-plugin-presentation.js` with the shrinking baseline. Presentation code in a controller is not on the audio path; a hit of the audio-thread lint is answered by another name, not by a baseline entry.

---

## 10. Lanes that need the user or the main loop

`EV/lanes.md` has an entry for each: SC, reason, what the user does first, exact command, what it runs, record, pass, if it is red, status. No agent runs one. One at a time, alone on the machine. `<data>` is `EV/projects/<p>/acceptance-<p>.json`.

| Lane | The user first | Script | Record |
|---|---|---|---|
| **B19** bundles, pluginval | nothing | `node EV/lane-b19.mjs <data>` | `EV/records/lane-b19-<p>/` |
| **M19** metadata, onsets | nothing; no window, no sound device | `node EV/lane-m19.mjs <data> --manual`, then without; `--snapshot` after a sidecar change | `EV/projects/<p>/manual.html`, `records/lane-m19/`, `records/onsets.json`, the snapshot |
| **R19** smoke recordings | **unlocks the desktop, turns notifications off, leaves mouse and keyboard alone**, about one minute of recording per plugin plus start and checks | `node EV/lane-r19.mjs <data>`, then `--judge` | `EV/records/lane-r19-<p>/` |
| **A19** AddressSanitizer | nothing | `node EV/lane-a19.mjs` | `EV/records/lane-a19/` |
| **S19** screenshots | nothing | `node EV/lane-s19.mjs` | `EV/records/lane-s19/` |
| **CI** | opens the one pull request of the roadmap | none | `compliance.md` |

- **B19** checks first that both trees have both install switches OFF and the wanted value of the option, and that the build inputs are committed. pluginval gets the bundle's path and a redirected profile. The OFF bundles are removed
  afterwards.
- **M19, prepare.** For Innexus the script writes a WAV of 2 s with a harmonic tone into the project folder, runs `Innexus_WriteStartPreset` with the two paths in environment variables, and checks that both files exist. The case saves the state at once, before the analysis is
  in it.
- **M19, settling time.** Captures with a flush after 0.25, 0.5, 1, 2, 4, 8, 16 and 30 s, and one after 60 s, each on a fresh load. The time is the first that equals the last. `settleMs` is at least three times that, rounded up to a full second.
- **M19, manual page.** `gen-site.js` renders locally; the page is copied byte by byte, as in lane W18.
- **M19, wall clock.** Pacing is real time, so 345 presets and five default sounds are measured one after another. The record keeps the wall clock of each plugin.
- **R19** takes the segments from the smoke demo and the frames from `lane-data.json`. The main loop judges; a "no" is exit 1.
- **S19** exits 2 with "NO RESULT, repeat the run" when the two OFF renders differ.
- **After a red lane:** a change under `plugins/`, `dsp/` or the host repeats B19 for the plugins it reaches. A sidecar change repeats M19 `--snapshot` and R19 of that plugin only.

---

## 11. Safety

- **Loading.** Tests build controller and processor in process. Lanes and CI load bundles from a build tree by absolute path; the host refuses the system VST3 folders. `metadata-<p>.test.ts` refuses a path outside a build tree.
- **Installing.** Nothing installs. The user unloads no plugin. The lanes check both install switches first and compare the listings of the system folders afterwards.
- **Settings.** The shared session redirects the settings folder and seeds the update state; every test program runs inside `test-profile.mjs`; every host session has its own settings folder.
- **Files.** Tests write to a temporary folder. In the in-process C++ tests browsers open on temporary preset folders, so `Documents` and `ProgramData` are neither created nor read. In a host session `USERPROFILE` and `APPDATA` are redirected
  and `PROGRAMDATA` is not, so no recorded demo opens a preset browser (3.15). Lanes write to `F:/tmp/krate-demo-phase19/`, their record folders and the snapshot folder.
- **Deleting.** A lane deletes only its own scratch folder, by its full name.
- **Stopping.** The engine clears the schedule and releases the notes, then stops the host; a host that does not answer is ended (Phase 5). A wait for the start state ends at once on an abort, through the abort signal of `RunControl`; the
  cleanup then makes no settled reset and shuts the host down (3.11, SC-029).
- **Validation gate.** The start preset does not go around it: `run` validates with the same start mode, and the engine compiles only a result bound to the file's hash. The rules become stricter, never looser.
- **Parameter path.** A sweep, ramp or set of an instance goes through the same schedule as any parameter. Output values never go back to the processor. No presentation operation touches the audio thread.
- **Coordinates.** `partOfView`, offsets and rectangles stay in the plugin. `no-coordinates.test.ts` also covers the new members of the schemas.
- **Network and AI.** None. `lint-demo-no-ai.js` and its `--root EV` run stay green.
- **Private data.** A start preset holds a path of this machine, so it and its sample stay out of the repository. `check-phase19.mjs` looks for user folders in all committed files of the phase.
- **Never in a test:** a system VST3 folder, `ProgramData`, the user's settings, a bundle build, pluginval, `tools/gen-screenshots.js`, the desktop, FFmpeg, voice files, an LLM, a CI trigger.

---

## 12. Risks

| # | Risk | Mitigation |
|---|---|---|
| K1 | Ruinae's catalog (about 850 KB by estimate) does not fit into a chat with format text and manual | measured after M19. First shorter descriptions, then one line per record for the members that only this phase adds: family instances and `conditionValues`. Everything else keeps the form of `serializeCatalog` (`src/authoring/catalog.ts:89-91`), because FR-032 and SC-012 require the older catalogs byte for byte. No parameter is left out. If it still does not fit, the main loop asks the user |
| K2 | Phases 25, 22 and 23 change the same files (`process_loop.cpp`, resolver, highlight look, FORMAT) | S0 finds code by name and records each contradiction before any code. The flush flag against Phase 25's early return is its first row |
| K3 | A callback of the watcher runs while VSTGUI is in the middle of a removal | the callback only clears pointers and sets a flag; the walk runs later. A19 with 200 rounds |
| K4 | The 100 ms grace is too short on a slow machine | it only turns a correct file into a failed attempt, never the reverse; the run retries as configured. `Innexus_PresentationLateCondition` covers the slowest known case, R19 the real one. Raising it must stay under the 300 ms of `LIMITS.settleMs` |
| K5 | A hand-written condition is wrong or gets old | SC-007 against the live plugin in both directions |
| K6 | `Ruinae_PresentationConditions` part three is large: about 400 parameters, each with its values, on 18 pages, for each entry | it compares which elements show, without a presentation request; parameters are set on the controller only. One case per main tab, so shards share the work. Measured in the task; over 15 s it is split further, never thinned out |
| K7 | A leg of the new CI job exceeds 60 minutes | one plugin per leg; ccache; the build has no other plugin. Until the pull request the time is an assumption |
| K8 | A drum kit has a pad that does not answer the lane's note | the note is chosen as one that a pad of every kit answers; `lane-data.json` holds it |
| K9 | Fewer than 90 % of a plugin's presets pass the sound check (Gradus's audition voice, Ruinae's `Arp` presets) | the lane exits 1 and the user decides. The bar stays |
| K10 | Innexus's analysis time differs between machines | the factor three; `start_state_unsettled` for the near miss. The run configuration is for this machine |
| K11 | A key does not tell two views of a rebuilt template apart | class test or child index; otherwise stop (section 9) |
| K12 | The user says no to Vorago | nothing depends on that slice; FR-059 lists what falls away |
| K13 | Gradus's speed curve controls cannot be shown by any action | E21: accepted, with a hint; the probe shows them through its condition hook, so the elements are still checked |

---

## 13. Plan decisions and open questions

- **PD1.** Rows that can be hidden are marked in the table, not found out at run time. Only marked rows wait for the grace, so the two older plugins behave as before.
- **PD2.** One general `PendingWork` instead of one mechanism each for menus, popups, fades and late parameters.
- **PD3.** `kMaxRowParameters` stays 7. The contract allows 16, but no element of the five needs between 8 and 16; a view with more names those that apply to all of it.
- **PD4.** The helper asks a switch container whether it has settled. No time is written in a table.
- **PD5.** Conditions are replayed in a module of their own and not inside `resolveSegment`, because they differ in three points. A shared case table keeps both together.
- **PD6.** A family instance is written out with its VST ID, not computed from a base and a step. The check is then the ordinary join.
- **PD7.** A family's own ID may stand in the texts of the metadata, never in a demo file.
- **PD8.** The wait and the flush belong to `resetToKnownState()`. The engine's four places need no code of their own.
- **PD9.** Output parameters have their own slots and do not use the mirror. The mirror reports transitions and logs entries; output values must do neither.
- **PD10.** A list that keeps the last value is a new class. `FixedParameterChanges` refuses a point when it is full, which would keep the first value.
- **PD11.** Ruinae's overlay is three popups for one view, because each button opens another envelope.
- **PD12.** `manual.html` is made by a step of lane M19.
- **PD13. Beyond FR-020:** a request for a marked row waits up to 100 ms before it is refused with `element_not_shown` (3.4). No FR asks for it. Without it a file that the validator accepted could fail by chance, against S4. It
  delays only refusals, and only for marked rows.
- **PD14.** `flush` has a capability and no new protocol number: nothing that an older application or host does changes, and only a run with a start preset needs the new host.
- **PD15.** An abort during a settle wait costs the session, not the wait. The run ends anyway, and a plugin whose analysis is still running must not be compared with the settled baseline.
- **PD16.** The parameter numbers are read in process by each plugin's test program. A lane that builds five bundles only to count parameters would hold up the start of each slice.

**Open questions for the user:**

1. **Vorago (FR-059).** May Vorago's ON build, which is never installed or published, add the presentation interface to its frozen controller? Nothing in the plan replaces this answer.
2. **Gradus's visible playhead.** Is it right that 3740 is mapped as a read-only entry, against the words of FR-057 and SC-031 (0.2, 1)? The plan assumes yes, because the Phase 6 join demands it.
3. **E10.** Should a later phase record MIDI output? This phase defers it.

---

## Review notes

For the challenge step: the places where this plan could be wrong.

1. **The numbers of 3.12** come from bundles built on 2026-12-17. Since then only controller and UI files of the five plugins changed, so the parameters should be equal. The first task of each slice reads them from the real controller.
2. **Catalog sizes are estimates** from the parameter dump with texts of average length, not a measured pack.
3. **Removal order in VSTGUI** (3.3) was read, not run. The four rebuild cases of SC-005 are written first for that reason.
4. **The settling test of a container** relies on the number of children and the alpha value. If a container is found that settles in another way, the check belongs into `containerIsSettled` only.
5. **CI job names and pinned hashes** are those of today; Phase 25 adds a step to `native-windows`, so the copy is made from the file as it is then.

**Resolved in the challenge round.** All 21 issues of the first round are applied; none was rejected. Four points differ in detail from the suggestion:

- **Parameter numbers:** of the two ways offered, the in-process one, and per slice instead of in S0. A case under `plugins/vorago/` before the user's yes would break SC-034.
- **The host-protocol row of the spec** is corrected by the first task, not here, because this step changes the plan only (0.2, 10).
- **After an abort** only a run with a start preset skips the reset. Every other run keeps today's cleanup, so FR-032 holds.
- **The walker's two new ways to show** (3.6) were not in the review. `pad_grid` with its own parameter needs them: today every element of a shared view gets all parameters of the view, and `schema.related_parameter` would be red for the pads.
