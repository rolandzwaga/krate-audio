// ==============================================================================
// Fix plan T5.6 (MB-156): the factory-kit generator's Pad defaults are
// PadConfig's defaults, except a short list of documented authoring exceptions.
// ==============================================================================
// The generator once kept its own copy of every default and drifted (FM Ratio
// 2.5x against PadConfig's 1.4x). Every field of MembrumPresetGen::Pad{} is
// compared with the matching Membrum::PadConfig{} field.
// ==============================================================================

#include "membrum_preset_generator_pad.h"

#include "dsp/pad_config.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <string_view>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

struct FieldPair
{
    std::string_view name;
    double generator;
    double padConfig;
};

// The fields the generator authors differently from PadConfig, each with its
// reason. A new exception needs an entry here (and the size check below).
constexpr std::array<std::string_view, 3> kAuthoringExceptions = {
    // 0.15: the historical exponential pitch drop the factory pads are voiced
    // with (428 of 459 factory pads rely on it). The registration drift is
    // fix plan T6.3's.
    "tsPitchEnvCurve",
    // The generator authors body damping as an absolute law in the legacy
    // normalised form (0.40) and encodeBodyDamping() re-encodes it relative to
    // each pad's derived law (fix plan T1.23); PadConfig's default is the
    // relative encoding's neutral value (kBodyDampingDerived).
    "bodyDampingB1",
    "bodyDampingB3",
};

[[nodiscard]] bool isException(std::string_view name)
{
    return std::find(kAuthoringExceptions.begin(), kAuthoringExceptions.end(), name) !=
           kAuthoringExceptions.end();
}

} // namespace

TEST_CASE("Generator Pad defaults equal PadConfig defaults except the documented authoring exceptions",
          "[preset][generator]")
{
    const MembrumPresetGen::Pad g{};
    const Membrum::PadConfig c{};
    const auto d = [](float v) { return static_cast<double>(v); };

    const std::vector<FieldPair> fields = {
        {.name = "exciterType", .generator = static_cast<double>(g.exciterType), .padConfig = static_cast<double>(static_cast<int>(c.exciterType))},
        {.name = "bodyModel", .generator = static_cast<double>(g.bodyModel), .padConfig = static_cast<double>(static_cast<int>(c.bodyModel))},
        {.name = "material", .generator = g.material, .padConfig = d(c.material)},
        {.name = "size", .generator = g.size, .padConfig = d(c.size)},
        {.name = "decay", .generator = g.decay, .padConfig = d(c.decay)},
        {.name = "strikePosition", .generator = g.strikePosition, .padConfig = d(c.strikePosition)},
        {.name = "level", .generator = g.level, .padConfig = d(c.level)},
        {.name = "tsFilterType", .generator = g.tsFilterType, .padConfig = d(c.tsFilterType)},
        {.name = "tsFilterCutoff", .generator = g.tsFilterCutoff, .padConfig = d(c.tsFilterCutoff)},
        {.name = "tsFilterResonance", .generator = g.tsFilterResonance, .padConfig = d(c.tsFilterResonance)},
        {.name = "tsFilterEnvAmount", .generator = g.tsFilterEnvAmount, .padConfig = d(c.tsFilterEnvAmount)},
        {.name = "tsDriveAmount", .generator = g.tsDriveAmount, .padConfig = d(c.tsDriveAmount)},
        {.name = "tsFoldAmount", .generator = g.tsFoldAmount, .padConfig = d(c.tsFoldAmount)},
        {.name = "tsPitchEnvStart", .generator = g.tsPitchEnvStart, .padConfig = d(c.tsPitchEnvStart)},
        {.name = "tsPitchEnvEnd", .generator = g.tsPitchEnvEnd, .padConfig = d(c.tsPitchEnvEnd)},
        {.name = "tsPitchEnvTime", .generator = g.tsPitchEnvTime, .padConfig = d(c.tsPitchEnvTime)},
        {.name = "tsPitchEnvCurve", .generator = g.tsPitchEnvCurve, .padConfig = d(c.tsPitchEnvCurve)},
        {.name = "tsFilterEnvAttack", .generator = g.tsFilterEnvAttack, .padConfig = d(c.tsFilterEnvAttack)},
        {.name = "tsFilterEnvDecay", .generator = g.tsFilterEnvDecay, .padConfig = d(c.tsFilterEnvDecay)},
        {.name = "tsFilterEnvSustain", .generator = g.tsFilterEnvSustain, .padConfig = d(c.tsFilterEnvSustain)},
        {.name = "tsFilterEnvRelease", .generator = g.tsFilterEnvRelease, .padConfig = d(c.tsFilterEnvRelease)},
        {.name = "modeStretch", .generator = g.modeStretch, .padConfig = d(c.modeStretch)},
        {.name = "decaySkew", .generator = g.decaySkew, .padConfig = d(c.decaySkew)},
        {.name = "modeInjectAmount", .generator = g.modeInjectAmount, .padConfig = d(c.modeInjectAmount)},
        {.name = "nonlinearCoupling", .generator = g.nonlinearCoupling, .padConfig = d(c.nonlinearCoupling)},
        {.name = "morphEnabled", .generator = g.morphEnabled, .padConfig = d(c.morphEnabled)},
        {.name = "morphStart", .generator = g.morphStart, .padConfig = d(c.morphStart)},
        {.name = "morphEnd", .generator = g.morphEnd, .padConfig = d(c.morphEnd)},
        {.name = "morphDuration", .generator = g.morphDuration, .padConfig = d(c.morphDuration)},
        {.name = "morphCurve", .generator = g.morphCurve, .padConfig = d(c.morphCurve)},
        {.name = "chokeGroup", .generator = static_cast<double>(g.chokeGroup), .padConfig = static_cast<double>(c.chokeGroup)},
        {.name = "outputBus", .generator = static_cast<double>(g.outputBus), .padConfig = static_cast<double>(c.outputBus)},
        {.name = "fmRatio", .generator = g.fmRatio, .padConfig = d(c.fmRatio)},
        {.name = "feedbackAmount", .generator = g.feedbackAmount, .padConfig = d(c.feedbackAmount)},
        {.name = "noiseBurstDuration", .generator = g.noiseBurstDuration, .padConfig = d(c.noiseBurstDuration)},
        {.name = "frictionPressure", .generator = g.frictionPressure, .padConfig = d(c.frictionPressure)},
        {.name = "couplingAmount", .generator = g.couplingAmount, .padConfig = d(c.couplingAmount)},
        {.name = "macroTightness", .generator = g.macroTightness, .padConfig = d(c.macroTightness)},
        {.name = "macroBrightness", .generator = g.macroBrightness, .padConfig = d(c.macroBrightness)},
        {.name = "macroBodySize", .generator = g.macroBodySize, .padConfig = d(c.macroBodySize)},
        {.name = "macroPunch", .generator = g.macroPunch, .padConfig = d(c.macroPunch)},
        {.name = "macroComplexity", .generator = g.macroComplexity, .padConfig = d(c.macroComplexity)},
        {.name = "noiseLayerMix", .generator = g.noiseLayerMix, .padConfig = d(c.noiseLayerMix)},
        {.name = "noiseLayerCutoff", .generator = g.noiseLayerCutoff, .padConfig = d(c.noiseLayerCutoff)},
        {.name = "noiseLayerResonance", .generator = g.noiseLayerResonance, .padConfig = d(c.noiseLayerResonance)},
        {.name = "noiseLayerDecay", .generator = g.noiseLayerDecay, .padConfig = d(c.noiseLayerDecay)},
        {.name = "noiseLayerColor", .generator = g.noiseLayerColor, .padConfig = d(c.noiseLayerColor)},
        {.name = "noiseLayerGain", .generator = g.noiseLayerGain, .padConfig = d(c.noiseLayerGain)},
        {.name = "wireCoupling", .generator = g.wireCoupling, .padConfig = d(c.wireCoupling)},
        {.name = "kettle", .generator = g.kettle, .padConfig = d(c.kettle)},
        // The generator authors Body Trim in dB; PadConfig stores its norm.
        {.name = "bodyTrimDb", .generator = g.bodyTrimDb, .padConfig = d(Membrum::bodyTrimDbFromNorm(c.bodyTrim))},
        {.name = "noiseCloud", .generator = g.noiseCloud, .padConfig = d(c.noiseCloud)},
        {.name = "clickLayerMix", .generator = g.clickLayerMix, .padConfig = d(c.clickLayerMix)},
        {.name = "clickLayerContactMs", .generator = g.clickLayerContactMs, .padConfig = d(c.clickLayerContactMs)},
        {.name = "clickLayerBrightness", .generator = g.clickLayerBrightness, .padConfig = d(c.clickLayerBrightness)},
        {.name = "bodyDampingB1", .generator = g.bodyDampingB1, .padConfig = d(c.bodyDampingB1)},
        {.name = "bodyDampingB3", .generator = g.bodyDampingB3, .padConfig = d(c.bodyDampingB3)},
        {.name = "airLoading", .generator = g.airLoading, .padConfig = d(c.airLoading)},
        {.name = "modeScatter", .generator = g.modeScatter, .padConfig = d(c.modeScatter)},
        {.name = "couplingStrength", .generator = g.couplingStrength, .padConfig = d(c.couplingStrength)},
        {.name = "secondaryEnabled", .generator = g.secondaryEnabled, .padConfig = d(c.secondaryEnabled)},
        {.name = "secondarySize", .generator = g.secondarySize, .padConfig = d(c.secondarySize)},
        {.name = "secondaryMaterial", .generator = g.secondaryMaterial, .padConfig = d(c.secondaryMaterial)},
        {.name = "tensionModAmt", .generator = g.tensionModAmt, .padConfig = d(c.tensionModAmt)},
        {.name = "enabled", .generator = g.enabled, .padConfig = d(c.enabled)},
        {.name = "tsPitchEnvKneeEnabled", .generator = g.tsPitchEnvKneeEnabled, .padConfig = d(c.tsPitchEnvKneeEnabled)},
        {.name = "tsPitchEnvMidPitch", .generator = g.tsPitchEnvMidPitch, .padConfig = d(c.tsPitchEnvMidPitch)},
        {.name = "tsPitchEnvMidFraction", .generator = g.tsPitchEnvMidFraction, .padConfig = d(c.tsPitchEnvMidFraction)},
        {.name = "tsPitchEnvCurve2", .generator = g.tsPitchEnvCurve2, .padConfig = d(c.tsPitchEnvCurve2)},
        {.name = "pan", .generator = g.pan, .padConfig = d(c.pan)},
    };

    // Exactly the documented exceptions, each naming a field of the table.
    REQUIRE(kAuthoringExceptions.size() == 3);
    CHECK(kAuthoringExceptions[0] == "tsPitchEnvCurve");
    CHECK(kAuthoringExceptions[1] == "bodyDampingB1");
    CHECK(kAuthoringExceptions[2] == "bodyDampingB3");
    for (const auto exception : kAuthoringExceptions)
    {
        INFO("exception " << exception);
        CHECK(std::any_of(fields.begin(), fields.end(),
                          [exception](const FieldPair& f) { return f.name == exception; }));
    }

    for (const auto& f : fields)
    {
        if (isException(f.name))
            continue;
        INFO(f.name << ": generator " << f.generator << ", PadConfig " << f.padConfig);
        CHECK(f.generator == Catch::Approx(f.padConfig).margin(1e-6));
    }
}

}} // namespace KRATE_UNITY_ID
