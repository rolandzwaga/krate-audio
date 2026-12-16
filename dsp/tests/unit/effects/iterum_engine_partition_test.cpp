// ==============================================================================
// Block-partition tests: the delay engines Iterum renders through
// ==============================================================================
// Layer 4: DSP Effect Tests
// Block-rate audit T2.23 (ADOPT-T2.23; specs/block-rate-audit/tasks/T2.23.md).
// Iterum's step 3 (phase 3) cuts every engine where automation or a pending
// cell tick falls, and prepares every engine to the slicer's maxSlice = 2048
// instead of the host's maxSamplesPerBlock (design section 3, "Iterum", Risk).
// Each case drives one engine with the configuration of the Iterum probe's mode
// scenario (specs/block-rate-audit/probes/block_rate_probe_iterum.cpp.txt,
// converted to engine units the way Processor::processMode does, set once) and
// proves that (a) its output does not depend on how a buffer is cut into calls,
// prepared to 512 and to 2048, and (b) it does not depend on the prepared
// maximum. Every engine call receives at most the prepared maximum: a longer
// call is cut into pieces of at most that size, each with its absolute position
// in the BlockContext (transportPositionSamples, projectTimeMusic) and a
// constant tempo.
//
// Left out on purpose (held findings with their own tasks): BBDDelay (T2.24),
// Ping-Pong Synced (T2.25), Reverse Alternating / Random (T2.26).
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/note_value.h>
#include <krate/dsp/effects/digital_delay.h>
#include <krate/dsp/effects/granular_delay.h>
#include <krate/dsp/effects/multi_tap_delay.h>
#include <krate/dsp/effects/pattern_freeze_mode.h>
#include <krate/dsp/effects/ping_pong_delay.h>
#include <krate/dsp/effects/reverse_delay.h>
#include <krate/dsp/effects/shimmer_delay.h>
#include <krate/dsp/effects/spectral_delay.h>
#include <krate/dsp/effects/tape_delay.h>

#include "dsp_partition_check.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;

namespace {

constexpr double kIteFs = 44100.0;
constexpr double kIteTempoBpm = 120.0;
constexpr double kIteBar = 1e-4;  // x peak of the 512-sample reference render (B1, -80 dB)
constexpr double kIteRenderSeconds = 3.0;
constexpr double kIteBurstSeconds = 0.1;
constexpr double kIteSineStartSeconds = 1.5;
constexpr std::size_t kItePreparedSmall = 512;
constexpr std::size_t kItePreparedLarge = 2048;  // Iterum's maxSlice (design section 3)

/// The stereo input of every render: a 0.1 s pink-noise burst (each channel its
/// own noise, -12 dBFS peak), silence, and a 220 Hz sine from 1.5 s (L 0.25, R
/// 0.2 peak, starting at phase 0), 3 s at 44.1 kHz.
struct IteStereoInput {
    std::vector<float> left;
    std::vector<float> right;
};

std::vector<float> itePinkBurst(std::size_t total, std::size_t burst, std::uint64_t seed) {
    std::vector<float> out(total, 0.0f);
    std::uint64_t rng = seed;
    double b0 = 0.0;
    double b1 = 0.0;
    double b2 = 0.0;
    double peak = 0.0;
    for (std::size_t i = 0; i < burst; ++i) {
        rng ^= rng << 13;
        rng ^= rng >> 7;
        rng ^= rng << 17;
        const double white = static_cast<double>(rng >> 11) * (2.0 / 9007199254740992.0) - 1.0;
        b0 = 0.99765 * b0 + white * 0.0990460;
        b1 = 0.96300 * b1 + white * 0.2965164;
        b2 = 0.57000 * b2 + white * 1.0526913;
        const double pink = b0 + b1 + b2 + white * 0.1848;
        out[i] = static_cast<float>(pink);
        peak = std::max(peak, std::abs(pink));
    }
    const double scale = (peak > 0.0) ? std::pow(10.0, -12.0 / 20.0) / peak : 0.0;
    for (std::size_t i = 0; i < burst; ++i) out[i] = static_cast<float>(static_cast<double>(out[i]) * scale);
    return out;
}

const IteStereoInput& iteInput() {
    static const IteStereoInput input = [] {
        const auto total = static_cast<std::size_t>(kIteRenderSeconds * kIteFs);
        const auto burst = static_cast<std::size_t>(kIteBurstSeconds * kIteFs);
        IteStereoInput in{itePinkBurst(total, burst, 0x9E3779B97F4A7C15ull),
                          itePinkBurst(total, burst, 0xD1B54A32D192ED03ull)};
        constexpr double kTwoPi = 6.283185307179586;
        const auto sineStart = static_cast<std::size_t>(kIteSineStartSeconds * kIteFs);
        for (std::size_t i = sineStart; i < total; ++i) {
            const double s = std::sin(kTwoPi * 220.0 * static_cast<double>(i - sineStart) / kIteFs);
            in.left[i] = static_cast<float>(0.25 * s);
            in.right[i] = static_cast<float>(0.2 * s);
        }
        return in;
    }();
    return input;
}

/// The context of one engine call: its absolute position on the song's sample
/// clock and musical clock, a constant tempo, transport playing.
BlockContext iteContext(std::size_t absoluteSample, std::size_t n) {
    const double seconds = static_cast<double>(absoluteSample) / kIteFs;
    return BlockContext{.sampleRate = kIteFs,
                        .blockSize = n,
                        .tempoBPM = kIteTempoBpm,
                        .isPlaying = true,
                        .transportPositionSamples = static_cast<int64_t>(absoluteSample),
                        .projectTimeMusic = seconds * kIteTempoBpm / 60.0,
                        .projectTimeMusicValid = true};
}

/// A setter call at an absolute sample, made inside the call that holds it.
template <class Engine>
struct IteEvent {
    std::size_t sample = 0;
    std::function<void(Engine&)> apply;
};

template <class Engine>
using IteProcess = std::function<void(Engine&, float*, float*, std::size_t, const BlockContext&)>;

template <class Engine>
using IteMake = std::function<std::unique_ptr<Engine>(std::size_t maxBlock)>;

/// Renders samples [offset, offset + n) of both channels and returns the channel
/// `channel` (0 = L, 1 = R) into `out`. The call is cut at each event's sample
/// and into pieces of at most `maxBlock` (what a host that respects
/// maxSamplesPerBlock, and Iterum's slicer, do).
template <class Engine>
struct IteRender {
    const IteStereoInput* source = nullptr;
    int channel = 0;
    std::size_t maxBlock = kItePreparedSmall;
    IteProcess<Engine> process;
    const std::vector<IteEvent<Engine>>* events = nullptr;

    void operator()(std::unique_ptr<Engine>& engine, std::span<const float> /*mono*/, std::span<float> out,
                    std::size_t offset, std::size_t n) const {
        std::vector<float> l(source->left.begin() + static_cast<std::ptrdiff_t>(offset),
                             source->left.begin() + static_cast<std::ptrdiff_t>(offset + n));
        std::vector<float> r(source->right.begin() + static_cast<std::ptrdiff_t>(offset),
                             source->right.begin() + static_cast<std::ptrdiff_t>(offset + n));
        auto run = [&](std::size_t from, std::size_t len) {
            for (std::size_t p = 0; p < len; p += maxBlock) {
                const std::size_t m = std::min(maxBlock, len - p);
                process(*engine, l.data() + from + p, r.data() + from + p, m, iteContext(offset + from + p, m));
            }
        };
        std::size_t done = 0;
        if (events != nullptr) {
            for (const auto& e : *events) {
                if (e.sample < offset || e.sample >= offset + n) continue;
                const std::size_t at = e.sample - offset;
                run(done, at - done);
                done = at;
                e.apply(*engine);
            }
        }
        run(done, n - done);
        const auto& src = channel == 0 ? l : r;
        std::copy(src.begin(), src.end(), out.begin() + static_cast<std::ptrdiff_t>(offset));
    }
};

/// (a): every standard plan against the 512-sample reference, engines prepared to `maxBlock`, both channels.
template <class Engine>
void iteCheckPartitions(const IteMake<Engine>& make, const IteProcess<Engine>& process, std::size_t maxBlock,
                        const std::vector<IteEvent<Engine>>& events = {}) {
    const auto& source = iteInput();
    for (int channel = 0; channel < 2; ++channel) {
        INFO("prepared " << maxBlock << ", channel " << (channel == 0 ? "L" : "R"));
        auto factory = [&make, maxBlock] { return make(maxBlock); };
        const IteRender<Engine> render{&source, channel, maxBlock, process, &events};
        Krate::TestSupport::checkPartitionInvariant(factory, render, std::span<const float>(source.left), kIteBar);
    }
}

/// (b): the 512-sample reference render of an engine prepared to 512 and of one prepared to 2048, both channels.
template <class Engine>
void iteCheckPreparedSize(const IteMake<Engine>& make, const IteProcess<Engine>& process,
                          const std::vector<IteEvent<Engine>>& events = {}) {
    namespace pc = Krate::TestSupport::partition_check_detail;
    const auto& source = iteInput();
    const std::vector<std::size_t> calls{Krate::TestSupport::kPartitionReferenceBlock};
    for (int channel = 0; channel < 2; ++channel) {
        INFO("channel " << (channel == 0 ? "L" : "R"));
        const IteRender<Engine> renderSmall{&source, channel, kItePreparedSmall, process, &events};
        const IteRender<Engine> renderLarge{&source, channel, kItePreparedLarge, process, &events};
        auto small = make(kItePreparedSmall);
        auto large = make(kItePreparedLarge);
        const auto a = pc::renderInCalls(small, renderSmall, std::span<const float>(source.left), calls);
        const auto b = pc::renderInCalls(large, renderLarge, std::span<const float>(source.left), calls);
        pc::requireAllWithin({pc::compare("prepared 2048 vs prepared 512", a, b, kIteBar)});
    }
}

// ---- configurations: the probe's mode scenarios, in engine units ----

/// mode-granular: 300 ms, grain 80 ms, 25 grains/s, +7 st, sprays 0.1 / 0.3 / 0.5, reverse 0.2, feedback 0.3,
/// mix 0.6, Trapezoid, Free, jitter 0.3, texture 0.4, width 0.7. GranularDelay takes no block maximum: the
/// prepared size is the cap of its calls only.
std::unique_ptr<GranularDelay> iteMakeGranular(std::size_t /*maxBlock*/) {
    auto d = std::make_unique<GranularDelay>();
    d->prepare(kIteFs);
    (*d).reset();
    d->setGrainSize(80.0f);
    d->setDensity(25.0f);
    d->setDelayTime(300.0f);
    d->setPitch(7.0f);
    d->setPitchSpray(0.1f);
    d->setPositionSpray(0.3f);
    d->setPanSpray(0.5f);
    d->setReverseProbability(0.2f);
    d->setFreeze(false);
    d->setFeedback(0.3f);
    d->setDryWet(0.6f);
    d->setEnvelopeType(GrainEnvelopeType::Trapezoid);
    d->setTimeMode(0);
    d->setNoteValue(kNoteValueDefaultIndex);
    d->setJitter(0.3f);
    d->setPitchQuantMode(PitchQuantMode::Off);
    d->setTexture(0.4f);
    d->setStereoWidth(0.7f);
    return d;
}

/// mode-spectral at one FFT size: base 200 ms, spread 300 ms CenterOut, feedback 0.4, tilt 0.3, diffusion 0.3,
/// mix 0.6, Logarithmic curve, width 0.5, Free.
std::unique_ptr<SpectralDelay> iteMakeSpectral(std::size_t fftSize, std::size_t maxBlock) {
    auto d = std::make_unique<SpectralDelay>();
    d->setFFTSize(fftSize);
    d->prepare(kIteFs, maxBlock);
    (*d).reset();
    d->setBaseDelayMs(200.0f);
    d->setSpreadMs(300.0f);
    d->setSpreadDirection(SpreadDirection::CenterOut);
    d->setFeedback(0.4f);
    d->setFeedbackTilt(0.3f);
    d->setFreezeEnabled(false);
    d->setDiffusion(0.3f);
    d->setDryWetMix(0.6f);
    d->setSpreadCurve(SpreadCurve::Logarithmic);
    d->setStereoWidth(0.5f);
    d->setTimeMode(0);
    d->setNoteValue(kNoteValueDefaultIndex);
    return d;
}

/// mode-shimmer: 300 ms Free, +12 st 7 ct, blend 80 %, feedback 0.5, diffusion size 60 %, filter on at 8 kHz,
/// mix 50 %.
std::unique_ptr<ShimmerDelay> iteMakeShimmer(std::size_t maxBlock) {
    auto d = std::make_unique<ShimmerDelay>();
    d->prepare(kIteFs, maxBlock, 5000.0f);
    (*d).reset();
    d->setDelayTimeMs(300.0f);
    d->setTimeMode(TimeMode::Free);
    const auto note = getNoteValueFromDropdown(kNoteValueDefaultIndex);
    d->setNoteValue(note.note, note.modifier);
    d->setPitchSemitones(12.0f);
    d->setPitchCents(7.0f);
    d->setShimmerMix(80.0f);
    d->setFeedbackAmount(0.5f);
    d->setDiffusionSize(60.0f);
    d->setFilterEnabled(true);
    d->setFilterCutoff(8000.0f);
    d->setDryWetMix(50.0f);
    return d;
}

/// mode-freeze: Euclidean 5 of 16 at 1/16, rotation 1, slice 120 ms, capture 1/2, attack 2 ms, mix 80 %, the
/// rest at Iterum's defaults; tempo-synced (the context carries the musical position).
std::unique_ptr<PatternFreezeMode> iteMakeFreeze(std::size_t maxBlock) {
    auto d = std::make_unique<PatternFreezeMode>();
    d->prepare(kIteFs, maxBlock, 5000.0f);
    (*d).reset();
    d->setPatternType(PatternType::Euclidean);
    d->setSliceLengthMs(120.0f);
    d->setEuclideanSteps(16);
    d->setEuclideanHits(5);
    d->setEuclideanRotation(1);
    const auto rate = getNoteValueFromDropdown(7);  // 1/16
    d->setNoteValue(rate.note);
    d->setNoteModifier(rate.modifier);
    d->setEnvelopeAttackMs(2.0f);
    d->setHold(false);
    d->setCaptureLength(CaptureLength::Half);
    d->setDryWetMix(80.0f);
    return d;
}

/// mode-reverse with playback Full Reverse (the brief's Forward-Reverse; Alternating and Random are T2.26):
/// chunk 300 ms Free, crossfade as Processor::processMode passes it (the stored 0..1 value, 0.3), feedback 0.3,
/// low-pass filter on at 3 kHz, mix 60 %.
std::unique_ptr<ReverseDelay> iteMakeReverse(std::size_t maxBlock) {
    auto d = std::make_unique<ReverseDelay>();
    d->prepare(kIteFs, maxBlock, 2000.0f);
    (*d).reset();
    d->setChunkSizeMs(300.0f);
    d->setTimeMode(TimeMode::Free);
    const auto note = getNoteValueFromDropdown(kNoteValueDefaultIndex);
    d->setNoteValue(note.note, note.modifier);
    d->setCrossfadePercent(0.3f);
    d->setPlaybackMode(PlaybackMode::FullReverse);
    d->setFeedbackAmount(0.3f);
    d->setFilterEnabled(true);
    d->setFilterCutoff(3000.0f);
    d->setFilterType(static_cast<FilterType>(0));
    d->setDryWetMix(60.0f);
    return d;
}

/// mode-tape: motor 380 ms Free, inertia 200 ms, wear 0.5, saturation 0.6, age 0.4, feedback 0.5, mix 0.55,
/// heads 1 (0 dB, pan +30) and 2 (-6 dB, pan -40).
std::unique_ptr<TapeDelay> iteMakeTape(std::size_t maxBlock) {
    auto d = std::make_unique<TapeDelay>();
    d->prepare(kIteFs, maxBlock, 2000.0f);
    (*d).reset();
    d->setMotorSpeed(380.0f);
    d->setMotorInertia(200.0f);
    d->setWear(0.5f);
    d->setSaturation(0.6f);
    d->setAge(0.4f);
    d->setSpliceEnabled(false);
    d->setSpliceIntensity(0.5f);
    d->setFeedback(0.5f);
    d->setMix(0.55f);
    d->setHeadEnabled(0, true);
    d->setHeadEnabled(1, true);
    d->setHeadEnabled(2, false);
    d->setHeadLevel(0, 0.0f);
    d->setHeadLevel(1, -6.0f);
    d->setHeadLevel(2, 0.0f);
    d->setHeadPan(0, 30.0f);
    d->setHeadPan(1, -40.0f);
    d->setHeadPan(2, 0.0f);
    return d;
}

/// mode-digital: 237 ms (Free) or the default 1/8 (Synced), feedback 0.55, Medium limiter, 80s era, age 0.3,
/// modulation 0.3 at 2.3 Hz (waveform 1), mix 0.6, width 150 %, wavefold 15 % (model 1, symmetry 0.2).
std::unique_ptr<DigitalDelay> iteMakeDigital(TimeMode mode, std::size_t maxBlock) {
    auto d = std::make_unique<DigitalDelay>();
    d->prepare(kIteFs, maxBlock, 10000.0f);
    (*d).reset();
    d->setTime(237.0f);
    d->setTimeMode(mode);
    const auto note = getNoteValueFromDropdown(kNoteValueDefaultIndex);
    d->setNoteValue(note.note, note.modifier);
    d->setFeedback(0.55f);
    d->setLimiterCharacter(LimiterCharacter::Medium);
    d->setEra(DigitalEra::EightiesDigital);
    d->setAge(0.3f);
    d->setModulationDepth(0.3f);
    d->setModulationRate(2.3f);
    d->setModulationWaveform(static_cast<Waveform>(1));
    d->setMix(0.6f);
    d->setWidth(150.0f);
    d->setWavefoldAmount(15.0f);
    d->setWavefoldModel(static_cast<WavefolderModel>(1));
    d->setWavefoldSymmetry(0.2f);
    return d;
}

/// mode-pingpong, Free with a constant 3:2 ratio (Synced changes are T2.25): 260 ms, feedback 0.5, cross 0.7,
/// width 160 %, modulation 0.2 at 1.3 Hz, mix 0.6.
std::unique_ptr<PingPongDelay> iteMakePingPong(std::size_t maxBlock) {
    auto d = std::make_unique<PingPongDelay>();
    d->prepare(kIteFs, maxBlock, 10000.0f);
    (*d).reset();
    d->setDelayTimeMs(260.0f);
    d->setTimeMode(TimeMode::Free);
    const auto note = getNoteValueFromDropdown(kNoteValueDefaultIndex);
    d->setNoteValue(note.note, note.modifier);
    d->setLRRatio(LRRatio::ThreeToTwo);
    d->setFeedback(0.5f);
    d->setCrossFeedback(0.7f);
    d->setWidth(160.0f);
    d->setModulationDepth(0.2f);
    d->setModulationRate(1.3f);
    d->setMix(0.6f);
    return d;
}

/// mode-multitap: Custom pattern, 4 taps at 0.1 / 0.25 / 0.4 / 0.7 of a 1/2-note span (levels 1 / 0.7 / 0.5 /
/// 0.35), Alternating spatial pattern, feedback 0.3, LP 6 kHz, HP 120 Hz, morph 300 ms, mix 60 %.
std::unique_ptr<MultiTapDelay> iteMakeMultiTap(std::size_t maxBlock) {
    auto d = std::make_unique<MultiTapDelay>();
    d->prepare(kIteFs, maxBlock, 5000.0f);
    (*d).reset();
    d->setNoteValue(NoteValue::Quarter, NoteModifier::None);  // Iterum's default Note Value
    constexpr std::array<float, 4> kRatios{0.1f, 0.25f, 0.4f, 0.7f};
    constexpr std::array<float, 4> kLevels{1.0f, 0.7f, 0.5f, 0.35f};
    for (std::size_t i = 0; i < kRatios.size(); ++i) {
        d->setCustomTimeRatio(i, kRatios[i]);
        d->setCustomLevelRatio(i, kLevels[i]);
    }
    d->setCustomLength(CustomLength::N2);
    d->setMorphTime(300.0f);
    d->loadTimingPattern(TimingPattern::Custom, 4);
    d->applySpatialPattern(SpatialPattern::Alternating);
    d->setFeedbackAmount(0.3f);
    d->setFeedbackLPCutoff(6000.0f);
    d->setFeedbackHPCutoff(120.0f);
    d->setDryWetMix(60.0f);
    return d;
}

/// The pattern morphs of the MultiTap case: away from Custom while the burst's echoes run, back into it while
/// the sine plays (each at Iterum's morph time, 300 ms).
std::vector<IteEvent<MultiTapDelay>> iteMultiTapMorphs() {
    return {
        {static_cast<std::size_t>(0.2 * kIteFs) + 11,
         [](MultiTapDelay& d) { d.morphToPattern(TimingPattern::DottedEighth, 300.0f); }},
        {static_cast<std::size_t>(1.7 * kIteFs) + 23,
         [](MultiTapDelay& d) { d.morphToPattern(TimingPattern::Custom, 300.0f); }},
    };
}

}  // namespace

TEST_CASE("IterumEngine_Granular_PartitionInvariant", "[effects][iterum][block-rate]") {
    const IteMake<GranularDelay> make = iteMakeGranular;
    const IteProcess<GranularDelay> process = [](GranularDelay& d, float* l, float* r, std::size_t n,
                                                 const BlockContext& ctx) { d.process(l, r, l, r, n, ctx); };
    SECTION("prepared 512") { iteCheckPartitions(make, process, kItePreparedSmall); }
    SECTION("prepared 2048") { iteCheckPartitions(make, process, kItePreparedLarge); }
    SECTION("prepared size does not matter") { iteCheckPreparedSize(make, process); }
}

TEST_CASE("IterumEngine_Spectral_PartitionInvariant", "[effects][iterum][block-rate]") {
    const IteProcess<SpectralDelay> process = [](SpectralDelay& d, float* l, float* r, std::size_t n,
                                                 const BlockContext& ctx) { d.process(l, r, n, ctx); };
    constexpr std::array<std::size_t, 4> kFftSizes{512, 1024, 2048, 4096};  // Iterum's kSpectralFftSizes
    SECTION("prepared 512") {
        for (const std::size_t fft : kFftSizes) {
            INFO("FFT size " << fft);
            const IteMake<SpectralDelay> make = [fft](std::size_t maxBlock) { return iteMakeSpectral(fft, maxBlock); };
            iteCheckPartitions(make, process, kItePreparedSmall);
        }
    }
    SECTION("prepared 2048") {
        for (const std::size_t fft : kFftSizes) {
            INFO("FFT size " << fft);
            const IteMake<SpectralDelay> make = [fft](std::size_t maxBlock) { return iteMakeSpectral(fft, maxBlock); };
            iteCheckPartitions(make, process, kItePreparedLarge);
        }
    }
    SECTION("prepared size does not matter") {
        for (const std::size_t fft : kFftSizes) {
            INFO("FFT size " << fft);
            const IteMake<SpectralDelay> make = [fft](std::size_t maxBlock) { return iteMakeSpectral(fft, maxBlock); };
            iteCheckPreparedSize(make, process);
        }
    }
}

TEST_CASE("IterumEngine_Shimmer_PartitionInvariant", "[effects][iterum][block-rate]") {
    const IteMake<ShimmerDelay> make = iteMakeShimmer;
    const IteProcess<ShimmerDelay> process = [](ShimmerDelay& d, float* l, float* r, std::size_t n,
                                                const BlockContext& ctx) { d.process(l, r, n, ctx); };
    SECTION("prepared 512") { iteCheckPartitions(make, process, kItePreparedSmall); }
    SECTION("prepared 2048") { iteCheckPartitions(make, process, kItePreparedLarge); }
    SECTION("prepared size does not matter") { iteCheckPreparedSize(make, process); }
}

TEST_CASE("IterumEngine_Freeze_PartitionInvariant", "[effects][iterum][block-rate]") {
    const IteMake<PatternFreezeMode> make = iteMakeFreeze;
    const IteProcess<PatternFreezeMode> process = [](PatternFreezeMode& d, float* l, float* r, std::size_t n,
                                                     const BlockContext& ctx) { d.process(l, r, n, ctx); };
    SECTION("prepared 512") { iteCheckPartitions(make, process, kItePreparedSmall); }
    SECTION("prepared 2048") { iteCheckPartitions(make, process, kItePreparedLarge); }
    SECTION("prepared size does not matter") { iteCheckPreparedSize(make, process); }
}

TEST_CASE("IterumEngine_Reverse_PartitionInvariant", "[effects][iterum][block-rate]") {
    const IteMake<ReverseDelay> make = iteMakeReverse;
    const IteProcess<ReverseDelay> process = [](ReverseDelay& d, float* l, float* r, std::size_t n,
                                                const BlockContext& ctx) { d.process(l, r, n, ctx); };
    SECTION("prepared 512") { iteCheckPartitions(make, process, kItePreparedSmall); }
    SECTION("prepared 2048") { iteCheckPartitions(make, process, kItePreparedLarge); }
    SECTION("prepared size does not matter") { iteCheckPreparedSize(make, process); }
}

TEST_CASE("IterumEngine_Tape_PartitionInvariant", "[effects][iterum][block-rate]") {
    const IteMake<TapeDelay> make = iteMakeTape;
    const IteProcess<TapeDelay> process = [](TapeDelay& d, float* l, float* r, std::size_t n,
                                             const BlockContext& /*ctx*/) { d.process(l, r, n); };
    SECTION("prepared 512") { iteCheckPartitions(make, process, kItePreparedSmall); }
    SECTION("prepared 2048") { iteCheckPartitions(make, process, kItePreparedLarge); }
    SECTION("prepared size does not matter") { iteCheckPreparedSize(make, process); }
}

TEST_CASE("IterumEngine_Digital_PartitionInvariant", "[effects][iterum][block-rate]") {
    const IteProcess<DigitalDelay> process = [](DigitalDelay& d, float* l, float* r, std::size_t n,
                                                const BlockContext& ctx) { d.process(l, r, n, ctx); };
    constexpr std::array<TimeMode, 2> kModes{TimeMode::Free, TimeMode::Synced};
    SECTION("prepared 512") {
        for (const TimeMode mode : kModes) {
            INFO((mode == TimeMode::Free ? "Free" : "Synced"));
            const IteMake<DigitalDelay> make = [mode](std::size_t maxBlock) { return iteMakeDigital(mode, maxBlock); };
            iteCheckPartitions(make, process, kItePreparedSmall);
        }
    }
    SECTION("prepared 2048") {
        for (const TimeMode mode : kModes) {
            INFO((mode == TimeMode::Free ? "Free" : "Synced"));
            const IteMake<DigitalDelay> make = [mode](std::size_t maxBlock) { return iteMakeDigital(mode, maxBlock); };
            iteCheckPartitions(make, process, kItePreparedLarge);
        }
    }
    SECTION("prepared size does not matter") {
        for (const TimeMode mode : kModes) {
            INFO((mode == TimeMode::Free ? "Free" : "Synced"));
            const IteMake<DigitalDelay> make = [mode](std::size_t maxBlock) { return iteMakeDigital(mode, maxBlock); };
            iteCheckPreparedSize(make, process);
        }
    }
}

TEST_CASE("IterumEngine_PingPong_PartitionInvariant", "[effects][iterum][block-rate]") {
    const IteMake<PingPongDelay> make = iteMakePingPong;
    const IteProcess<PingPongDelay> process = [](PingPongDelay& d, float* l, float* r, std::size_t n,
                                                 const BlockContext& ctx) { d.process(l, r, n, ctx); };
    SECTION("prepared 512") { iteCheckPartitions(make, process, kItePreparedSmall); }
    SECTION("prepared 2048") { iteCheckPartitions(make, process, kItePreparedLarge); }
    SECTION("prepared size does not matter") { iteCheckPreparedSize(make, process); }
}

TEST_CASE("IterumEngine_MultiTap_PartitionInvariant", "[effects][iterum][block-rate]") {
    const IteMake<MultiTapDelay> make = iteMakeMultiTap;
    const IteProcess<MultiTapDelay> process = [](MultiTapDelay& d, float* l, float* r, std::size_t n,
                                                 const BlockContext& ctx) { d.process(l, r, n, ctx); };
    const auto morphs = iteMultiTapMorphs();
    SECTION("prepared 512") { iteCheckPartitions(make, process, kItePreparedSmall, morphs); }
    SECTION("prepared 2048") { iteCheckPartitions(make, process, kItePreparedLarge, morphs); }
    SECTION("prepared size does not matter") { iteCheckPreparedSize(make, process, morphs); }
}

}} // namespace KRATE_UNITY_ID
