// ==============================================================================
// ADSRExpandedOverlayView (shared) - open / close behaviour
// ==============================================================================
// Membrum audit T6.6 (MB-114): one shared overlay replaces the Membrum, Ruinae
// and Innexus copies. Both ways of closing must work: the Close button and a
// click on the backdrop outside the panel. Clicks are delivered the way a
// host frame delivers them (a MouseDownEvent through dispatchEvent), and a
// click anywhere on the open overlay is consumed, so nothing underneath the
// modal overlay sees it.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "ui/adsr_expanded_overlay.h"
#include "test_helpers/editor_lifecycle_harness.h"   // ensureVstguiInitialized (the overlay builds a CTextLabel)

#include "vstgui/lib/events.h"

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::Plugins;
using namespace VSTGUI;

namespace {

MouseDownEvent leftClickAt(const CPoint& p)
{
    return {p, MouseEventButtonState(MouseButton::Left)};
}

bool wasConsumed(MouseDownEvent& event)
{
    return static_cast<bool>(event.consumed);
}

OutlineActionButton* findCloseButton(ADSRExpandedOverlayView& overlay)
{
    OutlineActionButton* found = nullptr;
    overlay.forEachChild([&](CView* child) {
        if (auto* button = dynamic_cast<OutlineActionButton*>(child))
            found = button;
    });
    return found;
}

} // namespace

TEST_CASE("ADSRExpandedOverlayView: starts hidden, opens, closes by its button and by a backdrop click",
          "[shared][ui][adsr_overlay]")
{
    Krate::TestSupport::ensureVstguiInitialized();
    auto overlay = makeOwned<ADSRExpandedOverlayView>(CRect(0, 0, 1000, 700), "Filter Envelope");
    int closeCount = 0;
    overlay->setCloseCallback([&closeCount]() { ++closeCount; });

    // 1. Hidden after construction, with a display.
    CHECK_FALSE(overlay->isOpen());
    CHECK(overlay->getDisplay() != nullptr);

    // 2. open() shows it.
    overlay->open();
    REQUIRE(overlay->isOpen());

    // 3. A click on the backdrop, outside the panel, closes it and is consumed.
    {
        auto click = leftClickAt(CPoint(5, 5));
        overlay->dispatchEvent(click);
        CHECK(wasConsumed(click));
        CHECK_FALSE(overlay->isOpen());
        CHECK(closeCount == 1);
    }

    // 4. The Close button (an OutlineActionButton) closes it.
    overlay->open();
    REQUIRE(overlay->isOpen());
    auto* closeButton = findCloseButton(*overlay);
    REQUIRE(closeButton != nullptr);
    {
        auto click = leftClickAt(closeButton->getViewSize().getCenter());
        overlay->dispatchEvent(click);
        CHECK(wasConsumed(click));
        CHECK_FALSE(overlay->isOpen());
        CHECK(closeCount == 2);
    }

    // 5. A click inside the panel, away from the button and the display,
    //    leaves it open and is still consumed (modal: nothing underneath sees it).
    overlay->open();
    REQUIRE(overlay->isOpen());
    {
        const auto panelTitleBarPoint = CPoint(500, 160 + 15); // title bar, between label and button
        CHECK_FALSE(overlay->getDisplay()->getViewSize().pointInside(panelTitleBarPoint));
        CHECK_FALSE(closeButton->getViewSize().pointInside(panelTitleBarPoint));
        auto click = leftClickAt(panelTitleBarPoint);
        overlay->dispatchEvent(click);
        CHECK(wasConsumed(click));
        CHECK(overlay->isOpen());
        CHECK(closeCount == 2);
    }
}

}} // namespace KRATE_UNITY_ID
