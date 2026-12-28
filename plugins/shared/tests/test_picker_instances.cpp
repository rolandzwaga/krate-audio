// ==============================================================================
// The pickers of two editor windows (specs/krate-demo-phase27: FR-031, SC-005)
// ==============================================================================
// "Only one popup open at a time" holds inside one frame. The popup of another window, here another plugin instance,
// stays open. Both pickers kept the open one in a static, so opening one closed the popup of every other instance.
// ==============================================================================

#include "ui/lfo_shape_selector.h"
#include "ui/oscillator_type_selector.h"

#include <catch2/catch_test_macros.hpp>

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cviewcontainer.h"

#include <memory>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

/// Opens the popup of the picker, or closes the open one.
template <typename Picker>
void clickPicker(Picker& picker) {
    VSTGUI::CPoint where = picker.getViewSize().getCenter();
    picker.onMouseDown(where, VSTGUI::CButtonState(VSTGUI::kLButton));
}

/// One editor window: a frame with two pickers, each in a panel of its own as in Ruinae.
template <typename Picker>
class PickerWindow {
public:
    PickerWindow() {
        firstPanel_->addView(first);
        secondPanel_->addView(second);
        root_->addView(firstPanel_);
        root_->addView(secondPanel_);
        frame_->addView(root_);
        root_->attached(frame_.get());  // a headless frame never attaches its tree
    }
    ~PickerWindow() {
        for (auto* picker : {first, second}) {
            if (picker->isPopupOpen())
                clickPicker(*picker);
        }
        root_->removeAll();
    }
    PickerWindow(const PickerWindow&) = delete;
    PickerWindow& operator=(const PickerWindow&) = delete;

    /// The popups that the frame really holds, next to the editor's own tree.
    [[nodiscard]] int popupViews() const { return static_cast<int>(frame_->getNbViews()) - 1; }

    // The frame owns the views.
    Picker* first = new Picker(VSTGUI::CRect(10, 10, 110, 38));
    Picker* second = new Picker(VSTGUI::CRect(10, 10, 110, 38));

private:
    VSTGUI::SharedPointer<VSTGUI::CFrame> frame_ =
        VSTGUI::owned(new VSTGUI::CFrame(VSTGUI::CRect(0, 0, 800, 400), nullptr));
    VSTGUI::CViewContainer* root_ = new VSTGUI::CViewContainer(VSTGUI::CRect(0, 0, 800, 400));
    VSTGUI::CViewContainer* firstPanel_ = new VSTGUI::CViewContainer(VSTGUI::CRect(0, 0, 400, 200));
    VSTGUI::CViewContainer* secondPanel_ = new VSTGUI::CViewContainer(VSTGUI::CRect(400, 0, 800, 200));
};

template <typename Picker>
void checkTwoInstances(bool secondWindowOpensFirst) {
    auto one = std::make_unique<PickerWindow<Picker>>();
    auto two = std::make_unique<PickerWindow<Picker>>();
    auto& earlier = secondWindowOpensFirst ? two : one;
    auto& later = secondWindowOpensFirst ? one : two;

    clickPicker(*earlier->first);
    REQUIRE(earlier->first->isPopupOpen());
    clickPicker(*later->first);
    REQUIRE(later->first->isPopupOpen());
    CHECK(earlier->first->isPopupOpen());
    CHECK(earlier->popupViews() == 1);
    CHECK(later->popupViews() == 1);

    // Another picker of the later window closes the popup of that window only.
    clickPicker(*later->second);
    CHECK(later->second->isPopupOpen());
    CHECK_FALSE(later->first->isPopupOpen());
    CHECK(later->popupViews() == 1);
    CHECK(earlier->first->isPopupOpen());
    CHECK(earlier->popupViews() == 1);

    // The later window goes away; the popup of the earlier one stays and still closes by a click.
    later.reset();
    REQUIRE(earlier->first->isPopupOpen());
    CHECK(earlier->popupViews() == 1);
    clickPicker(*earlier->first);
    CHECK_FALSE(earlier->first->isPopupOpen());
    CHECK(earlier->popupViews() == 0);
}

template <typename Picker>
void checkOneFrame(bool secondOpensFirst) {
    PickerWindow<Picker> window;
    Picker& earlier = secondOpensFirst ? *window.second : *window.first;
    Picker& later = secondOpensFirst ? *window.first : *window.second;

    clickPicker(earlier);
    REQUIRE(earlier.isPopupOpen());
    clickPicker(later);
    CHECK(later.isPopupOpen());
    CHECK_FALSE(earlier.isPopupOpen());
    CHECK(window.popupViews() == 1);
}

template <typename Picker>
void checkPicker() {
    for (const bool swapped : {false, true}) {
        CAPTURE(swapped);
        checkOneFrame<Picker>(swapped);
        checkTwoInstances<Picker>(swapped);
    }
}

TEST_CASE("Shared_PickerStaysOpenInAnotherInstance", "[editor-windows][picker]") {
    SECTION("OscillatorTypeSelector") { checkPicker<Krate::Plugins::OscillatorTypeSelector>(); }
    SECTION("LfoShapeSelector") { checkPicker<Krate::Plugins::LfoShapeSelector>(); }
}

}} // namespace KRATE_UNITY_ID
