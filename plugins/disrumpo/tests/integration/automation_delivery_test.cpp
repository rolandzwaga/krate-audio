// ==============================================================================
// Processor: host automation is delivered by the shared BlockAutomation rules (block-rate audit T3.29, BR-018)
// ==============================================================================
// BR-018: every queue was read last-point-only and applied before sample 0 of the host block; a node's Drive and
// Tone reached DistortionAdapter::setCommonParams unsmoothed (a host ramp became a step every block), and a band-count
// change started its dip where the host block began, not at the point's offset.
//
// Since T3.29 Disrumpo's Processor delivers through the shared HostBlockSlicer (plugins/shared/src/processor/
// block_slicer.h) with real policies: IDs with stepCount > 0 are Discrete (delivered at their offset), the rest
// Continuous (delivered at the ticks of the modulation cell, 64 samples at 44.1 kHz, ruling R1 (a)); a node's drive
// and tone run through 5 ms OnePoleSmoothers in the adapter (ruling R3); the end of a band-count dip is a cut of the
// slicer; a value still waiting for its tick is in getState and is dropped by a later setState (design 2.3).
//
// The cell is ControlClock::referenceTime(Processor::kModCellSamplesAtReference, fs) (design 2.9); no case hard-codes
// it. The processor is heap-allocated: it holds every band's DSP, and a stack instance risks a stack overflow.

#include "controller/controller.h"
#include "dsp/distortion_types.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "state/component_state.h"
#include "state_codec.h"

#include <krate/dsp/core/control_clock.h>
#include <krate/dsp/core/db_utils.h>

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/hosting/processdata.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <numbers>
#include <string>
#include <thread>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Steinberg::Vst::ParamID;

namespace {

constexpr double kRate = 48000.0;

/// One automation point at an absolute sample position.
struct AbsPoint {
    ParamID id;
    std::int64_t at;
    double value;
};

/// The input both channels carry, as a function of the absolute sample.
using Signal = std::function<double(std::int64_t)>;

/// A processor at 48 kHz and a fixed host block size; points are given in absolute samples and sent in the call that
/// holds them, at their offset.
class Rig {
public:
    Rig(Steinberg::int32 block, Signal signal)
        : block_(block), signal_(std::move(signal)), proc_(Steinberg::owned(new Disrumpo::Processor())) {
        REQUIRE(proc_->initialize(nullptr) == Steinberg::kResultOk);
        Steinberg::Vst::ProcessSetup setup{.processMode = Steinberg::Vst::kRealtime,
                                           .symbolicSampleSize = Steinberg::Vst::kSample32,
                                           .maxSamplesPerBlock = std::max<Steinberg::int32>(block, 512),
                                           .sampleRate = kRate};
        REQUIRE(proc_->setupProcessing(setup) == Steinberg::kResultOk);
        REQUIRE(proc_->setActive(true) == Steinberg::kResultOk);
        REQUIRE(data_.prepare(*proc_, std::max<Steinberg::int32>(block, 512), Steinberg::Vst::kSample32));
        data_.inputParameterChanges = &input_;
    }

    ~Rig() {
        data_.unprepare();
        proc_->setActive(static_cast<Steinberg::TBool>(false));
        proc_->terminate();
    }

    Rig(const Rig&) = delete;
    Rig& operator=(const Rig&) = delete;
    Rig(Rig&&) = delete;
    Rig& operator=(Rig&&) = delete;

    [[nodiscard]] Disrumpo::Processor& processor() { return *proc_; }
    [[nodiscard]] std::int64_t position() const { return pos_; }

    /// One call of @p n samples; points in [pos, pos + max(n, 1)) are sent at their offsets. Output (left) appended.
    void callN(Steinberg::int32 n, const std::vector<AbsPoint>& points, std::vector<float>& out) {
        for (const AbsPoint& p : points) {
            if (p.at >= pos_ && p.at < pos_ + std::max<std::int64_t>(n, 1)) {
                Steinberg::int32 index = 0;
                if (auto* q = input_.addParameterData(p.id, index)) {
                    Steinberg::int32 pointIndex = 0;
                    q->addPoint(static_cast<Steinberg::int32>(p.at - pos_), p.value, pointIndex);
                }
            }
        }
        data_.numSamples = n;
        for (Steinberg::int32 i = 0; i < n; ++i) {
            const auto x = static_cast<float>(signal_(pos_ + i));
            data_.inputs[0].channelBuffers32[0][i] = x;
            data_.inputs[0].channelBuffers32[1][i] = x;
        }
        REQUIRE(proc_->process(data_) == Steinberg::kResultOk);
        input_.clearQueue();
        for (Steinberg::int32 i = 0; i < n; ++i) {
            out.push_back(data_.outputs[0].channelBuffers32[0][i]);
        }
        pos_ += n;
    }

    /// Calls of the rig's block size until exactly @p total samples were rendered (the last call is shorter).
    std::vector<float> renderTo(std::int64_t total, const std::vector<AbsPoint>& points) {
        std::vector<float> out;
        while (pos_ < total) {
            callN(static_cast<Steinberg::int32>(std::min<std::int64_t>(block_, total - pos_)), points, out);
        }
        return out;
    }

private:
    Steinberg::int32 block_;
    Signal signal_;
    Steinberg::IPtr<Disrumpo::Processor> proc_;
    Steinberg::Vst::HostProcessData data_;
    Steinberg::Vst::ParameterChanges input_{16};
    std::int64_t pos_ = 0;
};

/// The processor's component state, read back through the one reader of the format. No Catch2 assertion: it also
/// runs on a second thread; false when the save or the read failed.
bool tryStateOf(Disrumpo::Processor& proc, Disrumpo::ComponentState& s) {
    Steinberg::MemoryStream stream;
    if (proc.getState(&stream) != Steinberg::kResultOk) {
        return false;
    }
    stream.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    Disrumpo::ComponentStateTrailer trailer;
    return Disrumpo::readComponentState(&stream, s, trailer) == Disrumpo::ComponentStateRead::Complete;
}

Disrumpo::ComponentState stateOf(Disrumpo::Processor& proc) {
    Disrumpo::ComponentState s;
    REQUIRE(tryStateOf(proc, s));
    return s;
}

double maxJumpOf(const std::vector<float>& x, std::size_t from, std::size_t to) {
    double jump = 0.0;
    for (std::size_t i = from + 1; i < to; ++i) {
        jump = std::max(jump, std::abs(static_cast<double>(x[i]) - static_cast<double>(x[i - 1])));
    }
    return jump;
}

double rmsOf(const std::vector<float>& x, std::size_t from, std::size_t n) {
    double sum = 0.0;
    for (std::size_t i = from; i < from + n; ++i) {
        sum += static_cast<double>(x[i]) * static_cast<double>(x[i]);
    }
    return std::sqrt(sum / static_cast<double>(n));
}

std::size_t cellAt48k() {
    return Krate::DSP::ControlClock::referenceTime(Disrumpo::Processor::kModCellSamplesAtReference, kRate);
}

/// A step on a Continuous ID the way a host sends one: the held value one sample earlier, then the new value.
void addStep(std::vector<AbsPoint>& points, ParamID id, std::int64_t at, double from, double to) {
    points.push_back({id, at - 1, from});
    points.push_back({id, at, to});
}

constexpr std::int64_t kStepBlock = 512;

/// A step placed 137 samples into a block of 512, and where it can land: the block start (a reader that applies the
/// last point of a queue to its whole block) or the first cell tick at or after it (a Continuous delivery).
struct StepAt {
    std::int64_t blockStart = 0;
    std::int64_t step = 0;
    std::int64_t tick = 0;
};

/// Candidate block starts for a step: kStepCandidates of them from `from` (512 is 75.6 samples of phase of 220 Hz
/// at 48 kHz on, so they cover the cycle).
constexpr std::int64_t kStepCandidates = 40;

/// The block start t of the candidates where |b[t] - a[t - 1]| is largest: where going from render a (old value) to
/// render b (new value) moves the output most within one sample, so a step applied there unsmoothed is the clearest
/// red. The step sits 137 samples into that block.
StepAt stepWhereRendersDiffer(const std::vector<float>& a, const std::vector<float>& b, std::int64_t from) {
    const auto cell = static_cast<std::int64_t>(cellAt48k());
    StepAt at;
    double bestDiff = -1.0;
    const std::int64_t first = (from + kStepBlock - 1) / kStepBlock * kStepBlock;
    for (std::int64_t t = first; t < first + kStepCandidates * kStepBlock; t += kStepBlock) {
        const auto i = static_cast<std::size_t>(t);
        const double d = std::abs(static_cast<double>(b[i]) - static_cast<double>(a[i - 1]));
        if (d > bestDiff) {
            bestDiff = d;
            at.blockStart = t;
        }
    }
    at.step = at.blockStart + 137;
    at.tick = (at.step + cell - 1) / cell * cell;
    return at;
}

constexpr double kMinus18dBFS = 0.12589254117941673;  // 10^(-18/20)

double sine220(std::int64_t n) {
    return kMinus18dBFS * std::sin(2.0 * std::numbers::pi * 220.0 * static_cast<double>(n) / kRate);
}

double normTone(double hz) { return (hz - 200.0) / 7800.0; }

/// One band, its first node only, the given type, Oversample Max 1x (no latency: a change lands at its tick).
std::vector<AbsPoint> oneBandSetup(Disrumpo::DistortionType type, double drive, double toneHz) {
    using namespace Disrumpo;
    const auto typeNorm = static_cast<double>(static_cast<int>(type)) / 25.0;
    return {
        {kOversampleMaxId, 0, 0.0},
        {kBandCountId, 0, 0.0},
        {makeBandParamId(0, BandParamType::kBandActiveNodes), 0, 0.0},
        {makeNodeParamId(0, 0, NodeParamType::kNodeType), 0, typeNorm},
        {makeNodeParamId(0, 0, NodeParamType::kNodeMix), 0, 1.0},
        {makeNodeParamId(0, 0, NodeParamType::kNodeDrive), 0, drive / 10.0},
        {makeNodeParamId(0, 0, NodeParamType::kNodeTone), 0, normTone(toneHz)},
        {kGlobalMixId, 0, 1.0},
    };
}

struct StepCheck {
    double steady = 0.0;  ///< the larger of the largest jumps of the steady signal before and after the step
    double event = 0.0;   ///< the largest jump from the step's block start to 5 ms after its delivery tick
};

StepCheck checkStep(const std::vector<float>& out, const StepAt& at) {
    constexpr std::size_t kWindow = 2400;  // 11 whole cycles of 220 Hz at 48 kHz
    constexpr std::size_t kSettle = 1440;  // 30 ms
    const auto fiveMs = static_cast<std::size_t>(0.005 * kRate);
    const auto b = static_cast<std::size_t>(at.blockStart);
    const auto t = static_cast<std::size_t>(at.tick);
    StepCheck c;
    c.steady = std::max(maxJumpOf(out, b - kWindow, b), maxJumpOf(out, t + kSettle, t + kSettle + kWindow));
    c.event = maxJumpOf(out, b - 1, t + fiveMs);
    return c;
}

}  // namespace

TEST_CASE("Disrumpo_PolicyFollowsStepCount", "[disrumpo][block-rate][automation]") {
    // Discrete for every ID the controller registers with stepCount > 0, Continuous for the rest (design 2.3).
    Steinberg::Vst::HostApplication host;
    auto controller = Steinberg::owned(new Disrumpo::Controller());
    REQUIRE(controller->initialize(&host) == Steinberg::kResultOk);
    int discrete = 0;
    int continuous = 0;
    for (Steinberg::int32 i = 0; i < controller->getParameterCount(); ++i) {
        Steinberg::Vst::ParameterInfo info{};
        REQUIRE(controller->getParameterInfo(i, info) == Steinberg::kResultOk);
        const auto policy = Disrumpo::Processor::policyOf(info.id);
        INFO("parameter 0x" << std::hex << info.id << std::dec << ", stepCount " << info.stepCount);
        if (info.stepCount > 0) {
            CHECK(policy == Krate::Plugins::AutomationPolicy::Discrete);
            ++discrete;
        } else {
            CHECK(policy == Krate::Plugins::AutomationPolicy::Continuous);
            ++continuous;
        }
    }
    std::printf("Discrete %d, Continuous %d\n", discrete, continuous);
    CHECK(discrete > 0);
    CHECK(continuous > 0);
    controller->terminate();
}

TEST_CASE("Disrumpo_NodeDriveAndToneStepsAreSmoothed", "[disrumpo][block-rate][automation]") {
    // One band, Hard Clip at 1x, a 220 Hz sine at -18 dBFS, blocks of 512 at 48 kHz. A Drive step 2 -> 8 (at Tone
    // 6 kHz: a 1 kHz tone filter rounds a drive step by itself), then Tone to 1 kHz (settling, not measured), then a
    // Tone step 1 kHz -> 6 kHz at Drive 8. Each step is sent 137 samples into the block whose start it moves the
    // output most at, and delivered at the next cell tick. The largest jump from that block start to 5 ms after the
    // tick stays below 1.1 x the largest jump of the steady signal around it, and 30 ms after the Drive tick the
    // level is the steady Drive 8 level. Before the smoothers only the Tone half failed (x1.79): at Hard Clip the
    // output clips near 0.069 at Drive 8, so an unsmoothed 2 -> 8 step jumps no more than the clipped sine's own
    // slope (x0.998); the Drive half guards the smoothed path and the level after it.
    using namespace Disrumpo;
    constexpr Steinberg::int32 kBlock = 512;
    const ParamID driveId = makeNodeParamId(0, 0, NodeParamType::kNodeDrive);
    const ParamID toneId = makeNodeParamId(0, 0, NodeParamType::kNodeTone);
    constexpr std::int64_t kTotal = 70000;
    const auto render = [](const std::vector<AbsPoint>& points) {
        Rig rig(kBlock, sine220);
        return rig.renderTo(kTotal, points);
    };

    // The Drive step: where Drive 8 moves the output most from Drive 2 (tone 6 kHz)
    const auto drive2 = render(oneBandSetup(DistortionType::HardClip, 2.0, 6000.0));
    const auto drive8 = render(oneBandSetup(DistortionType::HardClip, 8.0, 6000.0));
    const StepAt driveAt = stepWhereRendersDiffer(drive2, drive8, 9600);
    const std::int64_t toneDown = driveAt.tick + 4800;  // tone to 1 kHz, 100 ms after the drive tick (not measured)

    auto schedule = oneBandSetup(DistortionType::HardClip, 2.0, 6000.0);
    addStep(schedule, driveId, driveAt.step, 0.2, 0.8);
    const auto toneStays = render(schedule);
    addStep(schedule, toneId, toneDown, normTone(6000.0), normTone(1000.0));
    const auto toneAt1k = render(schedule);
    // The Tone step: where 6 kHz moves the output most from 1 kHz (drive 8)
    const StepAt toneAt = stepWhereRendersDiffer(toneAt1k, toneStays, toneDown + 4800);
    addStep(schedule, toneId, toneAt.step, normTone(1000.0), normTone(6000.0));
    const auto out = render(schedule);

    const StepCheck drive = checkStep(out, driveAt);
    const StepCheck tone = checkStep(out, toneAt);
    std::printf("Drive step at %lld (block %lld, tick %lld): largest jump %.6f, steady %.6f (x%.3f)\n",
                static_cast<long long>(driveAt.step), static_cast<long long>(driveAt.blockStart),
                static_cast<long long>(driveAt.tick), drive.event, drive.steady, drive.event / drive.steady);
    std::printf("Tone step at %lld (block %lld, tick %lld): largest jump %.6f, steady %.6f (x%.3f)\n",
                static_cast<long long>(toneAt.step), static_cast<long long>(toneAt.blockStart),
                static_cast<long long>(toneAt.tick), tone.event, tone.steady, tone.event / tone.steady);
    REQUIRE(drive.steady > 1e-3);
    REQUIRE(tone.steady > 1e-3);
    CHECK(drive.event < 1.1 * drive.steady);
    CHECK(tone.event < 1.1 * tone.steady);

    // The new drive is reached: 30 ms after the Drive tick the level is the level of Drive 8 held from the start
    auto steadySchedule = oneBandSetup(DistortionType::HardClip, 8.0, 6000.0);
    addStep(steadySchedule, toneId, toneDown, normTone(6000.0), normTone(1000.0));
    const auto steady8 = render(steadySchedule);
    const auto from = static_cast<std::size_t>(driveAt.tick) + 1440;
    const double level = rmsOf(out, from, 2400);
    const double steadyLevel = rmsOf(steady8, from, 2400);
    std::printf("level 30 ms after the Drive tick %.6f, Drive 8 held %.6f\n", level, steadyLevel);
    REQUIRE(steadyLevel > 1e-3);
    CHECK(std::abs(level / steadyLevel - 1.0) <= 0.01);
}

TEST_CASE("Disrumpo_BandCountStepStartsDipAtItsOffset", "[disrumpo][block-rate][automation]") {
    // Band count 4 -> 2 at sample 3137 (inside a block of every size here): the dip starts at the point's offset and
    // the topology switches at the dip's end (a cut of the slicer), so the renders at blocks of 64, 512 and 4097 null.
    constexpr std::int64_t kSwitch = 3000 + 137;
    constexpr std::int64_t kTotal = 8192;
    const Signal twoTone = [](std::int64_t n) {
        const double t = static_cast<double>(n) / kRate;
        return 0.3 * std::sin(2.0 * std::numbers::pi * 220.0 * t) + 0.2 * std::sin(2.0 * std::numbers::pi * 1370.0 * t);
    };
    const std::vector<AbsPoint> points{
        {Disrumpo::kBandCountId, 0, 1.0},
        {Disrumpo::kBandCountId, kSwitch, 1.0 / 3.0},
    };
    constexpr std::array<Steinberg::int32, 3> blocks{512, 64, 4097};
    std::vector<std::vector<float>> renders;
    for (const Steinberg::int32 block : blocks) {
        Rig rig(block, twoTone);
        renders.push_back(rig.renderTo(kTotal, points));
    }
    double peak = 0.0;
    for (const float v : renders[0]) {
        peak = std::max(peak, std::abs(static_cast<double>(v)));
    }
    REQUIRE(peak > 1e-3);
    for (std::size_t r = 1; r < renders.size(); ++r) {
        double diff = 0.0;
        std::size_t at = 0;
        for (std::size_t i = 0; i < renders[0].size(); ++i) {
            const double d = std::abs(static_cast<double>(renders[r][i]) - static_cast<double>(renders[0][i]));
            if (d > diff) {
                diff = d;
                at = i;
            }
        }
        std::printf("blocks of %d vs 512: largest difference %.3g at sample %zu (peak %.4f)\n", blocks[r], diff, at,
                    peak);
        INFO("blocks of " << blocks[r] << " vs 512, first-largest difference at sample " << at);
        CHECK(diff <= 1e-4 * peak);
    }
}

TEST_CASE("Disrumpo_PendingValueIsInGetState", "[disrumpo][block-rate][automation][state][threading]") {
    // THREADING, deterministic interleaving: the test thread runs process(); a second std::thread is the message
    // thread, joined before the next process() call. A call that starts at a cell tick and ends before the next one
    // holds an Output Gain point after the tick: the value is still pending when the call ends.
    const auto cell = static_cast<std::int64_t>(cellAt48k());
    const auto half = static_cast<Steinberg::int32>(cell / 2);
    REQUIRE(half > 5);

    Rig rig(512, sine220);
    Disrumpo::Processor& proc = rig.processor();
    std::vector<float> out;
    rig.callN(static_cast<Steinberg::int32>(cell), {}, out);  // [0, cell): the next call starts at the tick `cell`
    std::string older;
    {
        Steinberg::MemoryStream stream;
        REQUIRE(proc.getState(&stream) == Steinberg::kResultOk);
        older.assign(stream.getData(), static_cast<std::size_t>(stream.getSize()));
    }
    const float olderGain = stateOf(proc).outputGain;
    const double point = olderGain > 0.5f ? 0.2 : 0.8;
    rig.callN(half, {{Disrumpo::kOutputGainId, rig.position() + 5, point}}, out);  // ends before the tick 2 x cell

    Disrumpo::ComponentState pending;
    bool savedOk = false;
    std::thread([&proc, &pending, &savedOk]() { savedOk = tryStateOf(proc, pending); }).join();
    REQUIRE(savedOk);
    INFO("Output Gain before " << olderGain << ", point " << point << ", saved while pending " << pending.outputGain);
    CHECK(pending.outputGain == static_cast<float>(point));

    // A state loaded after the point wins over it: the pending value is not saved and never delivered.
    Disrumpo::ComponentState afterLoad;
    bool loadedOk = false;
    std::thread([&proc, &older, &afterLoad, &loadedOk]() {
        Steinberg::MemoryStream stream(const_cast<char*>(older.data()), static_cast<Steinberg::TSize>(older.size()));
        loadedOk = proc.setState(&stream) == Steinberg::kResultOk && tryStateOf(proc, afterLoad);
    }).join();
    REQUIRE(loadedOk);
    CHECK(afterLoad.outputGain == olderGain);
    rig.callN(static_cast<Steinberg::int32>(cell), {}, out);  // holds the tick where the point would have been delivered
    REQUIRE(rig.position() > 2 * cell);
    CHECK(stateOf(proc).outputGain == olderGain);
}

TEST_CASE("Disrumpo_PendingValueReadWhileDelivering", "[disrumpo][block-rate][automation][state][threading][tsan]") {
    // Stress (the TSan lane): a second thread saves the state in a loop while the audio thread delivers an Output
    // Gain ramp through the cell. Every saved Output Gain is a value in [0, 1] (the start value or one the ramp held),
    // never a torn value.
    constexpr Steinberg::int32 kBlock = 64;
    constexpr int kCalls = 600;
    Rig rig(kBlock, sine220);
    Disrumpo::Processor& proc = rig.processor();

    std::atomic<bool> done{false};
    std::atomic<int> saves{0};
    std::atomic<int> outOfRange{0};
    std::thread saver([&]() {
        while (!done.load(std::memory_order_acquire)) {
            Disrumpo::ComponentState s;
            if (!tryStateOf(proc, s) || !Krate::DSP::detail::isFinite(s.outputGain) || s.outputGain < 0.0f ||
                s.outputGain > 1.0f) {
                outOfRange.fetch_add(1);
            }
            saves.fetch_add(1);
        }
    });
    std::vector<float> out;
    for (int c = 0; c < kCalls; ++c) {
        const double v = 0.5 + 0.5 * std::sin(static_cast<double>(c) * 0.05);
        rig.callN(kBlock, {{Disrumpo::kOutputGainId, rig.position() + 17, v}}, out);
        out.clear();
    }
    done.store(true, std::memory_order_release);
    saver.join();
    std::printf("%d saves while delivering\n", saves.load());
    CHECK(saves.load() > 0);
    CHECK(outOfRange.load() == 0);
}

TEST_CASE("Disrumpo_ThdnAtDrive5Probe", "[.][disrumpo][block-rate][thdn]") {
    // Measurement for the REFERENCE-SOUND flag (fix-plan "Flags"): THD+N against the dry signal, a 1 kHz sine at
    // -18 dBFS through one band at Drive 5 (Hard Clip, Fuzz), 48 kHz, blocks of 512. Prints; asserts nothing beyond
    // the render being finite.
    using namespace Disrumpo;
    const Signal sine1k = [](std::int64_t n) {
        return kMinus18dBFS * std::sin(2.0 * std::numbers::pi * 1000.0 * static_cast<double>(n) / kRate);
    };
    const auto thdnDb = [](const std::vector<float>& y, std::size_t from, std::size_t n) {
        double ss = 0.0;
        double sc = 0.0;
        double mean = 0.0;
        for (std::size_t i = from; i < from + n; ++i) {
            const double w = 2.0 * std::numbers::pi * 1000.0 * static_cast<double>(i) / kRate;
            ss += y[i] * std::sin(w);
            sc += y[i] * std::cos(w);
            mean += y[i];
        }
        const double a = 2.0 * ss / static_cast<double>(n);
        const double b = 2.0 * sc / static_cast<double>(n);
        mean /= static_cast<double>(n);
        double res = 0.0;
        for (std::size_t i = from; i < from + n; ++i) {
            const double w = 2.0 * std::numbers::pi * 1000.0 * static_cast<double>(i) / kRate;
            const double r = y[i] - mean - a * std::sin(w) - b * std::cos(w);
            res += r * r;
        }
        const double fund = (a * a + b * b) / 2.0;
        return 10.0 * std::log10(std::max(res / static_cast<double>(n), 1e-30) / std::max(fund, 1e-30));
    };
    constexpr std::size_t kFrom = 24000;
    constexpr std::size_t kLen = 9600;  // 200 whole cycles
    std::vector<float> dry(kFrom + kLen);
    for (std::size_t i = 0; i < dry.size(); ++i) {
        dry[i] = static_cast<float>(sine1k(static_cast<std::int64_t>(i)));
    }
    const double dryDb = thdnDb(dry, kFrom, kLen);
    for (const auto type : {DistortionType::HardClip, DistortionType::Fuzz}) {
        std::vector<AbsPoint> points{
            {kBandCountId, 0, 0.0},
            {makeBandParamId(0, BandParamType::kBandActiveNodes), 0, 0.0},
            {makeNodeParamId(0, 0, NodeParamType::kNodeType), 0, static_cast<double>(static_cast<int>(type)) / 25.0},
            {makeNodeParamId(0, 0, NodeParamType::kNodeDrive), 0, 0.5},
        };
        Rig rig(512, sine1k);
        const auto out = rig.renderTo(static_cast<std::int64_t>(kFrom + kLen), points);
        const double db = thdnDb(out, kFrom, kLen);
        std::printf("THDN %s drive 5: %.3f dB (dry %.3f dB, vs dry %+.3f dB)\n",
                    type == DistortionType::HardClip ? "HardClip" : "Fuzz", db, dryDb, db - dryDb);
        CHECK(Krate::DSP::detail::isFinite(static_cast<float>(db)));
    }
}

}} // namespace KRATE_UNITY_ID
