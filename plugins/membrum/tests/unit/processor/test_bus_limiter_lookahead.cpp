// ==============================================================================
// T4.26 (MB-241): the main-bus true-peak limiter runs with one millisecond of
// look-ahead. A dense full-velocity downbeat is no longer hard-clipped on its
// attack (no sample pinned to the -1 dBTP ceiling, no gain step of 0.5 dB or
// more between two samples); the look-ahead is reported as latency and the aux
// buses are delayed by the same amount so they stay aligned with the main bus.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "processor/processor.h"
#include "plugin_ids.h"
#include "dsp/pad_config.h"

#include "vst_event_list.h"
#include "vst_param_changes.h"

#include "pluginterfaces/vst/ivstaudioprocessor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

constexpr int32 kBlock = 256;

/// A Processor with `numBuses` stereo output buses (aux buses activated),
/// block 256. Not copyable: data.outputs points into the rig.
struct LimiterRig
{
    std::unique_ptr<Membrum::Processor> proc;
    int numBuses = 1;
    std::vector<float> buf;
    std::vector<float*> chans;
    std::vector<AudioBusBuffers> bus;
    Krate::Test::EventList events;
    Krate::Test::ParameterChanges params;
    ProcessData data{};

    LimiterRig(double sampleRate, int buses)
        : proc(std::make_unique<Membrum::Processor>()), numBuses(buses)
    {
        REQUIRE(proc->initialize(nullptr) == kResultOk);
        for (int b = 1; b < numBuses; ++b)
            proc->activateBus(kAudio, kOutput, b, true);
        ProcessSetup s{};
        s.processMode = kRealtime;
        s.symbolicSampleSize = kSample32;
        s.maxSamplesPerBlock = kBlock;
        s.sampleRate = sampleRate;
        REQUIRE(proc->setupProcessing(s) == kResultOk);
        REQUIRE(proc->setActive(true) == kResultOk);

        const auto nb = static_cast<std::size_t>(numBuses);
        buf.assign(nb * 2 * static_cast<std::size_t>(kBlock), 0.0f);
        chans.resize(nb * 2);
        for (std::size_t c = 0; c < nb * 2; ++c)
            chans[c] = buf.data() + c * static_cast<std::size_t>(kBlock);
        bus.resize(nb);
        for (std::size_t b = 0; b < nb; ++b)
        {
            bus[b].numChannels = 2;
            bus[b].channelBuffers32 = &chans[b * 2];
            bus[b].silenceFlags = 0;
        }
        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numSamples = kBlock;
        data.numOutputs = numBuses;
        data.outputs = bus.data();
        data.inputParameterChanges = &params;
        data.inputEvents = &events;
    }
    ~LimiterRig()
    {
        proc->setActive(false);
        proc->terminate();
    }
    LimiterRig(const LimiterRig&) = delete;
    LimiterRig& operator=(const LimiterRig&) = delete;

    /// One block; the events and parameter changes queued before it apply
    /// and are cleared after it.
    void block()
    {
        std::fill(buf.begin(), buf.end(), 0.0f);
        proc->process(data);
        events.clear();
        params.clear();
    }

    [[nodiscard]] const float* ch(int busIndex, int channel) const
    {
        return chans[static_cast<std::size_t>(busIndex * 2 + channel)];
    }
};

struct Stereo
{
    std::vector<float> L, R;
};

/// The limiter's input and output for one downbeat.
struct DownbeatRender
{
    Stereo out;  ///< main bus: limiter output (master gain 0 dB)
    Stereo in;   ///< aux bus 1: the same voice sum, before the limiter
};

/// Renders `notes` at velocity 1 in one block on the default kit, master gain
/// 0 dB (norm 24/36), Global Coupling 0, at 44.1 kHz, block 256. Every pad also
/// feeds aux bus 1: an aux assignment ADDS the voice to its aux bus and the
/// main bus keeps it (FR-044), so with coupling off aux bus 1 holds exactly the
/// signal the main-bus limiter receives, delayed like the main bus (T4.26).
/// `hit` is every struck pad's hit number: since T2.23 (MB-025) each hit of a
/// pad plays its own noise (hitNoiseSeed(pad, hit count)).
DownbeatRender renderDownbeat(const std::vector<int>& notes, double seconds,
                              std::uint32_t hit)
{
    LimiterRig rig(44100.0, 2);
    for (const int n : notes)
        rig.proc->voicePoolForTest().setPadHitCountForTest(n - 36, hit);
    rig.params.addChange(Membrum::kMasterGainId, 24.0 / 36.0);
    rig.params.addChange(Membrum::kGlobalCouplingId, 0.0);
    for (int p = 0; p < Membrum::kNumPads; ++p)
        rig.params.addChange(
            static_cast<ParamID>(Membrum::padParamId(p, Membrum::kPadOutputBus)),
            1.0 / static_cast<double>(Membrum::kMaxOutputBuses - 1));
    rig.block();
    // Let the 10 ms master-gain ramp finish.
    for (int b = 0; b < 4; ++b)
        rig.block();

    for (const int n : notes)
        rig.events.addNoteOn(static_cast<int16>(n), 1.0f, 0);

    DownbeatRender r;
    const int total = static_cast<int>(seconds * 44100.0);
    for (int done = 0; done < total; done += kBlock)
    {
        rig.block();
        r.out.L.insert(r.out.L.end(), rig.ch(0, 0), rig.ch(0, 0) + kBlock);
        r.out.R.insert(r.out.R.end(), rig.ch(0, 1), rig.ch(0, 1) + kBlock);
        r.in.L.insert(r.in.L.end(), rig.ch(1, 0), rig.ch(1, 0) + kBlock);
        r.in.R.insert(r.in.R.end(), rig.ch(1, 1), rig.ch(1, 1) + kBlock);
    }
    return r;
}

struct LimiterReading
{
    int atCeiling = 0;          ///< output samples within 1e-5 of the ceiling
    double largestDropDb = 0;   ///< largest one-sample gain drop
    double inPeakDbfs = -300;   ///< sample peak the limiter receives
    double maxGain = 0;         ///< largest gain read
    double minGain = 2;         ///< smallest gain read
};

LimiterReading measureDownbeat(const std::vector<int>& notes, std::uint32_t hit)
{
    constexpr float kCeiling = 0.8912509f;  // -1 dBTP
    const DownbeatRender d = renderDownbeat(notes, 1.0, hit);

    LimiterReading r;
    float inPeak = 0.0f;
    for (std::size_t i = 0; i < d.in.L.size(); ++i)
        inPeak = std::max({inPeak, std::fabs(d.in.L[i]), std::fabs(d.in.R[i])});
    r.inPeakDbfs = 20.0 * std::log10(std::max(static_cast<double>(inPeak), 1e-15));

    for (std::size_t i = 0; i < d.out.L.size(); ++i)
    {
        if (std::fabs(std::fabs(d.out.L[i]) - kCeiling) < 1.0e-5f)
            ++r.atCeiling;
        if (std::fabs(std::fabs(d.out.R[i]) - kCeiling) < 1.0e-5f)
            ++r.atCeiling;
    }

    // Gain per sample: out / in on the louder channel, where |in| > 1e-2.
    double prevGain = -1.0;
    for (std::size_t i = 0; i < d.out.L.size(); ++i)
    {
        const double inL = d.in.L[i];
        const double inR = d.in.R[i];
        const bool useL = std::fabs(inL) >= std::fabs(inR);
        const double in = useL ? inL : inR;
        if (std::fabs(in) <= 1.0e-2)
        {
            prevGain = -1.0;
            continue;
        }
        const double g = static_cast<double>(useL ? d.out.L[i] : d.out.R[i]) / in;
        r.maxGain = std::max(r.maxGain, g);
        r.minGain = std::min(r.minGain, g);
        if (prevGain > 0.0 && g > 0.0 && g < prevGain)
            r.largestDropDb = std::max(r.largestDropDb, 20.0 * std::log10(prevGain / g));
        prevGain = g;
    }
    return r;
}

} // namespace

TEST_CASE("Bus limiter does not hard-clip the attack of a dense downbeat (MB-241)",
          "[membrum][processor][limiter][MB241]")
{
    struct Case
    {
        const char* name;
        std::vector<int> notes;
    };
    const std::array<Case, 2> cases{{
        {"kick + snare + closed hat + crash", {36, 38, 42, 49}},
        {"16-pad downbeat (pads 36-51)",
         {36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51}},
    }};
    // T2.23 (MB-025, user ruling 2026-11-26): every hit of a pad plays its own
    // noise, so each downbeat is rendered as hits 0..7 of its pads and every
    // bar holds on all eight.
    constexpr std::uint32_t kHits = 8;
    for (const auto& c : cases)
    for (std::uint32_t hit = 0; hit < kHits; ++hit)
    {
        const LimiterReading r = measureDownbeat(c.notes, hit);
        INFO(c.name << ", hit " << hit << ": samples at the ceiling " << r.atCeiling
                    << ", largest one-sample gain drop " << r.largestDropDb
                    << " dB, limiter input peak " << r.inPeakDbfs
                    << " dBFS, gain read " << r.minGain << " .. " << r.maxGain);
        // The limiter engages (its input is over the -1 dBTP ceiling), and the
        // aux tap is its exact input: the gain read is never above 1 and
        // returns to unity (within the 80 ms release) inside the render.
        CHECK(r.inPeakDbfs > -1.0);
        CHECK(r.maxGain > 0.999);
        CHECK(r.maxGain < 1.0 + 1.0e-5);
        CHECK(r.minGain < 0.95);
        // (a) No output sample is pinned to the ceiling.
        CHECK(r.atCeiling == 0);
        // (b) The gain ramps down: no one-sample drop of 0.5 dB or more.
        CHECK(r.largestDropDb < 0.5);
    }
}

TEST_CASE("Membrum reports the bus limiter look-ahead as latency and keeps the aux buses aligned (MB-241)",
          "[membrum][processor][limiter][multi-bus][MB241]")
{
    for (const double sr : {44100.0, 48000.0, 96000.0})
    {
        LimiterRig rig(sr, 3);
        const auto expected = static_cast<uint32>(std::lround(1.0e-3 * sr));
        INFO("sample rate " << sr);
        CHECK(rig.proc->getLatencySamples() == expected);

        // Pad 0 (note 36) to aux bus 2; coupling off so the main bus holds
        // the voice alone.
        rig.params.addChange(
            static_cast<ParamID>(Membrum::padParamId(0, Membrum::kPadOutputBus)),
            2.0 / static_cast<double>(Membrum::kMaxOutputBuses - 1));
        rig.params.addChange(Membrum::kGlobalCouplingId, 0.0);
        rig.block();

        constexpr int32 kOffset = 100;
        rig.events.addNoteOn(36, 1.0f, kOffset);
        int firstMain = -1;
        int firstAux = -1;
        for (int b = 0; b < 4 && (firstMain < 0 || firstAux < 0); ++b)
        {
            rig.block();
            for (int s = 0; s < kBlock; ++s)
            {
                const int idx = b * kBlock + s;
                if (firstMain < 0 && (rig.ch(0, 0)[s] != 0.0f || rig.ch(0, 1)[s] != 0.0f))
                    firstMain = idx;
                if (firstAux < 0 && (rig.ch(2, 0)[s] != 0.0f || rig.ch(2, 1)[s] != 0.0f))
                    firstAux = idx;
            }
        }
        INFO("first non-zero sample: main " << firstMain << ", aux 2 " << firstAux
                                            << ", latency " << rig.proc->getLatencySamples());
        REQUIRE(firstMain >= 0);
        REQUIRE(firstAux >= 0);
        CHECK(firstAux == firstMain);
        CHECK(firstMain >= kOffset + static_cast<int>(expected));
    }
}
