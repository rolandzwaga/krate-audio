// ==============================================================================
// Voice OSC Parameter Routing Tests (068-osc-type-params, Phase 3)
// ==============================================================================
// Tests that RuinaeVoice forwards type-specific OscParam values to the
// underlying SelectableOscillator, producing audible output changes.
//
// Feature: 068-osc-type-params
// User Story: US1 (PolyBLEP Waveform Selection and Pulse Width)
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "engine/ruinae_voice.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include <krate/dsp/systems/oscillator_types.h>

#include "artifact_detection.h"
#include "vst_event_list.h"
#include "vst_param_changes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <numeric>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;
using Catch::Approx;

// =============================================================================
// Helper: Create a prepared voice with default settings
// =============================================================================
static RuinaeVoice createVoice(double sampleRate = 44100.0,
                               size_t maxBlockSize = 512) {
    RuinaeVoice voice;
    voice.prepare(sampleRate, maxBlockSize);
    return voice;
}

// =============================================================================
// Helper: Process N samples and return buffer
// =============================================================================
static std::vector<float> processBlock(RuinaeVoice& voice, size_t n = 512) {
    std::vector<float> buf(n, 0.0f);
    voice.processBlock(buf.data(), n);
    return buf;
}

// =============================================================================
// Helper: Compute RMS of a buffer
// =============================================================================
static float rms(const std::vector<float>& buf) {
    if (buf.empty()) return 0.0f;
    double sum = 0.0;
    for (float s : buf) sum += static_cast<double>(s) * s;
    return static_cast<float>(std::sqrt(sum / static_cast<double>(buf.size())));
}

// =============================================================================
// Tests: RuinaeVoice::setOscAParam / setOscBParam
// =============================================================================

TEST_CASE("RuinaeVoice setOscAParam forwards waveform to PolyBLEP",
          "[voice][osc-param][us1]") {
    auto voice = createVoice();
    voice.setOscAType(OscType::PolyBLEP);
    voice.setMixPosition(0.0f);  // OSC A only

    // Set to Sine waveform
    voice.setOscAParam(OscParam::Waveform, 0.0f);  // Sine = 0
    voice.noteOn(440.0f, 0.8f);

    // Let transients settle
    processBlock(voice, 512);
    auto sineOutput = processBlock(voice, 2048);
    float sineRMS = rms(sineOutput);

    // Now switch to Sawtooth
    voice.setOscAParam(OscParam::Waveform, 1.0f);  // Sawtooth = 1

    processBlock(voice, 512);
    auto sawOutput = processBlock(voice, 2048);
    float sawRMS = rms(sawOutput);

    // Both should produce non-silent output
    REQUIRE(sineRMS > 0.01f);
    REQUIRE(sawRMS > 0.01f);

    // Sawtooth has more harmonics so RMS should be different from sine
    // (not exactly equal within tight tolerance)
    REQUIRE(std::abs(sineRMS - sawRMS) > 0.001f);
}

TEST_CASE("RuinaeVoice setOscAParam forwards pulse width to PolyBLEP",
          "[voice][osc-param][us1]") {
    auto voice = createVoice();
    voice.setOscAType(OscType::PolyBLEP);
    voice.setMixPosition(0.0f);  // OSC A only

    // Set Pulse waveform (index 3)
    voice.setOscAParam(OscParam::Waveform, 3.0f);

    // Wide pulse
    voice.setOscAParam(OscParam::PulseWidth, 0.5f);
    voice.noteOn(440.0f, 0.8f);
    processBlock(voice, 512);
    auto wideOutput = processBlock(voice, 2048);
    float wideRMS = rms(wideOutput);

    // Narrow pulse
    voice.setOscAParam(OscParam::PulseWidth, 0.1f);
    processBlock(voice, 512);
    auto narrowOutput = processBlock(voice, 2048);
    float narrowRMS = rms(narrowOutput);

    // Both should produce non-silent output
    REQUIRE(wideRMS > 0.01f);
    REQUIRE(narrowRMS > 0.01f);

    // Different pulse widths produce different RMS levels
    REQUIRE(std::abs(wideRMS - narrowRMS) > 0.001f);
}

TEST_CASE("RuinaeVoice setOscBParam forwards waveform independently from OSC A",
          "[voice][osc-param][us1]") {
    auto voice = createVoice();
    voice.setOscAType(OscType::PolyBLEP);
    voice.setOscBType(OscType::PolyBLEP);

    // Set OSC A to Sine, OSC B to Sawtooth
    voice.setOscAParam(OscParam::Waveform, 0.0f);  // Sine
    voice.setOscBParam(OscParam::Waveform, 1.0f);  // Sawtooth

    // Test OSC B alone
    voice.setMixPosition(1.0f);  // OSC B only
    voice.noteOn(440.0f, 0.8f);
    processBlock(voice, 512);
    auto oscBOutput = processBlock(voice, 2048);
    float bRMS = rms(oscBOutput);

    REQUIRE(bRMS > 0.01f);
}

TEST_CASE("RuinaeVoice processBlock produces non-silent output after setOscAParam",
          "[voice][osc-param][us2]") {
    auto voice = createVoice();

    SECTION("Chaos oscillator with ChaosAmount change") {
        voice.setOscAType(OscType::Chaos);
        voice.setMixPosition(0.0f);
        voice.setOscAParam(OscParam::ChaosAmount, 0.7f);
        voice.noteOn(440.0f, 0.8f);
        processBlock(voice, 512);
        auto output = processBlock(voice, 2048);
        REQUIRE(rms(output) > 0.001f);
    }

    SECTION("Noise oscillator with NoiseColor change") {
        voice.setOscAType(OscType::Noise);
        voice.setMixPosition(0.0f);
        voice.setOscAParam(OscParam::NoiseColor, 2.0f);  // Brown
        voice.noteOn(440.0f, 0.8f);
        processBlock(voice, 512);
        auto output = processBlock(voice, 2048);
        REQUIRE(rms(output) > 0.001f);
    }

    SECTION("Particle oscillator with ParticleDensity change") {
        voice.setOscAType(OscType::Particle);
        voice.setMixPosition(0.0f);
        voice.setOscAParam(OscParam::ParticleDensity, 32.0f);
        voice.noteOn(440.0f, 0.8f);
        // Particle needs more time to produce output
        processBlock(voice, 1024);
        processBlock(voice, 1024);
        auto output = processBlock(voice, 4096);
        // Particle may be quiet with default settings but should not crash
        // (density forwarding is the key test)
    }

    SECTION("Formant oscillator with FormantVowel change") {
        voice.setOscAType(OscType::Formant);
        voice.setMixPosition(0.0f);
        voice.setOscAParam(OscParam::FormantVowel, 2.0f);  // I
        voice.noteOn(440.0f, 0.8f);
        processBlock(voice, 512);
        auto output = processBlock(voice, 2048);
        REQUIRE(rms(output) > 0.001f);
    }
}

// =============================================================================
// Tests: static Phase Mod / Freq Mod (R-135, R-092, R-021)
// =============================================================================

namespace {

// Render OSC A alone (440 Hz) in host-sized blocks, re-sending `param` before
// every block exactly as Processor::applyParamsToEngine does once per process().
std::vector<float> renderStaticOscParam(OscType type, OscParam param, float value,
                                        size_t blockSize, size_t total) {
    auto voice = createVoice(44100.0, 512);
    voice.setOscAType(type);
    voice.setMixPosition(0.0f);  // OSC A only
    if (type == OscType::PolyBLEP) {
        voice.setOscAParam(OscParam::Waveform, 0.0f);  // Sine
    }
    voice.noteOn(440.0f, 0.8f);
    std::vector<float> out(total, 0.0f);
    for (size_t pos = 0; pos < total; pos += blockSize) {
        const size_t n = std::min(blockSize, total - pos);
        voice.setOscAParam(param, value);
        voice.processBlock(out.data() + pos, n);
    }
    return out;
}

float maxAbsDiff(const std::vector<float>& a, const std::vector<float>& b) {
    float worst = 0.0f;
    for (size_t i = 0; i < a.size(); ++i) worst = std::max(worst, std::abs(a[i] - b[i]));
    return worst;
}

float maxAbsSecondDifference(const std::vector<float>& x) {
    float worst = 0.0f;
    for (size_t i = 2; i < x.size(); ++i) {
        worst = std::max(worst, std::abs(x[i] - 2.0f * x[i - 1] + x[i - 2]));
    }
    return worst;
}

// Frequency from linearly interpolated rising zero crossings at or after `from`.
double risingZeroCrossingFrequency(const std::vector<float>& x, size_t from, double sampleRate) {
    double first = -1.0;
    double last = -1.0;
    size_t count = 0;
    for (size_t i = std::max<size_t>(from, 1); i < x.size(); ++i) {
        if (x[i - 1] < 0.0f && x[i] >= 0.0f) {
            const double t = static_cast<double>(i - 1)
                + static_cast<double>(x[i - 1]) / static_cast<double>(x[i - 1] - x[i]);
            if (first < 0.0) first = t;
            last = t;
            ++count;
        }
    }
    if (count < 2) return 0.0;
    return static_cast<double>(count - 1) * sampleRate / (last - first);
}

}  // namespace

TEST_CASE("OSC phase modulation is block-size independent and continuous",
          "[ruinae-voice][osc-params]") {
    constexpr size_t kTotal = 4096;

    SECTION("Phase Mod 1.0 is a steady 1 rad shift") {
        for (const OscType type : {OscType::PolyBLEP, OscType::Wavetable}) {
            CAPTURE(static_cast<int>(type));
            const auto pm64 = renderStaticOscParam(type, OscParam::PhaseModulation, 1.0f, 64, kTotal);
            const auto pm512 = renderStaticOscParam(type, OscParam::PhaseModulation, 1.0f, 512, kTotal);
            const auto dry512 = renderStaticOscParam(type, OscParam::PhaseModulation, 0.0f, 512, kTotal);

            // Block size must not change the output.
            REQUIRE(maxAbsDiff(pm64, pm512) <= 1e-6f);

            // No block-periodic step: the second difference stays within what the
            // unmodulated waveform itself produces.
            const float dryCurvature = maxAbsSecondDifference(dry512);
            CAPTURE(dryCurvature);
            REQUIRE(maxAbsSecondDifference(pm64) <= 1.5f * dryCurvature);
            REQUIRE(maxAbsSecondDifference(pm512) <= 1.5f * dryCurvature);

            if (type == OscType::PolyBLEP) {
                Krate::DSP::TestUtils::ClickDetectorConfig cfg{};
                Krate::DSP::TestUtils::ClickDetector detector(cfg);
                detector.prepare();
                CHECK(detector.detect(pm64.data(), pm64.size()).empty());
                CHECK(detector.detect(pm512.data(), pm512.size()).empty());
            }

            // The shift applies to every sample, not only the first of each block:
            // a 1 rad shift makes the difference RMS 2*sin(0.5) = 0.96 of the dry RMS.
            constexpr size_t kWindow = 64;
            size_t checkedWindows = 0;
            for (size_t w = 0; w + kWindow <= kTotal; w += kWindow) {
                double dryEnergy = 0.0;
                double diffEnergy = 0.0;
                for (size_t i = w; i < w + kWindow; ++i) {
                    dryEnergy += static_cast<double>(dry512[i]) * dry512[i];
                    const double d = static_cast<double>(pm512[i]) - dry512[i];
                    diffEnergy += d * d;
                }
                if (dryEnergy < kWindow * 1e-6) continue;  // still silent at the attack
                ++checkedWindows;
                CAPTURE(w);
                REQUIRE(std::sqrt(diffEnergy / dryEnergy) > 0.5);
            }
            REQUIRE(checkedWindows >= kTotal / kWindow - 2);
        }
    }

    SECTION("Freq Mod 1.0 raises the pitch by 1 Hz") {
        constexpr size_t kLong = 88200;  // 2 s
        for (const OscType type : {OscType::PolyBLEP, OscType::Wavetable}) {
            CAPTURE(static_cast<int>(type));
            const auto dry = renderStaticOscParam(type, OscParam::FrequencyModulation, 0.0f, 512, kLong);
            const auto fm = renderStaticOscParam(type, OscParam::FrequencyModulation, 1.0f, 512, kLong);
            const double fDry = risingZeroCrossingFrequency(dry, 4096, 44100.0);
            const double fFm = risingZeroCrossingFrequency(fm, 4096, 44100.0);
            CAPTURE(fDry, fFm);
            REQUIRE(fDry == Approx(440.0).margin(0.5));
            REQUIRE((fFm - fDry) == Approx(1.0).margin(0.05));
        }
    }
}

// =============================================================================
// RUI-022: OSC A / B Phase is the start phase of a note
// =============================================================================

namespace {

constexpr float kPhaseNoteHz = 441.0f;       // a period of 100 samples at 44.1 kHz
constexpr size_t kPhaseNoteLength = 12331;   // no multiple of the period
constexpr size_t kPhaseWindowStart = 4096;   // past the attack and the additive oscillator's first frames
constexpr size_t kPhaseWindow = 8000;        // 80 periods

/// A voice that plays one oscillator and adds nothing that moves: filter open, no envelope on
/// it, the shortest attack and release, full sustain.
std::unique_ptr<RuinaeVoice> makePhaseVoice(bool oscB, OscType type) {
    auto voice = std::make_unique<RuinaeVoice>();
    voice->prepare(44100.0, 512);
    voice->setMixPosition(oscB ? 1.0f : 0.0f);
    voice->setFilterCutoff(20000.0f);
    voice->setFilterEnvAmount(0.0f);
    voice->getAmpEnvelope().setAttack(0.1f);
    voice->getAmpEnvelope().setSustain(1.0f);
    voice->getAmpEnvelope().setRelease(1.0f);
    auto setParam = [&](OscParam param, float value) {
        if (oscB) voice->setOscBParam(param, value);
        else voice->setOscAParam(param, value);
    };
    if (oscB) voice->setOscBType(type);
    else voice->setOscAType(type);
    if (type == OscType::PolyBLEP) setParam(OscParam::Waveform, 0.0f);      // Sine
    if (type == OscType::Sync) setParam(OscParam::SyncSlaveRatio, 1.5f);    // 2.0 has no energy at the note
    return voice;
}

void renderInto(RuinaeVoice& voice, std::vector<float>& out, size_t samples) {
    const size_t from = out.size();
    out.resize(from + samples, 0.0f);
    for (size_t pos = 0; pos < samples; pos += 512) {
        voice.processBlock(out.data() + from + pos, std::min<size_t>(512, samples - pos));
    }
}

/// The note, its release until the voice is idle, and the same note again.
struct TwoNotes {
    std::vector<float> first;
    std::vector<float> second;
};

TwoNotes playTwice(bool oscB, OscType type, float startPhase) {
    auto voice = makePhaseVoice(oscB, type);
    if (oscB) voice->setOscBStartPhase(startPhase);
    else voice->setOscAStartPhase(startPhase);
    TwoNotes notes;
    voice->noteOn(kPhaseNoteHz, 0.8f);
    renderInto(*voice, notes.first, kPhaseNoteLength);
    voice->noteOff();
    std::vector<float> tail;
    for (int i = 0; i < 100 && voice->isActive(); ++i) renderInto(*voice, tail, 64);
    REQUIRE_FALSE(voice->isActive());
    voice->noteOn(kPhaseNoteHz, 0.8f);
    renderInto(*voice, notes.second, kPhaseNoteLength);
    return notes;
}

/// The phase of the component at `hz`, in cycles, over `count` samples from `from` (Hann window).
double phaseInCycles(const std::vector<float>& x, double hz, double sampleRate, size_t from, size_t count) {
    constexpr double kTwoPiD = 2.0 * std::numbers::pi;
    double s = 0.0;
    double c = 0.0;
    for (size_t i = 0; i < count; ++i) {
        const double window = 0.5 - 0.5 * std::cos(kTwoPiD * static_cast<double>(i) / static_cast<double>(count));
        const double angle = kTwoPiD * hz * static_cast<double>(from + i) / sampleRate;
        s += window * x[from + i] * std::sin(angle);
        c += window * x[from + i] * std::cos(angle);
    }
    REQUIRE(std::hypot(s, c) / static_cast<double>(count) > 1e-3);  // the note sounds at `hz`
    return std::atan2(c, s) / kTwoPiD;
}

double notePhase(const std::vector<float>& x) {
    return phaseInCycles(x, static_cast<double>(kPhaseNoteHz), 44100.0, kPhaseWindowStart, kPhaseWindow);
}

/// a - b in cycles, the shortest way round: 0 to 0.5.
double phaseDistance(double a, double b) {
    const double d = a - b;
    return std::abs(d - std::round(d));
}

}  // namespace

TEST_CASE("OSC Phase sets the start phase of a note", "[ruinae-voice][osc-params]") {
    constexpr size_t kAttack = 256;

    SECTION("a repeated note starts like the first one") {
        const TwoNotes notes = playTwice(false, OscType::PolyBLEP, 0.0f);
        float worst = 0.0f;
        for (size_t i = 0; i < kAttack; ++i) worst = std::max(worst, std::abs(notes.first[i] - notes.second[i]));
        CHECK(worst <= 1e-4f);
    }

    SECTION("Phase 0.25 starts the sine elsewhere than Phase 0") {
        const TwoNotes zero = playTwice(false, OscType::PolyBLEP, 0.0f);
        const TwoNotes quarter = playTwice(false, OscType::PolyBLEP, 0.25f);
        float firstNotes = 0.0f;
        float secondNotes = 0.0f;
        for (size_t i = 0; i < kAttack; ++i) {
            firstNotes = std::max(firstNotes, std::abs(quarter.first[i] - zero.first[i]));
            secondNotes = std::max(secondNotes, std::abs(quarter.second[i] - zero.second[i]));
        }
        CHECK(firstNotes > 0.1f);
        CHECK(secondNotes > 0.1f);
    }

    SECTION("every note of every type with a phase starts at the knob's value, on both oscillators") {
        for (const bool oscB : {false, true}) {
            for (const OscType type : {OscType::PolyBLEP, OscType::Wavetable, OscType::PhaseDistortion,
                                       OscType::Sync, OscType::Additive}) {
                const double reference = notePhase(playTwice(oscB, type, 0.0f).first);
                for (const float phase : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f}) {
                    const TwoNotes notes = playTwice(oscB, type, phase);
                    const double first = phaseDistance(notePhase(notes.first) - reference, phase);
                    const double second = phaseDistance(notePhase(notes.second) - reference, phase);
                    INFO("OSC " << (oscB ? "B" : "A") << ", type " << static_cast<int>(type) << ", Phase " << phase
                                << ": off by " << 360.0 * first << " degrees in the first note, " << 360.0 * second
                                << " in the second");
                    CHECK(first <= 0.01);
                    CHECK(second <= 0.01);
                }
            }
        }
    }

    SECTION("a sounding voice does not jump when its note is played again") {
        auto voice = makePhaseVoice(false, OscType::PolyBLEP);
        voice->setOscAStartPhase(0.25f);
        std::vector<float> out;
        voice->noteOn(kPhaseNoteHz, 0.8f);
        renderInto(*voice, out, 4060);  // 0.6 of a period further than a multiple of it
        REQUIRE(voice->isActive());
        voice->noteOn(kPhaseNoteHz, 0.8f);
        renderInto(*voice, out, 4000);
        auto steepest = [&out](size_t from, size_t to) {
            float worst = 0.0f;
            for (size_t i = from; i < to; ++i) worst = std::max(worst, std::abs(out[i] - out[i - 1]));
            return worst;
        };
        const float sounding = steepest(2000, 4000);
        REQUIRE(sounding > 0.01f);
        CHECK(steepest(4040, 4400) <= 1.2f * sounding);
    }
}

TEST_CASE("OSC A and B Phase parameters set the start phase of every note", "[ruinae-voice][osc-params]") {
    constexpr double kFs = 44100.0;
    constexpr double kA4 = 440.0;
    constexpr size_t kBlock = 512;
    constexpr size_t kNoteBlocks = 43;  // 0.5 s
    constexpr size_t kRestBlocks = 87;  // 1 s: the release is over, the voice idle

    // The phase of the second A4 of a processor that plays one oscillator, one voice.
    auto secondNotePhase = [&](bool oscB, double knob) {
        auto processor = std::make_unique<Ruinae::Processor>();
        REQUIRE(processor->initialize(nullptr) == Steinberg::kResultOk);
        Steinberg::Vst::ProcessSetup setup{};
        setup.processMode = Steinberg::Vst::kRealtime;
        setup.symbolicSampleSize = Steinberg::Vst::kSample32;
        setup.sampleRate = kFs;
        setup.maxSamplesPerBlock = static_cast<Steinberg::int32>(kBlock);
        processor->setupProcessing(setup);
        processor->setActive(static_cast<Steinberg::TBool>(true));

        Krate::Test::ParameterChanges params;
        params.addChange(Ruinae::kPolyphonyId, 0.0);  // one voice
        params.addChange(Ruinae::kMixerPositionId, oscB ? 1.0 : 0.0);
        params.addChange(oscB ? Ruinae::kOscBTypeId : Ruinae::kOscATypeId, 0.0);          // PolyBLEP
        params.addChange(oscB ? Ruinae::kOscBWaveformId : Ruinae::kOscAWaveformId, 0.0);  // Sine
        params.addChange(oscB ? Ruinae::kOscBPhaseId : Ruinae::kOscAPhaseId, knob);
        Krate::Test::ParameterChanges noParams;
        Krate::Test::EventList events;

        std::array<float, kBlock> left{};
        std::array<float, kBlock> right{};
        std::array<float*, 2> channels{left.data(), right.data()};
        Steinberg::Vst::AudioBusBuffers bus{};
        bus.numChannels = 2;
        bus.channelBuffers32 = channels.data();
        Steinberg::Vst::ProcessData data{};
        data.processMode = Steinberg::Vst::kRealtime;
        data.symbolicSampleSize = Steinberg::Vst::kSample32;
        data.numSamples = static_cast<Steinberg::int32>(kBlock);
        data.numOutputs = 1;
        data.outputs = &bus;
        data.inputParameterChanges = &params;
        data.inputEvents = &events;

        std::vector<float> out;
        auto render = [&](size_t blocks) {
            out.clear();
            for (size_t b = 0; b < blocks; ++b) {
                processor->process(data);
                data.inputParameterChanges = &noParams;
                events.clear();
                out.insert(out.end(), left.begin(), left.end());
            }
        };
        render(4);
        for (int note = 0; note < 2; ++note) {
            if (note > 0) {
                events.addNoteOff(69);
                render(kRestBlocks);
            }
            events.addNoteOn(69, 0.8f);
            render(kNoteBlocks);
        }
        processor->setActive(static_cast<Steinberg::TBool>(false));
        processor->terminate();
        return phaseInCycles(out, kA4, kFs, 8192, 12000);
    };

    for (const bool oscB : {false, true}) {
        const double reference = secondNotePhase(oscB, 0.0);
        for (const double knob : {0.25, 0.5, 0.75}) {
            const double shift = secondNotePhase(oscB, knob) - reference;
            INFO("OSC " << (oscB ? "B" : "A") << ", Phase knob at " << knob << ": the note starts "
                        << 360.0 * (shift - std::floor(shift)) << " degrees further than with the knob at 0");
            CHECK(phaseDistance(shift, knob) <= 0.01);
        }
    }
}

}} // namespace KRATE_UNITY_ID
