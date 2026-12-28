#pragma once

// ==============================================================================
// ArpLaneHeader - Shared Header Helper for Arpeggiator Lanes
// ==============================================================================
// Non-CView helper class owned by composition in each lane class.
// Encapsulates collapse toggle triangle, accent-colored name label,
// and length dropdown rendering/interaction.
//
// Location: plugins/shared/src/ui/arp_lane_header.h
// ==============================================================================

#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/cgraphicspath.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/platform/iplatformframe.h"

#include <cstdint>
#include <cstdio>
#include <functional>
#include <numbers>
#include <string>

namespace Krate::Plugins {

/// The text of a lane speed multiplier, as the Speed dropdown lists it and the header shows it: "2x", "0.5x", "1.25x".
/// "%g" keeps every digit the value has: "%.2g" (two significant digits) printed 1.25 as "1.2x" and 1.75 as "1.8x".
[[nodiscard]] inline std::string arpSpeedLabel(float speed) {
    char buf[24];  // "%dx" of any int and "%gx" of any float fit (GCC -Wformat-truncation)
    if (speed == static_cast<float>(static_cast<int>(speed)))
        snprintf(buf, sizeof(buf), "%dx", static_cast<int>(speed));
    else
        snprintf(buf, sizeof(buf), "%gx", static_cast<double>(speed));
    return buf;
}

// ==============================================================================
// TransformType - Enum for Lane Transform Operations (Phase 11c)
// ==============================================================================

enum class TransformType : std::uint8_t {
    kInvert = 0,
    kShiftLeft = 1,
    kShiftRight = 2,
    kRandomize = 3
};

class ArpLaneHeader {
public:
    // =========================================================================
    // Constants
    // =========================================================================

    static constexpr float kHeight = 16.0f;
    static constexpr float kCollapseTriangleSize = 8.0f;
    static constexpr float kStepsLabelX = 78.0f;
    static constexpr float kStepsLabelWidth = 30.0f;
    static constexpr float kLengthDropdownX = 108.0f;
    static constexpr float kLengthDropdownWidth = 28.0f;
    static constexpr float kSpeedLabelTextX = 140.0f;
    static constexpr float kSpeedLabelTextWidth = 56.0f;
    /// The speed readout and its chevron. 36 wide so "1.25x" / "0.75x" fit beside the chevron (28 drew the chevron
    /// over the "x"); the text is centred in the part left of the chevron.
    static constexpr float kSpeedValueX = kSpeedLabelTextX + kSpeedLabelTextWidth + 2.0f;
    static constexpr float kSpeedValueWidth = 36.0f;
    static constexpr float kSpeedChevronSpace = 8.0f;
    static constexpr int kMinSteps = 1;
    static constexpr int kMaxSteps = 32;

    // =========================================================================
    // Configuration
    // =========================================================================

    void setLaneName(const std::string& name) { laneName_ = name; }
    [[nodiscard]] const std::string& getLaneName() const { return laneName_; }

    void setAccentColor(const VSTGUI::CColor& color) { accentColor_ = color; }
    [[nodiscard]] VSTGUI::CColor getAccentColor() const { return accentColor_; }

    void setNumSteps(int steps) { numSteps_ = steps; }
    [[nodiscard]] int getNumSteps() const { return numSteps_; }

    void setLengthParamId(uint32_t paramId) { lengthParamId_ = paramId; }
    [[nodiscard]] uint32_t getLengthParamId() const { return lengthParamId_; }

    // =========================================================================
    // Callbacks
    // =========================================================================

    void setCollapseCallback(std::function<void()> cb) {
        collapseCallback_ = std::move(cb);
    }

    void setLengthParamCallback(std::function<void(uint32_t, float)> cb) {
        lengthParamCallback_ = std::move(cb);
    }

    void setSpeedParamId(uint32_t id) { speedParamId_ = id; }
    void setSpeedParamCallback(std::function<void(uint32_t, float)> cb) {
        speedParamCallback_ = std::move(cb);
    }

    // =========================================================================
    // Transform Button Constants (Phase 11c)
    // =========================================================================

    static constexpr float kButtonSize = 12.0f;
    static constexpr float kButtonGap = 2.0f;
    static constexpr float kButtonsRightMargin = 4.0f;

    // =========================================================================
    // Transform Callbacks (Phase 11c)
    // =========================================================================

    using TransformCallback = std::function<void(TransformType)>;
    void setTransformCallback(TransformCallback cb) {
        transformCallback_ = std::move(cb);
    }

    /// Bitmask controlling which transform buttons are visible.
    /// Bit 0 = Invert, 1 = ShiftLeft, 2 = ShiftRight, 3 = Randomize.
    /// Default 0x0F = all visible.
    void setTransformMask(uint8_t mask) { transformMask_ = mask; }

    // =========================================================================
    // Copy/Paste Callbacks (Phase 11c)
    // =========================================================================

    using CopyCallback = std::function<void()>;
    using PasteCallback = std::function<void()>;

    void setCopyPasteCallbacks(CopyCallback copy, PasteCallback paste) {
        copyCallback_ = std::move(copy);
        pasteCallback_ = std::move(paste);
    }

    /// For tests: what the entries of the right-click menu call. Paste only while isPasteEnabled(), as the menu does.
    [[nodiscard]] const CopyCallback& copyCallbackForTest() const { return copyCallback_; }
    [[nodiscard]] const PasteCallback& pasteCallbackForTest() const { return pasteCallback_; }

    void setPasteEnabled(bool enabled) { pasteEnabled_ = enabled; }
    [[nodiscard]] bool isPasteEnabled() const { return pasteEnabled_; }

    // =========================================================================
    // State
    // =========================================================================

    void setCollapsed(bool collapsed) { isCollapsed_ = collapsed; }
    [[nodiscard]] bool isCollapsed() const { return isCollapsed_; }

    void setCollapseVisible(bool visible) { collapseVisible_ = visible; }
    [[nodiscard]] bool isCollapseVisible() const { return collapseVisible_; }

    void setSpeedMultiplier(float speed) { speedMultiplier_ = speed; }
    [[nodiscard]] float getSpeedMultiplier() const { return speedMultiplier_; }

    [[nodiscard]] static float getHeight() { return kHeight; }

    // =========================================================================
    // Transform Button Rendering (Phase 11c - Phase 5, T044)
    // =========================================================================

    /// Draw 4 transform icon glyphs (12x12px each, 2px gap, right-aligned at
    /// headerRight - 4px). Layout from right: Randomize, ShiftRight, ShiftLeft, Invert.
    /// Uses CGraphicsPath for cross-platform icon rendering.
    void drawTransformButtons(VSTGUI::CDrawContext* context,
                              const VSTGUI::CRect& headerRect) {
        // Normal tint: dimmed accent color
        VSTGUI::CColor normalTint{
            static_cast<uint8_t>(accentColor_.red * 0.6f),
            static_cast<uint8_t>(accentColor_.green * 0.6f),
            static_cast<uint8_t>(accentColor_.blue * 0.6f),
            accentColor_.alpha
        };
        // Hover tint: full accent color (brighter)
        VSTGUI::CColor hoverTint = accentColor_;

        context->setLineWidth(1.0);
        context->setLineStyle(VSTGUI::CLineStyle(
            VSTGUI::CLineStyle::kLineCapRound,
            VSTGUI::CLineStyle::kLineJoinRound));

        for (int i = 0; i < 4; ++i) {
            if (!(transformMask_ & (1u << i))) continue; // skip hidden buttons
            VSTGUI::CRect btnRect = getButtonRect(headerRect, i);
            float cx = static_cast<float>(btnRect.left + btnRect.right) / 2.0f;
            float cy = static_cast<float>(btnRect.top + btnRect.bottom) / 2.0f;
            float half = kButtonSize * 0.35f;

            VSTGUI::CColor tint = (i == hoveredButton_) ? hoverTint : normalTint;
            context->setFrameColor(tint);
            context->setFillColor(tint);

            switch (static_cast<TransformType>(i)) {
                case TransformType::kInvert:
                    drawMiniInvertIcon(context, cx, cy, half, tint);
                    break;
                case TransformType::kShiftLeft:
                    drawMiniShiftIcon(context, cx, cy, half, tint, -1.0f);
                    break;
                case TransformType::kShiftRight:
                    drawMiniShiftIcon(context, cx, cy, half, tint, 1.0f);
                    break;
                case TransformType::kRandomize:
                    drawMiniRegenIcon(context, cx, cy, half, tint);
                    break;
            }
        }
    }

    // =========================================================================
    // Transform Button Hit Detection (Phase 11c - Phase 5, T045)
    // =========================================================================

    /// Test click against the 4 button rects. Returns true if a button was hit
    /// and fires the transform callback.
    bool handleTransformClick(const VSTGUI::CPoint& where,
                              const VSTGUI::CRect& headerRect) {
        if (!transformCallback_) return false;

        for (int i = 0; i < 4; ++i) {
            if (!(transformMask_ & (1u << i))) continue; // skip hidden buttons
            VSTGUI::CRect btnRect = getButtonRect(headerRect, i);
            if (btnRect.pointInside(where)) {
                transformCallback_(static_cast<TransformType>(i));
                return true;
            }
        }
        return false;
    }

    // =========================================================================
    // Right-Click Context Menu (Phase 11c - stub)
    // =========================================================================

    /// @param owner  The lane view this header belongs to. The pick arrives in a callback that may run after this
    ///               call returns (see openLengthDropdown), so the callback holds a reference to the owner.
    bool handleRightClick(const VSTGUI::CPoint& where,
                          const VSTGUI::CRect& headerRect,
                          VSTGUI::CFrame* frame,
                          VSTGUI::CView* owner = nullptr) {
        if (!frame) return false;
        if (!copyCallback_ && !pasteCallback_) return false;
        if (!headerRect.pointInside(where)) return false;

        // Create context menu with Copy and Paste entries
        VSTGUI::CRect menuRect(where.x, where.y, where.x + 1, where.y + 1);
        auto* menu = new VSTGUI::COptionMenu(menuRect, nullptr, -1);

        // Entry 0: Copy (always enabled)
        menu->addEntry("Copy");

        // Entry 1: Paste (grayed out if clipboard is empty)
        auto* pasteItem = new VSTGUI::CMenuItem("Paste");
        if (!pasteEnabled_) {
            pasteItem->setEnabled(false);
        }
        menu->addEntry(pasteItem);

        menu->setListener(nullptr);
        menu->popup(frame, where, [this, keepAlive = VSTGUI::shared(owner)](VSTGUI::COptionMenu* m) {
            const int selectedIndex = m->getLastResult();  // -1 when dismissed
            if (selectedIndex == 0 && copyCallback_) {
                copyCallback_();
            } else if (selectedIndex == 1 && pasteEnabled_ && pasteCallback_) {
                pasteCallback_();
            }
        });
        menu->forget();  // the frame holds the menu while it is open
        return true;
    }

    // =========================================================================
    // Transform Button Hover (cursor, tooltip, highlight)
    // =========================================================================

    /// Update hover state for transform buttons. Shows/hides platform tooltip
    /// directly. Returns true if mouse is over a button (for cursor changes).
    /// `ownerView` is used to map coordinates and access the platform frame.
    bool updateHover(const VSTGUI::CPoint& where,
                     const VSTGUI::CRect& headerRect,
                     VSTGUI::CView* ownerView) {
        static constexpr const char* kTooltips[4] = {
            "Invert", "Shift Left", "Shift Right", "Randomize"
        };
        int prev = hoveredButton_;
        hoveredButton_ = -1;
        for (int i = 0; i < 4; ++i) {
            if (!(transformMask_ & (1u << i))) continue; // skip hidden buttons
            if (getButtonRect(headerRect, i).pointInside(where)) {
                hoveredButton_ = i;
                break;
            }
        }

        // Show/hide platform tooltip when hover changes
        if (hoveredButton_ != prev && ownerView) {
            if (auto* frame = ownerView->getFrame()) {
                if (auto* pf = frame->getPlatformFrame()) {
                    if (hoveredButton_ >= 0) {
                        // Moving between buttons: just update text (no hide
                        // first) so the OS doesn't re-apply its show delay.
                        VSTGUI::CRect btnRect = getButtonRect(headerRect,
                                                               hoveredButton_);
                        VSTGUI::CRect global =
                            ownerView->translateToGlobal(btnRect);
                        pf->showTooltip(global, kTooltips[hoveredButton_]);
                    } else if (prev >= 0) {
                        // Moved off all buttons — hide tooltip.
                        pf->hideTooltip();
                    }
                }
            }
        }

        return hoveredButton_ >= 0;
    }

    /// Returns true if any button is currently hovered.
    [[nodiscard]] bool isButtonHovered() const { return hoveredButton_ >= 0; }

    /// Clear hover state and hide tooltip.
    void clearHover(VSTGUI::CView* ownerView) {
        if (hoveredButton_ >= 0 && ownerView) {
            if (auto* frame = ownerView->getFrame()) {
                if (auto* pf = frame->getPlatformFrame())
                    pf->hideTooltip();
            }
        }
        hoveredButton_ = -1;
    }

    // =========================================================================
    // Rendering: draws the header into the given rect
    // =========================================================================

    void draw(VSTGUI::CDrawContext* context, const VSTGUI::CRect& headerRect) {
        // Header background
        VSTGUI::CColor headerBg{30, 30, 33, 255};
        context->setFillColor(headerBg);
        context->drawRect(headerRect, VSTGUI::kDrawFilled);

        // Collapse triangle
        drawCollapseTriangle(context, headerRect);

        // Lane name label
        auto font = VSTGUI::makeOwned<VSTGUI::CFontDesc>("Arial", 9.0);
        context->setFont(font);
        context->setFontColor(accentColor_);

        VSTGUI::CRect nameRect(headerRect.left + 20.0, headerRect.top + 1.0,
                                headerRect.left + 80.0, headerRect.top + kHeight - 1.0);
        context->drawString(VSTGUI::UTF8String(laneName_), nameRect,
                           VSTGUI::kLeftText);

        // "Steps" label + step count dropdown
        VSTGUI::CColor dimLabelColor{100, 100, 108, 255};
        VSTGUI::CColor labelColor{160, 160, 165, 255};

        context->setFontColor(dimLabelColor);
        VSTGUI::CRect stepsLabelRect(headerRect.left + kStepsLabelX, headerRect.top + 1.0,
                                      headerRect.left + kStepsLabelX + kStepsLabelWidth,
                                      headerRect.top + kHeight - 1.0);
        context->drawString(VSTGUI::UTF8String("Steps"), stepsLabelRect,
                           VSTGUI::kRightText);

        context->setFontColor(labelColor);
        std::string lengthText = std::to_string(numSteps_);
        VSTGUI::CRect lengthRect(headerRect.left + kLengthDropdownX, headerRect.top + 1.0,
                                  headerRect.left + kLengthDropdownX + kLengthDropdownWidth,
                                  headerRect.top + kHeight - 1.0);
        context->drawString(VSTGUI::UTF8String(lengthText), lengthRect,
                           VSTGUI::kCenterText);

        // Small dropdown indicator triangle
        float triX = static_cast<float>(headerRect.left) + kLengthDropdownX + kLengthDropdownWidth - 6.0f;
        float triY = static_cast<float>(headerRect.top) + kHeight / 2.0f;
        auto triPath = VSTGUI::owned(context->createGraphicsPath());
        if (triPath) {
            triPath->beginSubpath(VSTGUI::CPoint(triX - 2.5, triY - 1.5));
            triPath->addLine(VSTGUI::CPoint(triX + 2.5, triY - 1.5));
            triPath->addLine(VSTGUI::CPoint(triX, triY + 1.5));
            triPath->closeSubpath();
            context->setFillColor(labelColor);
            context->drawGraphicsPath(triPath, VSTGUI::CDrawContext::kPathFilled);
        }

        // "Speed" label + speed multiplier value — always visible
        {
            context->setFontColor(dimLabelColor);
            VSTGUI::CRect speedLblRect(headerRect.left + kSpeedLabelTextX, headerRect.top + 1.0,
                                        headerRect.left + kSpeedLabelTextX + kSpeedLabelTextWidth,
                                        headerRect.top + kHeight - 1.0);
            context->drawString(VSTGUI::UTF8String("Speed Modifier"), speedLblRect, VSTGUI::kRightText);

            context->setFontColor(labelColor);

            const std::string speedText = arpSpeedLabel(speedMultiplier_);

            VSTGUI::CRect speedRect(headerRect.left + kSpeedValueX, headerRect.top + 1.0,
                                     headerRect.left + kSpeedValueX + kSpeedValueWidth - kSpeedChevronSpace,
                                     headerRect.top + kHeight - 1.0);
            context->drawString(VSTGUI::UTF8String(speedText), speedRect, VSTGUI::kCenterText);

            // Chevron triangle (same style as steps dropdown)
            float sTriX = static_cast<float>(headerRect.left) + kSpeedValueX + kSpeedValueWidth - 6.0f;
            float sTriY = static_cast<float>(headerRect.top) + kHeight / 2.0f;
            auto speedTriPath = VSTGUI::owned(context->createGraphicsPath());
            if (speedTriPath) {
                speedTriPath->beginSubpath(VSTGUI::CPoint(sTriX - 2.5, sTriY - 1.5));
                speedTriPath->addLine(VSTGUI::CPoint(sTriX + 2.5, sTriY - 1.5));
                speedTriPath->addLine(VSTGUI::CPoint(sTriX, sTriY + 1.5));
                speedTriPath->closeSubpath();
                context->setFillColor(labelColor);
                context->drawGraphicsPath(speedTriPath, VSTGUI::CDrawContext::kPathFilled);
            }
        }

        // Transform buttons (right-aligned)
        drawTransformButtons(context, headerRect);
    }

    // =========================================================================
    // Interaction: returns true if the click was handled (in header area)
    // =========================================================================

    /// @param where       Mouse position in local (view) coordinates — used for hit testing.
    /// @param framePoint  Mouse position in frame coordinates — used for popup positioning.
    /// @param headerRect  The header rect in local coordinates.
    /// @param frame       The VSTGUI frame.
    /// @param owner       The lane view this header belongs to (kept alive until a dropdown's pick arrives).
    bool handleMouseDown(const VSTGUI::CPoint& where,
                         const VSTGUI::CPoint& framePoint,
                         const VSTGUI::CRect& headerRect,
                         VSTGUI::CFrame* frame,
                         VSTGUI::CView* owner = nullptr) {
        if (!headerRect.pointInside(where)) {
            return false;
        }

        float localX = static_cast<float>(where.x - headerRect.left);

        // Toggle zone is the left ~24px (triangle + padding)
        if (collapseVisible_ && localX < 24.0f) {
            isCollapsed_ = !isCollapsed_;
            if (collapseCallback_) {
                collapseCallback_();
            }
            return true;
        }

        // Length dropdown zone
        if (localX >= kLengthDropdownX &&
            localX < kLengthDropdownX + kLengthDropdownWidth) {
            openLengthDropdown(framePoint, frame, owner);
            return true;
        }

        // Speed click zone (label + value)
        if (localX >= kSpeedLabelTextX && localX < kSpeedValueX + kSpeedValueWidth) {
            openSpeedDropdown(framePoint, frame, owner);
            return true;
        }

        // Transform button zone (right-aligned buttons)
        if (handleTransformClick(where, headerRect)) {
            return true;
        }

        return false;
    }

private:
    // =========================================================================
    // Drawing Helpers
    // =========================================================================

    void drawCollapseTriangle(VSTGUI::CDrawContext* context,
                              const VSTGUI::CRect& headerRect) const {
        if (!collapseVisible_) return;

        auto path = VSTGUI::owned(context->createGraphicsPath());
        if (!path) return;

        float cx = static_cast<float>(headerRect.left) + 10.0f;
        float cy = static_cast<float>(headerRect.top) + kHeight / 2.0f;
        float half = kCollapseTriangleSize / 2.0f;

        if (isCollapsed_) {
            // Right-pointing triangle (>)
            path->beginSubpath(VSTGUI::CPoint(cx - half * 0.5f, cy - half));
            path->addLine(VSTGUI::CPoint(cx + half * 0.5f, cy));
            path->addLine(VSTGUI::CPoint(cx - half * 0.5f, cy + half));
            path->closeSubpath();
        } else {
            // Down-pointing triangle (v)
            path->beginSubpath(VSTGUI::CPoint(cx - half, cy - half * 0.5f));
            path->addLine(VSTGUI::CPoint(cx + half, cy - half * 0.5f));
            path->addLine(VSTGUI::CPoint(cx, cy + half * 0.5f));
            path->closeSubpath();
        }

        context->setFillColor(VSTGUI::CColor{180, 180, 185, 255});
        context->drawGraphicsPath(path, VSTGUI::CDrawContext::kPathFilled);
    }

    // The pick arrives in popup's completion callback, never by reading the menu after popup() returns: popup() blocks
    // only where the platform menu is native (Windows, macOS). On Linux VSTGUI's GenericOptionMenu returns at once and
    // calls back after the user picks, so reading the index right away saw the old value and dropped every pick
    // (user report 2026-11-29: "the dropdowns work, but have no effect"; tools/lint-option-menu-popup.js).
    void openLengthDropdown(const VSTGUI::CPoint& where,
                            VSTGUI::CFrame* frame,
                            VSTGUI::CView* owner = nullptr) {
        if (!frame) return;

        // Create option menu with values kMinSteps through kMaxSteps
        VSTGUI::CRect menuRect(where.x, where.y, where.x + 1, where.y + 1);
        auto* menu = new VSTGUI::COptionMenu(menuRect, nullptr, -1);

        for (int i = kMinSteps; i <= kMaxSteps; ++i) {
            menu->addEntry(std::to_string(i));
        }

        // Set current selection
        int currentIndex = numSteps_ - kMinSteps;
        menu->setCurrent(currentIndex);

        menu->setListener(nullptr);
        menu->popup(frame, where, [this, keepAlive = VSTGUI::shared(owner)](VSTGUI::COptionMenu* m) {
            const int selectedIndex = m->getLastResult();  // -1 when dismissed
            if (selectedIndex < 0 || selectedIndex > kMaxSteps - kMinSteps) return;
            const int newSteps = selectedIndex + kMinSteps;
            if (newSteps == numSteps_) return;
            numSteps_ = newSteps;
            // Notify via callback with normalized value
            if (lengthParamCallback_ && lengthParamId_ != 0) {
                const float normalized = static_cast<float>(newSteps - 1) / 31.0f;
                lengthParamCallback_(lengthParamId_, normalized);
            }
        });
        menu->forget();  // the frame holds the menu while it is open
    }

    void openSpeedDropdown(const VSTGUI::CPoint& where,
                            VSTGUI::CFrame* frame,
                            VSTGUI::CView* owner = nullptr) {
        if (!frame) return;

        static constexpr float kSpeedValues[] = {
            0.25f, 0.5f, 0.75f, 1.0f, 1.25f, 1.5f, 1.75f, 2.0f, 3.0f, 4.0f
        };
        static constexpr int kSpeedCount = 10;

        VSTGUI::CRect menuRect(where.x, where.y, where.x + 1, where.y + 1);
        auto* menu = new VSTGUI::COptionMenu(menuRect, nullptr, -1);

        int currentIdx = 3; // default 1x
        for (int i = 0; i < kSpeedCount; ++i) {
            menu->addEntry(arpSpeedLabel(kSpeedValues[i]).c_str());
            if (std::abs(kSpeedValues[i] - speedMultiplier_) < 0.01f)
                currentIdx = i;
        }
        menu->setCurrent(currentIdx);

        menu->setListener(nullptr);
        menu->popup(frame, where, [this, keepAlive = VSTGUI::shared(owner)](VSTGUI::COptionMenu* m) {
            const int selectedIndex = m->getLastResult();  // -1 when dismissed
            if (selectedIndex < 0 || selectedIndex >= kSpeedCount) return;
            const float newSpeed = kSpeedValues[selectedIndex];
            if (std::abs(newSpeed - speedMultiplier_) <= 0.01f) return;
            speedMultiplier_ = newSpeed;
            if (speedParamCallback_ && speedParamId_ != 0) {
                const float normalized =
                    static_cast<float>(selectedIndex) / static_cast<float>(kSpeedCount - 1);
                speedParamCallback_(speedParamId_, normalized);
            }
        });
        menu->forget();  // the frame holds the menu while it is open
    }

    // =========================================================================
    // Transform Button Rect Computation (Phase 5, T045)
    // =========================================================================

    /// Compute the CRect for transform button at index (0=Invert, 1=ShiftLeft,
    /// 2=ShiftRight, 3=Randomize). Buttons are laid out right-to-left:
    /// [Invert][gap][ShiftLeft][gap][ShiftRight][gap][Randomize][margin]
    /// Starting from headerRect.right - kButtonsRightMargin.
    [[nodiscard]] static VSTGUI::CRect getButtonRect(const VSTGUI::CRect& headerRect,
                                               int buttonIndex) {
        // Rightmost button (index 3 = Randomize) is at the far right
        float rightEdge = static_cast<float>(headerRect.right) - kButtonsRightMargin;
        float btnY = static_cast<float>(headerRect.top) +
            (kHeight - kButtonSize) / 2.0f;

        // Button order from right: Randomize(3), ShiftRight(2), ShiftLeft(1), Invert(0)
        int fromRight = 3 - buttonIndex;
        float btnRight = rightEdge - static_cast<float>(fromRight) *
            (kButtonSize + kButtonGap);
        float btnLeft = btnRight - kButtonSize;

        return {btnLeft, btnY, btnRight, btnY + kButtonSize};
    }

    // =========================================================================
    // Mini Icon Drawing (Phase 5, T044)
    // =========================================================================

    /// Draw a miniature Invert icon (two opposing vertical arrows)
    static void drawMiniInvertIcon(VSTGUI::CDrawContext* context,
                            float cx, float cy, float half,
                            const VSTGUI::CColor& color) {
        float spacing = half * 0.5f;
        float arrowLen = half * 0.8f;
        float headSize = half * 0.35f;

        context->setFrameColor(color);
        context->setFillColor(color);

        // Up arrow on left
        float leftX = cx - spacing;
        context->drawLine(
            VSTGUI::CPoint(leftX, cy - arrowLen),
            VSTGUI::CPoint(leftX, cy + arrowLen));
        auto upHead = VSTGUI::owned(context->createGraphicsPath());
        if (upHead) {
            upHead->beginSubpath(VSTGUI::CPoint(leftX, cy - arrowLen - headSize * 0.2));
            upHead->addLine(VSTGUI::CPoint(leftX - headSize, cy - arrowLen + headSize));
            upHead->addLine(VSTGUI::CPoint(leftX + headSize, cy - arrowLen + headSize));
            upHead->closeSubpath();
            context->drawGraphicsPath(upHead, VSTGUI::CDrawContext::kPathFilled);
        }

        // Down arrow on right
        float rightX = cx + spacing;
        context->drawLine(
            VSTGUI::CPoint(rightX, cy - arrowLen),
            VSTGUI::CPoint(rightX, cy + arrowLen));
        auto downHead = VSTGUI::owned(context->createGraphicsPath());
        if (downHead) {
            downHead->beginSubpath(VSTGUI::CPoint(rightX, cy + arrowLen + headSize * 0.2));
            downHead->addLine(VSTGUI::CPoint(rightX - headSize, cy + arrowLen - headSize));
            downHead->addLine(VSTGUI::CPoint(rightX + headSize, cy + arrowLen - headSize));
            downHead->closeSubpath();
            context->drawGraphicsPath(downHead, VSTGUI::CDrawContext::kPathFilled);
        }
    }

    /// Draw a miniature Shift icon (horizontal arrow left or right)
    static void drawMiniShiftIcon(VSTGUI::CDrawContext* context,
                           float cx, float cy, float half,
                           const VSTGUI::CColor& color,
                           float direction) {
        float shaftLen = half * 0.7f;
        float headSize = half * 0.4f;

        context->setFrameColor(color);
        context->setFillColor(color);

        float x1 = cx - shaftLen * direction;
        float x2 = cx + shaftLen * direction;
        context->drawLine(VSTGUI::CPoint(x1, cy), VSTGUI::CPoint(x2, cy));

        auto head = VSTGUI::owned(context->createGraphicsPath());
        if (head) {
            float tipX = x2 + headSize * 0.2f * direction;
            head->beginSubpath(VSTGUI::CPoint(tipX, cy));
            head->addLine(VSTGUI::CPoint(x2 - headSize * direction, cy - headSize));
            head->addLine(VSTGUI::CPoint(x2 - headSize * direction, cy + headSize));
            head->closeSubpath();
            context->drawGraphicsPath(head, VSTGUI::CDrawContext::kPathFilled);
        }
    }

    /// Draw a miniature Regen/Randomize icon (circular arc with arrowhead)
    static void drawMiniRegenIcon(VSTGUI::CDrawContext* context,
                           float cx, float cy, float half,
                           const VSTGUI::CColor& color) {
        float radius = half * 0.7f;

        context->setFrameColor(color);
        context->setFillColor(color);

        VSTGUI::CRect arcRect(cx - radius, cy - radius,
                               cx + radius, cy + radius);

        auto path = VSTGUI::owned(context->createGraphicsPath());
        if (path) {
            path->addArc(arcRect, 30.0, 330.0, true);
            context->drawGraphicsPath(path, VSTGUI::CDrawContext::kPathStroked);
        }

        // Small arrowhead at ~330 degrees
        float headSize = half * 0.3f;
        constexpr float kPi = std::numbers::pi_v<float>;
        float angle330 = 330.0f * kPi / 180.0f;
        float tipX = cx + radius * std::cos(angle330);
        float tipY = cy + radius * std::sin(angle330);

        auto head = VSTGUI::owned(context->createGraphicsPath());
        if (head) {
            head->beginSubpath(VSTGUI::CPoint(tipX + headSize, tipY - headSize * 0.5f));
            head->addLine(VSTGUI::CPoint(tipX - headSize * 0.5f, tipY - headSize));
            head->addLine(VSTGUI::CPoint(tipX, tipY + headSize * 0.3f));
            head->closeSubpath();
            context->drawGraphicsPath(head, VSTGUI::CDrawContext::kPathFilled);
        }
    }

    // =========================================================================
    // State
    // =========================================================================

    std::string laneName_;
    VSTGUI::CColor accentColor_{208, 132, 92, 255};
    bool isCollapsed_ = false;
    bool collapseVisible_ = true;
    float speedMultiplier_ = 1.0f;
    int numSteps_ = 16;
    uint32_t lengthParamId_ = 0;
    uint32_t speedParamId_ = 0;
    std::function<void()> collapseCallback_;
    std::function<void(uint32_t, float)> lengthParamCallback_;
    std::function<void(uint32_t, float)> speedParamCallback_;

    // Phase 11c: transform + copy/paste callbacks and state
    TransformCallback transformCallback_;
    CopyCallback copyCallback_;
    PasteCallback pasteCallback_;
    bool pasteEnabled_ = false;
    int hoveredButton_ = -1; // -1 = none, 0-3 = button index
    uint8_t transformMask_ = 0x0F; // all 4 buttons visible by default
};

} // namespace Krate::Plugins
