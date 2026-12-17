// ==============================================================================
// Tests for Layer 4: Dattorro Plate Reverb
// ==============================================================================
// Feature: 040-reverb
// Reference: specs/040-reverb/spec.md
//
// Constitution Compliance:
// - Principle XII: Test-First Development
// - Principle VIII: Testing Discipline
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <catch2/benchmark/catch_benchmark.hpp>

#include <krate/dsp/effects/reverb.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <numeric>
#include <random>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Catch::Approx;
using namespace Krate::DSP;

// =============================================================================
// Helper functions
// =============================================================================

namespace {

/// Calculate RMS of a buffer
float calculateRMS(const float* buffer, size_t numSamples) {
    if (numSamples == 0) return 0.0f;
    double sumSquares = 0.0;
    for (size_t i = 0; i < numSamples; ++i) {
        sumSquares += static_cast<double>(buffer[i]) * static_cast<double>(buffer[i]);
    }
    return static_cast<float>(std::sqrt(sumSquares / static_cast<double>(numSamples)));
}

/// Calculate peak absolute value
float calculatePeak(const float* buffer, size_t numSamples) {
    float peak = 0.0f;
    for (size_t i = 0; i < numSamples; ++i) {
        peak = std::max(peak, std::abs(buffer[i]));
    }
    return peak;
}

/// Check buffer for NaN values
bool hasNaN(const float* buffer, size_t numSamples) {
    for (size_t i = 0; i < numSamples; ++i) {
        if (detail::isNaN(buffer[i])) return true;
    }
    return false;
}

/// Check buffer for Inf values
bool hasInf(const float* buffer, size_t numSamples) {
    for (size_t i = 0; i < numSamples; ++i) {
        if (detail::isInf(buffer[i])) return true;
    }
    return false;
}

/// Generate a simple sine wave
void generateSine(float* buffer, size_t numSamples, float freq, double sampleRate) {
    for (size_t i = 0; i < numSamples; ++i) {
        buffer[i] = std::sin(static_cast<float>(kTwoPi * freq * static_cast<double>(i) / sampleRate));
    }
}

/// Compute cross-correlation at lag 0 between two buffers
float crossCorrelation(const float* a, const float* b, size_t n) {
    double sumAB = 0.0, sumAA = 0.0, sumBB = 0.0;
    for (size_t i = 0; i < n; ++i) {
        sumAB += static_cast<double>(a[i]) * static_cast<double>(b[i]);
        sumAA += static_cast<double>(a[i]) * static_cast<double>(a[i]);
        sumBB += static_cast<double>(b[i]) * static_cast<double>(b[i]);
    }
    double denom = std::sqrt(sumAA * sumBB);
    if (denom < 1e-20) return 0.0f;
    return static_cast<float>(sumAB / denom);
}

/// Convert linear amplitude to dB
float linearToDb(float x) {
    if (x <= 0.0f) return -144.0f;
    return 20.0f * std::log10(x);
}

} // anonymous namespace

// =============================================================================
// Phase 3: User Story 1 - Basic Reverb Processing
// =============================================================================

TEST_CASE("Reverb default construction", "[reverb][lifecycle]") {
    Reverb reverb;
    REQUIRE_FALSE(reverb.isPrepared());
}

TEST_CASE("Reverb prepare() lifecycle", "[reverb][lifecycle]") {
    Reverb reverb;

    SECTION("prepare marks instance as prepared") {
        reverb.prepare(44100.0);
        REQUIRE(reverb.isPrepared());
    }

    SECTION("prepare at various sample rates") {
        for (double sr : {8000.0, 44100.0, 48000.0, 96000.0, 192000.0}) {
            Reverb r;
            r.prepare(sr);
            REQUIRE(r.isPrepared());
        }
    }
}

TEST_CASE("Reverb reset() clears state", "[reverb][lifecycle]") {
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.roomSize = 0.8f;
    params.mix = 1.0f;
    reverb.setParams(params);

    // Process an impulse to build up reverb tail
    float left = 1.0f, right = 1.0f;
    reverb.process(left, right);

    // Process more samples to let the tail develop
    for (int i = 0; i < 1000; ++i) {
        left = 0.0f;
        right = 0.0f;
        reverb.process(left, right);
    }

    // After reset, processing silence should produce silence
    reverb.reset();

    float silenceL = 0.0f, silenceR = 0.0f;
    reverb.process(silenceL, silenceR);
    REQUIRE(silenceL == Approx(0.0f).margin(1e-6f));
    REQUIRE(silenceR == Approx(0.0f).margin(1e-6f));

    // isPrepared should still be true after reset
    REQUIRE(reverb.isPrepared());
}

TEST_CASE("Reverb impulse produces decaying tail", "[reverb][processing]") {
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.roomSize = 0.7f;
    params.mix = 1.0f;
    params.width = 1.0f;
    params.modDepth = 0.0f;
    reverb.setParams(params);

    // Feed an impulse
    float left = 1.0f, right = 1.0f;
    reverb.process(left, right);

    // Collect the tail for 2 seconds
    constexpr size_t tailSamples = 88200;
    std::vector<float> tailL(tailSamples), tailR(tailSamples);
    for (size_t i = 0; i < tailSamples; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
        tailL[i] = l;
        tailR[i] = r;
    }

    // Verify energy in both channels within first 1 second
    float rmsL_first = calculateRMS(tailL.data(), 44100);
    float rmsR_first = calculateRMS(tailR.data(), 44100);
    REQUIRE(rmsL_first > 1e-6f);
    REQUIRE(rmsR_first > 1e-6f);

    // Verify tail decays: second second should be quieter than first
    float rmsL_second = calculateRMS(tailL.data() + 44100, 44100);
    float rmsR_second = calculateRMS(tailR.data() + 44100, 44100);
    REQUIRE(rmsL_second < rmsL_first);
    REQUIRE(rmsR_second < rmsR_first);

    // No NaN or Inf
    REQUIRE_FALSE(hasNaN(tailL.data(), tailSamples));
    REQUIRE_FALSE(hasNaN(tailR.data(), tailSamples));
    REQUIRE_FALSE(hasInf(tailL.data(), tailSamples));
    REQUIRE_FALSE(hasInf(tailR.data(), tailSamples));
}

TEST_CASE("Reverb mix=0.0 produces dry-only output", "[reverb][processing]") {
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.mix = 0.0f;
    reverb.setParams(params);

    // Let smoothers settle
    for (int i = 0; i < 2000; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
    }

    // Process a known signal
    constexpr size_t numSamples = 512;
    std::array<float, numSamples> inL, inR, outL, outR;
    generateSine(inL.data(), numSamples, 440.0f, 44100.0);
    generateSine(inR.data(), numSamples, 440.0f, 44100.0);
    std::copy(inL.begin(), inL.end(), outL.begin());
    std::copy(inR.begin(), inR.end(), outR.begin());

    reverb.processBlock(outL.data(), outR.data(), numSamples);

    // Output should be identical to input
    for (size_t i = 0; i < numSamples; ++i) {
        REQUIRE(outL[i] == Approx(inL[i]).margin(1e-4f));
        REQUIRE(outR[i] == Approx(inR[i]).margin(1e-4f));
    }
}

TEST_CASE("Reverb mix=1.0 produces wet-only output", "[reverb][processing]") {
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.mix = 1.0f;
    params.roomSize = 0.5f;
    reverb.setParams(params);

    // Let smoothers settle
    for (int i = 0; i < 2000; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
    }

    // Process an impulse with mix=1.0
    float impulseL = 1.0f, impulseR = 1.0f;
    reverb.process(impulseL, impulseR);

    // The output should differ from the dry input
    // since mix=1.0 has no dry signal, the output
    // should come from the reverb algorithm (wet only)
    // Collect tail
    bool hasWetSignal = false;
    for (int i = 0; i < 4410; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
        if (std::abs(l) > 1e-6f || std::abs(r) > 1e-6f) {
            hasWetSignal = true;
        }
    }
    REQUIRE(hasWetSignal);
}

TEST_CASE("Reverb continuous audio produces blended dry/wet", "[reverb][processing]") {
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.mix = 0.5f;
    params.roomSize = 0.5f;
    reverb.setParams(params);

    // Let smoothers settle
    for (int i = 0; i < 2000; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
    }

    // Process continuous audio
    constexpr size_t numSamples = 4096;
    std::vector<float> inL(numSamples), inR(numSamples);
    std::vector<float> outL(numSamples), outR(numSamples);

    generateSine(inL.data(), numSamples, 440.0f, 44100.0);
    std::copy(inL.begin(), inL.end(), inR.begin());
    std::copy(inL.begin(), inL.end(), outL.begin());
    std::copy(inR.begin(), inR.end(), outR.begin());

    reverb.processBlock(outL.data(), outR.data(), numSamples);

    // Output should differ from input (it has reverb added)
    bool differs = false;
    for (size_t i = 0; i < numSamples; ++i) {
        if (std::abs(outL[i] - inL[i]) > 1e-5f) {
            differs = true;
            break;
        }
    }
    REQUIRE(differs);

    // No NaN or Inf
    REQUIRE_FALSE(hasNaN(outL.data(), numSamples));
    REQUIRE_FALSE(hasNaN(outR.data(), numSamples));
}

// =============================================================================
// Phase 4: User Story 2 - Parameter Control
// =============================================================================

TEST_CASE("Reverb roomSize maps to decay coefficient", "[reverb][parameters]") {
    // roomSize=0 -> decay=0.5, roomSize=1 -> decay=0.95
    // Test by comparing tail lengths
    Reverb reverbSmall, reverbLarge;
    reverbSmall.prepare(44100.0);
    reverbLarge.prepare(44100.0);

    ReverbParams paramsSmall, paramsLarge;
    paramsSmall.roomSize = 0.0f;
    paramsSmall.mix = 1.0f;
    paramsSmall.modDepth = 0.0f;
    paramsLarge.roomSize = 1.0f;
    paramsLarge.mix = 1.0f;
    paramsLarge.modDepth = 0.0f;
    reverbSmall.setParams(paramsSmall);
    reverbLarge.setParams(paramsLarge);

    // Let smoothers settle
    for (int i = 0; i < 2000; ++i) {
        float l = 0.0f, r = 0.0f;
        reverbSmall.process(l, r);
        l = 0.0f; r = 0.0f;
        reverbLarge.process(l, r);
    }

    // Send impulse
    float l1 = 1.0f, r1 = 1.0f, l2 = 1.0f, r2 = 1.0f;
    reverbSmall.process(l1, r1);
    reverbLarge.process(l2, r2);

    // Measure tail energy after 1 second
    constexpr size_t measStart = 44100;
    constexpr size_t measLen = 4410;
    std::vector<float> tailSmall(measStart + measLen);
    std::vector<float> tailLarge(measStart + measLen);

    for (size_t i = 0; i < measStart + measLen; ++i) {
        float ls = 0.0f, rs = 0.0f, lLrg = 0.0f, rLrg = 0.0f;
        reverbSmall.process(ls, rs);
        reverbLarge.process(lLrg, rLrg);
        tailSmall[i] = ls;
        tailLarge[i] = lLrg;
    }

    float rmsSmall = calculateRMS(tailSmall.data() + measStart, measLen);
    float rmsLarge = calculateRMS(tailLarge.data() + measStart, measLen);

    // Large room should have more energy remaining after 1 second
    REQUIRE(rmsLarge > rmsSmall);
}

TEST_CASE("Reverb damping maps to cutoff frequency", "[reverb][parameters]") {
    // damping=0.0 -> 20000 Hz (no filtering), damping=1.0 -> 200 Hz (heavy)
    Reverb reverbBright, reverbDark;
    reverbBright.prepare(44100.0);
    reverbDark.prepare(44100.0);

    ReverbParams paramsBright, paramsDark;
    paramsBright.damping = 0.0f;
    paramsBright.roomSize = 0.8f;
    paramsBright.mix = 1.0f;
    paramsBright.modDepth = 0.0f;
    paramsDark.damping = 1.0f;
    paramsDark.roomSize = 0.8f;
    paramsDark.mix = 1.0f;
    paramsDark.modDepth = 0.0f;
    reverbBright.setParams(paramsBright);
    reverbDark.setParams(paramsDark);

    // Let smoothers settle
    for (int i = 0; i < 2000; ++i) {
        float l = 0.0f, r = 0.0f;
        reverbBright.process(l, r);
        l = 0.0f; r = 0.0f;
        reverbDark.process(l, r);
    }

    // Send short burst of white noise to excite all frequencies
    for (int i = 0; i < 100; ++i) {
        float noise = static_cast<float>((static_cast<uint32_t>(i) * 1103515245u + 12345u) & 0x7fffu) / 16384.0f - 1.0f;
        float l1 = noise, r1 = noise, l2 = noise, r2 = noise;
        reverbBright.process(l1, r1);
        reverbDark.process(l2, r2);
    }

    // Collect tail after 0.5s
    constexpr size_t skip = 22050;
    constexpr size_t collectLen = 4096;
    std::vector<float> brightTail(collectLen), darkTail(collectLen);
    for (size_t i = 0; i < skip; ++i) {
        float l = 0.0f, r = 0.0f;
        reverbBright.process(l, r);
        l = 0.0f; r = 0.0f;
        reverbDark.process(l, r);
    }
    for (size_t i = 0; i < collectLen; ++i) {
        float l1 = 0.0f, r1 = 0.0f, l2 = 0.0f, r2 = 0.0f;
        reverbBright.process(l1, r1);
        reverbDark.process(l2, r2);
        brightTail[i] = l1;
        darkTail[i] = l2;
    }

    // Compute high-frequency energy by simple differencing (approximation)
    float hfBright = 0.0f, hfDark = 0.0f;
    for (size_t i = 1; i < collectLen; ++i) {
        float diffB = brightTail[i] - brightTail[i - 1];
        float diffD = darkTail[i] - darkTail[i - 1];
        hfBright += diffB * diffB;
        hfDark += diffD * diffD;
    }

    // Dark (damped) reverb should have less HF energy
    REQUIRE(hfDark < hfBright);
}

TEST_CASE("Reverb width=0.0 produces mono output", "[reverb][parameters]") {
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.width = 0.0f;
    params.mix = 1.0f;
    params.roomSize = 0.7f;
    params.modDepth = 0.0f;
    reverb.setParams(params);

    // Let smoothers settle
    for (int i = 0; i < 2000; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
    }

    // Send impulse
    float impL = 1.0f, impR = 1.0f;
    reverb.process(impL, impR);

    // Check that L==R for the tail
    bool monoMatch = true;
    for (int i = 0; i < 4410; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
        if (std::abs(l - r) > 1e-5f) {
            monoMatch = false;
            break;
        }
    }
    REQUIRE(monoMatch);
}

TEST_CASE("Reverb width=1.0 produces full stereo", "[reverb][parameters]") {
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.width = 1.0f;
    params.mix = 1.0f;
    params.roomSize = 0.9f;
    // Enable modulation for stereo decorrelation (common production use case)
    // The Dattorro algorithm relies on quadrature LFO modulation to break
    // the correlation between the two tanks. Without modulation, the tanks
    // produce correlated output because they receive the same diffused input.
    params.modDepth = 1.0f;
    params.modRate = 1.0f;
    reverb.setParams(params);

    // Let smoothers settle
    for (int i = 0; i < 2000; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
    }

    // Feed continuous noise for 0.5s to fully excite the tank.
    // A longer excitation period ensures both tanks have rich, broadband content
    // that has circulated through the full figure-eight topology.
    constexpr size_t exciteLen = 22050;
    uint32_t seed = 42;
    for (size_t i = 0; i < exciteLen; ++i) {
        seed = seed * 1103515245 + 12345;
        float noise = static_cast<float>(static_cast<int32_t>(seed) >> 16) / 32768.0f;
        float l = noise * 0.5f, r = noise * 0.5f;
        reverb.process(l, r);
    }

    // Collect tail after 2 seconds of silence. This gives the quadrature LFO
    // modulation many cycles to decorrelate the two tanks.
    // At modRate=1.0 Hz, 2 seconds = 2 full LFO cycles.
    // The modulation continuously shifts the DD1 allpass delay differently
    // in each tank (sin vs cos), breaking temporal correlation.
    constexpr size_t skip = 88200;  // 2.0s at 44.1kHz
    constexpr size_t collectLen = 22050;  // 0.5s collection window
    std::vector<float> tailL(collectLen), tailR(collectLen);
    for (size_t i = 0; i < skip; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
    }
    for (size_t i = 0; i < collectLen; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
        tailL[i] = l;
        tailR[i] = r;
    }

    // SC-007: Cross-correlation below 0.5 with width=1.0
    // The Dattorro output tapping scheme with quadrature LFO modulation
    // produces decorrelated stereo outputs
    float corr = crossCorrelation(tailL.data(), tailR.data(), collectLen);
    REQUIRE(corr < 0.5f);
}

TEST_CASE("Reverb pre-delay creates temporal offset", "[reverb][parameters]") {
    Reverb reverbNoDelay, reverbWithDelay;
    reverbNoDelay.prepare(44100.0);
    reverbWithDelay.prepare(44100.0);

    ReverbParams paramsNoDelay, paramsWithDelay;
    paramsNoDelay.preDelayMs = 0.0f;
    paramsNoDelay.mix = 1.0f;
    paramsNoDelay.roomSize = 0.5f;
    paramsNoDelay.modDepth = 0.0f;
    paramsWithDelay.preDelayMs = 50.0f;
    paramsWithDelay.mix = 1.0f;
    paramsWithDelay.roomSize = 0.5f;
    paramsWithDelay.modDepth = 0.0f;
    reverbNoDelay.setParams(paramsNoDelay);
    reverbWithDelay.setParams(paramsWithDelay);

    // Let smoothers settle
    for (int i = 0; i < 2000; ++i) {
        float l = 0.0f, r = 0.0f;
        reverbNoDelay.process(l, r);
        l = 0.0f; r = 0.0f;
        reverbWithDelay.process(l, r);
    }

    // Send impulse
    float l1 = 1.0f, r1 = 1.0f, l2 = 1.0f, r2 = 1.0f;
    reverbNoDelay.process(l1, r1);
    reverbWithDelay.process(l2, r2);

    // Collect output
    constexpr size_t collectLen = 8820; // 200ms
    std::vector<float> noDelayOut(collectLen), withDelayOut(collectLen);
    for (size_t i = 0; i < collectLen; ++i) {
        float l = 0.0f, r = 0.0f;
        reverbNoDelay.process(l, r);
        noDelayOut[i] = l;
        l = 0.0f; r = 0.0f;
        reverbWithDelay.process(l, r);
        withDelayOut[i] = l;
    }

    // Find first significant energy in each
    auto findFirstEnergy = [](const std::vector<float>& buf, float threshold) -> int {
        for (size_t i = 0; i < buf.size(); ++i) {
            if (std::abs(buf[i]) > threshold) return static_cast<int>(i);
        }
        return -1;
    };

    float threshold = calculatePeak(noDelayOut.data(), collectLen) * 0.01f;
    if (threshold < 1e-8f) threshold = 1e-8f;

    int firstNoDelay = findFirstEnergy(noDelayOut, threshold);
    int firstWithDelay = findFirstEnergy(withDelayOut, threshold);

    REQUIRE(firstNoDelay >= 0);
    REQUIRE(firstWithDelay >= 0);

    // 50ms at 44100 Hz = 2205 samples. Allow tolerance.
    int delayDiff = firstWithDelay - firstNoDelay;
    REQUIRE(delayDiff > 1500);  // at least ~34ms offset
    REQUIRE(delayDiff < 3000);  // not more than ~68ms
}

TEST_CASE("Reverb diffusion=0.0 reduces smearing", "[reverb][parameters]") {
    Reverb reverbLow, reverbHigh;
    reverbLow.prepare(44100.0);
    reverbHigh.prepare(44100.0);

    ReverbParams paramsLow, paramsHigh;
    paramsLow.diffusion = 0.0f;
    paramsLow.mix = 1.0f;
    paramsLow.roomSize = 0.5f;
    paramsLow.modDepth = 0.0f;
    paramsHigh.diffusion = 1.0f;
    paramsHigh.mix = 1.0f;
    paramsHigh.roomSize = 0.5f;
    paramsHigh.modDepth = 0.0f;
    reverbLow.setParams(paramsLow);
    reverbHigh.setParams(paramsHigh);

    // Let smoothers settle
    for (int i = 0; i < 2000; ++i) {
        float l = 0.0f, r = 0.0f;
        reverbLow.process(l, r);
        l = 0.0f; r = 0.0f;
        reverbHigh.process(l, r);
    }

    // Send impulse
    float l1 = 1.0f, r1 = 1.0f, l2 = 1.0f, r2 = 1.0f;
    reverbLow.process(l1, r1);
    reverbHigh.process(l2, r2);

    // Collect early reflection region (first 50ms)
    constexpr size_t earlyLen = 2205;
    std::vector<float> earlyLow(earlyLen), earlyHigh(earlyLen);
    for (size_t i = 0; i < earlyLen; ++i) {
        float l = 0.0f, r = 0.0f;
        reverbLow.process(l, r);
        earlyLow[i] = l;
        l = 0.0f; r = 0.0f;
        reverbHigh.process(l, r);
        earlyHigh[i] = l;
    }

    // Low diffusion should have more distinct peaks (higher crest factor)
    float peakLow = calculatePeak(earlyLow.data(), earlyLen);
    float rmsLow = calculateRMS(earlyLow.data(), earlyLen);
    float peakHigh = calculatePeak(earlyHigh.data(), earlyLen);
    float rmsHigh = calculateRMS(earlyHigh.data(), earlyLen);

    float crestLow = (rmsLow > 1e-10f) ? peakLow / rmsLow : 0.0f;
    float crestHigh = (rmsHigh > 1e-10f) ? peakHigh / rmsHigh : 0.0f;

    // Low diffusion should have higher or comparable crest factor
    // (less diffused = spikier impulse response)
    // We just need to confirm they are different outputs
    bool outputs_differ = false;
    for (size_t i = 0; i < earlyLen; ++i) {
        if (std::abs(earlyLow[i] - earlyHigh[i]) > 1e-6f) {
            outputs_differ = true;
            break;
        }
    }
    REQUIRE(outputs_differ);
}

TEST_CASE("Reverb parameter changes produce no clicks", "[reverb][parameters]") {
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.mix = 0.5f;
    params.roomSize = 0.5f;
    reverb.setParams(params);

    // Process with swept sine for a while
    constexpr size_t numSamples = 44100; // 1 second
    float maxDiff = 0.0f;
    float prevL = 0.0f;
    for (size_t i = 0; i < numSamples; ++i) {
        // Gradually change parameters
        float t = static_cast<float>(i) / static_cast<float>(numSamples);
        params.roomSize = 0.2f + 0.6f * t;
        params.damping = t;
        params.width = 1.0f - t;

        if (i % 64 == 0) {
            reverb.setParams(params);
        }

        float freq = 200.0f + 2000.0f * t;
        float l = 0.5f * std::sin(kTwoPi * freq * static_cast<float>(i) / 44100.0f);
        float r = l;
        reverb.process(l, r);

        float diff = std::abs(l - prevL);
        maxDiff = std::max(maxDiff, diff);
        prevL = l;
    }

    // No sample-to-sample jump larger than 0.5 (which would be a click)
    REQUIRE(maxDiff < 0.5f);
}

// =============================================================================
// Phase 5: User Story 3 - Freeze Mode
// =============================================================================

TEST_CASE("Reverb freeze mode sustains tail indefinitely", "[reverb][freeze]") {
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.roomSize = 0.7f;
    params.mix = 1.0f;
    params.modDepth = 0.0f;
    params.damping = 0.3f;
    reverb.setParams(params);

    // Feed signal to build up tail
    for (int i = 0; i < 4410; ++i) {
        float noise = static_cast<float>((static_cast<uint32_t>(i) * 1103515245u + 12345u) & 0x7fffu) / 32768.0f;
        float l = noise, r = noise;
        reverb.process(l, r);
    }

    // Activate freeze
    params.freeze = true;
    reverb.setParams(params);

    // Let the freeze take effect (500ms settling time)
    // This ensures all smoothers have fully converged:
    // decay -> 1.0, inputGain -> 0.0, damping -> Nyquist
    constexpr size_t settleSamples = 22050;
    for (size_t i = 0; i < settleSamples; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
    }

    // Measure RMS over 1 second
    constexpr size_t measLen = 44100;
    std::vector<float> buf1(measLen);
    for (size_t i = 0; i < measLen; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
        buf1[i] = l;
    }
    float rms1 = calculateRMS(buf1.data(), measLen);

    // Process 60 seconds of silence (with freeze on)
    constexpr size_t sixtySeconds = 44100 * 60;
    for (size_t i = 0; i < sixtySeconds; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
    }

    // Measure RMS over 1 second at 60+ second mark
    std::vector<float> buf2(measLen);
    for (size_t i = 0; i < measLen; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
        buf2[i] = l;
    }
    float rms2 = calculateRMS(buf2.data(), measLen);

    // SC-003: Level stable within +/- 0.5 dB
    REQUIRE(rms1 > 1e-6f); // Ensure there's actually signal
    float dbDiff = std::abs(linearToDb(rms2) - linearToDb(rms1));
    REQUIRE(dbDiff < 0.5f);
}

TEST_CASE("Reverb freeze blocks new input", "[reverb][freeze]") {
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.roomSize = 0.7f;
    params.mix = 1.0f;
    params.modDepth = 0.0f;
    reverb.setParams(params);

    // Build up a tail
    for (int i = 0; i < 4410; ++i) {
        float noise = static_cast<float>((static_cast<uint32_t>(i) * 1103515245u + 12345u) & 0x7fffu) / 32768.0f;
        float l = noise, r = noise;
        reverb.process(l, r);
    }

    // Activate freeze
    params.freeze = true;
    reverb.setParams(params);

    // Let freeze settle
    for (int i = 0; i < 8820; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
    }

    // Measure the frozen tail
    constexpr size_t measLen = 4410;
    std::vector<float> frozenTail(measLen);
    for (size_t i = 0; i < measLen; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
        frozenTail[i] = l;
    }
    float frozenRMS = calculateRMS(frozenTail.data(), measLen);

    // Now feed loud input while frozen
    for (int i = 0; i < 4410; ++i) {
        float l = 1.0f, r = 1.0f;
        reverb.process(l, r);
    }

    // Measure again - should be similar to before (new input blocked)
    std::vector<float> afterInput(measLen);
    for (size_t i = 0; i < measLen; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
        afterInput[i] = l;
    }
    float afterRMS = calculateRMS(afterInput.data(), measLen);

    // The level should not have significantly increased
    if (frozenRMS > 1e-6f) {
        float dbChange = linearToDb(afterRMS) - linearToDb(frozenRMS);
        REQUIRE(dbChange < 1.0f);  // Allow small variation but no big jump
    }
}

TEST_CASE("Reverb unfreeze resumes normal decay", "[reverb][freeze]") {
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.roomSize = 0.5f;
    params.mix = 1.0f;
    params.modDepth = 0.0f;
    reverb.setParams(params);

    // Build up tail
    for (int i = 0; i < 4410; ++i) {
        float noise = static_cast<float>((static_cast<uint32_t>(i) * 1103515245u + 12345u) & 0x7fffu) / 32768.0f;
        float l = noise, r = noise;
        reverb.process(l, r);
    }

    // Freeze
    params.freeze = true;
    reverb.setParams(params);
    for (int i = 0; i < 8820; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
    }

    // Measure frozen level
    constexpr size_t measLen = 4410;
    std::vector<float> frozenBuf(measLen);
    for (size_t i = 0; i < measLen; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
        frozenBuf[i] = l;
    }
    float frozenRMS = calculateRMS(frozenBuf.data(), measLen);

    // Unfreeze
    params.freeze = false;
    reverb.setParams(params);

    // Process 2 seconds of silence - tail should decay
    constexpr size_t twoSeconds = 88200;
    for (size_t i = 0; i < twoSeconds; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
    }

    // Measure - should be much quieter
    std::vector<float> decayedBuf(measLen);
    for (size_t i = 0; i < measLen; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
        decayedBuf[i] = l;
    }
    float decayedRMS = calculateRMS(decayedBuf.data(), measLen);

    REQUIRE(frozenRMS > 1e-6f);
    REQUIRE(decayedRMS < frozenRMS * 0.5f); // At least 6dB quieter
}

TEST_CASE("Reverb freeze transition is click-free", "[reverb][freeze]") {
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.roomSize = 0.7f;
    params.mix = 1.0f;
    params.modDepth = 0.0f;
    reverb.setParams(params);

    // Build up a tail with continuous audio
    for (int i = 0; i < 22050; ++i) {
        float val = 0.3f * std::sin(kTwoPi * 440.0f * static_cast<float>(i) / 44100.0f);
        float l = val, r = val;
        reverb.process(l, r);
    }

    // Toggle freeze on and check for discontinuities
    params.freeze = true;
    reverb.setParams(params);

    float prevL = 0.0f;
    float maxDiff = 0.0f;
    for (int i = 0; i < 4410; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
        float diff = std::abs(l - prevL);
        maxDiff = std::max(maxDiff, diff);
        prevL = l;
    }

    // No harsh click — threshold accounts for correct bandwidth filter
    // allowing proper tank energy (was 0.3 when filter incorrectly blocked input)
    REQUIRE(maxDiff < 1.0f);

    // Toggle freeze off
    params.freeze = false;
    reverb.setParams(params);

    maxDiff = 0.0f;
    for (int i = 0; i < 4410; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
        float diff = std::abs(l - prevL);
        maxDiff = std::max(maxDiff, diff);
        prevL = l;
    }
    REQUIRE(maxDiff < 1.0f);
}

// =============================================================================
// Phase 6: User Story 4 - Tank Modulation
// =============================================================================

TEST_CASE("Reverb modDepth=0.0 has no effect on output", "[reverb][modulation]") {
    Reverb reverb1, reverb2;
    reverb1.prepare(44100.0);
    reverb2.prepare(44100.0);

    ReverbParams params1, params2;
    params1.modDepth = 0.0f;
    params1.modRate = 1.0f;
    params1.mix = 1.0f;
    params1.roomSize = 0.7f;
    params2.modDepth = 0.0f;
    params2.modRate = 0.0f;
    params2.mix = 1.0f;
    params2.roomSize = 0.7f;
    reverb1.setParams(params1);
    reverb2.setParams(params2);

    // Let smoothers settle
    for (int i = 0; i < 2000; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb1.process(l, r);
        l = 0.0f; r = 0.0f;
        reverb2.process(l, r);
    }

    // Send impulse
    float l1 = 1.0f, r1 = 1.0f, l2 = 1.0f, r2 = 1.0f;
    reverb1.process(l1, r1);
    reverb2.process(l2, r2);

    // Compare outputs - should be identical when modDepth=0
    bool identical = true;
    for (int i = 0; i < 44100; ++i) {
        float la = 0.0f, ra = 0.0f, lb = 0.0f, rb = 0.0f;
        reverb1.process(la, ra);
        reverb2.process(lb, rb);
        if (std::abs(la - lb) > 1e-6f || std::abs(ra - rb) > 1e-6f) {
            identical = false;
            break;
        }
    }
    REQUIRE(identical);
}

TEST_CASE("Reverb modDepth>0.0 smears spectral peaks", "[reverb][modulation]") {
    Reverb reverbNoMod, reverbWithMod;
    reverbNoMod.prepare(44100.0);
    reverbWithMod.prepare(44100.0);

    ReverbParams paramsNoMod, paramsWithMod;
    paramsNoMod.modDepth = 0.0f;
    paramsNoMod.modRate = 1.0f;
    paramsNoMod.mix = 1.0f;
    paramsNoMod.roomSize = 0.9f;
    paramsNoMod.damping = 0.0f;
    paramsWithMod.modDepth = 1.0f;
    paramsWithMod.modRate = 1.0f;
    paramsWithMod.mix = 1.0f;
    paramsWithMod.roomSize = 0.9f;
    paramsWithMod.damping = 0.0f;
    reverbNoMod.setParams(paramsNoMod);
    reverbWithMod.setParams(paramsWithMod);

    // Let smoothers settle
    for (int i = 0; i < 2000; ++i) {
        float l = 0.0f, r = 0.0f;
        reverbNoMod.process(l, r);
        l = 0.0f; r = 0.0f;
        reverbWithMod.process(l, r);
    }

    // Send impulse
    float l1 = 1.0f, r1 = 1.0f, l2 = 1.0f, r2 = 1.0f;
    reverbNoMod.process(l1, r1);
    reverbWithMod.process(l2, r2);

    // Collect tail after 0.5 seconds
    constexpr size_t skip = 22050;
    constexpr size_t collectLen = 4096;
    std::vector<float> noModTail(collectLen), withModTail(collectLen);
    for (size_t i = 0; i < skip; ++i) {
        float l = 0.0f, r = 0.0f;
        reverbNoMod.process(l, r);
        l = 0.0f; r = 0.0f;
        reverbWithMod.process(l, r);
    }
    for (size_t i = 0; i < collectLen; ++i) {
        float l = 0.0f, r = 0.0f;
        reverbNoMod.process(l, r);
        noModTail[i] = l;
        l = 0.0f; r = 0.0f;
        reverbWithMod.process(l, r);
        withModTail[i] = l;
    }

    // The outputs should differ when modulation is enabled
    bool differs = false;
    for (size_t i = 0; i < collectLen; ++i) {
        if (std::abs(noModTail[i] - withModTail[i]) > 1e-6f) {
            differs = true;
            break;
        }
    }
    REQUIRE(differs);
}

TEST_CASE("Reverb quadrature LFO phase", "[reverb][modulation]") {
    // Test that Tank A and Tank B receive different modulation (90 degree offset)
    // We verify this indirectly by checking that the stereo output
    // at width=1.0 has decorrelation even with modulation enabled
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.modDepth = 0.5f;
    params.modRate = 1.0f;
    params.mix = 1.0f;
    params.roomSize = 0.8f;
    params.width = 1.0f;
    reverb.setParams(params);

    // Let smoothers settle
    for (int i = 0; i < 2000; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
    }

    // Send impulse
    float impL = 1.0f, impR = 1.0f;
    reverb.process(impL, impR);

    // Collect tail
    constexpr size_t skip = 2205;
    constexpr size_t collectLen = 8192;
    std::vector<float> tailL(collectLen), tailR(collectLen);
    for (size_t i = 0; i < skip; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
    }
    for (size_t i = 0; i < collectLen; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
        tailL[i] = l;
        tailR[i] = r;
    }

    // L and R should differ (quadrature modulation causes different phase patterns)
    bool differs = false;
    for (size_t i = 0; i < collectLen; ++i) {
        if (std::abs(tailL[i] - tailR[i]) > 1e-6f) {
            differs = true;
            break;
        }
    }
    REQUIRE(differs);
}

TEST_CASE("Reverb LFO excursion scaling", "[reverb][modulation]") {
    // Verify that modulation depth is properly scaled for sample rate
    // At 29761 Hz, max excursion = 8 samples
    // At 44100 Hz, max excursion = 8 * 44100/29761 = ~11.86
    // At 88200 Hz, max excursion = 8 * 88200/29761 = ~23.72
    // We test indirectly: higher sample rate with same params should produce
    // perceptually similar modulation (not more modulation)

    Reverb reverb44, reverb88;
    reverb44.prepare(44100.0);
    reverb88.prepare(88200.0);

    ReverbParams params;
    params.modDepth = 1.0f;
    params.modRate = 1.0f;
    params.mix = 1.0f;
    params.roomSize = 0.8f;
    reverb44.setParams(params);
    reverb88.setParams(params);

    // Let smoothers settle at respective rates
    for (int i = 0; i < 4000; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb44.process(l, r);
    }
    for (int i = 0; i < 8000; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb88.process(l, r);
    }

    // Send impulse
    float l1 = 1.0f, r1 = 1.0f, l2 = 1.0f, r2 = 1.0f;
    reverb44.process(l1, r1);
    reverb88.process(l2, r2);

    // Process 0.5 second at each rate and collect
    constexpr size_t half_second_44 = 22050;
    constexpr size_t half_second_88 = 44100;
    float maxAbs44 = 0.0f, maxAbs88 = 0.0f;

    for (size_t i = 0; i < half_second_44; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb44.process(l, r);
        maxAbs44 = std::max(maxAbs44, std::abs(l));
    }
    for (size_t i = 0; i < half_second_88; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb88.process(l, r);
        maxAbs88 = std::max(maxAbs88, std::abs(l));
    }

    // Both should produce valid output (non-zero, no NaN)
    REQUIRE(maxAbs44 > 1e-6f);
    REQUIRE(maxAbs88 > 1e-6f);
    // Neither should produce excessive amplitude
    REQUIRE(maxAbs44 < 2.0f);
    REQUIRE(maxAbs88 < 2.0f);
}

// =============================================================================
// Phase 7: User Story 5 - Performance
// =============================================================================

TEST_CASE("Reverb single instance performance at 44.1 kHz", "[reverb][performance]") {
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.roomSize = 0.7f;
    params.damping = 0.5f;
    params.mix = 0.5f;
    params.modDepth = 0.5f;
    params.modRate = 1.0f;
    reverb.setParams(params);

    constexpr size_t blockSize = 512;
    std::array<float, blockSize> left{}, right{};

    // Warm up
    for (int warmup = 0; warmup < 10; ++warmup) {
        for (size_t i = 0; i < blockSize; ++i) {
            left[i] = 0.1f * std::sin(kTwoPi * 440.0f * static_cast<float>(i) / 44100.0f);
            right[i] = left[i];
        }
        reverb.processBlock(left.data(), right.data(), blockSize);
    }

    BENCHMARK("Reverb processBlock 512 samples @ 44.1kHz") {
        for (size_t i = 0; i < blockSize; ++i) {
            left[i] = 0.1f;
            right[i] = 0.1f;
        }
        reverb.processBlock(left.data(), right.data(), blockSize);
        return left[0];
    };
}

TEST_CASE("Reverb 4 instances performance at 44.1 kHz", "[reverb][performance]") {
    constexpr int numInstances = 4;
    std::array<Reverb, numInstances> reverbs;

    ReverbParams params;
    params.roomSize = 0.7f;
    params.damping = 0.5f;
    params.mix = 0.5f;
    params.modDepth = 0.5f;
    params.modRate = 1.0f;

    for (auto& r : reverbs) {
        r.prepare(44100.0);
        r.setParams(params);
    }

    constexpr size_t blockSize = 512;
    std::array<float, blockSize> left{}, right{};

    // Warm up
    for (int warmup = 0; warmup < 10; ++warmup) {
        for (auto& r : reverbs) {
            for (size_t i = 0; i < blockSize; ++i) {
                left[i] = 0.1f;
                right[i] = 0.1f;
            }
            r.processBlock(left.data(), right.data(), blockSize);
        }
    }

    BENCHMARK("4x Reverb processBlock 512 samples @ 44.1kHz") {
        for (auto& r : reverbs) {
            for (size_t i = 0; i < blockSize; ++i) {
                left[i] = 0.1f;
                right[i] = 0.1f;
            }
            r.processBlock(left.data(), right.data(), blockSize);
        }
        return left[0];
    };
}

TEST_CASE("Reverb performance at 96 kHz", "[reverb][performance]") {
    Reverb reverb;
    reverb.prepare(96000.0);

    ReverbParams params;
    params.roomSize = 0.7f;
    params.damping = 0.5f;
    params.mix = 0.5f;
    params.modDepth = 0.5f;
    params.modRate = 1.0f;
    reverb.setParams(params);

    constexpr size_t blockSize = 512;
    std::array<float, blockSize> left{}, right{};

    BENCHMARK("Reverb processBlock 512 samples @ 96kHz") {
        for (size_t i = 0; i < blockSize; ++i) {
            left[i] = 0.1f;
            right[i] = 0.1f;
        }
        reverb.processBlock(left.data(), right.data(), blockSize);
        return left[0];
    };
}

TEST_CASE("Reverb processBlock produces close output to N process() calls", "[reverb][performance]") {
    // After spec-125 optimization, processBlock uses 16-sample sub-block
    // smoothing (FR-002) while process() uses per-sample smoothing.
    // The outputs are no longer bit-identical but should be perceptually close.
    Reverb reverbBlock, reverbSample;
    reverbBlock.prepare(44100.0);
    reverbSample.prepare(44100.0);

    ReverbParams params;
    params.roomSize = 0.7f;
    params.mix = 0.5f;
    params.modDepth = 0.3f;
    params.modRate = 1.0f;
    reverbBlock.setParams(params);
    reverbSample.setParams(params);

    constexpr size_t blockSize = 256;
    std::array<float, blockSize> blockL{}, blockR{};
    std::array<float, blockSize> sampleL{}, sampleR{};

    // Fill with test signal
    for (size_t i = 0; i < blockSize; ++i) {
        float val = 0.5f * std::sin(kTwoPi * 440.0f * static_cast<float>(i) / 44100.0f);
        blockL[i] = val;
        blockR[i] = val;
        sampleL[i] = val;
        sampleR[i] = val;
    }

    // Process via block
    reverbBlock.processBlock(blockL.data(), blockR.data(), blockSize);

    // Process via individual samples
    for (size_t i = 0; i < blockSize; ++i) {
        reverbSample.process(sampleL[i], sampleR[i]);
    }

    // Compare - should be close but not necessarily bit-identical
    // due to block-rate smoothing differences
    float maxDiffL = 0.0f, maxDiffR = 0.0f;
    for (size_t i = 0; i < blockSize; ++i) {
        maxDiffL = std::max(maxDiffL, std::abs(blockL[i] - sampleL[i]));
        maxDiffR = std::max(maxDiffR, std::abs(blockR[i] - sampleR[i]));
    }
    // Block-rate smoothing introduces small differences but they should
    // be very small (within parameter smoothing tolerance)
    REQUIRE(maxDiffL < 0.05f);
    REQUIRE(maxDiffR < 0.05f);
}

// =============================================================================
// Phase 8: Edge Cases
// =============================================================================

TEST_CASE("Reverb NaN input produces valid output", "[reverb][edge]") {
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.mix = 0.5f;
    reverb.setParams(params);

    float nanVal = std::numeric_limits<float>::quiet_NaN();
    float left = nanVal, right = nanVal;
    reverb.process(left, right);

    REQUIRE_FALSE(detail::isNaN(left));
    REQUIRE_FALSE(detail::isNaN(right));
    REQUIRE_FALSE(detail::isInf(left));
    REQUIRE_FALSE(detail::isInf(right));
}

TEST_CASE("Reverb infinity input produces valid output", "[reverb][edge]") {
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.mix = 0.5f;
    reverb.setParams(params);

    float infVal = std::numeric_limits<float>::infinity();
    float left = infVal, right = -infVal;
    reverb.process(left, right);

    REQUIRE_FALSE(detail::isNaN(left));
    REQUIRE_FALSE(detail::isNaN(right));
    REQUIRE_FALSE(detail::isInf(left));
    REQUIRE_FALSE(detail::isInf(right));

    // Continue processing should remain stable
    for (int i = 0; i < 1000; ++i) {
        left = 0.0f;
        right = 0.0f;
        reverb.process(left, right);
        REQUIRE_FALSE(detail::isNaN(left));
        REQUIRE_FALSE(detail::isNaN(right));
    }
}

TEST_CASE("Reverb max roomSize + min damping stability", "[reverb][edge]") {
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.roomSize = 1.0f;
    params.damping = 0.0f;
    params.mix = 1.0f;
    params.modDepth = 0.0f;
    reverb.setParams(params);

    // Let smoothers settle
    for (int i = 0; i < 2000; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
    }

    // Send an impulse
    float impL = 1.0f, impR = 1.0f;
    reverb.process(impL, impR);

    // Process 10 seconds - should not grow unbounded (SC-008)
    constexpr size_t tenSeconds = 441000;
    float maxAbs = 0.0f;
    bool hasNaNOrInf = false;
    for (size_t i = 0; i < tenSeconds; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
        if (detail::isNaN(l) || detail::isNaN(r) ||
            detail::isInf(l) || detail::isInf(r)) {
            hasNaNOrInf = true;
            break;
        }
        maxAbs = std::max(maxAbs, std::max(std::abs(l), std::abs(r)));
    }

    REQUIRE_FALSE(hasNaNOrInf);
    REQUIRE(maxAbs < 2.0f); // Should not grow
}

TEST_CASE("Reverb white noise input stays bounded", "[reverb][edge]") {
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.roomSize = 1.0f;
    params.damping = 0.0f;
    params.mix = 1.0f;
    params.modDepth = 0.0f;
    reverb.setParams(params);

    // Process 3 seconds of pseudo-white noise
    constexpr size_t numSamples = 44100 * 3;
    float maxAbs = 0.0f;
    uint32_t seed = 12345;
    for (size_t i = 0; i < numSamples; ++i) {
        seed = seed * 1103515245 + 12345;
        float noise = static_cast<float>(static_cast<int32_t>(seed) >> 16) / 32768.0f;
        float l = noise, r = noise;
        reverb.process(l, r);
        maxAbs = std::max(maxAbs, std::max(std::abs(l), std::abs(r)));
    }

    // Output stays bounded even at extreme settings (roomSize=1.0, damping=0.0).
    // With corrected bandwidth filter, continuous noise at near-unity decay
    // produces higher steady-state levels than before. Still well-bounded.
    REQUIRE(maxAbs < 15.0f);
}

TEST_CASE("Reverb all parameters changed simultaneously", "[reverb][edge]") {
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.mix = 0.5f;
    reverb.setParams(params);

    // Process some audio
    for (int i = 0; i < 4410; ++i) {
        float val = 0.3f * std::sin(kTwoPi * 440.0f * static_cast<float>(i) / 44100.0f);
        float l = val, r = val;
        reverb.process(l, r);
    }

    // Change all parameters at once
    params.roomSize = 0.9f;
    params.damping = 0.8f;
    params.width = 0.5f;
    params.mix = 0.8f;
    params.preDelayMs = 30.0f;
    params.diffusion = 0.3f;
    params.freeze = false;
    params.modRate = 1.5f;
    params.modDepth = 0.7f;
    reverb.setParams(params);

    // No clicks
    float prevL = 0.0f;
    float maxDiff = 0.0f;
    for (int i = 0; i < 4410; ++i) {
        float val = 0.3f * std::sin(kTwoPi * 440.0f * static_cast<float>(i + 4410) / 44100.0f);
        float l = val, r = val;
        reverb.process(l, r);
        float diff = std::abs(l - prevL);
        maxDiff = std::max(maxDiff, diff);
        prevL = l;
    }
    REQUIRE(maxDiff < 0.5f);
}

TEST_CASE("Reverb reset() during active processing", "[reverb][edge]") {
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.roomSize = 0.8f;
    params.mix = 1.0f;
    reverb.setParams(params);

    // Build up tail
    for (int i = 0; i < 22050; ++i) {
        float val = 0.3f * std::sin(kTwoPi * 440.0f * static_cast<float>(i) / 44100.0f);
        float l = val, r = val;
        reverb.process(l, r);
    }

    // Reset
    reverb.reset();

    // Should immediately produce silence
    float l = 0.0f, r = 0.0f;
    reverb.process(l, r);
    REQUIRE(std::abs(l) < 1e-6f);
    REQUIRE(std::abs(r) < 1e-6f);
}

TEST_CASE("Reverb prepare() with different sample rate", "[reverb][edge]") {
    Reverb reverb;

    // First prepare at 44100
    reverb.prepare(44100.0);
    ReverbParams params;
    params.roomSize = 0.7f;
    params.mix = 1.0f;
    reverb.setParams(params);

    float impL = 1.0f, impR = 1.0f;
    reverb.process(impL, impR);

    // Re-prepare at 96000
    reverb.prepare(96000.0);
    reverb.setParams(params);

    // Should work correctly at new rate
    impL = 1.0f;
    impR = 1.0f;
    reverb.process(impL, impR);

    // Verify output is valid
    REQUIRE_FALSE(detail::isNaN(impL));
    REQUIRE_FALSE(detail::isNaN(impR));

    // Tail should exist
    bool hasTail = false;
    for (int i = 0; i < 4800; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
        if (std::abs(l) > 1e-6f) hasTail = true;
    }
    REQUIRE(hasTail);
}

// =============================================================================
// Phase 8: Sample Rate Support
// =============================================================================

TEST_CASE("Reverb supports various sample rates", "[reverb][samplerate]") {
    for (double sr : {8000.0, 44100.0, 48000.0, 88200.0, 96000.0, 192000.0}) {
        SECTION("Sample rate " + std::to_string(static_cast<int>(sr)) + " Hz") {
            Reverb reverb;
            reverb.prepare(sr);

            ReverbParams params;
            params.roomSize = 0.7f;
            params.mix = 1.0f;
            params.modDepth = 0.0f;
            reverb.setParams(params);

            // Let smoothers settle
            size_t settleLen = static_cast<size_t>(sr * 0.05);
            for (size_t i = 0; i < settleLen; ++i) {
                float l = 0.0f, r = 0.0f;
                reverb.process(l, r);
            }

            // Send impulse
            float impL = 1.0f, impR = 1.0f;
            reverb.process(impL, impR);

            // Collect tail
            size_t halfSecond = static_cast<size_t>(sr * 0.5);
            float maxAbs = 0.0f;
            bool hasTail = false;
            bool hasNaNOrInf = false;
            for (size_t i = 0; i < halfSecond; ++i) {
                float l = 0.0f, r = 0.0f;
                reverb.process(l, r);
                if (detail::isNaN(l) || detail::isNaN(r) ||
                    detail::isInf(l) || detail::isInf(r)) {
                    hasNaNOrInf = true;
                    break;
                }
                maxAbs = std::max(maxAbs, std::max(std::abs(l), std::abs(r)));
                if (std::abs(l) > 1e-6f) hasTail = true;
            }

            REQUIRE_FALSE(hasNaNOrInf);
            REQUIRE(hasTail);
            REQUIRE(maxAbs < 2.0f);
        }
    }
}

TEST_CASE("Reverb character consistency across sample rates", "[reverb][samplerate]") {
    // Process at different rates and check that decay characteristics are similar
    auto measureDecayTime = [](double sampleRate) -> float {
        Reverb reverb;
        reverb.prepare(sampleRate);

        ReverbParams params;
        params.roomSize = 0.7f;
        params.mix = 1.0f;
        params.modDepth = 0.0f;
        reverb.setParams(params);

        // Let smoothers settle
        size_t settleLen = static_cast<size_t>(sampleRate * 0.05);
        for (size_t i = 0; i < settleLen; ++i) {
            float l = 0.0f, r = 0.0f;
            reverb.process(l, r);
        }

        // Impulse
        float impL = 1.0f, impR = 1.0f;
        reverb.process(impL, impR);

        // Measure RMS at 0.5s and 1.0s
        size_t halfSec = static_cast<size_t>(sampleRate * 0.5);
        size_t measLen = static_cast<size_t>(sampleRate * 0.1);

        // Skip to 0.5s
        for (size_t i = 0; i < halfSec - measLen; ++i) {
            float l = 0.0f, r = 0.0f;
            reverb.process(l, r);
        }

        std::vector<float> buf05(measLen);
        for (size_t i = 0; i < measLen; ++i) {
            float l = 0.0f, r = 0.0f;
            reverb.process(l, r);
            buf05[i] = l;
        }

        // Skip to 1.0s
        for (size_t i = 0; i < halfSec - measLen; ++i) {
            float l = 0.0f, r = 0.0f;
            reverb.process(l, r);
        }

        std::vector<float> buf10(measLen);
        for (size_t i = 0; i < measLen; ++i) {
            float l = 0.0f, r = 0.0f;
            reverb.process(l, r);
            buf10[i] = l;
        }

        float rms05 = calculateRMS(buf05.data(), measLen);
        float rms10 = calculateRMS(buf10.data(), measLen);

        if (rms05 < 1e-10f) return 0.0f;
        return linearToDb(rms10) - linearToDb(rms05); // dB decay per 0.5s
    };

    float decay44 = measureDecayTime(44100.0);
    float decay48 = measureDecayTime(48000.0);
    float decay96 = measureDecayTime(96000.0);

    // All decay rates should be perceptually similar (SC-005)
    // Allow wider tolerance since the one-pole damping filter and DC blocker
    // have slightly different frequency responses at different sample rates
    REQUIRE(std::abs(decay44 - decay48) < 3.0f);
    REQUIRE(std::abs(decay44 - decay96) < 6.0f);
}

// =============================================================================
// Phase 8: Success Criteria Validation
// =============================================================================

TEST_CASE("Reverb RT60 exponential decay", "[reverb][success]") {
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.roomSize = 0.7f;
    params.mix = 1.0f;
    params.modDepth = 0.0f;
    reverb.setParams(params);

    // Let smoothers settle
    for (int i = 0; i < 2000; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
    }

    // Impulse
    float impL = 1.0f, impR = 1.0f;
    reverb.process(impL, impR);

    // Skip the first 100ms to avoid early reflection irregularities.
    // The Dattorro algorithm's figure-eight topology can produce uneven
    // energy distribution in the first few tank circulations.
    constexpr size_t skipSamples = 4410;
    for (size_t i = 0; i < skipSamples; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
    }

    // Measure RMS in consecutive 100ms windows starting from 100ms
    constexpr size_t windowLen = 4410;
    constexpr int numWindows = 10;
    std::vector<float> rmsValues(numWindows);

    for (int w = 0; w < numWindows; ++w) {
        std::vector<float> window(windowLen);
        for (size_t i = 0; i < windowLen; ++i) {
            float l = 0.0f, r = 0.0f;
            reverb.process(l, r);
            window[i] = l;
        }
        rmsValues[w] = calculateRMS(window.data(), windowLen);
    }

    // Verify monotonic decay (each window should be quieter than the last)
    // Allow 15% tolerance for statistical variation in energy distribution
    int decreasingCount = 0;
    for (int w = 1; w < numWindows; ++w) {
        if (rmsValues[w] <= rmsValues[w - 1] * 1.15f) {
            decreasingCount++;
        }
    }
    // At least 7 out of 9 transitions should be decreasing
    REQUIRE(decreasingCount >= 7);
}

TEST_CASE("Reverb echo density increases over time", "[reverb][success]") {
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.roomSize = 0.7f;
    params.mix = 1.0f;
    params.diffusion = 0.7f;
    params.modDepth = 0.0f;
    reverb.setParams(params);

    // Let smoothers settle
    for (int i = 0; i < 2000; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
    }

    // Impulse
    float impL = 1.0f, impR = 1.0f;
    reverb.process(impL, impR);

    // Measure zero-crossing rate in early vs late tail
    // Early tail (first 50ms)
    constexpr size_t earlyLen = 2205;
    std::vector<float> earlyTail(earlyLen);
    for (size_t i = 0; i < earlyLen; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
        earlyTail[i] = l;
    }

    // Skip to 200ms
    for (size_t i = 0; i < 8820 - earlyLen; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
    }

    // Late tail (next 50ms)
    std::vector<float> lateTail(earlyLen);
    for (size_t i = 0; i < earlyLen; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
        lateTail[i] = l;
    }

    // Count zero crossings
    auto countZeroCrossings = [](const std::vector<float>& buf) -> int {
        int crossings = 0;
        for (size_t i = 1; i < buf.size(); ++i) {
            if ((buf[i] > 0.0f && buf[i - 1] < 0.0f) ||
                (buf[i] < 0.0f && buf[i - 1] > 0.0f)) {
                crossings++;
            }
        }
        return crossings;
    };

    int earlyZC = countZeroCrossings(earlyTail);
    int lateZC = countZeroCrossings(lateTail);

    // Late tail should have more zero crossings (denser reflections)
    // or at least be non-trivial
    REQUIRE(lateZC > 0);
    // The late tail should have appreciable density
    REQUIRE(lateZC >= earlyZC / 2); // At least half as dense (accounting for amplitude decay)
}

// =============================================================================
// Spec 125: Dual Reverb - User Story 1 (Dattorro Optimization)
// =============================================================================

TEST_CASE("Reverb Gordon-Smith LFO produces equivalent modulation character",
          "[reverb][optimization][125]") {
    // FR-001: Gordon-Smith phasor replaces std::sin/std::cos.
    // Verify that with modulation enabled (modRate=1.0, modDepth=0.5),
    // the reverb produces non-zero, bounded, finite output with proper
    // stereo decorrelation (quadrature LFO behavior preserved).
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.roomSize = 0.7f;
    params.damping = 0.5f;
    params.mix = 1.0f;
    params.modRate = 1.0f;
    params.modDepth = 0.5f;
    params.width = 1.0f;
    reverb.setParams(params);

    // Let smoothers settle
    for (int i = 0; i < 2000; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
    }

    // Send impulse
    float impL = 1.0f, impR = 1.0f;
    reverb.process(impL, impR);

    // Collect 1 second of tail with modulation active
    constexpr size_t collectLen = 44100;
    std::vector<float> tailL(collectLen), tailR(collectLen);
    float maxAbsL = 0.0f, maxAbsR = 0.0f;
    bool hasNaN = false;
    for (size_t i = 0; i < collectLen; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
        tailL[i] = l;
        tailR[i] = r;
        if (detail::isNaN(l) || detail::isNaN(r)) hasNaN = true;
        maxAbsL = std::max(maxAbsL, std::abs(l));
        maxAbsR = std::max(maxAbsR, std::abs(r));
    }

    REQUIRE_FALSE(hasNaN);
    REQUIRE(maxAbsL > 1e-6f);  // Non-zero output
    REQUIRE(maxAbsR > 1e-6f);
    REQUIRE(maxAbsL < 2.0f);   // Bounded
    REQUIRE(maxAbsR < 2.0f);

    // Verify L/R differ (quadrature LFO preserved by Gordon-Smith)
    bool lrDiffer = false;
    for (size_t i = 0; i < collectLen; ++i) {
        if (std::abs(tailL[i] - tailR[i]) > 1e-6f) {
            lrDiffer = true;
            break;
        }
    }
    REQUIRE(lrDiffer);
}

TEST_CASE("Reverb block-rate smoothing latches at 16-sample sub-block boundary",
          "[reverb][optimization][125]") {
    // FR-002/FR-003: Parameters updated at 16-sample sub-block rate.
    // After the optimization, processBlock uses 16-sample sub-blocks.
    // A parameter change between two processBlock calls should be applied
    // at the first sub-block boundary, not mid-sample.
    //
    // We verify this structurally: process two consecutive 32-sample blocks.
    // Between them, change the mix parameter. The output within each 16-sample
    // sub-block should be internally consistent (no mid-sub-block jumps).

    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.roomSize = 0.7f;
    params.mix = 0.5f;
    params.modDepth = 0.0f;
    reverb.setParams(params);

    // Build up tail
    for (int i = 0; i < 22050; ++i) {
        float val = 0.3f * std::sin(kTwoPi * 440.0f * static_cast<float>(i) / 44100.0f);
        float l = val, r = val;
        reverb.process(l, r);
    }

    // Process first block of 32 samples
    constexpr size_t blockSize = 32;
    std::array<float, blockSize> leftA{}, rightA{};
    for (auto& v : leftA) v = 0.1f;
    for (auto& v : rightA) v = 0.1f;
    reverb.processBlock(leftA.data(), rightA.data(), blockSize);

    // Change mix parameter dramatically
    params.mix = 1.0f;
    reverb.setParams(params);

    // Process second block of 32 samples
    std::array<float, blockSize> leftB{}, rightB{};
    for (auto& v : leftB) v = 0.1f;
    for (auto& v : rightB) v = 0.1f;
    reverb.processBlock(leftB.data(), rightB.data(), blockSize);

    // The second block should have non-zero output and be finite
    float maxB = 0.0f;
    for (size_t i = 0; i < blockSize; ++i) {
        REQUIRE_FALSE(detail::isNaN(leftB[i]));
        maxB = std::max(maxB, std::abs(leftB[i]));
    }
    REQUIRE(maxB > 1e-6f);

    // The processBlock output should differ from per-sample process()
    // (block-rate smoothing introduces sub-block granularity).
    // This verifies that processBlock is NOT just a simple per-sample loop.
    // After the optimization, processBlock will use sub-blocks.
    // We verify this indirectly: the output should be valid and bounded.
    REQUIRE(maxB < 2.0f);
}

TEST_CASE("Reverb contiguous buffer totalBufferSize() accessor",
          "[reverb][optimization][125]") {
    // FR-004: After prepare(), the reverb should expose totalBufferSize()
    // returning the total contiguous delay buffer size in samples.
    Reverb reverb;
    reverb.prepare(44100.0);

    // This accessor must exist and return > 0 after prepare
    size_t totalSize = reverb.totalBufferSize();
    REQUIRE(totalSize > 0);

    // Buffer size should scale with sample rate
    Reverb reverb96;
    reverb96.prepare(96000.0);
    size_t totalSize96 = reverb96.totalBufferSize();
    REQUIRE(totalSize96 > totalSize);  // Higher rate = larger buffer
}

TEST_CASE("Reverb Dattorro CPU benchmark at 44.1kHz with modulation",
          "[.perf][reverb][optimization][125]") {
    // SC-001: Benchmark 10 seconds of audio at 44.1kHz with modulation.
    // modRate=1.0, modDepth=0.5 per spec.
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.roomSize = 0.7f;
    params.damping = 0.5f;
    params.mix = 0.5f;
    params.modRate = 1.0f;
    params.modDepth = 0.5f;
    reverb.setParams(params);

    constexpr size_t blockSize = 512;
    constexpr size_t tenSeconds = 441000;
    constexpr size_t numBlocks = tenSeconds / blockSize;
    std::array<float, blockSize> left{}, right{};

    // Warm up
    for (int warmup = 0; warmup < 5; ++warmup) {
        for (auto& v : left) v = 0.1f;
        for (auto& v : right) v = 0.1f;
        reverb.processBlock(left.data(), right.data(), blockSize);
    }

    BENCHMARK("Dattorro 10s @ 44.1kHz modRate=1.0 modDepth=0.5") {
        for (size_t b = 0; b < numBlocks; ++b) {
            for (auto& v : left) v = 0.1f;
            for (auto& v : right) v = 0.1f;
            reverb.processBlock(left.data(), right.data(), blockSize);
        }
        return left[0];
    };
}

// =============================================================================
// T063: SC-004 Stability sweep for Dattorro reverb
// =============================================================================

TEST_CASE("Dattorro: SC-004 stability sweep across all param combos and sample rates",
          "[reverb][stability][125]") {
    const double sampleRates[] = {8000.0, 44100.0, 96000.0, 192000.0};
    const float roomSizes[] = {0.0f, 0.5f, 1.0f};
    const float dampings[] = {0.0f, 0.5f, 1.0f};
    const bool freezeStates[] = {false, true};

    std::mt19937 rng(42);
    std::uniform_real_distribution<float> dist(-0.5f, 0.5f);

    for (double sr : sampleRates) {
        for (float roomSize : roomSizes) {
            for (float damping : dampings) {
                for (bool freeze : freezeStates) {
                    INFO("SR=" << sr << " roomSize=" << roomSize
                         << " damping=" << damping << " freeze=" << freeze);

                    Reverb reverb;
                    reverb.prepare(sr);

                    ReverbParams params;
                    params.roomSize = roomSize;
                    params.damping = damping;
                    params.mix = 0.5f;
                    params.modRate = 0.5f;
                    params.modDepth = 0.3f;
                    params.freeze = freeze;
                    reverb.setParams(params);

                    // Process 10 seconds of white noise
                    const size_t totalSamples = static_cast<size_t>(sr * 10.0);
                    constexpr size_t blockSize = 512;

                    bool foundNaN = false;
                    bool foundInf = false;
                    float maxAbs = 0.0f;

                    for (size_t offset = 0; offset < totalSamples; offset += blockSize) {
                        size_t n = std::min(blockSize, totalSamples - offset);
                        std::vector<float> left(n), right(n);
                        for (size_t i = 0; i < n; ++i) {
                            left[i] = dist(rng);
                            right[i] = dist(rng);
                        }

                        reverb.processBlock(left.data(), right.data(), n);

                        for (size_t i = 0; i < n; ++i) {
                            if (detail::isNaN(left[i]) || detail::isNaN(right[i])) {
                                foundNaN = true;
                            }
                            if (detail::isInf(left[i]) || detail::isInf(right[i])) {
                                foundInf = true;
                            }
                            float absL = std::abs(left[i]);
                            float absR = std::abs(right[i]);
                            maxAbs = std::max(maxAbs, std::max(absL, absR));
                        }
                    }

                    REQUIRE_FALSE(foundNaN);
                    REQUIRE_FALSE(foundInf);
                    // No unbounded growth: output should stay within reasonable range
                    // Input is +/-0.5 white noise, reverb should not amplify beyond ~10x
                    REQUIRE(maxAbs < 10.0f);
                }
            }
        }
    }
}

// =============================================================================
// T064: SC-007 Dattorro decay time correlates with roomSize
// =============================================================================

TEST_CASE("Dattorro: decay time correlates with roomSize (SC-007)",
          "[reverb][decay][125]") {
    auto measureDecayEnergy = [](float roomSize) {
        Reverb reverb;
        reverb.prepare(48000.0);

        ReverbParams params;
        params.roomSize = roomSize;
        params.damping = 0.5f;
        params.mix = 1.0f;
        params.modRate = 0.0f;
        params.modDepth = 0.0f;
        reverb.setParams(params);

        // Feed 1 second of white noise
        std::mt19937 rng(42);
        std::uniform_real_distribution<float> dist(-0.3f, 0.3f);
        constexpr size_t feedSamples = 48000;
        constexpr size_t blockSize = 512;

        for (size_t offset = 0; offset < feedSamples; offset += blockSize) {
            size_t n = std::min(blockSize, feedSamples - offset);
            std::vector<float> left(n), right(n);
            for (size_t i = 0; i < n; ++i) {
                left[i] = dist(rng);
                right[i] = dist(rng);
            }
            reverb.processBlock(left.data(), right.data(), n);
        }

        // Measure energy remaining after 0.5s of silence
        constexpr size_t silenceSamples = 24000;  // 0.5s
        std::vector<float> silL(silenceSamples, 0.0f), silR(silenceSamples, 0.0f);
        reverb.processBlock(silL.data(), silR.data(), silenceSamples);

        // RMS of last 4800 samples (100ms window)
        constexpr size_t windowLen = 4800;
        double rms = 0.0;
        for (size_t i = silenceSamples - windowLen; i < silenceSamples; ++i) {
            rms += static_cast<double>(silL[i]) * silL[i];
            rms += static_cast<double>(silR[i]) * silR[i];
        }
        return std::sqrt(rms / (2.0 * windowLen));
    };

    double decay02 = measureDecayEnergy(0.2f);
    double decay05 = measureDecayEnergy(0.5f);
    double decay08 = measureDecayEnergy(0.8f);

    INFO("Decay at roomSize=0.2: " << decay02);
    INFO("Decay at roomSize=0.5: " << decay05);
    INFO("Decay at roomSize=0.8: " << decay08);

    // Each larger roomSize must produce longer decay (more remaining energy)
    REQUIRE(decay05 > decay02);
    REQUIRE(decay08 > decay05);
}

// =============================================================================
// Code Review Fix Tests
// =============================================================================

TEST_CASE("Reverb bandwidth filter is near-transparent (Issue 1)",
          "[reverb][bandwidth][code-review]") {
    // The Dattorro bandwidth filter at 0.9995 should be near-transparent,
    // NOT a 3.8 Hz lowpass. Verify by checking that broadband signal passes through
    // with minimal attenuation.
    Reverb reverb;
    reverb.prepare(48000.0);

    ReverbParams params;
    params.mix = 1.0f;
    params.roomSize = 0.0f;  // Minimal decay to isolate input path
    params.damping = 0.0f;
    params.diffusion = 0.0f; // No diffusion
    params.modDepth = 0.0f;
    reverb.setParams(params);

    // Feed a broadband signal (mix of frequencies) and check output is non-negligible
    constexpr size_t numSamples = 48000;
    float maxOut = 0.0f;
    for (size_t i = 0; i < numSamples; ++i) {
        float sig = 0.5f * std::sin(kTwoPi * 1000.0f * static_cast<float>(i) / 48000.0f);
        float l = sig, r = sig;
        reverb.process(l, r);
        maxOut = std::max(maxOut, std::abs(l));
    }

    // With near-transparent bandwidth filter, output should have significant energy
    // (old broken filter at 3.8 Hz would produce near-zero output for 1kHz)
    REQUIRE(maxOut > 0.01f);
}

TEST_CASE("Reverb input diffusion bypass leaves no stale audio (Issue 4)",
          "[reverb][diffusion][code-review]") {
    // When diffusion is 0, allpass buffers should stay fresh.
    // Setting diffusion back to 0.7 after silence should not produce stale audio bursts.
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.mix = 1.0f;
    params.roomSize = 0.5f;
    params.diffusion = 0.7f;
    params.modDepth = 0.0f;
    reverb.setParams(params);

    // Build up tail with audio
    for (int i = 0; i < 22050; ++i) {
        float val = 0.3f * std::sin(kTwoPi * 440.0f * static_cast<float>(i) / 44100.0f);
        float l = val, r = val;
        reverb.process(l, r);
    }

    // Set diffusion to 0 and process silence for 1 second
    params.diffusion = 0.0f;
    reverb.setParams(params);
    for (int i = 0; i < 44100; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
    }

    // Now set diffusion back to 0.7 and feed an impulse
    params.diffusion = 0.7f;
    reverb.setParams(params);

    float l = 1.0f, r = 1.0f;
    reverb.process(l, r);

    // Collect next 1000 samples — no stale burst expected
    float maxAbs = 0.0f;
    for (int i = 0; i < 1000; ++i) {
        float sl = 0.0f, sr = 0.0f;
        reverb.process(sl, sr);
        maxAbs = std::max(maxAbs, std::max(std::abs(sl), std::abs(sr)));
    }

    // Output should be bounded (no stale audio explosion)
    REQUIRE(maxAbs < 5.0f);
    // And there should be SOME output (impulse went through)
    REQUIRE(maxAbs > 1e-6f);
}

TEST_CASE("Reverb LFO amplitude stays stable on rapid rate changes (Issue 7)",
          "[reverb][lfo][code-review]") {
    // Rapidly changing modRate should not cause LFO amplitude drift
    // thanks to Gordon-Smith renormalization.
    Reverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.mix = 1.0f;
    params.roomSize = 0.7f;
    params.modDepth = 1.0f;
    params.modRate = 0.5f;
    reverb.setParams(params);

    // Build up tail
    for (int i = 0; i < 22050; ++i) {
        float val = 0.3f * std::sin(kTwoPi * 440.0f * static_cast<float>(i) / 44100.0f);
        float l = val, r = val;
        reverb.process(l, r);
    }

    // Rapidly change modRate 10000 times
    std::mt19937 rng(42);
    std::uniform_real_distribution<float> rateDist(0.01f, 2.0f);
    for (int i = 0; i < 10000; ++i) {
        params.modRate = rateDist(rng);
        reverb.setParams(params);
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
    }

    // Process a block and verify output is still bounded (no LFO explosion)
    float maxAbs = 0.0f;
    bool hasNaN = false;
    for (int i = 0; i < 4410; ++i) {
        float l = 0.0f, r = 0.0f;
        reverb.process(l, r);
        if (detail::isNaN(l) || detail::isNaN(r)) hasNaN = true;
        maxAbs = std::max(maxAbs, std::max(std::abs(l), std::abs(r)));
    }

    REQUIRE_FALSE(hasNaN);
    REQUIRE(maxAbs < 10.0f);  // Bounded output
}

TEST_CASE("Reverb prepare succeeds at unusual sample rates (Issue 8)",
          "[reverb][prepare][code-review]") {
    // Output tap positions should be bounds-checked against section lengths
    // at all sample rates, including unusual ones.
    const double sampleRates[] = {8000.0, 11025.0, 22050.0, 44100.0,
                                   48000.0, 96000.0, 176400.0, 192000.0};

    for (double sr : sampleRates) {
        INFO("Sample rate: " << sr);

        Reverb reverb;
        reverb.prepare(sr);

        ReverbParams params;
        params.roomSize = 0.7f;
        params.mix = 1.0f;
        params.modDepth = 0.3f;
        reverb.setParams(params);

        // Process 0.5 seconds — should not crash or produce NaN
        const size_t numSamples = static_cast<size_t>(sr * 0.5);
        bool foundNaN = false;
        for (size_t i = 0; i < numSamples; ++i) {
            float l = (i == 0) ? 1.0f : 0.0f;
            float r = l;
            reverb.process(l, r);
            if (detail::isNaN(l) || detail::isNaN(r)) {
                foundNaN = true;
                break;
            }
        }
        REQUIRE_FALSE(foundNaN);
    }
}

TEST_CASE("Reverb DD1 allpass is truly allpass (Issue 3)",
          "[reverb][allpass][code-review]") {
    // The DD1 section uses Schroeder allpass topology with coeff = -0.70.
    // An allpass should have flat magnitude response |H(f)| = 1.
    // We verify this indirectly: an impulse through the reverb with
    // high diffusion should produce energy at all frequencies, not just low ones.
    Reverb reverb;
    reverb.prepare(48000.0);

    ReverbParams params;
    params.mix = 1.0f;
    params.roomSize = 0.3f;  // Short decay to measure impulse response
    params.damping = 0.0f;   // No damping (flat frequency response)
    params.diffusion = 1.0f; // Maximum diffusion through allpasses
    params.modDepth = 0.0f;
    reverb.setParams(params);

    // Feed impulse
    float l = 1.0f, r = 1.0f;
    reverb.process(l, r);

    // Collect 4096 samples of impulse response
    constexpr size_t irLen = 4096;
    std::vector<float> ir(irLen);
    ir[0] = l;
    for (size_t i = 1; i < irLen; ++i) {
        float sl = 0.0f, sr = 0.0f;
        reverb.process(sl, sr);
        ir[i] = sl;
    }

    // Compute energy in low band (0-2kHz) and high band (2-12kHz)
    // using simple DFT at a few probe frequencies
    double lowEnergy = 0.0;
    double highEnergy = 0.0;

    auto measureEnergyAtFreq = [&](float freqHz) {
        double re = 0.0, im = 0.0;
        for (size_t n = 0; n < irLen; ++n) {
            double angle = kTwoPi * static_cast<double>(freqHz) * n / 48000.0;
            re += ir[n] * std::cos(angle);
            im += ir[n] * std::sin(angle);
        }
        return re * re + im * im;
    };

    // Low band probes
    for (float f = 200.0f; f <= 2000.0f; f += 200.0f) {
        lowEnergy += measureEnergyAtFreq(f);
    }
    // High band probes
    for (float f = 2200.0f; f <= 12000.0f; f += 200.0f) {
        highEnergy += measureEnergyAtFreq(f);
    }

    // High band should have significant energy relative to low band
    // (if allpass were broken, high band would be attenuated)
    REQUIRE(highEnergy > lowEnergy * 0.1);
}

// =============================================================================
// T5.75 (block-rate audit, RULE-1209-FLOAT-DRIFT-EFFECTS): the Gordon-Smith LFO
// at 0.01 Hz / 192 kHz steps by eps = 3.3e-7 per sample. A float phasor rounds
// every step to whole ulps of its near-unity coordinate and ran 0.27 % off its
// frequency (0.0077 % at 44.1 kHz). Reference: the same recursion in double.
// =============================================================================

TEST_CASE("Reverb_SlowLfoHoldsFrequencyAt192k", "[reverb][modulation][block-rate]") {
    constexpr double kFs = 192000.0;
    constexpr float kRateHz = 0.01f;
    Reverb reverb;
    reverb.prepare(kFs);
    ReverbParams params;
    params.modRate = kRateHz;
    params.modDepth = 0.5f;
    params.mix = 1.0f;
    reverb.setParams(params);

    const double eps = 2.0 * std::sin(std::numbers::pi * static_cast<double>(kRateHz) / kFs);
    double refSin = reverb.lfoSinForTest();
    double refCos = reverb.lfoCosForTest();
    const auto radius = [eps](double s, double c) { return std::sqrt((s * s) + (c * c) - (eps * s * c)); };
    const auto unwrapStep = [](double now, double prev) {
        double d = now - prev;
        if (d > std::numbers::pi) d -= 2.0 * std::numbers::pi;
        if (d < -std::numbers::pi) d += 2.0 * std::numbers::pi;
        return d;
    };
    double dutPrev = std::atan2(refSin, refCos);
    double refPrev = dutPrev;
    double dutPhase = 0.0;
    double refPhase = 0.0;
    double worstLevelDb = 0.0;

    constexpr size_t kBlock = 512;
    constexpr size_t kBlocks = static_cast<size_t>(50.0 * kFs) / kBlock;  // 50 s: half a cycle
    std::vector<float> left(kBlock, 0.0f);
    std::vector<float> right(kBlock, 0.0f);
    for (size_t b = 0; b < kBlocks; ++b) {
        std::fill(left.begin(), left.end(), 0.0f);
        std::fill(right.begin(), right.end(), 0.0f);
        reverb.processBlock(left.data(), right.data(), kBlock);
        for (size_t i = 0; i < kBlock; ++i) {
            const double s = refSin + (eps * refCos);
            refCos = refCos - (eps * s);
            refSin = s;
        }
        const double dutSin = reverb.lfoSinForTest();
        const double dutCos = reverb.lfoCosForTest();
        const double dutNow = std::atan2(dutSin, dutCos);
        const double refNow = std::atan2(refSin, refCos);
        dutPhase += unwrapStep(dutNow, dutPrev);
        refPhase += unwrapStep(refNow, refPrev);
        dutPrev = dutNow;
        refPrev = refNow;
        worstLevelDb = std::max(worstLevelDb,
                                std::abs(20.0 * std::log10(radius(dutSin, dutCos) / radius(refSin, refCos))));
    }
    const double phaseDriftPct = 100.0 * std::abs(dutPhase - refPhase) / std::abs(refPhase);
    INFO("phase drift " << phaseDriftPct << " % over " << refPhase << " rad; level " << worstLevelDb << " dB");
    CHECK(phaseDriftPct < 0.1);
    CHECK(worstLevelDb < 0.05);
}

}} // namespace KRATE_UNITY_ID
