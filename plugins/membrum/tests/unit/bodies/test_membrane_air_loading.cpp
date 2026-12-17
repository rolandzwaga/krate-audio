// ==============================================================================
// Membrane air loading -- fix plan T4.6 (MB-244, MB-198, MB-199, MB-245)
// ==============================================================================
// (a) every (m,n) family of the 48-mode Membrane table stays strictly monotonic
//     in m and in n at every airLoading;
// (b) at airLoading 1 the mapper's ratios to (1,1) match the published values,
//     typed here from the sources (not computed by the code under test);
// (c) the manual and the header comments describe the coded ratio morph.
// ==============================================================================

#include "dsp/bodies/membrane_mapper.h"
#include "dsp/membrane_modes.h"
#include "dsp/voice_common_params.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <utility>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

Membrum::VoiceCommonParams airLoadingParams(float airLoading)
{
    Membrum::VoiceCommonParams p{};
    p.material    = 0.0f;
    p.size        = 0.5f;
    p.decay       = 0.5f;
    p.strikePos   = 0.3f;
    p.modeStretch = 1.0f;
    p.decaySkew   = 0.0f;
    p.modeScatter = 0.0f;
    p.airLoading  = airLoading;
    return p;
}

// (m, n) -> mapped frequency (Hz) for the given airLoading.
std::map<std::pair<int, int>, float> modeFrequencies(float airLoading)
{
    const auto r = Membrum::Bodies::MembraneMapper::map(airLoadingParams(airLoading), 0.0f);
    std::map<std::pair<int, int>, float> f;
    for (std::size_t k = 0; k < Membrum::kMembraneBesselOrder.size(); ++k)
        f[{Membrum::kMembraneBesselOrder[k], Membrum::kMembraneBesselRadial[k]}] =
            r.frequencies[k];
    return f;
}

std::string readTextFile(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// The line of `text` that starts with `prefix` (empty when there is none).
std::string lineStartingWith(const std::string& text, const std::string& prefix)
{
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line))
        if (line.rfind(prefix, 0) == 0)
            return line;
    return {};
}

} // namespace

TEST_CASE("MembraneMapper: air loading keeps every (m,n) family monotonic",
          "[membrane_body][air_loading]")
{
    for (const float air : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f})
    {
        const auto f = modeFrequencies(air);
        for (const auto& [mn, freq] : f)
        {
            const auto [m, n] = mn;
            if (const auto up = f.find({m + 1, n}); up != f.end())
            {
                INFO("airLoading " << air << ": f(" << m + 1 << "," << n << ") = "
                                   << up->second << " vs f(" << m << "," << n << ") = " << freq);
                CHECK(up->second > freq);
            }
            if (const auto up = f.find({m, n + 1}); up != f.end())
            {
                INFO("airLoading " << air << ": f(" << m << "," << n + 1 << ") = "
                                   << up->second << " vs f(" << m << "," << n << ") = " << freq);
                CHECK(up->second > freq);
            }
        }
    }

    const auto f1 = modeFrequencies(1.0f);
    const float r61over51 = f1.at({6, 1}) / f1.at({5, 1});
    INFO("(6,1)/(5,1) at airLoading 1 = " << r61over51);
    CHECK(r61over51 > 1.0f);
}

TEST_CASE("MembraneMapper: airLoading 1 matches Fletcher & Rossing Tables 18.1 / 18.2",
          "[membrane_body][air_loading][physics]")
{
    const auto f0 = modeFrequencies(0.0f);
    const auto f1 = modeFrequencies(1.0f);
    const float f11 = f1.at({1, 1});
    auto ratio = [&](int m, int n) { return f1.at({m, n}) / f11; };

    // Anchors: (0,1) and (1,1) do not move.
    CHECK(f1.at({0, 1}) == Catch::Approx(f0.at({0, 1})).epsilon(1e-6));
    CHECK(f1.at({1, 1}) == Catch::Approx(f0.at({1, 1})).epsilon(1e-6));

    // Rossing, "Acoustics of Drums", Physics Today 45(3):40-47, 1992
    // (after Rossing & Kvistad 1976): (1,1):(2,1):(3,1):(4,1):(5,1)
    // = 1 : 1.50 : 2.00 : 2.44 : 2.90.
    struct Row { int m; int n; double expected; double eps; const char* source; };
    const Row rows[] = {
        {2, 1, 1.50, 0.005, "Rossing 1992"},
        {3, 1, 2.00, 0.005, "Rossing 1992"},
        {4, 1, 2.44, 0.005, "Rossing 1992"},
        {5, 1, 2.90, 0.005, "Rossing 1992"},
        // Fletcher & Rossing 1998, Table 18.2 (measured, with kettle,
        // after Christian et al. 1984).
        {1, 2, 2.00, 0.03, "F&R Table 18.2"},
        {2, 2, 2.86, 0.03, "F&R Table 18.2"},
        {0, 3, 2.71, 0.03, "F&R Table 18.2"},
        // Fletcher & Rossing 1998, Table 18.1 (calculated, with kettle).
        {3, 2, 3.28, 0.03, "F&R Table 18.1"},
        {6, 1, 3.38, 0.03, "F&R Table 18.1"},
        {1, 3, 3.38, 0.03, "F&R Table 18.1"},
        {4, 2, 3.80, 0.03, "F&R Table 18.1"},
    };
    for (const auto& row : rows)
    {
        const float r = ratio(row.m, row.n);
        INFO("(" << row.m << "," << row.n << ") / (1,1) = " << r << ", target "
                 << row.expected << " (" << row.source << ")");
        CHECK(r == Catch::Approx(row.expected).epsilon(row.eps));
    }
}

TEST_CASE("Air Loading documentation describes the coded ratio morph",
          "[membrane_body][air_loading][docs]")
{
    const std::string base = MEMBRUM_RESOURCES_DIR "/../";
    const std::string manual    = readTextFile(base + "MANUAL.md");
    const std::string padConfig = readTextFile(base + "src/dsp/pad_config.h");
    const std::string common    = readTextFile(base + "src/dsp/voice_common_params.h");
    const std::string modes     = readTextFile(base + "src/dsp/membrane_modes.h");
    REQUIRE_FALSE(manual.empty());
    REQUIRE_FALSE(padConfig.empty());
    REQUIRE_FALSE(common.empty());
    REQUIRE_FALSE(modes.empty());

    const std::pair<const char*, const std::string*> files[] = {
        {"MANUAL.md", &manual},
        {"pad_config.h", &padConfig},
        {"voice_common_params.h", &common},
        {"membrane_modes.h", &modes},
    };
    for (const auto& [name, text] : files)
    {
        INFO(name);
        CHECK(text->find("kAirLoadingCurve") == std::string::npos);
        CHECK(text->find("1 - airLoading * curve") == std::string::npos);
    }

    const std::string heading = "### Air Loading + Mode Scatter";
    const auto start = manual.find(heading);
    REQUIRE(start != std::string::npos);
    const auto end = manual.find("\n###", start + heading.size());
    const std::string section = manual.substr(start, end == std::string::npos
                                                         ? std::string::npos
                                                         : end - start);
    INFO("MANUAL Air Loading section:\n" << section);
    CHECK(section.find("depression") == std::string::npos);
    CHECK(section.find("sub-bass") == std::string::npos);

    const std::string bodySizeRow = lineStartingWith(manual, "| **Body Size**");
    const std::string complexityRow = lineStartingWith(manual, "| **Complexity**");
    REQUIRE_FALSE(bodySizeRow.empty());
    REQUIRE_FALSE(complexityRow.empty());
    INFO("Body Size row: " << bodySizeRow);
    INFO("Complexity row: " << complexityRow);
    CHECK(bodySizeRow.find("Air Loading") == std::string::npos);
    CHECK(complexityRow.find("Mode Scatter") == std::string::npos);
    CHECK(complexityRow.find("Tension Modulation") == std::string::npos);
}

}} // namespace KRATE_UNITY_ID
