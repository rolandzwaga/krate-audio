#pragma once

// ==============================================================================
// Presentation helper - operation records and queue (Krate Demo Phase 17)
// ==============================================================================
// Spec: specs/krate-demo-phase17/spec.md (FR-003, FR-013, FR-031)
// Plan: specs/krate-demo-phase17/plan.md (section 3.3)
//
// Identifiers that only rise, at most 256 open operations and the records of the last 256 that ended.
//
// Thread: not thread-safe. The provider's operationsMutex_ guards the one instance, on any thread but audio.
// ==============================================================================

#include "presentation/helper/presentation_test_seams.h"
#include "presentation/presentation_contract.h"

#include <chrono>
#include <cstddef>
#include <optional>
#include <variant>
#include <vector>

namespace Krate::Plugins::Presentation {

// Neither carries anything: the timeout of the two operations is QueuedOperation::deadline. Plain data; any thread.
struct ClearAllHighlightsRequest {};
struct ResetPresentationRequest {};

using PresentationRequest =
    std::variant<ActionRequest, StateChangeRequest, ClearAllHighlightsRequest, ResetPresentationRequest>;

/// Plain data; any thread.
struct QueuedOperation {
    OperationId id = 0;  // 0 = not issued yet
    PresentationRequest request;
    std::optional<std::chrono::steady_clock::time_point> deadline;
};

/// What the terminal event of an ended operation carries. Plain data; any thread.
struct TerminalEvent {
    OperationId id = 0;
    OperationStatus status = OperationStatus::Failed;
    std::optional<PresentationError> error;
};

/// Not thread-safe: every call is made with the provider's operationsMutex_ held.
class PresentationOperations {
public:
    /// `seams` must outlive this object.
    PresentationOperations(OperationId firstId, const PresentationTestSeams& seams);

    /// Records a new operation. nullopt when 256 have not ended (too_many_pending_operations).
    [[nodiscard]] std::optional<OperationId> admitOperation(OperationRecord record);
    /// Records an operation that failed in its own response; always succeeds.
    OperationId recordFailed(OperationRecord record);
    /// `operation.id` comes from admitOperation(). The queue keeps the order of the calls.
    void queueOperation(QueuedOperation operation);
    /// Empties the queue; the operations taken count as applying from here on.
    [[nodiscard]] std::vector<QueuedOperation> takeQueued();
    /// queued -> cancelled at once; applying -> flag only, the current status is returned.
    std::optional<CancelResult> cancelOperationById(OperationId id);
    [[nodiscard]] bool cancelRequested(OperationId id) const;
    /// False for an operation that has ended, or that was never admitted.
    [[nodiscard]] bool isStillOpen(OperationId id) const noexcept;
    /// Ends an open operation; any other identifier, or a status that is not terminal, changes nothing. For
    /// set_presentation_state `results` holds one entry per change. The terminal event waits for takeUnsentTerminals(),
    /// unless the operation ends cancelled with the reason editor_closed.
    void endOperation(OperationId id, OperationStatus status, std::optional<PresentationError> error,
                      std::vector<ChangeResult> results);
    void setPending(OperationId id);
    /// editor_closed: ends every open operation cancelled, without a terminal event. A set_presentation_state reports
    /// every change not_applied; one that was applied in part goes through endOperation() first, with its own results.
    void cancelAllOperations(const PresentationError& error);
    [[nodiscard]] std::optional<OperationRecord> recordOf(OperationId id) const;
    [[nodiscard]] std::size_t openCount() const noexcept;
    /// The terminal events that still wait, in the order the operations ended; none waits afterwards.
    [[nodiscard]] std::vector<TerminalEvent> takeUnsentTerminals();
    /// The final records of the operations that ended since the last call, in that order; empty while the seam
    /// onOperationEnded is not set. This class never calls the seam: it runs under the provider's lock, and the seam is
    /// called outside it.
    [[nodiscard]] std::vector<OperationRecord> takeEndedRecords();
    [[nodiscard]] OperationId nextOperationId() const noexcept;

private:
    struct Internals;  // the private helpers, defined in the .cpp

    struct OpenOperation {  // accepted or pending
        OperationRecord record;
        std::vector<ChangeResult> notApplied;  // the results if it is cancelled before it is applied
        bool cancelRequested = false;
    };

    const PresentationTestSeams* seams_;
    OperationId nextId_;
    std::vector<OpenOperation> open_;     // in identifier order
    std::vector<QueuedOperation> queue_;  // every entry is also in open_
    std::vector<OperationRecord> kept_;   // ended; in the order they ended, the oldest first
    std::vector<TerminalEvent> unsent_;   // apart from kept_: an event outlives its dropped record
    std::vector<OperationRecord> ended_;  // for takeEndedRecords()
};

}  // namespace Krate::Plugins::Presentation
