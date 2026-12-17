// ==============================================================================
// test_default_kit.cpp -- Phase 4 GM Default Kit Template Tests (T020)
// ==============================================================================
// FR-030: All 32 pads initialized with GM-inspired defaults on first load
// FR-031: 6 template archetypes (Kick, Snare, Tom, Hat, Cymbal, Perc)
// FR-032: Choke group 1 for hats (MIDI 42, 44, 46)
// FR-033: Tom pads have progressively increasing Size values
// SC-009: Default kit produces recognizable drum sounds
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "dsp/pad_config.h"
#include "dsp/default_kit.h"
#include "dsp/exciter_type.h"
#include "dsp/body_model_type.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "membrum_processor_rig.h"

#include "vst_event_list.h"
#include "vst_param_changes.h"

#include "pluginterfaces/vst/ivstaudioprocessor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <krate/dsp/core/db_utils.h>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Membrum;
using Catch::Approx;

// Helper: pad index from MIDI note
static constexpr int pad(int midiNote) { return midiNote - 36; }

// NaN/Inf check that survives -ffast-math: the shared detail::isFinite reads the bits through db_utils.h's
// barrier. A local memcpy + mask (this helper's old body) is folded to "finite" by newer Apple clang.
static bool isFiniteBits(float v)
{
    return ::Krate::DSP::detail::isFinite(v);
}

TEST_CASE("DefaultKit::apply initializes all 32 pads", "[default_kit]")
{
    std::array<PadConfig, kNumPads> pads{};
    DefaultKit::apply(pads);

    SECTION("All 32 pads have finite core parameters")
    {
        for (int i = 0; i < kNumPads; ++i) {
            INFO("Pad index: " << i);
            REQUIRE(isFiniteBits(pads[i].material));
            REQUIRE(isFiniteBits(pads[i].size));
            REQUIRE(isFiniteBits(pads[i].decay));
            REQUIRE(isFiniteBits(pads[i].strikePosition));
            REQUIRE(isFiniteBits(pads[i].level));
        }
    }

    SECTION("All 32 pads have valid enum ranges")
    {
        for (int i = 0; i < kNumPads; ++i) {
            INFO("Pad index: " << i);
            // The enums are unsigned, so only the upper bound can fail (GCC -Wtype-limits on a >= 0 check).
            REQUIRE(static_cast<int>(pads[i].exciterType) < static_cast<int>(ExciterType::kCount));
            REQUIRE(static_cast<int>(pads[i].bodyModel) < static_cast<int>(BodyModelType::kCount));
        }
    }

    SECTION("All 32 pads have outputBus = 0 (main)")
    {
        for (int i = 0; i < kNumPads; ++i) {
            INFO("Pad index: " << i);
            REQUIRE(pads[i].outputBus == 0);
        }
    }
}

// ---------------------------------------------------------------------------
// FR-031: Kick template (Pad 1 = MIDI 36)
// ---------------------------------------------------------------------------
TEST_CASE("DefaultKit Kick template - pad 0 (MIDI 36)", "[default_kit]")
{
    std::array<PadConfig, kNumPads> pads{};
    DefaultKit::apply(pads);

    const auto& kick = pads[pad(36)];
    REQUIRE(kick.exciterType == ExciterType::Impulse);
    REQUIRE(kick.bodyModel == BodyModelType::Membrane);
    REQUIRE(kick.material == Approx(0.3f).margin(0.01f));
    REQUIRE(kick.size == Approx(0.8f).margin(0.01f));
    REQUIRE(kick.decay == Approx(0.3f).margin(0.01f));
    REQUIRE(kick.strikePosition == Approx(0.3f).margin(0.01f));
    REQUIRE(kick.level == Approx(0.8f).margin(0.01f));

    // Pitch envelope: 160->50Hz, 20ms (normalized values)
    // Hz = 20 * pow(100, normalized), so normalized = log(Hz/20)/log(100)
    // 160 Hz -> log(8)/log(100) = 0.4515
    // 50 Hz  -> log(2.5)/log(100) = 0.1990
    // 20 ms  -> 20/500 = 0.04
    REQUIRE(kick.tsPitchEnvStart > 0.0f);  // pitch env is enabled
    REQUIRE(kick.tsPitchEnvEnd > 0.0f);
    REQUIRE(kick.tsPitchEnvTime > 0.0f);

    REQUIRE(kick.chokeGroup == 0);
}

// ---------------------------------------------------------------------------
// FR-031: Snare template (Pad 3 = MIDI 38, Pad 5 = MIDI 40)
// ---------------------------------------------------------------------------
TEST_CASE("DefaultKit Snare template - pad 2 (MIDI 38)", "[default_kit]")
{
    std::array<PadConfig, kNumPads> pads{};
    DefaultKit::apply(pads);

    const auto& snare = pads[pad(38)];
    // Snare-body Fix B (INVESTIGATION-snare-body): the snare is now struck with
    // a coherent Impulse (was NoiseBurst, which under-drove the body and made
    // the snare read as a hi-hat).
    REQUIRE(snare.exciterType == ExciterType::Impulse);
    REQUIRE(snare.bodyModel == BodyModelType::Membrane);
    REQUIRE(snare.material == Approx(0.5f).margin(0.01f));
    // Fix A: Size 0.4 -> f0 ~199 Hz (measured 14" (0,1) mode), was 0.5 (~158 Hz).
    REQUIRE(snare.size == Approx(0.4f).margin(0.01f));
    // Snare-body fix: short "tat" body (decay 0.13 + b1 override) so the wire
    // buzz carries the tail instead of a sustained tone.
    REQUIRE(snare.decay == Approx(0.13f).margin(0.01f));
    REQUIRE(snare.noiseLayerGain == Approx(6.2f).margin(0.01f));
    // Wire coupling: buzz partially tracks the head (dies with body / chokes).
    REQUIRE(snare.wireCoupling == Approx(0.45f).margin(0.01f));
    REQUIRE(snare.level == Approx(0.8f).margin(0.01f));

    // NoiseBurstDuration kept as a seed value (Impulse ignores it):
    // 8ms -> normalized = (8-2)/13 = 0.461538
    REQUIRE(snare.noiseBurstDuration == Approx(0.461538f).margin(0.01f));

    REQUIRE(snare.chokeGroup == 0);
}

TEST_CASE("DefaultKit Electric Snare - pad 4 (MIDI 40)", "[default_kit]")
{
    std::array<PadConfig, kNumPads> pads{};
    DefaultKit::apply(pads);

    const auto& snare2 = pads[pad(40)];
    // Snare-body Fix B: Impulse strike (was NoiseBurst).
    REQUIRE(snare2.exciterType == ExciterType::Impulse);
    REQUIRE(snare2.bodyModel == BodyModelType::Membrane);
    REQUIRE(snare2.chokeGroup == 0);
}

// ---------------------------------------------------------------------------
// FR-031: Hat template (Pads 7, 9, 11 = MIDI 42, 44, 46)
// FR-032: Hats in choke group 1
// ---------------------------------------------------------------------------
TEST_CASE("DefaultKit Hat template - closed hat pad 6 (MIDI 42)", "[default_kit]")
{
    std::array<PadConfig, kNumPads> pads{};
    DefaultKit::apply(pads);

    const auto& hat = pads[pad(42)];
    REQUIRE(hat.exciterType == ExciterType::NoiseBurst);
    REQUIRE(hat.bodyModel == BodyModelType::NoiseBody);
    REQUIRE(hat.material == Approx(0.9f).margin(0.01f));
    REQUIRE(hat.size == Approx(0.15f).margin(0.01f));
    REQUIRE(hat.decay == Approx(0.1f).margin(0.01f));
    REQUIRE(hat.level == Approx(0.8f).margin(0.01f));

    // NoiseBurstDuration = 3ms -> normalized = (3-2)/13 = 0.076923
    REQUIRE(hat.noiseBurstDuration == Approx(0.076923f).margin(0.01f));
}

TEST_CASE("DefaultKit Hat choke group 1 - MIDI 42, 44, 46", "[default_kit]")
{
    std::array<PadConfig, kNumPads> pads{};
    DefaultKit::apply(pads);

    REQUIRE(pads[pad(42)].chokeGroup == 1);  // Closed hi-hat
    REQUIRE(pads[pad(44)].chokeGroup == 1);  // Pedal hi-hat
    REQUIRE(pads[pad(46)].chokeGroup == 1);  // Open hi-hat
}

// T2.7 (MB-116): the default kit is installed through the canonical kit
// apply, which also fills the choke table the note-on reads. Before the fix
// only cfg.chokeGroup was set, so on a fresh instance (no setState) the closed
// hat did not cut the open hat: -23.79 dB 20 ms after the choke (audit probe
// choke:openhat46-by-42), against -175 dB after setState(getState()).
TEST_CASE("DefaultKit: hi-hats choke on a fresh instance (FR-032)", "[default_kit][choke]")
{
    using namespace Steinberg;
    using namespace Steinberg::Vst;

    constexpr double kSR = 48000.0;
    constexpr int    kBS = 32;
    constexpr int    kChokeAt = 9600;   // 200 ms
    constexpr int    kWin     = 960;    // 20 ms
    constexpr int    kTotal   = kChokeAt + 2 * kWin;

    Processor proc;
    REQUIRE(proc.initialize(nullptr) == kResultOk);

    // The fresh instance plays exactly the default kit (same sound as before).
    std::array<PadConfig, kNumPads> expected{};
    DefaultKit::apply(expected);
    for (int i = 0; i < kNumPads; ++i)
    {
        INFO("pad " << i);
        CHECK(proc.voicePoolForTest().padConfig(i) == expected[static_cast<std::size_t>(i)]);
    }

    ProcessSetup setup{};
    setup.processMode        = kRealtime;
    setup.symbolicSampleSize = kSample32;
    setup.maxSamplesPerBlock = kBS;
    setup.sampleRate         = kSR;
    REQUIRE(proc.setupProcessing(setup) == kResultOk);
    REQUIRE(proc.setActive(true) == kResultOk);

    std::array<float, kBS> left{};
    std::array<float, kBS> right{};
    Membrum::TestRig::OutputBuses bus(left.data(), right.data(), kBS);
    Krate::Test::EventList events;
    Krate::Test::ParameterChanges params;
    ProcessData data{};
    data.processMode           = kRealtime;
    data.symbolicSampleSize    = kSample32;
    data.numSamples            = kBS;
    bus.attach(data);
    data.inputParameterChanges = &params;
    data.inputEvents           = &events;

    std::vector<float> out;
    out.reserve(static_cast<std::size_t>(kTotal));
    for (int start = 0; start < kTotal; start += kBS)
    {
        if (start == 0)
        {
            // Closed hat silent, so the window after the choke holds only
            // what is left of the open hat.
            params.addChange(static_cast<ParamID>(padParamId(pad(42), kPadLevel)), 0.0);
            events.addNoteOn(46, 1.0f, 0);
        }
        if (start == kChokeAt)
            events.addNoteOn(42, 1.0f, 0);
        left.fill(0.0f);
        right.fill(0.0f);
        REQUIRE(proc.process(data) == kResultOk);
        events.clear();
        params.clear();
        for (int s = 0; s < kBS; ++s)
            out.push_back(0.5f * (left[static_cast<std::size_t>(s)]
                                  + right[static_cast<std::size_t>(s)]));
    }

    auto rmsDb = [&out](int from, int count) {
        double sum = 0.0;
        for (int s = from; s < from + count; ++s)
            sum += static_cast<double>(out[static_cast<std::size_t>(s)])
                 * static_cast<double>(out[static_cast<std::size_t>(s)]);
        return 10.0 * std::log10(std::max(sum / count, 1e-30));
    };
    const double before = rmsDb(kChokeAt - kWin, kWin);
    const double after  = rmsDb(kChokeAt + kWin, kWin);
    INFO("open hat before the choke " << before << " dB, 20 ms after " << after << " dB");
    REQUIRE(before > -90.0);           // the open hat still rings (about -65 dB)
    CHECK(after <= before - 60.0);

    REQUIRE(proc.setActive(false) == kResultOk);
    REQUIRE(proc.terminate() == kResultOk);
}

TEST_CASE("DefaultKit non-hat pads have choke group 0", "[default_kit]")
{
    std::array<PadConfig, kNumPads> pads{};
    DefaultKit::apply(pads);

    for (int note = 36; note <= 67; ++note) {
        if (note == 42 || note == 44 || note == 46)
            continue;  // skip hats
        INFO("MIDI note: " << note);
        REQUIRE(pads[pad(note)].chokeGroup == 0);
    }
}

// ---------------------------------------------------------------------------
// FR-031: Cymbal template (MIDI 49, 51, 52, 53, 55, 57, 59)
// ---------------------------------------------------------------------------
TEST_CASE("DefaultKit Cymbal template - crash pad 13 (MIDI 49)", "[default_kit]")
{
    std::array<PadConfig, kNumPads> pads{};
    DefaultKit::apply(pads);

    const auto& cymbal = pads[pad(49)];
    REQUIRE(cymbal.exciterType == ExciterType::NoiseBurst);
    REQUIRE(cymbal.bodyModel == BodyModelType::NoiseBody);
    REQUIRE(cymbal.material == Approx(0.95f).margin(0.01f));
    REQUIRE(cymbal.size == Approx(0.3f).margin(0.01f));
    REQUIRE(cymbal.decay == Approx(0.8f).margin(0.01f));
    REQUIRE(cymbal.level == Approx(0.8f).margin(0.01f));

    // NoiseBurstDuration = 10ms -> normalized = (10-2)/13 = 0.615385
    REQUIRE(cymbal.noiseBurstDuration == Approx(0.615385f).margin(0.01f));

    REQUIRE(cymbal.chokeGroup == 0);
}

// ---------------------------------------------------------------------------
// FR-031: Perc template (MIDI 37, 39, 54, 56, 58, 60-67)
// ---------------------------------------------------------------------------
TEST_CASE("DefaultKit Perc template - side stick pad 1 (MIDI 37)", "[default_kit]")
{
    std::array<PadConfig, kNumPads> pads{};
    DefaultKit::apply(pads);

    const auto& perc = pads[pad(37)];
    REQUIRE(perc.exciterType == ExciterType::Mallet);
    REQUIRE(perc.bodyModel == BodyModelType::Plate);
    REQUIRE(perc.material == Approx(0.7f).margin(0.01f));
    REQUIRE(perc.size == Approx(0.3f).margin(0.01f));
    REQUIRE(perc.decay == Approx(0.3f).margin(0.01f));
    REQUIRE(perc.level == Approx(0.8f).margin(0.01f));
    REQUIRE(perc.chokeGroup == 0);
}

// ---------------------------------------------------------------------------
// FR-033: Tom pads have progressively increasing Size values
// High Tom (50) Size=0.4, Hi-Mid Tom (48) Size=0.45, Low-Mid Tom (47) Size=0.5,
// Low Tom (45) Size=0.6, High Floor Tom (43) Size=0.7, Low Floor Tom (41) Size=0.8
// ---------------------------------------------------------------------------
TEST_CASE("DefaultKit Tom size progression (FR-033)", "[default_kit]")
{
    std::array<PadConfig, kNumPads> pads{};
    DefaultKit::apply(pads);

    // All toms should use Mallet + Membrane
    const int tomNotes[] = {41, 43, 45, 47, 48, 50};
    for (int note : tomNotes) {
        INFO("MIDI note: " << note);
        REQUIRE(pads[pad(note)].exciterType == ExciterType::Mallet);
        REQUIRE(pads[pad(note)].bodyModel == BodyModelType::Membrane);
        REQUIRE(pads[pad(note)].decay == Approx(0.5f).margin(0.01f));
        REQUIRE(pads[pad(note)].material == Approx(0.4f).margin(0.01f));
    }

    // Specific size values per FR-033
    REQUIRE(pads[pad(50)].size == Approx(0.4f).margin(0.01f));   // High Tom
    REQUIRE(pads[pad(48)].size == Approx(0.45f).margin(0.01f));  // Hi-Mid Tom
    REQUIRE(pads[pad(47)].size == Approx(0.5f).margin(0.01f));   // Low-Mid Tom
    REQUIRE(pads[pad(45)].size == Approx(0.6f).margin(0.01f));   // Low Tom
    REQUIRE(pads[pad(43)].size == Approx(0.7f).margin(0.01f));   // High Floor Tom
    REQUIRE(pads[pad(41)].size == Approx(0.8f).margin(0.01f));   // Low Floor Tom

    // Verify progressive ordering: higher MIDI note = smaller Size
    REQUIRE(pads[pad(50)].size < pads[pad(48)].size);
    REQUIRE(pads[pad(48)].size < pads[pad(47)].size);
    REQUIRE(pads[pad(47)].size < pads[pad(45)].size);
    REQUIRE(pads[pad(45)].size < pads[pad(43)].size);
    REQUIRE(pads[pad(43)].size < pads[pad(41)].size);
}

// ---------------------------------------------------------------------------
// FR-031: Tom template base parameters
// ---------------------------------------------------------------------------
TEST_CASE("DefaultKit Tom template base parameters", "[default_kit]")
{
    std::array<PadConfig, kNumPads> pads{};
    DefaultKit::apply(pads);

    // All toms keep strikePosition=0.3. Tom-depth Fix D grades level DOWN with
    // size (bigger tom = louder/weightier) to counteract the per-voice peak
    // normalizer that otherwise makes the floor tom the quietest body of the
    // row. Per-pad levels: MIDI 41/43/45/47/48/50 -> 0.95/0.88/0.82/0.76/0.71/0.67.
    struct TomLvl { int note; float level; };
    const TomLvl toms[] = {
        {41, 0.95f}, {43, 0.88f}, {45, 0.82f},
        {47, 0.76f}, {48, 0.71f}, {50, 0.67f},
    };
    for (const auto& t : toms) {
        INFO("MIDI note: " << t.note);
        REQUIRE(pads[pad(t.note)].strikePosition == Approx(0.3f).margin(0.01f));
        REQUIRE(pads[pad(t.note)].level == Approx(t.level).margin(0.01f));
    }
    // Bigger tom is louder (monotonic across the row, floor -> high).
    REQUIRE(pads[pad(41)].level > pads[pad(50)].level);
}

// ---------------------------------------------------------------------------
// FR-030: All tone shaper params are finite across all 32 pads
// ---------------------------------------------------------------------------
TEST_CASE("DefaultKit all parameters finite across all 32 pads", "[default_kit]")
{
    std::array<PadConfig, kNumPads> pads{};
    DefaultKit::apply(pads);

    for (int i = 0; i < kNumPads; ++i) {
        INFO("Pad index: " << i);
        REQUIRE(isFiniteBits(pads[i].tsFilterCutoff));
        REQUIRE(isFiniteBits(pads[i].tsFilterResonance));
        REQUIRE(isFiniteBits(pads[i].tsFilterEnvAmount));
        REQUIRE(isFiniteBits(pads[i].tsDriveAmount));
        REQUIRE(isFiniteBits(pads[i].tsFoldAmount));
        REQUIRE(isFiniteBits(pads[i].tsPitchEnvStart));
        REQUIRE(isFiniteBits(pads[i].tsPitchEnvEnd));
        REQUIRE(isFiniteBits(pads[i].tsPitchEnvTime));
        REQUIRE(isFiniteBits(pads[i].modeStretch));
        REQUIRE(isFiniteBits(pads[i].decaySkew));
        REQUIRE(isFiniteBits(pads[i].modeInjectAmount));
        REQUIRE(isFiniteBits(pads[i].nonlinearCoupling));
        REQUIRE(isFiniteBits(pads[i].fmRatio));
        REQUIRE(isFiniteBits(pads[i].feedbackAmount));
        REQUIRE(isFiniteBits(pads[i].noiseBurstDuration));
        REQUIRE(isFiniteBits(pads[i].frictionPressure));
    }
}

}} // namespace KRATE_UNITY_ID
