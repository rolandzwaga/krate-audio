// Krate Demo fixture tests: the fixture's frame, drawn off screen (specs/krate-demo-phase23 plan section 3.3).

#include "fixture_render_support.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/coffscreencontext.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cview.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <objbase.h>   // CoInitializeEx, after windows.h

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>

namespace Krate::DemoFixture::Test {

namespace {

// COM on the main thread, as in a real host. VSTGUI creates its WIC factory once, when it is initialised, and an
// offscreen bitmap needs it. An earlier case of the same process can initialise VSTGUI, so this runs before main().
// Never uninitialised: VSTGUI keeps the factory until the process exits.
const HRESULT kComReady = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

} // namespace

Krate::TestSupport::LookPicture renderFixtureFrame(VSTGUI::CFrame& frame, double scale) {
    REQUIRE(SUCCEEDED(kComReady));
    // The size of the template, the frame's first view: a headless frame itself stays 0 x 0.
    const VSTGUI::CView* const whole = frame.getView(0);
    REQUIRE(whole != nullptr);
    if (whole == nullptr)
        return {};   // never: a failed REQUIRE has thrown (fixture_test_optional.h)

    // Child by child, each with its own clip, as CViewContainer::drawRect does.
    const auto bitmap = VSTGUI::renderBitmapOffscreen(
        whole->getViewSize().getSize(), scale, [&frame](VSTGUI::CDrawContext& context) {
            frame.forEachChild([&context](VSTGUI::CView* child) {
                if (!child->isVisible())
                    return;
                const VSTGUI::CRect rect = child->getViewSize();
                const float alpha = context.getGlobalAlpha();
                context.setClipRect(rect);
                context.setGlobalAlpha(alpha * child->getAlphaValue());
                child->drawRect(&context, rect);
                context.setGlobalAlpha(alpha);
                context.resetClipRect();
            });
        });
    REQUIRE(bitmap.get() != nullptr);
    const auto access = VSTGUI::owned(VSTGUI::CBitmapPixelAccess::create(bitmap, false));
    REQUIRE(access.get() != nullptr);

    const std::uint32_t width = access->getBitmapWidth();
    const std::uint32_t height = access->getBitmapHeight();
    Krate::TestSupport::LookPicture picture;
    picture.width = static_cast<int>(width);
    picture.height = static_cast<int>(height);
    picture.pixels.reserve(static_cast<std::size_t>(width) * height);
    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            access->setPosition(x, y);
            VSTGUI::CColor color;
            access->getColor(color);
            picture.pixels.push_back(color);
        }
    }
    return picture;
}

} // namespace Krate::DemoFixture::Test
