// ==============================================================================
// Presentation helper - the option menus of the served editor (Krate Demo Phase 17, plan section 3.8)
// ==============================================================================

#include "presentation/helper/presentation_menus.h"

#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/platform/iplatformframe.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>

namespace Krate::Plugins::Presentation {

struct PresentationMenus::Internals {
    /// The row of `menu`; -1 = not one of ours.
    [[nodiscard]] static int rowOf(const PresentationMenus& menus, const VSTGUI::COptionMenu* menu) noexcept {
        for (const Entry& entry : menus.menus_) {
            if (entry.menu.get() == menu) {
                return static_cast<int>(entry.row);
            }
        }
        return -1;
    }

    static void markClosed(PresentationMenus& menus) {
        menus.openRow_ = -1;
        menus.storedSession_.reset();
    }
};

EditorLook makeEditorLook(const VSTGUI::IUIDescription& description, const LookNames& names) {
    VSTGUI::GenericOptionMenuTheme theme;  // a colour the editor does not have keeps VSTGUI's value
    VSTGUI::CColor color;
    if (description.getColor(std::string(names.panel).c_str(), color)) {
        theme.backgroundColor = color;
        theme.selectedTextColor = color;  // dark on the accent row
    }
    if (description.getColor(std::string(names.text).c_str(), color)) {
        theme.textColor = color;
    }
    if (description.getColor(std::string(names.accent).c_str(), color)) {
        theme.selectedBackgroundColor = color;
        theme.disabledTextColor = color;
        theme.titleTextColor = color;
        theme.separatorColor = color;
    }
    if (VSTGUI::CFontRef font = description.getFont(std::string(names.font).c_str()); font != nullptr) {
        theme.font = font;
    }
    return {.menu = theme,
            .tooltip = {.panel = theme.backgroundColor,
                        .text = theme.textColor,
                        .accent = theme.selectedBackgroundColor,
                        .font = theme.font}};
}

PresentationMenus::PresentationMenus(VSTGUI::CFrame& frame, std::function<void()> closeOtherPopup)
    : frame_(&frame), closeOtherPopup_(std::move(closeOtherPopup)) {}

// Closes nothing: the owner calls closeMenu() first. Without this listener a menu that is still open would send the
// host an edit of the unchanged value when it goes (onOptionMenuSetPopupResult).
PresentationMenus::~PresentationMenus() {
    for (const Entry& entry : menus_) {
        entry.menu->unregisterOptionMenuListener(this);
    }
}

void PresentationMenus::addMenu(std::size_t row, VSTGUI::COptionMenu& menu) {
    menus_.push_back({.row = row, .menu = VSTGUI::shared(&menu)});
    menu.registerOptionMenuListener(this);
}

void PresentationMenus::installTheme(const VSTGUI::GenericOptionMenuTheme& theme) {
    VSTGUI::IPlatformFrame* platformFrame = frame_->getPlatformFrame();
    if (platformFrame == nullptr) {
        return;
    }
    VSTGUI::GenericOptionMenuTheme installed = theme;
    // The menu's list is a transparent container, and CViewContainer::drawBackgroundRect (cviewcontainer.cpp:784) leaves
    // out a background whose colour is fully opaque: what lies behind the menu would show through it.
    installed.backgroundColor.alpha = std::min<std::uint8_t>(installed.backgroundColor.alpha, 254);
    platformFrame->setupGenericOptionMenu(true, &installed);  // copies the theme
}

bool PresentationMenus::openMenu(std::size_t row) {
    VSTGUI::SharedPointer<VSTGUI::COptionMenu> menu;
    for (const Entry& entry : menus_) {
        if (entry.row == row) {
            menu = entry.menu;
        }
    }
    // COptionMenu::popup uses the platform frame unchecked.
    if (menu == nullptr || menu->getFrame() != frame_ || frame_->getPlatformFrame() == nullptr) {
        return false;
    }

    // Held until the comparison below, so that the new modal view cannot reuse its address.
    const VSTGUI::SharedPointer<VSTGUI::CView> before(frame_->getModalView());
    if (before != nullptr && openRow_ < 0) {
        // The zoom menu or the SDK's right-click menu. If it is fading out, it has to end now: once the new session is
        // on top its own could not end any more, and an invisible modal view would stay in the frame. An open one stays
        // below.
        before->removeAllAnimations();
    }

    // The pick is the menu's ordinary edit, so the callback has nothing to do.
    menu->popup([](VSTGUI::COptionMenu* /*menu*/) {});

    // popup() returns true even when no menu was created.
    const VSTGUI::CView* after = frame_->getModalView();
    if (after == nullptr || after == before.get()) {
        Internals::markClosed(*this);
        return false;
    }
    return true;
}

MenuCloseResult PresentationMenus::closeMenu() {
    if (openRow_ < 0) {
        return MenuCloseResult::NothingOpen;  // a modal view, if any, is not one of ours: never closed here
    }
    const VSTGUI::SharedPointer<VSTGUI::CView> container(frame_->getModalView());
    if (container == nullptr) {
        Internals::markClosed(*this);
        return MenuCloseResult::NothingOpen;
    }

    // A pick or dismissal that is still fading finishes now, with its one edit: removed animations still call their
    // done function. The fade-in runs on the container's child, so otherwise this does nothing.
    container->removeAllAnimations();
    if (openRow_ < 0) {
        return MenuCloseResult::Closed;
    }

    // Refused when the stored identifier is not the topmost session's.
    if (!storedSession_ || !frame_->endModalViewSession(*storedSession_)) {
        return MenuCloseResult::NotClosed;
    }
    const bool gone = frame_->getModalView() != container.get() && openRow_ < 0;
    return gone ? MenuCloseResult::Closed : MenuCloseResult::NotClosed;
}

int PresentationMenus::openRow() const noexcept { return openRow_; }

bool PresentationMenus::fullyDrawn() const {
    if (openRow_ < 0) {
        return false;
    }
    VSTGUI::CView* modal = frame_->getModalView();
    const VSTGUI::CViewContainer* container = modal == nullptr ? nullptr : modal->asViewContainer();
    if (container == nullptr) {
        return false;
    }
    // The fade-in runs on the container's first child; a dismissal or pick fades the container itself.
    const VSTGUI::CView* menuView = container->getView(0);
    return menuView != nullptr && menuView->getAlphaValue() >= 1.0F && container->getAlphaValue() >= 1.0F;
}

void PresentationMenus::onOptionMenuPrePopup(VSTGUI::COptionMenu* menu) {
    const int row = Internals::rowOf(*this, menu);
    if (row < 0) {
        return;
    }
    // At most one popup is open, whoever opens the next one.
    closeMenu();
    if (closeOtherPopup_) {
        closeOtherPopup_();
    }

    // The menu keeps the identifier of its modal session private. CFrame numbers sessions with a counter, and the menu,
    // created right after this call, begins the next one. closeMenu() has the identifier checked when it uses it.
    storedSession_.reset();
    auto* probe = new VSTGUI::CView(VSTGUI::CRect());  // the frame takes the reference
    if (const auto session = frame_->beginModalViewSession(probe)) {
        const VSTGUI::ModalViewSessionID identifier = *session;
        frame_->endModalViewSession(identifier);
        storedSession_ = VSTGUI::makeOptional(identifier + 1);
    } else {
        probe->forget();
    }
    openRow_ = row;
}

void PresentationMenus::onOptionMenuPostPopup(VSTGUI::COptionMenu* menu) {
    if (openRow_ >= 0 && Internals::rowOf(*this, menu) == openRow_) {
        Internals::markClosed(*this);
    }
}

// True stops the menu from setting its value. A negative index is a dismissal (-1) or the end of the session (-2), for
// which COptionMenu would otherwise send the host an edit of the unchanged value.
bool PresentationMenus::onOptionMenuSetPopupResult(VSTGUI::COptionMenu* /*menu*/, VSTGUI::COptionMenu* /*selectedMenu*/,
                                                   std::int32_t selectedIndex) {
    return selectedIndex < 0;
}

}  // namespace Krate::Plugins::Presentation
