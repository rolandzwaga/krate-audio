#pragma once

// ==============================================================================
// Presentation conformance probe: audio and threading (Krate Demo Phase 17, FR-034 to FR-036)
// ==============================================================================
// First each of the two counters counts one seeded violation. Then operations come from a second thread while a third
// runs process(). ProbeRun::startThread() and startAudio() leave nothing behind on any path. ProbeRun::beforeSweep()
// holds the values that the sweep must not have changed.
//
// A part of presentation_conformance_probe.h, the only file a caller includes. The signature is frozen by T090; helpers
// go into namespace detail::ThreadingPart.
// ==============================================================================

#include "presentation_conformance_run.h"
#include "presentation_conformance_sweep.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace Krate::TestSupport::detail {

namespace ThreadingPart {

inline constexpr std::size_t kOperations = 1000;        // FR-034
inline constexpr std::size_t kOperationsPerLook = 50;   // how often the controls are compared meanwhile
inline constexpr double kShownValueTolerance = 1e-5;    // a control holds a float

// ==============================================================================
// The seeded violations (FR-034)
// ==============================================================================

/// `violate` must move `counter`, else a zero of that counter means nothing.
inline void expectCounted(ProbeRun& run, std::string_view hookName, const std::function<void()>& violate,
                          std::uint64_t ThreadCounters::*counter, std::string_view what) {
    CheckRecorder& recorder = run.recorder();
    recorder.runCheck("audio.counter_blind", [&] {
        const std::function<ThreadCounters()>& counters = recorder.hook("counters", run.hooks().counters);
        const std::function<void()>& provoke = recorder.hook(hookName, violate);
        const std::uint64_t before = counters().*counter;
        provoke();
        const std::uint64_t after = counters().*counter;
        recorder.expect("audio.counter_blind", {}, after > before,
                        [what] { return std::format("the counter does not count {}", what); });
    });
}

inline void countersCount(ProbeRun& run) {
    // The seeded view change is made on the views of an open editor.
    run.recorder().runCheck("audio.counter_blind", [&run] { run.client().startFreshEditor(); });
    expectCounted(run, "violateAudioLock", run.hooks().violateAudioLock, &ThreadCounters::audioLocks,
                  "a presentation lock on the audio thread");
    expectCounted(run, "violateUiThread", run.hooks().violateUiThread, &ThreadCounters::uiViolations,
                  "a view change off the UI thread");
}

// ==============================================================================
// What the sweep left as it was (FR-035)
// ==============================================================================

/// The value from before the sweep. Every caller has asked for the hook first, and with the hook there is a value.
template <class Value>
[[nodiscard]] const Value& valueBefore(const std::optional<Value>& kept) {
    if (!kept.has_value()) {
        stopCheck({.check = {}, .elementId = {}, .text = "no value was taken before the sweep"});
    }
    return *kept;
}

/// Runs before any automation, which moves parameters and the component state itself.
inline void sweepChangedNothing(ProbeRun& run) {
    CheckRecorder& recorder = run.recorder();
    const AudioHooks& audio = run.hooks().audio;

    recorder.runCheck("audio.parameters", [&] {
        const auto after = recorder.hook("audio.parameterValues", audio.parameterValues)();
        const auto& before = valueBefore(run.beforeSweep().parameterValues);
        recorder.require("audio.parameters", {}, !before.empty() && after.size() == before.size(),
                         "the plugin has no parameters, or another number of them than before the sweep");
        std::size_t moved = 0;
        for (std::size_t i = 0; i < before.size(); ++i) {
            moved += after[i] == before[i] ? 0U : 1U;
        }
        recorder.expect("audio.parameters", {}, moved == 0, [moved, &before] {
            return std::format("{} of {} parameters have another value than before the sweep", moved, before.size());
        });
    });

    recorder.runCheck("audio.component_state", [&] {
        const auto after = recorder.hook("audio.componentState", audio.componentState)();
        const auto& before = valueBefore(run.beforeSweep().componentState);
        recorder.expect("audio.component_state", {}, !before.empty() && after == before,
                        "the component state is empty, or not the one from before the sweep");
    });

    recorder.runCheck("audio.host_edit", [&] {
        const std::size_t after = recorder.hook("audio.hostEdits", audio.hostEdits)();
        const std::size_t before = valueBefore(run.beforeSweep().hostEdits);
        recorder.expect("audio.host_edit", {}, after == before, [after, before] {
            return std::format("the host has received {} edits, and {} before the sweep", after, before);
        });
    });
}

// ==============================================================================
// The operations of the second thread
// ==============================================================================

struct OperationStep {
    std::string elementId;
    std::string_view operation;
    std::string request;
    std::string what;      // for a finding
    bool settles = false;  // the next request waits for the end of this one
};

/// Puts together a round of operations that all complete, by doing each once on the UI thread. What does not complete
/// here is left out and is no finding of this group: an expanded panel may cover an element, which the schema does not
/// say, and the sweep judges every element anyway. The round ends with a reset, so it can be repeated.
class Rehearsal {
public:
    explicit Rehearsal(ProbeRun& run) : run_(&run) {}

    [[nodiscard]] std::vector<OperationStep> wholeRound() {
        const PresentationSchema& schema = run_->schema();
        ConformanceClient& client = run_->client();
        client.startFreshEditor();

        std::set<std::string> outsideTabs;
        for (const ElementDefinition& element : schema.elements) {
            outsideTabs.insert(element.elementId);
        }
        for (const ElementDefinition& element : schema.elements) {
            if (offers(element, ActionType::Select)) {
                for (const std::string& below : elementsBelow(schema, element.elementId)) {
                    outsideTabs.erase(below);
                }
            }
        }
        visit(outsideTabs);
        for (const ElementDefinition& element : schema.elements) {
            if (offers(element, ActionType::Select) && isAvailable(client.state().state, element) &&
                works(element, ActionType::Select)) {
                visit(elementsBelow(schema, element.elementId));
            }
        }

        client.reset();
        const std::string_view reset = Presentation::toWireName(PresentationOperation::ResetPresentationState);
        steps_.push_back({.elementId = {},
                          .operation = reset,
                          .request = Wire::encodePresentationRequest(OperationOptions{}),
                          .what = std::string(reset),
                          .settles = true});
        return std::move(steps_);
    }

private:
    /// Expands what can be expanded among `elements`, then uses one highlight and one tooltip, and one popup in the
    /// whole round, because a menu may take its time to open.
    void visit(const std::set<std::string>& elements) {
        for (const ElementDefinition& element : run_->schema().elements) {
            if (elements.contains(element.elementId) && offers(element, ActionType::Expand) &&
                isAvailable(run_->client().state().state, element)) {
                static_cast<void>(works(element, ActionType::Expand));
            }
        }
        popupUsed_ = popupUsed_ || useOne(elements, ActionType::Open, ActionType::Close);
        static_cast<void>(useOne(elements, ActionType::Highlight, ActionType::ClearHighlight));
        static_cast<void>(useOne(elements, ActionType::ShowTooltip, ActionType::HideTooltip));
    }

    /// Both actions on the first element in sight on which they work.
    [[nodiscard]] bool useOne(const std::set<std::string>& elements, ActionType on, ActionType off) {
        const PresentationSchema& schema = run_->schema();
        const PresentationState state = run_->client().state().state;
        return std::any_of(schema.elements.begin(), schema.elements.end(), [&](const ElementDefinition& element) {
            // A panel can offer `open` too, but then `close` would hide what the next steps use.
            const bool fits = on != ActionType::Open || element.type == ElementType::Popup;
            return fits && elements.contains(element.elementId) && offers(element, on) && offers(element, off) &&
                   isInSight(schema, state, element) && works(element, on) && works(element, off);
        });
    }

    /// An action that completes becomes the next step of the round.
    [[nodiscard]] bool works(const ElementDefinition& element, ActionType action) {
        const Presentation::ActionRequest request = actionRequest(element.elementId, action);
        if (!run_->client().attempt(request).failureText().empty()) {
            return false;
        }
        // The other four neither change what is available nor end an operation before them.
        const bool settles = action == ActionType::Select || action == ActionType::Expand ||
                             action == ActionType::Open || action == ActionType::Close;
        steps_.push_back({.elementId = element.elementId,
                          .operation = Presentation::toWireName(PresentationOperation::PerformPresentationAction),
                          .request = Wire::encodePresentationRequest(request),
                          .what = std::string(Presentation::toWireName(action)),
                          .settles = settles});
        return true;
    }

    ProbeRun* run_;
    std::vector<OperationStep> steps_;
    bool popupUsed_ = false;
};

// ==============================================================================
// The two threads
// ==============================================================================

/// Shared by the UI thread and the two others, each of which holds it alive.
struct ThreadsState {
    std::atomic<std::thread::id> audioThread{std::thread::id{}};
    std::atomic<bool> audioThreadNamed{false};
    std::atomic<std::size_t> blocks{0};
    std::atomic<std::size_t> looks{0};  // of the UI thread, one after each tick
    std::atomic<std::size_t> operationsEnded{0};
    std::atomic<bool> operationsOver{false};
    std::atomic<bool> threw{false};
    // The first operation that did not complete. The second thread's until ProbeRun::joinThreads().
    std::string problem, problemElement;
};

/// Runs `body` on a thread of the probe, from which no exception may escape.
template <class Body>
void runGuarded(ThreadsState& state, const Body& body) noexcept {
    try {
        body();
    } catch (...) {
        state.threw.store(true);
    }
}

/// process() again and again, from the moment that the counters know this thread.
inline void processUntilStopped(ThreadsState& state, const std::function<void()>& processBlock,
                                const std::stop_token& stop) {
    state.audioThread.store(std::this_thread::get_id());
    while (!state.audioThreadNamed.load() && !stop.stop_requested()) {
        std::this_thread::yield();
    }
    while (!stop.stop_requested()) {
        processBlock();
        state.blocks.fetch_add(1);
        std::this_thread::yield();
    }
}

/// Sends the operations with the transport alone and waits for the end of each.
class OperationSender {
public:
    OperationSender(ThreadsState& state, Presentation::IPresentationTransport& transport,
                    std::chrono::milliseconds hangGuard, std::stop_token stop)
        : state_(&state), transport_(&transport), hangGuard_(hangGuard), stop_(std::move(stop)) {}

    /// Ends early at the first operation that does not complete.
    void sendAll(const std::vector<OperationStep>& steps) {
        for (std::size_t i = 0; i < kOperations; ++i) {
            const OperationStep& step = steps[i % steps.size()];
            if (!send(step) || (step.settles && !settleAll())) {
                return;
            }
        }
        static_cast<void>(settleAll());
    }

private:
    struct InFlight {
        OperationId operationId = 0;
        const OperationStep* step = nullptr;
    };

    [[nodiscard]] bool send(const OperationStep& step) {
        const RawAnswer answer = askTransport(*transport_, step.operation, step.request);
        const auto decoded = Wire::decodeActionResponse(answer.document);
        if (answer.result != Steinberg::kResultOk || !decoded.value.has_value()) {
            return stopAt(step, "the answer is no response document");
        }
        if (decoded.value->error.has_value() || decoded.value->operationId == 0) {
            return stopAt(step, "refused with " + errorText(decoded.value->error));
        }
        inFlight_.push_back({.operationId = decoded.value->operationId, .step = &step});
        return true;
    }

    [[nodiscard]] bool settleAll() {
        for (const InFlight& operation : inFlight_) {
            if (!settle(operation)) {
                return false;
            }
            state_->operationsEnded.fetch_add(1);
        }
        inFlight_.clear();
        return true;
    }

    /// Asks once after each tick of the UI thread, which is where an operation makes progress.
    [[nodiscard]] bool settle(const InFlight& operation) {
        const std::string request = Wire::encodeOperationIdRequest(operation.operationId);
        const std::string_view query = Presentation::toWireName(PresentationOperation::GetOperationStatus);
        const auto deadline = std::chrono::steady_clock::now() + hangGuard_;
        for (;;) {
            const std::size_t looks = state_->looks.load();
            const RawAnswer answer = askTransport(*transport_, query, request);
            const auto decoded = Wire::decodeOperationStatusResponse(answer.document);
            if (!decoded.value.has_value() || !decoded.value->result.has_value()) {
                return stopAt(*operation.step, "its status cannot be asked for");
            }
            const OperationRecord& record = *decoded.value->result;
            if (isTerminal(record.status)) {
                if (record.status == OperationStatus::Completed && !record.error.has_value()) {
                    return true;
                }
                return stopAt(*operation.step, std::format("{} with {}", Presentation::toWireName(record.status),
                                                           errorText(record.error)));
            }
            while (state_->looks.load() == looks) {
                if (stop_.stop_requested() || std::chrono::steady_clock::now() >= deadline) {
                    return stopAt(*operation.step, "did not end");
                }
                std::this_thread::yield();
            }
            if (std::chrono::steady_clock::now() >= deadline) {
                return stopAt(*operation.step, "did not end");
            }
        }
    }

    [[nodiscard]] bool stopAt(const OperationStep& step, const std::string& how) {
        state_->problemElement = step.elementId;
        state_->problem = std::format("{} from a second thread: {}", step.what, how);
        return false;
    }

    ThreadsState* state_;
    Presentation::IPresentationTransport* transport_;
    std::chrono::milliseconds hangGuard_;
    std::stop_token stop_;
    std::vector<InFlight> inFlight_;
};

// ==============================================================================
// Beside them, on the UI thread
// ==============================================================================

/// FR-036: each control of a parameter that the host has set shows that value. A view of several parameters has no one
/// value to compare. The first control that is wrong ends the check.
inline void controlsShowAutomation(ProbeRun& run) {
    CheckRecorder& recorder = run.recorder();
    const auto automated = recorder.hook("audio.automatedValues", run.hooks().audio.automatedValues)();
    const FrameWalk walk = run.walk();
    for (const auto& [parameter, value] : automated) {
        for (const WalkedView& view : walk.views) {
            if (view.parameters.size() != 1 || !std::cmp_equal(view.parameters.front(), parameter) ||
                !view.normalizedValue.has_value()) {
                continue;
            }
            const double expected = value;
            const auto shown = static_cast<double>(*view.normalizedValue);
            recorder.require("audio.automation", view.elementIds.empty() ? std::string{} : view.elementIds.front(),
                             std::abs(shown - expected) <= kShownValueTolerance, [shown, expected] {
                                 return std::format("the control shows {}, and the host has set {}", shown, expected);
                             });
        }
    }
}

/// FR-034 and FR-036. The caller joins the threads and ends the processing, also after a finding.
inline void operationsBesideAudio(ProbeRun& run) {
    CheckRecorder& recorder = run.recorder();
    ConformanceClient& client = run.client();
    const PresentationConformanceHooks& hooks = run.hooks();
    const std::function<ThreadCounters()>& counters = recorder.hook("counters", hooks.counters);
    const std::function<void(std::thread::id)>& setAudioThread =
        recorder.hook("setAudioThread", hooks.setAudioThread);
    const std::function<void()>& processBlock = recorder.hook("audio.processBlock", hooks.audio.processBlock);
    Presentation::IPresentationTransport* const transport = &client.transport();
    std::vector<OperationStep> steps = Rehearsal(run).wholeRound();

    const auto state = std::make_shared<ThreadsState>();
    run.startAudio();
    run.startThread([state, processBlock](const std::stop_token& stop) {
        runGuarded(*state, [&] { processUntilStopped(*state, processBlock, stop); });
    });
    client.waitUntil("the audio thread", [&state] { return state->audioThread.load() != std::thread::id{}; });
    setAudioThread(state->audioThread.load());
    const ThreadCounters before = counters();
    state->audioThreadNamed.store(true);
    run.startThread(
        [state, transport, steps = std::move(steps), hangGuard = hooks.hangGuard](const std::stop_token& stop) {
            runGuarded(*state, [&] { OperationSender(*state, *transport, hangGuard, stop).sendAll(steps); });
            state->operationsOver.store(true);
        });

    bool compares = true;
    std::size_t nextLook = 0;
    while (!state->operationsOver.load()) {
        // One wait for each operation that ends, so the guard is never one for all of them (FR-037).
        const std::size_t ended = state->operationsEnded.load();
        client.waitUntil("the end of an operation of the second thread", [&state, ended] {
            state->looks.fetch_add(1);
            return state->operationsOver.load() || state->operationsEnded.load() > ended;
        });
        if (state->operationsEnded.load() < nextLook) {
            continue;
        }
        nextLook = state->operationsEnded.load() + kOperationsPerLook;

        // process() goes on beside the operations, and the tick hands its latest automation to the editor.
        const std::size_t blocks = state->blocks.load();
        client.waitUntil("the next block of process()",
                         [&state, blocks] { return state->threw.load() || state->blocks.load() > blocks; });
        client.tick();
        compares = compares && recorder.runCheck("audio.automation", [&run] { controlsShowAutomation(run); });
    }
    run.joinThreads();

    const ThreadCounters after = counters();
    recorder.expect("audio.lock", {}, after.audioLocks == before.audioLocks, [&before, &after] {
        return std::format("the audio thread took {} presentation locks while operations ran",
                           after.audioLocks - before.audioLocks);
    });
    recorder.expect("audio.ui_thread", {}, after.uiViolations == before.uiViolations, [&before, &after] {
        return std::format("{} view changes were made off the UI thread while operations ran",
                           after.uiViolations - before.uiViolations);
    });
    // With fewer operations or a dead thread the two zeros above would prove nothing.
    recorder.expect("audio.ui_thread", state->problemElement, state->problem.empty(), state->problem);
    recorder.expect("audio.lock", {}, !state->threw.load(), "a thread of the probe ended with an exception");
    static_cast<void>(client.takeEvents());  // searches the documents for forbidden text
}

}  // namespace ThreadingPart

/// The seven checks of the group. Calls sweepOnce(run, SweepScope::All), which does nothing when it has already run.
inline void threadingChecks(ProbeRun& run) {
    CheckRecorder& recorder = run.recorder();
    ThreadingPart::countersCount(run);

    recorder.runCheck("audio.parameters", [&run] { sweepOnce(run, SweepScope::All); });
    ThreadingPart::sweepChangedNothing(run);

    recorder.runCheck("audio.lock", [&run] { ThreadingPart::operationsBesideAudio(run); });
    run.joinThreads();
    run.stopAudio();
    if (run.hooks().setAudioThread) {
        run.hooks().setAudioThread({});  // the system may give the identifier to a later thread
    }
}

}  // namespace Krate::TestSupport::detail
