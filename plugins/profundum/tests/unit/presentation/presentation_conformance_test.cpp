// The conformance probe on Profundum's real editor (Krate Demo Phase 17, plan section 3.15; SC-005, SC-014).
//
// What the views show comes from the oracle, never from the code under test. The plugin's row table is used only to
// make an apply fail: the open editor is bound again with a key that no view has.

#include "presentation_oracle.h"
#include "presentation_session.h"
#include "presentation_test_access.h"
#include "profundum_test_fixture.h"

#include "test_helpers/presentation_conformance_probe.h"

#include "controller/controller.h"
#include "controller/presentation_schema.h"
#include "plugin_ids.h"
#include "presentation/helper/presentation_element_table.h"
#include "presentation/helper/presentation_overlays.h"
#include "presentation/helper/presentation_test_seams.h"
#include "presentation/presentation_contract.h"
#include "ui/panel_sub_controller.h"

#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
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
#include <initializer_list>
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

using namespace ProfundumPluginTest;

namespace {

namespace TestSupport = Krate::TestSupport;

using Access = Presentation::PresentationTestAccess;
using Presentation::ActionType;
using Presentation::ElementRow;
using Presentation::ElementType;
using Presentation::PresentationLockProbe;
using Presentation::PresentationUiThreadCheck;
using Steinberg::Vst::ParamID;

/// Parameters by identifier, with normalized values.
using ParameterValues = std::vector<std::pair<std::uint32_t, double>>;

// ==============================================================================
// Rows with a wrong key
// ==============================================================================

/// The plugin's rows, but this one finds no view.
[[nodiscard]] std::vector<ElementRow> rowsWithWrongKey(std::string_view elementId) {
    const std::span<const ElementRow> real = ::Profundum::presentationTable().rows;
    std::vector<ElementRow> rows(real.begin(), real.end());
    INFO("the row of " << elementId);
    const auto wrong = std::ranges::find(rows, elementId, &ElementRow::id);
    REQUIRE(wrong != rows.end());
    REQUIRE(wrong->rect != Presentation::RectSource::UnionOfChildren);  // such a row has no key
    wrong->key.controlTag = ::Profundum::UI::kSessionTagBase - 1;       // no control has it
    return rows;
}

// ==============================================================================
// Names that no document may hold
// ==============================================================================

/// Control-tag names that are also titles of parameters: the schema rightly holds them, no other document does.
constexpr std::array<std::string_view, 3> kTagNamesInTitles{"Character", "Mass", "Polyphony"};

/// View classes that editor.uidesc does not name itself.
constexpr std::array<std::string_view, 31> kOtherViewClasses{
    // VSTGUI
    "CControl", "CDataBrowser", "CFrame", "CKnob", "CLayeredViewContainer", "CScrollView", "CScrollbar", "CSlider",
    "CSplashScreen", "CTextButton", "GenericOptionMenu", "UIViewSwitchContainer", "VST3Editor",
    // Profundum and the shared UI it uses
    "HarmonicBarView", "SpreadCurveView", "MorphIndicatorSlider", "OffsetRingKnob", "ProfundumPanelSubController",
    "PresentationHighlightView", "PresentationTooltipView", "ADSRExpandedOverlayView", "KrateVST3Editor",
    "OutlineBrowserButton", "PresetBrowserView", "SavePresetDialogView", "UpdateBannerView", "ZoomOptionMenu",
    "ZoomSegmentButton", "CheckForUpdatesButton", "VersionLabel", "PresentationShadeView"};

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

/// The names that Profundum_PresentationBounds forbids. Its numbers of the session tags, 9000 to 9999, are not here: the
/// probe learns the tags from the live views, and looks for them only in texts, where no sequence number stands.
[[nodiscard]] std::vector<std::string> internalNames() {
    std::ifstream in(std::string(PROFUNDUM_RESOURCES_DIR) + "/editor.uidesc", std::ios::binary);
    REQUIRE(in.is_open());
    const std::string uidesc{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};

    std::set<std::string> names = valuesAfter(uidesc, "<control-tag name=\"");
    for (const std::string_view name : kTagNamesInTitles) {
        INFO(name);
        REQUIRE(names.erase(std::string(name)) == 1);
    }
    REQUIRE_FALSE(names.empty());
    std::set<std::string> labels = valuesAfter(uidesc, " uidesc-label=\"");
    std::erase_if(labels, [](const std::string& label) { return label.find('-') == std::string::npos; });
    REQUIRE_FALSE(labels.empty());
    names.insert(labels.begin(), labels.end());
    const std::set<std::string> classes = valuesAfter(uidesc, " class=\"");
    REQUIRE(classes.contains("COptionMenu"));
    names.insert(classes.begin(), classes.end());
    const std::set<std::string> customViews = valuesAfter(uidesc, " custom-view-name=\"");
    REQUIRE_FALSE(customViews.empty());
    names.insert(customViews.begin(), customViews.end());
    names.insert(kOtherViewClasses.begin(), kOtherViewClasses.end());
    return {names.begin(), names.end()};
}

// ==============================================================================
// Behind the hooks
// ==============================================================================

/// The text without white space: a tooltip box wraps its text, which changes nothing else.
[[nodiscard]] std::string withoutSpaces(std::string text) {
    std::erase_if(text, [](char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; });
    return text;
}

/// Automated in every block. Without steps, so that a control shows exactly what the host has set.
constexpr std::array<ParamID, 4> kAutomatedParameters{::Profundum::kMacroWeightId, ::Profundum::kMassId,
                                                      ::Profundum::kCoreDepthId, ::Profundum::kFoldAmountId};

/// What the session does not have: a processor with its audio, the counters by thread, the rows of a failing apply and
/// the present scale. UI thread, except processBlock.
class ProfundumConformanceHost {
public:
    explicit ProfundumConformanceHost(PresentationSession& session) : session_(&session) {
        PresentationLockProbe::clearProbe();
        session_->setClock(std::chrono::steady_clock::now());  // from here on only advanceClock moves it
        REQUIRE(fixture_.prepare(kSampleRate, kBlockSamples) == Steinberg::kResultOk);
        changes_.reserve(kAutomatedParameters.size());
    }
    ~ProfundumConformanceHost() { PresentationLockProbe::clearProbe(); }  // it is process-wide
    ProfundumConformanceHost(const ProfundumConformanceHost&) = delete;
    ProfundumConformanceHost& operator=(const ProfundumConformanceHost&) = delete;
    ProfundumConformanceHost(ProfundumConformanceHost&&) = delete;
    ProfundumConformanceHost& operator=(ProfundumConformanceHost&&) = delete;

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

    /// The window rectangle comes from the zoom and the scale that were asked for, not from the frame's transform.
    [[nodiscard]] std::optional<TestSupport::ShownRect> shownRect(std::string_view elementId) const {
        const std::optional<VSTGUI::CRect> design = expectedRectIfShown(*session_, elementId);
        if (!design.has_value()) {
            return std::nullopt;
        }
        const double factor = zoomPercent_ / 100.0 * contentScale_;
        return TestSupport::ShownRect{.design = *design,
                                      .window = VSTGUI::CRect(design->left * factor, design->top * factor,
                                                              design->right * factor, design->bottom * factor)};
    }

    /// The element's rectangle, also of a look that draws more. The window rectangle is where the frame draws it.
    [[nodiscard]] std::vector<TestSupport::ShownRect> drawnHighlights() const {
        const VSTGUI::CFrame& frame = openFrame();
        std::vector<TestSupport::ShownRect> drawn;
        frame.forEachChild([&drawn, &frame](VSTGUI::CView* child) {
            const auto* const highlight = dynamic_cast<const Presentation::PresentationHighlightView*>(child);
            if (highlight != nullptr && highlight->isVisible()) {
                TestSupport::ShownRect rect{.design = highlight->elementRect(), .window = highlight->elementRect()};
                frame.getTransform().transform(rect.window);
                drawn.push_back(rect);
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
        constexpr std::array<std::string_view, 2> kPages{"page.main", "page.advanced"};
        constexpr std::array<std::string_view, 3> kTabs{"page.sections", "page.modulation", "page.settings"};
        if (const auto page = std::ranges::find(kPages, tabId); page != kPages.end()) {
            userSelectPage(*session_, static_cast<int>(page - kPages.begin()));
            return;
        }
        INFO("the tab " << tabId);
        const auto tab = std::ranges::find(kTabs, tabId);
        REQUIRE(tab != kTabs.end());
        userSelectTab(*session_, static_cast<int>(tab - kTabs.begin()));
    }

    // ---- A failing apply ----

    void failApplyOn(std::string_view elementId) {
        failingRows_ = rowsWithWrongKey(elementId);
        Access::rebind(session_->controller(), failingRows_);
    }

    void stopFailing() const { Access::rebind(session_->controller(), ::Profundum::presentationTable().rows); }

    // ---- The controller ----

    [[nodiscard]] std::uint32_t referenceCount() const {
        session_->controller().addRef();
        return session_->controller().release();
    }

    // ---- Audio ----

    void startProcessing() const { static_cast<void>(fixture_.proc->setProcessing(1)); }

    /// The audio thread, so no Catch2 macro. A melody, and every automated parameter in each block.
    void processBlock() {
        const std::uint64_t block = lastBlock_.load(std::memory_order_relaxed) + 1;
        if (block % kBlocksPerNote == 1) {
            heldPitch_ = kChord4.at(static_cast<std::size_t>(block / kBlocksPerNote) % kChord4.size());
            events_.addNoteOn(*heldPitch_, 0.8F);
        } else if (block % kBlocksPerNote == kBlocksHeld) {
            releaseNote();
        }
        for (std::size_t i = 0; i < kAutomatedParameters.size(); ++i) {
            changes_.addQueue(kAutomatedParameters.at(i)).addTestPoint(0, automatedValue(i, block));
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

    [[nodiscard]] ParameterValues parameterValues() const {
        ::Profundum::Controller& controller = session_->controller();
        ParameterValues values;
        for (Steinberg::int32 i = 0; i < controller.getParameterCount(); ++i) {
            Steinberg::Vst::ParameterInfo info{};
            REQUIRE(controller.getParameterInfo(i, info) == Steinberg::kResultOk);
            values.emplace_back(info.id, controller.getParamNormalized(info.id));
        }
        return values;
    }

    [[nodiscard]] std::vector<std::uint8_t> componentState() const {
        std::vector<std::uint8_t> state;
        for (const std::byte byte : writeV2Stream(*fixture_.proc)) {
            state.push_back(std::to_integer<std::uint8_t>(byte));
        }
        return state;
    }

    [[nodiscard]] const ParameterValues& automatedValues() const { return automated_; }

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
    static constexpr std::uint64_t kBlocksPerNote = 32;
    static constexpr std::uint64_t kBlocksHeld = 24;

    /// Another one in each block, and never an end of the range.
    [[nodiscard]] static double automatedValue(std::size_t index, std::uint64_t block) {
        return static_cast<double>((block + 16 * index) % 63 + 1) / 64.0;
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
        if (heldPitch_.has_value()) {
            events_.addNoteOff(*heldPitch_);
            heldPitch_.reset();
        }
    }

    /// Not ProcessorFixture::processBlock(), which asserts on the thread that calls it.
    void render() {
        std::array<float*, 2> channels{fixture_.audioL(), fixture_.audioR()};
        Steinberg::Vst::AudioBusBuffers out{};
        out.numChannels = 2;
        out.channelBuffers32 = channels.data();

        Steinberg::Vst::ProcessData data{};
        data.processMode = Steinberg::Vst::kRealtime;
        data.symbolicSampleSize = Steinberg::Vst::kSample32;
        data.numSamples = kBlockSamples;
        data.numOutputs = 1;
        data.outputs = &out;
        data.inputEvents = &events_;
        data.inputParameterChanges = &changes_;
        if (fixture_.proc->process(data) != Steinberg::kResultOk) {
            processFailed_ = true;
        }
        events_.clear();
        changes_.clear();
    }

    PresentationSession* session_;
    int zoomPercent_ = 100;
    double contentScale_ = 1.0;
    std::vector<ElementRow> failingRows_;  // the open editor refers to them until it is bound again
    std::thread::id audioThread_;

    // The audio thread's while it runs, but for the atomic.
    ProcessorFixture fixture_;
    Krate::Test::EventList events_;
    MultiParamChanges changes_;
    std::optional<Steinberg::int16> heldPitch_;
    bool processFailed_ = false;
    std::atomic<std::uint64_t> lastBlock_{0};

    std::uint64_t deliveredBlock_ = 0;
    ParameterValues automated_;
};

/// All sixteen rows. Call it once for each session, while its controller is initialised and its editor closed. The
/// session must outlive the hooks.
[[nodiscard]] TestSupport::PresentationConformanceHooks hooksOf(PresentationSession& session) {
    const auto host = std::make_shared<ProfundumConformanceHost>(session);
    TestSupport::PresentationConformanceHooks hooks;
    hooks.openEditor = [host] { return host->openEditor(); };
    hooks.closeEditor = [&session] { session.closeEditor(); };
    hooks.tick = [host] { host->tick(); };
    hooks.transport = [&session] { return session.transport(); };
    hooks.takeEvents = [&session] { return session.takeEventDocuments(); };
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
    hooks.reinitializeController = [&session] { session.reinitialize(); };
    hooks.referenceCount = [host] { return host->referenceCount(); };
    hooks.audio.startProcessing = [host] { host->startProcessing(); };
    hooks.audio.processBlock = [host] { host->processBlock(); };
    hooks.audio.stopProcessing = [host] { host->stopProcessing(); };
    hooks.audio.parameterValues = [host] { return host->parameterValues(); };
    hooks.audio.componentState = [host] { return host->componentState(); };
    hooks.audio.hostEdits = [&session] { return session.edits().size(); };
    hooks.audio.automatedValues = [host] { return host->automatedValues(); };
    hooks.counters = [] { return ProfundumConformanceHost::counters(); };
    hooks.setAudioThread = [host](std::thread::id audioThread) { host->setAudioThread(audioThread); };
    hooks.violateAudioLock = [host] { host->violateAudioLock(); };
    hooks.violateUiThread = [] { ProfundumConformanceHost::violateUiThread(); };
    hooks.forbiddenNames = internalNames();
    hooks.forbiddenOutsideSchema.assign(kTagNamesInTitles.begin(), kTagNamesInTitles.end());
    return hooks;
}

// ==============================================================================
// Reading the report
// ==============================================================================

/// The contract's words for these.
template <class Enum>
[[nodiscard]] std::set<std::string> wireNames(std::initializer_list<Enum> values) {
    std::set<std::string> names;
    for (const Enum value : values) {
        names.emplace(Presentation::toWireName(value));
    }
    return names;
}

/// What the report counted at least once.
[[nodiscard]] std::set<std::string> countedNames(const std::map<std::string, std::size_t>& counts) {
    std::set<std::string> names;
    for (const auto& [name, count] : counts) {
        if (count > 0) {
            names.insert(name);
        }
    }
    return names;
}

[[nodiscard]] std::string findingsText(const TestSupport::ConformanceReport& report) {
    std::string text;
    for (const TestSupport::ConformanceFinding& finding : report.findings) {
        text += finding.check + " [" + finding.elementId + "] " + finding.text + "\n";
    }
    return text;
}

}  // namespace

// ==============================================================================
// SC-005
// ==============================================================================

TEST_CASE("Profundum_PresentationConformance", "[profundum][presentation][conformance]") {
    PresentationSession session({.editor = SessionEditor::None});  // the probe opens the editor itself
    const TestSupport::PresentationConformanceHooks hooks = hooksOf(session);

    TestSupport::ConformanceReport report;
    TestSupport::checkPresentationConformance(hooks, report);

    // By hand: what Profundum has. No panel, no scroll container, no `expand`, `collapse` and `scroll_to`.
    CHECK(countedNames(report.types) == wireNames({ElementType::Tab, ElementType::Section, ElementType::Control,
                                                   ElementType::Popup, ElementType::Region, ElementType::Tooltip}));
    CHECK(countedNames(report.actions) ==
          wireNames({ActionType::Select, ActionType::Open, ActionType::Close, ActionType::Highlight,
                     ActionType::ClearHighlight, ActionType::ShowTooltip, ActionType::HideTooltip}));
    CHECK(report.checks["schema.composite"] >= 2);  // section.motion and section.morph_modulation
}

// ==============================================================================
// SC-014
// ==============================================================================

TEST_CASE("Profundum_PresentationWrongKey", "[profundum][presentation][conformance]") {
    // Not in section.motion or section.morph_modulation, whose rectangles are the union of their children.
    constexpr std::string_view kWrongRow = "the_mass.core_depth";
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
