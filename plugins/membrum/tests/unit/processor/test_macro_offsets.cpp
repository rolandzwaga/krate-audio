// ==============================================================================
// Macros are offsets on a stored base value (Membrum audit fix plan T1.22:
// MB-073, MB-081, MB-173, STATE-COMPAT)
// ==============================================================================
// A pad's stored fields are base values; its five macros are offsets applied
// when the engine reads the pad (dsp/macro_offsets.h). So a macro sweep that
// returns to neutral restores the pad, Punch below neutral never switches on a
// pitch envelope, a direct edit after a macro move keeps the macro's
// contribution, and a version-5 state (whose stored fields are what it played)
// loads with its macro positions and its sound kept.
// ==============================================================================

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "dsp/default_kit.h"
#include "dsp/macro_offsets.h"
#include "dsp/pad_config.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "membrum_processor_rig.h"
#include "state/state_codec.h"

#include "low_frequency_metrics.h"
#include "render_fingerprint.h"
#include "vst_event_list.h"
#include "vst_param_changes.h"

#include "public.sdk/source/common/memorystream.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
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
using Catch::Approx;
using Krate::DSP::TestUtils::compareFingerprints;
using Krate::DSP::TestUtils::fingerprintRender;
using Krate::DSP::TestUtils::RenderFingerprint;

namespace {

constexpr int32  kMoBlock      = 256;
constexpr double kMoSampleRate = 48000.0;

ParamID padId(int pad, int offset)
{
    return static_cast<ParamID>(Membrum::padParamId(pad, offset));
}

std::unique_ptr<Membrum::Processor> makeProcessor()
{
    auto proc = std::make_unique<Membrum::Processor>();
    REQUIRE(proc->initialize(nullptr) == kResultOk);
    ProcessSetup setup{};
    setup.processMode = kRealtime;
    setup.symbolicSampleSize = kSample32;
    setup.maxSamplesPerBlock = kMoBlock;
    setup.sampleRate = kMoSampleRate;
    REQUIRE(proc->setupProcessing(setup) == kResultOk);
    REQUIRE(proc->setActive(true) == kResultOk);
    return proc;
}

void shutdown(Membrum::Processor& proc)
{
    proc.setActive(false);
    proc.terminate();
}

// One block; the left channel is appended to `out` when given.
void processBlock(Membrum::Processor& proc, IParameterChanges* changes, IEventList* events,
                  std::vector<float>* out = nullptr)
{
    std::array<float, kMoBlock> outL{};
    std::array<float, kMoBlock> outR{};
    Membrum::TestRig::OutputBuses bus(outL.data(), outR.data(), kMoBlock);
    ProcessData data{};
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numSamples = kMoBlock;
    bus.attach(data);
    data.inputParameterChanges = changes;
    data.inputEvents = events;
    REQUIRE(proc.process(data) == kResultOk);
    if (out != nullptr)
        out->insert(out->end(), outL.begin(), outL.end());
}

void processChanges(Membrum::Processor& proc,
                    std::initializer_list<std::pair<ParamID, double>> changes)
{
    Krate::Test::ParameterChanges pc;
    for (const auto& [id, value] : changes)
        pc.addChange(id, value);
    processBlock(proc, &pc, nullptr);
}

// A hit of `note` at `velocity`, `samples` long (left channel).
std::vector<float> renderHit(Membrum::Processor& proc, int16 note, float velocity, int samples)
{
    Krate::Test::EventList events;
    events.addNoteOn(note, velocity);
    std::vector<float> out;
    while (std::cmp_less(out.size(), samples))
    {
        processBlock(proc, nullptr, &events, &out);
        events.clear();
    }
    out.resize(static_cast<std::size_t>(samples));
    return out;
}

std::vector<char> stateBytes(Membrum::Processor& proc)
{
    MemoryStream stream;
    REQUIRE(proc.getState(&stream) == kResultOk);
    const char* data = stream.getData();
    return {data, data + stream.getSize()};
}

tresult setStateBytes(Membrum::Processor& proc, const std::vector<char>& bytes)
{
    MemoryStream stream;
    stream.write(const_cast<char*>(bytes.data()), static_cast<int32>(bytes.size()), nullptr);
    stream.seek(0, IBStream::kIBSeekSet, nullptr);
    return proc.setState(&stream);
}

void checkSameSound(const std::vector<float>& got, const std::vector<float>& want)
{
    const auto cmp = compareFingerprints(fingerprintRender(got), fingerprintRender(want));
    INFO("worst metric error " << cmp.worstMetricRelativeError << ", worst checkpoint error "
         << cmp.worstSampleError << " (" << cmp.detail << ")");
    CHECK(cmp.withinTolerance());
}

float fieldAt(const Membrum::PadConfig& cfg, int offset)
{
    switch (offset)
    {
    case Membrum::kPadMaterial:           return cfg.material;
    case Membrum::kPadSize:               return cfg.size;
    case Membrum::kPadDecay:              return cfg.decay;
    case Membrum::kPadDecaySkew:          return cfg.decaySkew;
    case Membrum::kPadTSFilterCutoff:     return cfg.tsFilterCutoff;
    case Membrum::kPadModeInjectAmount:   return cfg.modeInjectAmount;
    case Membrum::kPadModeStretch:        return cfg.modeStretch;
    case Membrum::kPadTSPitchEnvStart:    return cfg.tsPitchEnvStart;
    case Membrum::kPadTSPitchEnvTime:     return cfg.tsPitchEnvTime;
    case Membrum::kPadNoiseBurstDuration: return cfg.noiseBurstDuration;
    case Membrum::kPadCouplingAmount:     return cfg.couplingAmount;
    case Membrum::kPadNonlinearCoupling:  return cfg.nonlinearCoupling;
    default:                              return -1.0f;
    }
}

struct MacroTargets
{
    int macroOffset;
    const char* name;
    std::vector<int> fields;
};

const std::array<MacroTargets, 5>& macroTargets()
{
    static const std::array<MacroTargets, 5> t{{
        {Membrum::kPadMacroTightness, "Tightness",
         {Membrum::kPadMaterial, Membrum::kPadDecay, Membrum::kPadDecaySkew}},
        {Membrum::kPadMacroBrightness, "Brightness",
         {Membrum::kPadTSFilterCutoff, Membrum::kPadModeInjectAmount}},
        {Membrum::kPadMacroBodySize, "Body Size",
         {Membrum::kPadSize, Membrum::kPadModeStretch, Membrum::kPadDecay}},
        {Membrum::kPadMacroPunch, "Punch",
         {Membrum::kPadTSPitchEnvStart, Membrum::kPadTSPitchEnvTime,
          Membrum::kPadNoiseBurstDuration}},
        {Membrum::kPadMacroComplexity, "Complexity",
         {Membrum::kPadCouplingAmount, Membrum::kPadNonlinearCoupling,
          Membrum::kPadModeInjectAmount}},
    }};
    return t;
}

constexpr int kHitSamples = 24000; // 0.5 s

} // namespace

// ==============================================================================
// MB-173, MB-081: a sweep that returns to neutral restores the pad.
// ==============================================================================
TEST_CASE("Macro offsets: a macro sweep back to neutral restores the pad",
          "[macro_mapper][macro_offsets][roundtrip]")
{
    for (const auto& macro : macroTargets())
    {
        for (const float start : {0.0f, 0.1f, 0.9f, 1.0f})
        {
            CAPTURE(macro.name, start);

            // Reference: the fields set, idle blocks where the sweep runs.
            auto ref = makeProcessor();
            auto swept = makeProcessor();
            for (auto* proc : {ref.get(), swept.get()})
            {
                Krate::Test::ParameterChanges pc;
                for (const int f : macro.fields)
                    pc.addChange(padId(0, f), start);
                processBlock(*proc, &pc, nullptr);
            }

            const ParamID macroId = padId(0, macro.macroOffset);
            for (const double m : {1.0, 0.0, 0.5})
            {
                processChanges(*swept, {{macroId, m}});
                processBlock(*ref, nullptr, nullptr);
            }
            processBlock(*ref, nullptr, nullptr);
            processBlock(*swept, nullptr, nullptr);

            const auto& cfg = swept->voicePoolForTest().padConfig(0);
            for (const int f : macro.fields)
            {
                CAPTURE(f);
                CHECK(fieldAt(cfg, f) == start);
            }

            const auto want = renderHit(*ref, 36, 0.8f, kHitSamples);
            const auto got = renderHit(*swept, 36, 0.8f, kHitSamples);
            checkSameSound(got, want);

            shutdown(*ref);
            shutdown(*swept);
        }
    }
}

// ==============================================================================
// MB-081: Punch below neutral on a pad without a pitch envelope.
// ==============================================================================
TEST_CASE("Macro offsets: Punch below neutral leaves an un-enveloped pad at its pitch",
          "[macro_mapper][macro_offsets][pitch]")
{
    constexpr int kPad = 2; // default-kit snare, note 38: no pitch envelope
    {
        std::array<Membrum::PadConfig, Membrum::kNumPads> pads;
        Membrum::DefaultKit::apply(pads);
        REQUIRE(pads[kPad].tsPitchEnvTime == 0.0f);
    }

    const auto peakHz = [](double punch) {
        auto proc = makeProcessor();
        processChanges(*proc, {{padId(kPad, Membrum::kPadNoiseLayerMix), 0.0},
                               {padId(kPad, Membrum::kPadClickLayerMix), 0.0},
                               {padId(kPad, Membrum::kPadMacroPunch), punch}});
        const auto hit = renderHit(*proc, 38, 0.8f, 48000);
        shutdown(*proc);
        constexpr std::size_t kFrame = 16384;
        const auto from = static_cast<std::size_t>(0.030 * kMoSampleRate);
        REQUIRE(from + kFrame <= hit.size());
        return Krate::DSP::TestUtils::estimatePeakFrequencyHz(
            hit.data() + from, kFrame, static_cast<float>(kMoSampleRate));
    };

    const float neutral = peakHz(0.5);
    const float less = peakHz(0.45);
    INFO("peak frequency at Punch 0.5: " << neutral << " Hz, at Punch 0.45: " << less << " Hz");
    REQUIRE(neutral > 0.0f);
    REQUIRE(less > 0.0f);
    const double ratio = static_cast<double>(less) / static_cast<double>(neutral);
    CHECK(ratio >= std::exp2(-1.0 / 12.0));
    CHECK(ratio <= std::exp2(1.0 / 12.0));
}

// ==============================================================================
// MB-073 (a): a direct edit after a macro move keeps the macro's contribution.
// ==============================================================================
TEST_CASE("Macro offsets: a direct edit after a macro move keeps the macro's contribution",
          "[macro_mapper][macro_offsets][param_plumbing]")
{
    auto first = makeProcessor();
    auto second = makeProcessor();
    const double material =
        static_cast<double>(first->voicePoolForTest().padConfig(0).material) + 0.01;
    const ParamID tightId = padId(0, Membrum::kPadMacroTightness);
    const ParamID materialId = padId(0, Membrum::kPadMaterial);

    // Tightness first, then Material; against Material first, then Tightness.
    processChanges(*first, {{tightId, 1.0}});
    processChanges(*first, {{materialId, material}});
    processChanges(*second, {{materialId, material}});
    processChanges(*second, {{tightId, 1.0}});
    // Block-rate T3.14: both are Continuous; the second block's point (sample 256)
    // is delivered at the next reference-cell tick (557 at 48 kHz), in this block.
    processBlock(*first, nullptr, nullptr);
    processBlock(*second, nullptr, nullptr);

    const auto a = renderHit(*first, 36, 0.8f, 48000);
    const auto b = renderHit(*second, 36, 0.8f, 48000);
    checkSameSound(a, b);

    shutdown(*first);
    shutdown(*second);
}

// ==============================================================================
// STATE-COMPAT: a version-5 state keeps its macro positions and its sound.
// ==============================================================================
namespace {

std::vector<char> readGolden(const char* name)
{
    const auto path =
        std::filesystem::path(MEMBRUM_RESOURCES_DIR) / ".." / "tests" / "golden" / name;
    std::ifstream in(path, std::ios::binary);
    REQUIRE(in);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void setVersion(std::vector<char>& bytes, int32 version)
{
    REQUIRE(bytes.size() >= sizeof(version));
    std::memcpy(bytes.data(), &version, sizeof(version));
}

int32 versionOf(const std::vector<char>& bytes)
{
    int32 v = 0;
    std::memcpy(&v, bytes.data(), sizeof(v));
    return v;
}

// A version-5 kit blob in the current layout: fix plan T4.7 appended sound slot
// 59 (Kettle) to version 6, so 8 zero bytes (Kettle 0, what a version-5 pad
// plays) go after each pad's 59 slots, and fix plan T4.36 appended slot 60
// (Body Trim), here 0 dB (its neutral norm), so no migration runs; the
// version is patched to the current one.
std::vector<char> v5AsCurrentLayout(const std::vector<char>& v5)
{
    constexpr std::ptrdiff_t kHeader = 12;
    constexpr std::ptrdiff_t kSlotBytes = 8 + 59 * 8;    // exciter, body, 59 slots
    constexpr std::ptrdiff_t kPadBytes = kSlotBytes + 2;  // + choke, bus
    REQUIRE(static_cast<std::ptrdiff_t>(v5.size()) >= kHeader + Membrum::kNumPads * kPadBytes);
    std::vector<char> out(v5.begin(), v5.begin() + kHeader);
    for (std::ptrdiff_t p = 0; p < Membrum::kNumPads; ++p)
    {
        const auto pad = v5.begin() + kHeader + p * kPadBytes;
        out.insert(out.end(), pad, pad + kSlotBytes);
        out.insert(out.end(), 8, '\0');  // slot 59: Kettle 0
        const double trim = static_cast<double>(Membrum::kBodyTrimNeutralNorm);
        char trimBytes[sizeof(trim)];
        std::memcpy(trimBytes, &trim, sizeof(trim));  // little-endian host
        out.insert(out.end(), trimBytes, trimBytes + sizeof(trim));  // slot 60: 0 dB
        out.insert(out.end(), 8, '\0');  // slot 61: Noise Cloud Sparse (fix plan T4.11)
        out.insert(out.end(), 8, '\0');  // slot 62: Head Coupling 0 (fix plan T4.20)
        out.insert(out.end(), pad + kSlotBytes, pad + kPadBytes);
    }
    out.insert(out.end(), v5.begin() + kHeader + Membrum::kNumPads * kPadBytes, v5.end());
    setVersion(out, Membrum::State::kBlobVersion);
    return out;
}

// The fixture's own fields, read without a migration (in the current layout,
// see v5AsCurrentLayout).
Membrum::State::KitSnapshot rawSnapshot(const std::vector<char>& v5)
{
    std::vector<char> bytes = v5AsCurrentLayout(v5);
    MemoryStream stream;
    stream.write(bytes.data(), static_cast<int32>(bytes.size()), nullptr);
    stream.seek(0, IBStream::kIBSeekSet, nullptr);
    Membrum::State::KitSnapshot kit;
    REQUIRE(Membrum::State::readComponentState(&stream, kit) == kResultOk);
    return kit;
}

// Fingerprints of notes 36 and 38 (1 s at velocity 0.8, a fresh processor
// loaded with state_v5_macros.bin), captured on the code before T1.22.
// Re-captured after fix plan T2.12 (MB-033, MB-171): the tension glide's modal
// energy is now normalised to its 44.1 kHz calibration rate, so at this
// fixture's 48 kHz both pads glide (44.1 / 48)^2 = 0.844 as deep as before.
// The T1.22 code matched the pre-T1.22 capture within tolerance up to T2.12;
// T2.12 moved the kick's checkpoints by up to 0.056 (the shallower glide
// shifts its phase) and its rms by -0.03 %, the snare's by under 0.001.
// Re-captured after fix plan T4.6 (MB-244, MB-198): Air Loading now moves the
// n >= 2 and (m >= 6, 1) modes to the Fletcher & Rossing kettledrum ratios, so
// both fixture pads (airLoading > 0) ring at new overtone frequencies and the
// strike normalisation measures a different peak: the kick's rms rose 25.6 %
// (0.0391 -> 0.0492) and its checkpoints moved by up to 0.089, the snare's rms
// 5.3 % and its checkpoints by under 0.002.
// Re-captured after fix plan T4.8 (MB-236, user ruling 2026-11-25): Decay Skew
// now scales each mode's decay rate instead of tilting its amplitude, and the
// kick's Tightness 0.8 raises its skew above neutral, so its upper modes now
// die faster than the fundamental: rms +3.1 % (0.0492 -> 0.0507), total
// variation +8.6 %, checkpoints moved by up to 0.041. The snare (Tightness
// 0.5, neutral skew) did not move.
// Re-captured after fix plan T4.12 (MB-225 / MB-248 / MB-251, user ruling
// 2026-11-25): both fixture pads use the Impulse exciter, which now follows the
// Hertz contact model (pulse area proportional to velocity, contact time from
// Hertz's speed and stiffness exponents, pink contact noise scaled with the
// pulse). At this fixture's velocity 0.8 the kick's rms fell 46.7 % (0.0507 ->
// 0.0270, worst metric error 0.480) and the snare's 12.0 % (0.0126 -> 0.0111,
// worst metric error 0.120); checkpoints moved by up to 0.20 and 0.041.
// Re-captured after fix plan T4.14 (MB-222 / MB-223 / MB-272, user ruling
// 2026-11-25): the tension glide now follows the modal amplitude^2 relative to
// the full-velocity strike, with no 20 ms follower, so both fixture pads start
// at their tension-modulated pitch and glide down instead of swooping up over
// 30-50 ms. The glide's phase shift moved the kick's checkpoints by up to 0.032
// (rms -0.1 %, worst metric error 0.009) and the snare's by under 0.002 (rms
// -0.5 %, worst metric error 0.007).
// Kick re-captured after fix plan T2.21 (MB-270): the modal bank's retunes on
// the tension glide now keep every ringing mode's amplitude (retuneModes), so
// the kick's peak rose 0.05 % (worst metric error 5.3e-4), rms 0.007 %, total
// variation 0.02 %, checkpoints moved by up to 1.6e-4. The snare stayed within
// tolerance (worst metric error under 2e-5) and was not re-captured.
// Re-captured after fix plan T4.25 (MB-218, user rulings 2026-11-25 and
// 2026-11-26): strike normalisation is now a ceiling against a per-body,
// per-exciter reference strike, so each pad's configuration moves its level.
// The kick's rms fell 12.4 % (0.0270 -> 0.0236, peak -1.2 dB, worst metric
// error 0.131) and the snare's 28.2 % (0.0110 -> 0.0079, peak -1.8 dB, worst
// metric error 0.293); checkpoints moved by up to 0.012 and 0.008.
// Back to the capture before T4.25 after fix plan T4.36 (MB-284): a state saved
// before the strike ceiling loads with each pad's Body Trim set to
// -20 log10 of its T4.25 level factor (measured at 48 kHz, this fixture's
// rate), so both pads play their pre-ceiling sound again.
// Re-captured after fix plan T2.14 (MB-046, MB-230): the noise layer's level is
// now calibrated per colour, cutoff and resonance (band-energy table), no
// longer by the white-noise sqrt(fcRef / fc) law alone, so both fixture pads'
// noise layers play at a new level. The kick (brown, low cutoff) moved little:
// rms -0.3 %, peak +2.1 % (worst metric error 0.021), checkpoints by up to
// 0.001. The snare's bright noise layer rose: rms +35 % (0.0110 -> 0.0149),
// peak +3.9 dB (0.207 -> 0.324), total variation 26.75 -> 53.89 (worst metric
// error 1.01), checkpoints moved by up to 0.0033.
// Re-captured after fix plan T2.23 (MB-025, user rulings 2026-11-25 and
// 2026-11-26): every noise source of a hit is seeded from (pad, that pad's hit
// count) instead of the voice slot, and the strike normalisation is the mean
// over 8 fixed probe seeds, so both Impulse pads draw another strike jitter
// (hardness, contact time) and another click / noise layer realisation. The
// kick's peak rose 1.8 % (0.1634 -> 0.1664), rms 0.2 % (worst metric error
// 0.018), checkpoints moved by up to 0.0013; the snare's peak fell 9.3 %
// (0.3242 -> 0.2941), rms 2.0 %, total variation 3.6 % (worst metric error
// 0.093), checkpoints moved by up to 0.049.
// Re-captured again for the third T2.23 ruling (2026-11-26, MB-223): the
// tension reference is the largest amplitude^2 the body holds for 5 ms (no
// longer the peak read) and E_norm is bounded at 1, so both membranes glide a
// little differently. The kick: rms -0.03 %, peak -0.11 % (0.16637 ->
// 0.16619), total variation +0.09 % (worst metric error 0.0011), checkpoints
// moved by up to 0.0077 (phase of the glide); the snare: rms -0.24 %, peak
// -0.78 % (0.29413 -> 0.29183), worst metric error 0.0078, checkpoints by up
// to 0.0025. The bus limiter's interpolating detector (MB-241) leaves both
// renders bit-identical (both stay below the ceiling).
// Re-captured after fix plan T4.13 (MB-229, MB-178, user ruling 2026-11-26
// Q1-Q3): on Impulse and Mallet pads the noise layer and the click's direct
// path follow the body's measured strike level sqrt(ampSq(v) / ampSq(1))
// instead of velocity, so at this fixture's velocity 0.8 both layers play
// quieter against the body. The kick (noise 0.10, brown) barely moved: rms
// -0.02 %, peak +0.28 % (0.16619 -> 0.16666), total variation -0.07 % (worst
// metric error 0.0028), checkpoints by up to 0.0002. The snare's noise layer
// fell: rms -21.3 % (0.01459 -> 0.01148), peak -2.87 dB (0.2918 -> 0.2097),
// total variation 51.95 -> 29.52 (worst metric error 0.43), checkpoints by up
// to 0.020.
// Re-captured after fix plan T4.16 (MB-201): the Membrane's Material stiffness
// follows the stiff-membrane law on each mode's own Bessel ratio inside the
// mapper (bank stretch 0 at neutral Mode Stretch) instead of the bank's
// stiff-string warp on the sorted mode index, so both membranes' upper modes
// sit lower. The kick: rms +0.10 %, peak -0.49 % (0.16666 -> 0.16584), total
// variation -0.08 % (worst metric error 0.0049), checkpoints by up to 0.00054;
// the snare: rms -0.05 %, peak +0.13 % (0.20972 -> 0.20998), worst metric
// error 0.0013, checkpoints by up to 5.5e-5.
// Re-captured after fix plan T4.38 (user rulings 2026-11-27): at this fixture's
// velocity 0.8 the click's drive into the body follows the measured strike
// level (QA, option C), the Hertz contact noise is a fixed fraction of the
// pulse (Q1) and the auto-release threshold follows the hit's level (Q5). The
// kick: rms -0.03 %, peak -0.30 % (0.16584 -> 0.16534, worst metric error
// 0.0030), total variation -0.06 %, checkpoints by up to 6e-5; the snare: rms
// -0.02 %, peak +0.05 % (0.20998 -> 0.21009), total variation +0.07 % (worst
// metric error 0.0007), checkpoints by up to 7e-5.
// Re-captured after fix plan T4.43: on a Membrane the pitch envelope's
// excursion from End follows the strike energy v^2, so at this fixture's
// velocity 0.8 the kick starts its sweep 0.64 of the way from End to Start,
// where its strike rings the head harder than at the full start. The kick:
// rms +2.7 % (0.02694 -> 0.02768), peak +18.3 % (+1.46 dB, 0.16534 ->
// 0.19554, worst metric error 0.183), mean |x| +1.9 %, total variation
// +5.4 %, checkpoints by up to 0.047 (the sweep's phase); the snare (no
// pitch envelope) is bit-identical.
// Re-captured after fix plan T4.39 (user ruling Q1 (A), 2026-11-27): at this
// fixture's 48 kHz the noise layer, the NoiseBurst exciter, the FMImpulse
// exciter and the tone shaper's Drive, Fold and SVF run at twice the rate and
// decimate, so the bilinear SVFs no longer pull the top octave toward the
// Nyquist zero and both pads play what a 96 kHz render plays. The kick:
// rms -0.49 % (0.02768 -> 0.02754), peak -1.12 % (0.19554 -> 0.19335, worst
// metric error 0.011), checkpoints by up to 0.0014; the snare: rms -0.98 %,
// peak -5.6 % (0.21009 -> 0.19840, worst metric error 0.056), total variation
// +1.0 %, checkpoints by up to 0.009.
// Snare re-captured after block-rate fix plan T5.25 (BR-119, user ruling
// 2026-12-07): calcEnvCoefficients and both envelope classes compute their
// one-pole coefficients and stage state in double, so the snare's envelopes no
// longer carry float32 rounding in 1 - coef. The snare: rms -0.02 %, peak
// -0.05 % (0.19840 -> 0.19830), total variation -0.07 % (29.881 -> 29.860,
// worst metric error 7.1e-4), checkpoints by up to 1.9e-5. The kick stayed
// within tolerance and was not re-captured.
RenderFingerprint fixtureFingerprint36()
{
    RenderFingerprint fp;
    fp.rms = 0.0275414707;
    fp.peak = 0.193346903;
    fp.meanAbs = 0.0145099893;
    fp.totalVariation = 5.74594281;
    fp.checkpoints = {-2.09697841e-12f, -0.0581780896f, -0.0800711513f, 0.090032503f,
                      -0.0666559339f, 0.0508081391f, -0.0194044616f, -0.00154514692f,
                      0.0152733065f, -0.0231418423f, 0.0233535748f, -0.0202811398f,
                      0.014524024f, -0.00821709167f, 0.00251631904f, 0.00193321204f,
                      -0.00472104317f, 0.0059615816f, -0.00587957865f, 0.00488959439f,
                      -0.00340073649f, 0.00178933528f, -0.000341663952f, -0.000764678116f,
                      0.00145240873f, -0.00173228316f, 0.001673455f, -0.00137831608f,
                      0.000956703385f, -0.000507354038f, 0.000105921921f, 0.000200189796f};
    return fp;
}

RenderFingerprint fixtureFingerprint38()
{
    RenderFingerprint fp;
    fp.rms = 0.0113562532;
    fp.peak = 0.198300019;
    fp.meanAbs = 0.0020637406;
    fp.totalVariation = 29.859868;
    fp.checkpoints = {-7.86471756e-12f, 0.0458035581f, 0.0123443836f, -0.00133636978f,
                      -0.000330928393f, 0.000193319691f, 6.20927749e-05f, 2.83591771e-06f,
                      7.10878822e-08f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                      0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                      0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    return fp;
}

std::vector<float> renderLoaded(const std::vector<char>& state, int16 note)
{
    auto proc = makeProcessor();
    REQUIRE(setStateBytes(*proc, state) == kResultOk);
    processBlock(*proc, nullptr, nullptr);
    // T4.26: the output is delayed by the bus limiter's look-ahead, reported
    // as latency; the fingerprint is of the hit itself, so the delay is removed.
    const auto latency = static_cast<int>(proc->getLatencySamples());
    auto out = renderHit(*proc, note, 0.8f, 48000 + latency);
    out.erase(out.begin(), out.begin() + latency);
    shutdown(*proc);
    return out;
}

} // namespace

TEST_CASE("Macro offsets: a version-5 state loads with its macro positions and its sound kept",
          "[macro_mapper][macro_offsets][state]")
{
    const auto v5 = readGolden("state_v5_macros.bin");
    REQUIRE(versionOf(v5) == 5);

    auto proc = makeProcessor();
    REQUIRE(setStateBytes(*proc, v5) == kResultOk);
    processBlock(*proc, nullptr, nullptr);

    // Macro positions kept.
    const auto& pool = proc->voicePoolForTest();
    for (int p = 0; p < Membrum::kNumPads; ++p)
    {
        CAPTURE(p);
        const auto& cfg = pool.padConfig(p);
        CHECK(cfg.macroTightness == Approx(p == 0 ? 0.8 : 0.5).margin(1e-7));
        CHECK(cfg.macroBrightness == Approx(p == 2 ? 0.2 : 0.5).margin(1e-7));
        CHECK(cfg.macroBodySize == 0.5f);
        CHECK(cfg.macroPunch == 0.5f);
        CHECK(cfg.macroComplexity == 0.5f);
    }

    // Every stored field is base = clamp01(field - delta) of the fixture's
    // field, and the fixture's macros keep every base inside [0, 1].
    const auto raw = rawSnapshot(v5);
    for (int p = 0; p < Membrum::kNumPads; ++p)
    {
        CAPTURE(p);
        Membrum::PadConfig field;
        Membrum::State::applyPadSnapshot(raw.pads[static_cast<std::size_t>(p)], field);
        int clamped = -1;
        const auto want = Membrum::baseFromEffective(field, &clamped);
        CHECK(clamped == 0);
        const auto& got = pool.padConfig(p);
        for (const int f : {Membrum::kPadMaterial, Membrum::kPadSize, Membrum::kPadDecay,
                            Membrum::kPadDecaySkew, Membrum::kPadTSFilterCutoff,
                            Membrum::kPadModeInjectAmount, Membrum::kPadModeStretch,
                            Membrum::kPadTSPitchEnvStart, Membrum::kPadTSPitchEnvTime,
                            Membrum::kPadNoiseBurstDuration, Membrum::kPadCouplingAmount,
                            Membrum::kPadNonlinearCoupling})
        {
            CAPTURE(f);
            CHECK(fieldAt(got, f) == fieldAt(want, f));
        }
    }

    // The captured sound.
    for (const int16 note : {int16{36}, int16{38}})
    {
        CAPTURE(note);
        const auto cmp = compareFingerprints(
            fingerprintRender(renderLoaded(v5, note)),
            note == 36 ? fixtureFingerprint36() : fixtureFingerprint38());
        INFO("worst metric error " << cmp.worstMetricRelativeError << ", worst checkpoint error "
             << cmp.worstSampleError << " (" << cmp.detail << ")");
        CHECK(cmp.withinTolerance());
    }

    // Written as version 7, and byte-idempotent from there.
    const auto saved = stateBytes(*proc);
    CHECK(versionOf(saved) == 7);
    auto again = makeProcessor();
    REQUIRE(setStateBytes(*again, saved) == kResultOk);
    processBlock(*again, nullptr, nullptr);
    CHECK(stateBytes(*again) == saved);

    // Versions no release wrote are rejected and leave the state untouched.
    for (const int32 bad : {3, 4, 8})
    {
        CAPTURE(bad);
        auto blob = saved;
        setVersion(blob, bad);
        CHECK(setStateBytes(*again, blob) == kResultFalse);
        processBlock(*again, nullptr, nullptr);
        CHECK(stateBytes(*again) == saved);
    }

    shutdown(*again);
    shutdown(*proc);
}

TEST_CASE("Macro offsets: a version-5 pad preset loads unchanged but for its body damping",
          "[macro_mapper][macro_offsets][state]")
{
    std::array<Membrum::PadConfig, Membrum::kNumPads> pads;
    Membrum::DefaultKit::apply(pads);
    auto src = Membrum::State::toPadPresetSnapshot(pads[2]);
    src.sound[Membrum::kSlotMaterial] = 0.37;

    MemoryStream written;
    REQUIRE(Membrum::State::writePadPresetBlob(&written, src) == kResultOk);
    std::vector<char> bytes(written.getData(), written.getData() + written.getSize());
    CHECK(versionOf(bytes) == 7);

    for (const int32 v : {5, 6, 7})
    {
        CAPTURE(v);
        setVersion(bytes, v);
        MemoryStream in;
        in.write(bytes.data(), static_cast<int32>(bytes.size()), nullptr);
        in.seek(0, IBStream::kIBSeekSet, nullptr);
        Membrum::State::PadPresetSnapshot got;
        REQUIRE(Membrum::State::readPadPresetBlob(&in, got) == kResultOk);
        CHECK(got.exciterType == src.exciterType);
        CHECK(got.bodyModel == src.bodyModel);
        if (v == 7)
        {
            CHECK(got.sound == src.sound);
            continue;
        }
        // Fix plan T4.36: versions 5 and 6 were saved before the strike
        // ceiling; slot 60 (Body Trim, not in their layout) gets the migrated
        // trim, pinned in test_body_trim.cpp.
        auto rest = got.sound;
        rest[60] = src.sound[Membrum::kSlotBodyTrim];
        if (v == 6)
        {
            CHECK(rest == src.sound);
            continue;
        }
        // Fix plan T1.23: version 5 stored body damping as absolute values
        // (b1 = 0.2 + n * 49.8 s^-1, b3 = n * 1e-3 s); the read path
        // re-encodes slots 42 / 43 relative to the pad's derived law. Every
        // other slot reads unchanged.
        rest[42] = src.sound[Membrum::kSlotBodyDampingB1];
        rest[43] = src.sound[Membrum::kSlotBodyDampingB3];
        CHECK(rest == src.sound);
        Membrum::PadConfig played;
        Membrum::State::applyPadPresetSnapshot(src, played);
        const auto want = Membrum::Bodies::encodeLegacyBodyDamping(played, src.sound[Membrum::kSlotBodyDampingB1],
                                                                    src.sound[Membrum::kSlotBodyDampingB3]);
        CHECK(got.sound[Membrum::kSlotBodyDampingB1] == static_cast<double>(want.b1));
        CHECK(got.sound[Membrum::kSlotBodyDampingB3] == static_cast<double>(want.b3));
    }
    for (const int32 v : {3, 4, 8})
    {
        CAPTURE(v);
        setVersion(bytes, v);
        MemoryStream in;
        in.write(bytes.data(), static_cast<int32>(bytes.size()), nullptr);
        in.seek(0, IBStream::kIBSeekSet, nullptr);
        Membrum::State::PadPresetSnapshot got;
        CHECK(Membrum::State::readPadPresetBlob(&in, got) == kResultFalse);
    }
}

}} // namespace KRATE_UNITY_ID
