// ==============================================================================
// Distortion Adapter Unit Tests
// ==============================================================================
// Tests for the unified distortion interface per spec.md requirements.
//
// Test-First Development (Constitution Principle XII):
// These tests are written BEFORE the full implementation. They will FAIL
// until each distortion type is properly integrated in subsequent phases.
//
// Reference: specs/003-distortion-integration/spec.md section 6
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "dsp/band_processor.h"
#include "dsp/distortion_adapter.h"
#include "dsp/distortion_types.h"
#include "dsp/morph_engine.h"
#include "dsp/morph_node.h"

#include <algorithm>
#include <cmath>
#include <array>
#include <cstdio>
#include <memory>
#include <numbers>
#include <set>
#include <vector>

using namespace Disrumpo;
using Catch::Approx;

// =============================================================================
// Test Constants
// =============================================================================

constexpr double kTestSampleRate = 44100.0;
constexpr int kTestBlockSize = 512;

/// Drive re-stage (user ruling 2026-11-10): the level-dependent types run 8x (18.06 dB) hotter
/// into their shapers and 8x lower after them. An input scaled by this runs every re-staged
/// shaper exactly as before the re-stage, its output 18.06 dB lower.
constexpr float kOldStagingScale = 0.125f;

// =============================================================================
// UT-DI-001: All 26 types produce non-zero output
// =============================================================================

TEST_CASE("UT-DI-001: All distortion types produce non-zero output", "[distortion][unit]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    // Set up non-zero drive to ensure processing occurs
    DistortionCommonParams commonParams;
    commonParams.drive = 3.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    // Test with a sine sample (non-DC, non-zero). Re-baselined (drive re-stage, user ruling
    // 2026-11-10): 0.5 x kOldStagingScale, so every shaper sees the input it saw before; at 0.5
    // the re-staged SineFold met a fold null and output exactly 0 for all 20 samples
    const float testSignal = 0.5f * kOldStagingScale;

    for (int i = 0; i < static_cast<int>(DistortionType::COUNT); ++i) {
        auto type = static_cast<DistortionType>(i);
        adapter.setType(type);

        // Reset to clear any state from previous type
        adapter.reset();

        // Process many samples to get past any initial transients
        // FeedbackDist needs time to accumulate signal in its delay line
        // Spectral needs full FFT block before output appears (latency = fftSize)
        // Granular may also need time to accumulate grains
        float output = 0.0f;
        bool anyNonZero = false;
        int numSamples = 20;
        if (type == DistortionType::FeedbackDist) {
            numSamples = 500;
        } else if (type == DistortionType::Spectral || type == DistortionType::Granular) {
            // These are block-based with internal latency - need more samples
            numSamples = 4096;  // Process full FFT block worth of samples
        }

        for (int j = 0; j < numSamples; ++j) {
            output = adapter.process(testSignal);
            if (output != 0.0f) {
                anyNonZero = true;
            }
        }

        CAPTURE(getTypeName(type));
        CAPTURE(i);
        REQUIRE(anyNonZero);
    }
}

// =============================================================================
// UT-DI-002: Type switching produces different outputs
// =============================================================================

TEST_CASE("UT-DI-002: Type switching activates correct processor", "[distortion][unit]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 1.5f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    // Re-baselined (drive re-stage, user ruling 2026-11-10): 0.3 x kOldStagingScale; at 0.3 the
    // re-staged SoftClip and HardClip both sat at their ceiling (0.124999 each)
    const float testSignal = 0.3f * kOldStagingScale;

    // SoftClip vs HardClip should produce different outputs
    adapter.setType(DistortionType::SoftClip);
    adapter.reset();
    float softOutput = 0.0f;
    for (int i = 0; i < 10; ++i) {
        softOutput = adapter.process(testSignal);
    }

    adapter.setType(DistortionType::HardClip);
    adapter.reset();
    float hardOutput = 0.0f;
    for (int i = 0; i < 10; ++i) {
        hardOutput = adapter.process(testSignal);
    }

    CAPTURE(softOutput);
    CAPTURE(hardOutput);
    REQUIRE(softOutput != Approx(hardOutput).margin(0.001f));
}

// =============================================================================
// UT-DI-010: Block-based latency reporting
// =============================================================================

TEST_CASE("UT-DI-010: Block-based types report latency > 0", "[distortion][unit]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    SECTION("Sample-accurate types report 0 latency") {
        adapter.setType(DistortionType::SoftClip);
        REQUIRE(adapter.getProcessingLatency() == 0);

        adapter.setType(DistortionType::Bitcrush);
        REQUIRE(adapter.getProcessingLatency() == 0);

        adapter.setType(DistortionType::Fuzz);
        REQUIRE(adapter.getProcessingLatency() == 0);
    }

    SECTION("Spectral type reports its FFT size - 1") {
        // T2.10: SpectralDistortion returns a frame's first output on the call that
        // completes the frame (measured impulse delay 511 / 2047 / 4095)
        adapter.setType(DistortionType::Spectral);
        REQUIRE(adapter.getProcessingLatency() == adapter.getParams().fftSize - 1);
    }

    SECTION("Granular type reports 0: grains read the newest input") {
        // T2.10: measured impulse delay 0 at grain position 0 and position variance 0;
        // position and its jitter are effect delays, not a latency
        adapter.setType(DistortionType::Granular);
        REQUIRE(adapter.getProcessingLatency() == 0);
    }
}

// =============================================================================
// Saturation Category Tests (Phase 3)
// =============================================================================

TEST_CASE("Saturation types produce distinct output from input", "[distortion][saturation]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 3.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    const float testSignal = 0.8f;

    SECTION("SoftClip produces different output than input") {
        adapter.setType(DistortionType::SoftClip);
        adapter.reset();
        float output = 0.0f;
        for (int i = 0; i < 10; ++i) {
            output = adapter.process(testSignal);
        }
        // With drive=3, the output should be saturated differently than linear
        REQUIRE(output != Approx(testSignal * commonParams.drive).margin(0.01f));
    }

    SECTION("HardClip produces different output than input") {
        adapter.setType(DistortionType::HardClip);
        adapter.reset();
        float output = 0.0f;
        for (int i = 0; i < 10; ++i) {
            output = adapter.process(testSignal);
        }
        REQUIRE(output != Approx(testSignal * commonParams.drive).margin(0.01f));
    }

    SECTION("Tube produces different output than input") {
        adapter.setType(DistortionType::Tube);
        adapter.reset();
        float output = 0.0f;
        for (int i = 0; i < 10; ++i) {
            output = adapter.process(testSignal);
        }
        REQUIRE(output != Approx(testSignal * commonParams.drive).margin(0.01f));
    }

    SECTION("Tape produces different output than input") {
        adapter.setType(DistortionType::Tape);
        adapter.reset();
        float output = 0.0f;
        for (int i = 0; i < 10; ++i) {
            output = adapter.process(testSignal);
        }
        REQUIRE(output != Approx(testSignal * commonParams.drive).margin(0.01f));
    }

    SECTION("Fuzz produces different output than input") {
        adapter.setType(DistortionType::Fuzz);
        adapter.reset();
        float output = 0.0f;
        for (int i = 0; i < 10; ++i) {
            output = adapter.process(testSignal);
        }
        REQUIRE(output != Approx(testSignal * commonParams.drive).margin(0.01f));
    }

    SECTION("AsymmetricFuzz produces different output than input") {
        adapter.setType(DistortionType::AsymmetricFuzz);
        adapter.reset();
        float output = 0.0f;
        for (int i = 0; i < 10; ++i) {
            output = adapter.process(testSignal);
        }
        REQUIRE(output != Approx(testSignal * commonParams.drive).margin(0.01f));
    }
}

TEST_CASE("AsymmetricFuzz responds to bias parameter", "[distortion][saturation]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 3.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    adapter.setType(DistortionType::AsymmetricFuzz);

    const float testSignal = 0.5f;

    // Bias = 0.0
    DistortionParams params;
    params.bias = 0.0f;
    adapter.setParams(params);
    adapter.reset();

    float outputBias0 = 0.0f;
    for (int i = 0; i < 20; ++i) {
        outputBias0 = adapter.process(testSignal);
    }

    // Bias = 0.5
    params.bias = 0.5f;
    adapter.setParams(params);
    adapter.reset();

    float outputBias05 = 0.0f;
    for (int i = 0; i < 20; ++i) {
        outputBias05 = adapter.process(testSignal);
    }

    CAPTURE(outputBias0);
    CAPTURE(outputBias05);
    REQUIRE(outputBias0 != Approx(outputBias05).margin(0.001f));
}

TEST_CASE("Formant Vowel Select picks the vowel and Blend moves toward a neighbour", "[distortion][formant]") {
    // The adapter set the vowel and then the vowel blend, and blend mode wins: Blend alone (x 4)
    // chose the vowel and Vowel Select did nothing. Blend is now centred on the selected vowel
    // (0.5 = that vowel, 0 = the previous, 1 = the next along A E I O U), so I at Blend 0.5 is
    // E at Blend 1, and unlike A at Blend 0.5.
    const auto render = [](int vowel, float blend) {
        DistortionAdapter adapter;
        adapter.prepare(kTestSampleRate, kTestBlockSize);
        DistortionCommonParams common;
        common.drive = 2.0f;
        common.mix = 1.0f;
        common.toneHz = 8000.0f;
        adapter.setCommonParams(common);
        adapter.setType(DistortionType::Formant);
        DistortionParams params;
        params.vowelSelect = vowel;
        params.formantBlend = blend;
        adapter.setParams(params);
        adapter.reset();
        std::vector<float> out(8820);
        for (size_t i = 0; i < out.size(); ++i) {
            out[i] = adapter.process(0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 220.0 *
                                                                         static_cast<double>(i) / kTestSampleRate)));
        }
        return out;
    };
    const auto rmsDiff = [](const std::vector<float>& a, const std::vector<float>& b) {
        double e = 0.0;
        double d = 0.0;
        for (size_t i = 4410; i < a.size(); ++i) {
            e += static_cast<double>(a[i]) * a[i];
            d += (static_cast<double>(a[i]) - b[i]) * (static_cast<double>(a[i]) - b[i]);
        }
        return 10.0 * std::log10(std::max(d, 1e-30) / std::max(e, 1e-30));
    };
    const auto iCentred = render(2, 0.5f);
    CHECK(rmsDiff(iCentred, render(0, 0.5f)) > -20.0);   // I is not A
    CHECK(rmsDiff(iCentred, render(1, 1.0f)) < -100.0);  // I is E blended fully to the next vowel
    CHECK(rmsDiff(iCentred, render(3, 0.0f)) < -100.0);  // ...and O blended fully to the previous
    CHECK(rmsDiff(render(4, 0.5f), render(4, 1.0f)) < -100.0);  // U has no next vowel
}

// =============================================================================
// Wavefold Category Tests (Phase 4)
// =============================================================================

TEST_CASE("Wavefold types produce distinct output from input", "[distortion][wavefold]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 2.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    const float testSignal = 0.7f;

    SECTION("SineFold") {
        adapter.setType(DistortionType::SineFold);
        adapter.reset();
        float output = 0.0f;
        for (int i = 0; i < 10; ++i) {
            output = adapter.process(testSignal);
        }
        REQUIRE(output != Approx(testSignal * commonParams.drive).margin(0.01f));
    }

    SECTION("TriangleFold") {
        adapter.setType(DistortionType::TriangleFold);
        adapter.reset();
        float output = 0.0f;
        for (int i = 0; i < 10; ++i) {
            output = adapter.process(testSignal);
        }
        REQUIRE(output != Approx(testSignal * commonParams.drive).margin(0.01f));
    }

    SECTION("SergeFold") {
        adapter.setType(DistortionType::SergeFold);
        adapter.reset();
        float output = 0.0f;
        for (int i = 0; i < 10; ++i) {
            output = adapter.process(testSignal);
        }
        REQUIRE(output != Approx(testSignal * commonParams.drive).margin(0.01f));
    }
}

TEST_CASE("Wavefold folds parameter changes output", "[distortion][wavefold]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 2.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    adapter.setType(DistortionType::SineFold);

    const float testSignal = 0.5f;

    // Folds = 1
    DistortionParams params;
    params.folds = 1.0f;
    adapter.setParams(params);
    adapter.reset();

    float outputFolds1 = 0.0f;
    for (int i = 0; i < 20; ++i) {
        outputFolds1 = adapter.process(testSignal);
    }

    // Folds = 4
    params.folds = 4.0f;
    adapter.setParams(params);
    adapter.reset();

    float outputFolds4 = 0.0f;
    for (int i = 0; i < 20; ++i) {
        outputFolds4 = adapter.process(testSignal);
    }

    CAPTURE(outputFolds1);
    CAPTURE(outputFolds4);
    REQUIRE(outputFolds1 != Approx(outputFolds4).margin(0.001f));
}

TEST_CASE("SergeFold model parameter changes output", "[distortion][wavefold]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 2.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    adapter.setType(DistortionType::SergeFold);

    const float testSignal = 0.5f;

    // Model 0 (Serge/Sine)
    DistortionParams params;
    params.folds = 3.0f;
    params.foldModel = 0;
    adapter.setParams(params);
    adapter.reset();

    float outputModel0 = 0.0f;
    for (int i = 0; i < 20; ++i) {
        outputModel0 = adapter.process(testSignal);
    }

    // Model 1 (Simple/Triangle)
    params.foldModel = 1;
    adapter.setParams(params);
    adapter.reset();

    float outputModel1 = 0.0f;
    for (int i = 0; i < 20; ++i) {
        outputModel1 = adapter.process(testSignal);
    }

    // Model 3 (Lockhart)
    params.foldModel = 3;
    adapter.setParams(params);
    adapter.reset();

    float outputModel3 = 0.0f;
    for (int i = 0; i < 20; ++i) {
        outputModel3 = adapter.process(testSignal);
    }

    CAPTURE(outputModel0);
    CAPTURE(outputModel1);
    CAPTURE(outputModel3);
    // At least two of the three models should produce different output
    bool anyDifferent = (outputModel0 != Approx(outputModel1).margin(0.001f)) ||
                        (outputModel0 != Approx(outputModel3).margin(0.001f)) ||
                        (outputModel1 != Approx(outputModel3).margin(0.001f));
    REQUIRE(anyDifferent);
}

TEST_CASE("SineFold bias parameter changes output", "[distortion][wavefold]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 2.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    adapter.setType(DistortionType::SineFold);

    const float testSignal = 0.5f;

    // Bias = 0 (centered)
    DistortionParams params;
    params.folds = 3.0f;
    params.bias = 0.0f;
    adapter.setParams(params);
    adapter.reset();

    float outputNoBias = 0.0f;
    for (int i = 0; i < 20; ++i) {
        outputNoBias = adapter.process(testSignal);
    }

    // Bias = 0.5 (shifted)
    params.bias = 0.5f;
    adapter.setParams(params);
    adapter.reset();

    float outputWithBias = 0.0f;
    for (int i = 0; i < 20; ++i) {
        outputWithBias = adapter.process(testSignal);
    }

    CAPTURE(outputNoBias);
    CAPTURE(outputWithBias);
    REQUIRE(outputNoBias != Approx(outputWithBias).margin(0.001f));
}

TEST_CASE("SineFold shape parameter changes output", "[distortion][wavefold]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 2.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    adapter.setType(DistortionType::SineFold);

    const float testSignal = 0.5f;

    // Shape = 0 (pure sine fold)
    DistortionParams params;
    params.folds = 3.0f;
    params.shape = 0.0f;
    adapter.setParams(params);
    adapter.reset();

    float outputShape0 = 0.0f;
    for (int i = 0; i < 20; ++i) {
        outputShape0 = adapter.process(testSignal);
    }

    // Shape = 1 (pure triangle fold)
    params.shape = 1.0f;
    adapter.setParams(params);
    adapter.reset();

    float outputShape1 = 0.0f;
    for (int i = 0; i < 20; ++i) {
        outputShape1 = adapter.process(testSignal);
    }

    CAPTURE(outputShape0);
    CAPTURE(outputShape1);
    REQUIRE(outputShape0 != Approx(outputShape1).margin(0.001f));
}

TEST_CASE("SineFold smooth parameter changes output", "[distortion][wavefold]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 3.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    adapter.setType(DistortionType::SineFold);

    // Use a varying signal to make the lowpass filter audible
    // Process a burst of samples with alternating values to create HF content
    DistortionParams params;
    params.folds = 5.0f;
    params.smoothness = 0.0f;
    adapter.setParams(params);
    adapter.reset();

    // Process alternating samples to generate high harmonics
    float sumNoSmooth = 0.0f;
    for (int i = 0; i < 200; ++i) {
        float sig = 0.5f * std::sin(2.0f * std::numbers::pi_v<float> * 1000.0f * static_cast<float>(i) / 44100.0f);
        float out = adapter.process(sig);
        sumNoSmooth += out * out;  // Energy measure
    }

    // Smooth = 1 (heavy lowpass)
    params.smoothness = 1.0f;
    adapter.setParams(params);
    adapter.reset();

    float sumSmooth = 0.0f;
    for (int i = 0; i < 200; ++i) {
        float sig = 0.5f * std::sin(2.0f * std::numbers::pi_v<float> * 1000.0f * static_cast<float>(i) / 44100.0f);
        float out = adapter.process(sig);
        sumSmooth += out * out;
    }

    CAPTURE(sumNoSmooth);
    CAPTURE(sumSmooth);
    // Heavy smoothing should reduce total energy (lowpass attenuates harmonics)
    REQUIRE(sumNoSmooth != Approx(sumSmooth).margin(0.01f));
}

TEST_CASE("TriangleFold angle parameter changes output", "[distortion][wavefold]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 2.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    adapter.setType(DistortionType::TriangleFold);

    const float testSignal = 0.5f;

    // Angle = 0 (pure triangle fold)
    DistortionParams params;
    params.folds = 3.0f;
    params.angle = 0.0f;
    adapter.setParams(params);
    adapter.reset();

    float outputAngle0 = 0.0f;
    for (int i = 0; i < 20; ++i) {
        outputAngle0 = adapter.process(testSignal);
    }

    // Angle = 1 (pure sine fold)
    params.angle = 1.0f;
    adapter.setParams(params);
    adapter.reset();

    float outputAngle1 = 0.0f;
    for (int i = 0; i < 20; ++i) {
        outputAngle1 = adapter.process(testSignal);
    }

    CAPTURE(outputAngle0);
    CAPTURE(outputAngle1);
    REQUIRE(outputAngle0 != Approx(outputAngle1).margin(0.001f));
}

// =============================================================================
// Rectify Category Tests (Phase 4)
// =============================================================================

TEST_CASE("FullRectify smooth parameter changes output", "[distortion][rectify]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 1.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    adapter.setType(DistortionType::FullRectify);

    // No smooth — process alternating signal to create HF content from rectification
    DistortionParams params;
    params.smoothness = 0.0f;
    params.dcBlock = false;  // Disable DC block so it doesn't mask differences
    adapter.setParams(params);
    adapter.reset();

    float sumNoSmooth = 0.0f;
    for (int i = 0; i < 200; ++i) {
        float sig = 0.5f * std::sin(2.0f * std::numbers::pi_v<float> * 1000.0f * static_cast<float>(i) / 44100.0f);
        float out = adapter.process(sig);
        sumNoSmooth += out * out;
    }

    // Heavy smooth
    params.smoothness = 1.0f;
    adapter.setParams(params);
    adapter.reset();

    float sumSmooth = 0.0f;
    for (int i = 0; i < 200; ++i) {
        float sig = 0.5f * std::sin(2.0f * std::numbers::pi_v<float> * 1000.0f * static_cast<float>(i) / 44100.0f);
        float out = adapter.process(sig);
        sumSmooth += out * out;
    }

    CAPTURE(sumNoSmooth);
    CAPTURE(sumSmooth);
    REQUIRE(sumNoSmooth != Approx(sumSmooth).margin(0.01f));
}

TEST_CASE("FullRectify dcBlock toggle affects output", "[distortion][rectify]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 1.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    adapter.setType(DistortionType::FullRectify);

    // DC block ON — rectification creates DC offset, blocker removes it
    DistortionParams params;
    params.dcBlock = true;
    adapter.setParams(params);
    adapter.reset();

    float sumDCBlockOn = 0.0f;
    for (int i = 0; i < 500; ++i) {
        float sig = 0.5f * std::sin(2.0f * std::numbers::pi_v<float> * 200.0f * static_cast<float>(i) / 44100.0f);
        sumDCBlockOn += adapter.process(sig);
    }

    // DC block OFF — DC offset remains in output
    params.dcBlock = false;
    adapter.setParams(params);
    adapter.reset();

    float sumDCBlockOff = 0.0f;
    for (int i = 0; i < 500; ++i) {
        float sig = 0.5f * std::sin(2.0f * std::numbers::pi_v<float> * 200.0f * static_cast<float>(i) / 44100.0f);
        sumDCBlockOff += adapter.process(sig);
    }

    CAPTURE(sumDCBlockOn);
    CAPTURE(sumDCBlockOff);
    // With DC block off, sum should be higher (positive DC offset not removed)
    REQUIRE(std::abs(sumDCBlockOn) < std::abs(sumDCBlockOff));
}

TEST_CASE("FullRectify output is always >= 0 for negative input", "[distortion][rectify]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 1.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    adapter.setType(DistortionType::FullRectify);
    adapter.reset();

    // Process negative input samples
    for (int i = 0; i < 100; ++i) {
        float negativeInput = -0.5f - (static_cast<float>(i) * 0.001f);
        float output = adapter.process(negativeInput);
        REQUIRE(output >= -0.01f); // Allow small tolerance for DC blocker settling
    }
}

TEST_CASE("HalfRectify output is always >= 0", "[distortion][rectify]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 1.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    adapter.setType(DistortionType::HalfRectify);
    adapter.reset();

    // Process negative input samples
    for (int i = 0; i < 100; ++i) {
        float negativeInput = -0.5f - (static_cast<float>(i) * 0.001f);
        float output = adapter.process(negativeInput);
        REQUIRE(output >= -0.01f); // Allow small tolerance for DC blocker settling
    }
}

TEST_CASE("UT-DI-006: Rectify DC component < 0.01 after DC blocker processing", "[distortion][rectify]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 1.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    SECTION("FullRectify DC removal") {
        adapter.setType(DistortionType::FullRectify);
        adapter.reset();

        // Let the DC blocker settle first with some warm-up samples
        for (int i = 0; i < 500; ++i) {
            float input = (i % 2 == 0) ? 0.5f : -0.5f;
            (void)adapter.process(input);
        }

        // Now measure DC after settling
        float dcSum = 0.0f;
        const int numSamples = 2000;

        // Alternate positive/negative input (like a sine wave at 0.5 amplitude)
        for (int i = 0; i < numSamples; ++i) {
            float input = (i % 2 == 0) ? 0.5f : -0.5f;
            float output = adapter.process(input);
            dcSum += output;
        }

        float dcComponent = dcSum / static_cast<float>(numSamples);
        CAPTURE(dcComponent);
        REQUIRE(std::abs(dcComponent) < 0.1f); // Reasonable tolerance after settling
    }

    SECTION("HalfRectify DC removal") {
        adapter.setType(DistortionType::HalfRectify);
        adapter.reset();

        // Let the DC blocker settle first with some warm-up samples
        for (int i = 0; i < 500; ++i) {
            float input = (i % 2 == 0) ? 0.5f : -0.5f;
            (void)adapter.process(input);
        }

        float dcSum = 0.0f;
        const int numSamples = 2000;

        for (int i = 0; i < numSamples; ++i) {
            float input = (i % 2 == 0) ? 0.5f : -0.5f;
            float output = adapter.process(input);
            dcSum += output;
        }

        float dcComponent = dcSum / static_cast<float>(numSamples);
        CAPTURE(dcComponent);
        REQUIRE(std::abs(dcComponent) < 0.1f);
    }
}

// =============================================================================
// Digital Category Tests (Phase 5)
// =============================================================================

TEST_CASE("Digital types produce non-passthrough output", "[distortion][digital]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 2.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    const float testSignal = 0.5f;

    SECTION("Bitcrush") {
        adapter.setType(DistortionType::Bitcrush);

        DistortionParams params;
        params.bitDepth = 2.0f;  // 2-bit for extreme quantization
        adapter.setParams(params);
        adapter.reset();

        // Use 0.37 to avoid landing on a quantization boundary after drive scaling
        const float bcSignal = 0.37f;
        float output = 0.0f;
        for (int i = 0; i < 10; ++i) {
            output = adapter.process(bcSignal);
        }
        REQUIRE(output != Approx(bcSignal * commonParams.drive).margin(0.01f));
    }

    SECTION("SampleReduce") {
        adapter.setType(DistortionType::SampleReduce);

        DistortionParams params;
        params.sampleRateRatio = 4.0f;
        adapter.setParams(params);
        adapter.reset();

        float output = 0.0f;
        for (int i = 0; i < 10; ++i) {
            output = adapter.process(testSignal);
        }
        // Sample reduction holds values, so may not be exactly input*drive
        REQUIRE(output != 0.0f);
    }

    SECTION("BitwiseMangler") {
        adapter.setType(DistortionType::BitwiseMangler);

        DistortionParams params;
        params.bitwiseOp = 0;  // XorPattern
        params.bitwisePattern = 0.5f;
        adapter.setParams(params);
        adapter.reset();

        float output = 0.0f;
        for (int i = 0; i < 10; ++i) {
            output = adapter.process(testSignal);
        }
        REQUIRE(output != 0.0f);
    }
}

TEST_CASE("Bitcrush bitDepth parameter changes output", "[distortion][digital]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 1.0f;  // No drive scaling so we can see quantization effects
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    adapter.setType(DistortionType::Bitcrush);

    // Use a signal value that will show quantization differences
    // With 4-bit quantization (16 levels), steps are 2/16 = 0.125
    // With 16-bit quantization (65536 levels), steps are much finer
    // Use 0.37 which is not on a 4-bit boundary
    const float testSignal = 0.37f;

    // bitDepth = 16 (high quality)
    DistortionParams params;
    params.bitDepth = 16.0f;
    adapter.setParams(params);
    adapter.reset();

    float output16 = 0.0f;
    for (int i = 0; i < 20; ++i) {
        output16 = adapter.process(testSignal);
    }

    // bitDepth = 2 (extreme lo-fi) — only 4 quantization levels
    params.bitDepth = 2.0f;
    adapter.setParams(params);
    adapter.reset();

    float output2 = 0.0f;
    for (int i = 0; i < 20; ++i) {
        output2 = adapter.process(testSignal);
    }

    CAPTURE(output16);
    CAPTURE(output2);
    // With 2-bit (4 levels), 0.37 quantizes to 0.5 (halfLevels=2, round(0.74)=1, 1/2=0.5)
    // With 16-bit, 0.37 stays close to 0.37
    REQUIRE(output16 != Approx(output2).margin(0.01f));
}

// ==============================================================================
// Bitcrush shape-slot-to-DSP integration test
// Exercises the same mapShapeSlotsToParams mapping that the processor uses
// when the UI sends Band.NodeShape0-3 parameter changes.
// ==============================================================================
TEST_CASE("Bitcrush shape slot mapping produces audible changes", "[distortion][digital][integration]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 1.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);
    adapter.setType(DistortionType::Bitcrush);

    const float testSignal = 0.37f;

    // Helper: replicate mapShapeSlotsToParams for Bitcrush, then set on adapter
    auto applyBitcrushSlots = [&](float slot0, float slot1, float slot2, float slot3) {
        DistortionParams p;
        p.bitDepth = 4.0f + slot0 * 12.0f;       // [0,1] -> [4,16]
        p.dither = slot1;
        p.bitcrushMode = static_cast<int>(slot2 * 1.0f + 0.5f);
        p.jitter = slot3;
        adapter.setParams(p);
    };

    auto processNSamples = [&](float input, int n) {
        float out = 0.0f;
        for (int i = 0; i < n; ++i) out = adapter.process(input);
        return out;
    };

    SECTION("Bits knob (Shape0) changes output") {
        // Slot0 = 0.0 → bitDepth = 4 (very lo-fi)
        applyBitcrushSlots(0.0f, 0.0f, 0.0f, 0.0f);
        adapter.reset();
        float outputLoBits = processNSamples(testSignal, 20);

        // Slot0 = 1.0 → bitDepth = 16 (transparent)
        applyBitcrushSlots(1.0f, 0.0f, 0.0f, 0.0f);
        adapter.reset();
        float outputHiBits = processNSamples(testSignal, 20);

        CAPTURE(outputLoBits, outputHiBits);
        REQUIRE(outputLoBits != Approx(outputHiBits).margin(0.01f));
    }

    SECTION("Dither knob (Shape1) changes output when Mode=Dither") {
        // Mode=Dither (slot2=1.0) enables dithering; accumulate RMS difference
        applyBitcrushSlots(0.0f, 0.0f, 1.0f, 0.0f);  // Bits=4, Dither=0, Mode=Dither
        adapter.reset();
        float sumNoDither = 0.0f;
        for (int i = 0; i < 1000; ++i) {
            float out = adapter.process(testSignal);
            sumNoDither += out * out;
        }

        applyBitcrushSlots(0.0f, 1.0f, 1.0f, 0.0f);  // Bits=4, Dither=1, Mode=Dither
        adapter.reset();
        float sumFullDither = 0.0f;
        for (int i = 0; i < 1000; ++i) {
            float out = adapter.process(testSignal);
            sumFullDither += out * out;
        }

        float rmsNoDither = std::sqrt(sumNoDither / 1000.0f);
        float rmsFullDither = std::sqrt(sumFullDither / 1000.0f);
        CAPTURE(rmsNoDither, rmsFullDither);
        REQUIRE(rmsNoDither != Approx(rmsFullDither).margin(0.0001f));
    }

    SECTION("Mode dropdown (Shape2) toggles dither on/off") {
        // With Mode=Truncate (slot2=0), dither is forced off regardless of Dither knob
        applyBitcrushSlots(0.0f, 1.0f, 0.0f, 0.0f);  // Bits=4, Dither=1, Mode=Truncate
        adapter.reset();
        float sumTruncate = 0.0f;
        for (int i = 0; i < 1000; ++i) {
            float out = adapter.process(testSignal);
            sumTruncate += out * out;
        }

        // With Mode=Dither (slot2=1), dither knob value is used
        applyBitcrushSlots(0.0f, 1.0f, 1.0f, 0.0f);  // Bits=4, Dither=1, Mode=Dither
        adapter.reset();
        float sumDither = 0.0f;
        for (int i = 0; i < 1000; ++i) {
            float out = adapter.process(testSignal);
            sumDither += out * out;
        }

        float rmsTruncate = std::sqrt(sumTruncate / 1000.0f);
        float rmsDither = std::sqrt(sumDither / 1000.0f);
        CAPTURE(rmsTruncate, rmsDither);
        REQUIRE(rmsTruncate != Approx(rmsDither).margin(0.0001f));
    }

    SECTION("Jitter knob (Shape3) changes output") {
        // Jitter randomizes bit depth per sample — measurable RMS difference
        applyBitcrushSlots(0.3f, 0.0f, 0.0f, 0.0f);  // ~7.6 bits, no jitter
        adapter.reset();
        float sumNoJitter = 0.0f;
        for (int i = 0; i < 1000; ++i) {
            float out = adapter.process(testSignal);
            sumNoJitter += out * out;
        }

        applyBitcrushSlots(0.3f, 0.0f, 0.0f, 1.0f);  // ~7.6 bits, full jitter
        adapter.reset();
        float sumFullJitter = 0.0f;
        for (int i = 0; i < 1000; ++i) {
            float out = adapter.process(testSignal);
            sumFullJitter += out * out;
        }

        float rmsNoJitter = std::sqrt(sumNoJitter / 1000.0f);
        float rmsFullJitter = std::sqrt(sumFullJitter / 1000.0f);
        CAPTURE(rmsNoJitter, rmsFullJitter);
        REQUIRE(rmsNoJitter != Approx(rmsFullJitter).margin(0.0001f));
    }
}

// ==============================================================================
// Bitcrush through MorphEngine (1-node) integration test
// Tests the exact runtime path: MorphNode → MorphEngine → blendedAdapter
// ==============================================================================
TEST_CASE("Bitcrush through MorphEngine responds to shape slot changes", "[distortion][digital][morph]") {
    using namespace Disrumpo;

    // Set up a MorphEngine with 1 Bitcrush node
    // MorphEngine is ~936 KB (five DistortionAdapters); on the stack it overflows Windows'
    // 1 MB thread stack, so it lives on the heap here as it does in BandProcessor.
    auto engineOwner = std::make_unique<MorphEngine>();
    auto& engine = *engineOwner;
    engine.prepare(kTestSampleRate, kTestBlockSize);

    std::array<MorphNode, kMaxMorphNodes> nodes;
    nodes[0] = MorphNode(0, 0.0f, 0.0f, DistortionType::Bitcrush);
    nodes[0].commonParams = {.drive = 1.0f, .mix = 1.0f, .toneHz = 4000.0f}; // drive=1, mix=1

    const float testSignal = 0.37f;

    SECTION("Changing bitDepth via shape slots affects output") {
        // Shape slot 0 = 0.0 → bitDepth = 4 (extreme lo-fi)
        DistortionParams loParams;
        loParams.bitDepth = 4.0f + 0.0f * 12.0f;  // 4 bits
        nodes[0].params = loParams;
        engine.setNodes(nodes, 1);
        engine.setMorphPosition(0.0f, 0.0f);
        engine.reset();

        float outputLo = 0.0f;
        for (int i = 0; i < 20; ++i) outputLo = engine.process(testSignal);

        // Shape slot 0 = 1.0 → bitDepth = 16 (transparent)
        DistortionParams hiParams;
        hiParams.bitDepth = 4.0f + 1.0f * 12.0f;  // 16 bits
        nodes[0].params = hiParams;
        engine.setNodes(nodes, 1);
        engine.reset();

        float outputHi = 0.0f;
        for (int i = 0; i < 20; ++i) outputHi = engine.process(testSignal);

        CAPTURE(outputLo, outputHi);
        REQUIRE(outputLo != Approx(outputHi).margin(0.01f));
    }
}

// ==============================================================================
// DIAGNOSTIC: Full sine wave through Bitcrush at various bit depths
// Verify the output shows staircase quantization, not just hiss
// ==============================================================================
TEST_CASE("DIAG: Bitcrush sine wave produces staircase quantization", "[distortion][digital][diagnostic]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 1.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 20000.0f;  // Wide open tone to not filter the effect
    adapter.setCommonParams(commonParams);
    adapter.setType(DistortionType::Bitcrush);

    DistortionParams params;
    params.bitDepth = 4.0f;
    adapter.setParams(params);
    adapter.reset();

    // Generate one cycle of a 1kHz sine at 44.1kHz (~44 samples)
    constexpr int kSamplesPerCycle = 44;
    constexpr float kFreq = 1000.0f;
    constexpr float kAmplitude = 0.8f;  // Healthy signal level

    // Collect unique output values to count staircase steps
    std::set<float> uniqueOutputs;
    float maxAbsDiff = 0.0f;

    // Process a few cycles to settle, then measure
    for (int i = 0; i < kSamplesPerCycle * 5; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(kTestSampleRate);
        float input = kAmplitude * std::sin(2.0f * std::numbers::pi_v<float> * kFreq * t);
        float output = adapter.process(input);

        if (i >= kSamplesPerCycle * 2) {  // After settling
            // Round to avoid floating-point noise giving false uniqueness
            float rounded = std::round(output * 10000.0f) / 10000.0f;
            uniqueOutputs.insert(rounded);
            maxAbsDiff = std::max(maxAbsDiff, std::abs(output - input));
        }
    }

    INFO("Unique output levels at 4-bit: " << uniqueOutputs.size());
    INFO("Max absolute difference from input: " << maxAbsDiff);

    // At 4-bit with 0.8 amplitude, we expect ~12 unique levels (±6 steps)
    // NOT hundreds or thousands (which would mean no quantization is happening)
    REQUIRE(uniqueOutputs.size() <= 20);  // Must be staircase, not smooth
    // Re-baselined 4 -> 3 (drive re-stage, user ruling 2026-11-10): Bitcrush's grid is 3 bits
    // coarser against the input, so 4 bits crush like 1 bit: -1 / 0 / +1 after the clamp
    REQUIRE(uniqueOutputs.size() >= 3);   // Must have enough steps to be audible
    REQUIRE(maxAbsDiff > 0.05f);          // Must deviate significantly from input
}

// ==============================================================================
// DIAGNOSTIC: Full MorphEngine path sine wave quantization
// This is the ACTUAL runtime path when the plugin is running
// ==============================================================================
TEST_CASE("DIAG: Bitcrush at 8x prepared rate shows tone filter problem", "[distortion][digital][diagnostic]") {
    // THIS IS THE BUG: adapter prepared at 8x rate but processing 1x data
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate * 8, kTestBlockSize);  // 352800 Hz!

    DistortionCommonParams commonParams;
    commonParams.drive = 1.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 4000.0f;  // Default tone
    adapter.setCommonParams(commonParams);
    adapter.setType(DistortionType::Bitcrush);

    DistortionParams params;
    params.bitDepth = 4.0f;
    adapter.setParams(params);
    adapter.reset();

    constexpr int kSamplesPerCycle = 44;
    constexpr float kFreq = 1000.0f;
    constexpr float kAmplitude = 0.8f;

    std::set<float> uniqueOutputs;
    float maxAbsDiff = 0.0f;

    for (int i = 0; i < kSamplesPerCycle * 10; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(kTestSampleRate);
        float input = kAmplitude * std::sin(2.0f * std::numbers::pi_v<float> * kFreq * t);
        float output = adapter.process(input);

        if (i >= kSamplesPerCycle * 5) {
            float rounded = std::round(output * 1000.0f) / 1000.0f;
            uniqueOutputs.insert(rounded);
            maxAbsDiff = std::max(maxAbsDiff, std::abs(output - input));
        }
    }

    INFO("8x-prepared adapter: Unique output levels at 4-bit: " << uniqueOutputs.size());
    INFO("8x-prepared adapter: Max absolute difference from input: " << maxAbsDiff);

    // After fix: even at 8x prepared rate, Bitcrush should have clean staircase
    // because the tone filter is now bypassed for digital types
    REQUIRE(uniqueOutputs.size() <= 20);
    REQUIRE(maxAbsDiff > 0.05f);
}

TEST_CASE("DIAG: MorphEngine Bitcrush path produces staircase quantization", "[distortion][digital][diagnostic]") {
    auto engineOwner = std::make_unique<MorphEngine>();
    auto& engine = *engineOwner;
    engine.prepare(kTestSampleRate, kTestBlockSize);
    engine.setSmoothingTime(0.0f);

    std::array<MorphNode, kMaxMorphNodes> nodes;
    nodes[0] = MorphNode(0, 0.0f, 0.0f, DistortionType::Bitcrush);
    nodes[0].commonParams = {.drive = 1.0f, .mix = 1.0f, .toneHz = 20000.0f};
    nodes[0].params.bitDepth = 4.0f;

    nodes[1] = MorphNode(1, 1.0f, 0.0f, DistortionType::SoftClip);
    nodes[2] = MorphNode(2, 0.0f, 1.0f, DistortionType::SoftClip);
    nodes[3] = MorphNode(3, 1.0f, 1.0f, DistortionType::SoftClip);

    engine.setNodes(nodes, 1);  // 1 active node
    engine.setMorphPosition(0.0f, 0.0f);

    constexpr int kSamplesPerCycle = 44;
    constexpr float kFreq = 1000.0f;
    constexpr float kAmplitude = 0.8f;

    std::set<float> uniqueOutputs;
    float maxAbsDiff = 0.0f;

    for (int i = 0; i < kSamplesPerCycle * 5; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(kTestSampleRate);
        float input = kAmplitude * std::sin(2.0f * std::numbers::pi_v<float> * kFreq * t);
        float output = engine.process(input);

        if (i >= kSamplesPerCycle * 2) {
            float rounded = std::round(output * 10000.0f) / 10000.0f;
            uniqueOutputs.insert(rounded);
            maxAbsDiff = std::max(maxAbsDiff, std::abs(output - input));
        }
    }

    INFO("MorphEngine: Unique output levels at 4-bit: " << uniqueOutputs.size());
    INFO("MorphEngine: Max absolute difference from input: " << maxAbsDiff);

    REQUIRE(uniqueOutputs.size() <= 20);
    // Re-baselined 4 -> 3 as the adapter case above: the grid is 3 bits coarser (ruling 2026-11-10)
    REQUIRE(uniqueOutputs.size() >= 3);
    REQUIRE(maxAbsDiff > 0.05f);
}

TEST_CASE("BitwiseMangler shape slot params change output", "[distortion][digital]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 1.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    adapter.setType(DistortionType::BitwiseMangler);

    const float testSignal = 0.37f;

    SECTION("XorPattern: bitwisePattern changes output") {
        DistortionParams params;
        params.bitwiseOp = 0;  // XorPattern
        params.bitwiseIntensity = 1.0f;
        params.bitwisePattern = 0.0f;  // pattern=0 (passthrough)
        adapter.setParams(params);
        adapter.reset();

        float outputZero = 0.0f;
        for (int i = 0; i < 20; ++i) {
            outputZero = adapter.process(testSignal);
        }

        params.bitwisePattern = 0.5f;  // pattern=32767
        adapter.setParams(params);
        adapter.reset();

        float outputHalf = 0.0f;
        for (int i = 0; i < 20; ++i) {
            outputHalf = adapter.process(testSignal);
        }

        CAPTURE(outputZero);
        CAPTURE(outputHalf);
        REQUIRE(outputZero != Approx(outputHalf).margin(0.001f));
    }
}

// Regression: BitwiseMangler intensity controls bit depth (number of bits
// mangled), not dry/wet blend. Adapter mix handles dry/wet like all other types.
TEST_CASE("BitwiseMangler: low intensity preserves signal structure", "[distortion][digital][regression]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 1.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    adapter.setType(DistortionType::BitwiseMangler);

    // Process a sine wave at low intensity — should NOT be white noise
    DistortionParams params;
    params.bitwiseOp = 0;           // XorPattern
    params.bitwiseIntensity = 0.2f; // Low: ~5 bits affected
    params.bitwisePattern = 0.5f;
    adapter.setParams(params);
    adapter.reset();

    constexpr int kSamples = 512;
    float output[kSamples];
    for (int i = 0; i < kSamples; ++i) {
        float input = std::sin(2.0f * std::numbers::pi_v<float> * 440.0f * i / 44100.0f);
        output[i] = adapter.process(input);
    }

    // Calculate zero-crossing rate — tonal signal should be < 0.1,
    // white noise would be ~0.5
    int crossings = 0;
    for (int i = 1; i < kSamples; ++i) {
        if ((output[i] >= 0.0f) != (output[i - 1] >= 0.0f)) {
            ++crossings;
        }
    }
    float zcr = static_cast<float>(crossings) / static_cast<float>(kSamples - 1);

    INFO("ZCR at intensity=0.2: " << zcr << " (noise would be ~0.5)");
    REQUIRE(zcr < 0.15f);  // Must still sound tonal, not noise
}

// =============================================================================
// DistortionTypes Helper Function Tests
// =============================================================================

TEST_CASE("DistortionType enum has correct count", "[distortion][types]") {
    REQUIRE(kDistortionTypeCount == 26);
}

TEST_CASE("getCategory returns correct category for all types", "[distortion][types]") {
    // Saturation
    REQUIRE(getCategory(DistortionType::SoftClip) == DistortionCategory::Saturation);
    REQUIRE(getCategory(DistortionType::HardClip) == DistortionCategory::Saturation);
    REQUIRE(getCategory(DistortionType::Tube) == DistortionCategory::Saturation);
    REQUIRE(getCategory(DistortionType::Tape) == DistortionCategory::Saturation);
    REQUIRE(getCategory(DistortionType::Fuzz) == DistortionCategory::Saturation);
    REQUIRE(getCategory(DistortionType::AsymmetricFuzz) == DistortionCategory::Saturation);

    // Wavefold
    REQUIRE(getCategory(DistortionType::SineFold) == DistortionCategory::Wavefold);
    REQUIRE(getCategory(DistortionType::TriangleFold) == DistortionCategory::Wavefold);
    REQUIRE(getCategory(DistortionType::SergeFold) == DistortionCategory::Wavefold);

    // Rectify
    REQUIRE(getCategory(DistortionType::FullRectify) == DistortionCategory::Rectify);
    REQUIRE(getCategory(DistortionType::HalfRectify) == DistortionCategory::Rectify);

    // Digital
    REQUIRE(getCategory(DistortionType::Bitcrush) == DistortionCategory::Digital);
    REQUIRE(getCategory(DistortionType::SampleReduce) == DistortionCategory::Digital);
    REQUIRE(getCategory(DistortionType::Quantize) == DistortionCategory::Digital);
    REQUIRE(getCategory(DistortionType::Aliasing) == DistortionCategory::Digital);
    REQUIRE(getCategory(DistortionType::BitwiseMangler) == DistortionCategory::Digital);

    // Dynamic
    REQUIRE(getCategory(DistortionType::Temporal) == DistortionCategory::Dynamic);

    // Hybrid
    REQUIRE(getCategory(DistortionType::RingSaturation) == DistortionCategory::Hybrid);
    REQUIRE(getCategory(DistortionType::FeedbackDist) == DistortionCategory::Hybrid);
    REQUIRE(getCategory(DistortionType::AllpassResonant) == DistortionCategory::Hybrid);

    // Experimental
    REQUIRE(getCategory(DistortionType::Chaos) == DistortionCategory::Experimental);
    REQUIRE(getCategory(DistortionType::Formant) == DistortionCategory::Experimental);
    REQUIRE(getCategory(DistortionType::Granular) == DistortionCategory::Experimental);
    REQUIRE(getCategory(DistortionType::Spectral) == DistortionCategory::Experimental);
    REQUIRE(getCategory(DistortionType::Fractal) == DistortionCategory::Experimental);
    REQUIRE(getCategory(DistortionType::Stochastic) == DistortionCategory::Experimental);
}

TEST_CASE("getRecommendedOversample returns valid factors", "[distortion][types]") {
    for (int i = 0; i < static_cast<int>(DistortionType::COUNT); ++i) {
        auto type = static_cast<DistortionType>(i);
        int factor = getRecommendedOversample(type);
        CAPTURE(getTypeName(type));
        REQUIRE((factor == 1 || factor == 2 || factor == 4 || factor == 8));  // 8: ruling 2026-11-10
    }
}

TEST_CASE("getTypeName returns non-null strings", "[distortion][types]") {
    for (int i = 0; i < static_cast<int>(DistortionType::COUNT); ++i) {
        auto type = static_cast<DistortionType>(i);
        const char* name = getTypeName(type);
        REQUIRE(name != nullptr);
        REQUIRE(name[0] != '\0'); // Non-empty
    }
}

// =============================================================================
// Phase 7: Common Parameter Tests (UT-DI-003 to UT-DI-009)
// =============================================================================

TEST_CASE("UT-DI-003: Drive parameter affects output magnitude", "[distortion][common]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    adapter.setType(DistortionType::SoftClip);

    // Re-baselined (drive re-stage, user ruling 2026-11-10): 0.3 x kOldStagingScale; at 0.3 the
    // re-staged SoftClip sat at its ceiling at drive 1 and 5 alike (0.125 both)
    const float testSignal = 0.3f * kOldStagingScale;

    // Drive = 1.0 (unity)
    DistortionCommonParams params1;
    params1.drive = 1.0f;
    params1.mix = 1.0f;
    params1.toneHz = 8000.0f;
    adapter.setCommonParams(params1);
    adapter.reset();

    float output1 = 0.0f;
    for (int i = 0; i < 20; ++i) {
        output1 = adapter.process(testSignal);
    }

    // Drive = 5.0 (high drive)
    DistortionCommonParams params5;
    params5.drive = 5.0f;
    params5.mix = 1.0f;
    params5.toneHz = 8000.0f;
    adapter.setCommonParams(params5);
    adapter.reset();

    float output5 = 0.0f;
    for (int i = 0; i < 20; ++i) {
        output5 = adapter.process(testSignal);
    }

    CAPTURE(output1);
    CAPTURE(output5);
    // Higher drive should produce different (usually more saturated) output
    REQUIRE(output1 != Approx(output5).margin(0.01f));
}

TEST_CASE("UT-DI-004: Mix=0 returns dry signal", "[distortion][common]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    adapter.setType(DistortionType::HardClip);

    DistortionCommonParams params;
    params.drive = 5.0f;  // High drive to ensure obvious distortion
    params.mix = 0.0f;    // Full dry
    params.toneHz = 8000.0f;
    adapter.setCommonParams(params);
    adapter.reset();

    const float testSignal = 0.5f;

    // Let smoothers settle
    for (int i = 0; i < 100; ++i) {
        (void)adapter.process(testSignal);
    }

    // Now test: mix=0 should return input unchanged
    float output = adapter.process(testSignal);

    CAPTURE(output);
    CAPTURE(testSignal);
    REQUIRE(output == Approx(testSignal).margin(0.001f));
}

TEST_CASE("UT-DI-005: Mix=1 returns wet signal", "[distortion][common]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    adapter.setType(DistortionType::HardClip);

    // Get wet-only output
    DistortionCommonParams paramsWet;
    paramsWet.drive = 5.0f;
    paramsWet.mix = 1.0f;  // Full wet
    paramsWet.toneHz = 8000.0f;
    adapter.setCommonParams(paramsWet);
    adapter.reset();

    const float testSignal = 0.5f;

    // Process to get wet output
    float wetOutput = 0.0f;
    for (int i = 0; i < 100; ++i) {
        wetOutput = adapter.process(testSignal);
    }

    // Get dry-only output
    DistortionCommonParams paramsDry;
    paramsDry.drive = 5.0f;
    paramsDry.mix = 0.0f;  // Full dry
    paramsDry.toneHz = 8000.0f;
    adapter.setCommonParams(paramsDry);
    adapter.reset();

    float dryOutput = 0.0f;
    for (int i = 0; i < 100; ++i) {
        dryOutput = adapter.process(testSignal);
    }

    CAPTURE(wetOutput);
    CAPTURE(dryOutput);
    // Wet output should be different from dry (distorted)
    REQUIRE(wetOutput != Approx(dryOutput).margin(0.01f));
}

TEST_CASE("UT-DI-009: Drive=0 returns input unmodified (passthrough)", "[distortion][common]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    adapter.setType(DistortionType::Fuzz);  // Use aggressive type to verify bypass

    DistortionCommonParams params;
    params.drive = 0.0f;  // Zero drive = bypass
    params.mix = 1.0f;
    params.toneHz = 8000.0f;
    adapter.setCommonParams(params);
    adapter.reset();

    // Test with various signals
    SECTION("positive signal") {
        const float testSignal = 0.7f;
        float output = adapter.process(testSignal);
        REQUIRE(output == Approx(testSignal).margin(0.0001f));
    }

    SECTION("negative signal") {
        const float testSignal = -0.4f;
        float output = adapter.process(testSignal);
        REQUIRE(output == Approx(testSignal).margin(0.0001f));
    }

    SECTION("zero signal") {
        const float testSignal = 0.0f;
        float output = adapter.process(testSignal);
        REQUIRE(output == Approx(testSignal).margin(0.0001f));
    }
}

// D-014 (fix plan T2.18): drive 0 was a raw passthrough and drive 1e-4 already
// the full wet path (SoftClip's linear region: wet = 1e-4 * input, -80 dB at
// mix 1), so crossing the 1e-4 gate stepped the band level by ~80 dB.
TEST_CASE("Drive 0 -> 1e-4 -> 1e-3 produces bounded level steps", "[distortion][common][D-014]") {
    constexpr size_t kSegment = 4410;  // 100 ms per drive value
    const std::array<float, 5> drives{0.0f, 1e-4f, 1e-3f, 1e-2f, 0.1f};

    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);
    adapter.setType(DistortionType::SoftClip);
    DistortionCommonParams params;
    params.mix = 1.0f;
    params.toneHz = 8000.0f;
    params.drive = drives[0];
    adapter.setCommonParams(params);
    adapter.reset();

    std::vector<float> in(kSegment * drives.size());
    std::vector<float> out(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        in[i] = static_cast<float>(0.1 * std::sin(2.0 * std::numbers::pi * 1000.0 * static_cast<double>(i) /
                                                 kTestSampleRate));  // 1 kHz, -20 dBFS
    }
    std::array<double, 5> levelDb{};
    bool drive0BitExact = true;
    for (size_t d = 0; d < drives.size(); ++d) {
        params.drive = drives[d];
        adapter.setCommonParams(params);
        for (size_t i = d * kSegment; i < (d + 1) * kSegment; ++i) {
            out[i] = adapter.process(in[i]);
            if (d == 0 && out[i] != in[i]) drive0BitExact = false;
        }
        double sum = 0.0;
        for (size_t i = d * kSegment + kSegment / 2; i < (d + 1) * kSegment; ++i) {
            sum += static_cast<double>(out[i]) * static_cast<double>(out[i]);
        }
        levelDb[d] = 10.0 * std::log10(std::max(sum / (static_cast<double>(kSegment) / 2.0), 1e-30));
    }
    double maxJump = 0.0;
    for (size_t i = 1; i < out.size(); ++i) {
        maxJump = std::max(maxJump, std::abs(static_cast<double>(out[i]) - static_cast<double>(out[i - 1])));
    }
    std::printf("D-014 SoftClip mix 1, 1 kHz -20 dBFS: level dBFS at drive 0 / 1e-4 / 1e-3 / 1e-2 / 0.1 = "
                "%.2f / %.2f / %.2f / %.2f / %.2f; steps %.2f / %.2f / %.2f / %.2f dB; max sample jump %.4f; "
                "drive 0 bit-exact passthrough: %s\n",
                levelDb[0], levelDb[1], levelDb[2], levelDb[3], levelDb[4], levelDb[1] - levelDb[0],
                levelDb[2] - levelDb[1], levelDb[3] - levelDb[2], levelDb[4] - levelDb[3], maxJump,
                drive0BitExact ? "yes" : "no");

    CHECK(drive0BitExact);
    CHECK(std::abs(levelDb[1] - levelDb[0]) < 3.0);
    CHECK(std::abs(levelDb[2] - levelDb[1]) < 3.0);
    REQUIRE(maxJump <= 0.1);
}

// D-014 / follow-up 42: the band's factor-1 shortcut fires only at drive == 0;
// any drive above 0 runs at the band's oversampling factor.
TEST_CASE("Band oversampling shortcut fires only at drive 0", "[distortion][oversampling][D-014]") {
    auto band = std::make_unique<Disrumpo::BandProcessor>();
    band->prepare(kTestSampleRate, kTestBlockSize);
    band->setMorphEnabled(false);
    band->setDistortionType(DistortionType::SoftClip);
    std::array<float, kTestBlockSize> l{};
    std::array<float, kTestBlockSize> r{};
    const std::array<float, 5> drives{0.0f, 1e-5f, 1e-4f, 1e-3f, 1.0f};
    std::array<int, 5> latency{};
    std::array<double, 5> firstBlockJump{};  // largest sample step in the block after the change
    size_t n = 0;
    float prev = 0.0f;
    for (size_t d = 0; d < drives.size(); ++d) {
        DistortionCommonParams params;
        params.drive = drives[d];
        params.mix = 1.0f;
        band->setDistortionCommonParams(params);
        for (int b = 0; b < 8; ++b) {  // past any factor-switch dip
            for (size_t i = 0; i < l.size(); ++i, ++n) {  // 1 kHz, -20 dBFS
                l[i] = static_cast<float>(0.1 * std::sin(2.0 * std::numbers::pi * 1000.0 *
                                                         static_cast<double>(n) / kTestSampleRate));
            }
            r = l;
            band->processBlock(l.data(), r.data(), l.size());
            if (b == 0) {
                for (const float v : l) {
                    firstBlockJump[d] = std::max(firstBlockJump[d], static_cast<double>(std::abs(v - prev)));
                    prev = v;
                }
            }
            prev = l.back();
        }
        latency[d] = band->getLatency();
    }
    std::printf("D-014 band latency (0 = 1x shortcut) at drive 0 / 1e-5 / 1e-4 / 1e-3 / 1 = %d / %d / %d / %d / %d "
                "(selected factor %d); largest sample step in the block after each change %.4f / %.4f / %.4f / "
                "%.4f / %.4f (steady 1 kHz -20 dBFS: 0.0142)\n",
                latency[0], latency[1], latency[2], latency[3], latency[4], band->getOversampleFactor(),
                firstBlockJump[0], firstBlockJump[1], firstBlockJump[2], firstBlockJump[3], firstBlockJump[4]);
    REQUIRE(latency[4] > 0);  // anti-vacuity: drive 1 runs oversampled
    CHECK(latency[0] == 0);
    CHECK(latency[1] == latency[4]);
    CHECK(latency[2] == latency[4]);
    CHECK(latency[3] == latency[4]);
}

TEST_CASE("UT-DI-Tone: Tone filter affects high frequencies", "[distortion][common]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    adapter.setType(DistortionType::SoftClip);

    // Create a high-frequency oscillation (alternating samples)
    // This is essentially a signal at Nyquist/2 = 22050/2 = 11025 Hz
    auto processHighFreq = [&](float toneHz) {
        DistortionCommonParams params;
        params.drive = 2.0f;
        params.mix = 1.0f;
        params.toneHz = toneHz;
        adapter.setCommonParams(params);
        adapter.reset();

        // Warm up
        for (int i = 0; i < 200; ++i) {
            float signal = (i % 2 == 0) ? 0.5f : -0.5f;
            (void)adapter.process(signal);
        }

        // Measure peak-to-peak
        float maxVal = -1.0f;
        float minVal = 1.0f;
        for (int i = 0; i < 100; ++i) {
            float signal = (i % 2 == 0) ? 0.5f : -0.5f;
            float output = adapter.process(signal);
            maxVal = std::max(maxVal, output);
            minVal = std::min(minVal, output);
        }
        return maxVal - minVal;
    };

    // Low tone cutoff should attenuate high frequencies more
    float amplitudeLowTone = processHighFreq(500.0f);    // 500 Hz cutoff
    float amplitudeHighTone = processHighFreq(8000.0f);  // 8000 Hz cutoff

    CAPTURE(amplitudeLowTone);
    CAPTURE(amplitudeHighTone);

    // Lower tone setting should attenuate high frequencies more
    REQUIRE(amplitudeLowTone < amplitudeHighTone);
}

// =============================================================================
// Integration Tests: IT-DI-001, IT-DI-002, IT-DI-003
// =============================================================================

#include "dsp/crossover_network.h"
#include <chrono>

TEST_CASE("IT-DI-001: Audio flows through 4-band chain with distortion", "[distortion][integration]") {
    constexpr double sampleRate = 44100.0;
    constexpr size_t numSamples = 4096;
    constexpr int numBands = 4;

    // Setup crossover
    Disrumpo::CrossoverNetwork crossover;
    crossover.prepare(sampleRate, numBands);

    // Setup band processors on heap (large due to oversamplers)
    std::vector<std::unique_ptr<Disrumpo::BandProcessor>> bandProcessors;
    bandProcessors.reserve(numBands);
    for (int i = 0; i < numBands; ++i) {
        bandProcessors.push_back(std::make_unique<Disrumpo::BandProcessor>());
        bandProcessors.back()->prepare(sampleRate);

        // Enable distortion on each band
        DistortionCommonParams params;
        params.drive = 2.0f;
        params.mix = 1.0f;
        params.toneHz = 4000.0f;
        bandProcessors.back()->setDistortionCommonParams(params);
        bandProcessors.back()->setDistortionType(DistortionType::SoftClip);
    }

    // Generate test signal (sine wave at 1kHz)
    std::array<float, numSamples> input{};
    constexpr double twoPi = 6.283185307179586;
    for (size_t i = 0; i < numSamples; ++i) {
        input[i] = static_cast<float>(0.5 * std::sin(twoPi * 1000.0 * static_cast<double>(i) / sampleRate));
    }

    std::array<float, Disrumpo::kMaxBands> bands{};
    float outputEnergy = 0.0f;

    // Process through chain
    for (size_t i = 0; i < numSamples; ++i) {
        crossover.process(input[i], bands);

        float frameL = 0.0f;
        float frameR = 0.0f;
        for (int b = 0; b < numBands; ++b) {
            float left = bands[b];
            float right = bands[b];
            bandProcessors[b]->process(left, right);
            frameL += left;
            frameR += right;
        }

        // Accumulate energy after filter settling (last quarter)
        if (i >= numSamples * 3 / 4) {
            outputEnergy += frameL * frameL + frameR * frameR;
        }
    }

    // Should have non-zero output energy (signal processed through)
    INFO("Output energy: " << outputEnergy);
    REQUIRE(outputEnergy > 0.1f);
}

TEST_CASE("IT-DI-002: Different type per band produces independent output", "[distortion][integration]") {
    constexpr double sampleRate = 44100.0;
    constexpr size_t numSamples = 2048;
    constexpr int numBands = 4;

    // Setup crossover
    Disrumpo::CrossoverNetwork crossover;
    crossover.prepare(sampleRate, numBands);

    // Setup band processors with different distortion types
    std::vector<std::unique_ptr<Disrumpo::BandProcessor>> bandProcessors;
    bandProcessors.reserve(numBands);

    std::array<DistortionType, 4> types = {
        DistortionType::SoftClip,
        DistortionType::HardClip,
        DistortionType::Tube,
        DistortionType::Fuzz
    };

    for (int i = 0; i < numBands; ++i) {
        bandProcessors.push_back(std::make_unique<Disrumpo::BandProcessor>());
        bandProcessors.back()->prepare(sampleRate);

        DistortionCommonParams params;
        params.drive = 3.0f;
        params.mix = 1.0f;
        params.toneHz = 4000.0f;
        bandProcessors.back()->setDistortionCommonParams(params);
        bandProcessors.back()->setDistortionType(types[i]);
    }

    // Generate test signal
    std::array<float, numSamples> input{};
    constexpr double twoPi = 6.283185307179586;
    for (size_t i = 0; i < numSamples; ++i) {
        input[i] = static_cast<float>(0.5 * std::sin(twoPi * 1000.0 * static_cast<double>(i) / sampleRate));
    }

    std::array<float, Disrumpo::kMaxBands> bands{};
    std::array<float, 4> bandEnergies{};

    // Process through chain and measure per-band energy
    for (size_t i = 0; i < numSamples; ++i) {
        crossover.process(input[i], bands);

        for (int b = 0; b < numBands; ++b) {
            float left = bands[b];
            float right = bands[b];
            bandProcessors[b]->process(left, right);

            // Accumulate per-band energy (last quarter)
            if (i >= numSamples * 3 / 4) {
                bandEnergies[b] += left * left + right * right;
            }
        }
    }

    // Each band should have distinct energy (different distortion characteristics)
    INFO("Band energies: " << bandEnergies[0] << ", " << bandEnergies[1]
         << ", " << bandEnergies[2] << ", " << bandEnergies[3]);

    // Verify all bands have signal
    for (int b = 0; b < numBands; ++b) {
        REQUIRE(bandEnergies[b] > 0.0f);
    }

    // Note: We don't require bands to be exactly different since the crossover
    // splits frequency content and different bands may have similar energy.
    // The key verification is that each band processes independently.
}

TEST_CASE("IT-DI-003: Distortion type persists and affects output correctly", "[distortion][integration]") {
    constexpr double sampleRate = 44100.0;

    auto processorPtr = std::make_unique<Disrumpo::BandProcessor>();
    processorPtr->prepare(sampleRate);

    DistortionCommonParams params;
    params.drive = 3.0f;
    params.mix = 1.0f;
    params.toneHz = 4000.0f;
    processorPtr->setDistortionCommonParams(params);

    // Test signal
    const float testSignal = 0.5f;

    // Set to SoftClip and process
    processorPtr->setDistortionType(DistortionType::SoftClip);
    float left1 = testSignal;
    float right1 = testSignal;
    for (int i = 0; i < 100; ++i) {
        left1 = testSignal;
        right1 = testSignal;
        processorPtr->process(left1, right1);
    }

    // Set to HardClip and process
    processorPtr->setDistortionType(DistortionType::HardClip);
    float left2 = testSignal;
    float right2 = testSignal;
    for (int i = 0; i < 100; ++i) {
        left2 = testSignal;
        right2 = testSignal;
        processorPtr->process(left2, right2);
    }

    // Outputs should be different (different distortion types produce different results)
    // Note: Due to drive=3.0 and softclip vs hardclip characteristics
    INFO("SoftClip output: L=" << left1 << " R=" << right1);
    INFO("HardClip output: L=" << left2 << " R=" << right2);

    // Both should produce valid output (not silent, not NaN)
    REQUIRE(std::abs(left1) > 0.0f);
    REQUIRE(std::abs(left2) > 0.0f);
    REQUIRE(!std::isnan(left1));
    REQUIRE(!std::isnan(left2));
}

// =============================================================================
// PT-DI-002: Performance test - 4 bands, 4x OS, under 5% CPU
// =============================================================================

TEST_CASE("PT-DI-002: 4 bands with distortion under 5% CPU", "[distortion][performance]") {
    constexpr double sampleRate = 44100.0;
    constexpr size_t blockSize = 512;
    constexpr double testDurationSeconds = 2.0;  // Reduced from 10s for faster test runs
    constexpr size_t totalSamples = static_cast<size_t>(sampleRate * testDurationSeconds);
    constexpr size_t numBlocks = totalSamples / blockSize;
    constexpr int numBands = 4;

    // Setup crossover
    Disrumpo::CrossoverNetwork crossover;
    crossover.prepare(sampleRate, numBands);

    // Setup band processors with 4x oversampling
    std::vector<std::unique_ptr<Disrumpo::BandProcessor>> bandProcessors;
    bandProcessors.reserve(numBands);
    for (int i = 0; i < numBands; ++i) {
        bandProcessors.push_back(std::make_unique<Disrumpo::BandProcessor>());
        bandProcessors.back()->prepare(sampleRate, blockSize);
        bandProcessors.back()->setMaxOversampleFactor(4);

        DistortionCommonParams params;
        params.drive = 2.0f;
        params.mix = 1.0f;
        params.toneHz = 4000.0f;
        bandProcessors.back()->setDistortionCommonParams(params);
        bandProcessors.back()->setDistortionType(DistortionType::SoftClip);
    }

    // Generate test block
    std::array<float, blockSize> inputBlock{};
    constexpr double twoPi = 6.283185307179586;
    for (size_t i = 0; i < blockSize; ++i) {
        inputBlock[i] = static_cast<float>(0.5 * std::sin(twoPi * 1000.0 * static_cast<double>(i) / sampleRate));
    }

    std::array<float, Disrumpo::kMaxBands> bands{};

    // Time the processing
    auto startTime = std::chrono::high_resolution_clock::now();

    for (size_t block = 0; block < numBlocks; ++block) {
        for (size_t i = 0; i < blockSize; ++i) {
            crossover.process(inputBlock[i], bands);

            for (int b = 0; b < numBands; ++b) {
                float left = bands[b];
                float right = bands[b];
                bandProcessors[b]->process(left, right);
            }
        }
    }

    auto endTime = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(endTime - startTime);

    double processingTimeSeconds = static_cast<double>(duration.count()) / 1000000.0;
    double cpuPercent = (processingTimeSeconds / testDurationSeconds) * 100.0;

    INFO("Processing time: " << processingTimeSeconds << "s for " << testDurationSeconds << "s of audio");
    INFO("CPU usage: " << cpuPercent << "%");

    // PT-DI-002 budget (specs/_archive2_/003-distortion-integration/spec.md). [performance]
    // runs only in the CPU lane, alone, so no margin for load (D-130)
    REQUIRE(cpuPercent < 5.0);
}

// =============================================================================
// UT-DI-007: Oversampling reduces aliasing
// =============================================================================

TEST_CASE("UT-DI-007: Oversampling reduces aliasing", "[distortion][oversampling]") {
    // Test concept: Process a high-frequency signal through HardClip distortion
    // HardClip generates harmonics that will alias at 1x but be filtered at higher OS
    // We measure the irregularity of the output waveform - aliased signals have
    // more irregular patterns due to folded frequencies

    constexpr double sampleRate = 44100.0;
    constexpr size_t numSamples = 2048;
    constexpr double twoPi = 6.283185307179586;

    // Generate a high frequency sine (15kHz - harmonics will alias at 1x)
    std::array<float, numSamples> testSignal{};
    for (size_t i = 0; i < numSamples; ++i) {
        testSignal[i] = static_cast<float>(0.8 * std::sin(twoPi * 15000.0 * static_cast<double>(i) / sampleRate));
    }

    auto measureAliasingMetric = [&](int oversampleFactor) {
        auto processor = std::make_unique<Disrumpo::BandProcessor>();
        processor->prepare(sampleRate);
        processor->setMaxOversampleFactor(oversampleFactor);

        DistortionCommonParams params;
        params.drive = 4.0f;  // Strong drive to generate harmonics
        params.mix = 1.0f;
        params.toneHz = 20000.0f;  // High tone to not filter the aliasing
        processor->setDistortionCommonParams(params);
        processor->setDistortionType(DistortionType::HardClip);

        // Process the signal
        std::array<float, numSamples> output{};
        for (size_t i = 0; i < numSamples; ++i) {
            float left = testSignal[i];
            float right = testSignal[i];
            processor->process(left, right);
            output[i] = left;
        }

        // Measure aliasing using zero-crossing irregularity
        // Aliased signals have irregular zero-crossing patterns
        // Clean signals have consistent patterns
        std::vector<int> zeroCrossingIntervals;
        int lastCrossing = -1;
        for (size_t i = 1; i < numSamples; ++i) {
            if ((output[i-1] < 0.0f && output[i] >= 0.0f) ||
                (output[i-1] >= 0.0f && output[i] < 0.0f)) {
                if (lastCrossing >= 0) {
                    zeroCrossingIntervals.push_back(static_cast<int>(i) - lastCrossing);
                }
                lastCrossing = static_cast<int>(i);
            }
        }

        // Calculate variance of zero-crossing intervals
        // Higher variance = more aliasing (irregular waveform)
        if (zeroCrossingIntervals.size() < 2) return 0.0f;

        float mean = 0.0f;
        for (int interval : zeroCrossingIntervals) {
            mean += static_cast<float>(interval);
        }
        mean /= static_cast<float>(zeroCrossingIntervals.size());

        float variance = 0.0f;
        for (int interval : zeroCrossingIntervals) {
            float diff = static_cast<float>(interval) - mean;
            variance += diff * diff;
        }
        variance /= static_cast<float>(zeroCrossingIntervals.size());

        return variance;
    };

    float aliasing1x = measureAliasingMetric(1);
    float aliasing4x = measureAliasingMetric(4);

    INFO("Aliasing metric at 1x: " << aliasing1x);
    INFO("Aliasing metric at 4x: " << aliasing4x);

    // 4x oversampling should have less aliasing (lower variance in zero-crossings)
    // or at minimum, not significantly worse
    // Note: The exact relationship depends on the filter quality
    REQUIRE(aliasing4x <= aliasing1x * 1.5f);  // Allow some tolerance

    // Both should produce valid output
    REQUIRE(aliasing1x >= 0.0f);
    REQUIRE(aliasing4x >= 0.0f);
}

// =============================================================================
// UT-DI-008: Real-time safety (D-127, fix plan T5.06)
// =============================================================================
// After prepare(), what the audio thread calls on a node change (setType,
// setParams) and process() allocate nothing, for every type; Spectral at each
// FFT size its slot offers (a size other than the prepared one re-prepared
// SpectralDistortion on the audio thread until T1.01).

#include <allocation_detector.h>
#include <krate/dsp/core/db_utils.h>

#include <cstddef>

TEST_CASE("UT-DI-008: setType + setParams + process allocate nothing for every type",
          "[distortion][realtime][D-127]") {
    constexpr int kSamples = 4096;
    auto adapter = std::make_unique<DistortionAdapter>();
    adapter->prepare(kTestSampleRate, kTestBlockSize);
    DistortionCommonParams common;
    common.drive = 2.0f;
    common.mix = 1.0f;
    common.toneHz = 4000.0f;
    adapter->setCommonParams(common);

    std::array<float, kSamples> input{};
    for (int i = 0; i < kSamples; ++i)
        input[static_cast<size_t>(i)] =
            0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * i / kTestSampleRate));

    std::size_t allocations = 0;
    int runs = 0;
    int nonFinite = 0;
    {
        TestHelpers::AllocationScope scope;
        for (int t = 0; t < static_cast<int>(DistortionType::COUNT); ++t) {
            const auto type = static_cast<DistortionType>(t);
            for (const int fftSize : {1024, 2048, 4096}) {
                if (type != DistortionType::Spectral && fftSize != 2048) continue;
                adapter->setType(type);
                DistortionParams params;
                params.fftSize = fftSize;
                adapter->setParams(params);
                for (const float x : input)
                    if (!Krate::DSP::detail::isFinite(adapter->process(x))) ++nonFinite;
                ++runs;
            }
        }
        allocations = TestHelpers::AllocationDetector::instance().getAllocationCount();
    }
    std::printf("UT-DI-008: %d type/FFT-size runs of %d samples, %zu allocations, %d non-finite samples\n", runs,
                kSamples, allocations, nonFinite);
    REQUIRE(runs == static_cast<int>(DistortionType::COUNT) + 2);
    CHECK(nonFinite == 0);
    REQUIRE(allocations == 0);
}

// =============================================================================
// UT-DI-011: setParams covers all type-specific fields (round-trip)
// =============================================================================

TEST_CASE("UT-DI-011: setParams covers all type-specific fields", "[distortion][params]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    SECTION("Saturation category parameters") {
        adapter.setType(DistortionType::AsymmetricFuzz);

        DistortionParams params;
        params.bias = 0.7f;
        params.sag = 0.35f;
        adapter.setParams(params);

        auto retrieved = adapter.getParams();
        CHECK(retrieved.bias == Approx(0.7f));
        CHECK(retrieved.sag == Approx(0.35f));
    }

    SECTION("Wavefold category parameters") {
        adapter.setType(DistortionType::SineFold);

        DistortionParams params;
        params.folds = 4.5f;
        params.shape = 0.6f;
        params.symmetry = 0.8f;
        adapter.setParams(params);

        auto retrieved = adapter.getParams();
        CHECK(retrieved.folds == Approx(4.5f));
        CHECK(retrieved.shape == Approx(0.6f));
        CHECK(retrieved.symmetry == Approx(0.8f));
    }

    SECTION("Digital category parameters") {
        adapter.setType(DistortionType::Bitcrush);

        DistortionParams params;
        params.bitDepth = 8.0f;
        params.sampleRateRatio = 4.0f;
        params.smoothness = 0.5f;
        adapter.setParams(params);

        auto retrieved = adapter.getParams();
        CHECK(retrieved.bitDepth == Approx(8.0f));
        CHECK(retrieved.sampleRateRatio == Approx(4.0f));
        CHECK(retrieved.smoothness == Approx(0.5f));
    }

    SECTION("Dynamic category parameters") {
        adapter.setType(DistortionType::Temporal);

        DistortionParams params;
        params.sensitivity = 0.75f;
        params.attackMs = 25.0f;
        params.releaseMs = 150.0f;
        params.dynamicMode = 1;
        adapter.setParams(params);

        auto retrieved = adapter.getParams();
        CHECK(retrieved.sensitivity == Approx(0.75f));
        CHECK(retrieved.attackMs == Approx(25.0f));
        CHECK(retrieved.releaseMs == Approx(150.0f));
        CHECK(retrieved.dynamicMode == 1);
    }

    SECTION("Hybrid category parameters") {
        adapter.setType(DistortionType::FeedbackDist);

        DistortionParams params;
        params.feedback = 0.8f;
        params.delayMs = 50.0f;
        params.stages = 2;
        params.modDepth = 0.3f;
        adapter.setParams(params);

        auto retrieved = adapter.getParams();
        CHECK(retrieved.feedback == Approx(0.8f));
        CHECK(retrieved.delayMs == Approx(50.0f));
        CHECK(retrieved.stages == 2);
        CHECK(retrieved.modDepth == Approx(0.3f));
    }

    SECTION("Experimental category parameters") {
        adapter.setType(DistortionType::Chaos);

        DistortionParams params;
        params.chaosAmount = 0.65f;
        params.attractorSpeed = 2.5f;
        adapter.setParams(params);

        auto retrieved = adapter.getParams();
        CHECK(retrieved.chaosAmount == Approx(0.65f));
        CHECK(retrieved.attractorSpeed == Approx(2.5f));
    }

    SECTION("Spectral parameters") {
        adapter.setType(DistortionType::Spectral);

        DistortionParams params;
        params.fftSize = 1024;
        params.magnitudeBits = 8;
        adapter.setParams(params);

        auto retrieved = adapter.getParams();
        CHECK(retrieved.fftSize == 1024);
        CHECK(retrieved.magnitudeBits == 8);
    }

    SECTION("Fractal parameters") {
        adapter.setType(DistortionType::Fractal);

        DistortionParams params;
        params.iterations = 6;
        params.scaleFactor = 0.7f;
        params.frequencyDecay = 0.4f;
        adapter.setParams(params);

        auto retrieved = adapter.getParams();
        CHECK(retrieved.iterations == 6);
        CHECK(retrieved.scaleFactor == Approx(0.7f));
        CHECK(retrieved.frequencyDecay == Approx(0.4f));
    }

    SECTION("Stochastic parameters") {
        adapter.setType(DistortionType::Stochastic);

        DistortionParams params;
        params.jitterAmount = 0.4f;
        params.jitterRate = 20.0f;
        params.coefficientNoise = 0.2f;
        adapter.setParams(params);

        auto retrieved = adapter.getParams();
        CHECK(retrieved.jitterAmount == Approx(0.4f));
        CHECK(retrieved.jitterRate == Approx(20.0f));
        CHECK(retrieved.coefficientNoise == Approx(0.2f));
    }

    SECTION("AllpassResonant parameters") {
        adapter.setType(DistortionType::AllpassResonant);

        DistortionParams params;
        params.resonantFreq = 880.0f;
        params.allpassFeedback = 0.85f;
        params.decayTimeS = 2.0f;
        adapter.setParams(params);

        auto retrieved = adapter.getParams();
        CHECK(retrieved.resonantFreq == Approx(880.0f));
        CHECK(retrieved.allpassFeedback == Approx(0.85f));
        CHECK(retrieved.decayTimeS == Approx(2.0f));
    }
}

// =============================================================================
// PT-DI-001: CPU 1 band, 1x OS, single type < 2%
// =============================================================================

TEST_CASE("PT-DI-001: 1 band 1x OS single type under 2% CPU", "[distortion][performance]") {
    constexpr double sampleRate = 44100.0;
    constexpr size_t blockSize = 512;
    constexpr double testDurationSeconds = 2.0;
    constexpr size_t totalSamples = static_cast<size_t>(sampleRate * testDurationSeconds);
    constexpr size_t numBlocks = totalSamples / blockSize;

    // Single band processor with 1x oversampling (no oversampling)
    auto processor = std::make_unique<Disrumpo::BandProcessor>();
    processor->prepare(sampleRate, blockSize);
    processor->setMaxOversampleFactor(1);

    DistortionCommonParams params;
    params.drive = 2.0f;
    params.mix = 1.0f;
    params.toneHz = 4000.0f;
    processor->setDistortionCommonParams(params);
    processor->setDistortionType(DistortionType::SoftClip);

    // Generate test block
    std::array<float, blockSize> inputBlock{};
    constexpr double twoPi = 6.283185307179586;
    for (size_t i = 0; i < blockSize; ++i) {
        inputBlock[i] = static_cast<float>(0.5 * std::sin(twoPi * 1000.0 * static_cast<double>(i) / sampleRate));
    }

    // Time the processing
    auto startTime = std::chrono::high_resolution_clock::now();

    for (size_t block = 0; block < numBlocks; ++block) {
        for (size_t i = 0; i < blockSize; ++i) {
            float left = inputBlock[i];
            float right = inputBlock[i];
            processor->process(left, right);
        }
    }

    auto endTime = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(endTime - startTime);

    double processingTimeSeconds = static_cast<double>(duration.count()) / 1000000.0;
    double cpuPercent = (processingTimeSeconds / testDurationSeconds) * 100.0;

    INFO("Processing time: " << processingTimeSeconds << "s for " << testDurationSeconds << "s of audio");
    INFO("CPU usage: " << cpuPercent << "%");

    // PT-DI-001 budget; [performance] runs only in the CPU lane, alone (D-130)
    REQUIRE(cpuPercent < 2.0);
}

// =============================================================================
// PT-DI-003: CPU 4 bands, 4x OS, single type < 10%
// =============================================================================

TEST_CASE("PT-DI-003: 4 bands 4x OS single type under 10% CPU", "[distortion][performance]") {
    constexpr double sampleRate = 44100.0;
    constexpr size_t blockSize = 512;
    constexpr double testDurationSeconds = 2.0;
    constexpr size_t totalSamples = static_cast<size_t>(sampleRate * testDurationSeconds);
    constexpr size_t numBlocks = totalSamples / blockSize;
    constexpr int numBands = 4;

    // Setup crossover for 4 bands
    Disrumpo::CrossoverNetwork crossover;
    crossover.prepare(sampleRate, numBands);

    // Setup 4 band processors with 4x oversampling
    std::vector<std::unique_ptr<Disrumpo::BandProcessor>> bandProcessors;
    bandProcessors.reserve(numBands);
    for (int i = 0; i < numBands; ++i) {
        bandProcessors.push_back(std::make_unique<Disrumpo::BandProcessor>());
        bandProcessors.back()->prepare(sampleRate, blockSize);
        bandProcessors.back()->setMaxOversampleFactor(4);

        DistortionCommonParams params;
        params.drive = 2.0f;
        params.mix = 1.0f;
        params.toneHz = 4000.0f;
        bandProcessors.back()->setDistortionCommonParams(params);
        bandProcessors.back()->setDistortionType(DistortionType::SoftClip);
    }

    // Generate test block
    std::array<float, blockSize> inputBlock{};
    constexpr double twoPi = 6.283185307179586;
    for (size_t i = 0; i < blockSize; ++i) {
        inputBlock[i] = static_cast<float>(0.5 * std::sin(twoPi * 1000.0 * static_cast<double>(i) / sampleRate));
    }

    std::array<float, Disrumpo::kMaxBands> bands{};

    // Time the processing
    auto startTime = std::chrono::high_resolution_clock::now();

    for (size_t block = 0; block < numBlocks; ++block) {
        for (size_t i = 0; i < blockSize; ++i) {
            crossover.process(inputBlock[i], bands);

            for (int b = 0; b < numBands; ++b) {
                float left = bands[b];
                float right = bands[b];
                bandProcessors[b]->process(left, right);
            }
        }
    }

    auto endTime = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(endTime - startTime);

    double processingTimeSeconds = static_cast<double>(duration.count()) / 1000000.0;
    double cpuPercent = (processingTimeSeconds / testDurationSeconds) * 100.0;

    INFO("Processing time: " << processingTimeSeconds << "s for " << testDurationSeconds << "s of audio");
    INFO("CPU usage: " << cpuPercent << "%");

    // PT-DI-003 budget; [performance] runs only in the CPU lane, alone (D-130)
    REQUIRE(cpuPercent < 10.0);
}

// =============================================================================
// Fractal Distortion Adapter-Level Artifact Tests
// =============================================================================
// Tests for crackle/artifact issues that only manifest through the full adapter
// signal chain: external drive * internal drive, tone filter, DC blocker, and
// parameter automation via repeated setParams() calls.
// =============================================================================

namespace {

constexpr float kTwoPi = 6.28318530718f;

struct AdapterDiscontinuityReport {
    int count = 0;
    size_t worstIndex = 0;
    float worstDelta = 0.0f;
};

struct AdapterSustainedResult {
    bool hasNaN = false;
    size_t nanSampleIndex = 0;
    AdapterDiscontinuityReport discontinuities;
    float peakOutput = 0.0f;
};

/// Run a sustained test through the DistortionAdapter, checking for NaN/Inf
/// and sample-to-sample discontinuities (crackle detection).
AdapterSustainedResult runAdapterSustainedTest(
    DistortionAdapter& adapter,
    float durationSeconds,
    float clickThreshold,
    float frequency = 440.0f,
    float amplitude = 0.5f,
    double sampleRate = 44100.0) {

    AdapterSustainedResult result;
    const size_t totalSamples = static_cast<size_t>(durationSeconds * sampleRate);
    float prevSample = 0.0f;

    for (size_t i = 0; i < totalSamples; ++i) {
        float input = amplitude * std::sin(
            kTwoPi * frequency * static_cast<float>(i) /
            static_cast<float>(sampleRate));

        float sample = adapter.process(input);

        // NaN/Inf check
        if (!result.hasNaN && (std::isnan(sample) || std::isinf(sample))) {
            result.hasNaN = true;
            result.nanSampleIndex = i;
        }

        // Peak tracking
        float absSample = std::abs(sample);
        result.peakOutput = std::max(result.peakOutput, absSample);

        // Discontinuity check
        if (i > 0) {
            float delta = std::abs(sample - prevSample);
            if (delta > clickThreshold) {
                ++result.discontinuities.count;
                if (delta > result.discontinuities.worstDelta) {
                    result.discontinuities.worstDelta = delta;
                    result.discontinuities.worstIndex = i;
                }
            }
        }
        prevSample = sample;
    }

    return result;
}

} // anonymous namespace

TEST_CASE("Fractal through adapter: double-drive crackle detection", "[distortion][fractal][adapter]") {
    // Tests the full adapter signal path where external drive (commonParams_.drive)
    // compounds with fractal's internal drive_ (default 2.0).
    // This is the actual path in the plugin.

    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 3.0f;   // Typical user drive setting
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    adapter.setType(DistortionType::Fractal);

    DistortionParams params;
    params.fractalMode = 0;       // Residual
    params.iterations = 4;
    params.scaleFactor = 0.5f;
    params.frequencyDecay = 0.3f;
    params.fractalFB = 0.0f;
    adapter.setParams(params);
    adapter.reset();

    SECTION("Residual mode - 3 seconds sustained") {
        auto result = runAdapterSustainedTest(adapter, 3.0f, 0.5f);

        CAPTURE(result.peakOutput);
        CAPTURE(result.discontinuities.count);
        CAPTURE(result.discontinuities.worstDelta);
        CAPTURE(result.discontinuities.worstIndex);
        CHECK_FALSE(result.hasNaN);
        CHECK(result.discontinuities.count == 0);
    }

    SECTION("Multiband mode - 3 seconds sustained") {
        params.fractalMode = 1;
        adapter.setParams(params);
        adapter.reset();

        auto result = runAdapterSustainedTest(adapter, 3.0f, 0.5f);

        CAPTURE(result.peakOutput);
        CAPTURE(result.discontinuities.count);
        CAPTURE(result.discontinuities.worstDelta);
        CHECK_FALSE(result.hasNaN);
        CHECK(result.discontinuities.count == 0);
    }

    SECTION("Harmonic mode - 3 seconds sustained") {
        params.fractalMode = 2;
        adapter.setParams(params);
        adapter.reset();

        auto result = runAdapterSustainedTest(adapter, 3.0f, 0.5f);

        CAPTURE(result.peakOutput);
        CAPTURE(result.discontinuities.count);
        CAPTURE(result.discontinuities.worstDelta);
        CHECK_FALSE(result.hasNaN);
        CHECK(result.discontinuities.count == 0);
    }

    SECTION("Cascade mode - 3 seconds sustained") {
        params.fractalMode = 3;
        adapter.setParams(params);
        adapter.reset();

        auto result = runAdapterSustainedTest(adapter, 3.0f, 0.5f);

        CAPTURE(result.peakOutput);
        CAPTURE(result.discontinuities.count);
        CAPTURE(result.discontinuities.worstDelta);
        CHECK_FALSE(result.hasNaN);
        CHECK(result.discontinuities.count == 0);
    }

    SECTION("Feedback mode - 3 seconds sustained") {
        params.fractalMode = 4;
        params.fractalFB = 0.3f;
        adapter.setParams(params);
        adapter.reset();

        auto result = runAdapterSustainedTest(adapter, 3.0f, 0.5f);

        CAPTURE(result.peakOutput);
        CAPTURE(result.discontinuities.count);
        CAPTURE(result.discontinuities.worstDelta);
        CHECK_FALSE(result.hasNaN);
        CHECK(result.discontinuities.count == 0);
    }
}

TEST_CASE("Fractal through adapter: repeated setParams causes filter reset clicks",
          "[distortion][fractal][adapter]") {
    // Simulates the real plugin scenario where the morph system or parameter
    // automation repeatedly calls setParams() every audio block, which triggers
    // fractal_.setFrequencyDecay() -> updateDecayFilters() -> reset() on all
    // biquad filters, causing discontinuities in the output.

    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 3.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    adapter.setType(DistortionType::Fractal);

    DistortionParams params;
    params.fractalMode = 0;       // Residual
    params.iterations = 4;
    params.scaleFactor = 0.5f;
    params.frequencyDecay = 0.5f; // Non-zero to activate decay filters
    params.fractalFB = 0.0f;
    adapter.setParams(params);
    adapter.reset();

    // Process for 3 seconds, calling setParams every 512 samples (every audio block)
    // with the SAME parameter values. This simulates the morph system re-applying
    // parameters every block.
    const size_t totalSamples = static_cast<size_t>(3.0 * kTestSampleRate);
    const size_t blockSize = 512;
    float prevSample = 0.0f;
    int discontinuityCount = 0;
    float worstDelta = 0.0f;
    size_t worstIndex = 0;
    bool hasNaN = false;

    for (size_t pos = 0; pos < totalSamples; pos += blockSize) {
        // Re-apply params every block (simulates morph system / automation)
        adapter.setParams(params);

        size_t thisBlock = std::min(blockSize, totalSamples - pos);
        for (size_t i = 0; i < thisBlock; ++i) {
            float input = 0.5f * std::sin(
                kTwoPi * 440.0f * static_cast<float>(pos + i) /
                static_cast<float>(kTestSampleRate));

            float sample = adapter.process(input);

            if (std::isnan(sample) || std::isinf(sample)) {
                hasNaN = true;
            }

            size_t globalIdx = pos + i;
            if (globalIdx > 0) {
                float delta = std::abs(sample - prevSample);
                if (delta > 0.5f) {
                    ++discontinuityCount;
                    if (delta > worstDelta) {
                        worstDelta = delta;
                        worstIndex = globalIdx;
                    }
                }
            }
            prevSample = sample;
        }
    }

    CAPTURE(discontinuityCount);
    CAPTURE(worstDelta);
    CAPTURE(worstIndex);
    CHECK_FALSE(hasNaN);
    // This test will FAIL before the fix: repeated setParams resets decay filters
    CHECK(discontinuityCount == 0);
}

TEST_CASE("Fractal through adapter: high drive does not produce NaN",
          "[distortion][fractal][adapter]") {
    // Tests that even with high external drive, the fractal adapter chain
    // doesn't produce NaN/Inf. The double-drive issue makes this critical.

    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 8.0f;   // Very high external drive
    commonParams.mix = 1.0f;
    commonParams.toneHz = 4000.0f;
    adapter.setCommonParams(commonParams);

    adapter.setType(DistortionType::Fractal);

    DistortionParams params;
    params.iterations = 8;         // Max iterations
    params.scaleFactor = 0.8f;     // High scale (less decay per level)
    params.frequencyDecay = 0.8f;
    params.fractalFB = 0.4f;

    for (int mode = 0; mode <= 4; ++mode) {
        params.fractalMode = mode;
        adapter.setParams(params);
        adapter.reset();

        auto result = runAdapterSustainedTest(adapter, 2.0f, 1.0f, 440.0f, 0.8f);

        CAPTURE(mode);
        CAPTURE(result.peakOutput);
        CAPTURE(result.discontinuities.count);
        CHECK_FALSE(result.hasNaN);
        // We don't check discontinuity count here since high drive produces
        // extreme distortion, but NaN/Inf must never happen
    }
}

// ==============================================================================
// Quantize (D14) — N-level uniform quantization tests
// ==============================================================================

TEST_CASE("Quantize at Levels 0 produces only the three levels -1 0 +1", "[distortion][digital][quantize]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 1.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    adapter.setType(DistortionType::Quantize);

    DistortionParams params;
    params.quantLevels = 0.0f;  // [0,1] → odd N in [3,63], so 0 = 3 levels (mid-tread, D-010)
    params.dither = 0.0f;
    params.smoothness = 0.0f;
    params.quantOffset = 0.0f;
    adapter.setParams(params);
    adapter.reset();

    // Feed a range of non-zero values — all should snap to -1, 0 or +1
    const float testValues[] = {0.1f, 0.5f, 0.9f, -0.3f, -0.7f};
    for (float val : testValues) {
        float out = adapter.process(val);
        CAPTURE(val);
        CAPTURE(out);
        CHECK((std::abs(out - 1.0f) < 0.01f || std::abs(out) < 0.01f || std::abs(out + 1.0f) < 0.01f));
    }
}

TEST_CASE("Quantize level count affects resolution", "[distortion][digital][quantize]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 1.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    adapter.setType(DistortionType::Quantize);

    const float testSignal = 0.37f;

    // 2 levels (quantLevels = 0): step = 2.0, 0.37 → +1.0
    DistortionParams params;
    params.quantLevels = 0.0f;
    params.dither = 0.0f;
    params.smoothness = 0.0f;
    params.quantOffset = 0.0f;
    adapter.setParams(params);
    adapter.reset();

    float out2 = adapter.process(testSignal);

    // 64 levels (quantLevels = 1): step = 2/63 ≈ 0.032, much finer
    params.quantLevels = 1.0f;
    adapter.setParams(params);
    adapter.reset();

    float out64 = adapter.process(testSignal);

    CAPTURE(out2);
    CAPTURE(out64);
    // 2 levels: 0.37 → 1.0 (large error). 64 levels: 0.37 → ~0.365 (small error)
    CHECK(std::abs(out64 - testSignal) < std::abs(out2 - testSignal));
    // 64-level output should be close to input
    CHECK(out64 == Approx(testSignal).margin(0.04f));
}

TEST_CASE("Quantize offset moves the decision thresholds", "[distortion][digital][quantize]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 1.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    adapter.setType(DistortionType::Quantize);

    // 7 levels, step 1/3: 0.42 is 1.26 steps, below the 1.5 threshold at offset 0 (-> 1/3)
    // and above the 1.25 threshold that offset 0.5 moves it to (-> 2/3).
    const float testSignal = 0.42f;

    // No offset
    DistortionParams params;
    params.quantLevels = 0.1f;  // 2 * round(3.1) + 1 = 7 levels for visible quantization
    params.dither = 0.0f;
    params.smoothness = 0.0f;
    params.quantOffset = 0.0f;
    adapter.setParams(params);
    adapter.reset();

    float outNoOffset = adapter.process(testSignal);

    // With offset
    params.quantOffset = 0.5f;
    adapter.setParams(params);
    adapter.reset();

    float outWithOffset = adapter.process(testSignal);

    CAPTURE(outNoOffset);
    CAPTURE(outWithOffset);
    CHECK(outNoOffset != Approx(outWithOffset).margin(0.001f));
}

TEST_CASE("Quantize dither adds variation to constant input", "[distortion][digital][quantize]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 1.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    adapter.setType(DistortionType::Quantize);

    // Use few levels so dither has visible effect
    DistortionParams params;
    params.quantLevels = 0.1f;  // ~8 levels
    params.dither = 1.0f;       // Full dither
    params.smoothness = 0.0f;
    params.quantOffset = 0.0f;
    adapter.setParams(params);
    adapter.reset();

    // Feed constant signal — dither should cause some outputs to differ
    const float testSignal = 0.3f;
    std::set<float> uniqueOutputs;
    for (int i = 0; i < 100; ++i) {
        uniqueOutputs.insert(adapter.process(testSignal));
    }

    CAPTURE(uniqueOutputs.size());
    // With dither on few levels, we expect at least 2 distinct output values
    CHECK(uniqueOutputs.size() >= 2);
}

TEST_CASE("Quantize smoothness reduces high-frequency energy", "[distortion][digital][quantize]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 1.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    adapter.setType(DistortionType::Quantize);

    // Generate a sine wave, process with and without smoothing
    constexpr int kNumSamples = 512;
    constexpr float kFreq = 440.0f;

    auto processSine = [&](float smoothness) {
        DistortionParams params;
        params.quantLevels = 0.05f;  // ~5 levels for harsh staircase
        params.dither = 0.0f;
        params.smoothness = smoothness;
        params.quantOffset = 0.0f;
        adapter.setParams(params);
        adapter.reset();

        // Measure sample-to-sample differences (proxy for HF energy)
        float totalDiff = 0.0f;
        float prevOut = 0.0f;
        for (int i = 0; i < kNumSamples; ++i) {
            float in = std::sin(2.0f * std::numbers::pi_v<float> * kFreq * static_cast<float>(i)
                                / static_cast<float>(kTestSampleRate));
            float out = adapter.process(in);
            totalDiff += std::abs(out - prevOut);
            prevOut = out;
        }
        return totalDiff;
    };

    float hfNoSmooth = processSine(0.0f);
    float hfFullSmooth = processSine(1.0f);

    CAPTURE(hfNoSmooth);
    CAPTURE(hfFullSmooth);
    // Smoothing should reduce sample-to-sample variation
    CHECK(hfFullSmooth < hfNoSmooth);
}

TEST_CASE("Quantize all 4 params independently affect output", "[distortion][digital][quantize]") {
    DistortionAdapter adapter;
    adapter.prepare(kTestSampleRate, kTestBlockSize);

    DistortionCommonParams commonParams;
    commonParams.drive = 1.0f;
    commonParams.mix = 1.0f;
    commonParams.toneHz = 8000.0f;
    adapter.setCommonParams(commonParams);

    adapter.setType(DistortionType::Quantize);

    // Levels 0.2 = 13 levels, step 1/6: 0.2333 is 1.4 steps, so offset 0.5 (thresholds
    // 0.25 step lower) moves it from level 1 to level 2.
    const float testSignal = 0.2333f;

    // Baseline: mid levels, no dither, no smooth, no offset
    auto getOutput = [&](float levels, float dither, float smooth, float offset) {
        DistortionParams params;
        params.quantLevels = levels;
        params.dither = dither;
        params.smoothness = smooth;
        params.quantOffset = offset;
        adapter.setParams(params);
        adapter.reset();

        // Process enough samples for filter to settle
        float out = 0.0f;
        for (int i = 0; i < 50; ++i) {
            out = adapter.process(testSignal);
        }
        return out;
    };

    float baseline = getOutput(0.2f, 0.0f, 0.0f, 0.0f);

    // Change only levels
    float changedLevels = getOutput(0.8f, 0.0f, 0.0f, 0.0f);
    CHECK(baseline != Approx(changedLevels).margin(0.001f));

    // Change only smoothness (compare against unsmoothed)
    float changedSmooth = getOutput(0.2f, 0.0f, 1.0f, 0.0f);
    CHECK(baseline != Approx(changedSmooth).margin(0.001f));

    // Change only offset
    float changedOffset = getOutput(0.2f, 0.0f, 0.0f, 0.5f);
    CHECK(baseline != Approx(changedOffset).margin(0.001f));
}

// =============================================================================
// D-009 (fix plan T1.06): re-rating on the audio thread
// =============================================================================
// BandProcessor re-rates its adapters on the audio thread when the factor they
// are clocked at changes. setProcessingRate re-runs the prepare() of every member
// except SpectralDistortion (which allocates and stays at the host rate); this
// pins that none of those prepare() calls allocates once prepare() has sized the
// buffers for the highest rate.

TEST_CASE("DistortionAdapter::setProcessingRate re-run under AllocationScope allocates nothing",
          "[disrumpo][distortion][realtime][D-009]") {
    constexpr double kHostRate = 48000.0;
    constexpr int kMaxFactor = 4;
    auto adapter = std::make_unique<DistortionAdapter>();
    adapter->prepare(kHostRate, kTestBlockSize * kMaxFactor, kMaxFactor);
    adapter->setCommonParams({.drive = 2.0f, .mix = 1.0f, .toneHz = 4000.0f});

    std::size_t allocations = 0;
    double rateAtHost = 0.0;
    double rateAt4x = 0.0;
    double rateAboveMax = 0.0;
    {
        TestHelpers::AllocationScope scope;
        for (int t = 0; t < static_cast<int>(DistortionType::COUNT); ++t) {
            adapter->setType(static_cast<DistortionType>(t));
            for (const int factor : {2, 4, 1, 4, 2, 1}) {
                adapter->setProcessingRate(kHostRate * factor);
                for (int i = 0; i < 64; ++i) {
                    (void)adapter->process(0.25f * static_cast<float>(i % 8) - 0.875f);
                }
            }
        }
        adapter->setProcessingRate(kHostRate);
        rateAtHost = adapter->getProcessingRate();
        adapter->setProcessingRate(kHostRate * kMaxFactor);
        rateAt4x = adapter->getProcessingRate();
        adapter->setProcessingRate(kHostRate * 8);  // clamps to the prepared maximum
        rateAboveMax = adapter->getProcessingRate();
        allocations = TestHelpers::AllocationDetector::instance().getAllocationCount();
    }
    // (Until T2.10 the Granular latency, grain size in samples, showed the rate; Granular
    // has no latency since T2.10, so the adapter's processing rate is read directly.)
    INFO("Processing rate: host " << rateAtHost << ", 4x " << rateAt4x << ", 8x request " << rateAboveMax << " Hz");
    REQUIRE(allocations == 0);
    REQUIRE(rateAtHost == kHostRate);
    REQUIRE(rateAt4x == kHostRate * kMaxFactor);
    REQUIRE(rateAboveMax == rateAt4x);
}

// =============================================================================
// D-142 / D-075 (fix plan T1.22): silent input stays silent, no DC on the output
// =============================================================================

namespace {

constexpr double kSilenceTestRate = 48000.0;

double adapterRmsDb(const std::vector<float>& x, std::size_t from) {
    double s = 0.0;
    for (std::size_t i = from; i < x.size(); ++i) s += static_cast<double>(x[i]) * x[i];
    const double rms = std::sqrt(s / static_cast<double>(x.size() - from));
    return rms > 1e-12 ? 20.0 * std::log10(rms) : -240.0;
}

double adapterMean(const std::vector<float>& x, std::size_t from) {
    double s = 0.0;
    for (std::size_t i = from; i < x.size(); ++i) s += x[i];
    return s / static_cast<double>(x.size() - from);
}

/// Render `in` through a fresh adapter of `type` at 48 kHz, drive 10 (the Drive knob at 1.0).
std::vector<float> renderAdapter(DistortionType type, const DistortionParams& params,
                                 const std::vector<float>& in) {
    auto adapter = std::make_unique<DistortionAdapter>();
    adapter->prepare(kSilenceTestRate, kTestBlockSize);
    adapter->setCommonParams({.drive = 10.0f, .mix = 1.0f, .toneHz = 4000.0f});
    adapter->setType(type);
    adapter->setParams(params);
    (*adapter).reset();
    std::vector<float> out(in.size());
    for (std::size_t i = 0; i < in.size(); ++i) out[i] = adapter->process(in[i]);
    return out;
}

std::size_t countNonFinite(const std::vector<float>& x) {
    return static_cast<std::size_t>(std::count_if(x.begin(), x.end(), [](float v) {
        return !Krate::DSP::detail::isFinite(v);
    }));
}

}  // namespace

TEST_CASE("Adapter self-noise is below -90 dBFS for every type",
          "[disrumpo][selfnoise][D-142][D-075]") {
    const std::vector<float> silence(static_cast<std::size_t>(kSilenceTestRate), 0.0f);  // 1 s
    const auto half = silence.size() / 2;

    for (int t = 0; t < static_cast<int>(DistortionType::COUNT); ++t) {
        const auto type = static_cast<DistortionType>(t);
        const auto out = renderAdapter(type, DistortionParams{}, silence);
        const double rmsDb = adapterRmsDb(out, half);
        INFO("type " << t << " (" << getTypeName(type) << "): RMS of the last 0.5 s " << rmsDb
             << " dBFS, non-finite " << countNonFinite(out));
        CHECK(countNonFinite(out) == 0);
        CHECK(rmsDb <= -90.0);
        // Quantize is mid-tread: 0 is a level, so silence maps to exact zero (D-010 / D-143).
        if (type == DistortionType::Quantize)
            CHECK(std::all_of(out.begin(), out.end(), [](float v) { return v == 0.0f; }));
    }
}

// D-010 / D-143 (fix plan T2.07): the quantiser decoded index (x + 1) / step on a grid with
// no level at 0 for an even or fractional level count, so silence became DC (Levels 0: +1.0).
TEST_CASE("Quantize outputs 0 for 4096 zeros at levels 0 / 0.01 / 0.1 / 0.5 and offset 0 / 0.5",
          "[disrumpo][quantize][D-010][D-143]") {
    const std::vector<float> zeros(4096, 0.0f);
    for (const float levels : {0.0f, 0.01f, 0.1f, 0.5f}) {
        for (const float offset : {0.0f, 0.5f}) {
            DistortionParams params;
            params.quantLevels = levels;
            params.dither = 0.0f;
            params.quantOffset = offset;
            const auto out = renderAdapter(DistortionType::Quantize, params, zeros);
            const double mean = adapterMean(out, 0);
            double maxAbs = 0.0;
            for (const float v : out) maxAbs = std::max(maxAbs, std::fabs(static_cast<double>(v)));
            std::printf("D-010 Quantize levels %.2f offset %.1f on zeros: mean %.6f, max|out| %.6f\n",
                        static_cast<double>(levels), static_cast<double>(offset), mean, maxAbs);
            INFO("levels " << levels << " offset " << offset << ": mean " << mean << ", max|out| " << maxAbs);
            CHECK(std::fabs(mean) < 1e-4);
            CHECK(maxAbs < 1e-4);
        }
    }
}

TEST_CASE("Tube and Temporal(Diode/Tube curve) output has no DC", "[disrumpo][dc][D-075]") {
    // 2 s of a 100 Hz sine at -6 dBFS; the mean is read over the last 1 s (100 whole cycles).
    std::vector<float> sine(static_cast<std::size_t>(2.0 * kSilenceTestRate));
    for (std::size_t i = 0; i < sine.size(); ++i) {
        sine[i] = 0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 100.0 *
                                                     static_cast<double>(i) / kSilenceTestRate));
    }
    const auto lastSecond = sine.size() / 2;

    SECTION("Tube, bias -1 and +1") {
        for (const float bias : {-1.0f, 1.0f}) {
            DistortionParams p;
            p.bias = bias;
            p.sag = 0.5f;     // the processor's default slot values (0.5)
            p.satStage = 2;
            const auto out = renderAdapter(DistortionType::Tube, p, sine);
            const double dc = adapterMean(out, lastSecond);
            INFO("Tube bias " << bias << ": mean of the last 1 s " << dc);
            CHECK(countNonFinite(out) == 0);
            CHECK(std::fabs(dc) < 1e-3);
        }
    }

    SECTION("Temporal, Diode (curve 7) and Tube (curve 8)") {
        for (const float curve : {0.875f, 1.0f}) {
            DistortionParams p;
            p.dynamicCurve = curve;
            const auto out = renderAdapter(DistortionType::Temporal, p, sine);
            const double dc = adapterMean(out, lastSecond);
            INFO("Temporal curve slot " << curve << ": mean of the last 1 s " << dc);
            CHECK(countNonFinite(out) == 0);
            CHECK(std::fabs(dc) < 1e-3);
        }
    }
}

// =============================================================================
// Fix plan Phase 2: adapter routing of the shared processors (T2.01, T2.02, T2.04, T2.05)
// =============================================================================

namespace {

/// Render `in` through a fresh adapter of `type` at 48 kHz with the given common params.
std::vector<float> renderAdapterWith(DistortionType type, const DistortionParams& params,
                                     const DistortionCommonParams& common,
                                     const std::vector<float>& in) {
    auto adapter = std::make_unique<DistortionAdapter>();
    adapter->prepare(kSilenceTestRate, kTestBlockSize);
    adapter->setCommonParams(common);
    adapter->setType(type);
    adapter->setParams(params);
    (*adapter).reset();
    std::vector<float> out(in.size());
    for (std::size_t i = 0; i < in.size(); ++i) out[i] = adapter->process(in[i]);
    return out;
}

std::vector<float> sineAt48k(double freqHz, float amplitude, std::size_t length) {
    std::vector<float> x(length);
    for (std::size_t i = 0; i < length; ++i) {
        x[i] = amplitude * static_cast<float>(std::sin(2.0 * std::numbers::pi * freqHz *
                                                       static_cast<double>(i) / kSilenceTestRate));
    }
    return x;
}

/// Level in dB of the `freqHz` component of x[from, end) (single-bin DFT; the window holds
/// a whole number of cycles of the frequencies used here).
double toneLevelDb(const std::vector<float>& x, std::size_t from, double freqHz) {
    double re = 0.0;
    double im = 0.0;
    for (std::size_t i = from; i < x.size(); ++i) {
        const double ph = 2.0 * std::numbers::pi * freqHz * static_cast<double>(i) / kSilenceTestRate;
        re += static_cast<double>(x[i]) * std::cos(ph);
        im -= static_cast<double>(x[i]) * std::sin(ph);
    }
    const double amplitude = 2.0 * std::sqrt(re * re + im * im) / static_cast<double>(x.size() - from);
    return 20.0 * std::log10(std::max(amplitude, 1e-12));
}

}  // namespace

// D-076 (T2.01): FuzzProcessor's own tone biquad defaulted to tone 0.5 (~1789 Hz) under the
// adapter's tone filter, so node Tone could not open Fuzz / AsymmetricFuzz. FuzzProcessor
// blends (1 - sustain) of the dry input past that biquad, so sustain 1 (fully wet) is the
// setting that exposes it; sustain 0.5 is the default slot value.
TEST_CASE("Fuzz passes 4 kHz within 6 dB of 500 Hz at node tone 8000 Hz",
          "[disrumpo][distortion][fuzz][D-076]") {
    constexpr std::size_t kLength = 24000;  // 0.5 s
    constexpr std::size_t kFrom = 12000;    // last 0.25 s: 125 / 1000 whole cycles
    const DistortionCommonParams common{.drive = 1.0f, .mix = 1.0f, .toneHz = 8000.0f};

    for (const auto type : {DistortionType::Fuzz, DistortionType::AsymmetricFuzz}) {
        for (const float sustain : {0.5f, 1.0f}) {
            DistortionParams p;
            p.sustain = sustain;
            p.body = 0.0f;       // AsymmetricFuzz body filter fully open (20 kHz)
            p.asymmetry = 0.0f;  // AsymmetricFuzz: its +0.15 offset pins sustain 1 in saturation
            const double level500 = toneLevelDb(
                renderAdapterWith(type, p, common, sineAt48k(500.0, 0.1f, kLength)), kFrom, 500.0);
            const double level4k = toneLevelDb(
                renderAdapterWith(type, p, common, sineAt48k(4000.0, 0.1f, kLength)), kFrom, 4000.0);
            INFO(getTypeName(type) << ", sustain " << sustain << ": 500 Hz " << level500
                 << " dB, 4 kHz " << level4k << " dB, difference " << (level4k - level500) << " dB");
            CHECK(std::fabs(level4k - level500) <= 6.0);
        }
    }
}

// D-077 (T2.02): a multi-stage Tube ran every stage through ONE TubeStage, so its DC
// blocker and smoothers saw the stages interleaved as if they were successive samples.
TEST_CASE("Tube with 3 stages and bias 0.5 has no DC and matches four independent stages",
          "[disrumpo][distortion][tube][D-077]") {
    constexpr std::size_t kLength = 96000;      // 2 s
    constexpr std::size_t kLastSecond = 48000;  // mean over the last 1 s (100 whole cycles)
    const DistortionCommonParams common{.drive = 2.0f, .mix = 1.0f, .toneHz = 8000.0f};
    DistortionParams p;
    p.bias = 0.5f;
    p.sag = 0.5f;     // the default slot value
    p.satStage = 3;   // four stages
    const auto in = sineAt48k(100.0, 0.5f, kLength);
    const auto out = renderAdapterWith(DistortionType::Tube, p, common, in);

    // Reference: four separately prepared TubeStages in series, then the adapter's own
    // post chain (10 Hz DC blocker, one-pole tone filter at the node tone).
    std::array<Krate::DSP::TubeStage, 4> stages;
    for (auto& stage : stages) {
        stage.prepare(kSilenceTestRate, static_cast<std::size_t>(kTestBlockSize));
        stage.setBias(p.bias);
        stage.setSaturationAmount(p.sag);
        stage.reset();
    }
    Krate::DSP::DCBlocker dcBlocker;
    dcBlocker.prepare(kSilenceTestRate, 10.0f);
    Krate::DSP::OnePoleLP tone;
    tone.prepare(kSilenceTestRate);
    tone.setCutoff(common.toneHz);
    std::vector<float> cascade(kLength);
    std::vector<float> reference(kLength);
    // Re-baselined (drive re-stage, user ruling 2026-11-10): the stages see the input x drive x 8
    // and their output is brought back down by 8 before the adapter's DC blocker and tone filter
    for (std::size_t i = 0; i < kLength; ++i) {
        float x = in[i] * common.drive * 8.0f;
        for (auto& stage : stages) stage.process(&x, 1);
        x *= 1.0f / 8.0f;
        cascade[i] = x;
        reference[i] = tone.process(dcBlocker.process(x));
    }

    float maxDiff = 0.0f;
    for (std::size_t i = 0; i < kLength; ++i) maxDiff = std::max(maxDiff, std::fabs(out[i] - reference[i]));
    const double dc = adapterMean(out, kLastSecond);
    INFO("adapter mean of the last 1 s " << dc << ", four-stage cascade (before the adapter's DC blocker) mean "
         << adapterMean(cascade, kLastSecond) << ", max |adapter - reference| " << maxDiff);
    CHECK(countNonFinite(out) == 0);
    CHECK(std::fabs(dc) < 1e-3);
    CHECK(maxDiff < 1e-4f);
}

// D-079 (T2.04): GranularDistortion's internal drive (default 5) multiplied the adapter's
// drive pre-scale inside every grain.
TEST_CASE("Granular at drive 1 on -20 dBFS sine peaks below -12 dBFS",
          "[disrumpo][distortion][granular][D-079]") {
    DistortionParams p;
    // Slot 0 = processor density 1 (one grain at a time). Denser settings sum up to 8
    // overlapping grains without normalisation, which is the processor's overlap gain,
    // not its drive.
    p.grainDensity = 0.0f;
    const auto out = renderAdapterWith(DistortionType::Granular, p,
                                       {.drive = 1.0f, .mix = 1.0f, .toneHz = 8000.0f},
                                       sineAt48k(1000.0, 0.1f, 48000));  // 1 s
    float peak = 0.0f;
    for (const float v : out) peak = std::max(peak, std::fabs(v));
    const double peakDb = 20.0 * std::log10(std::max(static_cast<double>(peak), 1e-12));
    INFO("Granular drive 1, -20 dBFS 1 kHz sine: output peak " << peak << " (" << peakDb << " dBFS)");
    CHECK(countNonFinite(out) == 0);
    CHECK(peakDb < -12.0);
}

// D-083 / D-102 (T2.05): the Bits slot mapped to [1, 16] while BitCrusher clamps to
// [4, 16], so the bottom 20 % of the knob all sounded like 4 bits.
#include "processor/processor.h"

TEST_CASE("Bitcrush slot 0.0 and 0.15 give different output",
          "[disrumpo][distortion][bitcrush][D-083][D-102]") {
    const auto bitcrushParams = [](float bitsSlot) {
        std::array<float, MorphNode::kShapeSlotCount> slots{};  // dither 0, Truncate, jitter 0
        slots[0] = bitsSlot;
        DistortionParams p;
        Processor::mapShapeSlotsToParams(DistortionType::Bitcrush, slots.data(), p);
        return p;
    };
    INFO("bitDepth at slot 0 / 0.5 / 1: " << bitcrushParams(0.0f).bitDepth << " / "
         << bitcrushParams(0.5f).bitDepth << " / " << bitcrushParams(1.0f).bitDepth);

    const DistortionCommonParams common{.drive = 1.0f, .mix = 1.0f, .toneHz = 8000.0f};
    const auto in = sineAt48k(440.0, 0.5f, 4800);  // 0.1 s
    const auto at0 = renderAdapterWith(DistortionType::Bitcrush, bitcrushParams(0.0f), common, in);
    const auto at015 = renderAdapterWith(DistortionType::Bitcrush, bitcrushParams(0.15f), common, in);
    double sumSq = 0.0;
    for (std::size_t i = 0; i < in.size(); ++i) {
        const double d = static_cast<double>(at0[i]) - static_cast<double>(at015[i]);
        sumSq += d * d;
    }
    const double rmsDiff = std::sqrt(sumSq / static_cast<double>(in.size()));
    INFO("bitDepth at slot 0.15: " << bitcrushParams(0.15f).bitDepth << "; RMS of (slot 0 - slot 0.15) output "
         << rmsDiff);
    CHECK(rmsDiff > 1e-3);
}

// =============================================================================
// D-078 (T2.03): Feedback type. The Curve slot was never routed to FeedbackDistortion,
// the Thr slot was inverted (slot 1 = -24 dB) and Lim off still soft-limited at 0 dB.
// =============================================================================

namespace {

struct FeedbackSlots {
    float feedback = 0.8f;   // slot 0: 0.8 * 1.5 = feedback 1.2 (runaway)
    float curve = 0.0f;      // slot 2
    float filter = 0.0f;     // slot 3: 0 = Off, 1/3 = LP, 2/3 = BP, 1 = HP
    float freq = 0.5f;       // slot 4
    float stage = 0.0f;      // slot 5: one stage
    float limiter = 1.0f;    // slot 6: on
    float threshold = 1.0f;  // slot 7
};

DistortionParams feedbackParams(const FeedbackSlots& s) {
    std::array<float, MorphNode::kShapeSlotCount> slots{};
    slots[0] = s.feedback;
    slots[1] = 9.0f / 99.0f;  // 10 ms delay (100 Hz resonance)
    slots[2] = s.curve;
    slots[3] = s.filter;
    slots[4] = s.freq;
    slots[5] = s.stage;
    slots[6] = s.limiter;
    slots[7] = s.threshold;
    slots[8] = 0.0f;  // decay off
    DistortionParams p;
    Processor::mapShapeSlotsToParams(DistortionType::FeedbackDist, slots.data(), p);
    return p;
}

std::vector<float> renderFeedback(const FeedbackSlots& s, const std::vector<float>& in) {
    return renderAdapterWith(DistortionType::FeedbackDist, feedbackParams(s),
                             {.drive = 1.0f, .mix = 1.0f, .toneHz = 8000.0f}, in);
}

float peakFrom(const std::vector<float>& x, std::size_t from) {
    float peak = 0.0f;
    for (std::size_t i = from; i < x.size(); ++i) peak = std::max(peak, std::fabs(x[i]));
    return peak;
}

double linToDb(double v) { return 20.0 * std::log10(std::max(v, 1e-12)); }

}  // namespace

TEST_CASE("FeedbackDist fbCurve changes output", "[disrumpo][distortion][feedback][D-078]") {
    // Natural decay (feedback 0.75), limiter off, 200 Hz at -6 dBFS: the Curve slot picks the
    // loop's waveshaper (slot 0 = Tanh, slot 1 = Tube).
    const auto in = sineAt48k(200.0, 0.5f, 48000);  // 1 s, RMS over the last 0.5 s
    FeedbackSlots s;
    s.feedback = 0.5f;
    s.limiter = 0.0f;
    s.curve = 0.0f;
    const auto atTanh = renderFeedback(s, in);
    s.curve = 1.0f;
    const auto atTube = renderFeedback(s, in);
    const double rms0 = adapterRmsDb(atTanh, 24000);
    const double rms1 = adapterRmsDb(atTube, 24000);
    INFO("Curve slot 0: RMS " << rms0 << " dBFS; slot 1: RMS " << rms1 << " dBFS; difference "
         << (rms1 - rms0) << " dB");
    CHECK(countNonFinite(atTanh) == 0);
    CHECK(countNonFinite(atTube) == 0);
    CHECK(std::fabs(rms1 - rms0) > 1.0);
}

TEST_CASE("FeedbackDist higher Thr gives higher peak", "[disrumpo][distortion][feedback][D-078]") {
    // Runaway (feedback 1.2), limiter on: the peak over the last 0.5 s tracks the threshold.
    // Thr slot 0 / 0.5 / 1 = -24 / -12 / 0 dB.
    const auto in = sineAt48k(200.0, 0.5f, 48000);
    std::array<float, 3> peaks{};
    const std::array<float, 3> thrSlots{0.0f, 0.5f, 1.0f};
    for (std::size_t k = 0; k < thrSlots.size(); ++k) {
        FeedbackSlots s;
        s.threshold = thrSlots[k];
        const auto out = renderFeedback(s, in);
        CHECK(countNonFinite(out) == 0);
        peaks[k] = peakFrom(out, 24000);
    }
    INFO("peak at Thr slot 0 / 0.5 / 1: " << linToDb(peaks[0]) << " / " << linToDb(peaks[1]) << " / "
         << linToDb(peaks[2]) << " dBFS");
    CHECK(peaks[0] < peaks[1]);
    CHECK(peaks[1] < peaks[2]);
}

TEST_CASE("FeedbackDist limiter off does not limit", "[disrumpo][distortion][feedback][D-078]") {
    // Feedback 1.2 (runaway). The primitive's limiter holds its output within threshold + 3 dB
    // (x1.41); the adapter's own 10 Hz DC blocker after it lifts the peak to x1.50 (+3.5 dB,
    // primitive probe: 0.3541 raw -> 0.3777 after the DC blocker at -12 dB), so "on" is checked
    // against threshold + 4 dB. With the limiter off nothing caps the loop.
    // Re-baselined (drive re-stage, user ruling 2026-11-10): the input is 0.5 x kOldStagingScale,
    // so the loop runs as it did before the re-stage, and the adapter's output is the old one
    // 18.06 dB lower: every bound below moves by kOutDb. At 0.5 the loop ran 18 dB hotter, its
    // Cubic curve held the 4-stage highpass below the threshold and the limiter never engaged.
    const auto in = sineAt48k(200.0, 0.5f * kOldStagingScale, 48000);
    const double kOutDb = 20.0 * std::log10(static_cast<double>(kOldStagingScale));  // -18.06

    SECTION("Thr -12 dB: off exceeds threshold + 4 dB, on stays within it") {
        FeedbackSlots s;
        s.threshold = 0.5f;  // -12 dB
        const double boundDb = -12.0 + 4.0 + kOutDb;
        s.limiter = 1.0f;
        const float peakOn = peakFrom(renderFeedback(s, in), 24000);
        s.limiter = 0.0f;
        const float peakOff = peakFrom(renderFeedback(s, in), 24000);
        INFO("Thr -12 dB, Tanh, filter off: peak limiter on " << linToDb(peakOn) << " dBFS, limiter off "
             << linToDb(peakOff) << " dBFS (bound " << boundDb << " dBFS)");
        CHECK(linToDb(peakOn) <= boundDb);
        CHECK(linToDb(peakOff) > boundDb);
    }

    SECTION("Thr 0 dB: off passes +4 dBFS where on is held within it") {
        // Cubic curve (slot 0.25) into a 4-stage highpass at 1019 Hz rings past +3 dBFS
        // unlimited (primitive probe: 2.34 off vs 1.41 on).
        FeedbackSlots s;
        s.curve = 0.25f;   // Cubic
        s.filter = 1.0f;   // HP
        s.freq = 0.05f;    // 20 + 0.05 * 19980 = 1019 Hz
        s.stage = 1.0f;    // four stages
        s.threshold = 1.0f;
        s.limiter = 1.0f;
        const float peakOn = peakFrom(renderFeedback(s, in), 24000);
        s.limiter = 0.0f;
        const float peakOff = peakFrom(renderFeedback(s, in), 24000);
        INFO("Thr 0 dB, Cubic, 4-stage HP at 1019 Hz: peak limiter on " << linToDb(peakOn)
             << " dBFS, limiter off " << linToDb(peakOff) << " dBFS");
        CHECK(linToDb(peakOn) <= 4.0 + kOutDb);
        CHECK(linToDb(peakOff) > 4.0 + kOutDb);
    }

    SECTION("limiter off stays finite and bounded at feedback 1.5 for 5 s, every curve and filter") {
        const auto longIn = sineAt48k(200.0, 0.5f, 5 * std::size_t{48000});
        float worst = 0.0f;
        std::size_t nonFinite = 0;
        for (int curve = 0; curve <= 8; ++curve) {
            for (int filter = 0; filter <= 3; ++filter) {
                FeedbackSlots w;
                w.feedback = 1.0f;  // 1.5
                w.curve = static_cast<float>(curve) / 8.0f;
                w.filter = static_cast<float>(filter) / 3.0f;
                w.freq = 0.05f;
                w.stage = 1.0f;
                w.limiter = 0.0f;
                const auto out = renderFeedback(w, longIn);
                nonFinite += countNonFinite(out);
                worst = std::max(worst, peakFrom(out, 0));
            }
        }
        INFO("limiter off, feedback 1.5, 9 curves x 4 filters x 5 s: max |out| " << worst << " ("
             << linToDb(worst) << " dBFS), non-finite samples " << nonFinite);
        CHECK(nonFinite == 0);
        CHECK(worst < 16.0f);
    }
}

// =============================================================================
// Type changes reset the new processor and fade (audit D-032, D-080; fix plan T2.13)
// =============================================================================
// setType only switched processRaw to the new type's processor, which resumed with
// whatever it held from its last use: a FeedbackDist delay line, a Granular buffer,
// Spectral frames. Switching back to such a type replayed old audio.
// =============================================================================

TEST_CASE("Switching FeedbackDist -> SoftClip -> FeedbackDist does not replay old audio",
          "[disrumpo][distortion][type-switch][D-080][D-032]") {
    auto adapter = std::make_unique<DistortionAdapter>();
    adapter->prepare(kTestSampleRate, kTestBlockSize);
    DistortionParams p;
    p.feedback = 0.9f;
    adapter->setType(DistortionType::FeedbackDist);
    adapter->setParams(p);
    adapter->setCommonParams({.drive = 2.0f, .mix = 1.0f, .toneHz = 8000.0f});

    // 0.5 s of a loud 220 Hz sine fills the feedback delay line
    const auto half = static_cast<std::size_t>(kTestSampleRate / 2.0);
    float loudPeak = 0.0f;
    for (std::size_t n = 0; n < half; ++n) {
        const float x = 0.8f * std::sin(2.0f * std::numbers::pi_v<float> * 220.0f *
                                        static_cast<float>(n) / static_cast<float>(kTestSampleRate));
        loudPeak = std::max(loudPeak, std::abs(adapter->process(x)));
    }

    // SoftClip for 1 s of silence, then back to FeedbackDist (setNodes order: type, params)
    adapter->setType(DistortionType::SoftClip);
    adapter->setParams(p);
    for (std::size_t n = 0; n < 2 * half; ++n) (void)adapter->process(0.0f);
    adapter->setType(DistortionType::FeedbackDist);
    adapter->setParams(p);
    float replayPeak = 0.0f;
    for (std::size_t n = 0; n < static_cast<std::size_t>(kTestSampleRate / 10.0); ++n)
        replayPeak = std::max(replayPeak, std::abs(adapter->process(0.0f)));

    std::printf("D-080 FeedbackDist (feedback 0.9) -> SoftClip -> FeedbackDist: peak while loud %.4f, max |out| "
                "in 100 ms of silence after switching back %.3g\n",
                static_cast<double>(loudPeak), static_cast<double>(replayPeak));
    REQUIRE(loudPeak > 0.1f);
    REQUIRE(replayPeak < 1e-4f);
}

TEST_CASE("Re-activating a FeedbackDist morph node does not replay old audio",
          "[disrumpo][morph][type-switch][D-032]") {
    // Nodes SoftClip / SineFold / FeedbackDist (feedback 0.9) at x = 0.75: node C runs while
    // a loud sine plays, the node count drops to 2 for 1 s of silence (C stops being
    // processed), then returns to 3 with silence still at the input.
    auto engine = std::make_unique<MorphEngine>();
    engine->prepare(kTestSampleRate, kTestBlockSize);
    std::array<MorphNode, kMaxMorphNodes> nodes{
        MorphNode(0, 0.0f, 0.0f, DistortionType::SoftClip), MorphNode(1, 1.0f, 0.0f, DistortionType::SineFold),
        MorphNode(2, 0.0f, 1.0f, DistortionType::FeedbackDist), MorphNode(3, 1.0f, 1.0f, DistortionType::Tube)};
    nodes[2].params.feedback = 0.9f;
    engine->setNodes(nodes, 3);
    engine->setMode(MorphMode::Linear1D);
    engine->setMorphPosition(0.75f, 0.0f);
    (*engine).reset();

    const auto half = static_cast<std::size_t>(kTestSampleRate / 2.0);
    for (std::size_t n = 0; n < half; ++n) {
        (void)engine->process(0.8f * std::sin(2.0f * std::numbers::pi_v<float> * 220.0f * static_cast<float>(n) /
                                              static_cast<float>(kTestSampleRate)));
    }
    engine->setNodes(nodes, 2);
    for (std::size_t n = 0; n < 2 * half; ++n) (void)engine->process(0.0f);
    engine->setNodes(nodes, 3);
    float replayPeak = 0.0f;
    for (std::size_t n = 0; n < static_cast<std::size_t>(kTestSampleRate / 10.0); ++n)
        replayPeak = std::max(replayPeak, std::abs(engine->process(0.0f)));
    std::printf("D-032 FeedbackDist node C re-activated after 1 s at 2 nodes: max |out| in 100 ms of silence %.3g\n",
                static_cast<double>(replayPeak));
    REQUIRE(replayPeak < 1e-4f);
}

TEST_CASE("A type change fades the output over 5 ms instead of stepping",
          "[disrumpo][distortion][type-switch][D-141]") {
    // HardClip at threshold 0 and ceiling 0 holds a DC input of 0.5 at 0.1; SoftClip (knee
    // 0.5: linear up to 0.5) passes it at 0.5. Without the fade that is a 0.4 step, smoothed
    // only by the 8 kHz tone filter.
    auto adapter = std::make_unique<DistortionAdapter>();
    adapter->prepare(kTestSampleRate, kTestBlockSize);
    DistortionParams p;
    p.threshold = 0.0f;
    p.ceiling = 0.0f;
    adapter->setType(DistortionType::HardClip);
    adapter->setParams(p);
    adapter->setCommonParams({.drive = 1.0f, .mix = 1.0f, .toneHz = 8000.0f});
    // Re-baselined (drive re-stage, user ruling 2026-11-10): DC 0.5 x kOldStagingScale, so both
    // shapers see the DC they saw before and every output is the old one / 8: the 0.2 bar on
    // the total change is 0.2 / 8 (at 0.5 both types sat near their ceilings, 0.1125 apart)
    const float dcIn = 0.5f * kOldStagingScale;
    for (int n = 0; n < 4410; ++n) (void)adapter->process(dcIn);
    const float before = adapter->process(dcIn);

    adapter->setType(DistortionType::SoftClip);
    adapter->setParams(p);
    const auto fadeLen = static_cast<int>(0.005 * kTestSampleRate);
    std::vector<float> y(static_cast<std::size_t>(2 * fadeLen));
    for (auto& v : y) v = adapter->process(dcIn);
    float maxStep = std::abs(y[0] - before);
    for (std::size_t n = 1; n < y.size(); ++n) maxStep = std::max(maxStep, std::abs(y[n] - y[n - 1]));
    const float settled = y.back();
    std::printf("D-141 HardClip -> SoftClip on DC 0.5: before %.4f, after %.4f, largest step %.5f (total change "
                "%.4f over %d samples)\n",
                static_cast<double>(before), static_cast<double>(settled), static_cast<double>(maxStep),
                static_cast<double>(settled - before), fadeLen);
    REQUIRE(std::abs(settled - before) > 0.2f * kOldStagingScale);
    // A linear 5 ms ramp moves by total / fadeLen per sample (plus the tone filter's settling)
    REQUIRE(maxStep <= 1.5f * std::abs(settled - before) / static_cast<float>(fadeLen));
}

TEST_CASE("Type changes through all 26 types allocate nothing", "[disrumpo][distortion][type-switch][realtime][D-032]") {
    auto adapter = std::make_unique<DistortionAdapter>();
    adapter->prepare(kTestSampleRate, kTestBlockSize);
    adapter->setCommonParams({.drive = 2.0f, .mix = 1.0f, .toneHz = 4000.0f});
    const DistortionParams p;
    for (int i = 0; i < 512; ++i) (void)adapter->process(0.25f * static_cast<float>(i % 8) - 0.875f);

    std::size_t allocations = 0;
    {
        TestHelpers::AllocationScope scope;
        for (int round = 0; round < 2; ++round) {
            for (int t = 0; t < static_cast<int>(DistortionType::COUNT); ++t) {
                adapter->setType(static_cast<DistortionType>(t));
                adapter->setParams(p);
                for (int i = 0; i < 512; ++i) (void)adapter->process(0.25f * static_cast<float>(i % 8) - 0.875f);
            }
        }
        allocations = TestHelpers::AllocationDetector::instance().getAllocationCount();
    }
    std::printf("D-032 52 type changes with 512 samples each: %zu allocations\n", allocations);
    REQUIRE(allocations == 0);
}

#include <krate/dsp/core/random.h>
#include <krate/dsp/primitives/pink_noise_filter.h>

// D-144 (T3.01): the fold, Chaos and Granular types ran without the DC blocker; with
// the shape slots of the factory presets that measured |DC| >= 0.01 on pink noise they
// leave DC on the output (Serge_Bass low band alone: 0.056).
TEST_CASE("Fold, Chaos and Granular outputs carry no DC", "[disrumpo][dc][D-144]") {
    struct Case {
        const char* label;
        DistortionType type;
        float drive;
        double sineHz;  ///< a whole number of cycles in 1 s at 48 kHz
        std::array<float, MorphNode::kShapeSlotCount> slots;
    };
    // Slot values as tools/disrumpo_preset_generator.cpp writes them for those presets
    const Case cases[] = {
        {.label = "Serge_Bass low band", .type = DistortionType::SergeFold, .drive = 2.5f, .sineHz = 100.0,
         .slots = {1.0f / 11.0f, 0.5f, 0.0f, 0.55f, 0.3f, 0.15f, 0.5f, 0.5f, 0.5f, 0.5f}},
        {.label = "Serge_Madness mid band", .type = DistortionType::SineFold, .drive = 3.5f, .sineHz = 100.0,
         .slots = {4.0f / 11.0f, 0.7f, 0.6f, 0.55f, 0.05f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f}},
        {.label = "Serge_Madness high band slots with bias 0.1", .type = DistortionType::TriangleFold,
         .drive = 3.0f, .sineHz = 100.0,
         .slots = {3.0f / 11.0f, 0.4f, 0.8f, 0.55f, 0.1f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f}},
        {.label = "Chaos_Engine low band node A", .type = DistortionType::Chaos, .drive = 2.5f, .sineHz = 100.0,
         .slots = {0.0f, 4.99f / 99.99f, 0.7f, 0.6f, 0.6f, 0.5f, 0.0f, 0.5f, 0.5f, 0.5f}},
        // Granular's DC shows on noise, not on a sine (0.00075 at 25 Hz): 0 Hz = pink noise
        {.label = "Formant_Pad low band, pink noise", .type = DistortionType::Granular, .drive = 1.0f, .sineHz = 0.0,
         .slots = {55.0f / 95.0f, 0.3f, 0.1f, 0.1f, 0.4f, 0.6f, 2.0f / 3.0f, 1.0f / 3.0f, 0.0f, 0.5f}},
    };
    const auto length = static_cast<std::size_t>(2.0 * kSilenceTestRate);
    // Pink noise with its 2 s mean removed, peak -6 dBFS; its mean is read over all 2 s
    std::vector<float> pink(length);
    {
        Krate::DSP::Xorshift32 rng(0x7301u);
        Krate::DSP::PinkNoiseFilter filter;
        double sum = 0.0;
        for (auto& v : pink) {
            v = filter.process(rng.nextFloat());
            sum += v;
        }
        const auto mean = static_cast<float>(sum / static_cast<double>(length));
        float peak = 0.0f;
        for (auto& v : pink) {
            v -= mean;
            peak = std::max(peak, std::fabs(v));
        }
        for (auto& v : pink) v *= 0.5f / peak;
    }
    for (const auto& c : cases) {
        // 2 s of sine at -6 dBFS, the mean read over the last 1 s (whole cycles)
        const bool noise = c.sineHz <= 0.0;
        const auto in = noise ? pink : sineAt48k(c.sineHz, 0.5f, length);
        const std::size_t from = noise ? 0 : length / 2;
        DistortionParams p;
        Processor::mapShapeSlotsToParams(c.type, c.slots.data(), p);
        const auto out = renderAdapterWith(c.type, p, {.drive = c.drive, .mix = 1.0f, .toneHz = 4000.0f}, in);
        const double dc = adapterMean(out, from);
        std::printf("D-144 %s (%s, drive %.1f): output mean %.5f, RMS %.2f dBFS\n", c.label, getTypeName(c.type),
                    static_cast<double>(c.drive), dc, adapterRmsDb(out, from));
        INFO(c.label << " (" << getTypeName(c.type) << "): output mean " << dc);
        CHECK(countNonFinite(out) == 0);
        CHECK(std::fabs(dc) < 1e-3);
    }
}

// =============================================================================
// D-102 (fix plan T4.06): each shape slot's ends are the specs-overview.md ranges
// =============================================================================
// FR-DIST-003 and Appendix A as ruled in T4.06 (the DSP limits win for Temporal
// attack/release, Aliasing shift, Chaos speed and Formant shift; Bitcrush bits is
// BitCrusher's 4-16 from T2.05). Slot value 0 must map to the spec minimum and 1
// to the maximum. Folds is left out: its range awaits a ruling (spec 1-8, code
// 1-12, the wavefolder clamps at 10).

TEST_CASE("Shape slot ends equal the spec's parameter ranges", "[disrumpo][adapter][D-102]") {
    struct SpecRange {
        SpecRange(const char* n, DistortionType t, int s, double (*f)(const DistortionParams&), double lo, double hi)
            : name(n), type(t), slot(s), field(f), min(lo), max(hi) {}
        const char* name;
        DistortionType type;
        int slot;
        double (*field)(const DistortionParams&);
        double min;
        double max;
    };
    const std::array<SpecRange, 25> ranges{{
        {"Bias", DistortionType::Tube, 0, [](const DistortionParams& p) { return double(p.bias); }, -1.0, 1.0},
        {"Sag", DistortionType::Tube, 1, [](const DistortionParams& p) { return double(p.sag); }, 0.0, 1.0},
        {"Bit Depth", DistortionType::Bitcrush, 0, [](const DistortionParams& p) { return double(p.bitDepth); }, 4.0, 16.0},
        {"Sample Rate Ratio", DistortionType::SampleReduce, 0,
         [](const DistortionParams& p) { return double(p.sampleRateRatio); }, 1.0, 32.0},
        {"Sensitivity", DistortionType::Temporal, 1, [](const DistortionParams& p) { return double(p.sensitivity); }, 0.0, 1.0},
        {"Attack Time", DistortionType::Temporal, 3, [](const DistortionParams& p) { return double(p.attackMs); }, 1.0, 500.0},
        {"Release Time", DistortionType::Temporal, 4, [](const DistortionParams& p) { return double(p.releaseMs); }, 10.0, 5000.0},
        {"Modulation Depth", DistortionType::RingSaturation, 0,
         [](const DistortionParams& p) { return double(p.modDepth); }, 0.0, 1.0},
        {"Stages (Ring Sat)", DistortionType::RingSaturation, 1, [](const DistortionParams& p) { return double(p.stages); }, 1.0, 4.0},
        {"Stages (Feedback)", DistortionType::FeedbackDist, 5, [](const DistortionParams& p) { return double(p.stages); }, 1.0, 4.0},
        {"Feedback", DistortionType::FeedbackDist, 0, [](const DistortionParams& p) { return double(p.feedback); }, 0.0, 1.5},
        {"Delay Time", DistortionType::FeedbackDist, 1, [](const DistortionParams& p) { return double(p.delayMs); }, 1.0, 100.0},
        {"Downsample Factor", DistortionType::Aliasing, 0,
         [](const DistortionParams& p) { return double(p.sampleRateRatio); }, 2.0, 32.0},
        {"Frequency Shift", DistortionType::Aliasing, 1, [](const DistortionParams& p) { return double(p.freqShift); }, -5000.0, 5000.0},
        {"Chaos Amount", DistortionType::Chaos, 2, [](const DistortionParams& p) { return double(p.chaosAmount); }, 0.0, 1.0},
        {"Attractor Speed", DistortionType::Chaos, 1, [](const DistortionParams& p) { return double(p.attractorSpeed); }, 0.01, 100.0},
        {"Grain Size", DistortionType::Granular, 0, [](const DistortionParams& p) { return double(p.grainSizeMs); }, 5.0, 100.0},
        {"Formant Shift", DistortionType::Formant, 1, [](const DistortionParams& p) { return double(p.formantShift); }, -24.0, 24.0},
        {"FFT Size", DistortionType::Spectral, 1, [](const DistortionParams& p) { return double(p.fftSize); }, 512.0, 4096.0},
        {"Iterations", DistortionType::Fractal, 1, [](const DistortionParams& p) { return double(p.iterations); }, 1.0, 8.0},
        {"Scale Factor", DistortionType::Fractal, 2, [](const DistortionParams& p) { return double(p.scaleFactor); }, 0.3, 0.9},
        {"Jitter Rate", DistortionType::Stochastic, 2, [](const DistortionParams& p) { return double(p.jitterRate); }, 0.1, 100.0},
        {"Resonant Frequency", DistortionType::AllpassResonant, 1,
         [](const DistortionParams& p) { return double(p.resonantFreq); }, 20.0, 2000.0},
        {"Allpass Feedback", DistortionType::AllpassResonant, 2,
         [](const DistortionParams& p) { return double(p.allpassFeedback); }, 0.0, 0.99},
        {"Decay Time", DistortionType::AllpassResonant, 3, [](const DistortionParams& p) { return double(p.decayTimeS); }, 0.01, 10.0},
    }};
    int wrong = 0;
    for (const auto& r : ranges) {
        double ends[2] = {0.0, 0.0};
        for (int e = 0; e < 2; ++e) {
            std::array<float, MorphNode::kShapeSlotCount> slots{};
            slots.fill(0.5f);
            slots[static_cast<size_t>(r.slot)] = static_cast<float>(e);
            DistortionParams p;
            Processor::mapShapeSlotsToParams(r.type, slots.data(), p);
            ends[e] = r.field(p);
        }
        const bool ok = std::fabs(ends[0] - r.min) <= 1e-5 * std::max(1.0, std::fabs(r.min)) &&
                        std::fabs(ends[1] - r.max) <= 1e-5 * std::max(1.0, std::fabs(r.max));
        if (!ok) {
            ++wrong;
            std::printf("  %s (%s slot %d): maps to [%g, %g], spec [%g, %g]\n", r.name, getTypeName(r.type), r.slot,
                        ends[0], ends[1], r.min, r.max);
        }
    }
    std::printf("T4.06 slot ends vs spec ranges: %d of %zu differ\n", wrong, ranges.size());
    CHECK(wrong == 0);
}

// DistortionAdapter::latencyFor (the latency a prepared adapter reports, from the type and
// the FFT size alone; MorphEngine aligns its nodes with it) against getProcessingLatency.
TEST_CASE("DistortionAdapter::latencyFor equals the latency a prepared adapter reports", "[disrumpo][adapter][latency]") {
    for (const double hostRate : {44100.0, 48000.0, 96000.0, 192000.0}) {
        DistortionAdapter adapter;
        adapter.prepare(hostRate, 512, 4);
        for (const DistortionType type : {DistortionType::Spectral, DistortionType::SoftClip, DistortionType::Granular}) {
            adapter.setType(type);
            for (const int fft : {0, 100, 256, 300, 512, 1000, 1024, 2048, 3000, 4096, 8192}) {
                DistortionParams p;
                p.fftSize = fft;
                adapter.setParams(p);
                INFO("rate " << hostRate << " type " << static_cast<int>(type) << " fft " << fft);
                CHECK(DistortionAdapter::latencyFor(type, fft, hostRate) == adapter.getProcessingLatency());
            }
        }
    }
}

// =============================================================================
// Block-rate audit T5.9 (BR-027, BR-028): Spectral's latency in ms and its Hz mappings
// =============================================================================

namespace {

constexpr std::array<double, 6> kT59Rates{44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};

/// A Spectral adapter at host rate @p fs: PerBinSaturate, Linear magnitudes, neutral tilt,
/// FFT slot @p slot, drive 1 (an impulse or a -40 dBFS partial stays in tanh's linear region).
void configureSpectral(DistortionAdapter& a, int slot, float mix, int magMode = 0) {
    a.setType(DistortionType::Spectral);
    DistortionParams p;
    p.spectralMode = 0;
    p.fftSize = slot;
    p.spectralMagMode = magMode;
    p.spectralTilt = 0.5f;
    a.setParams(p);
    a.setCommonParams({.drive = 1.0f, .mix = mix, .toneHz = 8000.0f});
}

/// Amplitude of the component at @p hz in x[start, start + len) (Hann-windowed DFT).
double t59ToneAmplitude(const std::vector<float>& x, std::size_t start, std::size_t len, double hz, double fs) {
    const double w = 2.0 * std::numbers::pi * hz / fs;
    double re = 0.0;
    double im = 0.0;
    double wsum = 0.0;
    for (std::size_t i = 0; i < len; ++i) {
        const double win = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(len));
        const double v = win * static_cast<double>(x[start + i]);
        re += v * std::cos(w * static_cast<double>(i));
        im -= v * std::sin(w * static_cast<double>(i));
        wsum += win;
    }
    return 2.0 * std::sqrt(re * re + im * im) / wsum;
}

/// Gain (dB) of each partial of a comb (1/12 octave from 200 Hz to 8 kHz, -40 dBFS each)
/// rendered at @p fs through @p a, sample by sample, measured over [0.25 s, 0.75 s).
std::vector<double> t59CombGainsDb(DistortionAdapter& a, double fs, std::vector<double>& hzOut) {
    hzOut.clear();
    for (double f = 200.0; f <= 8000.0; f *= std::exp2(1.0 / 12.0)) hzOut.push_back(f);
    const auto n = static_cast<std::size_t>(0.8 * fs);
    std::vector<float> in(n, 0.0f);
    for (std::size_t k = 0; k < hzOut.size(); ++k) {
        const double w = 2.0 * std::numbers::pi * hzOut[k] / fs;
        for (std::size_t i = 0; i < n; ++i)
            in[i] += static_cast<float>(0.01 * std::sin(w * static_cast<double>(i) + 2.39996 * static_cast<double>(k)));
    }
    std::vector<float> out(n, 0.0f);
    for (std::size_t i = 0; i < n; ++i) out[i] = a.process(in[i]);
    const auto start = static_cast<std::size_t>(0.25 * fs);
    const auto len = static_cast<std::size_t>(0.5 * fs);
    std::vector<double> gains;
    for (const double hz : hzOut) {
        gains.push_back(20.0 * std::log10(std::max(t59ToneAmplitude(out, start, len, hz, fs), 1e-12) /
                                          std::max(t59ToneAmplitude(in, start, len, hz, fs), 1e-12)));
    }
    return gains;
}

}  // namespace

TEST_CASE("DistortionAdapter Spectral latency equal in ms at every host rate", "[disrumpo][adapter][latency][rate]") {
    // BR-028 / ruling R14 (a): the slot is a sample count at 44.1 kHz and the latency is the
    // same number of ms at every rate. The STFT's own latency (k x slot - 1 at a size scale k)
    // exceeds the exact ms at 88.2 / 176.4 kHz by k - 1 samples, so the bar is one 44.1 kHz
    // sample (22.7 us). An impulse comes out exactly getProcessingLatency() samples later, and
    // the dry image of a 50 % mix arrives with it (no comb).
    for (const double fs : kT59Rates) {
        for (const int slot : {512, 2048, 4096}) {
            DistortionAdapter wetOnly;
            wetOnly.prepare(fs, 512, 1);
            configureSpectral(wetOnly, slot, 1.0f);
            DistortionAdapter blended;
            blended.prepare(fs, 512, 1);
            configureSpectral(blended, slot, 0.5f);

            const int latency = wetOnly.getProcessingLatency();
            const double exactSamples = static_cast<double>(slot - 1) * fs / 44100.0;
            INFO("rate " << fs << " slot " << slot << ": latency " << latency << " samples, "
                         << 1000.0 * latency / fs << " ms; 44.1 kHz: " << 1000.0 * (slot - 1) / 44100.0 << " ms");
            CHECK(std::abs(static_cast<double>(latency) - exactSamples) <= fs / 44100.0);
            CHECK(blended.getProcessingLatency() == latency);

            constexpr std::size_t kImpulseAt = 4096;
            const std::size_t n = kImpulseAt + static_cast<std::size_t>(latency) + 2048;
            std::vector<float> wet(n);
            std::vector<float> mixed(n);
            for (std::size_t i = 0; i < n; ++i) {
                const float x = i == kImpulseAt ? 1.0f : 0.0f;
                wet[i] = wetOnly.process(x);
                mixed[i] = blended.process(x);
            }
            const auto peakAt = [](const std::vector<float>& v) {
                return static_cast<std::size_t>(std::distance(
                    v.begin(), std::max_element(v.begin(), v.end(),
                                                [](float a, float b) { return std::abs(a) < std::abs(b); })));
            };
            const std::size_t arrival = kImpulseAt + static_cast<std::size_t>(latency);
            CHECK(peakAt(wet) == arrival);
            CHECK(peakAt(mixed) == arrival);
            // Dry and wet both at the arrival: half of each there
            CHECK(std::abs(mixed[arrival] - (0.5f + 0.5f * wet[arrival])) <= 1e-3f);
            float early = 0.0f;
            for (std::size_t i = 0; i < arrival; ++i) early = std::max(early, std::abs(mixed[i]));
            CHECK(early <= 1e-3f);
        }
    }
}

TEST_CASE("DistortionAdapter Spectral in a clocked lane uses the clocked rate for its Hz mappings",
          "[disrumpo][adapter][rate]") {
    // BR-027: a band clocked at 4x the host rate fed Spectral 4x the samples while its bins
    // stayed labelled for the host rate, so Bark's emphasis peak (about 2 kHz) landed two
    // octaves high. At 4x it lands where it does at 1x (within half an octave), and the gains
    // up to 4 kHz agree within 1 dB.
    constexpr double kHost = 44100.0;
    constexpr int kBark = 2;

    DistortionAdapter atHost;
    atHost.prepare(kHost, 512 * 4, 4);
    configureSpectral(atHost, 2048, 1.0f, kBark);
    std::vector<double> hz;
    const auto gains1x = t59CombGainsDb(atHost, kHost, hz);

    DistortionAdapter clocked;
    clocked.prepare(kHost, 512 * 4, 4);
    configureSpectral(clocked, 2048, 1.0f, kBark);
    clocked.setProcessingRate(4.0 * kHost);
    REQUIRE(clocked.getProcessingRate() == 4.0 * kHost);
    const auto gains4x = t59CombGainsDb(clocked, 4.0 * kHost, hz);

    const auto argmax = [](const std::vector<double>& g) {
        return static_cast<std::size_t>(std::distance(g.begin(), std::max_element(g.begin(), g.end())));
    };
    const double peak1x = hz[argmax(gains1x)];
    const double peak4x = hz[argmax(gains4x)];
    double worst = 0.0;
    double worstHz = 0.0;
    for (std::size_t k = 0; k < hz.size(); ++k) {
        if (hz[k] > 4000.0) break;
        const double d = std::abs(gains4x[k] - gains1x[k]);
        if (d > worst) {
            worst = d;
            worstHz = hz[k];
        }
    }
    std::printf("T5.9 Bark peak: %.0f Hz at 1x, %.0f Hz at 4x; worst gain difference to 4 kHz %.2f dB at %.0f Hz\n",
                peak1x, peak4x, worst, worstHz);
    INFO("Bark peak " << peak1x << " Hz at 1x, " << peak4x << " Hz at 4x; worst " << worst << " dB at " << worstHz);
    CHECK(std::abs(std::log2(peak4x / peak1x)) <= 0.5);
    CHECK(worst <= 1.0);
}

// BR-023, BR-024: Disrumpo passes AllpassSaturator and GranularDistortion the reference of a
// 44.1 kHz host at the band's clock factor. At a 44.1 kHz host the cutoffs are today's at every
// factor (damping: voiced at 4x, so its reference stops there; Karplus-Strong follows the clock);
// at other hosts they, and Granular's history in seconds, equal the 44.1 kHz host's.
namespace {

struct AllpassCutoffs {
    double damping = 0.0;
    double karplus = 0.0;
};

AllpassCutoffs allpassCutoffsAt(double hostRate, double factor) {
    AllpassCutoffs result;
    for (const int topology : {0, 2}) {  // SingleAllpass (damping law), KarplusStrong
        DistortionAdapter adapter;
        adapter.prepare(hostRate, 512, 8);
        adapter.setType(DistortionType::AllpassResonant);
        DistortionParams params;
        params.allpassTopo = topology;
        params.resonantFreq = 220.0f;
        params.decayTimeS = 1.0f;
        params.allpassDamp = 0.5f;
        adapter.setParams(params);
        adapter.setProcessingRate(hostRate * factor);
        REQUIRE(adapter.getProcessingRate() == hostRate * factor);
        if (topology == 0) {
            result.damping = adapter.allpassSaturator().getDampingCutoffHz();
        } else {
            result.karplus = adapter.allpassSaturator().getKarplusCutoffHz();
        }
    }
    return result;
}

double granularSpanSecondsAt(double hostRate, double factor) {
    DistortionAdapter adapter;
    adapter.prepare(hostRate, 512, 8);
    adapter.setType(DistortionType::Granular);
    adapter.setProcessingRate(hostRate * factor);
    return static_cast<double>(adapter.granular().getHistorySpanSamples()) / (hostRate * factor);
}

}  // namespace

TEST_CASE("DistortionAdapter: AllpassResonant and Granular match the 44.1 kHz host at every host rate and clock factor (BR-023, BR-024)",
          "[disrumpo][rate]") {
    constexpr double kHost = 44100.0;

    SECTION("a 44.1 kHz host keeps today's cutoffs at every clock factor") {
        for (const double factor : {1.0, 2.0, 4.0, 8.0}) {
            const auto cutoffs = allpassCutoffsAt(kHost, factor);
            const double voiced = 0.45 * kHost * std::min(factor, 4.0);
            const double damping = voiced * std::pow(100.0 / voiced, 0.5);
            const double karplus = 440.0 + 0.1 * (0.4 * kHost * factor - 440.0);
            INFO("factor " << factor << ": damping cutoff " << cutoffs.damping << " Hz (expected " << damping
                           << "), Karplus cutoff " << cutoffs.karplus << " Hz (expected " << karplus << ")");
            CHECK(std::abs(cutoffs.damping - damping) <= 1.0e-3 * damping);
            CHECK(std::abs(cutoffs.karplus - karplus) <= 1.0e-3 * karplus);
        }
    }

    SECTION("96 and 192 kHz hosts at 8x give the 44.1 kHz host's cutoffs") {
        const auto reference = allpassCutoffsAt(kHost, 8.0);
        for (const double host : {96000.0, 192000.0}) {
            const auto cutoffs = allpassCutoffsAt(host, 8.0);
            INFO("host " << host << " Hz: damping cutoff " << cutoffs.damping << " Hz (44.1 kHz host "
                         << reference.damping << "), Karplus " << cutoffs.karplus << " Hz (" << reference.karplus
                         << ")");
            CHECK(std::abs(cutoffs.damping - reference.damping) <= 0.02 * reference.damping);
            CHECK(std::abs(cutoffs.karplus - reference.karplus) <= 0.02 * reference.karplus);
        }
    }

    SECTION("Granular at 2x looks back as far on 96 and 192 kHz hosts as on a 44.1 kHz host") {
        const double reference = granularSpanSecondsAt(kHost, 2.0);
        CHECK(reference == Approx(32767.0 / 88200.0).epsilon(1.0e-6));
        for (const double host : {96000.0, 192000.0}) {
            const double span = granularSpanSecondsAt(host, 2.0);
            INFO("host " << host << " Hz: history " << span * 1000.0 << " ms, 44.1 kHz host " << reference * 1000.0
                         << " ms");
            CHECK(std::abs(span - reference) <= 0.02 * reference);
        }
    }
}

// Block-rate audit T9.67 (RULE-1211-T943-DISTORTION-ADAPTER-RERATE-STATE): an adapter re-rated up (a band's
// oversampling factor) and back down to its host rate, then reset, plays as a fresh adapter prepared at that rate.
// T9.43 measured a SineFold adapter re-rated 88.2 -> 44.1 kHz at rms +2.40 dB, band distance 2.96 dB, centroid -11 %.
// The bars are the probe's rate bars (checkBlockRateInvariance: rms 0.5 dB, band distance 1.5 dB, centroid 5 %).
// Green on the unchanged adapter (every type: rms 0.000 dB, band distance 0.000 dB, centroid 0.00 %): refuted at the
// adapter, which re-derives every rate-dependent member in prepareRateDependent; this case keeps it that way.
#include "test_helpers/block_rate_probe.h"

namespace {

struct T967Render {
    double rmsDb = 0.0;
    std::vector<double> bandsDb;
    double centroid = 0.0;
};

/// The test signal at @p rate: four tones at -22 dBFS each, deterministic at every rate.
std::vector<float> t967Signal(double rate, std::size_t n) {
    std::vector<float> x(n);
    for (std::size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / rate;
        double v = 0.0;
        for (const double f : {110.0, 440.0, 1760.0, 5000.0}) {
            v += 0.08 * std::sin(2.0 * std::numbers::pi * f * t);
        }
        x[i] = static_cast<float>(v);
    }
    return x;
}

void t967Process(DistortionAdapter& adapter, const std::vector<float>& in, std::vector<float>& out) {
    out.assign(in.size(), 0.0f);
    constexpr std::size_t kBlock = 512;
    for (std::size_t i = 0; i < in.size(); i += kBlock) {
        const auto n = static_cast<int>(std::min(kBlock, in.size() - i));
        adapter.processBlock(in.data() + i, out.data() + i, n);
    }
}

T967Render t967Measure(const std::vector<float>& y, double rate) {
    namespace D = Krate::TestSupport::BlockRateProbeDetail;
    const std::size_t from = static_cast<std::size_t>(0.1 * rate);  // past the type fade and the filters' settling
    T967Render r;
    double s = 0.0;
    for (std::size_t i = from; i < y.size(); ++i) s += static_cast<double>(y[i]) * y[i];
    r.rmsDb = 10.0 * std::log10(std::max(s / static_cast<double>(y.size() - from), 1e-30));
    const std::vector<std::vector<float>> chans{y};
    const auto sp = D::energySpectrum(chans, 1, rate, from, y.size());
    r.bandsDb = D::bandEnergiesDb(sp);
    r.centroid = D::centroidHz(sp);
    return r;
}

void t967Configure(DistortionAdapter& adapter, DistortionType type) {
    adapter.setType(type);
    adapter.setCommonParams({.drive = 2.0f, .mix = 1.0f, .toneHz = 4000.0f});
    DistortionParams params;
    params.folds = 3.0f;
    params.shape = 0.3f;
    params.smoothness = 0.2f;
    adapter.setParams(params);
}

}  // namespace

TEST_CASE("DistortionAdapter re-rated up and back down plays as a fresh adapter at that rate (T9.67)",
          "[disrumpo][adapter][rate][T9.67]") {
    struct Move { double base; int factor; };
    const Move moves[] = {{44100.0, 2}, {48000.0, 4}};
    constexpr int kMaxFactor = 4;
    for (const auto& move : moves) {
        const auto n = static_cast<std::size_t>(move.base);  // 1 s
        const auto input = t967Signal(move.base, n);
        const double upRate = move.base * move.factor;
        const auto upInput = t967Signal(upRate, static_cast<std::size_t>(0.25 * upRate));
        for (int t = 0; t < kDistortionTypeCount; ++t) {
            const auto type = static_cast<DistortionType>(t);
            DistortionAdapter fresh;
            fresh.prepare(move.base, kTestBlockSize * kMaxFactor, kMaxFactor);
            t967Configure(fresh, type);
            fresh.reset();
            std::vector<float> yFresh;
            t967Process(fresh, input, yFresh);

            DistortionAdapter rerated;
            rerated.prepare(move.base, kTestBlockSize * kMaxFactor, kMaxFactor);
            t967Configure(rerated, type);
            rerated.setProcessingRate(upRate);
            std::vector<float> scratch;
            t967Process(rerated, upInput, scratch);
            rerated.setProcessingRate(move.base);
            rerated.reset();
            std::vector<float> yRerated;
            t967Process(rerated, input, yRerated);

            const auto a = t967Measure(yFresh, move.base);
            const auto b = t967Measure(yRerated, move.base);
            double s2 = 0.0;
            for (std::size_t k = 0; k < a.bandsDb.size(); ++k) {
                const double d = b.bandsDb[k] - a.bandsDb[k];
                s2 += d * d;
            }
            const double bandDistance = std::sqrt(s2 / static_cast<double>(a.bandsDb.size()));
            const double centroidPct = a.centroid > 0.0 ? 100.0 * (b.centroid - a.centroid) / a.centroid : 0.0;
            std::printf("T9.67 %-16s %.1f -> %.1f -> %.1f kHz: rms %+.3f dB, band distance %.3f dB, centroid %+.2f %%\n",
                        getTypeName(type), move.base / 1000.0, upRate / 1000.0, move.base / 1000.0, b.rmsDb - a.rmsDb,
                        bandDistance, centroidPct);
            INFO(getTypeName(type) << " " << move.base << " -> " << upRate << " -> " << move.base << " Hz: rms "
                                   << (b.rmsDb - a.rmsDb) << " dB, band distance " << bandDistance << " dB, centroid "
                                   << centroidPct << " %");
            CHECK(std::abs(b.rmsDb - a.rmsDb) <= 0.5);
            CHECK(bandDistance <= 1.5);
            CHECK(std::abs(centroidPct) <= 5.0);
        }
    }
}
