// Krate Demo fixture tests: what the conformance cases share (specs/krate-demo-phase17 plan §3.14, §3.15, §7.2; tasks.md
// T091). What the views show is read from the live frame and from FixtureTestAccess::views, never from the provider that
// the probe tests.

#include "fixture_conformance_support.h"

#include "fixture_frame_list.h"
#include "fixture_ids.h"
#include "fixture_overlays.h"

#include "editor_lifecycle_harness.h"

#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/eventlist.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/hosting/processdata.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/cpoint.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/plugin-bindings/vst3editor.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <thread>

namespace Krate::DemoFixture::Test {

using namespace Steinberg;

namespace {

namespace Wire = Presentation::Wire;

using Presentation::ActionType;
using Presentation::ElementState;
using Presentation::EventType;
using Presentation::OperationId;
using Presentation::PresentationEvent;
using Presentation::PresentationOperation;
using TestSupport::FrameListEntry;
using TestSupport::ShownRect;

constexpr std::string_view kControlsTab = "main.controls_tab";
constexpr std::string_view kAboutTab = "main.about_tab";
constexpr std::string_view kHeaderSection = "main.header_section";
constexpr std::string_view kModePopup = "controls.mode_popup";
constexpr std::string_view kGainControl = "controls.gain_control";
constexpr std::string_view kGainTooltip = "controls.gain_control.tooltip";
constexpr std::string_view kTonePanel = "controls.tone_panel";
constexpr std::string_view kScrollArea = "about.scroll_area";
constexpr std::string_view kNotesRegion = "about.notes_region";

// Written by hand: the fixture's one tooltip text and its default highlight style. The probe compares what readViews says
// with the state only while no other style is asked for.
constexpr std::string_view kGainTooltipText = "Gain: the output level";
constexpr std::string_view kHighlightStyle = "demo_focus";

// ------------------------------------------------------------------------------
// The host's side: edits and audio
// ------------------------------------------------------------------------------

class ConformanceEditCounter final : public Vst::IComponentHandler {
public:
    ConformanceEditCounter() = default;
    ConformanceEditCounter(const ConformanceEditCounter&) = delete;
    ConformanceEditCounter& operator=(const ConformanceEditCounter&) = delete;

    tresult PLUGIN_API queryInterface(const TUID iid, void** obj) override {
        if (obj == nullptr)
            return kInvalidArgument;
        if (FUnknownPrivate::iidEqual(iid, FUnknown::iid) ||
            FUnknownPrivate::iidEqual(iid, Vst::IComponentHandler::iid)) {
            addRef();
            *obj = static_cast<Vst::IComponentHandler*>(this);
            return kResultOk;
        }
        *obj = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return ++references_; }
    uint32 PLUGIN_API release() override {
        const uint32 remaining = --references_;
        if (remaining == 0)
            delete this;
        return remaining;
    }

    tresult PLUGIN_API beginEdit(Vst::ParamID /*id*/) override { return count(); }
    tresult PLUGIN_API performEdit(Vst::ParamID /*id*/, Vst::ParamValue /*value*/) override { return count(); }
    tresult PLUGIN_API endEdit(Vst::ParamID /*id*/) override { return count(); }
    tresult PLUGIN_API restartComponent(int32 /*flags*/) override { return kResultOk; }

    [[nodiscard]] std::size_t edits() const { return edits_.load(); }

private:
    ~ConformanceEditCounter() = default;   // destroyed by release() only

    tresult count() {
        ++edits_;
        return kResultOk;
    }

    std::atomic<uint32> references_{1};
    std::atomic<std::size_t> edits_{0};
};

// Runs process() with a repeated note and a gain that moves in every block. Built and destroyed on the UI thread;
// processBlock() runs on the audio thread and allocates nothing.
class ConformanceAudio {
public:
    explicit ConformanceAudio(FixtureProcessor& processor) : processor_(processor), changes_(1) {
        Vst::ProcessSetup setup{.processMode = Vst::kRealtime,
                                .symbolicSampleSize = Vst::kSample32,
                                .maxSamplesPerBlock = kBlockSamples,
                                .sampleRate = 48000.0};
        REQUIRE(processor_.setupProcessing(setup) == kResultOk);
        REQUIRE(data_.prepare(processor_, kBlockSamples, Vst::kSample32));
        REQUIRE(processor_.setActive(1) == kResultOk);
        data_.processMode = Vst::kRealtime;
        data_.numSamples = kBlockSamples;
        data_.inputParameterChanges = &changes_;
        data_.inputEvents = &events_;
        static_cast<void>(processor_.setProcessing(1));   // AudioEffect answers kNotImplemented; not a precondition
    }
    ~ConformanceAudio() {
        static_cast<void>(processor_.setProcessing(0));
        static_cast<void>(processor_.setActive(0));
    }
    ConformanceAudio(const ConformanceAudio&) = delete;
    ConformanceAudio& operator=(const ConformanceAudio&) = delete;

    void processBlock() {
        const std::uint64_t place = block_ % kBlocksPerNote;
        if (place == 0)
            addNote(Vst::Event::kNoteOnEvent);
        else if (place == kBlocksHeld)
            addNote(Vst::Event::kNoteOffEvent);

        const Vst::ParamValue gain = static_cast<double>(block_ % 63 + 1) / 64.0;   // never 0 and never the default 1
        int32 index = 0;
        if (Vst::IParamValueQueue* queue = changes_.addParameterData(kGainId, index); queue != nullptr)
            static_cast<void>(queue->addPoint(0, gain, index));
        render();
        gain_.store(gain, std::memory_order_relaxed);
        gainMoved_.store(true, std::memory_order_release);
        ++block_;
    }

    // No thread may be in processBlock() any more.
    void endNotes() {
        if (noteHeld_)
            addNote(Vst::Event::kNoteOffEvent);
        render();
    }

    // The gain of the last block, once.
    [[nodiscard]] std::optional<Vst::ParamValue> takeGain() {
        if (!gainMoved_.exchange(false, std::memory_order_acquire))
            return std::nullopt;
        return gain_.load(std::memory_order_relaxed);
    }

    [[nodiscard]] bool failed() const { return failed_.load(); }

private:
    static constexpr int32 kBlockSamples = 128;
    static constexpr std::uint64_t kBlocksPerNote = 64;
    static constexpr std::uint64_t kBlocksHeld = 48;

    void addNote(uint16 type) {
        Vst::Event event{};
        event.type = type;
        if (type == Vst::Event::kNoteOnEvent) {
            event.noteOn.pitch = 60;
            event.noteOn.velocity = 0.8f;
            event.noteOn.noteId = -1;
        } else {
            event.noteOff.pitch = 60;
            event.noteOff.noteId = -1;
        }
        noteHeld_ = type == Vst::Event::kNoteOnEvent;
        static_cast<void>(events_.addEvent(event));
    }

    void render() {
        if (processor_.process(data_) != kResultOk)
            failed_.store(true);
        events_.clear();
        changes_.clearQueue();
    }

    FixtureProcessor& processor_;
    Vst::HostProcessData data_;
    Vst::ParameterChanges changes_;
    Vst::EventList events_;
    std::uint64_t block_ = 0;
    bool noteHeld_ = false;
    std::atomic<Vst::ParamValue> gain_{0.0};
    std::atomic<bool> gainMoved_{false};
    std::atomic<bool> failed_{false};
};

// ------------------------------------------------------------------------------
// The live frame
// ------------------------------------------------------------------------------

struct FoundView {
    VSTGUI::CView* view = nullptr;
    VSTGUI::CRect shown;   // in the frame's coordinates, cut to every container around it; empty when nothing shows
};

// Down from `container`, whose children are in its own coordinates: a headless frame is never attached, so its views
// have no parent to ask. Hidden views are left out with everything in them.
std::optional<FoundView> findShownView(const VSTGUI::CViewContainer& container, const VSTGUI::CPoint& origin,
                                       const VSTGUI::CRect& clip,
                                       const std::function<bool(const VSTGUI::CView&)>& isIt) {
    std::optional<FoundView> found;
    container.forEachChild([&](VSTGUI::CView* child) {
        if (found.has_value() || !child->isVisible())
            return;
        VSTGUI::CRect place = child->getViewSize();
        place.offset(origin);
        VSTGUI::CRect shown = place;
        shown.bound(clip);
        if (isIt(*child))
            found = FoundView{.view = child, .shown = shown};
        else if (const VSTGUI::CViewContainer* inner = child->asViewContainer(); inner != nullptr)
            found = findShownView(*inner, place.getTopLeft(), shown, isIt);
    });
    return found;
}

// ------------------------------------------------------------------------------
// Behind the hooks
// ------------------------------------------------------------------------------

class ConformanceHost {
public:
    explicit ConformanceHost(FixtureSession& session) : session_(session) { prepareController(); }
    ~ConformanceHost() {
        closeEditor();
        FixtureLockProbe::clear();
    }
    ConformanceHost(const ConformanceHost&) = delete;
    ConformanceHost& operator=(const ConformanceHost&) = delete;

    // ---- The editor ----

    bool openEditor() {
        if (editor_)
            return true;
        TestSupport::ensureVstguiInitialized();
        IPtr<IPlugView> view = owned(session_.controller().createView(Vst::ViewType::kEditor));
        if (!view || view->attached(nullptr, TestSupport::nativePlatformType()) != kResultTrue)
            return false;
        editor_ = view;
        return true;
    }

    void closeEditor() {
        if (!editor_)
            return;
        editor_->removed();
        editor_ = nullptr;
    }

    void tick() {
        session_.drain();
        deliverAutomation();
    }

    [[nodiscard]] VSTGUI::CFrame* frame() const {
        auto* const editor = dynamic_cast<VSTGUI::VST3Editor*>(editor_.get());
        return editor != nullptr ? editor->getFrame() : nullptr;
    }

    [[nodiscard]] VSTGUI::CFrame& openFrame() const {
        VSTGUI::CFrame* const open = frame();
        if (open == nullptr)
            FAIL("this hook needs an open editor");
        return *open;
    }

    // ---- What the views show ----

    [[nodiscard]] Presentation::PresentationState readViews() const {
        const FixtureViewState views = FixtureTestAccess::views(session_.controller());
        const bool controlsShown = views.controlsPageVisible;
        const bool aboutShown = views.editorOpen && views.selectedTab == kAboutTab;

        Presentation::PresentationState state;
        const auto add = [&state, &views](std::string_view elementId, bool visible) -> ElementState& {
            Presentation::ElementStateEntry entry;
            entry.elementId = std::string(elementId);
            entry.state.visible = visible;
            entry.state.available = visible;
            if (std::find(views.highlighted.begin(), views.highlighted.end(), elementId) != views.highlighted.end())
                entry.state.highlighted =
                    Presentation::HighlightState{.style = std::string(kHighlightStyle), .persistent = true};
            state.elements.push_back(std::move(entry));
            return state.elements.back().state;
        };
        add(kControlsTab, views.editorOpen).selected = views.selectedTab == kControlsTab;
        add(kAboutTab, views.editorOpen).selected = views.selectedTab == kAboutTab;
        add(kModePopup, controlsShown).open = views.modePopupOpen;
        add(kGainControl, controlsShown);
        add(kGainTooltip, controlsShown).tooltipVisible = views.tooltipShown;
        add(kTonePanel, controlsShown).expanded = views.panelExpanded;
        add(kScrollArea, aboutShown).scrollFraction =
            Presentation::ScrollFraction{.vertical = views.scrollVertical, .horizontal = 0.0};
        add(kNotesRegion, aboutShown);
        add(kHeaderSection, views.editorOpen);
        state.selectedTab = views.selectedTab;
        return state;
    }

    [[nodiscard]] std::optional<ShownRect> shownRect(std::string_view elementId) const {
        const std::optional<FoundView> found = findElementView(elementId);
        if (!found.has_value() || found->shown.isEmpty())
            return std::nullopt;
        return ShownRect{.design = found->shown, .window = found->shown};   // no zoom: a design unit is a pixel
    }

    [[nodiscard]] std::vector<ShownRect> drawnHighlights() const {
        std::vector<ShownRect> drawn;
        if (const VSTGUI::CFrame* const open = frame(); open != nullptr) {
            open->forEachChild([&drawn](VSTGUI::CView* view) {
                const VSTGUI::CRect& place = view->getViewSize();
                if (dynamic_cast<FixtureHighlightOverlay*>(view) != nullptr && !place.isEmpty())
                    drawn.push_back(ShownRect{.design = place, .window = place});
            });
        }
        return drawn;
    }

    [[nodiscard]] std::vector<TestSupport::DrawnTooltip> drawnTooltips() const {
        const int count = editor_ ? FixtureTestAccess::frameOverlayCount<FixtureTooltipView>(session_.controller()) : 0;
        return std::vector<TestSupport::DrawnTooltip>(
            static_cast<std::size_t>(count), TestSupport::DrawnTooltip{.text = std::string(kGainTooltipText)});
    }

    // The click of a user, by a direct call on the live view, as its own mouse handler makes it. No input event.
    void selectTabAsUser(std::string_view tabId) const {
        const std::optional<FoundView> found = findElementView(tabId);
        INFO("the tab " << tabId);
        REQUIRE(found.has_value());
        if (!found.has_value())
            return;   // never: a failed REQUIRE has thrown (fixture_test_optional.h)
        auto* const button = dynamic_cast<VSTGUI::CControl*>(found->view);
        REQUIRE(button != nullptr);
        button->valueChanged();
    }

    // ---- The clock and the controller ----

    void advanceClock(std::chrono::milliseconds by) const { clock_->fetch_add(by.count()); }

    [[nodiscard]] FixtureTestSeams& seams() const { return FixtureTestAccess::seams(session_.controller()); }

    void terminateController() {
        if (!initialized_)
            return;
        earlierAudioLocks_ = audioLocks();
        initialized_ = false;
        session_.controller().terminate();
    }

    void reinitializeController() {
        closeEditor();
        terminateController();
        REQUIRE(session_.controller().initialize(nullptr) == kResultOk);
        initialized_ = true;
        prepareController();
    }

    [[nodiscard]] std::uint32_t referenceCount() const {
        session_.controller().addRef();
        return session_.controller().release();
    }

    // ---- Audio ----

    void startProcessing() { audio_ = std::make_unique<ConformanceAudio>(session_.processor()); }

    void processBlock() const { audio_->processBlock(); }

    void stopProcessing() {
        if (!audio_)
            return;
        audio_->endNotes();
        deliverAutomation();
        CHECK_FALSE(audio_->failed());
        audio_.reset();
    }

    [[nodiscard]] std::vector<std::pair<std::uint32_t, double>> parameterValues() const {
        FixtureController& controller = session_.controller();
        std::vector<std::pair<std::uint32_t, double>> values;
        for (int32 i = 0; i < controller.getParameterCount(); ++i) {
            Vst::ParameterInfo info{};
            REQUIRE(controller.getParameterInfo(i, info) == kResultOk);
            values.emplace_back(info.id, controller.getParamNormalized(info.id));
        }
        return values;
    }

    [[nodiscard]] std::vector<std::uint8_t> componentState() const {
        const IPtr<MemoryStream> stream = owned(new MemoryStream());
        REQUIRE(session_.processor().getState(stream) == kResultOk);
        const char* const bytes = stream->getData();
        return {bytes, bytes + stream->getSize()};
    }

    [[nodiscard]] std::size_t hostEdits() const { return edits_->edits(); }
    [[nodiscard]] const std::vector<std::pair<std::uint32_t, double>>& automatedValues() const { return automated_; }

    // ---- Threads ----

    [[nodiscard]] TestSupport::ThreadCounters counters() const {
        return {.audioLocks = audioLocks(), .uiViolations = FixtureTestAccess::uiThreadViolations()};
    }

    void setAudioThread(std::thread::id audioThread) {
        audioThread_ = audioThread;
        FixtureLockProbe::setAudioThread(audioThread);
    }

    // One lock on a thread that the probe takes for the audio thread meanwhile.
    void violateAudioLock() {
        FixtureTrackedMutex& mutex = FixtureTestAccess::snapshotLock(session_.controller());
        std::thread seeded([&mutex] {
            FixtureLockProbe::setAudioThread(std::this_thread::get_id());
            mutex.lock();
            mutex.unlock();
        });
        seeded.join();
        FixtureLockProbe::setAudioThread(audioThread_);
    }

    void violateUiThread() const {
        const ScopedExpectedUiThreadViolation expected;
        std::thread seeded(
            [&controller = session_.controller()] { FixtureTestAccess::mutateFromThisThread(controller); });
        seeded.join();
    }

private:
    // What a host and the test seams set up after each initialize().
    void prepareController() {
        FixtureController& controller = session_.controller();
        seams().drain = DrainTrigger::Explicit;
        seams().clock = [clock = clock_] {
            return std::chrono::steady_clock::time_point{} + std::chrono::milliseconds{clock->load()};
        };
        REQUIRE(controller.setPresentationEventReceiver(
                    static_cast<Presentation::IPresentationEventReceiver*>(&session_.receiver())) == kResultOk);
        REQUIRE(controller.setComponentHandler(edits_) == kResultOk);
    }

    // The host passes what process() was given on to the controller, on the UI thread.
    void deliverAutomation() {
        const std::optional<Vst::ParamValue> gain = audio_ ? audio_->takeGain() : std::nullopt;
        if (!gain.has_value())
            return;
        CHECK(session_.controller().setParamNormalized(kGainId, *gain) == kResultOk);
        automated_ = {{kGainId, *gain}};
    }

    // Over every controller of this session: a new one starts its counters at 0.
    [[nodiscard]] std::uint64_t audioLocks() const {
        if (!initialized_)
            return earlierAudioLocks_;
        FixtureController& controller = session_.controller();
        return earlierAudioLocks_ + FixtureTestAccess::snapshotLock(controller).stats().audioAcquisitions +
               FixtureTestAccess::dispatcherLock(controller).stats().audioAcquisitions;
    }

    [[nodiscard]] std::optional<FoundView> findElementView(std::string_view elementId) const {
        const std::vector<FrameListEntry> list = fixtureFrameList();
        const auto entry = std::find_if(list.begin(), list.end(), [elementId](const FrameListEntry& candidate) {
            return candidate.elementId == elementId;
        });
        if (entry == list.end() || !entry->isItsView)
            return std::nullopt;
        const VSTGUI::CFrame& open = openFrame();
        // The size of the template, the frame's first view. Without an IPlugFrame the frame itself stays 0 x 0
        // (vst3editor.cpp:617-631, cframe.cpp:930-934), and so does what getSize answers (vstguieditor.cpp:166-167).
        const VSTGUI::CView* const whole = open.getView(0);
        REQUIRE(whole != nullptr);
        if (whole == nullptr)
            return std::nullopt;   // never: a failed REQUIRE has thrown (fixture_test_optional.h)
        return findShownView(open, VSTGUI::CPoint(0.0, 0.0), whole->getViewSize(), entry->isItsView);
    }

    FixtureSession& session_;
    IPtr<IPlugView> editor_;
    bool initialized_ = true;   // the session has initialized the controller
    // In ms. It starts away from 0 and does not run by itself. Shared with the seam, which any request thread reads.
    std::shared_ptr<std::atomic<std::int64_t>> clock_ = std::make_shared<std::atomic<std::int64_t>>(3'600'000);
    IPtr<ConformanceEditCounter> edits_ = owned(new ConformanceEditCounter());
    std::unique_ptr<ConformanceAudio> audio_;
    std::vector<std::pair<std::uint32_t, double>> automated_;
    std::uint64_t earlierAudioLocks_ = 0;
    std::thread::id audioThread_;
};

TestSupport::PresentationConformanceHooks hooksOver(FixtureSession& session,
                                                    const std::shared_ptr<ConformanceHost>& host) {
    TestSupport::PresentationConformanceHooks hooks;
    hooks.openEditor = [host] { return host->openEditor(); };
    hooks.closeEditor = [host] { host->closeEditor(); };
    hooks.tick = [host] { host->tick(); };
    hooks.transport = [&session]() -> Presentation::IPresentationTransport* { return &session.controller(); };
    hooks.takeEvents = [&session] {
        std::vector<std::string> documents;
        for (FixtureRecordingReceiver::Record& record : session.receiver().records())
            documents.push_back(std::move(record.document));
        session.receiver().clear();
        return documents;
    };
    hooks.observeEvents = [&session](std::function<void(const std::string&)> observer) {
        if (observer)
            session.receiver().onEvent = [observer = std::move(observer)](std::string_view document) {
                observer(std::string(document));
            };
        else
            session.receiver().onEvent = {};
    };
    hooks.readViews = [host] { return host->readViews(); };
    hooks.walkEditor = [host] { return TestSupport::walkFrame(host->openFrame(), fixtureFrameList()); };
    hooks.shownRect = [host](const std::string& elementId) { return host->shownRect(elementId); };
    hooks.drawnHighlights = [host] { return host->drawnHighlights(); };
    hooks.drawnTooltips = [host] { return host->drawnTooltips(); };
    hooks.tooltipTextOf = [](const std::string& elementId) {
        return std::string(elementId == kGainTooltip ? kGainTooltipText : std::string_view{});
    };
    hooks.zoom = TestSupport::NoZoom{};
    hooks.selectTabAsUser = [host](const std::string& tabId) { host->selectTabAsUser(tabId); };
    hooks.advanceClock = [host](std::chrono::milliseconds by) { host->advanceClock(by); };
    hooks.failApplyOn = [host](const std::string& elementId) { host->seams().failApplyOn = elementId; };
    hooks.stopFailing = [host] { host->seams().failApplyOn.reset(); };
    hooks.terminateController = [host] { host->terminateController(); };
    hooks.reinitializeController = [host] { host->reinitializeController(); };
    hooks.referenceCount = [host] { return host->referenceCount(); };
    hooks.audio.startProcessing = [host] { host->startProcessing(); };
    hooks.audio.processBlock = [host] { host->processBlock(); };
    hooks.audio.stopProcessing = [host] { host->stopProcessing(); };
    hooks.audio.parameterValues = [host] { return host->parameterValues(); };
    hooks.audio.componentState = [host] { return host->componentState(); };
    hooks.audio.hostEdits = [host] { return host->hostEdits(); };
    hooks.audio.automatedValues = [host] { return host->automatedValues(); };
    hooks.counters = [host] { return host->counters(); };
    hooks.setAudioThread = [host](std::thread::id audioThread) { host->setAudioThread(audioThread); };
    hooks.violateAudioLock = [host] { host->violateAudioLock(); };
    hooks.violateUiThread = [host] { host->violateUiThread(); };
    // Every class of the fixture begins with "Fixture"; its plugin id does not. The control tag "Gain" is also a label.
    hooks.forbiddenNames = {"Fixture", "CSlider", "CView", "CScrollView", "VST3Editor", "fixture.pages", "uidesc"};
    hooks.forbiddenOutsideSchema = {"Gain"};
    return hooks;
}

} // namespace

TestSupport::PresentationConformanceHooks conformanceHooks(FixtureSession& session) {
    return hooksOver(session, std::make_shared<ConformanceHost>(session));
}

// ------------------------------------------------------------------------------
// BrokenFixture
// ------------------------------------------------------------------------------

BrokenFixture::BrokenFixture(FixtureSession& session)
    : session_(session), call_([&session](std::string_view operation, const std::string& request) {
          return TestSupport::detail::askTransport(session.controller(), operation, request);
      }) {
    const auto host = std::make_shared<ConformanceHost>(session);
    hooks_ = hooksOver(session, host);
    frame_ = [host]() -> VSTGUI::CFrame& { return host->openFrame(); };
    session_.receiver().onEvent = [this](std::string_view document) { receive(std::string(document)); };
    hooks_.transport = [this]() -> Presentation::IPresentationTransport* { return this; };
    hooks_.takeEvents = [this] {
        session_.receiver().clear();
        return std::exchange(documents_, {});
    };
    hooks_.observeEvents = [this](std::function<void(const std::string&)> observer) {
        observer_ = std::move(observer);
    };
}

BrokenFixture::~BrokenFixture() {
    session_.receiver().onEvent = {};
}

void BrokenFixture::changeCalls(CallChange change) {
    call_ = [change = std::move(change), real = std::move(call_)](std::string_view operation,
                                                                 const std::string& request) {
        return change(operation, request, real);
    };
}

void BrokenFixture::changeEvents(EventChange change) {
    eventChanges_.push_back(std::move(change));
}

void BrokenFixture::sendEvent(const PresentationEvent& event) {
    deliver(Wire::encodePresentationEvent(event));
}

void BrokenFixture::changeFrameList(std::function<void(std::vector<FrameListEntry>&)> change) {
    hooks_.walkEditor = [frame = frame_, change = std::move(change)] {
        std::vector<FrameListEntry> list = fixtureFrameList();
        change(list);
        return TestSupport::walkFrame(frame(), list);
    };
}

// Runs inside the fixture's delivery of an event.
void BrokenFixture::receive(const std::string& document) {
    const Wire::Decoded<PresentationEvent> decoded = Wire::decodePresentationEvent(document);
    if (eventChanges_.empty() || !decoded.value.has_value()) {
        deliver(document);
        return;
    }
    std::vector<PresentationEvent> events{*decoded.value};
    for (const EventChange& change : eventChanges_) {
        std::vector<PresentationEvent> changed;
        for (const PresentationEvent& event : events) {
            for (PresentationEvent& result : change(event))
                changed.push_back(std::move(result));
        }
        events = std::move(changed);
    }
    for (const PresentationEvent& event : events)
        deliver(Wire::encodePresentationEvent(event));
}

void BrokenFixture::deliver(const std::string& document) {
    documents_.push_back(document);
    if (observer_)
        observer_(document);
}

tresult PLUGIN_API BrokenFixture::queryInterface(const TUID iid, void** obj) {
    if (obj == nullptr)
        return kInvalidArgument;
    if (FUnknownPrivate::iidEqual(iid, FUnknown::iid) ||
        FUnknownPrivate::iidEqual(iid, Presentation::IPresentationTransport::iid)) {
        *obj = static_cast<Presentation::IPresentationTransport*>(this);
        return kResultOk;
    }
    *obj = nullptr;
    return kNoInterface;
}

tresult PLUGIN_API BrokenFixture::invokePresentationOperation(const char8* operationName, const char8* request,
                                                              int32 requestBytes, IBStream* response) {
    FUnknownPtr<ISizeableStream> sizeable(response);
    // What the transport itself refuses, it refuses here too.
    if (operationName == nullptr || request == nullptr || requestBytes < 0 || !sizeable)
        return session_.controller().invokePresentationOperation(operationName, request, requestBytes, response);

    RawAnswer answer = call_(operationName, std::string(request, static_cast<std::size_t>(requestBytes)));
    if (answer.result != kResultOk)
        return answer.result;
    const auto bytes = static_cast<int32>(answer.document.size());
    if (sizeable->setStreamSize(bytes) != kResultOk)
        return kInternalError;
    return bytes == 0 ? kResultOk : response->write(answer.document.data(), bytes);
}

tresult PLUGIN_API BrokenFixture::setPresentationEventReceiver(FUnknown* receiver) {
    return session_.controller().setPresentationEventReceiver(receiver);
}

// ------------------------------------------------------------------------------
// The made-up second popup and tooltip
// ------------------------------------------------------------------------------

struct BrokenFixture::MadeUpElement {
    std::string elementId;
    Presentation::ElementType type = Presentation::ElementType::Popup;
    std::string label;
    std::string_view parent;
    std::string_view twin;   // the fixture's own one: they are shown and hidden together with their page
    ActionType on = ActionType::Open;
    ActionType off = ActionType::Close;
    std::string text;   // of a tooltip

    bool isOn = false;
    bool visible = true;                       // as the last event said
    std::map<OperationId, bool> pending;       // accepted operations, with what they leave behind
    std::map<OperationId, ActionType> named;   // every action on it, for its record and its error
    std::uint64_t extraEvents = 0;             // sent so far; the sequence numbers behind them move up

    // The error of a refused action, which the twin refused in its place.
    void nameIn(std::optional<Presentation::PresentationError>& error, OperationId operationId) const {
        const auto operation = named.find(operationId);
        if (operation == named.end() || !error.has_value() || !error->elementId.has_value())
            return;
        error->elementId = elementId;
        error->action = operation->second;
    }

    [[nodiscard]] ElementState stateWhen(bool shown) const {
        ElementState state;
        state.visible = shown;
        state.available = shown;
        (type == Presentation::ElementType::Popup ? state.open : state.tooltipVisible) = isOn;
        return state;
    }

    // Its events are put between those of the fixture where the contract wants them.
    [[nodiscard]] std::vector<PresentationEvent> among(const PresentationEvent& event) {
        std::vector<PresentationEvent> events;
        const auto addOwn = [this, &event, &events](EventType eventType) {
            PresentationEvent own;
            own.type = eventType;
            own.elementId = elementId;
            own.state = stateWhen(visible);
            own.operationId = event.operationId;
            events.push_back(std::move(own));
        };
        if (event.type == EventType::ActionCompleted || event.type == EventType::ActionFailed) {
            const auto operation = pending.find(event.operationId.value_or(0));
            if (operation != pending.end()) {
                if (event.type == EventType::ActionCompleted && isOn != operation->second) {
                    isOn = operation->second;
                    addOwn(EventType::PresentationStateChanged);
                }
                pending.erase(operation);
            }
        }
        const bool leavesPage = event.type == EventType::PresentationStateChanged && event.elementId == kControlsTab &&
                                event.state.has_value() && event.state->selected == std::optional<bool>{false};
        if (leavesPage && isOn) {
            isOn = false;
            addOwn(EventType::PresentationStateChanged);
        }
        events.push_back(event);
        nameIn(events.back().error, event.operationId.value_or(0));
        if (event.elementId == twin && event.state.has_value()) {
            const bool shown = event.state->visible.value_or(false);
            if (event.type == EventType::ElementVisibilityChanged ||
                (event.type == EventType::PresentationStateChanged && shown != visible)) {
                visible = shown;
                addOwn(event.type);
            }
        }
        for (PresentationEvent& one : events)
            one.sequence = event.sequence + extraEvents++;
        --extraEvents;   // the fixture's own event has a number already
        return events;
    }
};

void BrokenFixture::addSecondPopup() {
    MadeUpElement popup;
    popup.elementId = "controls.second_popup";
    popup.label = "Second mode";
    popup.parent = kControlsTab;
    popup.twin = kModePopup;
    addMadeUpElement(std::move(popup));
}

void BrokenFixture::addSecondTooltip() {
    MadeUpElement tooltip;
    tooltip.elementId = "controls.gain_control.second_tooltip";
    tooltip.type = Presentation::ElementType::Tooltip;
    tooltip.label = "Second gain tooltip";
    tooltip.parent = kGainControl;
    tooltip.twin = kGainTooltip;
    tooltip.on = ActionType::ShowTooltip;
    tooltip.off = ActionType::HideTooltip;
    tooltip.text = "A second text of the gain control";
    addMadeUpElement(std::move(tooltip));
}

void BrokenFixture::addMadeUpElement(MadeUpElement element) {
    const auto made = std::make_shared<MadeUpElement>(std::move(element));

    changeAnswers<Presentation::SchemaResponse>(
        PresentationOperation::GetPresentationSchema, [made](Presentation::SchemaResponse& response) {
            if (!response.result.has_value())
                return;
            Presentation::ElementDefinition definition;
            definition.elementId = made->elementId;
            definition.type = made->type;
            definition.label = made->label;
            definition.parent = std::string(made->parent);
            definition.actions = {made->on, made->off};
            response.result->elements.push_back(std::move(definition));
        });
    changeAnswers<Presentation::StateResponse>(
        PresentationOperation::GetPresentationState, [made](Presentation::StateResponse& response) {
            if (!response.result.has_value())
                return;
            auto& elements = response.result->state.elements;
            const auto twin = std::find_if(elements.begin(), elements.end(),
                                           [&made](const auto& entry) { return entry.elementId == made->twin; });
            if (twin == elements.end())
                return;   // a query by name
            const bool shown = twin->state.visible.value_or(false);
            elements.push_back({.elementId = made->elementId, .state = made->stateWhen(shown)});
        });
    changeAnswers<Presentation::OperationStatusResponse>(
        PresentationOperation::GetOperationStatus, [made](Presentation::OperationStatusResponse& response) {
            if (!response.result.has_value())
                return;
            if (const auto operation = made->named.find(response.result->operationId);
                operation != made->named.end()) {
                response.result->elementId = made->elementId;
                response.result->action = operation->second;
                made->nameIn(response.result->error, response.result->operationId);
            }
        });
    changeAnswers<Presentation::ActionResponse>(PresentationOperation::ResetPresentationState,
                                                [made](Presentation::ActionResponse& response) {
                                                    if (!response.error.has_value())
                                                        made->pending[response.operationId] = false;
                                                });

    // An action on it goes to the fixture as one that changes nothing there, so that its identifier, its record and its
    // terminal event are real ones: the selection of the tab that is selected already. One that must be refused goes to
    // the twin, which refuses it for the same reason.
    changeCalls([this, made](std::string_view operation, const std::string& request, const RealCall& real) {
        if (operation != Presentation::toWireName(PresentationOperation::PerformPresentationAction))
            return real(operation, request);
        const auto decoded = Wire::decodeActionRequest(request);
        if (!decoded.value.has_value() || decoded.value->elementId != made->elementId)
            return real(operation, request);

        const ActionType action = decoded.value->action;
        const bool offered = action == made->on || action == made->off;
        const bool shown = FixtureTestAccess::views(session_.controller()).controlsPageVisible;
        Presentation::ActionRequest forwarded = *decoded.value;
        forwarded.elementId = std::string(offered && shown ? kControlsTab : made->twin);
        if (!offered || shown) {
            forwarded.action = ActionType::Select;   // which no popup and no tooltip offers
            forwarded.arguments.reset();
        }
        RawAnswer answer = real(operation, Wire::encodePresentationRequest(forwarded));
        auto response = Wire::decodeActionResponse(answer.document);
        if (answer.result != kResultOk || !response.value.has_value())
            return answer;
        made->named[response.value->operationId] = action;
        if (!response.value->error.has_value()) {
            made->pending[response.value->operationId] = action == made->on;
            return answer;
        }
        made->nameIn(response.value->error, response.value->operationId);
        answer.document = Wire::encodePresentationResponse(*response.value);
        return answer;
    });
    changeEvents([made](const PresentationEvent& event) { return made->among(event); });

    hooks_.closeEditor = [made, close = std::move(hooks_.closeEditor)] {
        close();
        made->isOn = false;   // a new editor starts without it
        made->visible = true;
        made->pending.clear();
    };
    hooks_.readViews = [made, read = std::move(hooks_.readViews)] {
        Presentation::PresentationState state = read();
        const auto twin = std::find_if(state.elements.begin(), state.elements.end(),
                                       [&made](const auto& entry) { return entry.elementId == made->twin; });
        const bool shown = twin != state.elements.end() && twin->state.visible.value_or(false);
        state.elements.push_back({.elementId = made->elementId, .state = made->stateWhen(shown)});
        return state;
    };
    if (made->type != Presentation::ElementType::Tooltip)
        return;
    hooks_.drawnTooltips = [made, drawn = std::move(hooks_.drawnTooltips)] {
        std::vector<TestSupport::DrawnTooltip> tooltips = drawn();
        if (made->isOn)
            tooltips.push_back({.text = made->text});
        return tooltips;
    };
    hooks_.tooltipTextOf = [made, textOf = std::move(hooks_.tooltipTextOf)](const std::string& elementId) {
        return elementId == made->elementId ? made->text : textOf(elementId);
    };
}

// ------------------------------------------------------------------------------
// The seeded negatives
// ------------------------------------------------------------------------------

namespace {

std::string findingsText(const TestSupport::ConformanceReport& report) {
    std::string text;
    for (const TestSupport::ConformanceFinding& finding : report.findings)
        text += finding.check + " [" + finding.elementId + "] " + finding.text + "\n";
    return text.empty() ? "no finding" : text;
}

} // namespace

TestSupport::ConformanceReport runConformanceGroup(std::string_view group,
                                                   const TestSupport::PresentationConformanceHooks& hooks) {
    TestSupport::ConformanceReport report;
    if (group == TestSupport::kInterfaceGroup)
        TestSupport::runInterfaceGroup(hooks, report);
    else if (group == TestSupport::kBehaviourGroup)
        TestSupport::runBehaviourGroup(hooks, report);
    else if (group == TestSupport::kSchemaGroup)
        TestSupport::runSchemaGroup(hooks, report);
    else if (group == TestSupport::kLifecycleGroup)
        TestSupport::runLifecycleGroup(hooks, report);
    else if (group == TestSupport::kThreadingGroup)
        TestSupport::runThreadingGroup(hooks, report);
    else
        FAIL("the probe has no group \"" << group << "\"");
    return report;
}

void runNegatives(std::span<const Negative> negatives) {
    std::set<std::string_view> groups;
    std::set<std::string_view> names;
    for (const Negative& negative : negatives) {
        groups.insert(negative.group);
        names.insert(negative.name);
    }
    REQUIRE_FALSE(negatives.empty());
    REQUIRE(names.size() == negatives.size());   // Catch2 runs two sections of one name only once

    for (const std::string_view group : groups) {
        DYNAMIC_SECTION("unbroken: " << group) {
            FixtureSession session;
            BrokenFixture unbroken(session);
            const TestSupport::ConformanceReport report = runConformanceGroup(group, unbroken.hooks());
            INFO(findingsText(report));
            CHECK(report.findings.empty());
        }
    }
    for (const Negative& negative : negatives) {
        DYNAMIC_SECTION("broken: " << negative.name) {
            FixtureSession session;
            BrokenFixture broken(session);
            negative.breakIt(broken);
            const TestSupport::ConformanceReport report = runConformanceGroup(negative.group, broken.hooks());
            const bool found =
                std::any_of(report.findings.begin(), report.findings.end(),
                            [&negative](const TestSupport::ConformanceFinding& finding) {
                                return finding.check == negative.expectedCheck &&
                                       (negative.expectedElement.empty() ||
                                        finding.elementId == negative.expectedElement);
                            });
            INFO("expected " << negative.expectedCheck << " [" << negative.expectedElement << "], found:\n"
                             << findingsText(report));
            CHECK(found);
            if (negative.nothingElse)
                CHECK(std::all_of(report.findings.begin(), report.findings.end(),
                                  [&negative](const TestSupport::ConformanceFinding& finding) {
                                      return finding.check == negative.expectedCheck;
                                  }));
        }
    }
}

} // namespace Krate::DemoFixture::Test
