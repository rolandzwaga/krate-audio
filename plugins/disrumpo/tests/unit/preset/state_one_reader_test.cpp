// ==============================================================================
// Disrumpo: one reader, one unit per field (specs/state-path-audit Phase 5, T9.1)
// ==============================================================================
// (1) The current state version stores every field in the state struct's own units: the writer converts nothing.
//     Version 13 stored about 20 fields normalized (sweep frequency, the LFO, envelope and modulation-source rates
//     and times), and the norm -> plain -> norm round trip moved them under fast-math (the clang-cl proxy, CP-final).
// (2) Every historical state version reaches the controller the same way whether the controller reads the stream
//     itself (setComponentState) or reads what the processor saves after loading it (setState -> getState): one
//     reader holds every version gate and migration, for both components.
// ==============================================================================

#include "controller/controller.h"
#include "processor/processor.h"
#include "plugin_ids.h"
#include "state/component_state.h"

#include "base/source/fstreamer.h"
#include "public.sdk/source/common/memorystream.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

using Steinberg::IBStreamer;

constexpr int32_t kVersionV13 = 13;

// ------------------------------------------------------------------------------
// (1) Field offsets in a state whose custom curve has 2 points (ComponentState{}'s), in write order.
// ------------------------------------------------------------------------------
struct FieldAt {
    const char* name;
    std::size_t offset;
    float value;  ///< a plain value inside the field's range, exact in float
};

TEST_CASE("Disrumpo state stores every field in the state's own units", "[disrumpo][state][state-paths]") {
    Disrumpo::ComponentState s;
    s.sweepFrequencyHz = 1234.5f;
    s.sweepLfoRateHz = 3.25f;
    s.sweepEnvAttackMs = 12.5f;
    s.sweepEnvReleaseMs = 250.0f;
    s.lfo1.rateHz = 2.5f;
    s.lfo1.phaseDeg = 90.0f;
    s.lfo2.rateHz = 7.75f;
    s.lfo2.phaseDeg = 180.0f;
    s.envFollowerAttackMs = 5.5f;
    s.envFollowerReleaseMs = 120.0f;
    s.randomRateHz = 6.5f;
    s.chaosSpeed = 2.25f;
    s.sampleHoldRateHz = 8.5f;
    s.sampleHoldSlewMs = 40.0f;
    s.pitchFollowerMinHz = 60.0f;
    s.pitchFollowerMaxHz = 1500.0f;
    s.pitchFollowerTrackingMs = 80.0f;
    s.transientAttackMs = 3.5f;
    s.transientDecayMs = 90.0f;
    s.runglerRateHz = 9.5f;
    REQUIRE(s.customCurve.getBreakpointCount() == 2);

    const FieldAt fields[] = {
        {"sweep frequency", 77, s.sweepFrequencyHz},        {"sweep LFO rate", 92, s.sweepLfoRateHz},
        {"sweep env attack", 104, s.sweepEnvAttackMs},      {"sweep env release", 108, s.sweepEnvReleaseMs},
        {"LFO 1 rate", 136, s.lfo1.rateHz},                 {"LFO 1 phase", 141, s.lfo1.phaseDeg},
        {"LFO 2 rate", 149, s.lfo2.rateHz},                 {"LFO 2 phase", 154, s.lfo2.phaseDeg},
        {"env follower attack", 162, s.envFollowerAttackMs}, {"env follower release", 166, s.envFollowerReleaseMs},
        {"random rate", 175, s.randomRateHz},               {"chaos speed", 185, s.chaosSpeed},
        {"S&H rate", 194, s.sampleHoldRateHz},              {"S&H slew", 198, s.sampleHoldSlewMs},
        {"pitch follower min", 202, s.pitchFollowerMinHz},  {"pitch follower max", 206, s.pitchFollowerMaxHz},
        {"pitch follower tracking", 214, s.pitchFollowerTrackingMs},
        {"transient attack", 222, s.transientAttackMs},     {"transient decay", 226, s.transientDecayMs},
        {"Rungler rate", 230, s.runglerRateHz},
    };

    Steinberg::MemoryStream stream;
    REQUIRE(Disrumpo::writeComponentState(s, 0, &stream) == Steinberg::kResultOk);
    const char* bytes = stream.getData();
    int32_t version = 0;
    std::memcpy(&version, bytes, sizeof(version));
    CHECK(version == Disrumpo::kPresetVersion);
    CHECK(version > kVersionV13);
    for (const auto& field : fields) {
        INFO(field.name << " at offset " << field.offset);
        float stored = 0.0f;
        std::memcpy(&stored, bytes + field.offset, sizeof(stored));
        CHECK(stored == field.value);
    }
}

// ------------------------------------------------------------------------------
// (2) Historical streams, written in each version's own layout (the reader's version gates)
// ------------------------------------------------------------------------------

/// A stream of @p version in that version's layout. Values are inside every range, and the normalized ones are
/// multiples of 1/16, exact in float.
std::vector<char> historicalStream(int32_t version) {
    Steinberg::MemoryStream stream;
    IBStreamer w(&stream, kLittleEndian);
    w.writeInt32(version);
    w.writeFloat(0.625f);  // input gain
    w.writeFloat(0.375f);  // output gain
    w.writeFloat(0.75f);   // mix
    if (version >= 2) {
        w.writeInt32(3);
        const int bands = version <= 7 ? 8 : 4;
        for (int b = 0; b < bands; ++b) {
            w.writeFloat(-6.0f + static_cast<float>(b) * 3.0f);  // gain dB
            w.writeFloat(-0.5f + static_cast<float>(b) * 0.25f);  // pan
            w.writeInt8(static_cast<Steinberg::int8>(b == 1 ? 1 : 0));
            w.writeInt8(static_cast<Steinberg::int8>(b == 2 ? 1 : 0));
            w.writeInt8(static_cast<Steinberg::int8>(b == 0 ? 1 : 0));
        }
        const int crossovers = version <= 7 ? 7 : 3;
        for (int c = 0; c < crossovers; ++c) w.writeFloat(250.0f + static_cast<float>(c) * 1000.0f);
    }
    if (version >= 4) {
        w.writeInt8(1);          // sweep on
        w.writeFloat(0.5625f);   // sweep frequency (normalized up to v13)
        w.writeFloat(0.3125f);   // width
        w.writeFloat(0.4375f);   // intensity
        w.writeInt8(1);          // falloff
        w.writeInt8(1);          // morph link
        w.writeInt8(1);          // sweep LFO on
        w.writeFloat(0.625f);    // sweep LFO rate (normalized up to v13)
        w.writeInt8(2);          // waveform
        w.writeFloat(0.6875f);   // depth
        w.writeInt8(1);          // sync
        w.writeInt8(4);          // note index (the old encoding up to v9)
        w.writeInt8(1);          // sweep env on
        w.writeFloat(0.25f);     // attack (normalized up to v13)
        w.writeFloat(0.375f);    // release (normalized up to v13)
        w.writeFloat(0.8125f);   // sensitivity
        w.writeInt32(3);         // custom curve: 3 points
        w.writeFloat(0.0f);  w.writeFloat(0.125f);
        w.writeFloat(0.375f); w.writeFloat(0.75f);
        w.writeFloat(1.0f);  w.writeFloat(0.875f);
    }
    if (version >= 5) {
        for (int l = 0; l < 2; ++l) {
            w.writeFloat(0.5f + static_cast<float>(l) * 0.125f);  // rate (normalized up to v13)
            w.writeInt8(static_cast<Steinberg::int8>(1 + l));     // shape
            w.writeFloat(0.25f * static_cast<float>(l + 1));      // phase (normalized up to v13)
            w.writeInt8(static_cast<Steinberg::int8>(l));         // sync
            w.writeInt8(static_cast<Steinberg::int8>(5 + l));     // note index
            w.writeInt8(static_cast<Steinberg::int8>(1 - l));     // unipolar
            w.writeInt8(static_cast<Steinberg::int8>(l));         // retrigger
        }
        w.writeFloat(0.1875f);  // env follower attack (normalized up to v13)
        w.writeFloat(0.5625f);  // release
        w.writeFloat(0.4375f);  // sensitivity
        w.writeInt8(2);         // source
        w.writeFloat(0.3125f);  // random rate
        w.writeFloat(0.25f);    // smoothness
        w.writeInt8(1);         // sync
        w.writeInt8(2);         // chaos model
        w.writeFloat(0.375f);   // speed
        w.writeFloat(0.5f);     // coupling
        w.writeInt8(1);         // S&H source
        w.writeFloat(0.4375f);  // rate
        w.writeFloat(0.125f);   // slew
        w.writeFloat(0.0625f);  // pitch follower min
        w.writeFloat(0.3125f);  // max
        w.writeFloat(0.6875f);  // confidence
        w.writeFloat(0.25f);    // tracking
        w.writeFloat(0.5625f);  // transient sensitivity
        w.writeFloat(0.1875f);  // attack
        w.writeFloat(0.4375f);  // decay
        if (version >= 11) {
            w.writeFloat(0.1875f);  // Rungler rate
            w.writeFloat(0.625f);   // depth
            w.writeInt8(10);        // bits
            w.writeInt8(1);         // loop
        }
        for (int m = 0; m < 4; ++m) {
            w.writeFloat(0.125f * static_cast<float>(m + 1));
            w.writeFloat(0.0625f * static_cast<float>(m));
            w.writeFloat(1.0f - 0.0625f * static_cast<float>(m));
            w.writeInt8(static_cast<Steinberg::int8>(m % 4));
        }
        for (int r = 0; r < 32; ++r) {
            const bool used = r < 3;
            w.writeInt8(static_cast<Steinberg::int8>(used ? (r == 2 ? 11 : 3 + r) : 0));  // source (renumbered after v8)
            // a global destination, then two band destinations (6 per band up to v11)
            w.writeInt32(used ? (r == 0 ? 2 : static_cast<int32_t>(Disrumpo::ModDest::kBandBase) + 7 + r) : 0);
            w.writeFloat(used ? 0.5f - 0.25f * static_cast<float>(r) : 0.0f);
            w.writeInt8(static_cast<Steinberg::int8>(used ? r % 4 : 0));
        }
    }
    if (version >= 6) {
        const int bands = version <= 7 ? 8 : 4;
        for (int b = 0; b < bands; ++b) {
            w.writeFloat(0.25f + 0.125f * static_cast<float>(b % 4));  // morph X
            w.writeFloat(0.75f - 0.125f * static_cast<float>(b % 4));  // morph Y
            w.writeInt8(static_cast<Steinberg::int8>(b % 3));          // mode
            w.writeInt8(static_cast<Steinberg::int8>(2 + (b % 3)));    // active nodes
            w.writeFloat(25.0f * static_cast<float>(b % 4));            // smoothing ms
            if (version >= 13) {
                w.writeInt8(static_cast<Steinberg::int8>(b % 2));
                w.writeInt8(static_cast<Steinberg::int8>((b + 1) % 2));
            }
            for (int n = 0; n < 4; ++n) {
                w.writeInt8(static_cast<Steinberg::int8>((b * 4 + n) % 26));  // type
                w.writeFloat(2.0f + static_cast<float>(n));                   // drive
                w.writeFloat(0.75f);                                          // mix
                w.writeFloat(2150.0f);                                        // tone Hz
                w.writeFloat(0.25f);                                          // bias
                w.writeFloat(3.0f);                                           // folds
                w.writeFloat(8.0f);                                           // bit depth
                if (version >= 9) {
                    for (int sl = 0; sl < 10; ++sl) w.writeFloat(0.0625f * static_cast<float>((sl + n) % 16));
                    for (int t = 0; t < 26; ++t) {
                        for (int sl = 0; sl < 10; ++sl) {
                            w.writeFloat(t == (b * 4 + n) % 26 ? 0.0625f * static_cast<float>((sl + n) % 16) : 0.5f);
                        }
                    }
                }
            }
        }
    }
    return {stream.getData(), stream.getData() + stream.getSize()};
}

/// Every registered parameter's normalized value, in registration order.
std::vector<std::pair<Steinberg::Vst::ParamID, double>> parameterValues(Disrumpo::Controller& c) {
    std::vector<std::pair<Steinberg::Vst::ParamID, double>> out;
    const Steinberg::int32 count = c.getParameterCount();
    for (Steinberg::int32 i = 0; i < count; ++i) {
        Steinberg::Vst::ParameterInfo info{};
        REQUIRE(c.getParameterInfo(i, info) == Steinberg::kResultOk);
        out.emplace_back(info.id, c.getParamNormalized(info.id));
    }
    return out;
}

std::vector<std::pair<Steinberg::Vst::ParamID, double>> controllerLoad(const std::vector<char>& bytes) {
    auto controller = std::make_unique<Disrumpo::Controller>();
    REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);
    std::vector<char> in(bytes);
    Steinberg::MemoryStream stream(in.data(), static_cast<Steinberg::TSize>(in.size()));
    REQUIRE(controller->setComponentState(&stream) == Steinberg::kResultOk);
    auto values = parameterValues(*controller);
    controller->terminate();
    return values;
}

/// What readComponentState reads from @p bytes over a fresh processor's state (the controller's seed), written
/// back with the one writer: the state as bytes, the 12-byte instance-ID trailer cut.
std::vector<char> readState(const std::vector<char>& bytes) {
    auto s = std::make_unique<Disrumpo::ComponentState>();
    Disrumpo::ComponentStateTrailer trailer;
    std::vector<char> in(bytes);
    Steinberg::MemoryStream stream(in.data(), static_cast<Steinberg::TSize>(in.size()));
    REQUIRE(Disrumpo::readComponentState(&stream, *s, trailer) != Disrumpo::ComponentStateRead::Refused);
    Steinberg::MemoryStream out;
    REQUIRE(Disrumpo::writeComponentState(*s, 0, &out) == Steinberg::kResultOk);
    REQUIRE(out.getSize() > 12);
    return {out.getData(), out.getData() + out.getSize() - 12};
}

std::vector<char> processorResave(const std::vector<char>& bytes) {
    auto processor = std::make_unique<Disrumpo::Processor>();
    REQUIRE(processor->initialize(nullptr) == Steinberg::kResultOk);
    std::vector<char> in(bytes);
    Steinberg::MemoryStream load(in.data(), static_cast<Steinberg::TSize>(in.size()));
    REQUIRE(processor->setState(&load) == Steinberg::kResultOk);
    Steinberg::MemoryStream saved;
    REQUIRE(processor->getState(&saved) == Steinberg::kResultOk);
    processor->terminate();
    return {saved.getData(), saved.getData() + saved.getSize()};
}

}  // namespace

TEST_CASE("Disrumpo every state version reaches the controller as the processor reads it",
          "[disrumpo][state][state-paths]") {
    // Versions 1..13 in their own layouts, and the current version as the processor writes it.
    for (int32_t version = 1; version <= Disrumpo::kPresetVersion; ++version) {
        DYNAMIC_SECTION("version " << version) {
            const std::vector<char> stream =
                version <= kVersionV13 ? historicalStream(version) : processorResave(historicalStream(kVersionV13));
            const std::vector<char> resaved = processorResave(stream);

            // The state the controller reads from the stream is the state the processor holds after loading it.
            const auto direct = readState(stream);
            const auto viaProcessor = readState(resaved);
            REQUIRE(direct.size() == viaProcessor.size());
            std::size_t firstDiff = direct.size();
            for (std::size_t i = 0; i < direct.size(); ++i) {
                if (direct[i] != viaProcessor[i]) {
                    firstDiff = i;
                    break;
                }
            }
            INFO("state bytes first differ at offset " << firstDiff);
            CHECK(direct == viaProcessor);

            // And the parameters agree, for every version whose stream carries every section (v11+: the Rungler
            // too). An older stream leaves a section's parameters as they were, as the processor keeps its live
            // values for it, so a fresh controller's registered defaults stand there.
            if (version >= 11) {
                const auto directParams = controllerLoad(stream);
                const auto resavedParams = controllerLoad(resaved);
                REQUIRE(directParams.size() == resavedParams.size());
                int differing = 0;
                std::string first;
                for (std::size_t i = 0; i < directParams.size(); ++i) {
                    if (directParams[i] != resavedParams[i] && differing++ < 8) {
                        first += "\n  param " + std::to_string(directParams[i].first) + ": controller read " +
                                 std::to_string(directParams[i].second) + ", processor's re-save " +
                                 std::to_string(resavedParams[i].second);
                    }
                }
                INFO(differing << " parameter(s) differ" << first);
                CHECK(differing == 0);
            }
        }
    }
}

TEST_CASE("Disrumpo a stream without a sweep section leaves the same Sweep Width on both paths",
          "[disrumpo][state][state-paths]") {
    // v1-v3 carry no sweep section: the controller keeps its registered default, the processor its fresh value, and
    // its re-save writes that value. Both are one constant (Sweep Width 1.5 octaves, 2/7 normalized).
    const auto widthId = Disrumpo::makeSweepParamId(Disrumpo::SweepParamType::kSweepWidth);
    const auto widthOf = [widthId](const std::vector<std::pair<Steinberg::Vst::ParamID, double>>& values) {
        const auto it = std::find_if(values.begin(), values.end(), [widthId](const auto& v) { return v.first == widthId; });
        REQUIRE(it != values.end());
        return it->second;
    };
    for (int32_t version = 1; version <= 3; ++version) {
        DYNAMIC_SECTION("version " << version) {
            const std::vector<char> stream = historicalStream(version);
            CHECK(widthOf(controllerLoad(stream)) == widthOf(controllerLoad(processorResave(stream))));
        }
    }
}

}} // namespace KRATE_UNITY_ID
