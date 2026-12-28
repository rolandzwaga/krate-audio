// Krate Demo fixture: the edit controller (plan §3.3 rows fixture_controller, "Editor", "UI thread and timer"; FR-004,
// FR-022, FR-023, FR-042, FR-043, FR-047, FR-048, FR-090, DS7). It owns the provider and the adapter, builds the
// uidesc's custom views by semantic id, and implements FixtureViewHost over them: every view mutation first passes
// FixtureUiThreadCheck::checkMutation (DS7). The tab selection is the page the views show, never a parameter (FR-004).
// The panel and the scroll container (specs/krate-demo-phase12 plan §3.15) are built here, inside the two pages; the
// uidesc does not name them.

#include "fixture_controller.h"

#include "fixture_editor.h"
#include "fixture_ids.h"
#include "fixture_overlays.h"
#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS
#include "fixture_probe_popups.h"
#endif

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/fstrdefs.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "pluginterfaces/vst/ivstunits.h"
#include "vstgui/lib/cbuttonstate.h"
#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cdrawdefs.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/controls/cslider.h"
#include "vstgui/lib/cpoint.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cscrollview.h"
#include "vstgui/lib/cviewcontainer.h"

#include <algorithm>
#include <functional>
#include <mutex>
#include <new>
#include <shared_mutex>
#include <string>
#include <utility>
#include <vector>

namespace Krate::DemoFixture {

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

// The semantic ids of the uidesc's custom views (resources/editor.uidesc, FR-004) and the page host.
constexpr std::string_view kControlsTabId = "main.controls_tab";
constexpr std::string_view kAboutTabId = "main.about_tab";
constexpr std::string_view kHeaderSectionId = "main.header_section";
constexpr std::string_view kPagesId = "fixture.pages";
constexpr std::string_view kModePopupId = "controls.mode_popup";
constexpr std::string_view kGainControlId = "controls.gain_control";
constexpr std::string_view kGainTooltipId = "controls.gain_control.tooltip";
constexpr std::string_view kTonePanelId = "controls.tone_panel";
constexpr std::string_view kScrollAreaId = "about.scroll_area";
constexpr std::string_view kNotesRegionId = "about.notes_region";
#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS
constexpr std::string_view kProbeNativePopupId = "probe.native_popup";
constexpr std::string_view kProbeGenericPopupId = "probe.generic_popup";
#endif

constexpr const char* kGainTooltipText = "Gain: the output level";
constexpr VSTGUI::CCoord kPopupRowHeight = 20.0;
#ifndef KRATE_DEMO_FIXTURE_PROBE_POPUPS   // the probe build shows the platform tooltip instead (plan §3.4)
constexpr VSTGUI::CCoord kTooltipGap = 2.0;
constexpr VSTGUI::CCoord kTooltipWidth = 180.0;
constexpr VSTGUI::CCoord kTooltipHeight = 18.0;
#endif

// The panel and the scroll container, in their page's coordinates (internal only, never on the wire). The panel lies
// below everything the uidescs put on the controls page.
constexpr VSTGUI::CCoord kPanelLeft = 20.0;
constexpr VSTGUI::CCoord kPanelTop = 160.0;
constexpr VSTGUI::CCoord kPanelWidth = 300.0;
constexpr VSTGUI::CCoord kPanelHeaderHeight = 24.0;
constexpr VSTGUI::CCoord kPanelRegionHeight = 80.0;
constexpr VSTGUI::CRect kScrollAreaRect{20.0, 20.0, 420.0, 180.0};
constexpr VSTGUI::CCoord kScrollbarWidth = 16.0;
// As wide as the area beside its scrollbar, three times as high: it scrolls vertically only.
constexpr VSTGUI::CRect kScrollContentRect{0.0, 0.0, 384.0, 480.0};
constexpr VSTGUI::CRect kAboutTextRect{10.0, 10.0, 374.0, 70.0};
constexpr VSTGUI::CRect kNotesRegionRect{10.0, 400.0, 374.0, 460.0};   // below the visible part at the start

constexpr VSTGUI::CColor kButtonIdle{42, 42, 50, 255};
constexpr VSTGUI::CColor kButtonActive{122, 140, 168, 255};
constexpr VSTGUI::CColor kButtonBorder{150, 150, 160, 255};
constexpr VSTGUI::CColor kButtonText{230, 230, 235, 255};

// The mode popup's rows: presentation only, no parameter behind them (FR-040).
std::vector<std::string> modePopupOptions() {
    return {"Clean", "Warm", "Bright"};
}

// A tab button or a popup trigger: a plugin-drawn box with its label. A left click runs onClick after the event, so a
// click that adds or removes a frame overlay never changes the frame's children inside the frame's own dispatch
// (VSTGUI's own pattern, coptionmenu.cpp:433-436); without an event in progress it runs at once. A control without a tag
// and without a value of its own: valueChanged() is the click, and the mouse handler calls it.
class FixtureButtonView final : public VSTGUI::CControl {
public:
    FixtureButtonView(std::string label, bool active, std::function<void()> onClick)
        : CControl(VSTGUI::CRect(0.0, 0.0, 0.0, 0.0), nullptr, -1), label_(std::move(label)),
          onClick_(std::move(onClick)), active_(active) {
        CControl::setDefaultValue(CControl::getValue());   // so that VSTGUI's Ctrl+click never counts as a click
    }

    void valueChanged() override {
        if (!onClick_)
            return;
        VSTGUI::CFrame* frame = getFrame();
        if (frame == nullptr || !frame->doAfterEventProcessing(onClick_))
            onClick_();
    }

    CLASS_METHODS_NOCOPY(FixtureButtonView, CControl)

    void setActive(bool active) {
        if (active == active_)
            return;
        active_ = active;
        invalid();
    }

private:
    void draw(VSTGUI::CDrawContext* context) override {
        const VSTGUI::CRect& size = getViewSize();
        context->setDrawMode(VSTGUI::kAliasing);
        context->setLineWidth(1.0);
        context->setFillColor(active_ ? kButtonActive : kButtonIdle);
        context->setFrameColor(kButtonBorder);
        context->drawRect(size, VSTGUI::kDrawFilledAndStroked);
        context->setFont(VSTGUI::kNormalFontSmall);
        context->setFontColor(kButtonText);
        context->drawString(label_.c_str(), size, VSTGUI::kCenterText);
        setDirty(false);
    }

    VSTGUI::CMouseEventResult onMouseDown(VSTGUI::CPoint& /*where*/, const VSTGUI::CButtonState& buttons) override {
        if (!buttons.isLeftButton() || !onClick_)
            return VSTGUI::kMouseEventNotHandled;
        valueChanged();
        return VSTGUI::kMouseDownEventHandledButDontNeedMovedOrUpEvents;
    }

    std::string label_;
    std::function<void()> onClick_;
    bool active_ = false;
};

// A drawn box with one line of text.
class FixtureTextView final : public VSTGUI::CView {
public:
    FixtureTextView(const VSTGUI::CRect& size, std::string text) : CView(size), text_(std::move(text)) {}

private:
    void draw(VSTGUI::CDrawContext* context) override {
        const VSTGUI::CRect& size = getViewSize();
        context->setDrawMode(VSTGUI::kAliasing);
        context->setLineWidth(1.0);
        context->setFillColor(kButtonIdle);
        context->setFrameColor(kButtonBorder);
        context->drawRect(size, VSTGUI::kDrawFilledAndStroked);
        context->setFont(VSTGUI::kNormalFontSmall);
        context->setFontColor(kButtonText);
        context->drawString(text_.c_str(), size, VSTGUI::kCenterText);
        setDirty(false);
    }

    std::string text_;
};

// controls.tone_panel: a header the user can click and, below it, the region that shows only while the panel is
// expanded. The panel is as high as what it shows. Collapsed at first (FR-060).
class FixturePanelView final : public VSTGUI::CViewContainer {
public:
    explicit FixturePanelView(std::function<void()> onHeaderClick)
        : CViewContainer(VSTGUI::CRect(kPanelLeft, kPanelTop, kPanelLeft + kPanelWidth, kPanelTop + kPanelHeaderHeight)),
          header_(new FixtureButtonView("Tone", false, std::move(onHeaderClick))),
          region_(new FixtureTextView(
              VSTGUI::CRect(0.0, kPanelHeaderHeight, kPanelWidth, kPanelHeaderHeight + kPanelRegionHeight),
              "The tone settings")) {
        CViewContainer::setTransparency(true);
        const VSTGUI::CRect headerRect(0.0, 0.0, kPanelWidth, kPanelHeaderHeight);
        header_->setViewSize(headerRect);
        header_->setMouseableArea(headerRect);
        region_->setVisible(false);
        CViewContainer::addView(header_, nullptr);   // the container owns each view from here
        CViewContainer::addView(region_, nullptr);
    }

    void setExpanded(bool expanded) {
        if (expanded == expanded_)
            return;
        expanded_ = expanded;
        invalid();   // the area it had
        header_->setActive(expanded);
        region_->setVisible(expanded);
        VSTGUI::CRect size = getViewSize();
        size.setHeight(expanded ? kPanelHeaderHeight + kPanelRegionHeight : kPanelHeaderHeight);
        setViewSize(size, true);
        setMouseableArea(size);
        invalid();   // the area it has now
    }

    [[nodiscard]] bool expanded() const noexcept { return expanded_; }
    [[nodiscard]] bool regionShown() const noexcept { return region_->isVisible(); }

private:
    FixtureButtonView* header_;   // owned by this container
    FixtureTextView* region_;     // owned by this container
    bool expanded_ = false;
};

// about.scroll_area: content three times as high as the view, and in it about.notes_region, out of view at the start
// (FR-060). CScrollView moves its children itself (cscrollview.cpp, CScrollContainer::setScrollOffset), attached to a
// window or not, so the region's view size is its place in the visible part.
class FixtureScrollArea final : public VSTGUI::CScrollView {
public:
    FixtureScrollArea()
        : CScrollView(kScrollAreaRect, kScrollContentRect, kVerticalScrollbar | kDontDrawFrame, kScrollbarWidth),
          region_(new FixtureTextView(kNotesRegionRect, "Notes: the fixture is a test tool")) {
        CScrollView::setBackgroundColor(kButtonIdle);
        // Two children: with exactly one, CScrollContainer::attached takes that child's size as the content size.
        CScrollView::addView(new FixtureTextView(kAboutTextRect, "About the Krate Demo fixture"), nullptr);
        CScrollView::addView(region_, nullptr);
    }

    void showRegion() { makeRectVisible(region_->getViewSize()); }

    [[nodiscard]] FixtureTextView* region() const noexcept { return region_; }

    [[nodiscard]] bool regionInView() const {
        const VSTGUI::CRect& region = region_->getViewSize();
        return region.top >= 0.0 && region.bottom <= getVisibleClientRect().getHeight();
    }

    // 0 = top, 1 = bottom.
    [[nodiscard]] double scrollPosition() const {
        const double range = getContainerSize().getHeight() - getVisibleClientRect().getHeight();
        return range > 0.0 ? std::clamp(getScrollOffset().y / range, 0.0, 1.0) : 0.0;
    }

private:
    FixtureTextView* region_;   // owned by the scroll view's container
};

// The page host fixture.pages: two FixtureTabPage children, the controls page and the about page, one shown at a time.
// The panel is on the first and the scroll container on the second. The uidesc's views inside fixture.pages belong to
// the controls page (FR-004), so the host adds each one there (uidescription.cpp:699-714 adds a node's children through
// the virtual addView).
class FixturePageHost final : public VSTGUI::CViewContainer {
public:
    explicit FixturePageHost(std::function<void()> onPanelClick)
        : CViewContainer(VSTGUI::CRect(0.0, 0.0, 0.0, 0.0)),
          controlsPage_(new FixtureTabPage(VSTGUI::CRect(0.0, 0.0, 0.0, 0.0))),
          aboutPage_(new FixtureTabPage(VSTGUI::CRect(0.0, 0.0, 0.0, 0.0))),
          tonePanel_(new FixturePanelView(std::move(onPanelClick))), scrollArea_(new FixtureScrollArea()) {
        controlsPage_->setTransparency(true);
        aboutPage_->setTransparency(true);
        aboutPage_->setVisible(false);
        controlsPage_->addView(tonePanel_, nullptr);
        aboutPage_->addView(scrollArea_, nullptr);
        CViewContainer::addView(controlsPage_, nullptr);   // the container owns each page from here
        CViewContainer::addView(aboutPage_, nullptr);
    }

    bool addView(VSTGUI::CView* view, VSTGUI::CView* before) override {
        return controlsPage_->addView(view, before);
    }

    void setViewSize(const VSTGUI::CRect& rect, bool redraw) override {
        CViewContainer::setViewSize(rect, redraw);
        const VSTGUI::CRect local(0.0, 0.0, rect.getWidth(), rect.getHeight());
        controlsPage_->setViewSize(local, redraw);
        aboutPage_->setViewSize(local, redraw);
    }

    void showControlsPage(bool controls) {
        controlsPage_->setVisible(controls);
        aboutPage_->setVisible(!controls);
    }

    [[nodiscard]] bool controlsPageShown() const noexcept { return controlsPage_->isVisible(); }
    [[nodiscard]] FixturePanelView* tonePanel() const noexcept { return tonePanel_; }
    [[nodiscard]] FixtureScrollArea* scrollArea() const noexcept { return scrollArea_; }

private:
    FixtureTabPage* controlsPage_;    // owned by this container
    FixtureTabPage* aboutPage_;       // owned by this container
    FixturePanelView* tonePanel_;     // owned by the controls page
    FixtureScrollArea* scrollArea_;   // owned by the about page
};

// The rectangle of `target` in frame coordinates, by walking the view tree down from `container` (whose children are
// in its own coordinates, cviewcontainer.cpp:1518-1524). The headless test frame is never attached (cframe.cpp:208-209),
// so no view there has a parent pointer (cview.cpp:446-453); the walk needs none.
bool findFrameRect(const VSTGUI::CViewContainer& container, const VSTGUI::CView& target, const VSTGUI::CPoint& origin,
                   VSTGUI::CRect& out) {
    bool found = false;
    container.forEachChild([&](VSTGUI::CView* child) {
        if (found)
            return;
        VSTGUI::CRect size = child->getViewSize();
        size.offset(origin);
        if (child == &target) {
            out = size;
            found = true;
            return;
        }
        if (const VSTGUI::CViewContainer* inner = child->asViewContainer())
            found = findFrameRect(*inner, target, size.getTopLeft(), out);
    });
    return found;
}

VSTGUI::CRect frameRectOf(const VSTGUI::CFrame& frame, const VSTGUI::CView& view) {
    VSTGUI::CRect rect;
    if (!findFrameRect(frame, view, VSTGUI::CPoint(0.0, 0.0), rect))
        rect = view.getViewSize();
    return rect;
}

// Adds an overlay to the frame, which owns it from here. A frame without a platform frame (the headless test editor,
// attached(nullptr, ...)) is never attached, so addView attaches nothing (cviewcontainer.cpp:526-530) and removeView
// never calls removed() (:596-597). The overlay is then attached to the frame by hand, as a real window would, so it
// has its frame and its removed() runs when it is taken away (the popup's close count, FR-061).
void addOverlay(VSTGUI::CFrame& frame, VSTGUI::CView* overlay) {
    frame.addView(overlay);
    if (!overlay->isAttached())
        overlay->attached(&frame);
}

void removeOverlay(VSTGUI::CFrame* frame, VSTGUI::CView* overlay) {
    if (frame == nullptr || overlay == nullptr)
        return;
    if (!frame->isAttached() && overlay->isAttached())
        overlay->removed(frame);   // the pair of addOverlay's attach by hand
    frame->removeView(overlay, true);
}

// The adapter is the provider's sink (plan §3.2: setPresentationEventSink(&adapter) in initialize), but it derives from
// IPresentationEventSink privately (presentation_controller_adapter.h:17), so neither an implicit conversion nor a
// static_cast reaches the base from here. A C-style cast is the one conversion to an inaccessible base the language
// allows ([expr.cast]/4); it yields the pointer static_cast would yield inside the adapter.
Presentation::IPresentationEventSink* presentationSinkOf(Presentation::PresentationControllerAdapter& adapter) noexcept {
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4243)   // C4243 names this conversion to a private base, which is the point (comment above)
#endif
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-cstyle-cast): the only conversion to a private base (comment above)
    return (Presentation::IPresentationEventSink*)&adapter;
#ifdef _MSC_VER
#pragma warning(pop)
#endif
}

} // namespace

FUnknown* FixtureController::createInstance(void* /*context*/) {
    return static_cast<IEditController*>(new FixtureController());
}

// UI thread (the thread that calls initialize is recorded as the UI thread, DS7).
tresult PLUGIN_API FixtureController::initialize(FUnknown* context) {
    const tresult result = EditControllerEx1::initialize(context);
    if (result != kResultOk)
        return result;

    parameters.addParameter(new RangeParameter(STR16("Gain"), kGainId, nullptr, 0.0, 1.0, 1.0, 0,
                                               ParameterInfo::kCanAutomate));
    parameters.addParameter(STR16("Bypass"), nullptr, 1, 0.0,
                            ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass, static_cast<int32>(kBypassId));

    // specs/krate-demo-phase25 FR-051. Hidden and writable on purpose, as Profundum's four (performance_params.h): the
    // host reaches them through the MIDI mapping. The wheel and the pressure are not automatable, as there.
    parameters.addParameter(STR16("Pitch Bend"), nullptr, 0, 0.5,
                            ParameterInfo::kCanAutomate | ParameterInfo::kIsHidden, static_cast<int32>(kPitchBendId));
    parameters.addParameter(STR16("Mod Wheel"), nullptr, 0, 0.0, ParameterInfo::kIsHidden,
                            static_cast<int32>(kModWheelId));
    parameters.addParameter(STR16("Sustain"), nullptr, 0, 0.0, ParameterInfo::kCanAutomate | ParameterInfo::kIsHidden,
                            static_cast<int32>(kSustainId));
    parameters.addParameter(STR16("Channel Pressure"), nullptr, 0, 0.0, ParameterInfo::kIsHidden,
                            static_cast<int32>(kChannelPressureId));
    addUnit(new Unit(STR16("Program"), kProgramUnitId));
    parameters.addParameter(new RangeParameter(STR16("Program"), kProgramId, nullptr, 0.0,
                                               static_cast<ParamValue>(kProgramStepCount), 0.0, kProgramStepCount,
                                               ParameterInfo::kIsHidden | ParameterInfo::kIsProgramChange,
                                               kProgramUnitId));

    uiThread_ = std::this_thread::get_id();
    uiCheck_.setUiThread(uiThread_);
    // The private base converts here, inside the class; make_unique could not convert it.
    provider_ = std::make_unique<FixtureProvider>(static_cast<FixtureViewHost&>(*this), uiThread_);
    adapterHolder_ = std::make_unique<FixtureAdapterHolder>(*provider_);
    adapterHolder_->adapter.setUiThread(uiThread_);
    provider_->setPresentationEventSink(presentationSinkOf(adapterHolder_->adapter));
    terminated_.store(false, std::memory_order_release);
    return kResultOk;
}

// UI thread. New requests are turned away first; the provider resolves every operation and drops its sink (FR-046);
// the receiver is released; the exclusive lock waits for every request still inside the adapter before the holder and
// then the provider are destroyed (FR-044).
tresult PLUGIN_API FixtureController::terminate() {
    terminated_.store(true, std::memory_order_release);
    if (provider_)
        provider_->shutdown();
    if (adapterHolder_)
        static_cast<void>(adapterHolder_->adapter.setPresentationEventReceiver(nullptr));
    {
        const std::scoped_lock lock(lifetimeMutex_);
        adapterHolder_.reset();
        provider_.reset();
    }
    return EditControllerEx1::terminate();
}

// The processor's component state (fixture_processor.cpp getState): gain (float), then bypass (int32), little-endian.
// A short stream changes nothing.
tresult PLUGIN_API FixtureController::setComponentState(IBStream* state) {
    if (state == nullptr)
        return kInvalidArgument;
    IBStreamer streamer(state, kLittleEndian);
    float gain = 0.0f;
    int32 bypass = 0;
    if (!streamer.readFloat(gain) || !streamer.readInt32(bypass))
        return kResultFalse;
    setParamNormalized(kGainId, std::clamp(static_cast<ParamValue>(gain), 0.0, 1.0));   // plain 0..1 = normalized
    setParamNormalized(kBypassId, bypass != 0 ? 1.0 : 0.0);
    return kResultOk;
}

tresult PLUGIN_API FixtureController::setParamNormalized(ParamID tag, ParamValue value) {
    const tresult result = EditControllerEx1::setParamNormalized(tag, value);
    if (result == kResultTrue && tag == kProgramId)
        return EditControllerEx1::setParamNormalized(kGainId, programGain(value));   // plain 0..1 = normalized
    return result;
}

tresult PLUGIN_API FixtureController::getMidiControllerAssignment(int32 busIndex, int16 channel,
                                                                  CtrlNumber midiControllerNumber, ParamID& id) {
    if (busIndex != 0 || channel < 0 || channel >= kMappedChannelCount)
        return kResultFalse;
    switch (midiControllerNumber) {
        case kCtrlModWheel:
            id = kModWheelId;
            return kResultTrue;
        case kCtrlVolume:
            id = kGainId;
            return kResultTrue;
        case kCtrlSustainOnOff:
            id = kSustainId;
            return kResultTrue;
        case kAfterTouch:
            id = kChannelPressureId;
            return kResultTrue;
        case kPitchBend:
            id = kPitchBendId;
            return kResultTrue;
        default:
            return kResultFalse;
    }
}

tresult PLUGIN_API FixtureController::getUnitByBus(MediaType type, BusDirection dir, int32 busIndex, int32 channel,
                                                   UnitID& unitId) {
    if (type != kEvent || dir != kInput || busIndex != 0 || channel < 0 || channel >= kMappedChannelCount)
        return kResultFalse;
    unitId = kProgramUnitId;
    return kResultTrue;
}

IPlugView* PLUGIN_API FixtureController::createView(FIDString name) {
    if (name != nullptr && FIDStringsEqual(name, ViewType::kEditor))
        return new FixtureEditor(this, "editor", uidescPath_.c_str());
    return nullptr;
}

// UI thread, while the editor builds its template. Every view the Presentation API names is found by its semantic id
// (the custom-view-name), never by coordinate (FR-004). A name the fixture does not build answers nullptr, and the view
// factory builds the uidesc's class. The probe triggers exist only in the probe bundle's uidesc (FR-103).
VSTGUI::CView* FixtureController::createCustomView(VSTGUI::UTF8StringPtr name,
                                                   const VSTGUI::UIAttributes& /*attributes*/,
                                                   const VSTGUI::IUIDescription* /*description*/,
                                                   VSTGUI::VST3Editor* /*editor*/) {
    if (name == nullptr)
        return nullptr;
    const std::string_view id(name);
    VSTGUI::CView* view = nullptr;
    if (id == kControlsTabId || id == kAboutTabId) {
        view = new FixtureButtonView(id == kControlsTabId ? "Controls" : "About", id == kControlsTabId,
                                     [this, tab = std::string(id)] { selectTab(tab); });
    } else if (id == kHeaderSectionId) {
        view = new VSTGUI::CView(VSTGUI::CRect(0.0, 0.0, 0.0, 0.0));   // draws nothing: only a highlight's target
    } else if (id == kPagesId) {
        auto* pages = new FixturePageHost([this] { setPanelExpanded(!readViews().panelExpanded); });
        views_[std::string(kTonePanelId)] = pages->tonePanel();
        views_[std::string(kScrollAreaId)] = pages->scrollArea();
        views_[std::string(kNotesRegionId)] = pages->scrollArea()->region();
        view = pages;
    } else if (id == kGainControlId) {
        // The uidesc's CSlider attributes (control-tag Gain) are applied after this returns, and VST3Editor binds the
        // slider to the gain parameter (vst3editor.cpp:1042-1063): the host's parameter path is its only value source.
        view = new VSTGUI::CSlider(VSTGUI::CRect(0.0, 0.0, 0.0, 0.0), nullptr, -1, 0, 0, nullptr, nullptr);
        // controls.gain_control.tooltip has no uidesc view: it is the FixtureTooltipView overlay bound to this control.
        views_[std::string(kGainTooltipId)] = view;
        view->setTooltipText(kGainTooltipText);   // the control holds the element's text (specs/krate-demo-phase17 FR-032)
    } else if (id == kModePopupId) {
        view = new FixtureButtonView("Mode", false, [this] {
            if (modePopup_ != nullptr)
                closeModePopup();
            else
                openModePopup();
        });
    }
#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS
    else if (id == kProbeNativePopupId || id == kProbeGenericPopupId) {
        view = new FixtureButtonView(id == kProbeNativePopupId ? "Native popup" : "Generic popup", false,
                                     [this, element = std::string(id)] { static_cast<void>(openProbePopup(element)); });
    }
#endif
    if (view != nullptr)
        views_[std::string(id)] = view;
    return view;
}

// UI thread. The views of this editor were built by createCustomView; a new editor starts in the FR-004 defaults
// (controls page shown, nothing open, highlighted or shown), FR-045.
void FixtureController::didOpen(VSTGUI::VST3Editor* editor) {
    editor_ = editor;
    if (provider_)
        provider_->onEditorOpened();
}

// UI thread, before the frame is destroyed. Nothing of the old editor remains: its overlays are taken out of the frame
// and the views forgotten, then the provider ends every operation still open (FR-045).
void FixtureController::willClose(VSTGUI::VST3Editor* /*editor*/) {
    removeEditorOverlays();
    views_.clear();
    editor_ = nullptr;
    if (provider_)
        provider_->onEditorClosing();
}

// Any non-audio thread. The adapter does the work (plan §3.2); the shared lock keeps it alive until it returns.
tresult PLUGIN_API FixtureController::invokePresentationOperation(const char8* operationName, const char8* request,
                                                                  int32 requestBytes, IBStream* response) {
    recordCallThread();
    if (terminated_.load(std::memory_order_acquire))
        return kNotInitialized;
    const std::shared_lock lock(lifetimeMutex_);
    if (!adapterHolder_)
        return kNotInitialized;
    return adapterHolder_->adapter.invokePresentationOperation(operationName, request, requestBytes, response);
}

// UI thread (the adapter answers kResultFalse on any other, FR-023).
tresult PLUGIN_API FixtureController::setPresentationEventReceiver(FUnknown* receiver) {
    recordCallThread();
    const std::shared_lock lock(lifetimeMutex_);
    if (!adapterHolder_)
        return kNotInitialized;
    return adapterHolder_->adapter.setPresentationEventReceiver(receiver);
}

// UI thread: the editor's timer, or a test's explicit drain (DS6). The highlights follow what the drain, or the user's
// click or wheel since the last tick, moved.
void FixtureController::onUiTick() noexcept {
    if (provider_)
        provider_->onUiTick();
    placeHighlights();
}

std::thread::id FixtureController::uiThread() const noexcept {
    return uiThread_;
}

// Any non-audio thread: the entry of each IPresentationTransport call (plan §3.5 "Per-call fields", FR-017).
void FixtureController::recordCallThread() noexcept {
    const std::size_t slot = callCount_.fetch_add(1, std::memory_order_acq_rel);
    if (slot < callThreads_.size())
        callThreads_[slot] = std::this_thread::get_id();
}

// ---------------------------------------------------------------------------------------------------------------------
// Views (UI thread)

VSTGUI::CView* FixtureController::viewOf(std::string_view elementId) const {
    const auto it = views_.find(std::string(elementId));
    return it != views_.end() ? it->second : nullptr;
}

VSTGUI::CFrame* FixtureController::editorFrame() const noexcept {
    return editor_ != nullptr ? editor_->getFrame() : nullptr;
}

void FixtureController::removeEditorOverlays() noexcept {
    closeModePopup();
    hideTooltip();
    while (!highlights_.empty()) {
        const std::string elementId = highlights_.begin()->first;
        clearHighlight(elementId);
    }
#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS
    probeNativeOpen_ = false;
    probeGenericOpen_ = false;
#endif
}

// The target's rectangle; the region's is cut to the scroll area, so its highlight never covers what is around the area
// (empty while the region is scrolled out of view).
VSTGUI::CRect FixtureController::highlightRectOf(const VSTGUI::CFrame& frame, const VSTGUI::CView& target) const {
    VSTGUI::CRect rect = frameRectOf(frame, target);
    const VSTGUI::CView* area = viewOf(kScrollAreaId);
    if (area != nullptr && &target == viewOf(kNotesRegionId))
        rect.bound(frameRectOf(frame, *area));
    return rect;
}

void FixtureController::placeHighlights() noexcept {
    const VSTGUI::CFrame* frame = editorFrame();
    if (frame == nullptr)
        return;
    for (const auto& [elementId, highlight] : highlights_) {
        const VSTGUI::CView* target = viewOf(elementId);
        if (target == nullptr)
            continue;
        const VSTGUI::CRect rect = highlightRectOf(*frame, *target);
        if (rect == highlight.view->getViewSize())
            continue;
        uiCheck_.checkMutation("FixtureController::placeHighlights");
        highlight.view->invalid();   // where it was
        highlight.view->setViewSize(rect);
        highlight.view->invalid();   // where it is now
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// FixtureViewHost (UI thread). Each mutation passes the DS7 check first.

bool FixtureController::viewsExist() const noexcept {
    return editor_ != nullptr && viewOf(kPagesId) != nullptr;
}

// FR-035: leaving the controls page closes its popup and hides its tooltip, and leaving either page clears its
// highlights, so the views never show anything of a hidden element. The two tabs and the section stay visible.
void FixtureController::selectTab(std::string_view tabId) noexcept {
    uiCheck_.checkMutation("FixtureController::selectTab");
    auto* host = dynamic_cast<FixturePageHost*>(viewOf(kPagesId));
    if (host == nullptr || (tabId != kControlsTabId && tabId != kAboutTabId))
        return;
    const bool controls = tabId == kControlsTabId;
    if (!controls) {
        closeModePopup();
        hideTooltip();
    }
    std::vector<std::string> hidden;
    for (const auto& entry : highlights_) {
        if (entry.first == kControlsTabId || entry.first == kAboutTabId || entry.first == kHeaderSectionId)
            continue;
        const bool onAboutPage = entry.first == kScrollAreaId || entry.first == kNotesRegionId;
        if (onAboutPage == controls)
            hidden.push_back(entry.first);
    }
    for (const std::string& elementId : hidden)
        clearHighlight(elementId);
    host->showControlsPage(controls);
    for (const std::string_view tab : {kControlsTabId, kAboutTabId}) {
        if (auto* button = dynamic_cast<FixtureButtonView*>(viewOf(tab)))
            button->setActive(tab == tabId);
    }
}

// FR-036: at most one popup; a second open is a no-op. The in-frame popup (DS8), below its trigger.
void FixtureController::openModePopup() noexcept {
    uiCheck_.checkMutation("FixtureController::openModePopup");
    VSTGUI::CFrame* frame = editorFrame();
    const VSTGUI::CView* trigger = viewOf(kModePopupId);
    if (modePopup_ != nullptr || frame == nullptr || trigger == nullptr)
        return;
    std::vector<std::string> options = modePopupOptions();
    const VSTGUI::CRect anchor = frameRectOf(*frame, *trigger);
    const VSTGUI::CRect rect(anchor.left, anchor.bottom, anchor.right,
                             anchor.bottom + kPopupRowHeight * static_cast<VSTGUI::CCoord>(options.size()));
    // A picked row closes the popup; the mode is presentation only (FR-040).
    // nothrow: out of memory in this noexcept function leaves the popup closed.
    modePopup_ =
        new (std::nothrow) FixtureOverlayPopup(rect, std::move(options), [this](int /*row*/) { closeModePopup(); });
    if (modePopup_ == nullptr)
        return;
    addOverlay(*frame, modePopup_);
}

void FixtureController::closeModePopup() noexcept {
    uiCheck_.checkMutation("FixtureController::closeModePopup");
    if (modePopup_ == nullptr)
        return;
    FixtureOverlayPopup* popup = modePopup_;
    modePopup_ = nullptr;
    removeOverlay(editorFrame(), popup);
}

// One overlay per element; the same style again is a no-op, another style replaces it.
void FixtureController::showHighlight(std::string_view elementId, std::string_view style) noexcept {
    uiCheck_.checkMutation("FixtureController::showHighlight");
    VSTGUI::CFrame* frame = editorFrame();
    const VSTGUI::CView* target = viewOf(elementId);
    if (frame == nullptr || target == nullptr)
        return;
    if (const auto it = highlights_.find(elementId); it != highlights_.end()) {
        if (it->second.style == style)
            return;
        FixtureHighlightOverlay* old = it->second.view;
        highlights_.erase(it);
        removeOverlay(frame, old);
    }
    auto* overlay = new (std::nothrow) FixtureHighlightOverlay(highlightRectOf(*frame, *target), std::string(style));
    if (overlay == nullptr)
        return;   // out of memory: the element is left without a highlight
    addOverlay(*frame, overlay);
    highlights_.emplace(std::string(elementId), FixtureHighlight{.style = std::string(style), .view = overlay});
}

void FixtureController::clearHighlight(std::string_view elementId) noexcept {
    uiCheck_.checkMutation("FixtureController::clearHighlight");
    const auto it = highlights_.find(elementId);
    if (it == highlights_.end())
        return;
    FixtureHighlightOverlay* overlay = it->second.view;
    highlights_.erase(it);
    removeOverlay(editorFrame(), overlay);
}

// The tooltip of controls.gain_control, below the control: the plugin-drawn FixtureTooltipView, or in the probe build
// the platform tooltip over the control's frame rectangle (plan §3.4). FR-036: a second show is a no-op.
void FixtureController::showTooltip() noexcept {
    uiCheck_.checkMutation("FixtureController::showTooltip");
    VSTGUI::CFrame* frame = editorFrame();
    const VSTGUI::CView* anchor = viewOf(kGainControlId);
    if (frame == nullptr || anchor == nullptr)
        return;
    const VSTGUI::CRect anchorRect = frameRectOf(*frame, *anchor);
#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS
    if (platformTooltipShown_)
        return;
    FixtureProbePopups::showPlatformTooltip(frame, anchorRect, kGainTooltipText);
    platformTooltipShown_ = true;
#else
    if (tooltipView_ != nullptr)
        return;
    const VSTGUI::CRect rect(anchorRect.left, anchorRect.bottom + kTooltipGap, anchorRect.left + kTooltipWidth,
                             anchorRect.bottom + kTooltipGap + kTooltipHeight);
    tooltipView_ = new (std::nothrow) FixtureTooltipView(rect, kGainTooltipText);
    if (tooltipView_ == nullptr)
        return;   // out of memory: no tooltip
    addOverlay(*frame, tooltipView_);
#endif
}

// Idempotent: with nothing shown it touches no view (FixtureTestAccess::mutateFromThisThread relies on it).
void FixtureController::hideTooltip() noexcept {
    uiCheck_.checkMutation("FixtureController::hideTooltip");
#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS
    if (platformTooltipShown_) {
        if (VSTGUI::CFrame* frame = editorFrame())
            FixtureProbePopups::hidePlatformTooltip(frame);
        platformTooltipShown_ = false;
    }
#endif
    if (tooltipView_ == nullptr)
        return;
    FixtureTooltipView* tooltip = tooltipView_;
    tooltipView_ = nullptr;
    removeOverlay(editorFrame(), tooltip);
}

// specs/krate-demo-phase12 FR-060: the panel really shows and hides its region.
void FixtureController::setPanelExpanded(bool expanded) noexcept {
    uiCheck_.checkMutation("FixtureController::setPanelExpanded");
    if (auto* panel = dynamic_cast<FixturePanelView*>(viewOf(kTonePanelId)))
        panel->setExpanded(expanded);
}

void FixtureController::scrollRegionIntoView() noexcept {
    uiCheck_.checkMutation("FixtureController::scrollRegionIntoView");
    if (auto* area = dynamic_cast<FixtureScrollArea*>(viewOf(kScrollAreaId)))
        area->showRegion();
}

void FixtureController::resetScroll() noexcept {
    uiCheck_.checkMutation("FixtureController::resetScroll");
    if (auto* area = dynamic_cast<FixtureScrollArea*>(viewOf(kScrollAreaId)))
        area->resetScrollOffset();
}

#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS
// Probe build only (plan §3.4; the standard build has neither function, FR-103). The native menu's popup() returns
// when the menu has closed (TrackPopupMenu's modal loop), so it is open only inside the call; the generic menu returns
// at once and stays open until close.
bool FixtureController::openProbePopup(std::string_view elementId) noexcept {
    uiCheck_.checkMutation("FixtureController::openProbePopup");
    VSTGUI::CFrame* frame = editorFrame();
    const VSTGUI::CView* button = viewOf(elementId);
    if (frame == nullptr || button == nullptr)
        return false;
    const VSTGUI::CRect anchor = frameRectOf(*frame, *button);   // internal only, never on the wire
    if (elementId == kProbeNativePopupId) {
        probeNativeOpen_ = true;
        const bool opened = FixtureProbePopups::openNative(frame, anchor);
        probeNativeOpen_ = false;
        return opened;
    }
    if (elementId == kProbeGenericPopupId) {
        const bool opened = FixtureProbePopups::openGeneric(frame, anchor);
        probeGenericOpen_ = opened;
        return opened;
    }
    return false;
}

// Completes at once; the menus themselves close only by the lane-W close timer (plan §3.4).
void FixtureController::closeProbePopup(std::string_view elementId) noexcept {
    uiCheck_.checkMutation("FixtureController::closeProbePopup");
    if (elementId == kProbeNativePopupId)
        probeNativeOpen_ = false;
    else if (elementId == kProbeGenericPopupId)
        probeGenericOpen_ = false;
}
#endif

// What the views show right now. Without an editor: the defaults, editorOpen false.
FixtureViewState FixtureController::readViews() const noexcept {
    FixtureViewState state;
    state.editorOpen = editor_ != nullptr;
    const auto* host = dynamic_cast<const FixturePageHost*>(viewOf(kPagesId));
    const bool controlsShown = host == nullptr || host->controlsPageShown();
    state.selectedTab = std::string(controlsShown ? kControlsTabId : kAboutTabId);
    state.controlsPageVisible = state.editorOpen && host != nullptr && controlsShown;
    state.modePopupOpen = modePopup_ != nullptr;
    state.highlighted.reserve(highlights_.size());
    for (const auto& entry : highlights_)
        state.highlighted.push_back(entry.first);
    state.tooltipShown = tooltipView_ != nullptr;
    if (const auto* slider = dynamic_cast<const VSTGUI::CControl*>(viewOf(kGainControlId)))
        state.gainSliderValue = static_cast<double>(slider->getValueNormalized());
    if (const auto* panel = dynamic_cast<const FixturePanelView*>(viewOf(kTonePanelId))) {
        state.panelExpanded = panel->expanded();
        state.panelRegionVisible = state.controlsPageVisible && panel->regionShown();
    }
    if (const auto* area = dynamic_cast<const FixtureScrollArea*>(viewOf(kScrollAreaId))) {
        state.regionInView = !controlsShown && area->regionInView();
        state.scrollVertical = area->scrollPosition();
    }
#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS
    state.tooltipShown = state.tooltipShown || platformTooltipShown_;
    state.probeNativePopupOpen = probeNativeOpen_;
    state.probeGenericPopupOpen = probeGenericOpen_;
#endif
    return state;
}

} // namespace Krate::DemoFixture
