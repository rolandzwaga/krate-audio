#pragma once
// Krate Demo fixture: the edit controller (specs/krate-demo-phase3 plan §3.3 row fixture_controller, "Editor", "UI
// thread and timer"; FR-003, FR-004). It implements the one transport P3-01 chose, the shipped IPresentationTransport
// (candidate (a), FR-013, FR-106); T100 removed the evaluation's candidate interface and responder.
// It owns the provider and implements FixtureViewHost over its views. Frozen; T091 added private members only, T100
// the arrival-thread record, specs/krate-demo-phase12 T033 the panel and the scroll container (private members only),
// specs/krate-demo-phase25 T010 the MIDI mapping, the program's unit and its gain.

#include "fixture_live_objects.h"
#include "fixture_provider.h"
#include "fixture_ui_thread_check.h"
#include "fixture_view_host.h"

#include "presentation/vst3/presentation_controller_adapter.h"
#include "presentation/vst3/presentation_transport.h"

#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "vstgui/lib/crect.h"
#include "vstgui/plugin-bindings/vst3editor.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>

namespace Krate::DemoFixture {

class FixtureEditor;
class FixtureHighlightOverlay;
class FixtureOverlayPopup;
class FixtureTooltipView;

// Owns the shared PresentationControllerAdapter and counts it as the EventBridge live object, so the shared library
// holds no fixture counter (plan §3.3 row fixture_live_objects). Frozen from T050.
struct FixtureAdapterHolder {
    Krate::Plugins::Presentation::PresentationControllerAdapter adapter;
    FixtureLiveToken<FixtureLiveKind::EventBridge> live;
    explicit FixtureAdapterHolder(Krate::Plugins::Presentation::IPresentationProvider& p) noexcept : adapter(p) {}
};

class FixtureController : public Steinberg::Vst::EditControllerEx1,
                          public Steinberg::Vst::IMidiMapping,
                          public Krate::Plugins::Presentation::IPresentationTransport,
                          public VSTGUI::VST3EditorDelegate,
                          private FixtureViewHost {
public:
    static Steinberg::FUnknown* createInstance(void* context);

    // IPluginBase / IEditController
    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API terminate() override;
    Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) override;
    // A program sets Gain beside itself, as the processor does (specs/krate-demo-phase25 FR-051).
    Steinberg::tresult PLUGIN_API setParamNormalized(Steinberg::Vst::ParamID tag,
                                                     Steinberg::Vst::ParamValue value) override;
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString name) override;

    // IMidiMapping (specs/krate-demo-phase25 FR-051)
    Steinberg::tresult PLUGIN_API getMidiControllerAssignment(Steinberg::int32 busIndex, Steinberg::int16 channel,
                                                              Steinberg::Vst::CtrlNumber midiControllerNumber,
                                                              Steinberg::Vst::ParamID& id) override;

    // IUnitInfo: the unit of the program parameter, on the mapped channels (specs/krate-demo-phase25 FR-051)
    Steinberg::tresult PLUGIN_API getUnitByBus(Steinberg::Vst::MediaType type, Steinberg::Vst::BusDirection dir,
                                               Steinberg::int32 busIndex, Steinberg::int32 channel,
                                               Steinberg::Vst::UnitID& unitId) override;

    // VST3EditorDelegate
    VSTGUI::CView* createCustomView(VSTGUI::UTF8StringPtr name, const VSTGUI::UIAttributes& attributes,
                                    const VSTGUI::IUIDescription* description, VSTGUI::VST3Editor* editor) override;
    void didOpen(VSTGUI::VST3Editor* editor) override;
    void willClose(VSTGUI::VST3Editor* editor) override;

    // IPresentationTransport (the shipped interface); forwards to the adapter.
    Steinberg::tresult PLUGIN_API invokePresentationOperation(const Steinberg::char8* operationName,
                                                              const Steinberg::char8* request,
                                                              Steinberg::int32 requestBytes,
                                                              Steinberg::IBStream* response) override;
    Steinberg::tresult PLUGIN_API setPresentationEventReceiver(Steinberg::FUnknown* receiver) override;

    // UI thread: the editor's timer (or a test's explicit drain) calls it.
    void onUiTick() noexcept;
    [[nodiscard]] std::thread::id uiThread() const noexcept;

    DEFINE_INTERFACES
        DEF_INTERFACE(Krate::Plugins::Presentation::IPresentationTransport)
        DEF_INTERFACE(Steinberg::Vst::IMidiMapping)
    END_DEFINE_INTERFACES(EditControllerEx1)

    DELEGATE_REFCOUNT(EditControllerEx1)

private:
    friend struct FixtureTestAccess;   // defined only in apps/krate-demo/fixture-plugin/tests
    friend class FixtureEditor;        // T092: open() reads the provider's drain trigger (DS6)

    // FixtureViewHost (UI thread)
    [[nodiscard]] bool viewsExist() const noexcept override;
    void selectTab(std::string_view tabId) noexcept override;
    void openModePopup() noexcept override;
    void closeModePopup() noexcept override;
    void showHighlight(std::string_view elementId, std::string_view style) noexcept override;
    void clearHighlight(std::string_view elementId) noexcept override;
    void showTooltip() noexcept override;
    void hideTooltip() noexcept override;
    void setPanelExpanded(bool expanded) noexcept override;
    void scrollRegionIntoView() noexcept override;
    void resetScroll() noexcept override;
#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS   // the probe variant only (FR-103)
    bool openProbePopup(std::string_view elementId) noexcept override;
    void closeProbePopup(std::string_view elementId) noexcept override;
#endif
    [[nodiscard]] FixtureViewState readViews() const noexcept override;

    // T091 (UI thread): the views by semantic id, the overlays in the frame, and their removal on close.
    struct FixtureHighlight {
        std::string style;
        FixtureHighlightOverlay* view = nullptr;   // owned by the frame while attached
    };
    [[nodiscard]] VSTGUI::CView* viewOf(std::string_view elementId) const;
    [[nodiscard]] VSTGUI::CFrame* editorFrame() const noexcept;
    void removeEditorOverlays() noexcept;
    // Where the highlight of `target` is drawn, and the highlights moved there when a panel or a scroll moved the target.
    [[nodiscard]] VSTGUI::CRect highlightRectOf(const VSTGUI::CFrame& frame, const VSTGUI::CView& target) const;
    void placeHighlights() noexcept;

    std::thread::id uiThread_;
    std::string uidescPath_ = "editor.uidesc";
    std::unordered_map<std::string, VSTGUI::CView*> views_;   // semantic id -> view; filled in createCustomView
    VSTGUI::VST3Editor* editor_ = nullptr;
    FixtureUiThreadCheck uiCheck_;
    std::unique_ptr<FixtureProvider> provider_;
    std::unique_ptr<FixtureAdapterHolder> adapterHolder_;
    // Requests run on any non-audio thread; terminate destroys the adapter and the provider on the UI thread. A request
    // holds the shared lock while it is inside the adapter; terminate takes it exclusively before destroying them, and
    // terminated_ turns new requests away first (FR-044). Never taken on the audio thread or by onUiTick.
    std::shared_mutex lifetimeMutex_;
    std::atomic<bool> terminated_{false};
    // The overlays in the frame (UI thread); the frame owns each while it is attached.
    FixtureOverlayPopup* modePopup_ = nullptr;
    FixtureTooltipView* tooltipView_ = nullptr;
    std::map<std::string, FixtureHighlight, std::less<>> highlights_;   // element id order (readViews)
#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS   // the probe variant only (FR-103)
    bool platformTooltipShown_ = false;   // the platform tooltip (plan §3.4)
    bool probeNativeOpen_ = false;        // inside the native menu's popup()
    bool probeGenericOpen_ = false;       // the generic menu, until close (plan §3.4)
#endif
    FixtureLiveToken<FixtureLiveKind::Transport> live_;

    // The arrival thread of every IPresentationTransport call since the last read-out (plan §3.5 "Per-call fields",
    // FR-017): the counting seam KrateDemoFixture_TransportChecks reads through FixtureTestAccess::takeCallThreads.
    // A slot is written by the one call whose fetch_add claimed it; calls past the capacity are counted, not stored.
    void recordCallThread() noexcept;
    static constexpr std::size_t kMaxRecordedCalls = 256;
    std::array<std::thread::id, kMaxRecordedCalls> callThreads_{};
    std::atomic<std::size_t> callCount_{0};
};

} // namespace Krate::DemoFixture
