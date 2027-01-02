#pragma once

// ==============================================================================
// EuclideanCenter — Dot Ring Display for Center of Circular UI
// ==============================================================================
// Draws a Euclidean rhythm pattern as a ring of dots in the center of the
// concentric ring display. Hits are filled, rests are hollow.
// ==============================================================================

#include <krate/dsp/core/euclidean_pattern.h>

#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/ccolor.h"

#include <cmath>
#include <cstdint>
#include <numbers>

namespace Gradus {

class EuclideanCenter {
public:
    void setEnabled(bool enabled) { enabled_ = enabled; }
    void setHits(int hits) { hits_ = hits; }
    void setSteps(int steps) { steps_ = steps; }
    void setRotation(int rotation) { rotation_ = rotation; }

    /// The hits the ring draws: bit i is set when step i is a hit. The engine's own generator and limits
    /// (ArpeggiatorCore::regenerateEuclideanPattern), so the ring shows the rhythm that plays (GRA-012).
    [[nodiscard]] static std::uint32_t patternFor(int hits, int steps, int rotation)
    {
        return Krate::DSP::EuclideanPattern::generate(hits, steps, rotation);
    }

    /// Draw the Euclidean dot ring centered at (cx, cy) with given radius.
    void draw(VSTGUI::CDrawContext* context,
              float cx, float cy, float radius) const
    {
        if (!enabled_ || steps_ <= 0) return;

        const std::uint32_t pattern = patternFor(hits_, steps_, rotation_);

        const float dotRadius = 4.0f;
        const float angleStep = 6.28318530718f / static_cast<float>(steps_);
        const float startAngle = -std::numbers::pi_v<float> / 2.0f; // 12 o'clock

        for (int i = 0; i < steps_; ++i) {
            float angle = startAngle + static_cast<float>(i) * angleStep;
            float dx = cx + radius * std::cos(angle);
            float dy = cy + radius * std::sin(angle);

            VSTGUI::CRect dotRect(
                dx - dotRadius, dy - dotRadius,
                dx + dotRadius, dy + dotRadius);

            if (Krate::DSP::EuclideanPattern::isHit(pattern, i, steps_)) {
                // Hit: filled dot
                context->setFillColor(hitColor_);
                context->drawEllipse(dotRect, VSTGUI::kDrawFilled);
            } else {
                // Rest: hollow dot
                context->setFrameColor(restColor_);
                context->setLineWidth(1.5f);
                context->drawEllipse(dotRect, VSTGUI::kDrawStroked);
            }
        }

        // Draw connecting lines between hits for visual flow
        if (hits_ >= 2) {
            context->setFrameColor(lineColor_);
            context->setLineWidth(1.0f);

            float prevX = 0.0f;
            float prevY = 0.0f;
            bool havePrev = false;
            float firstX = 0.0f;
            float firstY = 0.0f;
            bool haveFirst = false;

            for (int i = 0; i < steps_; ++i) {
                if (!Krate::DSP::EuclideanPattern::isHit(pattern, i, steps_)) continue;

                float angle = startAngle + static_cast<float>(i) * angleStep;
                float dx = cx + radius * std::cos(angle);
                float dy = cy + radius * std::sin(angle);

                if (!haveFirst) {
                    firstX = dx;
                    firstY = dy;
                    haveFirst = true;
                }

                if (havePrev) {
                    context->drawLine(
                        VSTGUI::CPoint(prevX, prevY),
                        VSTGUI::CPoint(dx, dy));
                }

                prevX = dx;
                prevY = dy;
                havePrev = true;
            }

            // Close the polygon
            if (haveFirst && havePrev) {
                context->drawLine(
                    VSTGUI::CPoint(prevX, prevY),
                    VSTGUI::CPoint(firstX, firstY));
            }
        }
    }

private:
    bool enabled_ = false;
    int hits_ = 0;
    int steps_ = 16;
    int rotation_ = 0;

    VSTGUI::CColor hitColor_{0xD0, 0xA0, 0x50, 0xFF};   // warm gold
    VSTGUI::CColor restColor_{0x60, 0x60, 0x60, 0xA0};   // dim gray
    VSTGUI::CColor lineColor_{0xD0, 0xA0, 0x50, 0x40};   // faint gold
};

} // namespace Gradus
