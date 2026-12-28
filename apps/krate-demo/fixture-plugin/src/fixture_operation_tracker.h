#pragma once
// Krate Demo fixture: the operation tracker (specs/krate-demo-phase3 plan §3.3 row fixture_operation_tracker; FR-032).
// Operation ids strictly increase per instance; at most 256 non-terminal records; a ring of 256 terminal records
// (PresentationLimits). Callable from any non-audio thread, guarded. Frozen.

#include "fixture_test_seams.h"

#include "presentation/presentation_contract.h"

#include <cstddef>
#include <optional>
#include <vector>

namespace Krate::DemoFixture {

using Plugins::Presentation::OperationId;
using Plugins::Presentation::OperationKind;
using Plugins::Presentation::OperationRecord;
using Plugins::Presentation::OperationStatus;
using Plugins::Presentation::PresentationError;

class FixtureOperationTracker {
public:
    // nullopt when 256 operations are non-terminal.
    std::optional<OperationId> begin(OperationKind kind, OperationStatus initial) noexcept;
    void setStatus(OperationId id, OperationStatus status, std::optional<PresentationError> error) noexcept;
    [[nodiscard]] std::optional<OperationRecord> find(OperationId id) const noexcept;
    [[nodiscard]] std::size_t nonTerminalCount() const noexcept;
    [[nodiscard]] std::vector<OperationId> nonTerminalIds() const noexcept;

private:
    void keepTerminal(OperationRecord&& record);   // mutex_ held

    mutable FixtureTrackedMutex mutex_;   // locked by the const readers too; held for the update only
    OperationId lastId_ = 0;              // guarded by mutex_; never reset, so an id is never reused (FR-032)
    std::vector<OperationRecord> nonTerminal_;   // guarded by mutex_; at most kMaxNonTerminalOperations
    std::vector<OperationRecord> terminal_;      // guarded by mutex_; ring of kMaxKeptOperationRecords
    std::size_t terminalNext_ = 0;               // guarded by mutex_; the ring slot the next terminal record replaces
};

} // namespace Krate::DemoFixture
