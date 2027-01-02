// =============================================================================
// PianoRollView — Pure Logic (Humble Object Pattern)
// =============================================================================
// Spec 142 (Gradus Piano-Roll Step Sequencer), Phase 6.
//
// VSTGUI-free logic for the Sequencer Note lane piano-roll view. Tests
// exercise these free functions and the StateMachine directly without
// instantiating any CView. The PianoRollView CView subclass (piano_roll_view.h)
// delegates to these helpers and only adds drawing, parameter binding, and
// VSTGUI mouse/lifecycle dispatch on top.
//
// Mirrors the humble-object pattern used by pin_flag_strip_logic.h.
// =============================================================================

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

namespace Gradus::PianoRollViewLogic {

// -----------------------------------------------------------------------------
// MIDI pitch → note name (scientific pitch notation, C4 = middle C = MIDI 60).
// Matches the grid's row labeling: MIDI 36 = "C2", 60 = "C4", 83 = "B5". Used
// by the view's hover tooltip so the user sees which note a row represents.
// -----------------------------------------------------------------------------
[[nodiscard]] inline std::string noteName(int midi) {
    static constexpr const char* kNames[12] = {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    midi = std::max(midi, 0);
    midi = std::min(midi, 127);
    const int octave = midi / 12 - 1;   // MIDI 60 → octave 4
    return std::string(kNames[midi % 12]) + std::to_string(octave);
}

// Grid constants — FR-028: exactly 4 octaves (C2..B5).
inline constexpr int kMidiLow      = 36;                                // C2
inline constexpr int kMidiHigh     = 83;                                // B5
inline constexpr int kPitchRows    = kMidiHigh - kMidiLow + 1;          // 48
inline constexpr int kMaxSteps     = 32;                                // FR-005 max length
inline constexpr int kPlayheadParamScale = 32;                          // FR-034a

// Inner-content row height. The PianoRollView lives inside a CScrollView so
// rows can be a comfortable click target without losing any pitches off the
// bottom — the user scrolls to bring more rows into view.
inline constexpr int kRowHeightPx        = 24;
inline constexpr int kInnerContentHeight = kPitchRows * kRowHeightPx;   // 1152

static_assert(kPitchRows == 48,
              "FR-028: piano roll must show exactly 48 rows (C2..B5)");

// -----------------------------------------------------------------------------
// Per-step value cache. Mirrored from VST3 parameters via IDependent::update.
// -----------------------------------------------------------------------------
struct StepData {
    std::uint8_t pitch = 60;   // 0..127 (default C4 per FR-006)
    bool         isRest = true; // FR-007 default
};

using StepArray = std::array<StepData, kMaxSteps>;

// -----------------------------------------------------------------------------
// Hover label: the note name to render inside the hovered cell — the hovered
// pitch ROW's name — whenever the cell is a valid, active hover target (mirrors
// drawHoverCell's "ghost" rule: step in [0, activeLength) and pitch in
// [kMidiLow, kMidiHigh]). Returns "" off the active grid. Applies to BOTH placed
// notes and empty/ghost cells so the user sees the note they're about to place.
// -----------------------------------------------------------------------------
[[nodiscard]] inline std::string hoveredCellNoteLabel(int hoveredStep,
                                                      int hoveredPitch,
                                                      int activeLength) {
    if (hoveredStep < 0 || hoveredStep >= activeLength ||
        hoveredStep >= kMaxSteps) {
        return {};
    }
    if (hoveredPitch < kMidiLow || hoveredPitch > kMidiHigh) return {};
    return noteName(hoveredPitch);
}

// True when the hovered cell is exactly a placed (non-rest) note — i.e. the
// cursor sits on the note's own rectangle. Used to pick the label color: dark
// text on the solid gold note vs light text on the empty/ghost cell.
[[nodiscard]] inline bool isPlacedNoteCell(const StepArray& steps,
                                           int hoveredStep,
                                           int hoveredPitch,
                                           int activeLength) {
    if (hoveredStep < 0 || hoveredStep >= activeLength ||
        hoveredStep >= kMaxSteps) {
        return false;
    }
    const StepData& s = steps[static_cast<std::size_t>(hoveredStep)];
    return !s.isRest && std::cmp_equal(s.pitch, hoveredPitch);
}

// -----------------------------------------------------------------------------
// Geometry helpers (cellRect-style hit-tests). Local coordinates: (0,0) at
// view top-left; row 0 at the TOP corresponds to MIDI 83 (B5), row 47 at the
// BOTTOM corresponds to MIDI 36 (C2). Steps go left-to-right.
// -----------------------------------------------------------------------------

// Width of a single step column (active length determines column count).
[[nodiscard]] inline float colWidth(float viewWidth, int activeLength) noexcept {
    if (activeLength <= 0) return 0.0f;
    return viewWidth / static_cast<float>(activeLength);
}

// Height of a single pitch row.
[[nodiscard]] inline float rowHeight(float viewHeight) noexcept {
    return viewHeight / static_cast<float>(kPitchRows);
}

// Map an x in [0, viewWidth) to a step index in [0, activeLength-1] or -1.
[[nodiscard]] inline int stepFromX(float x, float viewWidth, int activeLength) noexcept {
    if (viewWidth <= 0.0f || activeLength <= 0) return -1;
    if (x < 0.0f || x >= viewWidth) return -1;
    const float cw = colWidth(viewWidth, activeLength);
    if (cw <= 0.0f) return -1;
    int idx = static_cast<int>(x / cw);
    if (idx < 0) return 0;
    if (idx >= activeLength) return activeLength - 1;
    return idx;
}

// Clamp x into the active step range and return the resulting step index, or
// the nearest in-range index for negative / out-of-bounds x. Always returns a
// valid step in [0, activeLength-1] (assumes activeLength > 0). Used during
// drag to keep painting within the visible columns.
[[nodiscard]] inline int stepFromXClamped(float x, float viewWidth, int activeLength) noexcept {
    if (activeLength <= 0) return -1;
    if (viewWidth <= 0.0f) return 0;
    if (x < 0.0f) return 0;
    if (x >= viewWidth) return activeLength - 1;
    const float cw = colWidth(viewWidth, activeLength);
    if (cw <= 0.0f) return 0;
    int idx = static_cast<int>(x / cw);
    if (idx < 0) return 0;
    if (idx >= activeLength) return activeLength - 1;
    return idx;
}

// Map a y in [0, viewHeight) to a MIDI pitch in [kMidiLow, kMidiHigh] or -1.
// y=0 corresponds to the top row (MIDI 83 / B5); y=viewHeight-1 corresponds to
// the bottom row (MIDI 36 / C2).
[[nodiscard]] inline int pitchFromY(float y, float viewHeight) noexcept {
    if (viewHeight <= 0.0f) return -1;
    if (y < 0.0f || y >= viewHeight) return -1;
    const float rh = rowHeight(viewHeight);
    if (rh <= 0.0f) return -1;
    int row = static_cast<int>(y / rh);
    row = std::max(row, 0);
    if (row >= kPitchRows) row = kPitchRows - 1;
    return kMidiHigh - row;
}

// Convert a normalized playhead param value (0..1) into a step index in
// [0, activeLength-1] (FR-034a). Returns -1 if activeLength <= 0.
[[nodiscard]] inline int playheadStepFromParam(double normalizedValue, int activeLength) noexcept {
    if (activeLength <= 0) return -1;
    double clamped = std::clamp(normalizedValue, 0.0, 1.0);
    int step = static_cast<int>(clamped * static_cast<double>(kPlayheadParamScale));
    if (step < 0) return 0;
    if (step >= activeLength) return activeLength - 1;
    return step;
}

// -----------------------------------------------------------------------------
// Single-click resolution per FR-030.
// Inputs are the step's current state and the row the user clicked.
// Returns the new (pitch, isRest) to write.
// -----------------------------------------------------------------------------
struct EditResult {
    int  pitch  = 60;
    bool isRest = false;
};

[[nodiscard]] inline EditResult resolveSingleClick(StepData current, int clickedPitch) noexcept {
    // Click on a resting step → place note at clicked row (FR-030).
    if (current.isRest) {
        return EditResult{ .pitch = clickedPitch, .isRest = false };
    }
    // Same-pitch click → toggle to rest (FR-030).
    if (std::cmp_equal(current.pitch, clickedPitch)) {
        return EditResult{ .pitch = static_cast<int>(current.pitch), .isRest = true };
    }
    // Different-pitch click → silent replace (FR-030).
    return EditResult{ .pitch = clickedPitch, .isRest = false };
}

// -----------------------------------------------------------------------------
// Mouse state machine per data-model.md Entity 5.
// Pure: holds drag state and decides what edits to emit. The view wraps this
// and applies the edits via editParamWithNotify.
// -----------------------------------------------------------------------------
class MouseStateMachine {
public:
    enum class State : std::uint8_t { kIdle, kDragging };

    struct PendingEdit {
        bool valid  = false;
        int  step   = -1;
        int  pitch  = 60;
        bool isRest = false;
    };

    [[nodiscard]] State state() const noexcept { return state_; }
    [[nodiscard]] int   lastPaintedStep() const noexcept { return lastPaintedStep_; }
    [[nodiscard]] int   dragPitch() const noexcept { return dragPitch_; }
    [[nodiscard]] int   dragStartStep() const noexcept { return dragStartStep_; }

    /// The edit that paints the column where the drag started. It is due together with the first edit of
    /// onMouseMovedDragging(), so ask before that call; afterwards, and outside a drag, it is not valid.
    [[nodiscard]] PendingEdit pendingStartEdit() const noexcept {
        if (state_ != State::kDragging || lastPaintedStep_ != -1 || dragStartStep_ < 0) return PendingEdit{};
        return PendingEdit{ .valid = true, .step = dragStartStep_, .pitch = dragPitch_, .isRest = false };
    }

    // Reset to IDLE (used by removed()/dtor in defensive paths).
    void reset() noexcept {
        state_ = State::kIdle;
        dragPitch_ = 60;
        dragStartStep_ = -1;
        lastPaintedStep_ = -1;
    }

    // ---- LEFT button down ----
    // Captures the lock-to-start pitch and step (FR-031). Returns no edit yet;
    // edits happen on mouseMoved (drag paint) or on mouseUp (single click).
    void onLeftMouseDown(int clickedStep, int clickedPitch) noexcept {
        state_ = State::kDragging;
        dragStartStep_ = clickedStep;
        dragPitch_ = clickedPitch;
        lastPaintedStep_ = -1;
    }

    // ---- RIGHT button down ----
    // Per FR-032: set rest on the clicked step. Idempotent (right-click on
    // existing rest is a no-op edit but still returns a valid edit; the
    // controller path collapses it via Parameter::setNormalized noop).
    // Does NOT enter drag mode. Returns an edit when step is in range.
    [[nodiscard]] static PendingEdit onRightMouseDown(int clickedStep, StepData current) noexcept {
        if (clickedStep < 0) return PendingEdit{};
        // Preserve the step's current pitch; only force rest=true.
        return PendingEdit{
            .valid = true,
            .step = clickedStep,
            .pitch = static_cast<int>(current.pitch),
            .isRest = true
        };
    }

    // ---- LEFT mouse moved while dragging ----
    // Per FR-031: paint locked pitch into the column under the cursor,
    // skipping the drag-start step (a click resolves it on mouseUp, a drag
    // paints it through pendingStartEdit()) and any already-painted step. Drag
    // NEVER toggles to rest. Returns a valid edit if a new column should be
    // painted.
    [[nodiscard]] PendingEdit onMouseMovedDragging(int stepUnderCursor) noexcept {
        if (state_ != State::kDragging) return PendingEdit{};
        if (stepUnderCursor < 0) return PendingEdit{};
        if (stepUnderCursor == dragStartStep_) return PendingEdit{};
        if (stepUnderCursor == lastPaintedStep_) return PendingEdit{};
        lastPaintedStep_ = stepUnderCursor;
        return PendingEdit{ .valid = true, .step = stepUnderCursor, .pitch = dragPitch_, /*isRest=*/.isRest = false };
    }

    // ---- LEFT mouse up ----
    // If no painting occurred during the drag (lastPaintedStep == -1), this
    // was an isolated single click: resolve per FR-030 using the cached
    // start-step's current state. Returns the edit and transitions to IDLE.
    [[nodiscard]] PendingEdit onLeftMouseUp(StepData currentAtStart) noexcept {
        PendingEdit edit{};
        if (state_ == State::kDragging && lastPaintedStep_ == -1 && dragStartStep_ >= 0) {
            auto r = resolveSingleClick(currentAtStart, dragPitch_);
            edit = PendingEdit{ .valid = true, .step = dragStartStep_, .pitch = r.pitch, .isRest = r.isRest };
        }
        state_ = State::kIdle;
        dragStartStep_ = -1;
        lastPaintedStep_ = -1;
        return edit;
    }

private:
    State state_           = State::kIdle;
    int   dragPitch_       = 60;
    int   dragStartStep_   = -1;
    int   lastPaintedStep_ = -1;
};

// -----------------------------------------------------------------------------
// Length clamping for the active-area helper used by the view.
// -----------------------------------------------------------------------------
[[nodiscard]] inline int clampActiveLength(int length) noexcept {
    if (length < 1) return 1;
    if (length > kMaxSteps) return kMaxSteps;
    return length;
}

// -----------------------------------------------------------------------------
// Hover tracking. Pure function: given a mouse position and previous hover
// state, compute the new hovered (step, pitch) and whether it changed. Used by
// the view to decide when to call invalid() on hover updates.
//
// Returns step==-1 or pitch==-1 when the mouse is off-grid; the view treats
// either as "no hover" and clears any highlight.
// -----------------------------------------------------------------------------
struct HoverResult {
    int  step    = -1;
    int  pitch   = -1;
    bool changed = false;
};

[[nodiscard]] inline HoverResult computeHover(float x, float y,
                                              float viewWidth, float viewHeight,
                                              int activeLength,
                                              int prevStep, int prevPitch) noexcept {
    const int s = stepFromX(x, viewWidth, activeLength);
    const int p = pitchFromY(y, viewHeight);
    const bool ch = (s != prevStep) || (p != prevPitch);
    return HoverResult{ .step = s, .pitch = p, .changed = ch };
}

} // namespace Gradus::PianoRollViewLogic
