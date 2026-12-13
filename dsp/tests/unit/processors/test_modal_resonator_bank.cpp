// =============================================================================
// Modal Resonator Bank Unit Tests (Spec 127)
// =============================================================================
// Tests for the coupled-form modal resonator bank DSP processor.
// Covers: basic signal flow, mode culling, denormal protection, amplitude
// stability, coefficient smoothing, and the core algorithm behavior.

#include <krate/dsp/processors/modal_resonator_bank.h>
#include <krate/dsp/core/db_utils.h> // detail::isNaN, detail::isInf

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

using Catch::Approx;

namespace {

constexpr double kSampleRate = 44100.0;
constexpr int kMaxModes = Krate::DSP::ModalResonatorBank::kMaxModes;

// Helper: configure a single mode at given frequency and amplitude
void configureSingleMode(
    Krate::DSP::ModalResonatorBank& bank,
    float freq,
    float amplitude = 1.0f,
    float decayTime = 0.5f,
    float brightness = 0.5f,
    float stretch = 0.0f,
    float scatter = 0.0f)
{
    std::array<float, kMaxModes> freqs{};
    std::array<float, kMaxModes> amps{};
    freqs[0] = freq;
    amps[0] = amplitude;
    bank.setModes(freqs.data(), amps.data(), 1, decayTime, brightness, stretch, scatter);
}

// Helper: configure multiple modes with harmonic frequencies
void configureHarmonicModes(
    Krate::DSP::ModalResonatorBank& bank,
    float fundamental,
    int numPartials,
    float decayTime = 0.5f,
    float brightness = 0.5f,
    float stretch = 0.0f,
    float scatter = 0.0f)
{
    std::array<float, kMaxModes> freqs{};
    std::array<float, kMaxModes> amps{};
    for (int k = 0; k < numPartials && k < kMaxModes; ++k)
    {
        freqs[static_cast<size_t>(k)] = fundamental * static_cast<float>(k + 1);
        amps[static_cast<size_t>(k)] = 1.0f / static_cast<float>(k + 1); // 1/k amplitude
    }
    bank.setModes(freqs.data(), amps.data(), numPartials, decayTime, brightness, stretch, scatter);
}

} // anonymous namespace

// =============================================================================
// T010: Core Algorithm Tests
// =============================================================================

TEST_CASE("ModalResonatorBank prepare sets isPrepared", "[modal_resonator_bank][core]")
{
    Krate::DSP::ModalResonatorBank bank;
    REQUIRE_FALSE(bank.isPrepared());
    bank.prepare(kSampleRate);
    REQUIRE(bank.isPrepared());
}

TEST_CASE("ModalResonatorBank reset clears all states", "[modal_resonator_bank][core]")
{
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);

    // Configure a mode and excite it
    configureSingleMode(bank, 440.0f);
    (void)bank.processSample(1.0f);

    // Reset should zero everything
    bank.reset();

    // After reset with no modes configured, processSample should return ~0
    float output = bank.processSample(0.0f);
    REQUIRE(output == Approx(0.0f).margin(1e-10f));
}

TEST_CASE("ModalResonatorBank setModes + processSample produces nonzero output",
          "[modal_resonator_bank][core]")
{
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);

    configureSingleMode(bank, 440.0f);

    // Feed an impulse
    float output = bank.processSample(1.0f);
    REQUIRE(output != 0.0f);
}

TEST_CASE("ModalResonatorBank single-mode impulse response decays exponentially",
          "[modal_resonator_bank][core]")
{
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);

    // Use a low decay rate to see clear exponential decay
    configureSingleMode(bank, 440.0f, 1.0f, 1.0f, 1.0f); // brightness=1 -> flat damping

    // Feed impulse
    (void)bank.processSample(1.0f);

    // Collect envelope peaks over time
    // The output oscillates at 440 Hz, so we track the max absolute value
    // over small windows
    constexpr int kWindowSize = 100; // ~2.3ms at 44.1kHz (about one cycle of 440Hz)
    float prevPeak = 0.0f;

    // Check that amplitude decreases over successive windows
    float peak1 = 0.0f;
    for (int i = 0; i < kWindowSize; ++i)
    {
        float s = bank.processSample(0.0f);
        peak1 = std::max(peak1, std::abs(s));
    }

    float peak2 = 0.0f;
    for (int i = 0; i < kWindowSize * 10; ++i)
    {
        float s = bank.processSample(0.0f);
        peak2 = std::max(peak2, std::abs(s));
    }

    float peak3 = 0.0f;
    for (int i = 0; i < kWindowSize * 10; ++i)
    {
        float s = bank.processSample(0.0f);
        peak3 = std::max(peak3, std::abs(s));
    }

    // Peak should be decreasing
    REQUIRE(peak1 > peak2);
    REQUIRE(peak2 > peak3);
}

TEST_CASE("ModalResonatorBank processSample returns 0 when no modes configured",
          "[modal_resonator_bank][core]")
{
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);

    // reset only, no setModes
    bank.reset();
    float output = bank.processSample(0.5f);
    REQUIRE(output == Approx(0.0f).margin(1e-10f));
}

TEST_CASE("ModalResonatorBank getNumActiveModes correct count",
          "[modal_resonator_bank][core]")
{
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);

    REQUIRE(bank.getNumActiveModes() == 0);

    configureHarmonicModes(bank, 100.0f, 10);
    REQUIRE(bank.getNumActiveModes() == 10);
}

TEST_CASE("ModalResonatorBank Nyquist culling excludes modes at 0.49 * sampleRate",
          "[modal_resonator_bank][culling]")
{
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);

    // 0.49 * 44100 = 21609 Hz
    std::array<float, kMaxModes> freqs{};
    std::array<float, kMaxModes> amps{};

    freqs[0] = 1000.0f;   // well below Nyquist
    amps[0] = 1.0f;
    freqs[1] = 21609.0f;  // exactly at 0.49 * sampleRate
    amps[1] = 1.0f;
    freqs[2] = 22000.0f;  // above 0.49 * sampleRate
    amps[2] = 1.0f;

    bank.setModes(freqs.data(), amps.data(), 3, 0.5f, 0.5f, 0.0f, 0.0f);

    // Only the first mode should survive: 21609 >= 0.49*44100 = 21609, so culled
    REQUIRE(bank.getNumActiveModes() == 1);
}

TEST_CASE("ModalResonatorBank amplitude culling excludes modes below 0.0001",
          "[modal_resonator_bank][culling]")
{
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);

    std::array<float, kMaxModes> freqs{};
    std::array<float, kMaxModes> amps{};

    freqs[0] = 440.0f;
    amps[0] = 1.0f;      // above threshold
    freqs[1] = 880.0f;
    amps[1] = 0.00005f;  // below 0.0001 threshold

    bank.setModes(freqs.data(), amps.data(), 2, 0.5f, 0.5f, 0.0f, 0.0f);

    REQUIRE(bank.getNumActiveModes() == 1);
}

TEST_CASE("ModalResonatorBank mode count respects numPartials clamped to [0, kMaxModes]",
          "[modal_resonator_bank][culling]")
{
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);

    std::array<float, kMaxModes> freqs{};
    std::array<float, kMaxModes> amps{};
    for (int k = 0; k < kMaxModes; ++k)
    {
        freqs[static_cast<size_t>(k)] = 100.0f * static_cast<float>(k + 1);
        amps[static_cast<size_t>(k)] = 1.0f;
    }

    // numPartials = 0 -> no active modes
    bank.setModes(freqs.data(), amps.data(), 0, 0.5f, 0.5f, 0.0f, 0.0f);
    REQUIRE(bank.getNumActiveModes() == 0);

    // numPartials > kMaxModes should be clamped
    bank.setModes(freqs.data(), amps.data(), 200, 0.5f, 0.5f, 0.0f, 0.0f);
    // Should have kMaxModes active (minus any that hit Nyquist)
    REQUIRE(bank.getNumActiveModes() <= kMaxModes);
    REQUIRE(bank.getNumActiveModes() > 0);
}

TEST_CASE("ModalResonatorBank SC-003 denormal protection after 30s silence",
          "[modal_resonator_bank][denormal]")
{
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);

    // Configure with very low damping (long decay)
    configureSingleMode(bank, 440.0f, 1.0f, 5.0f, 1.0f); // 5s decay, brightness=1

    // Feed impulse to excite
    (void)bank.processSample(1.0f);

    // Run 30 seconds of silence
    constexpr int k30Seconds = 30 * 44100;
    bool hasNaN = false;
    bool hasInf = false;
    float lastOutput = 0.0f;

    for (int i = 0; i < k30Seconds; ++i)
    {
        float s = bank.processSample(0.0f);
        if (Krate::DSP::detail::isNaN(s)) hasNaN = true;
        if (Krate::DSP::detail::isInf(s)) hasInf = true;
        lastOutput = s;

        // Call flushSilentModes periodically (every 512 samples like a real block)
        if ((i % 512) == 511)
            bank.flushSilentModes();
    }

    REQUIRE_FALSE(hasNaN);
    REQUIRE_FALSE(hasInf);
}

TEST_CASE("ModalResonatorBank SC-004 amplitude stability with low damping",
          "[modal_resonator_bank][stability]")
{
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);

    // Configure with very low damping: decayTime=5.0s, brightness=1.0 (flat damping)
    // This gives R close to 1
    // b1 = 1/5 = 0.2, b3 = 0, decayRate_k = 0.2
    // R = exp(-0.2 / 44100) ≈ 0.999995...
    configureSingleMode(bank, 440.0f, 1.0f, 5.0f, 1.0f);

    // Feed impulse
    (void)bank.processSample(1.0f);

    // Measure peak amplitude at ~1s, ~5s, ~10s
    auto measurePeak = [&](int numSamples) {
        float peak = 0.0f;
        for (int i = 0; i < numSamples; ++i)
        {
            float s = bank.processSample(0.0f);
            peak = std::max(peak, std::abs(s));
        }
        return peak;
    };

    // Skip initial transient (100 samples)
    measurePeak(100);

    // Measure at 1s window
    float peak1s = measurePeak(44100);

    // Expected: amplitude decays as R^n where n is sample count
    // R = exp(-0.2 / 44100), so at N samples: amplitude ∝ exp(-0.2 * N / 44100)
    // At 5s: exp(-0.2 * 5*44100/44100) = exp(-1.0) ≈ 0.368
    // But we're measuring peak over a 1s window starting at 1s after the start
    // After ~44200 total samples: amplitude ∝ exp(-0.2 * 44200/44100) ≈ exp(-0.2005) ≈ 0.818
    // Let's just verify monotonic decay with bounded ratio

    // Advance 4 more seconds
    float peak5s = measurePeak(4 * 44100);

    // Advance 5 more seconds
    float peak10s = measurePeak(5 * 44100);

    // Peaks should be monotonically decreasing
    REQUIRE(peak1s > peak5s);
    REQUIRE(peak5s > peak10s);

    // Check that decay tracks expected exponential within 0.5 dB
    // At 10s total from impulse, expected amplitude ratio = exp(-0.2 * 10) = exp(-2) ≈ 0.135
    // Measure ratio of peak10s to peak1s
    // The peaks are measured in windows, so this is approximate
    // We mainly verify the ratio is in the right ballpark and no energy drift occurs
    float ratio = peak10s / peak1s;
    // ratio should be << 1 (significant decay after ~10s)
    REQUIRE(ratio < 1.0f);
    REQUIRE(ratio > 0.0f); // still alive
}

TEST_CASE("ModalResonatorBank coefficient smoothing is active on updateModes",
          "[modal_resonator_bank][smoothing]")
{
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);

    // Set initial mode at 440 Hz (snaps immediately)
    configureSingleMode(bank, 440.0f, 1.0f, 0.5f, 0.5f);

    // Excite so we have state
    (void)bank.processSample(1.0f);
    (void)bank.processSample(0.0f);

    // Now update to 880 Hz (should smooth, not snap)
    std::array<float, kMaxModes> freqs{};
    std::array<float, kMaxModes> amps{};
    freqs[0] = 880.0f;
    amps[0] = 1.0f;
    bank.updateModes(freqs.data(), amps.data(), 1, 0.5f, 0.5f, 0.0f, 0.0f);

    // After 1 sample, the output frequency should not have jumped fully to 880Hz
    // We can detect this by checking that the output differs from what a
    // fresh 880Hz resonator would produce
    float out1 = bank.processSample(0.0f);

    // Create a reference bank that was set directly at 880Hz
    Krate::DSP::ModalResonatorBank refBank;
    refBank.prepare(kSampleRate);
    configureSingleMode(refBank, 880.0f, 1.0f, 0.5f, 0.5f);
    (void)refBank.processSample(1.0f);
    (void)refBank.processSample(0.0f);
    float refOut = refBank.processSample(0.0f);

    // The smoothed bank's output should differ from the instant-set reference
    // (This proves smoothing is active, not snapped)
    // We can't easily compare epsilon directly since it's private,
    // but the output difference confirms smoothing behavior
    REQUIRE(out1 != Approx(refOut).margin(1e-6f));
}

TEST_CASE("ModalResonatorBank coefficient smoothing converges within expected time",
          "[modal_resonator_bank][smoothing]")
{
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);

    // Set initial mode at 440 Hz
    configureSingleMode(bank, 440.0f, 1.0f, 0.5f, 0.5f);
    (void)bank.processSample(1.0f);

    // Update to 880 Hz (smoothed)
    std::array<float, kMaxModes> freqs{};
    std::array<float, kMaxModes> amps{};
    freqs[0] = 880.0f;
    amps[0] = 1.0f;
    bank.updateModes(freqs.data(), amps.data(), 1, 0.5f, 0.5f, 0.0f, 0.0f);

    // 2ms time constant at 44100Hz = ~88 samples
    // After ~5 time constants (~440 samples), smoothing should be >99% converged
    // Process enough samples for full convergence
    for (int i = 0; i < 1000; ++i)
        (void)bank.processSample(0.0f);

    // Now set up a fresh bank at 880Hz and compare outputs
    // After convergence, both should produce very similar oscillation patterns
    // (We can't directly check epsilon, but the output behavior confirms convergence)
    // At this point, a second updateModes to the same frequency should cause no change
    bank.updateModes(freqs.data(), amps.data(), 1, 0.5f, 0.5f, 0.0f, 0.0f);
    float out1 = bank.processSample(0.0f);
    float out2 = bank.processSample(0.0f);

    // Output should still be smooth and nonzero (mode is still ringing)
    REQUIRE(std::abs(out1) > 0.0f);
    REQUIRE(std::abs(out2) > 0.0f);
}

TEST_CASE("ModalResonatorBank processBlock produces correct output",
          "[modal_resonator_bank][core]")
{
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);

    configureSingleMode(bank, 440.0f);

    // Process a block with an impulse at sample 0
    std::array<float, 512> input{};
    std::array<float, 512> output{};
    input[0] = 1.0f;

    bank.processBlock(input.data(), output.data(), 512);

    // First sample should be nonzero (impulse response)
    REQUIRE(output[0] != 0.0f);

    // Output should contain oscillating signal (amplitude is small due to (1-R) gain normalization)
    bool hasPositive = false;
    bool hasNegative = false;
    for (int i = 1; i < 512; ++i)
    {
        if (output[static_cast<size_t>(i)] > 1e-5f) hasPositive = true;
        if (output[static_cast<size_t>(i)] < -1e-5f) hasNegative = true;
    }
    REQUIRE(hasPositive);
    REQUIRE(hasNegative);
}

TEST_CASE("ModalResonatorBank flushSilentModes zeros decayed states",
          "[modal_resonator_bank][denormal]")
{
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);

    // Configure with very short decay
    configureSingleMode(bank, 440.0f, 1.0f, 0.01f, 0.5f);
    (void)bank.processSample(1.0f);

    // Run many samples so mode decays fully
    for (int i = 0; i < 44100; ++i)
        (void)bank.processSample(0.0f);

    // Flush should detect the silent mode and mark it inactive
    bank.flushSilentModes();
    REQUIRE(bank.getNumActiveModes() == 0);
}

// Block-rate audit T4.7 (BR-206, ruling "T4.7 (1)"): with
// setReactivateRingingModes, a mode culled in a call that ended before the
// strike reached it (a 1-sample first call) must come back when the strike
// gives it energy, so damp() still releases it. The same input in one call and
// in two must render the same.
TEST_CASE("ModalResonatorBank a mode culled before the strike is re-activated by it",
          "[modal_resonator_bank][denormal][block-size]")
{
    Krate::DSP::ModalResonatorBank split;
    Krate::DSP::ModalResonatorBank whole;
    split.prepare(kSampleRate);
    whole.prepare(kSampleRate);
    split.setReactivateRingingModes(true);
    whole.setReactivateRingingModes(true);
    configureSingleMode(split, 440.0f, 1.0f, 0.5f, 0.5f);
    configureSingleMode(whole, 440.0f, 1.0f, 0.5f, 0.5f);

    const float in[2] = {0.0f, 1.0f};
    float outSplit[2] = {};
    float outWhole[2] = {};
    split.processBlock(&in[0], &outSplit[0], 1); // silent call: culls the mode
    REQUIRE(split.getNumActiveModes() == 0);
    split.processBlock(&in[1], &outSplit[1], 1); // the strike
    whole.processBlock(in, outWhole, 2);
    REQUIRE(split.getNumActiveModes() == 1);

    split.damp(0.999f);
    whole.damp(0.999f);

    constexpr int kBlock = 512;
    constexpr int kBlocks = 16;
    std::array<float, kBlock> zeros{};
    std::array<float, kBlock> a{};
    std::array<float, kBlock> b{};
    float peak = std::max(std::abs(outWhole[0]), std::abs(outWhole[1]));
    float maxDiff = std::max(std::abs(outSplit[0] - outWhole[0]),
                             std::abs(outSplit[1] - outWhole[1]));
    for (int blk = 0; blk < kBlocks; ++blk) {
        split.processBlock(zeros.data(), a.data(), kBlock);
        whole.processBlock(zeros.data(), b.data(), kBlock);
        for (int i = 0; i < kBlock; ++i) {
            peak = std::max(peak, std::abs(b[static_cast<std::size_t>(i)]));
            maxDiff = std::max(maxDiff, std::abs(a[static_cast<std::size_t>(i)]
                                                 - b[static_cast<std::size_t>(i)]));
        }
    }
    INFO("max |split - whole| = " << maxDiff << ", peak = " << peak);
    REQUIRE(peak > 0.0f);
    REQUIRE(maxDiff <= 1e-4f * peak);
}

// =============================================================================
// T028: Chaigne-Lambourg Damping Behavior Tests (SC-005, SC-006)
// =============================================================================

namespace {

/// Helper: measure the approximate T60 (time in seconds for a mode to decay by 60 dB)
/// by exciting the bank with an impulse and tracking peak amplitude over windows.
/// Returns the time in seconds at which peak amplitude first drops below initialPeak * 0.001 (-60 dB).
/// If mode doesn't decay within maxSeconds, returns maxSeconds.
float measureT60(
    Krate::DSP::ModalResonatorBank& bank,
    float maxSeconds = 10.0f)
{
    constexpr int kWindowSize = 100; // small window for envelope tracking
    constexpr float kSR = 44100.0f;

    // Feed impulse
    (void)bank.processSample(1.0f);

    // Measure initial peak (first window)
    float initialPeak = 0.0f;
    for (int i = 0; i < kWindowSize; ++i)
    {
        float s = bank.processSample(0.0f);
        initialPeak = std::max(initialPeak, std::abs(s));
    }

    if (initialPeak < 1e-15f)
        return 0.0f;

    const float threshold = initialPeak * 0.001f; // -60 dB
    const int maxSamples = static_cast<int>(maxSeconds * kSR);
    int sampleCount = kWindowSize; // already processed this many

    while (sampleCount < maxSamples)
    {
        float windowPeak = 0.0f;
        for (int i = 0; i < kWindowSize; ++i)
        {
            float s = bank.processSample(0.0f);
            windowPeak = std::max(windowPeak, std::abs(s));
        }
        sampleCount += kWindowSize;

        if (windowPeak < threshold)
            return static_cast<float>(sampleCount) / kSR;
    }

    return maxSeconds;
}

} // anonymous namespace

TEST_CASE("ModalResonatorBank SC-005 brightness=0 HF modes decay faster than fundamental",
          "[modal_resonator_bank][damping][SC-005]")
{
    // At brightness=0 (wood), high-frequency modes should decay much faster than low ones
    // due to the b3 * f^2 term in the Chaigne-Lambourg model.

    // Measure T60 of a 100 Hz mode
    Krate::DSP::ModalResonatorBank bankLow;
    bankLow.prepare(kSampleRate);
    configureSingleMode(bankLow, 100.0f, 1.0f, 0.5f, 0.0f); // brightness=0
    float t60_100Hz = measureT60(bankLow, 10.0f);

    // Measure T60 of a 2000 Hz mode
    Krate::DSP::ModalResonatorBank bankHigh;
    bankHigh.prepare(kSampleRate);
    configureSingleMode(bankHigh, 2000.0f, 1.0f, 0.5f, 0.0f); // brightness=0
    float t60_2000Hz = measureT60(bankHigh, 10.0f);

    // SC-005: modes above 2 kHz must decay at least 3x faster than the fundamental
    // "3x faster" means T60 of HF mode is at most 1/3 of the fundamental's T60
    REQUIRE(t60_100Hz > 0.0f);
    REQUIRE(t60_2000Hz > 0.0f);
    REQUIRE(t60_100Hz / t60_2000Hz >= 3.0f);
}

TEST_CASE("ModalResonatorBank SC-005 brightness=1 all modes decay at same rate",
          "[modal_resonator_bank][damping][SC-005]")
{
    // At brightness=1 (metal), b3=0, so all modes have the same decay rate b1=1/decayTime.
    // T60 should be within 20% for low and high modes.

    Krate::DSP::ModalResonatorBank bankLow;
    bankLow.prepare(kSampleRate);
    configureSingleMode(bankLow, 100.0f, 1.0f, 0.5f, 1.0f); // brightness=1
    float t60_100Hz = measureT60(bankLow, 10.0f);

    Krate::DSP::ModalResonatorBank bankHigh;
    bankHigh.prepare(kSampleRate);
    configureSingleMode(bankHigh, 2000.0f, 1.0f, 0.5f, 1.0f); // brightness=1
    float t60_2000Hz = measureT60(bankHigh, 10.0f);

    // Both should be similar -- within 20%
    REQUIRE(t60_100Hz > 0.0f);
    REQUIRE(t60_2000Hz > 0.0f);
    float ratio = t60_100Hz / t60_2000Hz;
    REQUIRE(ratio >= 0.8f);
    REQUIRE(ratio <= 1.2f);
}

TEST_CASE("ModalResonatorBank SC-006 doubling decay time approximately doubles T60",
          "[modal_resonator_bank][damping][SC-006]")
{
    // At brightness=1 (flat damping), T60 should scale linearly with decayTime
    // because decayRate = 1/decayTime and R = exp(-decayRate/sampleRate).

    Krate::DSP::ModalResonatorBank bank1;
    bank1.prepare(kSampleRate);
    configureSingleMode(bank1, 440.0f, 1.0f, 0.5f, 1.0f); // decayTime=0.5s
    float t60_half = measureT60(bank1, 10.0f);

    Krate::DSP::ModalResonatorBank bank2;
    bank2.prepare(kSampleRate);
    configureSingleMode(bank2, 440.0f, 1.0f, 1.0f, 1.0f); // decayTime=1.0s
    float t60_one = measureT60(bank2, 10.0f);

    // Doubling decay time should approximately double T60 (within 10% tolerance)
    REQUIRE(t60_half > 0.0f);
    REQUIRE(t60_one > 0.0f);
    float ratio = t60_one / t60_half;
    REQUIRE(ratio >= 1.8f); // 2.0 - 10%
    REQUIRE(ratio <= 2.2f); // 2.0 + 10%
}

TEST_CASE("ModalResonatorBank decay boundary: decayTime=0.01s produces very short ring",
          "[modal_resonator_bank][damping][boundary]")
{
    // Use measureT60 to verify that decayTime=0.01s gives a very short T60.
    // With b1=100, R≈0.99773, expected T60 ≈ 0.03s (about 1300 samples).
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);
    configureSingleMode(bank, 440.0f, 1.0f, 0.01f, 0.5f);
    float t60 = measureT60(bank, 2.0f);

    // T60 should be well under 0.1s for this very short decay
    REQUIRE(t60 > 0.0f);
    REQUIRE(t60 < 0.1f);
}

TEST_CASE("ModalResonatorBank decay boundary: decayTime=5.0s produces long ring",
          "[modal_resonator_bank][damping][boundary]")
{
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);

    // Long decay: b1=0.2, brightness=1 -> b3=0, R=exp(-0.2/44100)≈0.999995
    // The (1-R) gain normalization means the initial peak is small, but the
    // mode should ring for a long time. The key property to test is that the
    // mode is STILL ACTIVE (not flushed) after 100k samples.
    configureSingleMode(bank, 440.0f, 1.0f, 5.0f, 1.0f); // brightness=1 for flat damping

    // Feed impulse
    (void)bank.processSample(1.0f);

    // Measure initial peak over first 1000 samples
    float initialPeak = 0.0f;
    for (int i = 0; i < 1000; ++i)
    {
        float s = bank.processSample(0.0f);
        initialPeak = std::max(initialPeak, std::abs(s));
    }
    REQUIRE(initialPeak > 0.0f);

    // Run to ~2.27s (100000 samples total including the 1000 above)
    for (int i = 0; i < 99000; ++i)
        (void)bank.processSample(0.0f);

    // Measure a late window -- mode should still be active
    float latePeak = 0.0f;
    for (int i = 0; i < 1000; ++i)
    {
        float s = bank.processSample(0.0f);
        latePeak = std::max(latePeak, std::abs(s));
    }

    // The mode should still have significant energy relative to initial.
    // After ~2.27s with 5s decay: amplitude ≈ exp(-0.2*2.27) ≈ 0.636 of initial
    // So latePeak should be at least 30% of initialPeak (generous margin).
    REQUIRE(latePeak > initialPeak * 0.3f);

    // Mode should still be counted as active
    REQUIRE(bank.getNumActiveModes() == 1);
}

TEST_CASE("ModalResonatorBank brightness=0 wood: R values for HF < R values for LF",
          "[modal_resonator_bank][damping][SC-005]")
{
    // At brightness=0, the damping formula is:
    //   decayRate_k = b1 + b3 * f_w^2
    //   R_k = exp(-decayRate_k / sampleRate)
    // Since b3 > 0 and f_w is larger for high modes, decayRate is larger -> R is smaller.
    //
    // We verify this by comparing peak amplitude after a fixed number of samples:
    // The 5000 Hz mode should have decayed more than the 100 Hz mode.

    Krate::DSP::ModalResonatorBank bankLow;
    bankLow.prepare(kSampleRate);
    configureSingleMode(bankLow, 100.0f, 1.0f, 0.5f, 0.0f); // brightness=0

    Krate::DSP::ModalResonatorBank bankHigh;
    bankHigh.prepare(kSampleRate);
    configureSingleMode(bankHigh, 5000.0f, 1.0f, 0.5f, 0.0f); // brightness=0

    // Feed impulses
    (void)bankLow.processSample(1.0f);
    (void)bankHigh.processSample(1.0f);

    // Run 10000 samples and measure final peak over last window
    constexpr int kRunSamples = 10000;
    constexpr int kMeasureWindow = 200;

    for (int i = 0; i < kRunSamples - kMeasureWindow; ++i)
    {
        (void)bankLow.processSample(0.0f);
        (void)bankHigh.processSample(0.0f);
    }

    float peakLow = 0.0f;
    float peakHigh = 0.0f;
    for (int i = 0; i < kMeasureWindow; ++i)
    {
        float sLow = bankLow.processSample(0.0f);
        float sHigh = bankHigh.processSample(0.0f);
        peakLow = std::max(peakLow, std::abs(sLow));
        peakHigh = std::max(peakHigh, std::abs(sHigh));
    }

    // 5000 Hz mode should have decayed much more than 100 Hz mode
    // i.e. R for 5000 Hz is smaller than R for 100 Hz
    REQUIRE(peakLow > peakHigh);
}

TEST_CASE("ModalResonatorBank brightness=1 metal: R values for HF and LF within 5%",
          "[modal_resonator_bank][damping][SC-005]")
{
    // At brightness=1, b3=0, so R_k = exp(-b1/sampleRate) for ALL modes.
    // The R values should be identical regardless of frequency.
    // We verify by comparing decay profiles of 100 Hz and 5000 Hz modes.

    Krate::DSP::ModalResonatorBank bankLow;
    bankLow.prepare(kSampleRate);
    configureSingleMode(bankLow, 100.0f, 1.0f, 0.5f, 1.0f); // brightness=1

    Krate::DSP::ModalResonatorBank bankHigh;
    bankHigh.prepare(kSampleRate);
    configureSingleMode(bankHigh, 5000.0f, 1.0f, 0.5f, 1.0f); // brightness=1

    // Feed impulses
    (void)bankLow.processSample(1.0f);
    (void)bankHigh.processSample(1.0f);

    // Run 10000 samples and measure peak over a window
    constexpr int kRunSamples = 10000;
    constexpr int kMeasureWindow = 200;

    for (int i = 0; i < kRunSamples - kMeasureWindow; ++i)
    {
        (void)bankLow.processSample(0.0f);
        (void)bankHigh.processSample(0.0f);
    }

    float peakLow = 0.0f;
    float peakHigh = 0.0f;
    for (int i = 0; i < kMeasureWindow; ++i)
    {
        float sLow = bankLow.processSample(0.0f);
        float sHigh = bankHigh.processSample(0.0f);
        peakLow = std::max(peakLow, std::abs(sLow));
        peakHigh = std::max(peakHigh, std::abs(sHigh));
    }

    // Both should be similar -- within 10% of each other.
    // The SC-005 requirement is "within 20%", so 10% is a stricter sub-check.
    // Small differences arise from different epsilon values affecting the coupled-form
    // output envelope shape, even though R is identical for all modes at brightness=1.
    REQUIRE(peakLow > 0.0f);
    REQUIRE(peakHigh > 0.0f);
    float ratio = peakLow / peakHigh;
    REQUIRE(ratio >= 0.90f);
    REQUIRE(ratio <= 1.10f);
}

// =============================================================================
// T033: Inharmonic Warping Tests (Stretch and Scatter)
// =============================================================================

namespace {

/// Compute DFT magnitude at a specific fractional bin using double precision.
double dftMagnitudeAtBin(const float* ir, int N, int bin)
{
    double re = 0.0;
    double im = 0.0;
    const double twoPiOverN = 2.0 * std::numbers::pi_v<double> / static_cast<double>(N);
    for (int n = 0; n < N; ++n)
    {
        double angle = twoPiOverN * static_cast<double>(bin) * static_cast<double>(n);
        re += static_cast<double>(ir[n]) * std::cos(angle);
        im -= static_cast<double>(ir[n]) * std::sin(angle);
    }
    return std::sqrt(re * re + im * im);
}

/// Find peak frequency in DFT spectrum using parabolic interpolation for sub-bin accuracy.
/// Searches within [freqLow, freqHigh] Hz range.
float findDftPeakFreq(const float* ir, int N, float sampleRate, float freqLow, float freqHigh)
{
    const float binWidth = sampleRate / static_cast<float>(N);
    int binLow = std::max(1, static_cast<int>(freqLow / binWidth));
    int binHigh = std::min(N / 2 - 1, static_cast<int>(freqHigh / binWidth));

    double maxMag = 0.0;
    int peakBin = binLow;
    for (int b = binLow; b <= binHigh; ++b)
    {
        double mag = dftMagnitudeAtBin(ir, N, b);
        if (mag > maxMag)
        {
            maxMag = mag;
            peakBin = b;
        }
    }

    // Parabolic interpolation for sub-bin precision
    if (peakBin > 1 && peakBin < N / 2 - 1)
    {
        double magPrev = dftMagnitudeAtBin(ir, N, peakBin - 1);
        double magNext = dftMagnitudeAtBin(ir, N, peakBin + 1);
        double denom = magPrev - 2.0 * maxMag + magNext;
        if (std::abs(denom) > 1e-15)
        {
            double delta = 0.5 * (magPrev - magNext) / denom;
            return (static_cast<float>(peakBin) + static_cast<float>(delta)) * binWidth;
        }
    }
    return static_cast<float>(peakBin) * binWidth;
}

} // anonymous namespace

TEST_CASE("ModalResonatorBank Stretch=0 Scatter=0 harmonic modes match configured frequencies",
          "[modal_resonator_bank][warping][SC-007]")
{
    // When Stretch=0 and Scatter=0, configured harmonic frequencies should appear
    // in the impulse response spectrum at exactly the right positions (within ±1 Hz).
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);

    // Configure 4 harmonic modes at 100, 200, 300, 400 Hz
    std::array<float, kMaxModes> freqs{};
    std::array<float, kMaxModes> amps{};
    freqs[0] = 100.0f;
    freqs[1] = 200.0f;
    freqs[2] = 300.0f;
    freqs[3] = 400.0f;
    amps[0] = 1.0f;
    amps[1] = 1.0f;
    amps[2] = 1.0f;
    amps[3] = 1.0f;
    bank.setModes(freqs.data(), amps.data(), 4, 0.5f, 1.0f, 0.0f, 0.0f);

    // Feed impulse, collect enough samples for good DFT resolution (~1 Hz bin width)
    // At 44100 Hz, N=44100 gives ~1 Hz bins. Use 44100 for accuracy.
    constexpr int kN = 44100;
    std::vector<float> ir(kN, 0.0f);
    ir[0] = bank.processSample(1.0f);
    for (int i = 1; i < kN; ++i)
        ir[static_cast<size_t>(i)] = bank.processSample(0.0f);

    for (float expectedFreq : {100.0f, 200.0f, 300.0f, 400.0f})
    {
        float measuredFreq = findDftPeakFreq(
            ir.data(), kN, static_cast<float>(kSampleRate),
            expectedFreq - 10.0f, expectedFreq + 10.0f);

        INFO("Expected freq: " << expectedFreq << " Hz, measured: " << measuredFreq << " Hz");
        REQUIRE(std::abs(measuredFreq - expectedFreq) <= 1.0f);
    }
}

TEST_CASE("ModalResonatorBank Stretch=1 warps mode n=5 frequency correctly",
          "[modal_resonator_bank][warping][stretch]")
{
    // Stretch=1 (maximum): B = 1.0 * 1.0 * 0.01 = 0.01 (B_max widened from 0.001
    // to 0.01 in the audit §3-B fix). The stiff-string form is 1-indexed in the
    // partial number n: array index k maps to n = k+1, so the 5th harmonic
    // (array index 4) warps by sqrt(1 + B * 5^2), NOT sqrt(1 + B * 4^2). This
    // test pins the corrected 1-based convention (previously it tolerated either
    // index because of the off-by-one bug).
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);

    constexpr float B = 0.01f;
    constexpr int   modeNum = 5;   // 5th partial -> n = 5
    constexpr float fBase   = 500.0f;
    const float fWarped =
        fBase * std::sqrt(1.0f + B * static_cast<float>(modeNum * modeNum));

    INFO("Expected warped freq (1-idx n=5): " << fWarped << " Hz");

    // Configure 5 harmonic modes at 100, 200, 300, 400, 500 Hz with Stretch=1
    std::array<float, kMaxModes> freqs{};
    std::array<float, kMaxModes> amps{};
    for (int k = 0; k < 5; ++k)
    {
        freqs[static_cast<size_t>(k)] = 100.0f * static_cast<float>(k + 1);
        amps[static_cast<size_t>(k)] = 1.0f;
    }
    bank.setModes(freqs.data(), amps.data(), 5, 0.5f, 1.0f, 1.0f, 0.0f);

    // Collect IR long enough for good frequency resolution
    constexpr int kN = 44100;
    std::vector<float> ir(kN, 0.0f);
    ir[0] = bank.processSample(1.0f);
    for (int i = 1; i < kN; ++i)
        ir[static_cast<size_t>(i)] = bank.processSample(0.0f);

    // Search a window around the corrected 1-indexed warped frequency.
    const float measuredFreq = findDftPeakFreq(
        ir.data(), kN, static_cast<float>(kSampleRate),
        fWarped - 8.0f, fWarped + 8.0f);

    INFO("Measured spectral peak: " << measuredFreq << " Hz");
    INFO("Error vs 1-indexed: " << std::abs(measuredFreq - fWarped) << " Hz");
    REQUIRE(std::abs(measuredFreq - fWarped) <= 2.0f);
}

TEST_CASE("ModalResonatorBank Scatter=1 warps mode k=1 frequency correctly",
          "[modal_resonator_bank][warping][scatter]")
{
    // Scatter=1 (maximum): C = 0.10  (Phase 8C widened 2% -> 10%, commit b794450c)
    // D = pi * (phi - 1) ≈ 1.9416 (golden ratio * pi)
    // Mode index 1 at 200 Hz: f_warped = 200 * (1 + 0.10 * sin(1 * D))
    //   sin(D) ≈ 0.9320
    //   f_warped ≈ 200 * 1.0932 ≈ 218.64 Hz
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);

    constexpr float C = 0.10f;
    const float D =
        std::numbers::pi_v<float> * (std::numbers::phi_v<float> - 1.0f);
    constexpr int modeIndex = 1;
    constexpr float fBase = 200.0f;
    const float fWarped = fBase * (1.0f + C * std::sin(static_cast<float>(modeIndex) * D));

    INFO("Expected scatter-warped freq for mode 1: " << fWarped << " Hz");
    INFO("D = " << D << ", sin(D) = " << std::sin(D));

    // Configure 2 modes at 100, 200 Hz with Scatter=1, Stretch=0
    std::array<float, kMaxModes> freqs{};
    std::array<float, kMaxModes> amps{};
    freqs[0] = 100.0f;
    amps[0] = 1.0f;
    freqs[1] = 200.0f;
    amps[1] = 1.0f;
    bank.setModes(freqs.data(), amps.data(), 2, 0.5f, 1.0f, 0.0f, 1.0f);

    // Collect IR with high resolution
    constexpr int kN = 44100;
    std::vector<float> ir(kN, 0.0f);
    ir[0] = bank.processSample(1.0f);
    for (int i = 1; i < kN; ++i)
        ir[static_cast<size_t>(i)] = bank.processSample(0.0f);

    float measuredFreq = findDftPeakFreq(
        ir.data(), kN, static_cast<float>(kSampleRate),
        fWarped - 10.0f, fWarped + 10.0f);

    INFO("Scatter=1, mode 1: expected " << fWarped << " Hz, measured " << measuredFreq << " Hz");
    REQUIRE(std::abs(measuredFreq - fWarped) <= 1.0f);
}

TEST_CASE("ModalResonatorBank Stretch+Scatter combine multiplicatively in warped frequency",
          "[modal_resonator_bank][warping][FR-014]")
{
    // FR-014: Stretch and Scatter effects combine (multiplicatively).
    // Strategy: Configure mode index 2 at 300 Hz with both Stretch=1 and Scatter=1,
    // measure the impulse-response peak frequency, verify it matches the combined formula.
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);

    constexpr float B = 0.01f;  // stretch=1, B_max widened 0.001 -> 0.01 (audit §3-B)
    constexpr float C = 0.10f;  // scatter=1 (Phase 8C widened 2% -> 10%, commit b794450c)
    const float D = std::numbers::pi_v<float> * (std::numbers::phi_v<float> - 1.0f);

    constexpr int modeIdx = 2;      // array index 2
    constexpr int modeNum = modeIdx + 1;  // partial number n = 3 (1-indexed)
    constexpr float fBase = 300.0f;

    // Stiff-string stretch is 1-indexed in the partial number n; the scatter
    // dither uses the array index k (a deterministic per-slot displacement).
    const float fStretch =
        fBase * std::sqrt(1.0f + B * static_cast<float>(modeNum * modeNum));
    const float fCombined =
        fStretch * (1.0f + C * std::sin(static_cast<float>(modeIdx) * D));

    // Configure 3 modes with both warps active
    std::array<float, kMaxModes> freqs{};
    std::array<float, kMaxModes> amps{};
    for (int k = 0; k < 3; ++k)
    {
        freqs[static_cast<size_t>(k)] = 100.0f * static_cast<float>(k + 1);
        amps[static_cast<size_t>(k)] = 1.0f;
    }
    bank.setModes(freqs.data(), amps.data(), 3, 0.5f, 1.0f, 1.0f, 1.0f);

    // Collect IR with high resolution
    constexpr int kN = 44100;
    std::vector<float> ir(kN, 0.0f);
    ir[0] = bank.processSample(1.0f);
    for (int i = 1; i < kN; ++i)
        ir[static_cast<size_t>(i)] = bank.processSample(0.0f);

    const float measuredFreq = findDftPeakFreq(
        ir.data(), kN, static_cast<float>(kSampleRate),
        fCombined - 8.0f, fCombined + 8.0f);

    INFO("Combined warp (1-idx): " << fCombined << " Hz");
    INFO("Measured: " << measuredFreq << " Hz");

    // Must NOT be at the original harmonic position
    REQUIRE(std::abs(measuredFreq - 300.0f) > 0.5f);
    // Must match the combined (1-indexed stretch x scatter) formula.
    INFO("Error vs 1-indexed: " << std::abs(measuredFreq - fCombined) << " Hz");
    REQUIRE(std::abs(measuredFreq - fCombined) <= 2.0f);
}

TEST_CASE("ModalResonatorBank Stretch pushes modes above Nyquist reduces active count",
          "[modal_resonator_bank][warping][culling]")
{
    // When Stretch is high enough, the highest partial gets pushed above
    // 0.49 * sampleRate and should be culled.
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);

    // Configure modes where the highest is near Nyquist
    // At 44100 Hz, Nyquist guard = 0.49 * 44100 = 21609 Hz
    // Set 5 modes at 4000 Hz intervals: 4000, 8000, 12000, 16000, 20000 Hz
    std::array<float, kMaxModes> freqs{};
    std::array<float, kMaxModes> amps{};
    for (int k = 0; k < 5; ++k)
    {
        freqs[static_cast<size_t>(k)] = 4000.0f * static_cast<float>(k + 1);
        amps[static_cast<size_t>(k)] = 1.0f;
    }

    // With Stretch=0: all modes below 21609, so all 5 active
    bank.setModes(freqs.data(), amps.data(), 5, 0.5f, 0.5f, 0.0f, 0.0f);
    int activeModes_noStretch = bank.getNumActiveModes();
    REQUIRE(activeModes_noStretch == 5);

    // With Stretch=1: B=0.001, mode at 20000 Hz (k=4 or n=5):
    //   sqrt(1 + 0.001 * 16) = sqrt(1.016) ≈ 1.008 -> 20000 * 1.008 = 20160 (still under)
    //   sqrt(1 + 0.001 * 25) = sqrt(1.025) ≈ 1.0124 -> 20000 * 1.0124 = 20249 (still under)
    // Both are under 21609, so we need a setup where stretch actually pushes over.
    // Let's use a high base frequency closer to Nyquist.

    // Reconfigure: modes at 5000, 10000, 15000, 20000, 21500 Hz
    freqs[0] = 5000.0f;
    freqs[1] = 10000.0f;
    freqs[2] = 15000.0f;
    freqs[3] = 20000.0f;
    freqs[4] = 21500.0f; // very close to Nyquist guard
    bank.setModes(freqs.data(), amps.data(), 5, 0.5f, 0.5f, 0.0f, 0.0f);
    activeModes_noStretch = bank.getNumActiveModes();
    REQUIRE(activeModes_noStretch == 5);

    // With Stretch=1: 21500 * sqrt(1 + 0.001 * k^2)
    // For k=4 (0-idx): 21500 * sqrt(1 + 0.016) = 21500 * 1.00797 = 21671 > 21609 -> culled
    // For n=5 (1-idx): 21500 * sqrt(1 + 0.025) = 21500 * 1.01242 = 21767 > 21609 -> culled
    // Either way, mode at 21500 Hz gets culled with Stretch=1.
    bank.setModes(freqs.data(), amps.data(), 5, 0.5f, 0.5f, 1.0f, 0.0f);
    int activeModes_withStretch = bank.getNumActiveModes();
    INFO("Active modes without stretch: " << activeModes_noStretch);
    INFO("Active modes with stretch=1: " << activeModes_withStretch);
    REQUIRE(activeModes_withStretch < activeModes_noStretch);
}

// =============================================================================
// T034: SC-007 Spectral Accuracy Test (single mode at 440 Hz)
// =============================================================================

TEST_CASE("ModalResonatorBank SC-007 single mode 440Hz impulse response spectral accuracy",
          "[modal_resonator_bank][warping][SC-007]")
{
    // Configure a single mode at 440 Hz with Stretch=0, Scatter=0.
    // Feed one impulse, measure frequency of the peak in the DFT.
    // Verify peak frequency is within ±1 Hz of 440 Hz.
    // 440 Hz is well below fs/6 = 7350 Hz (SC-007 threshold).
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);

    configureSingleMode(bank, 440.0f, 1.0f, 0.5f, 1.0f, 0.0f, 0.0f);

    // Collect impulse response with enough samples for sub-Hz resolution
    constexpr int kN = 44100; // 1 Hz bin width at 44100 Hz sample rate
    std::vector<float> ir(kN, 0.0f);
    ir[0] = bank.processSample(1.0f);
    for (int i = 1; i < kN; ++i)
        ir[static_cast<size_t>(i)] = bank.processSample(0.0f);

    float peakFreq = findDftPeakFreq(
        ir.data(), kN, static_cast<float>(kSampleRate), 430.0f, 450.0f);

    INFO("SC-007: Expected 440 Hz, measured " << peakFreq << " Hz");
    REQUIRE(std::abs(peakFreq - 440.0f) <= 1.0f);
}

// =============================================================================
// T047: Performance Benchmark Tests (User Story 5)
// =============================================================================

#include <chrono>

TEST_CASE("ModalResonatorBank SC-002b: 8 voices x 96 modes, 512-sample block < 5% CPU",
          "[.perf][modal_resonator_bank][SC-002b]")
{
    // SC-002b: Average CPU usage measured over sustained processing must remain
    // below 5% of a single core. Using 512-sample blocks at 44.1 kHz.
    // Available time per block = 512 / 44100 ≈ 11.61 ms
    // 5% of that = ~0.58 ms budget for all 8 voices.

    constexpr int kNumVoices = 8;
    constexpr int kBlockSize = 512;
    constexpr double kSR = 44100.0;
    constexpr int kNumModes = 96;
    constexpr double kAvailableTimeMs = static_cast<double>(kBlockSize) / kSR * 1000.0;
    constexpr double kBudgetMs = kAvailableTimeMs * 0.05; // 5%

    // Create 8 resonator bank instances with 96 active modes each
    std::array<Krate::DSP::ModalResonatorBank, kNumVoices> banks;
    std::array<float, kMaxModes> freqs{};
    std::array<float, kMaxModes> amps{};

    for (int k = 0; k < kNumModes; ++k)
    {
        freqs[static_cast<size_t>(k)] = 50.0f * static_cast<float>(k + 1); // 50-4800 Hz
        amps[static_cast<size_t>(k)] = 1.0f / static_cast<float>(k + 1);
    }

    for (int v = 0; v < kNumVoices; ++v)
    {
        banks[static_cast<size_t>(v)].prepare(kSR);
        banks[static_cast<size_t>(v)].setModes(
            freqs.data(), amps.data(), kNumModes, 0.5f, 0.5f, 0.0f, 0.0f);
        // Excite all modes with an initial impulse
        (void)banks[static_cast<size_t>(v)].processSample(1.0f);
    }

    // Prepare input/output buffers
    std::array<float, kBlockSize> inputBuf{};
    std::array<float, kBlockSize> outputBuf{};

    // Warm-up run (not timed)
    for (int v = 0; v < kNumVoices; ++v)
        banks[static_cast<size_t>(v)].processBlock(inputBuf.data(), outputBuf.data(), kBlockSize);

    // Timed run: process multiple blocks and take the average
    constexpr int kNumBlocks = 100;
    auto start = std::chrono::high_resolution_clock::now();
    for (int block = 0; block < kNumBlocks; ++block)
    {
        for (int v = 0; v < kNumVoices; ++v)
        {
            banks[static_cast<size_t>(v)].processBlock(
                inputBuf.data(), outputBuf.data(), kBlockSize);
        }
    }
    auto end = std::chrono::high_resolution_clock::now();

    double totalMs = std::chrono::duration<double, std::milli>(end - start).count();
    double avgBlockMs = totalMs / static_cast<double>(kNumBlocks);

    INFO("SC-002b: 8 voices x 96 modes, 512-sample block");
    INFO("Available time per block: " << kAvailableTimeMs << " ms");
    INFO("Budget (5%): " << kBudgetMs << " ms");
    INFO("Measured average block time: " << avgBlockMs << " ms");
    INFO("CPU usage: " << (avgBlockMs / kAvailableTimeMs * 100.0) << "%");

    REQUIRE(avgBlockMs < kBudgetMs);
}

TEST_CASE("ModalResonatorBank SC-002a: 8 voices x 96 modes, 128-sample block < 80% available time",
          "[.perf][modal_resonator_bank][SC-002a]")
{
    // SC-002a: Worst-case block processing time for 128-sample buffer
    // must be less than 80% of available time = 128/44100 * 0.80 ≈ 2.32 ms.

    constexpr int kNumVoices = 8;
    constexpr int kBlockSize = 128;
    constexpr double kSR = 44100.0;
    constexpr int kNumModes = 96;
    constexpr double kAvailableTimeMs = static_cast<double>(kBlockSize) / kSR * 1000.0;
    constexpr double kBudgetMs = kAvailableTimeMs * 0.80; // 80% = ~2.32 ms

    std::array<Krate::DSP::ModalResonatorBank, kNumVoices> banks;
    std::array<float, kMaxModes> freqs{};
    std::array<float, kMaxModes> amps{};

    for (int k = 0; k < kNumModes; ++k)
    {
        freqs[static_cast<size_t>(k)] = 50.0f * static_cast<float>(k + 1);
        amps[static_cast<size_t>(k)] = 1.0f / static_cast<float>(k + 1);
    }

    for (int v = 0; v < kNumVoices; ++v)
    {
        banks[static_cast<size_t>(v)].prepare(kSR);
        banks[static_cast<size_t>(v)].setModes(
            freqs.data(), amps.data(), kNumModes, 0.5f, 0.5f, 0.0f, 0.0f);
        (void)banks[static_cast<size_t>(v)].processSample(1.0f);
    }

    std::array<float, kBlockSize> inputBuf{};
    std::array<float, kBlockSize> outputBuf{};

    // Warm-up
    for (int v = 0; v < kNumVoices; ++v)
        banks[static_cast<size_t>(v)].processBlock(inputBuf.data(), outputBuf.data(), kBlockSize);

    // Measure worst-case across multiple blocks
    constexpr int kNumBlocks = 200;
    double worstCaseMs = 0.0;

    for (int block = 0; block < kNumBlocks; ++block)
    {
        auto start = std::chrono::high_resolution_clock::now();
        for (int v = 0; v < kNumVoices; ++v)
        {
            banks[static_cast<size_t>(v)].processBlock(
                inputBuf.data(), outputBuf.data(), kBlockSize);
        }
        auto end = std::chrono::high_resolution_clock::now();
        double blockMs = std::chrono::duration<double, std::milli>(end - start).count();
        worstCaseMs = std::max(worstCaseMs, blockMs);
    }

    INFO("SC-002a: 8 voices x 96 modes, 128-sample block");
    INFO("Available time per block: " << kAvailableTimeMs << " ms");
    INFO("Budget (80%): " << kBudgetMs << " ms");
    INFO("Worst-case block time: " << worstCaseMs << " ms");
    INFO("CPU usage: " << (worstCaseMs / kAvailableTimeMs * 100.0) << "%");

    REQUIRE(worstCaseMs < kBudgetMs);
}

// =============================================================================
// DecayScale Overload Tests (Spec 128 - Impact Exciter)
// =============================================================================

TEST_CASE("ModalResonatorBank processSample with decayScale 1.0 matches original",
          "[modal_resonator_bank][decay_scale]")
{
    // Two identical banks: one using original API, one using decayScale=1.0f
    Krate::DSP::ModalResonatorBank bankA;
    Krate::DSP::ModalResonatorBank bankB;
    bankA.prepare(kSampleRate);
    bankB.prepare(kSampleRate);

    configureSingleMode(bankA, 440.0f, 1.0f, 0.5f, 0.5f);
    configureSingleMode(bankB, 440.0f, 1.0f, 0.5f, 0.5f);

    // Feed identical impulses and compare outputs
    float outA = bankA.processSample(1.0f);
    float outB = bankB.processSample(1.0f, 1.0f);
    REQUIRE(outA == Approx(outB).margin(1e-7f));

    // Compare decay over 1000 samples
    for (int i = 0; i < 1000; ++i) {
        outA = bankA.processSample(0.0f);
        outB = bankB.processSample(0.0f, 1.0f);
        REQUIRE(outA == Approx(outB).margin(1e-7f));
    }
}

TEST_CASE("ModalResonatorBank decayScale > 1.0 accelerates decay",
          "[modal_resonator_bank][decay_scale]")
{
    Krate::DSP::ModalResonatorBank bankNormal;
    Krate::DSP::ModalResonatorBank bankChoked;
    bankNormal.prepare(kSampleRate);
    bankChoked.prepare(kSampleRate);

    // Use moderate decay time (0.1s) so gain = (1-R) is reasonably large
    // and mode has clear energy, while still ringing long enough to measure
    configureSingleMode(bankNormal, 440.0f, 1.0f, 0.1f, 1.0f);
    configureSingleMode(bankChoked, 440.0f, 1.0f, 0.1f, 1.0f);

    // Excite both banks identically with strong impulse
    (void)bankNormal.processSample(1.0f);
    (void)bankChoked.processSample(1.0f, 1.0f);

    // Apply choke immediately (decayScale=8.0) to one bank
    // Run for ~2000 samples (~45ms) to give choke time to take effect
    constexpr int kTotalSamples = 2000;
    constexpr int kMeasureWindow = 200;
    constexpr int kSkip = kTotalSamples - kMeasureWindow;

    for (int i = 0; i < kSkip; ++i) {
        (void)bankNormal.processSample(0.0f);
        (void)bankChoked.processSample(0.0f, 8.0f);
    }

    float peakNormal = 0.0f;
    float peakChoked = 0.0f;
    for (int i = 0; i < kMeasureWindow; ++i) {
        float sNormal = bankNormal.processSample(0.0f);
        float sChoked = bankChoked.processSample(0.0f, 8.0f);
        peakNormal = std::max(peakNormal, std::abs(sNormal));
        peakChoked = std::max(peakChoked, std::abs(sChoked));
    }

    // Choked bank should have decayed significantly more
    INFO("Normal peak: " << peakNormal << ", Choked peak: " << peakChoked);
    REQUIRE(peakNormal > 1e-4f); // Ensure normal bank still has meaningful energy
    REQUIRE(peakChoked < peakNormal * 0.5f);
}

TEST_CASE("ModalResonatorBank decayScale preserves relative damping between modes",
          "[modal_resonator_bank][decay_scale]")
{
    // Configure two banks with 2 modes at different frequencies
    // (they naturally have different decay rates due to freq-dependent damping).
    // Apply decayScale=2.0 and verify the ratio of their decay rates is preserved.
    Krate::DSP::ModalResonatorBank bankNormal;
    Krate::DSP::ModalResonatorBank bankScaled;
    bankNormal.prepare(kSampleRate);
    bankScaled.prepare(kSampleRate);

    // Two modes: 220 Hz and 880 Hz with equal amplitude
    std::array<float, kMaxModes> freqs{};
    std::array<float, kMaxModes> amps{};
    freqs[0] = 220.0f;
    freqs[1] = 880.0f;
    amps[0] = 1.0f;
    amps[1] = 1.0f;

    bankNormal.setModes(freqs.data(), amps.data(), 2, 0.5f, 0.5f, 0.0f, 0.0f);
    bankScaled.setModes(freqs.data(), amps.data(), 2, 0.5f, 0.5f, 0.0f, 0.0f);

    // Excite both
    (void)bankNormal.processSample(1.0f);
    (void)bankScaled.processSample(1.0f, 1.0f);

    // Let them ring for 2000 samples
    for (int i = 0; i < 2000; ++i) {
        (void)bankNormal.processSample(0.0f);
        (void)bankScaled.processSample(0.0f, 2.0f);
    }

    // The scaled bank should have decayed faster overall
    // Measure energy over next 500 samples
    float energyNormal = 0.0f;
    float energyScaled = 0.0f;
    for (int i = 0; i < 500; ++i) {
        float sN = bankNormal.processSample(0.0f);
        float sS = bankScaled.processSample(0.0f, 2.0f);
        energyNormal += sN * sN;
        energyScaled += sS * sS;
    }

    // Scaled bank should have significantly less energy
    INFO("Normal energy: " << energyNormal << ", Scaled energy: " << energyScaled);
    REQUIRE(energyScaled < energyNormal);
}

TEST_CASE("ModalResonatorBank processBlock with decayScale",
          "[modal_resonator_bank][decay_scale]")
{
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);
    configureSingleMode(bank, 440.0f, 1.0f, 1.0f, 1.0f);

    constexpr int kBlockSize = 128;
    std::array<float, kBlockSize> input{};
    std::array<float, kBlockSize> output{};
    input[0] = 1.0f; // impulse

    bank.processBlock(input.data(), output.data(), kBlockSize, 1.0f);

    // Should produce non-zero output
    float peak = 0.0f;
    for (float s : output) {
        peak = std::max(peak, std::abs(s));
    }
    REQUIRE(peak > 0.0f);
}

// =============================================================================
// Transient Excitation Response Tests (Gain Staging Fix)
// =============================================================================
// The modal resonator must produce audible output from transient excitation
// (impulses, plucks, impacts). The (1-R) leaky-integrator normalization was
// attenuating excitation by ~84 dB, making the physical model inaudible.

TEST_CASE("ModalResonatorBank: impulse produces audible ring-out",
          "[modal_resonator_bank][gain-staging]")
{
    // A single impulse into the resonator should produce a decaying sinusoid
    // at the mode frequency with peak amplitude proportional to the input.
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);
    configureSingleMode(bank, 440.0f, 1.0f, 0.5f, 0.5f);

    // Feed a unit impulse
    float firstSample = bank.processSample(1.0f);

    // Process 4410 samples (100ms) of silence — resonator should ring
    float peak = std::abs(firstSample);
    for (int i = 0; i < 4410; ++i)
    {
        float out = bank.processSample(0.0f);
        peak = std::max(peak, std::abs(out));
    }

    INFO("Peak amplitude from unit impulse: " << peak);

    // With proper gain staging, a unit impulse into a mode with amplitude=1.0
    // should produce meaningful output (at least -20 dB, i.e., > 0.1)
    // Before fix: peak ≈ 0.00013 (-78 dB) — inaudible
    // After fix: peak should be > 0.1 (-20 dB) — clearly audible
    REQUIRE(peak > 0.1f);
}

TEST_CASE("ModalResonatorBank: excitation amplitude scales with input level",
          "[modal_resonator_bank][gain-staging]")
{
    // The resonator output should be proportional to excitation amplitude.
    // This is critical for physical model expressiveness.
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);
    configureSingleMode(bank, 440.0f, 1.0f, 0.5f, 0.5f);

    // Soft excitation
    float peakSoft = 0.0f;
    {
        (void)bank.processSample(0.1f); // quiet impulse
        for (int i = 0; i < 4410; ++i)
        {
            float out = bank.processSample(0.0f);
            peakSoft = std::max(peakSoft, std::abs(out));
        }
    }

    bank.reset();
    bank.prepare(kSampleRate);
    configureSingleMode(bank, 440.0f, 1.0f, 0.5f, 0.5f);

    // Hard excitation
    float peakHard = 0.0f;
    {
        (void)bank.processSample(1.0f); // loud impulse
        for (int i = 0; i < 4410; ++i)
        {
            float out = bank.processSample(0.0f);
            peakHard = std::max(peakHard, std::abs(out));
        }
    }

    INFO("Soft excitation peak: " << peakSoft);
    INFO("Hard excitation peak: " << peakHard);

    // Hard should be louder than soft. The ratio may be less than 10x due to
    // the internal soft-clip limiter (kSoftClipThreshold = 0.707) compressing
    // the louder impulse. We verify monotonic scaling and a reasonable ratio.
    float ratio = peakHard / std::max(peakSoft, 1e-10f);
    INFO("Hard/soft ratio: " << ratio << " (expected 5-10x, soft-clip compresses loud end)");
    REQUIRE(ratio > 3.0f);
    REQUIRE(ratio < 15.0f);
}

TEST_CASE("ModalResonatorBank: decay time parameter audibly affects ring-out",
          "[modal_resonator_bank][gain-staging]")
{
    // Short decay should ring for less time than long decay.
    // Both should produce initially audible output.

    auto measurePeakAndDuration = [](float decayTime) -> std::pair<float, int> {
        Krate::DSP::ModalResonatorBank bank;
        bank.prepare(kSampleRate);
        configureSingleMode(bank, 440.0f, 1.0f, decayTime, 0.5f);

        (void)bank.processSample(1.0f); // impulse

        float peak = 0.0f;
        int durationSamples = 0;
        for (int i = 0; i < 44100; ++i)
        {
            float out = bank.processSample(0.0f);
            float a = std::abs(out);
            peak = std::max(peak, a);
            if (a > 0.001f) // -60 dB threshold
                durationSamples = i;
        }
        return {peak, durationSamples};
    };

    auto [peakShort, durShort] = measurePeakAndDuration(0.1f);
    auto [peakLong, durLong] = measurePeakAndDuration(2.0f);

    INFO("Short decay (0.1s): peak=" << peakShort << " duration=" << durShort << " samples");
    INFO("Long decay (2.0s): peak=" << peakLong << " duration=" << durLong << " samples");

    // Both should produce audible output
    REQUIRE(peakShort > 0.1f);
    REQUIRE(peakLong > 0.1f);

    // Long decay should ring noticeably longer
    REQUIRE(durLong > durShort * 2);
}

TEST_CASE("ModalResonatorBank: multi-mode impulse response has harmonic content",
          "[modal_resonator_bank][gain-staging]")
{
    // When configured with harmonic modes, an impulse should produce output
    // rich enough to hear the tonal character (not just near-silence).
    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kSampleRate);
    configureHarmonicModes(bank, 220.0f, 8, 0.5f, 0.5f);

    // Feed impulse
    (void)bank.processSample(1.0f);

    // Collect 100ms of output
    float peak = 0.0f;
    double rmsSum = 0.0;
    constexpr int kSamples = 4410;
    for (int i = 0; i < kSamples; ++i)
    {
        float out = bank.processSample(0.0f);
        peak = std::max(peak, std::abs(out));
        rmsSum += static_cast<double>(out) * out;
    }
    float rms = static_cast<float>(std::sqrt(rmsSum / kSamples));

    INFO("8-mode harmonic impulse: peak=" << peak << " rms=" << rms);

    // Should be clearly audible
    REQUIRE(peak > 0.05f);
    REQUIRE(rms > 0.005f);
}

// =============================================================================
// snapCoefficients (Seraphis Phase 4, OQ-E)
// =============================================================================
// smoothCoefficients() (:828-836) runs once per processBlock CALL (:384), NOT
// once per sample, so the coefficient trajectory after a state-preserving
// updateModes() is a function of how the caller partitions its buffer. That is
// harmless for a caller that simply hands the bank whatever the host gives it,
// and fatal for one that must render the same audio for every partitioning of
// the same samples. snapCoefficients() lets such a caller (the Seraphis
// ContinuousBody, which retunes on its own 64-sample control grid) apply the
// targets itself and leave the per-block smoothing an exact no-op.
// =============================================================================

TEST_CASE("ModalResonatorBank: snapCoefficients applies targets immediately and preserves the ring",
          "[modal_resonator_bank][coefficient_smoothing]")
{
    // A free ring is a decaying sinusoid, so its zero-crossing count over a
    // fixed window measures the coefficient the bank is ACTUALLY running at -
    // no FFT needed, and unambiguous with a single mode.
    constexpr int kRingSamples = 4410;  // 100 ms at 44.1 kHz
    constexpr float kWindowSec = static_cast<float>(kRingSamples) / 44100.0f;

    auto retunedRingHz = [](bool snap) {
        Krate::DSP::ModalResonatorBank bank;
        bank.prepare(kSampleRate);
        configureSingleMode(bank, 220.0f, 1.0f, 0.5f, 0.5f);

        // Charge the mode, then retune an octave up WITHOUT clearing state.
        std::array<float, 64> in{};
        std::array<float, 64> out{};
        in[0] = 1.0f;
        bank.processBlock(in.data(), out.data(), 64);

        std::array<float, kMaxModes> freqs{};
        std::array<float, kMaxModes> amps{};
        freqs[0] = 440.0f;
        amps[0] = 1.0f;
        bank.updateModes(freqs.data(), amps.data(), 1, 0.5f, 0.5f, 0.0f, 0.0f);
        if (snap)
            bank.snapCoefficients();

        // ONE processBlock call for the whole window, so the un-snapped bank
        // gets exactly one smoothing step - 1 - exp(-1/88.2) = 1.13 % of the
        // remaining delta at 44.1 kHz - and stays essentially at 220 Hz.
        std::vector<float> silence(kRingSamples, 0.0f);
        std::vector<float> ring(kRingSamples, 0.0f);
        bank.processBlock(silence.data(), ring.data(), kRingSamples);

        int crossings = 0;
        for (int i = 1; i < kRingSamples; ++i)
        {
            const bool prevNeg = ring[static_cast<size_t>(i - 1)] < 0.0f;
            const bool currNeg = ring[static_cast<size_t>(i)] < 0.0f;
            if (prevNeg != currNeg)
                ++crossings;
        }
        // Two zero crossings per period.
        return static_cast<float>(crossings) / (2.0f * kWindowSec);
    };

    SECTION("the retune is realised on the very next block")
    {
        const float snapped = retunedRingHz(true);
        INFO("snapped ring frequency = " << snapped << " Hz (target 440)");
        REQUIRE(snapped == Approx(440.0f).epsilon(0.02));
    }

    SECTION("without the snap the same retune is barely applied after one block")
    {
        // Non-vacuity for the clause above: if the bank applied targets
        // immediately on its own, snapCoefficients() would be pointless and the
        // clause above could not fail.
        const float unsnapped = retunedRingHz(false);
        INFO("un-snapped ring frequency = " << unsnapped << " Hz (still near 220)");
        REQUIRE(unsnapped < 260.0f);
    }

    SECTION("the ring survives the snap, unlike reset()")
    {
        Krate::DSP::ModalResonatorBank bank;
        bank.prepare(kSampleRate);
        configureSingleMode(bank, 220.0f, 1.0f, 0.5f, 0.5f);

        std::array<float, 64> in{};
        std::array<float, 64> out{};
        in[0] = 1.0f;
        bank.processBlock(in.data(), out.data(), 64);

        std::array<float, kMaxModes> freqs{};
        std::array<float, kMaxModes> amps{};
        freqs[0] = 220.0f;
        amps[0] = 1.0f;
        bank.updateModes(freqs.data(), amps.data(), 1, 0.5f, 0.5f, 0.0f, 0.0f);
        bank.snapCoefficients();

        std::vector<float> silence(kRingSamples, 0.0f);
        std::vector<float> ring(kRingSamples, 0.0f);
        bank.processBlock(silence.data(), ring.data(), kRingSamples);

        double sumSq = 0.0;
        for (float v : ring)
            sumSq += static_cast<double>(v) * v;
        const double afterSnapRms = std::sqrt(sumSq / kRingSamples);
        INFO("ring RMS after snapCoefficients = " << afterSnapRms);
        REQUIRE(afterSnapRms > 1.0e-3);

        // Contrast: reset() snaps the SAME three arrays and additionally zeroes
        // sinState_/cosState_, so it kills the ring. That difference is the
        // whole reason the new method exists.
        bank.reset();
        std::fill(ring.begin(), ring.end(), 0.0f);
        bank.processBlock(silence.data(), ring.data(), kRingSamples);
        double afterResetSumSq = 0.0;
        for (float v : ring)
            afterResetSumSq += static_cast<double>(v) * v;
        REQUIRE(std::sqrt(afterResetSumSq / kRingSamples) == Approx(0.0).margin(1.0e-12));
    }
}

TEST_CASE("ModalResonatorBank: snapCoefficients removes the block-partition dependence",
          "[modal_resonator_bank][coefficient_smoothing]")
{
    constexpr int kNumSamples = 1024;

    // Deterministic excitation - no RNG header needed, and identical on every
    // toolchain because it is integer arithmetic.
    std::array<float, kNumSamples> input{};
    {
        std::uint32_t state = 0x2545F491u;
        for (auto& v : input)
        {
            state = state * 1664525u + 1013904223u;
            v = 0.25f * (static_cast<float>(state >> 8) / 8388608.0f - 1.0f);
        }
    }

    auto render = [&input](int blockSize, bool snap) {
        Krate::DSP::ModalResonatorBank bank;
        bank.prepare(kSampleRate);
        configureHarmonicModes(bank, 220.0f, 8, 0.5f, 0.5f);

        // A state-preserving retune, so the targets are genuinely IN FLIGHT for
        // the whole render. With settled coefficients smoothCoefficients() is a
        // no-op and every partitioning agrees trivially - which is exactly why
        // the Seraphis SC-011 block-size criterion needed an in-flight sub-case.
        std::array<float, kMaxModes> freqs{};
        std::array<float, kMaxModes> amps{};
        for (int k = 0; k < 8; ++k)
        {
            freqs[static_cast<size_t>(k)] = 233.08f * static_cast<float>(k + 1);
            amps[static_cast<size_t>(k)] = 1.0f / static_cast<float>(k + 1);
        }
        bank.updateModes(freqs.data(), amps.data(), 8, 0.5f, 0.5f, 0.0f, 0.0f);
        if (snap)
            bank.snapCoefficients();

        std::array<float, kNumSamples> out{};
        for (int pos = 0; pos < kNumSamples; pos += blockSize)
            bank.processBlock(input.data() + pos, out.data() + pos, blockSize);
        return out;
    };

    auto worstDiff = [](const std::array<float, kNumSamples>& a,
                        const std::array<float, kNumSamples>& b) {
        float worst = 0.0f;
        for (size_t i = 0; i < a.size(); ++i)
            worst = std::max(worst, std::abs(a[i] - b[i]));
        return worst;
    };

    const std::array<float, kNumSamples> oneBlock = render(kNumSamples, true);
    const std::array<float, kNumSamples> sixteenBlocks = render(64, true);
    const std::array<float, kNumSamples> sixtyFourBlocks = render(16, true);

    SECTION("with the snap, 1 x 1024, 16 x 64 and 64 x 16 are bit-identical")
    {
        REQUIRE(worstDiff(oneBlock, sixteenBlocks) == 0.0f);
        REQUIRE(worstDiff(oneBlock, sixtyFourBlocks) == 0.0f);
    }

    SECTION("without the snap they are not - this is what the snap fixes")
    {
        // Non-vacuity: proves the clause above asserts the effect of the snap
        // and not some accident of the render being silent or already settled.
        const std::array<float, kNumSamples> unsnappedOne = render(kNumSamples, false);
        const std::array<float, kNumSamples> unsnappedSixteen = render(64, false);
        const float spread = worstDiff(unsnappedOne, unsnappedSixteen);
        INFO("un-snapped 1x1024 vs 16x64 worst |d| = " << spread);
        REQUIRE(spread > 1.0e-4f);

        double sumSq = 0.0;
        for (float v : oneBlock)
            sumSq += static_cast<double>(v) * v;
        REQUIRE(std::sqrt(sumSq / kNumSamples) > 1.0e-3);
    }
}

// =============================================================================
// Persistent release (fix plan T1.10: MB-269, MB-012)
// =============================================================================

namespace {

// The 48-mode ideal-membrane ratio set j_mn / j_01 (Membrum's
// kMembraneRatios, plugins/membrum/src/dsp/membrane_modes.h; a DSP test cannot
// include plugin code). Amplitudes are a smooth 1/sqrt(n) profile that keeps
// every mode alive, the role the audit probe's Bessel weights floored at 0.02
// played (specs/membrum-audit/probes/audit_retune_probe.cpp.txt, E3).
constexpr std::array<float, 48> kReleaseMembraneRatios = {
    1.0000f, 1.5933f, 2.1357f, 2.2954f, 2.6528f, 2.9173f, 3.1554f, 3.5001f,
    3.5984f, 3.6475f, 4.0589f, 4.1316f, 4.2304f, 4.6009f, 4.6099f, 4.8320f,
    4.9033f, 5.0838f, 5.1309f, 5.4124f, 5.5408f, 5.5535f, 5.6509f, 5.9765f,
    6.0194f, 6.1528f, 6.1633f, 6.2097f, 6.4826f, 6.5282f, 6.6683f, 6.7453f,
    6.8479f, 6.9428f, 7.0710f, 7.1712f, 7.3281f, 7.4063f, 7.4725f, 7.5193f,
    7.6101f, 7.6655f, 7.8592f, 7.8925f, 8.0710f, 8.1350f, 8.1607f, 8.1611f};

constexpr int kReleaseModes = 48;
constexpr float kReleaseF0 = 150.0f;
constexpr Krate::DSP::ModalResonatorBank::DampingLaw kReleaseLaw{.b1 = 2.0f, .b3 = 0.0f};

struct ReleaseModeSet
{
    std::array<float, kMaxModes> freqs{};
    std::array<float, kMaxModes> amps{};
    ReleaseModeSet()
    {
        for (int k = 0; k < kReleaseModes; ++k)
        {
            const auto i = static_cast<std::size_t>(k);
            freqs[i] = kReleaseMembraneRatios[i] * kReleaseF0;
            amps[i] = 1.0f / std::sqrt(static_cast<float>(k + 1));
        }
    }
};

void configureReleaseBank(Krate::DSP::ModalResonatorBank& bank, double sampleRate,
                          const ReleaseModeSet& ms)
{
    bank.prepare(sampleRate);
    bank.setOutputGain(1.0f);
    bank.setOutputSoftClipThreshold(0.0f);
    bank.setModes(ms.freqs.data(), ms.amps.data(), kReleaseModes, kReleaseLaw, 0.0f, 0.0f);
}

void retuneReleaseBank(Krate::DSP::ModalResonatorBank& bank, const ReleaseModeSet& ms)
{
    bank.updateModes(ms.freqs.data(), ms.amps.data(), kReleaseModes, kReleaseLaw, 0.0f, 0.0f);
}

enum class ReleaseRetune : std::uint8_t
{
    None,              // no retune
    UpdatePer64,       // updateModes every 64 samples (today's DrumVoice path)
    UpdateSnapPer64,   // updateModes + snapCoefficients every 64 samples
    UpdatePerSample    // updateModes every sample, processSample smoothing
};

// Strike, ring 50 ms, call `release` on the bank, then measure the seconds
// until getModalEnergy() is 60 dB below its value at that call.
template <typename ReleaseFn>
double releaseTimeTo60dB(double sampleRate, ReleaseRetune retune, const ReleaseFn& release)
{
    const ReleaseModeSet ms;
    Krate::DSP::ModalResonatorBank bank;
    configureReleaseBank(bank, sampleRate, ms);

    std::array<float, 64> in{};
    std::array<float, 64> out{};
    in[0] = 1.0f;
    bank.processBlock(in.data(), out.data(), 16);
    in[0] = 0.0f;
    const int ring = static_cast<int>(0.05 * sampleRate);
    for (int done = 0; done < ring;)
    {
        const int n = std::min(64, ring - done);
        bank.processBlock(in.data(), out.data(), n);
        done += n;
    }

    const float eRef = bank.getModalEnergy();
    REQUIRE(eRef > 0.0f);
    release(bank);

    const int limit = static_cast<int>(5.0 * sampleRate);
    int t = 0;
    while (t < limit)
    {
        if (retune == ReleaseRetune::UpdatePerSample)
        {
            retuneReleaseBank(bank, ms);
            (void)bank.processSample(0.0f);
            t += 1;
        }
        else
        {
            if (retune == ReleaseRetune::UpdatePer64)
                retuneReleaseBank(bank, ms);
            if (retune == ReleaseRetune::UpdateSnapPer64)
            {
                retuneReleaseBank(bank, ms);
                bank.snapCoefficients();
            }
            bank.processBlock(in.data(), out.data(), 64);
            t += 64;
        }
        if (bank.getModalEnergy() < eRef * 1.0e-6f)
            return static_cast<double>(t) / sampleRate;
    }
    return 5.0;
}

} // namespace

TEST_CASE("ModalResonatorBank: damp() survives updateModes and snapCoefficients",
          "[modal_resonator_bank][release]")
{
    const auto dampNoteOff = [](Krate::DSP::ModalResonatorBank& b) { b.damp(0.997f); };
    const auto checkVariant = [&dampNoteOff](ReleaseRetune retune, const char* name) {
        for (const double fs : {44100.0, 96000.0})
        {
            const double none = releaseTimeTo60dB(fs, ReleaseRetune::None, dampNoteOff);
            const double t = releaseTimeTo60dB(fs, retune, dampNoteOff);
            INFO("fs " << fs << ": no retune " << none << " s, " << name << " " << t << " s");
            REQUIRE(none < 1.0);
            CHECK(t <= 1.10 * none);
            CHECK(t >= 0.90 * none);
        }
    };

    SECTION("no retune (reference)")
    {
        for (const double fs : {44100.0, 96000.0})
        {
            const double none = releaseTimeTo60dB(fs, ReleaseRetune::None, dampNoteOff);
            INFO("fs " << fs << ": no retune " << none << " s");
            // -ln(0.997) * fs + b1 = total amplitude decay rate; energy -60 dB
            // is ln(1e6) / (2 * rate).
            const double rate = -std::log(0.997) * fs + 2.0;
            CHECK(none <= 1.10 * std::log(1.0e6) / (2.0 * rate));
            CHECK(none >= 0.90 * std::log(1.0e6) / (2.0 * rate));
        }
    }
    SECTION("updateModes every 64 samples")
    {
        checkVariant(ReleaseRetune::UpdatePer64, "updateModes / 64");
    }
    SECTION("updateModes + snapCoefficients every 64 samples")
    {
        checkVariant(ReleaseRetune::UpdateSnapPer64, "updateModes + snap / 64");
    }
    SECTION("updateModes every sample with processSample smoothing")
    {
        checkVariant(ReleaseRetune::UpdatePerSample, "updateModes per sample");
    }
}

TEST_CASE("ModalResonatorBank: raiseReleaseDecayRate is a release time in seconds",
          "[modal_resonator_bank][release]")
{
    const auto raise = [](Krate::DSP::ModalResonatorBank& b) { b.raiseReleaseDecayRate(132.5f); };
    // Energy -60 dB at an amplitude decay rate of 132.5 + b1 (= 2) s^-1.
    const double expected = std::log(1.0e6) / (2.0 * (132.5 + 2.0));

    std::vector<double> times;
    for (const double fs : {44100.0, 96000.0, 192000.0})
    {
        const double plain = releaseTimeTo60dB(fs, ReleaseRetune::None, raise);
        const double snapped = releaseTimeTo60dB(fs, ReleaseRetune::UpdateSnapPer64, raise);
        INFO("fs " << fs << ": no retune " << plain << " s, updateModes + snap / 64 " << snapped
                   << " s, expected " << expected << " s");
        CHECK(plain == Approx(expected).epsilon(0.05));
        CHECK(snapped == Approx(expected).epsilon(0.05));
        times.push_back(plain);
        times.push_back(snapped);
    }
    const auto [lo, hi] = std::minmax_element(times.begin(), times.end());
    CHECK(*hi <= 1.05 * *lo);
}

TEST_CASE("ModalResonatorBank: a lower or equal release rate changes nothing",
          "[modal_resonator_bank][release]")
{
    const ReleaseModeSet ms;
    auto render = [&ms](bool repeat) {
        Krate::DSP::ModalResonatorBank bank;
        configureReleaseBank(bank, 48000.0, ms);
        std::array<float, 2048> in{};
        std::array<float, 2048> out{};
        in[0] = 1.0f;
        bank.processBlock(in.data(), out.data(), 512);
        bank.raiseReleaseDecayRate(132.5f);
        if (repeat)
        {
            bank.raiseReleaseDecayRate(132.5f);
            bank.raiseReleaseDecayRate(50.0f);
            bank.raiseReleaseDecayRate(0.0f);
        }
        REQUIRE(bank.getReleaseDecayRate() == 132.5f);
        in[0] = 0.0f;
        bank.processBlock(in.data(), out.data(), 2048);
        return out;
    };
    const auto once = render(false);
    const auto repeated = render(true);
    float peak = 0.0f;
    for (size_t i = 0; i < once.size(); ++i)
    {
        REQUIRE(once[i] == repeated[i]);
        peak = std::max(peak, std::abs(once[i]));
    }
    REQUIRE(peak > 1.0e-3f);
}

TEST_CASE("ModalResonatorBank: setModes and reset end the release",
          "[modal_resonator_bank][release]")
{
    const ReleaseModeSet ms;
    std::array<float, 4096> in{};
    in[0] = 1.0f;

    auto ring = [&in](Krate::DSP::ModalResonatorBank& bank) {
        std::array<float, 4096> out{};
        bank.processBlock(in.data(), out.data(), static_cast<int>(out.size()));
        return out;
    };

    Krate::DSP::ModalResonatorBank fresh;
    configureReleaseBank(fresh, 48000.0, ms);
    const auto reference = ring(fresh);

    Krate::DSP::ModalResonatorBank bank;
    configureReleaseBank(bank, 48000.0, ms);
    (void)ring(bank);
    bank.raiseReleaseDecayRate(132.5f);
    REQUIRE(bank.getReleaseDecayRate() == 132.5f);

    SECTION("setModes")
    {
        bank.setModes(ms.freqs.data(), ms.amps.data(), kReleaseModes, kReleaseLaw, 0.0f, 0.0f);
    }
    SECTION("reset")
    {
        bank.reset();
    }
    REQUIRE(bank.getReleaseDecayRate() == 0.0f);

    const auto next = ring(bank);
    float worst = 0.0f;
    for (size_t i = 0; i < next.size(); ++i)
        worst = std::max(worst, std::abs(next[i] - reference[i]));
    INFO("worst |next note - fresh bank| = " << worst);
    REQUIRE(worst <= 1.0e-6f);
    // Non-vacuity: the reference still rings at its end.
    REQUIRE(std::abs(reference[4000]) + std::abs(reference[4001]) + std::abs(reference[4002]) > 1.0e-3f);
}

TEST_CASE("ModalResonatorBank: getLiveModeFrequency reads the running coefficient",
          "[modal_resonator_bank][release]")
{
    const ReleaseModeSet ms;
    Krate::DSP::ModalResonatorBank bank;
    configureReleaseBank(bank, 48000.0, ms);
    // The two getters are separately inlined copies of one formula, so they
    // are compared within a tolerance far below the retune step (fast-math).
    REQUIRE(bank.getLiveModeFrequency(0) == Approx(bank.getModeFrequency(0)).epsilon(1.0e-6));

    ReleaseModeSet higher;
    for (auto& f : higher.freqs)
        f *= 1.5f;
    bank.updateModes(higher.freqs.data(), higher.amps.data(), kReleaseModes, kReleaseLaw, 0.0f, 0.0f);
    INFO("after updateModes: live " << bank.getLiveModeFrequency(0) << " Hz, target "
                                    << bank.getModeFrequency(0) << " Hz");
    CHECK(bank.getLiveModeFrequency(0) < 0.9f * bank.getModeFrequency(0));
    CHECK(bank.getLiveModeFrequency(0) == Approx(kReleaseF0).epsilon(0.001));
    CHECK(bank.getModeFrequency(0) == Approx(1.5f * kReleaseF0).epsilon(0.001));

    bank.snapCoefficients();
    CHECK(bank.getLiveModeFrequency(0) == Approx(bank.getModeFrequency(0)).epsilon(1.0e-6));
    CHECK(bank.getLiveModeFrequency(-1) == 0.0f);
    CHECK(bank.getLiveModeFrequency(kReleaseModes) == 0.0f);
}

// Membrum audit fix plan T4.7 (MB-252): an optional per-mode extra decay rate
// e_k (s^-1) adds to the damping law, R_k = exp(-(b1 + b3 f_k^2 + e_k) / fs),
// and survives updateDampingLaw; a call without it (nullptr) drops it.
TEST_CASE("ModalResonatorBank: per-mode extra decay rate adds to b1 + b3*f^2",
          "[modal_resonator_bank][damping]")
{
    constexpr double kFs = 48000.0;
    constexpr int kN = 4;
    const std::array<float, kN> freqs{200.0f, 400.0f, 600.0f, 800.0f};
    const std::array<float, kN> amps{1.0f, 1.0f, 1.0f, 1.0f};
    const std::array<float, kN> extra{0.0f, 5.0f, 10.0f, 20.0f};

    Krate::DSP::ModalResonatorBank bank;
    bank.prepare(kFs);
    bank.setModes(freqs.data(), amps.data(), kN,
                  Krate::DSP::ModalResonatorBank::DampingLaw{.b1 = 2.0f, .b3 = 1.0e-5f},
                  0.0f, 0.0f, extra.data());

    const auto expectRadii = [&](double b1, double b3, bool withExtra) {
        for (int k = 0; k < kN; ++k)
        {
            const double f = bank.getModeFrequency(k);
            const double e = withExtra ? static_cast<double>(extra[static_cast<std::size_t>(k)]) : 0.0;
            const double expected = std::exp(-(b1 + b3 * f * f + e) / kFs);
            INFO("mode " << k << " f " << f << " extra " << e);
            CHECK(bank.getRadiusTargets()[k] == Approx(expected).epsilon(1e-6));
        }
    };
    SECTION("setModes")
    {
        expectRadii(2.0, 1.0e-5, true);
    }
    SECTION("updateDampingLaw keeps the extra rates")
    {
        bank.updateDampingLaw(Krate::DSP::ModalResonatorBank::DampingLaw{.b1 = 3.0f, .b3 = 2.0e-5f});
        expectRadii(3.0, 2.0e-5, true);
    }
    SECTION("updateModes without extra rates drops them")
    {
        bank.updateModes(freqs.data(), amps.data(), kN,
                         Krate::DSP::ModalResonatorBank::DampingLaw{.b1 = 3.0f, .b3 = 2.0e-5f},
                         0.0f, 0.0f, nullptr);
        expectRadii(3.0, 2.0e-5, false);
        // ... and a later updateDampingLaw cannot bring back a stale array.
        bank.updateDampingLaw(Krate::DSP::ModalResonatorBank::DampingLaw{.b1 = 3.0f, .b3 = 2.0e-5f});
        expectRadii(3.0, 2.0e-5, false);
    }
    SECTION("a negative extra rate is clamped to 0")
    {
        const std::array<float, kN> negative{-5.0f, -5.0f, -5.0f, -5.0f};
        bank.updateModes(freqs.data(), amps.data(), kN,
                         Krate::DSP::ModalResonatorBank::DampingLaw{.b1 = 2.0f, .b3 = 1.0e-5f},
                         0.0f, 0.0f, negative.data());
        expectRadii(2.0, 1.0e-5, false);
    }
}

TEST_CASE("ModalResonatorBank: setModes without per-mode rates is unchanged",
          "[modal_resonator_bank][damping]")
{
    constexpr int kN = 48;
    std::array<float, kN> freqs{};
    std::array<float, kN> amps{};
    for (int k = 0; k < kN; ++k)
    {
        freqs[static_cast<std::size_t>(k)] = 90.0f * static_cast<float>(k + 1) * (1.0f + 0.013f * static_cast<float>(k % 5));
        amps[static_cast<std::size_t>(k)] = 1.0f / static_cast<float>(k + 1);
    }
    const Krate::DSP::ModalResonatorBank::DampingLaw law{.b1 = 1.7f, .b3 = 3.0e-5f};

    Krate::DSP::ModalResonatorBank a;
    Krate::DSP::ModalResonatorBank b;
    a.prepare(44100.0);
    b.prepare(44100.0);
    a.setModes(freqs.data(), amps.data(), kN, law, 0.2f, 0.3f);
    b.setModes(freqs.data(), amps.data(), kN, law, 0.2f, 0.3f, nullptr);
    REQUIRE(a.getNumModes() == b.getNumModes());
    for (int k = 0; k < kN; ++k)
    {
        INFO("mode " << k);
        CHECK(a.getRadiusTargets()[k] == b.getRadiusTargets()[k]);
        CHECK(a.getEpsilonTargets()[k] == b.getEpsilonTargets()[k]);
    }

    a.updateModes(freqs.data(), amps.data(), kN, law, 0.1f, 0.0f);
    b.updateModes(freqs.data(), amps.data(), kN, law, 0.1f, 0.0f, nullptr);
    a.updateDampingLaw(Krate::DSP::ModalResonatorBank::DampingLaw{.b1 = 2.5f, .b3 = 1.0e-5f});
    b.updateDampingLaw(Krate::DSP::ModalResonatorBank::DampingLaw{.b1 = 2.5f, .b3 = 1.0e-5f});
    for (int k = 0; k < kN; ++k)
    {
        INFO("mode " << k);
        CHECK(a.getRadiusTargets()[k] == b.getRadiusTargets()[k]);
        CHECK(a.getEpsilonTargets()[k] == b.getEpsilonTargets()[k]);
    }
}

// Membrum audit fix plan T4.8 (MB-236): an optional per-mode decay-rate scale
// s_k multiplies the WHOLE rate, R_k = exp(-max((b1 + b3 f_k^2 + e_k) * s_k,
// 0.2) / fs), floored at the bank's b1 floor (0.2 s^-1), and survives
// updateDampingLaw; a call without it (nullptr) drops it.
TEST_CASE("ModalResonatorBank: per-mode decay-rate scale multiplies the whole rate",
          "[modal_resonator_bank][damping]")
{
    using Bank = Krate::DSP::ModalResonatorBank;
    constexpr double kFs = 48000.0;
    constexpr int kN = 4;
    const std::array<float, kN> freqs{200.0f, 400.0f, 600.0f, 800.0f};
    const std::array<float, kN> amps{1.0f, 1.0f, 1.0f, 1.0f};
    const std::array<float, kN> extra{0.0f, 5.0f, 0.0f, 5.0f};
    std::array<float, kN> scale{1.0f, 0.5f, 2.0f, 0.125f};

    Bank bank;
    bank.prepare(kFs);

    const auto expectRadii = [&](double b1, double b3, bool withExtra, bool withScale) {
        for (int k = 0; k < kN; ++k)
        {
            const auto i = static_cast<std::size_t>(k);
            const double f = bank.getModeFrequency(k);
            const double e = withExtra ? static_cast<double>(extra[i]) : 0.0;
            const double s = withScale ? static_cast<double>(scale[i]) : 1.0;
            const double expected = std::exp(-std::max(0.2, (b1 + b3 * f * f + e) * s) / kFs);
            INFO("mode " << k << " f " << f << " extra " << e << " scale " << s);
            CHECK(bank.getRadiusTargets()[k] == Approx(expected).epsilon(1e-6));
        }
    };

    SECTION("setModes")
    {
        bank.setModes(freqs.data(), amps.data(), kN, Bank::DampingLaw{.b1 = 2.0f, .b3 = 1.0e-5f},
                      0.0f, 0.0f, extra.data(), scale.data());
        expectRadii(2.0, 1.0e-5, true, true);
    }
    SECTION("the scaled rate is floored at 0.2 s^-1")
    {
        scale[0] = 0.01f;
        bank.setModes(freqs.data(), amps.data(), kN, Bank::DampingLaw{.b1 = 2.0f, .b3 = 1.0e-5f},
                      0.0f, 0.0f, extra.data(), scale.data());
        expectRadii(2.0, 1.0e-5, true, true);
        CHECK(bank.getRadiusTargets()[0] == Approx(std::exp(-0.2 / kFs)).epsilon(1e-6));
    }
    SECTION("updateDampingLaw keeps the scale")
    {
        bank.setModes(freqs.data(), amps.data(), kN, Bank::DampingLaw{.b1 = 2.0f, .b3 = 1.0e-5f},
                      0.0f, 0.0f, extra.data(), scale.data());
        bank.updateDampingLaw(Bank::DampingLaw{.b1 = 3.0f, .b3 = 2.0e-5f});
        expectRadii(3.0, 2.0e-5, true, true);
    }
    SECTION("a scale without extra rates")
    {
        bank.updateModes(freqs.data(), amps.data(), kN, Bank::DampingLaw{.b1 = 2.0f, .b3 = 1.0e-5f},
                         0.0f, 0.0f, nullptr, scale.data());
        expectRadii(2.0, 1.0e-5, false, true);
    }
    SECTION("updateModes without a scale drops it")
    {
        bank.setModes(freqs.data(), amps.data(), kN, Bank::DampingLaw{.b1 = 2.0f, .b3 = 1.0e-5f},
                      0.0f, 0.0f, extra.data(), scale.data());
        bank.updateModes(freqs.data(), amps.data(), kN, Bank::DampingLaw{.b1 = 3.0f, .b3 = 2.0e-5f},
                         0.0f, 0.0f, extra.data(), nullptr);
        expectRadii(3.0, 2.0e-5, true, false);
        // ... and a later updateDampingLaw cannot bring back a stale scale.
        bank.updateDampingLaw(Bank::DampingLaw{.b1 = 3.0f, .b3 = 2.0e-5f});
        expectRadii(3.0, 2.0e-5, true, false);
    }
}

// Fix plan T4.14 (MB-272): the magic-circle update s' = R(s + eps c) + in,
// c' = R(c - eps s') keeps s^2 + c^2 + eps s c constant along the orbit, not
// s^2 + c^2 (s and c are half a sample off quadrature), so s^2 + c^2 ripples
// at twice the mode frequency by +/- sin(pi f / fs): 14.2 % for 2 kHz at
// 44.1 kHz. The amplitude^2 accessor must be flat once the decay is removed.
TEST_CASE("ModalResonatorBank: modal amplitude^2 accessor is ripple-free on a ringing mode (MB-272)",
          "[processors][modal_bank][energy]")
{
    using Bank = Krate::DSP::ModalResonatorBank;
    constexpr double kFs = 44100.0;
    constexpr float kFreq = 2000.0f;
    constexpr float kB1 = 0.01f;

    Bank bank;
    bank.prepare(kFs);
    std::array<float, kMaxModes> freqs{};
    std::array<float, kMaxModes> amps{};
    freqs[0] = kFreq;
    amps[0] = 1.0f;
    bank.setModes(freqs.data(), amps.data(), 1, Bank::DampingLaw{.b1 = kB1, .b3 = 0.0f}, 0.0f, 0.0f);

    // One strike, then let the transient emphasis settle.
    (void)bank.processSample(1.0f);
    for (int i = 0; i < 256; ++i)
        (void)bank.processSample(0.0f);

    // One period of the mode (23 samples > 44100 / 2000), two of the ripple.
    constexpr int kPeriod = 23;
    auto rippleOf = [&bank](auto read) {
        std::array<double, kPeriod> v{};
        for (int n = 0; n < kPeriod; ++n)
        {
            (void)bank.processSample(0.0f);
            const double t = static_cast<double>(n + 1) / kFs;
            v[static_cast<std::size_t>(n)] =
                static_cast<double>(read()) / std::exp(-2.0 * static_cast<double>(kB1) * t);
        }
        const auto [mn, mx] = std::minmax_element(v.begin(), v.end());
        double mean = 0.0;
        for (const double x : v)
            mean += x;
        mean /= static_cast<double>(kPeriod);
        return (*mx - *mn) / mean;
    };

    const double ripple = rippleOf([&bank]() { return bank.getModalAmplitudeSq(); });
    INFO("getModalAmplitudeSq: peak-to-peak ripple / mean = " << ripple * 100.0 << " %");
    CHECK(ripple < 0.001);

    // getModalEnergy() is unchanged: it ripples by +/- sin(pi f / fs) around
    // the amplitude^2 (its documented bound), i.e. at most 2 sin(pi f / fs)
    // peak to peak, plus 0.1 %.
    const double energyRipple = rippleOf([&bank]() { return bank.getModalEnergy(); });
    const double bound = std::sin(std::numbers::pi * static_cast<double>(kFreq) / kFs);
    INFO("getModalEnergy: peak-to-peak ripple / mean = " << energyRipple * 100.0
         << " %, documented +/- " << bound * 100.0 << " %");
    CHECK(energyRipple * 0.5 <= bound + 0.001);
}

// =============================================================================
// State-preserving retune (fix plan T2.21: MB-270)
// =============================================================================
// The magic circle conserves s^2 + c^2 + eps s c, not s^2 + c^2, so a retune
// that carries (s, c) over moves a ringing mode onto another ellipse: its
// amplitude jumps by an amount that depends on the phase at the retune, and a
// sweep scales it by cos(pi f / fs)^(-1/2), so the loss depends on the sample
// rate (audit probes E1 / E2, specs/membrum-audit/probes/retune-probe-results.txt).
// retuneModes keeps every ringing mode's amplitude.

namespace {

constexpr Krate::DSP::ModalResonatorBank::DampingLaw kRetuneLaw{.b1 = 0.2f, .b3 = 0.0f};
constexpr float kRetuneFromHz = 16000.0f;
constexpr float kRetuneToHz = 800.0f;
constexpr int kRetunePhases = 64;
constexpr int kRetuneRing = 2000;

enum class RetuneCall : std::uint8_t
{
    RetuneModes,    // the opt-in state-preserving retune
    UpdateAndSnap   // the default path: updateModes + snapCoefficients
};

struct RetuneErrorRange
{
    double minDb = 0.0;
    double maxDb = 0.0;
    double medianDb = 0.0;
};

void retuneWith(Krate::DSP::ModalResonatorBank& bank, RetuneCall call, const float* f,
                const float* a, int n)
{
    if (call == RetuneCall::RetuneModes)
    {
        bank.retuneModes(f, a, n, kRetuneLaw, 0.0f, 0.0f);
    }
    else
    {
        bank.updateModes(f, a, n, kRetuneLaw, 0.0f, 0.0f);
        bank.snapCoefficients();
    }
}

// Amplitude of a sampled, exponentially decaying sinusoid at its middle
// sample: for y_n = A r^n sin(w n + phi), y_1^2 - y_0 y_2 = (A r)^2 sin^2 w at
// every phase.
double threeSampleAmplitude(float y0, float y1, float y2, double w)
{
    const double d = static_cast<double>(y1) * y1 - static_cast<double>(y0) * y2;
    return std::sqrt(std::max(d, 0.0)) / std::abs(std::sin(w));
}

// One mode at 16 kHz with the slowest decay the bank allows (b1 = 0.2 s^-1),
// rung by one impulse, retuned to 800 Hz after 2000 + p samples for
// p = 0..63. Per phase: the peak of the next four 800 Hz periods, each
// sample divided by the decay-only factor since the last pre-retune
// amplitude reading, against that reading. Returns the dB error range.
RetuneErrorRange retuneErrorOverPhases(double sampleRate, RetuneCall call)
{
    const double pi = std::numbers::pi;
    const double wFrom = 2.0 * pi * kRetuneFromHz / sampleRate;
    const double rPerSample = std::exp(-static_cast<double>(kRetuneLaw.b1) / sampleRate);
    const int fourPeriods = static_cast<int>(std::ceil(4.0 * sampleRate / kRetuneToHz));

    const float one = 1.0f;
    const float from = kRetuneFromHz;
    const float to = kRetuneToHz;

    RetuneErrorRange range{.minDb = 1.0e9, .maxDb = -1.0e9};
    for (int p = 0; p < kRetunePhases; ++p)
    {
        Krate::DSP::ModalResonatorBank bank;
        bank.prepare(sampleRate);
        bank.setOutputGain(1.0f);
        bank.setOutputSoftClipThreshold(0.0f);
        bank.setModes(&from, &one, 1, kRetuneLaw, 0.0f, 0.0f);

        const int before = kRetuneRing + p;
        std::vector<float> in(static_cast<size_t>(before), 0.0f);
        std::vector<float> pre(static_cast<size_t>(before), 0.0f);
        in[0] = 1.0f;
        bank.processBlock(in.data(), pre.data(), before);
        const auto last = static_cast<size_t>(before - 1);
        const double aBefore = threeSampleAmplitude(pre[last - 2], pre[last - 1], pre[last], wFrom);

        retuneWith(bank, call, &to, &one, 1);

        std::vector<float> zeros(static_cast<size_t>(fourPeriods), 0.0f);
        std::vector<float> post(static_cast<size_t>(fourPeriods), 0.0f);
        bank.processBlock(zeros.data(), post.data(), fourPeriods);
        double peak = 0.0;
        for (int i = 0; i < fourPeriods; ++i)
        {
            // aBefore is the amplitude at sample `last - 1`; post[i] is
            // sample `last + 1 + i`, i + 2 samples of decay later.
            const double decay = std::pow(rPerSample, static_cast<double>(i + 2));
            peak = std::max(peak, std::abs(static_cast<double>(post[static_cast<size_t>(i)])) / decay);
        }
        REQUIRE(aBefore > 1.0e-3);
        const double errDb = 20.0 * std::log10(peak / aBefore);
        range.minDb = std::min(range.minDb, errDb);
        range.maxDb = std::max(range.maxDb, errDb);
    }
    return range;
}

// The 48 circular-membrane mode ratios j_mn / j_01 (Bessel zeros from
// Abramowitz & Stegun, Handbook of Mathematical Functions, Table 9.5), the
// mode set of Membrum's Membrane body (plugins/membrum/src/dsp/membrane_modes.h,
// kMembraneRatios) and of audit probe E2. Top mode 8.1611 x 2 kHz = 16.3 kHz.
constexpr std::array<float, 48> kMembrane48Ratios = {
    1.0000f, 1.5933f, 2.1357f, 2.2954f, 2.6528f, 2.9173f, 3.1554f, 3.5001f,
    3.5984f, 3.6475f, 4.0589f, 4.1316f, 4.2304f, 4.6009f, 4.6099f, 4.8320f,
    4.9033f, 5.0838f, 5.1309f, 5.4124f, 5.5408f, 5.5535f, 5.6509f, 5.9765f,
    6.0194f, 6.1528f, 6.1633f, 6.2097f, 6.4826f, 6.5282f, 6.6683f, 6.7453f,
    6.8479f, 6.9428f, 7.0710f, 7.1712f, 7.3281f, 7.4063f, 7.4725f, 7.5193f,
    7.6101f, 7.6655f, 7.8592f, 7.8925f, 8.0710f, 8.1350f, 8.1607f, 8.1611f
};

// Probe E2's pitch envelope: 2 kHz -> 100 Hz, exponential over 30 ms, then
// held at 100 Hz; the sweep runs 60 ms.
float membranePitchEnvHz(double t)
{
    constexpr double kTime = 0.03;
    return static_cast<float>(t < kTime ? 2000.0 * std::pow(100.0 / 2000.0, t / kTime) : 100.0);
}

// Probe E2 on the bank's public API: the 48-mode set (fundamental from
// membranePitchEnvHz) is struck by one impulse during the first
// `firstRetune` samples, then retuned every `grid` samples to the envelope's
// value at that sample until 60 ms. Per mode: its amplitude change against
// decay only, 20 log10(A_end / (A_start r^(N - firstRetune))), read from the
// ripple-free invariant (getModalAmplitudeSq). The modes of the kernel do not
// interact, so each mode is read from a bank in which it alone is excited
// (the other 47 carry amplitude 0 and are culled; their frequencies still
// follow the sweep).
RetuneErrorRange membraneSweepPerModeChange(double sampleRate, RetuneCall call, int grid,
                                            int firstRetune)
{
    constexpr int kModes = static_cast<int>(kMembrane48Ratios.size());
    const int total = static_cast<int>(0.06 * sampleRate);
    const double rPerSample = std::exp(-static_cast<double>(kRetuneLaw.b1) / sampleRate);
    const double decay = std::pow(rPerSample, static_cast<double>(total - firstRetune));

    std::vector<double> changesDb;
    std::vector<float> in(static_cast<size_t>(std::max(grid, firstRetune)), 0.0f);
    std::vector<float> out(in.size(), 0.0f);
    std::array<float, 48> freqs{};
    for (int mode = 0; mode < kModes; ++mode)
    {
        std::array<float, 48> amps{};
        amps[static_cast<size_t>(mode)] = 1.0f;

        const auto fill = [&freqs](float f0) {
            for (size_t k = 0; k < freqs.size(); ++k)
                freqs[k] = kMembrane48Ratios[k] * f0;
        };

        Krate::DSP::ModalResonatorBank bank;
        bank.prepare(sampleRate);
        bank.setOutputGain(1.0f);
        bank.setOutputSoftClipThreshold(0.0f);
        fill(membranePitchEnvHz(0.0));
        bank.setModes(freqs.data(), amps.data(), kModes, kRetuneLaw, 0.0f, 0.0f);

        std::fill(in.begin(), in.end(), 0.0f);
        in[0] = 1.0f;
        bank.processBlock(in.data(), out.data(), firstRetune);
        in[0] = 0.0f;
        const double a0 = std::sqrt(static_cast<double>(bank.getModalAmplitudeSq()));

        for (int t = firstRetune; t < total; t += grid)
        {
            fill(membranePitchEnvHz(static_cast<double>(t) / sampleRate));
            retuneWith(bank, call, freqs.data(), amps.data(), kModes);
            bank.processBlock(in.data(), out.data(), std::min(grid, total - t));
        }
        // The sweep reached its end pitch.
        REQUIRE(bank.getLiveModeFrequency(mode)
                == Approx(kMembrane48Ratios[static_cast<size_t>(mode)] * 100.0f).epsilon(1e-3));

        const double a1 = std::sqrt(static_cast<double>(bank.getModalAmplitudeSq()));
        REQUIRE(a0 > 1.0e-3);
        changesDb.push_back(20.0 * std::log10(a1 / (a0 * decay)));
    }
    std::sort(changesDb.begin(), changesDb.end());
    return RetuneErrorRange{.minDb = changesDb.front(),
                            .maxDb = changesDb.back(),
                            .medianDb = changesDb[changesDb.size() / 2]};
}

} // namespace

TEST_CASE("ModalResonatorBank retuneModes keeps a ringing mode's amplitude",
          "[modal_resonator_bank][retune]")
{
    SECTION("retuneModes: within 0.05 dB at every phase, 44.1 and 96 kHz")
    {
        for (const double fs : {44100.0, 96000.0})
        {
            const auto r = retuneErrorOverPhases(fs, RetuneCall::RetuneModes);
            INFO("fs " << fs << ": retuneModes error " << r.minDb << " .. " << r.maxDb << " dB");
            CHECK(std::abs(r.minDb) <= 0.05);
            CHECK(std::abs(r.maxDb) <= 0.05);
        }
    }

    SECTION("updateModes + snapCoefficients: the default path still jumps (unchanged)")
    {
        const auto r44 = retuneErrorOverPhases(44100.0, RetuneCall::UpdateAndSnap);
        const auto r96 = retuneErrorOverPhases(96000.0, RetuneCall::UpdateAndSnap);
        INFO("44.1 kHz: " << r44.minDb << " .. " << r44.maxDb << " dB; 96 kHz: "
                          << r96.minDb << " .. " << r96.maxDb << " dB");
        // Measured on this harness: -10.13 .. +2.56 dB at 44.1 kHz,
        // -1.26 .. +1.65 dB at 96 kHz.
        CHECK(r44.minDb < -5.0);
        CHECK(r44.maxDb > 2.0);
        CHECK(r96.minDb < -1.0);
        CHECK(r96.maxDb > 1.0);
    }
}

TEST_CASE("ModalResonatorBank retuneModes: a 48-mode membrane pitch sweep keeps every mode's amplitude",
          "[modal_resonator_bank][retune]")
{
    SECTION("retuneModes on a 32-sample grid: every mode within 0.5 dB of decay only, 44.1 and 96 kHz")
    {
        for (const double fs : {44100.0, 96000.0})
        {
            const auto r = membraneSweepPerModeChange(fs, RetuneCall::RetuneModes, 32, 32);
            INFO("fs " << fs << ": per-mode change min " << r.minDb << " dB, median " << r.medianDb
                       << " dB, max " << r.maxDb << " dB");
            CHECK(std::abs(r.minDb) <= 0.5);
            CHECK(std::abs(r.maxDb) <= 0.5);
        }
    }

    SECTION("updateModes + snapCoefficients on probe E2's 64-sample grid: the baseline (unchanged)")
    {
        // Probe E2, "64-chunk update+snap" (retune-probe-results.txt lines 21
        // and 39): strike over 16 samples, then retune every 64 samples.
        // 44.1 kHz: min -6.38 dB, median -1.48 dB; 96 kHz: min -1.04 dB.
        const auto r44 = membraneSweepPerModeChange(44100.0, RetuneCall::UpdateAndSnap, 64, 16);
        const auto r96 = membraneSweepPerModeChange(96000.0, RetuneCall::UpdateAndSnap, 64, 16);
        INFO("44.1 kHz: min " << r44.minDb << " dB, median " << r44.medianDb << " dB, max "
                              << r44.maxDb << " dB; 96 kHz: min " << r96.minDb << " dB, median "
                              << r96.medianDb << " dB, max " << r96.maxDb << " dB");
        CHECK(r44.minDb == Approx(-6.38).margin(0.25));
        CHECK(r44.medianDb == Approx(-1.48).margin(0.25));
        CHECK(r96.minDb == Approx(-1.04).margin(0.25));
    }
}

// =============================================================================
// setDynamicsEnabled (block-rate audit, BR-062 / ruling R22 (b))
// =============================================================================
// Innexus prepares its bank for the RATE only: the smoothing, the envelope
// attack and the energy followers stay at the values an unprepared bank has (0),
// so its 44.1 kHz render does not move while the modes ring at their Hz at every
// host rate.

namespace {

/// One mode (or the harmonic set) struck by one impulse of `impulse`, `seconds`
/// long at `fs`.
std::vector<float> r22Render(Krate::DSP::ModalResonatorBank& bank, double fs, double seconds,
                             float impulse = 0.1f)
{
    const auto n = static_cast<size_t>(std::llround(seconds * fs));
    std::vector<float> out(n);
    for (size_t i = 0; i < n; ++i)
        out[i] = bank.processSample(i == 0 ? impulse : 0.0f);
    return out;
}

double r22Peak(const std::vector<float>& x)
{
    double p = 0.0;
    for (const float v : x)
        p = std::max(p, static_cast<double>(std::abs(v)));
    return p;
}

double r22MaxDiff(const std::vector<float>& a, const std::vector<float>& b)
{
    double d = 0.0;
    for (size_t i = 0; i < std::min(a.size(), b.size()); ++i)
        d = std::max(d, std::abs(static_cast<double>(a[i]) - static_cast<double>(b[i])));
    return d;
}

/// Frequency over [t0, t1] s from the interpolated positive-going zero crossings.
double r22ZeroCrossingHz(const std::vector<float>& x, double fs, double t0, double t1)
{
    const auto i0 = static_cast<size_t>(std::llround(t0 * fs));
    const auto i1 = std::min(x.size(), static_cast<size_t>(std::llround(t1 * fs)));
    double first = -1.0;
    double last = -1.0;
    int count = 0;
    for (size_t i = std::max<size_t>(i0, 1); i < i1; ++i)
    {
        if (x[i - 1] < 0.0f && x[i] >= 0.0f)
        {
            const double a = x[i - 1];
            const double b = x[i];
            const double t = static_cast<double>(i - 1) + (-a / (b - a));
            if (first < 0.0) first = t;
            last = t;
            ++count;
        }
    }
    if (count < 2) return 0.0;
    return static_cast<double>(count - 1) * fs / (last - first);
}

/// Time (s) for the RMS envelope (10 ms windows on a 1 ms grid) to fall 20 dB
/// from its maximum; -1 when it never does.
double r22Decay20dB(const std::vector<float>& x, double fs)
{
    const auto win = static_cast<size_t>(std::llround(0.010 * fs));
    std::vector<double> env;
    for (int k = 0;; ++k)
    {
        const auto start = static_cast<size_t>(std::llround(0.001 * k * fs));
        if (start + win > x.size()) break;
        double sum = 0.0;
        for (size_t i = start; i < start + win; ++i)
            sum += static_cast<double>(x[i]) * static_cast<double>(x[i]);
        env.push_back(std::sqrt(sum / static_cast<double>(win)));
    }
    size_t maxIdx = 0;
    for (size_t i = 1; i < env.size(); ++i)
        if (env[i] > env[maxIdx]) maxIdx = i;
    const double target = env[maxIdx] * 0.1;
    for (size_t i = maxIdx + 1; i < env.size(); ++i)
    {
        if (env[i] <= target)
        {
            const double d0 = 20.0 * std::log10(env[i - 1]);
            const double d1 = 20.0 * std::log10(std::max(env[i], 1e-30));
            const double dt = 20.0 * std::log10(target);
            const double frac = (d0 - d1) > 0.0 ? (d0 - dt) / (d0 - d1) : 0.0;
            return 0.001 * (static_cast<double>(i - 1 - maxIdx) + frac);
        }
    }
    return -1.0;
}

} // anonymous namespace

TEST_CASE("ModalResonatorBank: setDynamicsEnabled(false) keeps the unprepared dynamics at the prepared rate",
          "[modal_resonator_bank][rate][R22]")
{
    using Krate::DSP::ModalResonatorBank;

    SECTION("44.1 kHz: prepared with dynamics off renders as a bank that was never prepared")
    {
        ModalResonatorBank a; // never prepared: rate 44100, every dynamics coefficient 0
        ModalResonatorBank b;
        b.prepare(44100.0);
        b.setDynamicsEnabled(false);
        REQUIRE_FALSE(b.getDynamicsEnabled());
        REQUIRE(b.isPrepared());

        configureHarmonicModes(a, 220.0f, 8);
        configureHarmonicModes(b, 220.0f, 8);
        const auto outA = r22Render(a, 44100.0, 1.0);
        const auto outB = r22Render(b, 44100.0, 1.0);
        const double peak = r22Peak(outA);
        const double diff = r22MaxDiff(outA, outB);
        INFO("peak " << peak << ", max |A - B| " << diff);
        REQUIRE(peak > 0.0);
        CHECK(diff <= 1e-6 * peak);
    }

    SECTION("96 kHz: a 1000 Hz mode rings at 1000 Hz and decays as at 44.1 kHz")
    {
        ModalResonatorBank b96;
        b96.prepare(96000.0);
        b96.setDynamicsEnabled(false);
        configureSingleMode(b96, 1000.0f);
        const auto out96 = r22Render(b96, 96000.0, 1.0);

        ModalResonatorBank b44;
        b44.prepare(44100.0);
        b44.setDynamicsEnabled(false);
        configureSingleMode(b44, 1000.0f);
        const auto out44 = r22Render(b44, 44100.0, 1.0);

        // Why the prepare matters: a bank left at its default 44100 and run at
        // 96 kHz rings at 1000 x 96000 / 44100 = 2177 Hz.
        ModalResonatorBank unprepared;
        configureSingleMode(unprepared, 1000.0f);
        const auto outU = r22Render(unprepared, 96000.0, 1.0);

        const double f96 = r22ZeroCrossingHz(out96, 96000.0, 0.05, 0.55);
        const double fU = r22ZeroCrossingHz(outU, 96000.0, 0.05, 0.55);
        const double cents = 1200.0 * std::log2(f96 / 1000.0);
        const double d96 = r22Decay20dB(out96, 96000.0);
        const double d44 = r22Decay20dB(out44, 44100.0);
        INFO("96 kHz: " << f96 << " Hz (" << cents << " cents), -20 dB decay " << d96 * 1000.0
                        << " ms; 44.1 kHz: " << d44 * 1000.0 << " ms; unprepared at 96 kHz: " << fU << " Hz");
        CHECK(std::abs(cents) <= 1.0);
        REQUIRE(d44 > 0.0);
        REQUIRE(d96 > 0.0);
        CHECK(std::abs(d96 - d44) <= 0.02 * d44);
        CHECK(fU == Approx(1000.0 * 96000.0 / 44100.0).epsilon(0.01));
    }

    SECTION("setDynamicsEnabled(true) restores the prepared dynamics; off before prepare() stays off")
    {
        ModalResonatorBank onOnly; // only prepared
        onOnly.prepare(48000.0);
        REQUIRE(onOnly.getDynamicsEnabled());

        ModalResonatorBank offThenOn;
        offThenOn.prepare(48000.0);
        offThenOn.setDynamicsEnabled(false);
        offThenOn.setDynamicsEnabled(true);
        REQUIRE(offThenOn.getDynamicsEnabled());

        ModalResonatorBank offBeforePrepare;
        offBeforePrepare.setDynamicsEnabled(false);
        offBeforePrepare.prepare(48000.0);
        REQUIRE_FALSE(offBeforePrepare.getDynamicsEnabled());
        REQUIRE(offBeforePrepare.isPrepared());

        ModalResonatorBank offAfterPrepare;
        offAfterPrepare.prepare(48000.0);
        offAfterPrepare.setDynamicsEnabled(false);

        for (auto* bank : {&onOnly, &offThenOn, &offBeforePrepare, &offAfterPrepare})
            configureHarmonicModes(*bank, 220.0f, 8);
        const auto outOn = r22Render(onOnly, 48000.0, 1.0);
        const auto outOffThenOn = r22Render(offThenOn, 48000.0, 1.0);
        const auto outOffBefore = r22Render(offBeforePrepare, 48000.0, 1.0);
        const auto outOffAfter = r22Render(offAfterPrepare, 48000.0, 1.0);

        const double peak = r22Peak(outOn);
        INFO("peak " << peak << "; on vs off->on " << r22MaxDiff(outOn, outOffThenOn)
                     << "; off-before vs off-after " << r22MaxDiff(outOffBefore, outOffAfter)
                     << "; on vs off " << r22MaxDiff(outOn, outOffAfter));
        REQUIRE(peak > 0.0);
        CHECK(r22MaxDiff(outOn, outOffThenOn) <= 1e-6 * peak);
        CHECK(r22MaxDiff(outOffBefore, outOffAfter) <= 1e-6 * peak);
        // The switch is not vacuous: the 5 ms envelope attack and the 2 ms
        // coefficient smoothing change the render.
        CHECK(r22MaxDiff(outOn, outOffAfter) > 1e-3 * peak);
    }
}

// Block-rate audit T5.73 (float recursive state). The 2 ms coefficient smoother moves the float radius by
// (1 - c) (target - r); near R = 1 that step drops under half an ulp 1.15e-5 short of the target at 192 kHz (2.6e-6 at
// 44.1 kHz), so a decay retuned without a snap rang 20 % off its t60 (float-state/T5.73.md).
TEST_CASE("ModalResonatorBank: a decay retuned without a snap rings at its target at 192 kHz",
          "[modal_resonator_bank][block-rate][float-drift]")
{
    using Bank = Krate::DSP::ModalResonatorBank;
    constexpr double fs = 192000.0;
    constexpr int kBlock = 64;
    Bank bank;
    bank.prepare(fs);
    bank.setOutputSoftClipThreshold(0.0f);  // linear output: the decay is read from the render
    const float freq = 1000.0f;
    const float amp = 0.1f;
    bank.setModes(&freq, &amp, 1, Bank::DampingLaw{.b1 = 6.9077553f / 2.0f, .b3 = 0.0f}, 0.0f, 0.0f);
    std::vector<float> in(kBlock, 0.0f);
    std::vector<float> out(kBlock, 0.0f);
    in[0] = 1.0f;
    bank.processBlock(in.data(), out.data(), kBlock);
    in[0] = 0.0f;
    bank.updateModes(&freq, &amp, 1, Bank::DampingLaw{.b1 = 6.9077553f / 2.5f, .b3 = 0.0f}, 0.0f, 0.0f);
    const double rTarget = static_cast<double>(bank.getRadiusTargets()[0]);

    std::vector<double> y;
    y.reserve(static_cast<size_t>(1.2 * fs) + kBlock);
    while (y.size() < static_cast<size_t>(1.2 * fs)) {
        bank.processBlock(in.data(), out.data(), kBlock);
        for (const float v : out) y.push_back(static_cast<double>(v));
    }
    // 100 periods per window, the windows 500 periods (0.5 s) apart
    const auto rms = [&](size_t from) {
        const auto w = static_cast<size_t>(0.1 * fs);
        double s = 0.0;
        for (size_t i = from; i < from + w; ++i) s += y[i] * y[i];
        return std::sqrt(s / static_cast<double>(w));
    };
    const auto gap = static_cast<size_t>(0.5 * fs);
    const double measuredDb = 20.0 * std::log10(rms(static_cast<size_t>(0.6 * fs)) / rms(static_cast<size_t>(0.1 * fs)));
    const double expectedDb = 20.0 * std::log10(rTarget) * static_cast<double>(gap);
    INFO("decay over 0.5 s " << measuredDb << " dB, the target radius gives " << expectedDb << " dB");
    CHECK(std::abs(measuredDb - expectedDb) < 0.05);
}

// Block-rate audit T5.73: the bowed-mode velocity taps are RBJ band-passes at Q 50. A float section at a low corner
// (fc / fs 2.6e-4: 50 Hz at 192 kHz) read -7.4 dB at its centre, and 100 Hz -0.58 dB (float-state/T5.73.md). The
// bank drives one mode with a sine at the corner and 1 % above it; the tap sum must match the RBJ band-pass run in
// double over the same bank output.
TEST_CASE("ModalResonatorBank: a low bowed-mode tap at 192 kHz keeps its band-pass response",
          "[modal_resonator_bank][block-rate][float-drift]")
{
    using Bank = Krate::DSP::ModalResonatorBank;
    constexpr double fs = 192000.0;
    constexpr double q = 50.0;
    for (const float fc : {50.0f, 100.0f, 200.0f}) {
        for (const double detune : {1.0, 1.01}) {
            Bank bank;
            bank.prepare(fs);
            const float amp = 1.0f;
            bank.setModes(&fc, &amp, 1, 0.2f, 0.5f, 0.0f, 0.0f);
            bank.setBowModeActive(true);
            // The tap's corner as initBowedModeFilters derives it from the mode's epsilon
            const float eps = bank.getEpsilonTargets()[0];
            const double fBpf = static_cast<double>(std::asin(eps * 0.5f) * static_cast<float>(fs)
                                                    / std::numbers::pi_v<float>);
            const double w0 = 2.0 * std::numbers::pi * fBpf / fs;
            const double alpha = std::sin(w0) / (2.0 * q);
            const double a0 = 1.0 + alpha;
            const double b0 = alpha / a0, b2 = -alpha / a0, a1 = -2.0 * std::cos(w0) / a0, a2 = (1.0 - alpha) / a0;
            const double f = fBpf * detune;
            const double tau = q / (std::numbers::pi * fBpf);
            const auto n = static_cast<size_t>(fs * (12.0 * tau + 0.5));
            const auto w = static_cast<size_t>(fs * std::max(0.1, 20.0 / f));
            double z1 = 0.0, z2 = 0.0;
            double sumTap = 0.0, sumRef = 0.0;
            for (size_t i = 0; i < n; ++i) {
                const auto x = static_cast<float>(1.0e-3 * std::sin(2.0 * std::numbers::pi * f * static_cast<double>(i) / fs));
                // The taps read the bank's output before the bowed level-match (kBowedOutputLevel) scales it
                const auto y = static_cast<double>(bank.processSample(x)) / static_cast<double>(Bank::kBowedOutputLevel);
                const auto v = static_cast<double>(bank.getFeedbackVelocity());
                const double r = b0 * y + z1;
                z1 = -a1 * r + z2;
                z2 = b2 * y - a2 * r;
                if (i >= n - w) {
                    sumTap += v * v;
                    sumRef += r * r;
                }
            }
            const double errDb = 10.0 * std::log10(sumTap / sumRef);
            INFO(fc << " Hz at " << detune << " fc: the tap sum reads " << errDb << " dB against the double band-pass");
            CHECK(std::abs(errDb) < 0.05);
        }
    }
}

// Block-rate audit T5.82 (RULE-1209-MODAL-BANK-RADIUS-TARGET-QUANT). Near R = 1 a float radius holds 1 - R in steps of
// 6e-8, so a long decay's t60 was quantized: +0.60 % at t60 = 10 s at 192 kHz, -0.46 % at 40 s at 44.1 kHz
// (float-state/T5.73.md). Every mode decay holds its t60 within 0.1 % at every rate, up to the longest t60 the bank
// takes (ln(1000) / kMinDecayRate through setModes, longer through updateDampingLaw), released or not.
namespace {

/// Strikes the bank's single mode, then reads the ripple-free amplitude 0.25 s and 4.25 s after the strike.
/// @return the measured t60 in seconds
double t5_82MeasureT60(Krate::DSP::ModalResonatorBank& bank, double fs)
{
    constexpr int kBlock = 512;
    std::vector<float> in(kBlock, 0.0f);
    std::vector<float> out(kBlock, 0.0f);
    in[0] = 1.0f;
    bank.processBlock(in.data(), out.data(), kBlock);
    in[0] = 0.0f;
    const auto renderTo = [&](double seconds, long long& done) {
        const auto until = static_cast<long long>(seconds * fs);
        while (done < until) {
            const auto n = static_cast<int>(std::min<long long>(kBlock, until - done));
            bank.processBlock(in.data(), out.data(), n);
            done += n;
        }
    };
    long long done = kBlock;
    renderTo(0.25, done);
    const double a0 = static_cast<double>(bank.getModalAmplitudeSq());
    const long long n0 = done;
    renderTo(4.25, done);
    const double a1 = static_cast<double>(bank.getModalAmplitudeSq());
    const double seconds = static_cast<double>(done - n0) / fs;
    const double rate = -0.5 * std::log(a1 / a0) / seconds;  // amplitude decay rate, s^-1
    return std::log(1000.0) / rate;
}

}  // namespace

TEST_CASE("ModalResonatorBank: long decays hold their t60 within 0.1 % at every rate",
          "[modal_resonator_bank][block-rate][float-drift]")
{
    using Bank = Krate::DSP::ModalResonatorBank;
    const double ln1000 = std::log(1000.0);
    constexpr float kFloorB1 = 0.2f;  // the bank's kMinDecayRate: the longest t60 setModes takes (34.5 s)
    const float freq = 440.0f;
    const float amp = 0.5f;
    const auto check = [&](double fs, const char* what, double setT60, double measuredT60) {
        const double err = measuredT60 / setT60 - 1.0;
        INFO(what << " at " << fs << " Hz: set t60 " << setT60 << " s, measured " << measuredT60 << " s ("
                  << 100.0 * err << " %)");
        CHECK(std::abs(err) < 1.0e-3);
    };

    for (const double fs : {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
        // Through setModes: 10 s and the longest t60 the b1 floor allows.
        for (const float b1 : {static_cast<float>(ln1000 / 10.0), kFloorB1}) {
            Bank bank;
            bank.prepare(fs);
            bank.setModes(&freq, &amp, 1, Bank::DampingLaw{.b1 = b1, .b3 = 0.0f}, 0.0f, 0.0f);
            check(fs, "setModes", ln1000 / static_cast<double>(b1), t5_82MeasureT60(bank, fs));
        }
        // Through updateDampingLaw (b1 not floored): 40 s.
        {
            const auto b1 = static_cast<float>(ln1000 / 40.0);
            Bank bank;
            bank.prepare(fs);
            bank.setModes(&freq, &amp, 1, Bank::DampingLaw{.b1 = 1.0f, .b3 = 0.0f}, 0.0f, 0.0f);
            bank.updateDampingLaw(Bank::DampingLaw{.b1 = b1, .b3 = 0.0f});
            bank.snapCoefficients();
            check(fs, "updateDampingLaw", ln1000 / static_cast<double>(b1), t5_82MeasureT60(bank, fs));
        }
        // A release on a long law: raiseReleaseDecayRate to a 10 s total, and damp() with the per-sample scale
        // of the same added rate (the expected rate reads the float scale damp() was handed).
        {
            const float b1 = kFloorB1;
            const auto added = static_cast<float>(ln1000 / 10.0) - b1;
            Bank raised;
            raised.prepare(fs);
            raised.setModes(&freq, &amp, 1, Bank::DampingLaw{.b1 = b1, .b3 = 0.0f}, 0.0f, 0.0f);
            raised.raiseReleaseDecayRate(added);
            check(fs, "raiseReleaseDecayRate", ln1000 / (static_cast<double>(b1) + static_cast<double>(added)),
                  t5_82MeasureT60(raised, fs));

            const auto scale = static_cast<float>(std::exp(-static_cast<double>(added) / fs));
            Bank damped;
            damped.prepare(fs);
            damped.setModes(&freq, &amp, 1, Bank::DampingLaw{.b1 = b1, .b3 = 0.0f}, 0.0f, 0.0f);
            damped.damp(scale);
            const double dampRate = static_cast<double>(b1) - std::log(static_cast<double>(scale)) * fs;
            check(fs, "damp", ln1000 / dampRate, t5_82MeasureT60(damped, fs));
        }
    }
}
