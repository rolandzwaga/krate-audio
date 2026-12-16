// ==============================================================================
// Innexus - the tail the processor reports (block-rate audit BR-136, T6.12)
// ==============================================================================
// getTailSamples() reports, through the shared tailSamplesFromSeconds (shared-design 2.6):
// - kInfiniteTail while Sympathetic Amount > 0 (its resonators ring for tens of seconds and are reclaimed at -96 dB);
// - otherwise release + resonance, in seconds:
//   release   = ADSR Amount > 0: clamp(ADSR Release ms x Time Scale, 1, 5000) / 1000;
//               else the exponential release to -60 dB, ln(1000) x max(Release ms, 20 ms anti-click floor) / 1000;
//   resonance = Physical Model Mix > 0: ln(1000) x Resonance Decay (the modal bank's decay is a 1/e time
//               constant; its -60 dB time is ln(1000) times that, the longer of the two resonators).
// Before T6.12 the SDK default (kNoTail, 0) was reported. Expectations are computed here from those definitions.
// ==============================================================================

#include "processor/processor.h"
#include "processor/process_bus.h"
#include "parameters/state_ranges.h"
#include "plugin_ids.h"

#include "pluginterfaces/vst/ivstaudioprocessor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <vector>

#include "vst_param_changes.h"

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

constexpr int32 kBlock = 512;

struct TailHarness {
    Innexus::Processor proc;
    std::vector<float> outL = std::vector<float>(static_cast<size_t>(kBlock), 0.0f);
    std::vector<float> outR = std::vector<float>(static_cast<size_t>(kBlock), 0.0f);

    explicit TailHarness(double rate)
    {
        REQUIRE(proc.initialize(nullptr) == kResultOk);
        ProcessSetup setup{};
        setup.processMode = kRealtime;
        setup.symbolicSampleSize = kSample32;
        setup.maxSamplesPerBlock = kBlock;
        setup.sampleRate = rate;
        REQUIRE(proc.setupProcessing(setup) == kResultOk);
        REQUIRE(proc.setActive(true) == kResultOk);
    }
    ~TailHarness()
    {
        proc.setActive(false);
        proc.terminate();
    }
    TailHarness(const TailHarness&) = delete;
    TailHarness& operator=(const TailHarness&) = delete;
    TailHarness(TailHarness&&) = delete;
    TailHarness& operator=(TailHarness&&) = delete;

    void process(IParameterChanges* changes)
    {
        float* channels[2] = {outL.data(), outR.data()};
        AudioBusBuffers out{};
        out.numChannels = 2;
        out.channelBuffers32 = channels;
        ProcessData data{};
        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numSamples = kBlock;
        data.numOutputs = 1;
        data.outputs = &out;
        data.inputParameterChanges = changes;
        proc.process(data);
    }

    /// One call carrying the changes, then enough calls that every reference-cell tick has delivered them at any
    /// rate (a cell is 512 samples at 44.1 kHz, about 2229 at 192 kHz).
    void apply(Krate::Test::ParameterChanges& changes)
    {
        process(&changes);
        for (int i = 0; i < 8; ++i) {
            process(nullptr);
        }
    }
};

[[nodiscard]] uint32 expectedSamples(double seconds, double rate)
{
    return Krate::Plugins::tailSamplesFromSeconds(seconds, rate, false);
}

[[nodiscard]] int64_t sampleDiff(uint32 a, uint32 b)
{
    return static_cast<int64_t>(a) - static_cast<int64_t>(b);
}

}  // namespace

TEST_CASE("Innexus_TailSamples", "[innexus][processor][tail][BR-136]")
{
    const double ln1000 = std::log(1000.0);

    SECTION("(a) defaults: the exponential release to -60 dB, equal in time at 44.1 and 192 kHz")
    {
        // Release default 100 ms (above the 20 ms anti-click floor); ADSR Amount 0, Physical Model Mix 0.
        const double seconds = ln1000 * std::max(100.0, 20.0) / 1000.0;
        uint32 at44 = 0;
        uint32 at192 = 0;
        for (const double rate : {44100.0, 192000.0}) {
            INFO("sample rate " << rate);
            TailHarness h(rate);
            const uint32 tail = h.proc.getTailSamples();
            CHECK(tail == expectedSamples(seconds, rate));
            (rate < 50000.0 ? at44 : at192) = tail;
        }
        const double ms44 = static_cast<double>(at44) * 1000.0 / 44100.0;
        const double ms192 = static_cast<double>(at192) * 1000.0 / 192000.0;
        CHECK(std::abs(ms44 - ms192) <= 1000.0 / 192000.0 + 1000.0 / 44100.0);
        CHECK(std::abs(ms192 - seconds * 1000.0) <= 1000.0 / 192000.0);
    }

    SECTION("(b) ADSR release 2000 ms x 1 plus Physical Model resonance 3 s")
    {
        for (const double rate : {44100.0, 192000.0}) {
            INFO("sample rate " << rate);
            TailHarness h(rate);
            Krate::Test::ParameterChanges changes;
            changes.add(Innexus::kAdsrAmountId, 1.0);
            changes.add(Innexus::kAdsrReleaseId, std::log(2000.0) / std::log(5000.0));  // 1 x 5000^norm ms
            changes.add(Innexus::kAdsrTimeScaleId, (1.0 - 0.25) / (4.0 - 0.25));       // 0.25 + norm x 3.75
            changes.add(Innexus::kPhysModelMixId, 0.5);
            changes.add(Innexus::kResonanceDecayId,
                        static_cast<double>(Innexus::ResonanceDecayRange::toNorm(3.0f)));
            h.apply(changes);

            // The delivered values are the definition's inputs, to float precision.
            REQUIRE(h.proc.getAdsrReleaseMs() == Catch::Approx(2000.0f).margin(0.5f));
            REQUIRE(h.proc.getAdsrTimeScale() == Catch::Approx(1.0f).margin(1e-5f));
            REQUIRE(h.proc.getResonanceDecay() == Catch::Approx(3.0f).margin(1e-4f));

            // From the delivered values (float-mapped parameters), and from the nominal 2 s + ln(1000) x 3 s.
            const double release = std::clamp(static_cast<double>(h.proc.getAdsrReleaseMs())
                                                  * static_cast<double>(h.proc.getAdsrTimeScale()),
                                              1.0, 5000.0) / 1000.0;
            const double resonance = ln1000 * static_cast<double>(h.proc.getResonanceDecay());
            const uint32 tail = h.proc.getTailSamples();
            CHECK(std::abs(sampleDiff(tail, expectedSamples(release + resonance, rate))) <= 1);
            const double nominalSeconds = 2.0 + ln1000 * 3.0;
            CHECK(std::abs(static_cast<double>(tail) / rate - nominalSeconds) <= 1.0e-3);
        }
    }

    SECTION("(c) Sympathetic Amount 0.3: infinite")
    {
        for (const double rate : {44100.0, 192000.0}) {
            INFO("sample rate " << rate);
            TailHarness h(rate);
            Krate::Test::ParameterChanges changes;
            changes.add(Innexus::kSympatheticAmountId, 0.3);
            h.apply(changes);
            REQUIRE(h.proc.getSympatheticAmount() == Catch::Approx(0.3f).margin(1e-6f));
            CHECK(h.proc.getTailSamples() == kInfiniteTail);
        }
    }
}

}} // namespace KRATE_UNITY_ID
