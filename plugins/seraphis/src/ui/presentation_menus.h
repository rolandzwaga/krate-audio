#pragma once

// ==============================================================================
// Seraphis - the option menus of the Presentation API (Krate Demo Phase 13)
// ==============================================================================
// Spec: specs/krate-demo-phase13/spec.md (FR-031, FR-033, FR-042, FR-064)
// Plan: specs/krate-demo-phase13/plan.md (section 3.7, PD6, PD9)
//
// Opens and closes the editor's 14 option menus as VSTGUI's own menu drawn inside the frame, in the editor's colours. A
// pick stays the menu's ordinary edit; this class writes no parameter. The zoom menu and the SDK's right-click menu are
// not among them: they are neither reported nor closed here. UI thread only.
//
// Compiled only when KRATE_PRESENTATION_API is ON (Windows presentation builds, never a product build).
// ==============================================================================

#if KRATE_PRESENTATION_API

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/controls/ioptionmenulistener.h"
#include "vstgui/lib/optional.h"
#include "vstgui/lib/platform/common/genericoptionmenu.h"
#include "vstgui/lib/vstguibase.h"
#include "vstgui/uidescription/iuidescription.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace Seraphis {
struct PresentationTestAccess;  // tests/unit/presentation/presentation_test_access.h
}

namespace Seraphis::UI {

/// FR-042: every colour field and the font, read from the editor's description. Pure; SC-024 compares its result.
[[nodiscard]] VSTGUI::GenericOptionMenuTheme makeMenuTheme(const VSTGUI::IUIDescription& description);

enum class MenuCloseResult : std::uint8_t { NothingOpen, Closed, NotClosed };

class PresentationMenus final : public VSTGUI::OptionMenuListenerAdapter {
public:
    /// `closeOtherPopup` runs before a menu opens, by a user or by open().
    PresentationMenus(VSTGUI::CFrame& frame, std::function<void()> closeOtherPopup);
    ~PresentationMenus();  // unregisters from every menu

    void addMenu(std::size_t row, VSTGUI::COptionMenu& menu);
    /// setupGenericOptionMenu(true, &theme) with makeMenuTheme's result; no platform frame = no call.
    void installTheme(const VSTGUI::IUIDescription& description);
    [[nodiscard]] bool open(std::size_t row);  // false = popup_not_shown
    MenuCloseResult close();
    [[nodiscard]] int openRow() const noexcept;  // -1 = none
    [[nodiscard]] bool fullyDrawn() const;

private:
    friend struct ::Seraphis::PresentationTestAccess;

    struct Entry {
        std::size_t row;
        VSTGUI::SharedPointer<VSTGUI::COptionMenu> menu;
    };

    // IOptionMenuListener, for API and user opens alike.
    void onOptionMenuPrePopup(VSTGUI::COptionMenu* menu) override;
    void onOptionMenuPostPopup(VSTGUI::COptionMenu* menu) override;
    bool onOptionMenuSetPopupResult(VSTGUI::COptionMenu* menu, VSTGUI::COptionMenu* selectedMenu,
                                    std::int32_t selectedIndex) override;

    [[nodiscard]] int rowOf(const VSTGUI::COptionMenu* menu) const noexcept;  // -1 = not one of ours
    void markClosed();

    VSTGUI::CFrame* frame_;
    std::function<void()> closeOtherPopup_;
    /// The open menu's modal session. VSTGUI keeps it private, so onOptionMenuPrePopup learns it with a probe session.
    VSTGUI::Optional<VSTGUI::ModalViewSessionID> storedSession_;
    std::vector<Entry> menus_;
    int openRow_ = -1;
};

}  // namespace Seraphis::UI

#endif  // KRATE_PRESENTATION_API
