#pragma once
// Krate Demo fixture: the provider's view of the editor (tasks.md "Deviations", fixture_view_host.h). The provider
// (T090) applies every presentation change through this interface and the controller (T091) implements it over its
// views, so the two are written independently. Every method runs on the plugin's UI thread. Frozen in Phase 3; the owner
// since is specs/krate-demo-phase12 (plan §3.15), which added the panel and the scroll container.

#include <string>
#include <string_view>
#include <vector>

namespace Krate::DemoFixture {

// What the views show right now. gainSliderValue is read only by KrateDemoFixture_AutomationDuringPresentation; no
// state comparison reads it (one parameter path).
struct FixtureViewState {
    std::string selectedTab;
    bool editorOpen = false;
    bool controlsPageVisible = false;
    bool modePopupOpen = false;
    std::vector<std::string> highlighted;
    bool tooltipShown = false;
    double gainSliderValue = 0.0;
    // specs/krate-demo-phase12: controls.tone_panel, and about.notes_region inside about.scroll_area. panelRegionVisible
    // and regionInView say what is on the screen, so each is false while the element's page is hidden.
    bool panelExpanded = false;
    bool panelRegionVisible = false;
    bool regionInView = false;
    double scrollVertical = 0.0;   // 0 = top, 1 = bottom
#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS   // the probe variant only (FR-103)
    bool probeNativePopupOpen = false;
    bool probeGenericPopupOpen = false;
#endif
};

class FixtureViewHost {
public:
    [[nodiscard]] virtual bool viewsExist() const noexcept = 0;
    virtual void selectTab(std::string_view tabId) noexcept = 0;
    virtual void openModePopup() noexcept = 0;
    virtual void closeModePopup() noexcept = 0;
    virtual void showHighlight(std::string_view elementId, std::string_view style) noexcept = 0;
    virtual void clearHighlight(std::string_view elementId) noexcept = 0;
    virtual void showTooltip() noexcept = 0;
    virtual void hideTooltip() noexcept = 0;
    // specs/krate-demo-phase12 plan §3.15.
    virtual void setPanelExpanded(bool expanded) noexcept = 0;
    virtual void scrollRegionIntoView() noexcept = 0;
    virtual void resetScroll() noexcept = 0;
#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS   // the probe variant only (FR-103); it may block inside popup() (plan §3.4)
    virtual bool openProbePopup(std::string_view elementId) noexcept = 0;
    virtual void closeProbePopup(std::string_view elementId) noexcept = 0;
#endif
    [[nodiscard]] virtual FixtureViewState readViews() const noexcept = 0;

protected:
    ~FixtureViewHost() = default;   // never owned through this interface
};

} // namespace Krate::DemoFixture
