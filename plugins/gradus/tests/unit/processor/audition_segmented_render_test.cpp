// ==============================================================================
// Gradus: the audition voices render between events, with a smoothed gain (block-rate T3.24)
// ==============================================================================
// BR-073: every arp / echo event reached the audition pool at the start of the render call and every voice rendered the
// whole call from its first sample, so an onset landed up to one host block early. BR-195: a note whose note-off fell in
// the host block of its note-on had rendered no sample when noteOff() computed its release rate (0), so it was silent.
// BR-197: the 1/N polyphony scale and the user volume were read once per call and applied unsmoothed, so the gain
// stepped at host block boundaries.
//
// Each case renders ONE absolute timeline (keys, parameter steps at t = 0, a host ramp) with different host block plans
// and compares the renders: the audition output must be a function of the timeline only (bar B1 of
// specs/block-rate-audit/, |a - b| <= 1e-4 x peak).
// ==============================================================================

#include "plugin_ids.h"
#include "processor/processor.h"
#include "test_helpers/block_rate_probe.h"
#include "vst_event_list.h"

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

namespace S = Krate::Shared;

constexpr double kRate = 44100.0;
constexpr int32 kMaxBlock = 8192;
constexpr int kNoteValueCount = 30;  // note_value.h dropdown
constexpr int kModeCount = 12;       // Gradus's Arp Mode list
constexpr int kModeUp = 0;
constexpr int kModeChord = 9;

double listN(int index, int count) { return static_cast<double>(index) / static_cast<double>(count - 1); }
double gateN(double percent) { return S::arpContinuousToNormalized(S::kArpGateLengthRange, percent); }
std::int64_t samplesAt(double seconds) { return static_cast<std::int64_t>(std::llround(seconds * kRate)); }

/// One absolute timeline: parameter values at sample 0, keys, an optional host ramp.
struct Timeline {
    struct Key {
        std::int64_t on = 0;
        std::int64_t off = 0;  // past the end: held
        int16 pitch = 60;
        float velocity = 0.8f;
    };
    struct Ramp {
        ParamID id = 0;
        std::int64_t p0 = 0;
        std::int64_t p1 = 0;
        double from = 0.0;
        double to = 0.0;
        [[nodiscard]] double at(std::int64_t s) const {
            if (s <= p0) return from;
            if (s >= p1) return to;
            return from + (to - from) * static_cast<double>(s - p0) / static_cast<double>(p1 - p0);
        }
    };
    std::int64_t length = 0;
    std::vector<std::pair<ParamID, double>> setup;
    std::vector<Key> keys;
    bool hasRamp = false;
    /// The host sends its musical position (the arp steps on the host grid); false: the arp free-runs from the key.
    bool musicalTime = true;
    Ramp ramp;
};

/// Renders the timeline's left channel with host blocks cut by the cycle (sizes repeat), 44.1 kHz, the host's declared
/// maximum 8192, tempo 120 and playing (with the musical position unless the timeline says otherwise). A ramp is sent as the probe's BlockEdgeKnots host: a knot on the first and the
/// last sample of every block the ramp covers, plus its two ends.
std::vector<float> render(const Timeline& tl, const std::vector<int32>& cycle) {
    auto proc = std::make_unique<Gradus::Processor>();
    REQUIRE(proc->initialize(nullptr) == kResultOk);
    ProcessSetup setup{.processMode = kRealtime,
                       .symbolicSampleSize = kSample32,
                       .maxSamplesPerBlock = kMaxBlock,
                       .sampleRate = kRate};
    REQUIRE(proc->setupProcessing(setup) == kResultOk);
    REQUIRE(proc->setActive(static_cast<TBool>(true)) == kResultOk);

    std::vector<float> outL(static_cast<size_t>(kMaxBlock), 0.0f);
    std::vector<float> outR(static_cast<size_t>(kMaxBlock), 0.0f);
    float* channels[2] = {outL.data(), outR.data()};
    AudioBusBuffers outputBus{};
    outputBus.numChannels = 2;
    outputBus.channelBuffers32 = channels;

    Krate::Test::EventList inEvents;
    Krate::Test::EventList outEvents;
    Krate::TestSupport::BlockRateProbeDetail::Changes changes;

    ProcessContext ctx{};
    ctx.tempo = 120.0;
    ctx.sampleRate = kRate;
    ctx.timeSigNumerator = 4;
    ctx.timeSigDenominator = 4;

    ProcessData data{};
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numInputs = 0;
    data.inputs = nullptr;
    data.numOutputs = 1;
    data.outputs = &outputBus;
    data.inputParameterChanges = &changes;
    data.outputParameterChanges = nullptr;
    data.inputEvents = &inEvents;
    data.outputEvents = &outEvents;
    data.processContext = &ctx;

    // Key events in time order (a note-off before a note-on at the same sample).
    struct Ev {
        std::int64_t pos;
        bool on;
        int16 pitch;
        float velocity;
    };
    std::vector<Ev> evs;
    for (const auto& k : tl.keys) {
        evs.push_back({k.on, true, k.pitch, k.velocity});
        if (k.off < tl.length) evs.push_back({k.off, false, k.pitch, 0.0f});
    }
    std::stable_sort(evs.begin(), evs.end(), [](const Ev& a, const Ev& b) {
        return a.pos != b.pos ? a.pos < b.pos : (!a.on && b.on);
    });

    std::vector<float> result;
    result.reserve(static_cast<size_t>(tl.length));
    std::int64_t s = 0;
    size_t next = 0;
    size_t cyc = 0;
    while (s < tl.length) {
        const auto n = static_cast<int32>(std::min<std::int64_t>(cycle[cyc % cycle.size()], tl.length - s));
        ++cyc;
        const std::int64_t e = s + n - 1;

        ctx.state = ProcessContext::kPlaying | ProcessContext::kTempoValid | ProcessContext::kTimeSigValid |
                    (tl.musicalTime ? static_cast<Steinberg::uint32>(ProcessContext::kProjectTimeMusicValid) : 0u);
        ctx.projectTimeSamples = s;
        ctx.projectTimeMusic = static_cast<double>(s) / kRate * (ctx.tempo / 60.0);

        inEvents.clear();
        outEvents.clear();
        changes.clear();
        while (next < evs.size() && evs[next].pos <= e) {
            const auto off = static_cast<int32>(evs[next].pos - s);
            if (evs[next].on) inEvents.addNoteOn(evs[next].pitch, evs[next].velocity, off);
            else inEvents.addNoteOff(evs[next].pitch, off);
            ++next;
        }
        int32 qi = 0;
        int32 pi = 0;
        if (s == 0) {
            for (const auto& [id, value] : tl.setup) {
                changes.addParameterData(id, qi)->addPoint(0, value, pi);
            }
        }
        if (tl.hasRamp && tl.ramp.p1 >= s && tl.ramp.p0 <= e) {
            const auto& rp = tl.ramp;
            auto* q = changes.addParameterData(rp.id, qi);
            if (s > rp.p0) q->addPoint(0, rp.at(s), pi);
            if (rp.p0 >= s) q->addPoint(static_cast<int32>(rp.p0 - s), rp.from, pi);
            if (rp.p1 <= e) q->addPoint(static_cast<int32>(rp.p1 - s), rp.to, pi);
            else q->addPoint(n - 1, rp.at(e), pi);
        }

        std::fill(outL.begin(), outL.end(), 0.0f);
        std::fill(outR.begin(), outR.end(), 0.0f);
        data.numSamples = n;
        REQUIRE(proc->process(data) == kResultOk);
        result.insert(result.end(), outL.begin(), outL.begin() + n);
        s += n;
    }

    proc->setActive(static_cast<TBool>(false));
    proc->terminate();
    return result;
}

float peakOf(const std::vector<float>& x) {
    float p = 0.0f;
    for (const float v : x) p = std::max(p, std::fabs(v));
    return p;
}

/// The largest |a - b| and its sample.
std::pair<float, size_t> worstDiff(const std::vector<float>& a, const std::vector<float>& b) {
    float worst = 0.0f;
    size_t at = 0;
    for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
        const float d = std::fabs(a[i] - b[i]);
        if (d > worst) {
            worst = d;
            at = i;
        }
    }
    return {worst, at};
}

double rmsDb(const std::vector<float>& x, std::int64_t from, std::int64_t to) {
    double sum = 0.0;
    for (std::int64_t i = from; i < to; ++i) sum += static_cast<double>(x[static_cast<size_t>(i)]) * x[static_cast<size_t>(i)];
    const double rms = std::sqrt(sum / static_cast<double>(to - from));
    return rms > 1e-30 ? 20.0 * std::log10(rms) : -600.0;
}

float largestJump(const std::vector<float>& x, std::int64_t from, std::int64_t to) {
    float j = 0.0f;
    for (std::int64_t i = std::max<std::int64_t>(1, from); i < to; ++i) {
        j = std::max(j, std::fabs(x[static_cast<size_t>(i)] - x[static_cast<size_t>(i - 1)]));
    }
    return j;
}

void requireNull(const std::vector<float>& test, const std::vector<float>& ref, const char* label) {
    const float bar = 1e-4f * peakOf(ref);
    const auto [worst, at] = worstDiff(test, ref);
    INFO(label << ": max |a - b| = " << worst << " at sample " << at << ", bar " << bar << " (1e-4 x peak "
               << peakOf(ref) << ")");
    REQUIRE(peakOf(ref) > 0.01f);
    CHECK(worst <= bar);
}

}  // namespace

TEST_CASE("Gradus_AuditionShortNotesSoundAtEveryBlockSize", "[gradus][audition][block-rate]") {
    // One held key, Live mode, 1/32 at 120 BPM with a 50 % gate: 1378-sample notes, most of which start and end inside
    // one 8192-sample host block. BR-195: such a note rendered no sample before its note-off and was silent.
    Timeline tl;
    tl.length = samplesAt(2.0);
    tl.setup = {{Gradus::kArpSourceModeId, 0.0},
                {Gradus::kArpTempoSyncId, 1.0},
                {Gradus::kArpNoteValueId, listN(4, kNoteValueCount)},  // 1/32
                {Gradus::kArpGateLengthId, gateN(50.0)},
                {Gradus::kAuditionEnabledId, 1.0},
                {Gradus::kAuditionVolumeId, 0.7}};
    tl.keys = {{.on = 0, .off = tl.length + 1, .pitch = 60, .velocity = 0.8f}};

    const auto big = render(tl, {8192});
    const auto small = render(tl, {64});
    const double rmsBig = rmsDb(big, samplesAt(0.25), tl.length);
    const double rmsSmall = rmsDb(small, samplesAt(0.25), tl.length);
    INFO("RMS over 0.25-2.0 s: blocks of 8192 " << rmsBig << " dB, blocks of 64 " << rmsSmall << " dB");
    CHECK(std::fabs(rmsBig - rmsSmall) <= 0.5);
    requireNull(big, small, "8192 vs 64");
}

TEST_CASE("Gradus_AuditionGainFollowsVoicesNotBlocks", "[gradus][audition][block-rate]") {
    // The polyphony gain changes where a voice starts or ends, never where a host block starts (BR-197). Two
    // timelines: Chord mode with a second key added one step later (one voice, then two), and Up mode with a 150 % gate
    // over three keys (consecutive notes overlap, so voices start and end at different samples).
    const std::vector<int32> varying = {1, 7, 513, 64, 2048, 100, 3, 1000, 441, 8192, 17, 256};

    Timeline chord;
    chord.length = samplesAt(1.5);
    chord.setup = {{Gradus::kArpSourceModeId, 0.0},
                   {Gradus::kArpModeId, listN(kModeChord, kModeCount)},
                   {Gradus::kArpTempoSyncId, 1.0},
                   {Gradus::kArpNoteValueId, listN(7, kNoteValueCount)},  // 1/16: 5512.5 samples
                   {Gradus::kArpGateLengthId, gateN(50.0)},
                   {Gradus::kAuditionEnabledId, 1.0},
                   {Gradus::kAuditionWaveformId, 0.0},  // Sine
                   {Gradus::kAuditionDecayId, 1.0},     // the longest decay: the notes sustain
                   {Gradus::kAuditionVolumeId, 0.7}};
    chord.keys = {{.on = 0, .off = chord.length + 1, .pitch = 60, .velocity = 0.8f},
                  {.on = 5513, .off = chord.length + 1, .pitch = 64, .velocity = 0.7f}};

    Timeline overlap = chord;
    overlap.setup[1] = {Gradus::kArpModeId, listN(kModeUp, kModeCount)};
    overlap.setup[4] = {Gradus::kArpGateLengthId, gateN(150.0)};
    overlap.keys = {{.on = 0, .off = overlap.length + 1, .pitch = 60, .velocity = 0.8f},
                    {.on = 0, .off = overlap.length + 1, .pitch = 64, .velocity = 0.7f},
                    {.on = 0, .off = overlap.length + 1, .pitch = 67, .velocity = 0.9f}};

    for (const Timeline* tl : {&chord, &overlap}) {
        const char* name = tl == &chord ? "chord" : "overlap";
        INFO("timeline: " << name);
        const auto ref = render(*tl, {512});
        requireNull(render(*tl, {32}), ref, "32 vs 512");
        requireNull(render(*tl, {1000}), ref, "1000 vs 512");
        requireNull(render(*tl, varying), ref, "varying vs 512");
    }
}

TEST_CASE("Gradus_AuditionVolumeRampIsSmooth", "[gradus][audition][block-rate]") {
    // One sustained low note (4/1, gate 100 %: one 8 s note from the key, the arp free-running) and a host ramp of Audition Volume 0.7 -> 0.3 over
    // 2.3-2.6 s, as the probe's automation scenario sends it. The volume is the monitor's output gain on a 20 ms
    // smoother: no staircase of one step per delivery.
    Timeline tl;
    tl.length = samplesAt(3.0);
    tl.setup = {{Gradus::kArpSourceModeId, 0.0},
                {Gradus::kArpTempoSyncId, 1.0},
                {Gradus::kArpNoteValueId, listN(28, kNoteValueCount)},  // 4/1
                {Gradus::kArpGateLengthId, gateN(100.0)},
                {Gradus::kAuditionEnabledId, 1.0},
                {Gradus::kAuditionWaveformId, 0.0},  // Sine
                {Gradus::kAuditionVolumeId, 0.7}};
    tl.keys = {{.on = 1000, .off = tl.length + 1, .pitch = 36, .velocity = 0.8f}};
    tl.musicalTime = false;
    tl.hasRamp = true;
    tl.ramp = {.id = Gradus::kAuditionVolumeId, .p0 = samplesAt(2.3), .p1 = samplesAt(2.6), .from = 0.7, .to = 0.3};

    const auto ref = render(tl, {512});
    const auto fine = render(tl, {32});
    requireNull(fine, ref, "32 vs 512");

    for (const auto* x : {&ref, &fine}) {
        const float steady = largestJump(*x, samplesAt(1.0), tl.ramp.p0);
        const float during = largestJump(*x, tl.ramp.p0, tl.ramp.p1 + samplesAt(0.1));
        INFO((x == &ref ? "blocks of 512" : "blocks of 32") << ": largest sample-to-sample jump before the ramp "
                                                            << steady << ", during it " << during);
        REQUIRE(steady > 0.0f);
        CHECK(during <= steady * 1.05f);
    }
}

}} // namespace KRATE_UNITY_ID
