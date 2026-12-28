// ==============================================================================
// ViewSlot (specs/krate-demo-phase27: FR-002, SC-004)
// ==============================================================================
// A slot is null from the moment VSTGUI deletes the view it points at. The trees are built by hand and attached to
// no frame: a view's deletion and its listeners do not need one.
// ==============================================================================

#include "ui/arp_condition_lane.h"
#include "ui/view_slot.h"

#include <catch2/catch_test_macros.hpp>

#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/vstguidebug.h"

#include <array>
#include <cstddef>
#include <memory>
#include <type_traits>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Krate::Plugins::ArpConditionLane;
using Krate::Plugins::IArpLane;
using Krate::Plugins::ViewSlot;

// The view holds the slot's address.
static_assert(!std::is_copy_constructible_v<ViewSlot<VSTGUI::CView>>);
static_assert(!std::is_copy_assignable_v<ViewSlot<VSTGUI::CView>>);
static_assert(!std::is_move_constructible_v<ViewSlot<VSTGUI::CView>>);
static_assert(!std::is_move_assignable_v<ViewSlot<VSTGUI::CView>>);

/// Counts VSTGUI's failed assertions while it lives. CView::beforeDelete asserts that no listener is left on the
/// view; without a handler a Release build says nothing.
class FailedAssertions {
public:
    FailedAssertions() {
        count_ = 0;
        VSTGUI::setAssertionHandler([](const char*, const char*, const char*, const char*) { ++count_; });
    }
    ~FailedAssertions() { VSTGUI::setAssertionHandler(nullptr); }
    FailedAssertions(const FailedAssertions&) = delete;
    FailedAssertions& operator=(const FailedAssertions&) = delete;

    [[nodiscard]] static int count() { return count_; }

private:
    static inline int count_ = 0;  // the handler is a plain function pointer
};

/// A view that tells when it is destroyed.
class MortalView : public VSTGUI::CView {
public:
    explicit MortalView(int& deaths) : CView(VSTGUI::CRect(0, 0, 10, 10)), deaths_(deaths) {}
    ~MortalView() noexcept override { ++deaths_; }
    MortalView(const MortalView&) = delete;
    MortalView& operator=(const MortalView&) = delete;

    int value = 7;

private:
    int& deaths_;
};

VSTGUI::CView* makeView() {
    return new VSTGUI::CView(VSTGUI::CRect(0, 0, 10, 10));
}

VSTGUI::SharedPointer<VSTGUI::CViewContainer> makeContainer() {
    return VSTGUI::owned(new VSTGUI::CViewContainer(VSTGUI::CRect(0, 0, 500, 100)));
}

TEST_CASE("Shared_ViewSlot_NullOnceTheViewIsDeleted", "[editor-windows][view-slot]") {
    const FailedAssertions assertions;
    int deaths = 0;
    ViewSlot<MortalView> slot;
    CHECK(slot.get() == nullptr);

    auto container = makeContainer();
    auto* view = new MortalView(deaths);
    container->addView(view);
    slot = view;
    CHECK(slot.get() == view);
    CHECK(slot->value == 7);
    MortalView* const passedOn = slot;
    CHECK(passedOn == view);

    SECTION("removed from its container") { container->removeView(view); }
    SECTION("its container is deleted") { container = nullptr; }

    CHECK(deaths == 1);
    CHECK(slot.get() == nullptr);
    if (slot)
        FAIL_CHECK("an empty slot is false");
    CHECK(FailedAssertions::count() == 0);
}

TEST_CASE("Shared_ViewSlot_ARebuildFillsItAgain", "[editor-windows][view-slot]") {
    const FailedAssertions assertions;
    int deaths = 0;
    ViewSlot<MortalView> slot;
    auto container = makeContainer();
    for (int round = 1; round <= 3; ++round) {
        INFO("round " << round);
        auto* view = new MortalView(deaths);
        container->addView(view);
        slot = view;
        CHECK(slot.get() == view);
        container->removeAll();
        CHECK(deaths == round);
        CHECK(slot.get() == nullptr);
    }
    CHECK(FailedAssertions::count() == 0);
}

// A template switch builds the incoming views first and deletes the outgoing ones after it, sometimes much later.
TEST_CASE("Shared_ViewSlot_TheOutgoingViewDiesAfterItsSuccessorWasSet", "[editor-windows][view-slot]") {
    const FailedAssertions assertions;
    int outgoingDeaths = 0;
    int incomingDeaths = 0;
    ViewSlot<MortalView> slot;
    auto container = makeContainer();
    auto* outgoing = new MortalView(outgoingDeaths);
    auto* incoming = new MortalView(incomingDeaths);
    container->addView(outgoing);
    container->addView(incoming);

    slot = outgoing;
    slot = incoming;
    container->removeView(outgoing);
    CHECK(outgoingDeaths == 1);
    CHECK(slot.get() == incoming);

    container->removeView(incoming);
    CHECK(incomingDeaths == 1);
    CHECK(slot.get() == nullptr);
    CHECK(FailedAssertions::count() == 0);
}

TEST_CASE("Shared_ViewSlot_TheSameViewTwiceRegistersOnce", "[editor-windows][view-slot]") {
    const FailedAssertions assertions;
    int deaths = 0;
    ViewSlot<MortalView> slot;
    auto* view = new MortalView(deaths);
    slot = view;
    slot = view;
    CHECK(slot.get() == view);

    SECTION("the view is deleted") { view->forget(); }
    SECTION("the slot is cleared first") {
        slot.clear();
        view->forget();
    }
    CHECK(deaths == 1);
    CHECK(slot.get() == nullptr);
    CHECK(FailedAssertions::count() == 0);  // a second registration would still be on the view
}

TEST_CASE("Shared_ViewSlot_Array", "[editor-windows][view-slot]") {
    const FailedAssertions assertions;
    std::array<ViewSlot<VSTGUI::CView>, 9> slots;
    std::array<VSTGUI::CView*, 9> views{};
    auto container = makeContainer();
    for (std::size_t i = 0; i < slots.size(); ++i) {
        views[i] = makeView();
        container->addView(views[i]);
        slots[i] = views[i];
    }

    container->removeView(views[4]);
    for (std::size_t i = 0; i < slots.size(); ++i) {
        INFO("slot " << i);
        CHECK(slots[i].get() == (i == 4 ? nullptr : views[i]));
    }

    container = nullptr;
    for (const auto& slot : slots)
        CHECK(slot.get() == nullptr);
    CHECK(FailedAssertions::count() == 0);
}

// Gradus: nine lanes, held as the interface that the lane views implement.
TEST_CASE("Shared_ViewSlot_AnInterfaceOfAView", "[editor-windows][view-slot]") {
    const FailedAssertions assertions;
    std::array<ViewSlot<IArpLane>, 9> lanes;
    std::array<IArpLane*, 9> expected{};
    auto container = makeContainer();
    for (std::size_t i = 0; i < lanes.size(); ++i) {
        auto* view = new ArpConditionLane(VSTGUI::CRect(0, 0, 500, 63), nullptr, -1);
        container->addView(view);
        IArpLane* const lane = view;
        expected[i] = lane;
        lanes[i].set(lane, lane->getView());
        CHECK(lanes[i].get() == lane);
        CHECK(lanes[i]->getView() == view);
    }

    container->removeView(expected[2]->getView());
    for (std::size_t i = 0; i < lanes.size(); ++i) {
        INFO("lane " << i);
        CHECK(lanes[i].get() == (i == 2 ? nullptr : expected[i]));
    }

    container = nullptr;
    for (const auto& lane : lanes)
        CHECK(lane.get() == nullptr);
    CHECK(FailedAssertions::count() == 0);
}

TEST_CASE("Shared_ViewSlot_TwoSlotsOnOneView", "[editor-windows][view-slot]") {
    const FailedAssertions assertions;
    int deaths = 0;
    ViewSlot<MortalView> first;
    ViewSlot<VSTGUI::CView> second;
    auto* view = new MortalView(deaths);
    first = view;
    second = view;
    CHECK(first.get() == view);
    CHECK(second.get() == view);

    SECTION("both become null") {}
    SECTION("one lets go, the other stays") {
        first.clear();
        CHECK(first.get() == nullptr);
        CHECK(second.get() == view);
    }

    view->forget();
    CHECK(deaths == 1);
    CHECK(first.get() == nullptr);
    CHECK(second.get() == nullptr);
    CHECK(FailedAssertions::count() == 0);
}

// Ruinae's CachedViewRegistry, which the slot replaces, stopped at 128.
TEST_CASE("Shared_ViewSlot_ThreeHundredSlots", "[editor-windows][view-slot]") {
    const FailedAssertions assertions;
    const auto slots = std::make_unique<std::array<ViewSlot<VSTGUI::CView>, 300>>();
    auto container = makeContainer();
    for (auto& slot : *slots) {
        auto* view = makeView();
        container->addView(view);
        slot = view;
        REQUIRE(slot.get() == view);
    }

    container = nullptr;
    int stillFilled = 0;
    for (const auto& slot : *slots)
        stillFilled += slot.get() != nullptr ? 1 : 0;
    CHECK(stillFilled == 0);
    CHECK(FailedAssertions::count() == 0);
}

TEST_CASE("Shared_ViewSlot_ClearLeavesTheViewAlive", "[editor-windows][view-slot]") {
    const FailedAssertions assertions;
    int deaths = 0;
    ViewSlot<MortalView> slot;
    auto* view = new MortalView(deaths);
    slot = view;
    CHECK(view->getNbReference() == 1);  // the slot does not own the view

    SECTION("clear()") { slot.clear(); }
    SECTION("a null pointer") { slot = nullptr; }
    SECTION("a null view") { slot.set(view, nullptr); }

    CHECK(slot.get() == nullptr);
    CHECK(deaths == 0);
    CHECK(view->getNbReference() == 1);
    slot.clear();  // of an empty slot: nothing happens

    view->forget();
    CHECK(deaths == 1);
    CHECK(FailedAssertions::count() == 0);
}

TEST_CASE("Shared_ViewSlot_TheSlotDiesBeforeTheView", "[editor-windows][view-slot]") {
    const FailedAssertions assertions;
    int deaths = 0;
    auto* view = new MortalView(deaths);
    {
        ViewSlot<MortalView> slot;
        slot = view;
    }
    CHECK(deaths == 0);
    view->forget();  // would call the dead slot, had it stayed registered
    CHECK(deaths == 1);
    CHECK(FailedAssertions::count() == 0);
}

}} // namespace KRATE_UNITY_ID
