#pragma once

// ==============================================================================
// Profundum presentation tests - access to the test seams (Krate Demo Phase 11 T022, plan section 3.7)
// ==============================================================================
// The one friend of the presentation classes. It reaches exactly the rows of the plan's table and nothing else; a case
// that wants more goes through the transport or reads the live views. UI thread only.
//
// The controller must be alive. service, seams and tickCount work at any time; raiseSchemaGeneration needs an initialised
// controller; rebind, unboundRows and storedSession need an open editor.
// ==============================================================================

#if KRATE_PRESENTATION_API

#include "controller/controller.h"
#include "presentation/helper/presentation_element_table.h"
#include "presentation/helper/presentation_test_seams.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/optional.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Krate::Plugins::Presentation {

/// profundum_tests' own friend of the helper's classes and of the controller.
struct PresentationTestAccess {
    /// Controller::presentation_: the way to all others.
    [[nodiscard]] static PresentationService& service(::Profundum::Controller& controller);
    /// PresentationService::seams_: the clock and the operation observer. Change them only before initialize.
    [[nodiscard]] static PresentationTestSeams& seams(::Profundum::Controller& controller);
    /// PresentationService::tickCount_: raised once per finished tick.
    [[nodiscard]] static std::uint64_t tickCount(::Profundum::Controller& controller);
    /// PresentationService::timer_: runs what the timer runs when it is due, now. Needs a served editor.
    static void fireTimer(::Profundum::Controller& controller);
    /// PresentationProvider::raiseSchemaGeneration (SC-035).
    static void raiseSchemaGeneration(::Profundum::Controller& controller);
    /// PresentationEditor::rebindRows: binds the open editor again with another row table (SC-002). `rows` must stay
    /// alive until the next rebind or until the editor closes.
    static void rebind(::Profundum::Controller& controller, std::span<const ElementRow> rows);
    /// PresentationEditor::unboundRows: the rows of the open editor that have no view, or more than one.
    [[nodiscard]] static std::vector<std::size_t> unboundRows(::Profundum::Controller& controller);
    /// PresentationMenus::storedSession_: a case writes a stale identifier into it (SC-009).
    [[nodiscard]] static VSTGUI::Optional<VSTGUI::ModalViewSessionID>& storedSession(
        ::Profundum::Controller& controller);
};

}  // namespace Krate::Plugins::Presentation

#endif  // KRATE_PRESENTATION_API
