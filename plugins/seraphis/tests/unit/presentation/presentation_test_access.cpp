// Access to the test seams (presentation_test_access.h).

#include "presentation_test_access.h"

#include "controller/presentation_provider.h"
#include "controller/presentation_service.h"
#include "ui/presentation_editor.h"

#include <catch2/catch_test_macros.hpp>

#if KRATE_PRESENTATION_API

namespace Seraphis {

PresentationService& PresentationTestAccess::service(Controller& controller) { return *controller.presentation_; }

PresentationTestSeams& PresentationTestAccess::seams(Controller& controller) { return service(controller).seams_; }

std::uint64_t PresentationTestAccess::tickCount(Controller& controller) { return service(controller).tickCount_; }

const VSTGUI::VST3Editor* PresentationTestAccess::servedEditor(Controller& controller) {
    return service(controller).served_;
}

void PresentationTestAccess::raiseSchemaGeneration(Controller& controller) {
    PresentationProvider* const provider = service(controller).provider_.get();
    REQUIRE(provider != nullptr);  // the controller is initialised
    provider->raiseSchemaGeneration();
}

void PresentationTestAccess::rebind(Controller& controller, std::span<const PresentationRow> rows) {
    UI::PresentationEditor* const editor = service(controller).editor_.get();
    REQUIRE(editor != nullptr);  // an editor is served
    editor->rebind(rows);
}

VSTGUI::Optional<VSTGUI::ModalViewSessionID>& PresentationTestAccess::storedSession(Controller& controller) {
    UI::PresentationEditor* const editor = service(controller).editor_.get();
    REQUIRE(editor != nullptr);  // an editor is served
    return editor->menus_.storedSession_;
}

}  // namespace Seraphis

#endif  // KRATE_PRESENTATION_API
