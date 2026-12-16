// ==============================================================================
// Layer 2: Processor Tests - MonoHandler ConstantTime glide length (block-rate audit T5.28, BR-247)
// ==============================================================================
// ConstantTime (the default glide law) lasts exactly the displayed Portamento
// time at every sample rate: llround(T x fs / 1000) samples, within 1 sample,
// linear in semitones (ruling R10 (a), specs/block-rate-audit/tasks/T5.28.md).
// Before T5.28 the law ran on a float LinearRamp holding the MIDI note number:
// 60 -> 61 over 1000 ms at 192 kHz took 262144 samples (+36.5 %), and 28 -> 29
// over 10000 ms at 176.4 / 192 kHz never ended.
// Tolerance-based (no bit-exact claim), so the TU builds with fast-math.
// ==============================================================================

#include <krate/dsp/processors/mono_handler.h>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <cstdint>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

using Krate::DSP::MonoHandler;

constexpr std::array<double, 6> kRates = {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};

/// Pitch in semitones (MIDI note number) of a frequency.
double pitchOfHz(float hz) {
    return 69.0 + 12.0 * std::log2(static_cast<double>(hz) / 440.0);
}

/// Snap to `start` (first note), release it, then noteOn(start + delta) with
/// PortaMode::Always (the default): a ConstantTime glide starts.
void startGlide(MonoHandler& m, double sampleRate, float timeMs, int start, int delta) {
    m.prepare(sampleRate);
    m.setPortamentoTime(timeMs);
    (void)m.noteOn(start, 100);
    (void)m.processPortamento();
    (void)m.noteOff(start);
    (void)m.noteOn(start + delta, 100);
}

/// True if an up-glide has landed on `targetNote`: a copy switched to Quantized
/// joins the note grid at floor(pitch) (FR-024), which is the target note only
/// once the pitch equals it. The float output alone cannot tell: in the last
/// few samples of a slow glide the pitch is within half a float ulp of the
/// target note, so the output already reads the target frequency. Compared by
/// pitch, never bitwise: under fast-math two call sites of the same frequency
/// conversion may round apart.
bool hasLanded(const MonoHandler& m, int targetNote) {
    MonoHandler probe = m;
    probe.setGlideMode(Krate::DSP::GlideMode::Quantized);
    return std::abs(pitchOfHz(probe.processPortamento()) - static_cast<double>(targetNote)) < 0.5;
}

/// processPortamento() calls until the glide has landed on `targetNote`
/// (1-based), 0 if it has not after `cap` calls (a stalled glide).
std::uint64_t samplesToLand(MonoHandler& m, int targetNote, std::uint64_t cap) {
    for (std::uint64_t n = 1; n <= cap; ++n) {
        const double pitch = pitchOfHz(m.processPortamento());
        if (std::abs(pitch - static_cast<double>(targetNote)) < 1e-3 && hasLanded(m, targetNote)) return n;
    }
    return 0;
}

}  // namespace

TEST_CASE("MonoHandler_ConstantTimeGlideLastsItsDisplayedTime", "[processors][mono-glide][block-rate]") {
    struct Glide {
        int start;
        int delta;
    };
    constexpr std::array<Glide, 3> kGlides = {Glide{28, 1}, Glide{60, 1}, Glide{60, 12}};
    constexpr std::array<float, 4> kTimesMs = {100.0f, 1000.0f, 5000.0f, 10000.0f};

    for (const double fs : kRates) {
        for (const float timeMs : kTimesMs) {
            for (const Glide g : kGlides) {
                const double exactLen = static_cast<double>(timeMs) * fs / 1000.0;
                const auto expected = static_cast<std::uint64_t>(std::llround(exactLen));
                INFO("fs " << fs << ", T " << timeMs << " ms, " << g.start << " -> " << g.start + g.delta
                           << ", expected " << expected << " samples");

                // Midpoint: linear in semitones.
                {
                    MonoHandler m;
                    startGlide(m, fs, timeMs, g.start, g.delta);
                    const auto mid = static_cast<std::uint64_t>(std::llround(exactLen / 2.0));
                    float out = 0.0f;
                    for (std::uint64_t n = 0; n < mid; ++n) out = m.processPortamento();
                    const double midPitch = pitchOfHz(out);
                    const double expectedMid = static_cast<double>(g.start) + static_cast<double>(g.delta) / 2.0;
                    INFO("pitch at sample " << mid << ": " << midPitch << ", expected " << expectedMid);
                    CHECK(std::abs(midPitch - expectedMid) <= 1e-4);
                }

                // Length.
                MonoHandler m;
                startGlide(m, fs, timeMs, g.start, g.delta);
                const std::uint64_t landed = samplesToLand(m, g.start + g.delta, 3 * expected);
                INFO("landed after " << landed << " samples (0 = stalled past 3x the expected count)");
                REQUIRE(landed > 0);
                CHECK(std::abs(static_cast<double>(landed) - static_cast<double>(expected)) <= 1.0);
            }
        }
    }
}

TEST_CASE("MonoHandler_ConstantTimeRetimeAndPrepareKeepPosition", "[processors][mono-glide][block-rate]") {
    constexpr int kStart = 60;
    constexpr int kDelta = 1;
    constexpr float kTimeMs = 1000.0f;

    SECTION("setPortamentoTime mid-glide: the remainder runs over the full new T") {
        for (const double fs : kRates) {
            for (const float t2 : {300.0f, 5000.0f}) {
                MonoHandler m;
                startGlide(m, fs, kTimeMs, kStart, kDelta);
                const auto third = static_cast<std::uint64_t>(std::llround(static_cast<double>(kTimeMs) * fs / 3000.0));
                float before = 0.0f;
                for (std::uint64_t n = 0; n < third; ++n) before = m.processPortamento();

                m.setPortamentoTime(t2);
                const auto expected = static_cast<std::uint64_t>(std::llround(static_cast<double>(t2) * fs / 1000.0));
                const float first = m.processPortamento();
                INFO("fs " << fs << ", T " << kTimeMs << " -> " << t2 << " ms at sample " << third
                           << ", expected remainder " << expected);
                // Continues from the current pitch: one step of the new glide at most.
                CHECK(std::abs(pitchOfHz(first) - pitchOfHz(before)) <= 1e-3);
                const std::uint64_t rest = samplesToLand(m, kStart + kDelta, 3 * expected);
                INFO("remainder " << rest + 1 << " samples");
                REQUIRE(rest > 0);
                CHECK(std::abs(static_cast<double>(rest + 1) - static_cast<double>(expected)) <= 1.0);
            }
        }
    }

    SECTION("prepare mid-glide: the remainder runs over T at the new rate") {
        for (const double fs : kRates) {
            for (const double fs2 : {44100.0, 192000.0}) {
                if (fs2 == fs) continue;
                MonoHandler m;
                startGlide(m, fs, kTimeMs, kStart, kDelta);
                const auto third = static_cast<std::uint64_t>(std::llround(static_cast<double>(kTimeMs) * fs / 3000.0));
                float before = 0.0f;
                for (std::uint64_t n = 0; n < third; ++n) before = m.processPortamento();

                m.prepare(fs2);
                const auto expected =
                    static_cast<std::uint64_t>(std::llround(static_cast<double>(kTimeMs) * fs2 / 1000.0));
                const float first = m.processPortamento();
                INFO("fs " << fs << " -> " << fs2 << " at sample " << third << ", expected remainder " << expected);
                CHECK(std::abs(pitchOfHz(first) - pitchOfHz(before)) <= 1e-3);
                const std::uint64_t rest = samplesToLand(m, kStart + kDelta, 3 * expected);
                INFO("remainder " << rest + 1 << " samples");
                REQUIRE(rest > 0);
                CHECK(std::abs(static_cast<double>(rest + 1) - static_cast<double>(expected)) <= 1.0);
            }
        }
    }
}

}} // namespace KRATE_UNITY_ID
