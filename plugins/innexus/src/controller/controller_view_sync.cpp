// ==============================================================================
// Edit Controller Implementation
// ==============================================================================

#include "controller.h"
#include "dsp/harmonic_snapshot_json.h"
#include "parameters/innexus_params.h"
#include "parameters/note_value_ui.h"
#include "plugin_ids.h"
#include "preset/innexus_preset_config.h"
#include "update/innexus_update_config.h"
#include "version.h"

#include "controller/views/harmonic_display_view.h"
#include "controller/views/confidence_indicator_view.h"
#include "controller/views/memory_slot_status_view.h"
#include "controller/views/evolution_position_view.h"
#include "controller/views/modulator_activity_view.h"
#include "controller/modulator_sub_controller.h"
#include "ui/adsr_expanded_overlay.h"
#include "controller/sample_drop_target.h"
#include "ui/adsr_display.h"
#include "ui/preset_browser_view.h"
#include "ui/save_preset_dialog_view.h"
#include "ui/update_banner_view.h"
#include "display/shared_display_bridge.h"
#include "display/display_bridge_log.h"

#include "vstgui/uidescription/uiattributes.h"
#include "vstgui/lib/controls/ctextlabel.h"
#include "vstgui/lib/cfileselector.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cviewcontainer.h"
#include "pluginterfaces/base/ibstream.h"
#include "public.sdk/source/common/memorystream.h"
#include "base/source/fstreamer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

namespace Innexus {

namespace {

/// The container that holds the control with this tag, at any depth below `parent`; nullptr when there is none.
VSTGUI::CViewContainer* containerOfControl(VSTGUI::CViewContainer* parent, Steinberg::Vst::ParamID tag)
{
    if (!parent)
        return nullptr;
    VSTGUI::ViewIterator it(parent);
    while (*it) {
        if (const auto* control = dynamic_cast<VSTGUI::CControl*>(*it);
            control && control->getTag() == static_cast<int32_t>(tag))
            return parent;
        if (auto* found = containerOfControl((*it)->asViewContainer(), tag))
            return found;
        ++it;
    }
    return nullptr;
}

/// Looks the container up at the first call in its window.
void findContainer(EditorViews::ContainerSlot& slot, const EditorWindows::Window& window, Steinberg::Vst::ParamID tag)
{
    if (!slot)
        slot = containerOfControl(window.frame(), tag);
}

void showContainer(VSTGUI::CViewContainer* container, bool visible)
{
    if (!container)
        return;
    container->setVisible(visible);
    if (container->getParentView())
        container->getParentView()->invalid();
}

} // namespace

// ==============================================================================
// Controller view sync: sample display + section visibility + display timer
// ==============================================================================


// ==============================================================================
// updateAdsrDisplayFromParams — push current ADSR parameter values to display
// ==============================================================================
void Controller::updateAdsrDisplayFromParams(Krate::Plugins::ADSRDisplay* display)
{
    if (!display)
        return;

    // Read normalized values and convert to plain ms using log mapping
    // This matches the processor's denormalization: ms = kMin * pow(kMax/kMin, norm)
    constexpr float kMin = 1.0f;
    constexpr float kMax = 5000.0f;
    auto normToMs = [&](Steinberg::Vst::ParamID id) -> float {
        auto norm = static_cast<float>(getParamNormalized(id));
        return kMin * std::pow(kMax / kMin, norm);
    };

    display->setAttackMs(normToMs(kAdsrAttackId));
    display->setDecayMs(normToMs(kAdsrDecayId));
    display->setSustainLevel(
        static_cast<float>(getParamNormalized(kAdsrSustainId)));
    display->setReleaseMs(normToMs(kAdsrReleaseId));

    // Curve amounts: normalized [0,1] -> plain [-1,+1]
    auto normToCurve = [&](Steinberg::Vst::ParamID id) -> float {
        return static_cast<float>(getParamNormalized(id)) * 2.0f - 1.0f;
    };

    display->setAttackCurve(normToCurve(kAdsrAttackCurveId));
    display->setDecayCurve(normToCurve(kAdsrDecayCurveId));
    display->setReleaseCurve(normToCurve(kAdsrReleaseCurveId));
}

// ==============================================================================
// onSampleFileSelected — called by SampleLoadSubController
// ==============================================================================
void Controller::onSampleFileSelected(const std::string& filePath)
{
    // Extract filename for display
    auto filename = std::filesystem::path(filePath).filename().string();
    loadedSampleFilename_ = filename;
    loadedSampleFullPath_ = filePath;
    setSampleFilenameDisplay(filename, filePath);

    // Send file path to processor via IMessage
    auto* msg = allocateMessage();
    if (!msg)
        return;
    msg->setMessageID("LoadSampleFile");
    auto* attrs = msg->getAttributes();
    attrs->setBinary("path", filePath.data(),
                     static_cast<Steinberg::uint32>(filePath.size()));
    sendMessage(msg);
    msg->release();
}

// ==============================================================================
// setSampleFilenameDisplay
// ==============================================================================
void Controller::setSampleFilenameDisplay(const std::string& filename,
                                          const std::string& fullPath)
{
    windows_.forEach([&filename, &fullPath](EditorWindows::Window& window) {
        if (auto* label = window->sampleFilenameLabel.get())
        {
            label->setText(VSTGUI::UTF8String(filename));
            label->setTooltipText(VSTGUI::UTF8String(fullPath));
            label->invalid();
        }
    });
}

// ==============================================================================
// updateSectionVisibility
// ==============================================================================
void Controller::updateSectionVisibility(EditorWindows::Window& window)
{
    updateSampleLoadVisibility(window);
    updateImpactKnobVisibility(window);
    updateBowVisibility(window);
    updateResonatorVisibility(window);
    updateFeedbackVisibility(window);
}

// ==============================================================================
// updateSampleLoadVisibility
// ==============================================================================
void Controller::updateSampleLoadVisibility(EditorWindows::Window& window)
{
    // InputSource: 0 = Sample (show), 1 = Sidechain (hide)
    auto* param = getParameterObject(kInputSourceId);
    if (!param)
        return;

    bool isSampleMode = param->getNormalized() < 0.5;
    showContainer(window->sampleLoadContainer, isSampleMode);
}

// ==============================================================================
// updateImpactKnobVisibility
// ==============================================================================
void Controller::updateImpactKnobVisibility(EditorWindows::Window& window)
{
    findContainer(window->impactKnobContainer, window, kImpactHardnessId);

    // ExciterType: StringListParameter with 3 values
    // Normalized: 0.0 = Residual, 0.5 = Impact, 1.0 = Bow
    // Show Impact knobs only when ExciterType == Impact (norm ~0.5)
    auto* param = getParameterObject(kExciterTypeId);
    if (!param)
        return;

    float norm = param->getNormalized();
    bool isImpact = (norm >= 0.25f && norm < 0.75f);
    showContainer(window->impactKnobContainer, isImpact);
}

// ==============================================================================
// updateBowVisibility
// ==============================================================================
void Controller::updateBowVisibility(EditorWindows::Window& window)
{
    findContainer(window->bowKnobContainer, window, kBowPressureId);

    // ExciterType: StringListParameter with 3 values
    // Normalized: 0.0 = Residual, 0.5 = Impact, 1.0 = Bow
    // Show Bow knobs only when ExciterType == Bow (norm >= 0.75)
    auto* param = getParameterObject(kExciterTypeId);
    if (!param)
        return;

    float norm = param->getNormalized();
    bool isBow = (norm >= 0.75f);
    showContainer(window->bowKnobContainer, isBow);
}

// ==============================================================================
// updateResonatorVisibility
// ==============================================================================
void Controller::updateResonatorVisibility(EditorWindows::Window& window)
{
    findContainer(window->modalKnobContainer, window, kResonanceStretchId);
    findContainer(window->waveguideKnobContainer, window, kWaveguideStiffnessId);

    // ResonanceType: StringListParameter with 2 values
    // Normalized: 0.0 = Modal, 1.0 = Waveguide
    auto* param = getParameterObject(kResonanceTypeId);
    if (!param)
        return;

    float norm = param->getNormalized();
    bool isModal = (norm < 0.5f);      // Modal = 0.0
    bool isWaveguide = (norm >= 0.5f); // Waveguide = 1.0

    showContainer(window->modalKnobContainer, isModal);
    showContainer(window->waveguideKnobContainer, isWaveguide);
}

// ==============================================================================
// updateFeedbackVisibility
// ==============================================================================
void Controller::updateFeedbackVisibility(EditorWindows::Window& window)
{
    findContainer(window->feedbackContainer, window, kAnalysisFeedbackId);
    findContainer(window->latencyModeContainer, window, kLatencyModeId);

    // InputSource: 0 = Sample, 1 = Sidechain
    // Both feedback and latency mode only work in sidechain mode.
    auto* param = getParameterObject(kInputSourceId);
    if (!param)
        return;

    bool isSidechain = param->getNormalized() >= 0.5;
    showContainer(window->feedbackContainer, isSidechain);
    showContainer(window->latencyModeContainer, isSidechain);
}

// ==============================================================================
// onDisplayTimerFired (T016: FR-049)
// ==============================================================================
void Controller::onDisplayTimerFired()
{
    // Tier 3 fallback: if DataExchange hasn't delivered data after ~330ms,
    // read directly from the processor's shared display buffer
    if (!dataExchangeActive_ && sharedDisplay_) {
        ++fallbackTickCounter_;
        if (fallbackTickCounter_ > 10) { // ~330ms at 30ms timer
            if (fallbackTickCounter_ == 11)
                KRATE_BRIDGE_LOG("Innexus::Controller — Tier 3 fallback ACTIVATED (no DataExchange after ~330ms)");
            auto counter = sharedDisplay_->frameCounter.load(std::memory_order_acquire);
            if (counter != lastProcessedFrameCounter_) {
                std::memcpy(&cachedDisplayData_, &sharedDisplay_->buffer,
                    sizeof(DisplayData));
                cachedDisplayData_.frameCounter = counter;
            }
        }
    }

    // Check if we have new data (frame counter changed)
    if (cachedDisplayData_.frameCounter == lastProcessedFrameCounter_)
    {
        // No new frame — track staleness. When the host stops calling
        // process() (e.g. playback stopped), clear the display so it
        // doesn't show stale partial data indefinitely.
        if (staleTickCount_ < kStaleTickThreshold)
        {
            ++staleTickCount_;
            if (staleTickCount_ == kStaleTickThreshold)
            {
                // The empty data keeps the counter of the last frame, so that
                // neither it nor that frame counts as a new one at the next tick.
                cachedDisplayData_ = DisplayData{};
                cachedDisplayData_.frameCounter = lastProcessedFrameCounter_;
                ++displayRevision_;
            }
        }
        return;
    }

    staleTickCount_ = 0;
    lastProcessedFrameCounter_ = cachedDisplayData_.frameCounter;
    ++displayRevision_;
}

// ==============================================================================
// showDisplayData
// ==============================================================================
void Controller::showDisplayData(EditorWindows::Window& window) const
{
    // Update each custom view with cached display data
    if (window->harmonicDisplay)
        window->harmonicDisplay->updateData(cachedDisplayData_);

    if (window->confidenceIndicator)
        window->confidenceIndicator->updateData(cachedDisplayData_);

    if (window->memorySlotStatus)
        window->memorySlotStatus->updateData(cachedDisplayData_);

    if (window->evolutionPosition)
    {
        // Evolution is active when the enable parameter is on
        // We approximate by checking if the position is non-zero
        // or if the cached data shows it active
        bool evolutionActive = cachedDisplayData_.evolutionPosition > 0.001f ||
                               cachedDisplayData_.manualMorphPosition > 0.001f;
        window->evolutionPosition->updateData(cachedDisplayData_, evolutionActive);
    }

    if (window->modulatorActivity[0])
        window->modulatorActivity[0]->updateData(
            cachedDisplayData_.mod1Phase,
            cachedDisplayData_.mod1Active);

    if (window->modulatorActivity[1])
        window->modulatorActivity[1]->updateData(
            cachedDisplayData_.mod2Phase,
            cachedDisplayData_.mod2Active);

    // WI-9: ADSR playback state arrives as copied scalars on the display block,
    // not as pointers into processor-owned atomics.
    const auto showPlayback = [this](Krate::Plugins::ADSRDisplay* display) {
        if (display)
            display->setPlaybackState(
                cachedDisplayData_.adsrEnvelopeOutput,
                static_cast<int>(cachedDisplayData_.adsrStage),
                cachedDisplayData_.adsrActive != 0);
    };
    showPlayback(window->adsrDisplay);
    if (window->adsrExpandedOverlay)
        showPlayback(window->adsrExpandedOverlay->getDisplay());
}
} // namespace Innexus
