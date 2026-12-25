#pragma once

// ==============================================================================
// Profundum presentation tests - access to the test seams (Krate Demo Phase 11 T022, plan section 3.7)
// ==============================================================================
// The one friend of the presentation classes. It reaches exactly the rows of the plan's table and nothing else; a case
// that wants more goes through the transport or reads the live views. UI thread only.
//
// The controller must be alive. service, seams and tickCount work at any time; raiseSchemaGeneration needs an initialised
// controller; rebind and storedSession need an open editor.
// ==============================================================================

#if KRATE_PRESENTATION_API

#include "controller/controller.h"
#include "controller/presentation_schema.h"
#include "controller/presentation_test_seams.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/optional.h"

#include <cstdint>
#include <span>

namespace Profundum {

struct PresentationTestAccess {
    /// Controller::presentation_: the way to all others.
    [[nodiscard]] static PresentationService& service(Controller& controller);
    /// PresentationService::seams_: the clock and the operation observer. Change them only before initialize.
    [[nodiscard]] static PresentationTestSeams& seams(Controller& controller);
    /// PresentationService::tickCount_: raised once per finished tick.
    [[nodiscard]] static std::uint64_t tickCount(Controller& controller);
    /// PresentationProvider::raiseSchemaGeneration (SC-035).
    static void raiseSchemaGeneration(Controller& controller);
    /// UI::PresentationEditor::rebind: binds the open editor again with another row table (SC-002).
    static void rebind(Controller& controller, std::span<const PresentationRow> rows);
    /// UI::PresentationMenus::storedSession_: a case writes a stale identifier into it (SC-009).
    [[nodiscard]] static VSTGUI::Optional<VSTGUI::ModalViewSessionID>& storedSession(Controller& controller);
};

}  // namespace Profundum

#endif  // KRATE_PRESENTATION_API
