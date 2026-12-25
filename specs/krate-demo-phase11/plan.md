# Krate Demo Phase 11: Presentation API Reference Implementation (Profundum). Technical plan

**Status:** DRAFT plan for the reviewed spec. No implementation yet. Windows only (user ruling 2026-12-15).
**Date:** 2026-12-25. **Base:** `feat/krate-demo` at `ed197b984`.
**Spec:** `specs/krate-demo-phase11/spec.md` (DS1 to DS14, FR-001 to FR-059, SC-001 to SC-041). This plan follows its
decisions. Where a plan decision (PD, §12) refines one, the PD says so.
**Contract:** `specs/krate-demo/contracts/presentation-api.md`, version 1.0, frozen. Below, "contract".

**THE APPLICATION CONTAINS NO AI.** Nothing here adds a model call, a speech service, an MCP server or a network call.
Nothing here injects input, and no screen coordinate leaves the plugin.

---

## 0. Reading guide and citation corrections

Claims about existing code cite a `file:line` read for this plan. Paths are relative to the repository root. `VSTGUI/`
stands for `extern/vst3sdk/vstgui4/vstgui/`. Nothing in this plan has been built or run; the one thing that was run is a
read-only script over `editor.uidesc` and `demo/metadata.json`. It confirms the spec's counts: 109 parameter-bound
views, 91 distinct parameters, 13 option menus, 129 tooltips (the longest has 304 characters).

| Spec text | What was found | Used for |
|---|---|---|
| SC-018: ASan in `build-asan` | `build-asan` offers Release with `/Zi`, not RelWithDebInfo: the VST3 SDK and VSTGUI reset the configurations of a Visual Studio tree (`specs/krate-demo-phase3/evidence/asan-lifecycle.mjs:15-18`) | §7.3, PD10 |
| FR-049: run at least `[presentation]`, `[ui]`, `[lifecycle]` | `tools/ci-test-shard.js` has one fixed filter for every suite of a manifest (:129-131), so adding `profundum_tests` there would run the whole suite in one shard | §8.4, PD11 |
| FR-049: "the commit gate's CI mirror is updated" | The gate already mirrors both scripts the new CI steps use (`tools/hooks/guard-ci-gates.js:72-73`, :99) and `demo-ci.yml` already triggers on `plugins/**` (:15, :29). No new entry is needed; `tools/lint-gate-mirrors-ci.js` proves it | §8.4 |
| DS7: `editor_layout_test.cpp` "from :996" | The reopen block is `plugins/profundum/tests/unit/controller/editor_layout_test.cpp`, comment "Close / reopen within the session" | §3.12 |
| FR-058, cancelling a pending open | The contract lets an operation that is already applying return its current, non-terminal status (:460-466) | PD6 |
| "Success criteria": run command with `--filter '[presentation]~[.]~[long]'` | Always red: `tools/run-gate.js:91-93` refuses a filter in which a comma-separated term does not exclude all four timing tags. The working command is in §7.1 | §7.1, §3.12 |
| Overview and FR-050: "two" ON-only editor behaviours | There is a third: the SDK's right-click menu is drawn in the frame too, because the theme applies to the whole frame | §3.9, PD16, §3.12 |
| FR-057 and FR-058, one operation per menu | A second `open` of the same menu can arrive while it fades in, so one menu can have two pending operations | §3.5, PD8, §3.12 |
| Review note 11: the existing Profundum editor cases can start an update check | This phase's gates and lanes run those cases, so every such run gets a redirected, seeded profile | §6 item 2, PD18 |

---

## 1. Summary

- `Controller` gains one base class (`IPresentationTransport`), two forwarding methods and one member, all guarded. The
  member is a `PresentationService`, which owns everything else: lifetime lock, provider, adapter, timer, editor object.
- The provider is a queue with a snapshot, as in the fixture. The element list is a declared table of 147 rows; the 128
  tooltips are derived from it.
- The editor object (`UI::PresentationEditor`) is the only code that touches views. It binds the table to the live tree,
  opens and closes menus, and draws the overlays.
- The provider compares a small plain structure, not 275 element states, on each 10 ms tick.
- **The first code task proves DS12 and DS6 together** (a never-shown real frame, and closing a generic menu through its
  modal session). If that fails, the phase stops and reports. There is no fallback.

---

## 2. Architecture

### 2.1 Modules

```
host thread(s)                     plugin UI thread
     |                                   |
Controller (IPresentationTransport) --> PresentationService
                                          |- PresentationControllerAdapter   (plugins/shared, unchanged)
                                          |- PresentationProvider            (queue, records, snapshot, events)
                                          |- CVSTGUITimer, 10 ms             (exists while an editor is open)
                                          '- UI::PresentationEditor          (exists while an editor is open)
                                                |- PresentationBindings      (row -> live view)
                                                |- PresentationMenus         (13 option menus)
                                                '- overlays                  (highlights, tooltip)
```

| File (new, all under `plugins/profundum/src/`) | Responsibility |
|---|---|
| `controller/presentation_schema.{h,cpp}` | the row table; the schema document built from it; pure functions over rows |
| `controller/presentation_parameter_texts.h` | 91 rows: VST ID, semantic ID, title, description, equal to the sidecar |
| `controller/presentation_view_state.h` | the compact state, visibility and the conversion to contract state |
| `controller/presentation_operations.{h,cpp}` | operation records, identifiers, limits, the queue |
| `controller/presentation_provider.{h,cpp}` | `IPresentationProvider`: checks, apply, events, tick |
| `controller/presentation_service.{h,cpp}` | lifetime, transport body, timer, editor open and close |
| `controller/presentation_test_seams.{h,cpp}` | clock, operation observer, tracked mutex, lock probe, UI-thread check |
| `ui/presentation_bindings.{h,cpp}` | one walk over the live tree; design rectangles |
| `ui/presentation_menus.{h,cpp}` | menu listener, theme, open and close (DS6) |
| `ui/presentation_overlays.{h,cpp}` | highlight view, tooltip view, tooltip placement |
| `ui/presentation_editor.{h,cpp}` | the UI-thread facade the provider calls |

Every file's body is inside `#if KRATE_PRESENTATION_API` (FR-001). Namespaces: `Profundum` and `Profundum::UI`. A search
of `dsp/`, `plugins/` and `apps/` found no type of these names; the similar ones live in
`Krate::Plugins::Presentation` and `Krate::DemoFixture`. T001 repeats the search before the first file is written.

### 2.2 Threads

| Code | Thread |
|---|---|
| `initialize`, `terminate`, `didOpen`, `willClose`, timer tick, every view change, every event | the plugin's UI thread (the thread that called `initialize`) |
| `invokePresentationOperation` and the provider's eleven methods | any non-audio thread; returns at once |
| `setPresentationEventReceiver` | UI thread; the adapter answers `kResultFalse` on another (`presentation_transport.h:49-51`) |
| `Processor::process()` | the audio thread; reaches none of these files, no lock and no object of them |

This phase adds no code to the demo host process, so its main loop is unchanged.

### 2.3 Locks

Outermost first; never taken in another order.

1. `PresentationService::lifetime_` (`std::shared_mutex`): shared around each transport call, exclusive in `stop()`.
2. `PresentationProvider::operationsMutex_`: admission checks, records and queue together (PD4). `editorOpen_` changes
   under it, so an operation admitted against an open editor is always queued before a close resolves the queue.
3. `PresentationProvider::snapshotMutex_`: held only to copy or swap the compact snapshot.

No lock is held while a view changes or an event is delivered. The tick takes locks 2 and 3 only for short copies. All
three report to the lock probe, so a test can count acquisitions by the audio thread (SC-020).

### 2.4 One tick, in order

`PresentationProvider::onUiTick()` returns at once when it is already running (a nested message loop, for example a file
dialog of the preset browser).

1. Send the terminal events that wait (§3.4): of operations that ended in their own response or were cancelled while
   queued, also those that ended while no editor was open.
2. `PresentationEditor::refresh()`: note a menu that opened or closed; lay the tooltip out again if `frameDesignRect`
   changed.
3. Detect user-side changes by comparing the compact state with the last one described. Send their events without an
   `operationId`. A pending `open` whose menu is gone ends `failed`, `closed_by_user`.
4. For each pending `open`: a cancel request, then a passed deadline (both close the menu first, FR-058), then "fully
   drawn", which completes it.
5. Apply queued operations in identifier order.
6. Remove highlights whose duration has passed.

`finish()` keeps the order the contract demands: publish the snapshot, set the status, send the operation's state events,
then its one terminal event.

### 2.5 Operation states

```
request --> [checks fail] --> failed (in the response; terminal event at the next tick)
        --> accepted --> [tick] --> completed | failed | cancelled
                              '--> pending (menu fading in) --> completed          drawn
                                                            --> failed             timeout, closed_by_user
                                                            --> cancelled          cancel, superseded, editor_closed
```

`open` on an option menu answers `pending` at once, because its completion always waits for a later tick; the contract
allows that initial status (`presentation_contract.h:679`). Every other valid request answers `accepted`.

---

## 3. Module by module

Signatures are C++20. `Presentation` is `Krate::Plugins::Presentation`.

### 3.1 `controller/controller.{h,cpp}` (modified, guarded)

```cpp
class Controller : public Steinberg::Vst::EditControllerEx1, /* ... as today ... */
                   public VSTGUI::VST3EditorDelegate
#if KRATE_PRESENTATION_API
                 , public Krate::Plugins::Presentation::IPresentationTransport
#endif
{
public:
#if KRATE_PRESENTATION_API
    Controller();
    ~Controller() override;   // out of line: PresentationService is incomplete here
    Steinberg::tresult PLUGIN_API invokePresentationOperation(const Steinberg::char8* operationName,
        const Steinberg::char8* request, Steinberg::int32 requestBytes, Steinberg::IBStream* response) override;
    Steinberg::tresult PLUGIN_API setPresentationEventReceiver(Steinberg::FUnknown* receiver) override;
    /// The two calls a strip click makes: setActivePage / setActiveTab, then the panel's showSessionState.
    void showPageAndTab(int page, int tab);
    [[nodiscard]] bool presetBrowserIsOpen() const noexcept;
    void closePresetBrowser();
private:
    friend struct PresentationTestAccess;   // defined only in plugins/profundum/tests
    std::unique_ptr<PresentationService> presentation_;
public:
#endif
```

`DEFINE_INTERFACES` (`controller.h:217-221`) gains `DEF_INTERFACE(IPresentationTransport)` under the same guard. Hooks:

| Method | Guarded change |
|---|---|
| constructor | creates the service; it answers `kNotInitialized` until started |
| `initialize` (`controller.cpp:98-124`) | last statement: `presentation_->start()` |
| `terminate` (`:138-147`) | **first** statement: `presentation_->stop()`, before the base class drops the component handler, so a pick that is still fading reaches the host |
| `didOpen` (`:900-929`) | last statement: `presentation_->editorOpened(*editor)` when editor and frame exist |
| `willClose` (`:931-953`) | first: `presentation_->editorClosing()`; last: `setActivePage(0)`, `setActiveTab(0)` (DS7, also when the service is stopped) |
| `openPresetBrowser` (`:973-978`) | before `open()`: `presentation_->presetBrowserOpening()`, which closes an open menu (FR-027) |

`panel_sub_controller.{h,cpp}` needs no change: `showSessionState` is public (`panel_sub_controller.h:146`), and the
binding walk reads the finished tree (§3.8).

### 3.2 `controller/presentation_schema.{h,cpp}`

```cpp
enum class ViewKeyKind : std::uint8_t { ControlTag, SessionTag, CustomView, Label };
enum class ViewClass : std::uint8_t { Container, SegmentButton, ArcKnob, OffsetRingKnob, BipolarSlider,
                                      MorphIndicatorSlider, ParamDisplay, AdsrDisplay, OptionMenu, TextButton,
                                      TextEdit, TextLabel, CustomView };
struct ViewKey {                       // DS2; never leaves the plugin
    std::string_view anchor;           // nearest labelled ancestor, "" when none
    ViewKeyKind kind;
    std::int32_t tag;                  // ControlTag, SessionTag
    std::string_view name;             // CustomView, Label
    ViewClass viewClass;
};
enum class RectSource : std::uint8_t { OwnView, StripSegment, UnionOfChildren };
struct PresentationRow {
    std::string_view id;
    Presentation::ElementType type;
    std::string_view parent;                     // "" = none
    std::string_view label, description;         // "" = taken from the parameter text of `parameters[0]`
    std::array<std::int32_t, 7> parameters;      // VST IDs, -1 = unused; 7 only for the ADSRDisplay
    std::optional<bool> defaultSelected;         // tabs
    RectSource rectSource;
    std::uint8_t segment;                        // StripSegment
    ViewKey key;                                 // unused for UnionOfChildren
};
inline constexpr std::size_t kNumPresentationRows = 147;       // 5 + 14 + 96 + 14 + 18
inline constexpr std::size_t kNumPresentationTooltips = 128;   // one per control, popup and region
inline constexpr std::size_t kNumPresentationElements = 275;
inline constexpr std::int64_t kPresentationSchemaRevision = 1; // FR-017

[[nodiscard]] std::span<const PresentationRow> presentationRows() noexcept;
[[nodiscard]] Presentation::PresentationSchema buildPresentationSchema(std::int64_t generation);
[[nodiscard]] Presentation::PresentationCapabilities presentationCapabilities();
/// Element index: 0..146 a row, 147..274 the tooltip of a control, popup or region; nullopt when unknown.
[[nodiscard]] std::optional<std::size_t> findPresentationElement(std::string_view id) noexcept;
```

- Order of the elements: rows in table order (tabs, sections, then each section's children in `editor.uidesc` order),
  then the tooltips in the order of their parents. The order is part of the listing.
- A tooltip's label is its parent's label; when " tooltip" still fits in 64 characters it is appended. Its description is
  `Shows the editor's own help text for <parent label>.`
- `presentation_parameter_texts.h` is written once by a scratch script from the sidecar and then edited by hand like any
  source. SC-003 compares it with the sidecar, so a drift is red. The sidecar's text is ASCII, checked for this plan.
- Actions per type are functions of the type (FR-011 to FR-015), not table columns.
- Row examples:

  | id | type | parent | key |
  |---|---|---|---|
  | `page.modulation` | tab | `page.advanced` | the tab strip: session tag 9110, SegmentButton; segment 1 |
  | `the_mass.core_depth` | control | `section.the_mass` | anchor `mass-group`, control tag of CoreDepth, OffsetRingKnob |
  | `header.note_portamento_readout` | control | `section.header` | anchor `header`, control tag of NotePortamento, ParamDisplay |
  | `bass_morph.compare` | region | `section.bass_morph` | anchor `morph-band`, session tag 9200, SegmentButton |
  | `settings.zoom` | region | `page.settings` | anchor `tab-settings`, custom view `ZoomSegments`, SegmentButton |

  The strip rows use the strip's own ancestor as anchor, whatever it is in the live tree; SC-002 decides.

### 3.3 `controller/presentation_view_state.h`

```cpp
enum class HighlightMark : std::uint8_t { None, Persistent, Timed };
struct PresentationViewState {              // plain, comparable, about 160 bytes
    int page = 0;
    int tab = 0;
    int openPopup = -1;                     // row index, the browser included
    int tooltip = -1;                       // row index of the tooltip's parent
    std::array<HighlightMark, kNumPresentationRows> highlights{};
    friend bool operator==(const PresentationViewState&, const PresentationViewState&) = default;
};
[[nodiscard]] bool elementVisible(std::size_t element, const PresentationViewState&) noexcept;
[[nodiscard]] bool elementAvailableFor(std::size_t element, Presentation::ActionType, const PresentationViewState&) noexcept;
[[nodiscard]] Presentation::ElementState elementState(std::size_t element, const PresentationViewState&);
```

- `elementVisible` follows the parents and the selected tabs (contract, "Visibility and availability").
  `elementAvailableFor` equals it, except that `select` on a tab needs only that its group's parent is visible: a top-level tab
  always, a nested tab too, because its group's parent is the tab `page.advanced`, which has no parent and so is always
  visible (contract :367-372; FR-020).
- `get_presentation_state` copies this structure under `snapshotMutex_` and builds the answer on the calling thread, so
  the UI thread never builds 275 element states.

### 3.4 `controller/presentation_operations.{h,cpp}`

```cpp
using PresentationRequest = std::variant<Presentation::ActionRequest, Presentation::StateChangeRequest,
                                         ClearAllHighlightsRequest, ResetPresentationRequest>;
struct QueuedOperation { Presentation::OperationId id; PresentationRequest request;
                         std::optional<std::chrono::steady_clock::time_point> deadline; };

class PresentationOperations {              // not thread-safe: the provider's operationsMutex_ guards it
public:
    PresentationOperations(Presentation::OperationId firstId, const PresentationTestSeams& seams);
    /// Records a new operation. nullopt when 256 have not ended (too_many_pending_operations).
    std::optional<Presentation::OperationId> begin(Presentation::OperationRecord record);
    /// Records an operation that failed in its own response; always succeeds.
    Presentation::OperationId recordFailed(Presentation::OperationRecord record);
    void enqueue(QueuedOperation op);
    std::vector<QueuedOperation> takeQueued();
    /// queued -> cancelled at once; applying -> flag only, the current status is returned (PD6).
    std::optional<Presentation::CancelResult> requestCancel(Presentation::OperationId id);
    [[nodiscard]] bool cancelRequested(Presentation::OperationId id) const;
    void end(Presentation::OperationId id, Presentation::OperationStatus, std::optional<Presentation::PresentationError>,
             std::vector<Presentation::ChangeResult> results);
    void setPending(Presentation::OperationId id);
    void cancelAll(const Presentation::PresentationError& error);     // editor_closed
    [[nodiscard]] std::optional<Presentation::OperationRecord> find(Presentation::OperationId id) const;
    [[nodiscard]] std::size_t notEnded() const noexcept;
    /// The terminal events that still wait, in the order the operations ended; none waits afterwards.
    std::vector<TerminalEvent> takeUnsentTerminals();                 // identifier, status, error
    [[nodiscard]] Presentation::OperationId nextId() const noexcept;
};
```

The 256 / 256 limits are `PresentationLimits::kMaxNonTerminalOperations` and `kMaxKeptOperationRecords`
(`presentation_contract.h:237-238`). Every status change is checked with `isValidStatusTransition` (:662).

**One way to end.** `end`, `recordFailed`, `requestCancel` on a queued operation and `cancelAll` all go through one
private function. It writes the final record and hands a copy to the seam `onOperationEnded` (§3.7), so a test sees how
an operation ended even when the provider is destroyed right afterwards.

**Terminal events that wait.** Only the tick sends events, and it runs only while an editor is open (§2.1). The terminal
event of an operation that ended outside a tick therefore waits: for the next tick, or, without an editor
(`editor_unavailable`), for the first tick of the next editor. There the waiting events go out first, in the order the
operations ended.
- The waiting events are a list of their own, apart from the 256 kept records: when the oldest record is dropped, its
  event still waits (PD17).
- An operation that ends `cancelled` with `editor_closed` never enters it (contract, "Editor destruction").
- `terminate` drops the events that still wait.

### 3.5 `controller/presentation_provider.{h,cpp}`

```cpp
class PresentationProvider final : public Presentation::IPresentationProvider {
public:
    PresentationProvider(std::thread::id uiThread, Presentation::OperationId firstOperationId,
                         const PresentationTestSeams& seams) noexcept;   // the service owns the seams and outlives it
    // the eleven operations and setPresentationEventSink: exactly presentation_contract.h:455-483

    // UI thread:
    void onEditorOpened(UI::PresentationEditor& editor) noexcept;
    void onEditorClosing() noexcept;      // FR-042; no event (PD9)
    void shutdown() noexcept;             // FR-045; the sink is never called again
    void onUiTick() noexcept;
    [[nodiscard]] Presentation::OperationId nextOperationId() const noexcept;
private:
    friend struct PresentationTestAccess; // defined only in plugins/profundum/tests
    void raiseSchemaGeneration();         // FR-054; no product call (DS11)
    // ...
};
```

**Checks on the calling thread** run in the contract's order, and the first failure is the answer: 1 the header's
validators; 2 editor open; 3 guards; 4 `findPresentationElement`; 5 the element's action list; 6 argument values; 7
availability against the snapshot; 8 capacity. For `set_presentation_state` steps 1 to 6 run over every change before
anything is queued, and step 7 and the highlight limit run on the UI thread when a change's turn comes. The availability
of a single action is checked again on the UI thread, because the page may have changed since.

Property rules of `set_presentation_state`: a property that the element's type does not carry is step 6
(`invalid_action_arguments`); one that the type carries but the element does not offer (`expanded` on a section) is step
5 (`unsupported_action`).

**Applying a tab selection** (FR-023, FR-024). Before the page changes, over the elements that the change will hide:
close the popup, hide the tooltip, clear the highlights. Each is one step with its own events. Then
`Controller::showPageAndTab`, then the events of the tab change. When the user made the change, the page has already
moved, so the clean-up steps are described with the old page and tab still in the compact state, and only the last step
takes the new ones (PD5). The order of the events is therefore the same for both causes.

**Applying an open.** `PendingOpen{id, popupRow, deadline, results}` is kept for each operation that waits for a menu. A
second `open` of the same menu while it fades in joins the wait (PD8). When any other cause closes the menu, the owners
of that menu end as follows:

| Cause | End of the pending `open` |
|---|---|
| the user picks or dismisses | `failed`, `action_execution_failed`, `closed_by_user` |
| a later host operation | `cancelled`, `operation_cancelled`, `superseded`, sent after the state events of the later operation and before its terminal event (PD7) |
| its own cancel request | menu closed, state event with its `operationId`, then `cancelled` |
| its own deadline | the same, then `failed`, `operation_timeout` |
| the cancel or deadline of another operation that waits for the same menu | `cancelled`, `operation_cancelled`, `superseded`, sent after that operation's state event and before its terminal event (PD8) |
| the editor closes, `terminate` | `cancelled`, `editor_closed`, no event |

If `closeMenu` reports `NotClosed`, the operation that wanted the close ends `failed`, `popup_not_closed`, and the state
keeps saying `open: true`.

**Errors never escape.** Every method is `noexcept` with one `catch (...)` that answers `action_execution_failed`; a
`std::bad_alloc` may not leave the provider (`presentation_contract.h`, comment above `IPresentationProvider`). Messages
are fixed sentences plus an element identifier; no key, tag or class name is ever formatted into one (FR-053).

### 3.6 `controller/presentation_service.{h,cpp}`

```cpp
class PresentationService {
public:
    explicit PresentationService(Controller& controller) noexcept;
    ~PresentationService();
    void start();                                             // initialize, UI thread
    void stop() noexcept;                                     // terminate, UI thread
    void editorOpened(VSTGUI::VST3Editor& editor);            // didOpen
    void editorClosing() noexcept;                            // willClose
    void presetBrowserOpening() noexcept;
    Steinberg::tresult invoke(const Steinberg::char8* name, const Steinberg::char8* request, Steinberg::int32 bytes,
                              Steinberg::IBStream* response) noexcept;
    Steinberg::tresult setReceiver(Steinberg::FUnknown* receiver) noexcept;
private:
    friend struct PresentationTestAccess;
    PresentationTestSeams seams_;                             // set before start(); survives stop()
    // ...
};
```

- `invoke` returns `kNotInitialized` when not accepting; otherwise it takes `lifetime_` shared, checks again, and calls
  the adapter. This is the fixture's order (`apps/krate-demo/fixture-plugin/src/fixture_controller.cpp:351-356`).
- `stop()` in this order (FR-045): refuse new calls; if an editor is open, finish and close menus, remove overlays, take
  the listeners off, forget the bindings, stop the timer; end open operations without events (`cancelAll`, which reports
  each final record to `onOperationEnded` while the provider still exists); clear the receiver and the sink; take
  `lifetime_` exclusively, which waits for a call inside the adapter; destroy adapter, then provider. It keeps the next
  operation identifier, so a controller that is initialised again never reuses one (PD14).
- A later `editorClosing()` finds the service stopped and does nothing.
- The adapter is the provider's sink through a private base. The cast helper copies the fixture's
  (`fixture_controller.cpp`, `presentationSinkOf`), with its one-line reasons for the two suppressions.

### 3.7 `controller/presentation_test_seams.{h,cpp}`

```cpp
struct PresentationTestSeams {
    std::function<std::chrono::steady_clock::time_point()> clock;              // empty = steady_clock::now
    std::function<void(const Presentation::OperationRecord&)> onOperationEnded; // empty = nothing
};
```

The service holds the seams, not the provider, so they outlive `terminate`. `onOperationEnded` is called on the thread
that ended the operation, with `operationsMutex_` held: the test's callback only copies the record into a list with a lock
of its own. It is the "test observer of the tracker" of SC-015.

Also in this file: `PresentationTrackedMutex`, `PresentationLockProbe`
(`setAudioThread`, `clear`, `stats`), `PresentationUiThreadCheck` (`note()` at every view change; `checked`,
`violations`), `ScopedExpectedUiThreadViolation`. Same shape as `fixture_test_seams.h`. In the plugin both functions are
empty. No parameter, environment variable or wire field reaches a seam.

`Profundum::PresentationTestAccess` is declared here and defined only in the tests. It is a friend of the classes below
and of nothing else:

| Friend of | What the test reaches | For |
|---|---|---|
| `Controller` | `presentation_` | the way to all others |
| `PresentationService` | `seams_`, tick count | SC-008, SC-015, SC-040, `drain()` |
| `PresentationProvider` | `raiseSchemaGeneration()` | SC-035 |
| `UI::PresentationEditor` | `rebind(rows)`: binds the open editor again with another row table | SC-002 |
| `UI::PresentationMenus` | `storedSession_` | SC-009, the stale identifier |

The menu theme needs no friend: `makeMenuTheme` (§3.9) is a free function that SC-041 calls directly.

### 3.8 `ui/presentation_bindings.{h,cpp}`

```cpp
struct BoundView { VSTGUI::CView* view = nullptr; VSTGUI::CRect designRect; };   // rect of the row, not of the strip
class PresentationBindings {
public:
    /// Product code passes no rows. A test passes a copy with one wrong key (§3.7). `rows` is read here and not kept.
    static PresentationBindings bind(VSTGUI::CFrame& frame,
                                     std::span<const PresentationRow> rows = presentationRows());
    [[nodiscard]] const BoundView* find(std::size_t row) const noexcept;         // nullptr = view_not_bound
    [[nodiscard]] std::vector<std::size_t> unboundRows() const;                  // row indexes, for the tests
};
```

- One recursive walk of the live tree in `didOpen`. It carries the offset and the nearest `uidesc-label` itself, so it
  also works on a headless tree, whose views have no parent. It does not enter the `PresetBrowserView`.
- What it reads is on the views already: VSTGUI's view creator stores the tooltip, the custom view name and the
  `uidesc-label` as view attributes (`VSTGUI/uidescription/viewcreator/viewcreator.cpp:149-174`), for custom views too
  (`uidescription.cpp:682-688`), and the panel gives session controls their tags.
- Classes are tested from the most derived down, because `COptionMenu`, `CTextLabel` and `CTextEdit` derive from
  `CParamDisplay`, `OffsetRingKnob` from `ArcKnob`, and the zoom control from `CSegmentButton`.
- A row binds only when exactly one view matches. No match or two matches leave it unbound; nothing crashes (FR-018).
- Design coordinates are the coordinates inside the frame's transform, so zoom and content scale do not enter. The tree
  is a fixed 960 × 600 template whose views are shown and hidden but never resized.

### 3.9 `ui/presentation_menus.{h,cpp}`

```cpp
/// FR-059: every colour field and the font, read from the editor's description. Pure; SC-041 compares its result.
[[nodiscard]] VSTGUI::GenericOptionMenuTheme makeMenuTheme(const VSTGUI::IUIDescription& description);

enum class MenuCloseResult : std::uint8_t { NothingOpen, Closed, NotClosed };
class PresentationMenus final : public VSTGUI::OptionMenuListenerAdapter {
public:
    PresentationMenus(VSTGUI::CFrame& frame, std::function<void()> closeOtherPopup);
    ~PresentationMenus();                                   // unregisters from every menu
    void addMenu(std::size_t row, VSTGUI::COptionMenu& menu);
    /// setupGenericOptionMenu(true, &theme) with makeMenuTheme's result; no platform frame = no call.
    void installTheme(const VSTGUI::IUIDescription& description);
    [[nodiscard]] bool open(std::size_t row);               // false = popup_not_shown
    MenuCloseResult close();
    [[nodiscard]] int openRow() const noexcept;             // -1 = none
    [[nodiscard]] bool fullyDrawn() const;
private:
    friend struct ::Profundum::PresentationTestAccess;
    VSTGUI::Optional<VSTGUI::ModalViewSessionID> storedSession_;
    // ...
};
```

**Open.** Needs a frame and a platform frame; `COptionMenu::popup` uses the latter unchecked
(`VSTGUI/lib/controls/coptionmenu.cpp:540`). It remembers `frame.getModalView()`, calls `popup(callback)` and succeeds
only if the modal view is a new one. The callback is passed for the lint `lint-option-menu-popup.js`; the pick itself is
the menu's ordinary edit.

If there is a modal view already and `openRow()` is -1, that view is not one of the 13 menus; it is the SDK's right-click
menu. `open` first calls `removeAllAnimations()` on it, so a dismissal or pick that is still fading ends now. Without
that, its done function would run while the new session is on top; `endModalViewSession` then refuses
(`cframe.cpp:1072-1077`) and an invisible modal container would stay in the frame. A right-click menu that is simply open
stays below the new menu and is modal again when that one closes.

**The session identifier.** `onOptionMenuPrePopup` runs before the generic menu is created (`coptionmenu.cpp:532-540`).
There the listener (a) closes another open popup, (b) begins and ends an empty modal session and stores its identifier
plus one, because `CFrame` numbers sessions with a counter (`cframe.cpp:1062`) and the menu's constructor begins the next
one. The menu's own constructor does the same mouse and focus clean-up a moment later, so this adds no new effect.
`onOptionMenuPostPopup` marks the menu closed. `onOptionMenuSetPopupResult` returns `selectedIndex < 0`.

**Close.**
0. `openRow() < 0`: return `NothingOpen` before anything is touched. The frame's modal view may be the right-click menu,
   which this class never closes.
1. Keep the modal container alive in a `SharedPointer`. None: `NothingOpen`.
2. `container->removeAllAnimations()`. A pick or dismissal that is still fading finishes now, with its one edit, because
   removed animations still call their done function (`animator.cpp:317-333`).
3. If the menu reported itself closed, return `Closed`.
4. `frame.endModalViewSession(*storedSession_)`. `false` means the identifier is not the topmost session's
   (`cframe.cpp:1072-1088`): return `NotClosed`.
5. Return `Closed` only if the container is no longer the modal view and the menu reported itself closed.

It is never called from a completion callback or from inside an animation: the callers are the tick, the pre-popup hook,
`presetBrowserOpening`, `editorClosing` and `stop`.

**Fully drawn** means: the container's first child has alpha 1 and the container itself still has alpha 1. The fade-in
runs on the child (`genericoptionmenu.cpp:545-554`), a dismissal fades the container (:615-643), so a menu that is on
its way out never counts as drawn.

**Theme** (PD15). Every colour field of `GenericOptionMenuTheme` (`genericoptionmenu.h:20-32`):

| Field | Editor colour |
|---|---|
| `backgroundColor` | `panel` |
| `textColor` | `text` |
| `selectedBackgroundColor`, `disabledTextColor`, `titleTextColor`, `separatorColor` | `accent` |
| `selectedTextColor` | `panel` (dark on the accent row, easier to read than `text` on `accent`) |
| `font` | `label-font` |

`inset` and `menuAnimationTime` keep VSTGUI's values. The colours come from the editor's `IUIDescription`
(`vst3editor.h:135`), as `harmonic_bar_view.cpp:191` reads them. If one is missing, the menu keeps VSTGUI's value and
SC-041 is red.

`setupGenericOptionMenu` applies to the whole frame, so the SDK's right-click menu also becomes an in-frame menu in the
ON build. That is a third behaviour that differs from the published plugin (PD16). It is not one of the 13 menus: it has no
element, is not reported and is not closed by the API. When the editor closes, `CFrame` ends its session itself
(`cframe.cpp:188-192`). SC-016 covers it.

### 3.10 `ui/presentation_overlays.{h,cpp}`

```cpp
class PresentationHighlightView final : public VSTGUI::CView {   // outline only
public: PresentationHighlightView(const VSTGUI::CRect& designRect);
private: void draw(VSTGUI::CDrawContext* context) override; };

struct TooltipLook { VSTGUI::CColor panel, text, accent; VSTGUI::SharedPointer<VSTGUI::CFontDesc> font; };
struct TooltipLayout { VSTGUI::CRect rect; std::vector<std::string> lines; };
[[nodiscard]] TooltipLayout layoutTooltip(const std::string& text, const VSTGUI::CRect& element,
                                          const VSTGUI::CRect& area, const TooltipLook& look);
class PresentationTooltipView final : public VSTGUI::CView { /* lines, look; setLayout(TooltipLayout) */ };
```

- Highlight: `#40E0FF`, line width 2, rectangle inset by 1 so that the line lies inside the element, `kAliasing`. The view
  rectangle is the element's rectangle. `setMouseEnabled(false)` keeps hit tests on the control below.
- Tooltip: padding 6, frame 1, text wrapped so that the whole box is at most 320 wide, using the font painter's string
  width and `wrapDescriptionLines` (`plugins/shared/src/ui/preset_description_layout.h:27`) with a line limit above what
  304 characters can need. Placement follows FR-030: 2 units below, left edges equal; above when it does not fit below;
  moved left only as far as the right edge requires.
- Order of the frame's children: template root, highlights, tooltip, preset browser, then a menu's modal container, which
  VSTGUI adds last. A highlight is added `before` the tooltip if one shows, otherwise `before` the preset browser; the
  tooltip `before` the preset browser (`CViewContainer::addView(view, before)`, `cviewcontainer.cpp:495-520`). The order
  in which things are shown therefore does not matter.
- `CFrame` keeps drawing overlays through its own transform, so zoom and content scale move them without code. Only the
  tooltip's clamping depends on `frameDesignRect`, which can shrink a little at a fractional scale because
  `requestResize` floors the size (`vst3editor.cpp:628-640`); `refresh()` lays it out again when that rectangle changes.

### 3.11 `ui/presentation_editor.{h,cpp}`

```cpp
class PresentationEditor {                                  // UI thread only; every change calls PresentationUiThreadCheck::note()
public:
    PresentationEditor(Controller& controller, VSTGUI::VST3Editor& editor);
    ~PresentationEditor();                                  // overlays off, listeners off, bindings forgotten
    void refresh();
    [[nodiscard]] PresentationViewState readState() const;  // from controller, menus and overlays
    [[nodiscard]] bool isBound(std::size_t row) const noexcept;
    void selectPageAndTab(int page, int tab);
    [[nodiscard]] bool openPopup(std::size_t row);
    MenuCloseResult closePopup();
    [[nodiscard]] bool openMenuFullyDrawn() const;
    void setHighlight(std::size_t row, HighlightMark mark); // None removes the overlay
    void showTooltip(std::size_t row);
    void hideTooltip();
private:
    friend struct ::Profundum::PresentationTestAccess;
    void rebind(std::span<const PresentationRow> rows);     // replaces the bindings; no product call
    // ...
};
```

`readState` asks the controller for page, tab and browser, the menus for the open row, and its own overlay list for the
rest. It never returns what was requested. For the preset browser `openPopup` runs `Controller::openPresetBrowser` and
`closePopup` runs `Controller::closePresetBrowser`; both complete in the same tick, because the browser has no fade
(`preset_browser_view.cpp:88-136`).

### 3.12 Changed files outside the new modules

| File | Change |
|---|---|
| `plugins/profundum/CMakeLists.txt`, `tests/CMakeLists.txt` | §8 |
| `plugins/profundum/tests/unit/controller/editor_layout_test.cpp` | the reopen block of `Profundum_Editor_PageSwitch` gets an ON expectation (MAIN and SECTIONS) under `#if KRATE_PRESENTATION_API`; the OFF assertions stay word for word |
| `apps/krate-demo/fixture-plugin/tests/fixture_bundle_test.cpp` | `KrateDemoFixture_ProfundumNotSupported` (:255) is replaced by `KrateDemoFixture_ProfundumThroughBundle`, tags `[.][krate-demo-profundum]`; the path guard and the reference-count check stay |
| `.github/workflows/demo-ci.yml` | §8.4 |
| `plugins/profundum/CLAUDE.md` | the section of FR-050 |
| `specs/krate-demo/contracts/presentation-api.md` | the "Proved by" rows and the sentence on 128 tooltips (FR-047) |
| `specs/krate-demo-phase11/evidence/identifier-review.md` | new: the review record of FR-055 (§4) |
| `specs/krate-demo-phase11/evidence/test-profile.mjs` | new: the redirected, seeded profile for every run that opens an editor (§6 item 2) |
| `apps/krate-demo/probes/driver/launch-env.mjs` (:55), `probe-driver.mjs` (:502), `launch-env.test.mjs` | `makeLaunchEnv` and `launchSpike` take an optional `seedFiles: [{relativePath, content}]`, written into the redirected `APPDATA` before the spike starts; lane W11 needs it for `ui_state.json`. Default: none, so Phase 1's and Phase 3's scripts behave as before. A path that is absolute or leaves the folder is refused |
| `specs/krate-demo-phase11/spec.md` | T001 writes three refinements into the spec, so that the requirement rows and not only this plan hold them: the working gate command; the right-click menu as the third ON-only behaviour (Overview, FR-050); in FR-057, that an `open` which shares its menu with another operation ends `cancelled`, `superseded` when that operation's cancel or timeout closes the menu |

The section that FR-050 adds to `plugins/profundum/CLAUDE.md` names all three ON-only editor behaviours.

### 3.13 Requests, responses and events

This phase adds **no JSON-RPC method** and no message to the host protocol; Phase 12 does. The documents that cross
`IPresentationTransport` are those of contract v1. Three examples with Profundum's names:

```json
{"elementId": "page.modulation", "action": "select", "schemaRevision": 1, "timeoutMs": 2000}
{"apiVersion": {"major": 1, "minor": 0}, "operationId": 7, "status": "accepted"}
{"type": "selected_tab_changed", "sequence": 41, "elementId": "page.modulation",
 "state": {"selected": true, "visible": true, "available": true}, "operationId": 7}
```

Lane W11 reaches the plugin through the Phase 1 spike's existing methods `presentation_supported` (runs on the host's
main loop, `apps/krate-demo/probes/host-spike/src/presentation_methods.cpp:257`) and `presentation_call` (runs on the
RPC thread, :280), and its notification `presentation_events`.

### 3.14 Error model

| Layer | Failure | Answer |
|---|---|---|
| Transport | before `initialize`, after `terminate` | `kNotInitialized`, stream untouched |
| Transport | null or unknown name, bad stream | `kInvalidArgument` (`presentation_transport.h:40-44`), from the shared adapter |
| Contract, at the request | eight steps of §3.5 | an error document with `kResultOk`; for mutating requests also a record and one terminal event, which waits for the next tick or, without an editor, for the next editor (§3.4) |
| Contract, while running | `view_not_bound`, `popup_not_shown`, `popup_not_closed`, `closed_by_user`, `too_many_highlights` | `failed`, `action_execution_failed` with that reason |
| Outcome | timeout; cancel, `superseded`, `editor_closed` | `operation_timeout`; `operation_cancelled` |
| Coding error | a view change off the UI thread | counted, and an assertion in a debug build |

---

## 4. Contracts

| Schema | Version | Change | Version checked when read |
|---|---|---|---|
| Presentation wire and C++ types | 1.0 | none; `v1.lock.json` has no diff | `negotiate_presentation_version` (SC-001); the interface identifiers |
| Profundum's element list | `schemaRevision` 1, `schemaGeneration` 1 | new | request guards (SC-004); later Phase 12 |
| Sidecar `plugins/profundum/demo/metadata.json` | `schemaVersion` 1 | none | the SC-003 test refuses another `schemaVersion` before it compares anything |
| Demo-file schema | unchanged | none | no `FORMAT.md` edit and no example to re-validate |

No JSON Schema fragment is added or edited. The element list is data inside the existing `get-presentation-schema`
response.

**The listing** `plugins/profundum/tests/data/presentation-schema.r1.txt` (FR-017), UTF-8, LF:

```
schemaRevision 1
[the_mass.core_depth]
type control
label Depth
parent section.the_mass
actions highlight clear_highlight
related core.depth
default -
description <text>
```

One block per element in schema order. The reader accepts CRLF, so a checkout setting cannot turn the test red. During
Phase 11 the file may change with revision 1; from the closing commit on it may not (SC-004, SC-030).

**The review comes before the listing** (FR-055). The order of the tasks is fixed:

1. The row table is complete, and SC-002, SC-003 and SC-036 are green.
2. An agent that did not write the table reviews all 275 identifiers. For each of the eight lines of the contract's
   "Review checklist" (`presentation-api.md:804-824`) and for the area prefix of DS13 it writes a verdict with its reason
   into `evidence/identifier-review.md`, together with the list of the identifiers.
3. A name that fails is changed in the table; step 1 is repeated and the review is updated.
4. Only when every verdict is "passed" is `presentation-schema.r1.txt` generated from the built schema and SC-004 written
   against it. The main loop commits the listing together with the review or after it, never before.

A later change of an identifier during Phase 11 goes through steps 2 to 4 again; SC-030 is red while the review and the
listing name different identifiers.

---

## 5. Dependencies

Nothing is added: no npm package, no CMake dependency, no external tool. No model SDK, speech SDK or MCP library.

| Dependency | Version | Used for | Verified against |
|---|---|---|---|
| VST3 SDK, VSTGUI | vendored `extern/vst3sdk` | everything native | the `file:line` references of this plan |
| nlohmann/json | v3.12.0 (`CMakeLists.txt:569-571`) | the shared codec (already linked there); the new tests read the sidecar and documents with it | the repository pin |
| Catch2 | repository pin | tests | existing tests |
| Node.js | v24.23.0 local, 24 in CI (`demo-ci.yml:60`) | lane scripts, the source checks; built-in modules only | installed version, workflow |
| FFmpeg | 9.1 (gyan.dev full build, installed) | lane W11 capture with `ddagrab`; decoding PNGs in lane U11 | P1-15 in `specs/krate-demo/probes/results.md`; Phase 3's lane W checks `ffmpeg -h filter=ddagrab` before it starts; https://ffmpeg.org/ffmpeg-filters.html#ddagrab |
| pluginval | `tools/pluginval.exe` | lanes B11, U11 | repository tool |

---

## 6. Safety

1. **Loading.** Gate tests build the controller in process. Only `KrateDemoFixture_ProfundumThroughBundle` and the lanes
   load a bundle, by explicit path in `build/krate-demo-probes/VST3/Release/` or, in lane U11, in the OFF tree.
2. **Settings, inside a presentation case.** `PresentationSession` (§7.1) is the only presentation test code that creates
   a controller or an editor. Its member order makes the redirect of `APPDATA` outlive the controller. It writes a fresh
   `last_check_epoch` before `initialize`, because the update checker reads its state there (`controller.cpp:117`), so `didOpen` starts no check. The zoom store
   is in memory (`SharedInMemoryZoomStore`). User and factory preset directories are temporary
   (`Controller::replacePresetManagerForTest`, `controller.h:304`).

   **Settings, around every run.** The gates and lanes also run Profundum's existing editor cases, the screenshot case and
   pluginval. These redirect nothing: `didOpen` starts an update check (`controller.cpp:922-925`), which contacts the
   server and rewrites `update_state.json` (`update_checker.cpp:180-196`), and the preset browser reads and creates the
   user's preset folder (`preset_paths.cpp:12-14`, `preset_manager.cpp:597-604`). So **every process of this phase that
   runs `profundum_tests` or loads Profundum's bundle starts with a profile of its own** (PD18), made by
   `evidence/test-profile.mjs`:
   - a fresh directory under `F:/tmp/krate-demo-phase11/` becomes `APPDATA`, `LOCALAPPDATA` and `USERPROFILE` (each name
     in any letter case replaced once);
   - `Krate Audio/Profundum/update_state.json` in it is written with `last_check_epoch` = now, by the existing
     `seedUpdateState` (`launch-env.mjs:78`), so the 24 h cooldown is running and no check starts;
   - afterwards the seed must be byte-equal. If not, the run is red whatever the tests said. Then the directory is removed.

   Gates use its command line, `node specs/krate-demo-phase11/evidence/test-profile.mjs <command> ...`, which passes the
   child's output and exit code through. It prints a line of its own only when the seed changed
   (`GATE RED settings: ...`, exit 1), so `run-gate.js`'s verdict stays the last line. Lanes B11, S11 and U11 use its
   functions, re-exported by `lane-common.mjs`, and store the seed comparison in `result.json`. Lane W11 does the same
   through `launchSpike` (§10), and CI in its step (§8.4). Builds keep the normal environment. No existing test and no
   assertion changes for this.
3. **Written files.** Tests: a temporary directory. Lanes: `F:/tmp/krate-demo-phase11/` and
   `specs/krate-demo-phase11/evidence/records/`. `gen-screenshots.js` always runs with `--out`; without it the tool
   rewrites `plugins/profundum/images/`.
4. **Never-shown window.** The test's parent window has no `WS_VISIBLE`, is never passed to `ShowWindow` and sits at
   -32000, -32000. The user's pointer cannot be over it, and no result reads the pointer. VSTGUI does read the real mouse
   buttons when it creates a menu (`win32frame.cpp:526-540`); a held button can only pre-select a row, and the tests
   choose their row explicitly.
5. **Processes.** Gates start no host process. Lane W11 stops the spike through its own stop sequence, with the Phase 1
   kill as fallback. No note is played by a lane. SC-020 releases its notes before it stops its render loop.
6. **Never in a test:** operating-system input, a posted window message, a shown window, the network, ProgramData, a
   system plug-in folder, a bundle build by an agent.

---

## 7. Test plan

### 7.1 Files

All under `plugins/profundum/tests/unit/presentation/`, namespace `ProfundumPluginTest`, executable `profundum_tests`,
compiled only when the option is ON. **No new C++ executable:** `profundum_tests` already has its one allocation-override
file and already pins the SIMD dispatch in `test_main.cpp`.

The gate command for these cases, which replaces the one in the spec (§0):

```bash
node specs/krate-demo-phase11/evidence/test-profile.mjs node tools/run-gate.js --bin build/krate-demo-probes/bin/Release \
  --share 4 --filter '[presentation]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' profundum_tests
```

With committed work `--base <phase base>` is added, because the default scope starts at HEAD.

| File | Content |
|---|---|
| `presentation_test_window.{h,cpp}` | `NeverShownParentWindow`, `pumpUntil(predicate, 10 s)`. The only file that includes `windows.h` |
| `presentation_session.{h,cpp}` | `PresentationSession`: settings redirect, seed, temporary presets, controller, recording component handler and event receiver, editor on the parent window with `StubPlugFrame` (`tests/test_helpers/editor_zoom_probe.h`), zoom and content scale, transport calls, `drain()`, `reinitialize()` (terminate and initialize the same controller, with the temporary presets again). **Its destructor makes the SC-037 check**, so no case can leave it out: it closes the editor, releases the controller (which joins the update thread), compares the seed and the folder, reports with `CHECK`, which does not throw, and only then lets the redirect remove the folder |
| `presentation_test_access.{h,cpp}` | `PresentationTestAccess`, exactly the seams of the table in §3.7. The records after `terminate` come from `onOperationEnded`, which the session installs before `initialize` and which writes into a list that the session owns |
| `presentation_oracle.{h,cpp}` | expected rectangles, state and events, computed from the live views, never from the code under test |
| `presentation_conformance_checks.{h,cpp}` | the six checks below against `ConformanceHooks`; includes no Profundum header (FR-051) |
| `*_test.cpp` | the cases of §7.2 |

```cpp
struct ConformanceHooks {
    std::function<void()> openEditor, closeEditor, drain;
    std::function<Presentation::IPresentationTransport*()> transport;
    std::function<Presentation::PresentationState()> readViews;   // the oracle
    std::function<std::vector<Presentation::PresentationEvent>()> takeEvents;   // received since the last call
    std::vector<std::string> forbiddenText;                       // names that must never appear in a document
};
```

**The conformance checks** (FR-051, the first version of the probe). Each is a free function
`void check...(const ConformanceHooks&)` that asserts with Catch2. It finds the elements it needs (a control, a hidden
element, a popup) in the schema and state that the plugin returns, so it names no Profundum element. The Profundum cases
call them and add what only Profundum can state.

| Check | What it proves | Called by |
|---|---|---|
| `checkDiscovery` | version 1.0 agreed and a range without major 1 refused; capabilities and schema pass the contract's validators; two schema calls are equal | SC-001 |
| `checkErrors` | `unknown_element`, `unsupported_action`, `editor_unavailable`, `element_unavailable` and the seven precedence pairs; state unchanged after each | SC-005 |
| `checkBounds` | the whole bounds table of SC-032, inside and outside; every document searched for `forbiddenText` | SC-032 |
| `checkStateEqualsViews` | the reported state equals `readViews`, after each action that the schema offers on one element per type | SC-012 |
| `checkEventRules` | the contract's emission rules over the events of such a run: state events first, one terminal event per operation, rising sequence numbers, nothing after a no-op but the terminal event | SC-012 |
| `checkLifecycle` | before, during and after an editor: the five editor operations refused or answered; the default state after reopening; the record of a closed editor's operation readable | SC-015 |

SC-030 fails when a check is declared and no case calls it (§7.3).

`drain()` pumps the thread's messages until the service's tick counter has risen by one. A 10 s limit stops a hang and
is not a measured bar, so **no case is tagged `[wallclock]`, and none is `[long]`**. Fades run in real time (120 ms in,
240 ms out). A case that takes more than 15 s in its first run is split into cases that carry the SC name plus a suffix
(for example `Profundum_PresentationTooltips_Scale125`); it is never moved to `[long]`.

### 7.2 Cases

Tags `[profundum][presentation]`; SC-015 to SC-017 also `[lifecycle]`. Lane: native, unless stated. Requests go through the
real transport.

| SC / FR | Case | File | Assertion strategy |
|---|---|---|---|
| SC-009 (FR-025, 027) **first** | `Profundum_PresentationOptionMenus` | `presentation_menus_test.cpp` | 13 menus: `pending` while alpha < 1, then `completed`; inside the frame at zoom 100 / 200 with scale 1 / 2; closed by the API with the view gone; second popup closes the first; 0 edits; a stale `storedSession_` gives `popup_not_closed` |
| SC-034 (FR-025, 043) **first** | `Profundum_PresentationMenuPicks` | same | pick with `CDataBrowser::setSelectedRow` and a Return key event through `dispatchEvent`, dismiss with Escape; one edit triple with the row's value; the five "followed at once" causes run without a pump in between |
| SC-001 (FR-007 to 010) | `Profundum_PresentationDiscovery` | `presentation_schema_test.cpp` | `checkDiscovery`; the capability report field by field; same answers without an editor |
| SC-002 (FR-011 to 016, 018) | `Profundum_PresentationSchemaMatchesEditor` | same | both directions over the live tree. Seeded: `rebind` with a copy of the table in which one key is wrong leaves exactly that row unbound, and an action on it answers `view_not_bound`; a copy without one row makes the reverse check fail |
| SC-003 (FR-013, 016) | `Profundum_PresentationRelatedParameters` | same | against the sidecar, `schemaVersion` first; seeded one-character differences |
| SC-004 (FR-017, 033) | `Profundum_PresentationSchemaRevision` | same | listing equality, file set `r1`..`rN`; seeded missing and surplus file |
| SC-036 (FR-016) | `Profundum_PresentationElementText` | same | bounds and forbidden-text search over 275 elements; one seeded hit per rule |
| SC-005 (FR-029, 032 to 034) | `Profundum_PresentationErrors` | `presentation_errors_test.cpp` | `checkErrors`; the spec's code table and all seven precedence pairs with the spec's own elements, each with its control request; state unchanged after each |
| SC-032 (FR-053) | `Profundum_PresentationBounds` | same | `checkBounds`, with the tag numbers, class names and labels of SC-032 as `forbiddenText`; the three titles that SC-032 exempts in the schema document as `forbiddenOutsideSchema` |
| SC-006 (FR-020, 023, 024) | `Profundum_PresentationTabSelection` | `presentation_tabs_test.cpp` | six combinations; four departures by host and by user; exact event order |
| SC-007 (FR-028) | `Profundum_PresentationHighlightRects` | `presentation_highlight_test.cpp` | 147 elements in groups of 8; each group stays shown through 5 zoom steps × 3 scales, so "follows without a new request" is what is measured; 0.01 units, 0.05 px |
| SC-008 (FR-029) | `Profundum_PresentationHighlightLifecycle` | same | test clock; overlay count in the frame |
| SC-033 (FR-028) | `Profundum_PresentationHighlightPixels` | same | two offscreen renders compared with the spec's tolerances, never a digest |
| SC-010 (FR-026) | `Profundum_PresentationPresetBrowser` | `presentation_popup_test.cpp` | API and own controls; directory listing before and after |
| SC-039 (FR-057) | `Profundum_PresentationSupersededOpen` | same | each later request in the first drain, one terminal event each. Exact order (PD7): state events of the later operation, then the first operation's `cancelled` / `superseded`, then the later operation's terminal event. The same menu opened twice while it fades in (PD8): both end `completed` in the same tick, with one state event for the open. Then with two owners: one is cancelled, and in another run one reaches its `timeoutMs`; the menu closes, the other owner ends `cancelled` / `superseded`, no menu is left |
| SC-040 (FR-058) | `Profundum_PresentationOpenTimeoutCancel` | same | order: state event with `operationId`, then the terminal event |
| SC-011 (FR-015, 030) | `Profundum_PresentationTooltips` | `presentation_tooltip_test.cpp` | 128 texts and placements; both "below" and "above" occur; child order in the frame for both show orders |
| SC-041 (FR-059) | `Profundum_PresentationLook` | same | `makeMenuTheme`: all seven colour fields and the font, one by one, against the editor description. Offscreen render: the open menu's background and its selected row show that this theme is the installed one; tooltip pixels; within 8 of 255 |
| SC-012 (FR-019, 021, 036, 037) | `Profundum_PresentationStateAndEvents` | `presentation_state_test.cpp` | `checkStateEqualsViews`, `checkEventRules`; scripted sequence; reported state equals the oracle; exact event list |
| SC-013 (FR-022, 031) | `Profundum_PresentationResetAndRestore` | same | 23 start states; six restores in the same and in a new editor |
| SC-014 (FR-035) | `Profundum_PresentationOperations` | same | the 257th operation, 256 records, identifiers that rise over two editors and over `reinitialize()` (PD14). Waiting events (PD17): 300 mutating requests without an editor each fail in their response; the first tick of the next editor sends all 300 terminal events, in order, before any other event; after `terminate` none is sent |
| SC-031 (FR-034) | `Profundum_PresentationSetState` | same | one section per rule, every result compared |
| SC-035 (FR-054) | `Profundum_PresentationSchemaChanged` | same | `raiseSchemaGeneration` through the test access; the raw event document. That no product code calls it: source check in SC-030 |
| SC-015 (FR-042, 044, 045, 052) | `Profundum_PresentationLifecycle` | `presentation_lifecycle_test.cpp` | `checkLifecycle`; the five-point table; both `terminate` paths. After `terminate` with the editor open, `onOperationEnded` has reported the open operation exactly once, `cancelled` / `operation_cancelled` / `editor_closed`. An operation that is dropped without being resolved is therefore red |
| SC-016 (FR-042, 043) | `Profundum_PresentationMenuOpenAtClose` | same | no crash, 0 edits. A section with a menu that is not an element, shown with `COptionMenu::popup(frame, where, callback)` as the SDK shows its right-click menu (`vst3editor.cpp:967`): a page select and a reset succeed without `popup_not_closed` and leave it open; an API `open` and `close` work above it, also when its own dismissal is still fading, and no modal view is left afterwards; the editor closes while it shows |
| SC-017 (FR-046) | `Profundum_PresentationDestroyDuringRequests` | same | 200 rounds, then 50 with one call held in the test's own response stream |
| SC-038 (DS5) | `Profundum_PresentationHeadlessEditor` | same | the session's headless mode uses the existing `HeadlessEditor`; `popup_not_shown` |
| SC-037 (FR-056) | `Profundum_PresentationSessionIsolation`, and the session's destructor in every case | same | seed byte-equal, no other file. The comparison is a pure function that the destructor calls; the case calls it on a changed seed and on an extra file, and both are reported |
| SC-019 (FR-004, 041) | `Profundum_PresentationChangesNoParameter` | `presentation_threads_test.cpp` | all parameters and state bytes before and after a full sweep |
| SC-020 (FR-038 to 040) | `Profundum_PresentationThreads` | same | 1,000 operations beside a `process()` loop; both counters 0; seeded negatives. No presentation header in the processor: source check in SC-030 |
| SC-021 (FR-041) | `Profundum_PresentationWithAutomation` | same | 20 parameters, each bound view's value |

### 7.3 Proofs that are not presentation cases

| SC | Lane | How |
|---|---|---|
| SC-018 | native, agent, alone | `specs/krate-demo-phase11/evidence/asan-lifecycle.mjs`, copied from Phase 3's: configures `build-asan` ON with installs OFF, builds `profundum_tests` in Release `/Zi` with `-m:2` and `_CL_=/MP6`, runs `[presentation][lifecycle]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]` through `run-gate.js --share 4` with a test profile (§6 item 2), needs 0 `ERROR: AddressSanitizer` lines and the expected case count |
| SC-022 | native | the spec's command in both trees, started through `test-profile.mjs` (§6 item 2); with committed work `--base <phase base>` is added, because the default scope starts at HEAD |
| SC-023 | native | the hidden fingerprint case by name in each tree, through `test-profile.mjs`, with `BLOCK_RATE_FINGERPRINT_DIR` set to two scratch folders, then the compare script |
| SC-024 | tooling | the seven lints and the `git diff` list, against the phase base |
| SC-025 | tooling | `check-build-warnings.js` on both logs; `./tools/run-clang-tidy.ps1 -Target profundum -BuildDir build/windows-ninja -Jobs 4`, then the same with `-Target krate-demo`, because `fixture_bundle_test.cpp` changes and belongs to that target (`run-clang-tidy.ps1:308-314`). With committed work both get `-Base <phase base>`. The tree is reconfigured first, so that the new files are in its compile database |
| SC-026 (FR-005, FR-048), SC-027 (FR-001, FR-002), SC-028 (FR-023 to FR-030) | lanes B11, U11 and W11 respectively | §10 |
| SC-029 | CI | §8.4 |
| SC-030 | orchestrator (`node --test`) | `specs/krate-demo-phase11/evidence/phase11-sources.test.mjs`: one test per rule of the spec's list and of the list below, each with a seeded negative on in-memory text |

Rules of `phase11-sources.test.mjs` beyond SC-030's own list:

1. No file under `plugins/profundum/src/processor/` includes a header whose path contains `presentation` (SC-020). The guard
   lint cannot see this: it matches only the token `KRATE_PRESENTATION_API`
   (`tools/lint-presentation-api-guard.js:29-44`).
2. `raiseSchemaGeneration` appears under `plugins/profundum/src` only as its one declaration and its one definition, and is
   called only under `plugins/profundum/tests` (SC-035). The same rule holds for `PresentationEditor::rebind`.
3. Every `check...` function declared in `presentation_conformance_checks.h` is called inside a `TEST_CASE` of a file that
   `plugins/profundum/tests/CMakeLists.txt` lists, and the header declares at least the six of §7.1 (FR-051).

### 7.4 Failing test first

1. The seams of the first code task are small: the never-shown window, a session without a provider, and `PresentationMenus`.
   SC-009 and SC-034 are written first in a reduced form (one menu: open, fully drawn, close, pick, dismiss) and must be
   red against a `close()` that does nothing.
2. Every later module starts with its case from §7.2, red for the reason the case names.
3. `Profundum_Editor_PageSwitch` in the ON tree is red until DS7 is in `willClose`, and must stay green in the OFF tree.

### 7.5 Which FR has no case of its own

FR-001, FR-002, FR-005 and FR-006 are proved by SC-024, SC-026, SC-027 and SC-030; FR-003 by SC-030; FR-047 to FR-050 by
SC-026, SC-029 and SC-030. FR-051 is proved by the cases that call the conformance checks (§7.1) and by rule 3 of §7.3.
FR-055 is work, not code: the review steps of §4 produce the record, and SC-030 checks that it is complete and covers
exactly the committed listing.

---

## 8. Build integration

### 8.1 CMake

`plugins/profundum/CMakeLists.txt`, after the `krate_plugin_core(profundum_core ...)` call (:23-82):

```cmake
# Krate Demo (user ruling R-OPT): the Presentation API, Windows presentation builds only.
if(KRATE_PRESENTATION_API)
    target_sources(profundum_core PRIVATE src/controller/presentation_schema.cpp ...)
    target_link_libraries(profundum_core PUBLIC krate_presentation_vst3)   # PUBLIC: controller.h's layout depends on it
endif()
```

`plugins/profundum/tests/CMakeLists.txt`, **before** `krate_test_pch` and `krate_test_unity` (its last two lines):

```cmake
if(KRATE_PRESENTATION_API)
    target_sources(profundum_tests PRIVATE unit/presentation/... )
    target_link_libraries(profundum_tests PRIVATE nlohmann_json::nlohmann_json)
    target_compile_definitions(profundum_tests PRIVATE
        PROFUNDUM_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
        PROFUNDUM_DEMO_METADATA="${CMAKE_CURRENT_SOURCE_DIR}/../demo/metadata.json")
endif()
```

- The root `CMakeLists.txt` does not change: the option (:142-146) and the subdirectories it gates (`apps/krate-demo/`
  `fixture-plugin` and `host`, :687-690) exist since Phase 3. The fixture plugin still installs nowhere.
- Test files are wrapped with `tools/wrap-test-unity.js`; `presentation_test_window.cpp` is not, so the macros of
  `windows.h` never reach another file.
- There is no new target, so there is no install rule to think about.

### 8.2 Trees

| Tree | Option | Installs | Used for |
|---|---|---|---|
| `build/krate-demo-probes` | ON | OFF | gates, SC-022 ON half, lanes B11 and W11 |
| `build/windows-x64-release` | OFF, never ON | ON | SC-022 OFF half (target `profundum_tests` only), lanes S11 and U11 |
| `build/windows-ninja` | ON | OFF | clang-tidy |
| `build-asan` | ON | OFF | SC-018 |

Every build is capped: `-- -m:2 /nr:false`. One heavy job at a time.

### 8.3 Scripts and tools

- `package.json`: no change. The phase adds no TypeScript.
- `tools/affected-tests.js`, `tools/tidy-changed-files.js`, `tools/header-consumers.js` and both `run-clang-tidy` scripts:
  no change. They already cover `plugins/` and `apps/krate-demo/{fixture-plugin,host}`, and this phase adds no C++ under
  `apps/krate-demo/` (it edits one existing test file).
- Gate lanes: native (the command of §7.1 in the ON tree, plus the affected Profundum cases in both trees; every run
  of `profundum_tests` goes through `test-profile.mjs`),
  `krate_demo_fixture_tests` is built because one of its files changes (its changed case is hidden and runs in lane B11),
  tooling (§7.3). The orchestrator lane runs `node --test` on two files: `phase11-sources.test.mjs` and
  `apps/krate-demo/probes/driver/launch-env.test.mjs`, which gets cases for `seedFiles` (written before the spike
  starts, none by default, a path outside the folder refused).

### 8.4 CI, `.github/workflows/demo-ci.yml`, job `native-windows`

1. "Build native targets" (:272-281): add `profundum_tests`.
2. "Presentation bundle check positive control" (:293-300): loop over the fixture and `build/VST3/Release/Profundum.vst3`;
   each must give exit 1.
3. A new step "Run Profundum editor and presentation tests" after "Run native tests", with one `::notice` or `::error`:

   ```bash
   # env of the step: APPDATA: ${{ runner.temp }}/profundum-profile
   T='~[.]~[long]~[performance]~[perf]~[benchmark]~[!benchmark]'
   S="$APPDATA/Krate Audio/Profundum/update_state.json"
   mkdir -p "$APPDATA/Krate Audio/Profundum"
   printf '{"last_check_epoch":%s}' "$(date +%s)" > "$S"
   cp "$S" "$RUNNER_TEMP/update-seed.json"
   node tools/run-gate.js --bin build/bin --out build/gate-logs --scope all --filter "[presentation]$T,[ui]$T,[lifecycle]$T" profundum_tests  # gate-all-ok: CI, three tag groups
   cmp "$S" "$RUNNER_TEMP/update-seed.json"
   ```

   Both the gate and `cmp` must succeed. `run-gate.js` shards the cases, prints each failed assertion, and is red when the
   filter selects no case. `--out` is required: its Windows default is `f:/tmp/gate` (`tools/run-gate.js:115`), a drive the
   runner is not known to have.

   The exclusions stand in every alternative, because Catch2 binds them to their own comma-separated part. The whole suite
   keeps running OFF in `ci.yml`.

   They drop nothing FR-049 asks for: no `[ui]` or `[lifecycle]` case of the plugin carries `[long]`, `[perf]` or
   `[wallclock]` today (searched for this plan), and no presentation case will.

| SC | Job that proves it |
|---|---|
| SC-029, positive control and ON tests | `demo-ci.yml` `native-windows` |
| SC-029, no presentation code in the published bundle | `ci.yml` `build-windows` (absence check, about :756) |
| SC-022, OFF suite | `ci.yml` `test-windows`, as today |

Until the roadmap pull request runs, SC-029 is PENDING-CI.

---

## 9. Plugin-side changes

- **Profundum only.** Files: `src/controller/controller.{h,cpp}` (guarded additions), the new files of §2.1, two CMake
  files, tests, `CLAUDE.md`.
- **`editor.uidesc`: no change.** Every row can be found with today's labels, tags, custom view names and classes, so no
  XSLT transform is needed. If a build task finds one that cannot, it stops and reports.
- **No** parameter, state byte, preset, processor, engine or DSP change.
- **Lints that must stay green:** editor baseline, state paths, audio-thread allocations, process-allocation probe,
  block-rate probe, option-menu popup, presentation guard (SC-024).
- **Can the published look change?** No: with the option OFF the code is not compiled. The proof is lanes S11 and U11. With
  the option ON the look changes only while a menu, a tooltip or a highlight is shown.

---

## 10. Lanes that need the user or the main loop

No agent runs one. Each script writes `result.json` with HEAD, phase base and binary hashes, exits 0 (passed), 1 (a check
failed) or 2 (nothing started), and refuses on a busy machine. `lanes.md` holds an entry for each.
`evidence/lane-common.mjs` re-exports Phase 10's helpers and `test-profile.mjs`, and defines this phase's record folder,
phase base and `requireLaneB11ForHead`.

Every child process that opens Profundum's editor or loads its bundle runs with a test profile (§6 item 2): the bundle case,
pluginval, `gen-screenshots.js`, the spike; OFF and ON alike. `result.json` says for each whether the seed was unchanged; a
changed seed fails the lane. A build runs before, in the normal environment, because the OFF bundle build installs. For the same
reason `gen-screenshots.js` always gets `--no-build`: the lane has built `profundum_tests` itself.

| Lane | First | Script | What it does | Record |
|---|---|---|---|---|
| **S11** | before the first code change | `lane-s11-base-shots.mjs` | builds `profundum_tests` OFF; with a test profile runs `gen-screenshots.js profundum --no-build --out F:/tmp/krate-demo-phase11/base` | `records/lane-s11/`: a hash per image, equality with the committed image |
| **B11** | the phase committed; the script checks that both install switches are OFF | `lane-b11-build.mjs` | capped build of `Profundum`, `krate_demo_fixture_tests` and the spike; `check-presentation-absent.js` must exit 1; with a test profile each: the bundle case by name, and pluginval strictness 5 on the bundle by path | `records/lane-b11/` |
| **W11** | B11 passed for HEAD; unlocked desktop, notifications off, nobody at the mouse | `lane-w11-window.mjs` | the spike in window mode, two runs with seeded zoom 100 and 150 (profile set-up below); 14 frames each with `ddagrab`, cropped to the client area | `records/lane-w11/`: `result.json`, frames, `judgement.md` filled in by the main loop |
| **U11** | **the user unloads Profundum from every host.** This build installs into the system VST3 folder | `lane-u11-off.mjs` | capped build of `Profundum` and `profundum_tests` OFF and of `profundum_tests` ON; the absence check must exit 0; with a test profile each: pluginval strictness 5, and the screenshots of the OFF and the ON build into scratch folders; pixel compare of both with S11's base, difference 0 | `records/lane-u11/` |
| **CI** | the user opens the one roadmap pull request | none | §8.4 | job log lines in `compliance.md` |

- Order: S11, code, B11, W11, U11.
- W11 reuses `launchSpike`, `checkRemoved`, `measureWindow`, `regionOnMonitor` and `captureArgs` from
  `apps/krate-demo/probes/`, as `specs/krate-demo-phase3/evidence/lane-w-window.mjs:67-71` imports them. For each
  frame it waits for the operation's `completed` before it captures.
- **W11's profile.** `launchSpike` always makes a new, marked `APPDATA` (`launch-env.mjs:55-72`), and Phase 3's lane passes no
  seed, because the fixture has no update checker. W11 differs from it in three arguments, per run:
  - `seed: true`: `update_state.json` with `last_check_epoch` = now, so no check starts and no update banner shows;
  - `seedFiles` (new, §3.12): `Krate Audio/Profundum/ui_state.json` = `{"zoom_percent":100}` or `{"zoom_percent":150}`;
  - `baseEnv`: a copy of the environment whose `USERPROFILE` is a new directory under `F:/tmp/krate-demo-phase11/`, as the
    product host does (`apps/krate-demo/src/host/adapter.ts:97-107`). The preset browser then neither reads nor creates the
    user's preset folder, and no frame shows a preset of the user. The factory presets are read from ProgramData.

  The spike deletes its profile when it stops, so the seed is compared through the listing in its stop reply:
  `seedEvidence(...)` (`launch-env.mjs:145`) must say `equal: true`. The first check of a run is the window's size, which
  proves the seeded zoom.
- U11 decodes PNGs with FFmpeg to raw RGBA and compares them with `countDiff(a, b, undefined, 0)`
  (`apps/krate-demo/probes/analysis/image-pair.mjs:9`). It never writes under `plugins/profundum/images/`.
- Not needed: an authoring trial, voice files, the CPU lane, pluginval in a gate.

---

## 11. Risks

| # | Risk | Mitigation |
|---|---|---|
| R1 | DS6 fails when run: the identifier is not the next one, or ending the session loses the completion | first code task; the operation reports `popup_not_closed` instead of guessing; if the route is wrong, stop and report |
| R2 | DS12 fails: a never-shown window gives no usable frame, or its timers do not run | same task; stop and report |
| R3 | A VSTGUI update changes how sessions are numbered | checked at each close; SC-009 turns red with the update |
| R4 | A pick is lost or sent twice when a close arrives during the fade | step 2 of the close algorithm; SC-034 covers five causes for 13 menus |
| R5 | A tab change sends several hundred events in one tick | the contract requires them all; they are encoded on the UI thread only when something changes. SC-012 compares the full list. Phase 12 sizes the host's queue |
| R6 | The 10 ms tick costs UI time while nothing happens | it compares one 160-byte structure and builds nothing |
| R7 | ON and OFF see two layouts of `Controller` | the PUBLIC link; a missing definition does not compile in the tests, because they name the interface |
| R8 | Real fades make the menu and tooltip cases slow | shown groups stay up across scale changes; the 15 s rule of §7.1 |
| R9 | A held mouse button or the pointer changes a result | §6 item 4 |
| R10 | An editor change by someone else leaves the table behind | SC-002 in CI, and the rule in the plugin's `CLAUDE.md` |
| R11 | `terminate` waits for a host call that never returns | the only wait is for a call already inside the adapter, and no call inside it waits for the UI thread |
| R12 | The sidecar gets a non-ASCII character later | the text table is compared byte for byte with the sidecar's UTF-8 (SC-003) |
| R13 | A right-click menu and an API menu overlap, and one leaves an invisible modal view behind | `open` finishes a fading foreign menu first, `close` never touches one (§3.9); SC-016 |

---

## 12. Plan decisions and open questions

- **PD1.** One `PresentationService` owns all presentation objects. `controller.h` gains one member instead of six.
- **PD2.** Parameter titles and descriptions live once, in a table of 91 rows; the element rows refer to them by VST ID.
- **PD3.** The provider works on a compact state (§3.3) and builds contract documents on the calling thread.
- **PD4.** Admission, records and queue share one mutex. The fixture uses several; here one is enough.
- **PD5.** After a user's page change the clean-up events are described with the old page still selected, so FR-024's
  order holds for both causes.
- **PD6.** `cancel_operation` on a pending `open` returns `pending` with `alreadyTerminal: false`; the operation ends
  `cancelled` at the next tick, after the menu is closed. An operation still in the queue ends at once.
- **PD7.** A superseded `open` sends its terminal event after the state events of the later operation and before that
  operation's terminal event.
- **PD8.** A second `open` of a menu that is still fading in waits for the same fade. It does not supersede the first: FR-057
  names only the `open` of *another* popup. If one of the two is then cancelled or times out, FR-058 demands that the menu
  closes, so the other ends `cancelled`, `superseded`. For a timeout this widens FR-057, whose text speaks of a later
  request; T001 writes it into FR-057 (§3.12), and SC-039 tests both.
- **PD9.** Closing the editor sends no state event either. The host learns it from `get_lifecycle_status`.
- **PD10.** The ASan run uses Release with `/Zi`, for the reason in §0.
- **PD11.** CI runs the three tag groups in a step of their own instead of the whole suite a second time, through
  `run-gate.js`, which takes any filter and shards it.
- **PD12.** The parent window is far outside the desktop and never visible.
- **PD13.** The listing is a plain block format (§4), so a diff reads element by element.
- **PD14.** Operation identifiers continue if a host terminates and initialises the same controller again. The contract
  requires it: they rise over the whole plugin instance and are never reused ("Operation identifiers", FR-032). SC-014
  tests it.
- **PD15.** The theme's mapping is the table in §3.9. The selected row's text is `panel`.
- **PD16.** The SDK's right-click menu, which carries the editor's zoom menu, is drawn in the frame in the ON build too. It is
  the third ON-only editor behaviour, beside DS5 and DS7. VSTGUI has one theme per frame, so it cannot be left out. It has no
  element, and the API neither reports nor closes it. The plugin's `CLAUDE.md` and the spec name it (§3.12).
- **PD17.** Every terminal event that waits is sent, also when more than 256 operations end between two ticks (§3.4). The
  contract's rule 5 names no exception for them, and its limit of 256 is on the records only. The list grows by one
  identifier, status and error per ended request until the next tick. (Changed after the compliance review: the first
  version dropped an event together with its record.)
- **PD18.** Every run of `profundum_tests` and every load of the bundle gets a redirected, seeded profile from outside (§6 item
  2). The existing cases stay as they are.

**Open questions:** none.

---

## Review notes

Review round of 2026-12-25: every issue is applied, none is rejected. Three were solved in one particular way:
- **Identifiers across re-initialisation.** The review offered to drop PD14. It stays and is tested, because the contract
  demands it (FR-032).
- **`superseded` with two owners, and the third ON-only behaviour.** Both belong in the spec's rows. This revision changes
  only the plan, so T001 writes them there (§3.12).
- **An untracked menu.** Besides the early return of `close()`, `open()` finishes a right-click menu that is still fading.
  Otherwise that menu's session could never be ended (§3.9).
