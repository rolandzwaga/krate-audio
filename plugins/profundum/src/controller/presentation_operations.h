#pragma once

// ==============================================================================
// Profundum - operation records and queue of the Presentation API (Krate Demo Phase 11)
// ==============================================================================
// Spec: specs/krate-demo-phase11/spec.md (FR-033, FR-035, SC-014)
// Plan: specs/krate-demo-phase11/plan.md (section 3.4, PD6, PD14, PD17)
//
// Compiled only when KRATE_PRESENTATION_API is ON (Windows presentation builds, never a product build).
// ==============================================================================

#if KRATE_PRESENTATION_API

#include "controller/presentation_test_seams.h"

#include "presentation/presentation_contract.h"

#include <chrono>
#include <cstddef>
#include <optional>
#include <variant>
#include <vector>

namespace Profundum {

// Neither carries anything: the timeout of the two operations is QueuedOperation::deadline.
struct ClearAllHighlightsRequest {};
struct ResetPresentationRequest {};

using PresentationRequest = std::variant<Presentation::ActionRequest, Presentation::StateChangeRequest,
                                         ClearAllHighlightsRequest, ResetPresentationRequest>;

struct QueuedOperation {
    Presentation::OperationId id = 0;  // 0 = not issued yet
    PresentationRequest request;
    std::optional<std::chrono::steady_clock::time_point> deadline;
};

/// What the terminal event of an ended operation carries.
struct TerminalEvent {
    Presentation::OperationId id = 0;
    Presentation::OperationStatus status = Presentation::OperationStatus::Failed;
    std::optional<Presentation::PresentationError> error;
};

class PresentationOperations {  // not thread-safe: the provider's operationsMutex_ guards it
public:
    /// `seams` must outlive this object.
    PresentationOperations(Presentation::OperationId firstId, const PresentationTestSeams& seams);

    /// Records a new operation. nullopt when 256 have not ended (too_many_pending_operations).
    std::optional<Presentation::OperationId> begin(Presentation::OperationRecord record);
    /// Records an operation that failed in its own response; always succeeds.
    Presentation::OperationId recordFailed(Presentation::OperationRecord record);
    /// `op.id` comes from begin(). The queue keeps the order of the calls.
    void enqueue(QueuedOperation op);
    /// Empties the queue; the operations taken count as applying from here on.
    std::vector<QueuedOperation> takeQueued();
    /// queued -> cancelled at once; applying -> flag only, the current status is returned (PD6).
    std::optional<Presentation::CancelResult> requestCancel(Presentation::OperationId id);
    [[nodiscard]] bool cancelRequested(Presentation::OperationId id) const;
    /// Ends an open operation; any other identifier, or a status that is not terminal, changes nothing. For
    /// set_presentation_state `results` holds one entry per change. The terminal event waits for takeUnsentTerminals(),
    /// unless the operation ends cancelled with the reason editor_closed.
    void end(Presentation::OperationId id, Presentation::OperationStatus status,
             std::optional<Presentation::PresentationError> error, std::vector<Presentation::ChangeResult> results);
    void setPending(Presentation::OperationId id);
    /// editor_closed: ends every open operation cancelled, without a terminal event. A set_presentation_state reports
    /// every change not_applied; one that was applied in part goes through end() first, with its own results.
    void cancelAll(const Presentation::PresentationError& error);
    [[nodiscard]] std::optional<Presentation::OperationRecord> find(Presentation::OperationId id) const;
    [[nodiscard]] std::size_t notEnded() const noexcept;
    /// The terminal events that still wait, in the order the operations ended; none waits afterwards.
    std::vector<TerminalEvent> takeUnsentTerminals();
    [[nodiscard]] Presentation::OperationId nextId() const noexcept;

private:
    struct OpenOperation {  // accepted or pending
        Presentation::OperationRecord record;
        std::vector<Presentation::ChangeResult> notApplied;  // the results if it is cancelled before it is applied
        bool cancelRequested = false;
    };

    /// Takes an operation out of the open ones, and out of the queue if it is still there.
    OpenOperation takeOpen(std::vector<OpenOperation>::iterator operation);
    /// The one way to end: writes the final record, keeps it and reports it to onOperationEnded.
    void retire(Presentation::OperationRecord record, Presentation::OperationStatus status,
                std::optional<Presentation::PresentationError> error, bool eventWaits);

    const PresentationTestSeams* seams_;
    Presentation::OperationId nextId_;
    std::vector<OpenOperation> open_;     // in identifier order
    std::vector<QueuedOperation> queue_;  // every entry is also in open_
    std::vector<Presentation::OperationRecord> kept_;  // ended; in the order they ended, the oldest first
    std::vector<TerminalEvent> unsent_;  // apart from kept_: an event outlives its dropped record (contract rule 5)
};

}  // namespace Profundum

#endif  // KRATE_PRESENTATION_API
