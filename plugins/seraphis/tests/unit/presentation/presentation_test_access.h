#pragma once

// ==============================================================================
// Seraphis presentation tests - access to the test seams (Krate Demo Phase 13 T022, plan section 7.1)
// ==============================================================================
// The one friend of the presentation classes. A case that wants more than these functions goes through the transport or
// reads the live views. UI thread only.
//
// The controller must be alive. seams, tickCount and servedEditor work at any time; raiseSchemaGeneration needs an
// initialised controller; rebind, unboundRows and storedSession need a served editor.
// ==============================================================================

#if KRATE_PRESENTATION_API

#include "controller/controller.h"
#include "presentation/helper/presentation_element_table.h"
#include "presentation/helper/presentation_test_seams.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/optional.h"
#include "vstgui/plugin-bindings/vst3editor.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Krate::Plugins::Presentation {

/// seraphis_tests' own friend of the helper's classes and of the controller.
struct PresentationTestAccess {
    /// PresentationService::seams_: the clock, the operation observer and the held panels. Change the first two only
    /// before initialize.
    [[nodiscard]] static PresentationTestSeams& seams(::Seraphis::Controller& controller);
    /// PresentationService::tickCount_: raised once per finished tick.
    [[nodiscard]] static std::uint64_t tickCount(::Seraphis::Controller& controller);
    /// PresentationService::timer_: runs what the timer runs when it is due, now. Needs a served editor.
    static void fireTimer(::Seraphis::Controller& controller);
    /// PresentationService::served_: the editor that the API serves, nullptr = none (SC-027).
    [[nodiscard]] static const VSTGUI::VST3Editor* servedEditor(::Seraphis::Controller& controller);
    /// PresentationProvider::raiseSchemaGeneration (SC-025).
    static void raiseSchemaGeneration(::Seraphis::Controller& controller);
    /// PresentationEditor::rebindRows: binds the served editor again with another row table (SC-002). `rows` must stay
    /// alive until the next rebind or until the editor closes.
    static void rebind(::Seraphis::Controller& controller, std::span<const ElementRow> rows);
    /// PresentationEditor::unboundRows: the rows of the served editor that have no view, or more than one.
    [[nodiscard]] static std::vector<std::size_t> unboundRows(::Seraphis::Controller& controller);
    /// PresentationMenus::storedSession_: a case writes a stale identifier into it (SC-016).
    [[nodiscard]] static VSTGUI::Optional<VSTGUI::ModalViewSessionID>& storedSession(
        ::Seraphis::Controller& controller);

private:
    [[nodiscard]] static PresentationService& service(::Seraphis::Controller& controller);
};

}  // namespace Krate::Plugins::Presentation

#endif  // KRATE_PRESENTATION_API
