// ==============================================================================
// Sound-slot routes (fix plan T6.1: MB-092, MB-146, MB-164)
// ==============================================================================
// A pad field travels through five routes: the kit codec (toPadSnapshot /
// applyPadSnapshot), the pad-preset codec (applyPadPresetSnapshot), the audio-
// thread parameter write (VoicePool::setPadConfigField) and the controller
// codec (buildPadSnapshotFromParams / applyPadSnapshotToParams). The
// characterization case checks every slot through every route against an
// oracle typed from the index comment of PadSnapshot::sound (state_codec.h),
// not from the code under test.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "controller/controller.h"
#include "controller/controller_state_codec.h"
#include "dsp/pad_config.h"
#include "dsp/pad_field_table.h"
#include "state/state_codec.h"
#include "voice_pool/voice_pool.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <array>
#include <cstddef>
#include <tuple>
#include <utility>
#include <vector>

using Membrum::PadConfig;
namespace State = Membrum::State;
namespace CS = Membrum::ControllerState;

namespace {

using FieldRef = float& (*)(PadConfig&);

/// One oracle row: a sound slot, its per-pad parameter offset (-1: none) and
/// the PadConfig field it holds. Typed from the PadSnapshot::sound index
/// comment in state_codec.h.
struct SlotOracle
{
    int slot;
    int offset;
    FieldRef field;
};

// Slots 28 and 29 (the choke / bus float64 mirrors of uint8 fields) are
// checked on their own below.
const std::array<SlotOracle, 61> kSlotOracle{{
    {0,  2,  [](PadConfig& c) -> float& { return c.material; }},
    {1,  3,  [](PadConfig& c) -> float& { return c.size; }},
    {2,  4,  [](PadConfig& c) -> float& { return c.decay; }},
    {3,  5,  [](PadConfig& c) -> float& { return c.strikePosition; }},
    {4,  6,  [](PadConfig& c) -> float& { return c.level; }},
    {5,  7,  [](PadConfig& c) -> float& { return c.tsFilterType; }},
    {6,  8,  [](PadConfig& c) -> float& { return c.tsFilterCutoff; }},
    {7,  9,  [](PadConfig& c) -> float& { return c.tsFilterResonance; }},
    {8,  10, [](PadConfig& c) -> float& { return c.tsFilterEnvAmount; }},
    {9,  11, [](PadConfig& c) -> float& { return c.tsDriveAmount; }},
    {10, 12, [](PadConfig& c) -> float& { return c.tsFoldAmount; }},
    {11, 13, [](PadConfig& c) -> float& { return c.tsPitchEnvStart; }},
    {12, 14, [](PadConfig& c) -> float& { return c.tsPitchEnvEnd; }},
    {13, 15, [](PadConfig& c) -> float& { return c.tsPitchEnvTime; }},
    {14, 16, [](PadConfig& c) -> float& { return c.tsPitchEnvCurve; }},
    {15, 17, [](PadConfig& c) -> float& { return c.tsFilterEnvAttack; }},
    {16, 18, [](PadConfig& c) -> float& { return c.tsFilterEnvDecay; }},
    {17, 19, [](PadConfig& c) -> float& { return c.tsFilterEnvSustain; }},
    {18, 20, [](PadConfig& c) -> float& { return c.tsFilterEnvRelease; }},
    {19, 21, [](PadConfig& c) -> float& { return c.modeStretch; }},
    {20, 22, [](PadConfig& c) -> float& { return c.decaySkew; }},
    {21, 23, [](PadConfig& c) -> float& { return c.modeInjectAmount; }},
    {22, 24, [](PadConfig& c) -> float& { return c.nonlinearCoupling; }},
    {23, 25, [](PadConfig& c) -> float& { return c.morphEnabled; }},
    {24, 26, [](PadConfig& c) -> float& { return c.morphStart; }},
    {25, 27, [](PadConfig& c) -> float& { return c.morphEnd; }},
    {26, 28, [](PadConfig& c) -> float& { return c.morphDuration; }},
    {27, 29, [](PadConfig& c) -> float& { return c.morphCurve; }},
    {30, 32, [](PadConfig& c) -> float& { return c.fmRatio; }},
    {31, 33, [](PadConfig& c) -> float& { return c.feedbackAmount; }},
    {32, 34, [](PadConfig& c) -> float& { return c.noiseBurstDuration; }},
    {33, 35, [](PadConfig& c) -> float& { return c.frictionPressure; }},
    {34, 42, [](PadConfig& c) -> float& { return c.noiseLayerMix; }},
    {35, 43, [](PadConfig& c) -> float& { return c.noiseLayerCutoff; }},
    {36, 44, [](PadConfig& c) -> float& { return c.noiseLayerResonance; }},
    {37, 45, [](PadConfig& c) -> float& { return c.noiseLayerDecay; }},
    {38, 46, [](PadConfig& c) -> float& { return c.noiseLayerColor; }},
    {39, 47, [](PadConfig& c) -> float& { return c.clickLayerMix; }},
    {40, 48, [](PadConfig& c) -> float& { return c.clickLayerContactMs; }},
    {41, 49, [](PadConfig& c) -> float& { return c.clickLayerBrightness; }},
    {42, 50, [](PadConfig& c) -> float& { return c.bodyDampingB1; }},
    {43, 51, [](PadConfig& c) -> float& { return c.bodyDampingB3; }},
    {44, 52, [](PadConfig& c) -> float& { return c.airLoading; }},
    {45, 53, [](PadConfig& c) -> float& { return c.modeScatter; }},
    {46, 54, [](PadConfig& c) -> float& { return c.couplingStrength; }},
    {47, 55, [](PadConfig& c) -> float& { return c.secondaryEnabled; }},
    {48, 56, [](PadConfig& c) -> float& { return c.secondarySize; }},
    {49, 57, [](PadConfig& c) -> float& { return c.secondaryMaterial; }},
    {50, 58, [](PadConfig& c) -> float& { return c.tensionModAmt; }},
    {51, 59, [](PadConfig& c) -> float& { return c.enabled; }},
    {52, 60, [](PadConfig& c) -> float& { return c.tsPitchEnvKneeEnabled; }},
    {53, 61, [](PadConfig& c) -> float& { return c.tsPitchEnvMidPitch; }},
    {54, 62, [](PadConfig& c) -> float& { return c.tsPitchEnvMidFraction; }},
    {55, 63, [](PadConfig& c) -> float& { return c.tsPitchEnvCurve2; }},
    {56, 64, [](PadConfig& c) -> float& { return c.pan; }},
    {57, -1, [](PadConfig& c) -> float& { return c.noiseLayerGain; }},
    {58, 65, [](PadConfig& c) -> float& { return c.wireCoupling; }},
    {59, 66, [](PadConfig& c) -> float& { return c.kettle; }},
    {60, 67, [](PadConfig& c) -> float& { return c.bodyTrim; }},
    {61, 68, [](PadConfig& c) -> float& { return c.noiseCloud; }},
    {62, 69, [](PadConfig& c) -> float& { return c.headCoupling; }},
}};

/// The pad fields outside PadSnapshot::sound: couplingAmount (offset 36) and
/// the five macros (offsets 37-41, PadSnapshot::macros[0..4]).
struct KitFieldOracle
{
    int offset;
    int macroIndex;  ///< -1: couplingAmount
    FieldRef field;
};

const std::array<KitFieldOracle, 6> kKitFieldOracle{{
    {36, -1, [](PadConfig& c) -> float& { return c.couplingAmount; }},
    {37, 0,  [](PadConfig& c) -> float& { return c.macroTightness; }},
    {38, 1,  [](PadConfig& c) -> float& { return c.macroBrightness; }},
    {39, 2,  [](PadConfig& c) -> float& { return c.macroBodySize; }},
    {40, 3,  [](PadConfig& c) -> float& { return c.macroPunch; }},
    {41, 4,  [](PadConfig& c) -> float& { return c.macroComplexity; }},
}};

/// FR-061: the sound slots a pad preset carries but never applies (typed from
/// the comments in state_codec.cpp applyPadPresetSnapshot and
/// controller_state_codec.cpp applyPadPresetSnapshotToParams).
[[nodiscard]] bool padPresetSkipsSlot(int slot)
{
    return slot == 28 || slot == 29 || slot == 51 || slot == 56;
}

constexpr int kRoutePad = 3;
/// A value no oracle row writes (each row writes (k + 1) / 64).
constexpr float kPrior = 1.0f / 128.0f;

[[nodiscard]] float& fieldOf(PadConfig& cfg, FieldRef ref) { return ref(cfg); }

[[nodiscard]] Steinberg::Vst::ParamID padId(int offset)
{
    return static_cast<Steinberg::Vst::ParamID>(Membrum::padParamId(kRoutePad, offset));
}

/// Every (id, value) applyPadSnapshotToParams / applyPadPresetSnapshotToParams
/// writes.
struct Capture
{
    std::vector<std::pair<Steinberg::Vst::ParamID, double>> writes;

    [[nodiscard]] CS::ParamSetter setter()
    {
        return [this](Steinberg::Vst::ParamID id, double v) { writes.emplace_back(id, v); };
    }

    [[nodiscard]] int count(Steinberg::Vst::ParamID id) const
    {
        int n = 0;
        for (const auto& w : writes)
            if (w.first == id)
                ++n;
        return n;
    }

    [[nodiscard]] double value(Steinberg::Vst::ParamID id) const
    {
        for (const auto& w : writes)
            if (w.first == id)
                return w.second;
        return -100.0;
    }
};

} // namespace

TEST_CASE("Sound slot table: every slot round-trips through every route", "[state_codec][slot_map]")
{
    Membrum::VoicePool pool;
    pool.prepare(48000.0, 256);

    Membrum::Controller ctrl;
    REQUIRE(ctrl.initialize(nullptr) == Steinberg::kResultOk);

    // The oracle covers every sound slot exactly once.
    std::array<int, std::tuple_size_v<decltype(State::PadSnapshot::sound)>> slotSeen{};
    for (const auto& row : kSlotOracle)
        ++slotSeen[static_cast<std::size_t>(row.slot)];
    slotSeen[28] += 1;
    slotSeen[29] += 1;
    for (std::size_t s = 0; s < slotSeen.size(); ++s)
    {
        INFO("slot " << s);
        CHECK(slotSeen[s] == 1);
    }

    for (std::size_t k = 0; k < kSlotOracle.size(); ++k)
    {
        const auto& row = kSlotOracle[k];
        const auto slot = static_cast<std::size_t>(row.slot);
        const float v = static_cast<float>(k + 1) / 64.0f;
        INFO("slot " << row.slot << ", offset " << row.offset << ", v " << v);

        // Route 1: toPadSnapshot.
        {
            PadConfig cfg;
            fieldOf(cfg, row.field) = v;
            CHECK(State::toPadSnapshot(cfg).sound[slot] == static_cast<double>(v));
        }
        // Route 2: applyPadSnapshot onto a pad holding another value.
        {
            State::PadSnapshot snap = State::toPadSnapshot(PadConfig{});
            snap.sound[slot] = static_cast<double>(v);
            PadConfig cfg;
            fieldOf(cfg, row.field) = kPrior;
            State::applyPadSnapshot(snap, cfg);
            CHECK(fieldOf(cfg, row.field) == v);
        }
        // Route 3: applyPadPresetSnapshot (FR-061 rows keep the prior value).
        {
            State::PadPresetSnapshot preset = State::toPadPresetSnapshot(PadConfig{});
            preset.sound[slot] = static_cast<double>(v);
            PadConfig cfg;
            fieldOf(cfg, row.field) = kPrior;
            State::applyPadPresetSnapshot(preset, cfg);
            CHECK(fieldOf(cfg, row.field) == (padPresetSkipsSlot(row.slot) ? kPrior : v));
        }
        if (row.offset < 0)
            continue;  // no parameter: routes 4 and 5 do not apply
        // Route 4: the audio-thread parameter write.
        {
            pool.setPadConfigField(kRoutePad, row.offset, v);
            PadConfig cfg = pool.padConfig(kRoutePad);
            CHECK(fieldOf(cfg, row.field) == v);
        }
        // Route 5: the controller codec, both directions.
        {
            REQUIRE(ctrl.setParamNormalized(padId(row.offset), static_cast<double>(v)) ==
                    Steinberg::kResultOk);
            const auto built = CS::buildPadSnapshotFromParams(ctrl, kRoutePad, CS::PadParamlessFields{});
            CHECK(built.sound[slot] - static_cast<double>(v) <= 1e-12);
            CHECK(static_cast<double>(v) - built.sound[slot] <= 1e-12);

            State::PadSnapshot snap = State::toPadSnapshot(PadConfig{});
            snap.sound[slot] = static_cast<double>(v);
            Capture cap;
            CS::applyPadSnapshotToParams(kRoutePad, snap, cap.setter());
            CHECK(cap.count(padId(row.offset)) == 1);
            CHECK(cap.value(padId(row.offset)) == static_cast<double>(v));

            State::PadPresetSnapshot preset = State::toPadPresetSnapshot(PadConfig{});
            preset.sound[slot] = static_cast<double>(v);
            Capture presetCap;
            CS::applyPadPresetSnapshotToParams(kRoutePad, preset, presetCap.setter());
            if (padPresetSkipsSlot(row.slot))
            {
                CHECK(presetCap.count(padId(row.offset)) == 0);
            }
            else
            {
                CHECK(presetCap.count(padId(row.offset)) == 1);
                CHECK(presetCap.value(padId(row.offset)) == static_cast<double>(v));
            }
        }
    }

    SECTION("couplingAmount and the macros: every route; a pad preset carries none")
    {
        for (std::size_t j = 0; j < kKitFieldOracle.size(); ++j)
        {
            const auto& row = kKitFieldOracle[j];
            const float v = static_cast<float>(j + 1) / 16.0f;
            INFO("offset " << row.offset << ", v " << v);
            const auto kitValue = [&row](State::PadSnapshot& s) -> double& {
                return row.macroIndex < 0 ? s.couplingAmount
                                          : s.macros[static_cast<std::size_t>(row.macroIndex)];
            };

            PadConfig cfg;
            fieldOf(cfg, row.field) = v;
            State::PadSnapshot snap = State::toPadSnapshot(cfg);
            CHECK(kitValue(snap) == static_cast<double>(v));

            PadConfig other;
            fieldOf(other, row.field) = kPrior;
            State::applyPadSnapshot(snap, other);
            CHECK(fieldOf(other, row.field) == v);

            PadConfig presetTarget;
            fieldOf(presetTarget, row.field) = kPrior;
            State::applyPadPresetSnapshot(State::toPadPresetSnapshot(cfg), presetTarget);
            CHECK(fieldOf(presetTarget, row.field) == kPrior);

            pool.setPadConfigField(kRoutePad, row.offset, v);
            PadConfig pooled = pool.padConfig(kRoutePad);
            CHECK(fieldOf(pooled, row.field) == v);

            REQUIRE(ctrl.setParamNormalized(padId(row.offset), static_cast<double>(v)) ==
                    Steinberg::kResultOk);
            auto built = CS::buildPadSnapshotFromParams(ctrl, kRoutePad, CS::PadParamlessFields{});
            CHECK(kitValue(built) - static_cast<double>(v) <= 1e-12);
            CHECK(static_cast<double>(v) - kitValue(built) <= 1e-12);

            Capture cap;
            CS::applyPadSnapshotToParams(kRoutePad, snap, cap.setter());
            CHECK(cap.count(padId(row.offset)) == 1);
            CHECK(cap.value(padId(row.offset)) == static_cast<double>(v));

            Capture presetCap;
            CS::applyPadPresetSnapshotToParams(kRoutePad, State::toPadPresetSnapshot(cfg),
                                               presetCap.setter());
            CHECK(presetCap.count(padId(row.offset)) == 0);
        }
    }

    SECTION("choke group and output bus: uint8 authoritative, rounded parameter writes")
    {
        PadConfig cfg;
        cfg.chokeGroup = 5;
        cfg.outputBus = 11;
        State::PadSnapshot snap = State::toPadSnapshot(cfg);
        CHECK(snap.sound[28] == 5.0);
        CHECK(snap.sound[29] == 11.0);
        CHECK(snap.chokeGroup == 5);
        CHECK(snap.outputBus == 11);

        // On load the uint8 fields win over the float64 mirrors.
        snap.sound[28] = 2.0;
        snap.sound[29] = 3.0;
        PadConfig loaded;
        State::applyPadSnapshot(snap, loaded);
        CHECK(loaded.chokeGroup == 5);
        CHECK(loaded.outputBus == 11);
        // Out of range uint8 values load as 0.
        snap.chokeGroup = 9;
        snap.outputBus = 16;
        State::applyPadSnapshot(snap, loaded);
        CHECK(loaded.chokeGroup == 0);
        CHECK(loaded.outputBus == 0);

        // A pad preset never applies routing (FR-061).
        PadConfig presetTarget;
        presetTarget.chokeGroup = 2;
        presetTarget.outputBus = 4;
        State::applyPadPresetSnapshot(State::toPadPresetSnapshot(cfg), presetTarget);
        CHECK(presetTarget.chokeGroup == 2);
        CHECK(presetTarget.outputBus == 4);

        // Parameter writes round v x 8 / v x 15.
        pool.setPadConfigField(kRoutePad, Membrum::kPadChokeGroup, 5.0f / 8.0f);
        pool.setPadConfigField(kRoutePad, Membrum::kPadOutputBus, 11.0f / 15.0f);
        CHECK(pool.padConfig(kRoutePad).chokeGroup == 5);
        CHECK(pool.padConfig(kRoutePad).outputBus == 11);

        REQUIRE(ctrl.setParamNormalized(padId(Membrum::kPadChokeGroup), 5.0 / 8.0) ==
                Steinberg::kResultOk);
        REQUIRE(ctrl.setParamNormalized(padId(Membrum::kPadOutputBus), 11.0 / 15.0) ==
                Steinberg::kResultOk);
        const auto built = CS::buildPadSnapshotFromParams(ctrl, kRoutePad, CS::PadParamlessFields{});
        CHECK(built.chokeGroup == 5);
        CHECK(built.outputBus == 11);
        CHECK(built.sound[28] - 5.0 <= 1e-12);
        CHECK(5.0 - built.sound[28] <= 1e-12);
        CHECK(built.sound[29] - 11.0 <= 1e-12);
        CHECK(11.0 - built.sound[29] <= 1e-12);

        snap = State::toPadSnapshot(cfg);
        Capture cap;
        CS::applyPadSnapshotToParams(kRoutePad, snap, cap.setter());
        CHECK(cap.value(padId(Membrum::kPadChokeGroup)) == 5.0 / 8.0);
        CHECK(cap.value(padId(Membrum::kPadOutputBus)) == 11.0 / 15.0);

        Capture presetCap;
        CS::applyPadPresetSnapshotToParams(kRoutePad, State::toPadPresetSnapshot(cfg),
                                           presetCap.setter());
        CHECK(presetCap.count(padId(Membrum::kPadChokeGroup)) == 0);
        CHECK(presetCap.count(padId(Membrum::kPadOutputBus)) == 0);
    }

    SECTION("noiseLayerGain (slot 57, no parameter) keeps 6.2 through routes 1-3; the controller takes it from its mirror")
    {
        PadConfig cfg;
        cfg.noiseLayerGain = 6.2f;
        const State::PadSnapshot snap = State::toPadSnapshot(cfg);
        CHECK(snap.sound[57] == static_cast<double>(6.2f));
        PadConfig loaded;
        State::applyPadSnapshot(snap, loaded);
        CHECK(loaded.noiseLayerGain == 6.2f);
        PadConfig presetLoaded;
        State::applyPadPresetSnapshot(State::toPadPresetSnapshot(cfg), presetLoaded);
        CHECK(presetLoaded.noiseLayerGain == 6.2f);

        CS::PadParamlessFields paramless;
        paramless.noiseLayerGain = 6.25;
        CHECK(CS::buildPadSnapshotFromParams(ctrl, kRoutePad, paramless).sound[57] == 6.25);
        CHECK(CS::paramlessFieldsFromSnapshot(snap.sound).noiseLayerGain == static_cast<double>(6.2f));
    }

    SECTION("applyPadSnapshot clamps every slot by its rule: [0, 1], and [0.1, 16] for noiseLayerGain")
    {
        for (const auto& row : kSlotOracle)
        {
            INFO("slot " << row.slot);
            const auto slot = static_cast<std::size_t>(row.slot);
            const bool gainRow = row.slot == 57;
            for (const double raw : {5.0, -1.0})
            {
                State::PadSnapshot snap = State::toPadSnapshot(PadConfig{});
                snap.sound[slot] = raw;
                PadConfig cfg;
                State::applyPadSnapshot(snap, cfg);
                const float want = raw > 0.0 ? (gainRow ? 5.0f : 1.0f) : (gainRow ? 0.1f : 0.0f);
                CHECK(fieldOf(cfg, row.field) == want);
            }
        }
    }

    ctrl.terminate();
}

TEST_CASE("Sound slot table: every slot and pad offset appears exactly once", "[state_codec][slot_map]")
{
    using Membrum::kPadFields;
    using Membrum::PadFieldStorage;

    CHECK(Membrum::kSoundSlotCount == std::tuple_size_v<decltype(State::PadSnapshot::sound)>);
    CHECK(Membrum::kSoundSlotCount == std::tuple_size_v<decltype(State::PadPresetSnapshot::sound)>);

    // Every sound slot has exactly one row.
    for (int slot = 0; slot < static_cast<int>(Membrum::kSoundSlotCount); ++slot)
    {
        INFO("slot " << slot);
        int rows = 0;
        for (const auto& f : kPadFields)
            if (f.soundSlot == slot)
                ++rows;
        CHECK(rows == 1);
        const auto* row = Membrum::padFieldForSlot(slot);
        REQUIRE(row != nullptr);
        CHECK(row->soundSlot == slot);
    }

    // Every pad offset after the two selectors has exactly one row.
    for (int offset = Membrum::kPadMaterial; offset < Membrum::kPadActiveParamCountV16; ++offset)
    {
        INFO("offset " << offset);
        int rows = 0;
        for (const auto& f : kPadFields)
            if (f.padOffset == offset)
                ++rows;
        CHECK(rows == 1);
        const auto* row = Membrum::padFieldForOffset(offset);
        REQUIRE(row != nullptr);
        CHECK(row->padOffset == offset);
    }
    // The selectors, the reserved range and nonsense have no row.
    for (const int offset : {-1, int{Membrum::kPadExciterType}, int{Membrum::kPadBodyModel},
                             int{Membrum::kPadActiveParamCountV16}, Membrum::kPadParamStride})
    {
        INFO("offset " << offset);
        CHECK(Membrum::padFieldForOffset(offset) == nullptr);
    }
    CHECK(Membrum::padFieldForSlot(-1) == nullptr);
    CHECK(Membrum::padFieldForSlot(static_cast<int>(Membrum::kSoundSlotCount)) == nullptr);

    // The oracle above agrees with the table row for row.
    for (const auto& oracle : kSlotOracle)
    {
        INFO("slot " << oracle.slot);
        const auto* row = Membrum::padFieldForSlot(oracle.slot);
        REQUIRE(row != nullptr);
        CHECK(row->padOffset == oracle.offset);
        CHECK(row->storage == PadFieldStorage::Sound);
        REQUIRE(row->member != nullptr);
        PadConfig cfg;
        CHECK(&(cfg.*(row->member)) == &fieldOf(cfg, oracle.field));
    }
    CHECK(Membrum::padFieldForSlot(28)->storage == PadFieldStorage::ChokeMirror);
    CHECK(Membrum::padFieldForSlot(28)->padOffset == Membrum::kPadChokeGroup);
    CHECK(Membrum::padFieldForSlot(29)->storage == PadFieldStorage::BusMirror);
    CHECK(Membrum::padFieldForSlot(29)->padOffset == Membrum::kPadOutputBus);
    for (const auto& oracle : kKitFieldOracle)
    {
        INFO("offset " << oracle.offset);
        const auto* row = Membrum::padFieldForOffset(oracle.offset);
        REQUIRE(row != nullptr);
        CHECK(row->soundSlot == -1);
        CHECK(row->storage == (oracle.macroIndex < 0 ? PadFieldStorage::CouplingAmount
                                                     : PadFieldStorage::Macro));
        CHECK(row->macroIndex == oracle.macroIndex);
        REQUIRE(row->member != nullptr);
        PadConfig cfg;
        CHECK(&(cfg.*(row->member)) == &fieldOf(cfg, oracle.field));
    }

    // Every row with float storage names its member.
    for (const auto& f : kPadFields)
    {
        INFO("slot " << f.soundSlot << ", offset " << f.padOffset);
        const bool floatStorage = f.storage == PadFieldStorage::Sound ||
                                  f.storage == PadFieldStorage::CouplingAmount ||
                                  f.storage == PadFieldStorage::Macro;
        CHECK((f.member != nullptr) == floatStorage);
    }

    // FR-061: a pad preset skips exactly the routing mirrors (slots 28, 29),
    // the enabled flag (51), pan (56), couplingAmount and the five macros
    // (state_codec.cpp applyPadPresetSnapshot; controller_state_codec.cpp
    // applyPadPresetSnapshotToParams: "FR-061 exemptions: kPadCouplingAmount,
    // kPadMacro*, kPadEnabled and kPadPan are NOT written").
    for (const auto& f : kPadFields)
    {
        INFO("slot " << f.soundSlot << ", offset " << f.padOffset);
        const bool expected = f.soundSlot == 28 || f.soundSlot == 29 || f.soundSlot == 51 ||
                              f.soundSlot == 56 || f.padOffset == 36 ||
                              (f.padOffset >= 37 && f.padOffset <= 41);
        CHECK(f.padPresetSkips == expected);
    }
}
