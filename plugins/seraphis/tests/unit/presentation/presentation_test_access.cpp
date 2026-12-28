// Access to the test seams (presentation_test_access.h).

#include "presentation_test_access.h"

#include "presentation/helper/presentation_editor.h"
#include "presentation/helper/presentation_provider.h"
#include "presentation/helper/presentation_service.h"

#include "vstgui/lib/cvstguitimer.h"
#include "vstgui/lib/platform/iplatformtimer.h"

#include <catch2/catch_test_macros.hpp>

#if KRATE_PRESENTATION_API

namespace Krate::Plugins::Presentation {

PresentationService& PresentationTestAccess::service(::Seraphis::Controller& controller) {
    return *controller.presentation_;
}

PresentationTestSeams& PresentationTestAccess::seams(::Seraphis::Controller& controller) {
    return service(controller).seams_;
}

std::uint64_t PresentationTestAccess::tickCount(::Seraphis::Controller& controller) {
    return service(controller).tickCount_;
}

void PresentationTestAccess::fireTimer(::Seraphis::Controller& controller) {
    VSTGUI::CVSTGUITimer* const timer = service(controller).timer_;
    REQUIRE(timer != nullptr);  // an editor is served
    static_cast<VSTGUI::IPlatformTimerCallback&>(*timer).fire();
}

const VSTGUI::VST3Editor* PresentationTestAccess::servedEditor(::Seraphis::Controller& controller) {
    return service(controller).served_;
}

void PresentationTestAccess::raiseSchemaGeneration(::Seraphis::Controller& controller) {
    PresentationProvider* const provider = service(controller).provider_.get();
    REQUIRE(provider != nullptr);  // the controller is initialised
    provider->raiseSchemaGeneration();
}

void PresentationTestAccess::rebind(::Seraphis::Controller& controller, std::span<const ElementRow> rows) {
    PresentationEditor* const editor = service(controller).editor_.get();
    REQUIRE(editor != nullptr);  // an editor is served
    editor->rebindRows(rows);
}

std::vector<std::size_t> PresentationTestAccess::unboundRows(::Seraphis::Controller& controller) {
    const PresentationEditor* const editor = service(controller).editor_.get();
    REQUIRE(editor != nullptr);  // an editor is served
    return editor->unboundRows();
}

VSTGUI::Optional<VSTGUI::ModalViewSessionID>& PresentationTestAccess::storedSession(
    ::Seraphis::Controller& controller) {
    PresentationEditor* const editor = service(controller).editor_.get();
    REQUIRE(editor != nullptr);  // an editor is served
    return editor->menus_.storedSession_;
}

}  // namespace Krate::Plugins::Presentation

#endif  // KRATE_PRESENTATION_API
