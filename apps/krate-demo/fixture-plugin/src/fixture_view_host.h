#pragma once
// Krate Demo fixture: the provider's view of the editor (tasks.md "Deviations", fixture_view_host.h). The provider
// (T090) applies every presentation change through this interface and the controller (T091) implements it over its
// views, so the two are written independently. Every method runs on the plugin's UI thread. Frozen.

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
#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS   // the probe variant only (FR-103); it may block inside popup() (plan §3.4)
    virtual bool openProbePopup(std::string_view elementId) noexcept = 0;
    virtual void closeProbePopup(std::string_view elementId) noexcept = 0;
#endif
    [[nodiscard]] virtual FixtureViewState readViews() const noexcept = 0;

protected:
    ~FixtureViewHost() = default;   // never owned through this interface
};

} // namespace Krate::DemoFixture
