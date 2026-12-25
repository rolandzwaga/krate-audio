#pragma once

// ==============================================================================
// Profundum - the Presentation API's provider (Krate Demo Phase 11)
// ==============================================================================
// Spec: specs/krate-demo-phase11/spec.md (FR-008, FR-010, FR-021 to FR-045, FR-052 to FR-054, FR-057, FR-058)
// Plan: specs/krate-demo-phase11/plan.md (sections 2.3 to 2.5, 3.5)
//
// Checks and queues requests on the calling thread, answers queries from a snapshot, and applies everything on the UI
// thread, in the tick. It touches no view: UI::PresentationEditor does.
//
// Compiled only when KRATE_PRESENTATION_API is ON (Windows presentation builds, never a product build).
// ==============================================================================

#if KRATE_PRESENTATION_API

#include "controller/presentation_operations.h"
#include "controller/presentation_test_seams.h"
#include "controller/presentation_view_state.h"

#include "presentation/presentation_contract.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace Profundum {

namespace UI {
class PresentationEditor;  // ui/presentation_editor.h
}

class PresentationProvider final : public Presentation::IPresentationProvider {
public:
    /// The service owns the seams and outlives the provider.
    PresentationProvider(std::thread::id uiThread, Presentation::OperationId firstOperationId,
                         const PresentationTestSeams& seams) noexcept;

    // IPresentationProvider, any non-audio thread:
    Presentation::NegotiateResponse negotiatePresentationVersion(
        const Presentation::VersionRange& offered) noexcept override;
    Presentation::CapabilitiesResponse getPresentationCapabilities() noexcept override;
    Presentation::LifecycleResponse getLifecycleStatus() noexcept override;
    Presentation::SchemaResponse getPresentationSchema() noexcept override;
    Presentation::StateResponse getPresentationState(const Presentation::StateQuery& query) noexcept override;
    Presentation::OperationStatusResponse getOperationStatus(Presentation::OperationId operationId) noexcept override;
    Presentation::ActionResponse performPresentationAction(
        const Presentation::ActionRequest& request) noexcept override;
    Presentation::StateChangeResponse setPresentationState(
        const Presentation::StateChangeRequest& request) noexcept override;
    Presentation::CancelResponse cancelOperation(Presentation::OperationId operationId) noexcept override;
    Presentation::ActionResponse clearAllHighlights(const Presentation::OperationOptions& options) noexcept override;
    Presentation::ActionResponse resetPresentationState(
        const Presentation::OperationOptions& options) noexcept override;

    // UI thread:
    void setPresentationEventSink(Presentation::IPresentationEventSink* sink) noexcept override;
    void onEditorOpened(UI::PresentationEditor& editor) noexcept;
    void onEditorClosing() noexcept;  // FR-042; no event (PD9)
    void shutdown() noexcept;         // FR-045; the sink is never called again
    void onUiTick() noexcept;
    [[nodiscard]] Presentation::OperationId nextOperationId() const noexcept;

private:
    friend struct PresentationTestAccess;  // defined only in plugins/profundum/tests
    void raiseSchemaGeneration();          // FR-054; no product call (DS11)

    using Clock = std::chrono::steady_clock;
    using EventList = std::vector<Presentation::PresentationEvent>;

    struct Snapshot {
        bool editorOpen = false;
        std::int64_t schemaGeneration = 1;
        PresentationViewState view;
    };
    /// A failed check, with the step that decides which of several is answered.
    struct CheckFailure {
        Presentation::CheckStep step = Presentation::CheckStep::ShapeAndBounds;
        Presentation::PresentationError error;
    };
    /// An operation whose menu still fades in. Several can wait for one menu (PD8).
    struct PendingOpen {
        Presentation::OperationId id;
        std::size_t row;
        std::optional<Clock::time_point> deadline;
        std::vector<Presentation::ChangeResult> results;  // of a set_presentation_state
        bool menuClosed = false;                          // set by describeStep; endClosedOpens then ends it
    };

    // Any thread.
    [[nodiscard]] Clock::time_point now() const;
    [[nodiscard]] Snapshot snapshot() const;
    [[nodiscard]] bool offersAction(Presentation::ElementType type, Presentation::ActionType action) const noexcept;

    // A request, on the calling thread. The caller holds operationsMutex_, except for admitWithoutElement, which takes it.
    [[nodiscard]] std::optional<Presentation::PresentationError> checkAction(
        const Presentation::ActionRequest& request) const;
    /// Steps 1 to 6 of the request and of every change. `results` gets one entry per change, or none when the number of
    /// changes is out of bounds (ruling R-1).
    [[nodiscard]] std::optional<Presentation::PresentationError> checkStateChanges(
        const Presentation::StateChangeRequest& request, std::vector<Presentation::ChangeResult>& results) const;
    [[nodiscard]] std::optional<CheckFailure> checkChange(const Presentation::StateChange& change) const;
    [[nodiscard]] Presentation::ActionResponse admitWithoutElement(Presentation::OperationKind kind,
                                                                   const PresentationRequest& request,
                                                                   const Presentation::OperationOptions& options);
    /// Queues the operation, or records it as failed when `error` is set or 256 have not ended. A refused
    /// set_presentation_state is recorded with `results`.
    [[nodiscard]] Presentation::ActionResponse admit(Presentation::OperationRecord record,
                                                     const PresentationRequest& request,
                                                     std::optional<std::int64_t> timeoutMs,
                                                     std::optional<Presentation::PresentationError> error,
                                                     const std::vector<Presentation::ChangeResult>& results = {});

    // The tick, on the UI thread with an open editor. No lock is held while a view changes or an event is delivered.
    void runTick();
    void stopWaitingOpens();
    [[nodiscard]] std::optional<Presentation::PresentationError> stopReason(const PendingOpen& open) const;
    void completeDrawnOpens();
    void applyQueued();
    void apply(const QueuedOperation& operation);
    [[nodiscard]] bool waitsForMenu(const PresentationRequest& request) const;
    /// `results` has one entry per change, all not_applied.
    [[nodiscard]] std::optional<Presentation::PresentationError> applyChanges(
        EventList& events, Presentation::OperationId operationId, const Presentation::StateChangeRequest& request,
        std::vector<Presentation::ChangeResult>& results);
    /// Makes one change and appends its state events, also those of a change that failed half-way.
    [[nodiscard]] std::optional<Presentation::PresentationError> applyAction(EventList& events,
                                                                             Presentation::OperationId operationId,
                                                                             const std::string& elementId,
                                                                             Presentation::ActionType action,
                                                                             std::optional<std::int64_t> durationMs);

    // Changes of the views, which the caller describes afterwards: described_ is still what showed before.
    [[nodiscard]] std::optional<Presentation::PresentationError> changeViews(std::size_t row,
                                                                             Presentation::ActionType action,
                                                                             std::optional<std::int64_t> durationMs);
    [[nodiscard]] std::optional<Presentation::PresentationError> selectTabs(int page, int tab);
    [[nodiscard]] std::optional<Presentation::PresentationError> resetViews();
    void clearHighlights();
    /// Closes the open popup when it lies on a page or tab that `view` does not show. false = it did not close.
    [[nodiscard]] bool closePopupHiddenIn(const PresentationViewState& view);
    void removeOverlaysHiddenIn(const PresentationViewState& view);

    void expireHighlights();
    /// Describes and sends what changed without an operation: by the user, or because a highlight's time was over.
    void reportOutsideChanges();
    /// Appends the state events that lead from described_ to `view`, which becomes the new described_.
    void describe(EventList& events, const PresentationViewState& view,
                  std::optional<Presentation::OperationId> operationId);
    void describeStep(EventList& events, const PresentationViewState& view,
                      std::optional<Presentation::OperationId> operationId);
    void publish();  // described_ becomes the snapshot's view
    /// Ends the operations whose menu has closed. Their terminal events wait until the caller has sent its state events.
    void endClosedOpens(const Presentation::PresentationError& error);
    /// The contract's order: the snapshot, the status, the state events, the terminal event. An open that this operation
    /// superseded ends just before it (PD7).
    void finish(Presentation::OperationId id, Presentation::OperationStatus status,
                std::optional<Presentation::PresentationError> error, std::vector<Presentation::ChangeResult> results,
                EventList events);
    void send(EventList events);
    void sendWaitingTerminals();

    std::thread::id uiThread_;
    const PresentationTestSeams* seams_;
    Presentation::PresentationCapabilities capabilities_;  // never changes, so any thread reads it

    // Taken in this order. snapshot_.editorOpen changes only with both held, so an operation that was admitted against an
    // open editor is queued before a close ends the queue.
    mutable PresentationTrackedMutex operationsMutex_;
    PresentationOperations operations_;  // guarded by operationsMutex_
    mutable PresentationTrackedMutex snapshotMutex_;
    Snapshot snapshot_;  // guarded by snapshotMutex_

    // UI thread only.
    Presentation::IPresentationEventSink* sink_ = nullptr;
    std::uint64_t lastSequence_ = 0;
    UI::PresentationEditor* editor_ = nullptr;  // while an editor is open
    bool inTick_ = false;
    std::vector<PendingOpen> waiting_;
    PresentationViewState described_;  // what the events sent so far lead to
    std::array<Clock::time_point, kNumPresentationRows> highlightEnds_{};  // of the rows whose mark is Timed
};

}  // namespace Profundum

#endif  // KRATE_PRESENTATION_API
