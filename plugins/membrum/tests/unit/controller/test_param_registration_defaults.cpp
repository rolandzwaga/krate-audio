// ==============================================================================
// Fix plan T6.3 (MB-079, MB-111): the selected-pad proxies and the per-pad
// parameters are registered from one table, so a proxy's default and step
// count are its per-pad twin's, and every registered default is the encoding
// of the PadConfig{} field (the value a fresh pad plays).
//
// The per-pad parameters' defaults are registered from that encoding, then
// Controller::initialize overlays the default kit's values on them (fix plan
// T2.7, MB-090: reset-to-default lands on the kit a fresh instance plays;
// test_controller_default_kit.cpp pins it). So the per-pad registration
// default is read from the spec table the registration loop uses, and the
// per-pad step counts (which the overlay leaves alone) from the controller.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "controller/controller.h"
#include "controller/pad_param_specs.h"
#include "controller/proxy_mappings.h"
#include "dsp/pad_config.h"
#include "dsp/pad_field_table.h"
#include "dsp/exciter_type.h"
#include "dsp/body_model_type.h"
#include "plugin_ids.h"

#include "public.sdk/source/vst/vstparameters.h"

#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Catch::Approx;
using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

/// The normalised encoding of the PadConfig{} field behind a pad offset,
/// computed here from the fields themselves (not from the controller's table):
/// a float field is its member value, choke group g is g / 8, bus b is b / 15,
/// a list selector is index / (entries - 1).
double padConfigDefaultEncoding(int offset)
{
    const Membrum::PadConfig cfg{};
    if (offset == Membrum::kPadExciterType)
        return static_cast<double>(cfg.exciterType)
             / (static_cast<double>(Membrum::ExciterType::kCount) - 1.0);
    if (offset == Membrum::kPadBodyModel)
        return static_cast<double>(cfg.bodyModel)
             / (static_cast<double>(Membrum::BodyModelType::kCount) - 1.0);
    const auto* row = Membrum::padFieldForOffset(offset);
    REQUIRE(row != nullptr);
    switch (row->storage)
    {
    case Membrum::PadFieldStorage::ChokeMirror:
        return static_cast<double>(cfg.chokeGroup) / 8.0;
    case Membrum::PadFieldStorage::BusMirror:
        return static_cast<double>(cfg.outputBus) / 15.0;
    default:
        return static_cast<double>(cfg.*(row->member));
    }
}

ParameterInfo infoOf(Membrum::Controller& c, ParamID id)
{
    auto* p = c.getParameterObject(id);
    REQUIRE(p != nullptr);
    return p->getInfo();
}

} // namespace

TEST_CASE("Registered defaults: proxy == per-pad == PadConfig{} for every proxied field",
          "[controller][params][defaults]")
{
    Membrum::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);

    SECTION("The drifted rows")
    {
        const Membrum::PadConfig cfg{};
        CHECK(infoOf(controller, Membrum::kExciterNoiseBurstDurationId).defaultNormalizedValue
              == Approx(0.5).margin(1e-6));
        // The plan typed 0.0 here; T5.4 (MB-083) moved PadConfig's Start to
        // 160 Hz, and the rule is "the PadConfig{} encoding".
        CHECK(infoOf(controller, Membrum::kToneShaperPitchEnvStartId).defaultNormalizedValue
              == Approx(static_cast<double>(cfg.tsPitchEnvStart)).margin(1e-6));
        CHECK(infoOf(controller, Membrum::kToneShaperPitchEnvCurveId).defaultNormalizedValue
              == Approx(0.0).margin(1e-6));
    }

    SECTION("Every per-pad offset: the registration default is the PadConfig{} encoding")
    {
        // Offsets 0 / 1 (the selectors) and every kPadFields row with an offset.
        std::vector<int> offsets{Membrum::kPadExciterType, Membrum::kPadBodyModel};
        for (const auto& f : Membrum::kPadFields)
        {
            if (f.padOffset >= 0)
                offsets.push_back(f.padOffset);
        }
        REQUIRE(offsets.size() == static_cast<std::size_t>(Membrum::kPadActiveParamCountV16));
        for (const int offset : offsets)
        {
            CAPTURE(offset);
            const auto* spec = Membrum::padParamSpecForOffset(offset);
            REQUIRE(spec != nullptr);
            CHECK(Membrum::padParamDefaultNorm(offset)
                  == Approx(padConfigDefaultEncoding(offset)).margin(1e-6));
            for (int pad = 0; pad < Membrum::kNumPads; ++pad)
            {
                CAPTURE(pad);
                CHECK(infoOf(controller, static_cast<ParamID>(Membrum::padParamId(pad, offset)))
                          .stepCount
                      == Membrum::padParamStepCount(*spec));
            }
        }
        // MB-079: the PitchEnv Curve registration (0.5, linear) disagreed with
        // PadConfig's 0.0 (curveAmount -1); the 7-entry Exciter Type list
        // carried stepCount 5.
        CHECK(Membrum::padParamDefaultNorm(Membrum::kPadTSPitchEnvCurve) == Approx(0.0).margin(1e-6));
        CHECK(Membrum::padParamStepCount(*Membrum::padParamSpecForOffset(Membrum::kPadExciterType))
              == 6);
        CHECK(Membrum::padParamStepCount(*Membrum::padParamSpecForOffset(Membrum::kPadBodyModel))
              == 5);
    }

    SECTION("Every proxy: default is the PadConfig{} encoding, step count is the per-pad one")
    {
        for (const auto& m : Membrum::kProxyMappings)
        {
            CAPTURE(m.globalId, m.padOffset);
            const auto proxy = infoOf(controller, m.globalId);
            CHECK(proxy.defaultNormalizedValue
                  == Approx(padConfigDefaultEncoding(m.padOffset)).margin(1e-6));
            CHECK(proxy.defaultNormalizedValue
                  == Approx(Membrum::padParamDefaultNorm(m.padOffset)).margin(1e-6));
            CHECK(proxy.stepCount
                  == Membrum::padParamStepCount(*Membrum::padParamSpecForOffset(m.padOffset)));
            for (int pad = 0; pad < Membrum::kNumPads; ++pad)
            {
                CAPTURE(pad);
                const auto perPad = infoOf(
                    controller, static_cast<ParamID>(Membrum::padParamId(pad, m.padOffset)));
                CHECK(proxy.stepCount == perPad.stepCount);
            }
        }
    }

    REQUIRE(controller.terminate() == kResultOk);
}

}} // namespace KRATE_UNITY_ID
