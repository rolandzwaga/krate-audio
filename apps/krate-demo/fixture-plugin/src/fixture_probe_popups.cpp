// Krate Demo fixture: the probe variant's popups and platform tooltip (plan §3.4, PD9; FR-062, FR-063, FR-103).
// Compiled into krate_demo_fixture_probe_core only. Every function runs on the plugin's UI thread and changes no
// parameter. The anchor and tooltip rectangles are internal and never leave the plugin. No call here synthesises an
// event: lane W closes the native menu with EndMenu() from its timer and the generic menu by closing the editor (PD9).

#include "fixture_probe_popups.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/cpoint.h"
#include "vstgui/lib/platform/iplatformframe.h"

namespace Krate::DemoFixture {

namespace {

constexpr const char* kProbeMenuEntries[] = {"Probe option 1", "Probe option 2", "Probe option 3"};

// Builds the probe menu and pops it up below the anchor in the callback form (coptionmenu.h:294). With the native
// Win32 menu, popup() runs TrackPopupMenu's modal loop and returns after the menu has closed; with the generic menu it
// returns at once and the menu stays open as a modal view of the frame. The pick is never read: the probe measures
// opening and closing only.
bool popUpProbeMenu(VSTGUI::CFrame* frame, const VSTGUI::CRect& anchor) {
    auto* menu = new VSTGUI::COptionMenu();
    for (const char* entry : kProbeMenuEntries) {
        menu->addEntry(entry);
    }
    menu->setListener(nullptr);
    const bool opened = menu->popup(frame, anchor.getBottomLeft(), [](VSTGUI::COptionMenu* /*menu*/) {});
    menu->forget();  // the frame holds the menu while it is open (as plugins/shared/src/ui/arp_lane_header.h:268)
    return opened;
}

} // namespace

bool FixtureProbePopups::openNative(VSTGUI::CFrame* frame, const VSTGUI::CRect& anchor) noexcept {
    if (frame == nullptr) {
        return false;
    }
    auto* platformFrame = frame->getPlatformFrame();
    if (platformFrame == nullptr) {
        return false;
    }
    // The generic-menu choice persists on the platform frame (win32frame.cpp:620-634), so an earlier openGeneric would
    // otherwise turn this menu generic too.
    platformFrame->setupGenericOptionMenu(false);
    return popUpProbeMenu(frame, anchor);
}

bool FixtureProbePopups::openGeneric(VSTGUI::CFrame* frame, const VSTGUI::CRect& anchor) noexcept {
    if (frame == nullptr) {
        return false;
    }
    auto* platformFrame = frame->getPlatformFrame();
    if (platformFrame == nullptr) {
        return false;
    }
    // As plugins/iterum/src/controller/controller.cpp:868-871.
    platformFrame->setupGenericOptionMenu(true);
    return popUpProbeMenu(frame, anchor);
}

void FixtureProbePopups::showPlatformTooltip(VSTGUI::CFrame* frame, const VSTGUI::CRect& rect,
                                             const char* utf8) noexcept {
    if (frame == nullptr || utf8 == nullptr) {  // Win32Frame::showTooltip copies the text into a std::string
        return;
    }
    if (auto* platformFrame = frame->getPlatformFrame()) {
        platformFrame->showTooltip(rect, utf8);
    }
}

void FixtureProbePopups::hidePlatformTooltip(VSTGUI::CFrame* frame) noexcept {
    if (frame == nullptr) {
        return;
    }
    if (auto* platformFrame = frame->getPlatformFrame()) {
        platformFrame->hideTooltip();
    }
}

} // namespace Krate::DemoFixture
