// ==============================================================================
// Controller: Preset Browser & Preset Loading
// ==============================================================================
// Handles preset browser open/close methods, createComponentStateStream(),
// loadComponentStateWithNotify(), editParamWithNotify(), and the button classes
// used by createCustomView().
//
// Pattern: plugins/ruinae/src/controller/controller_presets.cpp
// ==============================================================================

#include "controller.h"
#include "preset/innexus_preset_config.h"
#include "preset/preset_state_transport.h"
#include "ui/preset_browser_view.h"
#include "ui/save_preset_dialog_view.h"
#include "ui/outline_button.h"

#include "base/source/fstring.h"
#include "pluginterfaces/base/ibstream.h"

#include <cstring>

namespace {

// Shared dark-theme outline button base (CView + virtual onClick()).
using Krate::Plugins::OutlineButton;

class PresetBrowserButton : public OutlineButton {
public:
    PresetBrowserButton(const VSTGUI::CRect& size, Innexus::Controller* controller)
        : OutlineButton(size, "Presets", VSTGUI::CColor(64, 64, 72))
        , controller_(controller) {}
protected:
    void onClick() override {
        if (controller_) controller_->openPresetBrowser();
    }
private:
    Innexus::Controller* controller_ = nullptr;
};

class SavePresetButton : public OutlineButton {
public:
    SavePresetButton(const VSTGUI::CRect& size, Innexus::Controller* controller)
        : OutlineButton(size, "Save", VSTGUI::CColor(64, 64, 72))
        , controller_(controller) {}
protected:
    void onClick() override {
        if (controller_) controller_->openSavePresetDialog();
    }
private:
    Innexus::Controller* controller_ = nullptr;
};

} // anonymous namespace

namespace Innexus {

// ==============================================================================
// Preset Button Factory (called from createCustomView in controller.cpp)
// ==============================================================================

VSTGUI::CView* Controller::createPresetButton(const VSTGUI::CRect& rect, bool isBrowse) {
    if (isBrowse)
        return new PresetBrowserButton(rect, this);
    return new SavePresetButton(rect, this);
}

// ==============================================================================
// Preset Browser Methods
// ==============================================================================

void Controller::openPresetBrowser() {
    if (presetBrowserView_ && !presetBrowserView_->isOpen()) {
        presetBrowserView_->open();
    }
}

void Controller::closePresetBrowser() {
    if (presetBrowserView_ && presetBrowserView_->isOpen()) {
        presetBrowserView_->close();
    }
}

void Controller::openSavePresetDialog() {
    if (savePresetDialogView_ && !savePresetDialogView_->isOpen()) {
        savePresetDialogView_->open("Voice");
    }
}

// ==============================================================================
// Preset Loading
// ==============================================================================

bool Controller::loadComponentStateWithNotify(Steinberg::IBStream* state) {
    // One preset-load path (R-200, state-path-audit T5): the processor runs its
    // own setState on these bytes, as on a host load (parameters, sample,
    // residual frames, memory slots, per-slot ADSR, evolution waypoints); the
    // controller mirrors the same bytes through setComponentState (the same
    // isLoadableStateVersion gate) and the host hears one restartComponent +
    // setDirty. No performEdit replay.
    return Krate::Plugins::loadPresetStateSinglePath(
        *this, state, [this](Steinberg::IBStream* mirror) { return setComponentState(mirror); });
}

} // namespace Innexus
