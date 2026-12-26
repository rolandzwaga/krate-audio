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

PresentationService& PresentationTestAccess::service(::Profundum::Controller& controller) {
    return *controller.presentation_;
}

PresentationTestSeams& PresentationTestAccess::seams(::Profundum::Controller& controller) {
    return service(controller).seams_;
}

std::uint64_t PresentationTestAccess::tickCount(::Profundum::Controller& controller) {
    return service(controller).tickCount_;
}

void PresentationTestAccess::fireTimer(::Profundum::Controller& controller) {
    VSTGUI::CVSTGUITimer* const timer = service(controller).timer_;
    REQUIRE(timer != nullptr);  // an editor is served
    static_cast<VSTGUI::IPlatformTimerCallback&>(*timer).fire();
}

void PresentationTestAccess::raiseSchemaGeneration(::Profundum::Controller& controller) {
    PresentationProvider* const provider = service(controller).provider_.get();
    REQUIRE(provider != nullptr);  // the controller is initialised
    provider->raiseSchemaGeneration();
}

void PresentationTestAccess::rebind(::Profundum::Controller& controller, std::span<const ElementRow> rows) {
    PresentationEditor* const editor = service(controller).editor_.get();
    REQUIRE(editor != nullptr);  // an editor is open
    editor->rebindRows(rows);
}

std::vector<std::size_t> PresentationTestAccess::unboundRows(::Profundum::Controller& controller) {
    const PresentationEditor* const editor = service(controller).editor_.get();
    REQUIRE(editor != nullptr);  // an editor is open
    return editor->unboundRows();
}

VSTGUI::Optional<VSTGUI::ModalViewSessionID>& PresentationTestAccess::storedSession(
    ::Profundum::Controller& controller) {
    PresentationEditor* const editor = service(controller).editor_.get();
    REQUIRE(editor != nullptr);  // an editor is open
    return editor->menus_.storedSession_;
}

}  // namespace Krate::Plugins::Presentation

#endif  // KRATE_PRESENTATION_API
