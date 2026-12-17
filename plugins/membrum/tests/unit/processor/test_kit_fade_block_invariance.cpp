// ==============================================================================
// Block-rate audit T4.8 (BR-084): a kit load's fade end, the master-gain target
// it releases and the bus-limiter reset that follows land on the same sample at
// every host block size.
// ==============================================================================
// Kit A (default kit, master +12 dB: the bus limiter engaged) is hit hard at
// sample 4410; at L = 16384, a block boundary of every partition, kit B (master
// norm 0.5) is loaded with setState between two process() calls, as a host
// does. The fade lasts kitFadeSamples (5 ms fast release + 2); its end releases
// the new master-gain target (10 ms ramp) and, once the fade's tail has left the
// limiter's look-ahead, the limiter's gain reduction is cleared when nothing
// sounds. One more hit lands just after the fade end, or just after the reset.
// Every partition must null against the 512-sample render to -80 dB.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "processor/processor.h"
#include "membrum_processor_rig.h"
#include "state/state_codec.h"
#include "dsp/default_kit.h"
#include "dsp/pad_config.h"
#include "voice_pool/voice_pool.h"

#include "public.sdk/source/common/memorystream.h"
#include "pluginterfaces/base/ibstream.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

constexpr double kKfRate = 44100.0;
constexpr int kKfMaxBlock = 8192;
constexpr int kKfLoadAt = 16384;  // L: a block boundary of every partition below
constexpr int kKfHitAt = 4410;
constexpr int kKfKick = 36;
constexpr int kKfSnare = 38;
constexpr int kKfFloorTom = 41;
constexpr int kKfCrash = 49;

// The default kit with the given master gain, as the component state the processor reads.
std::vector<char> kfKitBytes(double masterGainNorm)
{
    std::array<Membrum::PadConfig, Membrum::kNumPads> pads;
    Membrum::DefaultKit::apply(pads);
    Membrum::State::KitSnapshot kit;
    kit.masterGainNorm = masterGainNorm;
    for (std::size_t p = 0; p < pads.size(); ++p)
        kit.pads[p] = Membrum::State::toPadSnapshot(pads[p]);
    MemoryStream stream;
    REQUIRE(Membrum::State::writeKitBlob(&stream, kit) == kResultOk);
    return std::vector<char>(stream.getData(), stream.getData() + stream.getSize());
}

void kfHostLoad(Membrum::Processor& proc, const std::vector<char>& bytes)
{
    MemoryStream stream;
    stream.write(const_cast<char*>(bytes.data()), static_cast<int32>(bytes.size()), nullptr);
    stream.seek(0, IBStream::kIBSeekSet, nullptr);
    REQUIRE(proc.setState(&stream) == kResultOk);
}

struct KfHit
{
    int at;
    int pad;
    float vel;
};

struct KfPartition
{
    std::string name;
    std::vector<int> pre;   // block lengths up to L (their sum is L), cycled when shorter
    std::vector<int> post;  // block lengths from L on, cycled
};

// The main bus of one render; the block lengths cycle through the partition's lists.
std::vector<float> kfRender(const KfPartition& part, const std::vector<KfHit>& hits, int total,
                            const std::vector<char>& kitA, const std::vector<char>& kitB)
{
    Membrum::TestRig::ProcessorRig rig(kKfRate, kKfMaxBlock);
    kfHostLoad(*rig.proc, kitA);
    std::vector<float> out(static_cast<std::size_t>(total) * 2u, 0.0f);
    std::size_t idx = 0;
    bool loaded = false;
    for (int pos = 0; pos < total;)
    {
        if (pos == kKfLoadAt)
        {
            kfHostLoad(*rig.proc, kitB);
            loaded = true;
            idx = 0;
        }
        const auto& lens = loaded ? part.post : part.pre;
        int ns = lens[idx % lens.size()];
        ++idx;
        if (!loaded)
            ns = std::min(ns, kKfLoadAt - pos);
        ns = std::min(ns, total - pos);
        rig.events.clear();
        for (const auto& h : hits)
            if (h.at >= pos && h.at < pos + ns)
                rig.events.addNoteOn(static_cast<int16>(h.pad), h.vel, h.at - pos);
        std::fill(rig.mainBuf.begin(), rig.mainBuf.end(), 0.0f);
        rig.buses.clear(ns);
        rig.data.numSamples = ns;
        rig.proc->process(rig.data);
        for (int s = 0; s < ns; ++s)
        {
            out[static_cast<std::size_t>(pos + s) * 2u] = rig.mainL()[s];
            out[static_cast<std::size_t>(pos + s) * 2u + 1u] = rig.mainR()[s];
        }
        pos += ns;
    }
    return out;
}

int kfLookahead()
{
    Membrum::TestRig::ProcessorRig rig(kKfRate, kKfMaxBlock);
    return static_cast<int>(rig.proc->getLatencySamples());
}

void kfCheckEveryPartition(const std::vector<KfHit>& extra)
{
    const auto kitA = kfKitBytes(1.0);  // +12 dB: the bus limiter reduces gain
    const auto kitB = kfKitBytes(0.5);
    std::vector<KfHit> hits{{kKfHitAt, kKfKick, 1.0f},
                            {kKfHitAt, kKfSnare, 1.0f},
                            {kKfHitAt, kKfCrash, 1.0f},
                            {kKfHitAt, kKfFloorTom, 1.0f}};
    hits.insert(hits.end(), extra.begin(), extra.end());
    const int total = kKfLoadAt + static_cast<int>(1.5 * kKfRate);

    const KfPartition ref{"512", {512}, {512}};
    const auto a = kfRender(ref, hits, total, kitA, kitB);
    float peak = 0.0f;
    for (const float v : a)
        peak = std::max(peak, std::abs(v));
    REQUIRE(peak > 0.0f);
    const float bar = 1e-4f * peak;

    const std::vector<KfPartition> parts{
        {"1", {1}, {1}},
        {"32", {32}, {32}},
        {"64", {64}, {64}},
        {"2048", {2048}, {2048}},
        {"8192", {8192}, {8192}},
        {"varying", {1000, 7, 3000, 513, 1, 4096, 2048, 333, 5386}, {1000, 7, 3000, 513, 1, 4096, 2048, 333}},
    };
    for (const auto& part : parts)
    {
        const auto b = kfRender(part, hits, total, kitA, kitB);
        float worst = 0.0f;
        int first = -1;
        for (std::size_t i = 0; i < a.size(); ++i)
        {
            const float d = std::abs(a[i] - b[i]);
            if (d > bar && first < 0)
                first = static_cast<int>(i / 2u) - kKfLoadAt;
            worst = std::max(worst, d);
        }
        const double residualDb = 20.0 * std::log10(std::max(static_cast<double>(worst), 1e-30) / peak);
        INFO("partition " << part.name << ": residual " << residualDb
                          << " dB re peak; first sample over the bar at L + " << first);
        CHECK(worst <= bar);
    }
}

}  // namespace

TEST_CASE("Kit load: fade end, master gain and limiter reset land on the same sample at every block size",
          "[kit_switch][block-size][membrum]")
{
    const int fade =
        static_cast<int>(std::ceil(static_cast<double>(Membrum::kFastReleaseSecs) * kKfRate)) + 2;
    const int lookahead = kfLookahead();
    REQUIRE(lookahead > 0);

    SECTION("a hit inside the fade-end block")
    {
        kfCheckEveryPartition({{kKfLoadAt + fade + 37, kKfSnare, 0.9f}});
    }
    SECTION("a hit after the reset point")
    {
        kfCheckEveryPartition({{kKfLoadAt + fade + lookahead + 101, kKfKick, 1.0f}});
    }
}

}} // namespace KRATE_UNITY_ID
