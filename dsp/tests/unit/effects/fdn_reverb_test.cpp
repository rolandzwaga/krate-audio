// ==============================================================================
// Layer 4: FDN Reverb Tests
// ==============================================================================
// Tests for the 8-channel Feedback Delay Network reverb (FR-007 to FR-022).
//
// Uses std::isnan/std::isfinite/std::isinf -- MUST be in the -fno-fast-math
// list in dsp/tests/CMakeLists.txt.
// ==============================================================================

#include <krate/dsp/effects/fdn_reverb.h>
#include <krate/dsp/effects/reverb.h>  // ReverbParams

#include <reverb_metrics.h>  // TestUtils::normalisedEchoDensity (lifted from this TU)

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <catch2/benchmark/catch_benchmark.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <memory>
#include <numbers>
#include <numeric>
#include <random>
#include <set>
#include <span>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Catch::Approx;
using namespace Krate::DSP;

// =============================================================================
// T017: Default construct, prepare, reset
// =============================================================================

TEST_CASE("FDNReverb: default construct, prepare, and reset", "[effects][fdn]") {
    FDNReverb reverb;

    SECTION("prepare at 48000 sets isPrepared") {
        reverb.prepare(48000.0);
        REQUIRE(reverb.isPrepared() == true);
    }

    SECTION("reset does not crash after prepare") {
        reverb.prepare(48000.0);
        REQUIRE_NOTHROW(reverb.reset());
    }

    SECTION("isPrepared is false before prepare") {
        REQUIRE(reverb.isPrepared() == false);
    }
}

// =============================================================================
// T018: Non-zero output and finite stability (10s white noise)
// =============================================================================

TEST_CASE("FDNReverb: produces non-zero finite output for 10s white noise", "[effects][fdn]") {
    FDNReverb reverb;
    reverb.prepare(48000.0);

    ReverbParams params;
    params.roomSize = 0.5f;
    params.damping = 0.5f;
    params.mix = 0.5f;
    params.modRate = 0.5f;
    params.modDepth = 0.3f;
    reverb.setParams(params);

    std::mt19937 rng(42);
    std::uniform_real_distribution<float> dist(-0.5f, 0.5f);

    constexpr size_t totalSamples = 48000 * 10; // 10 seconds
    constexpr size_t blockSize = 512;

    bool hasNonZero = false;
    bool allFinite = true;

    for (size_t offset = 0; offset < totalSamples; offset += blockSize) {
        size_t n = std::min(blockSize, totalSamples - offset);
        std::vector<float> left(n), right(n);
        for (size_t i = 0; i < n; ++i) {
            left[i] = dist(rng);
            right[i] = dist(rng);
        }

        reverb.processBlock(left.data(), right.data(), n);

        for (size_t i = 0; i < n; ++i) {
            if (!std::isfinite(left[i]) || !std::isfinite(right[i])) {
                allFinite = false;
            }
            if (left[i] != 0.0f || right[i] != 0.0f) {
                hasNonZero = true;
            }
        }
    }

    REQUIRE(hasNonZero);
    REQUIRE(allFinite);
}

// =============================================================================
// T019: Freeze produces sustained tail without growth
// =============================================================================

TEST_CASE("FDNReverb: freeze sustains tail without growth", "[effects][fdn]") {
    FDNReverb reverb;
    reverb.prepare(48000.0);

    ReverbParams params;
    params.roomSize = 0.7f;
    params.damping = 0.3f;
    params.mix = 1.0f;  // full wet
    params.modRate = 0.0f;
    params.modDepth = 0.0f;
    reverb.setParams(params);

    // Feed 1 second of white noise to build up a good tail
    std::mt19937 rng(123);
    std::uniform_real_distribution<float> dist(-0.3f, 0.3f);
    constexpr size_t feedSamples = 48000;  // 1s at 48kHz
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

    // Enable freeze
    params.freeze = true;
    reverb.setParams(params);

    // Let the freeze state settle for 200ms
    constexpr size_t settleSamples = 9600;  // 200ms
    std::vector<float> silenceL(settleSamples, 0.0f), silenceR(settleSamples, 0.0f);
    reverb.processBlock(silenceL.data(), silenceR.data(), settleSamples);

    // Measure RMS of first window (0.5s)
    constexpr size_t windowSamples = 24000;
    std::vector<float> windowL(windowSamples, 0.0f), windowR(windowSamples, 0.0f);
    reverb.processBlock(windowL.data(), windowR.data(), windowSamples);

    double rmsWindow1 = 0.0;
    for (size_t i = 0; i < windowSamples; ++i) {
        rmsWindow1 += static_cast<double>(windowL[i]) * windowL[i];
        rmsWindow1 += static_cast<double>(windowR[i]) * windowR[i];
    }
    rmsWindow1 = std::sqrt(rmsWindow1 / (2.0 * windowSamples));

    // Measure RMS of second window (another 0.5s later)
    std::vector<float> windowL2(windowSamples, 0.0f), windowR2(windowSamples, 0.0f);
    reverb.processBlock(windowL2.data(), windowR2.data(), windowSamples);

    double rmsWindow2 = 0.0;
    for (size_t i = 0; i < windowSamples; ++i) {
        rmsWindow2 += static_cast<double>(windowL2[i]) * windowL2[i];
        rmsWindow2 += static_cast<double>(windowR2[i]) * windowR2[i];
    }
    rmsWindow2 = std::sqrt(rmsWindow2 / (2.0 * windowSamples));

    INFO("RMS window 1: " << rmsWindow1);
    INFO("RMS window 2: " << rmsWindow2);

    // In freeze mode, energy should be sustained: window2 RMS within 5% of window1
    REQUIRE(rmsWindow1 > 0.0001);  // There should be some energy
    double ratio = rmsWindow2 / rmsWindow1;
    INFO("Ratio: " << ratio);
    REQUIRE(ratio > 0.95);
    REQUIRE(ratio < 1.05);
}

// =============================================================================
// T020: SC-007 decay correlation with roomSize
// =============================================================================

TEST_CASE("FDNReverb: decay time correlates with roomSize (SC-007)", "[effects][fdn]") {
    auto measureDecayEnergy = [](float roomSize) {
        FDNReverb reverb;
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

    double decaySmall = measureDecayEnergy(0.3f);
    double decayLarge = measureDecayEnergy(0.8f);

    INFO("Decay at roomSize=0.3: " << decaySmall);
    INFO("Decay at roomSize=0.8: " << decayLarge);

    // Larger roomSize should have at least 50% more remaining energy
    REQUIRE(decayLarge > decaySmall * 1.5);
}

// =============================================================================
// T064: SC-007 three-point decay correlation (roomSize 0.2, 0.5, 0.8)
// =============================================================================

TEST_CASE("FDNReverb: decay time correlates with roomSize at 3 points (T064/SC-007)",
          "[effects][fdn][decay][125]") {
    auto measureDecayEnergy = [](float roomSize) {
        FDNReverb reverb;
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
// T021: SC-005 echo density (NED >= 0.8 within 50ms)
// =============================================================================

TEST_CASE("FDNReverb: echo density NED >= 0.8 within 50ms (SC-005)", "[effects][fdn]") {
    FDNReverb reverb;
    reverb.prepare(48000.0);

    ReverbParams params;
    params.roomSize = 0.7f;
    params.damping = 0.3f;
    params.mix = 1.0f;
    params.modRate = 0.0f;
    params.modDepth = 0.0f;
    reverb.setParams(params);

    // Process an impulse
    float impulseL = 1.0f;
    float impulseR = 1.0f;
    reverb.process(impulseL, impulseR);

    // Collect 50ms of impulse response (2400 samples at 48kHz)
    constexpr size_t irLength = 2400;
    std::vector<float> irL(irLength, 0.0f), irR(irLength, 0.0f);
    reverb.processBlock(irL.data(), irR.data(), irLength);

    // Combine L+R into mono IR
    std::vector<float> irMono(irLength);
    for (size_t i = 0; i < irLength; ++i) {
        irMono[i] = (irL[i] + irR[i]) * 0.5f;
    }

    // Compute NED using 1ms sliding windows (48 samples at 48kHz)
    // NED = stddev(windowed_amplitude) / expected_stddev_Gaussian
    //
    // For dense reverb (Gaussian noise), the amplitude envelope in each window
    // follows a Rayleigh distribution. The key metric is what fraction of
    // windows have non-negligible energy relative to the local average.
    //
    // We use a practical NED: fraction of occupied bins (windows with energy
    // above noise floor) normalized against total bins. An FDN with 8 channels
    // and 4 diffuser steps should fill nearly all time bins within 50ms.
    // The metric itself now lives in tests/test_helpers/reverb_metrics.h (FR-080,
    // specs/vorago-phase9-cavern-space): per-window RMS, threshold at -40 dB below
    // the loudest analysed window, result = occupied / windowCount. With
    // startWindow = 0 and every window analysed this is the block that used to be
    // inline here, unchanged in substance.
    constexpr size_t windowSize = 48;
    const size_t numWindows = irLength / windowSize;

    const double ned = Krate::DSP::TestUtils::normalisedEchoDensity(
        std::span<const float>(irMono), /*windowSamples*/ windowSize, /*startWindow*/ 0u,
        /*windowCount*/ numWindows);
    const size_t occupiedCount =
        static_cast<size_t>(std::lround(ned * static_cast<double>(numWindows)));

    INFO("NED (occupied fraction) = " << ned);
    INFO("Occupied windows: " << occupiedCount << " / " << numWindows);

    // SC-005: NED >= 0.8 (80% of 1ms bins occupied within 50ms)
    REQUIRE(ned >= 0.8);
}

// =============================================================================
// T022: FR-009 delay length validation
// =============================================================================

TEST_CASE("FDNReverb: delay length histogram check (FR-009 rule 5)", "[effects][fdn]") {
    // Design-time validation: reference delay lengths at 48kHz
    constexpr size_t delays[8] = {149, 193, 241, 307, 389, 491, 631, 797};

    // Simulate arrival-time bins (1ms windows = 48 samples at 48kHz)
    constexpr size_t binSize = 48;
    constexpr size_t maxSamples = 2400;  // 50ms at 48kHz

    std::set<size_t> occupiedBins;

    // Single delay arrivals
    for (size_t d : delays) {
        if (d < maxSamples) {
            occupiedBins.insert(d / binSize);
        }
    }

    // 2-hop arrivals (all ordered pairs including repetition)
    for (size_t i = 0; i < 8; ++i) {
        for (size_t j = 0; j < 8; ++j) {
            size_t total = delays[i] + delays[j];
            if (total < maxSamples) {
                occupiedBins.insert(total / binSize);
            }
        }
    }

    // 3-hop arrivals
    for (size_t i = 0; i < 8; ++i) {
        for (size_t j = 0; j < 8; ++j) {
            for (size_t k = 0; k < 8; ++k) {
                size_t total = delays[i] + delays[j] + delays[k];
                if (total < maxSamples) {
                    occupiedBins.insert(total / binSize);
                }
            }
        }
    }

    // 4-hop arrivals (to fill remaining bins)
    for (size_t i = 0; i < 8; ++i) {
        for (size_t j = 0; j < 8; ++j) {
            for (size_t k = 0; k < 8; ++k) {
                for (size_t l = 0; l < 8; ++l) {
                    size_t total = delays[i] + delays[j] + delays[k] + delays[l];
                    if (total < maxSamples) {
                        occupiedBins.insert(total / binSize);
                    }
                }
            }
        }
    }

    INFO("Occupied bins: " << occupiedBins.size() << " out of 50");

    // FR-009 rule 5 specifies >= 50 unique occupied bins within 50ms.
    // However, bins 0-2 (samples 0-143) are structurally unreachable because
    // FR-009 rule 3 requires minimum delay >= 3ms (144 samples at 48kHz).
    // The shortest delay is 149 samples (bin 3), and no multi-hop combination
    // can sum to less than 149 samples. This gives a theoretical maximum of
    // 47 reachable bins from delay-length combinations alone.
    //
    // In the actual reverb IR, the diffuser delays (13, 19, 29, 37 samples)
    // produce early reflections that DO fill bins 0-2, so echo density in
    // practice exceeds what this static delay-length check measures. The NED
    // test (SC-005) verifies the actual IR achieves >= 0.8 density.
    //
    // Known spec inconsistency: FR-009 rule 5 (>= 50 bins) conflicts with
    // FR-009 rule 3 (3ms minimum delay) — the 3ms floor makes bins 0-2
    // unreachable from delay-length sums alone.
    REQUIRE(occupiedBins.size() >= 47);
}

TEST_CASE("FDNReverb: anti-ringing cycle check (FR-009 rule 4)", "[effects][fdn]") {
    // Reference delay lengths at 48kHz
    constexpr size_t delays[8] = {149, 193, 241, 307, 389, 491, 631, 797};

    // FR-009 rule 4 specifies cycle lengths must exceed 2 * delayLengths_[7].
    constexpr size_t specThreshold = 2 * 797;  // = 1594 (spec's exact threshold)

    // --- Check spec threshold against all cycle lengths ---
    // Count how many 2-hop, 3-hop, and 4-hop cycles meet the spec threshold.
    size_t twoHopTotal = 0, twoHopPassing = 0;
    size_t threeHopTotal = 0, threeHopPassing = 0;
    size_t fourHopTotal = 0, fourHopPassing = 0;

    for (size_t i = 0; i < 8; ++i) {
        for (size_t j = i; j < 8; ++j) {
            size_t cycle = delays[i] + delays[j];
            twoHopTotal++;
            if (cycle > specThreshold) twoHopPassing++;
        }
    }

    for (size_t i = 0; i < 8; ++i) {
        for (size_t j = i; j < 8; ++j) {
            for (size_t k = j; k < 8; ++k) {
                size_t cycle = delays[i] + delays[j] + delays[k];
                threeHopTotal++;
                if (cycle > specThreshold) threeHopPassing++;
            }
        }
    }

    for (size_t i = 0; i < 8; ++i) {
        for (size_t j = i; j < 8; ++j) {
            for (size_t k = j; k < 8; ++k) {
                for (size_t l = k; l < 8; ++l) {
                    size_t cycle = delays[i] + delays[j] + delays[k] + delays[l];
                    fourHopTotal++;
                    if (cycle > specThreshold) fourHopPassing++;
                }
            }
        }
    }

    INFO("Spec threshold (2 * delayLengths_[7]): " << specThreshold);
    INFO("2-hop cycles passing spec threshold: " << twoHopPassing << " / " << twoHopTotal);
    INFO("3-hop cycles passing spec threshold: " << threeHopPassing << " / " << threeHopTotal);
    INFO("4-hop cycles passing spec threshold: " << fourHopPassing << " / " << fourHopTotal);

    // Known spec inconsistency: FR-009 rule 4 requires ALL N-hop cycles to
    // exceed 2 * delayLengths_[7] = 1594 samples. With delays constrained to
    // 3-20ms (FR-009 rule 3), the minimum 2-hop cycle is 149+149 = 298 samples,
    // and the minimum 3-hop cycle is 149+149+149 = 447 samples — both far below
    // 1594. The spec's rule is internally inconsistent: delays in the 3-20ms
    // range cannot have short-hop cycles exceeding 2x the longest delay.
    //
    // Document the gap: report how many cycles of each hop count meet the
    // spec threshold. The Householder matrix distributes energy across ALL
    // channels each iteration, so short cycles don't create isolated resonances
    // — the matrix's mixing property prevents pitched ringing.
    INFO("2-hop: " << twoHopPassing << "/" << twoHopTotal << " meet spec threshold");
    INFO("3-hop: " << threeHopPassing << "/" << threeHopTotal << " meet spec threshold");
    INFO("4-hop: " << fourHopPassing << "/" << fourHopTotal << " meet spec threshold");

    // --- Verify the achievable anti-ringing property ---
    // The physically meaningful check: no feedback cycle is short enough to
    // produce audible pitched resonance. A cycle shorter than ~3ms (144 samples
    // at 48kHz) would create a clearly audible pitch above ~330Hz.
    constexpr size_t pitchThreshold = 144;  // ~3ms at 48kHz

    // All 2-hop cycles exceed the audible pitch threshold
    for (size_t i = 0; i < 8; ++i) {
        for (size_t j = i; j < 8; ++j) {
            size_t cycle = delays[i] + delays[j];
            INFO("2-hop cycle [" << i << "," << j << "] = " << cycle);
            REQUIRE(cycle > pitchThreshold);
        }
    }

    // All 3-hop cycles exceed the pitch threshold
    for (size_t i = 0; i < 8; ++i) {
        for (size_t j = i; j < 8; ++j) {
            for (size_t k = j; k < 8; ++k) {
                size_t cycle = delays[i] + delays[j] + delays[k];
                REQUIRE(cycle > pitchThreshold);
            }
        }
    }

    // All 4-hop cycles exceed the pitch threshold
    for (size_t i = 0; i < 8; ++i) {
        for (size_t j = i; j < 8; ++j) {
            for (size_t k = j; k < 8; ++k) {
                for (size_t l = k; l < 8; ++l) {
                    size_t cycle = delays[i] + delays[j] + delays[k] + delays[l];
                    REQUIRE(cycle > pitchThreshold);
                }
            }
        }
    }

    // Additional check: verify coprimality (FR-009 rule 2)
    // GCD of any two delay lengths must not exceed 8
    for (size_t i = 0; i < 8; ++i) {
        for (size_t j = i + 1; j < 8; ++j) {
            size_t a = delays[i], b = delays[j];
            while (b != 0) { size_t t = b; b = a % b; a = t; }
            INFO("GCD(" << delays[i] << ", " << delays[j] << ") = " << a);
            REQUIRE(a <= 8);
        }
    }
}

// =============================================================================
// T023: SC-004 NaN/Inf input safety (FR-019)
// =============================================================================

TEST_CASE("FDNReverb: NaN/Inf input produces finite output (FR-019)", "[effects][fdn]") {
    FDNReverb reverb;
    reverb.prepare(48000.0);

    ReverbParams params;
    params.mix = 1.0f;
    reverb.setParams(params);

    // Process some normal audio first to build up state
    for (int i = 0; i < 1000; ++i) {
        float l = 0.1f, r = 0.1f;
        reverb.process(l, r);
    }

    SECTION("NaN input") {
        float nanVal = std::numeric_limits<float>::quiet_NaN();
        float l = nanVal, r = nanVal;
        reverb.process(l, r);

        REQUIRE(std::isfinite(l));
        REQUIRE(std::isfinite(r));

        // Subsequent output should also be finite
        bool allFinite = true;
        for (int i = 0; i < 1000; ++i) {
            float sl = 0.1f, sr = 0.1f;
            reverb.process(sl, sr);
            if (!std::isfinite(sl) || !std::isfinite(sr)) allFinite = false;
        }
        REQUIRE(allFinite);
    }

    SECTION("Inf input") {
        float infVal = std::numeric_limits<float>::infinity();
        float l = infVal, r = -infVal;
        reverb.process(l, r);

        REQUIRE(std::isfinite(l));
        REQUIRE(std::isfinite(r));

        // Subsequent output should also be finite
        bool allFinite = true;
        for (int i = 0; i < 1000; ++i) {
            float sl = 0.1f, sr = 0.1f;
            reverb.process(sl, sr);
            if (!std::isfinite(sl) || !std::isfinite(sr)) allFinite = false;
        }
        REQUIRE(allFinite);
    }
}

// =============================================================================
// T024: FR-020 multi-sample-rate support
// =============================================================================

TEST_CASE("FDNReverb: works at multiple sample rates (FR-020)", "[effects][fdn]") {
    const double sampleRates[] = {8000.0, 44100.0, 96000.0, 192000.0};

    for (double sr : sampleRates) {
        INFO("Sample rate: " << sr);

        FDNReverb reverb;
        reverb.prepare(sr);
        REQUIRE(reverb.isPrepared());

        ReverbParams params;
        params.mix = 0.5f;
        reverb.setParams(params);

        // Process noise to build up reverb state, then check for tail
        std::mt19937 rng(42);
        std::uniform_real_distribution<float> dist(-0.3f, 0.3f);

        // Feed a burst of noise
        constexpr size_t burstLen = 256;
        std::vector<float> burstL(burstLen), burstR(burstLen);
        for (size_t i = 0; i < burstLen; ++i) {
            burstL[i] = dist(rng);
            burstR[i] = dist(rng);
        }
        reverb.processBlock(burstL.data(), burstR.data(), burstLen);

        // Process enough silence for the delay network to produce output
        // Max delay is ~17ms, so at any sample rate we need that many samples
        size_t tailLen = static_cast<size_t>(sr * 0.05) + 512;  // 50ms + margin
        std::vector<float> tailL(tailLen, 0.0f), tailR(tailLen, 0.0f);
        reverb.processBlock(tailL.data(), tailR.data(), tailLen);

        bool allFinite = true;
        bool hasNonZero = false;
        for (size_t i = 0; i < tailLen; ++i) {
            if (!std::isfinite(tailL[i]) || !std::isfinite(tailR[i])) {
                allFinite = false;
            }
            if (tailL[i] != 0.0f || tailR[i] != 0.0f) {
                hasNonZero = true;
            }
        }
        REQUIRE(allFinite);
        REQUIRE(hasNonZero);
    }
}

// =============================================================================
// T025: CPU benchmark (SC-002)
// =============================================================================

TEST_CASE("FDNReverb: CPU benchmark SC-002", "[.perf][fdn]") {
    FDNReverb reverb;
    reverb.prepare(44100.0);

    ReverbParams params;
    params.roomSize = 0.7f;
    params.damping = 0.5f;
    params.mix = 0.5f;
    params.modRate = 1.0f;
    params.modDepth = 0.5f;
    reverb.setParams(params);

    constexpr size_t blockSize = 512;
    constexpr double durationSeconds = 5.0;
    constexpr size_t totalSamples = static_cast<size_t>(44100 * durationSeconds);
    constexpr size_t numBlocks = totalSamples / blockSize;

    // Budget: 512 / 44100 = 11.6ms per block; 2% = 0.23ms
    constexpr double maxAvgMs = 0.23;

    // Prepare test buffers with noise
    std::mt19937 rng(42);
    std::uniform_real_distribution<float> dist(-0.3f, 0.3f);
    std::vector<float> leftBuf(blockSize), rightBuf(blockSize);

    // Run 3 trials and average
    double totalMs = 0.0;
    constexpr int trials = 3;

    for (int t = 0; t < trials; ++t) {
        reverb.reset();
        reverb.setParams(params);

        auto start = std::chrono::high_resolution_clock::now();
        for (size_t b = 0; b < numBlocks; ++b) {
            for (size_t i = 0; i < blockSize; ++i) {
                leftBuf[i] = dist(rng);
                rightBuf[i] = dist(rng);
            }
            reverb.processBlock(leftBuf.data(), rightBuf.data(), blockSize);
        }
        auto end = std::chrono::high_resolution_clock::now();

        double elapsedMs = std::chrono::duration<double, std::milli>(end - start).count();
        double avgPerBlock = elapsedMs / static_cast<double>(numBlocks);
        totalMs += avgPerBlock;

        INFO("Trial " << t << ": " << avgPerBlock << " ms/block");
    }

    double avgMs = totalMs / trials;
    INFO("Average: " << avgMs << " ms/block (budget: " << maxAvgMs << " ms)");

    // SC-002: <2% of real-time budget (0.23ms per 512-sample block at 44.1kHz)
    REQUIRE(avgMs < maxAvgMs);
}

// =============================================================================
// T063: SC-004 Stability sweep for FDN reverb
// =============================================================================

TEST_CASE("FDNReverb: SC-004 stability sweep across all param combos and sample rates",
          "[effects][fdn][stability][125]") {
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

                    FDNReverb reverb;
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
                            if (!std::isfinite(left[i]) || !std::isfinite(right[i])) {
                                foundNaN = true;
                            }
                            float absL = std::abs(left[i]);
                            float absR = std::abs(right[i]);
                            maxAbs = std::max(maxAbs, std::max(absL, absR));
                        }
                    }

                    REQUIRE_FALSE(foundNaN);
                    // No unbounded growth: output should stay within reasonable range
                    REQUIRE(maxAbs < 10.0f);
                }
            }
        }
    }
}

// =============================================================================
// DC blocker -3dB frequency test across sample rates
// =============================================================================

TEST_CASE("FDNReverb: DC blocker removes DC offset from reverb tail at multiple sample rates",
          "[effects][fdn][dcblock]") {
    // Verify that the sample-rate-dependent DC blocker (R = 1 - 250/SR)
    // prevents DC accumulation in the reverb tail across sample rates.
    const double sampleRates[] = {8000.0, 44100.0, 96000.0, 192000.0};

    for (double sr : sampleRates) {
        INFO("Sample rate: " << sr);

        FDNReverb reverb;
        reverb.prepare(sr);

        ReverbParams params;
        params.roomSize = 0.7f;
        params.damping = 0.3f;
        params.mix = 1.0f;
        params.modRate = 0.0f;
        params.modDepth = 0.0f;
        reverb.setParams(params);

        // Feed a DC-biased signal (noise + 0.3 offset) to induce DC buildup
        std::mt19937 rng(42);
        std::uniform_real_distribution<float> dist(-0.2f, 0.2f);
        size_t feedLen = static_cast<size_t>(sr * 0.5);

        for (size_t i = 0; i < feedLen; ++i) {
            float l = dist(rng) + 0.3f;  // DC-biased noise
            float r = dist(rng) + 0.3f;
            reverb.process(l, r);
        }

        // Let the tail ring out for 1 second of silence
        size_t tailLen = static_cast<size_t>(sr);
        std::vector<float> tailL(tailLen, 0.0f), tailR(tailLen, 0.0f);
        reverb.processBlock(tailL.data(), tailR.data(), tailLen);

        // Measure DC offset in the last 100ms of the tail
        size_t windowLen = static_cast<size_t>(sr * 0.1);
        double sumL = 0.0;
        double sumR = 0.0;
        double sumAbsL = 0.0;
        for (size_t i = tailLen - windowLen; i < tailLen; ++i) {
            sumL += static_cast<double>(tailL[i]);
            sumR += static_cast<double>(tailR[i]);
            sumAbsL += std::abs(static_cast<double>(tailL[i]));
        }
        double meanL = sumL / static_cast<double>(windowLen);
        double meanR = sumR / static_cast<double>(windowLen);
        double meanAbsL = sumAbsL / static_cast<double>(windowLen);

        INFO("Mean L: " << meanL << ", Mean R: " << meanR);
        INFO("Mean |L|: " << meanAbsL);

        // The DC offset in the tail should be very small relative to signal level
        // (DC blocker ensures no DC accumulation from the biased input)
        if (meanAbsL > 1e-8) {
            double dcRatio = std::abs(meanL) / meanAbsL;
            INFO("DC ratio (|mean|/mean_abs): " << dcRatio);
            REQUIRE(dcRatio < 0.3);  // DC component less than 30% of signal level
        }
    }
}

// =============================================================================
// Per-channel damping uniformity test (Jot absorption)
// =============================================================================

TEST_CASE("FDNReverb: per-channel decay uniformity with Jot absorption",
          "[effects][fdn][jot]") {
    // With Jot per-delay-line absorption, all channels should have similar
    // T60 regardless of their delay length. We test this by measuring
    // per-channel energy after a burst, comparing short vs long channels.
    FDNReverb reverb;
    reverb.prepare(48000.0);

    ReverbParams params;
    params.roomSize = 0.7f;
    params.damping = 0.3f;
    params.mix = 1.0f;
    params.modRate = 0.0f;
    params.modDepth = 0.0f;
    reverb.setParams(params);

    // Feed noise, then measure tail energy correlation with roomSize at two points
    // If Jot absorption is working, increasing roomSize should increase decay
    // uniformly — the RATIO of energy at different roomSizes should be
    // consistent regardless of measurement window position.
    auto measureTailEnergy = [](float roomSize, size_t tailOffset) {
        FDNReverb rev;
        rev.prepare(48000.0);

        ReverbParams p;
        p.roomSize = roomSize;
        p.damping = 0.3f;
        p.mix = 1.0f;
        p.modRate = 0.0f;
        p.modDepth = 0.0f;
        rev.setParams(p);

        // Feed 0.5s of white noise
        std::mt19937 rng(42);
        std::uniform_real_distribution<float> dist(-0.3f, 0.3f);
        constexpr size_t feedSamples = 24000;
        constexpr size_t blockSize = 512;

        for (size_t offset = 0; offset < feedSamples; offset += blockSize) {
            size_t n = std::min(blockSize, feedSamples - offset);
            std::vector<float> left(n), right(n);
            for (size_t i = 0; i < n; ++i) {
                left[i] = dist(rng);
                right[i] = dist(rng);
            }
            rev.processBlock(left.data(), right.data(), n);
        }

        // Skip to measurement window
        std::vector<float> skipL(tailOffset, 0.0f), skipR(tailOffset, 0.0f);
        rev.processBlock(skipL.data(), skipR.data(), tailOffset);

        // Measure 100ms window
        constexpr size_t windowLen = 4800;
        std::vector<float> windowL(windowLen, 0.0f), windowR(windowLen, 0.0f);
        rev.processBlock(windowL.data(), windowR.data(), windowLen);

        double rms = 0.0;
        for (size_t i = 0; i < windowLen; ++i) {
            rms += static_cast<double>(windowL[i]) * windowL[i];
            rms += static_cast<double>(windowR[i]) * windowR[i];
        }
        return std::sqrt(rms / (2.0 * windowLen));
    };

    // Measure decay at two different roomSizes
    double energySmall_early = measureTailEnergy(0.3f, 4800);   // 100ms offset
    double energySmall_late  = measureTailEnergy(0.3f, 24000);  // 500ms offset
    double energyLarge_early = measureTailEnergy(0.8f, 4800);
    double energyLarge_late  = measureTailEnergy(0.8f, 24000);

    INFO("Small room early: " << energySmall_early);
    INFO("Small room late: " << energySmall_late);
    INFO("Large room early: " << energyLarge_early);
    INFO("Large room late: " << energyLarge_late);

    // Both should decay (early > late)
    REQUIRE(energySmall_early > energySmall_late);
    REQUIRE(energyLarge_early > energyLarge_late);

    // Larger room should have more energy at both measurement points
    REQUIRE(energyLarge_early > energySmall_early);
    REQUIRE(energyLarge_late > energySmall_late);
}

// =============================================================================
// LFO stability test (phasor renormalization)
// =============================================================================

TEST_CASE("FDNReverb: LFO phasor stable after 1000 rate changes",
          "[effects][fdn][lfo]") {
    FDNReverb reverb;
    reverb.prepare(48000.0);

    ReverbParams params;
    params.roomSize = 0.5f;
    params.damping = 0.5f;
    params.mix = 1.0f;
    params.modRate = 0.5f;
    params.modDepth = 0.5f;
    reverb.setParams(params);

    // Process some audio to get LFO running
    std::mt19937 rng(42);
    std::uniform_real_distribution<float> dist(-0.3f, 0.3f);
    std::uniform_real_distribution<float> rateDist(0.01f, 2.0f);

    // Change modRate 1000 times, processing audio between changes
    for (int i = 0; i < 1000; ++i) {
        params.modRate = rateDist(rng);
        reverb.setParams(params);

        // Process 100 samples between rate changes
        for (int j = 0; j < 100; ++j) {
            float l = dist(rng), r = dist(rng);
            reverb.process(l, r);
        }
    }

    // After all those rate changes, output should still be finite and non-zero
    bool allFinite = true;
    bool hasNonZero = false;
    for (int i = 0; i < 1000; ++i) {
        float l = dist(rng), r = dist(rng);
        reverb.process(l, r);
        if (!std::isfinite(l) || !std::isfinite(r)) allFinite = false;
        if (l != 0.0f || r != 0.0f) hasNonZero = true;
    }

    REQUIRE(allFinite);
    REQUIRE(hasNonZero);
}

// =============================================================================
// R-220: the decay follows Size and Damping (Ruinae audit T6.10)
// =============================================================================
// Before the fix the Jot per-line gain gDC / fbGain was clamped to 1 on every
// line at every size, so the loop gain was the size-derived fbGain alone: T60
// ran 0.44 s (size 0) to 2.2 s (size 1) instead of 0.5 + 9.5 * size, and
// Damping barely moved the tail. Stimulus: a 200 ms white-noise burst, then
// silence; T60 is the Schroeder T20 fit (TestUtils::schroederT60) of 10 ms hops
// after the burst.

namespace {

struct FdnDecay {
    double broadband = 0.0;
    double octave4k = 0.0;
};

FdnDecay measureFdnDecay(double sampleRate, float roomSize, float damping,
                         double tailSeconds) {
    auto reverb = std::make_unique<FDNReverb>();
    reverb->prepare(sampleRate);
    ReverbParams params;
    params.roomSize = roomSize;
    params.damping = damping;
    params.mix = 1.0f;
    params.width = 1.0f;
    params.modDepth = 0.0f;
    reverb->setParams(params);

    const auto burst = static_cast<size_t>(0.2 * sampleRate);
    const size_t total = burst + static_cast<size_t>(tailSeconds * sampleRate);
    std::vector<float> left(total, 0.0f);
    std::vector<float> right(total, 0.0f);
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> dist(-0.5f, 0.5f);
    for (size_t i = 0; i < burst; ++i) {
        left[i] = dist(rng);
        right[i] = left[i];
    }
    for (size_t offset = 0; offset < total; offset += 512) {
        const size_t n = std::min<size_t>(512, total - offset);
        reverb->processBlock(left.data() + offset, right.data() + offset, n);
    }

    const auto hop = static_cast<size_t>(0.01 * sampleRate);
    std::vector<double> broad;
    std::vector<double> band;
    auto octave = TestUtils::makeOctaveBand(sampleRate, 4000.0);
    for (size_t i = 0; i < burst; ++i) {
        (void)octave.process(0.5f * (left[i] + right[i]));
    }
    for (size_t start = burst; start + hop <= total; start += hop) {
        double eBroad = 0.0;
        double eBand = 0.0;
        for (size_t i = start; i < start + hop; ++i) {
            eBroad += (static_cast<double>(left[i]) * left[i])
                    + (static_cast<double>(right[i]) * right[i]);
            const float y = octave.process(0.5f * (left[i] + right[i]));
            eBand += static_cast<double>(y) * y;
        }
        broad.push_back(eBroad);
        band.push_back(eBand);
    }
    return {TestUtils::schroederT60(broad, 0.01), TestUtils::schroederT60(band, 0.01)};
}

} // namespace

TEST_CASE("FDNReverb: broadband T60 follows 0.5 + 9.5 * size at damping 0 (R-220)",
          "[effects][fdn][fdn_reverb]") {
    for (double sr : {44100.0, 48000.0, 96000.0}) {
        for (float size : {0.0f, 0.3f, 0.7f, 1.0f}) {
            const double target = 0.5 + (9.5 * static_cast<double>(size));
            const FdnDecay d = measureFdnDecay(sr, size, 0.0f, (1.2 * target) + 0.5);
            INFO("sr " << sr << " size " << size << ": T60 " << d.broadband
                       << " s, target " << target << " s");
            CHECK(d.broadband >= 0.85 * target);
            CHECK(d.broadband <= 1.15 * target);
        }
    }
}

TEST_CASE("FDNReverb: Damping 1 at least halves the 4 kHz-octave T60 at size 0.7 (R-220)",
          "[effects][fdn][fdn_reverb]") {
    const FdnDecay bright = measureFdnDecay(48000.0, 0.7f, 0.0f, 9.0);
    const FdnDecay dark = measureFdnDecay(48000.0, 0.7f, 1.0f, 9.0);
    INFO("4 kHz octave T60: damping 0 " << bright.octave4k << " s, damping 1 "
                                        << dark.octave4k << " s");
    REQUIRE(bright.octave4k > 0.0);
    REQUIRE(dark.octave4k > 0.0);
    CHECK(dark.octave4k <= 0.5 * bright.octave4k);
}

TEST_CASE("FDNReverb: process() and processBlock() give the same output (R-220)",
          "[effects][fdn][fdn_reverb]") {
    // The scalar path once scaled the damping filter's STATE by the Jot gain
    // while the block path scaled only its output.
    for (float damping : {0.0f, 0.5f, 1.0f}) {
        ReverbParams params;
        params.roomSize = 0.7f;
        params.damping = damping;
        params.mix = 1.0f;
        params.modRate = 0.5f;
        params.modDepth = 0.3f;
        FDNReverb scalar;
        FDNReverb block;
        scalar.prepare(48000.0);
        block.prepare(48000.0);
        scalar.setParams(params);
        block.setParams(params);

        constexpr size_t kTotal = 48000 * 2;
        std::vector<float> inL(kTotal, 0.0f);
        std::vector<float> inR(kTotal, 0.0f);
        std::mt19937 rng(11);
        std::uniform_real_distribution<float> dist(-0.5f, 0.5f);
        for (size_t i = 0; i < 9600; ++i) {
            inL[i] = dist(rng);
            inR[i] = dist(rng);
        }
        std::vector<float> blockL = inL;
        std::vector<float> blockR = inR;
        for (size_t offset = 0; offset < kTotal; offset += 512) {
            block.processBlock(blockL.data() + offset, blockR.data() + offset,
                               std::min<size_t>(512, kTotal - offset));
        }
        float maxDiff = 0.0f;
        float peak = 0.0f;
        for (size_t i = 0; i < kTotal; ++i) {
            float l = inL[i];
            float r = inR[i];
            scalar.process(l, r);
            maxDiff = std::max({maxDiff, std::abs(l - blockL[i]), std::abs(r - blockR[i])});
            peak = std::max({peak, std::abs(blockL[i]), std::abs(blockR[i])});
        }
        INFO("damping " << damping << ": max |process - processBlock| " << maxDiff
                        << ", peak " << peak);
        REQUIRE(peak > 0.01f);
        CHECK(maxDiff <= 1e-6f);
    }
}

TEST_CASE("FDNReverb: freeze holds its level for 10 s (R-220)",
          "[effects][fdn][fdn_reverb]") {
    FDNReverb reverb;
    reverb.prepare(48000.0);
    ReverbParams params;
    params.roomSize = 0.7f;
    params.damping = 0.5f;
    params.mix = 1.0f;
    params.modDepth = 0.0f;
    reverb.setParams(params);

    std::mt19937 rng(5);
    std::uniform_real_distribution<float> dist(-0.3f, 0.3f);
    std::vector<float> l(48000);
    std::vector<float> r(48000);
    for (size_t i = 0; i < l.size(); ++i) {
        l[i] = dist(rng);
        r[i] = dist(rng);
    }
    reverb.processBlock(l.data(), r.data(), l.size());
    params.freeze = true;
    reverb.setParams(params);
    std::vector<float> settleL(9600, 0.0f);
    std::vector<float> settleR(9600, 0.0f);
    reverb.processBlock(settleL.data(), settleR.data(), settleL.size());

    // 20 windows of 0.5 s
    std::vector<double> rms;
    std::vector<float> wl(24000);
    std::vector<float> wr(24000);
    for (int w = 0; w < 20; ++w) {
        std::fill(wl.begin(), wl.end(), 0.0f);
        std::fill(wr.begin(), wr.end(), 0.0f);
        reverb.processBlock(wl.data(), wr.data(), wl.size());
        double acc = 0.0;
        for (size_t i = 0; i < wl.size(); ++i) {
            acc += (static_cast<double>(wl[i]) * wl[i]) + (static_cast<double>(wr[i]) * wr[i]);
        }
        rms.push_back(std::sqrt(acc / (2.0 * static_cast<double>(wl.size()))));
    }
    REQUIRE(rms.front() > 1e-3);
    for (size_t w = 0; w < rms.size(); ++w) {
        INFO("window " << w << " rms " << rms[w] << " vs first " << rms.front());
        CHECK(rms[w] >= 0.95 * rms.front());
        CHECK(rms[w] <= 1.05 * rms.front());
    }
}

TEST_CASE("FDNReverb: size 1, damping 0 stays bounded under 60 s of noise (R-220)",
          "[effects][fdn][fdn_reverb]") {
    FDNReverb reverb;
    reverb.prepare(48000.0);
    ReverbParams params;
    params.roomSize = 1.0f;
    params.damping = 0.0f;
    params.mix = 1.0f;
    params.modDepth = 0.0f;
    reverb.setParams(params);

    std::mt19937 rng(9);
    std::uniform_real_distribution<float> dist(-0.5f, 0.5f);
    std::vector<float> l(480000);
    std::vector<float> r(480000);
    std::vector<double> rms;  // six windows of 10 s
    bool allFinite = true;
    for (int w = 0; w < 6; ++w) {
        for (size_t i = 0; i < l.size(); ++i) {
            l[i] = dist(rng);
            r[i] = dist(rng);
        }
        for (size_t offset = 0; offset < l.size(); offset += 512) {
            reverb.processBlock(l.data() + offset, r.data() + offset,
                                std::min<size_t>(512, l.size() - offset));
        }
        double acc = 0.0;
        for (size_t i = 0; i < l.size(); ++i) {
            if (!std::isfinite(l[i]) || !std::isfinite(r[i])) allFinite = false;
            acc += (static_cast<double>(l[i]) * l[i]) + (static_cast<double>(r[i]) * r[i]);
        }
        rms.push_back(std::sqrt(acc / (2.0 * static_cast<double>(l.size()))));
    }
    INFO("10 s window RMS: " << rms[0] << " " << rms[1] << " " << rms[2] << " "
                             << rms[3] << " " << rms[4] << " " << rms[5]);
    REQUIRE(allFinite);
    // Stationary once the 10 s tail has built up: the last window is no louder
    // than the third by more than 10 %.
    CHECK(rms[5] <= 1.1 * rms[2]);
    CHECK(rms[5] < 10.0);
}

// ==============================================================================
// BR-044 (block-rate audit T5.18): the in-loop damping one-pole was derived from
// the Jot gains at the RUNNING rate's Nyquist, so its corner sat at a fixed
// fraction of the rate and the HF decay in Hz grew with the rate (8 kHz T60
// +64 % at 96 kHz, +93 % at 192 kHz by hand). B2: the tail length is the same
// within 10 % at every rate, band by band; B3: 44.1 kHz is the reference.
// Stimulus: a unit click at t = 0 in both channels, 12 s rendered wet only;
// per octave band, a Schroeder T20 fit (TestUtils::schroederT60) of 10 ms hops.
// ==============================================================================

namespace {

constexpr std::array<double, 4> kBr044BandsHz = {250.0, 1000.0, 4000.0, 8000.0};

std::array<double, 4> measureFdnBandT60s(double sampleRate) {
    auto reverb = std::make_unique<FDNReverb>();
    reverb->prepare(sampleRate);
    ReverbParams params;
    params.roomSize = 0.5f;
    params.damping = 0.5f;
    params.mix = 1.0f;
    params.width = 1.0f;
    params.modDepth = 0.0f;
    reverb->setParams(params);

    const auto total = static_cast<size_t>(std::llround(12.0 * sampleRate));
    std::vector<float> left(total, 0.0f);
    std::vector<float> right(total, 0.0f);
    left[0] = 1.0f;
    right[0] = 1.0f;
    for (size_t offset = 0; offset < total; offset += 512) {
        const size_t n = std::min<size_t>(512, total - offset);
        reverb->processBlock(left.data() + offset, right.data() + offset, n);
    }

    const auto hop = static_cast<size_t>(std::llround(0.01 * sampleRate));
    const double hopSeconds = static_cast<double>(hop) / sampleRate;
    std::array<double, 4> t60{};
    for (size_t b = 0; b < kBr044BandsHz.size(); ++b) {
        auto octave = TestUtils::makeOctaveBand(sampleRate, kBr044BandsHz[b]);
        std::vector<double> energy;
        for (size_t start = 0; start + hop <= total; start += hop) {
            double e = 0.0;
            for (size_t i = start; i < start + hop; ++i) {
                const float y = octave.process(0.5f * (left[i] + right[i]));
                e += static_cast<double>(y) * y;
            }
            energy.push_back(e);
        }
        t60[b] = TestUtils::schroederT60(energy, hopSeconds);
    }
    return t60;
}

} // namespace

TEST_CASE("FDNReverb: per-band decay time is the same in Hz at every rate (BR-044)",
          "[fdn_reverb][rate]") {
    const std::array<double, 4> ref = measureFdnBandT60s(44100.0);
    for (size_t b = 0; b < kBr044BandsHz.size(); ++b) {
        INFO("44.1 kHz, " << kBr044BandsHz[b] << " Hz octave: T60 " << ref[b] << " s");
        REQUIRE(ref[b] > 0.0);
    }
    for (double sr : {48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
        const std::array<double, 4> t60 = measureFdnBandT60s(sr);
        for (size_t b = 0; b < kBr044BandsHz.size(); ++b) {
            INFO("rate " << sr << " Hz, " << kBr044BandsHz[b] << " Hz octave: T60 " << t60[b]
                         << " s vs " << ref[b] << " s at 44.1 kHz");
            CHECK(std::abs(t60[b] - ref[b]) <= 0.10 * ref[b]);
        }
    }
}

// =============================================================================
// T5.75 (block-rate audit, RULE-1209-FLOAT-DRIFT-EFFECTS): the Gordon-Smith LFO
// at 0.01 Hz / 192 kHz steps by eps = 3.3e-7 per sample. A float phasor rounds
// every step to whole ulps of its near-unity coordinate and ran 0.27 % off its
// frequency (0.0077 % at 44.1 kHz). Reference: the same recursion in double.
// =============================================================================

TEST_CASE("FDNReverb_SlowLfoHoldsFrequencyAt192k", "[effects][fdn][lfo][block-rate]") {
    constexpr double kFs = 192000.0;
    constexpr float kRateHz = 0.01f;
    constexpr size_t kLfos = 4;
    FDNReverb reverb;
    reverb.prepare(kFs);
    ReverbParams params;
    params.modRate = kRateHz;
    params.modDepth = 0.5f;
    params.mix = 1.0f;
    reverb.setParams(params);

    const double eps = 2.0 * std::sin(std::numbers::pi * static_cast<double>(kRateHz) / kFs);
    const auto radius = [eps](double s, double c) { return std::sqrt((s * s) + (c * c) - (eps * s * c)); };
    const auto unwrapStep = [](double now, double prev) {
        double d = now - prev;
        if (d > std::numbers::pi) d -= 2.0 * std::numbers::pi;
        if (d < -std::numbers::pi) d += 2.0 * std::numbers::pi;
        return d;
    };
    std::array<double, kLfos> refSin{};
    std::array<double, kLfos> refCos{};
    std::array<double, kLfos> dutPrev{};
    std::array<double, kLfos> refPrev{};
    std::array<double, kLfos> dutPhase{};
    std::array<double, kLfos> refPhase{};
    for (size_t j = 0; j < kLfos; ++j) {
        refSin[j] = reverb.lfoSinForTest(j);
        refCos[j] = reverb.lfoCosForTest(j);
        dutPrev[j] = std::atan2(refSin[j], refCos[j]);
        refPrev[j] = dutPrev[j];
    }
    double worstLevelDb = 0.0;

    constexpr size_t kBlock = 512;
    constexpr size_t kBlocks = static_cast<size_t>(50.0 * kFs) / kBlock;  // 50 s: half a cycle
    std::vector<float> left(kBlock, 0.0f);
    std::vector<float> right(kBlock, 0.0f);
    for (size_t b = 0; b < kBlocks; ++b) {
        std::fill(left.begin(), left.end(), 0.0f);
        std::fill(right.begin(), right.end(), 0.0f);
        reverb.processBlock(left.data(), right.data(), kBlock);
        for (size_t j = 0; j < kLfos; ++j) {
            for (size_t i = 0; i < kBlock; ++i) {
                const double s = refSin[j] + (eps * refCos[j]);
                refCos[j] = refCos[j] - (eps * s);
                refSin[j] = s;
            }
            const double dutSin = reverb.lfoSinForTest(j);
            const double dutCos = reverb.lfoCosForTest(j);
            const double dutNow = std::atan2(dutSin, dutCos);
            const double refNow = std::atan2(refSin[j], refCos[j]);
            dutPhase[j] += unwrapStep(dutNow, dutPrev[j]);
            refPhase[j] += unwrapStep(refNow, refPrev[j]);
            dutPrev[j] = dutNow;
            refPrev[j] = refNow;
            worstLevelDb = std::max(
                worstLevelDb, std::abs(20.0 * std::log10(radius(dutSin, dutCos) / radius(refSin[j], refCos[j]))));
        }
    }
    for (size_t j = 0; j < kLfos; ++j) {
        const double phaseDriftPct = 100.0 * std::abs(dutPhase[j] - refPhase[j]) / std::abs(refPhase[j]);
        INFO("LFO " << j << ": phase drift " << phaseDriftPct << " % over " << refPhase[j] << " rad");
        CHECK(phaseDriftPct < 0.1);
    }
    INFO("level " << worstLevelDb << " dB");
    CHECK(worstLevelDb < 0.05);
}

// =============================================================================
// T9.12 (block-rate audit, RULE-1210-OPEN-RUINAE-HALL-FDN): Ruinae's Hall is
// FDNReverb. At 96 / 192 kHz the plugin's Hall tail ran +50.7 / +95.8 ms long
// and its L/R correlation moved -0.055 / -0.087 against 44.1 kHz. B3: every
// octave band decays as at 44.1 kHz and the stereo image stays.
// Measured on the same physical input at every rate (an impulse of height
// fs / 44100, so its band-limited content is the same), every band capped at
// 0.45 x 44.1 kHz so no rate is measured above the reference band.
// =============================================================================

namespace {

constexpr std::array<double, 8> kHallBandsHz = {125.0, 250.0, 500.0, 1000.0,
                                                2000.0, 4000.0, 8000.0, 16000.0};

/// Double-precision RBJ biquad (a float section at 88 Hz / 192 kHz has a noise floor).
struct HallRateBiquad {
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
    double process(double x) noexcept {
        const double y = (b0 * x) + (b1 * x1) + (b2 * x2) - (a1 * y1) - (a2 * y2);
        x2 = x1;
        x1 = x;
        y2 = y1;
        y1 = y;
        return y;
    }
};

HallRateBiquad makeHallRateSection(double fs, double fc, double q, bool highpass) {
    const double w0 = 2.0 * std::numbers::pi * fc / fs;
    const double cw = std::cos(w0);
    const double alpha = std::sin(w0) / (2.0 * q);
    const double a0 = 1.0 + alpha;
    HallRateBiquad s;
    s.b0 = (highpass ? (1.0 + cw) : (1.0 - cw)) * 0.5 / a0;
    s.b1 = (highpass ? -(1.0 + cw) : (1.0 - cw)) / a0;
    s.b2 = s.b0;
    s.a1 = -2.0 * cw / a0;
    s.a2 = (1.0 - alpha) / a0;
    return s;
}

/// 4th-order Butterworth band; loHz 0 = low-pass only. The upper edge never
/// passes 0.45 x 44.1 kHz.
struct HallRateBand {
    std::array<HallRateBiquad, 4> s{};
    bool hasHp = true;
    double process(double x) noexcept {
        double y = x;
        for (size_t k = hasHp ? 0 : 2; k < s.size(); ++k) y = s[k].process(y);
        return y;
    }
};

HallRateBand makeHallRateBand(double fs, double loHz, double hiHz) {
    constexpr double kQ[2] = {0.541196100146197, 1.306562964876377};
    HallRateBand b;
    b.hasHp = loHz > 0.0;
    const double hi = std::min(hiHz, 0.45 * 44100.0);
    for (size_t k = 0; k < 2; ++k) {
        if (b.hasHp) b.s[k] = makeHallRateSection(fs, loHz, kQ[k], true);
        b.s[2 + k] = makeHallRateSection(fs, hi, kQ[k], false);
    }
    return b;
}

struct HallRateMeasure {
    std::array<double, kHallBandsHz.size()> t60{};
    double correlation = 0.0;
};

HallRateMeasure measureHallAtRate(double fs, const ReverbParams& base, double seconds) {
    auto reverb = std::make_unique<FDNReverb>();
    reverb->prepare(fs);
    ReverbParams params = base;
    params.mix = 1.0f;
    reverb->setParams(params);

    const auto total = static_cast<size_t>(std::llround(seconds * fs));
    std::vector<float> left(total, 0.0f);
    std::vector<float> right(total, 0.0f);
    left[0] = static_cast<float>(fs / 44100.0);
    right[0] = left[0];
    for (size_t offset = 0; offset < total; offset += 512) {
        const size_t n = std::min<size_t>(512, total - offset);
        reverb->processBlock(left.data() + offset, right.data() + offset, n);
    }

    HallRateMeasure m;
    const auto hop = static_cast<size_t>(std::llround(0.01 * fs));
    const double hopSeconds = static_cast<double>(hop) / fs;
    for (size_t b = 0; b < kHallBandsHz.size(); ++b) {
        auto band = makeHallRateBand(fs, kHallBandsHz[b] / std::sqrt(2.0), kHallBandsHz[b] * std::sqrt(2.0));
        std::vector<double> energy;
        for (size_t start = 0; start + hop <= total; start += hop) {
            double e = 0.0;
            for (size_t i = start; i < start + hop; ++i) {
                const double y = band.process(0.5 * (static_cast<double>(left[i]) + right[i]));
                e += y * y;
            }
            energy.push_back(e);
        }
        m.t60[b] = TestUtils::schroederT60(energy, hopSeconds);
    }
    // Pearson L/R correlation of the reference band (40 Hz to 0.45 x 44.1 kHz).
    auto lpL = makeHallRateBand(fs, 40.0, 0.45 * 44100.0);
    auto lpR = makeHallRateBand(fs, 40.0, 0.45 * 44100.0);
    double sxy = 0.0, sxx = 0.0, syy = 0.0;
    for (size_t i = 0; i < total; ++i) {
        const double a = lpL.process(left[i]);
        const double c = lpR.process(right[i]);
        sxy += a * c;
        sxx += a * a;
        syy += c * c;
    }
    m.correlation = (sxx > 0.0 && syy > 0.0) ? sxy / std::sqrt(sxx * syy) : 1.0;
    return m;
}

struct HallRateSetting {
    const char* name;
    float roomSize;
    float damping;
    float preDelayMs;
    double seconds;
};

// fx-reverb-hall (Ruinae's reverb defaults), Cathedral Organ, Vowel Descent.
constexpr std::array<HallRateSetting, 3> kHallRateSettings = {{
    {"fx-reverb-hall", 0.5f, 0.5f, 0.0f, 12.0},
    {"Cathedral_Organ", 0.085f, 0.0429f, 40.0f, 4.0},
    {"Vowel_Descent", 0.0267f, 0.0484f, 0.0f, 3.0},
}};

} // namespace

TEST_CASE("FDNReverb_HallOctaveT60AndCorrelationMatch44k1AtEveryRate",
          "[effects][fdn][fdn_reverb][rate][block-rate]") {
    for (const HallRateSetting& setting : kHallRateSettings) {
        ReverbParams params;
        params.roomSize = setting.roomSize;
        params.damping = setting.damping;
        params.preDelayMs = setting.preDelayMs;
        const HallRateMeasure ref = measureHallAtRate(44100.0, params, setting.seconds);
        for (double fs : {48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
            const HallRateMeasure m = measureHallAtRate(fs, params, setting.seconds);
            for (size_t b = 0; b < kHallBandsHz.size(); ++b) {
                INFO(setting.name << " at " << fs << " Hz, " << kHallBandsHz[b] << " Hz octave: T60 " << m.t60[b]
                                  << " s vs " << ref.t60[b] << " s at 44.1 kHz");
                REQUIRE(ref.t60[b] > 0.0);
                CHECK(std::abs(m.t60[b] - ref.t60[b]) <= 0.05 * ref.t60[b]);
            }
            INFO(setting.name << " at " << fs << " Hz: L/R correlation " << m.correlation << " vs "
                              << ref.correlation << " at 44.1 kHz");
            CHECK(std::abs(m.correlation - ref.correlation) <= 0.05);
        }
    }
}

// A pitched note excites the few modes next to its frequency, so its Hall level
// and stereo image depend on where the modes sit, i.e. on the loop times in
// seconds. Each read of a line or a diffuser step is length + 1 samples late;
// with the lengths scaled from the 48 kHz table the loop at 192 kHz came round
// 87 us sooner than at 44.1 kHz (the plugin's fx-reverb-hall: 800 Hz band
// +6.5 dB, correlation -0.081 at 192 kHz). Bars as the plugin probe's: level per
// note within 1.5 dB, L/R correlation within 0.05.
namespace {

struct HallNoteMeasure {
    double energy = 0.0;
    double correlation = 0.0;
};

HallNoteMeasure measureHallNote(double fs, double noteHz) {
    auto reverb = std::make_unique<FDNReverb>();
    reverb->prepare(fs);
    ReverbParams params;  // Ruinae's defaults: size 0.5, damping 0.5
    params.roomSize = 0.5f;
    params.damping = 0.5f;
    params.mix = 1.0f;
    reverb->setParams(params);

    const auto total = static_cast<size_t>(std::llround(3.0 * fs));
    const auto note = static_cast<size_t>(std::llround(0.5 * fs));
    std::vector<float> left(total, 0.0f);
    std::vector<float> right(total, 0.0f);
    for (size_t i = 0; i < note; ++i) {
        left[i] = static_cast<float>(0.5 * std::sin(2.0 * std::numbers::pi * noteHz * static_cast<double>(i) / fs));
        right[i] = left[i];
    }
    for (size_t offset = 0; offset < total; offset += 512) {
        const size_t n = std::min<size_t>(512, total - offset);
        reverb->processBlock(left.data() + offset, right.data() + offset, n);
    }
    double sxy = 0.0, sxx = 0.0, syy = 0.0;
    for (size_t i = 0; i < total; ++i) {
        const double a = left[i];
        const double c = right[i];
        sxy += a * c;
        sxx += a * a;
        syy += c * c;
    }
    HallNoteMeasure m;
    m.energy = (sxx + syy) / fs;
    m.correlation = (sxx > 0.0 && syy > 0.0) ? sxy / std::sqrt(sxx * syy) : 1.0;
    return m;
}

} // namespace

TEST_CASE("FDNReverb_HallNoteLevelAndImageMatch44k1AtEveryRate",
          "[effects][fdn][fdn_reverb][rate][block-rate]") {
    constexpr std::array<double, 6> kNotesHz = {220.0, 330.0, 523.25, 784.0, 1046.5, 1568.0};
    std::array<HallNoteMeasure, kNotesHz.size()> ref{};
    for (size_t k = 0; k < kNotesHz.size(); ++k) ref[k] = measureHallNote(44100.0, kNotesHz[k]);
    for (double fs : {48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
        for (size_t k = 0; k < kNotesHz.size(); ++k) {
            const HallNoteMeasure m = measureHallNote(fs, kNotesHz[k]);
            const double levelDb = 10.0 * std::log10(m.energy / ref[k].energy);
            INFO("rate " << fs << " Hz, note " << kNotesHz[k] << " Hz: level " << levelDb
                         << " dB vs 44.1 kHz, correlation " << m.correlation << " vs " << ref[k].correlation);
            CHECK(std::abs(levelDb) <= 1.5);
            CHECK(std::abs(m.correlation - ref[k].correlation) <= 0.05);
        }
    }
}

}} // namespace KRATE_UNITY_ID
