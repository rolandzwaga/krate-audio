// Krate Demo fixture: the operation tracker (plan §3.3 row fixture_operation_tracker; FR-030, FR-032; v0 FR-016,
// v0 FR-034). Ids strictly increase per instance and are never reused, across editors too (the tracker lives as long as
// the provider). At most kMaxNonTerminalOperations records are non-terminal; terminal records go into a ring of
// kMaxKeptOperationRecords, the oldest dropped. Every status change is checked by isValidStatusTransition. One
// FixtureTrackedMutex guards it all, held for the update only.

#include "fixture_operation_tracker.h"

#include <algorithm>
#include <mutex>
#include <utility>

namespace Krate::DemoFixture {

namespace {

namespace Limits = Plugins::Presentation::PresentationLimits;

[[nodiscard]] constexpr bool isTerminal(OperationStatus status) noexcept {
    return status == OperationStatus::Completed || status == OperationStatus::Failed ||
           status == OperationStatus::Cancelled;
}

} // namespace

std::optional<OperationId> FixtureOperationTracker::begin(OperationKind kind, OperationStatus initial) noexcept {
    if (!Plugins::Presentation::isValidInitialStatus(initial))
        return std::nullopt;

    OperationRecord record;
    record.operation = kind;
    record.status = initial;

    const std::scoped_lock lock(mutex_);
    if (isTerminal(initial)) {
        record.operationId = ++lastId_;
        keepTerminal(std::move(record));
        return lastId_;
    }
    if (nonTerminal_.size() >= Limits::kMaxNonTerminalOperations)
        return std::nullopt;   // too_many_pending_operations (v0 FR-034); no id is consumed
    if (nonTerminal_.capacity() < Limits::kMaxNonTerminalOperations)
        nonTerminal_.reserve(Limits::kMaxNonTerminalOperations);   // once per instance
    record.operationId = ++lastId_;
    nonTerminal_.push_back(std::move(record));
    return lastId_;
}

void FixtureOperationTracker::setStatus(OperationId id, OperationStatus status,
                                        std::optional<PresentationError> error) noexcept {
    const std::scoped_lock lock(mutex_);
    const auto it = std::find_if(nonTerminal_.begin(), nonTerminal_.end(),
                                 [id](const OperationRecord& r) { return r.operationId == id; });
    // An unknown id, a terminal record (every transition out of a terminal status is invalid) or an invalid
    // transition changes nothing.
    if (it == nonTerminal_.end() || !Plugins::Presentation::isValidStatusTransition(it->status, status))
        return;
    it->status = status;
    it->error = std::move(error);
    if (!isTerminal(status))
        return;
    keepTerminal(std::move(*it));
    nonTerminal_.erase(it);
}

std::optional<OperationRecord> FixtureOperationTracker::find(OperationId id) const noexcept {
    const auto matches = [id](const OperationRecord& r) { return r.operationId == id; };
    const std::scoped_lock lock(mutex_);
    if (const auto it = std::find_if(nonTerminal_.begin(), nonTerminal_.end(), matches); it != nonTerminal_.end())
        return *it;
    if (const auto it = std::find_if(terminal_.begin(), terminal_.end(), matches); it != terminal_.end())
        return *it;
    return std::nullopt;   // never issued, or dropped from the ring (v0 FR-016)
}

std::size_t FixtureOperationTracker::nonTerminalCount() const noexcept {
    const std::scoped_lock lock(mutex_);
    return nonTerminal_.size();
}

std::vector<OperationId> FixtureOperationTracker::nonTerminalIds() const noexcept {
    std::vector<OperationId> ids;
    ids.reserve(Limits::kMaxNonTerminalOperations);   // outside the lock: the lock is held for the copy only
    const std::scoped_lock lock(mutex_);
    for (const OperationRecord& record : nonTerminal_)
        ids.push_back(record.operationId);
    return ids;   // issue order: records are appended as begun and erased in place
}

void FixtureOperationTracker::keepTerminal(OperationRecord&& record) {
    if (terminal_.size() < Limits::kMaxKeptOperationRecords) {
        if (terminal_.capacity() < Limits::kMaxKeptOperationRecords)
            terminal_.reserve(Limits::kMaxKeptOperationRecords);   // once per instance
        terminal_.push_back(std::move(record));
        return;
    }
    terminal_[terminalNext_] = std::move(record);   // the oldest terminal record is dropped
    terminalNext_ = (terminalNext_ + 1) % Limits::kMaxKeptOperationRecords;
}

} // namespace Krate::DemoFixture
