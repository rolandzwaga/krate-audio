// Fix plan T6.2 (MB-268): membrum-fit's padConfigToVector / vectorToPadConfig
// must address the same PadConfig member as the plugin's pad field table
// (dsp/pad_field_table.h) for every pad offset that has float storage, so a
// field added to the plugin is reachable by the fitter without a second map.
#include "src/refinement/bobyqa_refine.h"

#include "dsp/pad_field_table.h"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <vector>

TEST_CASE("membrum-fit field map addresses the same PadConfig member as the plugin table for every float offset",
          "[membrum_fit][field_map]")
{
    int checked = 0;
    for (std::size_t row = 0; row < Membrum::kPadFields.size(); ++row)
    {
        const auto& f = Membrum::kPadFields[row];
        if (f.padOffset < 0 || f.member == nullptr)
            continue;  // no parameter (noiseLayerGain) or uint8 storage (choke, bus)

        INFO("pad offset " << f.padOffset << ", table row " << row);
        const float value = 0.25f + static_cast<float>(row) / 256.0f;
        const std::vector<MembrumFit::ParamIndex> idx{f.padOffset};

        Membrum::PadConfig cfg{};
        cfg.*f.member = value;
        const auto v = MembrumFit::padConfigToVector(cfg, idx);
        REQUIRE(v.size() == 1);
        CHECK(v[0] == value);

        Membrum::PadConfig cfg2{};
        const std::vector<float> x{0.61f};
        MembrumFit::vectorToPadConfig(x, idx, cfg2);
        CHECK(cfg2.*f.member == 0.61f);
        ++checked;
    }
    // Offsets 2..69 minus the uint8 choke / bus rows.
    CHECK(checked == Membrum::kPadActiveParamCountV16 - Membrum::kPadMaterial - 2);
}
