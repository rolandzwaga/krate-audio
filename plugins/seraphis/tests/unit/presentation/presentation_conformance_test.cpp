// The conformance probe on Seraphis's real editor (Krate Demo Phase 17, plan section 3.15; SC-005, SC-014).
//
// What the views show comes from the oracle, never from the code under test. The plugin's row table is used only to
// make an apply fail: the served editor is bound again with a key that no view has.

#include "presentation_oracle.h"
#include "presentation_session.h"
#include "presentation_test_access.h"
#include "seraphis_test_fixture.h"

#include "test_helpers/presentation_conformance_probe.h"

#include "controller/controller.h"
#include "controller/presentation_schema.h"
#include "plugin_ids.h"
#include "presentation/helper/presentation_element_table.h"
#include "presentation/helper/presentation_overlays.h"
#include "presentation/helper/presentation_test_seams.h"
#include "presentation/presentation_contract.h"
#include "ui/edit_sub_controller.h"

#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/vstparameters.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cview.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <functional>
#include <ios>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#if KRATE_PRESENTATION_API

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace SeraphisTest;

namespace {

namespace TestSupport = Krate::TestSupport;

using Access = Presentation::PresentationTestAccess;
using Presentation::ActionType;
using Presentation::ElementRow;
using Presentation::ElementType;
using Presentation::PresentationLockProbe;
using Presentation::PresentationUiThreadCheck;
using Steinberg::Vst::ParamID;

// ==============================================================================
// Rows with a wrong key
// ==============================================================================

/// The plugin's rows, but no view has the key of this one.
[[nodiscard]] std::vector<ElementRow> rowsWithWrongKey(std::string_view elementId) {
    INFO("a wrong key for " << elementId);
    const std::span<const ElementRow> real = ::Seraphis::presentationTable().rows;
    std::vector<ElementRow> rows(real.begin(), real.end());
    const auto row = std::ranges::find(rows, elementId, &ElementRow::id);
    REQUIRE(row != rows.end());
    row->key.controlTag = ::Seraphis::UI::kSessionTagBase - 1;  // no control has it
    return rows;
}

// ==============================================================================
// Text
// ==============================================================================

/// The tooltip view wraps its text, which changes white space only.
[[nodiscard]] std::string withoutSpaces(std::string_view text) {
    std::string out;
    for (const char c : text) {
        if (std::isspace(static_cast<unsigned char>(c)) == 0) {
            out += c;
        }
    }
    return out;
}

[[nodiscard]] std::string findingsText(const TestSupport::ConformanceReport& report) {
    std::string text;
    for (const TestSupport::ConformanceFinding& finding : report.findings) {
        text += finding.check + " [" + finding.elementId + "] " + finding.text + "\n";
    }
    return text;
}

[[nodiscard]] std::set<std::string> keysOf(const std::map<std::string, std::size_t>& counts) {
    std::set<std::string> keys;
    for (const auto& [name, count] : counts) {
        keys.insert(name);
    }
    return keys;
}

// ==============================================================================
// Names that no document may hold
// ==============================================================================

/// View classes that editor.uidesc does not name itself.
constexpr auto kOtherViewClasses = std::to_array<std::string_view>({
    // VSTGUI
    "CControl", "CDataBrowser", "CFrame", "CKnob", "CLayeredViewContainer", "CScrollView", "CScrollbar",
    "CSegmentButton", "CSplashScreen", "CTextButton", "GenericOptionMenu", "UIViewSwitchContainer", "VST3Editor",
    // Seraphis and the shared UI it uses
    "SeraphisEditSubController", "PresentationHighlightView", "PresentationShadeView", "PresentationTooltipView",
    "CategoryTabBar", "OutlineBrowserButton", "PresetBrowserView", "SavePresetDialogView", "UpdateBannerView",
    "ZoomOptionMenu", "ZoomSegmentButton"});

/// Control-tag names that are also a parameter's title, and so a label of the schema.
constexpr auto kTagNamesInLabels = std::to_array<std::string_view>({"Polyphony", "Seed"});

/// Every value that follows `opening` in the text, up to the next quote.
[[nodiscard]] std::set<std::string> valuesAfter(const std::string& text, std::string_view opening) {
    std::set<std::string> values;
    for (std::size_t at = text.find(opening); at != std::string::npos; at = text.find(opening, at)) {
        at += opening.size();
        const std::size_t end = text.find('"', at);
        REQUIRE(end != std::string::npos);
        values.insert(text.substr(at, end - at));
    }
    return values;
}

/// The class names and tag names that Seraphis_PresentationBounds forbids. Its position fields and session tag numbers
/// are not here: the probe has the contract's fields itself, learns the tags from the live views, and looks for them only
/// in texts, where no sequence number stands.
[[nodiscard]] std::vector<std::string> internalNames() {
    std::ifstream in(std::string(SERAPHIS_RESOURCES_DIR) + "/editor.uidesc", std::ios::binary);
    REQUIRE(in.is_open());
    const std::string uidesc{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};

    std::set<std::string> names = valuesAfter(uidesc, "<control-tag name=\"");
    for (const std::string_view name : kTagNamesInLabels) {
        INFO(name);
        REQUIRE(names.erase(std::string(name)) == 1);
    }
    REQUIRE_FALSE(names.empty());
    const std::set<std::string> classes = valuesAfter(uidesc, " class=\"");
    REQUIRE(classes.contains("COptionMenu"));
    names.insert(classes.begin(), classes.end());
    const std::set<std::string> customViews = valuesAfter(uidesc, " custom-view-name=\"");
    REQUIRE(customViews.contains("DrawerContainer"));
    names.insert(customViews.begin(), customViews.end());
    names.insert(kOtherViewClasses.begin(), kOtherViewClasses.end());
    return {names.begin(), names.end()};
}

// ==============================================================================
// Behind the hooks
// ==============================================================================

/// Automated in every block: two macros on the surface, four controls on four pages of the drawer, a switch that has a
/// view in the header and one on its page, and a menu.
constexpr std::array<ParamID, 8> kAutomatedParameters{
    ::Seraphis::kMacroDreamId, ::Seraphis::kMacroEntropyId, ::Seraphis::kCloudTiltId,   ::Seraphis::kBodyDriveId,
    ::Seraphis::kAtmosLevelId, ::Seraphis::kAetherMixId,    ::Seraphis::kAtmosFreezeId, ::Seraphis::kMorphTravelModeId};

/// What the session does not have: a processor with its audio, the counters by thread, the rows of a failing apply and
/// the present scale. Needs a session whose controller is initialised. UI thread, except processBlock.
class SeraphisConformanceHost {
public:
    explicit SeraphisConformanceHost(PresentationSession& session) : session_(&session) {
        PresentationLockProbe::clearProbe();
        REQUIRE(fixture_.prepare(kSampleRate, kBlockSamples) == Steinberg::kResultOk);
        moveParametersOffDefaults();
        giveControllerComponentState();
        for (std::size_t i = 0; i < kAutomatedParameters.size(); ++i) {
            const Steinberg::Vst::Parameter* const parameter =
                session_->controller().getParameterObject(kAutomatedParameters.at(i));
            REQUIRE(parameter != nullptr);
            stepCounts_.at(i) = parameter->getInfo().stepCount;
        }
    }
    ~SeraphisConformanceHost() { PresentationLockProbe::clearProbe(); }  // it is process-wide
    SeraphisConformanceHost(const SeraphisConformanceHost&) = delete;
    SeraphisConformanceHost& operator=(const SeraphisConformanceHost&) = delete;
    SeraphisConformanceHost(SeraphisConformanceHost&&) = delete;
    SeraphisConformanceHost& operator=(SeraphisConformanceHost&&) = delete;

    // ---- The editor ----

    [[nodiscard]] bool openEditor() {
        if (session_->editor() != nullptr) {
            return true;
        }
        contentScale_ = 1.0;  // the host's, for each editor anew; the zoom is remembered
        return session_->openEditor();
    }

    /// The automation first, so that the operations of this tick have the chance to spoil what it shows.
    void tick() {
        deliverAutomation();
        session_->tickNow();  // a run has thousands of ticks: waiting for each took two thirds of its time
    }

    void setZoom(int percent) {
        session_->setZoom(percent);
        zoomPercent_ = percent;
    }

    void setContentScale(double scale) {
        session_->setContentScale(static_cast<float>(scale));
        contentScale_ = scale;
    }

    // ---- What the views show ----

    /// Nothing for an element on a page that is not selected, and for one that the drawer hides completely.
    [[nodiscard]] std::optional<TestSupport::ShownRect> shownRect(const std::string& elementId) const {
        const std::optional<VSTGUI::CRect> part = expectedPartIfShown(*session_, elementId);
        if (!part.has_value()) {
            return std::nullopt;
        }
        const double factor = zoomPercent_ / 100.0 * contentScale_;
        return TestSupport::ShownRect{.design = *part,
                                      .window = VSTGUI::CRect(part->left * factor, part->top * factor,
                                                              part->right * factor, part->bottom * factor)};
    }

    /// The element's rectangle of each highlight; the window rectangle is where the frame really draws it.
    [[nodiscard]] std::vector<TestSupport::ShownRect> drawnHighlights() const {
        std::vector<TestSupport::ShownRect> drawn;
        openFrame().forEachChild([&drawn](VSTGUI::CView* child) {
            const auto* const highlight = dynamic_cast<const Presentation::PresentationHighlightView*>(child);
            if (highlight != nullptr && highlight->isVisible()) {
                const VSTGUI::CRect& design = highlight->elementRect();
                drawn.push_back({.design = design, .window = highlight->translateToGlobal(design)});
            }
        });
        return drawn;
    }

    /// Not the oracle's tooltipView(), which ends the case at a second one; the probe reports it.
    [[nodiscard]] std::vector<TestSupport::DrawnTooltip> drawnTooltips() const {
        std::vector<TestSupport::DrawnTooltip> drawn;
        openFrame().forEachChild([&drawn](VSTGUI::CView* child) {
            const auto* const tooltip = dynamic_cast<const Presentation::PresentationTooltipView*>(child);
            if (tooltip == nullptr || !tooltip->isVisible()) {
                return;
            }
            std::string text;
            for (const std::string& line : tooltip->lines()) {
                text += withoutSpaces(line);
            }
            drawn.push_back({.text = std::move(text)});
        });
        return drawn;
    }

    /// The live view's own tooltip text, in the form of drawnTooltips().
    [[nodiscard]] std::string tooltipTextOf(std::string_view elementId) const {
        constexpr std::string_view kSuffix = ".tooltip";
        INFO("the tooltip " << elementId);
        REQUIRE(elementId.ends_with(kSuffix));
        const VSTGUI::CView* const view = viewOf(*session_, elementId.substr(0, elementId.size() - kSuffix.size()));
        REQUIRE(view != nullptr);
        return withoutSpaces(TestSupport::detail::Walker::textAttribute(*view, VSTGUI::kCViewTooltipAttribute));
    }

    [[nodiscard]] VSTGUI::CFrame& openFrame() const {
        VSTGUI::CFrame* const frame = session_->frame();
        REQUIRE(frame != nullptr);
        return *frame;
    }

    void selectTabAsUser(std::string_view tabId) const {
        INFO("the tab " << tabId);
        const auto tab = std::ranges::find(kOracleElements, tabId, &OracleElement::id);
        REQUIRE(tab != kOracleElements.end());
        REQUIRE(tab->type == ElementType::Tab);
        userPressTab(*session_, tab->segment);
    }

    // ---- A failing apply ----

    void failApplyOn(std::string_view elementId) {
        failingRows_ = rowsWithWrongKey(elementId);
        Access::rebind(session_->controller(), failingRows_);
    }

    void stopFailing() const { Access::rebind(session_->controller(), ::Seraphis::presentationTable().rows); }

    // ---- The controller ----

    /// As a host does it: a controller that was initialised gets the component's state.
    void reinitializeController() {
        session_->reinitialize();
        giveControllerComponentState();
    }

    [[nodiscard]] std::uint32_t referenceCount() const {
        session_->controller().addRef();
        return session_->controller().release();
    }

    // ---- Audio ----

    void startProcessing() const { static_cast<void>(fixture_.proc->setProcessing(1)); }

    /// The audio thread. A repeated note, and every automated parameter in each block.
    void processBlock() {
        const std::uint64_t block = lastBlock_.load(std::memory_order_relaxed) + 1;
        if (block % kBlocksPerNote == 1) {
            fixture_.pushEvent(Steinberg::Vst::Event::kNoteOnEvent, kPitch, 0.8F);
            noteHeld_ = true;
        } else if (block % kBlocksPerNote == kBlocksHeld) {
            releaseNote();
        }
        for (std::size_t i = 0; i < kAutomatedParameters.size(); ++i) {
            fixture_.setParam(kAutomatedParameters.at(i), automatedValue(i, block));
        }
        render();
        lastBlock_.store(block, std::memory_order_release);
    }

    /// No thread is in processBlock() any more.
    void stopProcessing() {
        releaseNote();
        for (int tail = 0; tail < 8; ++tail) {
            render();
        }
        static_cast<void>(fixture_.proc->setProcessing(0));
        CHECK_FALSE(processFailed_);
    }

    [[nodiscard]] std::vector<std::pair<std::uint32_t, double>> parameterValues() const {
        ::Seraphis::Controller& controller = session_->controller();
        std::vector<std::pair<std::uint32_t, double>> values;
        for (Steinberg::int32 i = 0; i < controller.getParameterCount(); ++i) {
            Steinberg::Vst::ParameterInfo info{};
            REQUIRE(controller.getParameterInfo(i, info) == Steinberg::kResultOk);
            values.emplace_back(info.id, controller.getParamNormalized(info.id));
        }
        return values;
    }

    [[nodiscard]] std::vector<std::uint8_t> componentState() const {
        Steinberg::MemoryStream stream;
        REQUIRE(fixture_.proc->getState(&stream) == Steinberg::kResultOk);
        const char* const bytes = stream.getData();
        return {bytes, bytes + stream.getSize()};
    }

    [[nodiscard]] const std::vector<std::pair<std::uint32_t, double>>& automatedValues() const { return automated_; }

    // ---- Threads ----

    [[nodiscard]] static TestSupport::ThreadCounters counters() {
        return {.audioLocks = PresentationLockProbe::stats().audioAcquisitions,
                .uiViolations = PresentationUiThreadCheck::violations()};
    }

    void setAudioThread(std::thread::id audioThread) {
        audioThread_ = audioThread;
        PresentationLockProbe::setAudioThread(audioThread);
    }

    /// One presentation lock on a thread that the counter takes for the audio thread meanwhile.
    void violateAudioLock() const {
        Presentation::PresentationTrackedMutex mutex;
        std::thread([&mutex] {
            PresentationLockProbe::setAudioThread(std::this_thread::get_id());
            mutex.lock();
            mutex.unlock();
        }).join();
        PresentationLockProbe::setAudioThread(audioThread_);
    }

    /// note() stands at every view change.
    static void violateUiThread() {
        const Presentation::ScopedExpectedUiThreadViolation expected;
        std::thread([] { PresentationUiThreadCheck::note(); }).join();
    }

private:
    static constexpr double kSampleRate = 48000.0;
    static constexpr Steinberg::int32 kBlockSamples = 128;
    static constexpr std::uint64_t kBlocksPerNote = 64;
    static constexpr std::uint64_t kBlocksHeld = 48;
    static constexpr Steinberg::int16 kPitch = 48;

    /// So that a reset of parameters would show.
    void moveParametersOffDefaults() {
        ::Seraphis::Controller& controller = session_->controller();
        for (Steinberg::int32 i = 0; i < controller.getParameterCount(); ++i) {
            Steinberg::Vst::ParameterInfo info{};
            REQUIRE(controller.getParameterInfo(i, info) == Steinberg::kResultOk);
            fixture_.setParam(info.id, info.defaultNormalizedValue < 0.5 ? 0.75 : 0.25);
        }
        REQUIRE(fixture_.processBlock(kBlockSamples) == Steinberg::kResultOk);
    }

    void giveControllerComponentState() {
        Steinberg::MemoryStream stream;
        REQUIRE(fixture_.proc->getState(&stream) == Steinberg::kResultOk);
        REQUIRE(stream.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr) == Steinberg::kResultOk);
        REQUIRE(session_->controller().setComponentState(&stream) == Steinberg::kResultOk);
    }

    /// Another one in each block; a legal step for a stepped parameter.
    [[nodiscard]] double automatedValue(std::size_t index, std::uint64_t block) const {
        if (stepCounts_.at(index) > 0) {
            const auto steps = static_cast<std::uint64_t>(stepCounts_.at(index));
            return static_cast<double>((block + index) % (steps + 1)) / static_cast<double>(steps);
        }
        return static_cast<double>((block * 7 + index * 13) % 63 + 1) / 64.0;
    }

    /// A host passes what process() was given on to the controller, on the UI thread.
    void deliverAutomation() {
        const std::uint64_t block = lastBlock_.load(std::memory_order_acquire);
        if (block == deliveredBlock_) {
            return;
        }
        deliveredBlock_ = block;
        automated_.clear();
        for (std::size_t i = 0; i < kAutomatedParameters.size(); ++i) {
            const ParamID id = kAutomatedParameters.at(i);
            const double value = automatedValue(i, block);
            CHECK(session_->controller().setParamNormalized(id, value) == Steinberg::kResultOk);
            automated_.emplace_back(id, value);
        }
    }

    void releaseNote() {
        if (std::exchange(noteHeld_, false)) {
            fixture_.pushEvent(Steinberg::Vst::Event::kNoteOffEvent, kPitch, 0.0F);
        }
    }

    void render() {
        if (fixture_.processBlock(kBlockSamples) != Steinberg::kResultOk) {
            processFailed_ = true;
        }
    }

    PresentationSession* session_;
    int zoomPercent_ = 100;
    double contentScale_ = 1.0;
    std::vector<ElementRow> failingRows_;  // the served editor refers to them until it is bound again
    std::thread::id audioThread_;

    // The audio thread's while it runs, but for the atomic.
    ProcessorFixture fixture_;
    bool noteHeld_ = false;
    bool processFailed_ = false;
    std::atomic<std::uint64_t> lastBlock_{0};

    std::array<Steinberg::int32, kAutomatedParameters.size()> stepCounts_{};
    std::uint64_t deliveredBlock_ = 0;
    std::vector<std::pair<std::uint32_t, double>> automated_;
};

/// All sixteen rows. Call it once for each session, while its controller is initialised and its editor closed. The
/// session must outlive the hooks.
[[nodiscard]] TestSupport::PresentationConformanceHooks hooksOf(PresentationSession& session) {
    const auto host = std::make_shared<SeraphisConformanceHost>(session);
    TestSupport::PresentationConformanceHooks hooks;
    hooks.openEditor = [host] { return host->openEditor(); };
    hooks.closeEditor = [&session] { session.closeEditor(); };
    hooks.tick = [host] { host->tick(); };
    hooks.transport = [&session] { return session.transport(); };
    hooks.takeEvents = [&session] { return session.takeEvents(); };
    hooks.observeEvents = [&session](std::function<void(const std::string&)> observer) {
        session.setEventObserver(std::move(observer));
    };
    hooks.readViews = [&session] { return readViews(session); };
    hooks.walkEditor = [host] { return walkLiveEditor(host->openFrame()); };
    hooks.shownRect = [host](const std::string& elementId) { return host->shownRect(elementId); };
    hooks.drawnHighlights = [host] { return host->drawnHighlights(); };
    hooks.drawnTooltips = [host] { return host->drawnTooltips(); };
    hooks.tooltipTextOf = [host](const std::string& elementId) { return host->tooltipTextOf(elementId); };
    hooks.zoom = TestSupport::ZoomHooks{.setZoom = [host](int percent) { host->setZoom(percent); },
                                        .setContentScale = [host](double scale) { host->setContentScale(scale); }};
    hooks.selectTabAsUser = [host](const std::string& tabId) { host->selectTabAsUser(tabId); };
    hooks.advanceClock = [&session](std::chrono::milliseconds by) { session.advanceClock(by); };
    hooks.failApplyOn = [host](const std::string& elementId) { host->failApplyOn(elementId); };
    hooks.stopFailing = [host] { host->stopFailing(); };
    hooks.terminateController = [&session] { session.terminateController(); };
    hooks.reinitializeController = [host] { host->reinitializeController(); };
    hooks.referenceCount = [host] { return host->referenceCount(); };
    hooks.audio.startProcessing = [host] { host->startProcessing(); };
    hooks.audio.processBlock = [host] { host->processBlock(); };
    hooks.audio.stopProcessing = [host] { host->stopProcessing(); };
    hooks.audio.parameterValues = [host] { return host->parameterValues(); };
    hooks.audio.componentState = [host] { return host->componentState(); };
    hooks.audio.hostEdits = [&session] { return session.edits().size(); };
    hooks.audio.automatedValues = [host] { return host->automatedValues(); };
    hooks.counters = [] { return SeraphisConformanceHost::counters(); };
    hooks.setAudioThread = [host](std::thread::id audioThread) { host->setAudioThread(audioThread); };
    hooks.violateAudioLock = [host] { host->violateAudioLock(); };
    hooks.violateUiThread = [] { SeraphisConformanceHost::violateUiThread(); };
    hooks.forbiddenNames = internalNames();
    hooks.forbiddenOutsideSchema.assign(kTagNamesInLabels.begin(), kTagNamesInLabels.end());
    return hooks;
}

template <class Enum, std::size_t kCount>
[[nodiscard]] std::set<std::string> wireNames(const std::array<Enum, kCount>& values) {
    std::set<std::string> names;
    for (const Enum value : values) {
        names.emplace(Presentation::toWireName(value));
    }
    return names;
}

/// By hand: what Seraphis has. No section, no scroll container and no `scroll_to`.
constexpr std::array kTypesOfSeraphis{ElementType::Tab,     ElementType::Popup,   ElementType::Panel,
                                      ElementType::Control, ElementType::Tooltip, ElementType::Region};
constexpr std::array kActionsOfSeraphis{
    ActionType::Select,         ActionType::Open,        ActionType::Close,
    ActionType::Expand,         ActionType::Collapse,    ActionType::Highlight,
    ActionType::ClearHighlight, ActionType::ShowTooltip, ActionType::HideTooltip};

}  // namespace

// ==============================================================================
// SC-005
// ==============================================================================

TEST_CASE("Seraphis_PresentationConformance", "[seraphis][presentation][conformance]") {
    PresentationSession session({.editor = SessionEditor::None});  // the probe opens the editor itself
    const TestSupport::PresentationConformanceHooks hooks = hooksOf(session);

    TestSupport::ConformanceReport report;
    TestSupport::checkPresentationConformance(hooks, report);

    CHECK(report.groups ==
          std::vector<std::string>{"interface", "behaviour", "schema", "lifecycle", "threading"});
    CHECK(keysOf(report.types) == wireNames(kTypesOfSeraphis));
    CHECK(keysOf(report.actions) == wireNames(kActionsOfSeraphis));
}

// ==============================================================================
// SC-014
// ==============================================================================

TEST_CASE("Seraphis_PresentationWrongKey", "[seraphis][presentation][conformance]") {
    constexpr std::string_view kWrongRow = "body.body_drive";  // on a page of the drawer
    static const std::vector<ElementRow> wrongRows = rowsWithWrongKey(kWrongRow);

    PresentationSession session({.editor = SessionEditor::None});
    const TestSupport::PresentationConformanceHooks hooks = hooksOf(session);

    TestSupport::PresentationConformanceHooks wrongHooks = hooks;
    wrongHooks.openEditor = [&session, open = hooks.openEditor] {
        if (!open()) {
            return false;
        }
        Access::rebind(session.controller(), wrongRows);  // a new editor binds the real table
        return true;
    };
    TestSupport::ConformanceReport wrong;
    TestSupport::runHighlightChecks(wrongHooks, wrong);
    {
        INFO(findingsText(wrong));
        REQUIRE(wrong.findings.size() == 1);
        const TestSupport::ConformanceFinding& finding = wrong.findings.front();
        CHECK(finding.check == "highlight.failed");
        CHECK(finding.elementId == kWrongRow);
        CHECK(finding.text.find("view_not_bound") != std::string::npos);
    }

    // The same with the real table, so the wrong key was the cause.
    TestSupport::ConformanceReport real;
    TestSupport::runHighlightChecks(hooks, real);
    INFO(findingsText(real));
    CHECK(real.findings.empty());
}

}}  // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
