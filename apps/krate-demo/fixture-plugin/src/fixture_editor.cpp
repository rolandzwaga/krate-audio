// Krate Demo fixture: the editor (plan §3.3 row fixture_editor; DS6, FR-004).

#include "fixture_editor.h"

#include "fixture_controller.h"
#include "fixture_provider.h"

#include <cstdint>

namespace Krate::DemoFixture {

namespace {

constexpr std::uint32_t kDrainIntervalMs = 10;   // DS6: one UI-thread drain tick

FixtureController* fixtureControllerOf(Steinberg::Vst::EditController* controller) noexcept {
    return dynamic_cast<FixtureController*>(controller);
}

} // namespace

FixtureEditor::FixtureEditor(Steinberg::Vst::EditController* controller, VSTGUI::UTF8StringPtr templateName,
                             VSTGUI::UTF8StringPtr uidescPath)
    : KrateVST3Editor(controller, templateName, uidescPath) {}

// The drain timer is created on the calling thread, the UI thread (cvstguitimer.h:53-58), and only when the provider's
// seams say DrainTrigger::Timer: with Explicit the test drains by hand, and a Win32 thread timer would otherwise fire
// whenever the test thread pumps messages (a modal TrackPopupMenu loop in the probe build).
bool PLUGIN_API FixtureEditor::open(void* parent, const VSTGUI::PlatformType& type) {
    if (!KrateVST3Editor::open(parent, type))
        return false;
    FixtureController* const owner = fixtureControllerOf(getController());
    if (owner == nullptr || !owner->provider_ || owner->provider_->seams_.drain != DrainTrigger::Timer)
        return true;
    timer_ = VSTGUI::makeOwned<VSTGUI::CVSTGUITimer>(
        [this](VSTGUI::CVSTGUITimer* /*timer*/) {
            if (FixtureController* controller = fixtureControllerOf(getController()))
                controller->onUiTick();
        },
        kDrainIntervalMs, true);
    return true;
}

// The timer stops before the base closes the frame.
void PLUGIN_API FixtureEditor::close() {
    if (timer_) {
        timer_->stop();
        timer_ = nullptr;
    }
    KrateVST3Editor::close();
}

} // namespace Krate::DemoFixture
