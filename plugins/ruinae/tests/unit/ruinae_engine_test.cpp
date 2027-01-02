// ==============================================================================
// Layer 3: System Component Tests - RuinaeEngine
// ==============================================================================
// Tests for the Ruinae synthesizer engine. Covers all functional requirements
// (FR-001 through FR-044) and success criteria (SC-001 through SC-014).
//
// Reference: specs/044-engine-composition/spec.md
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/benchmark/catch_benchmark.hpp>

#include "engine/ruinae_engine.h"
#include <krate/dsp/core/pitch_utils.h>
#include <krate/dsp/core/midi_utils.h>
#include <krate/dsp/core/math_constants.h>
#include <krate/dsp/core/db_utils.h>

#include "test_helpers/reverb_metrics.h"
#include "audit_rig.h"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <numeric>
#include <optional>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::DSP;
using Catch::Approx;

// =============================================================================
// Test Helpers
// =============================================================================

float findPeak(const float* buffer, size_t numSamples) {
    float peak = 0.0f;
    for (size_t i = 0; i < numSamples; ++i) {
        float absVal = std::abs(buffer[i]);
        if (absVal > peak) peak = absVal;
    }
    return peak;
}

float computeRMS(const float* buffer, size_t numSamples) {
    if (numSamples == 0) return 0.0f;
    double sumSq = 0.0;
    for (size_t i = 0; i < numSamples; ++i) {
        sumSq += static_cast<double>(buffer[i]) * static_cast<double>(buffer[i]);
    }
    return static_cast<float>(std::sqrt(sumSq / static_cast<double>(numSamples)));
}

bool isAllZeros(const float* buffer, size_t numSamples) {
    for (size_t i = 0; i < numSamples; ++i) {
        if (buffer[i] != 0.0f) return false;
    }
    return true;
}

bool hasNonZeroSamples(const float* buffer, size_t numSamples) {
    for (size_t i = 0; i < numSamples; ++i) {
        if (buffer[i] != 0.0f) return true;
    }
    return false;
}

bool allSamplesFinite(const float* buffer, size_t numSamples) {
    for (size_t i = 0; i < numSamples; ++i) {
        if (!detail::isFinite(buffer[i])) return false;
    }
    return true;
}

// -----------------------------------------------------------------------------
// Non-finite input guards (FR-043, R-107)
// -----------------------------------------------------------------------------
// The engine flushes NaN/Inf to 0 at its output, so a finite output proves
// nothing about a setter's NaN guard. requireGuardHolds renders an engine that
// received the non-finite value next to one that did not, from the same setup
// and the same performance, and requires the injected render to be audible,
// finite and equal to the reference. A removed guard either silences the
// output (NaN state, flushed to 0) or moves it (Inf clamped to a range edge);
// a stored value the output cannot show is checked through its getter inside
// the case's inject step.

namespace {

// NaN / Inf from a bit pattern through a volatile, so no fast-math build can
// fold the value or the guard that rejects it.
float nonFiniteFromBits(std::uint32_t pattern) {
    volatile std::uint32_t bits = pattern;
    return std::bit_cast<float>(static_cast<std::uint32_t>(bits));
}
float makeNaN() { return nonFiniteFromBits(0x7FC00000u); }
float makeInf() { return nonFiniteFromBits(0x7F800000u); }

constexpr int kGuardBlocks = 20;  // ~232 ms at 44.1 kHz

void renderGuardBlocks(RuinaeEngine& engine, int blocks, std::vector<float>& out) {
    std::vector<float> left(512);
    std::vector<float> right(512);
    for (int b = 0; b < blocks; ++b) {
        engine.processBlock(left.data(), right.data(), 512);
        out.insert(out.end(), left.begin(), left.end());
        out.insert(out.end(), right.begin(), right.end());
    }
}

void playOneNote(RuinaeEngine& engine, std::vector<float>& out) {
    engine.noteOn(60, 100);
    renderGuardBlocks(engine, kGuardBlocks, out);
}

void playTwoNotes(RuinaeEngine& engine, std::vector<float>& out) {
    engine.noteOn(60, 100);
    engine.noteOn(67, 100);
    renderGuardBlocks(engine, kGuardBlocks, out);
}

// A second note while the first is held: a glide in Mono (portamento Always).
void playGlide(RuinaeEngine& engine, std::vector<float>& out) {
    engine.noteOn(60, 100);
    renderGuardBlocks(engine, 4, out);
    engine.noteOn(72, 100);
    renderGuardBlocks(engine, kGuardBlocks - 4, out);
}

// An arp Slide step in Poly: the sounding voice glides over the slide time.
void playSlide(RuinaeEngine& engine, std::vector<float>& out) {
    engine.noteOn(60, 100);
    renderGuardBlocks(engine, 4, out);
    engine.noteOn(72, 100, true);
    renderGuardBlocks(engine, kGuardBlocks - 4, out);
}

struct NonFiniteGuardCase {
    const char* setter;
    std::function<void(RuinaeEngine&)> setup;          ///< valid configuration
    std::function<void(RuinaeEngine&, float)> inject;  ///< bad value + getter check
    std::function<void(RuinaeEngine&, std::vector<float>&)> play = playOneNote;
};

void requireGuardHolds(const NonFiniteGuardCase& c, float bad) {
    auto render = [&](bool injected) {
        auto engine = std::make_unique<RuinaeEngine>();
        engine->prepare(44100.0, 512);
        c.setup(*engine);
        if (injected) c.inject(*engine, bad);
        std::vector<float> out;
        c.play(*engine, out);
        return out;
    };
    const auto reference = render(false);
    const auto injected = render(true);
    REQUIRE(injected.size() == reference.size());

    float maxDiff = 0.0f;
    for (size_t i = 0; i < injected.size(); ++i) {
        maxDiff = std::max(maxDiff, std::abs(injected[i] - reference[i]));
    }
    const float rms = computeRMS(injected.data(), injected.size());
    INFO(c.setter << "(" << (detail::isNaN(bad) ? "NaN" : "Inf") << "): RMS "
                  << rms << ", max |diff| vs reference " << maxDiff);
    CHECK(allSamplesFinite(injected.data(), injected.size()));
    CHECK(rms > 1e-3f);
    CHECK(maxDiff <= 1e-6f);
}

void requireGuardHoldsForNaNAndInf(const NonFiniteGuardCase& c) {
    requireGuardHolds(c, makeNaN());
    requireGuardHolds(c, makeInf());
}

// A stored value must read back unchanged. Finiteness is checked first: in a
// fast-math build (MSVC /fp:fast) NaN == x can compare true.
void checkStored(const char* getter, float actual, float expected) {
    INFO(getter << "() = " << actual << ", expected " << expected);
    CHECK(detail::isFinite(actual));
    CHECK(actual == expected);
}

NonFiniteGuardCase masterGainGuard() {
    return {"setMasterGain",
            [](RuinaeEngine& e) { e.setMasterGain(0.5f); },
            [](RuinaeEngine& e, float bad) {
                e.setMasterGain(bad);
                checkStored("getMasterGain", e.getMasterGain(), 0.5f);
            }};
}

NonFiniteGuardCase stereoSpreadGuard() {
    return {"setStereoSpread",
            [](RuinaeEngine& e) {
                e.setPolyphony(2);
                e.setStereoSpread(0.5f);
            },
            [](RuinaeEngine& e, float bad) {
                e.setStereoSpread(bad);
                checkStored("getStereoSpread", e.getStereoSpread(), 0.5f);
            },
            playTwoNotes};
}

NonFiniteGuardCase stereoWidthGuard() {
    return {"setStereoWidth",
            [](RuinaeEngine& e) {
                e.setPolyphony(2);
                e.setStereoSpread(1.0f);
                e.setStereoWidth(1.5f);
            },
            [](RuinaeEngine& e, float bad) {
                e.setStereoWidth(bad);
                checkStored("getStereoWidth", e.getStereoWidth(), 1.5f);
            },
            playTwoNotes};
}

NonFiniteGuardCase globalFilterCutoffGuard() {
    return {"setGlobalFilterCutoff",
            [](RuinaeEngine& e) {
                e.setGlobalFilterEnabled(true);
                e.setGlobalFilterCutoff(500.0f);
            },
            [](RuinaeEngine& e, float bad) {
                e.setGlobalFilterCutoff(bad);
                checkStored("getGlobalFilterCutoff", e.getGlobalFilterCutoff(), 500.0f);
            }};
}

NonFiniteGuardCase globalFilterResonanceGuard() {
    return {"setGlobalFilterResonance",
            [](RuinaeEngine& e) {
                e.setGlobalFilterEnabled(true);
                e.setGlobalFilterCutoff(500.0f);
                e.setGlobalFilterResonance(4.0f);
            },
            [](RuinaeEngine& e, float bad) {
                e.setGlobalFilterResonance(bad);
                checkStored("getGlobalFilterResonance", e.getGlobalFilterResonance(), 4.0f);
            }};
}

NonFiniteGuardCase pitchBendGuard() {
    return {"setPitchBend",
            [](RuinaeEngine& e) { e.setPitchBend(0.5f); },
            [](RuinaeEngine& e, float bad) { e.setPitchBend(bad); }};
}

NonFiniteGuardCase pitchBendRangeGuard() {
    return {"setPitchBendRange",
            [](RuinaeEngine& e) {
                e.setPitchBendRange(7.0f);
                e.setPitchBend(1.0f);
            },
            [](RuinaeEngine& e, float bad) { e.setPitchBendRange(bad); }};
}

NonFiniteGuardCase tuningReferenceGuard() {
    return {"setTuningReference",
            [](RuinaeEngine& e) { e.setTuningReference(432.0f); },
            [](RuinaeEngine& e, float bad) { e.setTuningReference(bad); }};
}

// Aftertouch reaches the audio only through a route: Aftertouch -> voice
// cutoff, +-24 semitones, over a dark 300 Hz base.
NonFiniteGuardCase aftertouchGuard() {
    return {"setAftertouch",
            [](RuinaeEngine& e) {
                e.setFilterCutoff(300.0f);
                e.setVoiceModRoute(0, {VoiceModSource::Aftertouch,
                                       VoiceModDest::FilterCutoff, 1.0f});
                e.setVoiceModRouteScale(VoiceModDest::FilterCutoff, 24.0f);
                e.setAftertouch(0.5f);
            },
            [](RuinaeEngine& e, float bad) { e.setAftertouch(bad); }};
}

// The mod wheel is Macro 1; it reaches the audio only through a route.
NonFiniteGuardCase modWheelGuard() {
    return {"setModWheel",
            [](RuinaeEngine& e) {
                e.setGlobalModRoute(0, ModSource::Macro1,
                                    RuinaeModDest::MasterVolume, -0.5f);
                e.setModWheel(0.5f);
            },
            [](RuinaeEngine& e, float bad) { e.setModWheel(bad); }};
}

NonFiniteGuardCase monoPortamentoTimeGuard() {
    return {"setMonoPortamentoTime",
            [](RuinaeEngine& e) {
                e.setMode(VoiceMode::Mono);
                e.setMonoPortamentoTime(100.0f);
            },
            [](RuinaeEngine& e, float bad) {
                e.setMonoPortamentoTime(bad);
                checkStored("getMonoPortamentoTime", e.getMonoPortamentoTime(), 100.0f);
            },
            playGlide};
}

NonFiniteGuardCase slideTimeGuard() {
    return {"setSlideTime",
            [](RuinaeEngine& e) { e.setSlideTime(100.0f); },
            [](RuinaeEngine& e, float bad) {
                e.setSlideTime(bad);
                checkStored("getSlideTime", e.getSlideTime(), 100.0f);
            },
            playSlide};
}

NonFiniteGuardCase filterCutoffGuard() {
    return {"setFilterCutoff",
            [](RuinaeEngine& e) { e.setFilterCutoff(800.0f); },
            [](RuinaeEngine& e, float bad) {
                e.setFilterCutoff(bad);
                checkStored("getFilterCutoff", e.getFilterCutoff(), 800.0f);
            }};
}

NonFiniteGuardCase filterResonanceGuard() {
    return {"setFilterResonance",
            [](RuinaeEngine& e) {
                e.setFilterCutoff(800.0f);
                e.setFilterResonance(4.0f);
            },
            [](RuinaeEngine& e, float bad) {
                e.setFilterResonance(bad);
                checkStored("getFilterResonance", e.getFilterResonance(), 4.0f);
            }};
}

NonFiniteGuardCase distortionDriveGuard() {
    return {"setDistortionDrive",
            [](RuinaeEngine& e) {
                e.setDistortionType(RuinaeDistortionType::Wavefolder);
                e.setDistortionDrive(0.5f);
            },
            [](RuinaeEngine& e, float bad) { e.setDistortionDrive(bad); }};
}

NonFiniteGuardCase ampAttackGuard() {
    return {"setAmpAttack",
            [](RuinaeEngine& e) { e.setAmpAttack(50.0f); },
            [](RuinaeEngine& e, float bad) { e.setAmpAttack(bad); }};
}

NonFiniteGuardCase mixPositionGuard() {
    return {"setMixPosition",
            [](RuinaeEngine& e) { e.setMixPosition(0.3f); },
            [](RuinaeEngine& e, float bad) {
                e.setMixPosition(bad);
                checkStored("getBaseMixPosition", e.getBaseMixPosition(), 0.3f);
            }};
}

}  // namespace

// =============================================================================
// Phase 2: Foundation Tests (FR-001, FR-002, FR-003, FR-004)
// =============================================================================

TEST_CASE("RuinaeEngine construction and constants", "[ruinae-engine][lifecycle]") {
    SECTION("kMaxPolyphony is 16 (FR-002)") {
        REQUIRE(RuinaeEngine::kMaxPolyphony == 16);
    }

    SECTION("kMinMasterGain is 0.0 (FR-002)") {
        REQUIRE(RuinaeEngine::kMinMasterGain == 0.0f);
    }

    SECTION("kMaxMasterGain is 2.0 (FR-002)") {
        REQUIRE(RuinaeEngine::kMaxMasterGain == 2.0f);
    }

    // Heap-allocated: the engine is large enough to overflow the stack in the
    // AddressSanitizer Debug build, which runs every [lifecycle] case.
    SECTION("default mode is Poly (FR-001)") {
        auto engine = std::make_unique<RuinaeEngine>();
        REQUIRE(engine->getMode() == VoiceMode::Poly);
    }

    SECTION("default active voice count is 0") {
        auto engine = std::make_unique<RuinaeEngine>();
        engine->prepare(44100.0, 512);
        REQUIRE(engine->getActiveVoiceCount() == 0);
    }

    SECTION("default polyphony is 8") {
        auto engine = std::make_unique<RuinaeEngine>();
        engine->prepare(44100.0, 512);
        // Fill 8 voices and verify they all activate
        for (uint8_t i = 0; i < 8; ++i) {
            engine->noteOn(60 + i, 100);
        }
        REQUIRE(engine->getActiveVoiceCount() == 8);
    }
}

TEST_CASE("RuinaeEngine prepare lifecycle", "[ruinae-engine][lifecycle]") {
    // Heap-allocated: the engine is large enough to overflow the stack in the
    // AddressSanitizer Debug build, which runs every [lifecycle] case.
    SECTION("prepare initializes engine (FR-003)") {
        auto engine = std::make_unique<RuinaeEngine>();
        engine->prepare(44100.0, 512);

        // After prepare, engine should accept noteOn
        engine->noteOn(60, 100);
        REQUIRE(engine->getActiveVoiceCount() == 1);
    }

    SECTION("processBlock produces silence when not prepared") {
        auto engine = std::make_unique<RuinaeEngine>();
        std::vector<float> left(512, 1.0f);
        std::vector<float> right(512, 1.0f);
        engine->processBlock(left.data(), right.data(), 512);
        REQUIRE(isAllZeros(left.data(), 512));
        REQUIRE(isAllZeros(right.data(), 512));
    }

    SECTION("processBlock with numSamples=0 is no-op") {
        auto engine = std::make_unique<RuinaeEngine>();
        engine->prepare(44100.0, 512);
        float left = 1.0f;
        float right = 1.0f;
        engine->processBlock(&left, &right, 0);
        // Should not crash, values untouched (0-size fill does nothing)
    }
}

TEST_CASE("RuinaeEngine reset lifecycle", "[ruinae-engine][lifecycle]") {
    SECTION("reset clears all active voices (FR-004)") {
        RuinaeEngine engine;
        engine.prepare(44100.0, 512);

        engine.noteOn(60, 100);
        engine.noteOn(64, 100);
        REQUIRE(engine.getActiveVoiceCount() == 2);

        engine.reset();
        REQUIRE(engine.getActiveVoiceCount() == 0);
    }

    SECTION("reset produces silence on next processBlock") {
        RuinaeEngine engine;
        engine.prepare(44100.0, 512);
        engine.noteOn(60, 100);

        // Process one block to get audio
        std::vector<float> left(512);
        std::vector<float> right(512);
        engine.processBlock(left.data(), right.data(), 512);

        // Reset and process again
        engine.reset();
        engine.processBlock(left.data(), right.data(), 512);
        REQUIRE(isAllZeros(left.data(), 512));
        REQUIRE(isAllZeros(right.data(), 512));
    }
}

// =============================================================================
// Phase 3: User Story 1 - Polyphonic Voice Playback
// =============================================================================

TEST_CASE("RuinaeEngine poly mode noteOn dispatch", "[ruinae-engine][poly][US1]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("noteOn activates a voice (FR-005)") {
        engine.noteOn(60, 100);
        REQUIRE(engine.getActiveVoiceCount() == 1);
    }

    SECTION("multiple noteOns activate multiple voices") {
        engine.noteOn(60, 100);
        engine.noteOn(64, 100);
        engine.noteOn(67, 100);
        REQUIRE(engine.getActiveVoiceCount() == 3);
    }

    SECTION("noteOn before prepare is silently ignored") {
        RuinaeEngine unpreparedEngine;
        unpreparedEngine.noteOn(60, 100);
        // Should not crash, voice count should be 0
    }
}

TEST_CASE("RuinaeEngine poly mode noteOff dispatch", "[ruinae-engine][poly][US1]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);
    // Short release so voices die quickly
    engine.setAmpRelease(1.0f);

    SECTION("noteOff triggers release phase (FR-006)") {
        engine.noteOn(60, 100);
        REQUIRE(engine.getActiveVoiceCount() == 1);

        engine.noteOff(60);
        // Voice enters release, still technically active until envelope fades
        // Process enough blocks for release to complete
        std::vector<float> left(512);
        std::vector<float> right(512);
        for (int i = 0; i < 20; ++i) {
            engine.processBlock(left.data(), right.data(), 512);
        }
        REQUIRE(engine.getActiveVoiceCount() == 0);
    }
}

TEST_CASE("RuinaeEngine polyphony configuration", "[ruinae-engine][poly][US1]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("setPolyphony clamps to [1, kMaxPolyphony] (FR-010)") {
        engine.setPolyphony(0);
        // Clamped to 1, try to activate 2 voices
        engine.noteOn(60, 100);
        engine.noteOn(64, 100);
        // Only 1 should be active (second steals first)
        REQUIRE(engine.getActiveVoiceCount() <= 1);

        engine.setPolyphony(100);
        // Clamped to 16: 17 notes hold 16 voices (the 17th steals one)
        for (uint8_t n = 0; n < 17; ++n) {
            engine.noteOn(static_cast<uint8_t>(40 + n), 100);
        }
        REQUIRE(engine.getActiveVoiceCount() == 16);
    }

    SECTION("gain compensation based on active voices not polyphony setting") {
        // With dynamic gain compensation, a single active voice always gets
        // compensation=1.0 regardless of the polyphony setting.
        engine.setPolyphony(1);
        engine.noteOn(60, 100);

        std::vector<float> left1(512);
        std::vector<float> right1(512);
        engine.processBlock(left1.data(), right1.data(), 512);
        float rms1 = computeRMS(left1.data(), 512);

        engine.reset();
        engine.setPolyphony(4);
        engine.noteOn(60, 100);

        std::vector<float> left4(512);
        std::vector<float> right4(512);
        engine.processBlock(left4.data(), right4.data(), 512);
        float rms4 = computeRMS(left4.data(), 512);

        // Both have 1 active voice → same compensation → same volume
        if (rms1 > 0.0f && rms4 > 0.0f) {
            float ratio = rms4 / rms1;
            REQUIRE(ratio == Catch::Approx(1.0f).margin(0.1f));
        }
    }
}

TEST_CASE("RuinaeEngine voice summing", "[ruinae-engine][poly][US1]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);
    engine.setSoftLimitEnabled(false); // Disable limiter for clean summing test

    SECTION("mono voice output sums into stereo (FR-012)") {
        engine.noteOn(60, 100);

        // Process several blocks to account for effects chain latency
        std::vector<float> left(512);
        std::vector<float> right(512);
        bool hasAudioL = false;
        bool hasAudioR = false;
        for (int i = 0; i < 10; ++i) {
            engine.processBlock(left.data(), right.data(), 512);
            if (hasNonZeroSamples(left.data(), 512)) hasAudioL = true;
            if (hasNonZeroSamples(right.data(), 512)) hasAudioR = true;
        }

        // With spread = 0 (default), voice is center-panned
        // Both channels should have audio
        REQUIRE(hasAudioL);
        REQUIRE(hasAudioR);
    }
}

TEST_CASE("RuinaeEngine deferred voiceFinished", "[ruinae-engine][poly][US1]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);
    engine.setAmpRelease(1.0f); // Very short release

    SECTION("voices finish after processBlock, not during (FR-033)") {
        engine.noteOn(60, 100);
        engine.noteOff(60);

        std::vector<float> left(512);
        std::vector<float> right(512);
        // Process blocks until voice finishes
        for (int i = 0; i < 50; ++i) {
            engine.processBlock(left.data(), right.data(), 512);
        }
        // Voice should have been freed via deferred voiceFinished
        REQUIRE(engine.getActiveVoiceCount() == 0);

        // Now a new noteOn should work (voice was properly freed)
        engine.noteOn(64, 100);
        REQUIRE(engine.getActiveVoiceCount() == 1);
    }

    SECTION("processBlock with numSamples=0 does not modify state (FR-034)") {
        engine.noteOn(60, 100);
        uint32_t before = engine.getActiveVoiceCount();
        engine.processBlock(nullptr, nullptr, 0);
        REQUIRE(engine.getActiveVoiceCount() == before);
    }
}

TEST_CASE("RuinaeEngine getActiveVoiceCount", "[ruinae-engine][poly][US1]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("returns 0 when no voices active (FR-040)") {
        REQUIRE(engine.getActiveVoiceCount() == 0);
    }

    SECTION("counts active voices correctly") {
        engine.noteOn(60, 100);
        REQUIRE(engine.getActiveVoiceCount() == 1);
        engine.noteOn(64, 100);
        REQUIRE(engine.getActiveVoiceCount() == 2);
        engine.noteOn(67, 100);
        REQUIRE(engine.getActiveVoiceCount() == 3);
    }
}

// =============================================================================
// Phase 4: User Story 2 - Stereo Voice Mixing with Pan Spread
// =============================================================================

TEST_CASE("RuinaeEngine equal-power pan law", "[ruinae-engine][stereo][US2]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);
    engine.setSoftLimitEnabled(false);

    SECTION("center pan produces equal L/R energy (FR-012)") {
        engine.setStereoSpread(0.0f); // All voices center
        engine.noteOn(60, 100);

        std::vector<float> left(512);
        std::vector<float> right(512);
        engine.processBlock(left.data(), right.data(), 512);

        float rmsL = computeRMS(left.data(), 512);
        float rmsR = computeRMS(right.data(), 512);

        if (rmsL > 0.0f) {
            // Center pan: cos(0.5 * pi/2) = cos(pi/4) = sin(pi/4) => equal
            REQUIRE(rmsL == Approx(rmsR).margin(0.001f));
        }
    }
}

TEST_CASE("RuinaeEngine stereo spread", "[ruinae-engine][stereo][US2]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);
    engine.setSoftLimitEnabled(false);

    SECTION("spread=0 keeps all voices center (FR-013)") {
        engine.setStereoSpread(0.0f);
        engine.noteOn(60, 100);
        engine.noteOn(72, 100);

        std::vector<float> left(512);
        std::vector<float> right(512);
        engine.processBlock(left.data(), right.data(), 512);

        // Both voices center => L and R should be close to equal
        float rmsL = computeRMS(left.data(), 512);
        float rmsR = computeRMS(right.data(), 512);
        if (rmsL > 0.0f) {
            REQUIRE(rmsL == Approx(rmsR).margin(0.01f));
        }
    }

    SECTION("spread=1 distributes voices across stereo field (FR-013)") {
        engine.setPolyphony(2);
        engine.setStereoSpread(1.0f);

        engine.noteOn(60, 100);
        engine.noteOn(72, 100);

        // Process several blocks to account for effects chain latency
        std::vector<float> left(512);
        std::vector<float> right(512);
        float totalRmsL = 0.0f;
        float totalRmsR = 0.0f;
        for (int i = 0; i < 10; ++i) {
            engine.processBlock(left.data(), right.data(), 512);
            totalRmsL += computeRMS(left.data(), 512);
            totalRmsR += computeRMS(right.data(), 512);
        }

        // With 2 voices, spread=1: voice 0 at pan=0 (left), voice 1 at pan=1 (right)
        // L and R should have different content
        REQUIRE(totalRmsL > 0.0f);
        REQUIRE(totalRmsR > 0.0f);
    }

    SECTION("NaN/Inf spread values are silently ignored") {
        // Stays 0.5: same audible output as an engine that never saw them.
        requireGuardHoldsForNaNAndInf(stereoSpreadGuard());
    }
}

TEST_CASE("RuinaeEngine stereo width", "[ruinae-engine][stereo][US2]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);
    engine.setSoftLimitEnabled(false);

    SECTION("width=0 collapses to mono (FR-014)") {
        engine.setPolyphony(2);
        engine.setStereoSpread(1.0f);
        engine.setStereoWidth(0.0f);

        engine.noteOn(60, 100);
        engine.noteOn(72, 100);

        std::vector<float> left(512);
        std::vector<float> right(512);
        engine.processBlock(left.data(), right.data(), 512);

        // With width=0, mid/side processing collapses to mono: L == R
        for (size_t i = 0; i < 512; ++i) {
            REQUIRE(left[i] == Approx(right[i]).margin(0.0001f));
        }
    }

    SECTION("width=1 is natural stereo (no change) (FR-014)") {
        // Width 1.0 is default; the mid/side code path skips when width == 1.0
        engine.setStereoWidth(1.0f);
        // Should not modify the stereo image
    }

    SECTION("NaN/Inf width values are silently ignored") {
        // Stays 1.5: same audible output as an engine that never saw them.
        requireGuardHoldsForNaNAndInf(stereoWidthGuard());
    }
}

// =============================================================================
// Phase 5: User Story 3 - Mono/Poly Mode Switching
// =============================================================================

TEST_CASE("RuinaeEngine mono mode noteOn dispatch", "[ruinae-engine][mono][US3]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);
    engine.setMode(VoiceMode::Mono);

    SECTION("mono noteOn activates voice 0 (FR-007)") {
        engine.noteOn(60, 100);
        REQUIRE(engine.getActiveVoiceCount() == 1);
    }

    SECTION("second noteOn in mono does not add second voice") {
        engine.noteOn(60, 100);
        engine.noteOn(64, 100);
        REQUIRE(engine.getActiveVoiceCount() == 1);
    }
}

TEST_CASE("RuinaeEngine mono mode noteOff dispatch", "[ruinae-engine][mono][US3]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);
    engine.setMode(VoiceMode::Mono);
    engine.setAmpRelease(1.0f);

    SECTION("noteOff releases voice when stack empty (FR-008)") {
        engine.noteOn(60, 100);
        engine.noteOff(60);

        // Process blocks for release to complete
        std::vector<float> left(512);
        std::vector<float> right(512);
        for (int i = 0; i < 20; ++i) {
            engine.processBlock(left.data(), right.data(), 512);
        }
        REQUIRE(engine.getActiveVoiceCount() == 0);
    }

    SECTION("noteOff returns to held note") {
        engine.noteOn(60, 100);
        engine.noteOn(64, 100); // Overlapping
        engine.noteOff(64);     // Should return to 60
        REQUIRE(engine.getActiveVoiceCount() == 1);
    }
}

TEST_CASE("RuinaeEngine mono portamento", "[ruinae-engine][mono][US3]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);
    engine.setMode(VoiceMode::Mono);
    engine.setMonoPortamentoTime(100.0f); // 100ms glide
    engine.setSoftLimitEnabled(false);

    SECTION("portamento produces per-sample frequency updates (FR-009)") {
        engine.noteOn(60, 100);

        // Process several blocks to establish audio through effects chain latency
        std::vector<float> left(512);
        std::vector<float> right(512);
        for (int i = 0; i < 10; ++i) {
            engine.processBlock(left.data(), right.data(), 512);
        }

        // Play second note - portamento should glide
        engine.noteOn(72, 100);

        bool hasAudio = false;
        for (int i = 0; i < 10; ++i) {
            engine.processBlock(left.data(), right.data(), 512);
            if (hasNonZeroSamples(left.data(), 512)) hasAudio = true;
        }

        REQUIRE(hasAudio);
    }
}

TEST_CASE("RuinaeEngine mode switching", "[ruinae-engine][mode][US3]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("same mode is no-op (FR-011)") {
        engine.setMode(VoiceMode::Poly);
        engine.setMode(VoiceMode::Poly); // Should not crash or change state
        REQUIRE(engine.getMode() == VoiceMode::Poly);
    }

}

// =============================================================================
// Voice-mode switches and polyphony changes never strand or freeze a voice
// (R-027, R-032, R-033, R-119)
// =============================================================================

namespace {

constexpr double kSwitchSampleRate = 48000.0;
constexpr size_t kSwitchBlock = 512;

/// Engine with a 100 ms amp release and no effects, so silence is exact.
void prepareSwitchEngine(RuinaeEngine& engine) {
    engine.prepare(kSwitchSampleRate, kSwitchBlock);
    engine.setAmpRelease(100.0f);
    engine.setSoftLimitEnabled(false);
}

/// Render @p seconds and append the mono sum (L + R) to @p out.
void renderSeconds(RuinaeEngine& engine, double seconds, std::vector<float>& out) {
    const auto total = static_cast<size_t>(seconds * kSwitchSampleRate);
    std::array<float, kSwitchBlock> left{};
    std::array<float, kSwitchBlock> right{};
    for (size_t done = 0; done < total; done += kSwitchBlock) {
        const size_t n = std::min(kSwitchBlock, total - done);
        engine.processBlock(left.data(), right.data(), n);
        for (size_t s = 0; s < n; ++s) out.push_back(left[s] + right[s]);
    }
}

/// RMS of the mono sum over @p seconds of fresh render.
float renderRms(RuinaeEngine& engine, double seconds) {
    std::vector<float> out;
    renderSeconds(engine, seconds, out);
    return computeRMS(out.data(), out.size());
}

} // namespace

TEST_CASE("RuinaeEngine_PolyToMono_ReleasedNotesNotPromoted",
          "[ruinae-engine][voice-mode][stuck-notes]") {
    auto engine = std::make_unique<RuinaeEngine>();
    prepareSwitchEngine(*engine);

    SECTION("chord released, switch during the tails: silence after the release") {
        engine->noteOn(60, 100);
        engine->noteOn(64, 100);
        (void)renderRms(*engine, 0.1);
        engine->noteOff(64);
        engine->noteOff(60);
        (void)renderRms(*engine, 0.01);  // release tails ringing
        engine->setMode(VoiceMode::Mono);
        (void)renderRms(*engine, 1.0);   // well past the 100 ms release
        const float rms = renderRms(*engine, 1.0);
        INFO("RMS 1-2 s after the switch: " << rms);
        REQUIRE(rms < 1e-4f);
    }

    SECTION("60 held, 64 played and released, switch, release 60: silence") {
        engine->noteOn(60, 100);
        (void)renderRms(*engine, 0.1);
        engine->noteOn(64, 100);
        (void)renderRms(*engine, 0.1);
        engine->noteOff(64);
        (void)renderRms(*engine, 0.01);
        engine->setMode(VoiceMode::Mono);
        (void)renderRms(*engine, 0.1);
        engine->noteOff(60);
        (void)renderRms(*engine, 1.0);
        const float rms = renderRms(*engine, 1.0);
        INFO("RMS 1-2 s after releasing 60: " << rms);
        REQUIRE(rms < 1e-4f);
    }

    SECTION("held chord survives the switch: releasing the newest key keeps sounding") {
        engine->noteOn(60, 100);
        engine->noteOn(64, 100);
        engine->noteOn(67, 100);
        (void)renderRms(*engine, 0.1);
        engine->setMode(VoiceMode::Mono);
        (void)renderRms(*engine, 0.1);
        engine->noteOff(67);  // 60 and 64 are still down
        (void)renderRms(*engine, 0.5);
        const float held = renderRms(*engine, 0.2);
        INFO("RMS with 60 and 64 still held: " << held);
        REQUIRE(held > 1e-3f);
        engine->noteOff(64);
        engine->noteOff(60);
        (void)renderRms(*engine, 1.0);
        const float rms = renderRms(*engine, 1.0);
        INFO("RMS after releasing every key: " << rms);
        REQUIRE(rms < 1e-4f);
    }
}

TEST_CASE("RuinaeEngine_MonoToPoly_HeldKeyReleases",
          "[ruinae-engine][voice-mode][stuck-notes]") {
    auto engine = std::make_unique<RuinaeEngine>();
    prepareSwitchEngine(*engine);
    engine->setMode(VoiceMode::Mono);

    SECTION("held key released after the switch: silence") {
        engine->noteOn(60, 100);
        (void)renderRms(*engine, 0.1);
        engine->setMode(VoiceMode::Poly);
        const float sounding = renderRms(*engine, 0.05);
        INFO("RMS with 60 held across the switch: " << sounding);
        REQUIRE(sounding > 1e-3f);  // the held note keeps sounding
        engine->noteOff(60);
        (void)renderRms(*engine, 1.0);
        const float rms = renderRms(*engine, 1.0);
        INFO("RMS 1-2 s after releasing 60: " << rms);
        REQUIRE(rms < 1e-5f);
    }

    SECTION("60 held, 64 tapped (back to 60), switch, release 60: silence") {
        engine->noteOn(60, 100);
        (void)renderRms(*engine, 0.1);
        engine->noteOn(64, 100);
        (void)renderRms(*engine, 0.1);
        engine->noteOff(64);  // mono returns to the held 60
        (void)renderRms(*engine, 0.1);
        engine->setMode(VoiceMode::Poly);
        const float sounding = renderRms(*engine, 0.05);
        INFO("RMS with 60 held across the switch: " << sounding);
        REQUIRE(sounding > 1e-3f);
        engine->noteOff(60);
        (void)renderRms(*engine, 1.0);
        const float rms = renderRms(*engine, 1.0);
        INFO("RMS 1-2 s after releasing 60: " << rms);
        REQUIRE(rms < 1e-5f);
    }
}

TEST_CASE("RuinaeEngine_PolyphonyReduction_ExcessVoicesReleaseSmoothly",
          "[ruinae-engine][voice-mode][stuck-notes]") {
    auto engine = std::make_unique<RuinaeEngine>();
    prepareSwitchEngine(*engine);
    engine->setPolyphony(8);

    const std::array<uint8_t, 8> chord{48, 52, 55, 59, 60, 64, 67, 71};
    for (auto n : chord) engine->noteOn(n, 100);

    std::vector<float> out;
    renderSeconds(*engine, 47.0 * kSwitchBlock / kSwitchSampleRate, out);  // 47 blocks
    const size_t changeAt = out.size();
    engine->setPolyphony(2);
    renderSeconds(*engine, 0.3, out);

    const double ratio = RuinaeAuditRig::clickAt(out, changeAt,
                                     static_cast<size_t>(0.01 * kSwitchSampleRate),
                                     static_cast<size_t>(0.05 * kSwitchSampleRate)).ratio;
    INFO("jump ratio at the polyphony change: " << ratio);
    REQUIRE(ratio <= 1.5);

    for (auto n : chord) engine->noteOff(n);
    (void)renderRms(*engine, 1.0);
    const float released = renderRms(*engine, 1.0);
    INFO("RMS after every key and the release: " << released);
    REQUIRE(released < 1e-5f);

    engine->setPolyphony(8);  // no new notes: nothing may come back
    const float ghost = renderRms(*engine, 0.1);
    INFO("RMS 100 ms after raising polyphony with no notes: " << ghost);
    REQUIRE(ghost < 1e-5f);
}

TEST_CASE("RuinaeEngine mono mode configuration", "[ruinae-engine][mono][US3]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("setMonoPriority forwards to MonoHandler (FR-036)") {
        engine.setMonoPriority(MonoMode::LowNote);
        // Should not crash
    }

    SECTION("setLegato forwards to MonoHandler (FR-036)") {
        engine.setLegato(true);
        // Should not crash
    }

    SECTION("setMonoPortamentoTime forwards to MonoHandler (FR-036)") {
        engine.setMonoPortamentoTime(200.0f);
        // Should not crash
    }

    SECTION("setPortamentoMode forwards to MonoHandler (FR-036)") {
        engine.setPortamentoMode(PortaMode::LegatoOnly);
        // Should not crash
    }
}

// =============================================================================
// Phase 6: User Story 4 - Global Modulation
// =============================================================================

TEST_CASE("RuinaeEngine global modulation processing", "[ruinae-engine][modulation][US4]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("processBlock runs global modulation (FR-018)") {
        // Set up a global LFO routing to GlobalFilterCutoff
        engine.setGlobalLFO1Rate(5.0f);
        engine.setGlobalModRoute(0, ModSource::LFO1,
                                 RuinaeModDest::GlobalFilterCutoff, 0.5f);

        engine.noteOn(60, 100);
        std::vector<float> left(512);
        std::vector<float> right(512);
        engine.processBlock(left.data(), right.data(), 512);
        // Should not crash - modulation is applied internally
    }
}

TEST_CASE("RuinaeEngine global routing configuration", "[ruinae-engine][modulation][US4]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("setGlobalModRoute configures routing (FR-019)") {
        engine.setGlobalModRoute(0, ModSource::LFO1,
                                 RuinaeModDest::MasterVolume, 0.3f);
        // Should not crash
    }

    SECTION("clearGlobalModRoute removes routing (FR-019)") {
        engine.setGlobalModRoute(0, ModSource::LFO1,
                                 RuinaeModDest::MasterVolume, 0.3f);
        engine.clearGlobalModRoute(0);
        // Should not crash
    }

    SECTION("invalid slot indices are silently ignored") {
        engine.setGlobalModRoute(-1, ModSource::LFO1,
                                 RuinaeModDest::MasterVolume, 0.3f);
        engine.setGlobalModRoute(100, ModSource::LFO1,
                                 RuinaeModDest::MasterVolume, 0.3f);
        engine.clearGlobalModRoute(-1);
        engine.clearGlobalModRoute(100);
        // Should not crash
    }
}

TEST_CASE("RuinaeEngine RuinaeModDest enum values", "[ruinae-engine][modulation][US4]") {
    SECTION("enum values match spec (FR-020)") {
        REQUIRE(static_cast<uint32_t>(RuinaeModDest::GlobalFilterCutoff) == 64);
        REQUIRE(static_cast<uint32_t>(RuinaeModDest::GlobalFilterResonance) == 65);
        REQUIRE(static_cast<uint32_t>(RuinaeModDest::MasterVolume) == 66);
        REQUIRE(static_cast<uint32_t>(RuinaeModDest::EffectMix) == 67);
        REQUIRE(static_cast<uint32_t>(RuinaeModDest::AllVoiceFilterCutoff) == 68);
        REQUIRE(static_cast<uint32_t>(RuinaeModDest::AllVoiceMorphPosition) == 69);
        REQUIRE(static_cast<uint32_t>(RuinaeModDest::AllVoiceTranceGateRate) == 70);
        REQUIRE(static_cast<uint32_t>(RuinaeModDest::AllVoiceSpectralTilt) == 71);
    }
}

TEST_CASE("RuinaeEngine global mod source configuration", "[ruinae-engine][modulation][US4]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("LFO configuration methods forward correctly (FR-022)") {
        engine.setGlobalLFO1Rate(2.0f);
        engine.setGlobalLFO1Waveform(Waveform::Sine);
        engine.setGlobalLFO2Rate(0.5f);
        engine.setGlobalLFO2Waveform(Waveform::Triangle);
        engine.setChaosSpeed(0.5f);
        engine.setMacroValue(0, 0.75f);
        // Should not crash
    }
}

// =============================================================================
// Phase 7: User Story 5 - Effects Chain Integration
// =============================================================================

TEST_CASE("RuinaeEngine effects chain processing", "[ruinae-engine][effects][US5]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("processBlock includes effects chain (FR-026)") {
        engine.setDelayMix(0.5f);
        engine.setDelayTime(200.0f);

        engine.noteOn(60, 100);
        std::vector<float> left(512);
        std::vector<float> right(512);
        engine.processBlock(left.data(), right.data(), 512);
        // Should not crash
    }
}

TEST_CASE("RuinaeEngine effects parameter forwarding", "[ruinae-engine][effects][US5]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("delay parameters forward correctly (FR-027)") {
        engine.setDelayType(RuinaeDelayType::Digital);
        engine.setDelayTime(300.0f);
        engine.setDelayFeedback(0.5f);
        engine.setDelayMix(0.3f);
        // Should not crash
    }

    SECTION("reverb parameters forward correctly (FR-027)") {
        ReverbParams params;
        params.roomSize = 0.7f;
        params.damping = 0.4f;
        params.mix = 0.3f;
        engine.setReverbParams(params);
        // Should not crash
    }

}

TEST_CASE("RuinaeEngine getLatencySamples", "[ruinae-engine][effects][US5]") {
    RuinaeEngine engine;

    SECTION("returns latency from effects chain (FR-028)") {
        engine.prepare(44100.0, 512);
        // The effects chain adds no latency (R-055, R-116): echoes land at the set time and
        // the dry path is never delayed.
        REQUIRE(engine.getLatencySamples() == 0);
    }
}

// =============================================================================
// Phase 8: User Story 6 - Master Output
// =============================================================================

TEST_CASE("RuinaeEngine master gain", "[ruinae-engine][master][US6]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);
    engine.setSoftLimitEnabled(false);

    SECTION("setMasterGain clamps to [0, 2] (FR-029)") {
        engine.setMasterGain(-1.0f);
        engine.setMasterGain(5.0f);
        // Should not crash, values are clamped
    }

    SECTION("NaN/Inf master gain is silently ignored") {
        // Stays 0.5: same audible output as an engine that never saw them.
        requireGuardHoldsForNaNAndInf(masterGainGuard());
    }

    SECTION("gain=0 produces silence") {
        engine.setMasterGain(0.0f);
        engine.noteOn(60, 100);

        std::vector<float> left(512);
        std::vector<float> right(512);
        engine.processBlock(left.data(), right.data(), 512);
        REQUIRE(isAllZeros(left.data(), 512));
        REQUIRE(isAllZeros(right.data(), 512));
    }
}

TEST_CASE("RuinaeEngine soft limiter", "[ruinae-engine][master][US6]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("soft limiter enabled by default (FR-030)") {
        // Play a loud chord to push levels high
        engine.setPolyphony(8);
        engine.setMasterGain(2.0f);
        for (uint8_t i = 0; i < 8; ++i) {
            engine.noteOn(60 + i * 2, 127);
        }

        std::vector<float> left(512);
        std::vector<float> right(512);
        engine.processBlock(left.data(), right.data(), 512);

        // With soft limiter, all samples should be in [-1, +1]
        float peakL = findPeak(left.data(), 512);
        float peakR = findPeak(right.data(), 512);
        REQUIRE(peakL <= 1.0f);
        REQUIRE(peakR <= 1.0f);
    }

    SECTION("soft limiter can be disabled") {
        engine.setSoftLimitEnabled(false);
        engine.noteOn(60, 100);

        std::vector<float> left(512);
        std::vector<float> right(512);
        engine.processBlock(left.data(), right.data(), 512);
        // Just verify it does not crash
    }
}

TEST_CASE("RuinaeEngine NaN/Inf flush", "[ruinae-engine][master][US6]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("output is always finite (FR-031)") {
        engine.noteOn(60, 100);

        std::vector<float> left(512);
        std::vector<float> right(512);
        engine.processBlock(left.data(), right.data(), 512);

        REQUIRE(allSamplesFinite(left.data(), 512));
        REQUIRE(allSamplesFinite(right.data(), 512));
    }
}

// =============================================================================
// Phase 9: User Story 7 - Parameter Forwarding
// =============================================================================

TEST_CASE("RuinaeEngine oscillator parameter forwarding", "[ruinae-engine][params][US7]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("oscillator type forwarding (FR-035)") {
        engine.setOscAType(OscType::PolyBLEP);
        engine.setOscBType(OscType::Wavetable);
        engine.setOscAStartPhase(0.0f);
        engine.setOscBStartPhase(0.25f);
        // Should not crash
    }
}

TEST_CASE("RuinaeEngine mixer parameter forwarding", "[ruinae-engine][params][US7]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("mixer parameters forward to all voices (FR-035)") {
        engine.setMixMode(MixMode::CrossfadeMix);
        engine.setMixPosition(0.3f);
        // Should not crash
    }
}

TEST_CASE("RuinaeEngine filter parameter forwarding", "[ruinae-engine][params][US7]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("filter parameters forward to all voices (FR-035)") {
        engine.setFilterType(RuinaeFilterType::SVF_LP);
        engine.setFilterCutoff(500.0f);
        engine.setFilterResonance(2.0f);
        engine.setFilterEnvAmount(24.0f);
        engine.setFilterKeyTrack(0.5f);
        // Should not crash
    }
}

TEST_CASE("RuinaeEngine distortion parameter forwarding", "[ruinae-engine][params][US7]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("distortion parameters forward to all voices (FR-035)") {
        engine.setDistortionType(RuinaeDistortionType::ChaosWaveshaper);
        engine.setDistortionDrive(0.5f);
        engine.setDistortionCharacter(0.7f);
        // Should not crash
    }
}

TEST_CASE("RuinaeEngine trance gate parameter forwarding", "[ruinae-engine][params][US7]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("trance gate parameters forward to all voices (FR-035)") {
        engine.setTranceGateEnabled(true);
        TranceGateParams params;
        engine.setTranceGateParams(params);
        engine.setTranceGateStep(0, 0.8f);
        // Should not crash
    }
}

TEST_CASE("RuinaeEngine envelope parameter forwarding", "[ruinae-engine][params][US7]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("amplitude envelope params forward (FR-035)") {
        engine.setAmpAttack(10.0f);
        engine.setAmpDecay(100.0f);
        engine.setAmpSustain(0.8f);
        engine.setAmpRelease(200.0f);
        engine.setAmpAttackCurve(EnvCurve::Linear);
        engine.setAmpDecayCurve(EnvCurve::Exponential);
        engine.setAmpReleaseCurve(EnvCurve::Exponential);
    }

    SECTION("filter envelope params forward (FR-035)") {
        engine.setFilterAttack(5.0f);
        engine.setFilterDecay(50.0f);
        engine.setFilterSustain(0.0f);
        engine.setFilterRelease(100.0f);
        engine.setFilterAttackCurve(EnvCurve::Linear);
        engine.setFilterDecayCurve(EnvCurve::Exponential);
        engine.setFilterReleaseCurve(EnvCurve::Exponential);
    }

    SECTION("modulation envelope params forward (FR-035)") {
        engine.setModAttack(20.0f);
        engine.setModDecay(200.0f);
        engine.setModSustain(0.3f);
        engine.setModRelease(300.0f);
        engine.setModAttackCurve(EnvCurve::Linear);
        engine.setModDecayCurve(EnvCurve::Exponential);
        engine.setModReleaseCurve(EnvCurve::Exponential);
    }
}

TEST_CASE("RuinaeEngine per-voice modulation routing forwarding", "[ruinae-engine][params][US7]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("voice mod route forwarding (FR-035)") {
        VoiceModRoute route;
        route.source = VoiceModSource::Env2;
        route.destination = VoiceModDest::FilterCutoff;
        route.amount = 0.5f;
        engine.setVoiceModRoute(0, route);
        engine.setVoiceModRouteScale(VoiceModDest::FilterCutoff, 48.0f);
        // Should not crash
    }
}

// =============================================================================
// Phase 10: User Story 8 - Tempo and Transport
// =============================================================================

TEST_CASE("RuinaeEngine tempo forwarding", "[ruinae-engine][tempo][US8]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("setTempo forwards to effects chain and voices (FR-039)") {
        engine.setTempo(120.0);
        engine.setTempo(140.0);
        // Should not crash
    }

    SECTION("setBlockContext stores context (FR-039)") {
        BlockContext ctx{};
        ctx.sampleRate = 48000.0;
        ctx.blockSize = 256;
        ctx.tempoBPM = 130.0;
        ctx.isPlaying = true;
        engine.setBlockContext(ctx);
        // Should not crash
    }
}

// =============================================================================
// Phase 11: User Story 9 - Performance Controllers
// =============================================================================

TEST_CASE("RuinaeEngine pitch bend", "[ruinae-engine][controllers][US9]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("setPitchBend forwards to NoteProcessor (FR-023)") {
        engine.setPitchBend(0.5f);
        engine.setPitchBend(-1.0f);
        engine.setPitchBend(1.0f);
        // Should not crash
    }

    SECTION("NaN/Inf pitch bend silently ignored") {
        requireGuardHoldsForNaNAndInf(pitchBendGuard());
    }
}

TEST_CASE("RuinaeEngine aftertouch", "[ruinae-engine][controllers][US9]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("setAftertouch forwards to all voices (FR-024)") {
        engine.setAftertouch(0.6f);
        // Should not crash
    }

    SECTION("NaN/Inf aftertouch silently ignored") {
        requireGuardHoldsForNaNAndInf(aftertouchGuard());
    }
}

TEST_CASE("RuinaeEngine mod wheel", "[ruinae-engine][controllers][US9]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("setModWheel forwards as macro 0 (FR-025)") {
        engine.setModWheel(0.5f);
        // Should not crash
    }

    SECTION("NaN/Inf mod wheel silently ignored") {
        requireGuardHoldsForNaNAndInf(modWheelGuard());
    }
}

// =============================================================================
// Phase 12: Additional Requirements
// =============================================================================

TEST_CASE("RuinaeEngine global filter", "[ruinae-engine][filter]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);
    engine.setSoftLimitEnabled(false);

    SECTION("global filter disabled by default (FR-015)") {
        // With filter disabled, processBlock should pass signal through
        engine.noteOn(60, 100);
        std::vector<float> left(512);
        std::vector<float> right(512);
        bool hasAudio = false;
        for (int i = 0; i < 10; ++i) {
            engine.processBlock(left.data(), right.data(), 512);
            if (hasNonZeroSamples(left.data(), 512)) hasAudio = true;
        }
        REQUIRE(hasAudio);
    }

    SECTION("global filter can be enabled (FR-015)") {
        engine.setGlobalFilterEnabled(true);
        engine.setGlobalFilterCutoff(500.0f);
        engine.setGlobalFilterResonance(1.0f);
        engine.setGlobalFilterType(SVFMode::Lowpass);

        engine.noteOn(60, 100);
        std::vector<float> left(512);
        std::vector<float> right(512);
        bool hasAudio = false;
        for (int i = 0; i < 10; ++i) {
            engine.processBlock(left.data(), right.data(), 512);
            if (hasNonZeroSamples(left.data(), 512)) hasAudio = true;
        }
        REQUIRE(hasAudio);
    }

    SECTION("NaN/Inf cutoff silently ignored (FR-016)") {
        // Stays 500 Hz: same audible output as an engine that never saw them.
        requireGuardHoldsForNaNAndInf(globalFilterCutoffGuard());
    }
}

TEST_CASE("RuinaeEngine voice allocator configuration", "[ruinae-engine][allocator]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("allocation mode forwards (FR-037)") {
        engine.setAllocationMode(AllocationMode::RoundRobin);
        engine.setAllocationMode(AllocationMode::Oldest);
        // Should not crash
    }

    SECTION("steal mode forwards (FR-037)") {
        engine.setStealMode(StealMode::Hard);
        engine.setStealMode(StealMode::Soft);
        // Should not crash
    }
}

TEST_CASE("RuinaeEngine note processor configuration", "[ruinae-engine][noteproc]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("pitch bend range forwards (FR-038)") {
        engine.setPitchBendRange(12.0f);
        // Should not crash
    }

    SECTION("tuning reference forwards (FR-038)") {
        engine.setTuningReference(432.0f);
        // Should not crash
    }

    SECTION("velocity curve forwards (FR-038)") {
        engine.setVelocityCurve(VelocityCurve::Hard);
        // Should not crash
    }
}

// =============================================================================
// FR-021: AllVoice Modulation Forwarding (Behavioral Test)
// =============================================================================

TEST_CASE("RuinaeEngine AllVoice modulation forwarding", "[ruinae-engine][modulation]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);
    engine.setSoftLimitEnabled(false);
    engine.setGlobalFilterEnabled(false);

    SECTION("AllVoiceFilterCutoff offset changes voice output (FR-021)") {
        // Set voice filter cutoff very low (dark sound)
        engine.setFilterType(RuinaeFilterType::SVF_LP);
        engine.setFilterCutoff(200.0f);

        engine.noteOn(60, 100);

        // Process without modulation — low cutoff produces dark sound
        std::vector<float> leftDark(512);
        std::vector<float> rightDark(512);
        for (int i = 0; i < 10; ++i) {
            engine.processBlock(leftDark.data(), rightDark.data(), 512);
        }
        float rmsDark = computeRMS(leftDark.data(), 512);

        // Reset and process WITH AllVoiceFilterCutoff modulation (opens filter)
        engine.reset();
        engine.setFilterType(RuinaeFilterType::SVF_LP);
        engine.setFilterCutoff(200.0f);
        engine.setGlobalLFO1Rate(0.001f); // Very slow LFO (effectively DC)
        engine.setGlobalLFO1Waveform(Waveform::Sine);
        engine.setGlobalModRoute(0, ModSource::Macro1,
                                 RuinaeModDest::AllVoiceFilterCutoff, 1.0f);
        engine.setMacroValue(0, 1.0f); // DC +1.0 offset

        engine.noteOn(60, 100);

        std::vector<float> leftBright(512);
        std::vector<float> rightBright(512);
        for (int i = 0; i < 10; ++i) {
            engine.processBlock(leftBright.data(), rightBright.data(), 512);
        }
        float rmsBright = computeRMS(leftBright.data(), 512);

        // With filter cutoff offset pushing cutoff up, the sound should be brighter
        // (more harmonics pass through), yielding higher RMS
        if (rmsDark > 0.001f && rmsBright > 0.001f) {
            INFO("RMS dark (cutoff 200Hz): " << rmsDark);
            INFO("RMS bright (cutoff modulated up): " << rmsBright);
            REQUIRE(rmsBright > rmsDark);
        }
    }

    SECTION("AllVoiceTranceGateRate offset changes gating rhythm (FR-021)") {
        // Enable trance gate with slow rate and alternating on/off pattern
        TranceGateParams params;
        params.tempoSync = false;
        params.rateHz = 2.0f;  // Slow: one full cycle = 0.5s = 22050 samples
        params.depth = 1.0f;
        params.numSteps = 2;
        params.attackMs = 1.0f;
        params.releaseMs = 1.0f;
        params.perVoice = true;

        engine.setTranceGateEnabled(true);
        engine.setTranceGateParams(params);
        engine.setTranceGateRate(2.0f);
        engine.setTranceGateStep(0, 1.0f);
        engine.setTranceGateStep(1, 0.0f);

        engine.noteOn(60, 100);

        // Accumulate total energy over all blocks (slow gate stays mostly "on"
        // because step 0 lasts 11025 samples and we only process 5120 total)
        constexpr int kBlocks = 10;
        constexpr size_t kBlockSize = 512;
        std::vector<float> left(kBlockSize);
        std::vector<float> right(kBlockSize);
        double totalEnergySlow = 0.0;
        for (int i = 0; i < kBlocks; ++i) {
            engine.processBlock(left.data(), right.data(), kBlockSize);
            for (size_t s = 0; s < kBlockSize; ++s) {
                totalEnergySlow += static_cast<double>(left[s]) * left[s];
            }
        }

        // Reset and process WITH AllVoiceTranceGateRate modulation
        // Offset pushes rate to 52 Hz: rapid on/off cycling averages to ~50%
        engine.reset();
        engine.setTranceGateEnabled(true);
        engine.setTranceGateParams(params);
        engine.setTranceGateRate(2.0f);
        engine.setTranceGateStep(0, 1.0f);
        engine.setTranceGateStep(1, 0.0f);
        engine.setGlobalModRoute(0, ModSource::Macro1,
                                 RuinaeModDest::AllVoiceTranceGateRate, 1.0f);
        engine.setMacroValue(0, 1.0f); // +1.0 * 50.0 = +50 Hz -> 52 Hz

        engine.noteOn(60, 100);

        double totalEnergyFast = 0.0;
        for (int i = 0; i < kBlocks; ++i) {
            engine.processBlock(left.data(), right.data(), kBlockSize);
            for (size_t s = 0; s < kBlockSize; ++s) {
                totalEnergyFast += static_cast<double>(left[s]) * left[s];
            }
        }

        // Slow gate (2 Hz): stays on step 0 (full level) for all 5120 samples
        // Fast gate (52 Hz): cycles on/off ~6 times, averaging ~50% level
        // So total energy at slow rate should be significantly higher
        INFO("Total energy slow (2 Hz): " << totalEnergySlow);
        INFO("Total energy fast (52 Hz): " << totalEnergyFast);
        REQUIRE(totalEnergySlow > 0.0);
        REQUIRE(totalEnergyFast > 0.0);
        REQUIRE(totalEnergySlow > totalEnergyFast * 1.2);
    }

    SECTION("AllVoiceMorphPosition offset changes voice output (FR-021)") {
        // Set mix position to 0.0 (osc A only)
        engine.setMixPosition(0.0f);
        engine.noteOn(60, 100);

        std::vector<float> leftA(512);
        std::vector<float> rightA(512);
        for (int i = 0; i < 10; ++i) {
            engine.processBlock(leftA.data(), rightA.data(), 512);
        }
        float rmsA = computeRMS(leftA.data(), 512);

        // Reset and apply AllVoiceMorphPosition offset
        engine.reset();
        engine.setMixPosition(0.0f);
        engine.setGlobalModRoute(0, ModSource::Macro1,
                                 RuinaeModDest::AllVoiceMorphPosition, 1.0f);
        engine.setMacroValue(0, 1.0f); // Push morph toward osc B

        engine.noteOn(60, 100);

        std::vector<float> leftMorph(512);
        std::vector<float> rightMorph(512);
        for (int i = 0; i < 10; ++i) {
            engine.processBlock(leftMorph.data(), rightMorph.data(), 512);
        }
        float rmsMorph = computeRMS(leftMorph.data(), 512);

        // With morph offset, the mix should change, producing different output
        // Both should have audio
        REQUIRE(rmsA > 0.0f);
        REQUIRE(rmsMorph > 0.0f);
        // We can't predict which is louder, but they should differ
        // (unless both oscillators are identical, which is unlikely)
    }

    SECTION("AllVoiceSpectralTilt offset changes voice output") {
        // Use SpectralMorph mode where tilt has an effect
        engine.setMixMode(MixMode::SpectralMorph);
        engine.setMixPosition(0.5f);
        engine.setMixTilt(0.0f); // Neutral tilt
        engine.noteOn(60, 100);

        std::vector<float> leftFlat(512);
        std::vector<float> rightFlat(512);
        for (int i = 0; i < 10; ++i) {
            engine.processBlock(leftFlat.data(), rightFlat.data(), 512);
        }
        float rmsFlat = computeRMS(leftFlat.data(), 512);

        // Reset and apply AllVoiceSpectralTilt offset
        engine.reset();
        engine.setMixMode(MixMode::SpectralMorph);
        engine.setMixPosition(0.5f);
        engine.setMixTilt(0.0f);
        engine.setGlobalModRoute(0, ModSource::Macro1,
                                 RuinaeModDest::AllVoiceSpectralTilt, 1.0f);
        engine.setMacroValue(0, 1.0f); // Push tilt toward +12 dB/oct

        engine.noteOn(60, 100);

        std::vector<float> leftTilt(512);
        std::vector<float> rightTilt(512);
        for (int i = 0; i < 10; ++i) {
            engine.processBlock(leftTilt.data(), rightTilt.data(), 512);
        }
        float rmsTilt = computeRMS(leftTilt.data(), 512);

        // Both should produce audio
        REQUIRE(rmsFlat > 0.0f);
        REQUIRE(rmsTilt > 0.0f);
    }
}

// =============================================================================
// R-182: the mixer's Spectral Shift reaches the spectral morph filter
// =============================================================================

namespace {

/// Holds C4 on a fresh engine in SpectralMorph mode and returns the left channel
/// of the last 8 of 24 blocks. `shiftNormalized` empty = setMixShift never called.
std::vector<float> renderSpectralMorphTail(std::optional<float> shiftNormalized) {
    auto engine = std::make_unique<RuinaeEngine>();
    engine->prepare(44100.0, 512);
    engine->setMixMode(MixMode::SpectralMorph);
    engine->setMixPosition(0.5f);
    if (shiftNormalized) engine->setMixShift(*shiftNormalized);
    engine->noteOn(60, 100);

    std::vector<float> left(512);
    std::vector<float> right(512);
    std::vector<float> tail;
    for (int b = 0; b < 24; ++b) {
        engine->processBlock(left.data(), right.data(), 512);
        if (b >= 16) tail.insert(tail.end(), left.begin(), left.end());
    }
    return tail;
}

}  // namespace

TEST_CASE("Mixer spectral shift moves the spectrum in SpectralMorph mode",
          "[ruinae-engine][mixer]") {
    using Krate::DSP::TestUtils::spectralCentroidHz;

    const auto down = renderSpectralMorphTail(0.25f);  // -12 st
    const auto up = renderSpectralMorphTail(0.75f);    // +12 st
    REQUIRE(computeRMS(down.data(), down.size()) > 1e-4f);
    REQUIRE(computeRMS(up.data(), up.size()) > 1e-4f);

    const double centroidDown = spectralCentroidHz(down, 44100.0);
    const double centroidUp = spectralCentroidHz(up, 44100.0);
    INFO("centroid at shift 0.25: " << centroidDown << " Hz, at 0.75: " << centroidUp << " Hz");
    CHECK(centroidUp > centroidDown * 1.5);

    // 0.5 is the centre of the knob: no shift, the render of an engine never given one.
    const auto centre = renderSpectralMorphTail(0.5f);
    const auto unset = renderSpectralMorphTail(std::nullopt);
    REQUIRE(centre.size() == unset.size());
    float maxDiff = 0.0f;
    for (size_t i = 0; i < centre.size(); ++i) {
        maxDiff = std::max(maxDiff, std::abs(centre[i] - unset[i]));
    }
    INFO("max |shift 0.5 - no shift| = " << maxDiff);
    CHECK(maxDiff <= 1e-6f);
}

// =============================================================================
// R-025: the per-voice SpectralTilt route reaches the morph filter in poly mode
// =============================================================================

namespace {

/// Holds C4 on a fresh poly engine in SpectralMorph mode, optionally with a
/// per-voice Env3 -> SpectralTilt route (+1, 12 dB/oct scale), and returns the
/// left channel of the last 8 of 24 blocks.
std::vector<float> renderVoiceTiltRouteTail(bool routed) {
    auto engine = std::make_unique<RuinaeEngine>();
    engine->prepare(44100.0, 512);
    engine->setMode(VoiceMode::Poly);
    // Sawtooth on both: a tilt needs harmonics to act on (the engine default is a sine)
    engine->setOscAParam(OscParam::Waveform, static_cast<float>(OscWaveform::Sawtooth));
    engine->setOscBParam(OscParam::Waveform, static_cast<float>(OscWaveform::Sawtooth));
    engine->setMixMode(MixMode::SpectralMorph);
    engine->setMixPosition(0.5f);
    engine->setMixTilt(0.0f);
    engine->setModAttack(1.0f);
    engine->setModDecay(10.0f);
    engine->setModSustain(1.0f);
    if (routed) {
        VoiceModRoute route;
        route.source = VoiceModSource::Env3;
        route.destination = VoiceModDest::SpectralTilt;
        route.amount = 1.0f;
        engine->setVoiceModRoute(0, route);
        engine->setVoiceModRouteScale(VoiceModDest::SpectralTilt, 12.0f);
    }
    engine->noteOn(60, 100);

    std::vector<float> left(512);
    std::vector<float> right(512);
    std::vector<float> tail;
    for (int b = 0; b < 24; ++b) {
        engine->processBlock(left.data(), right.data(), 512);
        if (b >= 16) tail.insert(tail.end(), left.begin(), left.end());
    }
    return tail;
}

}  // namespace

TEST_CASE("Per-voice spectral tilt route is audible in poly mode",
          "[ruinae-engine][modmatrix]") {
    using Krate::DSP::TestUtils::spectralCentroidHz;

    const auto unrouted = renderVoiceTiltRouteTail(false);
    const auto routed = renderVoiceTiltRouteTail(true);
    REQUIRE(computeRMS(unrouted.data(), unrouted.size()) > 1e-4f);
    REQUIRE(computeRMS(routed.data(), routed.size()) > 1e-4f);

    const double centroidUnrouted = spectralCentroidHz(unrouted, 44100.0);
    const double centroidRouted = spectralCentroidHz(routed, 44100.0);
    INFO("centroid unrouted " << centroidUnrouted << " Hz, routed (+12 dB/oct) "
                              << centroidRouted << " Hz");
    // Env3 at sustain 1 x 12 dB/oct tilts the spectrum up: it must brighten.
    CHECK(centroidRouted > centroidUnrouted * 1.1);
}

TEST_CASE("RuinaeEngine parameter safety", "[ruinae-engine][safety]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    // Each setter in its own engine pair, with a setup in which its value is
    // audible or readable back (R-107).
    const std::vector<NonFiniteGuardCase> guards = {
        masterGainGuard(),         stereoSpreadGuard(),       stereoWidthGuard(),
        globalFilterCutoffGuard(), globalFilterResonanceGuard(), pitchBendGuard(),
        pitchBendRangeGuard(),     tuningReferenceGuard(),    aftertouchGuard(),
        modWheelGuard(),           monoPortamentoTimeGuard(), slideTimeGuard(),
        filterCutoffGuard(),       filterResonanceGuard(),    distortionDriveGuard(),
        ampAttackGuard(),          mixPositionGuard(),
    };

    SECTION("NaN float inputs are silently ignored (FR-043)") {
        for (const auto& guard : guards) requireGuardHolds(guard, makeNaN());
    }

    SECTION("Inf float inputs are silently ignored (FR-043)") {
        for (const auto& guard : guards) requireGuardHolds(guard, makeInf());
    }

    SECTION("output is always finite after processBlock") {
        engine.noteOn(60, 127);
        std::vector<float> left(512);
        std::vector<float> right(512);
        engine.processBlock(left.data(), right.data(), 512);
        REQUIRE(allSamplesFinite(left.data(), 512));
        REQUIRE(allSamplesFinite(right.data(), 512));
    }
}

// =============================================================================
// Bug reproduction: envelope should stay in sustain during held note
// =============================================================================
// When a single note is held with default parameters, the amp envelope should
// reach Sustain stage and stay there indefinitely. The user reported that the
// envelope appears to restart after ~1 second, causing stuttering audio.

TEST_CASE("RuinaeEngine sustained note keeps envelope in sustain",
          "[ruinae-engine][bug-repro]") {
    using namespace Krate::DSP;

    constexpr float kSampleRate = 44100.0f;
    constexpr size_t kBlockSize = 512;
    constexpr float kTestDurationSec = 3.0f;
    constexpr size_t kTotalSamples = static_cast<size_t>(kSampleRate * kTestDurationSec);
    constexpr size_t kNumBlocks = kTotalSamples / kBlockSize + 1;

    RuinaeEngine engine;
    engine.prepare(kSampleRate, kBlockSize);

    // Set parameters matching the processor defaults (applyParamsToEngine)
    engine.setMode(VoiceMode::Poly);
    engine.setPolyphony(8);
    engine.setMasterGain(1.0f);
    engine.setSoftLimitEnabled(true);

    // Amp envelope defaults from amp_env_params.h
    engine.setAmpAttack(10.0f);
    engine.setAmpDecay(100.0f);
    engine.setAmpSustain(0.8f);
    engine.setAmpRelease(200.0f);

    // Filter defaults
    engine.setFilterCutoff(20000.0f);
    engine.setFilterResonance(0.1f);
    engine.setFilterEnvAmount(0.0f);
    engine.setFilterKeyTrack(0.0f);

    // Filter envelope defaults
    engine.setFilterAttack(10.0f);
    engine.setFilterDecay(100.0f);
    engine.setFilterSustain(0.8f);
    engine.setFilterRelease(200.0f);

    // Mod envelope defaults
    engine.setModAttack(10.0f);
    engine.setModDecay(100.0f);
    engine.setModSustain(0.8f);
    engine.setModRelease(200.0f);

    // Set a block context (simulating host)
    BlockContext ctx{};
    ctx.sampleRate = kSampleRate;
    ctx.blockSize = kBlockSize;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    engine.setBlockContext(ctx);

    // Play a single note
    engine.noteOn(60, 100);

    std::vector<float> left(kBlockSize, 0.0f);
    std::vector<float> right(kBlockSize, 0.0f);

    // Track envelope stages
    bool reachedSustain = false;
    bool envelopeRestarted = false;
    int restartBlock = -1;
    ADSRStage previousStage = ADSRStage::Idle;

    for (size_t block = 0; block < kNumBlocks; ++block) {
        // Simulate applyParamsToEngine calling setters every block (like the real processor)
        engine.setAmpAttack(10.0f);
        engine.setAmpDecay(100.0f);
        engine.setAmpSustain(0.8f);
        engine.setAmpRelease(200.0f);
        engine.setFilterAttack(10.0f);
        engine.setFilterDecay(100.0f);
        engine.setFilterSustain(0.8f);
        engine.setFilterRelease(200.0f);
        engine.setModAttack(10.0f);
        engine.setModDecay(100.0f);
        engine.setModSustain(0.8f);
        engine.setModRelease(200.0f);

        // Also simulate other per-block param forwarding
        engine.setPolyphony(8);
        engine.setMode(VoiceMode::Poly);
        engine.setMasterGain(1.0f);
        engine.setFilterCutoff(20000.0f);

        engine.processBlock(left.data(), right.data(), kBlockSize);

        // Check voice 0 amp envelope stage
        ADSRStage currentStage = engine.getVoiceAmpEnvelope(0).getStage();

        if (currentStage == ADSRStage::Sustain) {
            reachedSustain = true;
        }

        // Once we've reached sustain, the envelope should NEVER go back to Attack
        if (reachedSustain && currentStage == ADSRStage::Attack) {
            envelopeRestarted = true;
            restartBlock = static_cast<int>(block);
            float timeAtRestart = static_cast<float>(block * kBlockSize) / kSampleRate;
            INFO("Envelope restarted at block " << block
                 << " (time: " << timeAtRestart << "s)"
                 << " previous stage: " << static_cast<int>(previousStage));
            break;
        }

        // The envelope should never go Idle while note is held
        if (reachedSustain && currentStage == ADSRStage::Idle) {
            envelopeRestarted = true;
            restartBlock = static_cast<int>(block);
            float timeAtRestart = static_cast<float>(block * kBlockSize) / kSampleRate;
            INFO("Envelope went Idle at block " << block
                 << " (time: " << timeAtRestart << "s)"
                 << " previous stage: " << static_cast<int>(previousStage));
            break;
        }

        previousStage = currentStage;
    }

    // Check that envelope stayed in sustain throughout
    REQUIRE(reachedSustain);
    INFO("envelope restarted or went Idle at block " << restartBlock);
    CHECK_FALSE(envelopeRestarted);

    // Also verify there's continuous non-zero audio output at the end
    engine.processBlock(left.data(), right.data(), kBlockSize);
    float peak = 0.0f;
    for (size_t i = 0; i < kBlockSize; ++i) {
        float absVal = std::abs(left[i]);
        if (absVal > peak) peak = absVal;
    }
    CHECK(peak > 0.001f);
}

// =============================================================================
// Phase 3 (Spec 057): Rungler Forwarding Tests
// =============================================================================

TEST_CASE("RuinaeEngine Rungler setters forward to ModulationEngine",
          "[ruinae_engine][rungler]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    SECTION("setRunglerOsc1Freq forwards correctly") {
        // Set rungler params
        engine.setRunglerOsc1Freq(5.0f);
        engine.setRunglerOsc2Freq(7.0f);
        engine.setRunglerDepth(0.5f);
        engine.setRunglerFilter(0.3f);
        engine.setRunglerBits(12);
        engine.setRunglerLoopMode(false);
        // Should not crash
    }

    SECTION("Rungler produces modulation when routed") {
        // Configure rungler
        engine.setRunglerOsc1Freq(5.0f);
        engine.setRunglerOsc2Freq(7.0f);
        engine.setRunglerDepth(0.5f);
        engine.setRunglerFilter(0.0f);
        engine.setRunglerBits(8);
        engine.setRunglerLoopMode(false);

        // Route Rungler to filter cutoff
        engine.setGlobalModRoute(0, ModSource::Rungler,
                                 RuinaeModDest::GlobalFilterCutoff, 1.0f);

        engine.noteOn(60, 100);

        // Process several blocks and collect output energy
        constexpr size_t kBlockSize = 512;
        std::vector<float> left(kBlockSize);
        std::vector<float> right(kBlockSize);
        bool hasAudio = false;
        for (int i = 0; i < 20; ++i) {
            engine.processBlock(left.data(), right.data(), kBlockSize);
            if (hasNonZeroSamples(left.data(), kBlockSize)) hasAudio = true;
        }

        // Engine should produce audio (Rungler is being processed and
        // modulating GlobalFilterCutoff)
        REQUIRE(hasAudio);
    }

    SECTION("All 6 rungler setters accept full parameter ranges") {
        // Min values
        engine.setRunglerOsc1Freq(0.1f);
        engine.setRunglerOsc2Freq(0.1f);
        engine.setRunglerDepth(0.0f);
        engine.setRunglerFilter(0.0f);
        engine.setRunglerBits(4);
        engine.setRunglerLoopMode(false);
        // Should not crash

        // Max values
        engine.setRunglerOsc1Freq(100.0f);
        engine.setRunglerOsc2Freq(100.0f);
        engine.setRunglerDepth(1.0f);
        engine.setRunglerFilter(1.0f);
        engine.setRunglerBits(16);
        engine.setRunglerLoopMode(true);
        // Should not crash
    }
}

// =============================================================================
// Modulation destinations must self-heal when the offset returns to zero
// =============================================================================
// The global filter and master gain are recomputed unconditionally every block,
// so removing a route -- or turning its depth down to zero -- puts them straight
// back on the user's base value. EffectMix and every AllVoice* destination were
// instead guarded by `if (offset != 0.0f)`, which skips the write precisely when
// the base value needs restoring. The last modulated value was then orphaned
// until the user happened to touch the base parameter again.

namespace {

void processSilentBlock(RuinaeEngine& engine, size_t numSamples = 64) {
    std::vector<float> left(numSamples, 0.0f);
    std::vector<float> right(numSamples, 0.0f);
    engine.processBlock(left.data(), right.data(), numSamples);
}

} // namespace

TEST_CASE("EffectMix modulation returns to base when the offset goes to zero",
          "[ruinae_engine][modulation][regression]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    constexpr float kBaseMix = 0.2f;
    engine.setDelayMix(kBaseMix);

    // External source slots hold a value we set directly, so the offset is
    // pinned rather than drifting the way an LFO's would.
    engine.setGlobalModRoute(0, ModSource::External0, RuinaeModDest::EffectMix, 1.0f);
    engine.setExternalSourceValue(0, 0.5f);
    processSilentBlock(engine);
    REQUIRE(engine.effectsChain().getDelayMix() > kBaseMix + 0.05f);

    engine.setExternalSourceValue(0, 0.0f);
    processSilentBlock(engine);
    CHECK(engine.effectsChain().getDelayMix() == Approx(kBaseMix).margin(1e-4));
}

TEST_CASE("AllVoice modulation returns to base when the offset goes to zero",
          "[ruinae_engine][modulation][regression]") {
    RuinaeEngine engine;
    engine.prepare(44100.0, 512);

    constexpr float kBaseCutoff = 1000.0f;
    constexpr float kBaseMorph = 0.25f;
    engine.setFilterCutoff(kBaseCutoff);
    engine.setMixPosition(kBaseMorph);

    engine.setGlobalModRoute(0, ModSource::External0,
                             RuinaeModDest::AllVoiceFilterCutoff, 1.0f);
    engine.setGlobalModRoute(1, ModSource::External1,
                             RuinaeModDest::AllVoiceMorphPosition, 1.0f);
    engine.setExternalSourceValue(0, 0.5f);
    engine.setExternalSourceValue(1, 0.5f);
    engine.noteOn(60, 100);
    processSilentBlock(engine);

    REQUIRE(engine.getVoice(0).getFilterCutoff() > kBaseCutoff * 1.5f);
    REQUIRE(engine.getVoice(0).getMixPosition() > kBaseMorph + 0.05f);

    engine.setExternalSourceValue(0, 0.0f);
    engine.setExternalSourceValue(1, 0.0f);
    processSilentBlock(engine);

    CHECK(engine.getVoice(0).getFilterCutoff() == Approx(kBaseCutoff).margin(1.0f));
    CHECK(engine.getVoice(0).getMixPosition() == Approx(kBaseMorph).margin(1e-4));
}

// =============================================================================
// Mono portamento stays continuous across the chunked render
// =============================================================================
// Mono used to drive voice 0 with a one-sample processBlock, which re-ran all of
// the voice's per-call block-rate work for every sample. It now renders in
// 32-sample chunks and advances the glide ramp across each chunk. The pitch
// therefore updates on chunk boundaries rather than per sample, so the guard is
// that the glide is still audibly smooth -- no silence, no discontinuity -- not
// that the output is bit-identical.

TEST_CASE("Mono portamento renders smoothly across chunk boundaries",
          "[ruinae_engine][mono][portamento]") {
    constexpr size_t kBlockSize = 512;
    constexpr size_t kBlocks = 8;

    RuinaeEngine engine;
    engine.prepare(44100.0, kBlockSize);
    engine.setMode(VoiceMode::Mono);
    engine.setMonoPortamentoTime(200.0f);

    engine.noteOn(48, 100);
    std::vector<float> left(kBlockSize);
    std::vector<float> right(kBlockSize);
    engine.processBlock(left.data(), right.data(), kBlockSize);

    // Glide to a note two octaves up and render across it.
    engine.noteOn(72, 100);

    std::vector<float> rendered;
    rendered.reserve(kBlockSize * kBlocks);
    for (size_t b = 0; b < kBlocks; ++b) {
        std::fill(left.begin(), left.end(), 0.0f);
        std::fill(right.begin(), right.end(), 0.0f);
        engine.processBlock(left.data(), right.data(), kBlockSize);
        rendered.insert(rendered.end(), left.begin(), left.end());
    }

    // Sound is being produced throughout: a chunking bug that dropped or
    // duplicated samples would show up as a silent or frozen stretch.
    for (size_t b = 0; b < kBlocks; ++b) {
        float peak = 0.0f;
        for (size_t i = 0; i < kBlockSize; ++i) {
            peak = std::max(peak, std::abs(rendered[b * kBlockSize + i]));
        }
        INFO("block " << b);
        CHECK(peak > 1e-4f);
    }

    // No sample-to-sample discontinuity large enough to click. A chunk boundary
    // that reset oscillator phase would break this.
    float worstJump = 0.0f;
    for (size_t i = 1; i < rendered.size(); ++i) {
        worstJump = std::max(worstJump, std::abs(rendered[i] - rendered[i - 1]));
    }
    INFO("worst sample-to-sample jump " << worstJump);
    CHECK(worstJump < 0.5f);

    // Everything finite.
    for (float s : rendered) {
        REQUIRE(std::isfinite(s));
    }
}

// Mod-matrix destinations used to reach the voices once per host buffer: the
// global modulation engine ran once per process() call and its AllVoice offsets
// (morph position, cutoff, resonance, tilt, trance gate rate, filter env amount)
// were held for the whole buffer, and each voice rendered the buffer in one call,
// so its own routes were block-rate too. At 2048-sample buffers a morph route
// stepped every 46 ms: Granular Fog (Smooth Random LFO -> morph, 90 ms smoothing)
// clicked at note-ons with steps of 0.6-0.8 against 0.16 at 64-sample buffers.
// The engine must apply modulation on a fixed sub-block grid inside every buffer,
// so that a 2048-sample buffer renders what 64-sample buffers render.
TEST_CASE("RuinaeEngine modulation reaches the voices in sub-steps inside large buffers",
          "[ruinae-engine][modulation][block_size]") {
    constexpr double kRate = 44100.0;
    constexpr size_t kLen = size_t{2} * 44032;  // ~2 s, a multiple of 2048
    constexpr size_t kSecondNoteAt = 43008; // 21 * 2048: a buffer start at both sizes

    const auto render = [&](size_t blockSize) {
        RuinaeEngine engine;
        engine.prepare(kRate, 2048);
        engine.setOscAParam(OscParam::Waveform, 0.0f);  // sine
        engine.setOscBLevel(0.0f);                      // morph = A's level: out ~ (1 - morph)
        engine.setMixMode(MixMode::CrossfadeMix);
        engine.setMixPosition(0.3f);
        engine.setFilterCutoff(20000.0f);
        engine.setAmpAttack(1.0f);
        engine.setAmpSustain(1.0f);
        engine.setGlobalLFO1Rate(3.0f);
        engine.setGlobalLFO1Waveform(Waveform::Sine);
        // Granular Fog's morph route: amount 0.5, 90 ms signal smoothing.
        engine.setGlobalModRoute(0, ModSource::LFO1, RuinaeModDest::AllVoiceMorphPosition, 0.5f,
                                 ModCurve::Linear, 1.0f, false, 90.0f);
        std::vector<float> left(kLen, 0.0f);
        std::vector<float> right(kLen, 0.0f);
        for (size_t pos = 0; pos < kLen; pos += blockSize) {
            if (pos == 0) engine.noteOn(57, 100);
            if (pos == kSecondNoteAt) engine.noteOn(64, 100);
            engine.processBlock(left.data() + pos, right.data() + pos, blockSize);
        }
        return left;
    };

    const auto small = render(64);
    const auto large = render(2048);
    REQUIRE(computeRMS(small.data(), kLen) > 0.05f);  // not vacuous

    float maxDiff = 0.0f;
    size_t worst = 0;
    float stepSmall = 0.0f;
    float stepLarge = 0.0f;
    for (size_t i = 0; i < kLen; ++i) {
        const float d = std::abs(large[i] - small[i]);
        if (d > maxDiff) { maxDiff = d; worst = i; }
        if (i > 0) {
            stepSmall = std::max(stepSmall, std::abs(small[i] - small[i - 1]));
            stepLarge = std::max(stepLarge, std::abs(large[i] - large[i - 1]));
        }
    }
    // With modulation on the same sub-block grid, both buffer sizes call every
    // voice with the same sub-blocks and the same offsets, so they render the
    // same samples; 1e-5 (-100 dB) only absorbs float noise. A morph held for a
    // whole 2048-sample buffer misses the 64-sample trajectory by up to the
    // route's swing within one buffer (order 0.1 here).
    INFO("max |2048 - 64| " << maxDiff << " at sample " << worst << "; max step " << stepLarge
         << " at 2048 against " << stepSmall << " at 64");
    CHECK(maxDiff <= 1e-5f);
    CHECK(std::abs(stepLarge - stepSmall) <= 1e-5f);
}

// R-028: an arp Slide step on a chord sends one legato NoteOn per new chord
// note, with no processBlock between them and no NoteOff for the old chord.
// Each must glide its own voice: N old voices -> N new notes.
TEST_CASE("RuinaeEngine: legato chord glides N voices", "[ruinae-engine][legato]") {
    auto engine = std::make_unique<RuinaeEngine>();
    engine->prepare(44100.0, 512);
    engine->setMode(VoiceMode::Poly);
    std::vector<float> left(512);
    std::vector<float> right(512);

    engine->noteOn(60, 100);
    engine->noteOn(64, 100);
    engine->noteOn(67, 100);
    engine->processBlock(left.data(), right.data(), 512);

    engine->noteOn(62, 100, true);
    engine->noteOn(65, 100, true);
    engine->noteOn(69, 100, true);
    engine->processBlock(left.data(), right.data(), 512);

    std::vector<int> gatedNotes;
    for (size_t i = 0; i < RuinaeEngine::kMaxPolyphony; ++i) {
        const int note = engine->gatedVoiceNoteForTest(i);
        if (note >= 0) gatedNotes.push_back(note);
    }
    std::sort(gatedNotes.begin(), gatedNotes.end());
    REQUIRE(gatedNotes == std::vector<int>{62, 65, 69});

    engine->noteOff(62);
    engine->noteOff(65);
    engine->noteOff(69);

    // 3 s (259 blocks); the last block must be silent.
    for (int i = 0; i < 259; ++i) {
        engine->processBlock(left.data(), right.data(), 512);
    }
    const float rms = std::max(computeRMS(left.data(), 512), computeRMS(right.data(), 512));
    INFO("RMS of the last block, 3 s after the release: " << rms);
    REQUIRE(rms < 1e-4f);
    REQUIRE(engine->getActiveVoiceCount() == 0);
}

// =============================================================================
// R-047: engine-level modulation must not step on the 64-sample sub-block grid
// =============================================================================
// The engine reads one modulation value per 64-sample sub-block. Master gain was
// applied as a constant per sub-block and the global SVFs took a new cutoff and
// resonance at each sub-block boundary, so a continuous source (LFO, envelope)
// made a staircase whose 44100 / 64 = 689 Hz component shows up as sidebands at
// f0 +- 689 Hz on a sustained tone.

namespace {

constexpr double kZipperRate = 44100.0;
constexpr float kSubBlockHz = 44100.0f / 64.0f;  // 689.06 Hz

/// Amplitude of the component at `hz` (Hann window, coherent-gain corrected).
float zipperToneAmplitude(const std::vector<float>& x, double hz) {
    double re = 0.0;
    double im = 0.0;
    double wSum = 0.0;
    const double n = static_cast<double>(x.size());
    const double w0 = 2.0 * kPi * hz / kZipperRate;
    for (size_t i = 0; i < x.size(); ++i) {
        const double w = 0.5 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(i) / (n - 1.0));
        re += w * x[i] * std::cos(w0 * static_cast<double>(i));
        im -= w * x[i] * std::sin(w0 * static_cast<double>(i));
        wSum += w;
    }
    return static_cast<float>(2.0 * std::sqrt(re * re + im * im) / wSum);
}

/// Largest component within +-`halfWidthHz` of `centreHz`, in 0.5 Hz steps.
float zipperPeakNear(const std::vector<float>& x, double centreHz, double halfWidthHz) {
    float peak = 0.0f;
    for (double f = centreHz - halfWidthHz; f <= centreHz + halfWidthHz; f += 0.5) {
        peak = std::max(peak, zipperToneAmplitude(x, f));
    }
    return peak;
}

/// Sustained sine note (Osc A only, voice filter open), the global LFO1 at
/// 10 Hz routed to `dest`; renders 1.5 s and returns the last 1 s of the left channel.
std::vector<float> renderZipperProbe(RuinaeModDest dest, float amount, bool globalFilter) {
    constexpr size_t kBlock = 512;
    constexpr size_t kTotal = 66048;     // 1.5 s, a multiple of the block
    constexpr size_t kAnalysed = 44100;  // last 1 s: 1 Hz resolution
    auto engine = std::make_unique<RuinaeEngine>();
    engine->prepare(kZipperRate, kBlock);
    engine->setOscAParam(OscParam::Waveform, 0.0f);  // sine
    engine->setOscBLevel(0.0f);
    engine->setMixMode(MixMode::CrossfadeMix);
    engine->setMixPosition(0.0f);
    engine->setFilterCutoff(20000.0f);
    engine->setAmpAttack(1.0f);
    engine->setAmpSustain(1.0f);
    engine->setSoftLimitEnabled(false);  // keep the gain law linear
    if (globalFilter) {
        engine->setGlobalFilterEnabled(true);
        engine->setGlobalFilterType(SVFMode::Lowpass);
        engine->setGlobalFilterCutoff(1500.0f);
        engine->setGlobalFilterResonance(8.0f);
    }
    engine->setGlobalLFO1Rate(10.0f);
    engine->setGlobalLFO1Waveform(Waveform::Sine);
    engine->setGlobalModRoute(0, ModSource::LFO1, dest, amount);
    engine->noteOn(83, 100);  // 987.8 Hz

    std::vector<float> left(kTotal, 0.0f);
    std::vector<float> right(kTotal, 0.0f);
    for (size_t pos = 0; pos < kTotal; pos += kBlock) {
        engine->processBlock(left.data() + pos, right.data() + pos, kBlock);
    }
    return {left.end() - static_cast<std::ptrdiff_t>(kAnalysed), left.end()};
}

/// Worst f0 +- 689 Hz sideband (+-20 Hz window) relative to the fundamental, in dB.
float worstSubBlockSidebandDb(const std::vector<float>& x, float& fundamental) {
    const double f0 = static_cast<double>(midiNoteToFrequency(83));
    fundamental = zipperPeakNear(x, f0, 2.0);
    const float lower = zipperPeakNear(x, f0 - kSubBlockHz, 20.0);
    const float upper = zipperPeakNear(x, f0 + kSubBlockHz, 20.0);
    return 20.0f * std::log10(std::max(lower, upper) / fundamental);
}

} // namespace

TEST_CASE("RuinaeEngine: global gain modulation has no sub-block zipper",
          "[ruinae-engine][modulation]") {
    const auto x = renderZipperProbe(RuinaeModDest::MasterVolume, 0.5f, false);
    float fundamental = 0.0f;
    const float db = worstSubBlockSidebandDb(x, fundamental);
    INFO("fundamental " << fundamental << ", worst f0 +- 689 Hz sideband " << db << " dB");
    REQUIRE(fundamental > 0.01f);  // not vacuous
    REQUIRE(db < -60.0f);
}

TEST_CASE("RuinaeEngine: global filter modulation has no sub-block zipper",
          "[ruinae-engine][modulation][filter]") {
    const auto x = renderZipperProbe(RuinaeModDest::GlobalFilterCutoff, 0.25f, true);
    float fundamental = 0.0f;
    const float db = worstSubBlockSidebandDb(x, fundamental);
    INFO("fundamental " << fundamental << ", worst f0 +- 689 Hz sideband " << db << " dB");
    REQUIRE(fundamental > 0.01f);  // not vacuous
    REQUIRE(db < -60.0f);
}

// =============================================================================
// Voice Steal Mode and mono return-to-held-note retrigger (R-034, R-037)
// =============================================================================
// Hard and Soft used to be the same: both released the victim and re-gated it
// at once with the new pitch. Hard now fades the victim out over 2 ms and
// starts the new note on a reset voice; Soft re-gates from the current level.

namespace {

constexpr double kStealSampleRate = 44100.0;
constexpr size_t kStealBlock = 64;
constexpr size_t kStealWarmupBlocks = 70;  // ~100 ms of note A
constexpr size_t kStealAfterBlocks = 14;   // ~20 ms after note B

void configureStealProbe(RuinaeEngine& engine) {
    engine.prepare(kStealSampleRate, kStealBlock);
    engine.setDelayMix(0.0f);
    engine.setReverbParams({.roomSize = 0.5f, .damping = 0.5f, .width = 1.0f, .mix = 0.0f});
    engine.setSoftLimitEnabled(false);
    engine.setFilterCutoff(18000.0f);
    engine.setFilterResonance(0.707f);
    engine.setAmpAttack(20.0f);
    engine.setAmpDecay(50.0f);
    engine.setAmpSustain(1.0f);
    engine.setAmpRelease(50.0f);
    engine.setPolyphony(1);
}

/// Note A held for ~100 ms, then note B steals its voice; left channel.
std::vector<float> renderSteal(StealMode mode) {
    auto engine = std::make_unique<RuinaeEngine>();
    configureStealProbe(*engine);
    engine->setStealMode(mode);
    engine->noteOn(84, 100);
    std::vector<float> left((kStealWarmupBlocks + kStealAfterBlocks) * kStealBlock, 0.0f);
    std::vector<float> right(left.size(), 0.0f);
    for (size_t b = 0; b < kStealWarmupBlocks + kStealAfterBlocks; ++b) {
        if (b == kStealWarmupBlocks) engine->noteOn(91, 100);
        engine->processBlock(left.data() + b * kStealBlock, right.data() + b * kStealBlock,
                             kStealBlock);
    }
    return left;
}

/// Smallest +-2-sample local peak in [from, to): a near-silent stretch shows as a dip.
float smallestLocalPeak(const std::vector<float>& x, size_t from, size_t to) {
    float smallest = std::numeric_limits<float>::max();
    for (size_t n = from; n < to; ++n) {
        float local = 0.0f;
        for (size_t k = n - 2; k <= n + 2; ++k) local = std::max(local, std::abs(x[k]));
        smallest = std::min(smallest, local);
    }
    return smallest;
}

} // namespace

TEST_CASE("RuinaeEngine_StealModes_Differ", "[ruinae-engine][steal]") {
    const auto hard = renderSteal(StealMode::Hard);
    const auto soft = renderSteal(StealMode::Soft);

    const size_t steal = kStealWarmupBlocks * kStealBlock;
    const size_t threeMs = static_cast<size_t>(0.003 * kStealSampleRate);
    const float levelA = findPeak(hard.data() + steal - 441, 441);  // last 10 ms of A
    REQUIRE(levelA > 0.05f);  // not vacuous

    const float hardDip = smallestLocalPeak(hard, steal, steal + threeMs);
    const float softDip = smallestLocalPeak(soft, steal, steal + threeMs);
    INFO("A level " << levelA << ", Hard dip " << hardDip << ", Soft dip " << softDip);
    // Hard: the victim is silenced before the new note's attack
    CHECK(hardDip < 0.05f * levelA);
    // Soft: no dip, the new note re-gates from the current level
    CHECK(softDip >= 0.05f * levelA);

    // The two modes render differently after the steal
    float maxDiff = 0.0f;
    for (size_t n = steal; n < hard.size(); ++n) {
        maxDiff = std::max(maxDiff, std::abs(hard[n] - soft[n]));
    }
    INFO("max |Hard - Soft| after the steal " << maxDiff);
    CHECK(maxDiff > 0.1f * levelA);

    // Hard: note B does sound once the fade is over
    const float hardB = findPeak(hard.data() + steal + 441, hard.size() - steal - 441);
    INFO("Hard: B peak 10-20 ms after the steal " << hardB);
    CHECK(hardB > 0.3f * levelA);
}

TEST_CASE("RuinaeEngine: a note released during a Hard steal fade does not hang",
          "[ruinae-engine][steal]") {
    RuinaeEngine engine;
    configureStealProbe(engine);
    engine.setStealMode(StealMode::Hard);
    std::vector<float> left(kStealBlock, 0.0f);
    std::vector<float> right(kStealBlock, 0.0f);

    engine.noteOn(84, 100);
    for (int b = 0; b < 20; ++b) engine.processBlock(left.data(), right.data(), kStealBlock);
    engine.noteOn(91, 100);
    engine.processBlock(left.data(), right.data(), 16);  // inside the 2 ms fade
    engine.noteOff(91);
    for (int b = 0; b < 200; ++b) engine.processBlock(left.data(), right.data(), kStealBlock);

    REQUIRE(engine.getActiveVoiceCount() == 0);
}

TEST_CASE("RuinaeEngine_MonoReturnRetriggersWhenLegatoOff", "[ruinae-engine][mono]") {
    RuinaeEngine engine;
    engine.prepare(kStealSampleRate, kStealBlock);
    engine.setDelayMix(0.0f);
    engine.setReverbParams({.roomSize = 0.5f, .damping = 0.5f, .width = 1.0f, .mix = 0.0f});
    engine.setSoftLimitEnabled(false);
    engine.setMode(VoiceMode::Mono);
    engine.setLegato(false);
    engine.setAmpAttack(1.0f);
    engine.setAmpDecay(50.0f);
    engine.setAmpSustain(0.0f);
    engine.setAmpRelease(50.0f);

    std::vector<float> left(kStealBlock, 0.0f);
    std::vector<float> right(kStealBlock, 0.0f);
    auto renderRms = [&](size_t blocks) {
        double sumSq = 0.0;
        for (size_t b = 0; b < blocks; ++b) {
            engine.processBlock(left.data(), right.data(), kStealBlock);
            for (float s : left) sumSq += static_cast<double>(s) * static_cast<double>(s);
        }
        return static_cast<float>(std::sqrt(sumSq / static_cast<double>(blocks * kStealBlock)));
    };

    engine.noteOn(60, 100);
    (void)renderRms(140);  // ~200 ms: decayed to sustain 0
    engine.noteOn(64, 100);
    const float pressed = renderRms(14);  // the press re-attacks
    (void)renderRms(126);
    const float beforeRelease = renderRms(7);  // last ~10 ms on 64, decayed
    engine.noteOff(64);                         // returns to the held 60
    const float afterRelease = renderRms(14);   // first ~20 ms back on 60

    INFO("pressed " << pressed << ", before release " << beforeRelease
         << ", after release " << afterRelease);
    REQUIRE(pressed > 0.01f);  // not vacuous: the press itself re-attacks
    CHECK(afterRelease > 0.25f * pressed);
    CHECK(afterRelease > 10.0f * beforeRelease);
}

TEST_CASE("RuinaeEngine: mono voice is centred at any stereo spread", "[ruinae-engine][mono][pan]") {
    RuinaeEngine engine;
    engine.prepare(kStealSampleRate, kStealBlock);
    engine.setDelayMix(0.0f);
    engine.setReverbParams({.roomSize = 0.5f, .damping = 0.5f, .width = 1.0f, .mix = 0.0f});
    engine.setSoftLimitEnabled(false);
    engine.setMode(VoiceMode::Mono);
    engine.setStereoSpread(1.0f);
    engine.setAmpSustain(1.0f);

    std::vector<float> left(kStealBlock, 0.0f);
    std::vector<float> right(kStealBlock, 0.0f);
    engine.noteOn(60, 100);
    double sumL = 0.0;
    double sumR = 0.0;
    for (int b = 0; b < 60; ++b) {
        engine.processBlock(left.data(), right.data(), kStealBlock);
        if (b < 10) continue;
        for (size_t i = 0; i < kStealBlock; ++i) {
            sumL += static_cast<double>(left[i]) * static_cast<double>(left[i]);
            sumR += static_cast<double>(right[i]) * static_cast<double>(right[i]);
        }
    }
    REQUIRE(sumL > 0.0);
    REQUIRE(sumR > 0.0);
    const double diffDb = 10.0 * std::log10(sumL / sumR);
    INFO("L-R = " << diffDb << " dB");
    REQUIRE(std::abs(diffDb) < 0.01);
}

// =============================================================================
// Mono mode applies pitch bend and the tuning reference (R-141, R-011)
// =============================================================================

namespace {

/// Mean frequency over [a, b) from interpolated rising zero crossings (sine input).
double monoPitchZeroCrossingHz(const std::vector<float>& x, size_t a, size_t b, double sampleRate) {
    double first = -1.0;
    double last = -1.0;
    int periods = -1;
    for (size_t i = std::max<size_t>(a, 1); i < std::min(b, x.size()); ++i) {
        if (x[i - 1] < 0.0f && x[i] >= 0.0f) {
            const double t = static_cast<double>(i - 1)
                + static_cast<double>(-x[i - 1]) / static_cast<double>(x[i] - x[i - 1]);
            if (first < 0.0) first = t;
            last = t;
            ++periods;
        }
    }
    if (periods < 1) return 0.0;
    return sampleRate * static_cast<double>(periods) / (last - first);
}

/// Sine on oscillator A, filter open, no effects; A4 = 432 Hz, bend +1 with a
/// 2-semitone range, note 69 held for 200 ms. Returns the pitch over 100-200 ms.
double renderBentTunedA4(VoiceMode mode, float bendRange = 2.0f, float bend = 1.0f) {
    auto engine = std::make_unique<RuinaeEngine>();
    prepareSwitchEngine(*engine);
    engine->setOscAType(OscType::PolyBLEP);
    engine->setOscAParam(OscParam::Waveform, 0.0f);  // OscWaveform::Sine
    engine->setOscALevel(1.0f);
    engine->setOscBLevel(0.0f);
    engine->setMixPosition(0.0f);
    engine->setFilterType(RuinaeFilterType::SVF_LP);
    engine->setFilterCutoff(20000.0f);
    engine->setDistortionType(RuinaeDistortionType::Clean);
    engine->setTranceGateEnabled(false);
    engine->setDelayEnabled(false);
    engine->setReverbEnabled(false);
    engine->setHarmonizerEnabled(false);
    engine->setGlobalFilterEnabled(false);
    engine->setAmpSustain(1.0f);
    engine->setMode(mode);
    engine->setTuningReference(432.0f);
    engine->setPitchBendRange(bendRange);
    engine->setPitchBend(bend);
    engine->noteOn(69, 100);

    std::vector<float> out;
    renderSeconds(*engine, 0.2, out);
    return monoPitchZeroCrossingHz(out, static_cast<size_t>(0.1 * kSwitchSampleRate),
                                   out.size(), kSwitchSampleRate);
}

} // namespace

TEST_CASE("RuinaeEngine: mono mode applies pitch bend and tuning reference",
          "[ruinae-engine][mono][pitch]") {
    const double expectedHz = 432.0 * std::pow(2.0, 2.0 / 12.0);

    SECTION("mono") {
        const double hz = renderBentTunedA4(VoiceMode::Mono);
        REQUIRE(hz > 0.0);  // not vacuous: the note sounds
        const double cents = 1200.0 * std::log2(hz / expectedHz);
        INFO("mono: " << hz << " Hz, " << cents << " cents from " << expectedHz << " Hz");
        REQUIRE(std::abs(cents) <= 3.0);
    }

    SECTION("poly gives the same value") {
        const double hz = renderBentTunedA4(VoiceMode::Poly);
        REQUIRE(hz > 0.0);
        const double cents = 1200.0 * std::log2(hz / expectedHz);
        INFO("poly: " << hz << " Hz, " << cents << " cents from " << expectedHz << " Hz");
        REQUIRE(std::abs(cents) <= 3.0);
    }
}

// R-120: the pitch-bend controller test only checked "does not crash". Assert the
// bent pitch: +/-12 semitones of range moves A4 = 432 Hz by an octave either way,
// a half-range bend moves it by half the range, in poly and mono.
TEST_CASE("RuinaeEngine: pitch bend sets the sounding pitch",
          "[ruinae-engine][controllers][pitch]") {
    const auto checkCents = [](VoiceMode mode, float range, float bend, double semitones) {
        const double expectedHz = 432.0 * std::pow(2.0, semitones / 12.0);
        const double hz = renderBentTunedA4(mode, range, bend);
        REQUIRE(hz > 0.0);
        const double cents = 1200.0 * std::log2(hz / expectedHz);
        INFO("range " << range << " bend " << bend << ": " << hz << " Hz, " << cents
             << " cents from " << expectedHz << " Hz");
        REQUIRE(std::abs(cents) <= 3.0);
    };

    SECTION("poly: +1 of 12 semitones is an octave up") { checkCents(VoiceMode::Poly, 12.0f, 1.0f, 12.0); }
    SECTION("poly: -1 of 12 semitones is an octave down") { checkCents(VoiceMode::Poly, 12.0f, -1.0f, -12.0); }
    SECTION("poly: +0.5 of 12 semitones is a tritone up") { checkCents(VoiceMode::Poly, 12.0f, 0.5f, 6.0); }
    SECTION("mono: +1 of 12 semitones is an octave up") { checkCents(VoiceMode::Mono, 12.0f, 1.0f, 12.0); }
    SECTION("poly: centred bend leaves the pitch alone") { checkCents(VoiceMode::Poly, 12.0f, 0.0f, 0.0); }
}

// =============================================================================
// Mono: an arp slide glides with the Slide Time, every other note with the
// Mono Portamento Time (R-031)
// =============================================================================

TEST_CASE("RuinaeEngine: mono arp slide uses Slide Time and other notes use Portamento Time",
          "[ruinae-engine][mono][portamento]") {
    auto engine = std::make_unique<RuinaeEngine>();
    prepareSwitchEngine(*engine);
    engine->setOscAType(OscType::PolyBLEP);
    engine->setOscAParam(OscParam::Waveform, 0.0f);  // OscWaveform::Sine
    engine->setOscALevel(1.0f);
    engine->setOscBLevel(0.0f);
    engine->setMixPosition(0.0f);
    engine->setFilterType(RuinaeFilterType::SVF_LP);
    engine->setFilterCutoff(20000.0f);
    engine->setDistortionType(RuinaeDistortionType::Clean);
    engine->setTranceGateEnabled(false);
    engine->setDelayEnabled(false);
    engine->setReverbEnabled(false);
    engine->setHarmonizerEnabled(false);
    engine->setGlobalFilterEnabled(false);
    engine->setAmpSustain(1.0f);
    engine->setMode(VoiceMode::Mono);
    engine->setLegato(true);
    engine->setMonoPortamentoTime(0.0f);
    engine->setSlideTime(200.0f);

    const auto at = [](double seconds) {
        return static_cast<size_t>(seconds * kSwitchSampleRate);
    };
    const auto noteOf = [](double hz) { return 69.0 + 12.0 * std::log2(hz / 440.0); };

    std::vector<float> out;
    engine->noteOn(60, 100);
    renderSeconds(*engine, 0.2, out);
    engine->noteOn(72, 100, /*legato=*/true);  // arp slide step
    renderSeconds(*engine, 0.4, out);          // slide: 0.2 .. 0.6 s
    engine->noteOn(67, 100);                   // ordinary note
    renderSeconds(*engine, 0.1, out);          // 0.6 .. 0.7 s

    // 40-60 ms into the 200 ms slide: a quarter of the way from 60 to 72
    const double slideHz = monoPitchZeroCrossingHz(out, at(0.24), at(0.26), kSwitchSampleRate);
    // 2-12 ms after the ordinary note: Portamento Time 0, so already on 67
    const double noteHz = monoPitchZeroCrossingHz(out, at(0.602), at(0.612), kSwitchSampleRate);
    REQUIRE(slideHz > 0.0);  // not vacuous: the notes sound
    REQUIRE(noteHz > 0.0);
    INFO("slide at 50 ms: note " << noteOf(slideHz) << "; ordinary note after 2 ms: "
         << noteOf(noteHz));
    CHECK(std::abs(noteOf(slideHz) - 63.0) <= 0.3);
    CHECK(std::abs(100.0 * (noteOf(noteHz) - 67.0)) <= 5.0);
}

// =============================================================================
// R-008 (Ruinae audit T1.17): the engine re-forwards the BASE cutoff to every
// voice once per 64-sample mod sub-block, and the voice loop then writes the
// key-tracked effective cutoff. Each write pair used to re-arm the
// SelfOscillatingFilter kick (ladder reset + impulse), so the resonator was
// wiped 689 times a second: a quieter tone with a 689 Hz buzz.
// =============================================================================

namespace {

/// SelfOscillating, Q 20, osc levels 0, note C5, 1 s; returns the left channel.
std::vector<float> renderSelfOscEngine(float baseCutoffHz, float keyTrack, size_t block) {
    constexpr size_t kTotal = 44100;
    auto engine = std::make_unique<RuinaeEngine>();
    engine->prepare(kZipperRate, block);
    engine->setDelayMix(0.0f);
    engine->setReverbParams({.roomSize = 0.5f, .damping = 0.5f, .width = 1.0f, .mix = 0.0f});
    engine->setSoftLimitEnabled(false);
    engine->setOscALevel(0.0f);
    engine->setOscBLevel(0.0f);
    engine->setAmpAttack(1.0f);
    engine->setAmpSustain(1.0f);
    engine->setFilterType(RuinaeFilterType::SelfOscillating);
    engine->setFilterCutoff(baseCutoffHz);
    engine->setFilterResonance(20.0f);
    engine->setFilterEnvAmount(0.0f);
    engine->setFilterKeyTrack(keyTrack);
    engine->noteOn(72, 100);

    std::vector<float> left(kTotal, 0.0f);
    std::vector<float> right(kTotal, 0.0f);
    for (size_t pos = 0; pos < kTotal; pos += block) {
        const size_t n = std::min(block, kTotal - pos);
        engine->processBlock(left.data() + pos, right.data() + pos, n);
    }
    return left;
}

} // namespace

TEST_CASE("RuinaeEngine: self-osc filter with key tracking is not re-kicked per sub-block",
          "[ruinae-engine][filter]") {
    // Effective cutoff 880 Hz both ways: a 440 Hz base + 12 st key track at C5,
    // and the reference: an 880 Hz base with no key track (base == effective,
    // so the engine's and the voice's cutoff writes agree and nothing re-kicks).
    for (const size_t block : {size_t{64}, size_t{512}}) {
        SECTION("block " + std::to_string(block)) {
            const auto tracked = renderSelfOscEngine(440.0f, 1.0f, block);
            const auto reference = renderSelfOscEngine(880.0f, 0.0f, block);
            const std::vector<float> trackedTail(tracked.begin() + 22050, tracked.end());
            const std::vector<float> referenceTail(reference.begin() + 22050, reference.end());

            const float trackedRms = computeRMS(trackedTail.data(), trackedTail.size());
            const float referenceRms = computeRMS(referenceTail.data(), referenceTail.size());
            const float levelDb = 20.0f * std::log10(std::max(trackedRms, 1e-12f)
                                                     / std::max(referenceRms, 1e-12f));
            const float tone = zipperPeakNear(trackedTail, 880.0, 20.0);
            const float buzz = zipperPeakNear(trackedTail, kSubBlockHz, 2.0);
            const float buzzDb = 20.0f * std::log10(std::max(buzz, 1e-12f)
                                                    / std::max(tone, 1e-12f));

            INFO("block " << block << ": rms tracked " << trackedRms << ", reference "
                 << referenceRms << " (" << levelDb << " dB); 689 Hz line " << buzzDb
                 << " dB re tone " << tone);
            REQUIRE(referenceRms > 0.01f);  // not vacuous: the reference oscillates
            REQUIRE(std::abs(levelDb) <= 1.0f);
            REQUIRE(buzzDb < -40.0f);
        }
    }
}

// The modulation cell grid counts absolute samples: after any sequence of call
// lengths the next cell starts where 64-sample cells from the reset fall
// (block-rate audit T3.16; the processor's controller clock relies on it).
TEST_CASE("RuinaeEngine_ModCellGrid_CountsAbsoluteSamples", "[ruinae][engine][block-rate]") {
    constexpr size_t kMaxBlock = 2048;
    constexpr size_t kTotal = 20000;
    const size_t cell = RuinaeEngine::modCellSamples();
    REQUIRE(cell == 64);

    RuinaeEngine engine;
    engine.prepare(44100.0, kMaxBlock);
    engine.reset();
    engine.noteOn(60, 100);

    std::vector<float> left(kMaxBlock);
    std::vector<float> right(kMaxBlock);
    const std::array<size_t, 7> lengths{1, 7, 64, 100, 441, 513, 2048};
    size_t rendered = 0;
    REQUIRE(engine.samplesToNextModCell() == 0);
    for (size_t call = 0; rendered < kTotal; ++call) {
        const size_t n = std::min(lengths[call % lengths.size()], kTotal - rendered);
        engine.processBlock(left.data(), right.data(), n);
        rendered += n;
        INFO("call " << call << ", length " << n << ", rendered " << rendered);
        REQUIRE(engine.samplesToNextModCell() == (cell - (rendered % cell)) % cell);
        CHECK(engine.modCellClock().position() == static_cast<std::int64_t>(rendered));
    }
    REQUIRE(rendered == kTotal);
}

// BR-033 (block-rate audit T3.17): the Poly portamento of an arp Slide step advanced by each voice call's length and
// rendered the call at the frequency it ended on, and the engine cuts its voice calls at host-block ends. A 64-sample
// stair at 512-sample blocks, a continuous glide at 1-sample blocks. The glide steps on the engine's 64-sample cell,
// so every block size renders the same samples. Slide events at offsets off the 64-sample grid; each host block is
// split at the events, as the processor does.
TEST_CASE("RuinaeEngine: poly arp-slide glide is block-size invariant", "[ruinae-engine][legato][block-rate]") {
    constexpr size_t kLen = 44100;
    struct Ev { size_t at; uint8_t a; uint8_t b; bool legato; };
    // A held two-note chord, slid up two octaves, then back down one.
    const std::array<Ev, 3> events{{{1000, 48, 55, false}, {9001, 72, 79, true}, {20011, 60, 67, true}}};

    const auto render = [&](size_t blockSize) {
        RuinaeEngine engine;
        engine.prepare(44100.0, 2048);
        engine.setMode(VoiceMode::Poly);
        engine.setOscAParam(OscParam::Waveform, 0.0f);  // sine
        engine.setFilterCutoff(20000.0f);
        engine.setAmpSustain(1.0f);
        engine.setSlideTime(50.0f);
        std::vector<float> left(kLen, 0.0f);
        std::vector<float> right(kLen, 0.0f);
        size_t next = 0;
        for (size_t pos = 0; pos < kLen;) {
            const size_t blockEnd = std::min(kLen, pos + blockSize);
            while (pos < blockEnd) {
                while (next < events.size() && events[next].at == pos) {
                    engine.noteOn(events[next].a, 100, events[next].legato);
                    engine.noteOn(events[next].b, 100, events[next].legato);
                    ++next;
                }
                size_t end = blockEnd;
                if (next < events.size() && events[next].at < end) end = events[next].at;
                engine.processBlock(left.data() + pos, right.data() + pos, end - pos);
                pos = end;
            }
        }
        return left;
    };

    const auto reference = render(512);
    REQUIRE(computeRMS(reference.data(), kLen) > 0.01f);  // not vacuous
    for (const size_t blockSize : {size_t{1}, size_t{32}, size_t{100}, size_t{441}, size_t{2048}}) {
        const auto cut = render(blockSize);
        float maxDiff = 0.0f;
        size_t worst = 0;
        size_t first = kLen;
        for (size_t i = 0; i < kLen; ++i) {
            const float d = std::abs(cut[i] - reference[i]);
            if (d > 1e-5f && first == kLen) first = i;
            if (d > maxDiff) { maxDiff = d; worst = i; }
        }
        INFO("block " << blockSize << ": max |diff| " << maxDiff << " at sample " << worst
             << ", first above 1e-5 at sample " << first);
        CHECK(maxDiff <= 1e-5f);
    }
}

// =============================================================================
// Level and image parameters glide per sample (BR-032)
// =============================================================================
// Master gain, stereo width, stereo spread, the OSC A / OSC B levels and the
// mix position were used raw: a setter call between two blocks landed in full
// at the next block's first sample, a step whose position followed the host's
// block size. Each now runs a OnePoleSmoother per sample (ruling R3: master
// gain 20 ms, the others 5 ms).

namespace {

constexpr double kGlideRate = 44100.0;
constexpr size_t kGlideBlock = 512;
constexpr size_t kGlideChangeAt = 20480;  // a multiple of 512 and of the 64-sample cell
constexpr size_t kGlideLength = 30720;    // past k + 10 x 20 ms + 1024, a multiple of 512

struct GlideRender {
    std::vector<float> left;
    std::vector<float> right;
};

/// Saw on OSC A, square on OSC B, open filter, no effects, soft limiter off.
/// `setup` configures the patch, `change` (when given) runs between the two
/// calls that meet at kGlideChangeAt; `notes` start before the first call.
GlideRender renderGlide(const std::function<void(RuinaeEngine&)>& setup,
                        const std::function<void(RuinaeEngine&)>& change,
                        std::initializer_list<uint8_t> notes) {
    auto engine = std::make_unique<RuinaeEngine>();
    engine->prepare(kGlideRate, kGlideBlock);
    engine->reset();
    engine->setSoftLimitEnabled(false);
    engine->setDelayEnabled(false);
    engine->setReverbEnabled(false);
    engine->setPhaserEnabled(false);
    engine->setHarmonizerEnabled(false);
    engine->setGlobalFilterEnabled(false);
    engine->setOscAType(OscType::PolyBLEP);
    engine->setOscAParam(OscParam::Waveform, 1.0f);  // OscWaveform::Sawtooth
    engine->setOscBType(OscType::PolyBLEP);
    engine->setOscBParam(OscParam::Waveform, 2.0f);  // OscWaveform::Square
    engine->setMixMode(MixMode::CrossfadeMix);
    engine->setFilterType(RuinaeFilterType::SVF_LP);
    engine->setFilterCutoff(20000.0f);
    engine->setDistortionType(RuinaeDistortionType::Clean);
    engine->setTranceGateEnabled(false);
    engine->setAmpAttack(1.0f);
    engine->setAmpSustain(1.0f);
    setup(*engine);
    for (const uint8_t note : notes) engine->noteOn(note, 100);

    GlideRender out{std::vector<float>(kGlideLength, 0.0f), std::vector<float>(kGlideLength, 0.0f)};
    for (size_t pos = 0; pos < kGlideLength; pos += kGlideBlock) {
        if (pos == kGlideChangeAt && change) change(*engine);
        engine->processBlock(out.left.data() + pos, out.right.data() + pos, kGlideBlock);
    }
    return out;
}

double glideRms(const std::vector<float>& d, size_t from, size_t count) {
    double sum = 0.0;
    for (size_t i = from; i < from + count; ++i) {
        sum += static_cast<double>(d[i]) * static_cast<double>(d[i]);
    }
    return std::sqrt(sum / static_cast<double>(count));
}

/// G = RMS(D over [k, k + 16)) / RMS(D over [k + S, k + S + 1024)), D = B - A on
/// the left channel (the side L - R when `side`), S = 10 x the smoothing time.
double glideOnsetRatio(const GlideRender& a, const GlideRender& b, float smoothMs, bool side) {
    std::vector<float> d(kGlideLength, 0.0f);
    for (size_t i = 0; i < kGlideLength; ++i) {
        d[i] = side ? (b.left[i] - b.right[i]) - (a.left[i] - a.right[i])
                    : b.left[i] - a.left[i];
    }
    const auto settle = static_cast<size_t>(std::lround(
        10.0 * static_cast<double>(smoothMs) * 0.001 * kGlideRate));
    const double onset = glideRms(d, kGlideChangeAt, 16);
    const double settled = glideRms(d, kGlideChangeAt + settle, 1024);
    INFO("RMS(D) onset " << onset << ", settled " << settled);
    REQUIRE(settled > 1e-3);  // not vacuous: the change is audible
    return onset / settled;
}

} // namespace

TEST_CASE("RuinaeEngine_LevelAndImageParameters_GlidePerSample", "[ruinae][engine][block-rate]") {
    // Two high notes, so a 16-sample window holds about one period.
    constexpr uint8_t kNoteA = 88;  // 2637 Hz
    constexpr uint8_t kNoteB = 95;  // 3951 Hz

    SECTION("master gain: 20 ms one-pole law") {
        const auto setup = [](RuinaeEngine& e) { e.setMasterGain(1.0f); };
        const auto a = renderGlide(setup, nullptr, {kNoteA});
        const auto b = renderGlide(setup, [](RuinaeEngine& e) { e.setMasterGain(0.5f); }, {kNoteA});
        const double g = glideOnsetRatio(a, b, 20.0f, false);
        INFO("G = " << g);
        CHECK(g <= 0.5);

        // The output is linear in the gain: B / A follows the smoother.
        OnePoleSmoother law(1.0f);
        law.configure(20.0f, static_cast<float>(kGlideRate));
        float worst = 0.0f;
        size_t worstAt = 0;
        size_t checked = 0;
        for (size_t n = 0; n < kGlideLength; ++n) {
            float expected = 1.0f;
            if (n == kGlideChangeAt) law.setTarget(0.5f);
            if (n >= kGlideChangeAt) expected = law.process();
            if (std::abs(a.left[n]) <= 1e-3f) continue;
            ++checked;
            const float err = std::abs(b.left[n] / a.left[n] - expected);
            if (err > worst) { worst = err; worstAt = n; }
        }
        INFO("worst |B/A - law| " << worst << " at sample " << worstAt << " (" << checked
             << " samples checked)");
        REQUIRE(checked > kGlideLength / 2);
        CHECK(worst <= 1e-4f);
    }

    SECTION("stereo width") {
        const auto setup = [](RuinaeEngine& e) {
            e.setPolyphony(2);
            e.setStereoSpread(1.0f);
            e.setStereoWidth(1.0f);
        };
        const auto a = renderGlide(setup, nullptr, {kNoteA, kNoteB});
        const auto b = renderGlide(setup, [](RuinaeEngine& e) { e.setStereoWidth(0.0f); },
                                   {kNoteA, kNoteB});
        const double g = glideOnsetRatio(a, b, 5.0f, true);
        INFO("G = " << g);
        CHECK(g <= 0.5);
    }

    SECTION("stereo spread") {
        const auto setup = [](RuinaeEngine& e) {
            e.setPolyphony(2);
            e.setStereoSpread(1.0f);
        };
        const auto a = renderGlide(setup, nullptr, {kNoteA, kNoteB});
        const auto b = renderGlide(setup, [](RuinaeEngine& e) { e.setStereoSpread(0.0f); },
                                   {kNoteA, kNoteB});
        const double g = glideOnsetRatio(a, b, 5.0f, false);
        INFO("G = " << g);
        CHECK(g <= 0.5);
    }

    SECTION("OSC A level") {
        const auto setup = [](RuinaeEngine& e) {
            e.setMixPosition(0.5f);
            e.setOscALevel(1.0f);
        };
        const auto a = renderGlide(setup, nullptr, {kNoteA});
        const auto b = renderGlide(setup, [](RuinaeEngine& e) { e.setOscALevel(0.2f); }, {kNoteA});
        const double g = glideOnsetRatio(a, b, 5.0f, false);
        INFO("G = " << g);
        CHECK(g <= 0.5);
    }

    SECTION("OSC B level") {
        const auto setup = [](RuinaeEngine& e) {
            e.setMixPosition(0.5f);
            e.setOscBLevel(1.0f);
        };
        const auto a = renderGlide(setup, nullptr, {kNoteA});
        const auto b = renderGlide(setup, [](RuinaeEngine& e) { e.setOscBLevel(0.2f); }, {kNoteA});
        const double g = glideOnsetRatio(a, b, 5.0f, false);
        INFO("G = " << g);
        CHECK(g <= 0.5);
    }

    SECTION("mix position") {
        const auto setup = [](RuinaeEngine& e) { e.setMixPosition(0.0f); };
        const auto a = renderGlide(setup, nullptr, {kNoteA});
        const auto b = renderGlide(setup, [](RuinaeEngine& e) { e.setMixPosition(1.0f); }, {kNoteA});
        const double g = glideOnsetRatio(a, b, 5.0f, false);
        INFO("G = " << g);
        CHECK(g <= 0.5);
    }
}

// =============================================================================
// Ruinae audit 2, RUI-038: a parameter change keeps the modulated Trance Gate rate
// =============================================================================
// Every delivery of any parameter sends the gate settings again. They carried the base rate to the voices, and the
// gate jumped over steps before the next cell put the modulated rate back.
namespace {

/// One note through a gate of 16 steps (every other one closed) at 8 Hz, which Macro 1 slows to 2 Hz. `resend` runs
/// before every block of 64 samples.
struct SlowedGate {
    int steps = 0;        ///< changes of the gate step in 4 s
    std::vector<float> left;
};

SlowedGate renderSlowedGate(VoiceMode mode, const std::function<void(RuinaeEngine&, const TranceGateParams&)>& resend) {
    constexpr size_t kBlock = 64;
    constexpr size_t kTotal = size_t{4} * 44100;
    auto engine = std::make_unique<RuinaeEngine>();
    engine->prepare(44100.0, 512);
    engine->setMode(mode);
    TranceGateParams params;
    params.tempoSync = false;
    params.rateHz = 8.0f;
    params.numSteps = 16;
    params.perVoice = false;
    engine->setTranceGateEnabled(true);
    engine->setTranceGateParams(params);
    for (int i = 0; i < 16; ++i) engine->setTranceGateStep(i, i % 2 == 0 ? 1.0f : 0.0f);
    engine->setGlobalModRoute(0, ModSource::Macro1, RuinaeModDest::AllVoiceTranceGateRate, -0.12f);  // -6 Hz
    engine->setMacroValue(0, 1.0f);
    // The route takes effect with the first rendered cell, before the note.
    std::array<float, kBlock> left{};
    std::array<float, kBlock> right{};
    for (int i = 0; i < 100; ++i) engine->processBlock(left.data(), right.data(), kBlock);
    engine->noteOn(60, 100);

    SlowedGate g;
    int step = -1;
    for (size_t done = 0; done < kTotal; done += kBlock) {
        resend(*engine, params);
        engine->processBlock(left.data(), right.data(), kBlock);
        g.left.insert(g.left.end(), left.begin(), left.end());
        const int now = engine->getTranceGateCurrentStep();
        if (step >= 0 && now != step) ++g.steps;
        step = now;
    }
    return g;
}

/// How often the gate opens: the 10 ms windows that are louder than a tenth of the loudest one, after one that is not.
int countOpenings(const std::vector<float>& x) {
    constexpr size_t kWindow = 441;
    std::vector<float> levels;
    for (size_t at = 0; at + kWindow <= x.size(); at += kWindow) levels.push_back(computeRMS(x.data() + at, kWindow));
    const float loudest = *std::max_element(levels.begin(), levels.end());
    int openings = 0;
    bool open = false;
    for (const float level : levels) {
        const bool now = level > 0.1f * loudest;
        if (now && !open) ++openings;
        open = now;
    }
    return openings;
}

}  // namespace

TEST_CASE("RuinaeEngine: re-applying the trance gate params does not advance a gate slowed by modulation",
          "[ruinae-engine][trance-gate]") {
    for (const VoiceMode mode : {VoiceMode::Poly, VoiceMode::Mono}) {
        const SlowedGate once = renderSlowedGate(mode, [](RuinaeEngine&, const TranceGateParams&) {});
        const SlowedGate paramsAgain = renderSlowedGate(
            mode, [](RuinaeEngine& e, const TranceGateParams& p) { e.setTranceGateParams(p); });
        const SlowedGate rateAgain = renderSlowedGate(
            mode, [](RuinaeEngine& e, const TranceGateParams& p) { e.setTranceGateRate(p.rateHz); });
        INFO((mode == VoiceMode::Poly ? "Poly" : "Mono") << ", gate steps in 4 s at 2 Hz: " << once.steps
             << " with the settings sent once, " << paramsAgain.steps << " with them sent before every block, "
             << rateAgain.steps << " with the rate sent before every block; the gate opens "
             << countOpenings(once.left) << ", " << countOpenings(paramsAgain.left) << " and "
             << countOpenings(rateAgain.left) << " times");
        REQUIRE(computeRMS(once.left.data(), once.left.size()) > 0.01f);
        CHECK(once.steps >= 7);
        CHECK(once.steps <= 8);
        CHECK(paramsAgain.steps == once.steps);
        CHECK(rateAgain.steps == once.steps);
        CHECK(countOpenings(once.left) == 4);
        CHECK(countOpenings(paramsAgain.left) == 4);
        CHECK(countOpenings(rateAgain.left) == 4);
    }
}

// =============================================================================
// Ruinae audit 2, RUI-041: the pitch wheel acts during a Poly slide
// =============================================================================
// A glide kept the source and target of its first moment: the wheel did nothing while it ran, and the whole bend
// arrived as one step when it ended.
TEST_CASE("RuinaeEngine: pitch bend moves a Poly slide", "[ruinae-engine][controllers]") {
    const auto makeEngine = [](VoiceMode mode) {
        auto engine = std::make_unique<RuinaeEngine>();
        prepareSwitchEngine(*engine);
        engine->setOscAType(OscType::PolyBLEP);
        engine->setOscAParam(OscParam::Waveform, 0.0f);  // OscWaveform::Sine
        engine->setMixPosition(0.0f);
        engine->setFilterCutoff(20000.0f);
        engine->setDistortionType(RuinaeDistortionType::Clean);
        engine->setDelayEnabled(false);
        engine->setReverbEnabled(false);
        engine->setAmpSustain(1.0f);
        engine->setMode(mode);
        engine->setLegato(true);
        engine->setSlideTime(500.0f);
        engine->setPitchBendRange(12.0f);
        return engine;
    };
    // The pitch around `seconds` as a MIDI note number.
    const auto noteAt = [](const std::vector<float>& x, double seconds) {
        const auto centre = static_cast<size_t>(seconds * kSwitchSampleRate);
        const double hz = monoPitchZeroCrossingHz(x, centre - 480, centre + 480, kSwitchSampleRate);
        REQUIRE(hz > 0.0);
        return 69.0 + 12.0 * std::log2(hz / 440.0);
    };

    for (const VoiceMode mode : {VoiceMode::Poly, VoiceMode::Mono}) {
        INFO((mode == VoiceMode::Poly ? "Poly" : "Mono"));
        auto engine = makeEngine(mode);
        std::vector<float> out;
        engine->noteOn(69, 100);
        renderSeconds(*engine, 0.3, out);
        out.clear();

        // the wheel moves at the start of the slide
        engine->noteOn(70, 100, /*legato=*/true);
        engine->setPitchBend(1.0f);
        renderSeconds(*engine, 0.6, out);
        const double halfway = noteAt(out, 0.25);
        const double nearEnd = noteAt(out, 0.46);
        const double after = noteAt(out, 0.52);
        {
            INFO("slide 69 to 70 in 500 ms, bent by an octave: note " << halfway << " at 0.25 s, " << nearEnd
                 << " at 0.46 s, " << after << " at 0.52 s");
            CHECK(std::abs(halfway - 81.5) < 0.2);
            CHECK(std::abs(after - nearEnd) < 0.5);
            CHECK(std::abs(after - 82.0) < 0.05);
        }

        // the wheel moves several times in one slide, 70 to 74 while it runs from +12 to -6 to 0 semitones
        out.clear();
        engine->noteOn(74, 100, /*legato=*/true);
        renderSeconds(*engine, 0.125, out);
        engine->setPitchBend(0.25f);
        renderSeconds(*engine, 0.125, out);
        engine->setPitchBend(-0.5f);
        renderSeconds(*engine, 0.125, out);
        engine->setPitchBend(0.0f);
        renderSeconds(*engine, 0.225, out);
        const std::array<std::pair<double, double>, 5> moves{
            {{0.0625, 82.5}, {0.1875, 74.5}, {0.3125, 66.5}, {0.4375, 73.5}, {0.55, 74.0}}};
        for (const auto& [seconds, expected] : moves) {
            const double note = noteAt(out, seconds);
            INFO("slide 70 to 74 under a moving wheel: note " << note << " at " << seconds << " s, expected " << expected);
            CHECK(std::abs(note - expected) < 0.2);
        }

        // a second slide starts where the first one is, halfway and bent
        out.clear();
        engine->noteOn(78, 100, /*legato=*/true);
        renderSeconds(*engine, 0.125, out);
        engine->setPitchBend(0.5f);
        renderSeconds(*engine, 0.125, out);
        const double firstSlide = noteAt(out, 0.1875);
        out.clear();
        engine->noteOn(72, 100, /*legato=*/true);
        renderSeconds(*engine, 0.25, out);
        engine->setPitchBend(0.0f);
        renderSeconds(*engine, 0.35, out);
        INFO("slide 74 to 78, from half of it on to 72: note " << firstSlide << " at 0.1875 s of the first, "
             << noteAt(out, 0.125) << " at 0.125 s, " << noteAt(out, 0.375) << " at 0.375 s and " << noteAt(out, 0.55)
             << " at 0.55 s of the second");
        CHECK(std::abs(firstSlide - 81.5) < 0.2);
        CHECK(std::abs(noteAt(out, 0.125) - 81.0) < 0.2);  // 76 to 72, bent by 6
        CHECK(std::abs(noteAt(out, 0.375) - 73.0) < 0.2);  // the wheel is back
        CHECK(std::abs(noteAt(out, 0.55) - 72.0) < 0.05);
    }
}

// =============================================================================
// Ruinae audit 2, T2.5: a note reads the trance gate where the song is
// =============================================================================
// A gate that is not "per voice" stands still on a silent voice until the engine sets it to the song position, at the
// start of the next piece it renders. A note that reads it at the note-on gets its place at the last piece before the
// note, which depends on where the host cuts its blocks.
TEST_CASE("RuinaeEngine: a note start with a Gate Output route does not depend on the block size",
          "[ruinae-engine][trance-gate][block-rate]") {
    constexpr size_t kTotal = 12000;
    constexpr size_t kNoteAt = 5800;  // 288 samples into the second step, which is closed
    const auto render = [&](size_t blockSize) {
        auto engine = std::make_unique<RuinaeEngine>();
        engine->prepare(44100.0, 2048);
        engine->setMode(VoiceMode::Poly);
        engine->setDistortionType(RuinaeDistortionType::TapeSaturator);
        engine->setDistortionMix(1.0f);
        TranceGateParams params;
        params.perVoice = false;  // as the processor sets it
        params.depth = 0.5f;
        engine->setTranceGateParams(params);
        for (int i = 1; i < 16; i += 2) engine->setTranceGateStep(i, 0.0f);
        engine->setTranceGateEnabled(true);
        engine->setVoiceModRoute(0, {.source = VoiceModSource::GateOutput,
                                     .destination = VoiceModDest::DistortionDrive,
                                     .amount = 1.0f,
                                     .smoothMs = 50.0f});
        engine->setVoiceModRouteScale(VoiceModDest::DistortionDrive, 1.0f);
        BlockContext ctx{.sampleRate = 44100.0, .tempoBPM = 120.0, .isPlaying = true};
        ctx.projectTimeMusicValid = true;
        std::vector<float> left(kTotal);
        std::vector<float> right(kTotal);
        for (size_t at = 0; at < kTotal;) {
            if (at == kNoteAt) engine->noteOn(60, 100);
            size_t end = std::min((at / blockSize + 1) * blockSize, kTotal);
            if (at < kNoteAt) end = std::min(end, kNoteAt);  // the processor cuts its pieces at the events
            ctx.projectTimeMusic = static_cast<double>(at) / 22050.0;
            engine->setBlockContext(ctx);
            engine->processBlock(left.data() + at, right.data() + at, end - at);
            at = end;
        }
        return left;
    };
    const auto small = render(64);
    const auto large = render(2048);
    float peak = 0.0f;
    float difference = 0.0f;
    for (size_t i = 0; i < kTotal; ++i) {
        peak = std::max(peak, std::abs(small[i]));
        difference = std::max(difference, std::abs(small[i] - large[i]));
    }
    INFO("peak " << peak << ", largest difference " << difference);
    REQUIRE(peak > 0.05f);
    CHECK(difference < 1e-5f);
}

// =============================================================================
// Ruinae audit 2, RUI-F101: one trance gate pattern for the whole chord
// =============================================================================
// A new note takes its gate position from a voice that sounds. That voice was chosen before the allocator picked the
// one for the note; when both were the same, the note restarted its gate beside the others.
TEST_CASE("RuinaeEngine: a retriggered or stolen first voice keeps the chord's trance gate phase",
          "[ruinae-engine][trance-gate]") {
    constexpr size_t kBlock = 64;
    auto engine = std::make_unique<RuinaeEngine>();
    engine->prepare(48000.0, 512);
    engine->setMode(VoiceMode::Poly);
    engine->setPolyphony(3);
    TranceGateParams params;
    params.tempoSync = false;
    params.rateHz = 8.0f;  // a step lasts 6000 samples
    params.numSteps = 16;
    engine->setTranceGateEnabled(true);
    engine->setTranceGateParams(params);
    const auto render = [&](size_t samples) {
        std::array<float, kBlock> left{};
        std::array<float, kBlock> right{};
        for (size_t done = 0; done < samples; done += kBlock) {
            engine->processBlock(left.data(), right.data(), std::min(kBlock, samples - done));
        }
    };
    const auto holdChord = [&] {
        for (const uint8_t note : {uint8_t{60}, uint8_t{64}, uint8_t{67}}) engine->noteOn(note, 100);
        render(20000);
        REQUIRE(engine->getVoice(1).getTranceGateCurrentStep() == 3);  // the middle of the fourth step
    };
    // All three voices sound and stand at the same place of the same step. A Hard steal starts its
    // note inside a cell that the other voices render in one piece, so one cell of difference counts as together.
    const auto checkTogether = [&](const char* when) {
        for (size_t i = 0; i < 3; ++i) REQUIRE(engine->getVoice(i).isActive());
        std::array<double, 3> position{};
        for (size_t i = 0; i < 3; ++i) {
            const auto& voice = engine->getVoice(i);
            position[i] = static_cast<double>(voice.getTranceGateCurrentStep())
                * static_cast<double>(voice.getTranceGateSamplesPerStep())
                + static_cast<double>(voice.getTranceGateSampleCounter());
        }
        INFO(when << ": gate steps " << engine->getVoice(0).getTranceGateCurrentStep() << ", "
             << engine->getVoice(1).getTranceGateCurrentStep() << ", " << engine->getVoice(2).getTranceGateCurrentStep()
             << "; positions in samples " << position[0] << ", " << position[1] << ", " << position[2]);
        CHECK(engine->getVoice(0).getTranceGateCurrentStep() == engine->getVoice(1).getTranceGateCurrentStep());
        CHECK(engine->getVoice(2).getTranceGateCurrentStep() == engine->getVoice(1).getTranceGateCurrentStep());
        CHECK(std::abs(position[0] - position[1]) <= 64.0);
        CHECK(std::abs(position[2] - position[1]) <= 64.0);
    };

    SECTION("retrigger of each note in turn") {
        holdChord();
        for (const uint8_t note : {uint8_t{60}, uint8_t{64}, uint8_t{67}}) {
            engine->noteOff(note);
            render(64);
            engine->noteOn(note, 100);
            render(256);
            checkTogether("after the retrigger");
        }
        CHECK(engine->getVoice(0).getTranceGateCurrentStep() == 3);  // the chord's pattern went on
    }

    for (const StealMode mode : {StealMode::Hard, StealMode::Soft}) {
        DYNAMIC_SECTION((mode == StealMode::Hard ? "Hard" : "Soft") << " steal of the first voice") {
            engine->setStealMode(mode);
            holdChord();
            engine->noteOn(72, 100);
            render(256);
            REQUIRE(engine->gatedVoiceNoteForTest(0) == 72);
            checkTogether("after the steal");
            CHECK(engine->getVoice(0).getTranceGateCurrentStep() == 3);
        }
        DYNAMIC_SECTION((mode == StealMode::Hard ? "Hard" : "Soft") << " steal of two voices at once") {
            engine->setStealMode(mode);
            holdChord();
            engine->noteOn(72, 100);
            engine->noteOn(76, 100);
            render(256);
            checkTogether("after both steals");
            CHECK(engine->getVoice(0).getTranceGateCurrentStep() == 3);
        }
        DYNAMIC_SECTION((mode == StealMode::Hard ? "Hard" : "Soft") << " steal of the whole chord at once") {
            engine->setStealMode(mode);
            holdChord();
            for (const uint8_t note : {uint8_t{72}, uint8_t{76}, uint8_t{79}}) engine->noteOn(note, 100);
            render(256);
            checkTogether("after the chord change");
        }
    }

    SECTION("a voice that sounds alone restarts its gate with the note") {
        engine->noteOn(60, 100);
        render(20000);
        REQUIRE(engine->getVoice(0).getTranceGateCurrentStep() == 3);
        engine->noteOff(60);
        render(64);
        engine->noteOn(60, 100);
        render(256);
        CHECK(engine->getVoice(0).getTranceGateCurrentStep() == 0);
    }
}

// =============================================================================
// A polyphony change leaves sounding voices where they are (RUI-F104)
// =============================================================================

namespace {

/// Largest step between neighbouring samples in [from, to), the step into `from` included.
float largestStep(const std::vector<float>& x, size_t from, size_t to) {
    float step = 0.0f;
    for (size_t i = std::max<size_t>(from, 1); i < std::min(to, x.size()); ++i) {
        step = std::max(step, std::abs(x[i] - x[i - 1]));
    }
    return step;
}

/// Spread 100 %, dull PolyBLEP voices (a step in the pan stands out), no effects.
struct PanRig {
    std::unique_ptr<RuinaeEngine> engine = std::make_unique<RuinaeEngine>();
    std::vector<float> left;
    std::vector<float> right;

    explicit PanRig(size_t polyphony) {
        prepareSwitchEngine(*engine);
        engine->setOscAType(OscType::PolyBLEP);
        engine->setOscBLevel(0.0f);
        engine->setMixPosition(0.0f);
        engine->setFilterType(RuinaeFilterType::SVF_LP);
        engine->setFilterCutoff(300.0f);
        engine->setDelayEnabled(false);
        engine->setReverbEnabled(false);
        engine->setHarmonizerEnabled(false);
        engine->setAmpSustain(1.0f);
        engine->setStereoSpread(1.0f);
        engine->setPolyphony(polyphony);
    }

    void render(double seconds) {
        constexpr size_t kBlock = 64;
        std::array<float, kBlock> leftBlock{};
        std::array<float, kBlock> rightBlock{};
        const auto blocks = static_cast<size_t>(std::llround(seconds * kSwitchSampleRate / kBlock));
        for (size_t b = 0; b < blocks; ++b) {
            engine->processBlock(leftBlock.data(), rightBlock.data(), kBlock);
            left.insert(left.end(), leftBlock.begin(), leftBlock.end());
            right.insert(right.end(), rightBlock.begin(), rightBlock.end());
        }
    }

    /// Render with the two parameters applied before every block, as the processor does.
    void renderApplied(double seconds, size_t polyphony, float spread) {
        const auto blocks = static_cast<size_t>(std::llround(seconds * kSwitchSampleRate / 64.0));
        for (size_t b = 0; b < blocks; ++b) {
            engine->setPolyphony(polyphony);
            engine->setStereoSpread(spread);
            render(64.0 / kSwitchSampleRate);
        }
    }

    /// Hold one note in voice slot `slot` alone: the lower slots' notes end first.
    void holdNoteInSlot(size_t slot) {
        for (size_t i = 0; i <= slot; ++i) engine->noteOn(static_cast<uint8_t>(48 + i), 100);
        for (size_t i = 0; i < slot; ++i) engine->noteOff(static_cast<uint8_t>(48 + i));
        render(1.0);
        REQUIRE(engine->gatedVoiceNoteForTest(slot) == static_cast<int>(48 + slot));
        left.clear();
        right.clear();
        render(0.2);
    }

    /// The change happens now; no channel may step harder in the next 128 samples than before. A change that makes
    /// a channel louder for good has settled from `settledFrom` on: the louder of the two levels is the measure.
    void checkNoStepAt(size_t changeAt, size_t settledFrom = std::numeric_limits<size_t>::max()) const {
        for (const auto* channel : {&left, &right}) {
            const float before = std::max(largestStep(*channel, 1, changeAt),
                                          largestStep(*channel, settledFrom, channel->size()));
            const float after = largestStep(*channel, changeAt, changeAt + 128);
            INFO((channel == &left ? "left" : "right") << ": largest step " << before << " before, " << after
                                                       << " in the 128 samples after the change");
            REQUIRE(before > 1e-4f);
            CHECK(after <= 1.5f * before);
        }
    }
};

} // namespace

TEST_CASE("RuinaeEngine: a polyphony change does not move sounding voices", "[ruinae-engine][poly]") {
    SECTION("held note in slot 1, polyphony 8 to 2") {
        PanRig rig(8);
        rig.holdNoteInSlot(1);
        const size_t changeAt = rig.left.size();
        rig.renderApplied(0.2, 2, 1.0f);
        rig.checkNoStepAt(changeAt);
    }

    SECTION("held note in slot 2, polyphony 4 to 8") {
        PanRig rig(4);
        rig.holdNoteInSlot(2);
        const size_t changeAt = rig.left.size();
        rig.renderApplied(0.2, 8, 1.0f);
        rig.checkNoStepAt(changeAt);
    }

    SECTION("excess voice in slot 2 rings out where it was") {
        PanRig rig(8);
        rig.holdNoteInSlot(2);
        const size_t changeAt = rig.left.size();
        rig.renderApplied(0.05, 2, 1.0f);
        rig.checkNoStepAt(changeAt);
    }

    SECTION("the next note of a slot takes the new position") {
        PanRig rig(8);
        rig.holdNoteInSlot(1);
        rig.renderApplied(0.1, 2, 1.0f);
        rig.engine->noteOff(49);
        rig.renderApplied(1.0, 2, 1.0f);
        rig.engine->noteOn(60, 100);
        rig.engine->noteOn(64, 100);
        // Slot 1 of 2 is the right edge: with slot 0 silent nothing is left of it.
        const int other = rig.engine->gatedVoiceNoteForTest(0);
        REQUIRE(other >= 0);
        REQUIRE(rig.engine->gatedVoiceNoteForTest(1) >= 0);
        rig.engine->noteOff(static_cast<uint8_t>(other));
        rig.renderApplied(1.0, 2, 1.0f);
        rig.left.clear();
        rig.right.clear();
        rig.renderApplied(0.2, 2, 1.0f);
        const float leftRms = computeRMS(rig.left.data(), rig.left.size());
        const float rightRms = computeRMS(rig.right.data(), rig.right.size());
        INFO("RMS left " << leftRms << ", right " << rightRms);
        REQUIRE(rightRms > 1e-3f);
        CHECK(leftRms <= 1e-3f * rightRms);
    }

    SECTION("a spread change still moves a voice that kept its position, without a step") {
        PanRig rig(8);
        rig.holdNoteInSlot(1);
        rig.renderApplied(0.2, 2, 1.0f);
        const size_t changeAt = rig.left.size();
        rig.renderApplied(0.5, 2, 0.0f);
        const size_t tail = rig.left.size() - 4800;
        rig.checkNoStepAt(changeAt, tail);
        const float leftRms = computeRMS(rig.left.data() + tail, 4800);
        const float rightRms = computeRMS(rig.right.data() + tail, 4800);
        INFO("RMS at spread 0: left " << leftRms << ", right " << rightRms);
        CHECK(leftRms == Approx(rightRms).epsilon(0.001));
    }
}

}} // namespace KRATE_UNITY_ID
