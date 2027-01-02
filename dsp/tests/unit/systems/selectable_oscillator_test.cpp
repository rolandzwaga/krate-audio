// ==============================================================================
// Tests: SelectableOscillator
// ==============================================================================
// Unit tests for the variant-based oscillator wrapper with lazy initialization.
//
// Feature: 041-ruinae-voice-architecture (User Story 3)
// Test-First: Constitution Principle XII
// ==============================================================================

#include <krate/dsp/systems/selectable_oscillator.h>
#include <krate/dsp/systems/oscillator_types.h>
#include <krate/dsp/systems/voice_mod_types.h>
#include <krate/dsp/primitives/fft.h>
#include <krate/dsp/core/math_constants.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <atomic>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <iomanip>
#include <numbers>
#include <numeric>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using Catch::Approx;
using namespace Krate::DSP;

// =============================================================================
// Helpers
// =============================================================================

namespace {

/// @brief Compute RMS of a buffer.
float computeRMS(const float* buffer, size_t numSamples) {
    if (numSamples == 0) return 0.0f;
    double sumSq = 0.0;
    for (size_t i = 0; i < numSamples; ++i) {
        sumSq += static_cast<double>(buffer[i]) * static_cast<double>(buffer[i]);
    }
    return static_cast<float>(std::sqrt(sumSq / static_cast<double>(numSamples)));
}

/// @brief Convert linear RMS to dBFS.
float rmsToDbfs(float rms) {
    if (rms <= 0.0f) return -200.0f;
    return 20.0f * std::log10(rms);
}

constexpr double kSampleRate = 44100.0;
constexpr size_t kBlockSize = 512;

} // anonymous namespace

// =============================================================================
// Phase 2: Enumeration Verification (T002)
// =============================================================================

TEST_CASE("DSP types: enum sizes", "[dsp_types]") {
    STATIC_REQUIRE(static_cast<uint8_t>(OscType::NumTypes) == 10);
    STATIC_REQUIRE(static_cast<uint8_t>(VoiceModSource::NumSources) == 8);
    STATIC_REQUIRE(static_cast<uint8_t>(VoiceModDest::NumDestinations) == 10);
}

// =============================================================================
// Default Construction
// =============================================================================

TEST_CASE("SelectableOscillator: default construction produces PolyBLEP type",
          "[selectable_oscillator]") {
    SelectableOscillator osc;
    REQUIRE(osc.getActiveType() == OscType::PolyBLEP);
}

// =============================================================================
// All 10 Types Produce Non-Zero Output (SC-005)
// =============================================================================

TEST_CASE("SelectableOscillator: all 10 types produce non-zero output after prepare",
          "[selectable_oscillator][sc005]") {
    // Process 1 second of audio at 440 Hz for each type
    constexpr size_t kOneSec = 44100;
    constexpr size_t kChunkSize = 512;

    SelectableOscillator osc;
    osc.prepare(kSampleRate, kChunkSize);
    osc.setFrequency(440.0f);

    const std::array<OscType, 10> allTypes = {
        OscType::PolyBLEP,
        OscType::Wavetable,
        OscType::PhaseDistortion,
        OscType::Sync,
        OscType::Additive,
        OscType::Chaos,
        OscType::Particle,
        OscType::Formant,
        OscType::SpectralFreeze,
        OscType::Noise
    };

    for (auto type : allTypes) {
        DYNAMIC_SECTION("OscType " << static_cast<int>(type)) {
            SelectableOscillator testOsc;
            testOsc.prepare(kSampleRate, kChunkSize);
            testOsc.setType(type);
            testOsc.setFrequency(440.0f);

            // Accumulate RMS over 1 second
            double totalSumSq = 0.0;
            size_t totalSamples = 0;
            std::array<float, kChunkSize> buffer{};

            for (size_t processed = 0; processed < kOneSec; processed += kChunkSize) {
                size_t chunk = std::min(kChunkSize, kOneSec - processed);
                testOsc.processBlock(buffer.data(), chunk);
                for (size_t i = 0; i < chunk; ++i) {
                    totalSumSq += static_cast<double>(buffer[i]) * static_cast<double>(buffer[i]);
                }
                totalSamples += chunk;
            }

            float rms = static_cast<float>(std::sqrt(totalSumSq / static_cast<double>(totalSamples)));
            float dbfs = rmsToDbfs(rms);

            INFO("OscType " << static_cast<int>(type) << " RMS dBFS = " << dbfs);
            REQUIRE(dbfs > -60.0f);  // SC-005: RMS > -60 dBFS
        }
    }
}

// =============================================================================
// Type Switching Preserves Frequency
// =============================================================================

TEST_CASE("SelectableOscillator: type switching preserves frequency setting",
          "[selectable_oscillator]") {
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setFrequency(880.0f);

    // Switch type
    osc.setType(OscType::Chaos);
    REQUIRE(osc.getActiveType() == OscType::Chaos);

    // Produce output -- should be non-silent at approximately the set frequency
    std::array<float, kBlockSize> buffer{};
    osc.processBlock(buffer.data(), kBlockSize);
    float rms = computeRMS(buffer.data(), kBlockSize);
    REQUIRE(rms > 0.001f);
}

// =============================================================================
// Same Type Switch is No-Op (AS-3.1)
// =============================================================================

TEST_CASE("SelectableOscillator: switching to same type is no-op",
          "[selectable_oscillator]") {
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setFrequency(440.0f);

    // Process a block to establish state
    std::array<float, kBlockSize> buffer1{};
    osc.processBlock(buffer1.data(), kBlockSize);

    // Switch to same type -- should be a no-op
    osc.setType(OscType::PolyBLEP);
    REQUIRE(osc.getActiveType() == OscType::PolyBLEP);

    // Still produces output
    std::array<float, kBlockSize> buffer2{};
    osc.processBlock(buffer2.data(), kBlockSize);
    float rms = computeRMS(buffer2.data(), kBlockSize);
    REQUIRE(rms > 0.001f);
}

// =============================================================================
// processBlock Before prepare Produces Silence
// =============================================================================

TEST_CASE("SelectableOscillator: processBlock before prepare produces silence",
          "[selectable_oscillator]") {
    SelectableOscillator osc;

    std::array<float, kBlockSize> buffer{};
    std::fill(buffer.begin(), buffer.end(), 999.0f);  // Fill with non-zero
    osc.processBlock(buffer.data(), kBlockSize);

    // All samples should be zero
    bool allZero = true;
    for (float s : buffer) {
        if (s != 0.0f) {
            allZero = false;
            break;
        }
    }
    REQUIRE(allZero);
}

// =============================================================================
// Phase Mode Reset
// =============================================================================

TEST_CASE("SelectableOscillator: setType with PhaseMode::Reset resets phase",
          "[selectable_oscillator]") {
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setPhaseMode(PhaseMode::Reset);
    osc.setFrequency(440.0f);

    // Process some samples to advance phase
    std::array<float, kBlockSize> buffer{};
    osc.processBlock(buffer.data(), kBlockSize);

    // Switch type with Reset mode -- should start fresh
    osc.setType(OscType::PhaseDistortion);

    // Process and verify output (fresh start should produce clean signal)
    osc.processBlock(buffer.data(), kBlockSize);
    float rms = computeRMS(buffer.data(), kBlockSize);
    REQUIRE(rms > 0.001f);
}

// =============================================================================
// NaN/Inf Frequency is Silently Ignored
// =============================================================================

TEST_CASE("SelectableOscillator: NaN/Inf frequency is silently ignored",
          "[selectable_oscillator]") {
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setFrequency(440.0f);

    // Set NaN frequency -- should be ignored, preserving 440 Hz
    osc.setFrequency(std::numeric_limits<float>::quiet_NaN());
    REQUIRE(osc.getActiveType() == OscType::PolyBLEP);

    std::array<float, kBlockSize> buffer{};
    osc.processBlock(buffer.data(), kBlockSize);
    float rms = computeRMS(buffer.data(), kBlockSize);
    REQUIRE(rms > 0.001f);  // Still produces output at previous frequency

    // Set Inf frequency -- should be ignored
    osc.setFrequency(std::numeric_limits<float>::infinity());
    osc.processBlock(buffer.data(), kBlockSize);
    rms = computeRMS(buffer.data(), kBlockSize);
    REQUIRE(rms > 0.001f);
}

// =============================================================================
// SpectralFreeze Special Case Debug
// =============================================================================

TEST_CASE("SelectableOscillator: SpectralFreeze produces output",
          "[selectable_oscillator]") {
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setFrequency(440.0f);
    osc.setType(OscType::SpectralFreeze);

    // Process several blocks to let the overlap-add pipeline stabilize
    std::array<float, kBlockSize> buffer{};
    double totalSumSq = 0.0;
    size_t totalSamples = 0;

    for (int block = 0; block < 100; ++block) {
        osc.processBlock(buffer.data(), kBlockSize);
        for (size_t i = 0; i < kBlockSize; ++i) {
            totalSumSq += static_cast<double>(buffer[i]) * static_cast<double>(buffer[i]);
        }
        totalSamples += kBlockSize;
    }

    float rms = static_cast<float>(std::sqrt(totalSumSq / static_cast<double>(totalSamples)));
    float dbfs = rmsToDbfs(rms);
    INFO("SpectralFreeze RMS dBFS = " << dbfs);
    REQUIRE(dbfs > -60.0f);
}

// =============================================================================
// RMS Level Measurement Across All Oscillator Types
// =============================================================================
// Measures the RMS output (in dBFS) of each oscillator type at 440 Hz over
// 1 second. Used to verify that gain compensation in OscillatorAdapter keeps
// all types within a reasonable loudness range of each other.

TEST_CASE("SelectableOscillator: RMS levels within +/-3 dB across all types",
          "[selectable_oscillator][rms_levels]") {
    constexpr size_t kOneSec = 44100;
    constexpr size_t kChunkSize = 512;
    constexpr float kFrequency = 440.0f;

    // Reference: PolyBLEP sawtooth (most common waveform, middle-of-the-road energy)
    // All other types should be within +/-3 dB of this reference.
    constexpr float kMaxDeviationDb = 3.0f;

    // Measure RMS for each type
    struct Measurement {
        OscType type;
        const char* name;
        float rmsDbfs;
    };

    // SpectralFreeze is excluded: it resynthesizes input, not a self-generating
    // oscillator in the same sense. Noise is also excluded since it has no
    // pitch and its RMS depends on color, not gain compensation.
    const std::array<std::pair<OscType, const char*>, 8> typesToMeasure = {{
        {OscType::PolyBLEP, "PolyBLEP"},
        {OscType::Wavetable, "Wavetable"},
        {OscType::PhaseDistortion, "PhaseDistortion"},
        {OscType::Sync, "Sync"},
        {OscType::Additive, "Additive"},
        {OscType::Chaos, "Chaos"},
        {OscType::Particle, "Particle"},
        {OscType::Formant, "Formant"},
    }};

    // First pass: measure all types and find the reference (PolyBLEP)
    std::array<float, 8> rmsValues{};
    float referenceDbfs = 0.0f;

    for (size_t t = 0; t < typesToMeasure.size(); ++t) {
        auto [type, name] = typesToMeasure[t];

        SelectableOscillator osc;
        osc.prepare(kSampleRate, kChunkSize);
        osc.setType(type);
        osc.setFrequency(kFrequency);

        double totalSumSq = 0.0;
        size_t totalSamples = 0;
        std::array<float, kChunkSize> buffer{};

        for (size_t processed = 0; processed < kOneSec; processed += kChunkSize) {
            size_t chunk = std::min(kChunkSize, kOneSec - processed);
            osc.processBlock(buffer.data(), chunk);
            for (size_t i = 0; i < chunk; ++i) {
                totalSumSq += static_cast<double>(buffer[i])
                            * static_cast<double>(buffer[i]);
            }
            totalSamples += chunk;
        }

        float rms = static_cast<float>(
            std::sqrt(totalSumSq / static_cast<double>(totalSamples)));
        rmsValues[t] = rmsToDbfs(rms);

        if (type == OscType::PolyBLEP) {
            referenceDbfs = rmsValues[t];
        }
    }

    // Print all measurements for diagnostics
    for (size_t t = 0; t < typesToMeasure.size(); ++t) {
        INFO(typesToMeasure[t].second << ": " << rmsValues[t]
             << " dBFS (delta: " << (rmsValues[t] - referenceDbfs) << " dB)");
    }

    // Second pass: verify each is within tolerance of reference
    for (size_t t = 0; t < typesToMeasure.size(); ++t) {
        auto [type, name] = typesToMeasure[t];
        float delta = rmsValues[t] - referenceDbfs;

        DYNAMIC_SECTION(name << " within +/-" << kMaxDeviationDb << " dB of PolyBLEP") {
            INFO(name << " RMS = " << rmsValues[t] << " dBFS, reference = "
                 << referenceDbfs << " dBFS, delta = " << delta << " dB");
            REQUIRE(delta >= -kMaxDeviationDb);
            REQUIRE(delta <= kMaxDeviationDb);
        }
    }
}

// =============================================================================
// Zero Heap Allocations During Type Switch (SC-004)
// =============================================================================
// Note: We test non-FFT types only because FFT-based oscillators
// (SpectralFreeze, Additive) may allocate during prepare.
// The allocation tracking uses a simple counter approach.

// Global allocation-operator replacements live in ONE shared header so the
// matched set and its visibility cannot drift per-TU (this TU previously
// defined new/delete/sized-delete only -- no array or nothrow forms, and no
// default visibility). Tracking now goes through AllocationDetector.
#include <allocation_operator_overrides.h>


TEST_CASE("SelectableOscillator: zero heap allocations during type switch for ALL types (SC-004)",
          "[selectable_oscillator][sc004]") {
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setFrequency(440.0f);

    // With pre-allocated slot pool, ALL 10 types should switch with zero allocations.
    // All types are constructed and prepared at prepare() time.
    const std::array<OscType, 10> allTypes = {
        OscType::PolyBLEP,
        OscType::Wavetable,
        OscType::PhaseDistortion,
        OscType::Sync,
        OscType::Additive,
        OscType::Chaos,
        OscType::Particle,
        OscType::Formant,
        OscType::SpectralFreeze,
        OscType::Noise
    };

    for (auto type : allTypes) {
        DYNAMIC_SECTION("OscType " << static_cast<int>(type)) {
            // Switch to PolyBLEP first (baseline)
            osc.setType(OscType::PolyBLEP);

            // Track allocations during the switch
            TestHelpers::AllocationDetector::instance().startTracking();

            osc.setType(type);

            const int allocs = static_cast<int>(TestHelpers::AllocationDetector::instance().stopTracking());

            INFO("OscType " << static_cast<int>(type) << " caused " << allocs << " allocations");
            REQUIRE(allocs == 0);
        }
    }
}

// R-016: reset() used to drop the frozen spectrum, and only prepare() froze it,
// so the slot stayed silent after every voice reset (setActive, preset load).
TEST_CASE("SelectableOscillator: SpectralFreeze survives reset without allocating",
          "[selectable_oscillator][spectral-freeze]") {
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setType(OscType::SpectralFreeze);
    osc.setFrequency(440.0f);

    std::array<float, kBlockSize> buffer{};
    const auto renderRms = [&] {
        double sumSq = 0.0;
        constexpr size_t kBlocks = 40;
        for (size_t block = 0; block < kBlocks; ++block) {
            osc.processBlock(buffer.data(), kBlockSize);
            for (const float s : buffer) {
                sumSq += static_cast<double>(s) * static_cast<double>(s);
            }
        }
        return static_cast<float>(
            std::sqrt(sumSq / static_cast<double>(kBlocks * kBlockSize)));
    };

    const float rmsBefore = renderRms();

    // Non-vacuity: the detector counts allocations in this binary.
    TestHelpers::AllocationDetector::instance().startTracking();
    TestHelpers::allocateObservably();
    REQUIRE(TestHelpers::AllocationDetector::instance().stopTracking() > 0);

    TestHelpers::AllocationDetector::instance().startTracking();
    osc.reset();
    const float rmsAfter = renderRms();
    const auto allocs = TestHelpers::AllocationDetector::instance().stopTracking();

    INFO("RMS before reset = " << rmsBefore << ", after reset = " << rmsAfter
         << ", allocations during reset + render = " << allocs);
    REQUIRE(rmsBefore > 0.1f);
    REQUIRE(rmsAfter > 0.5f * rmsBefore);
    REQUIRE(allocs == 0);
}

// =============================================================================
// OscillatorSlot::setParam() Base Behavior (FR-001)
// =============================================================================

TEST_CASE("OscillatorSlot: base setParam is silent no-op",
          "[selectable_oscillator][setParam]") {
    // SelectableOscillator with no active slot (before prepare) should not crash
    SelectableOscillator osc;
    // setParam before prepare -- no active_ pointer, should be a no-op
    osc.setParam(OscParam::Waveform, 1.0f);
    osc.setParam(OscParam::NoiseColor, 3.0f);
    osc.setParam(OscParam::ChaosAmount, 0.5f);
    // Reaching here without crash = pass
    REQUIRE(true);
}

// =============================================================================
// setParam() Dispatch for All 10 Adapter Types (FR-002)
// =============================================================================

TEST_CASE("SelectableOscillator: PolyBLEP setParam dispatches correctly",
          "[selectable_oscillator][setParam]") {
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setType(OscType::PolyBLEP);
    osc.setFrequency(440.0f);

    // Set waveform to Sawtooth (1) -- should change output
    std::array<float, kBlockSize> bufSine{};
    osc.setParam(OscParam::Waveform, 0.0f);  // Sine
    osc.processBlock(bufSine.data(), kBlockSize);
    float rmsSine = computeRMS(bufSine.data(), kBlockSize);

    osc.setParam(OscParam::Waveform, 1.0f);  // Sawtooth
    std::array<float, kBlockSize> bufSaw{};
    osc.processBlock(bufSaw.data(), kBlockSize);
    float rmsSaw = computeRMS(bufSaw.data(), kBlockSize);

    // Both should produce output
    REQUIRE(rmsSine > 0.001f);
    REQUIRE(rmsSaw > 0.001f);

    // Set pulse width
    osc.setParam(OscParam::Waveform, 3.0f);  // Pulse
    osc.setParam(OscParam::PulseWidth, 0.1f);
    std::array<float, kBlockSize> bufPulse{};
    osc.processBlock(bufPulse.data(), kBlockSize);
    REQUIRE(computeRMS(bufPulse.data(), kBlockSize) > 0.001f);

    // Phase Modulation and Frequency Modulation should not crash
    osc.setParam(OscParam::PhaseModulation, 0.5f);
    osc.setParam(OscParam::FrequencyModulation, 0.3f);
    osc.processBlock(bufPulse.data(), kBlockSize);
    REQUIRE(computeRMS(bufPulse.data(), kBlockSize) > 0.001f);

    // Unrecognized params should be silently ignored
    osc.setParam(OscParam::NoiseColor, 2.0f);
    osc.setParam(OscParam::ChaosAmount, 0.5f);
}

TEST_CASE("SelectableOscillator: Wavetable setParam dispatches PM/FM",
          "[selectable_oscillator][setParam]") {
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setType(OscType::Wavetable);
    osc.setFrequency(440.0f);

    // PM and FM shared with PolyBLEP
    osc.setParam(OscParam::PhaseModulation, 0.5f);
    osc.setParam(OscParam::FrequencyModulation, 0.3f);
    std::array<float, kBlockSize> buffer{};
    osc.processBlock(buffer.data(), kBlockSize);
    REQUIRE(computeRMS(buffer.data(), kBlockSize) > 0.001f);

    // Unrecognized params silently ignored
    osc.setParam(OscParam::Waveform, 2.0f);
}

TEST_CASE("SelectableOscillator: PhaseDistortion setParam dispatches correctly",
          "[selectable_oscillator][setParam]") {
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setType(OscType::PhaseDistortion);
    osc.setFrequency(440.0f);

    osc.setParam(OscParam::PDWaveform, 0.0f);  // Saw
    osc.setParam(OscParam::PDDistortion, 0.8f);
    std::array<float, kBlockSize> buffer{};
    osc.processBlock(buffer.data(), kBlockSize);
    REQUIRE(computeRMS(buffer.data(), kBlockSize) > 0.001f);

    // Unrecognized
    osc.setParam(OscParam::Waveform, 1.0f);
}

TEST_CASE("SelectableOscillator: Sync setParam dispatches correctly",
          "[selectable_oscillator][setParam]") {
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setType(OscType::Sync);
    osc.setFrequency(220.0f);

    osc.setParam(OscParam::SyncSlaveRatio, 3.0f);
    osc.setParam(OscParam::SyncSlaveWaveform, 1.0f);  // Sawtooth
    osc.setParam(OscParam::SyncMode, 0.0f);            // Hard
    osc.setParam(OscParam::SyncAmount, 1.0f);
    osc.setParam(OscParam::SyncSlavePulseWidth, 0.5f);
    std::array<float, kBlockSize> buffer{};
    osc.processBlock(buffer.data(), kBlockSize);
    REQUIRE(computeRMS(buffer.data(), kBlockSize) > 0.001f);

    // Unrecognized
    osc.setParam(OscParam::NoiseColor, 1.0f);
}

TEST_CASE("SelectableOscillator: Sync adapter uses stored slaveRatio",
          "[selectable_oscillator][setParam]") {
    // Verify that setting SyncSlaveRatio changes the slave frequency
    // relative to master, not just during setParam but also during setFrequency
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setType(OscType::Sync);
    osc.setFrequency(220.0f);

    // Set ratio to 4x
    osc.setParam(OscParam::SyncSlaveRatio, 4.0f);

    // Process block with ratio 4x
    std::array<float, kBlockSize> buf4x{};
    osc.processBlock(buf4x.data(), kBlockSize);

    // Now change frequency -- ratio should be preserved
    osc.setFrequency(330.0f);
    std::array<float, kBlockSize> buf4xNewFreq{};
    osc.processBlock(buf4xNewFreq.data(), kBlockSize);
    REQUIRE(computeRMS(buf4xNewFreq.data(), kBlockSize) > 0.001f);

    // Set ratio to 1.0 (no sync effect) and compare
    osc.setParam(OscParam::SyncSlaveRatio, 1.0f);
    std::array<float, kBlockSize> buf1x{};
    osc.processBlock(buf1x.data(), kBlockSize);
    REQUIRE(computeRMS(buf1x.data(), kBlockSize) > 0.001f);
}

TEST_CASE("SelectableOscillator: Sync starts at 1 cycle as at 0 at every slave ratio",
          "[selectable_oscillator][sync][start-phase]") {
    // RUI-022: a start phase of 1 is the same as 0. The slave begins at ratio x phase, which
    // returns to 0 after a whole cycle only at whole ratios, so the first master period
    // (before any hard sync) tells the two apart.
    constexpr size_t kPeriod = 100;  // 441 Hz at 44.1 kHz
    auto firstPeriod = [](float ratio, float mode, double startPhase) {
        SelectableOscillator osc;
        osc.prepare(kSampleRate, kBlockSize);
        osc.setType(OscType::Sync);
        osc.setParam(OscParam::SyncSlaveRatio, ratio);
        osc.setParam(OscParam::SyncMode, mode);
        osc.setFrequency(441.0f);
        osc.setStartPhase(startPhase);
        std::array<float, kPeriod> out{};
        osc.processBlock(out.data(), out.size());
        return out;
    };
    auto worstDifference = [](const std::array<float, kPeriod>& a, const std::array<float, kPeriod>& b) {
        float worst = 0.0f;
        for (size_t i = 0; i < kPeriod; ++i) worst = std::max(worst, std::abs(a[i] - b[i]));
        return worst;
    };

    for (const float mode : {0.0f, 1.0f, 2.0f}) {  // Hard, Reverse, PhaseAdvance
        for (const float ratio : {1.5f, 2.0f, 2.7f}) {
            CAPTURE(mode, ratio);
            const auto zero = firstPeriod(ratio, mode, 0.0);
            CHECK(worstDifference(firstPeriod(ratio, mode, 1.0), zero) <= 1e-6f);
            CHECK(worstDifference(firstPeriod(ratio, mode, 0.25), zero) > 0.1f);  // the phase does act
        }
    }
}

TEST_CASE("SelectableOscillator: Additive setParam dispatches correctly",
          "[selectable_oscillator][setParam]") {
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setType(OscType::Additive);
    osc.setFrequency(440.0f);

    osc.setParam(OscParam::AdditiveNumPartials, 32.0f);
    osc.setParam(OscParam::AdditiveSpectralTilt, -6.0f);
    osc.setParam(OscParam::AdditiveInharmonicity, 0.3f);
    std::array<float, kBlockSize> buffer{};
    osc.processBlock(buffer.data(), kBlockSize);
    REQUIRE(computeRMS(buffer.data(), kBlockSize) > 0.001f);

    // Unrecognized
    osc.setParam(OscParam::ChaosAttractor, 2.0f);
}

// AdditiveOscillator sums its partials at amplitude 1 each (times the tilt) and
// hard-clamps the sum at +-2, so in Ruinae every Additive patch above one partial
// clipped: 128 partials at +4 dB/oct spent 96 % of their samples on the clamp, a
// full-scale square wave (Arctic Frost). The adapter must scale the partial sum so
// that, for every partial count and tilt, the output never reaches the clamp and
// keeps about the loudness of a single partial.
//
// The adapter scales its output back up by 1 / kAdditiveLevel after the oscillator,
// so the oscillator clamp of +-2 shows at its output as +-2 / kAdditiveLevel.
TEST_CASE("SelectableOscillator: Additive output never reaches the clamp and keeps its level across partial counts",
          "[selectable_oscillator][additive]") {
    constexpr size_t kLen = 22050;   // 0.5 s
    constexpr size_t kSkip = 2048;   // IFFT warm-up (latency 1024) plus one frame
    constexpr float kClampAtOutput = 2.0f / OscillatorAdapter<AdditiveOscillator>::kAdditiveLevel;
    const auto render = [](float hz, size_t partials, float tilt, float inharm) {
        SelectableOscillator osc;
        osc.prepare(kSampleRate, kBlockSize);
        osc.setType(OscType::Additive);
        osc.setFrequency(hz);
        osc.setParam(OscParam::AdditiveNumPartials, static_cast<float>(partials));
        osc.setParam(OscParam::AdditiveSpectralTilt, tilt);
        osc.setParam(OscParam::AdditiveInharmonicity, inharm);
        osc.reset();
        std::vector<float> out(kLen, 0.0f);
        for (size_t pos = 0; pos < kLen; pos += kBlockSize) {
            osc.processBlock(out.data() + pos, std::min(kBlockSize, kLen - pos));
        }
        float peak = 0.0f;
        for (size_t i = kSkip; i < kLen; ++i) peak = std::max(peak, std::abs(out[i]));
        return std::pair<float, float>{peak, computeRMS(out.data() + kSkip, kLen - kSkip)};
    };

    for (float hz : {65.41f, 261.63f, 1046.5f}) {
        const float singleRms = render(hz, 1, 0.0f, 0.0f).second;
        REQUIRE(singleRms > 0.1f);  // not vacuous
        float worstPeak = 0.0f;
        float lowDb = 0.0f;
        float highDb = 0.0f;
        for (float inharm : {0.0f, 0.1f}) {
            for (float tilt : {-24.0f, -12.0f, -6.0f, 0.0f, 4.0f, 8.0f, 12.0f}) {
                for (size_t partials = 1; partials <= 128; ++partials) {
                    const auto [peak, rms] = render(hz, partials, tilt, inharm);
                    const float db = 20.0f * std::log10(rms / singleRms);
                    worstPeak = std::max(worstPeak, peak);
                    lowDb = std::min(lowDb, db);
                    highDb = std::max(highDb, db);
                    INFO(hz << " Hz, " << partials << " partials, tilt " << tilt << " dB/oct, inharmonicity "
                         << inharm << ": peak " << peak << ", RMS " << db << " dB re one partial");
                    // The clamp writes exactly 2.0, so any sample at 1.999 or above is clamped.
                    CHECK(peak < 0.9995f * kClampAtOutput);
                    // Partials at distinct frequencies add in power, so a sum normalised by
                    // the root of its summed squared amplitudes has the RMS of one partial;
                    // what is left is the IFFT frames' window ripple and partials that share
                    // a bin (summed coherently), held to +-1.5 dB.
                    CHECK(std::abs(db) <= 1.5f);
                }
            }
        }
        INFO(hz << " Hz: worst peak " << worstPeak << ", RMS band " << lowDb << " to " << highDb << " dB");
        CHECK(worstPeak < 0.9995f * kClampAtOutput);
    }
}

TEST_CASE("SelectableOscillator: Chaos setParam dispatches correctly",
          "[selectable_oscillator][setParam]") {
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setType(OscType::Chaos);
    osc.setFrequency(440.0f);

    osc.setParam(OscParam::ChaosAttractor, 1.0f);  // Rossler
    osc.setParam(OscParam::ChaosAmount, 0.7f);
    osc.setParam(OscParam::ChaosCoupling, 0.3f);
    osc.setParam(OscParam::ChaosOutput, 1.0f);     // Y axis
    std::array<float, kBlockSize> buffer{};
    osc.processBlock(buffer.data(), kBlockSize);
    REQUIRE(computeRMS(buffer.data(), kBlockSize) > 0.001f);

    // Unrecognized
    osc.setParam(OscParam::Waveform, 0.0f);
}

TEST_CASE("SelectableOscillator: Particle setParam dispatches correctly",
          "[selectable_oscillator][setParam]") {
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setType(OscType::Particle);
    osc.setFrequency(440.0f);

    osc.setParam(OscParam::ParticleScatter, 6.0f);
    osc.setParam(OscParam::ParticleDensity, 32.0f);
    osc.setParam(OscParam::ParticleLifetime, 500.0f);
    osc.setParam(OscParam::ParticleSpawnMode, 0.0f);   // Regular
    osc.setParam(OscParam::ParticleEnvType, 0.0f);     // Hann
    osc.setParam(OscParam::ParticleDrift, 0.5f);

    // Process multiple blocks to let particles spawn and produce output
    std::array<float, kBlockSize> buffer{};
    double totalSumSq = 0.0;
    for (int i = 0; i < 20; ++i) {
        osc.processBlock(buffer.data(), kBlockSize);
        for (size_t s = 0; s < kBlockSize; ++s) {
            totalSumSq += static_cast<double>(buffer[s]) * static_cast<double>(buffer[s]);
        }
    }
    float rms = static_cast<float>(std::sqrt(totalSumSq / (20.0 * kBlockSize)));
    REQUIRE(rms > 0.001f);

    // Unrecognized
    osc.setParam(OscParam::PDDistortion, 0.5f);
}

TEST_CASE("SelectableOscillator: Formant setParam dispatches correctly",
          "[selectable_oscillator][setParam]") {
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setType(OscType::Formant);
    osc.setFrequency(220.0f);

    osc.setParam(OscParam::FormantVowel, 2.0f);  // I
    osc.setParam(OscParam::FormantMorph, 1.5f);
    std::array<float, kBlockSize> buffer{};
    osc.processBlock(buffer.data(), kBlockSize);
    REQUIRE(computeRMS(buffer.data(), kBlockSize) > 0.001f);

    // Unrecognized
    osc.setParam(OscParam::SyncAmount, 0.5f);
}

TEST_CASE("SelectableOscillator: SpectralFreeze setParam dispatches correctly",
          "[selectable_oscillator][setParam]") {
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setFrequency(440.0f);
    osc.setType(OscType::SpectralFreeze);

    osc.setParam(OscParam::SpectralPitchShift, 12.0f);
    osc.setParam(OscParam::SpectralTilt, -3.0f);
    osc.setParam(OscParam::SpectralFormantShift, 6.0f);

    // Process several blocks to let overlap-add stabilize
    std::array<float, kBlockSize> buffer{};
    double totalSumSq = 0.0;
    for (int i = 0; i < 50; ++i) {
        osc.processBlock(buffer.data(), kBlockSize);
        for (size_t s = 0; s < kBlockSize; ++s) {
            totalSumSq += static_cast<double>(buffer[s]) * static_cast<double>(buffer[s]);
        }
    }
    float rms = static_cast<float>(std::sqrt(totalSumSq / (50.0 * kBlockSize)));
    REQUIRE(rms > 0.001f);

    // Unrecognized
    osc.setParam(OscParam::Waveform, 1.0f);
}

TEST_CASE("SelectableOscillator: Noise setParam dispatches correctly",
          "[selectable_oscillator][setParam]") {
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setType(OscType::Noise);

    osc.setParam(OscParam::NoiseColor, 2.0f);  // Brown
    std::array<float, kBlockSize> buffer{};
    osc.processBlock(buffer.data(), kBlockSize);
    REQUIRE(computeRMS(buffer.data(), kBlockSize) > 0.001f);

    osc.setParam(OscParam::NoiseColor, 0.0f);  // White
    osc.processBlock(buffer.data(), kBlockSize);
    REQUIRE(computeRMS(buffer.data(), kBlockSize) > 0.001f);

    // Unrecognized
    osc.setParam(OscParam::FormantVowel, 1.0f);
}

// Ruinae re-sends every oscillator parameter at the top of each process() call,
// so NoiseColor reaches the Noise adapter once per host block with the colour
// the oscillator already has. NoiseOscillator::setColor() resets the colouring
// filters on every call (Membrum relies on that per hit), so forwarding the
// unchanged colour restarted brown noise's integrator from zero each block,
// draining its low end: Ruinae's Gut String, Degauss Drift, Tidal Lock and Ping
// Garden played 1.5-3.2 dB apart at 64- and 512-sample buffers. Re-sending the
// current colour must leave the noise alone, so the output cannot depend on the
// block size.
TEST_CASE("SelectableOscillator: Noise output does not depend on the block size when the colour is re-sent per block",
          "[selectable_oscillator][setParam][block_size]") {
    constexpr size_t kNumSamples = 44100;
    const auto render = [](float color, size_t blockSize) {
        SelectableOscillator osc;
        osc.prepare(kSampleRate, 4096);
        osc.setType(OscType::Noise);
        osc.setParam(OscParam::NoiseColor, color);
        std::vector<float> out(kNumSamples, 0.0f);
        for (size_t pos = 0; pos < kNumSamples; pos += blockSize) {
            osc.setParam(OscParam::NoiseColor, color);  // the per-block refresh
            const size_t n = std::min(blockSize, kNumSamples - pos);
            osc.processBlock(out.data() + pos, n);
        }
        return out;
    };

    // Pink, Brown, Blue, Violet, Grey, RadioStatic: every colour with filter state.
    for (float color : {1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 7.0f}) {
        const auto reference = render(color, 4096);
        for (size_t blockSize : {32u, 64u, 512u, 1000u}) {
            const auto out = render(color, blockSize);
            float maxDiff = 0.0f;
            for (size_t i = 0; i < kNumSamples; ++i) {
                maxDiff = std::max(maxDiff, std::abs(out[i] - reference[i]));
            }
            // One seeded generator feeds the same per-sample filter arithmetic,
            // so a colour that survives the re-send renders the same samples;
            // 1e-6 (-120 dB) only absorbs float noise. A filter reset per block
            // changes the waveform by the order of the signal.
            INFO("color " << color << ", block size " << blockSize << ": max |diff| "
                 << maxDiff << ", RMS "
                 << 20.0f * std::log10(computeRMS(out.data(), kNumSamples)) << " dB vs "
                 << 20.0f * std::log10(computeRMS(reference.data(), kNumSamples)) << " dB at 4096");
            CHECK(maxDiff <= 1e-6f);
        }
    }
}

TEST_CASE("SelectableOscillator: setParam with null active is silent no-op",
          "[selectable_oscillator][setParam]") {
    SelectableOscillator osc;
    // Not prepared yet -- active_ is null
    // Should not crash
    osc.setParam(OscParam::Waveform, 1.0f);
    osc.setParam(OscParam::ChaosAmount, 0.5f);
    osc.setParam(OscParam::NoiseColor, 3.0f);
    REQUIRE(true);
}

TEST_CASE("SelectableOscillator: cross-type setParam is silently ignored",
          "[selectable_oscillator][setParam]") {
    // When active type is PolyBLEP, sending Chaos/Noise/Particle params
    // should be silently ignored without crash or side effects
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setType(OscType::PolyBLEP);
    osc.setFrequency(440.0f);

    // Send params for other types -- should all be no-ops
    osc.setParam(OscParam::ChaosAttractor, 2.0f);
    osc.setParam(OscParam::NoiseColor, 3.0f);
    osc.setParam(OscParam::ParticleDensity, 32.0f);
    osc.setParam(OscParam::FormantVowel, 1.0f);
    osc.setParam(OscParam::SpectralPitchShift, 12.0f);
    osc.setParam(OscParam::PDDistortion, 0.5f);
    osc.setParam(OscParam::SyncSlaveRatio, 3.0f);
    osc.setParam(OscParam::AdditiveNumPartials, 64.0f);

    // PolyBLEP should still produce normal output
    std::array<float, kBlockSize> buffer{};
    osc.processBlock(buffer.data(), kBlockSize);
    REQUIRE(computeRMS(buffer.data(), kBlockSize) > 0.001f);
}

TEST_CASE("SelectableOscillator: zero heap allocations during processBlock (SC-004)",
          "[selectable_oscillator][sc004]") {
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setFrequency(440.0f);

    std::array<float, kBlockSize> buffer{};

    // Track allocations during processBlock
    TestHelpers::AllocationDetector::instance().startTracking();

    osc.processBlock(buffer.data(), kBlockSize);

    const int allocs = static_cast<int>(TestHelpers::AllocationDetector::instance().stopTracking());

    INFO("processBlock caused " << allocs << " allocations");
    REQUIRE(allocs == 0);
}

// =============================================================================
// SpectralFreeze note tracking
// =============================================================================
// The SpectralFreeze slot freezes a fixed bin-centred reference sine at prepare time
// and has no setFrequency() of its own. Its pitch must therefore follow the
// played note through the oscillator's pitch-shift control, or every key on the
// keyboard sounds the same concert A.

namespace {

/// @brief Estimate dominant frequency via FFT peak with parabolic interpolation.
float estimateDominantFrequency(const float* buffer, size_t numSamples,
                                float sampleRate) {
    constexpr size_t kFftSize = 8192;
    if (numSamples < kFftSize) return 0.0f;

    FFT fft;
    fft.prepare(kFftSize);

    std::vector<float> windowed(kFftSize);
    for (size_t i = 0; i < kFftSize; ++i) {
        const float w = 0.5f - 0.5f * std::cos(kTwoPi * static_cast<float>(i)
                                               / static_cast<float>(kFftSize));
        windowed[i] = buffer[i] * w;
    }

    std::vector<Complex> spectrum(kFftSize / 2 + 1);
    fft.forward(windowed.data(), spectrum.data());

    // Skip DC and the lowest bins, which collect window leakage.
    size_t bestBin = 0;
    float bestMag = 0.0f;
    for (size_t k = 2; k < kFftSize / 2; ++k) {
        const float mag = spectrum[k].magnitude();
        if (mag > bestMag) {
            bestMag = mag;
            bestBin = k;
        }
    }
    if (bestBin == 0) return 0.0f;

    // Parabolic interpolation around the peak for sub-bin accuracy.
    float refined = static_cast<float>(bestBin);
    if (bestBin > 0 && bestBin + 1 < kFftSize / 2) {
        const float m0 = spectrum[bestBin - 1].magnitude();
        const float m1 = spectrum[bestBin].magnitude();
        const float m2 = spectrum[bestBin + 1].magnitude();
        const float denom = m0 - 2.0f * m1 + m2;
        if (std::abs(denom) > 1e-12f) {
            refined += 0.5f * (m0 - m2) / denom;
        }
    }
    return refined * sampleRate / static_cast<float>(kFftSize);
}

/// @brief Drive a prepared SpectralFreeze oscillator at `hz` and measure its f0.
float renderSpectralFreezeF0(SelectableOscillator& osc, float hz) {
    osc.setFrequency(hz);

    std::array<float, kBlockSize> block{};

    // Let the overlap-add pipeline flush the previous pitch setting.
    for (size_t i = 0; i < 16; ++i) {
        osc.processBlock(block.data(), kBlockSize);
    }

    constexpr size_t kAnalysisLen = 8192;
    std::vector<float> analysis(kAnalysisLen);
    for (size_t i = 0; i < kAnalysisLen; i += kBlockSize) {
        const size_t n = std::min(kBlockSize, kAnalysisLen - i);
        osc.processBlock(block.data(), n);
        std::copy_n(block.data(), n, analysis.data() + i);
    }

    return estimateDominantFrequency(analysis.data(), kAnalysisLen,
                                     static_cast<float>(kSampleRate));
}

} // namespace

TEST_CASE("SelectableOscillator: SpectralFreeze pitch follows the played note",
          "[selectable_oscillator][spectral_freeze][pitch]") {
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setType(OscType::SpectralFreeze);

    // Partial resynthesis plays the note exactly (R-148): 0.3 % is 5 cents.
    struct Case { float requested; };
    const std::array<Case, 4> cases{{{220.0f}, {440.0f}, {880.0f}, {1760.0f}}};

    for (const auto& c : cases) {
        const float measured = renderSpectralFreezeF0(osc, c.requested);
        INFO("requested " << c.requested << " Hz, measured " << measured << " Hz");
        REQUIRE(measured == Approx(c.requested).epsilon(0.003));
    }
}

TEST_CASE("SelectableOscillator: SpectralFreeze tracks notes above the old "
          "+24 semitone shift limit",
          "[selectable_oscillator][spectral_freeze][pitch]") {
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setType(OscType::SpectralFreeze);

    // A7 is about +38 semitones above the reference: beyond the pitch-shift
    // range the oscillator originally clamped to.
    const float measured = renderSpectralFreezeF0(osc, 3520.0f);
    INFO("requested 3520 Hz, measured " << measured << " Hz");
    REQUIRE(measured == Approx(3520.0f).epsilon(0.003));
}

TEST_CASE("SelectableOscillator: SpectralFreeze pitch-shift parameter offsets "
          "the played note",
          "[selectable_oscillator][spectral_freeze][pitch]") {
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setType(OscType::SpectralFreeze);

    // The preset-facing SpectralPitchShift parameter is an offset on top of note
    // tracking, not a replacement for it: +12 st on a 220 Hz note gives 440 Hz.
    // The note is deliberately not 440 Hz, so an implementation that applied the
    // parameter but ignored the note would land on 880 Hz and fail.
    osc.setParam(OscParam::SpectralPitchShift, 12.0f);

    const float measured = renderSpectralFreezeF0(osc, 220.0f);
    INFO("requested 220 Hz + 12 st, measured " << measured << " Hz");
    REQUIRE(measured == Approx(440.0f).epsilon(0.003));
}

// R-148: the slot froze a 440 Hz sine that sits between two FFT bins and
// shifted it by bin remapping, so every note landed on a bin centre: -110 to
// +122 cents off, with inharmonic partials as loud as the fundamental.
namespace {

/// 4-term Blackman-Harris window value (-92 dB sidelobes).
double blackmanHarris4(size_t n, size_t len) {
    const double x = 2.0 * std::numbers::pi * static_cast<double>(n)
                   / static_cast<double>(len);
    return 0.35875 - 0.48829 * std::cos(x) + 0.14128 * std::cos(2.0 * x)
         - 0.01168 * std::cos(3.0 * x);
}

struct ToneReading {
    double hz = 0.0;                    ///< fundamental, refined on the full capture
    double worstNonHarmonicDbc = 0.0;   ///< loudest component off the harmonic series
};

/// @brief Fundamental and worst non-harmonic component of a captured tone.
///
/// The coarse peak and the non-harmonic scan use an 8192-point Blackman-Harris
/// spectrum; the fundamental is then refined to well under a cent by a golden-
/// section search of the windowed DTFT magnitude over the whole capture.
ToneReading measureTone(const std::vector<float>& x, double sampleRate) {
    constexpr size_t kCoarse = 8192;
    ToneReading r;
    if (x.size() < kCoarse) return r;

    FFT fft;
    fft.prepare(kCoarse);
    std::vector<float> windowed(kCoarse);
    for (size_t i = 0; i < kCoarse; ++i) {
        windowed[i] = x[i] * static_cast<float>(blackmanHarris4(i, kCoarse));
    }
    std::vector<Complex> spectrum(kCoarse / 2 + 1);
    fft.forward(windowed.data(), spectrum.data());

    const double binHz = sampleRate / static_cast<double>(kCoarse);
    size_t peak = 0;
    float peakMag = 0.0f;
    for (size_t k = 4; k < kCoarse / 2; ++k) {
        const float m = spectrum[k].magnitude();
        if (m > peakMag) {
            peakMag = m;
            peak = k;
        }
    }
    if (peak == 0 || peakMag <= 0.0f) return r;

    // Refine on the full capture: the main lobe of the long window is +-4 of its
    // own bins, wider than +-0.75 coarse bins, so the magnitude is unimodal here.
    std::vector<double> win(x.size());
    for (size_t n = 0; n < x.size(); ++n) win[n] = blackmanHarris4(n, x.size());
    const auto magAt = [&](double hz) {
        const double w = 2.0 * std::numbers::pi * hz / sampleRate;
        const double cw = std::cos(w);
        const double sw = std::sin(w);
        double c = 1.0, s = 0.0, re = 0.0, im = 0.0;
        for (size_t n = 0; n < x.size(); ++n) {
            const double v = win[n] * static_cast<double>(x[n]);
            re += v * c;
            im -= v * s;
            const double cn = c * cw - s * sw;
            s = s * cw + c * sw;
            c = cn;
        }
        return std::hypot(re, im);
    };
    const double golden = 0.5 * (std::sqrt(5.0) - 1.0);
    double lo = (static_cast<double>(peak) - 0.75) * binHz;
    double hi = (static_cast<double>(peak) + 0.75) * binHz;
    double a = hi - golden * (hi - lo);
    double b = lo + golden * (hi - lo);
    double fa = magAt(a);
    double fb = magAt(b);
    for (int it = 0; it < 48; ++it) {
        if (fa < fb) {
            lo = a; a = b; fa = fb;
            b = lo + golden * (hi - lo);
            fb = magAt(b);
        } else {
            hi = b; b = a; fb = fa;
            a = hi - golden * (hi - lo);
            fa = magAt(a);
        }
    }
    r.hz = 0.5 * (lo + hi);

    // Everything more than 6 coarse bins (the window's +-4-bin main lobe plus
    // margin) away from every harmonic and above 20 Hz counts as non-harmonic.
    float worst = 0.0f;
    for (size_t k = 1; k < kCoarse / 2; ++k) {
        const double f = static_cast<double>(k) * binHz;
        if (f < 20.0 + 6.0 * binHz) continue;
        const double h = std::max(1.0, std::round(f / r.hz));
        if (std::abs(f - h * r.hz) <= 6.0 * binHz) continue;
        worst = std::max(worst, spectrum[k].magnitude());
    }
    r.worstNonHarmonicDbc =
        20.0 * std::log10(std::max(static_cast<double>(worst), 1e-30)
                          / static_cast<double>(peakMag));
    return r;
}

} // namespace

TEST_CASE("SpectralFreeze adapter tracks pitch within 5 cents A2..C7",
          "[systems][oscillator][pitch]") {
    constexpr std::array<double, 2> kRates{44100.0, 48000.0};
    constexpr std::array<int, 6> kNotes{45, 57, 60, 69, 81, 96};
    constexpr size_t kCapture = 32768;

    for (const double sampleRate : kRates) {
        for (const int note : kNotes) {
            SelectableOscillator osc;
            osc.prepare(sampleRate, kBlockSize);
            osc.setType(OscType::SpectralFreeze);
            const double expectedHz = 440.0 * std::pow(2.0, (note - 69) / 12.0);
            osc.setFrequency(static_cast<float>(expectedHz));

            std::array<float, kBlockSize> block{};
            for (size_t i = 0; i < 16; ++i) osc.processBlock(block.data(), kBlockSize);

            std::vector<float> capture(kCapture);
            for (size_t i = 0; i < kCapture; i += kBlockSize) {
                const size_t n = std::min(kBlockSize, kCapture - i);
                osc.processBlock(block.data(), n);
                std::copy_n(block.data(), n, capture.data() + i);
            }

            const ToneReading tone = measureTone(capture, sampleRate);
            const double cents = (tone.hz > 0.0)
                ? 1200.0 * std::log2(tone.hz / expectedHz)
                : 1.0e6;
            INFO("rate " << sampleRate << " Hz, MIDI " << note << ": expected "
                 << expectedHz << " Hz, measured " << tone.hz << " Hz ("
                 << cents << " cents), worst non-harmonic "
                 << tone.worstNonHarmonicDbc << " dBc");
            CHECK(std::abs(cents) <= 5.0);
            CHECK(tone.worstNonHarmonicDbc <= -40.0);
        }
    }
}

// R-169: an out-of-range type (a damaged state blob) was latched in activeType_
// before the bounds check; the next prepare() indexed slots_ with it.
TEST_CASE("SelectableOscillator ignores an out-of-range type",
          "[systems][oscillator]") {
    SelectableOscillator osc;
    osc.prepare(kSampleRate, kBlockSize);
    osc.setFrequency(440.0f);
    const OscType before = osc.getActiveType();

    osc.setType(static_cast<OscType>(12));
    REQUIRE(osc.getActiveType() == before);

    osc.prepare(kSampleRate, kBlockSize);
    REQUIRE(osc.getActiveType() == before);

    std::array<float, kBlockSize> buffer{};
    osc.processBlock(buffer.data(), kBlockSize);
    for (const float s : buffer) {
        REQUIRE(detail::isFinite(s));
    }
    REQUIRE(computeRMS(buffer.data(), kBlockSize) > 0.001f);
}

// =============================================================================
// Formant pitch range and jitter, Additive inharmonic floor (R-149, R-159, R-158)
// =============================================================================
// R-149: the Formant oscillator clamped its fundamental at 2 kHz, so C7 played
// 78.7 cents flat and every higher key at the same pitch. R-159: its grains
// started on whole samples, so the FOF period jittered by a sample and spread
// non-harmonic lines around every harmonic (+3.0 dBc at A1, -20.7 dBc at A4,
// audit probe at 48 kHz). R-158: the Additive oscillator rounded every partial to
// one FFT bin, so the overlap-add modulated each partial at the hop rate
// (-42 dBc at A1, A4 and C7). The floor is measured as the audit probe measures
// it: a 65536-point Blackman-Harris spectrum, +-6 bins around each harmonic count
// as harmonic, and the loudest other bin above 25 Hz is read against the
// fundamental's peak.
namespace {

/// In-place iterative radix-2 complex FFT; the size must be a power of two.
void qualityFft(std::vector<std::complex<double>>& a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const double ang = -2.0 * std::numbers::pi / static_cast<double>(len);
        const std::complex<double> wl(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            std::complex<double> w(1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k) {
                const auto u = a[i + k];
                const auto v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

/// Blackman-Harris windowed power spectrum of the whole capture, bins 0..n/2.
std::vector<double> qualityPowerSpectrum(const std::vector<float>& x) {
    std::vector<std::complex<double>> a(x.size());
    for (size_t i = 0; i < x.size(); ++i) {
        a[i] = {static_cast<double>(x[i]) * blackmanHarris4(i, x.size()), 0.0};
    }
    qualityFft(a);
    std::vector<double> p(x.size() / 2 + 1);
    for (size_t k = 0; k < p.size(); ++k) p[k] = std::norm(a[k]);
    return p;
}

/// Render `numSamples` (a power of two) after `warmup` samples of settling.
std::vector<float> renderQualityCapture(SelectableOscillator& osc, size_t warmup,
                                        size_t numSamples) {
    std::array<float, kBlockSize> block{};
    for (size_t done = 0; done < warmup; done += kBlockSize) {
        osc.processBlock(block.data(), std::min(kBlockSize, warmup - done));
    }
    std::vector<float> capture(numSamples);
    for (size_t i = 0; i < numSamples; i += kBlockSize) {
        const size_t n = std::min(kBlockSize, numSamples - i);
        osc.processBlock(block.data(), n);
        std::copy_n(block.data(), n, capture.data() + i);
    }
    return capture;
}

/// Frequency of the strongest component in [lo, hi] Hz, refined to well under a
/// cent by a golden-section search of the windowed DTFT magnitude.
double refinedPeakHz(const std::vector<float>& x, double sampleRate, double lo, double hi) {
    const auto p = qualityPowerSpectrum(x);
    const double binHz = sampleRate / static_cast<double>(x.size());
    size_t peak = 0;
    double peakPow = 0.0;
    for (size_t k = 1; k + 1 < p.size(); ++k) {
        const double f = static_cast<double>(k) * binHz;
        if (f < lo || f > hi) continue;
        if (p[k] > peakPow) {
            peakPow = p[k];
            peak = k;
        }
    }
    if (peak == 0) return 0.0;

    const auto magAt = [&](double hz) {
        const double w = 2.0 * std::numbers::pi * hz / sampleRate;
        const double cw = std::cos(w);
        const double sw = std::sin(w);
        double c = 1.0, s = 0.0, re = 0.0, im = 0.0;
        for (size_t n = 0; n < x.size(); ++n) {
            const double v = blackmanHarris4(n, x.size()) * static_cast<double>(x[n]);
            re += v * c;
            im -= v * s;
            const double cn = c * cw - s * sw;
            s = s * cw + c * sw;
            c = cn;
        }
        return std::hypot(re, im);
    };
    const double golden = 0.5 * (std::sqrt(5.0) - 1.0);
    double a0 = (static_cast<double>(peak) - 0.75) * binHz;
    double b0 = (static_cast<double>(peak) + 0.75) * binHz;
    double a = b0 - golden * (b0 - a0);
    double b = a0 + golden * (b0 - a0);
    double fa = magAt(a);
    double fb = magAt(b);
    for (int it = 0; it < 48; ++it) {
        if (fa < fb) {
            a0 = a; a = b; fa = fb;
            b = a0 + golden * (b0 - a0);
            fb = magAt(b);
        } else {
            b0 = b; b = a; fb = fa;
            a = b0 - golden * (b0 - a0);
            fa = magAt(a);
        }
    }
    return 0.5 * (a0 + b0);
}

/// Loudest non-harmonic bin against the fundamental's peak, in dBc.
double worstNonHarmonicVsFundamentalDbc(const std::vector<float>& x, double sampleRate,
                                        double f0) {
    const auto p = qualityPowerSpectrum(x);
    const double binHz = sampleRate / static_cast<double>(x.size());
    constexpr long kGuard = 6;
    std::vector<char> harmonic(p.size(), 0);
    double fundamentalPeak = 0.0;
    for (int h = 1; static_cast<double>(h) * f0 < sampleRate / 2.0; ++h) {
        const auto c = static_cast<long>(std::llround(static_cast<double>(h) * f0 / binHz));
        for (long k = c - kGuard; k <= c + kGuard; ++k) {
            if (k < 0 || std::cmp_greater_equal(k, p.size())) continue;
            harmonic[static_cast<size_t>(k)] = 1;
            if (h == 1) fundamentalPeak = std::max(fundamentalPeak, p[static_cast<size_t>(k)]);
        }
    }
    const auto dcBins = static_cast<size_t>(std::ceil(25.0 / binHz));
    double worst = 0.0;
    for (size_t k = dcBins; k < p.size(); ++k) {
        if (harmonic[k] == 0) worst = std::max(worst, p[k]);
    }
    if (fundamentalPeak <= 0.0) return 0.0;
    return 10.0 * std::log10(std::max(worst, 1e-300) / fundamentalPeak);
}

double midiToHz(int note) { return 440.0 * std::pow(2.0, (note - 69) / 12.0); }

} // namespace

TEST_CASE("Formant and Additive oscillators: pitch range and inharmonic floor",
          "[systems][oscillator][quality]") {
    constexpr std::array<double, 2> kRates{44100.0, 48000.0};
    constexpr size_t kWarmup = 4096;

    SECTION("Formant tracks MIDI 93-108 within 5 cents (R-149)") {
        constexpr size_t kCapture = 16384;
        for (const double sampleRate : kRates) {
            for (int note = 93; note <= 108; ++note) {
                SelectableOscillator osc;
                osc.prepare(sampleRate, kBlockSize);
                osc.setType(OscType::Formant);
                const double expectedHz = midiToHz(note);
                osc.setFrequency(static_cast<float>(expectedHz));
                const auto capture = renderQualityCapture(osc, kWarmup, kCapture);
                const double hz = refinedPeakHz(capture, sampleRate, 0.9 * expectedHz,
                                                1.1 * expectedHz);
                const double cents = hz > 0.0 ? 1200.0 * std::log2(hz / expectedHz) : 1.0e6;
                INFO("rate " << sampleRate << ", MIDI " << note << ": expected " << expectedHz
                     << " Hz, measured " << hz << " Hz (" << cents << " cents)");
                CHECK(std::abs(cents) <= 5.0);
            }
        }
    }

    SECTION("Formant worst non-harmonic <= -40 dBc at A2-A5 (R-159)") {
        constexpr size_t kCapture = 65536;
        for (const double sampleRate : kRates) {
            for (const int note : {45, 57, 69, 81}) {
                SelectableOscillator osc;
                osc.prepare(sampleRate, kBlockSize);
                osc.setType(OscType::Formant);
                const double expectedHz = midiToHz(note);
                osc.setFrequency(static_cast<float>(expectedHz));
                const auto capture = renderQualityCapture(osc, kWarmup, kCapture);
                const double f0 = refinedPeakHz(capture, sampleRate, 0.97 * expectedHz,
                                                1.03 * expectedHz);
                const double dbc = worstNonHarmonicVsFundamentalDbc(capture, sampleRate, f0);
                INFO("rate " << sampleRate << ", MIDI " << note << ": f0 " << f0
                     << " Hz, worst non-harmonic " << dbc << " dBc");
                CHECK(dbc <= -40.0);
            }
        }
    }

    SECTION("Additive worst non-harmonic <= -60 dBc at A1, A4, C7 (R-158)") {
        constexpr size_t kCapture = 65536;
        for (const double sampleRate : kRates) {
            for (const int note : {33, 69, 96}) {
                SelectableOscillator osc;
                osc.prepare(sampleRate, kBlockSize);
                osc.setType(OscType::Additive);
                osc.setParam(OscParam::AdditiveNumPartials, 16.0f);  // Ruinae's default
                const double expectedHz = midiToHz(note);
                osc.setFrequency(static_cast<float>(expectedHz));
                const auto capture = renderQualityCapture(osc, kWarmup, kCapture);
                const double f0 = refinedPeakHz(capture, sampleRate, 0.97 * expectedHz,
                                                1.03 * expectedHz);
                const double dbc = worstNonHarmonicVsFundamentalDbc(capture, sampleRate, f0);
                INFO("rate " << sampleRate << ", MIDI " << note << ": f0 " << f0
                     << " Hz, worst non-harmonic " << dbc << " dBc");
                CHECK(dbc <= -60.0);
            }
        }
    }
}

// =============================================================================
// Block-rate audit T5.8 (BR-042, BR-041): the SpectralFreeze pitch and the
// Additive level do not depend on the sample rate (bar B2; B3: 44.1 kHz is the
// voicing reference and its sound stays).
// =============================================================================

#include <render_fingerprint.h>  // test_helpers

namespace {

using Krate::DSP::TestUtils::RenderFingerprint;

constexpr std::array<double, 3> kRateCheckRates{44100.0, 96000.0, 192000.0};

/// Smallest power of two holding at least `seconds` of audio at `sampleRate`.
size_t pow2SamplesFor(double sampleRate, double seconds) {
    const auto need = static_cast<size_t>(std::ceil(sampleRate * seconds));
    size_t n = 1;
    while (n < need) n <<= 1;
    return n;
}

/// A fingerprint as a C++ initializer, so a red run prints the values to pin.
std::string fingerprintLiteral(const RenderFingerprint& fp) {
    std::ostringstream s;
    s << std::setprecision(9) << std::showpoint << "{" << fp.rms << ", " << fp.peak << ", " << fp.meanAbs
      << ", " << fp.totalVariation << ", {";
    for (size_t k = 0; k < fp.checkpoints.size(); ++k) {
        s << (k > 0 ? ", " : "") << fp.checkpoints[k] << "f";
    }
    s << "}}";
    return s.str();
}

void setUpSpectralFreeze(SelectableOscillator& osc, double sampleRate, double noteHz,
                         float offsetSemitones) {
    osc.prepare(sampleRate, kBlockSize);
    osc.setType(OscType::SpectralFreeze);
    osc.setParam(OscParam::SpectralPitchShift, offsetSemitones);
    osc.setFrequency(static_cast<float>(noteHz));
}

struct AdditiveRateCase {
    double hz;
    size_t partials;
};

// Flat tilt, inharmonicity 0: 128 partials at 220, 440 and 1000 Hz, and
// Ruinae's default 16 partials at 2 kHz.
constexpr std::array<AdditiveRateCase, 4> kAdditiveRateCases{
    {{220.0, 128}, {440.0, 128}, {1000.0, 128}, {2000.0, 16}}};

void setUpAdditive(SelectableOscillator& osc, double sampleRate, const AdditiveRateCase& c) {
    osc.prepare(sampleRate, kBlockSize);
    osc.setType(OscType::Additive);
    osc.setFrequency(static_cast<float>(c.hz));
    osc.setParam(OscParam::AdditiveNumPartials, static_cast<float>(c.partials));
    osc.setParam(OscParam::AdditiveSpectralTilt, 0.0f);
    osc.setParam(OscParam::AdditiveInharmonicity, 0.0f);
}

/// Power spectrum of exactly kAnalysisSeconds of `x` (Blackman-Harris over that
/// span, zero-padded to a power of two), so every rate analyses with the same
/// window in Hz. Four seconds put the main lobe at +-1 Hz: with one second
/// (+-4 Hz) the 1320 Hz partial, 1.96 Hz above a band edge, leaked into the band
/// below by an amount that followed the bin grid (0.67 Hz at 44.1 kHz, 0.73 Hz at
/// 96 / 192 kHz), not the sound. Scaled so that the one-sided sum of the bins in
/// a band is the mean-square level of the signal in that band.
constexpr double kAnalysisSeconds = 4.0;
struct AnalysisSpectrum {
    double binHz = 1.0;
    std::vector<double> power;  // bins 0..n/2
};
AnalysisSpectrum analysisSpectrum(const std::vector<float>& x, double sampleRate) {
    const auto len = static_cast<size_t>(sampleRate * kAnalysisSeconds);
    const size_t n = pow2SamplesFor(sampleRate, kAnalysisSeconds);
    std::vector<std::complex<double>> a(n);
    double sumW2 = 0.0;
    for (size_t i = 0; i < len && i < x.size(); ++i) {
        const double w = blackmanHarris4(i, len);
        sumW2 += w * w;
        a[i] = {static_cast<double>(x[i]) * w, 0.0};
    }
    qualityFft(a);
    AnalysisSpectrum sp;
    sp.binHz = sampleRate / static_cast<double>(n);
    sp.power.assign(n / 2 + 1, 0.0);
    for (size_t k = 1; k < n / 2; ++k) {
        sp.power[k] = 2.0 * std::norm(a[k]) / (static_cast<double>(n) * sumW2);
    }
    return sp;
}

/// RMS of the content below 16 kHz, in dB.
double rmsBelow16kDb(const AnalysisSpectrum& sp) {
    double sum = 0.0;
    for (size_t k = 1; k < sp.power.size(); ++k) {
        if (static_cast<double>(k) * sp.binHz >= 16000.0) break;
        sum += sp.power[k];
    }
    return 10.0 * std::log10(std::max(sum, 1e-30));
}

/// 24 log-spaced band levels from 40 Hz to 16 kHz in dB; a band more than 60 dB
/// below the strongest reads as that floor (as the block-rate probe reads it).
std::array<double, 24> bandLevelsDb(const AnalysisSpectrum& sp) {
    constexpr double kLo = 40.0;
    constexpr double kHi = 16000.0;
    std::array<double, 24> e{};
    const double logRatio = std::log(kHi / kLo) / 24.0;
    for (size_t k = 1; k < sp.power.size(); ++k) {
        const double f = static_cast<double>(k) * sp.binHz;
        if (f < kLo || f >= kHi) continue;
        const auto b = std::min<size_t>(23, static_cast<size_t>(std::floor(std::log(f / kLo) / logRatio)));
        e[b] += sp.power[k];
    }
    const double mx = *std::max_element(e.begin(), e.end());
    std::array<double, 24> db{};
    for (size_t b = 0; b < 24; ++b) db[b] = 10.0 * std::log10(std::max(e[b], mx * 1e-6 + 1e-300));
    return db;
}

/// Peak power within +-4 Hz of `hz` (covers the analysis window's main lobe).
double peakPowerNear(const AnalysisSpectrum& sp, double hz) {
    const auto lo = static_cast<size_t>(std::max(1.0, std::floor((hz - 4.0) / sp.binHz)));
    const auto hi = std::min(sp.power.size() - 1, static_cast<size_t>(std::ceil((hz + 4.0) / sp.binHz)));
    double p = 0.0;
    for (size_t k = lo; k <= hi; ++k) p = std::max(p, sp.power[k]);
    return p;
}

// The 44.1 kHz renders as they were before T5.8 (captured on unchanged code,
// MSVC Release): the fix must not move the 44.1 kHz sound (B3). Compared with
// the shared cross-toolchain tolerances of render_fingerprint.h.
const RenderFingerprint kSpectralFreeze44k1Before{
    0.710541823, 0.999999881, 0.640696373, 1332.87311,
    {-0.817696393f, 0.497365177f, -0.0836223289f, -0.345825851f, 0.710323453f, -0.941413224f,
     -0.908878088f, 0.708568454f, -0.420819789f, 0.0811408088f, 0.268551111f, 0.598448634f,
     -0.818161249f, 0.956526160f, -0.999785721f, 0.943639040f, 0.634393215f, -0.195090383f,
     -0.290284544f, 0.707106709f, -0.956940174f, 0.980785191f, -0.539884806f, 0.923479855f,
     0.215480685f, -0.999174654f, 0.135513887f, 0.948989093f, 0.460983306f, -0.803631067f,
     -0.714385509f, 0.578369975f}};
const RenderFingerprint kAdditive44k1Before{
    0.706903276, 1.75148952, 0.590794343, 14206.5664,
    {0.0433639623f, 0.851085424f, 0.575088799f, -1.26967287f, 0.0816541538f, -0.0604062304f,
     1.00283086f, 0.394037277f, 0.334955871f, -0.118008882f, -0.863818884f, -1.59722257f,
     -0.842502058f, 0.356389701f, 1.20548499f, 0.455819875f, 0.934215903f, -0.242685050f,
     -0.266692430f, 0.344982088f, 0.528992772f, -0.366398364f, -0.272640139f, -0.854530811f,
     0.228763178f, 0.554285586f, -1.29851949f, 1.36717248f, -0.125923142f, 0.151502967f,
     -0.709946573f, 0.530334651f}};

} // namespace

TEST_CASE("SelectableOscillator_SpectralFreezeTracksPitchAtEveryRate",
          "[systems][selectable_oscillator][spectral_freeze][rate]") {
    constexpr std::array<int, 7> kNotes{24, 36, 48, 60, 72, 84, 96};
    constexpr std::array<float, 2> kOffsets{0.0f, -12.0f};

    SECTION("every note within 3 cents at 44.1, 96 and 192 kHz") {
        for (const double sampleRate : kRateCheckRates) {
            const auto settle = static_cast<size_t>(0.2 * sampleRate);
            const size_t capture = pow2SamplesFor(sampleRate, 1.0);
            for (const float offset : kOffsets) {
                for (const int note : kNotes) {
                    const int heard = note + static_cast<int>(offset);
                    if (heard < 24) continue;
                    SelectableOscillator osc;
                    setUpSpectralFreeze(osc, sampleRate, midiToHz(note), offset);
                    const auto x = renderQualityCapture(osc, settle, capture);
                    const double expectedHz = midiToHz(heard);
                    const double hz = refinedPeakHz(x, sampleRate, 0.25 * expectedHz, 4.0 * expectedHz);
                    const double cents = hz > 0.0 ? 1200.0 * std::log2(hz / expectedHz) : 1.0e6;
                    INFO("rate " << sampleRate << " Hz, MIDI " << note << ", offset " << offset
                         << " st: expected " << expectedHz << " Hz, measured " << hz << " Hz ("
                         << cents << " cents)");
                    CHECK(std::abs(cents) <= 3.0);
                }
            }
        }
    }

    SECTION("the 44.1 kHz render is the one before the change") {
        std::vector<float> render;
        for (const float offset : kOffsets) {
            for (const int note : {24, 60, 96}) {
                SelectableOscillator osc;
                setUpSpectralFreeze(osc, kSampleRate, midiToHz(note), offset);
                const auto x = renderQualityCapture(osc, 4096, 4096);
                render.insert(render.end(), x.begin(), x.end());
            }
        }
        const auto fp = Krate::DSP::TestUtils::fingerprintRender(render);
        const auto cmp = Krate::DSP::TestUtils::compareFingerprints(fp, kSpectralFreeze44k1Before);
        INFO("fingerprint " << fingerprintLiteral(fp) << "; " << cmp.detail);
        REQUIRE(fp.rms > 0.1);  // not vacuous
        REQUIRE(cmp.withinTolerance());
    }

    SECTION("prepare, then reset and render, allocates nothing after prepare") {
        TestHelpers::AllocationDetector::instance().startTracking();
        TestHelpers::allocateObservably();
        REQUIRE(TestHelpers::AllocationDetector::instance().stopTracking() > 0);  // the detector counts

        for (const double sampleRate : kRateCheckRates) {
            SelectableOscillator osc;
            setUpSpectralFreeze(osc, sampleRate, 440.0, 0.0f);
            std::array<float, kBlockSize> block{};
            TestHelpers::AllocationDetector::instance().startTracking();
            osc.reset();
            osc.setFrequency(110.0f);
            osc.setParam(OscParam::SpectralPitchShift, -12.0f);
            for (int i = 0; i < 64; ++i) osc.processBlock(block.data(), kBlockSize);
            const auto allocs = TestHelpers::AllocationDetector::instance().stopTracking();
            INFO("rate " << sampleRate << " Hz: " << allocs << " allocations");
            REQUIRE(allocs == 0);
        }
    }
}

TEST_CASE("SelectableOscillator_AdditiveLevelIndependentOfRate",
          "[systems][selectable_oscillator][additive][rate]") {
    SECTION("level and spectrum below 16 kHz match 44.1 kHz; nothing above 22.05 kHz") {
        for (const auto& c : kAdditiveRateCases) {
            double refRmsDb = 0.0;
            std::array<double, 24> refBands{};
            for (const double sampleRate : kRateCheckRates) {
                SelectableOscillator osc;
                setUpAdditive(osc, sampleRate, c);
                const auto settle = static_cast<size_t>(0.2 * sampleRate);
                const auto x = renderQualityCapture(osc, settle, static_cast<size_t>(sampleRate * kAnalysisSeconds));
                const auto sp = analysisSpectrum(x, sampleRate);
                const double rmsDb = rmsBelow16kDb(sp);
                const auto bands = bandLevelsDb(sp);
                if (sampleRate == kSampleRate) {
                    refRmsDb = rmsDb;
                    refBands = bands;
                    REQUIRE(rmsDb > -40.0);  // not vacuous
                    continue;
                }

                INFO(c.hz << " Hz, " << c.partials << " partials, rate " << sampleRate
                     << " Hz: RMS below 16 kHz " << rmsDb << " dB, " << refRmsDb << " dB at 44.1 kHz ("
                     << (rmsDb - refRmsDb) << " dB)");
                CHECK(std::abs(rmsDb - refRmsDb) <= 0.5);
                for (size_t b = 0; b < bands.size(); ++b) {
                    INFO("band " << b << ": " << bands[b] << " dB, " << refBands[b] << " dB at 44.1 kHz");
                    CHECK(std::abs(bands[b] - refBands[b]) <= 1.5);
                }

                // Every partial above 22.05 kHz is silent.
                const double fundamental = peakPowerNear(sp, c.hz);
                REQUIRE(fundamental > 0.0);
                double worstDbc = -300.0;
                double worstHz = 0.0;
                for (size_t n = 1; n <= c.partials; ++n) {
                    const double f = static_cast<double>(n) * c.hz;
                    if (f < 22050.0) continue;
                    if (f + 4.0 >= 0.5 * sampleRate) break;
                    const double dbc =
                        10.0 * std::log10(std::max(peakPowerNear(sp, f), 1e-300) / fundamental);
                    if (dbc > worstDbc) {
                        worstDbc = dbc;
                        worstHz = f;
                    }
                }
                INFO("loudest partial above 22.05 kHz: " << worstHz << " Hz at " << worstDbc << " dBc");
                CHECK(worstDbc <= -60.0);
            }
        }
    }

    SECTION("the 44.1 kHz render is the one before the change") {
        std::vector<float> render;
        for (const auto& c : kAdditiveRateCases) {
            SelectableOscillator osc;
            setUpAdditive(osc, kSampleRate, c);
            const auto x = renderQualityCapture(osc, 4096, 4096);
            render.insert(render.end(), x.begin(), x.end());
        }
        const auto fp = Krate::DSP::TestUtils::fingerprintRender(render);
        const auto cmp = Krate::DSP::TestUtils::compareFingerprints(fp, kAdditive44k1Before);
        INFO("fingerprint " << fingerprintLiteral(fp) << "; " << cmp.detail);
        REQUIRE(fp.rms > 0.1);  // not vacuous
        REQUIRE(cmp.withinTolerance());
    }

    SECTION("prepare, then reset and render, allocates nothing after prepare") {
        TestHelpers::AllocationDetector::instance().startTracking();
        TestHelpers::allocateObservably();
        REQUIRE(TestHelpers::AllocationDetector::instance().stopTracking() > 0);  // the detector counts

        for (const double sampleRate : kRateCheckRates) {
            SelectableOscillator osc;
            setUpAdditive(osc, sampleRate, kAdditiveRateCases[1]);
            std::array<float, kBlockSize> block{};
            TestHelpers::AllocationDetector::instance().startTracking();
            osc.reset();
            osc.setFrequency(1000.0f);
            osc.setParam(OscParam::AdditiveNumPartials, 64.0f);
            for (int i = 0; i < 64; ++i) osc.processBlock(block.data(), kBlockSize);
            const auto allocs = TestHelpers::AllocationDetector::instance().stopTracking();
            INFO("rate " << sampleRate << " Hz: " << allocs << " allocations");
            REQUIRE(allocs == 0);
        }
    }
}
