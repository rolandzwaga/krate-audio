#pragma once

// ==============================================================================
// KrateVST3Editor - the VST3Editor every Krate plugin's createView returns
// ==============================================================================
// On Linux it gives VSTGUI the editor's host run loop (HostRunLoopBridge) when the host offered it only on the
// IPlugFrame. Without it, opening the editor in Carla crashed the host (GitHub #313). Identical to VST3Editor on
// every other platform and in every host that provides its run loop through setHostContext.
// On Linux it also finishes cairo's state for VSTGUI's X connection when the last editor closes (x11_frame_lifecycle.h);
// without it, reopening the editor crashed or drew it black or without text (GitHub #313, upstream VSTGUI #376/#377).
//
// Editor zoom (specs/ui-zoom/plan.md section 3.3): a plugin calls enableZoom(pluginName) right after constructing the
// editor in createView. The remembered step (editor_zoom.h) is applied before the frame exists, so the editor opens at
// that size in one step. The zoom controls (zoom_control_view.h) call setZoomStep. The editor never sets VST3Editor's
// allowed zoom factors: those add a "UI Zoom" submenu to every right-click (vst3editor.cpp:864-888), and several
// plugins use right-click for their own gestures.
// ==============================================================================

#include "ui/editor_zoom.h"

#include "vstgui/plugin-bindings/vst3editor.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#if SMTG_OS_LINUX
#include "ui/host_run_loop_bridge.h"
#include "ui/x11_frame_lifecycle.h"

#include <cstring>
#endif

namespace Krate::Plugins {

class KrateVST3Editor : public VSTGUI::VST3Editor {
public:
    using VSTGUI::VST3Editor::VST3Editor;

    /// Turns zoom on for this editor and applies the step remembered for `pluginName`. Call once, before the host
    /// opens the editor (in createView, right after construction).
    void enableZoom(std::string pluginName) {
        zoomPluginName_ = std::move(pluginName);
        zoomEnabled_ = true;
        zoomStep_ = loadEditorZoomStep(zoomPluginName_);
        setZoomFactor(kEditorZoomSteps[static_cast<std::size_t>(zoomStep_)]);
    }

    [[nodiscard]] bool zoomEnabled() const noexcept { return zoomEnabled_; }

    /// The current step, an index into kEditorZoomSteps; 0 when zoom is not enabled.
    [[nodiscard]] int zoomStep() const noexcept { return zoomStep_; }

    /// True when VST3Editor would add its "UI Zoom" submenu to a right-click. Only Profundum turns it on (R8).
    [[nodiscard]] bool offersContextZoomMenu() const noexcept { return !allowedZoomFactors.empty(); }

    /// Applies `step` (clamped), checks that the frame took it, stores it and refreshes every zoom control. When the
    /// host refuses the resize, the previous step stays: nothing is stored and the controls show the previous step.
    /// Also stores and refreshes when the editor is already at that factor, which is the case when the zoom was set
    /// outside the shared code (Profundum's right-click menu, whose onZoomChanged calls this).
    void setZoomStep(int step) {
        if (!zoomEnabled_ || inSetZoomStep_)
            return;
        inSetZoomStep_ = true;
        step = std::clamp(step, 0, kEditorZoomStepCount - 1);
        const double factor = kEditorZoomSteps[static_cast<std::size_t>(step)];
        setZoomFactor(factor);
        if (getFrame() != nullptr && !frameShowsFactor(factor)) {
            // CFrame::setZoom restored its own transform, but VST3Editor already holds the new factor
            // (vst3editor.cpp:605); put the previous one back so the two agree.
            setZoomFactor(kEditorZoomSteps[static_cast<std::size_t>(zoomStep_)]);
        } else {
            zoomStep_ = step;
            saveEditorZoomStep(zoomPluginName_, zoomStep_);
        }
        inSetZoomStep_ = false;
        refreshZoomControls();
    }

    void registerZoomControl(IEditorZoomControl* control) {
        if (control != nullptr && std::find(zoomControls_.begin(), zoomControls_.end(), control) == zoomControls_.end())
            zoomControls_.push_back(control);
    }

    void unregisterZoomControl(IEditorZoomControl* control) {
        zoomControls_.erase(std::remove(zoomControls_.begin(), zoomControls_.end(), control), zoomControls_.end());
    }

private:
    [[nodiscard]] bool frameShowsFactor(double factor) const {
        const double expected = factor * getContentScaleFactor();
        return std::abs(getFrame()->getTransform().m11 - expected) < 1e-9;
    }

    void refreshZoomControls() {
        const auto controls = zoomControls_;  // a refresh may not change the list, but never iterate a live one
        for (IEditorZoomControl* control : controls)
            control->refreshZoomDisplay();
    }

    std::string zoomPluginName_;
    std::vector<IEditorZoomControl*> zoomControls_;  // non-owning; each control unregisters in removed()
    int zoomStep_ = 0;
    bool zoomEnabled_ = false;
    bool inSetZoomStep_ = false;

#if SMTG_OS_LINUX
public:
    ~KrateVST3Editor() override { detachHostRunLoop(); }

protected: // as in VSTGUIEditor; hosts call these through IPlugView
    Steinberg::tresult PLUGIN_API attached(void* parent, Steinberg::FIDString type) override {
        hostRunLoop_ = attachEditorHostRunLoop(plugFrame);
        const auto result = VST3Editor::attached(parent, type);
        // A frame without a platform frame (no parent window, as in the headless tests) never opened an X connection.
        x11Frame_ = frame != nullptr && frame->getPlatformFrame() != nullptr &&
                    std::strcmp(type, Steinberg::kPlatformTypeX11EmbedWindowID) == 0;
        if (x11Frame_)
            noteX11FrameOpened();
        if (result != Steinberg::kResultTrue)
            detachHostRunLoop();
        return result;
    }

    Steinberg::tresult PLUGIN_API removed() override {
        const bool lastX11Frame = x11Frame_ && beginX11FrameClose();
        const auto result = VST3Editor::removed(); // closes the frame while the host loop is still attached
        if (x11Frame_) {
            endX11FrameClose(lastX11Frame);
            x11Frame_ = false;
        }
        detachHostRunLoop();
        return result;
    }

private:
    void detachHostRunLoop() {
        if (hostRunLoop_) {
            detachEditorHostRunLoop(hostRunLoop_);
            hostRunLoop_ = nullptr;
        }
    }

    Steinberg::IPtr<Steinberg::Linux::IRunLoop> hostRunLoop_;
    bool x11Frame_ = false;
#endif
};

} // namespace Krate::Plugins
