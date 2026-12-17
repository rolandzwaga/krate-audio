// ==============================================================================
// Disrumpo: the reader's normalized -> plain conversions, one copy (state-path audit T4, route C)
// ==============================================================================
// Processor setState converted the sweep envelope times and the LFO note index inline. They now live in
// state_codec.h, setState calls them, and the factory preset generator uses the same functions to fill a
// ComponentState from its stream-unit definitions. These cases pin the functions to the expressions they replaced,
// at float-exact points.

#include "dsp/sweep_envelope.h"
#include "plugin_ids.h"
#include "state_codec.h"

#include <krate/dsp/core/note_value.h>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <cstdint>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

TEST_CASE("Disrumpo sweep envelope times convert as setState read them", "[disrumpo][state]") {
    constexpr std::array<float, 5> kNorm = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f};
    for (const float n : kNorm) {
        INFO("normalized " << n);
        CHECK(Disrumpo::kSweepEnvAttackMsRange.toPlain(n) ==
              Disrumpo::kMinSweepEnvAttackMs + n * (Disrumpo::kMaxSweepEnvAttackMs - Disrumpo::kMinSweepEnvAttackMs));
        CHECK(Disrumpo::kSweepEnvReleaseMsRange.toPlain(n) ==
              Disrumpo::kMinSweepEnvReleaseMs + n * (Disrumpo::kMaxSweepEnvReleaseMs - Disrumpo::kMinSweepEnvReleaseMs));
    }
}

TEST_CASE("Disrumpo gain range converts as the processor and the old preset trims did", "[disrumpo][state]") {
    // The processor's gain stage: -24 dB + normalized * 48 dB.
    constexpr std::array<float, 5> kNorm = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f};
    for (const float n : kNorm) {
        INFO("normalized " << n);
        CHECK(Disrumpo::kGainDbRange.toPlain(n) == -24.0f + n * 48.0f);
    }
    // The factory presets' level trims: (dB + 24) / 48, within an ulp: fast-math may turn the test's own division
    // into a multiplication (the regenerated presets prove the generator's bytes).
    constexpr std::array<float, 6> kDb = {-2.1f, 0.0f, 4.7f, 6.9f, 9.7f, 10.0f};
    for (const float db : kDb) {
        INFO("trim " << db << " dB");
        const float expected = (db + 24.0f) / 48.0f;
        CHECK(std::abs(Disrumpo::kGainDbRange.toNorm(db) - expected) <=
              std::abs(std::nextafter(expected, 2.0f) - expected));
    }
}

TEST_CASE("Disrumpo LFO note index converts as setState read it", "[disrumpo][state]") {
    // Version 9 and older: the old 15-entry encoding, out-of-range bytes clamped.
    for (int raw = -2; raw < 20; ++raw) {
        INFO("v9 stored " << raw);
        const auto stored = static_cast<std::int8_t>(raw);
        const int clamped = std::clamp(static_cast<int>(static_cast<unsigned char>(stored)), 0, 14);
        const auto expected = Krate::DSP::getNoteValueFromDropdown(Disrumpo::kOldNoteIdxToNewDropdown[clamped]);
        const auto got = Disrumpo::noteFromStreamIndex(stored, 9);
        CHECK(got.note == expected.note);
        CHECK(got.modifier == expected.modifier);
    }
    // Version 10 on: the shared dropdown index, clamped to the list.
    for (int raw = -2; raw < 30; ++raw) {
        INFO("v10 stored " << raw);
        const auto stored = static_cast<std::int8_t>(raw);
        const int clamped = std::clamp(static_cast<int>(static_cast<unsigned char>(stored)), 0, Disrumpo::kNoteValueCount - 1);
        const auto expected = Krate::DSP::getNoteValueFromDropdown(clamped);
        const auto got = Disrumpo::noteFromStreamIndex(stored, 10);
        CHECK(got.note == expected.note);
        CHECK(got.modifier == expected.modifier);
    }
}

}} // namespace KRATE_UNITY_ID
