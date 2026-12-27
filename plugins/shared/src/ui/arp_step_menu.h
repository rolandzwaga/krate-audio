#pragma once

// ==============================================================================
// The menu a step opens in the arp lanes whose steps hold one value of a list
// ==============================================================================
// ArpConditionLane, ArpChordLane and ArpInversionLane open it on a click in a step. A plain pick edits that step.
// The pick goes to every step of the lane's length when Shift is held on the click that opens the menu, or on the
// click that picks the value (user request 2026-12-14). The plain menu names the gesture in a greyed last line,
// because VSTGUI shows no tooltip on Linux and every step edit passes through this menu.
//
// Location: plugins/shared/src/ui/arp_step_menu.h
// ==============================================================================

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/events.h"

#include <cstdint>

namespace Krate::Plugins {

inline constexpr const char* kArpStepMenuSetAllTitle = "Set all steps to:";
inline constexpr const char* kArpStepMenuSetAllHint = "Shift+click a value: set all steps";

/// Whether Shift was held on the click that picked a value in a step's menu. A menu's pick carries no modifiers, so
/// it is read two ways: on Windows and macOS the native menu has returned by the time the pick arrives and the frame
/// reports the keys held now; on Linux the frame cannot, but VSTGUI's own menu gets its clicks through the frame,
/// whose mouse observers see each one, Shift included, before the menu does.
class ArpStepMenuShiftWatch : public VSTGUI::IMouseObserver {
public:
    ArpStepMenuShiftWatch() = default;
    ~ArpStepMenuShiftWatch() noexcept override { stop(); }
    // A copied lane (CLASS_METHODS' newCopy) has no menu open: its watch starts idle, never sharing the registration.
    ArpStepMenuShiftWatch(const ArpStepMenuShiftWatch& /*other*/) : IMouseObserver() {}
    ArpStepMenuShiftWatch& operator=(const ArpStepMenuShiftWatch& other) {
        if (this != &other)
            stop();
        return *this;
    }
    ArpStepMenuShiftWatch(ArpStepMenuShiftWatch&&) = delete;
    ArpStepMenuShiftWatch& operator=(ArpStepMenuShiftWatch&&) = delete;

    /// Called as the menu opens.
    void start(VSTGUI::CFrame* frame) {
        stop();
        if (frame == nullptr)
            return;
        frame_ = frame;
        shiftOnLastClick_ = false;
        frame_->registerMouseObserver(this);
    }

    /// Called from the menu's completion callback: whether Shift was held on the pick. Stops watching.
    [[nodiscard]] bool shiftOnPick() {
        const bool shift =
            shiftOnLastClick_ || (frame_ != nullptr && frame_->getCurrentMouseButtons().isShiftSet());
        stop();
        return shift;
    }

    void onMouseEntered(VSTGUI::CView* /*view*/, VSTGUI::CFrame* /*frame*/) override {}
    void onMouseExited(VSTGUI::CView* /*view*/, VSTGUI::CFrame* /*frame*/) override {}
    void onMouseEvent(VSTGUI::MouseEvent& event, VSTGUI::CFrame* /*frame*/) override {
        if (event.type == VSTGUI::EventType::MouseDown || event.type == VSTGUI::EventType::MouseUp)
            shiftOnLastClick_ = event.modifiers.has(VSTGUI::ModifierKey::Shift);
    }

private:
    void stop() {
        if (frame_ != nullptr)
            frame_->unregisterMouseObserver(this);
        frame_ = nullptr;
    }

    VSTGUI::SharedPointer<VSTGUI::CFrame> frame_;  // kept alive while the menu is open
    bool shiftOnLastClick_ = false;
};

/// Fills a step's menu with the lane's `count` values, marking `current`. With `setAllSteps` (Shift held on the step)
/// the values follow a greyed title; without it they are followed by the greyed hint line. Returns the row of the
/// first value: the picked value is getLastResult() minus it (negative when the menu was dismissed).
inline int32_t fillArpStepMenu(VSTGUI::COptionMenu& menu, const char* const* names, int count, int current,
                               bool setAllSteps) {
    using VSTGUI::CMenuItem;
    const int32_t firstValueRow = setAllSteps ? 1 : 0;
    if (setAllSteps)
        menu.addEntry(kArpStepMenuSetAllTitle, -1, CMenuItem::kTitle | CMenuItem::kDisabled);
    for (int i = 0; i < count; ++i)
        menu.addEntry(names[i]);
    if (current >= 0 && current < count)
        menu.setCurrent(firstValueRow + current);
    if (!setAllSteps) {
        menu.addSeparator();
        menu.addEntry(kArpStepMenuSetAllHint, -1, CMenuItem::kDisabled);
    }
    return firstValueRow;
}

} // namespace Krate::Plugins
