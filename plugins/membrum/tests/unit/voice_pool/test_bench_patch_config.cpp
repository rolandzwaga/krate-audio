// T7.1 (MB-120): the SC-023 / SC-024 worst-case patch must reach the voices.
// VoicePool::noteOn rewrites every Tone Shaper and Unnatural Zone field from
// the pad config, so a patch written straight into the DrumVoices is reset at
// note-on and the "TS on / UN on" benchmark cell ran bypassed and inert.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "dsp/body_model_type.h"
#include "dsp/drum_voice.h"
#include "dsp/exciter_type.h"
#include "voice_pool/voice_pool.h"
#include "voice_pool_test_helpers.h"

#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

constexpr double kBenchSampleRate = 44100.0;
constexpr int    kBenchBlock      = 128;
constexpr int    kBenchPoly       = 8;

std::vector<float> renderBenchChord(Membrum::VoicePool& pool, bool ts, bool un)
{
    pool.prepare(kBenchSampleRate, kBenchBlock);
    pool.setMaxPolyphony(kBenchPoly);
    pool.setVoiceStealingPolicy(Membrum::VoiceStealingPolicy::Oldest);
    Membrum::TestHelpers::setAllPadsWorstCasePatch(
        pool, Membrum::ExciterType::Feedback, Membrum::BodyModelType::NoiseBody, ts, un);
    for (int v = 0; v < kBenchPoly; ++v)
        pool.noteOn(static_cast<std::uint8_t>(36 + v), 0.8f);

    const int blocks = static_cast<int>(0.5 * kBenchSampleRate) / kBenchBlock;
    std::vector<float> outL(static_cast<std::size_t>(kBenchBlock), 0.0f);
    std::vector<float> outR(static_cast<std::size_t>(kBenchBlock), 0.0f);
    std::vector<float> all;
    all.reserve(static_cast<std::size_t>(blocks * kBenchBlock));
    for (int b = 0; b < blocks; ++b)
    {
        pool.processBlock(outL.data(), outR.data(), kBenchBlock);
        all.insert(all.end(), outL.begin(), outL.end());
    }
    return all;
}

double rmsDiffDb(const std::vector<float>& a, const std::vector<float>& b)
{
    double d2 = 0.0, b2 = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        const double d = static_cast<double>(a[i]) - static_cast<double>(b[i]);
        d2 += d * d;
        b2 += static_cast<double>(b[i]) * static_cast<double>(b[i]);
    }
    if (b2 <= 0.0)
        return 0.0;
    if (d2 <= 0.0)
        return -300.0;
    return 10.0 * std::log10(d2 / b2);
}

} // namespace

TEST_CASE("Bench patch: the worst-case Tone Shaper and Unnatural Zone reach the voices",
          "[voice_pool][bench_config]")
{
    auto base = std::make_unique<Membrum::VoicePool>();
    const auto offOff = renderBenchChord(*base, false, false);
    REQUIRE_FALSE(offOff.empty());

    struct Variant { bool ts; bool un; const char* name; };
    const Variant variants[] = {
        {true, false, "TS on / UN off"},
        {false, true, "TS off / UN on"},
        {true, true, "TS on / UN on"},
    };

    for (const auto& v : variants)
    {
        auto pool = std::make_unique<Membrum::VoicePool>();
        const auto render = renderBenchChord(*pool, v.ts, v.un);
        const double diffDb = rmsDiffDb(render, offOff);
        INFO(v.name << ": rms(a - b) / rms(b) = " << diffDb << " dB");
        CHECK(diffDb > -20.0);

        if (v.ts && v.un)
        {
            for (int s = 0; s < kBenchPoly; ++s)
            {
                auto& voice = pool->mainVoiceRef(s);
                INFO("slot " << s);
                CHECK(voice.isActive());
                CHECK_FALSE(voice.toneShaper().isBypassed());
                CHECK(voice.toneShaper().isPitchEnvActive());
                CHECK(voice.unnaturalZone().modeInject.getAmount() == Catch::Approx(0.3f));
                CHECK(voice.unnaturalZone().nonlinearCoupling.getAmount() == Catch::Approx(0.3f));
                CHECK(voice.unnaturalZone().materialMorph.isEnabled());
            }
        }
    }
}

}} // namespace KRATE_UNITY_ID
