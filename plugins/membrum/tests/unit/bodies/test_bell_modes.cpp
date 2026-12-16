// ==============================================================================
// Bell partial labels, strike height and pitch reference -- fix plan T4.10
// (MB-247, MB-206, MB-180)
// ==============================================================================
// (a) every labelled partial carries its published (m, n) label: Hibberts,
//     "Identifying bell partials" (nodal meridian lines / 2) and Fletcher &
//     Rossing's labels as quoted in Wikipedia "Strike tone";
// (b) Strike Position is a strike HEIGHT (lip 0 .. shoulder 1): no principal
//     partial is deleted over the knob range, and each partial with published
//     nodal-circle heights vanishes when struck on one of them;
// (c) the Bell pitch reference is the nominal partial, and the manual says so.
// Expected values are typed from the sources, not computed by the code.
// ==============================================================================

#include "dsp/bodies/bell_mapper.h"
#include "dsp/bodies/bell_modes.h"
#include "dsp/bodies/natural_fundamental.h"
#include "dsp/body_model_type.h"
#include "dsp/voice_common_params.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

std::string readBellDocFile(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

} // namespace

TEST_CASE("BellModes: partials carry their published (m, n) labels",
          "[body][bell][modes][table]")
{
    using Membrum::Bodies::kBellIndices;
    // Hibberts, "Identifying bell partials": nodal meridian lines hum 4,
    // prime 4, tierce 6, quint 6, nominal 8, superquint 10, octave nominal 12,
    // I-7 14, I-8 16 (m = lines / 2); Fletcher & Rossing via "Strike tone":
    // (2,0) hum, (2,1#) prime, (3,1) tierce, (3,1#) quint, (4,1) nominal,
    // (5,1) twelfth, (6,1) upper octave, (7,1), (8,1), (9,1).
    constexpr int  kM[10]     = {2, 2, 3, 3, 4, 5, 6, 7, 8, 9};
    constexpr int  kN[10]     = {0, 1, 1, 1, 1, 1, 1, 1, 1, 1};
    constexpr bool kWaist[10] = {false, true, false, true, false,
                                 false, false, false, false, false};
    for (int k = 0; k < 10; ++k)
    {
        INFO("partial k = " << k);
        CHECK(kBellIndices[k].m == kM[k]);
        CHECK(kBellIndices[k].n == kN[k]);
        CHECK(kBellIndices[k].waistCircle == kWaist[k]);
        CHECK(kBellIndices[k].labelled);
    }
}

TEST_CASE("BellModes: Strike Position is a strike height; no partial is deleted",
          "[body][bell][modes][strike]")
{
    using Membrum::Bodies::computeBellAmplitude;
    constexpr float kFloor = 0.05f; // BellMapper::map's amplitude floor

    float worstTierceDb = 1000.0f;
    float worstAt       = 0.0f;
    for (int i = 0; i <= 100; ++i)
    {
        const float s       = static_cast<float>(i) / 100.0f;
        const float tierce  = std::max(computeBellAmplitude(2, s), kFloor);
        const float nominal = std::max(computeBellAmplitude(4, s), kFloor);
        const float db      = 20.0f * std::log10(tierce / nominal);
        if (db < worstTierceDb)
        {
            worstTierceDb = db;
            worstAt       = s;
        }
        INFO("strikePos " << s << " tierce/nominal " << db << " dB");
        CHECK(db >= -12.0f);
    }
    INFO("worst tierce/nominal " << worstTierceDb << " dB at strikePos " << worstAt);
    CHECK(worstTierceDb >= -12.0f);

    // Published nodal-circle heights (fraction lip -> shoulder), Hibberts,
    // "Identifying bell partials": prime 0.30, tierce 0.54, quint 0.19,
    // nominal 0.54, superquint 0.54 and 1.00, octave nominal 0.28 and 0.98.
    struct Heights { int k; int count; float h[2]; };
    constexpr Heights kHeights[] = {
        {1, 1, {0.30f, 0.0f}},  {2, 1, {0.54f, 0.0f}},  {3, 1, {0.19f, 0.0f}},
        {4, 1, {0.54f, 0.0f}},  {5, 2, {0.54f, 1.00f}}, {6, 2, {0.28f, 0.98f}},
    };
    for (const auto& row : kHeights)
    {
        INFO("partial k = " << row.k);
        CHECK(Membrum::Bodies::kBellIndices[row.k].numNodalCircles == row.count);
        for (int c = 0; c < row.count; ++c)
        {
            CHECK(Membrum::Bodies::kBellIndices[row.k].nodalHeight[c] ==
                  Catch::Approx(row.h[c]).margin(1e-6));
            const float a = computeBellAmplitude(row.k, row.h[c]);
            INFO("partial k = " << row.k << " struck at its nodal circle h = "
                                << row.h[c] << ": amplitude " << a);
            CHECK(a < 1e-3f);
        }
    }
}

TEST_CASE("Bell pitch reference is the nominal partial and the manual says so",
          "[body][bell][pitch][docs]")
{
    // Part 1: the mapper puts the nominal (index 4) on naturalFundamentalHz and
    // the hum (index 0) two octaves below it.
    for (const float size : {0.0f, 0.5f, 1.0f})
    {
        Membrum::VoiceCommonParams p{};
        p.size        = size;
        p.modeStretch = 1.0f;
        const auto  r   = Membrum::Bodies::BellMapper::map(p, 0.0f);
        const float ref = Membrum::Bodies::naturalFundamentalHz(
            Membrum::BodyModelType::Bell, size);
        INFO("size " << size);
        CHECK(r.frequencies[4] == Catch::Approx(ref).epsilon(1e-6));
        CHECK(r.frequencies[0] == Catch::Approx(0.25 * ref).epsilon(1e-6));
    }

    // Part 2: the manual's Bell row of the Bodies table, or the Bell note right
    // after the table, names the nominal as the pitch reference.
    const std::string manual =
        readBellDocFile(std::string(MEMBRUM_RESOURCES_DIR) + "/../MANUAL.md");
    REQUIRE_FALSE(manual.empty());
    const auto row = manual.find("| **Bell** |");
    REQUIRE(row != std::string::npos);
    const auto next = manual.find("### Body Parameters", row);
    REQUIRE(next != std::string::npos);
    const std::string section = manual.substr(row, next - row);
    INFO(section);
    CHECK(section.find("nominal") != std::string::npos);
}

}} // namespace KRATE_UNITY_ID
