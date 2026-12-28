# Thread Safety and Editor Lifecycle

## The Problem

**CRITICAL**: `setParamNormalized()` can be called from **ANY thread**:
- User interaction → UI thread
- Automation → host thread (could be audio thread!)
- State loading → background thread
- Host sync → any thread

**VSTGUI controls MUST only be manipulated on the UI thread.** Calling `setVisible()` or any other control method from a non-UI thread causes:
- Race conditions
- Host hangs and crashes
- Undefined behavior

---

## The WRONG Pattern (Thread Safety Violation)

```cpp
// BROKEN - DO NOT DO THIS
Steinberg::tresult PLUGIN_API Controller::setParamNormalized(
    Steinberg::Vst::ParamID id,
    Steinberg::Vst::ParamValue value) {

    auto result = EditControllerEx1::setParamNormalized(id, value);

    // Thread safety violation - setParamNormalized can be called from any thread!
    if (id == kTimeModeId) {
        bool shouldBeVisible = (value < 0.5f);
        delayTimeControl_->setVisible(shouldBeVisible);  // CRASH!
    }

    return result;
}
```

**Why This Crashes:**
1. Automation writes parameter changes → calls `setParamNormalized()` on audio thread
2. Audio thread calls `setVisible()` on VSTGUI control
3. UI thread is simultaneously rendering the control
4. Race condition → crash or hang

---

## The CORRECT Pattern (a Watcher per Editor Window)

UI code that follows a parameter is an `IDependent` of it. Don't write that class, and don't keep one in the controller: `Krate::Plugins::EditorWindows` makes one for each editor window and stops it when that window closes. In the `opened` hook (see "Integration in Controller"):

```cpp
window.watch({getParameterObject(kTimeModeId)}, [this](EditorWindows::Window& shown, ParamID id) {
    if (auto* control = shown->delayTimeControl.get()) {  // a ViewSlot: null once VSTGUI deleted the view
        control->setVisible(getParamNormalized(id) < 0.5);
        control->invalid();
    }
});
```

`watch` calls the function at once, so that the window shows the start value, and then at every change until the window closes. In real code: `Controller::windowOpened` of Iterum, `Controller::watchParameters` of Disrumpo.

---

## How It Works

1. **Parameter Registration**: `window.watch` makes a `WindowWatcher` (`plugins/shared/src/ui/window_watcher.h`), which
   calls `addDependent(this)` on each parameter that it watches

2. **Synchronous delivery**: `Parameter::setNormalized` calls `FObject::changed()` on a changed value
   (`vstparameters.cpp:73-77`), which calls `UpdateHandler::triggerUpdates` (`fobject.cpp:196-202`): every
   dependent's `update()` runs at once, inside the call, on the calling thread. Nothing is queued.

3. **Why that is safe**: `IEditController::setParamNormalized` is a `[UI-thread & Connected]` call
   (`ivsteditcontroller.h:521-525`), and every other caller of `setNormalized` in a controller (an edit sink, a
   Copy button, `editParamWithNotify`) runs on the UI thread too, so `update()` runs on the UI thread.

4. **Deferred delivery is explicit**: only `deferUpdate()` queues to the UpdateHandler's deferred list, delivered on a
   later `triggerDeferedUpdates`. `watch` does not use it for the start value: it would notify every other dependent
   too, so also the other windows.

---

## Integration in Controller

A host may open two editor windows of one plugin instance, and both share the controller. So the controller never knows "the" editor. It has one window member, `Krate::Plugins::EditorWindows` (`plugins/shared/src/ui/editor_windows.h`), which holds one set of `EditorViews` per window.

| Lives | What |
|-------|------|
| Once per controller, a plain member | Parameters, state mirrors, processor data, the clipboard, "the value chosen last" |
| Once per window, in `EditorViews` or held by `EditorWindows` | View pointers (`ViewSlot`), the selection and the page, overlays, the update banner, watchers, listeners |
| Never shared between two instances | Anything that can change: no mutable `static` or global |

The worked example is Vorago (`plugins/vorago/src/controller/`), shortened:

```cpp
// editor_views.h - what the controller keeps of one editor window
struct EditorViews {
    Krate::Plugins::ViewSlot<UI::EcosystemView> ecosystem;  // null from the moment VSTGUI deletes the view
    Krate::Plugins::ViewSlot<Krate::Plugins::ArcKnob> gravityKnob;
    Krate::Plugins::ViewSlot<VSTGUI::CTextLabel> gravityLabel;

    int page = 0;  // the page that this window shows
};

// controller.h, private members
using EditorWindows = Krate::Plugins::EditorWindows<EditorViews>;

EcosystemFrame cachedFrame_{};                              // processor data: once, shown by every window
Steinberg::Vst::Parameter* anchorParamObserved_ = nullptr;  // non-null only while a dependent
int activePage_ = 0;                                        // the page chosen last: a new window starts with it
bool gravityInert_ = false;

EditorWindows windows_;
```

```cpp
// controller.cpp - the hooks are the only place with window logic; initialize() calls this
void Controller::configureWindows() {
    EditorWindows::Hooks hooks;
    hooks.created = [this](EditorWindows::Window& window) { window->page = activePage_; };
    hooks.firstOpen = [this] {  // 0 -> 1 windows
        anchorParamObserved_ = parameters.getParameter(kResonanceAnchorModeId);
        if (anchorParamObserved_ != nullptr) {
            anchorParamObserved_->addDependent(this);
        }
        updateGravityInert();
    };
    hooks.opened = [this](EditorWindows::Window& window) {  // every window: its overlays and the present state
        if (window.frame() != nullptr && presetManager_ != nullptr) {
            Krate::Plugins::addPresetBrowser(*window.frame(), *presetManager_, makeVoragoPresetTabLabels());
        }
        refreshGravityDisplay(window);
        if (updateChecker_) {
            updateChecker_->checkForUpdate(false);
        }
    };
    hooks.lastClose = [this] {  // 1 -> 0 windows, never at every close
        if (anchorParamObserved_ != nullptr) {
            anchorParamObserved_->removeDependent(this);
            anchorParamObserved_ = nullptr;
        }
    };
    windows_.configure(std::move(hooks));
}

void Controller::didOpen(VSTGUI::VST3Editor* editor) { windows_.didOpen(editor); }

void Controller::willClose(VSTGUI::VST3Editor* editor) {
    Krate::Plugins::closePresetBrowserIn(Krate::Plugins::frameOf(editor));  // looked up in the frame, never cached
    windows_.willClose(editor);
}

tresult PLUGIN_API Controller::terminate() {
    windows_.terminate();  // a host may never have called willClose
    return EditControllerEx1::terminate();
}

// Views are made for one editor, so they go into the set of that editor
VSTGUI::CView* Controller::createCustomView(VSTGUI::UTF8StringPtr name, const VSTGUI::UIAttributes& attributes,
                                            const VSTGUI::IUIDescription*, VSTGUI::VST3Editor* editor) {
    // ... viewRect from the attributes ...
    if (std::strcmp(name, "EcosystemView") == 0) {
        auto* ecosystem = new UI::EcosystemView(viewRect, &cachedFrame_);
        windows_.of(editor)->ecosystem = ecosystem;
        return ecosystem;
    }
    return Krate::Plugins::createSharedEditorView(name, attributes, updateChecker_.get(), VERSION_STR,
                                                  windows_.banner(editor));
}

// A click acts on one window. The sub-controller got its editor in createSubController and names it here
void Controller::setActivePage(VSTGUI::VST3Editor* editor, int page) {
    activePage_ = std::clamp(page, 0, UI::kVoragoPageCount - 1);
    windows_.of(editor)->page = activePage_;
}

// A parameter reaches every window
void PLUGIN_API Controller::update(FUnknown* changedUnknown, int32 message) {
    EditControllerEx1::update(changedUnknown, message);
    if (anchorParamObserved_ != nullptr && message == IDependent::kChanged &&
        FCast<Parameter>(changedUnknown) == anchorParamObserved_) {
        updateGravityInert();
        windows_.forEach([this](EditorWindows::Window& window) { refreshGravityDisplay(window); });
    }
}

void Controller::refreshGravityDisplay(EditorWindows::Window& window) const {
    if (auto* label = window->gravityLabel.get()) {
        label->setText(gravityInert_ ? kGravityInertLabel : kGravityLabel);
        label->invalid();
    }
}
```

Vorago derives one value from the parameter (`gravityInert_`), so the controller itself is the dependent, once for all windows. When only views follow the parameter, `window.watch` in `opened` is shorter.

**Which window:**

| Cause | Reaches | How |
|-------|---------|-----|
| A click | The window of its control | `windows_.of(editor)` with the editor that the view was made for, or `windows_.windowOf(control)` |
| A parameter | Every window | `window.watch`, or `windows_.forEach` in `update()` |
| A state load | Every window | `const auto hidden = windows_.hideFrames();` around the load, then `forEach` |
| Processor data | Every window | `hooks.tick` takes it once, `hooks.tickWindow` shows it in each window; `hooks.tickIntervalMs` sets the one timer |

`newest()` and `newestEditor()` are for presentation code and `...ForTest` functions only.

**The closure rule.** A function that a view or a timer keeps must not capture a `Window` or a view: VSTGUI can still call it after `willClose`. It captures `window.ref()`, whose `get()` is null then (Disrumpo's Presets button):

```cpp
return new Krate::Plugins::OutlineActionButton(rect, "Presets", [ref = windows_.of(editor).ref()] {
    if (const auto* window = ref.get()) Krate::Plugins::openPresetBrowserIn(window->frame());
});
```

The functions of `watch` and `listen` need no `ref`: they get their window as an argument, and are stopped when it closes.

---

## Editor Lifecycle and deferUpdate Race Condition

### The Problem

The `deferUpdate()` mechanism queues updates to be delivered later. If the editor closes before the update fires, the callback invokes on a **destroyed object**.

**The Dangerous Sequence:**
1. Something calls `deferUpdate()` on a watched parameter → update is queued
2. User closes editor quickly (before update fires)
3. The watcher is destroyed, and only its destructor calls `removeDependent(this)` → **TOO LATE**
4. The queued update fires → calls `update()` on destroyed object → **CRASH**

### The Solution

Call `removeDependent()` in `deactivate()`, before anything is released, and deliver nothing after it. `WindowWatcher` does both, and `EditorWindows` calls it at the close:

```cpp
void deactivate() noexcept override {
    if (!active_)
        return;
    active_ = false;  // update() tests it first
    for (const auto& parameter : watched_)
        parameter->removeDependent(this);
}
```

Parameter logic of your own that must run once for all windows derives from `Krate::Plugins::ParameterLogic`, follows the same rule, and is handed over in the `firstOpen` hook: `windows_.keepWhileOpen(Steinberg::owned(new NodeSelectionController(...)))` (Disrumpo). Use `Steinberg::owned`: an `IPtr` that is assigned a raw `new` adds a second reference that nobody releases.

### willClose() Order of Operations

`EditorWindows::willClose(editor)` does this for the set of that editor only, while the frame and its views still live (`VST3Editor::close` calls the delegate first). A controller does no part of it by hand.

| Step | Action | Effect |
|------|--------|--------|
| 1 | Every control of the window that is being edited ends its edit | The host hears the end of a drag that the close cut off |
| 2 | Hook `closing(window)` | The plugin's own work on the views, for example the end of a gesture |
| 3 | The banner stops polling; the watchers are deactivated, then released; the listeners let go of their controls | Nothing calls for this window any more |
| 4 | The set goes, with its slots and its selection | Every `WindowRef` to it is null |
| 5 | Only at the last window: the timer stops, the kept `ParameterLogic` is deactivated and released, hook `lastClose` | The window that stays open keeps its timer and its data |

---

## CViewContainer Child Destruction Order

**Critical Rule:** Child views are destroyed BEFORE the parent's destructor runs.

VSTGUI's `CViewContainer` destroys children via `beforeDelete()` → `removeAll()` before the destructor:

```cpp
// WRONG - Crashes on editor close
class MyContainer : public CViewContainer {
    CTextEdit* textField_ = nullptr;  // Child added via addView()

    ~MyContainer() {
        // BUG: textField_ was already destroyed!
        if (textField_) {
            textField_->unregisterTextEditListener(this);  // USE-AFTER-FREE!
        }
    }
};

// CORRECT - Safe for editor close
class MyContainer : public CViewContainer {
    CTextEdit* textField_ = nullptr;

    ~MyContainer() {
        // Do NOT access child views here - they're already gone
        // Only cleanup non-child-view resources
    }
};
```

### What Can You Do in Destructor?

| Action | Safe? | Why |
|--------|-------|-----|
| Unregister from child views | **NO** | Already destroyed by `removeAll()` |
| Unregister keyboard hook from frame | Yes | Frame outlives us |
| Delete objects we own directly | Yes | We created them, we destroy them |
| Stop timers we own | Yes | Timer is not a child view |
| Null a raw pointer of our own | Yes | No method calls |

---

## Testing Thread Safety

Every plugin calls the editor windows probe (`tests/test_helpers/editor_windows_probe.h`) from three cases: `checkEditorWindows`, `checkEditorWindowsShort` (tag `[lifecycle]`, for the slow runs) and `checkTwoInstances`. It opens two windows of one instance, or two instances, and compares each window with a controller that got the same events and only ever had one. Run them with `node tools/run-gate.js --filter '[editor-windows]' <plugin>_tests`. `tools/lint-plugin-editor-windows.js` checks the source.

Beyond that, to verify your implementation is safe:

1. **Rapid Open/Close Test**: Open editor, immediately close (< 100ms), repeat 50+ times
2. **Close During Mode Switch**: Change a visibility-controlling parameter, immediately close editor
3. **Automation During Close**: Play automation while rapidly opening/closing editor
4. **AddressSanitizer Test**: Build with ASan enabled:
   ```bash
   cmake -B build-asan -DENABLE_ASAN=ON
   cmake --build build-asan --config Debug
   ```

---

## Summary: Editor Window Rules

1. **One window member**: `EditorWindows<EditorViews> windows_`; `didOpen()`, `willClose()` and `terminate()` forward to it
2. **View pointers**: a `ViewSlot` in `EditorViews`, tested before use; never a raw pointer in the controller
3. **Parameters**: `window.watch(...)` in the `opened` hook; logic for all windows goes to `keepWhileOpen(...)`
4. **Own `ParameterLogic`**: `removeDependent()` in `deactivate()`, not in the destructor
5. **Functions kept by a view or a timer**: capture `window.ref()`
6. **Start and stop**: `firstOpen` and `lastClose`, never at every open or close

---

## DataExchange API (Processor → Controller Data Transfer)

### The Problem

Sending display/visualization data from `process()` to the controller via `IMessage` has two issues:

1. **Real-time safety**: `allocateMessage()` + `sendMessage()` allocates on the audio thread
2. **Host compatibility**: Some hosts (notably Reason) don't reliably deliver `IMessage` from `process()`

### The Solution: VST3 DataExchange API

The SDK (v3.7.9+) provides `DataExchangeHandler` / `DataExchangeReceiverHandler` — a purpose-built mechanism with automatic IMessage fallback for older hosts. Located in:

```
public.sdk/source/vst/utility/dataexchange.h   // Header
public.sdk/source/vst/utility/dataexchange.cpp  // Impl (part of sdk_common target)
pluginterfaces/vst/ivstdataexchange.h           // IDataExchangeReceiver interface
```

### Processor Side Pattern

```cpp
// processor.h
#include "public.sdk/source/vst/utility/dataexchange.h"

class Processor : public Steinberg::Vst::AudioEffect {
    // Override connect/disconnect for DataExchange lifecycle
    tresult PLUGIN_API connect(Vst::IConnectionPoint* other) override;
    tresult PLUGIN_API disconnect(Vst::IConnectionPoint* other) override;

private:
    std::unique_ptr<Vst::DataExchangeHandler> dataExchange_;
    DisplayData displayDataBuffer_{};  // Must be trivially copyable!
};
```

```cpp
// processor.cpp — connect/disconnect
tresult PLUGIN_API Processor::connect(Vst::IConnectionPoint* other) {
    auto result = AudioEffect::connect(other);
    if (result == kResultTrue) {
        auto configCallback = [](Vst::DataExchangeHandler::Config& config,
                                 const Vst::ProcessSetup& /*setup*/) {
            config.blockSize = static_cast<uint32>(sizeof(DisplayData));
            config.numBlocks = 2;       // Double-buffer
            config.alignment = 32;      // Cache-line friendly
            config.userContextID = 0;
            return true;
        };
        dataExchange_ = std::make_unique<Vst::DataExchangeHandler>(
            this, configCallback);
        dataExchange_->onConnect(other, getHostContext());
    }
    return result;
}

tresult PLUGIN_API Processor::disconnect(Vst::IConnectionPoint* other) {
    if (dataExchange_) {
        dataExchange_->onDisconnect(other);
        dataExchange_.reset();
    }
    return AudioEffect::disconnect(other);
}

// processor.cpp — setActive
tresult PLUGIN_API Processor::setActive(TBool state) {
    if (state) {
        // ... other activation ...
        if (dataExchange_) dataExchange_->onActivate(processSetup);
    } else {
        if (dataExchange_) dataExchange_->onDeactivate();
        // ... other deactivation ...
    }
    return AudioEffect::setActive(state);
}

// processor.cpp — sendDisplayData (called from process())
void Processor::sendDisplayData() {
    // ... populate displayDataBuffer_ ...

    if (dataExchange_) {
        auto block = dataExchange_->getCurrentOrNewBlock();
        if (block.blockID != Vst::InvalidDataExchangeBlockID && block.data) {
            std::memcpy(block.data, &displayDataBuffer_, sizeof(DisplayData));
            dataExchange_->sendCurrentBlock();
        }
    }
}
```

### Controller Side Pattern

```cpp
// controller.h
#include "public.sdk/source/vst/utility/dataexchange.h"
#include "pluginterfaces/vst/ivstdataexchange.h"

class Controller : public Vst::EditControllerEx1,
                   public VSTGUI::VST3EditorDelegate,
                   public Vst::IDataExchangeReceiver  // Add this
{
public:
    // IDataExchangeReceiver
    void PLUGIN_API queueOpened(Vst::DataExchangeUserContextID userContextID,
                                uint32 blockSize,
                                TBool& dispatchOnBackgroundThread) override;
    void PLUGIN_API queueClosed(
        Vst::DataExchangeUserContextID userContextID) override;
    void PLUGIN_API onDataExchangeBlocksReceived(
        Vst::DataExchangeUserContextID userContextID,
        uint32 numBlocks,
        Vst::DataExchangeBlock* blocks,
        TBool onBackgroundThread) override;

    // REQUIRED: Interface macros to expose IDataExchangeReceiver
    OBJ_METHODS(Controller, EditControllerEx1)
    DEFINE_INTERFACES
        DEF_INTERFACE(Vst::IDataExchangeReceiver)
    END_DEFINE_INTERFACES(EditControllerEx1)
    DELEGATE_REFCOUNT(EditControllerEx1)

private:
    DisplayData cachedDisplayData_{};
    Vst::DataExchangeReceiverHandler dataExchangeReceiver_{this};
};
```

```cpp
// controller.cpp
void PLUGIN_API Controller::queueOpened(
    Vst::DataExchangeUserContextID, uint32, TBool& dispatchOnBackgroundThread) {
    dispatchOnBackgroundThread = false;  // UI thread — safe with timer pattern
}

void PLUGIN_API Controller::queueClosed(Vst::DataExchangeUserContextID) {}

void PLUGIN_API Controller::onDataExchangeBlocksReceived(
    Vst::DataExchangeUserContextID, uint32 numBlocks,
    Vst::DataExchangeBlock* blocks, TBool) {
    // Use latest block (most recent data)
    for (uint32 i = 0; i < numBlocks; ++i) {
        if (blocks[i].data && blocks[i].size >= sizeof(DisplayData))
            std::memcpy(&cachedDisplayData_, blocks[i].data, sizeof(DisplayData));
    }
}

tresult PLUGIN_API Controller::notify(Vst::IMessage* message) {
    if (!message) return kInvalidArgument;

    // DataExchange fallback: handles IMessage-encoded blocks transparently
    if (dataExchangeReceiver_.onMessage(message))
        return kResultOk;

    // ... other message handling (SampleFileLoaded, etc.) ...

    return EditControllerEx1::notify(message);
}
```

### Critical Implementation Notes

| Rule | Detail |
|------|--------|
| **DisplayData must be trivially copyable** | `static_assert(std::is_trivially_copyable_v<DisplayData>)` — required for `memcpy` block transport |
| **Null-guard `dataExchange_`** | Tests and hosts that don't call `connect()` must not crash — `if (dataExchange_)` before every call |
| **DEFINE_INTERFACES chaining** | `END_DEFINE_INTERFACES(EditControllerEx1)` chains through the parent's `queryInterface` — this is required for `IUnitInfo` to remain discoverable |
| **`dispatchOnBackgroundThread = false`** | Keeps `onDataExchangeBlocksReceived` on UI thread, safe with the existing timer + cached data pattern |
| **Existing timer pattern preserved** | The 30ms `CVSTGUITimer` continues to drive view updates from `cachedDisplayData_` — no change to the view refresh path |
| **IMessage fallback is automatic** | When host doesn't support `IDataExchangeHandler`, the SDK transparently falls back to IMessage via a 1ms timer. No plugin code changes needed. |
| **`onActivate` before `setActive` returns** | Call `dataExchange_->onActivate(processSetup)` at the END of the `setActive(true)` block, after all other setup |
| **`onDeactivate` before `setActive` base call** | Call `dataExchange_->onDeactivate()` at the START of the `setActive(false)` block, before resetting other state |

### Testing DataExchange

The IMessage fallback uses a platform timer (1ms interval) to deliver queued blocks. In tests:

- **Unit tests (no connect)**: `sendDisplayData()` is a no-op when `dataExchange_` is null — existing tests work unchanged
- **Unit tests (direct receiver)**: Call `onDataExchangeBlocksReceived()` directly with a mock `DataExchangeBlock` pointing to test data
- **Integration tests**: Wire Processor ↔ Controller via `IConnectionPoint`, then pump platform messages to allow the fallback timer to fire:

```cpp
// Windows: SetTimer requires message dispatching
static void pumpMessages(int durationMs) {
#ifdef _WIN32
    auto start = std::chrono::steady_clock::now();
    while (/* elapsed < durationMs */) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
#else
    std::this_thread::sleep_for(std::chrono::milliseconds(durationMs));
#endif
}
```

### SDK Source Reference

| File | Key Content |
|------|-------------|
| `dataexchange.cpp:44-49` | Message IDs: `"DataExchange"`, `"DataExchangeQueueOpened"`, `"DataExchangeQueueClosed"` |
| `dataexchange.cpp:52-192` | `MessageHandler` — fallback IMessage implementation with ring buffers and 1ms timer |
| `dataexchange.cpp:395-463` | `DataExchangeReceiverHandler::onMessage()` — decodes fallback messages, calls `onDataExchangeBlocksReceived()` |
| `dataexchange.h:40-123` | `DataExchangeHandler` public API |
| `dataexchange.h:135-150` | `DataExchangeReceiverHandler` public API |
