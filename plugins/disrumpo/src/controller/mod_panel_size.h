#pragma once

// ==============================================================================
// Editor heights with and without the modulation panel, in design coordinates
// ==============================================================================

#include "vstgui/lib/vstguibase.h"

namespace Disrumpo {

struct ModPanelSize {
    static constexpr VSTGUI::CCoord kModPanelHeight = 230.0;
    static constexpr VSTGUI::CCoord kBaseHeight = 600.0;
};

} // namespace Disrumpo
