// ==============================================================================
// Gradus docs: MANUAL.md says how the Euclidean patterns are rotated
// ==============================================================================
// Gradus audit GRA-070. At Rotation 0 the engine starts many of the published Euclidean rhythms on another onset: Hits
// 5, Steps 8 plays x.x.xx.x, and the cinquillo x.xx.xx. is at Rotation 2. The presets depend on the engine, so the
// manual has to say which way Rotation moves the hits and where the well-known rhythms are. The settings are checked
// against EuclideanPattern::generate, the function that plays them.
// Published patterns: E. D. Demaine et al., The Distance Geometry of Music, arXiv:0705.4085, section 2.4.
// ==============================================================================

#include <krate/dsp/core/euclidean_pattern.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Krate::DSP::EuclideanPattern;

namespace {

/// The manual in lower case.
std::string readManual()
{
    std::ifstream in(std::string(GRADUS_RESOURCES_DIR) + "/../MANUAL.md", std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    std::string manual = text.str();
    std::transform(manual.begin(), manual.end(), manual.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return manual;
}

/// "x.x." for a pattern: x a hit, . a rest.
std::string drawn(int hits, int steps, int rotation)
{
    const auto pattern = EuclideanPattern::generate(hits, steps, rotation);
    std::string text;
    for (int i = 0; i < steps; ++i) text += EuclideanPattern::isHit(pattern, i, steps) ? 'x' : '.';
    return text;
}

/// The first `count` numbers of `text` behind `from`, on the same line.
std::vector<int> numbersAfter(const std::string& text, size_t from, size_t count)
{
    std::vector<int> numbers;
    bool inNumber = false;
    for (size_t i = from; i < text.size() && text[i] != '\n'; ++i) {
        const bool digit = std::isdigit(static_cast<unsigned char>(text[i])) != 0;
        if (digit && !inNumber) {
            if (numbers.size() == count) break;
            numbers.push_back(0);
        }
        if (digit) numbers.back() = numbers.back() * 10 + (text[i] - '0');
        inNumber = digit;
    }
    return numbers;
}

} // namespace

TEST_CASE("Gradus manual: the direction of Rotation and the settings of the well-known rhythms", "[gradus][docs]")
{
    const std::string manual = readManual();
    REQUIRE(manual.size() > 10000);

    // Rotation moves the hits to earlier steps: the tresillo x..x..x. becomes ..x..x.x
    REQUIRE(drawn(3, 8, 0) == "x..x..x.");
    REQUIRE(drawn(3, 8, 1) == "..x..x.x");
    const auto rotationLine = manual.find("- **rotation**");
    REQUIRE(rotationLine != std::string::npos);
    const std::string rotation = manual.substr(rotationLine, manual.find('\n', rotationLine) - rotationLine);
    INFO("the manual says: " << rotation);
    CHECK(rotation.find("earlier") != std::string::npos);

    struct Rhythm {
        const char* name;  ///< as the manual names it, in lower case
        int hits;
        int steps;
        int rotation;
        const char* published;
    };
    constexpr std::array<Rhythm, 3> kRhythms{{{"cinquillo", 5, 8, 2, "x.xx.xx."},
                                              {"bossa", 5, 16, 4, "x..x..x..x..x..."},
                                              {"bell", 7, 12, 4, "x.xx.x.xx.x."}}};
    for (const auto& rhythm : kRhythms) {
        INFO(rhythm.name << ": Hits " << rhythm.hits << ", Steps " << rhythm.steps << ", Rotation " << rhythm.rotation);
        CHECK(drawn(rhythm.hits, rhythm.steps, rhythm.rotation) == rhythm.published);

        // The manual names the rhythm, then its Hits, Steps and Rotation, on one line
        const std::vector<int> settings{rhythm.hits, rhythm.steps, rhythm.rotation};
        bool stated = false;
        for (size_t at = manual.find(rhythm.name); at != std::string::npos && !stated;
             at = manual.find(rhythm.name, at + 1)) {
            stated = numbersAfter(manual, at, settings.size()) == settings;
        }
        CHECK(stated);
    }
}

}} // namespace KRATE_UNITY_ID
