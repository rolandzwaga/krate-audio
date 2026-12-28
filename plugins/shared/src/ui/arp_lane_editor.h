#pragma once

// ==============================================================================
// ArpLaneEditor - Arpeggiator Lane Step Editor
// ==============================================================================
// A StepPatternEditor subclass for arpeggiator lane editing with:
//   - Collapsible header with lane name and collapse triangle
//   - Lane type configuration (velocity, gate, pitch, ratchet)
//   - Accent color with derived normal/ghost colors
//   - Display range labels (top/bottom grid labels)
//   - Per-lane playhead parameter binding
//   - Miniature bar preview when collapsed
//   - IArpLane interface for polymorphic container management
//
// This component is plugin-agnostic: it communicates via callbacks and
// configurable parameter IDs. No dependency on any specific plugin.
//
// Registered as "ArpLaneEditor" via VSTGUI ViewCreator system.
// ==============================================================================

#include "arp_lane.h"
#include "arp_lane_header.h"
#include "step_pattern_editor.h"
#include "color_utils.h"

#include <krate/dsp/core/euclidean_pattern.h>

#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cgraphicspath.h"
#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/controls/ctextlabel.h"
#include "vstgui/uidescription/iviewcreator.h"
#include "vstgui/uidescription/uiviewfactory.h"
#include "vstgui/uidescription/uiviewcreator.h"
#include "vstgui/uidescription/uiattributes.h"
#include "vstgui/uidescription/detail/uiviewcreatorattributes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <random>
#include <string>

namespace Krate::Plugins {

// ==============================================================================
// ArpLaneType Enum
// ==============================================================================

enum class ArpLaneType : std::uint8_t {
    kVelocity = 0,
    kGate = 1,
    kPitch = 2,
    kRatchet = 3
};

// ==============================================================================
// ArpLaneEditor Control
// ==============================================================================

class ArpLaneEditor : public StepPatternEditor, public IArpLane {
public:
    // =========================================================================
    // Constants
    // =========================================================================

    static constexpr float kHeaderHeight = ArpLaneHeader::kHeight;
    static constexpr float kMiniPreviewHeight = 12.0f;
    static constexpr float kMiniPreviewPaddingTop = 2.0f;
    static constexpr float kMiniPreviewPaddingBottom = 2.0f;

    /// Shared left margin for step content alignment across all arp lane types (FR-049).
    /// Must match ArpModifierLane::kLeftMargin and ArpConditionLane::kLeftMargin.
    static constexpr float kStepContentLeftMargin = 40.0f;

    // =========================================================================
    // Construction
    // =========================================================================

    ArpLaneEditor(const VSTGUI::CRect& size,
                  VSTGUI::IControlListener* listener,
                  int32_t tag)
        : StepPatternEditor(size, listener, tag) {
        // Set default accent color (copper) and derive normal/ghost
        setAccentColor(accentColor_);
        // Offset the bar area down by the header height
        setBarAreaTopOffset(kHeaderHeight);
        // Align bar area left offset with kStepContentLeftMargin (FR-049)
        setBarAreaLeftOffset(kStepContentLeftMargin);
    }

    ArpLaneEditor(const ArpLaneEditor& other)
        : StepPatternEditor(other)
        , laneType_(other.laneType_)
        , laneName_(other.laneName_)
        , accentColor_(other.accentColor_)
        , displayMin_(other.displayMin_)
        , displayMax_(other.displayMax_)
        , topLabel_(other.topLabel_)
        , bottomLabel_(other.bottomLabel_)
        , playheadParamId_(other.playheadParamId_)
        , expandedHeight_(other.expandedHeight_)
        , header_(other.header_) {
        // Re-derive colors from accent
        setAccentColor(accentColor_);
    }

    // =========================================================================
    // Lane Configuration
    // =========================================================================

    void setLaneType(ArpLaneType type) {
        laneType_ = type;
        // Pitch mode: right-click resets to 0.5 (0 semitones center line)
        if (type == ArpLaneType::kPitch) {
            setRightClickResetLevel(0.5f);
            setGridLabels("", "");   // Bipolar labels drawn separately
        } else if (type == ArpLaneType::kRatchet) {
            setRightClickResetLevel(0.0f);
            setGridLabels("4", "1"); // Ratchet count range
        } else {
            setRightClickResetLevel(0.0f);
            // kVelocity/kGate keep the default "1.0"/"0.0"
        }

        // Set default accent color per lane type (can be overridden via setAccentColor)
        switch (type) {
            case ArpLaneType::kVelocity: setAccentColor({208, 132, 92, 255});  break; // Copper #D0845C
            case ArpLaneType::kGate:     setAccentColor({200, 164, 100, 255}); break; // Sand #C8A464
            case ArpLaneType::kPitch:    setAccentColor({108, 168, 160, 255}); break; // Sage #6CA8A0
            case ArpLaneType::kRatchet:  setAccentColor({152, 128, 176, 255}); break; // Lavender #9880B0
        }
    }
    [[nodiscard]] ArpLaneType getLaneType() const { return laneType_; }

    void setLaneName(const std::string& name) {
        laneName_ = name;
        header_.setLaneName(name);
    }
    [[nodiscard]] const std::string& getLaneName() const { return laneName_; }

    void setAccentColor(const VSTGUI::CColor& color) {
        accentColor_ = color;
        header_.setAccentColor(color);

        // Derive normal and ghost colors
        VSTGUI::CColor normal = darkenColor(color, 0.6f);
        VSTGUI::CColor ghost = darkenColor(color, 0.35f);

        // Apply to base class color slots
        setBarColorAccent(color);
        setBarColorNormal(normal);
        setBarColorGhost(ghost);
        setPlaybackColor(color);
    }

    [[nodiscard]] VSTGUI::CColor getAccentColor() const { return accentColor_; }

    void setDisplayRange(float min, float max,
                         const std::string& topLabel,
                         const std::string& bottomLabel) {
        displayMin_ = min;
        displayMax_ = max;
        topLabel_ = topLabel;
        bottomLabel_ = bottomLabel;
    }

    [[nodiscard]] const std::string& getTopLabel() const { return topLabel_; }
    [[nodiscard]] const std::string& getBottomLabel() const { return bottomLabel_; }
    [[nodiscard]] float getDisplayMin() const { return displayMin_; }
    [[nodiscard]] float getDisplayMax() const { return displayMax_; }

    // =========================================================================
    // Discrete Mode Helpers (kRatchet)
    // =========================================================================

    /// Decode discrete count (1-4) from normalized step level (0.0-1.0).
    /// Formula: count = clamp(1 + round(normalized * 3.0), 1, 4)
    [[nodiscard]] int getDiscreteCount(int step) const {
        float normalized = getStepLevel(step);
        return std::clamp(
            static_cast<int>(1.0f + std::round(normalized * 3.0f)), 1, 4);
    }

    /// Encode discrete count (1-4) to normalized step level.
    /// Formula: normalized = (count - 1) / 3.0
    void setDiscreteCount(int step, int count) {
        count = std::clamp(count, 1, 4);
        float normalized = static_cast<float>(count - 1) / 3.0f;
        setStepLevel(step, normalized);
    }

    /// Click-cycle discrete value: 1->2->3->4->1
    void handleDiscreteClick(int step) {
        int count = getDiscreteCount(step);
        int nextCount = (count % 4) + 1;
        notifyBeginEdit(step);
        float newNormalized = static_cast<float>(nextCount - 1) / 3.0f;
        setStepLevel(step, newNormalized);
        notifyStepChange(step, newNormalized);
        notifyEndEdit(step);
        setDirty();
    }

    // =========================================================================
    // Parameter Binding
    // =========================================================================

    void setLengthParamId(uint32_t paramId) {
        header_.setLengthParamId(paramId);
    }
    [[nodiscard]] uint32_t getLengthParamId() const {
        return header_.getLengthParamId();
    }

    void setLengthParamCallback(std::function<void(uint32_t, float)> cb) {
        header_.setLengthParamCallback(std::move(cb));
    }

    void setPlayheadParamId(uint32_t paramId) { playheadParamId_ = paramId; }
    [[nodiscard]] uint32_t getPlayheadParamId() const { return playheadParamId_; }

    // =========================================================================
    // IArpLane Interface Implementation
    // =========================================================================

    VSTGUI::CView* getView() override { return this; }

    [[nodiscard]] float getExpandedHeight() const override {
        if (expandedHeight_ > 0.0f) {
            return expandedHeight_;
        }
        return static_cast<float>(getViewSize().getHeight());
    }

    [[nodiscard]] float getCollapsedHeight() const override {
        return ArpLaneHeader::kHeight;
    }

    [[nodiscard]] bool isCollapsed() const override {
        return header_.isCollapsed();
    }

    void setCollapseVisible(bool visible) override {
        header_.setCollapseVisible(visible);
    }

    void setSpeedMultiplier(float speed) override {
        header_.setSpeedMultiplier(speed);
    }
    void setSpeedParamId(uint32_t id) override {
        header_.setSpeedParamId(id);
    }
    void setSpeedParamCallback(std::function<void(uint32_t, float)> cb) override {
        header_.setSpeedParamCallback(std::move(cb));
    }

    void setCollapsed(bool collapsed) override {
        bool wasCollapsed = header_.isCollapsed();
        if (!wasCollapsed && collapsed) {
            // Transitioning from expanded to collapsed: save expanded height
            expandedHeight_ = static_cast<float>(getViewSize().getHeight());
        }
        header_.setCollapsed(collapsed);
        if (collapsed != wasCollapsed && collapseCallback_) {
            collapseCallback_();
        }
        setDirty();
    }

    void setPlayheadStep(int32_t step) override {
        setPlaybackStep(step);
    }

    void setLength(int32_t length) override {
        setNumSteps(length);
        header_.setNumSteps(length);
    }

    void setCollapseCallback(std::function<void()> cb) override {
        collapseCallback_ = std::move(cb);
    }

    // =========================================================================
    // IArpLane Phase 11c Stubs
    // =========================================================================

    void setTrailSteps(const int32_t steps[4], const float alphas[4]) override {
        for (int i = 0; i < PlayheadTrailState::kTrailLength; ++i) {
            trailState_.steps[i] = steps[i];
            trailAlphas_[i] = alphas[i];
        }
    }

    void setSkippedStep(int32_t step) override {
        trailState_.markSkipped(step);
        setDirty();
    }

    void clearOverlays() override {
        trailState_.clear();
        setDirty();
    }

    /// For tests: the header (paste enabled, speed, copy and paste), the trail and the skipped steps.
    [[nodiscard]] const ArpLaneHeader& headerForTest() const { return header_; }
    [[nodiscard]] const PlayheadTrailState& trailForTest() const { return trailState_; }

    [[nodiscard]] int32_t getActiveLength() const override {
        return static_cast<int32_t>(getNumSteps());
    }

    [[nodiscard]] float getNormalizedStepValue(int32_t step) const override {
        if (step >= 0 && step < getNumSteps()) {
            return getStepLevel(step);
        }
        return 0.0f;
    }

    void setNormalizedStepValue(int32_t step, float value) override {
        if (step >= 0 && step < getNumSteps()) {
            setStepLevel(step, value);
        }
    }

    [[nodiscard]] int32_t getLaneTypeId() const override {
        return static_cast<int32_t>(laneType_);
    }

    void setTransformCallback(TransformCallback cb) override {
        transformCallback_ = cb;
        // Forward to header with type conversion (IArpLane uses int, header uses TransformType)
        header_.setTransformCallback(
            [cb](TransformType type) {
                if (cb) cb(static_cast<int>(type));
            });
    }

    void setCopyPasteCallbacks(CopyCallback copy, PasteCallback paste) override {
        copyCallback_ = std::move(copy);
        pasteCallback_ = std::move(paste);
    }

    void setPasteEnabled(bool enabled) override {
        pasteEnabled_ = enabled;
    }

    void setEuclideanOverlay(int hits, int steps, int rotation,
                             bool enabled) override {
        euclideanHits_ = hits;
        euclideanSteps_ = std::clamp(steps, 2, 32);
        euclideanRotation_ = rotation;
        euclideanEnabled_ = enabled;
        setDirty(true);
    }

    int getEuclideanHits() const { return euclideanHits_; }
    int getEuclideanSteps() const { return euclideanSteps_; }
    int getEuclideanRotation() const { return euclideanRotation_; }
    bool isEuclideanEnabled() const { return euclideanEnabled_; }

    // =========================================================================
    // Scale Mode (084-arp-scale-mode)
    // =========================================================================

    /// Set the active scale type for popup suffix display.
    /// 8 = Chromatic (shows "st"), any other value (shows "deg").
    void setScaleType(int type) { scaleType_ = type; }

    /// Get the active scale type.
    [[nodiscard]] int getScaleType() const { return scaleType_; }

    /// Format a level value as display text based on the current lane type.
    /// Pitch lane shows "st" suffix when Chromatic, "deg" when non-Chromatic.
    [[nodiscard]] std::string formatValueText(float level) const {
        if (laneType_ == ArpLaneType::kPitch) {
            int semitones = static_cast<int>(std::round((level - 0.5f) * 48.0f));
            const char* suffix = (scaleType_ != 8) ? " deg" : " st";
            if (semitones > 0)
                return "+" + std::to_string(semitones) + suffix;
            return std::to_string(semitones) + suffix;
        }
        // Velocity/Gate: show as percentage
        int pct = static_cast<int>(std::round(level * 100.0f));
        return std::to_string(pct) + "%";
    }

    // =========================================================================
    // Transform Operations (Phase 5, T046)
    // =========================================================================

    /// Apply a transform to this lane's step data.
    /// Returns an array of (stepIndex, newNormalizedValue) pairs for
    /// the controller to apply via the parameter edit protocol.
    /// The lane data is NOT modified here -- the controller must call
    /// setNormalizedStepValue() after the parameter protocol.
    [[nodiscard]] std::array<float, 32> computeTransform(TransformType type) const {
        int32_t len = getActiveLength();
        std::array<float, 32> result{};

        // Read current values
        for (int32_t i = 0; i < len; ++i) {
            result[static_cast<size_t>(i)] = getNormalizedStepValue(i);
        }

        switch (type) {
            case TransformType::kInvert:
                for (int32_t i = 0; i < len; ++i) {
                    result[static_cast<size_t>(i)] = 1.0f - result[static_cast<size_t>(i)];
                }
                break;

            case TransformType::kShiftLeft:
                if (len > 1) {
                    float first = result[0];
                    for (int32_t i = 0; i < len - 1; ++i) {
                        result[static_cast<size_t>(i)] = result[static_cast<size_t>(i) + 1];
                    }
                    result[static_cast<size_t>(len - 1)] = first;
                }
                break;

            case TransformType::kShiftRight:
                if (len > 1) {
                    float last = result[static_cast<size_t>(len - 1)];
                    for (int32_t i = len - 1; i > 0; --i) {
                        result[static_cast<size_t>(i)] = result[static_cast<size_t>(i - 1)];
                    }
                    result[0] = last;
                }
                break;

            case TransformType::kRandomize: {
                std::random_device rd;
                std::mt19937 rng(rd());

                if (laneType_ == ArpLaneType::kPitch) {
                    // Snap to semitone: uniform float, then snap
                    std::uniform_real_distribution<float> dist(0.0f, 1.0f);
                    for (int32_t i = 0; i < len; ++i) {
                        result[static_cast<size_t>(i)] = snapBipolarToSemitone(dist(rng));
                    }
                } else if (laneType_ == ArpLaneType::kRatchet) {
                    // Discrete 0-3 mapped to 0.0, 1/3, 2/3, 1.0
                    std::uniform_int_distribution<int> dist(0, 3);
                    for (int32_t i = 0; i < len; ++i) {
                        result[static_cast<size_t>(i)] =
                            static_cast<float>(dist(rng)) / 3.0f;
                    }
                } else {
                    // Velocity/Gate: uniform float [0, 1]
                    std::uniform_real_distribution<float> dist(0.0f, 1.0f);
                    for (int32_t i = 0; i < len; ++i) {
                        result[static_cast<size_t>(i)] = dist(rng);
                    }
                }
                break;
            }
        }

        return result;
    }

    // =========================================================================
    // CControl Overrides
    // =========================================================================

    void draw(VSTGUI::CDrawContext* context) override {
        context->setDrawMode(VSTGUI::kAntiAliasing | VSTGUI::kNonIntegralMode);

        VSTGUI::CRect vs = getViewSize();
        VSTGUI::CRect headerRect(vs.left, vs.top, vs.right, vs.top + kHeaderHeight);

        // Keep header numSteps in sync
        header_.setNumSteps(getNumSteps());

        if (isCollapsed()) {
            header_.draw(context, headerRect);
            drawMiniaturePreview(context, vs);
        } else {
            // Draw body FIRST (base class fills entire view with bg)
            if (laneType_ == ArpLaneType::kPitch) {
                StepPatternEditor::draw(context);
                drawBipolarBars(context);
                drawBipolarGridLabels(context);
            } else if (laneType_ == ArpLaneType::kRatchet) {
                StepPatternEditor::draw(context);
                drawDiscreteBlocks(context);
            } else {
                StepPatternEditor::draw(context);
                drawBarPlaybackOverlay(context);
            }
            // Draw Euclidean linear dot overlay (081-interaction-polish US5)
            drawEuclideanLinearOverlay(context);
            // Draw trail overlay (semi-transparent accent rects for trail steps)
            drawTrailOverlay(context);
            // Draw skip X overlays on skipped steps
            drawSkipOverlay(context);
            // Draw header LAST so it's on top (not erased by base bg fill)
            header_.draw(context, headerRect);
        }

        setDirty(false);
    }

    VSTGUI::CMouseEventResult onMouseDown(
        VSTGUI::CPoint& where,
        const VSTGUI::CButtonState& buttons) override {

        VSTGUI::CRect vs = getViewSize();
        VSTGUI::CRect headerRect(vs.left, vs.top, vs.right, vs.top + kHeaderHeight);

        // Right-click in header area: open copy/paste context menu
        if (buttons.isRightButton() && headerRect.pointInside(where)) {
            if (header_.handleRightClick(where, headerRect, getFrame(), this)) {
                return VSTGUI::kMouseEventHandled;
            }
        }

        // Track collapse state before header interaction
        bool wasCollapsed = isCollapsed();

        // Delegate header interaction to ArpLaneHeader
        VSTGUI::CPoint framePoint(where);
        localToFrame(framePoint);
        if (header_.handleMouseDown(where, framePoint, headerRect, getFrame(), this)) {
            // If collapse state changed, fire the collapse callback
            if (isCollapsed() != wasCollapsed && collapseCallback_) {
                collapseCallback_();
            }
            setDirty();
            return VSTGUI::kMouseEventHandled;
        }

        // If collapsed, don't delegate to base class
        if (isCollapsed()) {
            return VSTGUI::kMouseEventHandled;
        }

        // Pitch mode: custom bipolar interaction
        if (laneType_ == ArpLaneType::kPitch) {
            return handleBipolarMouseDown(where, buttons);
        }

        // Ratchet mode: custom discrete interaction
        if (laneType_ == ArpLaneType::kRatchet) {
            return handleDiscreteMouseDown(where, buttons);
        }

        // Delegate to base class for bar interaction (velocity/gate)
        auto result = StepPatternEditor::onMouseDown(where, buttons);
        if (result == VSTGUI::kMouseEventHandled && isDragging_) {
            int step = getStepFromPoint(where);
            if (step >= 0)
                showValuePopup(step, getStepLevel(step));
        }
        return result;
    }

    VSTGUI::CMouseEventResult onMouseExited(
        VSTGUI::CPoint& /*where*/,
        const VSTGUI::CButtonState& /*buttons*/) override {
        if (auto* frame = getFrame())
            frame->setCursor(VSTGUI::kCursorDefault);
        if (header_.isButtonHovered()) {
            header_.clearHover(this);
            setDirty(true);
        }
        return VSTGUI::kMouseEventHandled;
    }

    VSTGUI::CMouseEventResult onMouseMoved(
        VSTGUI::CPoint& where,
        const VSTGUI::CButtonState& buttons) override {

        // Pitch mode: custom bipolar drag
        if (laneType_ == ArpLaneType::kPitch && isDragging_) {
            return handleBipolarMouseMoved(where, buttons);
        }

        // Ratchet mode: custom discrete drag
        if (laneType_ == ArpLaneType::kRatchet && discreteIsDragging_) {
            return handleDiscreteMouseMoved(where, buttons);
        }

        // Transform button hover: tooltip, cursor, highlight
        VSTGUI::CRect vs = getViewSize();
        VSTGUI::CRect headerRect(vs.left, vs.top, vs.right,
                                  vs.top + ArpLaneHeader::kHeight);
        bool wasHovered = header_.isButtonHovered();
        if (header_.updateHover(where, headerRect, this)) {
            if (auto* frame = getFrame())
                frame->setCursor(VSTGUI::kCursorHand);
            if (!wasHovered)
                setDirty(true);
        } else {
            if (auto* frame = getFrame())
                frame->setCursor(VSTGUI::kCursorDefault);
            if (wasHovered)
                setDirty(true);
        }

        // Delegate to base class for standard drag (velocity/gate)
        auto result = StepPatternEditor::onMouseMoved(where, buttons);
        if (isDragging_ && laneType_ != ArpLaneType::kRatchet) {
            int step = getStepFromPoint(where);
            if (step >= 0)
                updateValuePopup(step, getStepLevel(step));
        }
        return result;
    }

    VSTGUI::CMouseEventResult onMouseUp(
        VSTGUI::CPoint& where,
        const VSTGUI::CButtonState& buttons) override {

        // Ratchet mode: handle click (click = <4px movement) vs drag
        if (laneType_ == ArpLaneType::kRatchet && discreteIsDragging_) {
            float deltaY = static_cast<float>(where.y) - discreteClickStartY_;
            if (std::abs(deltaY) < 4.0f) {
                // This was a click, not a drag
                handleDiscreteClick(discreteClickStep_);
            }
            // End edit for dirty steps
            for (int i = 0; i < kMaxSteps; ++i) {
                if (dirtySteps_.test(static_cast<size_t>(i))) {
                    notifyEndEdit(i);
                }
            }
            discreteIsDragging_ = false;
            isDragging_ = false;
            dirtySteps_.reset();
            lastDragStep_ = -1;
            return VSTGUI::kMouseEventHandled;
        }

        hideValuePopup();

        return StepPatternEditor::onMouseUp(where, buttons);
    }

    VSTGUI::CMouseEventResult onMouseCancel() override {
        hideValuePopup();
        return StepPatternEditor::onMouseCancel();
    }

    bool removed(VSTGUI::CView* parent) override {
        hideValuePopup();
        return StepPatternEditor::removed(parent);
    }

    CLASS_METHODS(ArpLaneEditor, StepPatternEditor)

private:
    // =========================================================================
    // Drawing Helpers
    // =========================================================================

    void drawMiniaturePreview(VSTGUI::CDrawContext* context,
                              const VSTGUI::CRect& vs) {
        if (laneType_ == ArpLaneType::kPitch) {
            VSTGUI::CRect previewRect(
                vs.left + 80.0, vs.top + kMiniPreviewPaddingTop,
                vs.right - 4.0, vs.top + kHeaderHeight - kMiniPreviewPaddingBottom);
            drawBipolarMiniPreview(context, previewRect);
            return;
        }

        if (laneType_ == ArpLaneType::kRatchet) {
            VSTGUI::CRect previewRect(
                vs.left + 80.0, vs.top + kMiniPreviewPaddingTop,
                vs.right - 4.0, vs.top + kHeaderHeight - kMiniPreviewPaddingBottom);
            drawDiscreteMiniPreview(context, previewRect);
            return;
        }

        // Standard bar preview (velocity, gate)
        int steps = getNumSteps();
        if (steps <= 0) return;

        float previewLeft = static_cast<float>(vs.left) + 80.0f;
        float previewRight = static_cast<float>(vs.right) - 4.0f;
        float previewTop = static_cast<float>(vs.top) + kMiniPreviewPaddingTop;
        float previewBottom = static_cast<float>(vs.top) + kHeaderHeight - kMiniPreviewPaddingBottom;
        float previewWidth = previewRight - previewLeft;
        float previewHeight = previewBottom - previewTop;

        if (previewWidth <= 0.0f || previewHeight <= 0.0f) return;

        float barWidth = previewWidth / static_cast<float>(steps);

        for (int i = 0; i < steps; ++i) {
            float level = getStepLevel(i);
            if (level <= 0.0f) continue;

            VSTGUI::CColor barColor = getColorForLevel(level);
            float barLeft = previewLeft + static_cast<float>(i) * barWidth + 0.5f;
            float barRight = barLeft + barWidth - 1.0f;
            float barTop = previewTop + previewHeight * (1.0f - level);

            if (barRight <= barLeft) continue;

            VSTGUI::CRect barRect(barLeft, barTop, barRight, previewBottom);
            context->setFillColor(barColor);
            context->drawRect(barRect, VSTGUI::kDrawFilled);
        }
    }

    // =========================================================================
    // Bipolar Mode Drawing (FR-001, FR-002, FR-007, FR-008, FR-010)
    // =========================================================================

    /// Draw bipolar bars extending from center line (kPitch mode).
    /// Overlays on top of the base class draw. The base class draws standard
    /// bars from bottom, but for pitch we need bars from center. We overdraw
    /// the bar area background first, then draw bipolar bars.
    void drawBipolarBars(VSTGUI::CDrawContext* context) {
        VSTGUI::CRect barArea = getBarArea();
        float barHeight = static_cast<float>(barArea.getHeight());
        float centerY = static_cast<float>(barArea.top) + barHeight / 2.0f;

        // Overdraw bar area background to cover base class bars
        context->setFillColor(getEditorBackgroundColor());
        context->drawRect(barArea, VSTGUI::kDrawFilled);

        // Draw grid lines for bipolar mode
        context->setFrameColor(getGridColor());
        context->setLineWidth(1.0);
        context->setLineStyle(VSTGUI::kLineSolid);

        // Grid lines at 0.0, 0.25, 0.50, 0.75, 1.0 (in normalized space)
        const float gridLevels[] = {0.0f, 0.25f, 0.50f, 0.75f, 1.0f};
        for (float gLevel : gridLevels) {
            float y = static_cast<float>(barArea.top) + barHeight * (1.0f - gLevel);
            context->drawLine(
                VSTGUI::CPoint(barArea.left, y),
                VSTGUI::CPoint(barArea.right, y));
        }

        // Draw center line more prominently
        VSTGUI::CColor centerLineColor = getGridColor();
        centerLineColor.alpha = static_cast<uint8_t>(
            std::min(255, static_cast<int>(centerLineColor.alpha) + 40));
        context->setFrameColor(centerLineColor);
        context->drawLine(
            VSTGUI::CPoint(barArea.left, centerY),
            VSTGUI::CPoint(barArea.right, centerY));

        // Draw bipolar bars
        int visibleStart = 0;
        int visibleEnd = getNumSteps();
        float barAreaWidth = static_cast<float>(barArea.getWidth());
        if (visibleEnd <= 0) return;

        float stepWidth = barAreaWidth / static_cast<float>(visibleEnd);
        float padding = 1.5f;

        for (int i = visibleStart; i < visibleEnd; ++i) {
            float normalized = getStepLevel(i);
            float signedValue = (normalized - 0.5f) * 2.0f; // -1.0 to +1.0

            float barLeft = static_cast<float>(barArea.left) +
                static_cast<float>(i) * stepWidth + padding;
            float barRight = barLeft + stepWidth - 2.0f * padding;
            if (barRight <= barLeft) continue;

            if (std::abs(signedValue) < 0.001f) {
                // Zero: draw outline at center
                VSTGUI::CRect zeroRect(barLeft, centerY - 1.0f, barRight, centerY + 1.0f);
                context->setFrameColor(getSilentOutlineColor());
                context->setLineWidth(1.0);
                context->drawRect(zeroRect, VSTGUI::kDrawStroked);
                continue;
            }

            float barTop;
            float barBottom;
            if (signedValue > 0.0f) {
                barTop = centerY - (signedValue * barHeight / 2.0f);
                barBottom = centerY;
            } else {
                barTop = centerY;
                barBottom = centerY + (std::abs(signedValue) * barHeight / 2.0f);
            }

            VSTGUI::CColor barColor = getColorForLevel(std::abs(signedValue));
            context->setFillColor(barColor);
            VSTGUI::CRect bar(barLeft, barTop, barRight, barBottom);
            context->drawRect(bar, VSTGUI::kDrawFilled);
        }

        // Redraw playback indicator (was covered by overdraw)
        drawBipolarPlaybackOverlay(context);
    }

    /// Draw bipolar grid labels: "+24" at top, "0" at center, "-24" at bottom
    void drawBipolarGridLabels(VSTGUI::CDrawContext* context) {
        VSTGUI::CRect barArea = getBarArea();
        float barHeight = static_cast<float>(barArea.getHeight());
        float centerY = static_cast<float>(barArea.top) + barHeight / 2.0f;

        auto font = VSTGUI::makeOwned<VSTGUI::CFontDesc>("Arial", 9.0);
        context->setFont(font);
        context->setFontColor(getTextColor());

        // Top label: "+24"
        VSTGUI::CRect topLabelRect(
            getViewSize().left, static_cast<float>(barArea.top) - 6.0f,
            static_cast<float>(barArea.left) - 2.0f,
            static_cast<float>(barArea.top) + 6.0f);
        context->drawString(VSTGUI::UTF8String(topLabel_), topLabelRect,
                           VSTGUI::kRightText, true);

        // Center label: "0"
        VSTGUI::CRect centerLabelRect(
            getViewSize().left, centerY - 6.0f,
            static_cast<float>(barArea.left) - 2.0f,
            centerY + 6.0f);
        context->drawString(VSTGUI::UTF8String("0"), centerLabelRect,
                           VSTGUI::kRightText, true);

        // Bottom label: "-24"
        VSTGUI::CRect bottomLabelRect(
            getViewSize().left, static_cast<float>(barArea.bottom) - 6.0f,
            static_cast<float>(barArea.left) - 2.0f,
            static_cast<float>(barArea.bottom) + 6.0f);
        context->drawString(VSTGUI::UTF8String(bottomLabel_), bottomLabelRect,
                           VSTGUI::kRightText, true);
    }

    /// Draw a playback overlay in bipolar mode
    /// Draw playback overlay for standard bar lanes (VEL, GATE).
    /// Full-height semi-transparent accent column on the current step.
    /// Draw playback overlay for standard bar lanes (VEL, GATE).
    /// White lighten overlay — visible at all bar heights/colors.
    void drawBarPlaybackOverlay(VSTGUI::CDrawContext* context) {
        int step = getPlaybackStep();
        if (step < 0 || step >= getNumSteps()) return;

        VSTGUI::CRect barArea = getBarArea();
        float barAreaWidth = static_cast<float>(barArea.getWidth());
        int numSteps = getNumSteps();
        if (numSteps <= 0) return;

        float stepWidth = barAreaWidth / static_cast<float>(numSteps);
        float barLeft = static_cast<float>(barArea.left) + static_cast<float>(step) * stepWidth;
        float barRight = barLeft + stepWidth;

        // White lighten: visible on both dark bg and bright bars
        context->setFillColor(VSTGUI::CColor(255, 255, 255, 45));
        VSTGUI::CRect overlay(barLeft, barArea.top, barRight, barArea.bottom);
        context->drawRect(overlay, VSTGUI::kDrawFilled);
    }

    void drawBipolarPlaybackOverlay(VSTGUI::CDrawContext* context) {
        int step = getPlaybackStep();
        if (step < 0 || step >= getNumSteps()) return;

        VSTGUI::CRect barArea = getBarArea();
        float barAreaWidth = static_cast<float>(barArea.getWidth());
        int numSteps = getNumSteps();
        if (numSteps <= 0) return;

        float stepWidth = barAreaWidth / static_cast<float>(numSteps);
        float barLeft = static_cast<float>(barArea.left) + static_cast<float>(step) * stepWidth;
        float barRight = barLeft + stepWidth;

        context->setFillColor(VSTGUI::CColor(255, 255, 255, 45));
        VSTGUI::CRect overlay(barLeft, barArea.top, barRight, barArea.bottom);
        context->drawRect(overlay, VSTGUI::kDrawFilled);
    }

    /// Draw bipolar mini preview for collapsed pitch lane (FR-010)
    void drawBipolarMiniPreview(VSTGUI::CDrawContext* context,
                                const VSTGUI::CRect& previewRect) {
        int steps = getNumSteps();
        if (steps <= 0) return;

        float previewWidth = static_cast<float>(previewRect.getWidth());
        float previewHeight = static_cast<float>(previewRect.getHeight());
        if (previewWidth <= 0.0f || previewHeight <= 0.0f) return;

        float centerY = static_cast<float>(previewRect.top) + previewHeight / 2.0f;
        float barWidth = previewWidth / static_cast<float>(steps);

        for (int i = 0; i < steps; ++i) {
            float normalized = getStepLevel(i);
            float signedValue = (normalized - 0.5f) * 2.0f;

            if (std::abs(signedValue) < 0.001f) continue;

            float barLeft = static_cast<float>(previewRect.left) +
                static_cast<float>(i) * barWidth + 0.5f;
            float barRight = barLeft + barWidth - 1.0f;
            if (barRight <= barLeft) continue;

            float barTop;
            float barBottom;
            if (signedValue > 0.0f) {
                barTop = centerY - (signedValue * previewHeight / 2.0f);
                barBottom = centerY;
            } else {
                barTop = centerY;
                barBottom = centerY + (std::abs(signedValue) * previewHeight / 2.0f);
            }

            context->setFillColor(accentColor_);
            VSTGUI::CRect bar(barLeft, barTop, barRight, barBottom);
            context->drawRect(bar, VSTGUI::kDrawFilled);
        }
    }

    // =========================================================================
    // Bipolar Mode Interaction (FR-003, FR-004, FR-005, FR-006)
    // =========================================================================

    /// Snap a raw normalized level (0-1) to the nearest integer semitone.
    /// Returns the snapped normalized value.
    [[nodiscard]] static float snapBipolarToSemitone(float rawNormalized) {
        // Canonical formula from spec:
        // Decode: semitones = round((normalized - 0.5) * 48.0)
        // Encode: normalized = 0.5 + semitones / 48.0
        float semitones = std::round((rawNormalized - 0.5f) * 48.0f);
        semitones = std::clamp(semitones, -24.0f, 24.0f);
        return 0.5f + semitones / 48.0f;
    }

    /// Handle mouse down in kPitch mode: set step to snapped bipolar value
    VSTGUI::CMouseEventResult handleBipolarMouseDown(
        VSTGUI::CPoint& where,
        const VSTGUI::CButtonState& buttons) {

        if ((buttons & VSTGUI::kLButton) == 0)
            return VSTGUI::kMouseEventNotHandled;

        int step = getStepFromPoint(where);
        if (step < 0) return VSTGUI::kMouseEventNotHandled;

        // Start drag gesture
        isDragging_ = true;
        dirtySteps_.reset();
        preDragLevels_[0] = 0.0f; // Just to initialize (base class stores all)
        lastDragStep_ = step;

        // Get raw level from Y and snap to semitone
        float rawLevel = getLevelFromY(static_cast<float>(where.y));
        float snappedLevel = snapBipolarToSemitone(rawLevel);
        updateStepLevel(step, snappedLevel);
        showValuePopup(step, snappedLevel);

        return VSTGUI::kMouseEventHandled;
    }

    /// Handle mouse moved in kPitch mode: paint across steps with snapping
    VSTGUI::CMouseEventResult handleBipolarMouseMoved(
        VSTGUI::CPoint& where,
        [[maybe_unused]] const VSTGUI::CButtonState& buttons) {

        int step = getStepFromPoint(where);
        if (step < 0) return VSTGUI::kMouseEventHandled;

        float rawLevel = getLevelFromY(static_cast<float>(where.y));
        float snappedLevel = snapBipolarToSemitone(rawLevel);

        // Paint mode: fill steps between last and current
        if (lastDragStep_ >= 0 && step != lastDragStep_) {
            int from = std::min(lastDragStep_, step);
            int to = std::max(lastDragStep_, step);
            for (int i = from; i <= to; ++i) {
                if (i < getNumSteps()) {
                    updateStepLevel(i, snappedLevel);
                }
            }
        } else {
            updateStepLevel(step, snappedLevel);
        }

        lastDragStep_ = step;
        updateValuePopup(step, snappedLevel);
        return VSTGUI::kMouseEventHandled;
    }

    // =========================================================================
    // Value Popup Helpers
    // =========================================================================

    /// Compute the popup Y position in local coords for the given level.
    [[nodiscard]] float getPopupY(float level) const {
        VSTGUI::CRect barArea = getBarArea();
        float barHeight = static_cast<float>(barArea.getHeight());
        if (laneType_ == ArpLaneType::kPitch) {
            // Center line (zero-point for bipolar)
            return static_cast<float>(barArea.top) + barHeight / 2.0f;
        }
        // Velocity/Gate: position at the current level Y
        return static_cast<float>(barArea.top) + barHeight * (1.0f - level);
    }

    /// Show the value popup at the given step column.
    void showValuePopup(int step, float level) {
        auto* frame = getFrame();
        if (!frame || valuePopup_)
            return;

        std::string text = formatValueText(level);

        constexpr VSTGUI::CCoord kCharWidth = 7.0;
        constexpr VSTGUI::CCoord kPaddingH = 12.0;
        constexpr VSTGUI::CCoord kPopupHeight = 20.0;

        auto popupWidth = static_cast<VSTGUI::CCoord>(text.size()) * kCharWidth + kPaddingH * 2;
        popupWidth = std::max(popupWidth, 36.0);

        VSTGUI::CRect barArea = getBarArea();
        float barAreaWidth = static_cast<float>(barArea.getWidth());
        int numSteps = getNumSteps();
        if (numSteps <= 0) return;
        float stepWidth = barAreaWidth / static_cast<float>(numSteps);
        float stepCenterX = static_cast<float>(barArea.left) +
            (static_cast<float>(step) + 0.5f) * stepWidth;
        float popupY = getPopupY(level);

        VSTGUI::CPoint pos(stepCenterX, popupY);
        localToFrame(pos);

        VSTGUI::CRect popupRect(
            pos.x - popupWidth / 2.0,
            pos.y - kPopupHeight / 2.0,
            pos.x + popupWidth / 2.0,
            pos.y + kPopupHeight / 2.0);

        int32_t style = VSTGUI::CParamDisplay::kRoundRectStyle
                      | VSTGUI::CParamDisplay::kNoFrame;
        valuePopup_ = new VSTGUI::CTextLabel(popupRect, text.c_str(), nullptr, style);

        auto* font = new VSTGUI::CFontDesc("", 11);
        valuePopup_->setFont(font);
        font->forget();

        valuePopup_->setFontColor(VSTGUI::CColor(240, 240, 240));
        valuePopup_->setBackColor(VSTGUI::CColor(30, 30, 30, 220));
        valuePopup_->setRoundRectRadius(4.0);
        valuePopup_->setHoriAlign(VSTGUI::kCenterText);
        valuePopup_->setMouseEnabled(false);

        frame->addView(valuePopup_);
    }

    /// Update the value popup text and reposition to the current step column.
    void updateValuePopup(int step, float level) {
        if (!valuePopup_)
            return;

        std::string text = formatValueText(level);
        valuePopup_->setText(text.c_str());

        constexpr VSTGUI::CCoord kCharWidth = 7.0;
        constexpr VSTGUI::CCoord kPaddingH = 12.0;
        constexpr VSTGUI::CCoord kPopupHeight = 20.0;

        auto newWidth = static_cast<VSTGUI::CCoord>(text.size()) * kCharWidth + kPaddingH * 2;
        newWidth = std::max(newWidth, 36.0);

        VSTGUI::CRect barArea = getBarArea();
        float barAreaWidth = static_cast<float>(barArea.getWidth());
        int numSteps = getNumSteps();
        if (numSteps <= 0) return;
        float stepWidth = barAreaWidth / static_cast<float>(numSteps);
        float stepCenterX = static_cast<float>(barArea.left) +
            (static_cast<float>(step) + 0.5f) * stepWidth;
        float popupY = getPopupY(level);

        VSTGUI::CPoint pos(stepCenterX, popupY);
        localToFrame(pos);

        VSTGUI::CRect r(
            pos.x - newWidth / 2.0,
            pos.y - kPopupHeight / 2.0,
            pos.x + newWidth / 2.0,
            pos.y + kPopupHeight / 2.0);
        valuePopup_->setViewSize(r);
        valuePopup_->setMouseableArea(r);
        valuePopup_->invalid();
    }

    /// Remove the value popup from the frame.
    void hideValuePopup() {
        if (!valuePopup_)
            return;
        auto* frame = getFrame();
        if (frame)
            frame->removeView(valuePopup_, true);
        valuePopup_ = nullptr;
    }

    // =========================================================================
    // Discrete Mode Drawing (FR-011, FR-012, FR-016, FR-018, FR-019)
    // =========================================================================

    /// Draw stacked blocks for ratchet/discrete mode.
    /// Overlays on top of the base class draw. The base class draws standard
    /// bars from bottom, but for ratchet we need stacked blocks. We overdraw
    /// the bar area background first, then draw discrete blocks.
    void drawDiscreteBlocks(VSTGUI::CDrawContext* context) {
        VSTGUI::CRect barArea = getBarArea();
        float barHeight = static_cast<float>(barArea.getHeight());

        // Overdraw bar area background to cover base class bars
        context->setFillColor(getEditorBackgroundColor());
        context->drawRect(barArea, VSTGUI::kDrawFilled);

        // Redraw grid lines
        context->setFrameColor(getGridColor());
        context->setLineWidth(1.0);
        context->setLineStyle(VSTGUI::kLineSolid);

        // Grid lines at 25%, 50%, 75%
        const float gridLevels[] = {0.25f, 0.50f, 0.75f};
        for (float gLevel : gridLevels) {
            float y = static_cast<float>(barArea.top) + barHeight * (1.0f - gLevel);
            context->drawLine(
                VSTGUI::CPoint(barArea.left, y),
                VSTGUI::CPoint(barArea.right, y));
        }

        // Draw stacked blocks
        int numSteps = getNumSteps();
        if (numSteps <= 0) return;

        float barAreaWidth = static_cast<float>(barArea.getWidth());
        float stepWidth = barAreaWidth / static_cast<float>(numSteps);
        float blockGap = 2.0f;
        float blockHeight = (barHeight - 3.0f * blockGap) / 4.0f;

        for (int i = 0; i < numSteps; ++i) {
            int count = getDiscreteCount(i);

            float barLeft = static_cast<float>(barArea.left) +
                static_cast<float>(i) * stepWidth + kBarPadding;
            float barRight = barLeft + stepWidth - 2.0f * kBarPadding;
            if (barRight <= barLeft) continue;

            VSTGUI::CColor blockColor = getColorForLevel(
                static_cast<float>(count) / 4.0f);

            for (int b = 0; b < count; ++b) {
                float blockBottom = static_cast<float>(barArea.bottom) -
                    static_cast<float>(b) * (blockHeight + blockGap);
                float blockTop = blockBottom - blockHeight;

                VSTGUI::CRect block(barLeft, blockTop, barRight, blockBottom);
                context->setFillColor(blockColor);
                context->drawRect(block, VSTGUI::kDrawFilled);
            }
        }

        // Redraw playback indicator (was covered by overdraw)
        drawDiscretePlaybackOverlay(context);
    }

    /// Draw playback overlay for discrete mode
    void drawDiscretePlaybackOverlay(VSTGUI::CDrawContext* context) {
        int step = getPlaybackStep();
        if (step < 0 || step >= getNumSteps()) return;

        VSTGUI::CRect barArea = getBarArea();
        float barAreaWidth = static_cast<float>(barArea.getWidth());
        int numSteps = getNumSteps();
        if (numSteps <= 0) return;

        float stepWidth = barAreaWidth / static_cast<float>(numSteps);
        float barLeft = static_cast<float>(barArea.left) +
            static_cast<float>(step) * stepWidth;
        float barRight = barLeft + stepWidth;

        context->setFillColor(VSTGUI::CColor(255, 255, 255, 45));
        VSTGUI::CRect overlay(barLeft, barArea.top, barRight, barArea.bottom);
        context->drawRect(overlay, VSTGUI::kDrawFilled);
    }

    /// Draw discrete mini preview for collapsed ratchet lane (FR-019)
    void drawDiscreteMiniPreview(VSTGUI::CDrawContext* context,
                                 const VSTGUI::CRect& previewRect) {
        int steps = getNumSteps();
        if (steps <= 0) return;

        float previewWidth = static_cast<float>(previewRect.getWidth());
        float previewHeight = static_cast<float>(previewRect.getHeight());
        if (previewWidth <= 0.0f || previewHeight <= 0.0f) return;

        float barWidth = previewWidth / static_cast<float>(steps);

        for (int i = 0; i < steps; ++i) {
            int count = getDiscreteCount(i);
            float fraction = static_cast<float>(count) / 4.0f;

            float barLeft = static_cast<float>(previewRect.left) +
                static_cast<float>(i) * barWidth + 0.5f;
            float barRight = barLeft + barWidth - 1.0f;
            if (barRight <= barLeft) continue;

            float barTop = static_cast<float>(previewRect.top) +
                previewHeight * (1.0f - fraction);
            float barBottom = static_cast<float>(previewRect.bottom);

            context->setFillColor(accentColor_);
            VSTGUI::CRect bar(barLeft, barTop, barRight, barBottom);
            context->drawRect(bar, VSTGUI::kDrawFilled);
        }
    }

    // =========================================================================
    // Trail Overlay Drawing (Phase 11c - US1)
    // =========================================================================

    /// Draw semi-transparent accent-color rectangles for trail steps.
    /// Each trail step renders at its alpha level from trailAlphas_.
    /// FR-004: trail stores absolute step indices; render uses stepIndex.
    /// FR-006: skip trail rendering when collapsed (handled by caller).
    void drawTrailOverlay(VSTGUI::CDrawContext* context) {
        VSTGUI::CRect barArea = getBarArea();
        int numSteps = getNumSteps();
        if (numSteps <= 0) return;

        float barAreaWidth = static_cast<float>(barArea.getWidth());
        float stepWidth = barAreaWidth / static_cast<float>(numSteps);

        for (int t = 0; t < PlayheadTrailState::kTrailLength; ++t) {
            int32_t step = trailState_.steps[t];
            if (step < 0 || step >= numSteps) continue;

            float overlayLeft = static_cast<float>(barArea.left) +
                static_cast<float>(step) * stepWidth;
            float overlayRight = overlayLeft + stepWidth;

            VSTGUI::CColor overlayColor = accentColor_;
            overlayColor.alpha = static_cast<uint8_t>(
                std::clamp(trailAlphas_[t], 0.0f, 255.0f));
            context->setFillColor(overlayColor);
            VSTGUI::CRect overlay(overlayLeft, barArea.top, overlayRight, barArea.bottom);
            context->drawRect(overlay, VSTGUI::kDrawFilled);
        }
    }

    // =========================================================================
    // Skip X Overlay (081-interaction-polish, FR-007, FR-011)
    // =========================================================================

    void drawSkipOverlay(VSTGUI::CDrawContext* context) {
        VSTGUI::CRect barArea = getBarArea();
        int numSteps = getNumSteps();
        if (numSteps <= 0) return;

        float barAreaWidth = static_cast<float>(barArea.getWidth());
        float stepWidth = barAreaWidth / static_cast<float>(numSteps);

        // X glyph color: bright accent at 80% alpha (FR-011)
        VSTGUI::CColor xColor = brightenColor(accentColor_, 1.3f);
        xColor.alpha = 204;  // ~80%

        constexpr float kXSize = 4.0f;  // half-size of the X glyph
        constexpr float kXStroke = 1.5f;

        for (int i = 0; i < numSteps && i < 32; ++i) {
            if (!trailState_.skipped[i]) continue;

            float cellCenterX = static_cast<float>(barArea.left) +
                (static_cast<float>(i) + 0.5f) * stepWidth;
            float cellCenterY = static_cast<float>(barArea.top) +
                static_cast<float>(barArea.getHeight()) * 0.5f;

            // Draw X using two crossed lines
            context->setFrameColor(xColor);
            context->setLineWidth(kXStroke);
            context->drawLine(
                VSTGUI::CPoint(cellCenterX - kXSize, cellCenterY - kXSize),
                VSTGUI::CPoint(cellCenterX + kXSize, cellCenterY + kXSize));
            context->drawLine(
                VSTGUI::CPoint(cellCenterX + kXSize, cellCenterY - kXSize),
                VSTGUI::CPoint(cellCenterX - kXSize, cellCenterY + kXSize));
        }
    }

    // =========================================================================
    // Euclidean Linear Overlay (081-interaction-polish US5, T072)
    // =========================================================================
    // Draws small filled/outline circles above step bars when Euclidean mode
    // is enabled. Uses EuclideanPattern::generate() for hit positions.

    void drawEuclideanLinearOverlay(VSTGUI::CDrawContext* context) {
        if (!euclideanEnabled_) return;

        VSTGUI::CRect barArea = getBarArea();
        int numSteps = getNumSteps();
        if (numSteps <= 0 || euclideanSteps_ < 2) return;

        float barAreaWidth = static_cast<float>(barArea.getWidth());
        float stepWidth = barAreaWidth / static_cast<float>(numSteps);

        // Draw dots just above the bar area
        constexpr float kDotRadius = 3.0f;
        float dotCenterY = static_cast<float>(barArea.top) - kDotRadius - 1.0f;

        // Clamp to view bounds
        VSTGUI::CRect vs = getViewSize();
        float minY = static_cast<float>(vs.top) + kHeaderHeight + kDotRadius;
        dotCenterY = std::max(dotCenterY, minY);

        // Generate pattern
        uint32_t pattern = Krate::DSP::EuclideanPattern::generate(
            euclideanHits_, euclideanSteps_, euclideanRotation_);

        VSTGUI::CColor hitColor = accentColor_;
        VSTGUI::CColor restColor{80, 80, 85, 255};

        for (int i = 0; i < numSteps && i < euclideanSteps_; ++i) {
            float centerX = static_cast<float>(barArea.left) +
                (static_cast<float>(i) + 0.5f) * stepWidth;

            VSTGUI::CRect dotRect(
                static_cast<double>(centerX - kDotRadius),
                static_cast<double>(dotCenterY - kDotRadius),
                static_cast<double>(centerX + kDotRadius),
                static_cast<double>(dotCenterY + kDotRadius));

            if (Krate::DSP::EuclideanPattern::isHit(pattern, i,
                                                     euclideanSteps_)) {
                context->setFillColor(hitColor);
                context->drawEllipse(dotRect, VSTGUI::kDrawFilled);
            } else {
                context->setFrameColor(restColor);
                context->setLineWidth(1.0);
                context->drawEllipse(dotRect, VSTGUI::kDrawStroked);
            }
        }
    }

    // =========================================================================
    // Discrete Mode Interaction (FR-013, FR-014, FR-015)
    // =========================================================================

    /// Handle mouse down in kRatchet mode
    VSTGUI::CMouseEventResult handleDiscreteMouseDown(
        VSTGUI::CPoint& where,
        const VSTGUI::CButtonState& buttons) {

        if ((buttons & VSTGUI::kLButton) == 0)
            return VSTGUI::kMouseEventNotHandled;

        int step = getStepFromPoint(where);
        if (step < 0) return VSTGUI::kMouseEventNotHandled;

        // Start drag/click tracking
        discreteIsDragging_ = true;
        isDragging_ = true; // Keep base class aware
        dirtySteps_.reset();
        lastDragStep_ = step;

        // Record start position for click detection
        discreteClickStartY_ = static_cast<float>(where.y);
        discreteClickStep_ = step;
        discreteDragStartValue_ = getDiscreteCount(step);
        discreteDragAccumY_ = 0.0f;
        discreteHasEnteredDrag_ = false;

        return VSTGUI::kMouseEventHandled;
    }

    /// Handle mouse moved in kRatchet mode
    VSTGUI::CMouseEventResult handleDiscreteMouseMoved(
        VSTGUI::CPoint& where,
        [[maybe_unused]] const VSTGUI::CButtonState& buttons) {

        float deltaY = static_cast<float>(where.y) - discreteClickStartY_;

        // Check if we've entered drag mode (>= 4px threshold)
        if (!discreteHasEnteredDrag_) {
            if (std::abs(deltaY) < 4.0f) {
                return VSTGUI::kMouseEventHandled; // Still in click zone
            }
            discreteHasEnteredDrag_ = true;
        }

        // In drag mode: compute level change from total delta
        // Negative deltaY (up) = increase count, positive (down) = decrease
        int levelChange = static_cast<int>(-deltaY / 8.0f);
        int newCount = std::clamp(discreteDragStartValue_ + levelChange, 1, 4);

        int step = discreteClickStep_;
        if (step >= 0 && step < getNumSteps()) {
            float newNormalized = static_cast<float>(newCount - 1) / 3.0f;
            updateStepLevel(step, newNormalized);
        }

        return VSTGUI::kMouseEventHandled;
    }

    // =========================================================================
    // State
    // =========================================================================

    ArpLaneType laneType_ = ArpLaneType::kVelocity;
    std::string laneName_;
    VSTGUI::CColor accentColor_{208, 132, 92, 255};
    float displayMin_ = 0.0f;
    float displayMax_ = 1.0f;
    std::string topLabel_ = "1.0";
    std::string bottomLabel_ = "0.0";
    uint32_t playheadParamId_ = 0;
    float expandedHeight_ = 0.0f;
    std::function<void()> collapseCallback_;
    ArpLaneHeader header_;

    // Phase 11c callbacks and state
    TransformCallback transformCallback_;
    CopyCallback copyCallback_;
    PasteCallback pasteCallback_;
    bool pasteEnabled_ = false;
    PlayheadTrailState trailState_;
    float trailAlphas_[PlayheadTrailState::kTrailLength] = {160.0f, 100.0f, 55.0f, 25.0f};

    // Euclidean linear overlay state (081-interaction-polish US5)
    int euclideanHits_ = 0;
    int euclideanSteps_ = 8;
    int euclideanRotation_ = 0;
    bool euclideanEnabled_ = false;

    // Scale mode (084-arp-scale-mode) -- 8 = Chromatic (default)
    int scaleType_ = 8;

    // Discrete mode drag state
    bool discreteIsDragging_ = false;
    float discreteClickStartY_ = 0.0f;
    int discreteClickStep_ = -1;
    int discreteDragStartValue_ = 1;
    float discreteDragAccumY_ = 0.0f;
    bool discreteHasEnteredDrag_ = false;

    // Value popup (owned by frame when visible)
    VSTGUI::CTextLabel* valuePopup_ = nullptr;
};

// =============================================================================
// ViewCreator Registration
// =============================================================================

struct ArpLaneEditorCreator : VSTGUI::ViewCreatorAdapter {
    ArpLaneEditorCreator() {
        VSTGUI::UIViewFactory::registerViewCreator(*this);
    }

    VSTGUI::IdStringPtr getViewName() const override { return "ArpLaneEditor"; }

    VSTGUI::IdStringPtr getBaseViewName() const override {
        return "StepPatternEditor";
    }

    VSTGUI::UTF8StringPtr getDisplayName() const override {
        return "Arp Lane Editor";
    }

    VSTGUI::CView* create(
        const VSTGUI::UIAttributes& /*attributes*/,
        const VSTGUI::IUIDescription* /*description*/) const override {
        return new ArpLaneEditor(VSTGUI::CRect(0, 0, 500, 86), nullptr, -1);
    }

    bool apply(VSTGUI::CView* view, const VSTGUI::UIAttributes& attributes,
               const VSTGUI::IUIDescription* description) const override {
        auto* editor = dynamic_cast<ArpLaneEditor*>(view);
        if (!editor)
            return false;

        // Lane type
        const auto* laneTypeStr = attributes.getAttributeValue("lane-type");
        if (laneTypeStr) {
            if (*laneTypeStr == "velocity")
                editor->setLaneType(ArpLaneType::kVelocity);
            else if (*laneTypeStr == "gate")
                editor->setLaneType(ArpLaneType::kGate);
            else if (*laneTypeStr == "pitch")
                editor->setLaneType(ArpLaneType::kPitch);
            else if (*laneTypeStr == "ratchet")
                editor->setLaneType(ArpLaneType::kRatchet);
        }

        // Accent color
        VSTGUI::CColor color;
        if (VSTGUI::UIViewCreator::stringToColor(
                attributes.getAttributeValue("accent-color"), color, description))
            editor->setAccentColor(color);

        // Lane name
        const auto* nameStr = attributes.getAttributeValue("lane-name");
        if (nameStr)
            editor->setLaneName(*nameStr);

        // Step level base param ID
        const auto* baseIdStr = attributes.getAttributeValue("step-level-base-param-id");
        if (baseIdStr) {
            auto id = static_cast<uint32_t>(std::stoul(*baseIdStr));
            editor->setStepLevelBaseParamId(id);
        }

        // Length param ID
        const auto* lengthIdStr = attributes.getAttributeValue("length-param-id");
        if (lengthIdStr) {
            auto id = static_cast<uint32_t>(std::stoul(*lengthIdStr));
            editor->setLengthParamId(id);
        }

        // Playhead param ID
        const auto* playheadIdStr = attributes.getAttributeValue("playhead-param-id");
        if (playheadIdStr) {
            auto id = static_cast<uint32_t>(std::stoul(*playheadIdStr));
            editor->setPlayheadParamId(id);
        }

        return true;
    }

    bool getAttributeNames(
        VSTGUI::IViewCreator::StringList& attributeNames) const override {
        attributeNames.emplace_back("lane-type");
        attributeNames.emplace_back("accent-color");
        attributeNames.emplace_back("lane-name");
        attributeNames.emplace_back("step-level-base-param-id");
        attributeNames.emplace_back("length-param-id");
        attributeNames.emplace_back("playhead-param-id");
        return true;
    }

    AttrType getAttributeType(const std::string& attributeName) const override {
        if (attributeName == "lane-type") return kListType;
        if (attributeName == "accent-color") return kColorType;
        if (attributeName == "lane-name") return kStringType;
        if (attributeName == "step-level-base-param-id") return kStringType;
        if (attributeName == "length-param-id") return kStringType;
        if (attributeName == "playhead-param-id") return kStringType;
        return kUnknownType;
    }

    bool getPossibleListValues(const std::string& attributeName,
                               VSTGUI::IViewCreator::ConstStringPtrList& values) const override {
        if (attributeName == "lane-type") {
            static const std::string kVelocity = "velocity";
            static const std::string kGate = "gate";
            static const std::string kPitch = "pitch";
            static const std::string kRatchet = "ratchet";
            values.emplace_back(&kVelocity);
            values.emplace_back(&kGate);
            values.emplace_back(&kPitch);
            values.emplace_back(&kRatchet);
            return true;
        }
        return false;
    }

    bool getAttributeValue(VSTGUI::CView* view,
                           const std::string& attributeName,
                           std::string& stringValue,
                           const VSTGUI::IUIDescription* desc) const override {
        auto* editor = dynamic_cast<ArpLaneEditor*>(view);
        if (!editor)
            return false;

        if (attributeName == "lane-type") {
            switch (editor->getLaneType()) {
                case ArpLaneType::kVelocity: stringValue = "velocity"; return true;
                case ArpLaneType::kGate:     stringValue = "gate";     return true;
                case ArpLaneType::kPitch:    stringValue = "pitch";    return true;
                case ArpLaneType::kRatchet:  stringValue = "ratchet";  return true;
            }
            return false;
        }
        if (attributeName == "accent-color") {
            VSTGUI::UIViewCreator::colorToString(
                editor->getAccentColor(), stringValue, desc);
            return true;
        }
        if (attributeName == "lane-name") {
            stringValue = editor->getLaneName();
            return true;
        }
        return false;
    }
};

inline const ArpLaneEditorCreator gArpLaneEditorCreator;

} // namespace Krate::Plugins
