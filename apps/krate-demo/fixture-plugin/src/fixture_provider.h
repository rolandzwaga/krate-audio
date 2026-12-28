#pragma once
// Krate Demo fixture: the presentation provider (specs/krate-demo-phase3 plan §3.3 row fixture_provider, "UI thread and
// timer", "Order of apply", "Drain and re-entry"; FR-030 to FR-041). Requests are checked on the calling thread against
// the published snapshot; mutations are queued and applied on the UI thread through FixtureViewHost. It holds no
// parameter state and changes no parameter (FR-040). Frozen; T090 and specs/krate-demo-phase12 T033 added private members
// only.

#include "fixture_live_objects.h"
#include "fixture_operation_tracker.h"
#include "fixture_snapshot.h"
#include "fixture_test_seams.h"
#include "fixture_ui_dispatcher.h"
#include "fixture_view_host.h"

#include "presentation/presentation_contract.h"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace Krate::DemoFixture {

namespace Presentation = Plugins::Presentation;

class FixtureProvider final : public Presentation::IPresentationProvider {
public:
    FixtureProvider(FixtureViewHost& views, std::thread::id uiThread) noexcept;

    // Thread: any non-audio thread. Editor-independent.
    Presentation::NegotiateResponse
    negotiatePresentationVersion(const Presentation::VersionRange& offered) noexcept override;
    // Thread: any non-audio thread. Editor-independent.
    Presentation::CapabilitiesResponse getPresentationCapabilities() noexcept override;
    // Thread: any non-audio thread. Editor-independent.
    Presentation::LifecycleResponse getLifecycleStatus() noexcept override;
    // Thread: any non-audio thread. Editor-independent, static.
    Presentation::SchemaResponse getPresentationSchema() noexcept override;
    // Thread: any non-audio thread. Needs an editor.
    Presentation::StateResponse getPresentationState(const Presentation::StateQuery& query) noexcept override;
    // Thread: any non-audio thread. Editor-independent.
    Presentation::OperationStatusResponse getOperationStatus(Presentation::OperationId operationId) noexcept override;
    // Thread: any non-audio thread. Needs an editor.
    Presentation::ActionResponse
    performPresentationAction(const Presentation::ActionRequest& request) noexcept override;
    // Thread: any non-audio thread. Needs an editor.
    Presentation::StateChangeResponse
    setPresentationState(const Presentation::StateChangeRequest& request) noexcept override;
    // Thread: any non-audio thread. Editor-independent.
    Presentation::CancelResponse cancelOperation(Presentation::OperationId operationId) noexcept override;
    // Thread: any non-audio thread. Needs an editor.
    Presentation::ActionResponse clearAllHighlights(const Presentation::OperationOptions& options) noexcept override;
    // Thread: any non-audio thread. Needs an editor.
    Presentation::ActionResponse
    resetPresentationState(const Presentation::OperationOptions& options) noexcept override;
    // Thread: UI thread. nullptr unregisters; after it returns the old sink is never called (FR-045).
    void setPresentationEventSink(Presentation::IPresentationEventSink* sink) noexcept override;

    // UI thread: drains the dispatcher, applies, publishes, sends events, checks timeouts (FR-041).
    void onUiTick() noexcept;
    // UI thread.
    void onEditorOpened() noexcept;
    // UI thread: every non-terminal operation ends cancelled (reason editor_closed).
    void onEditorClosing() noexcept;
    // UI thread: as onEditorClosing, then the sink is cleared and never called again.
    void shutdown() noexcept;

private:
    friend struct FixtureTestAccess;   // defined only in apps/krate-demo/fixture-plugin/tests
    friend class FixtureEditor;        // T092: open() reads seams_.drain (DS6)

    // What the tracker's record cannot hold: the element and action of a perform, the per-change results of a
    // set_presentation_state, and the error of an operation that failed in its own response (the tracker begins such a
    // record terminal, without an error). Merged into get_operation_status's record.
    struct OperationNote {
        Presentation::OperationId id = 0;
        std::optional<std::string> elementId;
        std::optional<Presentation::ActionType> action;
        std::vector<Presentation::ChangeResult> results;
        std::optional<Presentation::PresentationError> error;
    };
    // A highlight the provider drew (UI thread): its style, persistence and, for a durationMs highlight, its expiry.
    struct HighlightRecord {
        std::string style;
        bool persistent = true;
        std::chrono::steady_clock::time_point expiry{};
    };
    using EventList = std::vector<Presentation::PresentationEvent>;

    // Any thread.
    [[nodiscard]] std::chrono::steady_clock::time_point now() const;
    [[nodiscard]] static std::chrono::steady_clock::time_point deadlineFor(std::chrono::steady_clock::time_point enqueued,
                                                                           std::optional<std::int64_t> timeoutMs);
    Presentation::OperationId failAtOnce(Presentation::OperationKind kind, const Presentation::PresentationError& error,
                                         OperationNote note);
    void storeNote(OperationNote note);
    [[nodiscard]] std::optional<OperationNote> findNote(Presentation::OperationId id) const;
    void setNoteResults(Presentation::OperationId id, std::vector<Presentation::ChangeResult> results);
    [[nodiscard]] std::optional<Presentation::OperationRecord> mergedRecord(Presentation::OperationId id) const;
    Presentation::ActionResponse enqueueSimple(Presentation::OperationKind kind, PresentationOperation operation,
                                               const Presentation::OperationOptions& options);

    // UI thread.
    [[nodiscard]] Presentation::PresentationState buildState(const FixtureViewState& views) const;
    void step(EventList& events, std::optional<Presentation::OperationId> operationId);
    void describe(Presentation::PresentationState current, EventList& events,
                  std::optional<Presentation::OperationId> operationId);
    void publishCurrent();
    void send(Presentation::PresentationEvent event) noexcept;
    void sendTerminal(Presentation::OperationId id) noexcept;
    void finish(Presentation::OperationId id, Presentation::OperationStatus status,
                std::optional<Presentation::PresentationError> error, const EventList& events);
    void processEntry(FixtureQueuedOperation&& entry);
    void applyEntry(const FixtureQueuedOperation& entry);
    void syncExternal();
    void describeWhatClosed(EventList& events);
    void expireHighlights();
    void resolveAllCancelled();
    [[nodiscard]] bool elementAvailableNow(std::size_t index) const;
    std::optional<Presentation::PresentationError> applyProperty(std::size_t index, Presentation::StateProperty property,
                                                                 bool value, const std::string& style, bool persistent,
                                                                 std::chrono::steady_clock::time_point expiry,
                                                                 EventList& events, Presentation::OperationId id);
    std::optional<Presentation::PresentationError> selectTab(std::size_t index, EventList& events,
                                                             std::optional<Presentation::OperationId> id);
    std::optional<Presentation::PresentationError> setPopupOpen(std::size_t index, bool open, EventList& events,
                                                                std::optional<Presentation::OperationId> id);
    std::optional<Presentation::PresentationError> setTooltipVisible(std::size_t index, bool visible,
                                                                     EventList& events,
                                                                     std::optional<Presentation::OperationId> id);
    void setPanelExpanded(bool expanded, EventList& events, std::optional<Presentation::OperationId> id);
    void scrollRegionIntoView(EventList& events, std::optional<Presentation::OperationId> id);
    void resetScroll(EventList& events, std::optional<Presentation::OperationId> id);
    std::optional<Presentation::PresentationError> setHighlight(std::size_t index, const std::string& style,
                                                                bool persistent,
                                                                std::chrono::steady_clock::time_point expiry,
                                                                EventList& events, Presentation::OperationId id);
    void clearHighlightOf(std::size_t index, EventList& events, std::optional<Presentation::OperationId> id);
    void clearHiddenSubtree(std::size_t keptTab, EventList& events, std::optional<Presentation::OperationId> id);

    FixtureViewHost& views_;
    std::thread::id uiThread_;
    FixtureTestSeams seams_;
    FixtureUiDispatcher dispatcher_;
    FixtureOperationTracker tracker_;
    FixturePresentationSnapshot snapshot_;
    std::thread::id lastDrainThread_;
    int inDrain_ = 0;   // UI thread only: nesting depth of onUiTick (plan §3.3 "Drain and re-entry")
    FixtureLiveToken<FixtureLiveKind::Provider> live_;

    // T090. Held across a mutation's checks, its tracker begin and its push, and by onEditorClosing / shutdown, so an
    // operation admitted against an open editor is always queued before the close cancels the queue. Outermost lock:
    // the snapshot, tracker, dispatcher and notes locks are taken inside it, never the other way round. Never taken by
    // onUiTick, so no drain waits for a request thread.
    std::mutex admissionMutex_;
    mutable std::mutex notesMutex_;
    std::vector<OperationNote> notes_;                         // guarded by notesMutex_
    std::vector<Presentation::OperationId> deferredTerminal_;  // guarded by notesMutex_: failed in their own response
    std::atomic<bool> shutDown_{false};
    // UI thread only.
    Presentation::IPresentationEventSink* sink_ = nullptr;
    bool editorOpen_ = false;
    std::uint64_t lastSequence_ = 0;
    std::vector<FixtureQueuedOperation> waiting_;   // delayed entries the full dispatcher could not take back
    std::map<std::string, HighlightRecord, std::less<>> highlights_;
    std::optional<Presentation::PresentationState> lastSeen_;   // the state the last events described
};

} // namespace Krate::DemoFixture
