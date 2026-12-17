// ==============================================================================
// Processor: host automation is delivered by the shared BlockAutomation rules (block-rate audit T3.26)
// ==============================================================================
// BR-002: the output gain was the last point of its queue, applied to the whole host block with no smoother: a hard
// step at every block boundary under automation. BR-003: every queue was read last-point-only at the block start, so
// a mode switch started its 50 ms crossfade where the host block began, not at the point's offset.
//
// Since T3.26 Iterum's Processor delivers through the shared HostBlockSlicer (plugins/shared/src/processor/
// block_slicer.h) with real policies: IDs with stepCount > 0 are Discrete (delivered at their offset), the rest
// Continuous (delivered at the ticks of the 512-samples-at-44.1-kHz reference cell, ruling R1 (a)); the output gain
// runs through a 20 ms OnePoleSmoother (ruling R3); a value still waiting for its tick is in getState and is dropped
// by a later setState (design 2.3).
//
// The reference cell is ControlClock::referenceTime(512, fs) (design 2.9); no case hard-codes it.
// The processor is heap-allocated: it holds every mode's DSP, and a stack instance risks a stack overflow.

#include "controller/controller.h"
#include "delay_mode.h"
#include "parameters/component_state.h"
#include "parameters/digital_params.h"
#include "plugin_ids.h"
#include "processor/processor.h"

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
using Steinberg::Vst::ParamValue;

namespace {

double modeNormalized(Iterum::DelayMode mode) {
    return static_cast<double>(static_cast<int>(mode)) / 9.0;
}

/// One automation point at an absolute sample position.
struct AbsPoint {
    ParamID id;
    std::int64_t at;
    double value;
};

/// A processor at a rate and a fixed host block size, fed a deterministic stereo signal; points are given in
/// absolute samples and sent in the call that holds them, at their offset.
class Rig {
public:
    Rig(double sampleRate, Steinberg::int32 block) : rate_(sampleRate), block_(block),
                                                     proc_(Steinberg::owned(new Iterum::Processor())) {
        REQUIRE(proc_->initialize(nullptr) == Steinberg::kResultOk);
        Steinberg::Vst::ProcessSetup setup{.processMode = Steinberg::Vst::kRealtime,
                                           .symbolicSampleSize = Steinberg::Vst::kSample32,
                                           .maxSamplesPerBlock = std::max<Steinberg::int32>(block, 512),
                                           .sampleRate = sampleRate};
        REQUIRE(proc_->setupProcessing(setup) == Steinberg::kResultOk);
        REQUIRE(proc_->setActive(true) == Steinberg::kResultOk);
        REQUIRE(data_.prepare(*proc_, block, Steinberg::Vst::kSample32));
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

    [[nodiscard]] Iterum::Processor& processor() { return *proc_; }
    [[nodiscard]] std::int64_t position() const { return pos_; }

    /// The input: a 440 Hz sine (amplitude 0.5) on both channels, or, with pureTone = false, a two-tone mix.
    bool pureTone = true;

    /// One call of the rig's block size; points in [pos, pos + block) are sent at their offsets. Output appended.
    void call(const std::vector<AbsPoint>& points, std::vector<float>& outL, std::vector<float>& outR) {
        callN(block_, points, outL, outR);
    }

    void callN(Steinberg::int32 n, const std::vector<AbsPoint>& points, std::vector<float>& outL,
               std::vector<float>& outR) {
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
            const double t = static_cast<double>(pos_ + i) / rate_;
            double x = 0.5 * std::sin(2.0 * std::numbers::pi * 440.0 * t);
            if (!pureTone) {
                x = 0.3 * std::sin(2.0 * std::numbers::pi * 220.0 * t) +
                    0.2 * std::sin(2.0 * std::numbers::pi * 1370.0 * t);
            }
            data_.inputs[0].channelBuffers32[0][i] = static_cast<float>(x);
            data_.inputs[0].channelBuffers32[1][i] = static_cast<float>(x);
        }
        REQUIRE(proc_->process(data_) == Steinberg::kResultOk);
        input_.clearQueue();
        for (Steinberg::int32 i = 0; i < n; ++i) {
            outL.push_back(data_.outputs[0].channelBuffers32[0][i]);
            outR.push_back(data_.outputs[0].channelBuffers32[1][i]);
        }
        pos_ += n;
    }

    /// Calls until at least @p total samples were rendered.
    void renderTo(std::int64_t total, const std::vector<AbsPoint>& points, std::vector<float>& outL,
                  std::vector<float>& outR) {
        while (pos_ < total) {
            call(points, outL, outR);
        }
    }

private:
    double rate_;
    Steinberg::int32 block_;
    Steinberg::IPtr<Iterum::Processor> proc_;
    Steinberg::Vst::HostProcessData data_;
    Steinberg::Vst::ParameterChanges input_{16};
    std::int64_t pos_ = 0;
};

/// The processor's component state, read back through the one reader of the format. No Catch2 assertion: it also
/// runs on a second thread; false when the save or the read failed.
bool tryStateOf(Iterum::Processor& proc, Iterum::ComponentState& s) {
    Steinberg::MemoryStream stream;
    if (proc.getState(&stream) != Steinberg::kResultOk) {
        return false;
    }
    stream.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    return Iterum::readComponentState(&stream, s) == Steinberg::kResultTrue;
}

Iterum::ComponentState stateOf(Iterum::Processor& proc) {
    Iterum::ComponentState s;
    REQUIRE(tryStateOf(proc, s));
    return s;
}

/// The Digital Mix a normalized value stores (the parameter's own taper).
float digitalMixOf(double normalized) {
    Iterum::DigitalParams p;
    Iterum::handleDigitalParamChange(p, Iterum::kDigitalMixId, normalized);
    return p.mix.load(std::memory_order_relaxed);
}

double rmsOf(const std::vector<float>& x, std::size_t from, std::size_t n) {
    double sum = 0.0;
    for (std::size_t i = from; i < from + n; ++i) {
        sum += static_cast<double>(x[i]) * static_cast<double>(x[i]);
    }
    return std::sqrt(sum / static_cast<double>(n));
}

double maxJumpOf(const std::vector<float>& x, std::size_t from, std::size_t to) {
    double jump = 0.0;
    for (std::size_t i = from + 1; i < to; ++i) {
        jump = std::max(jump, std::abs(static_cast<double>(x[i]) - static_cast<double>(x[i - 1])));
    }
    return jump;
}

}  // namespace

TEST_CASE("Iterum_PolicyFollowsStepCount", "[iterum][block-rate][automation]") {
    // Discrete for every ID the controller registers with stepCount > 0, Continuous for the rest (design 2.3).
    Steinberg::Vst::HostApplication host;
    auto controller = Steinberg::owned(new Iterum::Controller());
    REQUIRE(controller->initialize(&host) == Steinberg::kResultOk);
    auto proc = Steinberg::owned(new Iterum::Processor());
    int discrete = 0;
    int continuous = 0;
    for (Steinberg::int32 i = 0; i < controller->getParameterCount(); ++i) {
        Steinberg::Vst::ParameterInfo info{};
        REQUIRE(controller->getParameterInfo(i, info) == Steinberg::kResultOk);
        const auto policy = proc->policyOf(info.id);
        INFO("parameter " << info.id << ", stepCount " << info.stepCount);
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

TEST_CASE("Iterum_OutputGainStepIsSmoothed", "[iterum][block-rate][automation]") {
    // Digital, Mix 0 (the dry tone only), a 440 Hz tone; Output Gain 1.0 -> 0.2 (normalized 0.5 -> 0.1) as a step
    // sent the way a host sends one (the held value one sample earlier, then the new value) inside a block.
    constexpr double kRate = 48000.0;
    constexpr Steinberg::int32 kBlock = 512;
    constexpr std::int64_t kStep = 20 * kBlock + 200;
    constexpr std::size_t kWindow = 2400;  // 22 whole cycles of 440 Hz at 48 kHz
    const auto after200ms = static_cast<std::size_t>(kStep) + static_cast<std::size_t>(0.2 * kRate);

    Rig rig(kRate, kBlock);
    const std::vector<AbsPoint> points{
        {Iterum::kModeId, 0, modeNormalized(Iterum::DelayMode::Digital)},
        {Iterum::kDigitalMixId, 0, 0.0},
        {Iterum::kGainId, 0, 0.5},
        {Iterum::kGainId, kStep - 1, 0.5},
        {Iterum::kGainId, kStep, 0.1},
    };
    std::vector<float> outL;
    std::vector<float> outR;
    rig.renderTo(static_cast<std::int64_t>(after200ms + kWindow), points, outL, outR);

    // The steady tone: the window that ends where the block holding the step starts (the unsmoothed gain stepped at
    // that block start). The step's effect: everything from that block start on.
    const auto blockStart = static_cast<std::size_t>(kStep - kStep % kBlock);
    const double steadyJump = std::max(maxJumpOf(outL, blockStart - kWindow, blockStart),
                                       maxJumpOf(outR, blockStart - kWindow, blockStart));
    const double stepJump = std::max(maxJumpOf(outL, blockStart - 1, outL.size()),
                                     maxJumpOf(outR, blockStart - 1, outR.size()));
    const double before = rmsOf(outL, blockStart - kWindow, kWindow);
    const double settled = rmsOf(outL, after200ms, kWindow);
    const double ratio = before > 0.0 ? settled / before : 0.0;
    std::printf("steady jump %.6f, largest jump after the step %.6f (x%.4f); gain after 200 ms %.6f\n", steadyJump,
                stepJump, steadyJump > 0.0 ? stepJump / steadyJump : 0.0, ratio);
    REQUIRE(steadyJump > 1e-3);
    CHECK(stepJump < 1.05 * steadyJump);
    CHECK(std::abs(ratio - 0.2) <= 0.001 * 0.2);
}

TEST_CASE("Iterum_ModeSwitchStartsAtItsOffset", "[iterum][block-rate][automation]") {
    // Digital (21 ms) -> PingPong (37 ms) at sample 3137: the 50 ms mode crossfade starts at the point's offset, so
    // the renders at blocks of 64, 512 and 4096 null.
    constexpr double kRate = 48000.0;
    constexpr std::int64_t kSwitch = 3000 + 137;
    constexpr std::int64_t kTotal = 8192;
    const std::vector<AbsPoint> points{
        {Iterum::kModeId, 0, modeNormalized(Iterum::DelayMode::Digital)},
        {Iterum::kDigitalDelayTimeId, 0, (21.0 - 1.0) / 9999.0},
        {Iterum::kDigitalMixId, 0, 1.0},
        {Iterum::kPingPongDelayTimeId, 0, (37.0 - 1.0) / 9999.0},
        {Iterum::kPingPongMixId, 0, 1.0},
        {Iterum::kModeId, kSwitch, modeNormalized(Iterum::DelayMode::PingPong)},
    };
    constexpr std::array<Steinberg::int32, 3> blocks{512, 64, 4096};
    std::vector<std::vector<float>> rendersL;
    std::vector<std::vector<float>> rendersR;
    for (const Steinberg::int32 block : blocks) {
        Rig rig(kRate, block);
        rig.pureTone = false;
        std::vector<float> outL;
        std::vector<float> outR;
        rig.renderTo(kTotal, points, outL, outR);
        outL.resize(static_cast<std::size_t>(kTotal));
        outR.resize(static_cast<std::size_t>(kTotal));
        rendersL.push_back(std::move(outL));
        rendersR.push_back(std::move(outR));
    }
    double peak = 0.0;
    for (const float v : rendersL[0]) {
        peak = std::max(peak, std::abs(static_cast<double>(v)));
    }
    REQUIRE(peak > 1e-3);
    for (std::size_t r = 1; r < rendersL.size(); ++r) {
        double diff = 0.0;
        std::size_t at = 0;
        for (std::size_t i = 0; i < rendersL[0].size(); ++i) {
            const double d = std::max(std::abs(static_cast<double>(rendersL[r][i]) - rendersL[0][i]),
                                      std::abs(static_cast<double>(rendersR[r][i]) - rendersR[0][i]));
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

TEST_CASE("Iterum_PendingValueIsInGetState", "[iterum][block-rate][automation][state][threading]") {
    // THREADING, deterministic interleaving: the test thread runs process(); a second std::thread is the message
    // thread, joined before the next process() call. At 48 kHz with blocks of 512 the first call ends before the
    // first cell tick after 0, so a Digital Mix point at offset 300 of it is still pending when the call ends.
    constexpr double kRate = 48000.0;
    constexpr Steinberg::int32 kBlock = 512;
    const auto cell = static_cast<std::int64_t>(Krate::DSP::ControlClock::referenceTime(512, kRate));
    REQUIRE(cell > kBlock);  // the call [0, 512) ends before the tick at `cell`

    Rig rig(kRate, kBlock);
    Iterum::Processor& proc = rig.processor();
    std::string older;
    {
        Steinberg::MemoryStream stream;
        REQUIRE(proc.getState(&stream) == Steinberg::kResultOk);
        older.assign(stream.getData(), static_cast<std::size_t>(stream.getSize()));
    }
    const float olderMix = stateOf(proc).digital.mix;
    const double point = olderMix > 0.5f ? 0.2 : 0.8;
    std::vector<float> outL;
    std::vector<float> outR;
    rig.call({{Iterum::kDigitalMixId, 300, point}}, outL, outR);

    Iterum::ComponentState pending;
    bool savedOk = false;
    std::thread([&proc, &pending, &savedOk]() { savedOk = tryStateOf(proc, pending); }).join();
    REQUIRE(savedOk);
    INFO("Mix before " << olderMix << ", point " << digitalMixOf(point) << ", saved while pending "
                       << pending.digital.mix);
    CHECK(pending.digital.mix == digitalMixOf(point));

    // A state loaded after the point wins over it: the pending value is not saved and never delivered.
    Iterum::ComponentState afterLoad;
    bool loadedOk = false;
    std::thread([&proc, &older, &afterLoad, &loadedOk]() {
        Steinberg::MemoryStream stream(const_cast<char*>(older.data()), static_cast<Steinberg::TSize>(older.size()));
        loadedOk = proc.setState(&stream) == Steinberg::kResultOk && tryStateOf(proc, afterLoad);
    }).join();
    REQUIRE(loadedOk);
    CHECK(afterLoad.digital.mix == olderMix);
    rig.call({}, outL, outR);  // [512, 1024): holds the tick where the point would have been delivered
    REQUIRE(rig.position() > cell);
    CHECK(stateOf(proc).digital.mix == olderMix);
}

TEST_CASE("Iterum_PendingValueReadWhileDelivering", "[iterum][block-rate][automation][state][threading][tsan]") {
    // Stress (the TSan lane): a second thread saves the state in a loop while the audio thread delivers a Mix ramp
    // through the reference cell. Every saved Mix is one the ramp held (or the start value), never a torn value.
    constexpr double kRate = 48000.0;
    constexpr Steinberg::int32 kBlock = 64;
    constexpr int kCalls = 600;
    Rig rig(kRate, kBlock);
    Iterum::Processor& proc = rig.processor();
    const float start = stateOf(proc).digital.mix;

    std::atomic<bool> done{false};
    std::atomic<int> saves{0};
    std::atomic<int> outOfRange{0};
    std::thread saver([&]() {
        while (!done.load(std::memory_order_acquire)) {
            Iterum::ComponentState s;
            if (!tryStateOf(proc, s) || !Krate::DSP::detail::isFinite(s.digital.mix) ||
                s.digital.mix < std::min(start, 0.0f) ||
                s.digital.mix > std::max(start, 1.0f)) {
                outOfRange.fetch_add(1);
            }
            saves.fetch_add(1);
        }
    });
    std::vector<float> outL;
    std::vector<float> outR;
    for (int c = 0; c < kCalls; ++c) {
        const double v = 0.5 + 0.5 * std::sin(static_cast<double>(c) * 0.05);
        rig.call({{Iterum::kDigitalMixId, rig.position() + 17, v}}, outL, outR);
        outL.clear();
        outR.clear();
    }
    done.store(true, std::memory_order_release);
    saver.join();
    std::printf("%d saves while delivering\n", saves.load());
    CHECK(saves.load() > 0);
    CHECK(outOfRange.load() == 0);
}

}} // namespace KRATE_UNITY_ID
