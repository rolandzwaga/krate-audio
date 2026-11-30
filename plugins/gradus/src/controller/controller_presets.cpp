// ==============================================================================
// Controller: Preset Browser & Preset Loading
// ==============================================================================

#include "controller.h"
#include "controller_state_helpers.h"
#include "../plugin_ids.h"
#include "../parameters/arpeggiator_params.h"
#include "../ui/speed_curve_editor.h"
#include "../preset/gradus_preset_config.h"
#include "preset/preset_state_transport.h"
#include "ui/preset_browser_view.h"
#include "ui/save_preset_dialog_view.h"
#include "ui/outline_button.h"

#include "pluginterfaces/base/ibstream.h"


namespace {

// Shared dark-theme outline button base (CView + virtual onClick()).
using Krate::Plugins::OutlineButton;

class PresetBrowserButton : public OutlineButton {
public:
    PresetBrowserButton(const VSTGUI::CRect& size, Gradus::Controller* controller)
        : OutlineButton(size, "Presets", VSTGUI::CColor(64, 64, 72))
        , controller_(controller) {}
protected:
    void onClick() override {
        if (controller_) controller_->openPresetBrowser();
    }
private:
    Gradus::Controller* controller_ = nullptr;
};

class SavePresetButton : public OutlineButton {
public:
    SavePresetButton(const VSTGUI::CRect& size, Gradus::Controller* controller)
        : OutlineButton(size, "Save", VSTGUI::CColor(64, 64, 72))
        , controller_(controller) {}
protected:
    void onClick() override {
        if (controller_) controller_->openSavePresetDialog();
    }
private:
    Gradus::Controller* controller_ = nullptr;
};

} // anonymous namespace

namespace Gradus {

// ==============================================================================
// Preset Button Factory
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
        savePresetDialogView_->open("Classic");
    }
}

// ==============================================================================
// Preset Loading
// ==============================================================================

bool Controller::loadComponentStateWithNotify(Steinberg::IBStream* state) {
    // One preset-load path (R-206, state-path-audit T5): the processor parses
    // and applies these bytes in its setState, exactly as on a host load (speed
    // curves and depths included); the controller mirrors the same bytes through
    // setComponentState (the same version gate), and the host hears one
    // restartComponent + setDirty. No performEdit replay. Audition params are
    // session-only and not loaded from presets.
    return Krate::Plugins::loadPresetStateSinglePath(
        *this, state, [this](Steinberg::IBStream* mirror) { return setComponentState(mirror); });
}

} // namespace Gradus
