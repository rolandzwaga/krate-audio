#pragma once

// ==============================================================================
// Seraphis presentation tests - access to the test seams (Krate Demo Phase 13 T022, plan section 7.1)
// ==============================================================================
// The one friend of the presentation classes. A case that wants more than these functions goes through the transport or
// reads the live views. UI thread only.
//
// The controller must be alive. seams, tickCount and servedEditor work at any time; raiseSchemaGeneration needs an
// initialised controller; rebind and storedSession need a served editor.
// ==============================================================================

#if KRATE_PRESENTATION_API

#include "controller/controller.h"
#include "controller/presentation_schema.h"
#include "controller/presentation_test_seams.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/optional.h"
#include "vstgui/plugin-bindings/vst3editor.h"

#include <cstdint>
#include <span>

namespace Seraphis {

struct PresentationTestAccess {
    /// PresentationService::seams_: the clock, the operation observer and the held drawer. Change the first two only
    /// before initialize.
    [[nodiscard]] static PresentationTestSeams& seams(Controller& controller);
    /// PresentationService::tickCount_: raised once per finished tick.
    [[nodiscard]] static std::uint64_t tickCount(Controller& controller);
    /// PresentationService::served_: the editor that the API serves, nullptr = none (SC-027).
    [[nodiscard]] static const VSTGUI::VST3Editor* servedEditor(Controller& controller);
    /// PresentationProvider::raiseSchemaGeneration (SC-025).
    static void raiseSchemaGeneration(Controller& controller);
    /// UI::PresentationEditor::rebind: binds the served editor again with another row table (SC-002).
    static void rebind(Controller& controller, std::span<const PresentationRow> rows);
    /// UI::PresentationMenus::storedSession_: a case writes a stale identifier into it (SC-016).
    [[nodiscard]] static VSTGUI::Optional<VSTGUI::ModalViewSessionID>& storedSession(Controller& controller);

private:
    [[nodiscard]] static PresentationService& service(Controller& controller);
};

}  // namespace Seraphis

#endif  // KRATE_PRESENTATION_API
