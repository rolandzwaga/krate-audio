# Implementation Plan: Krate Demo Phase 27: Every Editor Window on Its Own

**Spec:** `specs/krate-demo-phase27/spec.md` (clarified, no open question)
**Roadmap:** `specs/Krate-demo-roadmap.md:2005-2050`
**Status:** DRAFT. A plan only: nothing was built, run or changed for it.
**Date:** 2026-12-27, read at `239cb3cb0` on `feat/krate-demo`.

---

## 0. Reading guide

- Line numbers are of `239cb3cb0`. The build finds code by name; task 1 writes the differences to `evidence/base-check.md` (FR-062).
- Short names: `SH` = `plugins/shared/src/ui`, `TH` = `tests/test_helpers`, `EV` = `specs/krate-demo-phase27/evidence`, `VG` = `extern/vst3sdk/vstgui4/vstgui`, `C/<p>` = `plugins/<p>/src/controller`.
- "Agent" = a build agent. "Main loop" = the session that runs lanes and commits. An agent never commits, never builds a bundle target, and never runs a lane of section 10.
- C++ signatures are sketches. Names may change; the behaviour of the FR does not.

### 0.1 Preconditions

| # | What | How it is checked |
|---|---|---|
| P1 | Phase 18 is recorded as closed (FR-061) | The first task reads `specs/krate-demo-phase18/evidence/records/closing.md` and the `Status` rows of its `lanes.md`; it stops when one is open |
| P2 | The phase base | One line `## Phase base: <40 hex>` in `EV/records/start.md`, the form that `phaseBase()` reads (`specs/krate-demo-phase17/evidence/lane-common.mjs:42`) |
| P3 | Names and facts of the spec still hold | `EV/base-check.md`. A difference that contradicts an FR goes to the user before any code |

### 0.2 What this plan makes more exact than the spec

None of these changes a requirement.

| # | Subject | What was found | What the plan does |
|---|---|---|---|
| PC1 | FR-010, the window of a control | In a headless test a view has neither a frame nor a parent: both are set in `CView::attached` (`VG/lib/cview.cpp:440-452`). Walking up from the control finds nothing | `windowOf(view)` asks the frame first, and otherwise searches **down** from the frame of each window with `CViewContainer::isChild(view, true)` (`VG/lib/cviewcontainer.h:76`). It works in a host and in a test |
| PC2 | FR-004, a set whose editor failed to open | A new editor can get the address of the failed one. `open` deletes the frame when `enableEditing` fails (`vst3editor.cpp:1330-1335`) | A set watches the frame of its editor. When that frame dies before `didOpen`, the set is dead and the next call that names the address makes a fresh one |
| PC3 | FR-005, a window that closes itself inside its own callback | Forgetting the set at once would free it while its function still runs | A set closed during a callback is moved to a list of closed sets and deleted when the outermost callback has returned |
| PC4 | FR-021, FR-025: what another thread may read | Only Membrum's `requestViewRefresh` is written for a call from another thread (`controller_view_sync.cpp:73-95`), and it decides by thread id. Disrumpo's data callback runs on the UI thread (`queueOpened`, `controller.cpp:1577-1579`); its flag `editorClosing_` is atomic only as a guard | Membrum's `uiThreadId_` becomes a `std::atomic<std::thread::id>`. The count of open windows is a `std::atomic<int>`, because it replaces Disrumpo's guard. No other member of `EditorWindows` may be read from another thread, and no set is ever reached from one (4.7) |
| PC5 | FR-046, "all statics that can change" | `static const char* names[]` is an array of pointers that can change. A search finds 19 of them in UI code, for example `plugins/disrumpo/src/controller/views/dynamic_node_selector.cpp:170`, `plugins/disrumpo/src/controller/parameter_registration.cpp:378`, `plugins/innexus/src/controller/views/confidence_indicator_view.cpp:65` | W5 reports them. The fix is one `const` (`static const char* const names[]`), in the commit of the plugin. No marker, and the table of FR-046 stays complete |
| PC6 | FR-053 and the present rule 2 of the same lint | Rule 2 wants `startPolling(` and `stopPolling(` in every controller (`tools/lint-plugin-editor-baseline.js:158-163`). FR-009 moves both to the shared solution | While plugins move, rule 2 accepts either form. In commit 16 only the new form is left (section 3.8). **This departs from one sentence of FR-009**, that the rules of root `CLAUDE.md` for the banner "stay valid": what they ask for stays (every editor has the check, and its banner is polled while it is open), but a plugin written from the old words would fail the new rule 2. So section 9 changes that bullet of `CLAUDE.md` too |
| PC7 | FR-063, "each commit leaves everything green", and FR-047, "red first" | The new cases are red until their plugin is fixed | They are committed with the hidden tag `[.]` in the red-run commit. The commit that fixes the plugin takes the tag away. `git diff` of the test file between the two commits is then the proof of SC-002 that nothing was loosened |
| PC8 | FR-042, FR-047: how a custom view is described | Every custom view class looked at has public getters for what it shows (for example `morph_pad.h:98-150`, `memory_slot_status_view.h:27`, `pin_flag_strip.h:45`, `category_tab_bar.h:26`) | The hooks use those. If the base check finds a class without one, a read-only one-line `...ForTest` getter is added with the tick seams and written to `test-edits.md` |

---

## 1. Summary

1. **Three new headers in `SH`:** `view_slot.h`, `window_watcher.h`, `editor_windows.h`. `per_editor_views.h` stays the store.
2. **A plugin keeps** one struct of slots (`C/<p>/editor_views.h`) and a few functions that take *a window*. `didOpen` and `willClose` become one line each.
3. **One probe** in `TH`, green in nine plugins, and shown red on the unfixed code of seven.
4. **One lint** with six rules and an empty baseline at the end; one new rule in the editor lint.
5. **One small Windows program**, `tools/two_window_check.cpp`, for lane W27.
6. No parameter, state, `process()`, `editor.uidesc`, schema, version or npm change.

---

## 2. Architecture

### 2.1 Who owns what

```
Controller (one per instance)
 |- parameters, state mirrors, processor data, clipboard, "last chosen" values      plain members
 `- EditorWindows<MyViews> windows_                                                 the only window member
     |- open count (atomic), one tick timer, parameter logic                        first open .. last close
     `- PerEditorViews<Window>
         |- Window (editor A): MyViews (slots, selection), banner, watchers, listeners
         `- Window (editor B): the same, separate
```

### 2.2 How things reach a window

| Cause | Way |
|---|---|
| Click on a control | The function was made with its window, or asks `windowOf(control)`. It acts on that window |
| Parameter change | VSTGUI updates bound controls of each editor by itself. For the rest `setParamNormalized` runs `windows_.forEach(...)`, or a watcher of each window fires |
| State load | One guard hides every frame; after the load `forEach(syncWindow)` |
| Processor data | Stored once in the controller; the next tick takes it once and gives the same value to every window |
| A window opens | `created` sets the start selection, VSTGUI builds the views and fills slots, `opened` shows the present state |

### 2.3 Threads

| Code | Thread |
|---|---|
| Everything in `SH`, every hook, tick, watcher, listener | UI thread |
| `EditorWindows::anyOpen()` | any thread (atomic read) |
| Disrumpo and Innexus `onDataExchangeBlocksReceived` | UI thread, because `queueOpened` sets `dispatchOnBackgroundThread = false` in both (`plugins/disrumpo/src/controller/controller.cpp:1577-1579`, `plugins/innexus/src/controller/controller.cpp:1212-1220`). That stays. The members they write (`cachedDisplayData_`, `pendingMeters_`, `dataExchangeActive_`, `fallbackTickCounter_`) are plain and not synchronised, so nothing may call them from another thread. They store data and touch no set |
| Membrum `requestViewRefresh`, `update` | any thread. On a thread other than the recorded UI thread they only set bits in `pendingViewRefresh_`; they never reach a set (4.7) |
| Audio thread | nothing in this phase |
| `two_window_check` | one thread, its own message loop |

---

## 3. Modules

### 3.1 `SH/view_slot.h` (new; FR-002)

A pointer to one view that is null from the moment VSTGUI deletes the view. It generalises `CachedViewRegistry::track` (`plugins/ruinae/src/controller/cached_view_registry.h:28-130`), without its limit of 128.

```cpp
template <typename T>
class ViewSlot final : private VSTGUI::ViewListenerAdapter {
public:
    ViewSlot() = default;
    ~ViewSlot() override { clear(); }
    // neither copied nor moved: the view holds this address

    ViewSlot& operator=(T* view) { set(view, view); return *this; }   // T derives from CView
    void set(T* object, VSTGUI::CView* view);                          // an interface and the view that implements it
    void clear() noexcept;                                             // unregisters; the view stays

    [[nodiscard]] T* get() const noexcept;
    [[nodiscard]] T* operator->() const noexcept;
    operator T*() const noexcept;                                      // `if (slot)`, and passing it on

private:
    void viewWillDelete(VSTGUI::CView* view) override;                 // unregisters and nulls, only when it is ours
    T* object_ = nullptr;
    VSTGUI::CView* view_ = nullptr;
};
```

- Assigning the same view again does nothing, so no listener is registered twice. Assigning another one unregisters from the old view first; its later deletion then does not reach the slot.
- VSTGUI asserts in `CView::beforeDelete` that no listener is left (`VG/lib/cview.cpp:240-247`), so `viewWillDelete` unregisters.
- `std::array<ViewSlot<IArpLane>, 9>` works; Gradus calls `lanes[i].set(lane, lane->getView())`.
- **Errors:** a null view is `clear()`. Nothing throws.

### 3.2 `SH/window_watcher.h` (new; FR-006)

```cpp
/// Parameter logic that must stop listening before it is released.
class ParameterLogic : public Steinberg::FObject {
public:
    virtual void deactivate() noexcept = 0;   // no delivery after it, no dependent left; may be called twice
};

/// Watches one or more parameters for one window and calls a function.
class WindowWatcher final : public ParameterLogic {
public:
    using Handler = std::function<void(Steinberg::Vst::ParamID)>;
    WindowWatcher(std::vector<Steinberg::Vst::Parameter*> watched, Handler handler);
    ~WindowWatcher() override;                 // deactivate(), then releases the parameters
    void deactivate() noexcept override;
    void PLUGIN_API update(Steinberg::FUnknown* changed, Steinberg::int32 message) override;
    [[nodiscard]] static int liveCountForTest() noexcept;
};
```

- The model is `TapEditorParamBridge` (`C/iterum/tap_editor_param_bridge.h`): `addRef` and `addDependent` per parameter, an `active_` flag tested first in `update`, only `kChanged`. It moves here and the Iterum file goes.
- "One parameter" of FR-006 becomes "one or more", because three present classes watch more: `CompoundVisibilityController` (`C/iterum/visibility_controller.h:326`), `AnimatedExpandController` and the tap editor bridge.
- **Ownership:** only `Window::watch` makes one, with `Steinberg::owned(new ...)`. That ends the leak: `IPtr::operator=(I*)` adds a reference (`pluginterfaces/base/smartpointer.h`).
- **Start value:** `watch` calls the handler once, directly. The present classes call `deferUpdate()` in the constructor (`C/iterum/visibility_controller.h:56`), which with two windows would also notify every other dependent. A window whose views change later is served by the next change, as today.
- `liveCountForTest` counts for SC-004. It is a module-wide counter, so it carries the marker `editor-window-ok: test counter, read by shared_tests only` and is listed in `compliance.md` (FR-046). It exists only while `KRATE_EDITOR_WINDOWS_TEST_COUNT` is defined, which `shared_tests` alone does; no published binary has it.

### 3.3 `SH/editor_windows.h` (new; FR-001, FR-003 to FR-005, FR-007 to FR-011, FR-013)

```cpp
template <typename Views>
class EditorWindows {
public:
    class Window {
    public:
        Views views;
        [[nodiscard]] VSTGUI::VST3Editor* editor() const noexcept;     // null in headless calls without an editor
        [[nodiscard]] VSTGUI::CFrame* frame() const noexcept;          // of its own editor; null without one
        [[nodiscard]] bool isOpen() const noexcept;                    // between didOpen and willClose
        Views* operator->() noexcept { return &views; }
        [[nodiscard]] WindowRef ref() const noexcept;                  // {windows, id}; get() is null after the close

        /// Runs `handler(window, id)` now with the first id (`atOnce`), and at every change until the window closes.
        void watch(std::vector<Steinberg::Vst::Parameter*> params,
                   std::function<void(Window&, Steinberg::Vst::ParamID)> handler, bool atOnce = true);
        /// Listens to `control` until the control or the window goes, whichever is first.
        void listen(VSTGUI::CControl* control, std::function<void(Window&, VSTGUI::CControl&)> onValue);
    };

    struct Hooks {                                      // every one may be empty
        std::function<void(Window&)> created;           // the set was made: start values of the selection (FR-013)
        std::function<void()>        firstOpen;         // 0 -> 1, before `opened`
        std::function<void(Window&)> opened;            // every open: watchers, overlays, show the present state
        std::function<void(Window&)> closing;           // every close, while the views live
        std::function<void()>        lastClose;         // 1 -> 0, after everything of the window is released
        std::function<void()>        tick;              // once per tick, first: take the data
        std::function<void(Window&)> tickWindow;        // then per window: show it
        uint32_t tickIntervalMs = 0;                    // 0: no tick
    };

    void configure(Hooks hooks);                        // Controller::initialize
    void didOpen(VSTGUI::VST3Editor* editor);
    void willClose(VSTGUI::VST3Editor* editor);
    void terminate() noexcept;                          // closes what is open, in order, and drops every set

    [[nodiscard]] Window& of(VSTGUI::VST3Editor* editor);      // makes the set at the first call that names the editor
    [[nodiscard]] Window* windowOf(const VSTGUI::CView* view); // PC1; nullptr: no window of this controller
    template <typename Fn> void forEach(Fn&& fn);              // every living set, also one that is being built
    [[nodiscard]] bool anyOpen() const noexcept;               // any thread
    [[nodiscard]] int openCount() const noexcept;

    /// Kept from now to the last close, then deactivated and released (Disrumpo's NodeSelectionController).
    void keepWhileOpen(Steinberg::IPtr<ParameterLogic> logic);

    /// The slot for `createSharedEditorView`; polled from open to close (FR-009).
    [[nodiscard]] ViewSlot<UpdateBannerView>& banner(VSTGUI::VST3Editor* editor);

    /// Hides every open frame; its end shows and repaints those that are still open (FR-008).
    [[nodiscard]] InvalidationGuard hideFrames();

    // Presentation code and ...ForTest functions only (lint rule W6; FR-011)
    [[nodiscard]] const Views* newest() const noexcept;
    [[nodiscard]] VSTGUI::VST3Editor* newestEditor() const noexcept;

    void tickForTest();
    [[nodiscard]] bool wantsTick() const noexcept;      // anyOpen() && tickIntervalMs != 0
    [[nodiscard]] bool hasTimerForTest() const noexcept;
};
```

**Order of `didOpen(editor)`:** take or make the set; mark it open; count up; at 1: `firstOpen`, then start the timer; `opened(window)`; `banner->startPolling()`. A second `didOpen` for an open window does nothing.

**Order of `willClose(editor)`:** unknown or not open: return. `closing(window)`; `banner->stopPolling()`; deactivate and release the watchers; release the listeners; empty the slots by deleting the set; count down; at 0: stop the timer, deactivate and release the kept logic, `lastClose`. This all happens in `willClose`, because the frame and its views still live there (`vst3editor.cpp:1372-1378`).

- **`willClose` of a set that was never opened** (a headless test that calls `createCustomView` and `willClose` only) drops the set and changes no count.
- **Callbacks that open or close:** `forEach` runs over the ids of the sets, taken before it starts, and looks each one up again. A set that closes meanwhile is moved to the closed list (PC3). A set that is made meanwhile is not visited in that round.
- **Dead sets (PC2):** the set registers a view listener on `editor->getFrame()` when it is made. `newest`, `forEach` and `windowOf` skip a dead set.
- **The timer** is a `CVSTGUITimer` with a function (`VG/lib/cvstguitimer.h:22`), as Profundum's `editorSyncTimer_`. Its callback and `tickForTest()` call the same private function. When `Timer::create` answers null (a bare Linux test) `wantsTick()` is still true.
- **`InvalidationGuard`** holds the ids of the sets whose frame it hid. Its destructor calls `setVisible(true)` and `invalid()` on those that still live: the body of the three private guards (`C/iterum/controller.h:268`). It may be nested: only the outermost shows again.
- **`listen`** keeps a small `IControlListener` with a function and a `WatchedControl` (`SH/watched_control.h:24-62`), unchanged. Entries whose control is gone are removed at the next `listen` that no callback of the solution encloses.
- **Errors:** no exception, no return code. A call for an unknown editor or a view without a window does nothing.

### 3.4 `SH/per_editor_views.h` (changed)

`of()` builds the entry in place (`emplace_back`), because slots cannot be moved: today it makes `Views{}` and moves it in (:29). `forget` keeps its meaning. A `take(editor)` that moves the list node out without touching the set (`std::list::splice`) serves PC3. `newest()` and `newestEditor()` keep their meaning (:43-46).

### 3.5 Other files of `plugins/shared` (changed)

| File | Change |
|---|---|
| `SH/update_banner_view.h` | An overload `createSharedEditorView(name, attributes, checker, version, ViewSlot<UpdateBannerView>&)`; the one with `UpdateBannerView*&` goes when no plugin uses it. `void pollForTest() { onPollTimer(); }` (FR-009). The interval stays 500 ms |
| `SH/oscillator_type_selector.h` (:395-400, :701-749, :1037), `SH/lfo_shape_selector.h` (:330, :626-670, :944) | The static goes. `openPopup()` closes an open popup of the same class in its own frame first (`getFrame()->getChildViewsOfType<...>(all, true)`). A selector without a frame opens nothing, as today (FR-031) |
| Seven files of the table in FR-046 | One comment `// editor-window-ok: <reason>` each. In `preset_manager.cpp` nothing else |
| `plugins/shared/CMakeLists.txt` (:101) | The three new headers in the list |

Both selectors already need `getFrame()` in `openPopup`. So `Shared_PickerStaysOpenInAnotherInstance` attaches its tree by hand, `root->attached(frame.get())`, as the present selector tests do (`plugins/shared/tests/test_oscillator_type_selector.cpp:289`, `test_lfo_shape_selector.cpp:226`).

### 3.6 The probe: `TH/editor_windows_probe.h` and its parts (new; FR-040 to FR-045, FR-059)

| File in `TH` | Holds |
|---|---|
| `editor_windows_probe.h` | hooks, findings, `checkEditorWindows`, `checkEditorWindowsShort`, `checkTwoInstances` |
| `editor_windows_snapshot.h` | the tree of one window as records; the comparison |
| `editor_windows_pages.h` | finding and stepping the `UIViewSwitchContainer`s |
| `editor_windows_describe.h` | text for the custom view classes of `SH`, used by several plugins |

```cpp
namespace Krate::TestSupport {

struct EditorWindowsDelivery {                       // one step of processor data
    std::string name;
    std::function<void(Steinberg::Vst::EditController&)> send;
};
struct EditorWindowsAction {                         // FR-044
    std::string name;
    std::function<void(Steinberg::Vst::EditController&, VSTGUI::CFrame& window)> perform;
    std::function<std::string(VSTGUI::CFrame& window)> effect;       // what it changes, as text
    bool changesOtherWindow = false;                                  // a parameter or common data
    int hostEdits = 0;                                                // beginEdit count it must send
};
struct EditorWindowsPopup {                          // FR-045: a popup, overlay or browser that opens headless
    std::string name;
    std::function<void(Steinberg::Vst::EditController&, VSTGUI::CFrame& window)> open;   // shows its page first
    std::function<bool(VSTGUI::CFrame& window)> isOpen;
};
struct EditorWindowsExclusion { std::string path; std::string showsOnly; };

struct EditorWindowsHooks {
    const char* templateName;
    std::string uidescPath;
    std::function<Steinberg::IPtr<Steinberg::Vst::EditController>(const TempPresetDirs&)> make;   // initialized
    std::array<std::vector<char>, 2> componentStates;                 // two that differ
    std::vector<EditorWindowsDelivery> deliveries;
    std::function<void(Steinberg::Vst::EditController&)> tick;        // empty: no tick
    std::function<std::optional<std::string>(VSTGUI::CView&)> describe;
    std::function<bool(VSTGUI::CView&)> showsProcessorData;
    std::vector<EditorWindowsAction> pages;                           // pages that a plugin shows by itself
    std::vector<EditorWindowsAction> actions;
    std::vector<EditorWindowsPopup> popups;
    std::vector<std::string> namedViews;                              // untagged views that an FR names
    std::vector<EditorWindowsExclusion> exclusions;
};

enum class EditorWindowsOrder { None, FirstCloses, SecondCloses };
enum class EditorWindowsPhase { BothOpen, AfterClose, LateOpen, Reopened, Action, TwoInstances };

struct EditorWindowsFinding {
    std::string kind;
    EditorWindowsOrder order;                         // None also for a finding of the reference run
    EditorWindowsPhase phase;                         // FR-041 steps 1, 2, 4, 5; FR-044; FR-045
    std::string window;                               // first, second, late, reference; the pressed one for an action
    std::string event;                                // "open", "param 1030", "state 2", "delivery meters", "page ..."
    bool restored;                                    // seen after the parameters went back to their first values
    std::string path, field, expected, found;         // field: value, visible, alpha, text, describe, ...
};

struct EditorWindowsReport {
    std::vector<EditorWindowsFinding> findings;
    std::vector<std::string> checked, excluded;
    [[nodiscard]] std::string text() const;           // one line per finding, then both lists; never cut
};

[[nodiscard]] EditorWindowsReport checkEditorWindows(const EditorWindowsHooks&,
                                                     std::optional<EditorWindowsOrder> only = {});
[[nodiscard]] EditorWindowsReport checkEditorWindowsShort(const EditorWindowsHooks&);
[[nodiscard]] EditorWindowsReport checkTwoInstances(const EditorWindowsHooks&);
}
```

The functions **return** the findings; the test case prints `text()` and checks that the list is empty. So `shared_tests` can check that a planted defect gives its own finding (FR-048).

**Kinds of finding:** `differs`, `view_missing`, `view_extra`, `view_never_moved`, `page_not_built`, `not_described`, `excluded_view_moved`, `exclusion_unused`, `action_wrong_window`, `action_no_effect`, `host_edits`, `instance_leak`.

**One line per finding**, every key always present, so that a script can read it:

```
finding kind=differs order=first-closes phase=after-close window=second event="param 1030" restored=no path="0:CViewContainer/12:ArcKnob#410" field=visible expected="yes" found="no"
```

A finding is reported once per order, phase, window, path, field and `restored`, at the first comparison that shows it. A missing or extra view is reported once per order, phase and window, with the event `open` when it was so from the start, and its subtree is left out after that.

**There is no way to leave out a parameter.** FR-041 moves every registered writable parameter, and FR-043 allows the exclusion list only. A parameter that really cannot be moved is a question for the user (FR-062).

**Exclusions** (FR-043) lift only `view_never_moved`. An excluded view is still compared between window and reference in every comparison. Two findings hold the rule "a live view is never excluded": `excluded_view_moved`, when any field of it but its rectangle changed in the reference run, and `exclusion_unused`, when its path matches no view.

**Setup.** `ScopedSettingsDirRedirect`, `TempPresetDirs` and a seeded `update_state.json` with the present time in `last_check_epoch` (the key that `update_checker.cpp:265` reads), so that no request is sent; `ensureVstguiInitialized()`; an in-memory zoom store (`ScopedInMemoryEditorZoomStore`, `TH/editor_zoom_probe.h`). The window class is the shape of `ProbeEditor` (`TH/preset_browser_probe.h:55-85`).

**Snapshot.** Depth first from the frame, overlays included. The path is the child index and class at each level plus the tag, for example `0:CViewContainer/12:ArcKnob#410`. The class is `typeid(view).name()`, on GCC and Clang through `abi::__cxa_demangle`, with MSVC's `class ` removed, so that an exclusion is written once for all systems.
Per view: class, rectangle, visible, alpha, mouse enabled. For a `CControl`: value, minimum, maximum. For a `CTextLabel` or `CParamDisplay`: the text. For a `COptionMenu`: the entries with title, checked, enabled. The tooltip attribute. Then `describe`, first the hook, then `editor_windows_describe.h`. A class outside `VSTGUI::` without a description is `not_described`.
Numbers are compared as numbers, equal or within 1e-9: both sides are computed by the same code in one process.

**Pages.** The rule of `UIDescriptionViewSwitchController::valueChanged` is used as it is: `index = min(int(norm * count), count - 1)` (`VG/uidescription/uiviewswitchcontainer.cpp`). The probe:

1. collects containers, steps each with `setCurrentViewIndex`, and looks again inside what was built, until nothing new appears;
2. finds the control of a container by `UIDescriptionViewSwitchController::getSwitchControlTag()` (`VG/uidescription/uiviewswitchcontainer.h:97`), and after every event sets the index that the value of the control gives;
3. for the page events sets the **parameter** of the control and then steps the container, in every window and reference;
4. reports `page_not_built` for a container without a child at a comparison.

`editor_windows_pages.h` also has `attachTree(CFrame&)`, for the named cases and the popup step only (never for the comparisons of case 1): it calls `root->attached(frame)` on the tree by hand, sets `setAnimationTime(0)` on each container and flushes the updates. From then on VSTGUI's own `switchContainerAttached` links each container to its control (`VG/uidescription/uiviewswitchcontainer.cpp:166-173`, :243-259), so a page follows as in a host and no test code moves it. `plugins/iterum/tests/unit/vst/editor_panels_test.cpp:133-142` does the same on every push, and `plugins/membrum/tests/unit/controller/test_audit_ui_controller_batch.cpp:294-300` attaches Membrum's tree.

**Case 1** follows the five steps of FR-041 exactly. The first reference and the second reference are controllers of their own, made by the same hook. Which value a parameter is moved to: a list parameter goes to the next entry; a continuous one to `0.85` when its value is below `0.5`, otherwise to `0.15`; a toggle to the other value. Read-only and hidden parameters without a view get the event too; that costs nothing.

**Keeping it below 5 s (SC-016).** A snapshot is a flat vector of records that is reused; paths are built only for a finding. The parameters are moved **in groups**: each group holds at most one parameter per view-switch control, and no parameter that rules a page; the comparison follows each group. Groups are cut by halves when they differ, so that a finding still names one parameter. FR-041 asks for a comparison after "every registered writable parameter goes to another value", as one event, so this is stricter than asked.
If a plugin still needs more than 5 s, its case is split by close order (`only`), never by events.

**Actions** press the control's own functions (`press(CView&)`, `TH/preset_browser_probe.h`). The probe performs each in window 1 with window 2 open and the other way round, reads `effect` in both, and counts edits with an `IComponentHandler` double. They run on a controller of their own, because a pick changes the "last chosen" value and would make a late window of case 1 differ from its reference. The field `window` of the finding is the window whose control was pressed.

**Two instances** makes two controllers, opens one window each, runs every event on instance 1, and compares the snapshot of instance 2 with the one before. Then it closes the window of instance 1, terminates instance 1, and runs the events on instance 2 against a reference.

**The popup step of two instances (FR-045)** uses two further controllers with one window each, both prepared with `attachTree`, because the two pickers need a frame. It attaches the template's tree only; the browser, dialog and envelope overlays are siblings of it in the frame and stay unattached, as `TH/preset_browser_probe.h` opens them today. For each entry of `popups`: open it in instance 1, open the same one in instance 2, and require that both are open; then the other way round. A popup that has closed is `instance_leak` with the event `popup <name>`. An entry that does not open at all is `action_no_effect`, so the step cannot pass empty. The entries:

| Plugin | `popups` |
|---|---|
| all nine | the preset browser; the save dialog where the plugin has one |
| Ruinae | the oscillator picker and the LFO shape picker (the two with the static of FR-031), the envelope overlay |
| Innexus, Membrum | the envelope overlay; the filter envelope overlay |

**What cannot be opened headless:** an option menu (`COptionMenu::popup`, also the menus of the arp lane headers, the condition lane and the modulation grid). VSTGUI asks `getFrame()->getPlatformFrame()` for the menu (`VG/lib/controls/coptionmenu.cpp:540`), and a headless frame has none. The plugins keep no state for an open menu: the pick arrives in a callback that belongs to the control. Rule W5 finds a static there. `compliance.md` names this limit of FR-045, and the main loop tells the user (section 13).

**Error model.** `REQUIRE` only for the setup (a controller, an editor or a state that cannot be made). Everything else is a finding, so one run shows all.

### 3.7 `tools/lint-plugin-editor-windows.js` and its baseline (new; FR-046, FR-050 to FR-052, FR-055)

Node.js, no dependency, the shape of `tools/lint-process-allocation-probe.js`: `--self-test`, exit 0, 1 or 2, comments and strings blanked before matching (`codeOnly`), every `plugins/<p>` with a `CMakeLists.txt`.

```js
function findHits(root) -> [{ rule, file, line, symbol, text }]
function applyBaseline(hits, baseline) -> { unlisted, stale }
function selfTest() -> number          // makes a fixture tree in os.tmpdir(), removes it by its own name
```

| Rule | How it finds it |
|---|---|
| all | Controller class = a class in `C/<p>` that derives from `EditController` or `EditControllerEx1`, with its nested structs, plus every struct that is an argument of `EditorWindows<>` or `PerEditorViews<>` |
| W1 | View types: a list of VSTGUI names in the lint, plus the closure of "derives from" over all headers of `plugins/`, plus an interface that a class of that closure implements. The lint does not read `extern/`, because the job `generated-artifacts` checks out with `submodules: false` (`ci.yml:174-182`); the base check compares the list with `VG/lib` once. A hit is `T*` as a member, also in `std::array`, `std::vector`, `std::pair`, `std::unordered_map` |
| W2 | Members of type `CVSTGUITimer`, `WatchedControl`, a class that derives from `IControlListener`, `IDependent` or `FObject` and is given a parameter, single, in `IPtr`, `SharedPointer` or an array. **Not** a hit in a struct of slots: the drawer animation of Ruinae belongs to its window (S1) |
| W3 | `T**`, `T*&` as a member or a parameter, `ViewSlot`-free, for a view or editor type of W1 |
| W4 | The bodies of `didOpen` and `willClose`: `name_ =`, `name_.clear/stop/reset/release(`, `name_->stop...(`, an unnamed parameter, `(void)editor` |
| W5 | `static`, `inline` or `thread_local` variables, and variables at namespace scope, that are neither `const` nor `constexpr`; a `const` pointer to a type that is not `const` |
| W6 | `newest(` and `newestEditor(` outside `#if KRATE_PRESENTATION_API` and outside a function whose name ends in `ForTest`. The two functions themselves and `per_editor_views.h`, `editor_windows.h` are excepted |

- A marker is `editor-window-ok: <reason>` on the line or the line above. No reason, or a marker that no rule needs: violation.
- The baseline is a sorted list of `{ rule, file, symbol }` without line numbers, one entry per line, so that commits of two plugins do not conflict. An entry without a hit fails.
- The header holds the blind-spot table of FR-055, and `PITFALLS.md` holds the same one (section 9).
- **Self-test:** one fixture per rule, and more for W1 (single, array, interface), W2 (timer, listener, watcher), W5 (`static inline` in a class, namespace scope, `static const char* x[]`), W6 (allowed in the macro, allowed in `...ForTest`), the markers (good, no reason, not needed), the baseline (unlisted, stale), and one clean plugin. Each defect must be found by its own rule alone.

### 3.8 `tools/lint-plugin-editor-baseline.js` (changed; FR-053, PC6)

- **Rule 2** (:158-163): `startPolling(` and `stopPolling(` are replaced by `Krate::Plugins::EditorWindows<` in the controller sources, `.banner(` in them, and one check for the whole repo that `SH/editor_windows.h` calls both. `checkForUpdate(`, `createSharedEditorView(` and the `UpdateChecker` stay.
- **Rule 9:** a `.cpp` below `plugins/<p>/tests` that calls `checkEditorWindows(` in code, that is listed in a `CMakeLists.txt` of the plugin, and whose `TEST_CASE` does not have the hidden tag `[.]`. It comes in commit 16, when all nine have it.
- The self-test gets a case for each: no call, a call only in a comment, a file that is not listed, a hidden case; for rule 2 a controller without `EditorWindows`.

### 3.9 `tools/two_window_check.cpp` (new; FR-068, FR-069)

One console program for Windows. **One process is one run:** one bundle, one close order. A crash then ends one run only.

```
two_window_check --tree <abs build tree> --bundle <abs .vst3> --param <id> --close first|second --captures <abs dir>
two_window_check --self-test
exit 0 = passed, 1 = a check failed, 2 = wrong usage or a refused path; the last line is "TWO WINDOWS PASS|FAIL <reason>"
```

**What was looked at (FR-069):**

| Piece | Used | Why |
|---|---|---|
| `extern/vst3sdk/public.sdk/source/vst/hosting/`: `module.h` (`Module::create`), `plugprovider.h` (`PlugProvider`, `PluginContextFactory`), `hostclasses.h` (`HostApplication`) | yes | It loads a bundle by path, makes component and controller, connects them |
| `editorhost` sample: `platform/iwindow.h`, `platform/win32/window.cpp` | yes | `Window::make` gives a real window with an `IWindowController` |
| `editorhost` sample: `platform/win32/platform.cpp` | no | It owns `wWinMain` and one application loop |
| `apps/krate-demo/host/src/editor_window.{h,cpp}` | rules only | It holds exactly one view, and is bound to the RPC server, the log and the slates; it is built only with `KRATE_PRESENTATION_API=ON`, but W27 needs the OFF tree. Taken over: keep the view before `attached()`, because VSTGUI calls `resizeView` inside it; do not forward DPI messages; destroy the window as in :477-495 (step 6) |
| `apps/krate-demo/host/src/module_path_guard.{h,cpp}` | rules only | It depends on the host's error type. Taken over: refuse the three system VST3 folders whatever the caller passes, compare without case at a folder boundary, and refuse when one of the folders cannot be found out. Added: the bundle must also be below `--tree` |
| `apps/krate-demo/probes/host-spike/src/client_capture.cpp:146-190` | copied and cut down | `PrintWindow(window, dc, PW_CLIENTONLY \| PW_RENDERFULLCONTENT)` shows the DirectComposition child. That is measured, not documented (`specs/krate-demo/probes/results.md:542-546`). A picture of one colour is refused |
| `TH/` editor helpers | no | They open editors without a window |

**One run:**

1. `SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX)`, so that a crash shows no dialog; `OleInitialize`; the per-monitor DPI setting with the wrappers of the sample (`platform/win32/window.h:128-209`).
2. The path check, before anything is loaded; each refusal is exit 2 and its last line names the reason. Both paths go through `std::filesystem::weakly_canonical` first. In this order:
   - `--tree` or `--bundle` is a system VST3 folder or lies in one: `<profile>\AppData\Local\Programs\Common\VST3`, `<Common Files>\VST3`, `<Common Files (x86)>\VST3`, or `%LOCALAPPDATA%\Programs\Common\VST3`. A folder that cannot be found out refuses too.
   - `--tree` holds no `CMakeCache.txt`.
   - `--bundle` is not below `--tree`, or is not named `*.vst3`.

   The program runs inside the profile, which redirects `LOCALAPPDATA` and `USERPROFILE`. `SHGetKnownFolderPath` follows that redirection for the folders of the user (tried on this machine for this plan: it answered the redirected folder), so it cannot name the user's real folder. `GetUserProfileDirectoryW` with the token of the process gave the real profile in the same trial; the program uses it (https://learn.microsoft.com/en-us/windows/win32/api/userenv/nf-userenv-getuserprofiledirectoryw). The two common folders come from `SHGetKnownFolderPath` (`FOLDERID_ProgramFilesCommon`, `FOLDERID_ProgramFilesCommonX86`), which the redirection does not change.
3. `Module::create`, `PlugProvider`, a component handler that answers `kResultOk`; processing is not started and no audio device is opened.
4. `createView("editor")` twice on **one** controller, each in a window of its own, the second moved by 60 pixels; no topmost flag. Each window has its own `IPlugFrame`.
5. **Change and see.** For a window: value `0.2`, wait 400 ms with the loop running, picture A1, 200 ms, picture A2; value `0.8`, 400 ms, picture B; value `0.2`, 400 ms, picture C. A pixel counts as changed when `A1 = A2 = C` and `B` differs. The window redraws when at least 30 pixels count. This way an animated display (Seraphis' cloud, Vorago's ecosystem) cannot pass for a redraw, and a frozen window cannot pass at all.
   The value is set as a host does it: `IEditController::setParamNormalized` on the UI thread.
6. Do step 5 with both windows open; close one; do step 5 with the other one; close it. **To close a window:** `removed()`, `setFrame(nullptr)`, release the view, then `static_cast` the `IWindow` to `EditorHost::Window`, `closeImmediately()`, and `DestroyWindow` on the handle that was read before. `IWindow::close()` is not enough: it only hides the window (`platform/win32/window.cpp:264-267`), nothing in that file calls `DestroyWindow`, and only `closeImmediately()` (:227-234) drops the window's reference to itself.
7. Release the controller and component, unload the module, `TWO WINDOWS PASS`, exit 0.

**`two_window_check --self-test`** loads nothing and shows nothing. The count of step 5 is a pure function over four pictures, and so is the path check over a list of system folders. The self-test runs them on made-up input: a frozen window (four equal pictures) fails; a window that is only animated (`A1` and `A2` differ) fails; a change that does not come back (`C` differs from `A1`) fails; 29 changed pixels fail and 30 pass; a picture of one colour is refused; a changed control beside an animated area passes; a bundle in a system folder, beside the tree, and in `VST3x` next to `VST3` gives the right answer each. Exit 0 or 1.

**The parameter per plugin** is one whose control is visible when the editor opens (`editor.uidesc` line): Iterum 1 (:708), Disrumpo 3841 (:534), Ruinae 0 (:4099, in `Tab_Sound`, the first page), Innexus 1 (:206), Gradus 4001 (:597), Membrum 320 (:389), Seraphis 0 (:189), Vorago 0 (:164), Profundum 200 (`CoreDepth`, :153, in `page-main`). Profundum's output gain (0, :307) cannot serve: it is inside `page-advanced` (:207), which is hidden at open. The containers around each of the nine were read for this plan; the base check repeats it and confirms that none of them is hidden or on another page of a switch container. The table is in the lane script. A wrong entry is red, never a skip.

**A hang** is ended by the lane script: 90 s per run, then the process is killed and the run is red. Pictures of a failed run stay in the scratch folder.

**Errors:** each step that fails prints its name and the `tresult` or `GetLastError`, and exits 1. Everything has an owner (`IPtr`, small RAII structs for GDI).

### 3.10 Evidence scripts (`EV/`)

Node built-ins only; each has a `.test.mjs` that uses doubles for every process and every tree. The commit gate runs changed `specs/**/*.test.mjs` files (`tools/hooks/guard-test-scope.js:35`).

| File | Job | Model |
|---|---|---|
| `lane-common.mjs` | phase base, comparison base, capped build, logs, listings, records. Copied from Phase 17 and adapted; no import from another phase | `specs/krate-demo-phase17/evidence/lane-common.mjs` |
| `test-profile.mjs` | `node EV/test-profile.mjs --step <n> <command> [args]`: a fresh profile below `F:/tmp/krate-demo-phase27`, all nine plugins seeded, `APPDATA`, `LOCALAPPDATA`, `USERPROFILE` redirected, `GATE RED settings:` when a seed changed (FR-064). It passes the output on and **writes the record itself**: one line `{ step, head, command, exit, lastLine }` per run in `EV/records/gates/<step>.jsonl`, where `step` is the number of the commit in 8.1. Without `--step` it starts nothing (exit 2), so no run is without a record. The lane scripts import its functions and keep their own `result.json` | Phase 17, same name; the record is new |
| `red-run.mjs` | Runs the cases of one plugin by name through the profile, writes `red/<plugin>.txt` with command and commit, and matches the finding lines of 3.6 against `EV/defects.json`. Red when an id has a needed line that is missing, or when one line serves two ids | new |
| `defects.json` | One entry per id: `{ id, plugin, needs: [...] }`. A need is a matcher for a finding (`kind`, `order`, `phase`, `window`, and `path`, `field` or `event`; the values of 7.3), or `{ "case": "<name>" }` for a failed named case. The five candidates of 4.11 have ids that start with `X-` and an `outcome`, `red` or `not a bug`, that `red-run.mjs` fills in; for them a green run is an answer, not a failure | new |
| `lane-a27-asan.mjs`, `lane-p27-bundles.mjs`, `lane-w27-windows.mjs`, `lane-s27-compare.mjs` | section 10 | Phase 17 `lane-a17-asan.mjs`, `lane-b17-build.mjs`; Phase 13 `lane-u13-off.mjs` |
| `nothing-moved.mjs` | The empty diffs of FR-060 against the phase base, with the two allowed exceptions checked line by line, and the empty diff of the approval references, `plugins/iterum/tests/approval/approved/` (SC-008) | new |
| `check-phase27.mjs` | SC-015, SC-017, SC-019. Beyond the names it looks for: `CLAUDE.md` holds no `updateBannerView_`, `startPolling()` or `stopPolling()`; the blind-spot table is in the lint header and in `PITFALLS.md`; each commit of 8.1 that is marked "gate" has a record in `records/gates/` whose last run is green, every command in them starts through the profile, and no `lastLine` starts with `GATE RED settings`; each `X-` id has its line in `compliance.md`, and with the outcome `red` its changelog entry too | Phase 18 `check-phase18.mjs` |

`red-run.test.mjs` has a case for each rule: findings of GR-1 alone leave GR-2 red; one line that fits two ids is red; a needed case that passed is red; an `X-` id with a green case gives `not a bug`.

---

## 4. The nine plugins

### 4.1 The same steps in each

1. New `C/<p>/editor_views.h`: the struct of slots with the selection of the window. Listed in the plugin's `CMakeLists.txt`.
2. `controller.h`: `Krate::Plugins::EditorWindows<EditorViews> windows_;` replaces the view, timer, watcher and listener members, `activeEditor_` and `updateBannerView_`.
3. `initialize()`: `windows_.configure({...})`. `terminate()`: `windows_.terminate()` first, before the base class. **In an ON build of Profundum and Seraphis `presentation_->stopService()` stays the first statement** and `windows_.terminate()` follows it: a menu pick that is still fading must reach the host while the base class holds the component handler (`plugins/profundum/src/controller/controller.cpp:183-187`, `plugins/seraphis/src/controller/controller.cpp:200-204`).
4. `didOpen(editor) { windows_.didOpen(editor); }`, `willClose(editor) { windows_.willClose(editor); }`. The body of `didOpen` is divided between `firstOpen` and `opened`; of `willClose` only what is no bookkeeping remains, in `closing` or `lastClose`. `updateChecker_->checkForUpdate(false)` stays at every open, in `opened`.
5. `createCustomView`, `verifyView`, `createSubController`: the slot is filled through `windows_.of(editor)`; a callback holds a `WindowRef` (below), never a view or a window by pointer.
6. Functions that show something take `(Window&)`. Callers without a window use `forEach`.
7. Test seams keep their names and answer from `newest()` inside `...ForTest`. A seam without that ending is renamed; the change of the name in tests goes to `test-edits.md`.

**Rule for closures:** a callback that lives in a view never captures a `Window*` or a `Window&`. The frame and its views die after `willClose` (`vst3editor.cpp:1378` and after), and `CFrame::close` still clears the mouse views (`VG/lib/cframe.cpp:188-190`), so a late callback could reach a freed set. It captures `this` and `window.ref()`:

```cpp
lane->setCopyCallback([this, ref = window.ref(), i] { if (auto* w = ref.get()) onLaneCopy(*w, i); });
```

`ref.get()` looks the window up by its id and is null once the window has closed. The base check names every callback that captures a view or a window today.

### 4.2 Iterum (FR-020; IT-1 to IT-4)

| Today | After |
|---|---|
| Eight visibility members with `&activeEditor_` (`controller.h:193-240`, `controller.cpp:888-949`) | Eight `window.watch(...)` in `opened`. The rules become functions in `C/iterum/visibility_rules.h`: `applyVisibility(CFrame&, tags, bool)`; same tags, thresholds and enabling as now |
| `tapEditorBridge_` (`controller.cpp:970`) | One watcher per window over the same parameters |
| `tapEditor()` searches `activeEditor_` (:1178) | `tapEditor(Window&)`, by tag in the frame of the window. `resetPatternToDefault(Window&)` and Copy come from the button's editor (`custom_views.cpp:13`, :24) |
| Reveal of taps after a performed edit (:673) | Runs once per edit, for the window whose editor sent it; without one, for the first window that has a tap editor |
| `FrameInvalidationGuard` (`controller.h:268`, `controller.cpp:287`), `syncAllViews` (:1298) | `windows_.hideFrames()`, `forEach(syncWindow)` |

- `resetPatternToDefault()` without an argument stays as a seam for `tap_editor_screenshot_test.cpp:229` and becomes `...ForTest`.
- `visibility_controller.h` and `tap_editor_param_bridge.h` go. No test builds one of their classes: `editor_lifecycle_test.cpp` and `visibility_controller_null_safety_test.cpp` use mocks of their own.
- The push counts of `tap_editor_controller_test.cpp:515-519` must hold with one window: exactly one push per change, no extra one at open. This watcher is made with `atOnce = false`; `opened` pushes the full state once, as today.

### 4.3 Disrumpo (FR-021; DI-1 to DI-4)

| Today | After |
|---|---|
| `editorClosing_` (`controller.h:336`; `controller.cpp:1390`, :1593, :1629) | `!windows_.anyOpen()` |
| Reset of `spectrumDataAvailable_`, `pendingMeters_`, `lastMeterTick_`, look-up of `sharedDisplay_` (:1126-1135) | `firstOpen`. The Tier 3 state ends in `lastClose` |
| Watchers (:1138-1272) | per window, in `opened`: band visibility ×4, expand ×4, bias ×4, band count, crossovers, spectrum mode, modulation panel |
| `NodeSelectionController` ×4 (:1247) | `firstOpen`, `windows_.keepWhileOpen(...)`; it derives from `ParameterLogic` and loses no line of its logic |
| `SweepVisualizationController(this, &sweepIndicator_, &spectrumDisplay_)` (:1274) | one per window with that window's slots. The part that sets the modulation offset once per tick stays in `tick` |
| `AnimatedExpandController` with `VST3Editor**` | A per-window object `BandExpandAnimator(Window&, ...)` that a watcher calls. Same heights, 250 ms, same rule for a hidden band |
| `onEditorTimer` (:1290-1362), 33 ms | `tick`: poll the bridge, take `pendingMeters_` once, start values. `tickWindow`: sweep, meters, sliders, spectrum with the same block |
| Start of the spectrum analysis in `onDataExchangeBlocksReceived` (:1610-1615) and in the timer (:1317-1322) | The callback only stores the block and sets `spectrumDataAvailable_`. `tickWindow` gives the FIFOs to the display of its window and starts its analysis when data is there and that display is not analysing yet (`SpectrumDisplay::isAnalysisActive`, `views/spectrum_display.h:122`). So a window that opens later starts too, and a running analysis is left alone (DI-3) |
| `keyboardHandlers_` (`PerEditorViews`) | goes into the struct, because `didOpen` is one line now; the drag bridge stays in the controller |
| High contrast and reduced motion (:1205-1243) | read in `firstOpen`, applied in `opened` to the slots of the window |

- `ModPanelToggleController::kBaseHeight` and `kModPanelHeight` are used by `editor_screenshot_test.cpp:165`, :237. They move to `C/disrumpo/mod_panel_size.h` with an alias of the old name, so that this test stays as it is.
- `keyboard_shortcut_test.cpp:203` makes a `BandCountDisplayController` itself. It gets a small fixture around `EditorWindows` instead; its assertions stay; recorded in `test-edits.md`.
- `editor_lifecycle_test.cpp:160-180` (dependents equal after three rounds) stays as it is.
- **Meters while a second window opens (DI-3):** nothing in `opened` touches the data members. A test delivers a block between the two opens and reads window 1 after one tick.

### 4.4 Ruinae (FR-022; RU-1 to RU-5)

| Part | After |
|---|---|
| About 60 view members (`controller.h:339-600`) | Slots, in five nested structs by page: `synth`, `mod`, `arp`, `fx`, `overlay`. `cachedViewPointerInventoryForTest()` (used by `tests/unit/controller/view_lifecycle_rig.h:188-203`) keeps its names and answers from the newest window |
| `CachedViewRegistry` | goes; `ViewSlot` does its work. `moved-names.md` lists it (`specs/krate-demo-phase19/spec.md:135` names it) |
| `EditorState` 1 and 0 (`controller.cpp:470`, :749) | `firstOpen` sends 1, `lastClose` sends 0. Same message, same bytes |
| Envelope overlay (:516, :880-947) | made once per window in `opened`; `openAdsrExpandedOverlay(Window&, EnvelopeType)`. `ADSRExpandButton` gets the editor in its constructor. `expandedEnvType_` and `adsrExpandedEnv_` are per window |
| Drawer (`settingsDrawerOpen_` `controller.h:481`, `settingsAnimTimer_`, `controller_settings.cpp`) | A struct `DrawerState { bool open; float progress; SharedPointer<CVSTGUITimer> animation; }` in the set. A new window starts closed |
| Playhead trails and polls (`laneTrailStates_` :563, `lastPolledSteps_`, `lastSkipCodes_`) | per window; the skip events of the processor are taken once in `tick` and given to every window |
| `valueChanged` (:797), `verifyView` (`controller_verify_view.cpp:44`) | `window.listen(control, ...)` for each control with an action tag. The public `valueChanged(CControl*)` stays, because `bottom_bar_test.cpp:94` calls it, and finds its window with `windowOf` |
| Lanes: `getArpLane(i)`, `onLaneCopy(i)`, `onLanePaste(i)` (`controller_arp.cpp:27-145`) | take `Window&`. Copy enables the paste entry in every window; `opened` enables it when the clipboard is full; `lastClose` clears it |
| Modulation grid (`controller_mod_matrix.cpp:49-215`) | The callbacks know their window. While window 1 drags, its own grid is not written back; the grids of the other windows are. So `suppressModMatrixSync_` becomes "the window that is the source" and `openGridGestureId_` is the gesture of that window. A close in the middle ends the gesture once |
| `controller_adsr.cpp:25` (`ADSRDisplay**`) | a function that takes the slot |
| Tick | the present interval; `pollProcessorDisplays()` and `pollArpLanePlayheads()` stay public and become the body of the tick |

Files: `controller.{h,cpp}`, `controller_{verify_view,view_sync,mod_matrix,adsr,arp,settings,presets}.cpp`. This is the largest plugin; it is one commit, but three tasks: (a) struct, open, close, tick, overlay, drawer; (b) `setParamNormalized`, `syncAllViews`, grid, rings; (c) lanes, listeners, clipboard.

### 4.5 Innexus (FR-023; IN-1 to IN-4)

| Today | After |
|---|---|
| Display views, label, container, drop overlay, envelope display and overlay, six knob containers (`controller.h:224-284`) | slots. The two modulator activity views stay "first free slot", now per window |
| Look-up of the containers while a pointer is null (`controller_view_sync.cpp:150`, :196, :243, :297, :321) | the same look-up by tag in the frame **of the window**, into its slot |
| `onDisplayTimerFired`, 30 ms (`controller.cpp:1099`) | `tick`: transport, fallback after more than 10 ticks, `staleTickCount_`; `tickWindow`: visibility, `updateData`, playback position |
| Reset of the data state in `willClose` (:1156-1207) | `lastClose` |
| Removal of `sampleDropOverlay_` (:1173-1178) | gone: the overlay belongs to the frame of its window |
| `modInstanceCounter_` | in the set |

`testTickDisplayTimer()` (`controller.h:176`) stays and calls the tick.

### 4.6 Gradus (FR-024; GR-1 to GR-3)

| Today | After |
|---|---|
| Nine lanes, ring, strips, knobs and labels, piano roll, Markov editor (`controller.h:174-285`) | slots; the lanes as `ViewSlot<IArpLane>`. `ringDataBridge_` is per window, owned by the set. `SpeedCurveViews` becomes a member of the struct |
| `constructArpLanes()` (`controller_verify_view.cpp:215-1190`) uses `activeEditor_` (:870, :995) | `constructArpLanes(Window&)`; every callback inside takes that window. Public today: the form without an argument stays as `...ForTest` if a test calls it |
| `takePendingViewDirtyFlags()` in `syncViewsFromParams()` (`controller_view_sync.cpp:198`) | taken once in `tick`; `tickWindow` gets the value |
| Copy, paste (`controller_arp.cpp:88-136`) | as Ruinae, but the clipboard is never cleared |
| Removal of the containers from the frame in `willClose` (`controller.cpp:385-463`) | stays only where the view has a pointer to something the controller frees; otherwise the frame deletes it. The base check lists which |

A new window opens on the first lane.

### 4.7 Membrum (FR-025; ME-1 to ME-4)

| Today | After |
|---|---|
| `padGridView_`, `kitMetersView_`, labels, displays, morph pad, selector, size knob, two inline browsers | slots; `viewWillDelete` in the controller (`controller.cpp:1175-1192`) goes |
| Filter envelope overlay "once" (:1259), Expand button (:912-921) | per window; the button gets its editor |
| Poll timer 33 ms (:1212), `drainPendingViewRefresh`, meters, status countdown | `tick`: drain the flags, take the meters, count down once; `tickWindow`: apply |
| `pendingViewRefresh_`, dimming, `setContextParamDependency` (:1334-1335) | begun in `firstOpen`, ended in `lastClose`. `firstOpen` **drains** the bits that were queued before it, on the UI thread; it never discards them |
| `uiThreadId_` (`controller.h:323`, `controller.cpp:1206`, :1335) | a `std::atomic<std::thread::id>`, written in `created`, not in `didOpen`; cleared in `lastClose`. A set is made while VSTGUI builds the views, so on the UI thread and before `didOpen` (`vst3editor.cpp:1330`, :1365) |
| `requestViewRefresh` (`controller_view_sync.cpp:81-95`) applies at once when `activeEditor_ == nullptr` | On the recorded thread: apply now, through `forEach`. On any other thread, or when no thread is recorded: only set the bits, whether a window is open, being built or closed. It does not ask `anyOpen()`, and it never calls `forEach` outside the recorded thread |

- **Why not "no window open, so apply now":** between the first `createCustomView` and `didOpen` a set exists and no window is open. A call from another thread would then walk the list of sets while the UI thread fills it, and change views off the UI thread.
- **Nothing is lost by queueing without a set:** there is no view to refresh, and `firstOpen` and `opened` show the present state.
- **A grid that a test makes with `createCustomView` and no open window still follows** (`test_audit_ui_controller_batch.cpp:72`): `created` has recorded the thread of the test, and `forEach` also visits sets that are not open.
- `Membrum_RefreshFromAnotherThread` has a second section for the interval: `createCustomView("PadGridView", ...)` without `didOpen`, a refresh from a second thread, no view call on that thread and the grid unchanged; then `didOpen` with the same (null) editor, and the grid shows the new pad after it or after the first tick.

### 4.8 Vorago (FR-026; VO-1, VO-2)

- Slots: `ecosystem`, `gravityKnob`, `gravityLabel`; selection `page`. `activePage_` (`controller.h:169`) becomes the value "last chosen", written by a pick and read by `created`.
- `registerGravityViews(editor, knob, label)`: the sub-controller has its editor (`plugins/vorago/src/ui/panel_sub_controller.h`).
- The dependent on the anchor mode is added in `firstOpen` and removed in `lastClose`; `update()` runs `forEach(refreshGravityDisplay)`. The controller's interfaces do not change.

### 4.9 Seraphis (FR-030)

- `EditorViews` (`controller.h:479-489`) gets slots and `int slot`. `selectedSlot_` (:500) becomes "last chosen"; `selectedSlot()` keeps its name and returns it.
- `editorOpenCount_` goes: `firstOpen` sends the gate message with 1, `lastClose` with 0 (`EditMessage` kind 0). `editorOpenCountForTest()` returns `windows_.openCount()`.
- `edit_sub_controller.cpp:160`, :173, :190 ask the window of their editor for the slot. `setSelectedSlot(editor, slot)` writes the slot of the window and the last chosen one, and sends message kind 6 once.
- **The B side of a blend follows the window too.** `blendSourceSlot()` reads `selectedSlot_` today (`controller.h:231-233`), and `edit_sub_controller.cpp:162` and :191 send it as `message.b`. It becomes `static int blendSourceSlot(int slot)`, the next slot after the one given, and both places pass the slot of their window. Otherwise a blend in a window on slot 0, with slot 3 chosen last in the other window, would blend slot 0 with itself.
- **Gesture:** `editThrottle_` stays once per controller, because the messages of one instance share it. `beginEditGesture(editor)` notes the id of the window that leads. Its close ends the gesture as today; the close of another window does not touch it.
- `cloudView()` and `drawer()` (`controller.h:246`, :249) are W6 hits: they become `cloudViewForTest()` and `drawerForTest()`. The use at `controller.cpp:529` is inside the presentation macro and stays.

### 4.10 Profundum (FR-030)

- `EditorViews` (`controller.h:439-452`) gets slots and `int page, tab`. `activePage_` and `activeTab_` (:458-459) become "last chosen"; `activePage()` and `activeTab()` keep that meaning, so `editor_layout_test.cpp:977-1006` and the presentation tests stay as they are.
- `panel_sub_controller.cpp` (:157, :163, :184, :188, :306-310, :520, :526, :540, :543) reads and writes page and tab of its window, and a pick also writes the last chosen ones.
- `editorSyncTimer_`, 100 ms, becomes the tick. `hasEditorSyncTimerForTest`, `editorSyncIntervalForTest` and `editorSyncTickForTest` keep their names.
- **ON build:** `opened` calls `showPageAndTab(window, 0, 0)`, sets the last chosen values to 0 / 0, then `presentation_->editorOpened(editor)`. `closing` calls `presentation_->editorClosing(editor)` first and then, **when the closing window is the newest one, sets the last chosen page and tab to 0 / 0**, as `willClose` does today (`controller.cpp:1017-1024`). The service does not do it: `editorClosing` returns at once after `stopService` (`presentation_service.cpp:134-140`). `windows_.terminate()` runs `closing` for every open window, so the reset also happens when a host terminates first. The public `newestEditor()` (:248) moves inside the macro.
- **Proof:** the section "terminate with the editor open" of `presentation_lifecycle_test.cpp`, unchanged. It picks ADVANCED and MODULATION, terminates, closes the editor and expects page 0 and tab 0 (:831-832).

### 4.11 Editor bugs of another class (FR-067)

Seen while reading. None is confirmed by a run. Each gets a test first; if that test is green on the unfixed code, the entry in `compliance.md` says "not a bug".

| Id | Candidate | Evidence | Test |
|---|---|---|---|
| X-DI-1 | Disrumpo: with Spectrum Mode on Dry or Both, a new window draws Wet until the mode changes | `viewMode_` starts at `kWet` (`views/spectrum_display.h:246`); `setViewMode` is called only on `kChanged` (`visibility_controllers.cpp:156-167`) and nothing sends one at open (`controller.cpp:1162-1163`) | `Disrumpo_SpectrumModeAtOpen` |
| X-IT-1 | Iterum: controls of a page that is built again while the window is open show their hidden state only after the next change | the watchers look up by tag at a change only | `Iterum_RebuiltPageKeepsVisibility` |
| X-IN-1 | Innexus: the playback position reaches the small envelope display but not the overlay | `controller_view_sync.cpp:467` (`setPlaybackState`) | `Innexus_OverlayShowsPlayback` |
| X-IN-2 | Innexus: the modulator rate knob gets another tag while the views are built, but not the value of that parameter, because it has no frame yet | `modulator_sub_controller.cpp:27-49`, :82-83 (`syncRateKnobValue`) | `Innexus_ModRateKnobValue`, after `attachTree` |
| X-GR-1 | Gradus: controls that depend on the source are not dimmed at open with Source = Sequencer | the walk runs only in the refresh of that flag (`controller_view_sync.cpp:466`) | `Gradus_SourceDimmingAtOpen` |

The five cases are written in commit 5 together with the red cases, hidden like them, and `red-run.mjs` records each result in `red/<plugin>.txt` and in `defects.json` **before** the plugin is changed. The fix, or the removal of the hidden tag from a case that was green, comes in the commit of the plugin. A bug that is found later gets an `X-` id, a test and a red run in the same way before its fix.
X-IT-1 and X-GR-1 can also be found by the probe as differences between a new window and the reference only if the reference differs too; so they have tests of their own.
A fix that would change how an editor looks in a state that the published version shows differently counts as "the look" only when no parameter or state asks for the new picture. The first candidate restores what the parameter says, so it is a bug fix.

---

## 5. Contracts

No versioned schema is added or changed. `FORMAT.md`, the demo file, sidecar, snapshot, catalog, host protocol, the Presentation API (1.0) and its listings stay. **Edits of `FORMAT.md`: none.**

| Agreement | Kind | Version | Checked where |
|---|---|---|---|
| `VST3EditorDelegate::didOpen`, `willClose`, `createCustomView`, `verifyView`, `createSubController` | C++ | same signatures | the compiler; the probe |
| `PerEditorViews` | shared C++ | `take` added; `newest`, `newestEditor` same | `shared_tests` `[editor-windows]` |
| `createSharedEditorView` | shared C++ | takes a slot instead of a pointer reference; same names of views | `lint-plugin-editor-baseline.js`; `TH/shared_editor_views_probe.h` |
| Ruinae `EditorState` | message | same bytes | `Ruinae_EditorStateMessages` |
| Seraphis `EditMessage` kinds 0 and 6 | message | same bytes; kind 0 only at first open and last close, as today | `Seraphis_GateMessages`, `Seraphis_SlotBarShowsTheSelectedSlot` |
| Component state, controller state | bytes | unchanged | `<Plugin>_StateFingerprint` in lane S27; `checkPresetStatePaths` |
| `presentation-schema.r1.txt` ×2 | listing | 1.0, byte-equal | SC-012 |
| `tools/lint-plugin-editor-windows-baseline.json` | list | none; `{ "entries": [ ... ] }` | the lint |

---

## 6. Dependencies

Nothing is added: no npm package, no library, no download.

| Tool or class | Version | Where |
|---|---|---|
| VST3 SDK with VSTGUI | `v3.8.1_build_84` (`git describe` in `extern/vst3sdk`) | vendored |
| `VST3::Hosting::Module` | the same | `public.sdk/source/vst/hosting/module.h:160` |
| `Steinberg::Vst::PlugProvider`, `PluginContextFactory` | the same | `public.sdk/source/vst/hosting/plugprovider.h:40-125` |
| `EditorHost::IWindow`, `IWindowController`, `Window::make` | the same | `public.sdk/samples/vst-hosting/editorhost/source/platform/iwindow.h:85-121`, `platform/win32/window.cpp:60` |
| `UpdateHandler::countDependencies` | the same | `base/source/updatehandler.h:115` |
| `PrintWindow` | Windows SDK 10.0.26100.0; `PW_RENDERFULLCONTENT` is in `um/WinUser.h:4613` and in no document | https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-printwindow ; measured in `specs/krate-demo/probes/results.md:541-546` |
| Catch2 | as the repo has it | existing test programs |
| Node.js | the version of the repo's jobs (20 in `generated-artifacts`); built-ins only | https://nodejs.org/docs/latest-v20.x/api/ |
| pluginval | `tools/pluginval.exe`, present | lane P27 |

None is a model, speech or MCP dependency.

---

## 7. Test plan

**Rules for all C++ cases.** They join the nine present test programs and `shared_tests`; no new test program. So the owners of the allocation overrides (one TU per program, for `shared_tests` `test_allocation_detector.cpp`) and of `Krate::DSP::pinSimdDispatchForTests()` (the `test_main.cpp` files) stay as they are, and no new file includes `allocation_operator_overrides.h`.
Each new file is listed in the enumerated `tests/CMakeLists.txt` and has the `KRATE_UNITY_ID` wrapper (`tools/wrap-test-unity.js --check`). None has `[wallclock]` or `[long]`: no case asserts a time (SC-016 is a reading). None compares a digest of float samples.
Gates run through the profile, `node EV/test-profile.mjs --step <n> node tools/run-gate.js --share 4 ...`, with `~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]`. A single case by name goes through the profile too.
**`approval_tests`** (Iterum's golden outputs) is built and run where 8.1 says so. It includes no file of the editors, so the default scope of `run-gate.js` would select nothing there; it runs with `--scope all` and the marker `# gate-all-ok: SC-008 names approval_tests` on the line. Its references are three small files.

**Files:** `editor_windows_test.cpp` (probe, short, two instances, named cases) and `state_fingerprint_test.cpp` in `plugins/<p>/tests/unit/controller/`; in Iterum `unit/vst/`, in Gradus `unit/ui/`. The hooks of a plugin are in `editor_windows_hooks.h` next to them. Profundum and Seraphis have an `editor_windows_test.cpp` already: the probe cases join it.

### 7.1 Success criteria

| SC | Proof | File and case | How it asserts | Lane |
|---|---|---|---|---|
| SC-001 | nine plugins | `<Plugin>_EditorWindows`, `_TwoInstances` `[editor-windows]`; `_EditorWindowsShort` `[editor-windows][lifecycle]` | the list of findings is empty | native |
| SC-002 | red first | `EV/red/<plugin>.txt` ×7, by `red-run.mjs` from `defects.json` | each id has the red lines of 7.3, and no line serves two ids; later the same cases are green, and the diff of the test files shows only the hidden tag | native |
| SC-003 | the probe sees | `plugins/shared/tests/test_editor_windows_probe.cpp`: `Shared_EditorWindowsProbe_FindsPlantedDefects`, `Shared_EditorWindowsProbe_Exclusions` | ten sections; each compares the **whole set** of findings (kind, order, phase, window, event, path, `restored`) with the set of the table below; the clean controller gives none. The second case: an excluded view that moves is `excluded_view_moved`, a path that fits no view is `exclusion_unused`, and an excluded view that differs between window and reference is still `differs` | native |
| SC-004 | the shared solution | `plugins/shared/tests/test_editor_windows.cpp`, `test_view_slot.cpp`, `test_window_watcher.cpp`, section 7.2 | exact counts and orders; 200 rounds with `std::mt19937` and a fixed seed, seed and step in `INFO` | native |
| SC-005 | named cases | section 7.3 | exact message lists, edit counts, dependents | native |
| SC-006 | the lint | `node tools/lint-plugin-editor-windows.js`, `--self-test` | exit 0, empty baseline | tooling |
| SC-007 | the wiring | rule 9, `lint-gate-mirrors-ci.js` | exit 0; job `generated-artifacts` | tooling, CI |
| SC-008 | nothing moved | `EV/nothing-moved.mjs`. In each of the nine programs: `<Plugin>_PresetStatePaths`, `<Plugin>_ProcessAllocatesNothing`, `<Plugin>_EditorZoom`, `<Plugin>_PresetBrowserPerEditor` and the `[lifecycle]` cases. `approval_tests`. The per-push filter of the nine programs, `approval_tests` and `shared_tests`, for the cases that the change reaches. `<Plugin>_StateFingerprint` | empty diff, also of `plugins/iterum/tests/approval/approved/`; the cases are green; the fingerprint files are byte-equal | native, S27 |
| SC-009 | AddressSanitizer | lane A27 | 0 reports, the five names of each plugin ran | main loop |
| SC-010 | pluginval | lane P27 | exit 0 ×9 | main loop |
| SC-011 | screenshots | lane S27 | every pixel equal | main loop |
| SC-012 | presentation | ON tree `build/krate-demo-probes`: `[presentation]` of four programs, `[editor-windows]` of the two plugins | green; `git diff` of the two listings empty | native |
| SC-013 | warnings, lints | `check-build-warnings.js`, the lints of the spec, clang-tidy | 0 | tooling |
| SC-014 | macOS, Linux | `ci.yml`: `build-macos` (:849), `test-macos` (:1739), `build-linux` (:1376), `test-linux` (:1776), and `build-windows` (:490), `test-windows` (:1699); after the merge `sanitizers-nightly.yml`, `valgrind-nightly.yml` | the case names of SC-001, SC-003, SC-004 in the logs | **CI**, PENDING-CI |
| SC-015 | documents | `EV/check-phase27.mjs` | `node --test` | tooling |
| SC-016 | run time | lane S27 | each case at most 5 s; recorded | main loop |
| SC-017 | profile | `records/gates/<step>.jsonl` (3.10), the headers of `red/*.txt`, and the `result.json` of the lanes | `check-phase27.mjs`: a green last run for each commit of 8.1 that is marked "gate", every command wrapped, and no last line that starts with `GATE RED settings` | tooling |
| SC-018 | common tabs | `Ruinae_`, `Disrumpo_`, `Membrum_ParameterTabsInBothWindows` | Both windows are prepared with `attachTree` (3.6), so VSTGUI links containers and controls; the case moves no index itself. Press the control in window 1, flush the updates, and check in **both** windows: the value of the control with the same tag (bound by `VST3Editor`), and `getCurrentViewIndex` of the container it rules. For Disrumpo's panel, which the controller shows by itself, that the panel is visible. Then the same from window 2. Before each press both windows show the old page, so the check cannot pass empty | native |
| SC-019 | other bugs | section 4.11 | red line, green line, changelog, or "waits for the user" | native |
| SC-020 | two real windows | lane W27 | 18 of 18 | main loop, asks the user |

**Planted defects (SC-003).** The made-up controller has: `LevelView`, shown from the parameter `level` through the controller; a group that a watcher shows and hides by the parameter `mode`; `MeterView`, shown by the tick from the delivery `meter`; an overlay with an Expand button; a Select button that marks a view of its window; one page container; a picker. Both columns are asserted.

| # | Defect | The findings that must be there | What must not be there |
|---|---|---|---|
| 1 | a single view pointer | `differs`, window first, both-open, `param level`, `LevelView`; the same after-close when the second closes | window second; `restored`; any other view |
| 2 | a watcher replaced by the second window | `differs`, field `visible`, window first, both-open, `param mode`, the group; the same after-close when the second closes | window second; `restored`; any other view |
| 3 | the timer stopped by any close | `differs`, after-close in **both** orders, the staying window, `MeterView`, first at `delivery meter` | **any finding with both windows open**; any other view |
| 4 | data given to the window that asks first | `differs`, window second, both-open, `MeterView`, first at `delivery meter` | window first; any finding after-close |
| 5 | an overlay made only when none exists | `view_missing`, window second, both-open, `open`, the overlay; `action_wrong_window`, action `expand`, pressed in second | `action_wrong_window` pressed in first; `differs` |
| 6 | a click acts on the newest window | `action_wrong_window`, action `select`, pressed in first | pressed in second; any finding of case 1 |
| 7 | a static shared by two instances | from `checkTwoInstances`, `instance_leak`: with a static value the event `param level`, with a static open picker the event `popup picker` (two parts of the section) | any finding of `checkEditorWindows` |
| 8 | a view that never moves | `view_never_moved`, window reference, its path | anything else |
| 9 | the second window's view keeps its opening value | `differs`, window second, both-open, `param level`, `LevelView`, `restored=no` | **`restored=yes`**: at the first values the frozen view looks right, which is why a comparison there only does not count (FR-041); window first |
| 10 | a page container that stays empty | `page_not_built`, the path of the container | anything else |

The later phases (`late-open`, `reopened`) of defects 1 to 5 follow from the code of the made-up controller. The test writes those lines out too, so a phase that is missing in the probe is red.

### 7.2 `shared_tests` for FR-001 to FR-013, FR-031

| FR | Case | Checks |
|---|---|---|
| FR-001 | `Shared_EditorWindows_SetExistsBeforeOpen` | `of()` in `createCustomView` gives the set that `didOpen` opens; two editors, two sets; references stay valid |
| FR-002 | `Shared_ViewSlot_*` | null at deletion; rebuild; the outgoing view dies after its successor was set; array; interface; two slots on one view; 300 slots |
| FR-003 | `Shared_EditorWindows_OpenCloseOrder` | the exact list of hook calls for one, two and three windows, both orders, and the middle one first |
| FR-004 | `Shared_EditorWindows_UnpairedCalls` | close without open, twice, unknown; `terminate` with windows open, then `willClose`; a failed open and a new editor with the same address; a null editor |
| FR-005 | `Shared_EditorWindows_Tick` | per-controller function once, window function for each; a window that closes itself, another one, or opens one inside a tick |
| FR-006 | `Shared_WindowWatcher_*` | dependents by `countDependencies` before, during, after; a queued update after `deactivate`; reference count 1 after `owned` |
| FR-007 | `Shared_EditorWindows_Listeners` | the control dies first; the window dies first; the function gets its own window |
| FR-008 | `Shared_BulkLoadGuardCoversEveryWindow` | see SC-005 |
| FR-009 | `Shared_UpdateBannersInEveryWindow` | `UpdateChecker` with its own `fetchJson` (virtual, `update_checker.h:65`), `pollForTest()` |
| FR-010 | `Shared_EditorWindows_WindowOfControl` | attached and not attached; a view of another controller gives nullptr |
| FR-011 | `Shared_EditorWindows_Newest` | newest after each order of closing |
| FR-012 | `Shared_EditorWindows_RandomOrder` | 200 rounds; after each step `wantsTick() == anyOpen()`; on Windows and macOS also the timer object |
| FR-013 | `Shared_EditorWindows_StartSelection` | `created` runs once per set, before the views |
| FR-031 | `Shared_PickerStaysOpenInAnotherInstance` | two frames; two selectors in one frame |

### 7.3 Defects and named cases

Most plugins have a pair: one defect freezes the first window while **both are open**, the other freezes the staying window after **any close**. One line must not prove both. The second kind is shown where the first cannot be the cause: the **first** window closes, and the **second** one, which followed until then, stays. That is one order, one phase and one window, and `defects.json` holds exactly the needs of this table.

| Id | Red by | The line that shows it (kind; order; phase; window; view, event or action) |
|---|---|---|
| IT-1 | probe | `differs`; first closes; after-close; second; field `visible` or `mouse enabled` of a control that a watcher rules |
| IT-2 | probe | `differs`; both-open; first; the same views |
| IT-3 | probe | `action_wrong_window`; action "reset pattern", pressed in first |
| IT-4 | named | `Iterum_ClosedWindowsLeaveNoWatcher` |
| DI-1 | probe | `differs`; first closes; after-close; second; a level meter (deliveries: meters, spectrum block, sweep) |
| DI-2 | probe | `differs`; both-open; first; the spectrum, a morph pad or a band container |
| DI-3, DI-4 | named | `Disrumpo_SecondWindowKeepsTheData`, `Disrumpo_ClosedWindowsLeaveNoWatcher` |
| RU-1 | probe, two lines | `differs`; both-open; first; a cached view. And `differs`; second closes; after-close; first; the same view: it never follows again |
| RU-2 | probe | `action_wrong_window`; actions "expand envelope" ×3, pressed in second |
| RU-3 | probe | `action_wrong_window`; action "settings drawer", pressed in first |
| RU-4 | probe, three lines | `action_wrong_window`; actions "pattern invert", "pattern preset" and "lane copy and paste", pressed in first |
| RU-5 | named | `Ruinae_EditorStateMessages` |
| IN-1 | probe, two lines | `differs`; both-open; first; a display view (deliveries: display frames, envelope messages). And `differs`; first closes; after-close; second; a display view |
| IN-2 | probe | `differs`; both-open; **second**; field `visible` of the impact or bow knob container; event: exciter type. Their pointers are filled when the first window opens (`controller.cpp:1110`, :1113) |
| IN-3 | probe | `action_wrong_window`; action "expand envelope", pressed in second |
| IN-4 | none; reason in `compliance.md` | `Innexus_DropTargetPerWindow` proves the fixed form |
| GR-1 | probe | `differs`; both-open; first; a lane (delivery: playhead) |
| GR-2 | probe | `differs`; first closes; after-close; second; a lane |
| GR-3 | probe | `action_wrong_window`; action "lane copy and paste", pressed in first |
| ME-1 | probe | `differs`; both-open; first; the pad grid or a meter (deliveries: meters, pad glow) |
| ME-2 | probe | `differs`; first closes; after-close; second; the pad grid or a meter |
| ME-3 | probe | `action_wrong_window`; action "expand filter envelope", pressed in second |
| ME-4 | named | `Membrum_RefreshFromAnotherThread` (a `std::thread`, joined; the double records the thread id of each view call). Red by its first section, one of two windows closed; the second section is in 4.7 |
| VO-1 | probe | `differs`; both-open; first; the Gravity knob or label; event: anchor mode |
| VO-2 | probe | `differs`; first closes; after-close; second; the Gravity knob or label; event: anchor mode |

When the red run shows a defect by another line than this table says, the table and `defects.json` are corrected with the reason in `base-check.md`. The two defects of a pair never share a line.

**Hooks of the three plugins with a per-window page or slot (FR-044, SC-001).** All of these are session state, so each action must change its own window only and send the host no edit.

| Plugin | `pages` | `actions` |
|---|---|---|
| Vorago | the seven pages of the page strip | "page" |
| Profundum | MAIN, and ADVANCED with each of its three tabs | "page", "tab" |
| Seraphis | the drawer open on each of its seven tabs | "drawer handle", "drawer tab", "slot", "observe / edit" |

**`Seraphis_EditGoesToTheSlotOfItsWindow` (FR-030, Q4), new.** Window A stays on slot 0, window B picks slot 2, so slot 2 is the one chosen last. A Tilt and a Blend gesture in A, each through the sub-controller of its window: the messages of kinds 7, 4 and 5 (read after each step with `lastSentEditMessageForTest()`, `controller.h:360`) carry slot 0, and `b` is 1 in kinds 7 and 4; the mirror of slot 0 has changed and that of slot 2 has not. Then the same in B: slot 2 and `b` 3. Then B picks slot 3, and a Blend in A still sends slot 0 and `b` 1, not 0. This is what fails when an edit takes the slot chosen last.

The other cases of SC-005 keep the names and exact results of the table in the spec: `Disrumpo_NodeChangeWritesOnce`, `Disrumpo_ModPanelInEveryWindow` (one `StubPlugFrame` per editor), `Ruinae_GridDragIsOneGesture`, `Seraphis_GateMessages`, `Seraphis_GestureOutlivesTheOtherWindow`, the three `_LastChosenSelection`, the two `_ClipboardAcrossWindows`, the three `_NewWindowStartsAnew`.

**Tick seams that may be added for the red run** (one line, no other change): Ruinae (the timer body calls two public functions already), Gradus (`syncViewsFromParams` is private, `controller.h:172-175`), Membrum if the seams it has do not cover the whole timer body. Disrumpo (`controller.h:194`) and Innexus (`controller.h:176`) have one. Iterum and Vorago have no tick.

### 7.4 Requirements without an SC of their own

| FR | Proof |
|---|---|
| FR-014 | SC-018 |
| FR-032, FR-060 | `nothing-moved.mjs`; the present zoom, preset browser and keyboard cases |
| FR-043, FR-059 | kinds `view_never_moved`, `page_not_built`; planted defects 8 and 10; the printed lists in `compliance.md` |
| FR-046, FR-051, FR-055 | self-test of the lint (markers, unlisted and stale entries); the empty baseline of SC-006; `check-phase27.mjs` |
| FR-054 | SC-007 |
| FR-057 | `check-phase27.mjs`: one changelog entry per fixed defect id and plugin, no `version.json` changed (SC-015) |
| FR-058 | `check-phase27.mjs` |
| FR-061, FR-062, FR-063 | `records/start.md`, `base-check.md`, the order of the commits |
| FR-064 | `test-profile.test.mjs` |
| FR-065 | `<Plugin>_StateFingerprint` `[.][state-fingerprint]`, writes to the path in the variable `KRATE_STATE_FINGERPRINT_OUT`; red without it |

### 7.5 Edits of present tests (`EV/test-edits.md`)

| Test | Edit | Assertions |
|---|---|---|
| `Seraphis_SlotBarShowsTheSelectedSlot` (`editor_windows_test.cpp:198-205`) | After the pick in `reopened`: `second` still shows slot 2; one message; a third window opened then shows slot 1 | **changed**, allowed by FR-049 |
| `plugins/disrumpo/tests/unit/keyboard_shortcut_test.cpp:203` | fixture around the new watcher | same |
| `plugins/seraphis/tests/unit/controller/custom_view_test.cpp:563` | `blendSourceSlot()` gets `controller.selectedSlot()` as its argument (4.9) | same |
| Callers of `cloudView()`, `drawer()` (Seraphis), `resetPatternToDefault()` (Iterum) | new name | same |

---

## 8. Build integration

- **`package.json`:** no change; no application file changes.
- **CMake**
  - `plugins/shared/CMakeLists.txt`: three headers. `plugins/shared/tests/CMakeLists.txt`: four test files, `KRATE_EDITOR_WINDOWS_TEST_COUNT` for `shared_tests` only.
  - Each `plugins/<p>/CMakeLists.txt`: `editor_views.h`, removed files of Iterum and Disrumpo. Each `plugins/<p>/tests/CMakeLists.txt`: the new files.
  - Root `CMakeLists.txt`, after the block at :1280-1284: `option(VSTWORK_BUILD_TWO_WINDOW_CHECK "Build the two-window check (Windows only, never published)" OFF)` and, with `AND WIN32`, the target. Default OFF on Windows too, so no CI build, release or bundle has it.
  - The target: a static glue library of `plugprovider.cpp`, `module_win32.cpp` and the sample's `window.cpp` with `sdk_hosting`, `userenv` (for the path check of 3.9) and the definitions `UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS`, as `krate_demo_host_sdk_glue` does (`apps/krate-demo/host/CMakeLists.txt:16-26`), under another name because both can exist in an ON tree; and `add_executable(two_window_check tools/two_window_check.cpp)` with `krate_plugin_set_warnings`. No `install()`, no copy step.
- **CI:** `ci.yml`, job `generated-artifacts` (:174), after the step "Plugin editor baseline lint": a step "Plugin editor windows lint" with `node tools/lint-plugin-editor-windows.js --self-test` and `node tools/lint-plugin-editor-windows.js`. `tools/hooks/guard-ci-gates.js`: the same two commands in `LINTS`, self-test first. `demo-ci.yml`, `sanitizers-nightly.yml`, `valgrind-nightly.yml`: no change.
  After the edit of `ci.yml` the agent runs every command of that job locally. The job also compares generated files with the tree (`gen-repo-map.js`, `gen-symbols.js`, `gen-specs-index.js`, each with `--check`), so each commit that makes one of them stale holds the new file.
- **clang-tidy:** no new target. The files below `plugins/` are in the plugin targets and `shared`. `tools/two_window_check.cpp` lies directly in `tools/`, so the target `generators` of **both** scripts has it (`run-clang-tidy.ps1:299-307`, `run-clang-tidy.sh:201`). It is in the compile database only when `build/windows-ninja` is configured with the new option ON; the task that writes it does that once.
- **Scan roots** of `affected-tests.js`, `tidy-changed-files.js` and `header-consumers.js`: no change. `plugins` and `tests` are roots already; the program is one `.cpp` without a header of its own. No C++ is added below `apps/krate-demo`.
- **Which gates run:** the orchestrator gate of the application does **not** run, because no file of `apps/krate-demo` or `specs/krate-demo/contracts` changes. The native gate and the tooling gate run.

### 8.1 Order of work and commits

The main loop commits. Each commit is green in the commit gate. "Gate" = plugin code is started, so the commit has a file `records/gates/<#>.jsonl` (3.10).

| # | Commit | Holds | Gate |
|---|---|---|---|
| 1 | base and profile | `records/start.md`, `base-check.md`, `test-profile.mjs` and `lane-common.mjs` with their `.test.mjs`. They come first because every later start of a plugin's code goes through them (FR-064). No file below `plugins/`, `dsp/` or `tests/` | no |
| 2 | **comparison base** | nine `state_fingerprint_test.cpp`; test files only (FR-065). Its hash goes to `records/start.md` with the next commit. The nine hidden cases are run by name through the profile | gate |
| 3 | shared solution | `SH` files, `per_editor_views.h`, banner overload and seam, the pickers, their tests | gate, with `approval_tests` |
| 4 | probe | `TH` files, `test_editor_windows_probe.cpp` | gate |
| 5 | red | hook and test files of the seven and the five cases of 4.11, all hidden `[.]`; tick seams; `red-run.mjs` with its test; `defects.json`; `red/*.txt` | gate: the red runs |
| 6 | lint | the lint, its first baseline, the markers of FR-046, the wiring; rule 2 accepts both forms | no |
| 7 to 13 | one per plugin | code, tag removed, baseline entries removed, changelog. Order: Vorago (smallest, proves the pattern), Iterum, Gradus, Innexus, Membrum, Disrumpo, Ruinae | gate; Iterum with `approval_tests` |
| 14, 15 | Seraphis, Profundum | the same, with the checks in the ON tree | gate, both trees |
| 16 | the end of the lints | rule 9, final rule 2, the old overload of `createSharedEditorView` removed, baseline empty | gate, with `approval_tests` |
| 17 | documents | `CLAUDE.md`, `vst-guide`, leaf files, `moved-names.md` | no |
| 18 | program and lanes | `two_window_check.cpp`, `two_window_check --self-test`, the lane scripts, `nothing-moved.mjs` and `check-phase27.mjs` with their tests, `lanes.md` | no |
| 19 | records | after each lane, `compliance.md` | the lanes have records of their own |

The record of commit 5 is the exception to "the last run is green": its cases are red on purpose, so there `check-phase27.mjs` asks for the verdict of `red-run.mjs`.

- Commits 7 to 15 touch different folders. They may run in file-disjoint lanes; the only common file is the baseline, with one line per entry. A fix in `SH` that a plugin needs is a task of its own, and then `shared_tests` and the finished plugins that include the file are gated again.
- After commit 6 the lint stops new hits while the work goes on.
- One heavy job at a time: builds `-m:2 /nr:false`, gates `--share 4`, clang-tidy `-Jobs 4`. Agents build test programs in `build/windows-x64-release` and `build/krate-demo-probes`, never a bundle target.

---

## 9. Plugin-side changes

| Plugin | Files in `src/` | `editor.uidesc` | Look |
|---|---|---|---|
| Iterum | `controller/`: `controller.{h,cpp}`, `custom_views.{h,cpp}`, new `editor_views.h`, `visibility_rules.h`; removed `visibility_controller.h`, `tap_editor_param_bridge.h` | none | same |
| Disrumpo | `controller/`: `controller.{h,cpp}`, `visibility_controllers.{h,cpp}`, `animated_expand_controller.{h,cpp}`, `sub_controllers.h`, `parameter_registration.cpp` (`const` only), `views/` (`const` only), new `editor_views.h`, `mod_panel_size.h` | none | same, apart from the bug fix of 4.11 |
| Ruinae | `controller/`: the eight files of 4.4, new `editor_views.h`; removed `cached_view_registry.h` | none | same |
| Innexus | `controller/`: `controller.{h,cpp}`, `controller_{view_sync,adsr}.cpp`, `modulator_sub_controller.{h,cpp}`, `views/` (`const` only), new `editor_views.h` | none | same |
| Gradus | `controller/`: `controller.{h,cpp}`, `controller_{verify_view,view_sync,arp}.cpp`, new `editor_views.h` | none | same |
| Membrum | `controller/`: `controller.{h,cpp}`, `controller_view_sync.cpp`, new `editor_views.h` | none | same |
| Vorago | `controller/controller.{h,cpp}`, new `editor_views.h`, `ui/panel_sub_controller.{h,cpp}` | none | same |
| Seraphis | `controller/controller.{h,cpp}`, new `editor_views.h`, `ui/` sub-controllers and `cloud_view.*` (the gesture's window) | none | same |
| Profundum | `controller/controller.{h,cpp}`, new `editor_views.h`, `ui/panel_sub_controller.{h,cpp}`, `ui/presentation_adapter.cpp` (moved names) | none | same |

- **No `editor.uidesc` changes, so there is no XSLT.** `parameter_registration.cpp` gets `const` on tables only; the fingerprint proves that the registered parameters are the same. If an SDK call takes a pointer that is not `const`, the table becomes a `constexpr std::array` and the call stays.
- **Changelogs:** `plugins/<p>/CHANGELOG.md`, `[Unreleased]`, in words for the user. The picker fix is listed in Ruinae, the only plugin that has the pickers (checked by search). A `VERSION` or `version.json` is not touched.
- **Lints that must stay green:** editor baseline, state paths, audio-thread allocations, process-allocation probe, block-rate probe, option-menu popup, ODR, presentation guard, plugin presentation, allocation probes, Apple globals, musical time, unordered serialization, serial test runs, test scope.
- **Screenshots:** the default look must not change. Lane S27 proves it; the images in the repo stay.

**Documents (FR-056):**

| File | Change |
|---|---|
| `CLAUDE.md:141-143` | the bullet of `createSharedEditorView` (PC6). New text: "`createCustomView` calls `Krate::Plugins::createSharedEditorView(name, attributes, updateChecker_.get(), VERSION_STR, windows_.banner(editor))` first (`plugins/shared/src/ui/update_banner_view.h`); the `opened` hook calls `checkForUpdate(false)`. `EditorWindows` polls the banner of each window from `didOpen` to `willClose`; the controller never does." |
| `CLAUDE.md:155-159` | the bullet "And per-window views": the strategy in short, `EditorWindows`, `ViewSlot`, the probe, the lint |
| `.claude/skills/vst-guide/THREAD-SAFETY.md:135-300` | "Integration in Controller", "willClose() Order of Operations": one worked example of the final form |
| `.claude/skills/vst-guide/PITFALLS.md:415-440`, :499 | Pitfall 11 and the list entry. Pitfall 11 also gets **the blind-spot table of FR-055**, the same eight rows as in the header of the lint: what no lint can see, and what covers it |
| `.claude/skills/vst-guide/UI-COMPONENTS.md:370` | the counter that `willClose` resets |
| `plugins/seraphis/CLAUDE.md:209-217`, `plugins/profundum/CLAUDE.md:115-117` | "Teardown discipline", "Sync timer" |

---

## 10. Lanes that need the user or the main loop

No agent runs these. The scripts are in `EV/`, the records in `EV/records/lane-<id>/result.json` with `head`, `phaseBase`, `passed`, `lastLine`. Exit 0 = pass, 1 = a check failed, 2 = a precondition is missing and nothing was started. Each script refuses when sources are not committed or another heavy process runs.

| Lane | The user first | Script | What it does |
|---|---|---|---|
| **A27** AddressSanitizer | nothing | `node EV/lane-a27-asan.mjs` | Configures `build-asan` with `ENABLE_ASAN=ON` and the three switches OFF, reads all four back. Capped build of ten test programs with `--config Release`. A Visual Studio tree of this repo has no `RelWithDebInfo`: the SDK resets the configurations to Debug and Release (`SMTG_ConfigureCmakeGenerator.cmake:23`), so the root `CMakeLists.txt:176-180` gives Release `/Zi` under `ENABLE_ASAN`. The script checks `/Zi` in the ten generated projects before it builds, as `lane-a17-asan.mjs` does. Then one gate over all ten, `--bin build-asan/bin/Release`, `--base <phase base>`, with the six tag groups of SC-009. Red: a report of AddressSanitizer in a log; a program without a case; one of the five names of a plugin missing; the number of cases differs from the listing |
| **P27** bundles and pluginval | nothing: nothing is installed, no plugin is unloaded | `node EV/lane-p27-bundles.mjs` | Configures `F:/tmp/krate-demo-phase27/off` without network (sources from `build/krate-demo-probes/_deps`), reads the switches back, listings, capped build of nine bundles, `check-presentation-absent.js` ×9, pluginval ×9 by path through the profile, listings. The tree stays for W27 and S27 |
| **W27** two real windows | says yes in the chat; leaves the screen alone for a few minutes | `node EV/lane-w27-windows.mjs --user-agreed` | Without the flag: exit 2, nothing started. The main loop passes the flag only after the user said yes in that session; the record holds the time. Configures the option ON in the OFF tree and builds `two_window_check`. Before the first window: `--self-test` exits 0, and two calls are refused with exit 2 and the right reason: a bundle beside `--tree`, and `--tree` and `--bundle` in the system folder for all users. Then 9 × 2 runs through the profile, each with a limit of 90 s, listings before and after, and a check that no bundle holds a file of the program |
| **S27** comparison | nothing | `node EV/lane-s27-compare.mjs` | Checks that `plugins/*/src`, `plugins/shared/src` and `dsp/` of the comparison base equal the phase base. Clones it from the local repo, with the SDK submodules from the local copies as `lane-u13-off.mjs` does, to `F:/tmp/krate-demo-phase27/base` (must not exist), configures a tree in it with the switches OFF, capped build of nine test programs there and in the OFF tree. Fingerprints and `gen-screenshots.js <p> --no-build --build-dir <tree> --out <dir>`: base, end, base. Run times of SC-016. Deletes both folders by their full names after a pass |
| **CI** | opens the one pull request of the roadmap | `ci.yml`, then the nightly runs | log lines into `compliance.md` |

- **Order:** all plugins committed, A27, P27, W27, S27, CI.
- **Long runs:** A27 and S27 can take more than two hours, and a background task of the main loop ends at two. They are started detached, write a log, and are watched by its last line.
- **When W27 is red for one plugin**, `--only <plugin>` runs its two orders for the search; the record that counts is always a full run of 18.
- **`F:/tmp`:** `tools/clean-test-output.js` clears all of it. It is not run between P27 and the end of S27.
- **Not needed:** CPU lane, metadata, recording and trial lanes, voice files.

---

## 11. Safety

| Subject | Rule |
|---|---|
| Where plugins are loaded from | Tests make controllers in process. P27 and W27 load by absolute path from `F:/tmp/krate-demo-phase27/off`. `two_window_check` refuses a tree or a bundle in a system VST3 folder whatever its arguments say, a tree without a `CMakeCache.txt`, and a bundle outside `--tree` (3.9). Lane W27 proves the refusal before its first run. No system VST3 folder is read by a loader |
| Installing | `VSTWORK_COPY_TO_VST3_FOLDER` and `VSTWORK_INSTALL_PRESETS` are ON by default (`cmake/KratePlugin.cmake:371`, :409). Every lane sets them OFF and reads them back **before** it builds. Agents build test programs only |
| Settings | the redirect in the probe, and the profile around every start (FR-064). The profile is red when a seeded file changed. The zoom store is in memory |
| Network | seeded `update_state.json`; `Shared_UpdateBannersInEveryWindow` overrides `fetchJson` |
| Files | `EV/` and `F:/tmp/krate-demo-phase27/`. A script deletes only folders it made, by full name, never with a wildcard |
| Abort | Tests hold no process and no note. In W27 one run is one process; the limit kills it, and with it its windows. No audio device is opened and no note is sent, so none can hang |
| What never runs in a test | a shown window, simulated mouse or keyboard, a native dialog, a network call, an install, pluginval, `gen-screenshots.js` |
| Real-time | no `process()` change; no lock or allocation on the audio thread; the audio-thread lints stay green |
| Records | no folder of the user is named in a record |

**Error model as a whole:** the shared solution ignores calls it cannot place (3.3); the probe reports findings instead of stopping (3.6); the lints and scripts use exit 0, 1 and 2; the program prints a reason and exits (3.9).

---

## 12. Risks

| # | Risk | What is done |
|---|---|---|
| R1 | A callback of a view uses a set that is gone | `WindowRef` (4.1); PC3; 200 random rounds; lane A27 |
| R2 | The probe is green for a wrong reason | `view_never_moved` per instance; ten planted defects, each with its whole set of findings; red on seven plugins with a line of its own for every id; an exclusion of a live view is a finding |
| R3 | The probe is red where nothing is wrong: animation, order of listeners, a view that depends on time | Both sides run the same code in one process and get the same events; ticks are given by hand; no wall clock. A headless frame has no animator |
| R4 | The probe takes more than 5 s in Ruinae (10 containers, the most parameters) | flat records, groups, split by close order. No event is dropped |
| R5 | An order inside `didOpen` changes and with it the picture of one window | The hooks keep the present order inside `firstOpen` and `opened`; the present lifecycle and editor cases; lane S27 pixel by pixel |
| R6 | Ruinae is large: about 60 views and seven files | three tasks in one commit; Vorago to Disrumpo come first, so the shared code is proven |
| R7 | A watcher that shows its state at once instead of by `deferUpdate` acts before a view exists | `watch` is called in `opened`, after `enableEditing`; pages that are built later are what 4.11 tests |
| R8 | Two windows ask their hosts for a size at once (Disrumpo's panel) | each editor asks its own `IPlugFrame`, as today; `Disrumpo_ModPanelInEveryWindow` |
| R9 | macOS fast-math and libc++, GCC on Linux | no finite checks, no digests, compared numbers come from the same code; names of classes demangled per compiler; no order of an `unordered_map` in a result. Open until the pull request |
| R10 | Linux without a run loop | tests tick by hand; the timer object is not checked there |
| R11 | The lint has false hits or misses a form | self-test with the shapes the repo had; the blind-spot table; the probe |
| R12 | `PrintWindow` with `PW_RENDERFULLCONTENT` is not documented | it showed the editors in Phase 1 (`results.md:546`). If a picture has one colour, the run is red and says so; it is never a pass |
| R13 | A window that is covered or on another screen does not draw | the user leaves the screen alone; the windows overlap by design and the picture is of the window, not of the screen. The first run with both windows open would be red and show it |
| R14 | Phases 19 and 20 name members that are gone | `moved-names.md`, checked by script |
| R15 | Phase 18's records become invalid | FR-061: nothing starts before it is closed |
| R16 | The hidden tag stays on a case by mistake | rule 9 rejects it; `red-run.mjs` and A27 look for the names |

---

## 13. Plan decisions and open questions

| # | Decision | Why |
|---|---|---|
| PD1 | Hooks as a struct of functions, not a base class of the controller | the nine controllers have different bases and interface sets; those may not change |
| PD2 | The set holds the watchers and listeners, and `Views` holds only slots, selection and what belongs to the window | then a plugin has nothing to release |
| PD3 | A watcher calls its function at once at the start | S2.5; no notification of other windows |
| PD4 | The probe returns findings | planted defects can be checked, and one run shows all |
| PD5 | Hidden tag for the red commit | PC7 |
| PD6 | `tools/two_window_check.cpp` as one file directly in `tools/` | existing clang-tidy target in both scripts, no new scan root, in no bundle |
| PD7 | One process per run in W27 | a crash or a hang costs one run, and the exit code names it |
| PD8 | Three pictures and a mask in W27 | an animated display is not a redraw of the changed control |
| PD9 | Vorago first, Ruinae last of the seven | the smallest proves the pattern |
| PD10 | The lint does not read `extern/` | its CI job checks out without submodules |
| PD11 | A closure holds a `WindowRef`, not a pointer | VSTGUI can still call a view after `willClose` |

**Open questions for the user:** none. Two points come back to the user only if they happen: a fact that contradicts an FR (FR-062), and an editor bug whose fix needs a forbidden change (FR-067). Lane W27 asks for a yes when it is due.

**To tell the user or the main loop** (no answer is needed to start):

- The popup step of FR-045 covers every popup that opens without a platform window. Option menus do not (3.6). `compliance.md` says so.
- PC6 departs from the words of one sentence of FR-009, and `CLAUDE.md` follows (section 9).
- The section "AddressSanitizer" of root `CLAUDE.md` (:698-702) names `RelWithDebInfo`, which a Visual Studio tree of this repo does not have (section 10). This phase does not change that section.

---

## Review notes

All issues of the review of 2026-12-27 are applied. These points differ from what an issue proposed:

- **Membrum, a second atomic `anySet()`.** Not added. With the rule "any thread but the recorded one only queues", nobody asks whether a set exists (4.7).
- **The user's VST3 folder in `two_window_check`.** An issue proposed `SHGetKnownFolderPath`. A trial with `USERPROFILE` and `LOCALAPPDATA` redirected answered the redirected folder, so the check would have missed the real one. `GetUserProfileDirectoryW` is used (3.9).
- **SC-018, how a container follows its control.** The issue proposed the hand-made wiring of Ruinae's `view_lifecycle_rig.h`. Attaching the tree by hand lets VSTGUI do that itself, as Iterum's panel tests do (3.6), so the rig stays as it is. If the base check finds that a tree of Ruinae or Disrumpo cannot be attached on all three systems, the wiring of the rig moves to `TH`.
- **Popups in two instances.** Applied for all popups that can open headless. Option menus are the named limit (3.6, section 13).
- **`CoreDepth` in Profundum** is at `editor.uidesc:153`, not :156.
- **Candidates of FR-067.** The issue counts four; the Innexus one was two bugs with one test, so there are five ids.
- **Gate records.** One file per commit instead of one `gates.jsonl`, so that plugins in parallel lanes do not write the same file.
