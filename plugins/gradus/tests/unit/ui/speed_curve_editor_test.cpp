// ==============================================================================
// Delete in the speed curve removes the point that was dragged (Gradus audit GRA-062)
// ==============================================================================
// The points are sorted when the mouse goes up. The selection kept the index from before the sort, so after a drag past
// a neighbour the ring jumped to the neighbour and Delete erased it: a point the user had not touched.
// ==============================================================================

#include <editor_lifecycle_harness.h>

#include "ui/speed_curve_editor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <sstream>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Catch::Approx;
using ::Gradus::SpeedCurveData;
using ::Gradus::SpeedCurveEditor;
using ::Gradus::SpeedCurvePoint;

constexpr double kPad = 4.0;  // the editor's inner margin
constexpr double kWidth = 400.0;
constexpr double kHeight = 100.0;

/// A point whose handles lie a tenth of the curve to its left and right: outside the handles' reach of the mouse.
SpeedCurvePoint pointAt(float x, float y) {
    return {.x = x, .y = y, .cpLeftX = x - 0.1f, .cpLeftY = y, .cpRightX = x + 0.1f, .cpRightY = y};
}

/// The curve editor without a window, used with the mouse and the keyboard.
class CurveUnderTest {
public:
    /// The end points lie at 0.5; `inner` are the points between them.
    explicit CurveUnderTest(const std::vector<SpeedCurvePoint>& inner)
        : editor_(VSTGUI::makeOwned<SpeedCurveEditor>(VSTGUI::CRect(0, 0, kWidth + 2 * kPad, kHeight + 2 * kPad))) {
        SpeedCurveData data;
        data.points.insert(data.points.begin() + 1, inner.begin(), inner.end());
        editor_->setCurveData(data);
        editor_->setCurveCommittedCallback([this](const SpeedCurveData& sent) { committed_ = sent; });
    }

    void down(double x, double y, bool twice = false) {
        VSTGUI::CPoint where = pixel(x, y);
        const int32_t buttons = VSTGUI::kLButton | (twice ? VSTGUI::kDoubleClick : 0);
        REQUIRE(editor_->onMouseDown(where, VSTGUI::CButtonState(buttons)) == VSTGUI::kMouseEventHandled);
    }
    void move(double x, double y) {
        VSTGUI::CPoint where = pixel(x, y);
        editor_->onMouseMoved(where, VSTGUI::CButtonState(VSTGUI::kLButton));
    }
    void up(double x, double y) {
        VSTGUI::CPoint where = pixel(x, y);
        editor_->onMouseUp(where, VSTGUI::CButtonState(VSTGUI::kLButton));
    }
    void drag(double x, double y, double toX, double toY) {
        down(x, y);
        move((x + toX) / 2, (y + toY) / 2);
        move(toX, toY);
        up(toX, toY);
    }
    void pressDelete() {
        VstKeyCode key{};
        key.virt = VKEY_DELETE;
        editor_->onKeyDown(key);
    }

    /// The points between the end points, as "x/y" in hundredths.
    [[nodiscard]] static std::string inner(const SpeedCurveData& curve) {
        std::ostringstream s;
        for (size_t i = 1; i + 1 < curve.points.size(); ++i) {
            s << (i > 1 ? " " : "") << std::lround(curve.points[i].x * 100.0f) << "/"
              << std::lround(curve.points[i].y * 100.0f);
        }
        return s.str();
    }
    [[nodiscard]] std::string shown() const { return inner(editor_->curveData()); }
    [[nodiscard]] std::string sent() const { return inner(committed_); }  ///< what the processor got last
    [[nodiscard]] const SpeedCurveData& curve() const { return editor_->curveData(); }

private:
    static VSTGUI::CPoint pixel(double x, double y) {
        return {kPad + x * kWidth, kPad + (1.0 - y) * kHeight};
    }
    VSTGUI::SharedPointer<SpeedCurveEditor> editor_;
    SpeedCurveData committed_;
};

TEST_CASE("Gradus: Delete in the speed curve removes the point that was dragged", "[gradus][ui][speed-curve]")
{
    Krate::TestSupport::ensureVstguiInitialized();
    const SpeedCurvePoint a = pointAt(0.3f, 0.8f);
    const SpeedCurvePoint b = pointAt(0.6f, 0.2f);

    SECTION("dragged to the right, past its neighbour")
    {
        CurveUnderTest curve({a, b});
        curve.drag(0.3, 0.8, 0.8, 0.8);
        REQUIRE(curve.shown() == "60/20 80/80");
        curve.pressDelete();
        CHECK(curve.shown() == "60/20");
        CHECK(curve.sent() == "60/20");
    }

    SECTION("dragged to the left, past its neighbour")
    {
        CurveUnderTest curve({a, b});
        curve.drag(0.6, 0.2, 0.1, 0.2);
        REQUIRE(curve.shown() == "10/20 30/80");
        curve.pressDelete();
        CHECK(curve.shown() == "30/80");
        CHECK(curve.sent() == "30/80");
    }

    SECTION("dragged past two neighbours, and again")
    {
        CurveUnderTest curve({pointAt(0.2f, 0.9f), pointAt(0.4f, 0.5f), pointAt(0.6f, 0.1f)});
        curve.drag(0.2, 0.9, 0.8, 0.9);
        REQUIRE(curve.shown() == "40/50 60/10 80/90");
        curve.drag(0.8, 0.9, 0.5, 0.9);
        REQUIRE(curve.shown() == "40/50 50/90 60/10");
        curve.pressDelete();
        CHECK(curve.shown() == "40/50 60/10");
    }

    SECTION("a new point that is dragged past its neighbour before the mouse goes up")
    {
        CurveUnderTest curve({b});
        curve.down(0.3, 0.8, true);
        curve.move(0.8, 0.8);
        curve.up(0.8, 0.8);
        REQUIRE(curve.shown() == "60/20 80/80");
        curve.pressDelete();
        CHECK(curve.shown() == "60/20");
    }

    SECTION("dragged within its neighbours")
    {
        CurveUnderTest curve({a, b});
        curve.drag(0.3, 0.8, 0.4, 0.9);
        REQUIRE(curve.shown() == "40/90 60/20");
        curve.pressDelete();
        CHECK(curve.shown() == "60/20");
    }

    SECTION("the handle of another point leaves the selection alone")
    {
        CurveUnderTest curve({a, b});
        curve.drag(0.3, 0.8, 0.3, 0.8);  // a click: a is selected
        curve.drag(0.7, 0.2, 0.75, 0.3);  // the right handle of b
        REQUIRE(curve.curve().points[2].cpRightX == Approx(0.75f).margin(0.001));
        curve.pressDelete();
        CHECK(curve.shown() == "60/20");
    }

    SECTION("Delete while the button is still down removes one point, not two")
    {
        CurveUnderTest curve({a, b});
        curve.down(0.3, 0.8);
        curve.pressDelete();
        curve.up(0.3, 0.8);
        curve.pressDelete();
        CHECK(curve.shown() == "60/20");
    }

    SECTION("an end point stays")
    {
        CurveUnderTest curve({a, b});
        curve.drag(0.0, 0.5, 0.5, 0.9);
        curve.pressDelete();
        CHECK(curve.curve().points.size() == 4);
        CHECK(curve.curve().points.front().x == 0.0f);
    }
}

}} // namespace KRATE_UNITY_ID
