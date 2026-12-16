// ==============================================================================
// Editor panel structure, one case per delay mode ([iterum][ui]; design-system.md 9.4 step 3)
// ==============================================================================
// Opens the real editor.uidesc headlessly, switches the Mode control through all ten delay modes and checks, for
// each mode, that every control-tag of section 7 of specs/iterum-ui-redesign/design-system.md is live and built as
// the widget the design names (an unregistered class comes out of the factory as a plain CViewContainer, which the
// container count catches). Further cases cover the conditional groups (8.2) and the Sync retag at panel build (9.3).
//
// Every search starts at the template root (frame child 0), never at the frame: the preset browser overlay is frame
// child 1 and reuses tags 0-31.

#include <editor_lifecycle_harness.h>

#include "controller/controller.h"
#include "controller/custom_views.h"
#include "controller/delay_time_sync_controller.h"
#include "delay_mode.h"
#include "plugin_ids.h"
#include "ui/tap_pattern_editor.h"
// The shared controls the uidesc names register their ViewCreators when their header is included; the plugin does
// that in entry.cpp, which plugin_tests does not compile.
#include "ui/arc_knob.h"
#include "ui/fieldset_container.h"
#include "ui/icon_segment_button.h"
#include "ui/toggle_button.h"

#include <base/source/updatehandler.h>
#include <vstgui/lib/cframe.h>
#include <vstgui/lib/controls/ccontrol.h>
#include <vstgui/lib/controls/coptionmenu.h>
#include <vstgui/lib/controls/cparamdisplay.h>
#include <vstgui/lib/controls/csegmentbutton.h>
#include <vstgui/lib/controls/cslider.h>
#include <vstgui/lib/controls/ctextlabel.h>
#include <vstgui/plugin-bindings/vst3editor.h>
#include <vstgui/uidescription/uiattributes.h>
#include <vstgui/uidescription/uiviewswitchcontainer.h>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <typeinfo>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

using VSTGUI::CControl;
using VSTGUI::CView;
using VSTGUI::CViewContainer;

constexpr std::int32_t kDigitalAgeLabelTag = 9902;  // the Age label's control-tag (controller.cpp, DigitalAgeLabel)
constexpr int kModeCount = static_cast<int>(Iterum::DelayMode::NumModes);

void forEachDescendant(CViewContainer* container, const std::function<void(CView*)>& fn) {
    container->forEachChild([&](CView* child) {
        fn(child);
        if (auto* sub = child->asViewContainer()) {
            forEachDescendant(sub, fn);
        }
    });
}

[[nodiscard]] std::vector<CControl*> controlsWithTag(CViewContainer* root, std::int32_t tag) {
    std::vector<CControl*> found;
    forEachDescendant(root, [&](CView* v) {
        if (auto* c = dynamic_cast<CControl*>(v); c != nullptr && c->getTag() == tag) {
            found.push_back(c);
        }
    });
    return found;
}

[[nodiscard]] CControl* firstWithTag(CViewContainer* root, std::int32_t tag) {
    const auto all = controlsWithTag(root, tag);
    return all.empty() ? nullptr : all.front();
}

/// A readout: a CParamDisplay that is not a CTextLabel (CTextLabel derives from CParamDisplay).
[[nodiscard]] bool isReadout(const CControl* c) {
    return dynamic_cast<const VSTGUI::CParamDisplay*>(c) != nullptr && dynamic_cast<const VSTGUI::CTextLabel*>(c) == nullptr;
}

/// The view and every ancestor up to (not including) @p root are visible.
[[nodiscard]] bool effectivelyVisible(const CView* view, const CView* root) {
    for (const CView* v = view; v != nullptr && v != root; v = v->getParentView()) {
        if (!v->isVisible()) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] VSTGUI::UIViewSwitchContainer* findSwitchContainer(CViewContainer* root) {
    VSTGUI::UIViewSwitchContainer* found = nullptr;
    forEachDescendant(root, [&](CView* v) {
        if (found == nullptr) {
            found = dynamic_cast<VSTGUI::UIViewSwitchContainer*>(v);
        }
    });
    return found;
}

/// The real editor, opened headlessly on a fresh controller.
class HeadlessEditor {
public:
    /// @p beforeOpen runs on the initialized controller before the editor is built (e.g. to set Sync state).
    explicit HeadlessEditor(const std::function<void(Iterum::Controller&)>& beforeOpen = {})
        : controller_(Steinberg::owned(new Iterum::Controller())) {
        REQUIRE(controller_->initialize(nullptr) == Steinberg::kResultOk);
        if (beforeOpen) {
            beforeOpen(*controller_);
        }
        Krate::TestSupport::ensureVstguiInitialized();
        const std::string uidescPath = std::string(ITERUM_RESOURCES_DIR) + "/editor.uidesc";
        editor_ = new VSTGUI::VST3Editor(controller_.get(), "Editor", uidescPath.c_str());
        view_ = editor_;
        opened_ = view_->attached(nullptr, Krate::TestSupport::nativePlatformType()) == Steinberg::kResultTrue;
        REQUIRE(opened_);

        VSTGUI::CFrame* frame = editor_->getFrame();
        REQUIRE(frame != nullptr);
        root_ = frame->getView(0) != nullptr ? frame->getView(0)->asViewContainer() : nullptr;
        REQUIRE(root_ != nullptr);
        // A headless frame has no window, so CFrame::open never attaches the tree.
        if (!root_->isAttached()) {
            root_->attached(frame);
        }
        Steinberg::UpdateHandler::instance()->triggerDeferedUpdates();

        panels_ = findSwitchContainer(root_);
        REQUIRE(panels_ != nullptr);
        // No timer runs here: an animated swap would only complete at the next switch.
        panels_->setAnimationTime(0);
        modeControl_ = firstWithTag(root_, Iterum::kModeId);
        REQUIRE(modeControl_ != nullptr);
    }

    ~HeadlessEditor() {
        if (view_ != nullptr) {
            if (opened_) {
                view_->removed();
            }
            view_->release();
        }
        controller_->terminate();
    }

    HeadlessEditor(const HeadlessEditor&) = delete;
    HeadlessEditor& operator=(const HeadlessEditor&) = delete;
    HeadlessEditor(HeadlessEditor&&) = delete;
    HeadlessEditor& operator=(HeadlessEditor&&) = delete;

    void switchTo(int mode) {
        modeControl_->setValueNormalized(static_cast<float>(mode) / static_cast<float>(kModeCount - 1));
        modeControl_->valueChanged();
        Steinberg::UpdateHandler::instance()->triggerDeferedUpdates();
    }

    void setParam(Steinberg::Vst::ParamID id, double normalized) {
        controller_->setParamNormalized(id, normalized);
        Steinberg::UpdateHandler::instance()->triggerDeferedUpdates();
    }

    [[nodiscard]] CViewContainer* root() const { return root_; }
    /// The current mode panel: the switch container's first child.
    [[nodiscard]] CViewContainer* panel() const {
        CView* first = panels_->getView(0);
        return first != nullptr ? first->asViewContainer() : nullptr;
    }

private:
    Steinberg::IPtr<Iterum::Controller> controller_;
    VSTGUI::VST3Editor* editor_ = nullptr;
    Steinberg::IPlugView* view_ = nullptr;
    bool opened_ = false;
    CViewContainer* root_ = nullptr;
    VSTGUI::UIViewSwitchContainer* panels_ = nullptr;
    CControl* modeControl_ = nullptr;
};

/// Sync off in every mode that has it, so every time knob carries its free-time tag.
void syncOffEverywhere(Iterum::Controller& c) {
    for (auto id : {Iterum::kGranularTimeModeId, Iterum::kSpectralTimeModeId, Iterum::kShimmerTimeModeId,
                    Iterum::kBBDTimeModeId, Iterum::kDigitalTimeModeId, Iterum::kPingPongTimeModeId,
                    Iterum::kReverseTimeModeId, Iterum::kTapeTimeModeId}) {
        c.setParamNormalized(id, 0.0);
    }
}

// ------------------------------------------------------------------------------
// Section 7 tables
// ------------------------------------------------------------------------------

/// Widget kinds of design-system.md section 7 (K knob, S slider, B bipolar, SEG segment, M menu / core select,
/// T toggle, L the Digital Age label, and the three MultiTap custom views).
enum class W : std::uint8_t { K, S, B, SEG, M, T, L, TapEditor, CopyButton, ResetButton };

struct Row {
    std::int32_t tag;
    W kind;
};

struct PanelSpec {
    const char* name;
    int mode;
    std::vector<Row> rows;
    std::vector<std::int32_t> absentTags;  // the NoteValue tag while Sync is off
    int fieldsets;
    int plainContainers;  // core cells + wrappers + centre ticks
};

[[nodiscard]] const char* kindName(W k) {
    switch (k) {
        case W::K: return "ArcKnob";
        case W::S: return "CSlider";
        case W::B: return "CSlider (draw-value-from-center)";
        case W::SEG: return "CSegmentButton";
        case W::M: return "COptionMenu";
        case W::T: return "ToggleButton";
        case W::L: return "CTextLabel";
        case W::TapEditor: return "TapPatternEditor";
        case W::CopyButton: return "CopyPatternButton";
        case W::ResetButton: return "ResetPatternButton";
    }
    return "?";
}

[[nodiscard]] bool isKind(CControl* c, W k) {
    switch (k) {
        case W::K: return dynamic_cast<Krate::Plugins::ArcKnob*>(c) != nullptr;
        case W::S: return dynamic_cast<VSTGUI::CSlider*>(c) != nullptr;
        case W::B: {
            auto* s = dynamic_cast<VSTGUI::CSlider*>(c);
            return s != nullptr && (s->getDrawStyle() & VSTGUI::CSlider::kDrawValueFromCenter) != 0;
        }
        case W::SEG: return dynamic_cast<VSTGUI::CSegmentButton*>(c) != nullptr;
        case W::M: return dynamic_cast<VSTGUI::COptionMenu*>(c) != nullptr;
        case W::T: return dynamic_cast<Krate::Plugins::ToggleButton*>(c) != nullptr;
        case W::L: return dynamic_cast<VSTGUI::CTextLabel*>(c) != nullptr;
        case W::TapEditor: return dynamic_cast<Iterum::TapPatternEditor*>(c) != nullptr;
        case W::CopyButton: return dynamic_cast<CopyPatternButton*>(c) != nullptr;
        case W::ResetButton: return dynamic_cast<ResetPatternButton*>(c) != nullptr;
    }
    return false;
}

[[nodiscard]] bool needsReadout(W k) { return k == W::K || k == W::S || k == W::B; }

void checkPanel(const PanelSpec& spec) {
    HeadlessEditor ed(syncOffEverywhere);
    ed.switchTo(spec.mode);
    CViewContainer* panel = ed.panel();
    REQUIRE(panel != nullptr);
    INFO("panel " << spec.name);

    for (const Row& row : spec.rows) {
        INFO("tag " << row.tag << " expected " << kindName(row.kind));
        const auto controls = controlsWithTag(panel, row.tag);
        bool hasKind = false;
        bool hasReadout = false;
        for (auto* c : controls) {
            hasKind = hasKind || isKind(c, row.kind);
            hasReadout = hasReadout || isReadout(c);
        }
        CHECK(hasKind);
        if (needsReadout(row.kind)) {
            CHECK(hasReadout);
        }
    }
    for (std::int32_t tag : spec.absentTags) {
        INFO("tag " << tag << " must have no view while Sync is off");
        CHECK(controlsWithTag(panel, tag).empty());
    }

    int fieldsets = 0;
    int plain = 0;
    forEachDescendant(panel, [&](CView* v) {
        if (dynamic_cast<Krate::Plugins::FieldsetContainer*>(v) != nullptr) {
            ++fieldsets;
        }
        if (typeid(*v) == typeid(CViewContainer)) {
            ++plain;
        }
    });
    CHECK(fieldsets == spec.fieldsets);
    CHECK(plain == spec.plainContainers);
}

}  // namespace

using namespace Iterum;

// ==============================================================================
// Chrome
// ==============================================================================

TEST_CASE("Iterum editor chrome: Mode strip, Gain knob and Gain readout", "[iterum][ui]") {
    HeadlessEditor ed;
    CViewContainer* root = ed.root();

    bool modeStrip = false;
    for (auto* c : controlsWithTag(root, kModeId)) {
        modeStrip = modeStrip || dynamic_cast<Krate::Plugins::IconSegmentButton*>(c) != nullptr;
    }
    CHECK(modeStrip);

    bool gainKnob = false;
    bool gainReadout = false;
    for (auto* c : controlsWithTag(root, kGainId)) {
        gainKnob = gainKnob || dynamic_cast<Krate::Plugins::ArcKnob*>(c) != nullptr;
        gainReadout = gainReadout || isReadout(c);
    }
    CHECK(gainKnob);
    CHECK(gainReadout);

    // The editor is the fixed 940 x 608 window of section 2.1.
    CHECK(root->getViewSize().getWidth() == 940);
    CHECK(root->getViewSize().getHeight() == 608);
}

// ==============================================================================
// Every control of every mode is live and of the designed class (section 7)
// ==============================================================================

TEST_CASE("Iterum editor panel Granular: every control live and of the designed class", "[iterum][ui]") {
    checkPanel({.name = "GranularPanel",
                .mode = 0,
                .rows = {{.tag = kGranularDelayTimeId, .kind = W::K}, {.tag = kGranularTimeModeId, .kind = W::T},
                         {.tag = kGranularFeedbackId, .kind = W::K}, {.tag = kGranularMixId, .kind = W::K},
                         {.tag = kGranularFreezeId, .kind = W::T}, {.tag = kGranularGrainSizeId, .kind = W::S},
                         {.tag = kGranularDensityId, .kind = W::S}, {.tag = kGranularEnvelopeTypeId, .kind = W::SEG},
                         {.tag = kGranularPitchId, .kind = W::B}, {.tag = kGranularPitchQuantId, .kind = W::M},
                         {.tag = kGranularPitchSprayId, .kind = W::S},
                         {.tag = kGranularPositionSprayId, .kind = W::S},
                         {.tag = kGranularPanSprayId, .kind = W::S}, {.tag = kGranularReverseProbId, .kind = W::S},
                         {.tag = kGranularTextureId, .kind = W::S}, {.tag = kGranularJitterId, .kind = W::S},
                         {.tag = kGranularStereoWidthId, .kind = W::S}},
                .absentTags = {kGranularNoteValueId},
                .fieldsets = 5,
                .plainContainers = 4});
}

TEST_CASE("Iterum editor panel Spectral: every control live and of the designed class", "[iterum][ui]") {
    checkPanel({.name = "SpectralPanel",
                .mode = 1,
                .rows = {{.tag = kSpectralBaseDelayId, .kind = W::K}, {.tag = kSpectralTimeModeId, .kind = W::T},
                         {.tag = kSpectralFeedbackId, .kind = W::K}, {.tag = kSpectralMixId, .kind = W::K},
                         {.tag = kSpectralFreezeId, .kind = W::T}, {.tag = kSpectralSpreadId, .kind = W::S},
                         {.tag = kSpectralSpreadDirectionId, .kind = W::M},
                         {.tag = kSpectralSpreadCurveId, .kind = W::M},
                         {.tag = kSpectralFeedbackTiltId, .kind = W::B}, {.tag = kSpectralDiffusionId, .kind = W::S},
                         {.tag = kSpectralFFTSizeId, .kind = W::SEG}, {.tag = kSpectralStereoWidthId, .kind = W::S}},
                .absentTags = {kSpectralNoteValueId},
                .fieldsets = 3,
                .plainContainers = 4});
}

TEST_CASE("Iterum editor panel Shimmer: every control live and of the designed class", "[iterum][ui]") {
    checkPanel({.name = "ShimmerPanel",
                .mode = 2,
                .rows = {{.tag = kShimmerDelayTimeId, .kind = W::K}, {.tag = kShimmerTimeModeId, .kind = W::T},
                         {.tag = kShimmerFeedbackId, .kind = W::K}, {.tag = kShimmerMixId, .kind = W::K},
                         {.tag = kShimmerPitchSemitonesId, .kind = W::B}, {.tag = kShimmerPitchCentsId, .kind = W::B},
                         {.tag = kShimmerPitchBlendId, .kind = W::S}, {.tag = kShimmerDiffusionSizeId, .kind = W::S},
                         {.tag = kShimmerFilterEnabledId, .kind = W::T},
                         {.tag = kShimmerFilterCutoffId, .kind = W::S}},
                .absentTags = {kShimmerNoteValueId},
                .fieldsets = 3,
                .plainContainers = 5});
}

TEST_CASE("Iterum editor panel Tape: every control live and of the designed class", "[iterum][ui]") {
    checkPanel({.name = "TapePanel",
                .mode = 3,
                .rows = {{.tag = kTapeMotorSpeedId, .kind = W::K}, {.tag = kTapeTimeModeId, .kind = W::T},
                         {.tag = kTapeFeedbackId, .kind = W::K}, {.tag = kTapeMixId, .kind = W::K},
                         {.tag = kTapeMotorInertiaId, .kind = W::S}, {.tag = kTapeWearId, .kind = W::S},
                         {.tag = kTapeSaturationId, .kind = W::S}, {.tag = kTapeAgeId, .kind = W::S},
                         {.tag = kTapeSpliceEnabledId, .kind = W::T}, {.tag = kTapeSpliceIntensityId, .kind = W::S},
                         {.tag = kTapeHead1EnabledId, .kind = W::T}, {.tag = kTapeHead1LevelId, .kind = W::S},
                         {.tag = kTapeHead1PanId, .kind = W::B}, {.tag = kTapeHead2EnabledId, .kind = W::T},
                         {.tag = kTapeHead2LevelId, .kind = W::S}, {.tag = kTapeHead2PanId, .kind = W::B},
                         {.tag = kTapeHead3EnabledId, .kind = W::T}, {.tag = kTapeHead3LevelId, .kind = W::S},
                         {.tag = kTapeHead3PanId, .kind = W::B}},
                .absentTags = {kTapeNoteValueId},
                .fieldsets = 4,
                .plainContainers = 6});
}

TEST_CASE("Iterum editor panel BBD: every control live and of the designed class", "[iterum][ui]") {
    checkPanel({.name = "BBDPanel",
                .mode = 4,
                .rows = {{.tag = kBBDDelayTimeId, .kind = W::K}, {.tag = kBBDTimeModeId, .kind = W::T},
                         {.tag = kBBDFeedbackId, .kind = W::K}, {.tag = kBBDMixId, .kind = W::K},
                         {.tag = kBBDEraId, .kind = W::SEG}, {.tag = kBBDAgeId, .kind = W::S},
                         {.tag = kBBDModDepthId, .kind = W::S}, {.tag = kBBDModRateId, .kind = W::S}},
                .absentTags = {kBBDNoteValueId},
                .fieldsets = 2,
                .plainContainers = 3});
}

TEST_CASE("Iterum editor panel Digital: every control live and of the designed class", "[iterum][ui]") {
    checkPanel({.name = "DigitalPanel",
                .mode = 5,
                .rows = {{.tag = kDigitalDelayTimeId, .kind = W::K}, {.tag = kDigitalTimeModeId, .kind = W::T},
                         {.tag = kDigitalFeedbackId, .kind = W::K}, {.tag = kDigitalMixId, .kind = W::K},
                         {.tag = kDigitalEraId, .kind = W::SEG}, {.tag = kDigitalAgeId, .kind = W::S},
                         {.tag = kDigitalAgeLabelTag, .kind = W::L},
                         {.tag = kDigitalLimiterCharacterId, .kind = W::SEG},
                         {.tag = kDigitalWavefoldAmountId, .kind = W::S},
                         {.tag = kDigitalWavefoldSymmetryId, .kind = W::B},
                         {.tag = kDigitalWavefoldTypeId, .kind = W::SEG}, {.tag = kDigitalModDepthId, .kind = W::S},
                         {.tag = kDigitalModRateId, .kind = W::S}, {.tag = kDigitalModWaveformId, .kind = W::M},
                         {.tag = kDigitalWidthId, .kind = W::S}},
                .absentTags = {kDigitalNoteValueId},
                .fieldsets = 4,
                .plainContainers = 4});
}

TEST_CASE("Iterum editor panel PingPong: every control live and of the designed class", "[iterum][ui]") {
    checkPanel({.name = "PingPongPanel",
                .mode = 6,
                .rows = {{.tag = kPingPongDelayTimeId, .kind = W::K}, {.tag = kPingPongTimeModeId, .kind = W::T},
                         {.tag = kPingPongFeedbackId, .kind = W::K}, {.tag = kPingPongMixId, .kind = W::K},
                         {.tag = kPingPongLRRatioId, .kind = W::M}, {.tag = kPingPongCrossFeedbackId, .kind = W::S},
                         {.tag = kPingPongModDepthId, .kind = W::S}, {.tag = kPingPongModRateId, .kind = W::S},
                         {.tag = kPingPongWidthId, .kind = W::S}},
                .absentTags = {kPingPongNoteValueId},
                .fieldsets = 3,
                .plainContainers = 3});
}

TEST_CASE("Iterum editor panel Reverse: every control live and of the designed class", "[iterum][ui]") {
    checkPanel({.name = "ReversePanel",
                .mode = 7,
                .rows = {{.tag = kReverseChunkSizeId, .kind = W::K}, {.tag = kReverseTimeModeId, .kind = W::T},
                         {.tag = kReverseFeedbackId, .kind = W::K}, {.tag = kReverseMixId, .kind = W::K},
                         {.tag = kReversePlaybackModeId, .kind = W::SEG}, {.tag = kReverseCrossfadeId, .kind = W::S},
                         {.tag = kReverseFilterEnabledId, .kind = W::T}, {.tag = kReverseFilterCutoffId, .kind = W::S},
                         {.tag = kReverseFilterTypeId, .kind = W::SEG}},
                .absentTags = {kReverseNoteValueId},
                .fieldsets = 2,
                .plainContainers = 3});
}

TEST_CASE("Iterum editor panel MultiTap: every control live and of the designed class", "[iterum][ui]") {
    checkPanel({.name = "MultiTapPanel",
                .mode = 8,
                .rows = {{.tag = kMultiTapTimingPatternId, .kind = W::M}, {.tag = kMultiTapFeedbackId, .kind = W::K},
                         {.tag = kMultiTapMixId, .kind = W::K}, {.tag = kMultiTapSpatialPatternId, .kind = W::M},
                         {.tag = kMultiTapTapCountId, .kind = W::S}, {.tag = kMultiTapMorphTimeId, .kind = W::S},
                         {.tag = kMultiTapNoteValueId, .kind = W::M},
                         {.tag = kMultiTapNoteModifierId, .kind = W::SEG},
                         {.tag = kMultiTapFeedbackLPCutoffId, .kind = W::S},
                         {.tag = kMultiTapFeedbackHPCutoffId, .kind = W::S},
                         {.tag = kMultiTapSnapDivisionId, .kind = W::M},
                         {.tag = kMultiTapCustomLengthId, .kind = W::M},
                         {.tag = kMultiTapPatternEditorTagId, .kind = W::TapEditor},
                         {.tag = kMultiTapCopyPatternButtonTagId, .kind = W::CopyButton},
                         {.tag = kMultiTapResetPatternButtonTagId, .kind = W::ResetButton}},
                .absentTags = {},
                .fieldsets = 4,
                .plainContainers = 4});
}

TEST_CASE("Iterum editor panel Freeze: every control live and of the designed class", "[iterum][ui]") {
    checkPanel({.name = "FreezePanel",
                .mode = 9,
                .rows = {{.tag = kFreezeSliceLengthId, .kind = W::K}, {.tag = kFreezePatternTypeId, .kind = W::M},
                         {.tag = kFreezeMixId, .kind = W::K}, {.tag = kFreezeSliceModeId, .kind = W::SEG},
                         {.tag = kFreezeEnvelopeAttackId, .kind = W::S},
                         {.tag = kFreezeEnvelopeReleaseId, .kind = W::S},
                         {.tag = kFreezeEnvelopeShapeId, .kind = W::SEG},
                         {.tag = kFreezeEuclideanStepsId, .kind = W::S},
                         {.tag = kFreezeEuclideanHitsId, .kind = W::S},
                         {.tag = kFreezeEuclideanRotationId, .kind = W::S},
                         {.tag = kFreezePatternRateId, .kind = W::M},
                         {.tag = kFreezeGranularDensityId, .kind = W::S},
                         {.tag = kFreezeGranularGrainSizeId, .kind = W::S},
                         {.tag = kFreezeGranularPositionJitterId, .kind = W::S},
                         {.tag = kFreezeGranularSizeJitterId, .kind = W::S},
                         {.tag = kFreezeDroneVoiceCountId, .kind = W::S},
                         {.tag = kFreezeDroneIntervalId, .kind = W::M}, {.tag = kFreezeDroneDriftId, .kind = W::S},
                         {.tag = kFreezeDroneDriftRateId, .kind = W::S}, {.tag = kFreezeNoiseColorId, .kind = W::M},
                         {.tag = kFreezeNoiseBurstRateId, .kind = W::M},
                         {.tag = kFreezeNoiseFilterTypeId, .kind = W::SEG},
                         {.tag = kFreezeNoiseFilterCutoffId, .kind = W::S},
                         {.tag = kFreezeNoiseFilterSweepId, .kind = W::S}, {.tag = kFreezeHoldId, .kind = W::T},
                         {.tag = kFreezeCaptureLengthId, .kind = W::M}, {.tag = kFreezeDryModeId, .kind = W::SEG}},
                .absentTags = {},
                .fieldsets = 6,
                .plainContainers = 3});
}

// ==============================================================================
// Conditional groups (section 8.2)
// ==============================================================================

TEST_CASE("Iterum editor Freeze: exactly one pattern variant fieldset is visible", "[iterum][ui]") {
    HeadlessEditor ed;
    ed.switchTo(9);
    CViewContainer* panel = ed.panel();
    REQUIRE(panel != nullptr);

    const std::int32_t anchors[4] = {kFreezeEuclideanStepsId, kFreezeGranularDensityId, kFreezeDroneVoiceCountId,
                                     kFreezeNoiseColorId};
    const double values[4] = {0.0, 1.0 / 3.0, 2.0 / 3.0, 1.0};
    for (int p = 0; p < 4; ++p) {
        ed.setParam(kFreezePatternTypeId, values[p]);
        INFO("pattern type " << p);
        int visible = 0;
        for (int a = 0; a < 4; ++a) {
            CControl* anchor = firstWithTag(panel, anchors[a]);
            REQUIRE(anchor != nullptr);
            auto* fieldset = dynamic_cast<Krate::Plugins::FieldsetContainer*>(anchor->getParentView());
            INFO("variant anchor " << anchors[a]);
            REQUIRE(fieldset != nullptr);
            const bool shown = effectivelyVisible(fieldset, panel);
            CHECK(shown == (a == p));
            visible += shown ? 1 : 0;
        }
        CHECK(visible == 1);
    }
}

TEST_CASE("Iterum editor MultiTap: note value, custom pattern and copy button follow the timing pattern",
          "[iterum][ui]") {
    // specs/iterum-tap-editor/design.md section 6: the TAP PATTERN fieldset and the editor are always visible; Snap,
    // Length, their two labels (922) and Reset show only for Custom; Copy (921) only below it.
    HeadlessEditor ed;
    ed.switchTo(8);
    CViewContainer* panel = ed.panel();
    REQUIRE(panel != nullptr);

    struct Step {
        double pattern;
        bool noteValue;
        bool custom;
        bool copy;
    };
    for (const Step s :
         {Step{.pattern = 2.0 / 19.0, .noteValue = false, .custom = false, .copy = true},
          Step{.pattern = 15.0 / 19.0, .noteValue = true, .custom = false, .copy = true},
          Step{.pattern = 1.0, .noteValue = false, .custom = true, .copy = false}}) {  // 1.0: pattern 19 of 19, Custom
        ed.setParam(kMultiTapTimingPatternId, s.pattern);
        INFO("timing pattern " << s.pattern * 19.0);

        CControl* noteValue = firstWithTag(panel, kMultiTapNoteValueId);
        REQUIRE(noteValue != nullptr);
        auto* noteFieldset = dynamic_cast<Krate::Plugins::FieldsetContainer*>(noteValue->getParentView());
        REQUIRE(noteFieldset != nullptr);
        CHECK(effectivelyVisible(noteFieldset, panel) == s.noteValue);

        CControl* tapEditor = firstWithTag(panel, kMultiTapPatternEditorTagId);
        REQUIRE(tapEditor != nullptr);
        auto* patternFieldset = dynamic_cast<Krate::Plugins::FieldsetContainer*>(tapEditor->getParentView());
        REQUIRE(patternFieldset != nullptr);
        CHECK(effectivelyVisible(patternFieldset, panel));
        CHECK(effectivelyVisible(tapEditor, panel));

        const std::int32_t customOnlyTags[] = {kMultiTapSnapDivisionId, kMultiTapCustomLengthId,
                                               kMultiTapResetPatternButtonTagId};
        for (std::int32_t tag : customOnlyTags) {
            INFO("tag " << tag);
            CControl* c = firstWithTag(panel, tag);
            REQUIRE(c != nullptr);
            CHECK(effectivelyVisible(c, panel) == s.custom);
        }
        const auto labels = controlsWithTag(panel, kMultiTapPatternEditorLabelTagId);
        REQUIRE(labels.size() == 2u);  // "Pattern Length" and "Snap"
        for (auto* label : labels) {
            CHECK(dynamic_cast<VSTGUI::CTextLabel*>(label) != nullptr);
            CHECK(effectivelyVisible(label, panel) == s.custom);
        }

        CControl* reset = firstWithTag(panel, kMultiTapResetPatternButtonTagId);
        REQUIRE(reset != nullptr);
        const auto copyViews = controlsWithTag(panel, kMultiTapCopyPatternButtonTagId);
        REQUIRE_FALSE(copyViews.empty());
        for (auto* copy : copyViews) {
            CHECK(effectivelyVisible(copy, panel) == s.copy);
            CHECK_FALSE((effectivelyVisible(copy, panel) && effectivelyVisible(reset, panel)));
        }
    }
}

TEST_CASE("Iterum editor MultiTap: the Copy caption masks the fieldset border", "[iterum][ui]") {
    // The TAP PATTERN fieldset's top border runs under the Copy row in 19 of 20 patterns (design section 6, finding 7).
    HeadlessEditor ed;
    ed.switchTo(8);
    CViewContainer* panel = ed.panel();
    REQUIRE(panel != nullptr);

    VSTGUI::CTextLabel* caption = nullptr;
    for (auto* c : controlsWithTag(panel, kMultiTapCopyPatternButtonTagId)) {
        if (auto* label = dynamic_cast<VSTGUI::CTextLabel*>(c)) caption = label;
    }
    REQUIRE(caption != nullptr);
    CHECK_FALSE(caption->getTransparency());
    CHECK(caption->getBackColor() == VSTGUI::CColor(0x1b, 0x1b, 0x22, 0xff));  // the panel colour

    for (auto* c : controlsWithTag(panel, kMultiTapPatternEditorLabelTagId)) {
        auto* label = dynamic_cast<VSTGUI::CTextLabel*>(c);
        REQUIRE(label != nullptr);
        CHECK_FALSE(label->getTransparency());
        CHECK((label->getStyle() & VSTGUI::CParamDisplay::kNoFrame) != 0);
    }
}

TEST_CASE("Iterum editor Digital: the Age row hides while Era is Pristine", "[iterum][ui]") {
    HeadlessEditor ed;
    ed.switchTo(5);
    CViewContainer* panel = ed.panel();
    REQUIRE(panel != nullptr);

    for (const double era : {0.0, 0.5}) {
        ed.setParam(kDigitalEraId, era);
        INFO("era " << era);
        const bool expectVisible = era >= 0.25;
        const auto age = controlsWithTag(panel, kDigitalAgeId);
        const auto label = controlsWithTag(panel, kDigitalAgeLabelTag);
        bool slider = false;
        bool readout = false;
        for (auto* c : age) {
            slider = slider || dynamic_cast<VSTGUI::CSlider*>(c) != nullptr;
            readout = readout || isReadout(c);
            CHECK(effectivelyVisible(c, panel) == expectVisible);
        }
        CHECK(slider);
        CHECK(readout);
        REQUIRE(label.size() == 1u);
        CHECK(effectivelyVisible(label.front(), panel) == expectVisible);
    }
}

// ==============================================================================
// Sync retags at panel build and on toggle (section 9.3, "Read the Sync state at panel build")
// ==============================================================================

namespace {

struct TagCount {
    int knobs = 0;
    int readouts = 0;
    int total = 0;
};

[[nodiscard]] TagCount countTag(CViewContainer* root, std::int32_t tag) {
    TagCount n;
    for (auto* c : controlsWithTag(root, tag)) {
        ++n.total;
        n.knobs += dynamic_cast<Krate::Plugins::ArcKnob*>(c) != nullptr ? 1 : 0;
        n.readouts += isReadout(c) ? 1 : 0;
    }
    return n;
}

}  // namespace

TEST_CASE("Iterum editor: the time knob and readout carry the note value tag while Sync is on", "[iterum][ui]") {
    HeadlessEditor ed([](Iterum::Controller& c) { c.setParamNormalized(kGranularTimeModeId, 1.0); });

    // Granular, Sync set before the editor opened: the panel is built synced.
    ed.switchTo(0);
    {
        const TagCount note = countTag(ed.root(), kGranularNoteValueId);
        CHECK(note.total == 2);
        CHECK(note.knobs == 1);
        CHECK(note.readouts == 1);
        CHECK(countTag(ed.root(), kGranularDelayTimeId).total == 0);
    }

    // Tape registers Synced by default too: its Time knob shows the note value.
    ed.switchTo(3);
    {
        const TagCount note = countTag(ed.root(), kTapeNoteValueId);
        CHECK(note.total == 2);
        CHECK(note.knobs == 1);
        CHECK(note.readouts == 1);
        CHECK(countTag(ed.root(), kTapeMotorSpeedId).total == 0);
    }

    // Digital registers Synced by default: nothing is set.
    ed.switchTo(5);
    {
        const TagCount note = countTag(ed.root(), kDigitalNoteValueId);
        CHECK(note.total == 2);
        CHECK(note.knobs == 1);
        CHECK(note.readouts == 1);
        CHECK(countTag(ed.root(), kDigitalDelayTimeId).total == 0);
    }

    // Sync off through the toggle: the pair goes back to the free time.
    CControl* sync = firstWithTag(ed.root(), kDigitalTimeModeId);
    REQUIRE(sync != nullptr);
    sync->setValueNormalized(0.0f);
    sync->valueChanged();
    Steinberg::UpdateHandler::instance()->triggerDeferedUpdates();
    {
        const TagCount free = countTag(ed.root(), kDigitalDelayTimeId);
        CHECK(free.total == 2);
        CHECK(free.knobs == 1);
        CHECK(free.readouts == 1);
        CHECK(countTag(ed.root(), kDigitalNoteValueId).total == 0);
    }
}

// The case above passes through a side door: VST3Editor binds the Sync toggle and calls its valueChanged()
// (vst3editor.cpp updateControlValue), so a toggle declared AFTER the knob and readout retags them. verifyView itself
// must read the Sync state while the panel is being built, when no control has a frame yet (UIDescription calls
// verifyView before addView), whatever order the cell declares its views in.
TEST_CASE("Iterum DelayTimeSyncController retags a free-time control built before any frame exists", "[iterum][ui]") {
    auto controller = Steinberg::owned(new Iterum::Controller());
    REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);
    controller->setParamNormalized(kGranularTimeModeId, 1.0);
    Krate::TestSupport::ensureVstguiInitialized();
    const std::string uidescPath = std::string(ITERUM_RESOURCES_DIR) + "/editor.uidesc";
    auto* editor = new VSTGUI::VST3Editor(controller.get(), "Editor", uidescPath.c_str());  // never opened
    {
        Iterum::DelayTimeSyncController sync(kGranularDelayTimeId, kGranularTimeModeId, kGranularNoteValueId, editor);
        auto readout = VSTGUI::owned(new VSTGUI::CParamDisplay(VSTGUI::CRect(0, 0, 120, 24)));
        readout->setTag(kGranularDelayTimeId);
        REQUIRE(readout->getFrame() == nullptr);
        VSTGUI::UIAttributes attributes;
        sync.verifyView(readout, attributes, nullptr);
        CHECK(readout->getTag() == kGranularNoteValueId);

        // Sync off: a control built now keeps the free-time tag.
        controller->setParamNormalized(kGranularTimeModeId, 0.0);
        Iterum::DelayTimeSyncController freeSync(kGranularDelayTimeId, kGranularTimeModeId, kGranularNoteValueId,
                                                 editor);
        auto knob = VSTGUI::owned(new VSTGUI::CParamDisplay(VSTGUI::CRect(0, 0, 56, 56)));
        knob->setTag(kGranularDelayTimeId);
        freeSync.verifyView(knob, attributes, nullptr);
        CHECK(knob->getTag() == kGranularDelayTimeId);
    }
    static_cast<Steinberg::IPlugView*>(editor)->release();
    REQUIRE(controller->terminate() == Steinberg::kResultOk);
}

// Eight mode panels carry a DelayTimeSyncController that listens to the panel's Sync toggle. When a panel's view tree
// is not attached to an open frame (a headless editor, CFrame::open(nullptr)), VST3Editor::onViewRemoved never runs,
// so VSTGUI frees the panel's children before its sub-controller (CViewContainer::beforeDelete, then
// CView::beforeDelete): the sub-controller must not touch the toggle when it is destroyed. A panel switch rebuilds the
// panel this way; closing the editor too. The switch is driven on the container: a detached UIViewSwitchContainer
// never hooks the Mode control (UIDescriptionViewSwitchController::switchContainerAttached).
// Teeth under AddressSanitizer: a touch of the freed toggle is a heap-use-after-free.
TEST_CASE("Iterum mode panels with a Sync sub-controller rebuild and close without touching a freed control",
          "[iterum][ui][lifecycle][editor-uaf]") {
    constexpr int kMultiTap = 8;  // no Sync sub-controller
    // Mode index -> the Sync toggle's tag, in the order of the panel switch's template-names (editor.uidesc)
    constexpr std::array<std::int32_t, 8> kSyncTag{kGranularTimeModeId, kSpectralTimeModeId, kShimmerTimeModeId,
                                                   kTapeTimeModeId,     kBBDTimeModeId,      kDigitalTimeModeId,
                                                   kPingPongTimeModeId, kReverseTimeModeId};
    const std::string uidescPath = std::string(ITERUM_RESOURCES_DIR) + "/editor.uidesc";
    Krate::TestSupport::ensureVstguiInitialized();
    for (const int closeOn : {0, 7}) {
        auto controller = Steinberg::owned(new Iterum::Controller());
        REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);
        auto* editor = new VSTGUI::VST3Editor(controller.get(), "Editor", uidescPath.c_str());
        Steinberg::IPlugView* view = editor;
        REQUIRE(view->attached(nullptr, Krate::TestSupport::nativePlatformType()) == Steinberg::kResultTrue);
        REQUIRE(editor->getFrame() != nullptr);
        CView* rootView = editor->getFrame()->getView(0);
        REQUIRE(rootView != nullptr);
        REQUIRE(rootView->asViewContainer() != nullptr);
        REQUIRE_FALSE(rootView->isAttached());
        VSTGUI::UIViewSwitchContainer* panels = findSwitchContainer(rootView->asViewContainer());
        REQUIRE(panels != nullptr);
        const auto shownPanel = [panels]() -> CViewContainer* {
            CView* first = panels->getView(0);
            return first != nullptr ? first->asViewContainer() : nullptr;
        };
        for (std::size_t mode = 0; mode < kSyncTag.size(); ++mode) {
            INFO("mode " << mode);
            panels->setCurrentViewIndex(static_cast<std::int32_t>(mode));
            REQUIRE(shownPanel() != nullptr);
            REQUIRE(firstWithTag(shownPanel(), kSyncTag[mode]) != nullptr);
            panels->setCurrentViewIndex(kMultiTap);  // away: frees the panel, then its sub-controller
        }
        panels->setCurrentViewIndex(closeOn);
        REQUIRE(firstWithTag(shownPanel(), kSyncTag[static_cast<std::size_t>(closeOn)]) != nullptr);
        view->removed();  // the editor frees the panel, then its sub-controller
        view->release();
        REQUIRE(controller->terminate() == Steinberg::kResultOk);
    }
}

}} // namespace KRATE_UNITY_ID
