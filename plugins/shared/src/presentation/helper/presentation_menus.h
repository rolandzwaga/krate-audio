#pragma once

// ==============================================================================
// Presentation helper - the option menus of the served editor (Krate Demo Phase 17)
// ==============================================================================
// Spec: specs/krate-demo-phase17/spec.md (FR-003, FR-010, FR-013)
// Plan: specs/krate-demo-phase17/plan.md (section 3.8)
//
// Opens and closes the editor's option menus as VSTGUI's own menu drawn inside the frame, in the editor's colours. A
// pick stays the menu's ordinary edit; this class writes no parameter. A menu that is no row of the table (a zoom menu,
// the SDK's right-click menu) is neither reported nor closed here.
//
// Thread: UI thread only.
// ==============================================================================

#include "presentation/helper/presentation_element_table.h"
#include "presentation/helper/presentation_overlays.h"
#include "presentation/helper/presentation_test_seams.h"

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

namespace Krate::Plugins::Presentation {

/// Plain data; UI thread.
struct EditorLook {
    VSTGUI::GenericOptionMenuTheme menu;
    TooltipLook tooltip;  // the same colours and font as the menus
};

/// Every colour field and the font, read from the editor's description by the names given. A colour the description
/// does not have keeps VSTGUI's value. Changes nothing; UI thread.
[[nodiscard]] EditorLook makeEditorLook(const VSTGUI::IUIDescription& description, const LookNames& names);

/// Plain data; UI thread.
enum class MenuCloseResult : std::uint8_t { NothingOpen, Closed, NotClosed };

/// UI thread.
class PresentationMenus final : public VSTGUI::OptionMenuListenerAdapter {
public:
    /// `closeOtherPopup` runs before any menu opens, by a user or by openMenu().
    PresentationMenus(VSTGUI::CFrame& frame, std::function<void()> closeOtherPopup);
    ~PresentationMenus();  // unregisters from every menu

    void addMenu(std::size_t row, VSTGUI::COptionMenu& menu);
    void installTheme(const VSTGUI::GenericOptionMenuTheme& theme);  // no platform frame = no call
    [[nodiscard]] bool openMenu(std::size_t row);                    // false = popup_not_shown
    MenuCloseResult closeMenu();
    [[nodiscard]] int openRow() const noexcept;  // -1 = none
    [[nodiscard]] bool fullyDrawn() const;

private:
    friend struct PresentationTestAccess;
    struct Internals;  // the private helpers, defined in the .cpp

    struct Entry {
        std::size_t row;
        VSTGUI::SharedPointer<VSTGUI::COptionMenu> menu;
    };

    // IOptionMenuListener, for API and user opens alike.
    void onOptionMenuPrePopup(VSTGUI::COptionMenu* menu) override;
    void onOptionMenuPostPopup(VSTGUI::COptionMenu* menu) override;
    bool onOptionMenuSetPopupResult(VSTGUI::COptionMenu* menu, VSTGUI::COptionMenu* selectedMenu,
                                    std::int32_t selectedIndex) override;

    VSTGUI::CFrame* frame_;
    std::function<void()> closeOtherPopup_;
    /// The open menu's modal session. VSTGUI keeps it private, so onOptionMenuPrePopup learns it with a probe session.
    VSTGUI::Optional<VSTGUI::ModalViewSessionID> storedSession_;
    std::vector<Entry> menus_;
    int openRow_ = -1;
};

}  // namespace Krate::Plugins::Presentation
