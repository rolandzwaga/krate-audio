// ==============================================================================
// Controller: Preset Browser & Preset Loading
// ==============================================================================
// loadComponentStateWithNotify(), the preset browser's load. The browser itself is
// opened by the buttons of createCustomView() (plugins/shared/src/ui/preset_overlays.h).
// ==============================================================================

#include "controller.h"
#include "preset/innexus_preset_config.h"
#include "preset/preset_state_transport.h"

#include "base/source/fstring.h"
#include "pluginterfaces/base/ibstream.h"

#include <cstring>

namespace Innexus {

// ==============================================================================
// Preset Loading
// ==============================================================================

bool Controller::loadComponentStateWithNotify(Steinberg::IBStream* state) {
    // One preset-load path (R-200, state-path-audit T5): the processor runs its
    // own setState on these bytes, as on a host load (parameters, sample,
    // residual frames, memory slots, per-slot ADSR, evolution waypoints); the
    // controller mirrors the same bytes through setComponentState (the same
    // isLoadableStateVersion gate) and the host hears one restartComponent +
    // setDirty. No performEdit replay.
    return Krate::Plugins::loadPresetStateSinglePath(
        *this, state, [this](Steinberg::IBStream* mirror) { return setComponentState(mirror); });
}

} // namespace Innexus
