# Implementation Plan: Krate Demo Phase 17: Shared Presentation SDK, Conformance Suite and Documentation

**Spec:** `specs/krate-demo-phase17/spec.md` (cited as "spec :n"; FR, SC, DS and Q numbers are its own)
**Date:** 2026-12-26, against `feat/krate-demo` at `65f795865`

## 0. How to read this plan

- `SH` = `plugins/shared/src/presentation`, `PR` = `plugins/profundum`, `SE` = `plugins/seraphis`, `FX` =
  `apps/krate-demo/fixture-plugin`, `EV` = `specs/krate-demo-phase17/evidence`, `H` = `SH/helper`.
- "Contract" = `specs/krate-demo/contracts/presentation-api.md`, version 1.0. Nothing here changes it.
- Signatures are the design. A name may change in the build only together with its users and this file.
- Trees: **ON** = `build/krate-demo-probes` (Release, option ON), **OFF** = `build/windows-x64-release`, **ASan** = `build-asan`.
- Windows only (user ruling 2026-12-15). No macOS, Linux or WSL work belongs to this phase.
- Plan decisions are `PD1`… in section 12.

### 0.1 What the main loop checks before it starts the build stage (FR-060, SC-037)

No file under `plugins/`, `dsp/`, `cmake/`, `extern/`, `apps/krate-demo/host/` and not the root `CMakeLists.txt` is touched before
all of this holds. Each answer is written into `EV/records/start.md`.

| # | Check | How |
|---|---|---|
| 1 | V16 passed | `specs/krate-demo-phase16/evidence/records/lane-v16-profundum/record.json` exists, and the lane's Status row in `specs/krate-demo-phase16/evidence/lanes.md` (:105-117) says passed. The voice files are AI-generated and come from the user |
| 2 | A16 passed | `node specs/krate-demo-phase16/evidence/acceptance.mjs specs/krate-demo-phase16/evidence/acceptance-profundum.json --judge` exits 0 with `lane-a16: PASS 25/25 checks` (`lanes.md:129-133`) |
| 3 | A16 ran on the present build | the commit in `records/lane-a16-profundum/result.json` and in B16's record; `git diff --name-only <that commit>..HEAD -- plugins dsp cmake extern apps/krate-demo/host CMakeLists.txt` is empty (B16's own validity rule, `lanes.md:60`) |
| 4 | U16 passed | `records/lane-u16-profundum/record.json` has `pass: true` with six times "yes" (`lanes.md:147-148`) |
| 5 | That work is committed | `git status --porcelain -- specs/krate-demo-phase16 specs/krate-demo` lists nothing the lanes wrote. Other uncommitted files are listed in `start.md` by name and stay untouched |
| 6 | The phase base | taken last: `git rev-parse HEAD`, written as the line `## Phase base: <40-hex>` |
| 7 | The base figures | section 7.6: slowest shard, case list, line counts, and the commit the three executables were built from. When that section says the user has to allow the run, the main loop asks here, together with the rest |

On 2026-12-26 V16, A16 and U16 are open, so the build stage cannot start yet. **If the user asks for it earlier,** `start.md`
records the request in the user's words, `EV/lanes.md` gets the row "B16 again before A16", and checks 1 to 4 are recorded as
open. An agent never decides this.

### 0.2 Spec text corrected in step G0

The review of this plan found places where the spec contradicts itself or the code. G0 changes these places in `spec.md`, before any
code, and nothing else in it. No threshold and no check is dropped.

| Place | New text | Reason |
|---|---|---|
| FR-009, second sentence (:214) | "A pure function checks a table; `shared_tests` and one case of each plugin call it. The probe does not: FR-019 forbids it the helper's headers." | PD10 |
| FR-012, last bullet (:256) | add: "and in Profundum also in `didOpen` and `willClose`, for rows 1 and 3 of FR-013 (plan, PD5)" | PD5 |
| FR-058, after "for each panel on its own" (:237) | add: "An element whose uncovered part is not one rectangle is not served: an action that needs it on the screen fails with `action_execution_failed`, `panel_shape_not_served`." | PD4 |
| SC-033 (:707) | the `test:host` command names `metadata-fixture.test.ts` only; add: "`presentation-fixture.test.ts` opens a real window, so the main loop runs it in lane W17." | that file's own header (`apps/krate-demo/tests/host-real/presentation-fixture.test.ts:4-7`, :24-27, :92) |
| Lanes: W17's row (:804) and "Order" (:827) | the row gains the fixture's window case; "the host cases of SC-033" becomes "`metadata-fixture.test.ts` of SC-033, which opens no editor" | the same |
| Safety, "Installing" (:856) | "Lanes A17 and B17 check both install switches first and refuse otherwise. `off-tree.mjs` builds test executables only and leaves the switches of the user's product tree as they are." | `build/windows-x64-release/CMakeCache.txt:1144, :1147` have both ON, which is the user's setting |
| Review note 7 (:968) | "… is covered by the host cases of SC-033 and, in a real window, by lane W17." | the same as SC-033 |

---

## 1. Summary

1. A new static library `krate_presentation_helper` (`H`, option ON only) takes over everything the two copies share. **Seraphis'
   copy is the base**, because Phase 13 repaired races there. Profundum's better parts are merged in (section 3.12).
2. A plugin keeps: its element table, its parameter texts, one adapter to its editor, and a service member in its controller.
3. `tests/test_helpers/presentation_conformance_probe.h` merges both copies of the conformance checks. Findings become values.
   `presentation_frame_walker.h` walks a live frame. Three registered cases call the complete function.
4. The fixture gets `main.header_section` and stays an independent implementation (DS2).
5. `tools/lint-plugin-presentation.js` with a list that only shrinks; a second rule in `tools/lint-demo-plugin-names.js`.
6. The implementer's guide, checked by a script against the code.
7. Proofs that nothing else moved, and three lanes: A17, B17, W17.

**Order of the build stage.** Each step ends with a green build and gate before the next begins.

| Step | Content | Why here |
|---|---|---|
| G0 | The spec text of section 0.2; `EV/test-profile.mjs`, `lane-common.mjs`, `start.md` with the base figures (7.6) | must exist at the phase base; no code |
| G1 | Profundum's session learns a second editor; the two cases of FR-016, seen red on the unmoved code | a repair needs its red test on the old code |
| G2 | The helper and `shared_tests` | new files; no plugin uses it yet |
| G3 | Seraphis onto the helper, then its old files deleted | smallest difference to the base copy |
| G4 | Profundum onto the helper, FR-016 green, then its old files deleted | the repairs arrive here |
| G5 | The fixture's section (red tests first), XSLT, snapshot | the probe needs the complete vocabulary |
| G6 | Probe and walker on the fixture with the seeded negatives | the independent implementation proves the probe first |
| G7 | The probe on both plugins; the 13 single calls and the old check files go | |
| G8 | Lints, hook, CI, contract rows, guide, `CLAUDE.md` files, lane scripts, integration | |

---

## 2. Architecture

### 2.1 Files

```
plugins/shared/src/presentation/helper/          # new; no guard token inside, no Win32 (FR-003, FR-010)
  presentation_element_table.{h,cpp}   rows, keys, table, table check, element model, schema document
  presentation_view_state.{h,cpp}      view state; visibility, availability, element state
  presentation_operations.{h,cpp}      identifiers, 256 open, 256 kept
  presentation_provider.{h,cpp}        IPresentationProvider
  presentation_service.{h,cpp}         what a controller owns: start, stop, editors, timer, lifetime lock
  presentation_bindings.{h,cpp}        rows to live views, live rectangles, shown parts
  presentation_menus.{h,cpp}           option menus drawn in the frame
  presentation_overlays.{h,cpp}        the two view classes, tooltip layout
  presentation_editor.{h,cpp}          facade over the served editor
  presentation_editor_adapter.h        the plugin's half, an interface
  presentation_test_seams.{h,cpp}      clock, observer, held panel, lock probe, UI-thread check
plugins/shared/tests/test_presentation_helper.cpp            # new
plugins/{profundum,seraphis}/src/
  controller/presentation_schema.{h,cpp}, presentation_parameter_texts.h   # kept: declarations
  ui/presentation_adapter.{h,cpp}                                           # new
plugins/{profundum,seraphis}/tests/unit/presentation/presentation_conformance_test.cpp   # new
tests/test_helpers/presentation_conformance_probe.h, presentation_frame_walker.h          # new
apps/krate-demo/fixture-plugin/tests/fixture_conformance_test.cpp, fixture_frame_list.h   # new
tools/lint-plugin-presentation.js, lint-plugin-presentation-baseline.json                 # new
specs/krate-demo/contracts/presentation-implementers-guide.md                             # new
```

Deleted in both plugins (FR-012): `controller/presentation_{provider,operations,service,test_seams}.{h,cpp}`,
`controller/presentation_view_state.h`, `ui/presentation_{bindings,editor,menus,overlays}.{h,cpp}`; and
`tests/unit/presentation/presentation_conformance_checks.{h,cpp}`.

### 2.2 Who depends on whom

```
krate_presentation_vst3 (no VSTGUI)  <- krate_demo_host, fixture core, shared_tests       unchanged
        ^ PUBLIC
krate_presentation_helper (VSTGUI)   <- profundum_core, seraphis_core (PUBLIC), shared_tests (PRIVATE)
        ^ PUBLIC: KratePluginsShared (editor_zoom.h, vst3editor.h)
```

The transport, the codec and the host adapter do not change. The helper implements `IPresentationProvider`
(`SH/presentation_contract.h:455`); the existing `PresentationControllerAdapter` puts it on the wire.

### 2.3 Threads and locks (FR-007)

| Piece | Thread | Locks |
|---|---|---|
| `PresentationService::invokeTransport`, all eleven provider requests | any thread but audio | `lifetime_` shared; `operationsMutex_`, then `snapshotMutex_` |
| `startService`, `stopService`, `editorOpened`, `editorClosing`, `presetBrowserOpening`, `setReceiver` | UI | `stopService` takes `lifetime_` exclusively and so waits for a call still inside |
| The tick (`CVSTGUITimer`, 10 ms, `extern/vst3sdk/vstgui4/vstgui/lib/cvstguitimer.h:17-29`) | UI | short sections; **none held while a view changes, an event is delivered or a test observer runs** |
| `PresentationBindings`, `PresentationEditor`, `PresentationMenus`, overlays, the plugin's adapter | UI | none; every view change calls `PresentationUiThreadCheck::note()` |
| Audio | audio | none: no processor, engine or DSP file includes `presentation/` (FR-003) |

Lock order is `lifetime_`, `operationsMutex_`, `snapshotMutex_`. `snapshot_.editorOpen` changes only with both inner locks held,
as today (`SE/src/controller/presentation_provider.h`, comment above `operationsMutex_`).

### 2.4 One tick

1. Stop if a tick is running (`inTick_`): the preset browser's file dialog pumps messages.
2. Expire highlights whose time is over; report what a user changed; both as state events without an operation.
3. End waiting opens: timed out, cancelled, closed by the user. Complete those whose menu is fully drawn.
4. Run pending deferred updates (`Steinberg::UpdateHandler::triggerDeferedUpdates`, as Profundum does,
   `PR/src/controller/presentation_provider.cpp:643-645`) in `onEditorOpened`, before the first bind; not in each tick.
5. Take the queue. For each operation, **if it is still open** (FR-013 row 1): change the views, read them back, describe the
   difference, publish the snapshot, write the record, send the state events, then the terminal event.
6. Report ended operations to the test observer, outside all locks.

---

## 3. Modules

All helper types are in namespace `Krate::Plugins::Presentation`. A grep over `dsp/ plugins/ tests/ apps/krate-demo` on 2026-12-26
found no class, struct or enum named `ElementRow`, `ElementTable`, `ElementModel`, `EnclosingPlace`, `ParameterText`,
`TableProblem`, `TableRule`, `TabGroup`, `EditorAdapter`, `EditorLook`, `LookNames`, `ConformanceReport`, `ConformanceFinding`,
`ShownRect` or `WalkedElement`. `ViewKey`, `RectSource`, `HighlightMark`,
`TooltipLook`, `MenuCloseResult`, `PresentationProvider`, `PresentationService`, `PresentationOperations`, `PresentationEditor`, `PresentationMenus`,
`PresentationBindings`, `PresentationViewState` and the seam types exist only in namespaces `Profundum` and `Seraphis`, whose copies
are deleted. Two exceptions stay, with other qualified names (`EV/records/odr-search.md`): `Krate::DemoFixture::ScopedExpectedUiThreadViolation`,
and `PresentationTestAccess` in `Profundum` and `Seraphis`, defined only in the plugins' tests. `tools/lint-odr.js` runs after G2, G3 and G4.

**Function names (FR-003).** The audio-thread lint reads `plugins/shared/src` and follows an unresolved call by its name
(`tools/lint-audio-thread-allocations.js:45, :146-147`). So no helper function is called `begin`, `end`, `find`, `start`, `stop`,
`open`, `close`, `apply`, `reset`, `process`, `update`, `send` or `publish`. The names below already follow this. `lock` and
`unlock` of the tracked mutex stay, because `std::scoped_lock` needs them; the transport's own code beside the helper is in the same
file set and is green today. The lint runs after G2; `--why <fn>` explains a hit; the cure is another name, never a mark or a baseline line.

### 3.1 `presentation_element_table.{h,cpp}` (pure; any thread)

```cpp
inline constexpr std::int32_t kNoTag = -1;
inline constexpr std::size_t kMaxRowParameters = 7;             // Profundum's envelope display

enum class RectSource : std::uint8_t { OwnView, StripSegment, UnionOfChildren };
using ViewClassTest = bool (*)(const VSTGUI::CView& view);      // supplied by the plugin; no state

/// Where the view lies. Every part that is set must hold.
struct EnclosingPlace {
    std::string_view label;                 // the nearest ancestor with a uidesc label has this one
    ViewClassTest container = nullptr;      // below the one container that passes the test
    int childOfContainer = -1;              // and below this child container of it (a page), counted from 0
    bool outsideContainer = false;          // instead: not below any container that passes the test
};
/// FR-057. Every part that is set must hold; a key without a part fits nothing.
struct ViewKey {
    std::int32_t controlTag = kNoTag;       // CControl::getTag(): a parameter or a session tag
    std::string_view customViewName;        // the uidesc attribute custom-view-name
    std::string_view label;                 // the uidesc attribute uidesc-label
    EnclosingPlace inside;
    ViewClassTest viewClass = nullptr;
};
struct ElementRow {
    std::string_view id;
    ElementType type = ElementType::Control;
    std::string_view parent;                // "" = none
    std::string_view label, description;    // "" = the text of parameters[0]
    std::string_view note;                  // added to the description after a space
    std::array<std::int32_t, kMaxRowParameters> parameters{-1, -1, -1, -1, -1, -1, -1};   // VST IDs, -1 = unused
    bool selectedByDefault = false;         // tabs
    bool expandedByDefault = false;         // panels
    bool hasTooltip = false;
    bool isPresetBrowser = false;           // a popup that is the preset browser and not an option menu
    RectSource rect = RectSource::OwnView;
    int segment = -1;                       // StripSegment
    ViewKey key;                            // unused for UnionOfChildren
};
struct ParameterText { std::int32_t parameter; std::string_view label, description; };
struct LookNames {                          // colours and font of the plugin's editor.uidesc
    std::string_view panel = "panel", text = "text", accent = "accent", font = "label-font";
};
struct ElementTable {                       // points to static data of the plugin
    std::string_view pluginId;
    std::int64_t schemaRevision = 1;
    CapabilitySet capabilities;
    std::int64_t maxHighlights = 0;
    LookNames look;
    std::span<const ElementRow> rows;
    std::span<const ParameterText> parameterTexts;
};

enum class TableRule : std::uint8_t { IdentifierInvalid, IdentifierDuplicate, ParentUnknown, ParentCycle, TabGroupDefault,
    LabelBounds, DescriptionBounds, TooltipWithoutText, CompositeWithoutView, UnsupportedType, TooManyElements };
struct TableProblem { std::string elementId; TableRule rule; };
[[nodiscard]] std::string_view toText(TableRule rule) noexcept;
[[nodiscard]] std::vector<TableProblem> checkElementTable(const ElementTable& table);   // FR-009; empty = served

struct TabGroup { std::optional<std::size_t> parent; std::vector<std::size_t> tabs; std::size_t defaultTab; };   // rows
class ElementModel {                        // built once from a table that has no problem; immutable afterwards
public:
    explicit ElementModel(const ElementTable& table);
    [[nodiscard]] std::span<const ElementRow> rows() const noexcept;
    [[nodiscard]] std::size_t elementCount() const noexcept;                    // rows, then the derived tooltips
    [[nodiscard]] std::size_t rowOfElement(std::size_t element) const noexcept; // a tooltip: the row that has it
    [[nodiscard]] std::optional<std::size_t> elementNamed(std::string_view id) const noexcept;
    [[nodiscard]] std::optional<std::size_t> parentRow(std::size_t row) const noexcept;
    [[nodiscard]] std::span<const TabGroup> tabGroups() const noexcept;
    [[nodiscard]] std::optional<std::size_t> topLevelGroup() const noexcept;    // its state is `selectedTab` (FR-006)
    [[nodiscard]] std::span<const std::size_t> panels() const noexcept;         // in drawing order, lowest first
    [[nodiscard]] std::optional<std::size_t> panelAround(std::size_t row) const noexcept;
    [[nodiscard]] std::optional<std::size_t> browserRow() const noexcept;
    [[nodiscard]] PresentationSchema schemaDocument(std::int64_t generation) const;
    [[nodiscard]] PresentationCapabilities capabilityDocument() const;
};
```

- Tooltips are derived, never written in a table: `<id>.tooltip`, after all rows, in row order, as both plugins do now.
  Its label is the row's label plus " tooltip"; if that breaks `kMaxLabelLength`, the row's label alone.
- `actionTypes` of an element = the contract's actions for its type (`isActionAllowedForType`, `presentation_contract.h:611`), in
  contract order, whose capability (`capabilityForAction`, :636) the plugin declares, less the pairs the helper does not serve: a panel has
  `expand` and `collapse` and never their synonyms `open` and `close` (P13 DS6), and a section has neither `expand` nor `collapse`.
  A panel keeps `highlight`, `clear_highlight` and `scroll_to` (corrected 2026-12-26: "only" contradicted FR-014 and P13 DS6).
- Texts: `description` replaces the parameter's text; `note` is appended. That one rule gives both committed listings (SC-007).
- The table check uses `isValidElementId` (:582) and the limits at :221-245. Seven element types are served; `scroll_container` is
  `UnsupportedType` (DS3). More than one `isPresetBrowser` row, or one that is no popup, is `UnsupportedType` as well.
- A row that needs no key and has none is fine only for `UnionOfChildren`. Any other row with an empty key is not bound and so
  appears in the list of unbound rows.

### 3.2 `presentation_view_state.{h,cpp}` (pure)

```cpp
enum class HighlightMark : std::uint8_t { None, Persistent, Timed };
struct PresentationViewState {
    std::vector<std::size_t> selectedTabs;      // by tab group: a row
    std::vector<bool> expanded;                 // by panel (FR-058)
    int openPopup = -1;                         // a row; at most one
    int tooltip = -1;                           // the row that has it; at most one
    std::vector<HighlightMark> highlights;      // by row
    friend bool operator==(const PresentationViewState&, const PresentationViewState&) = default;
};
[[nodiscard]] PresentationViewState defaultViewState(const ElementModel& model);
[[nodiscard]] bool elementVisible(const ElementModel& model, std::size_t element, const PresentationViewState& view) noexcept;
[[nodiscard]] bool elementAvailableFor(const ElementModel& model, std::size_t element, ActionType action,
                                       const PresentationViewState& view) noexcept;
[[nodiscard]] ElementState elementStateOf(const ElementModel& model, std::size_t element, const PresentationViewState& view);
/// The complete state, or the elements the query names; the provider has checked the names.
[[nodiscard]] PresentationState stateDocument(const ElementModel& model, const PresentationViewState& view,
                                              const StateQuery& query);
```

Visible = every tab above the element is selected in its own group. A collapsed panel does not make its content invisible; the
contract calls it `visible`, and an action that needs it on the screen fails with `element_not_shown`. `select` on a tab is
available when the parent of its group is visible (Profundum's rule, `PR/src/controller/presentation_view_state.h:74-87`; for
Seraphis' tabs under the always visible `drawer` it gives today's answer).

### 3.3 `presentation_operations.{h,cpp}` (guarded by the provider)

Seraphis' class with other names: `admitOperation(OperationRecord) -> optional<OperationId>` (empty at 256 open),
`queueOperation(QueuedOperation)`, `takeQueued()`, `endOperation(id, status, error, results)`, `cancelOperationById`,
`cancelAllOperations(error)`, `recordOf(id)`, `openCount()`, `takeUnsentTerminals()`, `takeEndedRecords()`,
`nextOperationId()`. `isStillOpen(id)` is what step 5 of the tick asks.

### 3.4 `presentation_provider.{h,cpp}`

```cpp
class PresentationProvider final : public IPresentationProvider {
public:
    PresentationProvider(const ElementModel& model, std::thread::id uiThread, OperationId firstOperationId,
                         const PresentationTestSeams& seams);
    // the eleven methods of IPresentationProvider, noexcept, any thread but audio
    void setPresentationEventSink(IPresentationEventSink* sink) noexcept override;   // UI thread, as all below
    void onEditorOpened(PresentationEditor& editor) noexcept;
    void onEditorClosing() noexcept;     // ends every open operation with `editor_closed`; no event
    void shutdownProvider() noexcept;    // the same, for good; the sink is never called again
    void onUiTick() noexcept;
    [[nodiscard]] OperationId nextOperationId() const noexcept;
private:
    friend struct PresentationTestAccess;
    void raiseSchemaGeneration();        // no product call
};
```

- The eight contract steps in their order (`firstFailedCheckStep`, `presentation_contract.h:707`): on the calling thread, before
  anything is queued. The order of one change on the UI thread is Seraphis' (Phase 13 plan, PD7): availability, binding, no-op,
  capacity, shown part, change.
- Every private method that took `page`, `tab` or `drawer` takes a group, a panel or a row of the model: `selectTabRow(row)`,
  `movePanelTo(panel, bool)`, `clearHiddenIn(view)`. No page number is left in the helper.
- Description order of one change: popup closed, tooltip gone, highlights gone, tabs, panels, new popup or tooltip. A change of tab
  therefore reports the hidden subtree first (contract, "Visibility and availability").
- `movePanelTo`: `adapter.movePanel(id, expanded)`, then `adapter.panelIsExpanded(id)` and the live rectangle against
  `adapter.panelArea(id, expanded)`. Not there = `action_execution_failed`, reason `panel_not_moved`, no wait (FR-058). Before the
  move it asks for the shown part, at the asked position, of every highlighted element, of the tooltip's and of the open menu's. If
  one is not served (section 3.7), the operation fails with `panel_shape_not_served` and nothing moves.
- `highlightEnds_` becomes a vector by row, sized once from the model.

### 3.5 `presentation_service.{h,cpp}`: the controller's one member

```cpp
using EditorAdapterFactory = std::function<std::unique_ptr<EditorAdapter>(VSTGUI::VST3Editor& editor)>;
class PresentationService {
public:
    PresentationService(const ElementTable& table, EditorAdapterFactory makeAdapter);   // the table is static data
    ~PresentationService();                                                              // stopService()
    void startService();                 // initialize; a refused table = stays stopped
    void stopService() noexcept;         // terminate
    void editorOpened(VSTGUI::VST3Editor* editor);          // the last one opened is served
    void editorClosing(VSTGUI::VST3Editor* editor) noexcept;   // nothing unless `editor` is served
    [[nodiscard]] bool presetBrowserOpening() noexcept;     // true = a hidden browser was shown again
    Steinberg::tresult invokeTransport(const Steinberg::char8* name, const Steinberg::char8* request, Steinberg::int32 bytes,
                                       Steinberg::IBStream* response) noexcept;
    Steinberg::tresult setReceiver(Steinberg::FUnknown* receiver) noexcept;
    [[nodiscard]] std::span<const TableProblem> tableProblems() const noexcept;
private:
    friend struct PresentationTestAccess;
    PresentationTestSeams seams_; std::vector<TableProblem> problems_; std::optional<ElementModel> model_;
    OperationId nextOperationId_ = 1; PresentationTrackedMutex lifetime_; std::atomic<bool> accepting_{false};
    std::unique_ptr<PresentationProvider> provider_; std::unique_ptr<PresentationControllerAdapter> adapter_;
    std::unique_ptr<EditorAdapter> editorAdapter_; std::unique_ptr<PresentationEditor> editor_;
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_; VSTGUI::VST3Editor* served_ = nullptr; std::uint64_t tickCount_ = 0;
};
```

The body is `SE/src/controller/presentation_service.cpp:68-164` with three changes: the hard-coded `header.preset_browser` becomes
`model_->browserRow()`; a table with problems leaves `accepting_` false, so every call answers `kNotInitialized`
(`extern/vst3sdk/pluginterfaces/base/funknown.h:172`); the editor facade gets the adapter from the factory. The cast to the
adapter's private base and its pragma move along unchanged, with their comment. Release order: served pointer, facade, adapter,
timer, then `onEditorClosing`.

### 3.6 `presentation_editor_adapter.h`: the plugin's half (UI thread)

```cpp
class EditorAdapter {                       // one per served editor; must touch only that editor's own frame
public:
    virtual ~EditorAdapter() = default;
    /// The segment that shows, read from the live views. `group` = the identifier of the tabs' parent, "" = top level.
    [[nodiscard]] virtual int selectedSegment(std::string_view group) const = 0;
    virtual void selectSegment(std::string_view group, int segment) = 0;    // also marks the strip
    // Panels. A plugin without one leaves these.
    [[nodiscard]] virtual bool panelIsExpanded(std::string_view panel) const;            // false
    virtual void movePanel(std::string_view panel, bool expanded);                       // nothing
    /// Design coordinates of the part of the frame the panel covers at that position; empty = nothing.
    [[nodiscard]] virtual VSTGUI::CRect panelArea(std::string_view panel, bool expanded) const;
    // The preset browser. A plugin without one leaves these.
    [[nodiscard]] virtual VSTGUI::CView* presetBrowserView() const;     // this frame's, open or hidden; nullptr = none
    [[nodiscard]] virtual bool presetBrowserIsOpen() const;
    virtual void openPresetBrowser();
    virtual void closePresetBrowser();
    [[nodiscard]] virtual bool reopenHiddenPresetBrowser();             // false
};
```

It has no parameter function and no access to a component handler (FR-008). A pick in a menu stays the menu's own edit.

### 3.7 `presentation_bindings.{h,cpp}`

```cpp
struct ShownPart { VSTGUI::CRect rect; bool served = true; };       // empty and served = nothing of it shows
class PresentationBindings {
public:
    static PresentationBindings bindRows(VSTGUI::CFrame& frame, const ElementModel& model, std::span<const ElementRow> rows,
                                         const VSTGUI::CView* skipBelow);          // the preset browser
    [[nodiscard]] bool isBound(std::size_t row) const noexcept;
    [[nodiscard]] VSTGUI::CView* viewOfRow(std::size_t row) const noexcept;        // a tab: the strip; a composite: nullptr
    [[nodiscard]] VSTGUI::CRect liveRect(std::size_t row) const;                   // design coordinates, read now
    [[nodiscard]] ShownPart shownPart(std::size_t row, const EditorAdapter& adapter, const std::vector<bool>& expanded) const;
    [[nodiscard]] std::vector<std::size_t> unboundRows() const;                    // FR-009
};
/// What `panel` leaves of `element`: a rectangle, an empty one, or nullopt when the rest is not one rectangle.
[[nodiscard]] std::optional<VSTGUI::CRect> cutAway(const VSTGUI::CRect& element, const VSTGUI::CRect& panel) noexcept;
```

- One walk over the frame carries along the chain of containers, the nearest label (`ViewCreator::labelAttrID`, `'uilb'`,
  `extern/vst3sdk/vstgui4/vstgui/uidescription/viewcreator/viewcreator.h:31`) and the custom-view name (attribute `'uicv'`,
  `viewcreator.cpp:156-160`). A row binds only when exactly one view passes its whole key.
- Rectangles are read at each use through the container chain, because a headless view has no parent pointer to follow.
- `StripSegment`: the strip's width divided by its number of segments: `CSegmentButton::getSegments()`
  (`lib/controls/csegmentbutton.h:71`) or `IconSegmentButton::getSegmentNames()` (`plugins/shared/src/ui/icon_segment_button.h:50`),
  a shared class, so the helper may know it.
- `UnionOfChildren`: the union of the bound children's live rectangles; not bound only when no child is.
- Shown part (FR-058). With `area(p)` = `adapter.panelArea(p, expanded[p])`: an element of panel `p` moves with it and is cut to
  `area(p)`; then every panel drawn above it that does not contain it cuts away what it covers, one after the other in drawing order.
- **`cutAway` works from the overlap of the two rectangles:**
  - no overlap: the element, whole; the overlap is the whole element: empty;
  - the overlap spans the element's width and touches its top or bottom, or spans its height and touches its left or right: the
    rectangle that is left. So a panel may come from any of the four sides;
  - anything else (a corner, a strip through the middle, a hole): `nullopt`, and the part is `served = false`. `highlight`,
    `show_tooltip` and `open` on such an element fail with `action_execution_failed`, reason `panel_shape_not_served`. No wrong
    rectangle is drawn and no `element_not_shown` is claimed for an element that shows in part (DS3).
- For Seraphis this equals today's `bottom = min(bottom, drawer.top)` (`SE/src/ui/presentation_bindings.cpp:231-239`): its drawer is
  as wide as the editor and reaches its lower edge (`SE/resources/editor.uidesc:277-278`, 1000 x 700 at :165).
- When a user moves a panel so that a highlighted element is no longer served, no operation can fail. The highlight is then treated
  as today's covered one: it stays set and is not drawn, and a tooltip goes (P13 DS10,
  `SE/src/controller/presentation_provider.cpp:1067`).

### 3.8 `presentation_menus.{h,cpp}` and `presentation_overlays.{h,cpp}`

The two copies differ only in the plugin's name (spec :41-43).

```cpp
struct EditorLook { VSTGUI::GenericOptionMenuTheme menu; TooltipLook tooltip; };
[[nodiscard]] EditorLook makeEditorLook(const VSTGUI::IUIDescription& description, const LookNames& names);
enum class MenuCloseResult : std::uint8_t { NothingOpen, Closed, NotClosed };
class PresentationMenus final : public VSTGUI::OptionMenuListenerAdapter {
public:
    PresentationMenus(VSTGUI::CFrame& frame, std::function<void()> closeOtherPopup);   // runs before any menu opens
    ~PresentationMenus();                                       // unregisters from every menu
    void addMenu(std::size_t row, VSTGUI::COptionMenu& menu);
    void installTheme(const VSTGUI::GenericOptionMenuTheme& theme);   // no platform frame = no call
    [[nodiscard]] bool openMenu(std::size_t row);               // false = popup_not_shown
    MenuCloseResult closeMenu();
    [[nodiscard]] int openRow() const noexcept;                 // -1 = none
    [[nodiscard]] bool fullyDrawn() const;
private:
    friend struct PresentationTestAccess;                       // storedSession_, as today
};
class PresentationHighlightView final : public VSTGUI::CView {  // an outline
public:
    explicit PresentationHighlightView(const VSTGUI::CRect& designRect);
};
struct TooltipLook { VSTGUI::CColor panel, text, accent; VSTGUI::SharedPointer<VSTGUI::CFontDesc> font; };
struct TooltipLayout { VSTGUI::CRect rect; std::vector<std::string> lines; };
class PresentationTooltipView final : public VSTGUI::CView {
public:
    PresentationTooltipView(TooltipLook look, TooltipLayout layout);
    void setLayout(TooltipLayout layout);
    [[nodiscard]] const std::vector<std::string>& lines() const noexcept;
};
[[nodiscard]] TooltipLayout layoutTooltip(const std::string& text, const VSTGUI::CRect& element, const VSTGUI::CRect& area,
                                          const TooltipLook& look);
```

- `IPlatformFrame::setupGenericOptionMenu` (`extern/vst3sdk/vstgui4/vstgui/lib/platform/iplatformframe.h:87`), alpha 254, the probe
  session that learns VSTGUI's private modal session, and `COptionMenu::popup` with a callback
  (`lib/controls/coptionmenu.h:289-294`) stay as they are, with their comments.
- `installTheme` takes the finished theme, so `shared_tests` needs no editor description.

### 3.9 `presentation_editor.{h,cpp}`: the facade

```cpp
enum class ShownResult : std::uint8_t { Shown, NotShown, ShapeNotServed };
enum class PanelMove : std::uint8_t { AtPosition, NotMoved, ShapeNotServed };
class PresentationEditor {
public:
    PresentationEditor(const ElementModel& model, VSTGUI::CFrame& frame, EditorLook look, EditorAdapter& adapter,
                       const PresentationTestSeams& seams);
    void refreshOverlays();
    [[nodiscard]] PresentationViewState readViewState() const;                // from the live views, never from a request
    [[nodiscard]] bool isBound(std::size_t row) const noexcept;
    [[nodiscard]] ShownResult shownNow(std::size_t row) const;
    [[nodiscard]] ShownResult shownWith(std::size_t row, const std::vector<bool>& expanded) const;
    void selectTabRow(std::size_t row);
    [[nodiscard]] PanelMove movePanelTo(std::size_t panelRow, bool expanded); // the reasons of section 5
    [[nodiscard]] bool openPopupRow(std::size_t row);
    MenuCloseResult closeOpenPopup();
    [[nodiscard]] bool reopenHiddenBrowser();
    [[nodiscard]] bool openMenuFullyDrawn() const;
    void setHighlight(std::size_t row, HighlightMark mark);
    void presentTooltip(std::size_t row); void removeTooltip();
    [[nodiscard]] std::vector<std::size_t> unboundRows() const;
private:
    friend struct PresentationTestAccess;
    void rebindRows(std::span<const ElementRow> rows);                        // a test seam (FR-011); no product call
};
```

`rebindRows` replaces the bindings by those of other rows, which must outlive the editor; the model stays. It is today's `rebind`
(`SE/src/ui/presentation_editor.cpp:350-352`).

It takes a `CFrame` and not a `VST3Editor`, so a made-up editor in `shared_tests` is a frame with views. The service passes
`editor->getFrame()` and `editor->getUIDescription()`. Tooltip texts are read once in the constructor. The overlay order is looked up
at each insertion: tooltip below the browser or the menu's modal view, highlight below the tooltip. The seam `holdPanels` makes
`movePanelTo` ask the adapter for the position the panel is at already, so the panel stays and the adapter still sets its handle right,
as with Seraphis' `holdDrawer` (corrected 2026-12-26: a skipped call left the handle wrong). Everything after it runs as usual. Today's facade method `showTooltip` is called
`presentTooltip`, so that SC-004's rule "0 calls of `showTooltip`" (the platform's) is a plain text search.

### 3.10 `presentation_test_seams.{h,cpp}`

`PresentationTestSeams { clock; onOperationEnded; bool holdPanels; }`, `PresentationLockProbe`, `PresentationTrackedMutex`,
`PresentationUiThreadCheck`, `ScopedExpectedUiThreadViolation`: Seraphis' versions, with `holdDrawer` renamed. One
`struct PresentationTestAccess` is only declared in the helper; each test executable defines its own. No two are linked together.
The two seams of FR-011 that are member functions are also reached through it: `PresentationEditor::rebindRows` (a table bound anew)
and `PresentationProvider::raiseSchemaGeneration`.

### 3.11 The two plugins

**`presentation_schema.h`** holds only `[[nodiscard]] const ElementTable& presentationTable() noexcept;` and the declarations of the
class tests. **`presentation_schema.cpp`**: row builders and the table (declarations), then the class tests, the `ElementTable`
object and `presentationTable()`.

| | Profundum | Seraphis |
|---|---|---|
| Rows, elements | 147, 275 (`presentation_schema.h`) | 128, 245 |
| Keys | tag or name or label, with `inside.label` = today's `anchor`; `viewClass` = class test for today's 13 `ViewClass` words | tag, with `inside.container = isDrawer`, `childOfContainer` = page 0..6 or `outsideContainer`; class test for the four view types |
| Tab groups | top level (5 pages), `page.advanced` (its tabs) | `drawer` (7 pages) |
| Panels | none | `drawer` |
| Texts | unchanged file | unchanged file; a header switch's extra sentence moves from `description` to `note` |
| Capabilities, `maxHighlights`, `schemaRevision` | as declared today, 1 | as declared today, 1 |

`isDrawer` is `dynamic_cast<const DrawerContainer*>`. The compile-time checks behind today's tables (unique identifiers, tooltip
order, texts) go: `checkElementTable` does the same and is called by a case of each plugin.

**`src/ui/presentation_adapter.{h,cpp}`** (new, whole file inside the guard token, as the guard lint allows in `src/ui/`):
- `Profundum::UI::PresentationAdapter final : public EditorAdapter`. Finds in its own frame the page strip
  (`header.page_switch`), the tab strip (`advanced.tab_switch`), the panel container and the browser. `selectedSegment` reads the
  strips. `selectSegment` calls `controller.showPageAndTab(page, tab)` and then `valueChanged()` on both strips, as
  `selectPageAndTab` does today. A reset selects both groups; the page and the tab are each set once.
- `Seraphis::UI::PresentationAdapter final : public EditorAdapter`. Finds its frame's `DrawerContainer`, handle and tab strip.
  `movePanel` calls `setOpen` and then sets the handle's value from the drawer's real position. `closePresetBrowser` hides and lets
  the controller forget; no code removes a browser (Phase 13, PD8). `reopenHiddenPresetBrowser` as today.

**`controller.{h,cpp}`.** The member becomes `std::unique_ptr<Krate::Plugins::Presentation::PresentationService>`, built with
`presentationTable()` and a lambda that makes the adapter; the calls get the new names. The guarded helpers of today stay
(`showPageAndTab`, `presetBrowserIsOpen`, `closePresetBrowser`, `openPresetBrowser` in Profundum; `openPresetBrowserIn`,
`forgetPresetBrowser`, the `performEdit` echo guard in Seraphis).

**Profundum with two editors (FR-013 row 3, SC-008).** This needs more than a new name in the guarded blocks (PD5). Today `didOpen`
creates a browser only when none exists (`PR/src/controller/controller.cpp:949-953`), and `willClose` ignores which editor closes
and forgets every view pointer (:979-1009). With two editors the API would lose the browser, the panel and the page of the served
one. In the ON build only:
1. `didOpen`, before `activeEditor_` is set: if another editor is open, its browser is closed and forgotten, so the new frame gets its
   own; after the new frame is complete, `showPageAndTab(0, 0)`, so the served editor starts in the default state.
2. `willClose(editor)`: `presentation_->editorClosing(editor)` first. If `editor != activeEditor_`, a private
   `forgetViewsIn(const VSTGUI::CFrame&)` clears only the pointers whose view lies in that frame (bars, spread view, panel, ring
   knobs, envelope display, morph indicator, banner), and the function returns: no page reset, the sync timer runs on.
3. The function head uses `#if … willClose(VSTGUI::VST3Editor* editor) … #else … /*editor*/ … #endif`, as Seraphis does
   (`SE/src/controller/controller.cpp:476-482`), so the OFF text stays as it is (FR-052, SC-026).

What the unserved editor shows (its meters, its page strip) stays the published plugin's affair.

### 3.12 Where the copies differ (FR-013, extended)

The nine rows of the spec hold. These are added; none has a visible effect on either plugin, and SC-005 to SC-007 prove it.

| Difference today | Taken for both | Reason there is no effect |
|---|---|---|
| Profundum's `description` replaces the parameter's text; Seraphis adds a note to it | `description` replaces, `note` adds | listings byte-identical |
| Profundum drops " tooltip" from a label that would be too long; Seraphis forbids it at compile time | Profundum's rule | no Seraphis label is too long |
| Tooltip by element type (Profundum) or by a flag per row (Seraphis) | the flag | same order: rows with a tooltip, in row order |
| `select` needs a visible parent of the group (Profundum) or is always available (Seraphis) | Profundum's rule | Seraphis' parent is always visible |
| Reset sets page and tab at once (Profundum), page and drawer (Seraphis) | every group, then every panel; `describe` once | one description of the difference, same event order |
| A menu hidden by a change: by page (Profundum), by page or drawer (Seraphis) | not visible, or not shown with the panels at the asked position | the general form of both |
| Two locks one after the other, or one lock over both mutexes, when an editor opens or closes | one lock over both | the stricter form |
| Browser pointer kept (Profundum), or looked up at each use (Seraphis) | looked up, through the adapter | one browser per frame |
| `page`, `tab`, `expanded` as fields | by group and by panel | internal |
| Covered part: `bottom = min(bottom, drawer.top)` (Seraphis), none (Profundum) | `cutAway`, from any side, or refused | the same rectangle for Seraphis' drawer (3.7); Profundum has no panel |
| An element is in the drawer when its view lies inside the drawer's view (Seraphis), none (Profundum) | in a panel when its view lies inside the panel's view, or the table puts it below the panel | `drawer.handle` and `drawer.tab_switch` lie in the drawer's view and have no parent in the pinned listing; Profundum has no panel |

A further difference found in the build gets a row here before the code is written.

### 3.13 `tests/test_helpers/presentation_frame_walker.h`

```cpp
namespace Krate::TestSupport {
struct ConformanceFinding { std::string check, elementId, text; };     // text never holds a coordinate or an address
enum class ShownAs : std::uint8_t { OwnView, StripSegment, Composite, ParentTooltip };
/// One line of a short list, written by hand (FR-059). A set elementId, or a reason; never both.
struct FrameListEntry {
    std::string_view elementId, parent;
    std::string_view reason;                                   // why a view has no element
    std::function<bool(const VSTGUI::CView&)> isItsView;       // empty: a composite, or a tooltip on the parent's view
    ShownAs shownAs = ShownAs::OwnView;
    int segment = -1;
    std::vector<std::int32_t> parameters;                      // empty = the control's tag
    bool skipBelow = false;
};
struct WalkedView { const VSTGUI::CView* view; std::vector<std::string> elementIds; std::string reason;
                    std::vector<std::int32_t> parameters; std::optional<float> normalizedValue; };
struct WalkedElement { std::string elementId, parent; ShownAs shownAs; std::size_t views; bool viewHasTooltip; };
struct FrameWalk { std::vector<WalkedView> views; std::vector<WalkedElement> elements; std::vector<ConformanceFinding> findings; };
[[nodiscard]] inline bool countsAsOperable(const VSTGUI::CView& view);
[[nodiscard]] inline FrameWalk walkFrame(VSTGUI::CFrame& frame, std::span<const FrameListEntry> list);
}
```

- **Which views count.** Every view but a plain `CTextLabel` and a plain `CViewContainer` (exact class) that has no tag, no tooltip
  and no custom-view name. That is the stricter rule of the two of today, Seraphis'
  (`SE/tests/unit/presentation/presentation_schema_test.cpp:240-260`), written without a plugin's class. Anything else that is no
  element needs an entry with a reason.
- **Findings:** `walk.view_without_entry`, `walk.entry_without_view`, `walk.entry_with_two_views`.
- Profundum and Seraphis do not write a list. Their oracles give a function that turns their hand-written rows into entries; a class
  test in an oracle is the oracle's own `dynamic_cast`, never the plugin's test (Q3). Section 7.7 says how this independence is checked.
- Includes: VSTGUI (`cframe.h`, `cviewcontainer.h`, `ccontrol.h`, `viewcreator.h`) and the standard library.

### 3.14 `tests/test_helpers/presentation_conformance_probe.h`

```cpp
namespace Krate::TestSupport {
struct ShownRect { VSTGUI::CRect design, window; };
struct DrawnTooltip { std::string text; };
struct NoZoom {};                                                       // a statement, not an empty hook
struct ZoomHooks { std::function<void(int percent)> setZoom; std::function<void(double)> setContentScale; };
struct ThreadCounters { std::uint64_t audioLocks, uiViolations; };
struct AudioHooks {                                                     // FR-034 to FR-036
    std::function<void()> startProcessing, processBlock, stopProcessing;   // processBlock: notes and automation inside
    std::function<std::vector<std::pair<std::uint32_t, double>>()> parameterValues;
    std::function<std::vector<std::uint8_t>()> componentState;
    std::function<std::size_t()> hostEdits;
    std::function<std::vector<std::pair<std::uint32_t, double>>()> automatedValues;   // what the host set last
};
struct PresentationConformanceHooks {                                   // the sixteen rows of FR-020, in their order
    std::function<bool()> openEditor; std::function<void()> closeEditor, tick;
    std::function<Presentation::IPresentationTransport*()> transport;
    std::function<std::vector<std::string>()> takeEvents;               // raw documents
    std::function<void(std::function<void(const std::string&)>)> observeEvents;
    std::function<Presentation::PresentationState()> readViews;
    std::function<FrameWalk()> walkEditor;
    std::function<std::optional<ShownRect>(const std::string& elementId)> shownRect;
    std::function<std::vector<ShownRect>()> drawnHighlights;
    std::function<std::vector<DrawnTooltip>()> drawnTooltips;
    std::function<std::string(const std::string& elementId)> tooltipTextOf;
    std::variant<std::monostate, NoZoom, ZoomHooks> zoom;
    std::function<void(const std::string& tabId)> selectTabAsUser;
    std::function<void(std::chrono::milliseconds)> advanceClock;
    std::function<void(const std::string& elementId)> failApplyOn; std::function<void()> stopFailing;
    std::function<void()> terminateController, reinitializeController; std::function<std::uint32_t()> referenceCount;
    AudioHooks audio;
    std::function<ThreadCounters()> counters; std::function<void(std::thread::id)> setAudioThread;
    std::function<void()> violateAudioLock, violateUiThread;
    std::vector<std::string> forbiddenNames, forbiddenOutsideSchema;
    std::chrono::milliseconds hangGuard{10'000};                         // the one wall-clock value (SC-017)
};
struct ConformanceReport { std::string pluginId; std::vector<std::string> groups;
    std::map<std::string, std::size_t> checks;                           // check name -> comparisons made (FR-021)
    std::map<std::string, std::size_t> types, actions; std::vector<ConformanceFinding> findings; };
struct Offered { const Presentation::PresentationSchema& schema; const Presentation::PresentationCapabilities& capabilities;
                 bool hasComposite; };                                   // the last from walkEditor
struct ConformanceCheck { std::string_view name, group; bool (*isDue)(const Offered&); };
inline constexpr std::array kConformanceChecks{ /* one entry per name of the table below, in its order */ };
/// The due checks of `group` that made no comparison.
[[nodiscard]] inline std::vector<std::string> checksNotRun(const ConformanceReport&, const Offered&, std::string_view group);

inline void runInterfaceGroup(const PresentationConformanceHooks&, ConformanceReport&);   // FR-023 to FR-025
inline void runBehaviourGroup(const PresentationConformanceHooks&, ConformanceReport&);   // FR-026 to FR-031
inline void runSchemaGroup(const PresentationConformanceHooks&, ConformanceReport&);      // FR-032
inline void runLifecycleGroup(const PresentationConformanceHooks&, ConformanceReport&);   // FR-033
inline void runThreadingGroup(const PresentationConformanceHooks&, ConformanceReport&);   // FR-034 to FR-036
[[nodiscard]] inline ConformanceReport runPresentationConformance(const PresentationConformanceHooks&);  // all; no assertion
inline void checkPresentationConformance(const PresentationConformanceHooks&);            // prints the line, then asserts
}
```

- **One line** on standard output:
  `PRESENTATION-CONFORMANCE {"plugin":"…","groups":[…],"checks":{…},"types":{…},"actions":{…},"findings":0}`. Only the complete
  function prints it.
- **A check that did not run is seen** (FR-021). Every comparison goes through one function that first adds to `checks` and then
  compares; a name that is not in `kConformanceChecks` fails the case at once. At its end each group calls `checksNotRun`, and every
  name in the answer is a finding `checks.not_run`. `isDue` says when the schema calls for a check: always, when an element offers
  an action (`scroll.in_view`: `scroll_to`; `panels.moved`: `expand`), or when a capability is declared (`restore.state`:
  `state_restoration`). `schema.composite` is due when the walk shows a composite. The three names of the row "any" are asked for by
  the complete function only.
- **Findings, not assertions** (DS9). The present client asserts inside (`ConformanceClient`, `ConformanceHooks` in
  `SE/tests/unit/presentation/presentation_conformance_checks.{h,cpp}`). Its `REQUIRE` becomes `stopCheck(finding)`, a private
  exception type caught at the border of each check. Code that runs inside a plugin callback or on another thread never throws; it
  stores what it saw.
- **One sweep** (FR-022): for each element and action, while the element is in sight: request, wait, compare. It feeds
  `state.equals_views`, `events.*`, `highlight.rect`, `tooltip.text`, `tabs.*`, `popups.*`, `panels.*`, `audio.parameters`.
  Highlights are shown in groups of `maxHighlights` and stay on while the five zoom steps and the scales 1.25 and 2 run over them.
- **A call from another thread** is made only with the transport, never with a hook that touches a view.
- **On every path** the probe ends its notes, stops and joins its threads, removes the event observer, closes the editor and
  terminates last (one scope guard).

**Check names** (fixed words; the guide and the negatives use them):

| Group | Checks |
|---|---|
| interface | `discovery.version`, `schema.equal`, `schema.valid`, `errors.code`, `errors.lowest_step`, `errors.state_unchanged`, `errors.guard_values`, `queries.at_once`, `bounds.limit`, `bounds.forbidden_text`, `bounds.unknown_operation` |
| behaviour | `tabs.selected`, `tabs.hidden_subtree`, `popups.one_open`, `tooltip.text`, `tooltip.one_visible`, `panels.moved`, `scroll.in_view`, `highlight.rect`, `highlight.failed`, `highlight.default_style`, `highlight.replaced`, `highlight.expired`, `highlight.cleared`, `highlight.maximum`, `state.equals_views`, `state.complete`, `events.order`, `events.one_terminal`, `events.no_op`, `events.failure`, `events.after_views`, `changes.atomic`, `reset.defaults`, `restore.state`, `operations.timeout`, `operations.cancel`, `operations.open_limit`, `operations.kept`, `operations.identifiers` |
| schema | `schema.element_shown`, `schema.composite`, `schema.view_without_element`, `schema.related_parameter`, and the three `walk.*` |
| lifecycle | `lifecycle.status`, `lifecycle.no_editor`, `lifecycle.editor_closed`, `lifecycle.new_editor`, `lifecycle.concurrent`, `lifecycle.after_shutdown`, `lifecycle.references` |
| threading | `audio.lock`, `audio.ui_thread`, `audio.counter_blind`, `audio.parameters`, `audio.component_state`, `audio.host_edit`, `audio.automation` |
| any | `hook.missing`, `wait.guard`, `checks.not_run` |

### 3.15 The callers

- `PR`, `SE` `tests/unit/presentation/presentation_conformance_test.cpp`: `hooksOf(PresentationSession&)` and the case. Behind the
  hooks: the oracle, the session, `PresentationTestAccess`. `failApplyOn` binds the table anew with a wrong key for that row
  through the seam (`rebindRows`). The editor is a real frame in the never-shown window (`presentation_test_window.h`).
- **`walkEditor` is one function of the oracle,** `FrameWalk walkLiveEditor(VSTGUI::CFrame&)` in `presentation_oracle.{h,cpp}`, and the
  hook is a lambda that only calls it. This file needs the table and the test access for `failApplyOn`; the oracle files need
  neither, so section 7.7 can forbid both there. The oracles include the helper's `presentation_element_table.h` (key words) and
  `presentation_overlays.h` (the overlays' classes) in place of the plugin's `controller/presentation_schema.h`.
- **The two `…WrongKey` cases** keep one static copy of the rows with the wrong key. Their `openEditor` hook calls
  `PresentationTestAccess::rebind`, which calls `rebindRows`, after every open, because a new editor binds the real table (SC-014).
- `FX/tests/fixture_frame_list.h`: the short list of nine elements, written by hand. It includes the walker, VSTGUI and the standard
  library, and nothing of the fixture.
- `FX/tests/fixture_conformance_test.cpp`: hooks over `FixtureSession` and `FixtureTestAccess`, and class `BrokenFixture`, an
  `IPresentationTransport` in front of the real one that changes one answer or event, plus replaced hooks. For the negatives with
  two popups and two tooltips it adds a made-up second one to the schema and the state, because the fixture has one of each.
  `zoom = NoZoom{}`. The fixture stays headless.
- Profundum's `PresentationSession` gains `WhichEditor`, `openSecondEditor`, an event observer and raw events, as Seraphis' has
  (`SE/tests/unit/presentation/presentation_session.h`).

### 3.16 The fixture's section (FR-056)

| File | Change |
|---|---|
| `FX/src/fixture_ids.h:33` | `kFixtureSchemaRevision = 3` |
| `FX/src/fixture_provider.cpp:85-117` | a ninth `ElementSpec` after the eight of today and before the probe variant's: `main.header_section`, Section, "Header", no parent, `highlight` and `clear_highlight`. The state builder writes `expanded` only for the panel (:1049), so the section has none. A change that sets it is answered `unsupported_action`, because the element offers no `expand` (:815) |
| `FX/src/fixture_controller.cpp:413-456` and the list of view names | the custom view `main.header_section`, a plain `CView` |
| `FX/resources/editor.uidesc`, `resources/probe/editor.uidesc` | one sheet, `EV/xslt/fixture-header-section.xsl` (section 9.2) |
| Tests and snapshot | exactly the list of FR-056 (spec :457-469). The case name `KrateDemoFixture_GatedSchemaHasEightElements` (`fixture_schema_test.cpp:158`) becomes `…HasNineElements`; Phase 12's plan and tasks quote the old name and stay as they are |

The snapshot is made as in `specs/krate-demo-phase12/evidence/records/snapshots.md`, step 2: `init` and `metadata` twice, in two new
projects under `F:/tmp/krate-demo-phase17/`, `cmp` equal, then copied and its hash put into the README. Record:
`EV/records/snapshot.md`.

### 3.17 Tools

**`tools/lint-plugin-presentation.js`** follows `tools/lint-process-allocation-probe.js` (`filesUnder`, `codeOnly`, `codeOnlyCmake`,
self-test on temporary trees).

```js
const ALLOWED = Object.freeze(['disrumpo', 'gradus', 'innexus', 'iterum', 'membrum', 'ruinae', 'vorago']);   // DS7
function checkTree(root, listed) /* -> [{ plugin, rule, text }] */
// rules: no-call | call-not-registered | stale-entry | entry-without-directory | entry-not-allowed | bad-list
```

The list file is `{ "plugins": ["disrumpo", …] }`; any other shape is `bad-list`. `--self-test`, `--root <dir>` (for SC-019's copy),
no argument = check. Exit 0, 1, 2. Last line on success: `lint-plugin-presentation: OK (9 plugins, 7 listed)`.

**`tools/lint-demo-plugin-names.js`** gains `elementIds(root)`, `stringLiterals(relPath, text)` and `findIdHits(...)`:
- Source 1: for each plugin the `presentation-schema.r<N>.txt` with the highest N. Missing or without an identifier = exit 2.
- Source 2: `kElements` of `fixture_provider.cpp`. It holds no identifier as text: its entries name constants
  (`.id = kControlsTab`, :103), which are defined above it (:47-54, the probe variant's at :57-58). So the script reads `.id =` or the
  first member of each entry, the entries of the `KRATE_DEMO_FIXTURE_PROBE_POPUPS` block included, and resolves the name through the
  `constexpr std::string_view k… = "…"` definitions of the same file. An entry that does not resolve, or fewer than nine entries
  outside that block, = exit 2. Labels and `.relatedParameter` are never read as identifiers.
- Files: `targetFiles` (:59-69) minus `apps/krate-demo/authoring/FORMAT.md`.
- Literals: `.ts`, `.js`, `.mjs`, `.h`, `.cpp` by a small scanner (quotes, template text, raw strings); `.json` strings; any other
  file has no literals of its own and counts as one text.
- **An identifier with a dot** is a hit as a whole token anywhere in a literal or in such a text. A whole token = no `[A-Za-z0-9_.]`
  before or after it, a sentence's final dot excepted.
- **An identifier without a dot** (today only Seraphis' `drawer`) is a hit only when a whole string literal, or a whole JSON string,
  equals it. It is not searched in files without string literals.
- Self-test, hits: `"main.about_tab"` and `"drawer"` in a `.ts` file; `R"({"elementId":"page.main"})"` in a `.cpp`; `"main.about_tab"` in a
  `*.schema.json` and in `patterns/`; `page.main` in a `.md` file. Clean: an identifier in a `*.test.ts`; `"main.about_tab_extra"`;
  `"the drawer is open"` in a `.ts` file; the word `drawer` in a `.md` file. Exit 2: a listing without an identifier; an entry of
  `kElements` whose constant has no definition; eight entries.
- The last line becomes `… (<files> files, <n> plugin names, <m> element identifiers)`; `m` must be more than 500.

---

## 4. Contracts

| Schema | Version | Change | Where the version is checked |
|---|---|---|---|
| `urn:krate-demo:presentation:v1:*`, C++ header, `v1.lock.json` | 1.0 | none | `negotiate_presentation_version` |
| Profundum's and Seraphis' schema | `schemaRevision` 1 | none; listings byte-identical | request guards; Phase 12's catalog comparison |
| The fixture's schema | `schemaRevision` 2 → 3 | one section more | request guards; `metadata-fixture.test.ts` |
| `lint-plugin-presentation-baseline.json` | no version; a closed shape | new | the lint |
| Demo file, catalog, host protocol, `FORMAT.md` | as they are | none | not touched |

New element as it goes over the wire (the shape is `element.schema.json`, unchanged):

```json
{ "elementId": "main.header_section", "type": "section", "label": "Header",
  "actionTypes": ["highlight", "clear_highlight"] }
```

`presentation-api.md` gets proofs and pointers only (FR-046): each Phase 17 row of "Proved by" (:924-950) names its check from
section 3.14, the line at :908 and the rows lose the old roadmap line numbers, "Packaging" (:1147) names the helper target and the
guide. No JSON-RPC method, payload or host-protocol message changes.

---

## 5. Error model

| Where | Failure | Answer |
|---|---|---|
| Table | any `TableProblem` | the service does not start; `kNotInitialized`; the plugin's own test is red |
| Row without exactly one view | action on it | `action_execution_failed`, reason `view_not_bound`; the row is in `unboundRows()` |
| Element covered or in a collapsed panel | `highlight`, `show_tooltip`, `open` | `action_execution_failed`, `element_not_shown` |
| Panel not at its position after the move | `expand`, `collapse` | `action_execution_failed`, `panel_not_moved`; never `completed` |
| A panel leaves no single rectangle of an element | `highlight`, `show_tooltip`, `open`; or the panel's move, when the element is highlighted or has the tooltip or the open menu | `action_execution_failed`, `panel_shape_not_served`; nothing drawn, nothing moved |
| Menu | does not open, does not close, closed by the user | `popup_not_shown`, `popup_not_closed`, `closed_by_user`, as today |
| Request | the contract's ten codes | in the order of the eight steps |
| Service stopped | any call | `kNotInitialized` before a lock is taken |
| Probe | a hook, a check or a wait | a `ConformanceFinding`; the group goes on with its next check |
| Scripts and lints | | exit 0 passed, 1 a check failed, 2 usage or precondition |

No helper function lets an exception out: every entry the host or VSTGUI calls is `noexcept` or catches, as today.

---

## 6. Dependencies

| What | Version | Source |
|---|---|---|
| New npm packages | **none**; `apps/krate-demo/package.json` does not change | |
| Node.js (scripts, `node --test`) | 24 (`demo-ci.yml:57-59`; this machine v24.23.0) | https://nodejs.org/docs/latest-v24.x/api/test.html |
| Catch2, nlohmann/json, VST3 SDK, VSTGUI | as vendored or fetched today | the root `CMakeLists.txt`, `extern/vst3sdk/` |
| `CVSTGUITimer` | vendored | `extern/vst3sdk/vstgui4/vstgui/lib/cvstguitimer.h:17-29` |
| `COptionMenu::popup` with callback, `getLastResult` | vendored | `lib/controls/coptionmenu.h:276-294` |
| `beginModalViewSession`, `endModalViewSession`, `getModalView` | vendored | `lib/cframe.h:80-97` |
| `VST3Editor::getUIDescription`, `IVST3EditorDelegate::didOpen`, `willClose` | vendored | `plugin-bindings/vst3editor.h:41-54, :135` |
| `kCViewTooltipAttribute` | vendored | `lib/cview.h:42` |
| `frameDesignRect` | repo | `plugins/shared/src/ui/editor_zoom.h:56` |
| .NET `XslCompiledTransform`, through PowerShell 7 | 7.6.11 on this machine | https://learn.microsoft.com/dotnet/api/system.xml.xsl.xslcompiledtransform |
| FFmpeg with `ddagrab` (lane W17 only) | the one Phases 11 and 13 use | their lane scripts |

No model, speech or MCP library. `tools/lint-demo-no-ai.js` stays green.

---

## 7. Test plan

### 7.1 Lanes

| Lane | Command |
|---|---|
| **NATIVE** | the first command of spec :599-603 on `profundum_tests seraphis_tests shared_tests` |
| **FIXTURE** | the second (spec :608-612) on `krate_demo_fixture_tests` |
| **HOST** | the second command's options with `--filter '[krate-demo][host][presentation]~[.]'` on `krate_demo_host_tests` |
| **ORCH** | in `apps/krate-demo`: `npm test`, `npm run typecheck`, `npm run lint`; and the host command below |
| **SOURCE** | `node --test "specs/krate-demo-phase17/evidence/*.test.mjs"` and `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"` |
| **LINTS** | the ten of SC-027, the new lint, `lint-demo-plugin-names.js`, `lint-gate-mirrors-ci.js`, `lint-test-scope.js`, `lint-tidy-scope.js` |

ORCH's host command, on one line in Git Bash. Both variables are needed: without them the file throws at collection
(`apps/krate-demo/tests/host-real/real-host-env.ts:15-27`). It loads the fixture from the ON tree and opens no editor.

```bash
KRATE_DEMO_HOST_EXE=F:/projects/iterum/build/krate-demo-probes/bin/Release/krate_demo_host.exe KRATE_DEMO_FIXTURE_VST3=F:/projects/iterum/build/krate-demo-probes/VST3/Release/KrateDemoFixture.vst3 npm run test:host -- tests/host-real/metadata-fixture.test.ts
```

**`presentation-fixture.test.ts` is in no gate.** It opens a real editor window, and only with `KRATE_DEMO_PRESENTATION_EDITOR=1` (:24-27,
:92). Phase 12 ran it in lane C12 only. Here the main loop runs it in lane W17 (section 10). No agent sets that variable.

Every case: failing test first. Rectangles compare with a tolerance (0.01 design units, 0.05 window pixels), never bit-exact.
No new case is `[wallclock]` or `[long]`; the hidden listing writers (`[.][presentation-listing]`) stay hidden and are not run.

### 7.2 New native cases

| Executable | Case | Tags | Proves |
|---|---|---|---|
| `shared_tests` | `Shared_PresentationTableCheck` | `[presentation][helper]` | SC-003: one bad table per `TableRule`, row and rule named; the made-up editor's tables accepted; `kNotInitialized` with a refused one |
| | `Shared_PresentationTableShapes` | same | SC-003: seven shapes; `selectedTab` present exactly with a top-level group |
| | `Shared_PresentationRectSources` | same | SC-003: three sources against rectangles written by hand; unbound rows listed |
| | `Shared_PresentationViewKeys` | same | SC-034: each key alone and combined; fits none; fits two |
| | `Shared_PresentationPanels` | same | SC-035, a table with panels A and B. Expanding one leaves the other collapsed. For each panel on its own: its reported state, the availability of its content, `set_presentation_state`, capture and restore, reset. Shown part of an element of A with B collapsed and with B expanded over it, and of an element outside both. A panel that stays gives `panel_not_moved` and no `action_completed` |
| | `Shared_PresentationPanelShapes` | same | FR-058, section 3.7, against rectangles written by hand. A panel from below, above, left and right; one that covers all; one that covers nothing. The side panel x 700-900, y 0-600 over an element x 650-750, y 100-200 leaves x 650-700. A corner, a strip through the middle and a hole give `panel_shape_not_served`, for a highlight and for an `expand` over a highlighted element, and the panel does not move |
| | `Shared_PresentationHelperViewRoster` | same | FR-017: exactly the two view classes in the helper's headers, seeded negatives |
| `profundum_tests` | `Profundum_PresentationQueuedAfterClose` | `[profundum][presentation][lifecycle]` | FR-016, FR-013 row 1 |
| | `Profundum_PresentationTwoEditors` | same | FR-016, FR-013 row 3, SC-008 |
| | `Profundum_PresentationTable` | `[profundum][presentation]` | `checkElementTable` empty, unbound rows empty (FR-009) |
| | `Profundum_PresentationConformance` | `[profundum][presentation][conformance]` | SC-005 |
| | `Profundum_PresentationWrongKey` | same | SC-014 |
| `seraphis_tests` | `Seraphis_PresentationTable`, `…Conformance`, `…WrongKey` | as above | the same |
| `krate_demo_fixture_tests` | `KrateDemoFixture_PresentationConformance` | `[krate-demo][fixture][conformance]` | SC-011, SC-036 |
| | `KrateDemoFixture_ConformanceNegatives_Interface`, `_Behaviour`, `_Schema`, `_Lifecycle`, `_Threading`, `_Hooks` | same | SC-013, SC-036, FR-039 |
| | `KrateDemoFixture_ConformanceNegatives_CoverEveryCheck` | same | FR-039: the names the negatives expect and the names in `kConformanceChecks` are the same set, compared in both directions |

- **Negatives.** One table of `{ name, break, group, expected check, expected element }`; one section per row. Each section first runs
  the group unbroken (0 findings) once per case, then broken, and expects the named check among the findings. The 27 rows of
  FR-046, the extra ones of SC-013 and SC-036, and the table below are in it. Which check each row of FR-046 expects stands in the
  contract's table, so SC-021 can compare.
- **Every check has a negative** (FR-039); there is no exception. The checks that FR-046, SC-013 and SC-036 leave without one:

  | Check | What the wrapper or a hook breaks |
  |---|---|
  | `discovery.version` | a version range without major 1 is accepted |
  | `schema.valid` | an element has an identifier that breaks the rules |
  | `errors.code` | an unknown element is answered with `element_unavailable` |
  | `errors.state_unchanged` | a refused request selects another tab |
  | `bounds.limit` | `durationMs` 600001 is accepted |
  | `bounds.unknown_operation` | an operation name outside the eleven gets an answer |
  | `tabs.selected` | `select` completes and the old tab is still the one shown |
  | `panels.moved` | `expand` completes and the panel is still collapsed |
  | `scroll.in_view` | after `scroll_to` the reported `scrollFraction` is not the live view's |
  | `events.order` | the terminal event comes before the state event |
  | `events.failure` | a failed action is reported `completed` in its event |
  | `highlight.failed` | the apply of one element fails during the highlight sweep (SC-014 shows the same in the products) |
  | `schema.related_parameter` | the walk gives a view a parameter that its element does not name |
  | `lifecycle.status` | the status says "open" after the editor has closed |
  | `lifecycle.new_editor` | the second editor starts on the tab the first one had left |
  | `lifecycle.concurrent` | one call from the second thread returns `kResultOk` with an empty document |
  | `lifecycle.references` | the reference count is one higher at the end |
  | `audio.counter_blind` | the seeded violation does nothing, once for each of the two counters |
  | `checks.not_run` | a report in which one due check has the count 0 |
- **The fixture's own case** also asserts that every name in `kConformanceChecks` outside the row "any" has a count above 0, except
  `schema.composite`: the fixture has no composite. Profundum's case asserts that one for its two sections. No name depends on the
  zoom, because `highlight.rect` also runs at 100 %.
- **VSTGUI in `shared_tests`.** Every case of `test_presentation_helper.cpp` that builds a frame, a view or a font calls
  `Krate::TestSupport::ensureVstguiInitialized()` first (`tests/test_helpers/editor_lifecycle_harness.h:56-61`), so no case depends on
  one that ran before it in the shard.
- **SC-014** runs the highlight sweep alone (`runHighlightChecks`, a part of the behaviour group) with one wrong key and expects
  exactly one finding, `highlight.failed`, with that element and `view_not_bound`. The rows: a control of Profundum outside
  `section.motion` and `section.morph_modulation`, and a control of a drawer page of Seraphis.
- **SC-008 red run.** On the unmoved code the two cases run by name; output to `EV/records/red-fr016.txt`. A crash counts as red and
  is recorded as such.

### 7.3 FR and SC to proof

| FR / SC | Where | How it is asserted | Lane |
|---|---|---|---|
| FR-001, SC-001 | `EV/guide.test.mjs` | ten rows, paths exist, six type names declared in the contract header | SOURCE |
| FR-002, SC-002 | `EV/phase17-sources.test.mjs` | reads the CMake files; a seeded link of the host, the transport and the fixture core is red | SOURCE |
| FR-003, FR-004, FR-006, FR-008, FR-010, FR-011, FR-055, SC-004 | same file, one test per rule with its negative | text of the helper, the plugins, `dsp/`, the changed tests | SOURCE, LINTS |
| FR-005, FR-009, SC-003 | `test_presentation_helper.cpp`; `Profundum_` and `Seraphis_PresentationTable` | section 7.2; the probe does not call the table check (PD10) | NATIVE |
| FR-007 | conformance (lifecycle, threading), `EV/line-count.mjs` | no machinery in a plugin; counters; A17 | NATIVE, A17 |
| FR-012, FR-018, SC-009 | `EV/line-count.mjs` and its test | machinery = exit 1; line figures printed as JSON and in a table for `compliance.md` | SOURCE |
| FR-013, FR-016, SC-008 | 7.2 | red before, green after | NATIVE |
| FR-014, SC-007 | `Profundum_` and `Seraphis_PresentationSchemaRevision`, unchanged | byte-equal listing; `git diff` empty | NATIVE, SOURCE |
| FR-015, SC-006 | `EV/test-edits.md`, `EV/records/cases-{before,after}.txt` | `--list-tests "[presentation]"` before and after; a missing name must be in `test-edits.md` | NATIVE, SOURCE |
| FR-017, SC-010 | `Seraphis_Phase11_ViewSurface_…`, `Shared_PresentationHelperViewRoster` | product arms unchanged; the presentation arm says none | NATIVE and OFF tree |
| FR-019, FR-020, SC-015 | `EV/phase17-sources.test.mjs` | includes and identifiers of probe and walker, negatives (rule 1 of 7.7) | SOURCE |
| FR-021, FR-022, FR-038, SC-005 | the three conformance cases | 0 findings, `checks.not_run` among the possible ones; the printed line with the count of each check; times (7.6) | NATIVE, FIXTURE |
| FR-023 to FR-036, FR-039, SC-011, SC-013 | the three cases and the negatives | per check; `…_CoverEveryCheck` compares the two sets of names | NATIVE, FIXTURE |
| FR-037, SC-017 | `EV/phase17-sources.test.mjs`; the negative with a short guard | one wall-clock value, no sleep, no assertion on a duration | SOURCE, FIXTURE |
| SC-012 | `EV/vocabulary.mjs` and its test | planted logs; then the two closing gates | SOURCE |
| SC-016 | lane A17 | 0 AddressSanitizer reports | A17 |
| FR-040 to FR-043, SC-018 to SC-020 | the lint's self-test; `EV/records/lint-copy.md`; `lint-gate-mirrors-ci.js` | exit codes on the real tree and on two broken copies | LINTS |
| FR-044 to FR-048, SC-021, SC-022 | `EV/guide.test.mjs` | names, paths, groups, hooks, codes, principles; contract rows ↔ checks ↔ negatives; statements in `compliance.md` | SOURCE |
| FR-049 to FR-051, SC-023 | `lint-demo-plugin-names.js --self-test` and run | plus four plantings in a copy | LINTS |
| FR-052, SC-026 | `EV/phase17-sources.test.mjs` | blocks resolved as OFF, compared with the phase base; empty diffs | SOURCE |
| FR-053, SC-024, SC-025 | `EV/off-tree.mjs` and its test | both gates green; fingerprints equal; the four named cases ran; switches as section 11 says | OFF and ON tree, SOURCE |
| FR-054, SC-031 | CI | | CI |
| FR-056, SC-033 | the pinned tests; `presentation-fixture.test.ts` in W17 | red, then green; two equal snapshots; the engine's capture and restore on the real window | FIXTURE, HOST, ORCH, W17 |
| FR-057, SC-034 | `Shared_PresentationViewKeys`, source check | no key type and no matching below a plugin's `src/`; both tables and both oracles use the helper's key words (rule 4 of 7.7) | NATIVE, SOURCE |
| FR-058, SC-035 | `Shared_PresentationPanels`, `Shared_PresentationPanelShapes` | section 7.2 | NATIVE |
| FR-032, FR-059, SC-036 | the fixture's case and three `walk.*` negatives; the source check | list, walker and oracles are independent (rules 1 to 3 of 7.7) | FIXTURE, SOURCE |
| FR-060, SC-037 | `EV/records/start.md` | section 0.1 | main loop |
| SC-027, SC-028 | | exit codes; warnings and clang-tidy, section 8.5 | LINTS, NATIVE |
| SC-029, SC-030 | B17, W17 | section 10 | lanes |
| SC-032 | the session's settings check in every presentation case; `EV/test-profile.test.mjs` | byte-equal seeds; four red runs | NATIVE, SOURCE |

### 7.4 The 13 single calls (FR-022)

| Case (file) | Call that goes | Group that has it |
|---|---|---|
| Profundum `errors_test.cpp:420`, `:444`; Seraphis `:580`, `:609` | `checkErrors`, `checkBounds` | interface |
| Profundum `schema_test.cpp:560`; Seraphis `:749` | `checkDiscovery` | interface |
| Profundum `state_test.cpp:593`, `:595`; Seraphis `:742`, `:744` | `checkStateEqualsViews`, `checkEventRules` | behaviour |
| Profundum `lifecycle_test.cpp:726`; Seraphis `:863` | `checkLifecycle` | lifecycle |
| Seraphis `panel_test.cpp:720` | `checkPanel` | behaviour |

A section that held only the call goes with it; the case stays. The two checks "views without a row"
(`PR …schema_test.cpp:241-279`, `SE …schema_test.cpp:262-285`) ask the bindings and are replaced by the schema group; both are lines
in `test-edits.md`.

### 7.5 Edits of existing tests

Limited to includes, `Presentation::` instead of the plugin's namespace, `PresentationTestAccess`, key words in the oracles and the
calls above. `EV/test-edits.md` has one line per file. The clock tables, expected states and expected events are not touched. An
assertion that has to change is a stop: the implementer reports it and does not edit it.

### 7.6 The time limit (SC-005)

At the phase base nothing is changed, so a run scoped to the change would run nothing. The figure is therefore taken with the whole
tag, at both ends in the same way, by the **main loop** and not by an agent. **The gate command stands on one line,** because
`tools/hooks/guard-test-scope.js` judges line by line and takes a line without its `--filter` for a run with `[long]` cases (:87-97):

```bash
node specs/krate-demo-phase17/evidence/test-profile.mjs node tools/run-gate.js --bin build/krate-demo-probes/bin/Release --scope all --share 4 --out F:/tmp/krate-demo-phase17/gate-<HEAD> --case-times F:/tmp/krate-demo-phase17/cases-<HEAD>.tsv --filter '[presentation]~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]' profundum_tests seraphis_tests shared_tests # gate-all-ok: SC-005, the same run at the base and at the close # change-base: <ref>
```

**The hook at the phase base.** The working tree then differs from HEAD only in documents, and the hook blocks builds and test runs on
such a tree; `gate-all-ok` does not lift that. Its `# change-base: <ref>` is meant for a build folder that was last built from another
commit (:37-38). So:
1. `<ref>` at the base is **the commit the executables in the ON tree were last built from**: the `head` in the record of that build,
   or, without one, `git log -1 --before=<file time of the oldest of the three> --format=%H`. An executable that is not there yet does
   not count. The capped build of the three targets carries the same token. `start.md` records `<ref>` and
   `git diff --name-only <ref>`. Tried on 2026-12-26 by giving the hook both lines as text: blocked without the token, passed with
   `0f7f965ef`, the commit of lane O13's build of `seraphis_tests`.
2. If the hook still blocks, because nothing the compiler sees has changed since that build, only the user can allow the run, by
   starting the session with `KRATE_ALLOW_HEAVY_TESTS=1`. The main loop asks for that among the checks of section 0.1. Nobody sets
   the variable for the user, and nobody picks an older commit so that the hook passes.
3. `<ref>` at the close is the phase base: the whole phase is the change.

Compared: the largest time in `shard-times.tsv`. Each run twice, the smaller counts, nothing else running. Over the limit: first merge
sweeps, then one registered case per group, and the lint then demands every group function. No element, action or zoom step is
dropped. The spec's gate commands with `--base` stay the gates of the build stage.

### 7.7 Independence of the walker's lists and of the oracles

Rules of `EV/phase17-sources.test.mjs`, on code without comments, each with a seeded negative (SC-015, SC-034, SC-036, FR-032, FR-059):

1. The probe and the walker include no header of a plugin, of the helper or of the fixture and hold no element identifier.
2. `fixture_frame_list.h` includes no `fixture_*` header. It does not name `kElements`, `FixtureTestAccess`, a transport or
   `get_presentation_schema`. The list handed to `walkFrame` in `fixture_conformance_test.cpp` is the one of this header.
3. Both `presentation_oracle.{h,cpp}` do not include the plugin's `controller/presentation_schema.h` nor the helper's bindings, editor,
   provider or service header. They do not name `presentationTable`, `PresentationBindings`, `bindRows`, `viewOfRow`, `unboundRows`,
   `ElementModel`, `ElementTable`, `PresentationTestAccess`, or any class test that the plugin's `presentation_schema.h` declares (the
   script reads those names there). In each `presentation_conformance_test.cpp` the `walkEditor` hook only calls `walkLiveEditor`.
4. Both `presentation_schema.cpp` and both oracles use `ViewKey` and `EnclosingPlace` of the helper. No file below a plugin's `src/` and
   no oracle declares a type of its own for a key, a place or a class of view: today's `ViewKeyKind`, `ViewClass`, `ViewPlace` and
   `ViewType` are gone. No function below a plugin's `src/` takes a `ViewKey` or an `ElementRow` together with a view or a frame, which is
   what a matching function needs. An adapter that looks up its own strips, drawer or browser takes neither and is allowed.

---

## 8. Build integration

### 8.1 CMake

`plugins/shared/CMakeLists.txt`, inside the present `if(KRATE_PRESENTATION_API)` (:188-200):

```cmake
    # Krate Demo Phase 17: what two plugins have in common of the Presentation API. Needs VSTGUI, so it is not part of the
    # transport library, which the headless demo host links.
    add_library(krate_presentation_helper STATIC
        src/presentation/helper/presentation_element_table.cpp ... )      # ten sources
    target_link_libraries(krate_presentation_helper PUBLIC krate_presentation_vst3 KratePluginsShared)
    target_compile_features(krate_presentation_helper PUBLIC cxx_std_20)
    target_compile_options(krate_presentation_helper PRIVATE /W4 /permissive- /Zc:__cplusplus /wd4100 /wd4458)
```

- `PR/CMakeLists.txt:84-108`, `SE/CMakeLists.txt:63-87`: five sources each (`presentation_schema.{h,cpp}`,
  `presentation_parameter_texts.h`, `presentation_adapter.{h,cpp}`), and `krate_presentation_helper` PUBLIC in place of
  `krate_presentation_vst3`, which comes with it.
- `plugins/shared/tests/CMakeLists.txt:137-153`: `test_presentation_helper.cpp`, link `krate_presentation_helper`, and a definition
  with the helper's source folder for the roster case.
- `PR/tests/CMakeLists.txt:170-192`, `SE/tests/CMakeLists.txt:192-216`: the conformance check files out,
  `presentation_conformance_test.cpp` in; Profundum also gets its two-editor and table cases.
- `FX/tests/CMakeLists.txt`: `fixture_conformance_test.cpp`, `fixture_frame_list.h`. No other `CMakeLists.txt` changes.

### 8.2 `package.json`

No script and no dependency changes.

### 8.3 CI

- `.github/workflows/ci.yml`, after "Audio-thread allocation lints" (:252-258): step "Plugin presentation lint (conformance probe
  present)", self-test then check.
- `tools/hooks/guard-ci-gates.js`: two entries after the presentation guard's.
- `.github/workflows/demo-ci.yml:276`: `krate_presentation_helper` in the target list of `native-windows`. The present steps pick up
  the new cases: the fixture and shared suites through `ci-test-shard.js`, the plugins through their `[presentation]` steps. The
  identifier rule runs in the present plugin-names step (:190-202).

| CI job | Proves |
|---|---|
| `demo-ci.yml` `native-windows` | SC-031: helper built, the three conformance cases, warnings check, the ON bundle as positive control |
| `demo-ci.yml` `orchestrator-windows` | ORCH and the contract tests on Windows |
| `ci.yml` `build-windows` | SC-031: no presentation code in published bundles |
| `ci.yml`, job of the per-plugin lints | SC-031: the new step |

### 8.4 Scan roots

`tools/affected-tests.js:49`, `tools/header-consumers.js` and `tools/run-clang-tidy.ps1` (targets `shared` :204, `krate-demo`
:308-320) already cover every folder of this phase. `run-clang-tidy.sh` has the same `shared`, `profundum` and `seraphis` targets and,
on purpose, no `krate-demo` target, because Krate Demo is Windows only (`run-clang-tidy.ps1:33-36`). No change.

### 8.5 Builds and clang-tidy

One capped build at a time (`-m:2 /nr:false`). An agent builds only `krate_presentation_helper`, `shared_tests`,
`profundum_tests`, `seraphis_tests`, `krate_demo_fixture_tests`, `KrateDemoFixture`, `krate_demo_host`, `krate_demo_host_tests`.
**Never the target `Profundum` or `Seraphis`.** For SC-028 the object folders of the changed targets are removed first, by full
name, as `specs/krate-demo-phase13/evidence/off-tree.mjs` does. Clang-tidy: the four targets one after the other, with the
command of SC-028; the compile database must be one made with the option ON (`run-clang-tidy.ps1:36`).

---

## 9. Plugin-side changes

### 9.1 Files

| Plugin | Published build | ON build |
|---|---|---|
| Profundum | nothing: every changed line is inside the guard, or resolves to the old text | table, adapter, controller blocks, two repairs |
| Seraphis | nothing | table, adapter, controller blocks |
| The other seven | nothing | nothing; they are on the lint's list |

No parameter, state byte, preset, `plugin_ids.h`, processor, `MANUAL.md`, `CHANGELOG.md` or `version.json` changes. The look of a
published editor cannot change (SC-026), so no screenshots are made again.

### 9.2 `editor.uidesc`

No product plugin's file changes. The fixture's two files change by one sheet, `EV/xslt/fixture-header-section.xsl`: an identity
template and

```xml
<xsl:template match="view[@custom-view-name='main.about_tab']">
  <xsl:copy-of select="."/>
  <xsl:text>&#10;    </xsl:text>
  <view class="CView" custom-view-name="main.header_section" origin="270, 10" size="320, 24"/>
</xsl:template>
```

applied by `EV/xslt/apply.ps1` with `XslCompiledTransform`. Tried out for this plan on a scratch copy: the view lands where it
should, and the XML writer also joins attributes that stood on several lines, writes ` />`, adds a byte order mark and drops the
last line break. `apply.ps1` therefore writes UTF-8 without the mark, a line break after the declaration and at the end, CRLF as
today. Both files go through it, so rule 16 of `fixture-isolation.test.mjs` (:360-368), which compares them line by line, stays
green. A second run would add the view again: the script refuses when the view is already there.

### 9.3 Lints that must stay green

The ten of SC-027. Named because this phase could break them: `lint-presentation-api-guard.js` (no token in the helper),
`lint-audio-thread-allocations.js` (names, section 3), `lint-option-menu-popup.js`, `lint-odr.js`, `lint-plugin-editor-baseline.js`.

### 9.4 Documents

- `PR/CLAUDE.md` and `SE/CLAUDE.md`, section "Presentation API": file list, "the machinery is in `plugins/shared`", the gate
  command with `EV/test-profile.mjs`; `SE/CLAUDE.md:88-92` as FR-017 says.
- Root `CLAUDE.md`: one rule beside the other per-plugin probes, at most ten lines.
- The guide: the eleven parts of FR-044. Its tables (ten contents, hooks, checks, ten codes, ten principles) are what
  `guide.test.mjs` reads. Part 9 names what is not served: scroll containers, timed panels, and a panel that leaves no single
  rectangle of an element (`panel_shape_not_served`).

---

## 10. Lanes that need the user or the main loop

Entries in `EV/lanes.md`, in the form of `specs/krate-demo-phase16/evidence/lanes.md`. No agent runs one. Exit 0 passed, 1 failed, 2
refused. Scripts read no stdin and ask nothing.

| Lane | Who, first | Script | Record |
|---|---|---|---|
| **A17** (SC-016) | main loop; nothing else running | `lane-a17-asan.mjs` | `EV/records/lane-a17/` |
| **B17** (SC-029) | main loop; code committed; A17 passed | `lane-b17-build.mjs` | `EV/records/lane-b17/` |
| **W17** (SC-030) | **the user** unlocks the desktop, turns notifications off and agrees to the session; B17 passed for HEAD; FFmpeg | `lane-w17.mjs --check`, `--fixture`, `--judge`, `--restore` | `EV/records/lane-w17/` |
| **CI** (SC-031) | **the user** opens the one roadmap pull request | none | log lines in `compliance.md` |

- **A17.** Model: `lane-a13-asan.mjs` and Phase 11's `asan-lifecycle.mjs`. Configures `build-asan` with ASan and the option ON and
  both install switches OFF, reads them back, builds the three test executables in Release with debug information, puts the ASan
  runtime on PATH, runs `[presentation][lifecycle]` and the conformance cases of the plugins, and `[krate-demo][lifecycle]` and the
  conformance case of the fixture, through `run-gate.js` and the profile. Passes with 0 reports and the expected number of cases.
- **B17.** Model: `lane-b13-build.mjs`. Listing; ON bundles in the ON tree, with `krate_demo_host` and `KrateDemoFixture`, which W17 uses; OFF bundles in `F:/tmp/krate-demo-phase17/off-bundles`
  (configured by the script, switches OFF, dependencies from the present tree's `_deps`, no download); `check-presentation-absent.js`
  on four bundles; pluginval 5 on the two ON bundles by path with a redirected profile; listing equal; switches read again. It
  deletes its own tree by full name at the end. Last line as in SC-029.
- **W17, the fixture's window** (FR-056, SC-033). `lane-w17.mjs --fixture`, after `--check` and before step 2. It runs `npm run test:host --
  tests/host-real/presentation-fixture.test.ts` in `apps/krate-demo` with the two variables of section 7.1 and
  `KRATE_DEMO_PRESENTATION_EDITOR=1`, on B17's binaries. It refuses when B17 has not passed for HEAD. Record:
  `fixture-window.log` and `fixture-window.json` with HEAD and the exit code. `--judge` passes only when that record is green for HEAD,
  and `result.json` repeats it.
- **W17, the plugins' windows.** The six steps of spec :807-825. Phase 11's window script needs lane B11 to have passed for the same HEAD
  (`specs/krate-demo-phase11/evidence/lane-common.mjs:62`), Phase 13's needs B13 (`lane-w13-window.mjs:506`), and both build
  scripts refuse uncommitted sources (`lane-b11-build.mjs:73-82`). So **no commit is made between step 1 and step 6**. The main loop
  opens all 66 PNG files. The restore names the four folders one by one: `git restore` for tracked files, and it deletes only files
  that `git ls-files --others` lists inside them.
- **Order:** code committed, A17, B17, W17, CI. A change after a lane makes it run again.
- **Not needed:** pluginval and `gen-screenshots.js` on the published build, the CPU lane, an authoring trial, voice files
  (reasons: spec :833-837).

---

## 11. Safety

- **Loading.** Tests build processor and controller in process. Lanes load bundles from a build tree by explicit path. Nothing is
  read from a system VST3 folder except its listing in B17.
- **Installing.** No agent builds a product bundle.
  - A17 and B17 refuse when an install switch of a tree they build in is not OFF, and read it from the cache again after the build.
  - `EV/off-tree.mjs` works as Phase 13's (`specs/krate-demo-phase13/evidence/off-tree.mjs:4-5` and its `TREES`). Of the OFF tree it
    requires only `KRATE_PRESENTATION_API=OFF`. That tree is the user's product tree and has both install switches ON
    (`CMakeCache.txt:1144, :1147`). The script leaves them as they are, never configures the tree, and fails when the build changed
    one. Nothing is installed, because its targets there are a constant, `profundum_tests seraphis_tests shared_tests`; its test
    fails when any other target, a bundle above all, is in it. No CMake file of the three makes a test target depend on a bundle.
  - Of the ON tree it requires the option ON and both switches OFF, before and after the build.
- **Settings.** Each presentation session redirects the settings folder (`tests/test_helpers/scoped_settings_dir.h`) and seeds the
  update state. Each gate runs in the profile of `test-profile.mjs`: a new `APPDATA` and `USERPROFILE` under
  `F:/tmp/krate-demo-phase17/`, seeds for **both** plugins, red when either changed or is missing. The zoom is set only in there.
- **Files.** Tests write to a temporary folder; scratch is `F:/tmp/krate-demo-phase17/`, deleted at the close by its full name; the
  lint tests work on copies.
- **Stopping.** The probe's scope guard ends notes, joins threads, closes the editor and terminates, also after a finding. The window
  lanes use the session's own shutdown, then its kill. Nothing plays through an audio device.
- **Never in a test:** `ShowWindow`, `SendInput`, `mouse_event`, `keybd_event`, a menu of the platform, a request to the update
  server, a bundle from a system folder. SC-004 checks the first four.
- **Coordinates** stay inside the test process; the text of a finding names the element and the distance is not in it.

---

## 12. Risks

| # | Risk | Mitigation |
|---|---|---|
| R1 | Phase 16 stays open, or someone starts early | section 0.1; the build stage's first task is `start.md`, and it stops when a check fails |
| R2 | The move changes behaviour nobody asked for | Seraphis' copy is the base; one plugin at a time with its whole `[presentation]` set green; listings byte-equal; section 3.12 is written before the code |
| R3 | A helper name is read as audio path | the name rule in section 3; the lint after G2 |
| R4 | The conformance case is too slow; Profundum's slowest shard once took 254.7 s | one sweep; highlights in groups; 7.6 measures; the split per group is prepared |
| R5 | The stricter probe finds a real defect in the fixture or a plugin | in the fixture: repaired there. In a plugin: repaired in the helper with a row in 3.12. The check is not weakened. A change visible to a host is a stop and a question |
| R6 | The probe agrees with the helper because both have the same mistake | the fixture shares no code with it (DS2); the oracles are hand-written, and 7.7 checks that neither they nor the lists read the table or the bindings; every check has a negative, and a case compares the two sets of names (7.2) |
| R7 | Two editors in Profundum: a stale pointer | `forgetViewsIn` clears by frame; the two-editor case also runs under A17 |
| R8 | Guarded changes alter the published plugin | `#if/#else` around the function head; SC-026 compares the resolved text; fingerprints |
| R9 | W17 is interrupted and the old evidence stays overwritten | `--check` first, `--restore` by hand at any time; the originals are in git |
| R10 | `shared_tests` builds views or measures text without a platform factory and crashes | every such case calls `ensureVstguiInitialized()` first (7.2), as `test_adsr_expanded_overlay.cpp:55` and `test_preset_description.cpp:261` do; the frame itself is made as in `test_oscillator_type_selector.cpp:281`; the look is passed in; no pixel is compared |
| R11 | `native-windows` passes its 60 minutes | the ON gate's measured time is recorded; splitting the job is a follow-up, not done silently |
| R12 | The lint blocks later plugins | intended (DS7); the guide's part 7 says what to do |
| R13 | An older record or document names a deleted file | records of closed phases are not edited; `CLAUDE.md` files and the contract are, and `guide.test.mjs` checks their paths |

---

## 13. Plan decisions and open questions

- **PD1.** Seraphis' copy is the base of the helper. It is the later one, and rows 1 to 3 and 5 to 7 of FR-013 are its behaviour.
- **PD2.** The facade takes a frame, a look and an adapter, not a `VST3Editor`. Only the service knows the editor class. Without that
  the made-up tables of SC-003 and SC-035 would need a whole plugin.
- **PD3.** The preset browser is marked in its row, instead of "the popup without a menu". Otherwise a popup with a wrong key would
  silently be taken for the browser.
- **PD4.** With several panels, the later one in the table lies above the earlier one. A panel may cover an element from any side, as long
  as one rectangle is left. Every other shape is refused with `panel_shape_not_served`, because a highlight is one rectangle and DS3
  says never to serve wrongly. No plugin has such a shape today.
- **PD5.** FR-012 lets the controllers' guarded blocks change only for names and signatures. Rows 1 and 3 of FR-013 and SC-008 ask
  for more in Profundum: `didOpen` and `willClose` must know which editor they are about. The guarded change of section 3.11 is
  that minimum. It counts among "the rest" in the line count, and `compliance.md` names it. G0 amends the bullet of FR-012 to say so
  (section 0.2), so that its compliance row can be met as written.
- **PD6.** The base time is measured with the whole tag, because a scoped run at the phase base would run nothing. The test-scope hook is
  met with its own token in its documented meaning, or by the user's permission, never by a made-up reference (7.6).
- **PD7.** `checkElementTable` replaces the compile-time checks of both tables. The cost: a wrong table is seen by a test and not by
  the compiler. The gain: a later plugin writes no checks.
- **PD8.** Oracles write their own class tests. If they used the plugin's, a wrong test would agree with itself.
- **PD9.** Commits of this phase have the words `phase 17` in their subject, so that SC-026 can leave out commits of other phases
  below `apps/krate-demo/`.
- **PD10.** `checkElementTable` is called by `shared_tests` and by one case of each plugin, not by the probe. FR-009 said the probe calls
  it too, but FR-019 forbids the probe the helper's headers, and that independence is worth more. The probe finds a wrong table from
  outside: `schema.valid`, `schema.element_shown` and `highlight.failed`. G0 corrects FR-009 (section 0.2).
- **PD11.** The walk of a product plugin is a function of its oracle, not of the file with the hooks, so that a plain text rule can keep the
  table, the bindings and the test access out of it (3.15, 7.7).

**Open questions:** none. Whether the build stage may start before Phase 16 is closed is the user's to say; without a word from the
user it waits (FR-060).

---

## Review notes

Every issue of the first review is resolved in the text above. In two places the solution is not the proposed one:

1. **The hook at the phase base (7.6).** The proposal was `# change-base: <commit before Phase 16's last code change>`. The hook gives that
   token one meaning, a build folder last built from another commit, and says that otherwise only the user can lift its rule. A
   reference chosen so that the hook passes would go round it. So the plan uses the commit the executables were really built from, and
   asks the user when nothing has changed since.
2. **Corrections of `spec.md`** (FR-009, FR-012, FR-058, SC-033 and the places that repeat them) are written out in section 0.2 as part of
   step G0 and are not made by this revision, which changes `plan.md` only.
