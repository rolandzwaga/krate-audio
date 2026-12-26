// Krate Demo Phase 11: parameters, threads and automation of the Presentation API
// (SC-019, SC-020, SC-021).
//
// Catch2 assertions run on the test thread only, which is the plugin's UI thread. The request thread and the audio
// thread hand their results back, and the test thread asserts. No case asserts a duration: the 10 s guards only turn a
// hang into a red.

#include "presentation_session.h"
#include "profundum_test_fixture.h"
#include "ui_tree_helpers.h"

#include "plugin_ids.h"
#include "presentation/helper/presentation_test_seams.h"
#include "presentation/presentation_contract.h"
#include "presentation/vst3/presentation_host_adapter.h"

#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/cview.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <optional>
#include <stdexcept>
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

using Presentation::ActionType;
using Presentation::ElementDefinition;
using Presentation::ElementType;
using Presentation::OperationId;
using Presentation::OperationStatus;
using Presentation::PresentationLockProbe;
using Presentation::PresentationLockStats;
using Presentation::PresentationUiThreadCheck;
using Steinberg::Vst::ParamID;
using Steinberg::Vst::ParameterInfo;
using Steinberg::Vst::ParamValue;

constexpr std::chrono::seconds kHangGuard{10};  // per wait
constexpr int kOperations = 1000;               // SC-020
constexpr std::size_t kMaxInFlight = 64;        // well below the 256 the plugin accepts and keeps
constexpr double kSampleRate = 48000.0;
constexpr Steinberg::int32 kAudioBlock = 128;

/// The value of an optional that has to hold one. clang-tidy cannot see that a failed REQUIRE ends the case, hence the
/// second check, which never fires.
template <class T>
[[nodiscard]] const T& valueOf(const std::optional<T>& value) {
    REQUIRE(value.has_value());
    if (!value.has_value()) {
        throw std::logic_error("valueOf: REQUIRE did not end the case");
    }
    return *value;
}
template <class T>
void valueOf(const std::optional<T>&& value) = delete;  // the reference would dangle

[[nodiscard]] bool isAdmitted(OperationStatus status) {
    return status == OperationStatus::Accepted || status == OperationStatus::Pending;
}

[[nodiscard]] bool isTerminal(OperationStatus status) {
    return status == OperationStatus::Completed || status == OperationStatus::Failed ||
           status == OperationStatus::Cancelled;
}

void requireOperationsAvailable(PresentationSession& session) {
    const Presentation::LifecycleResponse response = session.lifecycle();
    REQUIRE(valueOf(response.result).operationsAvailable);
}

// ==============================================================================
// Every action of every element, on the UI thread (SC-019)
// ==============================================================================

/// The normalized value of every registered parameter, in registration order.
[[nodiscard]] std::vector<ParamValue> registeredValues(::Profundum::Controller& controller) {
    std::vector<ParamValue> values;
    for (Steinberg::int32 i = 0; i < controller.getParameterCount(); ++i) {
        ParameterInfo info{};
        REQUIRE(controller.getParameterInfo(i, info) == Steinberg::kResultOk);
        values.push_back(controller.getParamNormalized(info.id));
    }
    return values;
}

/// Gives the processor and the controller the same state, in which the parameters a user can set are away from their
/// defaults: a reset of parameters would show. The Edit Target is left alone, it only chooses what is displayed.
void applyNonDefaultState(PresentationSession& session, ProcessorFixture& fixture) {
    constexpr std::size_t kBlock = 512;
    ::Profundum::Controller& controller = session.controller();
    REQUIRE(fixture.prepare(kSampleRate, static_cast<Steinberg::int32>(kBlock)) == Steinberg::kResultOk);

    MultiParamChanges changes;
    std::vector<ParamValue> defaults;
    for (Steinberg::int32 i = 0; i < controller.getParameterCount(); ++i) {
        ParameterInfo info{};
        REQUIRE(controller.getParameterInfo(i, info) == Steinberg::kResultOk);
        defaults.push_back(info.defaultNormalizedValue);
        const bool settable = (info.flags & (ParameterInfo::kIsReadOnly | ParameterInfo::kIsHidden)) == 0;
        if (settable && info.id != ::Profundum::kMorphEditTargetId) {
            changes.addQueue(info.id).addTestPoint(0, info.defaultNormalizedValue < 0.5 ? 0.75 : 0.25);
        }
    }
    fixture.ensureCapture(2 * kBlock);
    REQUIRE(fixture.processBlock(kBlock, nullptr, &changes) == Steinberg::kResultOk);
    REQUIRE(fixture.processBlock(kBlock) == Steinberg::kResultOk);

    const StateBytes bytes = writeV2Stream(*fixture.proc);
    REQUIRE_FALSE(bytes.empty());
    const auto stream = memoryStreamOf(bytes);
    REQUIRE(controller.setComponentState(stream) == Steinberg::kResultOk);

    const std::vector<ParamValue> values = registeredValues(controller);
    std::size_t changed = 0;
    for (std::size_t i = 0; i < values.size(); ++i) {
        changed += std::abs(values[i] - defaults[i]) > 1e-6 ? 1U : 0U;
    }
    REQUIRE(2 * changed > values.size());
}

/// Performs actions in batches, waits for each batch to complete, and compares every parameter after each one.
class ActionSweep {
public:
    ActionSweep(PresentationSession& session, const std::vector<ElementDefinition>& elements)
        : session_(session), elements_(elements), before_(registeredValues(session.controller())) {}

    /// Every action the element lists, in its order, on the page that shows the element.
    void performAll(const ElementDefinition& element) {
        show(tabsAbove(element));
        for (const ActionType action : element.actions) {
            submit(element.elementId, action);
            ++performed_;
            // The next request needs the page of a select, and a close that comes too early supersedes a menu's open.
            if (action == ActionType::Select || action == ActionType::Open || pending_.size() >= kMaxInFlight) {
                settle();
            }
        }
        if (element.type == ElementType::Tab) {
            shownTabs_.clear();
        }
    }

    /// Every pending operation has completed, and no parameter has moved.
    void settle() {
        for (const OperationId operationId : pending_) {
            const auto deadline = std::chrono::steady_clock::now() + kHangGuard;
            while (!hasCompleted(operationId)) {
                REQUIRE(std::chrono::steady_clock::now() < deadline);
                session_.drain();
            }
        }
        pending_.clear();
        REQUIRE(registeredValues(session_.controller()) == before_);
    }

    /// The same for an operation that performAll did not request.
    void settle(OperationId operationId) {
        pending_.push_back(operationId);
        settle();
    }

    [[nodiscard]] std::size_t performed() const { return performed_; }

private:
    void submit(const std::string& elementId, ActionType action) {
        INFO(Presentation::toWireName(action) << " " << elementId);
        const Presentation::ActionResponse response = session_.perform(elementId, action);
        INFO("error: " << (response.error.has_value() ? response.error->message : std::string("none")));
        REQUIRE(isAdmitted(response.status));
        pending_.push_back(response.operationId);
    }

    /// false while it runs; any other end than completed fails the case.
    [[nodiscard]] bool hasCompleted(OperationId operationId) {
        const Presentation::OperationStatusResponse response = session_.operation(operationId);
        const Presentation::OperationRecord& record = valueOf(response.result);
        if (!isTerminal(record.status)) {
            return false;
        }
        INFO("operation " << operationId << " on " << record.elementId.value_or("no element"));
        INFO("error: " << (record.error.has_value() ? record.error->message : std::string("none")));
        REQUIRE(record.status == OperationStatus::Completed);
        return true;
    }

    /// The tabs the element is under, the outermost first.
    [[nodiscard]] std::vector<std::string> tabsAbove(const ElementDefinition& element) const {
        std::vector<std::string> tabs;
        std::optional<std::string> parent = element.parent;
        while (parent.has_value()) {
            const auto found = std::ranges::find(elements_, *parent, &ElementDefinition::elementId);
            REQUIRE(found != elements_.end());
            if (found->type == ElementType::Tab) {
                tabs.insert(tabs.begin(), found->elementId);
            }
            parent = found->parent;
        }
        return tabs;
    }

    void show(const std::vector<std::string>& tabs) {
        if (tabs == shownTabs_) {
            return;
        }
        settle();
        for (const std::string& tab : tabs) {
            submit(tab, ActionType::Select);
            settle();
        }
        shownTabs_ = tabs;
    }

    // NOLINTBEGIN(cppcoreguidelines-avoid-const-or-ref-data-members): bound to both for life, never copied
    PresentationSession& session_;
    const std::vector<ElementDefinition>& elements_;
    // NOLINTEND(cppcoreguidelines-avoid-const-or-ref-data-members)
    std::vector<ParamValue> before_;
    std::vector<OperationId> pending_;
    std::vector<std::string> shownTabs_;  // empty = unknown
    std::size_t performed_ = 0;
};

constexpr std::array<ActionType, 10> kAllActions{
    ActionType::Select,   ActionType::Open,      ActionType::Close,          ActionType::Expand,
    ActionType::Collapse, ActionType::Highlight, ActionType::ClearHighlight, ActionType::ShowTooltip,
    ActionType::HideTooltip, ActionType::ScrollTo};

constexpr std::array<ElementType, 6> kExposedTypes{ElementType::Tab,   ElementType::Section, ElementType::Control,
                                                   ElementType::Popup, ElementType::Region,  ElementType::Tooltip};

/// 5 tabs, 14 sections, 96 controls, 14 popups, 18 regions and 128 tooltips (SC-002), with the actions of their types.
constexpr std::size_t kListedActions = 5 * 3 + 14 * 2 + 96 * 2 + 14 * 4 + 18 * 2 + 128 * 2;
/// What one element of each type does not list: 7 + 8 + 8 + 6 + 8 + 8 of the 10 actions.
constexpr std::size_t kRefusedActions = 45;

// ==============================================================================
// Operations from another thread (SC-020, SC-021)
// ==============================================================================

struct IssueStep {
    std::string_view elementId;
    ActionType action = ActionType::Select;
    bool settle = false;  // wait for everything in flight before the next request
};

/// Every operation of it completes: a page is settled before its elements are used.
constexpr std::array<IssueStep, 21> kPagesRound{{
    {.elementId = "page.main", .action = ActionType::Select, .settle = true},
    {.elementId = "the_mass.core_depth", .action = ActionType::Highlight},
    {.elementId = "section.the_mass", .action = ActionType::Highlight},
    {.elementId = "the_mass.core_depth.tooltip", .action = ActionType::ShowTooltip},
    {.elementId = "the_mass.core_depth", .action = ActionType::ClearHighlight},
    {.elementId = "the_mass.harmonic_display.tooltip", .action = ActionType::ShowTooltip},
    {.elementId = "the_mass.harmonic_display.tooltip", .action = ActionType::HideTooltip},
    {.elementId = "section.the_mass", .action = ActionType::ClearHighlight},
    {.elementId = "header.preset_browser", .action = ActionType::Open},
    {.elementId = "header.preset_browser", .action = ActionType::Close},
    {.elementId = "header.page_switch", .action = ActionType::Highlight},
    {.elementId = "page.sections", .action = ActionType::Select},
    {.elementId = "page.advanced", .action = ActionType::Select, .settle = true},
    {.elementId = "core_spectrum.core_depth", .action = ActionType::Highlight},
    {.elementId = "core_spectrum.core_depth.tooltip", .action = ActionType::ShowTooltip},
    {.elementId = "core_spectrum.core_depth.tooltip", .action = ActionType::HideTooltip},
    {.elementId = "stereo_output.spread_curve", .action = ActionType::Highlight},
    {.elementId = "stereo_output.spread_curve", .action = ActionType::ClearHighlight},
    {.elementId = "core_spectrum.core_depth", .action = ActionType::ClearHighlight},
    {.elementId = "page.modulation", .action = ActionType::Select},
    {.elementId = "header.page_switch", .action = ActionType::ClearHighlight},
}};

/// The menu's open is settled, so that nothing supersedes it.
constexpr std::array<IssueStep, 3> kMenuRound{{
    {.elementId = "page.main", .action = ActionType::Select, .settle = true},
    {.elementId = "the_anchor.anchor_waveform", .action = ActionType::Open, .settle = true},
    {.elementId = "the_anchor.anchor_waveform", .action = ActionType::Close},
}};

/// One menu for every four rounds over the pages, because a menu completes only after its fade.
[[nodiscard]] std::vector<IssueStep> issueCycle() {
    std::vector<IssueStep> cycle;
    for (int round = 0; round < 4; ++round) {
        cycle.insert(cycle.end(), kPagesRound.begin(), kPagesRound.end());
    }
    cycle.insert(cycle.end(), kMenuRound.begin(), kMenuRound.end());
    return cycle;
}

struct IssuerReport {
    int issued = 0;
    int completed = 0;
    int rejected = 0;          // the response is neither accepted nor pending
    int failed = 0;            // ended, but not as completed
    bool stopped = false;      // a wait passed its hang guard, the case unwound, or the thread threw
    std::string firstProblem;  // for the failure message
};

/// Issues operations from its own thread through the host adapter, as a control server does. No Catch2 macro in run().
class OperationIssuer {
public:
    /// The adapter belongs to the UI thread, which creates and destroys it; its calls are allowed from any thread.
    OperationIssuer(Presentation::PresentationHostAdapter& adapter, int operations)
        : adapter_(adapter), operations_(operations), cycle_(issueCycle()) {
        thread_ = std::thread([this] {
            runGuarded();
            done_.store(true, std::memory_order_release);
        });
    }
    ~OperationIssuer() {
        abort_.store(true, std::memory_order_release);
        join();
    }
    OperationIssuer(const OperationIssuer&) = delete;
    OperationIssuer& operator=(const OperationIssuer&) = delete;
    OperationIssuer(OperationIssuer&&) = delete;
    OperationIssuer& operator=(OperationIssuer&&) = delete;

    [[nodiscard]] bool done() const { return done_.load(std::memory_order_acquire); }

    /// Joins, then requires that every operation was accepted and completed.
    void requireAllCompleted() {
        join();
        INFO("first problem: " << report_.firstProblem);
        REQUIRE_FALSE(report_.stopped);
        REQUIRE(report_.rejected == 0);
        REQUIRE(report_.failed == 0);
        REQUIRE(report_.issued == operations_);
        REQUIRE(report_.completed == operations_);
    }

private:
    void join() {
        if (thread_.joinable()) {
            thread_.join();
        }
    }

    void noteProblem(std::string text) {
        if (report_.firstProblem.empty()) {
            report_.firstProblem = std::move(text);
        }
    }

    void runGuarded() {
        try {
            run();
        } catch (const std::exception& error) {
            report_.stopped = true;
            noteProblem(std::string("the request thread threw: ") + error.what());
        } catch (...) {
            report_.stopped = true;
            noteProblem("the request thread threw");
        }
    }

    void run() {
        for (int i = 0; i < operations_; ++i) {
            const IssueStep& step = cycle_[static_cast<std::size_t>(i) % cycle_.size()];
            issue(step);
            if (!retireDownTo(step.settle ? 0 : kMaxInFlight - 1)) {
                return;
            }
        }
        static_cast<void>(retireDownTo(0));
    }

    void issue(const IssueStep& step) {
        Presentation::ActionRequest request;
        request.elementId = std::string(step.elementId);
        request.action = step.action;
        const auto answer = adapter_.performPresentationAction(request);
        ++report_.issued;
        if (answer.response.has_value() && isAdmitted(answer.response->status)) {
            inFlight_.push_back(answer.response->operationId);
            return;
        }
        ++report_.rejected;
        std::string text = std::string(Presentation::toWireName(step.action)) + " " + request.elementId + " refused";
        if (answer.response.has_value() && answer.response->error.has_value()) {
            text += ": " + answer.response->error->message;
        }
        noteProblem(std::move(text));
    }

    /// Waits for the oldest operations until at most `left` are in flight. false when the run has to stop.
    [[nodiscard]] bool retireDownTo(std::size_t left) {
        while (inFlight_.size() > left) {
            const OperationId operationId = inFlight_.front();
            const std::optional<OperationStatus> status = waitTerminal(operationId);
            if (!status.has_value()) {
                report_.stopped = true;
                noteProblem("operation " + std::to_string(operationId) + " did not end");
                return false;
            }
            inFlight_.pop_front();
            if (*status == OperationStatus::Completed) {
                ++report_.completed;
            } else {
                ++report_.failed;
                noteProblem("operation " + std::to_string(operationId) + " ended " +
                            std::string(Presentation::toWireName(*status)));
            }
        }
        return true;
    }

    [[nodiscard]] std::optional<OperationStatus> waitTerminal(OperationId operationId) {
        const auto deadline = std::chrono::steady_clock::now() + kHangGuard;
        for (;;) {
            const auto answer = adapter_.getOperationStatus(operationId);
            if (answer.response.has_value() && answer.response->result.has_value() &&
                isTerminal(answer.response->result->status)) {
                return answer.response->result->status;
            }
            if (abort_.load(std::memory_order_acquire) || std::chrono::steady_clock::now() >= deadline) {
                return std::nullopt;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    Presentation::PresentationHostAdapter& adapter_;
    int operations_;
    std::vector<IssueStep> cycle_;
    std::deque<OperationId> inFlight_;
    IssuerReport report_;  // the request thread's until join()
    std::atomic<bool> abort_{false};
    std::atomic<bool> done_{false};
    std::thread thread_;
};

// ==============================================================================
// The audio thread (SC-020)
// ==============================================================================

/// The probe is process-wide: the case starts it from zero and leaves it without an audio thread.
class LockProbeScope {
public:
    LockProbeScope() { PresentationLockProbe::clearProbe(); }
    ~LockProbeScope() { PresentationLockProbe::clearProbe(); }
    LockProbeScope(const LockProbeScope&) = delete;
    LockProbeScope& operator=(const LockProbeScope&) = delete;
    LockProbeScope(LockProbeScope&&) = delete;
    LockProbeScope& operator=(LockProbeScope&&) = delete;
};

/// process() in a loop on its own thread, which the lock probe counts as the audio thread: a melody, and automation in
/// every block. It releases its note and renders the release before it ends. No Catch2 macro in run().
class AudioLoop {
public:
    explicit AudioLoop(ProcessorFixture& fixture) : fixture_(fixture) {
        changes_.reserve(kRamped.size());
        thread_ = std::thread([this] { run(); });
    }
    ~AudioLoop() { stop(); }
    AudioLoop(const AudioLoop&) = delete;
    AudioLoop& operator=(const AudioLoop&) = delete;
    AudioLoop(AudioLoop&&) = delete;
    AudioLoop& operator=(AudioLoop&&) = delete;

    void stop() {
        stop_.store(true, std::memory_order_release);
        if (thread_.joinable()) {
            thread_.join();
        }
    }

    [[nodiscard]] std::uint64_t blocks() const { return blocks_.load(std::memory_order_acquire); }

    /// The audio thread takes a presentation mutex once exclusively and once shared. false when it did not get there.
    [[nodiscard]] bool takeLocksOnAudioThread() {
        locksRequested_.store(true, std::memory_order_release);
        const auto deadline = std::chrono::steady_clock::now() + kHangGuard;
        while (!locksTaken_.load(std::memory_order_acquire)) {
            if (std::chrono::steady_clock::now() >= deadline) {
                return false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return true;
    }

    // After stop().
    [[nodiscard]] bool processFailed() const { return processFailed_; }
    [[nodiscard]] bool noteHeld() const { return heldPitch_.has_value(); }
    [[nodiscard]] float peak() const { return peak_; }

private:
    static constexpr std::uint64_t kBlocksPerNote = 32;
    static constexpr std::uint64_t kBlocksHeld = 24;
    static constexpr std::array<ParamID, 4> kRamped{::Profundum::kMacroWeightId, ::Profundum::kMassId,
                                                    ::Profundum::kCoreDepthId, ::Profundum::kFoldAmountId};

    void run() {
        PresentationLockProbe::setAudioThread(std::this_thread::get_id());
        for (std::uint64_t block = 0; !stop_.load(std::memory_order_acquire); ++block) {
            events_.clear();
            changes_.clear();
            if (block % kBlocksPerNote == 0) {
                startNote(kChord4[static_cast<std::size_t>(block / kBlocksPerNote) % kChord4.size()]);
            } else if (block % kBlocksPerNote == kBlocksHeld) {
                releaseNote();
            }
            for (std::size_t i = 0; i < kRamped.size(); ++i) {
                changes_.addQueue(kRamped[i]).addTestPoint(0, static_cast<double>((block + 16 * i) % 65) / 64.0);
            }
            render();
            if (locksRequested_.load(std::memory_order_acquire) && !locksTaken_.load(std::memory_order_relaxed)) {
                takeBothLocks();
                locksTaken_.store(true, std::memory_order_release);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        events_.clear();
        changes_.clear();
        releaseNote();
        for (int tail = 0; tail < 8; ++tail) {
            render();
            events_.clear();
        }
    }

    void takeBothLocks() {
        seededMutex_.lock();
        seededMutex_.unlock();
        seededMutex_.lock_shared();
        seededMutex_.unlock_shared();
    }

    void startNote(Steinberg::int16 pitch) {
        events_.addNoteOn(pitch, 0.8F);
        heldPitch_ = pitch;
    }

    void releaseNote() {
        if (heldPitch_.has_value()) {
            events_.addNoteOff(*heldPitch_);
            heldPitch_.reset();
        }
    }

    void render() {
        std::array<float*, 2> channels{fixture_.audioL(), fixture_.audioR()};
        Steinberg::Vst::AudioBusBuffers out{};
        out.numChannels = 2;
        out.channelBuffers32 = channels.data();

        Steinberg::Vst::ProcessData data{};
        data.processMode = Steinberg::Vst::kRealtime;
        data.symbolicSampleSize = Steinberg::Vst::kSample32;
        data.numSamples = kAudioBlock;
        data.numOutputs = 1;
        data.outputs = &out;
        data.inputEvents = &events_;
        data.inputParameterChanges = &changes_;
        if (fixture_.proc->process(data) != Steinberg::kResultOk) {
            processFailed_ = true;
        }
        peak_ = std::max(peak_, peakOf({channels[0], static_cast<std::size_t>(kAudioBlock)}));
        blocks_.fetch_add(1, std::memory_order_acq_rel);
    }

    ProcessorFixture& fixture_;
    Krate::Test::EventList events_;
    MultiParamChanges changes_;
    std::optional<Steinberg::int16> heldPitch_;
    float peak_ = 0.0F;
    bool processFailed_ = false;
    Presentation::PresentationTrackedMutex seededMutex_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> locksRequested_{false};
    std::atomic<bool> locksTaken_{false};
    std::atomic<std::uint64_t> blocks_{0};
    std::thread thread_;
};

// ==============================================================================
// Host automation while operations run (SC-021)
// ==============================================================================

struct AutomatedParameter {
    ParamID id = 0;
    std::size_t viewsOnMain = 0;
    std::size_t viewsOnAdvanced = 0;
};

/// 20 parameters: 4 with views on MAIN only, 6 on both pages, 10 on ADVANCED only. The counts are those of
/// editor.uidesc. The Anchor Waveform is not among them: the operations open its menu.
constexpr std::array<AutomatedParameter, 20> kAutomatedParameters{{
    {.id = ::Profundum::kMacroWeightId, .viewsOnMain = 1, .viewsOnAdvanced = 0},
    {.id = ::Profundum::kMacroDarkBrightId, .viewsOnMain = 1, .viewsOnAdvanced = 0},
    {.id = ::Profundum::kMassId, .viewsOnMain = 1, .viewsOnAdvanced = 0},
    {.id = ::Profundum::kMorphPositionId, .viewsOnMain = 2, .viewsOnAdvanced = 0},
    {.id = ::Profundum::kCoreDepthId, .viewsOnMain = 1, .viewsOnAdvanced = 1},
    {.id = ::Profundum::kCoreBodyId, .viewsOnMain = 1, .viewsOnAdvanced = 1},
    {.id = ::Profundum::kCoreEdgeId, .viewsOnMain = 1, .viewsOnAdvanced = 1},
    {.id = ::Profundum::kAnchorLevelId, .viewsOnMain = 1, .viewsOnAdvanced = 1},
    {.id = ::Profundum::kFoldAmountId, .viewsOnMain = 1, .viewsOnAdvanced = 2},
    {.id = ::Profundum::kMotionSourceId, .viewsOnMain = 1, .viewsOnAdvanced = 1},
    {.id = ::Profundum::kCoreShiftId, .viewsOnMain = 0, .viewsOnAdvanced = 1},
    {.id = ::Profundum::kCorePhaseId, .viewsOnMain = 0, .viewsOnAdvanced = 1},
    {.id = ::Profundum::kCharacterId, .viewsOnMain = 0, .viewsOnAdvanced = 1},
    {.id = ::Profundum::kFieldImageModeId, .viewsOnMain = 0, .viewsOnAdvanced = 1},
    {.id = ::Profundum::kFieldSpreadId, .viewsOnMain = 0, .viewsOnAdvanced = 1},
    {.id = ::Profundum::kMotionTargetId, .viewsOnMain = 0, .viewsOnAdvanced = 1},
    {.id = ::Profundum::kMotionDepthId, .viewsOnMain = 0, .viewsOnAdvanced = 1},
    {.id = ::Profundum::kMotionCycleRateId, .viewsOnMain = 0, .viewsOnAdvanced = 1},
    {.id = ::Profundum::kMorphModDecayId, .viewsOnMain = 0, .viewsOnAdvanced = 1},
    {.id = ::Profundum::kAmpSustainId, .viewsOnMain = 0, .viewsOnAdvanced = 1},
}};

[[nodiscard]] bool visibleWithAncestors(const VSTGUI::CView* view) {
    for (; view != nullptr; view = view->getParentView()) {
        if (!view->isVisible()) {
            return false;
        }
    }
    return true;
}

struct BoundViews {
    ParamID id = 0;
    Steinberg::int32 stepCount = 0;
    std::vector<VSTGUI::SharedPointer<VSTGUI::CControl>> views;
};

/// The views of the 20 parameters, checked against the table. MAIN has to show.
[[nodiscard]] std::vector<BoundViews> bindParameters(PresentationSession& session) {
    const std::vector<VSTGUI::CControl*> controls = collectViewsOfType<VSTGUI::CControl>(session.frame());
    std::vector<BoundViews> bound;
    for (const AutomatedParameter& parameter : kAutomatedParameters) {
        INFO("parameter " << parameter.id);
        const Steinberg::Vst::Parameter* object = session.controller().getParameterObject(parameter.id);
        REQUIRE(object != nullptr);
        BoundViews entry{.id = parameter.id, .stepCount = object->getInfo().stepCount, .views = {}};
        std::size_t onMain = 0;
        for (VSTGUI::CControl* control : controls) {
            if (std::cmp_equal(control->getTag(), parameter.id)) {
                entry.views.push_back(VSTGUI::shared(control));
                onMain += visibleWithAncestors(control) ? 1U : 0U;
            }
        }
        REQUIRE(onMain == parameter.viewsOnMain);
        REQUIRE(entry.views.size() == parameter.viewsOnMain + parameter.viewsOnAdvanced);
        bound.push_back(std::move(entry));
    }
    return bound;
}

/// Never the value of the round before; a legal step for a stepped parameter.
[[nodiscard]] double valueInRound(const BoundViews& bound, std::size_t index, std::size_t round) {
    if (bound.stepCount > 0) {
        const auto steps = static_cast<std::size_t>(bound.stepCount);
        return static_cast<double>((round + index) % (steps + 1)) / static_cast<double>(steps);
    }
    return static_cast<double>((round * 7 + index * 13) % 63 + 1) / 64.0;
}

/// The controller and every bound view hold the value of this round. A view holds a float.
void requireShown(PresentationSession& session, const std::vector<BoundViews>& bound, std::size_t round) {
    constexpr double kTolerance = 1e-5;
    std::string stale;
    for (std::size_t i = 0; i < bound.size(); ++i) {
        const double expected = valueInRound(bound[i], i, round);
        const std::string name = "parameter " + std::to_string(bound[i].id);
        if (std::abs(session.controller().getParamNormalized(bound[i].id) - expected) > kTolerance) {
            stale += name + " differs in the controller; ";
        }
        for (const auto& view : bound[i].views) {
            const auto shown = static_cast<double>(view->getValueNormalized());
            if (!view->isAttached() || std::abs(shown - expected) > kTolerance) {
                stale += name + " shows " + std::to_string(shown) + ", not " + std::to_string(expected) + "; ";
            }
        }
    }
    INFO("round " << round << ": " << stale);
    REQUIRE(stale.empty());
}

}  // namespace

// ==============================================================================
// SC-019
// ==============================================================================

TEST_CASE("Profundum_PresentationChangesNoParameter", "[profundum][presentation]") {
    PresentationSession session;
    requireOperationsAvailable(session);

    ProcessorFixture fixture;
    applyNonDefaultState(session, fixture);
    session.drain();
    session.clearEdits();
    const StateBytes stateBefore = writeV2Stream(*fixture.proc);

    const Presentation::SchemaResponse schema = session.schema();
    const std::vector<ElementDefinition>& elements = valueOf(schema.result).elements;
    ActionSweep sweep(session, elements);

    for (const ElementDefinition& element : elements) {
        sweep.performAll(element);
    }
    sweep.settle();
    CHECK(sweep.performed() == kListedActions);

    std::size_t refused = 0;
    for (const ElementType type : kExposedTypes) {
        const auto element = std::ranges::find(elements, type, &ElementDefinition::type);
        REQUIRE(element != elements.end());
        for (const ActionType action : kAllActions) {
            if (std::ranges::find(element->actions, action) != element->actions.end()) {
                continue;
            }
            INFO(Presentation::toWireName(action) << " " << element->elementId);
            const Presentation::ActionResponse response = session.perform(element->elementId, action);
            CHECK(response.status == OperationStatus::Failed);
            CHECK(valueOf(response.error).code == Presentation::ErrorCode::UnsupportedAction);
            ++refused;
        }
    }
    CHECK(refused == kRefusedActions);

    // The three requests that act on more than one element.
    Presentation::StateChangeRequest change;
    change.changes.push_back(
        {.elementId = "page.advanced", .property = Presentation::StateProperty::Selected, .value = true});
    const Presentation::StateChangeResponse changed = session.setState(change);
    REQUIRE(isAdmitted(changed.status));
    sweep.settle(changed.operationId);
    const Presentation::ActionResponse cleared = session.clearAll();
    REQUIRE(isAdmitted(cleared.status));
    sweep.settle(cleared.operationId);
    const Presentation::ActionResponse wasReset = session.reset();
    REQUIRE(isAdmitted(wasReset.status));
    sweep.settle(wasReset.operationId);  // and compares every parameter

    session.drain();
    CHECK(session.edits().empty());
    CHECK(writeV2Stream(*fixture.proc) == stateBefore);
}

// ==============================================================================
// SC-020
// ==============================================================================

TEST_CASE("Profundum_PresentationThreads", "[profundum][presentation]") {
    PresentationSession session;
    requireOperationsAvailable(session);

    ProcessorFixture fixture;
    REQUIRE(fixture.prepare(kSampleRate, kAudioBlock) == Steinberg::kResultOk);
    Presentation::PresentationHostAdapter adapter(&session.controller());
    REQUIRE(adapter.supported());

    const LockProbeScope probe;
    const std::uint64_t violationsBefore = PresentationUiThreadCheck::violations();
    const std::uint64_t checkedBefore = PresentationUiThreadCheck::checked();

    AudioLoop audio(fixture);
    const auto audioDeadline = std::chrono::steady_clock::now() + kHangGuard;
    while (audio.blocks() == 0) {
        REQUIRE(std::chrono::steady_clock::now() < audioDeadline);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    const std::uint64_t blocksBefore = audio.blocks();
    OperationIssuer issuer(adapter, kOperations);
    while (!issuer.done()) {
        session.drain();
    }
    const std::uint64_t blocksAfter = audio.blocks();
    issuer.requireAllCompleted();
    CHECK(blocksAfter > blocksBefore);  // process() ran beside the operations

    CHECK(PresentationUiThreadCheck::violations() == violationsBefore);
    CHECK(PresentationUiThreadCheck::checked() > checkedBefore);
    const PresentationLockStats stats = PresentationLockProbe::stats();
    CHECK(stats.audioAcquisitions == 0);
    CHECK(stats.otherAcquisitions >= static_cast<std::uint64_t>(kOperations));

    // Both counters can count: a view change off the UI thread, and locks on the audio thread.
    PresentationUiThreadCheck::note();
    CHECK(PresentationUiThreadCheck::violations() == violationsBefore);
    {
        const Presentation::ScopedExpectedUiThreadViolation expected;
        std::thread([] { PresentationUiThreadCheck::note(); }).join();
    }
    CHECK(PresentationUiThreadCheck::violations() == violationsBefore + 1);
    REQUIRE(audio.takeLocksOnAudioThread());
    CHECK(PresentationLockProbe::stats().audioAcquisitions == 2);  // one exclusive, one shared

    audio.stop();
    CHECK_FALSE(audio.processFailed());
    CHECK_FALSE(audio.noteHeld());
    CHECK(audio.peak() > 0.0F);
}

// ==============================================================================
// SC-021
// ==============================================================================

TEST_CASE("Profundum_PresentationWithAutomation", "[profundum][presentation]") {
    PresentationSession session;
    requireOperationsAvailable(session);

    const std::vector<BoundViews> bound = bindParameters(session);
    session.clearEdits();
    const std::uint64_t violationsBefore = PresentationUiThreadCheck::violations();
    Presentation::PresentationHostAdapter adapter(&session.controller());
    REQUIRE(adapter.supported());

    std::size_t rounds = 0;
    OperationIssuer issuer(adapter, kOperations);
    while (!issuer.done()) {
        for (std::size_t i = 0; i < bound.size(); ++i) {
            // What a host does with its automation: straight into the controller, on the UI thread.
            REQUIRE(session.controller().setParamNormalized(bound[i].id, valueInRound(bound[i], i, rounds)) ==
                    Steinberg::kResultOk);
        }
        requireShown(session, bound, rounds);
        session.drain();  // the operations of the request thread change views here
        requireShown(session, bound, rounds);
        ++rounds;
    }
    issuer.requireAllCompleted();
    CHECK(rounds >= 2);  // every view has shown more than one value

    CHECK(session.edits().empty());
    CHECK(PresentationUiThreadCheck::violations() == violationsBefore);
}

}} // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
