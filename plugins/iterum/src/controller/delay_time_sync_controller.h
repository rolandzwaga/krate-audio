#pragma once

// ==============================================================================
// DelayTimeSyncController - DelegationController for Delay Time + Sync Toggle
// ==============================================================================
// Manages an ArcKnob that dynamically swaps between free delay time and note
// value parameters when the sync toggle is changed. Follows the Innexus
// ModulatorSubController pattern.
//
// Each delay mode instantiates this with mode-specific parameter IDs.
// ==============================================================================

#include "vstgui/uidescription/delegationcontroller.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "ui/watched_control.h"

#include <vector>

namespace Steinberg::Vst {
class EditController;
}

namespace Iterum {

class DelayTimeSyncController : public VSTGUI::DelegationController
{
public:
    /// @param freeTimeTag  Parameter tag for free-running delay time (e.g. kGranularDelayTimeId)
    /// @param syncTag      Parameter tag for the time mode toggle (e.g. kGranularTimeModeId)
    /// @param noteValueTag Parameter tag for the note value selector (e.g. kGranularNoteValueId)
    /// @param parent       Parent controller (VST3Editor)
    DelayTimeSyncController(int32_t freeTimeTag, int32_t syncTag, int32_t noteValueTag,
                            VSTGUI::IController* parent)
        : DelegationController(parent)
        , freeTimeTag_(freeTimeTag)
        , syncTag_(syncTag)
        , noteValueTag_(noteValueTag)
    {
    }

    VSTGUI::CView* verifyView(VSTGUI::CView* view,
                               const VSTGUI::UIAttributes& attrs,
                               const VSTGUI::IUIDescription* desc) override;

    // Only the watched Sync toggle calls these three (syncToggle_). The VST3Editor is the toggle's main listener and
    // hears of every press itself, so nothing is handed on to it: the host would get each edit twice.
    void valueChanged(VSTGUI::CControl* control) override;
    void controlBeginEdit(VSTGUI::CControl* /*control*/) override {}
    void controlEndEdit(VSTGUI::CControl* /*control*/) override {}

private:
    /// Sync all time controls' displayed values with their current tag's parameter.
    void syncTimeControlValues();

    /// The edit controller, through the parent VST3Editor (valid while the panel is built, before any frame exists).
    [[nodiscard]] Steinberg::Vst::EditController* editController() const;

    int32_t freeTimeTag_ = -1;
    int32_t syncTag_ = -1;
    int32_t noteValueTag_ = -1;

    /// All controls bound to the delay time parameter (ArcKnob + CParamDisplay).
    /// Their tags are swapped together when sync toggles.
    std::vector<VSTGUI::CControl*> timeControls_;

    /// The sync toggle this listens to; drops the listener when the toggle is deleted.
    Krate::Plugins::WatchedControl syncToggle_{this};
};

} // namespace Iterum
