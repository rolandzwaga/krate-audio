// ==============================================================================
// Seraphis - operation records and queue of the Presentation API (Krate Demo Phase 13, plan section 3.4)
// ==============================================================================

#include "controller/presentation_operations.h"

#if KRATE_PRESENTATION_API

#include <algorithm>
#include <cassert>
#include <utility>

namespace Seraphis {

namespace {

namespace Limits = Presentation::PresentationLimits;
using Presentation::OperationId;
using Presentation::OperationRecord;
using Presentation::OperationStatus;

/// The iterator of the open operation with this identifier, or end().
template <typename Operations>
auto findById(Operations& operations, OperationId id) {
    return std::ranges::find_if(operations,
                                [id](const auto& operation) { return operation.record.operationId == id; });
}

/// A pending operation can only go to a terminal status (isValidStatusTransition).
constexpr bool isTerminal(OperationStatus status) noexcept {
    return Presentation::isValidStatusTransition(OperationStatus::Pending, status);
}

}  // namespace

PresentationOperations::PresentationOperations(OperationId firstId, const PresentationTestSeams& seams)
    : seams_(&seams), nextId_(firstId) {
    // Both are bounded, so keeping a record never allocates for the list again.
    open_.reserve(Limits::kMaxNonTerminalOperations);
    kept_.reserve(Limits::kMaxKeptOperationRecords);
}

std::optional<OperationId> PresentationOperations::begin(OperationRecord record) {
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
    record.status = OperationStatus::Accepted;  // the caller may have set Failed already; retire() sets it
    std::optional<Presentation::PresentationError> error = std::exchange(record.error, std::nullopt);
    retire(std::move(record), OperationStatus::Failed, std::move(error), true);
    return id;
}

void PresentationOperations::enqueue(QueuedOperation op) {
    const auto operation = findById(open_, op.id);
    if (operation == open_.end()) {
        return;
    }
    if (const auto* const request = std::get_if<Presentation::StateChangeRequest>(&op.request)) {
        operation->notApplied.reserve(request->changes.size());
        for (const Presentation::StateChange& change : request->changes) {
            operation->notApplied.push_back({.elementId = change.elementId,
                                             .property = change.property,
                                             .outcome = Presentation::ChangeOutcome::NotApplied,
                                             .error = std::nullopt});
        }
    }
    queue_.push_back(std::move(op));
}

std::vector<QueuedOperation> PresentationOperations::takeQueued() {
    return std::exchange(queue_, std::vector<QueuedOperation>{});
}

std::optional<Presentation::CancelResult> PresentationOperations::requestCancel(OperationId id) {
    if (const auto operation = findById(open_, id); operation != open_.end()) {
        if (std::ranges::find(queue_, id, &QueuedOperation::id) == queue_.end()) {
            operation->cancelRequested = true;
            return Presentation::CancelResult{
                .operationId = id, .status = operation->record.status, .alreadyTerminal = false};
        }
        Presentation::PresentationError error;
        error.code = Presentation::ErrorCode::OperationCancelled;
        error.message = "The operation was cancelled before it was applied.";
        OpenOperation taken = takeOpen(operation);
        taken.record.results = std::move(taken.notApplied);
        retire(std::move(taken.record), OperationStatus::Cancelled, std::move(error), true);
        return Presentation::CancelResult{
            .operationId = id, .status = OperationStatus::Cancelled, .alreadyTerminal = false};
    }
    if (const auto record = std::ranges::find(kept_, id, &OperationRecord::operationId); record != kept_.end()) {
        return Presentation::CancelResult{.operationId = id, .status = record->status, .alreadyTerminal = true};
    }
    return std::nullopt;
}

bool PresentationOperations::cancelRequested(OperationId id) const {
    const auto operation = findById(open_, id);
    return operation != open_.end() && operation->cancelRequested;
}

void PresentationOperations::end(OperationId id, OperationStatus status,
                                 std::optional<Presentation::PresentationError> error,
                                 std::vector<Presentation::ChangeResult> results) {
    const auto operation = findById(open_, id);
    if (operation == open_.end() || !isTerminal(status)) {
        return;
    }
    const bool editorClosed =
        status == OperationStatus::Cancelled && error.has_value() && error->reason == "editor_closed";
    OpenOperation taken = takeOpen(operation);
    taken.record.results = std::move(results);
    retire(std::move(taken.record), status, std::move(error), !editorClosed);
}

void PresentationOperations::setPending(OperationId id) {
    const auto operation = findById(open_, id);
    if (operation != open_.end() &&
        Presentation::isValidStatusTransition(operation->record.status, OperationStatus::Pending)) {
        operation->record.status = OperationStatus::Pending;
    }
}

void PresentationOperations::cancelAll(const Presentation::PresentationError& error) {
    while (!open_.empty()) {
        std::optional<Presentation::PresentationError> copy(error);  // first: if it throws, no operation is lost
        OpenOperation taken = takeOpen(open_.begin());
        taken.record.results = std::move(taken.notApplied);
        retire(std::move(taken.record), OperationStatus::Cancelled, std::move(copy), false);
    }
}

std::optional<OperationRecord> PresentationOperations::find(OperationId id) const {
    if (const auto operation = findById(open_, id); operation != open_.end()) {
        return operation->record;
    }
    if (const auto record = std::ranges::find(kept_, id, &OperationRecord::operationId); record != kept_.end()) {
        return *record;
    }
    return std::nullopt;  // never issued, or dropped
}

std::size_t PresentationOperations::notEnded() const noexcept { return open_.size(); }

std::vector<TerminalEvent> PresentationOperations::takeUnsentTerminals() {
    return std::exchange(unsent_, std::vector<TerminalEvent>{});
}

std::vector<OperationRecord> PresentationOperations::takeEnded() {
    return std::exchange(ended_, std::vector<OperationRecord>{});
}

OperationId PresentationOperations::nextId() const noexcept { return nextId_; }

PresentationOperations::OpenOperation PresentationOperations::takeOpen(
    std::vector<OpenOperation>::iterator operation) {
    OpenOperation taken = std::move(*operation);
    open_.erase(operation);
    const OperationId id = taken.record.operationId;
    std::erase_if(queue_, [id](const QueuedOperation& op) { return op.id == id; });
    return taken;
}

void PresentationOperations::retire(OperationRecord record, OperationStatus status,
                                    std::optional<Presentation::PresentationError> error, bool eventWaits) {
    assert(isTerminal(status) && Presentation::isValidStatusTransition(record.status, status));
    record.status = status;
    record.error = std::move(error);
    if (kept_.size() >= Limits::kMaxKeptOperationRecords) {
        kept_.erase(kept_.begin());  // the record only: its event may still wait (PD17)
    }
    kept_.push_back(std::move(record));
    const OperationRecord& ended = kept_.back();
    if (eventWaits) {
        unsent_.push_back({.id = ended.operationId, .status = ended.status, .error = ended.error});
    }
    if (seams_->onOperationEnded) {
        ended_.push_back(ended);
    }
}

}  // namespace Seraphis

#endif  // KRATE_PRESENTATION_API
