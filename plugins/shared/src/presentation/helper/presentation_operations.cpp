// ==============================================================================
// Presentation helper - operation records and queue (Krate Demo Phase 17, plan section 3.3)
// ==============================================================================

#include "presentation/helper/presentation_operations.h"

#include <algorithm>
#include <cassert>
#include <utility>

namespace Krate::Plugins::Presentation {

namespace {

namespace Limits = PresentationLimits;

/// The iterator of the open operation with this identifier, or the past-the-end one.
template <typename Operations>
auto findById(Operations& operations, OperationId id) {
    return std::ranges::find_if(operations,
                                [id](const auto& operation) { return operation.record.operationId == id; });
}

/// A pending operation can only go to a terminal status (isValidStatusTransition).
constexpr bool isTerminal(OperationStatus status) noexcept {
    return isValidStatusTransition(OperationStatus::Pending, status);
}

}  // namespace

struct PresentationOperations::Internals {
    /// Takes an operation out of the open ones, and out of the queue if it is still there.
    static OpenOperation takeOpen(PresentationOperations& self, std::vector<OpenOperation>::iterator operation) {
        OpenOperation taken = std::move(*operation);
        self.open_.erase(operation);
        const OperationId id = taken.record.operationId;
        std::erase_if(self.queue_, [id](const QueuedOperation& queued) { return queued.id == id; });
        return taken;
    }

    /// The one way to end: writes the final record and keeps it, for recordOf() and for takeEndedRecords().
    static void retireRecord(PresentationOperations& self, OperationRecord record, OperationStatus status,
                             std::optional<PresentationError> error, bool eventWaits) {
        assert(isTerminal(status) && isValidStatusTransition(record.status, status));
        record.status = status;
        record.error = std::move(error);
        if (self.kept_.size() >= Limits::kMaxKeptOperationRecords) {
            self.kept_.erase(self.kept_.begin());  // the record only: its event may still wait
        }
        self.kept_.push_back(std::move(record));
        const OperationRecord& ended = self.kept_.back();
        if (eventWaits) {
            self.unsent_.push_back({.id = ended.operationId, .status = ended.status, .error = ended.error});
        }
        if (self.seams_->onOperationEnded) {
            self.ended_.push_back(ended);
        }
    }
};

PresentationOperations::PresentationOperations(OperationId firstId, const PresentationTestSeams& seams)
    : seams_(&seams), nextId_(firstId) {
    // Both are bounded, so keeping a record never allocates for the list again.
    open_.reserve(Limits::kMaxNonTerminalOperations);
    kept_.reserve(Limits::kMaxKeptOperationRecords);
}

std::optional<OperationId> PresentationOperations::admitOperation(OperationRecord record) {
    assert(!isTerminal(record.status) && "an operation that has ended goes through recordFailed");
    if (open_.size() >= Limits::kMaxNonTerminalOperations) {
        return std::nullopt;
    }
    const OperationId id = nextId_++;
    record.operationId = id;
    open_.push_back({.record = std::move(record), .notApplied = {}, .cancelRequested = false});
    return id;
}

OperationId PresentationOperations::recordFailed(OperationRecord record) {
    const OperationId id = nextId_++;
    record.operationId = id;
    record.status = OperationStatus::Accepted;  // the caller may have set Failed already; retireRecord() sets it
    std::optional<PresentationError> error = std::exchange(record.error, std::nullopt);
    Internals::retireRecord(*this, std::move(record), OperationStatus::Failed, std::move(error), true);
    return id;
}

void PresentationOperations::queueOperation(QueuedOperation operation) {
    const auto admitted = findById(open_, operation.id);
    if (admitted == open_.end()) {
        return;
    }
    if (const auto* const request = std::get_if<StateChangeRequest>(&operation.request)) {
        admitted->notApplied.reserve(request->changes.size());
        for (const StateChange& change : request->changes) {
            admitted->notApplied.push_back({.elementId = change.elementId,
                                            .property = change.property,
                                            .outcome = ChangeOutcome::NotApplied,
                                            .error = std::nullopt});
        }
    }
    queue_.push_back(std::move(operation));
}

std::vector<QueuedOperation> PresentationOperations::takeQueued() {
    return std::exchange(queue_, std::vector<QueuedOperation>{});
}

std::optional<CancelResult> PresentationOperations::cancelOperationById(OperationId id) {
    if (const auto operation = findById(open_, id); operation != open_.end()) {
        if (std::ranges::find(queue_, id, &QueuedOperation::id) == queue_.end()) {
            operation->cancelRequested = true;
            return CancelResult{.operationId = id, .status = operation->record.status, .alreadyTerminal = false};
        }
        PresentationError error;
        error.code = ErrorCode::OperationCancelled;
        error.message = "The operation was cancelled before it was applied.";
        OpenOperation taken = Internals::takeOpen(*this, operation);
        taken.record.results = std::move(taken.notApplied);
        Internals::retireRecord(*this, std::move(taken.record), OperationStatus::Cancelled, std::move(error), true);
        return CancelResult{.operationId = id, .status = OperationStatus::Cancelled, .alreadyTerminal = false};
    }
    if (const auto record = std::ranges::find(kept_, id, &OperationRecord::operationId); record != kept_.end()) {
        return CancelResult{.operationId = id, .status = record->status, .alreadyTerminal = true};
    }
    return std::nullopt;
}

bool PresentationOperations::cancelRequested(OperationId id) const {
    const auto operation = findById(open_, id);
    return operation != open_.end() && operation->cancelRequested;
}

bool PresentationOperations::isStillOpen(OperationId id) const noexcept { return findById(open_, id) != open_.end(); }

void PresentationOperations::endOperation(OperationId id, OperationStatus status,
                                          std::optional<PresentationError> error, std::vector<ChangeResult> results) {
    const auto operation = findById(open_, id);
    if (operation == open_.end() || !isTerminal(status)) {
        return;
    }
    const bool editorClosed =
        status == OperationStatus::Cancelled && error.has_value() && error->reason == "editor_closed";
    OpenOperation taken = Internals::takeOpen(*this, operation);
    taken.record.results = std::move(results);
    Internals::retireRecord(*this, std::move(taken.record), status, std::move(error), !editorClosed);
}

void PresentationOperations::setPending(OperationId id) {
    const auto operation = findById(open_, id);
    if (operation != open_.end() && isValidStatusTransition(operation->record.status, OperationStatus::Pending)) {
        operation->record.status = OperationStatus::Pending;
    }
}

void PresentationOperations::cancelAllOperations(const PresentationError& error) {
    while (!open_.empty()) {
        std::optional<PresentationError> copy(error);  // first: if it throws, no operation is lost
        OpenOperation taken = Internals::takeOpen(*this, open_.begin());
        taken.record.results = std::move(taken.notApplied);
        Internals::retireRecord(*this, std::move(taken.record), OperationStatus::Cancelled, std::move(copy), false);
    }
}

std::optional<OperationRecord> PresentationOperations::recordOf(OperationId id) const {
    if (const auto operation = findById(open_, id); operation != open_.end()) {
        return operation->record;
    }
    if (const auto record = std::ranges::find(kept_, id, &OperationRecord::operationId); record != kept_.end()) {
        return *record;
    }
    return std::nullopt;  // never issued, or dropped
}

std::size_t PresentationOperations::openCount() const noexcept { return open_.size(); }

std::vector<TerminalEvent> PresentationOperations::takeUnsentTerminals() {
    return std::exchange(unsent_, std::vector<TerminalEvent>{});
}

std::vector<OperationRecord> PresentationOperations::takeEndedRecords() {
    return std::exchange(ended_, std::vector<OperationRecord>{});
}

OperationId PresentationOperations::nextOperationId() const noexcept { return nextId_; }

}  // namespace Krate::Plugins::Presentation
