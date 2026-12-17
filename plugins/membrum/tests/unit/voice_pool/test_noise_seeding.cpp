// ==============================================================================
// T2.23 (MB-025) -- one noise-seeding policy for every exciter and the click
// layer: every noise source of a voice is seeded per hit from (pad, that pad's
// hit count). Consecutive hits of one pad differ, two fresh pools that receive
// the same events render bit-identically, and the slot a hit lands on no
// longer enters the seed.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "dsp/drum_voice.h"
#include "dsp/exciter_type.h"
#include "dsp/pad_config.h"
#include "dsp/pad_config_apply.h"
#include "voice_pool/voice_pool.h"

#include <algorithm>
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

constexpr double kSR    = 48000.0;
constexpr int    kBlock = 256;

// Renders `n` samples of the pool's left output, block by block.
void renderPool(Membrum::VoicePool& pool, std::vector<float>& dst, int n)
{
    std::vector<float> l(kBlock), r(kBlock);
    int done = 0;
    while (done < n)
    {
        const int len = std::min(kBlock, n - done);
        pool.processBlock(l.data(), r.data(), len);
        dst.insert(dst.end(), l.begin(), l.begin() + len);
        done += len;
    }
}

std::unique_ptr<Membrum::VoicePool> makePool()
{
    auto pool = std::make_unique<Membrum::VoicePool>();
    pool->setPadConfigSelector(0, Membrum::kPadExciterType,
                               static_cast<int>(Membrum::ExciterType::Clap));
    pool->setPadConfigSelector(2, Membrum::kPadExciterType,
                               static_cast<int>(Membrum::ExciterType::NoiseBurst));
    pool->setPadConfigSelector(4, Membrum::kPadExciterType,
                               static_cast<int>(Membrum::ExciterType::Impulse));
    pool->prepare(kSR, kBlock);
    return pool;
}

} // namespace

TEST_CASE("Noise seeding: two consecutive hits of one Clap pad differ",
          "[voice_pool][noise_seeding]")
{
    using namespace Membrum;
    PadConfig cfg;
    cfg.exciterType   = ExciterType::Clap;
    cfg.noiseLayerMix = 0.5f;
    cfg.clickLayerMix = 0.5f;

    auto voice = std::make_unique<DrumVoice>();
    voice->prepare(kSR, 3u);
    applyPadConfigToVoice(*voice, cfg);

    constexpr int kLen = 4096;
    std::vector<float> a(kLen), b(kLen);

    voice->noteOn(0.8f);
    voice->processBlock(a.data(), kLen);

    // Let the first hit finish (bounded to 10 s).
    const int maxSamples = static_cast<int>(10.0 * kSR);
    std::vector<float> scratch(kBlock);
    int rendered = 0;
    while (voice->isActive() && rendered < maxSamples)
    {
        voice->processBlock(scratch.data(), kBlock);
        rendered += kBlock;
    }
    REQUIRE_FALSE(voice->isActive());

    voice->noteOn(0.8f);
    voice->processBlock(b.data(), kLen);

    float maxDiff = 0.0f;
    for (int i = 0; i < kLen; ++i)
        maxDiff = std::max(maxDiff, std::abs(a[static_cast<std::size_t>(i)] -
                                             b[static_cast<std::size_t>(i)]));
    INFO("Clap hit1 vs hit2 maxdiff " << maxDiff);
    CHECK(maxDiff > 1.0e-3f);
}

TEST_CASE("Noise seeding: renders are reproducible across fresh pools",
          "[voice_pool][noise_seeding]")
{
    auto poolA = makePool();
    auto poolB = makePool();

    std::vector<float> outA, outB;
    const int gap   = static_cast<int>(0.050 * kSR);
    const int total = static_cast<int>(1.0 * kSR);

    for (auto* p : {poolA.get(), poolB.get()})
    {
        p->noteOn(36, 0.8f);
        p->noteOn(38, 0.8f);
        p->noteOn(40, 0.8f);
    }
    renderPool(*poolA, outA, gap);
    renderPool(*poolB, outB, gap);
    poolA->noteOn(36, 0.8f);
    poolB->noteOn(36, 0.8f);
    renderPool(*poolA, outA, total - gap);
    renderPool(*poolB, outB, total - gap);

    REQUIRE(outA.size() == outB.size());
    int mismatches = 0;
    for (std::size_t i = 0; i < outA.size(); ++i)
        if (outA[i] != outB[i])
            ++mismatches;
    CHECK(mismatches == 0);
}

TEST_CASE("Noise seeding: a pad's hit is independent of which slot it lands on",
          "[voice_pool][noise_seeding]")
{
    auto poolA = makePool();
    auto poolB = makePool();

    // Pool A: an Impulse hit on pad 4 first, rendered until the pool is idle.
    poolA->noteOn(40, 0.8f);
    std::vector<float> warm;
    const int maxSamples = static_cast<int>(10.0 * kSR);
    int rendered = 0;
    while (poolA->isAnyVoiceActive() && rendered < maxSamples)
    {
        warm.clear();
        renderPool(*poolA, warm, kBlock);
        rendered += kBlock;
    }
    REQUIRE_FALSE(poolA->isAnyVoiceActive());

    constexpr int kLen = 4096;
    std::vector<float> a, b;
    poolA->noteOn(36, 0.8f);
    poolB->noteOn(36, 0.8f);
    renderPool(*poolA, a, kLen);
    renderPool(*poolB, b, kLen);

    float maxDiff = 0.0f;
    for (std::size_t i = 0; i < a.size(); ++i)
        maxDiff = std::max(maxDiff, std::abs(a[i] - b[i]));
    INFO("Clap on pool A (after pad 4) vs pool B maxdiff " << maxDiff);
    CHECK(maxDiff <= 1.0e-6f);
}

}} // namespace KRATE_UNITY_ID
