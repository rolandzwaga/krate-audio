#pragma once

// ==============================================================================
// Profundum - what the controller keeps of one editor window
// ==============================================================================
// Krate::Plugins::EditorWindows holds one set per window (plugins/shared/src/ui/editor_windows.h). A slot is null from
// the moment VSTGUI deletes its view. UI thread only.
// ==============================================================================

#include "ui/view_slot.h"

#include <krate/dsp/systems/profundum_macro_matrix.h>

#include <array>
#include <cstddef>

namespace Krate::Plugins {
class ADSRDisplay;
}  // namespace Krate::Plugins

namespace Profundum {

class MorphIndicatorSlider;
class OffsetRingKnob;

namespace UI {
class ProfundumPanelSubController;
class SpreadCurveView;
}  // namespace UI

struct EditorViews {
    static constexpr std::size_t kMaxRingKnobsPerTarget = 4;

    /// FR-061 (P-5): the knobs bound to each macro target, by ProfundumMacroTarget index.
    std::array<std::array<Krate::Plugins::ViewSlot<OffsetRingKnob>, kMaxRingKnobsPerTarget>,
               Krate::DSP::ProfundumMacroMatrix::kNumTargets>
        ringKnobs;
    Krate::Plugins::ViewSlot<Krate::Plugins::ADSRDisplay> adsrDisplay;  ///< FR-034: the wired one
    Krate::Plugins::ViewSlot<UI::SpreadCurveView> spreadView;
    Krate::Plugins::ViewSlot<MorphIndicatorSlider> morphIndicator;  ///< Phase 14 FR-035: Morph Position on MAIN
    UI::ProfundumPanelSubController* panel = nullptr;               ///< no view: its destructor clears it

    int page = 0;  ///< the page that this window shows
    int tab = 0;   ///< the tab of ADVANCED that this window shows
};

}  // namespace Profundum
