// ==============================================================================
// Profundum - two editor windows at once, and the segment a strip draws
// ==============================================================================
// A host may show two editor windows of one plugin instance. The controller kept one set of view pointers for both, so
// only the newest window's rings, envelope, readouts and names followed a change, and closing either window froze the
// other one. The Compare strips showed the reported mode as their value but still drew the segment they started on
// (both fixed 2026-12-27).
//
// Every case works on the real controls of the built tree. The preset browser's cases are the shared probe's
// (editor_lifecycle_test.cpp, Profundum_PresetBrowserPerEditor).
// ==============================================================================

#include "profundum_test_fixture.h"
#include "ui_tree_helpers.h"

#include "controller/controller.h"
#include "parameters/morph_params.h"
#include "plugin_ids.h"
#include "processor/spectrum_frame.h"
#include "ui/adsr_display.h"  // plugins/shared/src/ui
#include "ui/morph_indicator_slider.h"
#include "ui/offset_ring_knob.h"
#include "ui/panel_sub_controller.h"

#include "base/source/updatehandler.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/csegmentbutton.h"
#include "vstgui/lib/controls/ctextlabel.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace ProfundumPluginTest;

namespace {

namespace P = ::Profundum;

/// The controls of the window with `tag`, session tags included.
template <class T>
[[nodiscard]] std::vector<T*> controlsWithTag(const HeadlessEditor& window, std::int32_t tag) {
    std::vector<T*> found = collectViewsOfType<T>(window.frame());
    std::erase_if(found, [tag](const T* control) { return control->getTag() != tag; });
    return found;
}

[[nodiscard]] VSTGUI::CSegmentButton& strip(const HeadlessEditor& window, std::int32_t tag) {
    INFO("the strip with tag " << tag);
    const auto found = controlsWithTag<VSTGUI::CSegmentButton>(window, tag);
    REQUIRE(found.size() == 1);
    return *found.front();
}

/// The segments a strip draws as selected.
[[nodiscard]] std::vector<std::size_t> drawnSelected(const VSTGUI::CSegmentButton& button) {
    std::vector<std::size_t> marked;
    const auto& segments = button.getSegments();
    for (std::size_t i = 0; i < segments.size(); ++i) {
        if (segments[i].selected) {
            marked.push_back(i);
        }
    }
    return marked;
}

void checkCompareShown(const HeadlessEditor& window, P::CompareMode mode) {
    const auto wanted = static_cast<std::size_t>(P::UI::segmentOfCompareMode(mode));
    for (const std::int32_t tag : {P::UI::kCompareMainTag, P::UI::kCompareAdvancedTag}) {
        const VSTGUI::CSegmentButton& button = strip(window, tag);
        CAPTURE(tag, wanted);
        CHECK(button.getSelectedSegment() == wanted);
        CHECK(drawnSelected(button) == std::vector<std::size_t>{wanted});
    }
}

/// The processor's report of the compare mode.
void reportCompareMode(P::Controller& controller, P::CompareMode mode) {
    auto message = Steinberg::owned(new Steinberg::Vst::HostMessage());
    message->setMessageID(P::kMsgCompareMode);
    REQUIRE(message->getAttributes() != nullptr);
    REQUIRE(message->getAttributes()->setInt("mode", static_cast<Steinberg::int64>(mode)) == Steinberg::kResultOk);
    REQUIRE(controller.notify(message) == Steinberg::kResultOk);
}

/// One spectrum frame of the processor, with this resolved morph position.
void deliverMorphPosition(P::Controller& controller, std::uint32_t sequence, float position) {
    P::ProfundumSpectrumFrame frame = P::Controller::silenceFrame();
    frame.sequence = sequence;
    frame.morphPosition = position;
    Steinberg::Vst::DataExchangeBlock block{};
    block.data = &frame;
    block.size = static_cast<Steinberg::uint32>(sizeof(frame));
    controller.onDataExchangeBlocksReceived(P::kProfundumFrameUserContextId, 1u, &block, 0);
}

/// Everything of a window that the controller, not VSTGUI, keeps up to date.
void checkFollows(P::Controller& controller, const HeadlessEditor& window, std::uint32_t round) {
    // The macro rings of a target's knobs, with a macro that differs per round.
    const double tightLoose = 0.6 + (0.05 * static_cast<double>(round % 7u));
    REQUIRE(controller.setParamNormalized(P::kMacroTightLooseId, tightLoose) == Steinberg::kResultTrue);
    const auto rings = controlsWithTag<P::OffsetRingKnob>(window, static_cast<std::int32_t>(P::kFoldAmountId));
    REQUIRE_FALSE(rings.empty());
    for (const auto* ring : collectViewsOfType<P::OffsetRingKnob>(window.frame())) {
        CAPTURE(ring->getTag());
        CHECK(ring->getOffset() == controller.macroRingRange(static_cast<Steinberg::Vst::ParamID>(ring->getTag())));
    }

    // The amp envelope's display.
    const auto displays = collectViewsOfType<Krate::Plugins::ADSRDisplay>(window.frame());
    REQUIRE(displays.size() == 1);
    const float attackBefore = displays.front()->getAttackMs();
    const double attack = (round % 2u) == 0u ? 0.8 : 0.4;
    REQUIRE(controller.setParamNormalized(P::kAmpAttackId, attack) == Steinberg::kResultTrue);
    CHECK(displays.front()->getAttackMs() != attackBefore);

    // The compare strips, on Main and in the morph section.
    const P::CompareMode mode = (round % 2u) == 0u ? P::CompareMode::B : P::CompareMode::A;
    reportCompareMode(controller, mode);
    checkCompareShown(window, mode);

    // The endpoint captions.
    const std::string name = "Round " + std::to_string(round);
    controller.setEndpointName(Krate::DSP::BassMorphEngine::Endpoint::A, name);
    const auto captions = controlsWithTag<VSTGUI::CTextLabel>(window, P::UI::kCaptionATag);
    REQUIRE_FALSE(captions.empty());
    for (const auto* caption : captions) {
        CHECK(caption->getText().getString().find(name) != std::string::npos);
    }

    // The marker on the Morph Position slider.
    const float position = 0.1F + (0.05F * static_cast<float>(round % 7u));
    deliverMorphPosition(controller, round + 1u, position);
    const auto sliders = collectViewsOfType<P::MorphIndicatorSlider>(window.frame());
    REQUIRE(sliders.size() == 1);
    CHECK(sliders.front()->indicatorPosition() == Catch::Approx(position).margin(1e-6));
}

}  // namespace

TEST_CASE("Profundum_TwoEditorWindowsBothFollow", "[profundum][controller][ui][lifecycle]") {
    ControllerFixture cf;
    P::Controller& controller = *cf.controller;
    // Creates the UpdateHandler the parameters' dependents register with (morph_component_test.cpp).
    Steinberg::UpdateHandler::instance()->triggerDeferedUpdates();

    std::uint32_t round = 0;
    for (const bool firstClosesFirst : {true, false}) {
        INFO((firstClosesFirst ? "the first window closes first" : "the second window closes first"));
        auto first = std::make_unique<HeadlessEditor>(cf.controller.get());
        REQUIRE(first->frame() != nullptr);
        auto second = std::make_unique<HeadlessEditor>(cf.controller.get());
        REQUIRE(second->frame() != nullptr);
        {
            INFO("the first of two");
            checkFollows(controller, *first, round++);
        }
        {
            INFO("the second of two");
            checkFollows(controller, *second, round++);
        }
        (firstClosesFirst ? first : second).reset();
        CHECK(controller.hasEditorSyncTimerForTest());
        {
            INFO("the window that stays");
            checkFollows(controller, firstClosesFirst ? *second : *first, round++);
        }
        first.reset();
        second.reset();
        CHECK_FALSE(controller.hasEditorSyncTimerForTest());
        CHECK(controller.viewPointersNullForTest());
    }
}

// The strips' value was right all along, so the cases that read it never saw this.
TEST_CASE("Profundum_StripsDrawTheSegmentTheyShow", "[profundum][controller][ui][morph]") {
    ControllerFixture cf;
    P::Controller& controller = *cf.controller;
    Steinberg::UpdateHandler::instance()->triggerDeferedUpdates();
    const HeadlessEditor window(cf.controller.get());
    REQUIRE(window.frame() != nullptr);

    checkCompareShown(window, P::CompareMode::AB);  // the editor opens on the reported mode
    for (const P::CompareMode mode : {P::CompareMode::B, P::CompareMode::A, P::CompareMode::AB}) {
        reportCompareMode(controller, mode);
        checkCompareShown(window, mode);
    }
}

}}  // namespace KRATE_UNITY_ID
