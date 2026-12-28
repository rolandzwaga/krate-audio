// ==============================================================================
// Controller: Preset Browser & Preset Loading
// ==============================================================================

#include "controller.h"
#include "../plugin_ids.h"
#include "../parameters/arpeggiator_params.h"
#include "../ui/speed_curve_editor.h"
#include "../preset/gradus_preset_config.h"
#include "preset/preset_state_transport.h"

#include "pluginterfaces/base/ibstream.h"


namespace Gradus {

// ==============================================================================
// Preset Loading
// ==============================================================================

bool Controller::loadComponentStateWithNotify(Steinberg::IBStream* state) {
    // One preset-load path (R-206, state-path-audit T5): the processor parses
    // and applies these bytes in its setState, exactly as on a host load (speed
    // curves and depths included); the controller mirrors the same bytes through
    // setComponentState (the same version gate), and the host hears one
    // restartComponent + setDirty. No performEdit replay. Audition params are
    // session-only and not loaded from presets.
    return Krate::Plugins::loadPresetStateSinglePath(
        *this, state, [this](Steinberg::IBStream* mirror) { return setComponentState(mirror); });
}

} // namespace Gradus
