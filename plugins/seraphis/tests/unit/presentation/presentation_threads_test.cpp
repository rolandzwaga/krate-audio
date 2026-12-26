// Audio and thread cases, SC-030 and SC-031 (specs/krate-demo-phase13/plan.md section 7.2).
//
// Catch2 assertions run on the test thread only, which is the plugin's UI thread. The request thread and the audio
// thread hand their results back, and the test thread asserts. No case asserts a duration: the 10 s guards only turn a
// hang into a red.

#include "presentation_oracle.h"
#include "presentation_session.h"
#include "seraphis_test_fixture.h"

#include "controller/controller.h"
#include "controller/presentation_schema.h"
#include "controller/presentation_test_seams.h"
#include "plugin_ids.h"
#include "presentation/presentation_contract.h"
#include "presentation/vst3/presentation_host_adapter.h"
#include "processor/cloud_frame.h"
#include "ui/cloud_view.h"

#include "pluginterfaces/vst/ivstdataexchange.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/vstparameters.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/vstguibase.h"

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
#include <initializer_list>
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

using namespace SeraphisTest;

namespace {

using ::Seraphis::PresentationLockProbe;
using ::Seraphis::PresentationLockStats;
using ::Seraphis::PresentationUiThreadCheck;
using Presentation::ActionType;
using Presentation::ElementDefinition;
using Presentation::ElementType;
using Presentation::OperationId;
using Presentation::OperationStatus;
using Presentation::PresentationError;
using Steinberg::Vst::ParamID;
using Steinberg::Vst::ParameterInfo;
using Steinberg::Vst::ParamValue;

constexpr std::chrono::seconds kThreadsHangGuard{10};  // per wait
constexpr std::size_t kThreadsMaxInFlight = 64;        // well below the 256 the plugin accepts and keeps
constexpr double kThreadsSampleRate = 48000.0;

/// The value of an optional that has to hold one. clang-tidy cannot see that a failed REQUIRE ends the case, hence the
/// second check, which never fires.
template <class T>
[[nodiscard]] const T& presentValue(const std::optional<T>& value) {
    REQUIRE(value.has_value());
    if (!value.has_value()) {
        throw std::logic_error("presentValue: REQUIRE did not end the case");
    }
    return *value;
}
template <class T>
void presentValue(const std::optional<T>&& value) = delete;  // the reference would dangle

[[nodiscard]] bool wasAdmitted(OperationStatus status) {
    return status == OperationStatus::Accepted || status == OperationStatus::Pending;
}

[[nodiscard]] bool hasEnded(OperationStatus status) {
    return status == OperationStatus::Completed || status == OperationStatus::Failed ||
           status == OperationStatus::Cancelled;
}

[[nodiscard]] std::string outcomeText(OperationStatus status, const std::optional<PresentationError>& error) {
    std::string text(Presentation::toWireName(status));
    if (error.has_value()) {
        text += " (" + std::string(Presentation::toWireName(error->code)) + ", " +
                error->reason.value_or("no reason") + ": " + error->message + ")";
    }
    return text;
}

void requireOperationsWork(PresentationSession& session) {
    const Presentation::LifecycleResponse response = session.lifecycle();
    REQUIRE(presentValue(response.result).operationsAvailable);
}

// ==============================================================================
// Every action of every element, on the UI thread (SC-030)
// ==============================================================================

/// The normalized value of every registered parameter, in registration order.
[[nodiscard]] std::vector<ParamValue> allParameterValues(::Seraphis::Controller& controller) {
    std::vector<ParamValue> values;
    for (Steinberg::int32 i = 0; i < controller.getParameterCount(); ++i) {
        ParameterInfo info{};
        REQUIRE(controller.getParameterInfo(i, info) == Steinberg::kResultOk);
        values.push_back(controller.getParamNormalized(info.id));
    }
    return values;
}

[[nodiscard]] std::vector<char> componentStateBytes(ProcessorFixture& fixture) {
    Steinberg::MemoryStream stream;
    REQUIRE(fixture.proc->getState(&stream) == Steinberg::kResultOk);
    std::vector<char> bytes(stream.getData(), stream.getData() + stream.getSize());
    REQUIRE_FALSE(bytes.empty());
    return bytes;
}

/// Gives the processor and the controller the same state, in which the parameters are away from their defaults: a reset
/// of parameters would show.
void moveParametersOffDefaults(PresentationSession& session, ProcessorFixture& fixture) {
    constexpr Steinberg::int32 kBlock = 512;
    ::Seraphis::Controller& controller = session.controller();
    REQUIRE(fixture.prepare(kThreadsSampleRate, kBlock) == Steinberg::kResultOk);

    std::vector<ParamValue> defaults;
    for (Steinberg::int32 i = 0; i < controller.getParameterCount(); ++i) {
        ParameterInfo info{};
        REQUIRE(controller.getParameterInfo(i, info) == Steinberg::kResultOk);
        defaults.push_back(info.defaultNormalizedValue);
        fixture.setParam(info.id, info.defaultNormalizedValue < 0.5 ? 0.75 : 0.25);
    }
    REQUIRE(fixture.processBlock(kBlock) == Steinberg::kResultOk);
    REQUIRE(fixture.processBlock(kBlock) == Steinberg::kResultOk);

    std::vector<char> bytes = componentStateBytes(fixture);
    Steinberg::MemoryStream stream(bytes.data(), static_cast<Steinberg::TSize>(bytes.size()));
    REQUIRE(controller.setComponentState(&stream) == Steinberg::kResultOk);

    const std::vector<ParamValue> values = allParameterValues(controller);
    std::size_t changed = 0;
    for (std::size_t i = 0; i < values.size(); ++i) {
        changed += std::abs(values[i] - defaults[i]) > 1e-6 ? 1U : 0U;
    }
    REQUIRE(2 * changed > values.size());
}

/// Performs actions in batches, waits for each batch to end, and compares every parameter after each one. An action
/// that ends in another way than the spec says is noted, and all of them are reported together.
class DrawerActionSweep {
public:
    DrawerActionSweep(PresentationSession& session, const std::vector<ElementDefinition>& elements)
        : session_(session), elements_(elements), before_(allParameterValues(session.controller())) {}

    void moveDrawer(bool open) {
        position_ = open ? "drawer open" : "drawer collapsed";
        submit("drawer", open ? ActionType::Expand : ActionType::Collapse, false);
        settle();
    }

    /// Every action the element lists, in its order, on the page that shows the element.
    void performAll(const ElementDefinition& element) {
        selectPageOf(element);
        const bool isTooltip = element.type == ElementType::Tooltip;
        const std::string row = isTooltip ? element.parent.value_or("") : element.elementId;
        const bool shown = !expectedShownPart(session_, row).isEmpty();
        for (const ActionType action : element.actions) {
            // FR-037: these three fail on an element that the editor does not show at the moment.
            const bool needsToShow = action == ActionType::Highlight || action == ActionType::Open ||
                                     action == ActionType::ShowTooltip;
            submit(element.elementId, action, needsToShow && !shown);
            ++performed_;
            // The next request needs the page of a select, and a close that comes too early supersedes a menu's open.
            if (action == ActionType::Select || action == ActionType::Open || pending_.size() >= kThreadsMaxInFlight) {
                settle();
            }
        }
        if (element.type == ElementType::Tab) {
            selectedPage_ = element.elementId;
        }
    }

    /// An action that the element does not list: refused at once.
    void requestUnsupported(const ElementDefinition& element, ActionType action) {
        const Presentation::ActionResponse response = session_.perform(element.elementId, action);
        ++unsupported_;
        const bool asExpected = response.status == OperationStatus::Failed && response.error.has_value() &&
                                response.error->code == Presentation::ErrorCode::UnsupportedAction;
        if (!asExpected) {
            problems_.push_back(describeAction(element.elementId, action) + ": expected unsupported_action, got " +
                                outcomeText(response.status, response.error));
        }
    }

    /// Every pending operation has ended, and no parameter has moved.
    void settle() {
        for (const PendingAction& pending : pending_) {
            INFO("operation " << pending.operationId << ", " << pending.what);
            const auto deadline = std::chrono::steady_clock::now() + kThreadsHangGuard;
            while (!judgeWhenEnded(pending)) {
                REQUIRE(std::chrono::steady_clock::now() < deadline);
                session_.drain();
            }
        }
        pending_.clear();
        REQUIRE(allParameterValues(session_.controller()) == before_);
    }

    /// The same for an operation that this class did not request.
    void settle(OperationId operationId, std::string what) {
        pending_.push_back({.operationId = operationId, .what = std::move(what), .expectNotShown = false});
        settle();
    }

    [[nodiscard]] std::size_t performed() const { return performed_; }
    [[nodiscard]] std::size_t unsupported() const { return unsupported_; }
    /// The actions that ended as `element_not_shown` where that is right.
    [[nodiscard]] std::size_t notShown() const { return notShown_; }
    [[nodiscard]] const std::vector<std::string>& problems() const { return problems_; }

private:
    struct PendingAction {
        OperationId operationId = 0;
        std::string what;
        bool expectNotShown = false;
    };

    [[nodiscard]] std::string describeAction(const std::string& elementId, ActionType action) const {
        return std::string(Presentation::toWireName(action)) + " " + elementId + " (" + position_ + ")";
    }

    void submit(const std::string& elementId, ActionType action, bool expectNotShown) {
        const Presentation::ActionResponse response = session_.perform(elementId, action);
        std::string what = describeAction(elementId, action);
        if (wasAdmitted(response.status)) {
            pending_.push_back(
                {.operationId = response.operationId, .what = std::move(what), .expectNotShown = expectNotShown});
        } else {
            judge(what, expectNotShown, response.status, response.error);
        }
    }

    /// false while the operation runs.
    [[nodiscard]] bool judgeWhenEnded(const PendingAction& pending) {
        const Presentation::OperationStatusResponse response = session_.operation(pending.operationId);
        const Presentation::OperationRecord& record = presentValue(response.result);
        if (!hasEnded(record.status)) {
            return false;
        }
        judge(pending.what, pending.expectNotShown, record.status, record.error);
        return true;
    }

    void judge(const std::string& what, bool expectNotShown, OperationStatus status,
               const std::optional<PresentationError>& error) {
        if (!expectNotShown) {
            if (status != OperationStatus::Completed) {
                problems_.push_back(what + ": expected completed, got " + outcomeText(status, error));
            }
            return;
        }
        const bool refused = status == OperationStatus::Failed && error.has_value() &&
                             error->code == Presentation::ErrorCode::ActionExecutionFailed &&
                             error->reason == "element_not_shown";
        if (refused) {
            ++notShown_;
        } else {
            problems_.push_back(what + ": expected element_not_shown, got " + outcomeText(status, error));
        }
    }

    /// Selects the page the element is on. An element that is on no page leaves the selection alone.
    void selectPageOf(const ElementDefinition& element) {
        std::optional<std::string> parent = element.parent;
        while (parent.has_value()) {
            const auto found = std::ranges::find(elements_, *parent, &ElementDefinition::elementId);
            REQUIRE(found != elements_.end());
            if (found->type == ElementType::Tab) {
                if (found->elementId != selectedPage_) {
                    settle();
                    submit(found->elementId, ActionType::Select, false);
                    settle();
                    selectedPage_ = found->elementId;
                }
                return;
            }
            parent = found->parent;
        }
    }

    // NOLINTBEGIN(cppcoreguidelines-avoid-const-or-ref-data-members): bound to both for life, never copied
    PresentationSession& session_;
    const std::vector<ElementDefinition>& elements_;
    // NOLINTEND(cppcoreguidelines-avoid-const-or-ref-data-members)
    std::vector<ParamValue> before_;
    std::vector<PendingAction> pending_;
    std::vector<std::string> problems_;
    std::string position_;
    std::string selectedPage_;  // empty = not selected by this class yet
    std::size_t performed_ = 0;
    std::size_t unsupported_ = 0;
    std::size_t notShown_ = 0;
};

[[nodiscard]] std::string joinLines(const std::vector<std::string>& lines) {
    std::string text;
    for (const std::string& line : lines) {
        text += "\n  " + line;
    }
    return text;
}

constexpr std::array<ActionType, 10> kEveryAction{
    ActionType::Select,   ActionType::Open,      ActionType::Close,          ActionType::Expand,
    ActionType::Collapse, ActionType::Highlight, ActionType::ClearHighlight, ActionType::ShowTooltip,
    ActionType::HideTooltip, ActionType::ScrollTo};

constexpr std::array<ElementType, 6> kEveryType{ElementType::Panel, ElementType::Tab,    ElementType::Control,
                                                ElementType::Popup, ElementType::Region, ElementType::Tooltip};

/// 1 panel, 7 tabs, 96 controls, 15 popups, 9 regions and 117 tooltips, with the actions of FR-011 to FR-016.
constexpr std::size_t kActionsListed = 1 * 4 + 7 * 3 + 96 * 2 + 15 * 4 + 9 * 2 + 117 * 2;
/// What one element of each type does not list: 6 + 7 + 8 + 6 + 8 + 8 of the 10 actions.
constexpr std::size_t kActionsUnsupported = 43;
/// FR-037, drawer collapsed: 99 elements on the pages, each with a tooltip, and 12 of them menus.
constexpr std::size_t kNotShownCollapsed = 99 + 99 + 12;
/// FR-037, drawer open: the six elements that it covers, each with a tooltip.
constexpr std::size_t kNotShownOpen = 6 + 6;

// ==============================================================================
// Operations from another thread (SC-031)
// ==============================================================================

struct ThreadStep {
    std::string_view elementId;
    ActionType action = ActionType::Select;
    bool settle = false;  // wait for everything in flight before the next request
};

/// Every operation of it completes: a page is settled before its elements are used, and an element is pointed at only
/// where the drawer lets it show. Nothing points at the constellation, so that only its own timer redraws it.
constexpr auto kDrawerRound = std::to_array<ThreadStep>({
    {.elementId = "page.cloud", .action = ActionType::Select, .settle = true},
    {.elementId = "drawer", .action = ActionType::Expand},
    {.elementId = "cloud.cloud_richness", .action = ActionType::Highlight},
    {.elementId = "drawer", .action = ActionType::Highlight},
    {.elementId = "cloud.cloud_richness.tooltip", .action = ActionType::ShowTooltip},
    {.elementId = "cloud.cloud_richness", .action = ActionType::ClearHighlight},
    {.elementId = "cloud.cloud_tilt.tooltip", .action = ActionType::ShowTooltip},
    {.elementId = "cloud.cloud_tilt.tooltip", .action = ActionType::HideTooltip},
    {.elementId = "drawer", .action = ActionType::Collapse},
    {.elementId = "macros.macro_gravity", .action = ActionType::Highlight},
    {.elementId = "macros.macro_gravity.tooltip", .action = ActionType::ShowTooltip},
    {.elementId = "header.preset_browser", .action = ActionType::Open},
    {.elementId = "header.preset_browser", .action = ActionType::Close},
    {.elementId = "macros.macro_gravity", .action = ActionType::ClearHighlight},
    {.elementId = "drawer", .action = ActionType::Expand},
    {.elementId = "page.body", .action = ActionType::Select, .settle = true},
    {.elementId = "body.body_drive", .action = ActionType::Highlight},
    {.elementId = "body.body_drive.tooltip", .action = ActionType::ShowTooltip},
    {.elementId = "body.body_drive.tooltip", .action = ActionType::HideTooltip},
    {.elementId = "body.body_drive", .action = ActionType::ClearHighlight},
    {.elementId = "drawer", .action = ActionType::Collapse},
    {.elementId = "drawer", .action = ActionType::ClearHighlight},
    {.elementId = "page.life_env", .action = ActionType::Select},
});

/// A menu of the drawer and one of the header. Each open is settled, so that nothing supersedes it.
constexpr auto kDrawerMenuRound = std::to_array<ThreadStep>({
    {.elementId = "page.body", .action = ActionType::Select, .settle = true},
    {.elementId = "drawer", .action = ActionType::Expand},
    {.elementId = "body.body_material", .action = ActionType::Open, .settle = true},
    {.elementId = "body.body_material", .action = ActionType::Close},
    {.elementId = "header.global_polyphony", .action = ActionType::Open, .settle = true},
    {.elementId = "header.global_polyphony", .action = ActionType::Close},
    {.elementId = "drawer", .action = ActionType::Collapse},
});

/// The menus once for every four rounds over the pages, because a menu completes only after its fade.
[[nodiscard]] std::vector<ThreadStep> threadStepCycle() {
    std::vector<ThreadStep> cycle;
    for (int round = 0; round < 4; ++round) {
        cycle.insert(cycle.end(), kDrawerRound.begin(), kDrawerRound.end());
    }
    cycle.insert(cycle.end(), kDrawerMenuRound.begin(), kDrawerMenuRound.end());
    return cycle;
}

struct RequestReport {
    int issued = 0;
    int completed = 0;
    int rejected = 0;          // the response is neither accepted nor pending
    int failed = 0;            // ended, but not as completed
    bool stopped = false;      // a wait passed its hang guard, the case unwound, or the thread threw
    std::string firstProblem;  // for the failure message
};

/// Issues operations from its own thread through the host adapter, as a control server does. No Catch2 macro in run().
class RequestThread {
public:
    /// The adapter belongs to the UI thread, which creates and destroys it; its calls are allowed from any thread.
    RequestThread(Presentation::PresentationHostAdapter& adapter, int operations)
        : adapter_(adapter), operations_(operations), cycle_(threadStepCycle()) {
        thread_ = std::thread([this] {
            runGuarded();
            done_.store(true, std::memory_order_release);
        });
    }
    ~RequestThread() {
        abort_.store(true, std::memory_order_release);
        join();
    }
    RequestThread(const RequestThread&) = delete;
    RequestThread& operator=(const RequestThread&) = delete;
    RequestThread(RequestThread&&) = delete;
    RequestThread& operator=(RequestThread&&) = delete;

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
    struct InFlight {
        OperationId operationId = 0;
        std::string what;
    };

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
            const ThreadStep& step = cycle_[static_cast<std::size_t>(i) % cycle_.size()];
            issue(step);
            if (!retireDownTo(step.settle ? 0 : kThreadsMaxInFlight - 1)) {
                return;
            }
        }
        static_cast<void>(retireDownTo(0));
    }

    void issue(const ThreadStep& step) {
        Presentation::ActionRequest request;
        request.elementId = std::string(step.elementId);
        request.action = step.action;
        std::string what = std::string(Presentation::toWireName(step.action)) + " " + request.elementId;
        const auto answer = adapter_.performPresentationAction(request);
        ++report_.issued;
        if (answer.response.has_value() && wasAdmitted(answer.response->status)) {
            inFlight_.push_back({.operationId = answer.response->operationId, .what = std::move(what)});
            return;
        }
        ++report_.rejected;
        noteProblem(what + ": " +
                    (answer.response.has_value() ? outcomeText(answer.response->status, answer.response->error)
                                                 : std::string("no response")));
    }

    /// Waits for the oldest operations until at most `left` are in flight. false when the run has to stop.
    [[nodiscard]] bool retireDownTo(std::size_t left) {
        while (inFlight_.size() > left) {
            const InFlight oldest = inFlight_.front();
            const std::optional<Presentation::OperationRecord> record = waitForEnd(oldest.operationId);
            if (!record.has_value()) {
                report_.stopped = true;
                noteProblem(oldest.what + " did not end");
                return false;
            }
            inFlight_.pop_front();
            if (record->status == OperationStatus::Completed) {
                ++report_.completed;
            } else {
                ++report_.failed;
                noteProblem(oldest.what + ": " + outcomeText(record->status, record->error));
            }
        }
        return true;
    }

    [[nodiscard]] std::optional<Presentation::OperationRecord> waitForEnd(OperationId operationId) {
        const auto deadline = std::chrono::steady_clock::now() + kThreadsHangGuard;
        for (;;) {
            const auto answer = adapter_.getOperationStatus(operationId);
            if (answer.response.has_value() && answer.response->result.has_value() &&
                hasEnded(answer.response->result->status)) {
                return answer.response->result;
            }
            if (abort_.load(std::memory_order_acquire) || std::chrono::steady_clock::now() >= deadline) {
                return std::nullopt;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    // NOLINTNEXTLINE(cppcoreguidelines-avoid-const-or-ref-data-members): bound to it for life, never copied
    Presentation::PresentationHostAdapter& adapter_;
    int operations_;
    std::vector<ThreadStep> cycle_;
    std::deque<InFlight> inFlight_;
    RequestReport report_;  // the request thread's until join()
    std::atomic<bool> abort_{false};
    std::atomic<bool> done_{false};
    std::thread thread_;
};

// ==============================================================================
// The audio thread (SC-031)
// ==============================================================================

/// The probe is process-wide: the case starts it from zero and leaves it without an audio thread.
class CleanLockProbe {
public:
    CleanLockProbe() { PresentationLockProbe::clear(); }
    ~CleanLockProbe() { PresentationLockProbe::clear(); }
    CleanLockProbe(const CleanLockProbe&) = delete;
    CleanLockProbe& operator=(const CleanLockProbe&) = delete;
    CleanLockProbe(CleanLockProbe&&) = delete;
    CleanLockProbe& operator=(CleanLockProbe&&) = delete;
};

/// process() in a loop on its own thread, which the lock probe counts as the audio thread: a melody, and automation in
/// every block. It releases its note and renders the release before it ends. No Catch2 macro in run().
class ProcessThread {
public:
    static constexpr Steinberg::int32 kBlockSize = 128;

    explicit ProcessThread(ProcessorFixture& fixture) : fixture_(fixture) {
        thread_ = std::thread([this] { run(); });
    }
    ~ProcessThread() { stop(); }
    ProcessThread(const ProcessThread&) = delete;
    ProcessThread& operator=(const ProcessThread&) = delete;
    ProcessThread(ProcessThread&&) = delete;
    ProcessThread& operator=(ProcessThread&&) = delete;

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
        const auto deadline = std::chrono::steady_clock::now() + kThreadsHangGuard;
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
    static constexpr std::uint64_t kBlocksPerNote = 64;
    static constexpr std::uint64_t kBlocksHeld = 48;
    static constexpr std::array<Steinberg::int16, 4> kMelody{48, 55, 60, 63};
    static constexpr std::array<ParamID, 4> kRamped{::Seraphis::kMacroDreamId, ::Seraphis::kCloudTiltId,
                                                    ::Seraphis::kBodyDriveId, ::Seraphis::kAtmosLevelId};

    void run() {
        PresentationLockProbe::setAudioThread(std::this_thread::get_id());
        for (std::uint64_t block = 0; !stop_.load(std::memory_order_acquire); ++block) {
            if (block % kBlocksPerNote == 0) {
                startNote(kMelody[static_cast<std::size_t>(block / kBlocksPerNote) % kMelody.size()]);
            } else if (block % kBlocksPerNote == kBlocksHeld) {
                releaseNote();
            }
            for (std::size_t i = 0; i < kRamped.size(); ++i) {
                fixture_.setParam(kRamped[i], static_cast<double>((block + 16 * i) % 65) / 64.0);
            }
            render();
            if (locksRequested_.load(std::memory_order_acquire) && !locksTaken_.load(std::memory_order_relaxed)) {
                takeBothLocks();
                locksTaken_.store(true, std::memory_order_release);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        releaseNote();
        for (int tail = 0; tail < 8; ++tail) {
            render();
        }
    }

    void takeBothLocks() {
        seededMutex_.lock();
        seededMutex_.unlock();
        seededMutex_.lock_shared();
        seededMutex_.unlock_shared();
    }

    void startNote(Steinberg::int16 pitch) {
        fixture_.pushEvent(Steinberg::Vst::Event::kNoteOnEvent, pitch, 0.8F);
        heldPitch_ = pitch;
    }

    void releaseNote() {
        if (heldPitch_.has_value()) {
            fixture_.pushEvent(Steinberg::Vst::Event::kNoteOffEvent, *heldPitch_, 0.0F);
            heldPitch_.reset();
        }
    }

    /// Delivers the queued events and automation, and clears them.
    void render() {
        if (fixture_.processBlock(kBlockSize) != Steinberg::kResultOk) {
            processFailed_ = true;
        }
        for (Steinberg::int32 i = 0; i < kBlockSize; ++i) {
            peak_ = std::max(peak_, std::abs(fixture_.audioL()[i]));
        }
        blocks_.fetch_add(1, std::memory_order_acq_rel);
    }

    // NOLINTNEXTLINE(cppcoreguidelines-avoid-const-or-ref-data-members): bound to it for life, never copied
    ProcessorFixture& fixture_;
    std::optional<Steinberg::int16> heldPitch_;
    float peak_ = 0.0F;
    bool processFailed_ = false;
    ::Seraphis::PresentationTrackedMutex seededMutex_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> locksRequested_{false};
    std::atomic<bool> locksTaken_{false};
    std::atomic<std::uint64_t> blocks_{0};
    std::thread thread_;
};

// ==============================================================================
// Host automation while operations run (SC-031)
// ==============================================================================

/// 20 parameters: 6 on the surface, 14 over the seven pages. The two freezes also have a view on a page. The operations
/// open no menu of theirs.
constexpr std::array<ParamID, 20> kHostMovedParameters{
    ::Seraphis::kMasterGainId,     ::Seraphis::kSoftLimitId,         ::Seraphis::kMacroDreamId,
    ::Seraphis::kMacroEntropyId,   ::Seraphis::kAtmosFreezeId,       ::Seraphis::kAetherFreezeId,
    ::Seraphis::kCloudRichnessId,  ::Seraphis::kCloudDecayId,        ::Seraphis::kMorphPositionId,
    ::Seraphis::kMorphTravelModeId, ::Seraphis::kMorphSyncId,        ::Seraphis::kBodyDriveId,
    ::Seraphis::kBodyInputAgcId,   ::Seraphis::kAtmosLevelId,        ::Seraphis::kAtmosGrainEnvelopeId,
    ::Seraphis::kAetherMixId,      ::Seraphis::kFxDelayTimeId,       ::Seraphis::kFxDelaySyncNoteId,
    ::Seraphis::kLifeSpatialDepthId, ::Seraphis::kEnvModeId};
constexpr std::size_t kHostMovedViews = 22;

struct MovedParameter {
    ParamID id = 0;
    Steinberg::int32 stepCount = 0;
    std::vector<VSTGUI::SharedPointer<VSTGUI::CControl>> views;
};

[[nodiscard]] std::vector<MovedParameter> findMovedParameters(PresentationSession& session) {
    std::vector<MovedParameter> found;
    std::size_t views = 0;
    for (const ParamID id : kHostMovedParameters) {
        INFO("parameter " << id);
        const Steinberg::Vst::Parameter* const object = session.controller().getParameterObject(id);
        REQUIRE(object != nullptr);
        MovedParameter entry{.id = id, .stepCount = object->getInfo().stepCount, .views = {}};
        for (const OracleElement& element : kOracleElements) {
            if (element.kind != ::Seraphis::ViewKeyKind::ControlTag || !std::cmp_equal(element.tag, id)) {
                continue;
            }
            auto* const control = dynamic_cast<VSTGUI::CControl*>(viewOf(session, element.id));
            REQUIRE(control != nullptr);
            REQUIRE(std::cmp_equal(control->getTag(), id));
            entry.views.push_back(VSTGUI::shared(control));
            ++views;
        }
        REQUIRE_FALSE(entry.views.empty());
        found.push_back(std::move(entry));
    }
    REQUIRE(views == kHostMovedViews);
    return found;
}

/// Never the value of the round before; a legal step for a stepped parameter.
[[nodiscard]] double hostValue(const MovedParameter& parameter, std::size_t index, std::size_t round) {
    if (parameter.stepCount > 0) {
        const auto steps = static_cast<std::size_t>(parameter.stepCount);
        return static_cast<double>((round + index) % (steps + 1)) / static_cast<double>(steps);
    }
    return static_cast<double>((round * 7 + index * 13) % 63 + 1) / 64.0;
}

/// What a host does with its automation: straight into the controller, on the UI thread.
void moveParameters(PresentationSession& session, const std::vector<MovedParameter>& parameters, std::size_t round) {
    for (std::size_t i = 0; i < parameters.size(); ++i) {
        REQUIRE(session.controller().setParamNormalized(parameters[i].id, hostValue(parameters[i], i, round)) ==
                Steinberg::kResultOk);
    }
}

/// The controller and every view of the 20 parameters hold the value of this round. A view holds a float.
void requireViewsShow(PresentationSession& session, const std::vector<MovedParameter>& parameters, std::size_t round) {
    constexpr double kTolerance = 1e-5;
    std::string stale;
    for (std::size_t i = 0; i < parameters.size(); ++i) {
        const double expected = hostValue(parameters[i], i, round);
        const std::string name = "parameter " + std::to_string(parameters[i].id);
        if (std::abs(session.controller().getParamNormalized(parameters[i].id) - expected) > kTolerance) {
            stale += name + " differs in the controller; ";
        }
        for (const auto& view : parameters[i].views) {
            const auto shown = static_cast<double>(view->getValueNormalized());
            if (!view->isAttached() || std::abs(shown - expected) > kTolerance) {
                stale += name + " shows " + std::to_string(shown) + ", not " + std::to_string(expected) + "; ";
            }
        }
    }
    INFO("round " << round << ": " << stale);
    REQUIRE(stale.empty());
}

// ==============================================================================
// The constellation's frames while operations run (SC-031)
// ==============================================================================

/// Delivers cloud frames to the controller through the entry point that the SDK calls, each with the next sequence
/// number and another number of partials.
class CloudFrameFeed {
public:
    explicit CloudFrameFeed(PresentationSession& session)
        : session_(session),
          view_(dynamic_cast<::Seraphis::UI::CloudView*>(viewOf(session, "cloud_view.constellation"))) {
        REQUIRE(view_ != nullptr);
    }

    /// One frame. After the tick of the constellation's own timer that follows it, the frame is the current one and a
    /// redraw has been requested. Only that timer requests one here, and either the tick that sees a new sequence
    /// number does so or none ever does, so the first request is the one of the first tick.
    void deliverNext() {
        ::Seraphis::CloudFrame frame{};
        frame.sequence = ++sequence_;
        frame.activeVoices = 1;
        frame.partialCount = static_cast<std::uint8_t>(1 + sequence_ % 64);
        frame.fundamentalHz = 110.0F;
        for (std::size_t i = 0; i < frame.partialCount; ++i) {
            frame.frequencyHz[i] = 110.0F * static_cast<float>(i + 1);
            frame.amplitude[i] = 0.5F;
        }
        INFO("cloud frame " << sequence_);

        const std::size_t redrawsBefore = view_->invalidCountForTest();
        Steinberg::Vst::DataExchangeBlock block{};
        block.data = &frame;
        block.size = static_cast<Steinberg::uint32>(sizeof(frame));
        session_.controller().onDataExchangeBlocksReceived(::Seraphis::kCloudFrameUserContextId, 1, &block,
                                                           static_cast<Steinberg::TBool>(false));
        const bool redrawRequested =
            pumpUntil([this, redrawsBefore] { return view_->invalidCountForTest() > redrawsBefore; });
        REQUIRE(redrawRequested);

        REQUIRE(session_.controller().cachedCloudFrame().sequence == sequence_);
        view_->renderForTest();  // what the constellation itself draws is this frame
        REQUIRE(view_->pointsDrawnForTest() == static_cast<std::size_t>(frame.partialCount));
    }

private:
    // NOLINTNEXTLINE(cppcoreguidelines-avoid-const-or-ref-data-members): bound to it for life, never copied
    PresentationSession& session_;
    ::Seraphis::UI::CloudView* view_;  // the frame owns it
    std::uint32_t sequence_ = 0;
};

}  // namespace

// ==============================================================================
// SC-030
// ==============================================================================

TEST_CASE("Seraphis_PresentationChangesNoParameter", "[seraphis][presentation]") {
    PresentationSession session;
    const std::size_t editMessagesAtOpen = session.controller().editMessageSendCountForTest();
    requireOperationsWork(session);

    ProcessorFixture fixture;
    moveParametersOffDefaults(session, fixture);
    session.drain();
    session.clearEdits();
    const std::vector<char> stateBefore = componentStateBytes(fixture);

    const Presentation::SchemaResponse schema = session.schema();
    const std::vector<ElementDefinition>& elements = presentValue(schema.result).elements;
    DrawerActionSweep sweep(session, elements);

    std::array<std::size_t, 2> notShown{};  // collapsed, open
    for (const bool open : {false, true}) {
        const std::size_t notShownBefore = sweep.notShown();
        sweep.moveDrawer(open);
        for (const ElementDefinition& element : elements) {
            sweep.performAll(element);
            if (element.type == ElementType::Panel) {
                sweep.moveDrawer(open);  // its own actions have moved it
            }
        }
        sweep.settle();
        notShown.at(open ? 1 : 0) = sweep.notShown() - notShownBefore;
    }

    for (const ElementType type : kEveryType) {
        const auto element = std::ranges::find(elements, type, &ElementDefinition::type);
        REQUIRE(element != elements.end());
        for (const ActionType action : kEveryAction) {
            if (std::ranges::find(element->actions, action) == element->actions.end()) {
                sweep.requestUnsupported(*element, action);
            }
        }
    }

    // The three requests that act on more than one element.
    Presentation::StateChangeRequest change;
    change.changes.push_back(
        {.elementId = "drawer", .property = Presentation::StateProperty::Expanded, .value = true});
    change.changes.push_back(
        {.elementId = "page.body", .property = Presentation::StateProperty::Selected, .value = true});
    const Presentation::StateChangeResponse changed = session.setState(change);
    REQUIRE(wasAdmitted(changed.status));
    sweep.settle(changed.operationId, "set_presentation_state");
    const Presentation::ActionResponse cleared = session.clearAll();
    REQUIRE(wasAdmitted(cleared.status));
    sweep.settle(cleared.operationId, "clear_all_highlights");
    const Presentation::ActionResponse wasReset = session.reset();
    REQUIRE(wasAdmitted(wasReset.status));
    sweep.settle(wasReset.operationId, "reset_presentation_state");  // and compares every parameter

    INFO("actions that did not end as they should:" << joinLines(sweep.problems()));
    CHECK(sweep.problems().empty());
    CHECK(sweep.performed() == 2 * kActionsListed);
    CHECK(notShown[0] == kNotShownCollapsed);
    CHECK(notShown[1] == kNotShownOpen);
    CHECK(sweep.unsupported() == kActionsUnsupported);

    session.drain();
    CHECK(session.edits().empty());
    CHECK(session.controller().editMessageSendCountForTest() == editMessagesAtOpen);
    CHECK(componentStateBytes(fixture) == stateBefore);
}

// ==============================================================================
// SC-031
// ==============================================================================

TEST_CASE("Seraphis_PresentationThreads", "[seraphis][presentation]") {
    constexpr int kOperations = 1000;
    constexpr std::size_t kMinCloudFrames = 20;

    PresentationSession session;
    requireOperationsWork(session);
    const std::vector<MovedParameter> parameters = findMovedParameters(session);
    CloudFrameFeed cloud(session);
    session.clearEdits();

    ProcessorFixture fixture;
    REQUIRE(fixture.prepare(kThreadsSampleRate, ProcessThread::kBlockSize) == Steinberg::kResultOk);
    Presentation::PresentationHostAdapter adapter(&session.controller());
    REQUIRE(adapter.supported());

    const CleanLockProbe probe;
    const std::uint64_t violationsBefore = PresentationUiThreadCheck::violations();
    const std::uint64_t checkedBefore = PresentationUiThreadCheck::checked();

    ProcessThread audio(fixture);
    const auto audioDeadline = std::chrono::steady_clock::now() + kThreadsHangGuard;
    while (audio.blocks() == 0) {
        REQUIRE(std::chrono::steady_clock::now() < audioDeadline);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    const std::uint64_t blocksBefore = audio.blocks();
    std::size_t rounds = 0;
    std::size_t framesDuringRun = 0;
    RequestThread requests(adapter, kOperations);
    while (!requests.done()) {
        moveParameters(session, parameters, rounds);
        requireViewsShow(session, parameters, rounds);
        cloud.deliverNext();
        framesDuringRun += requests.done() ? 0U : 1U;
        session.drain();  // the operations of the request thread change views here
        requireViewsShow(session, parameters, rounds);
        ++rounds;
    }
    const std::uint64_t blocksAfter = audio.blocks();
    requests.requireAllCompleted();
    cloud.deliverNext();  // the constellation still gets its frames after the last operation

    CHECK(blocksAfter > blocksBefore);  // process() ran beside the operations
    CHECK(framesDuringRun >= kMinCloudFrames);
    CHECK(rounds >= 2);  // every view has shown more than one value
    CHECK(session.edits().empty());

    CHECK(PresentationUiThreadCheck::violations() == violationsBefore);
    CHECK(PresentationUiThreadCheck::checked() > checkedBefore);
    const PresentationLockStats stats = PresentationLockProbe::stats();
    CHECK(stats.audioAcquisitions == 0);
    CHECK(stats.otherAcquisitions >= static_cast<std::uint64_t>(kOperations));

    // Both counters can count: a view change off the UI thread, and locks on the audio thread.
    PresentationUiThreadCheck::note();
    CHECK(PresentationUiThreadCheck::violations() == violationsBefore);
    {
        const ::Seraphis::ScopedExpectedUiThreadViolation expected;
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

}}  // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
