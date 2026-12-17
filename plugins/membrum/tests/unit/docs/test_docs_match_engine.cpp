// ==============================================================================
// Membrum docs: MANUAL.md states the engine that ships
// ==============================================================================
// Fix plan T6.8 (MB-121, MB-060). The manual named six exciters and "36 base
// voice fabrics" after Clap was added, listed 40 Noise Body modes against the
// mapper's 64, a meter with RMS the MetersBlock does not carry, two morph
// curves the controller does not have, a Pad Browser without Hat and Tonal,
// and no main-bus limiter. Names and counts are read from the controller and
// the mappers, never from a hand-written list, so an exciter, body, curve or
// subcategory added without manual text turns this case red.
//
// Pattern: plugins/disrumpo/tests/unit/manual_coverage_test.cpp.

#include "controller/controller.h"
#include "dsp/bodies/bell_modes.h"
#include "dsp/bodies/noise_body_mapper.h"
#include "dsp/bodies/shell_mapper.h"
#include "dsp/body_model_type.h"
#include "dsp/exciter_type.h"
#include "plugin_ids.h"
#include "preset/membrum_preset_config.h"

#include "pluginterfaces/base/ustring.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

std::string readText(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in.good())
        return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::string withoutSpaces(std::string s)
{
    s.erase(std::remove(s.begin(), s.end(), ' '), s.end());
    return s;
}

std::string lowered(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

/// The first line of `text` that starts with `prefix` (empty when none).
std::string lineStartingWith(const std::string& text, const std::string& prefix)
{
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line))
        if (line.rfind(prefix, 0) == 0)
            return line;
    return {};
}

/// The first line of `text` that contains `needle` (empty when none).
std::string lineContaining(const std::string& text, const std::string& needle)
{
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line))
        if (line.find(needle) != std::string::npos)
            return line;
    return {};
}

/// Every step name of a StringListParameter, through the controller.
std::vector<std::string> listNames(Membrum::Controller& controller, Steinberg::Vst::ParamID id)
{
    std::vector<std::string> names;
    auto* param = controller.getParameterObject(id);
    REQUIRE(param != nullptr);
    const int steps = param->getInfo().stepCount;
    REQUIRE(steps > 0);
    for (int i = 0; i <= steps; ++i)
    {
        Steinberg::Vst::String128 text{};
        REQUIRE(controller.getParamStringByValue(id, static_cast<double>(i) / steps, text)
                == Steinberg::kResultOk);
        char ascii[128] = {};
        Steinberg::UString(text, 128).toAscii(ascii, 128);
        names.emplace_back(ascii);
    }
    return names;
}

} // namespace

TEST_CASE("Membrum docs: MANUAL.md states the exciters, bodies, mode counts, curves and meter the engine has",
          "[docs][manual]")
{
    const std::string manual = readText(std::string(MEMBRUM_RESOURCES_DIR) + "/../MANUAL.md");
    REQUIRE_FALSE(manual.empty());
    const std::string compact = withoutSpaces(manual);

    Membrum::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);

    SECTION("every exciter and body the controller lists is named in bold")
    {
        const auto exciters = listNames(controller, Membrum::kExciterTypeId);
        const auto bodies   = listNames(controller, Membrum::kBodyModelId);
        REQUIRE(exciters.size() == static_cast<std::size_t>(Membrum::ExciterType::kCount));
        REQUIRE(bodies.size() == static_cast<std::size_t>(Membrum::BodyModelType::kCount));
        for (const auto& n : exciters)
        {
            INFO("exciter " << n);
            CHECK(compact.find("**" + withoutSpaces(n) + "**") != std::string::npos);
        }
        for (const auto& n : bodies)
        {
            INFO("body " << n);
            CHECK(compact.find("**" + withoutSpaces(n) + "**") != std::string::npos);
        }
    }

    SECTION("the voice-fabric count is exciters x bodies")
    {
        const int fabrics = static_cast<int>(Membrum::ExciterType::kCount)
                          * static_cast<int>(Membrum::BodyModelType::kCount);
        CHECK(manual.find(std::to_string(fabrics) + " base voice") != std::string::npos);
        CHECK(manual.find("36 base") == std::string::npos);
    }

    SECTION("the body table states the mode counts the mappers have")
    {
        const std::string noise = lineStartingWith(manual, "| **Noise Body** |");
        const std::string shell = lineStartingWith(manual, "| **Shell** |");
        const std::string bell  = lineStartingWith(manual, "| **Bell** |");
        REQUIRE_FALSE(noise.empty());
        REQUIRE_FALSE(shell.empty());
        REQUIRE_FALSE(bell.empty());
        INFO("Noise Body row: " << noise);
        INFO("Shell row: " << shell);
        INFO("Bell row: " << bell);
        CHECK(noise.find(std::to_string(Membrum::Bodies::NoiseBodyMapper::kNoiseBodyModeCount))
              != std::string::npos);
        CHECK(shell.find(std::to_string(Membrum::Bodies::ShellMapper::kModeCount))
              != std::string::npos);
        CHECK(bell.find(std::to_string(Membrum::Bodies::kBellModeCount)) != std::string::npos);
        // The Shell body is a free-free bar, not a cylindrical shell.
        CHECK(lowered(shell).find("cylindrical") == std::string::npos);
        // The Bell body is Hibberts' church-bell partials, not a Chladni plate.
        CHECK(lowered(bell).find("hibberts") != std::string::npos);
    }

    SECTION("the Morph Curve row names the controller's curves and no others")
    {
        const auto curves = listNames(controller, Membrum::kMorphCurveId);
        const std::string row = lineContaining(manual, "**Morph Curve**");
        REQUIRE_FALSE(row.empty());
        INFO("Morph Curve row: " << row);
        for (const auto& c : curves)
            CHECK(row.find(c) != std::string::npos);
        const std::string low = lowered(row);
        CHECK(low.find("logarithmic") == std::string::npos);
        CHECK(low.find("s-curve") == std::string::npos);
    }

    SECTION("the Meter row is peak only")
    {
        const std::string row = lineContaining(manual, "**Meter**");
        REQUIRE_FALSE(row.empty());
        INFO("Meter row: " << row);
        CHECK(row.find("RMS") == std::string::npos);
    }

    SECTION("the Pad Browser sentence names every pad subcategory")
    {
        const std::string line = lineContaining(manual, "The Pad Browser shows");
        REQUIRE_FALSE(line.empty());
        INFO("Pad Browser sentence: " << line);
        for (const auto& n : Membrum::padPresetConfig().subcategoryNames)
            CHECK(line.find(n) != std::string::npos);
        for (const auto& n : Membrum::kitPresetConfig().subcategoryNames)
            CHECK(line.find(n) != std::string::npos);
    }

    SECTION("the main-bus limiter and the aux send are described")
    {
        CHECK(manual.find("dBTP") != std::string::npos);
        // An aux bus is a send: the pad stays in the main mix.
        CHECK(lowered(manual).find("send") != std::string::npos);
        CHECK(lowered(manual).find("post-pan") != std::string::npos);
    }

    SECTION("statements the engine no longer makes are gone")
    {
        const char* const stale[] = {
            "bidirectionally", "0.25 effective", "depression", "S-curve",
            "Peak + RMS",      "HiHat",          "Energy-limited", "Alias-safe",
            "pre-allocate every variant", "DC Block", "Cylindrical-shell",
        };
        for (const char* s : stale)
        {
            INFO("stale phrase: " << s);
            CHECK(manual.find(s) == std::string::npos);
        }
    }

    controller.terminate();
}

// ==============================================================================
// Fix plan T6.9 (MB-122, MB-123): the published landing page and the signal-flow
// diagram. Both are rendered onto krateaudio.com by tools/gen-site.js.
// ==============================================================================

namespace {

/// How many times `needle` occurs in `text`.
int countOccurrences(const std::string& text, const std::string& needle)
{
    int n = 0;
    for (std::size_t p = text.find(needle); p != std::string::npos; p = text.find(needle, p + 1))
        ++n;
    return n;
}

} // namespace

TEST_CASE("Membrum docs: the landing page states the exciter count, names and mode counts the engine has",
          "[docs][site]")
{
    const std::string page = readText(std::string(MEMBRUM_RESOURCES_DIR) + "/../docs/index.html");
    REQUIRE_FALSE(page.empty());
    const std::string compact = withoutSpaces(page);
    const std::string low = lowered(page);

    Membrum::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);
    const auto exciters = listNames(controller, Membrum::kExciterTypeId);
    controller.terminate();
    REQUIRE(exciters.size() == static_cast<std::size_t>(Membrum::ExciterType::kCount));

    for (const auto& n : exciters)
    {
        INFO("exciter " << n);
        CHECK(compact.find(withoutSpaces(n)) != std::string::npos);
    }

    // The meta description, the og description and the features list.
    const std::string count = std::to_string(static_cast<int>(Membrum::ExciterType::kCount));
    CHECK(countOccurrences(page, count + " exciter") >= 3);
    CHECK(page.find("6 exciter") == std::string::npos);
    CHECK(low.find("six excitation") == std::string::npos);

    const std::string noise = lineContaining(page, "<strong>Noise Body</strong>");
    REQUIRE_FALSE(noise.empty());
    INFO("Noise Body item: " << noise);
    CHECK(noise.find(std::to_string(Membrum::Bodies::NoiseBodyMapper::kNoiseBodyModeCount))
          != std::string::npos);
    CHECK(page.find("40-mode") == std::string::npos);
    CHECK(page.find("40 modes") == std::string::npos);

    const std::string shell = lineContaining(page, "<strong>Shell</strong>");
    const std::string bell  = lineContaining(page, "<strong>Bell</strong>");
    REQUIRE_FALSE(shell.empty());
    REQUIRE_FALSE(bell.empty());
    CHECK(shell.find(std::to_string(Membrum::Bodies::ShellMapper::kModeCount)) != std::string::npos);
    CHECK(bell.find(std::to_string(Membrum::Bodies::kBellModeCount)) != std::string::npos);
    CHECK(lowered(bell).find("hibberts") != std::string::npos);
    CHECK(lowered(bell).find("chladni") == std::string::npos);

    const char* const stale[] = {
        "bidirectional", "single-sample", "cylindrical", "pre-allocate every variant",
        "(b3 = 0)",      "mode-stretch control",
    };
    for (const char* s : stale)
    {
        INFO("stale phrase: " << s);
        CHECK(low.find(s) == std::string::npos);
    }
}

TEST_CASE("Membrum docs: the signal-flow diagram draws the limiter, Clap, the send routing and the feedforward shell",
          "[docs][site]")
{
    const std::string dot = readText(std::string(MEMBRUM_RESOURCES_DIR) + "/../docs/membrum_signal_flow.dot");
    REQUIRE_FALSE(dot.empty());

    CHECK(dot.find("dBTP") != std::string::npos);
    CHECK(dot.find("Clap") != std::string::npos);

    // Written as they stand in the file: "\n" is a backslash and an n.
    const char* const stale[] = {
        "shell\\nfeedback", "Bidirectional", "fan out",   "velocity^2",
        "per-sample\\nfundamental", "RMS",   "label=\"bus = 0\"", "per-pad excitation",
        "cylindrical",     "Chladni",        "40 modes",
    };
    for (const char* s : stale)
    {
        INFO("stale phrase: " << s);
        CHECK(dot.find(s) == std::string::npos);
    }
}

}} // namespace KRATE_UNITY_ID
