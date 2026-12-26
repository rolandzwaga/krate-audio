#pragma once

// ==============================================================================
// Presentation helper - the Presentation API's provider (Krate Demo Phase 17)
// ==============================================================================
// Spec: specs/krate-demo-phase17/spec.md (FR-003, FR-007, FR-008, FR-011, FR-013, FR-058)
// Plan: specs/krate-demo-phase17/plan.md (sections 2.3, 2.4, 3.4, 5)
//
// Checks and queues requests on the calling thread, answers queries from a snapshot, and applies everything in the
// tick. It touches no view: PresentationEditor does.
//
// Thread: the requests of IPresentationProvider on any thread but audio; everything else on the UI thread.
// ==============================================================================

#include "presentation/helper/presentation_element_table.h"
#include "presentation/helper/presentation_operations.h"
#include "presentation/helper/presentation_test_seams.h"
#include "presentation/helper/presentation_view_state.h"
#include "presentation/presentation_contract.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <thread>
#include <vector>

namespace Krate::Plugins::Presentation {

class PresentationEditor;  // presentation/helper/presentation_editor.h

/// The requests: any thread but audio. All other functions: UI thread.
class PresentationProvider final : public IPresentationProvider {
public:
    /// `model` and `seams` must outlive this object; the service owns both.
    PresentationProvider(const ElementModel& model, std::thread::id uiThread, OperationId firstOperationId,
                         const PresentationTestSeams& seams);

    // IPresentationProvider, any thread but audio:
    NegotiateResponse negotiatePresentationVersion(const VersionRange& offered) noexcept override;
    CapabilitiesResponse getPresentationCapabilities() noexcept override;
    LifecycleResponse getLifecycleStatus() noexcept override;
    SchemaResponse getPresentationSchema() noexcept override;
    StateResponse getPresentationState(const StateQuery& query) noexcept override;
    OperationStatusResponse getOperationStatus(OperationId operationId) noexcept override;
    ActionResponse performPresentationAction(const ActionRequest& request) noexcept override;
    StateChangeResponse setPresentationState(const StateChangeRequest& request) noexcept override;
    CancelResponse cancelOperation(OperationId operationId) noexcept override;
    ActionResponse clearAllHighlights(const OperationOptions& options) noexcept override;
    ActionResponse resetPresentationState(const OperationOptions& options) noexcept override;

    // UI thread:
    void setPresentationEventSink(IPresentationEventSink* sink) noexcept override;
    void onEditorOpened(PresentationEditor& editor) noexcept;
    /// Ends every open operation with `editor_closed`; sends no event. The editor object may be gone already.
    void onEditorClosing() noexcept;
    void shutdownProvider() noexcept;  // the same, for good; the sink is never called again
    void onUiTick() noexcept;
    [[nodiscard]] OperationId nextOperationId() const noexcept;

private:
    friend struct PresentationTestAccess;
    struct Internals;  // the private helpers that are not named below, defined in the .cpp

    using Clock = std::chrono::steady_clock;

    struct Snapshot {
        bool editorOpen = false;
        std::int64_t schemaGeneration = 1;
        PresentationViewState view;
    };
    /// An operation whose menu still fades in. Several can wait for one menu.
    struct PendingOpen {
        OperationId id;
        std::size_t row;
        std::optional<Clock::time_point> deadline;
        std::vector<ChangeResult> results;  // of a set_presentation_state
        bool menuClosed = false;            // set when the change that closed the menu is described
    };

    void raiseSchemaGeneration();  // a test seam; no product call. UI thread

    // Changes of the views, on the UI thread. The caller describes them afterwards: described_ is still what showed
    // before.
    [[nodiscard]] std::optional<PresentationError> selectTabRow(std::size_t row);
    [[nodiscard]] std::optional<PresentationError> movePanelTo(std::size_t panelRow, bool expanded);
    /// Removes what `view` must not show: a menu, tooltip and highlights below a tab that is not selected, a menu or
    /// tooltip whose element does not show. false = a menu did not close.
    [[nodiscard]] bool clearHiddenIn(const PresentationViewState& view);

    const ElementModel* model_;
    std::thread::id uiThread_;
    const PresentationTestSeams* seams_;
    PresentationCapabilities capabilities_;  // never changes, so any thread reads it
    std::int64_t schemaRevision_ = 1;        // the same

    // Taken in this order. snapshot_.editorOpen changes only with both held, so an operation that was admitted against
    // an open editor is queued before a close ends the queue.
    mutable PresentationTrackedMutex operationsMutex_;
    PresentationOperations operations_;  // guarded by operationsMutex_
    mutable PresentationTrackedMutex snapshotMutex_;
    Snapshot snapshot_;  // guarded by snapshotMutex_

    // UI thread only.
    IPresentationEventSink* sink_ = nullptr;
    std::uint64_t lastSequence_ = 0;
    PresentationEditor* editor_ = nullptr;  // while an editor is served
    bool inTick_ = false;
    std::vector<PendingOpen> waiting_;
    PresentationViewState described_;  // what the events sent so far lead to
    /// By row, of the rows whose mark is Timed; sized once from the model.
    std::vector<Clock::time_point> highlightEnds_;
};

}  // namespace Krate::Plugins::Presentation
