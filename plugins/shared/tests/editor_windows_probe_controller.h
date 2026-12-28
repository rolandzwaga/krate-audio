#pragma once

// ==============================================================================
// The made-up controller that the editor-windows probe is tested on (specs/krate-demo-phase27: FR-048, SC-003)
// ==============================================================================
// A small editor on the shared EditorWindows. Its constructor plants one of ten defects, and the probe has to find
// exactly that one. Defects 1 to 6 go around the shared solution in the way that a plugin really did.
//
//   LevelView    the parameter level, through setParamNormalized
//   group        shown and hidden by a watcher of the parameter mode
//   MeterView    the processor data "meter", shown by the tick
//   Expand       shows and hides the overlay of its window
//   Select       marks and unmarks the label of its window
//   Pick         opens the picker of its window
//   check box    the parameter page, which rules the page container; its second page has a display of level
//
// The paths in a test follow the order of the views in kMadeUpUidesc; the overlay is the second view of the frame.
// ==============================================================================

#include "ui/editor_windows.h"
#include "ui/view_slot.h"
#include "ui/window_watcher.h"
#include "update/update_checker.h"

#include "base/source/updatehandler.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/cbuttons.h"
#include "vstgui/lib/controls/ctextlabel.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/plugin-bindings/vst3editor.h"
#include "vstgui/uidescription/uiattributes.h"

#include <editor_windows_probe.h>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Krate::TestSupport::EditorWindowsProbeTest {

/// What one plugin or another had, and what the shared solution is there to prevent.
enum class PlantedDefect : std::uint8_t {
    None,
    SingleViewPointer,         ///< 1: one view pointer for all windows
    WatcherReplaced,           ///< 2: the second window takes the watcher from the first
    TimerStoppedByAnyClose,    ///< 3
    DataToOneWindow,           ///< 4: the window that asks first takes the data
    OverlayMadeOnce,           ///< 5: only the window that opens first has the overlay
    ClickOnNewestWindow,       ///< 6: a click acts on the window that opened last
    StaticLevel,               ///< 7, first part: the instances share a value
    StaticPicker,              ///< 7, second part: the instances share the open picker
    ViewNeverMoves,            ///< 8
    SecondWindowKeepsOpening,  ///< 9: the view of the second window stays as it opened
    EmptyPageContainer,        ///< 10
};

inline constexpr const char* kMadeUpPluginName = "EditorWindowsProbe";
inline constexpr Steinberg::Vst::ParamID kLevelId = 11;
inline constexpr Steinberg::Vst::ParamID kModeId = 22;
inline constexpr Steinberg::Vst::ParamID kPageId = 33;

inline constexpr std::string_view kMadeUpUidesc = R"(<?xml version="1.0" encoding="UTF-8"?>
<vstgui-ui-description version="1">
  <control-tags>
    <control-tag name="Level" tag="11"/>
    <control-tag name="Page" tag="33"/>
  </control-tags>
  <template class="CViewContainer" name="editor" origin="0, 0" size="400, 300">
    <view custom-view-name="Level" class="CView" origin="10, 10" size="80, 20"/>
    <view custom-view-name="Group" class="CViewContainer" origin="10, 40" size="80, 20"/>
    <view custom-view-name="Meter" class="CView" origin="10, 70" size="80, 20"/>
    <view custom-view-name="Expand" class="CTextButton" title="Expand" origin="10, 100" size="80, 20"/>
    <view custom-view-name="Select" class="CTextButton" title="Select" origin="10, 130" size="80, 20"/>
    <view custom-view-name="Mark" class="CTextLabel" title="mark off" origin="100, 130" size="80, 20"/>
    <view custom-view-name="Pick" class="CTextButton" title="Pick" origin="10, 160" size="80, 20"/>
    <view class="CCheckBox" control-tag="Page" origin="10, 190" size="80, 20"/>
    <view class="UIViewSwitchContainer" animation-time="0" template-switch-control="Page"
          template-names="page-one,page-two" origin="100, 190" size="200, 40"/>
  </template>
  <template class="CViewContainer" name="page-one" origin="0, 0" size="200, 40">
    <view class="CTextLabel" title="one" origin="0, 0" size="80, 20"/>
  </template>
  <template class="CViewContainer" name="page-two" origin="0, 0" size="200, 40">
    <view class="CParamDisplay" control-tag="Level" origin="0, 0" size="80, 20"/>
  </template>
</vstgui-ui-description>
)";

/// The real checker with its cooldown and its state file, but no request leaves the process.
class CountingUpdateChecker : public Krate::Plugins::UpdateChecker {
public:
    CountingUpdateChecker()
        : UpdateChecker({.pluginName = kMadeUpPluginName, .currentVersion = "1.0.0", .endpointUrl = {}}) {}

    std::atomic<int> requests{0};

protected:
    std::string fetchJson(const std::string& /*url*/) override {
        ++requests;
        return "{}";
    }
};

class LevelView : public VSTGUI::CView {
public:
    explicit LevelView(const VSTGUI::CRect& rect) : CView(rect) {}

    void show(double level) {
        level_ = level;
        invalid();
    }
    /// From now on it shows what `source` is.
    void follow(const double& source) { source_ = &source; }
    [[nodiscard]] std::string description() const { return "level " + std::to_string(*source_); }

    CLASS_METHODS_NOCOPY(LevelView, CView)

private:
    double level_ = 0.0;
    const double* source_ = &level_;
};

class MeterView : public VSTGUI::CView {
public:
    explicit MeterView(const VSTGUI::CRect& rect) : CView(rect) {}

    void show(int meter) {
        meter_ = meter;
        invalid();
    }
    [[nodiscard]] std::string description() const { return "meter " + std::to_string(meter_); }

    CLASS_METHODS_NOCOPY(MeterView, CView)

private:
    int meter_ = 0;
};

/// Open while it is visible.
class PickerPopup : public VSTGUI::CViewContainer {
public:
    explicit PickerPopup(const VSTGUI::CRect& rect) : CViewContainer(rect) {}

    CLASS_METHODS_NOCOPY(PickerPopup, CViewContainer)
};

/// The slots of one window.
struct MadeUpViews {
    Krate::Plugins::ViewSlot<LevelView> level;
    Krate::Plugins::ViewSlot<VSTGUI::CViewContainer> group;
    Krate::Plugins::ViewSlot<MeterView> meter;
    Krate::Plugins::ViewSlot<VSTGUI::CTextLabel> mark;
    Krate::Plugins::ViewSlot<VSTGUI::CViewContainer> overlay;
    Krate::Plugins::ViewSlot<PickerPopup> picker;
};

class MadeUpController : public Steinberg::Vst::EditController, public VSTGUI::VST3EditorDelegate {
public:
    using Windows = Krate::Plugins::EditorWindows<MadeUpViews>;
    using Window = Windows::Window;

    explicit MadeUpController(PlantedDefect defect = PlantedDefect::None) : defect_(defect) {}

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override {
        const Steinberg::tresult result = EditController::initialize(context);
        if (result != Steinberg::kResultOk)
            return result;
        parameters.addParameter(STR16("Level"), nullptr, 0, 0, Steinberg::Vst::ParameterInfo::kCanAutomate, kLevelId);
        parameters.addParameter(STR16("Mode"), nullptr, 1, 0, Steinberg::Vst::ParameterInfo::kCanAutomate, kModeId);
        parameters.addParameter(STR16("Page"), nullptr, 1, 0, Steinberg::Vst::ParameterInfo::kCanAutomate, kPageId);
        staticLevel_ = 0.0;

        Windows::Hooks hooks;
        hooks.firstOpen = [this] { meter_ = 0; };
        hooks.opened = [this](Window& window) { onOpened(window); };
        hooks.closing = [this](Window& /*window*/) { timerRuns_ = false; };  // defect 3: at any close
        hooks.tick = [this] { taken_ = meter_; };
        hooks.tickWindow = [this](Window& window) { showMeter(window); };
        hooks.tickIntervalMs = 30;
        windows_.configure(std::move(hooks));
        return result;
    }
    Steinberg::tresult PLUGIN_API terminate() override {
        windows_.terminate();
        singleWatcher_ = nullptr;
        return EditController::terminate();
    }

    Steinberg::tresult PLUGIN_API setParamNormalized(Steinberg::Vst::ParamID id,
                                                     Steinberg::Vst::ParamValue value) override {
        const Steinberg::tresult result = EditController::setParamNormalized(id, value);
        if (result == Steinberg::kResultOk && id == kLevelId)
            showLevel(getParamNormalized(kLevelId));
        return result;
    }
    /// Reads what madeUpState() writes.
    Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) override {
        std::array<double, 3> values{};
        constexpr auto kSize = static_cast<Steinberg::int32>(sizeof(values));
        Steinberg::int32 size = 0;
        if (state == nullptr || state->read(values.data(), kSize, &size) != Steinberg::kResultOk || size != kSize)
            return Steinberg::kResultFalse;
        setParamNormalized(kLevelId, values[0]);
        setParamNormalized(kModeId, values[1]);
        setParamNormalized(kPageId, values[2]);
        return Steinberg::kResultOk;
    }

    VSTGUI::CView* createCustomView(VSTGUI::UTF8StringPtr name, const VSTGUI::UIAttributes& /*attributes*/,
                                    const VSTGUI::IUIDescription* /*description*/,
                                    VSTGUI::VST3Editor* editor) override {
        const std::string_view viewName(name);
        const VSTGUI::CRect rect(0, 0, 80, 20);  // VSTGUI then gives it that of the description
        Window& window = windows_.of(editor);
        if (viewName == "Level")
            return makeLevel(window, rect);
        if (viewName == "Group") {
            window.views.group = new VSTGUI::CViewContainer(rect);
            return window.views.group.get();
        }
        if (viewName == "Meter") {
            window.views.meter = new MeterView(rect);
            return window.views.meter.get();
        }
        if (viewName == "Mark") {
            window.views.mark = new VSTGUI::CTextLabel(rect);
            return window.views.mark.get();
        }
        if (viewName == "Expand")
            return makeButton(window, rect, [this](Window& pressed) { toggleOverlay(pressed); });
        if (viewName == "Select")
            return makeButton(window, rect, [this](Window& pressed) { toggleMark(pressed); });
        if (viewName == "Pick")
            return makeButton(window, rect, [this](Window& pressed) { openPicker(pressed); });
        return nullptr;
    }
    void didOpen(VSTGUI::VST3Editor* editor) override { windows_.didOpen(editor); }
    void willClose(VSTGUI::VST3Editor* editor) override {
        windows_.willClose(editor);
        if (defect_ == PlantedDefect::DataToOneWindow)
            tick();  // the staying window is the first to ask now, and catches up at once
    }

    /// One step of processor data. Each has a value of its own, so a view that misses one is seen.
    void receiveMeter() { meter_ = ++received_; }
    /// What the timer does.
    void tick() {
        if (defect_ == PlantedDefect::TimerStoppedByAnyClose && !timerRuns_)
            return;
        windows_.tickForTest();
    }

    [[nodiscard]] int openWindows() const { return windows_.openCount(); }
    [[nodiscard]] int updateRequests() const { return checker_.requests; }

private:
    [[nodiscard]] VSTGUI::CView* makeLevel(Window& window, const VSTGUI::CRect& rect) {
        auto* view = new LevelView(rect);
        window.views.level = view;
        singleLevel_ = view;
        if (defect_ == PlantedDefect::StaticLevel)
            view->follow(staticLevel_);
        else if (defect_ != PlantedDefect::ViewNeverMoves)
            view->show(getParamNormalized(kLevelId));
        return view;
    }
    /// A click sets a button to its maximum and back to its minimum; `onClick` runs once.
    [[nodiscard]] static VSTGUI::CView* makeButton(Window& window, const VSTGUI::CRect& rect,
                                                   std::function<void(Window&)> onClick) {
        auto* button = new VSTGUI::CTextButton(rect);
        window.listen(button, [onClick = std::move(onClick)](Window& pressed, VSTGUI::CControl& control) {
            if (control.getValue() > 0.5F)
                onClick(pressed);
        });
        return button;
    }

    void onOpened(Window& window) {
        checker_.checkForUpdate(false);
        if (windows_.openCount() == 1)
            timerRuns_ = true;

        if (defect_ == PlantedDefect::WatcherReplaced) {
            singleWatcher_ = Steinberg::owned(new Krate::Plugins::WindowWatcher(
                {getParameterObject(kModeId)}, [this, ref = window.ref()](Steinberg::Vst::ParamID /*id*/) {
                    if (auto* const watched = ref.get())
                        showGroup(*watched);
                }));
            showGroup(window);
        } else {
            window.watch({getParameterObject(kModeId)},
                         [this](Window& watched, Steinberg::Vst::ParamID /*id*/) { showGroup(watched); });
        }

        if (defect_ != PlantedDefect::OverlayMadeOnce || singleOverlay_.get() == nullptr)
            makeOverlay(window);
        // The present data at once. The first window of an instance starts with 0 (firstOpen), a later one does not.
        if (auto* meter = window.views.meter.get())
            meter->show(meter_);
    }
    void makeOverlay(Window& window) {
        auto* overlay = new VSTGUI::CViewContainer(VSTGUI::CRect(50, 50, 350, 250));
        overlay->setVisible(false);
        overlay->addView(new VSTGUI::CTextLabel(VSTGUI::CRect(0, 0, 80, 20), "overlay"));
        window.frame()->addView(overlay);
        window.views.overlay = overlay;
        singleOverlay_ = overlay;
    }

    void showLevel(double level) {
        staticLevel_ = level;
        if (defect_ == PlantedDefect::ViewNeverMoves)
            return;
        if (defect_ == PlantedDefect::SingleViewPointer) {
            if (auto* view = singleLevel_.get())
                view->show(level);
            return;
        }
        bool isOldest = true;
        windows_.forEach([&](Window& window) {
            const bool forgotten = defect_ == PlantedDefect::SecondWindowKeepsOpening && !isOldest;
            isOldest = false;
            if (auto* view = window.views.level.get(); view != nullptr && !forgotten)
                view->show(level);
        });
    }
    void showGroup(Window& window) {
        if (auto* group = window.views.group.get())
            group->setVisible(getParamNormalized(kModeId) > 0.5);
    }
    void showMeter(Window& window) {
        if (!taken_)
            return;
        if (auto* view = window.views.meter.get())
            view->show(*taken_);
        if (defect_ == PlantedDefect::DataToOneWindow)
            taken_.reset();
    }

    void toggleOverlay(Window& window) {
        auto& slot = defect_ == PlantedDefect::OverlayMadeOnce ? singleOverlay_ : window.views.overlay;
        if (auto* overlay = slot.get())
            overlay->setVisible(!overlay->isVisible());
    }
    void toggleMark(Window& window) {
        const MadeUpViews* views = defect_ == PlantedDefect::ClickOnNewestWindow ? windows_.newest() : &window.views;
        if (auto* mark = views->mark.get())
            mark->setText(mark->getText().getString() == "mark off" ? "mark on" : "mark off");
    }
    void openPicker(Window& window) {
        if (window.views.picker.get() == nullptr) {
            auto* popup = new PickerPopup(VSTGUI::CRect(50, 50, 150, 150));
            window.frame()->addView(popup);
            window.views.picker = popup;
        }
        if (defect_ == PlantedDefect::StaticPicker) {
            if (auto* open = staticPicker_.get())
                open->setVisible(false);
            staticPicker_ = window.views.picker.get();
        }
        window.views.picker->setVisible(true);
    }

    PlantedDefect defect_;
    CountingUpdateChecker checker_;
    int received_ = 0;
    int meter_ = 0;             // the present data
    std::optional<int> taken_;  // by this tick, for its windows

    // What a defect uses instead of the set of the window.
    Krate::Plugins::ViewSlot<LevelView> singleLevel_;                   // 1
    Steinberg::IPtr<Krate::Plugins::WindowWatcher> singleWatcher_;      // 2
    bool timerRuns_ = false;                                            // 3
    Krate::Plugins::ViewSlot<VSTGUI::CViewContainer> singleOverlay_;    // 5
    static inline double staticLevel_ = 0.0;                            // 7
    static inline Krate::Plugins::ViewSlot<PickerPopup> staticPicker_;  // 7

    Windows windows_;
};

// ------------------------------------------------------------------------------
// The hooks
// ------------------------------------------------------------------------------

[[nodiscard]] inline MadeUpController& asMadeUp(Steinberg::Vst::EditController& controller) {
    return dynamic_cast<MadeUpController&>(controller);
}

[[nodiscard]] inline std::vector<char> madeUpState(double level, double mode, double page) {
    const std::array<double, 3> values{level, mode, page};
    std::vector<char> bytes(sizeof(values));
    std::memcpy(bytes.data(), values.data(), bytes.size());
    return bytes;
}

/// Presses the button with this title.
inline void click(VSTGUI::CFrame& window, const std::string& title) {
    std::vector<VSTGUI::CTextButton*> buttons;
    window.getChildViewsOfType<VSTGUI::CTextButton>(buttons, true);
    for (auto* button : buttons) {
        if (button->getTitle().getString() != title)
            continue;
        button->setValue(button->getMax());
        button->valueChanged();
        button->setValue(button->getMin());
        button->valueChanged();
        return;
    }
    FAIL("no button " << title);
}

[[nodiscard]] inline std::string overlayText(VSTGUI::CFrame& window) {
    const auto* overlay = window.getView(1);
    if (overlay == nullptr)
        return "no overlay";
    return overlay->isVisible() ? "overlay open" : "overlay closed";
}
[[nodiscard]] inline std::string markText(VSTGUI::CFrame& window) {
    std::vector<VSTGUI::CTextLabel*> labels;
    window.getChildViewsOfType<VSTGUI::CTextLabel>(labels, true);
    for (const auto* label : labels) {
        if (label->getText().getString().starts_with("mark"))
            return label->getText().getString();
    }
    return "no mark";
}
[[nodiscard]] inline bool isPickerOpen(VSTGUI::CFrame& window) {
    std::vector<PickerPopup*> popups;
    window.getChildViewsOfType<PickerPopup>(popups);
    return !popups.empty() && popups.front()->isVisible();
}

/// The hooks of a made-up controller with this defect.
[[nodiscard]] inline EditorWindowsHooks madeUpHooks(PlantedDefect defect = PlantedDefect::None) {
    EditorWindowsHooks hooks;
    hooks.pluginName = kMadeUpPluginName;
    hooks.uidescText = kMadeUpUidesc;
    if (defect == PlantedDefect::EmptyPageContainer) {
        const std::string pages = "page-one,page-two";
        hooks.uidescText.replace(hooks.uidescText.find(pages), pages.size(), "gone-one,gone-two");
    }
    hooks.make = [defect](const TempPresetDirs& /*presets*/) {
        auto controller = Steinberg::owned(new MadeUpController(defect));
        REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);
        return Steinberg::IPtr<Steinberg::Vst::EditController>(controller);
    };
    hooks.componentStates = {madeUpState(0.25, 1.0, 0.0), madeUpState(0.6, 0.0, 1.0)};
    hooks.deliveries = {{.name = "meter", .send = [](Steinberg::Vst::EditController& controller) {
                             asMadeUp(controller).receiveMeter();
                         }}};
    hooks.tick = [](Steinberg::Vst::EditController& controller) { asMadeUp(controller).tick(); };
    hooks.describe = [](VSTGUI::CView& view) -> std::optional<std::string> {
        if (const auto* level = dynamic_cast<const LevelView*>(&view))
            return level->description();
        if (const auto* meter = dynamic_cast<const MeterView*>(&view))
            return meter->description();
        return std::nullopt;
    };
    hooks.showsProcessorData = [](VSTGUI::CView& view) { return dynamic_cast<const MeterView*>(&view) != nullptr; };
    hooks.actions = {
        {.name = "expand",
         .perform = [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) { click(window, "Expand"); },
         .effect = overlayText},
        {.name = "select",
         .perform = [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) { click(window, "Select"); },
         .effect = markText}};
    hooks.popups = {{.name = "picker",
                     .open = [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) { click(window, "Pick"); },
                     .isOpen = isPickerOpen}};
    hooks.namedViews = {"0:CViewContainer/1:CViewContainer"};  // the group
    return hooks;
}

} // namespace Krate::TestSupport::EditorWindowsProbeTest
