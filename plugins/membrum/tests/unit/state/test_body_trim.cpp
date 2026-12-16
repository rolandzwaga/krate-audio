// ==============================================================================
// Per-pad Body Trim: the make-up path for the strike ceiling, and old states
// keep their body level (Membrum audit T4.36, MB-284)
// ==============================================================================
// T4.25 (MB-218, user ruling 2026-11-25 / 2026-11-26) made the strike
// normalisation a reference and a ceiling: a note's body gain is its
// per-configuration gain times the body's level factor
// min(kStrikeCeiling, reference / gain of the reference strike). That made 147
// factory pads 3 dB or more quieter, and the per-pad Level (capped at 1.0)
// cannot give it back. Body Trim (dB, default 0, -30..+30) scales the body
// path after the ceiling: the body bank's output gain, so the shell and every
// stage after the body follow it as they followed the old level.
//
// A state saved before the ceiling (blob versions 1, 2, 5 and 6) loads with
// the trim that reproduces each pad's old body level: -20 log10(level factor
// of the pad's configuration, macros applied), clamped to the range, measured
// by the processor at the HOST's sample rate (user ruling 2026-11-26): in
// setState once setupProcessing has given the rate, else at the next
// setupProcessing, and never again after a rate change. The processor sends
// the trims to the controller ("BodyTrimMigrated"), which shows them and
// computes none itself. The old level is rendered here by switching the level
// factor off (DrumVoice::setStrikeLevelFactorBypassForTest), so the reference
// does not come from the code under test.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "controller/controller.h"
#include "preset/preset_manager.h"
#include "dsp/drum_voice.h"
#include "dsp/macro_offsets.h"
#include "dsp/pad_config.h"
#include "dsp/pad_config_apply.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "state/state_codec.h"
#include "unit/state/vstpreset_chunk.h"
#include "voice_pool/strike_norm_table.h"

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/utility/stringconvert.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <random>
#include <string>
#include <tuple>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using namespace Steinberg::Vst;
using Membrum::PadConfig;
using Membrum::State::KitSnapshot;
using Membrum::State::PadPresetSnapshot;

namespace {

constexpr int    kBlock       = 256;
constexpr double kMigrationSR = 48000.0;
constexpr double kBarDb       = 0.5;   // plan T4.36 acceptance

double toDb(double x)
{
    return 20.0 * std::log10(std::max(1.0e-12, x));
}

/// The body-only peak of `cfg` (noise layer and click layer at 0) struck at
/// velocity 1, over 300 ms at `sampleRate`. `oldLevel`: the level before the
/// strike ceiling (T4.25's level factor off, trim 0 dB).
///
/// Fix plan T4.39: the strike-norm gains come from the processor's path
/// (StrikeNormTable::measure): at a rate other than 48 kHz with the 48 kHz
/// reference levels (StrikeNormTable::measureReferenceLevels), which is what
/// every voice of the processor plays. A voice left to measure itself at the
/// host rate plays its host-rate per-configuration gain and level factor,
/// which no processor voice plays any more (the factor they differ by is the
/// rate dependence T4.39 removed, up to 0.7 dB at 44.1 kHz).
double bodyPeak(const PadConfig& cfg, double sampleRate, bool oldLevel)
{
    PadConfig c = cfg;
    c.noiseLayerMix = 0.0f;
    c.clickLayerMix = 0.0f;
    if (oldLevel)
        c.bodyTrim = Membrum::kBodyTrimNeutralNorm;

    // `cfg` is the played config (macros applied); measure() applies the
    // macros itself, so it gets the same config with neutral macros (the
    // voice config reads no macro field).
    PadConfig m = c;
    m.macroTightness  = 0.5f;
    m.macroBrightness = 0.5f;
    m.macroBodySize   = 0.5f;
    m.macroPunch      = 0.5f;
    m.macroComplexity = 0.5f;

    auto probe = std::make_unique<Membrum::DrumVoice>();
    probe->prepare(sampleRate, 0u);
    probe->setStrikeLevelFactorBypassForTest(oldLevel);
    Membrum::StrikeNormTable::ReferenceLevels reference{};
    const bool referenced = sampleRate != Membrum::DrumVoice::kLevelReferenceRate;
    if (referenced)
    {
        auto refProbe = std::make_unique<Membrum::DrumVoice>();
        refProbe->prepare(Membrum::DrumVoice::kLevelReferenceRate, 0u);
        reference = Membrum::StrikeNormTable::measureReferenceLevels(*refProbe, m, 0u);
    }
    const Membrum::StrikeNormGains gains =
        Membrum::StrikeNormTable::measure(*probe, m, 1.0f, 0u, true, referenced ? &reference : nullptr);

    auto voice = std::make_unique<Membrum::DrumVoice>();
    voice->prepare(sampleRate, 0u);
    Membrum::applyPadConfigToVoice(*voice, c);
    voice->setSuppliedStrikeNormGains(gains);
    voice->noteOn(1.0f);

    // The strike: the first 50 ms. The level factor Body Trim cancels is applied at the strike.
    // A longer window let a pad's later build-up decide the peak: Experimental FX Kit pad 28
    // (Mode Inject held with no note-off, Nonlinear Coupling 0.85) decays to 0.07 by 90 ms and
    // builds back to 0.41 by 0.3 s, and that build-up diverges between floating-point modes (the
    // same config peaked 0.9 dB apart on MSVC and the clang-cl -ffast-math proxy; 1.0 dB red on
    // macOS) while its strike matched to 0.02 dB.
    const int total = static_cast<int>(0.05 * sampleRate);
    std::vector<float> out(kBlock);
    float peak = 0.0f;
    for (int pos = 0; pos < total; pos += kBlock)
    {
        const int n = std::min(kBlock, total - pos);
        voice->processBlock(out.data(), n);
        for (int i = 0; i < n; ++i)
            peak = std::max(peak, std::abs(out[static_cast<std::size_t>(i)]));
    }
    return static_cast<double>(peak);
}

std::vector<std::uint8_t> streamBytes(IBStream& stream)
{
    int64 size = 0;
    stream.seek(0, IBStream::kIBSeekEnd, &size);
    stream.seek(0, IBStream::kIBSeekSet, nullptr);
    std::vector<std::uint8_t> out(static_cast<std::size_t>(size));
    int32 got = 0;
    if (size > 0)
        stream.read(out.data(), static_cast<int32>(size), &got);
    stream.seek(0, IBStream::kIBSeekSet, nullptr);
    return out;
}

IPtr<MemoryStream> streamOf(const std::vector<std::uint8_t>& bytes)
{
    auto s = owned(new MemoryStream());
    int32 written = 0;
    s->write(const_cast<std::uint8_t*>(bytes.data()), static_cast<int32>(bytes.size()),
             &written);
    s->seek(0, IBStream::kIBSeekSet, nullptr);
    return s;
}

void setVersion(std::vector<std::uint8_t>& bytes, std::int32_t version)
{
    // Little-endian int32 at offset 0 (state_codec.h layout).
    for (std::size_t i = 0; i < 4; ++i)
        bytes[i] = static_cast<std::uint8_t>((static_cast<std::uint32_t>(version) >> (8U * i)) & 0xFFU);
}

constexpr std::size_t kSlots = std::tuple_size_v<decltype(Membrum::State::PadSnapshot::sound)>;
constexpr std::size_t kBodyTrimSlot = 60;
/// Sound slots of the version-6 layout: slots 0-59 (fix plan T4.36 appended
/// Body Trim, slot 60, T4.11 Noise Cloud, slot 61, and T4.20 Head Coupling,
/// slot 62, after them).
constexpr std::size_t kV6Slots = 60;

/// The kit blob `kit` as the version-6 layout wrote it (the layout before the
/// strike ceiling): the current blob, version 6, each pad without the sound
/// slots after slot 59 (Body Trim, Noise Cloud, Head Coupling). Version 6 is the current
/// layout minus those slots.
std::vector<std::uint8_t> asVersion6KitBlob(const KitSnapshot& kit)
{
    MemoryStream current;
    REQUIRE(Membrum::State::writeKitBlob(&current, kit) == kResultOk);
    const auto in = streamBytes(current);
    std::vector<std::uint8_t> out;
    out.insert(out.end(), in.begin(), in.begin() + 12);
    std::size_t pos = 12;
    for (int p = 0; p < Membrum::kNumPads; ++p)
    {
        const std::size_t keep = 8 + kV6Slots * 8;  // exciter, body, slots 0-59
        out.insert(out.end(), in.begin() + static_cast<std::ptrdiff_t>(pos),
                   in.begin() + static_cast<std::ptrdiff_t>(pos + keep));
        pos += keep + (kSlots - kV6Slots) * 8;  // skip slots 60 and up
        out.insert(out.end(), in.begin() + static_cast<std::ptrdiff_t>(pos),
                   in.begin() + static_cast<std::ptrdiff_t>(pos + 2));  // choke, bus
        pos += 2;
    }
    out.insert(out.end(), in.begin() + static_cast<std::ptrdiff_t>(pos), in.end());
    setVersion(out, 6);
    return out;
}

KitSnapshot readKit(const std::vector<std::uint8_t>& bytes)
{
    auto s = streamOf(bytes);
    KitSnapshot kit;
    REQUIRE(Membrum::State::readComponentState(s, kit) == kResultOk);
    return kit;
}

std::filesystem::path kitRoot()
{
    return std::filesystem::path(MEMBRUM_RESOURCES_DIR) / "presets" / "Kit Presets";
}

std::filesystem::path goldenDir()
{
    return std::filesystem::path(MEMBRUM_RESOURCES_DIR) / ".." / "tests" / "golden";
}

struct LevelCheck
{
    int pads = 0;
    int silent = 0;
    int trimmedUp3 = 0;
    double worstDb = 0.0;
};

/// Every pad of `kit` (as loaded, macros applied) plays its old body level
/// within kBarDb at `sampleRate`.
LevelCheck checkKitKeepsOldBodyLevel(const KitSnapshot& kit, double sampleRate,
                                     const std::string& what)
{
    LevelCheck r;
    for (int p = 0; p < Membrum::kNumPads; ++p)
    {
        PadConfig stored;
        Membrum::State::applyPadSnapshot(kit.pads[static_cast<std::size_t>(p)], stored);
        const PadConfig played = Membrum::applyMacroOffsets(stored);
        const double oldPk = bodyPeak(played, sampleRate, true);
        if (oldPk < 1.0e-5)
        {
            ++r.silent;  // Level 0: nothing to compare
            continue;
        }
        const double newPk = bodyPeak(played, sampleRate, false);
        const double diff = toDb(newPk) - toDb(oldPk);
        ++r.pads;
        if (Membrum::bodyTrimDbFromNorm(stored.bodyTrim) >= 3.0f)
            ++r.trimmedUp3;
        r.worstDb = std::max(r.worstDb, std::abs(diff));
        if (std::abs(diff) > kBarDb)
        {
            UNSCOPED_INFO(what << " pad " << p << ": old " << toDb(oldPk) << " dBFS, loaded "
                               << toDb(newPk) << " dBFS (trim "
                               << Membrum::bodyTrimDbFromNorm(stored.bodyTrim) << " dB)");
        }
        CHECK(std::abs(diff) <= kBarDb);
    }
    return r;
}

void setupAt(Membrum::Processor& proc, double sampleRate)
{
    ProcessSetup setup{};
    setup.processMode = kRealtime;
    setup.symbolicSampleSize = kSample32;
    setup.maxSamplesPerBlock = kBlock;
    setup.sampleRate = sampleRate;
    REQUIRE(proc.setupProcessing(setup) == kResultOk);
}

KitSnapshot processorKit(Membrum::Processor& proc)
{
    MemoryStream saved;
    REQUIRE(proc.getState(&saved) == kResultOk);
    const auto bytes = streamBytes(saved);
    REQUIRE(bytes[0] == static_cast<std::uint8_t>(Membrum::kCurrentStateVersion));
    return readKit(bytes);
}

/// `bytes` loaded by a Processor running at `sampleRate` (setupProcessing
/// before setState, as a host that loads a project into a running plugin
/// does); the kit its getState then saves.
KitSnapshot loadThroughProcessor(const std::vector<std::uint8_t>& bytes, double sampleRate)
{
    Membrum::Processor proc;
    REQUIRE(proc.initialize(nullptr) == kResultOk);
    setupAt(proc, sampleRate);
    REQUIRE(proc.setState(streamOf(bytes)) == kResultOk);
    const KitSnapshot kit = processorKit(proc);
    REQUIRE(proc.terminate() == kResultOk);
    return kit;
}

constexpr std::array<double, 3> kHostRates{44100.0, 48000.0, 96000.0};

/// Each factory kit of `category`, saved in the version-6 layout (before the
/// ceiling), loads with every pad within kBarDb of its old body level at
/// 44.1, 48 and 96 kHz (user ruling 2026-11-26).
void checkFactoryCategory(const char* category)
{
    const auto dir = kitRoot() / category;
    REQUIRE(std::filesystem::exists(dir));
    std::vector<std::filesystem::path> files;
    for (const auto& e : std::filesystem::directory_iterator(dir))
        if (e.is_regular_file() && e.path().extension() == ".vstpreset")
            files.push_back(e.path());
    std::sort(files.begin(), files.end());
    REQUIRE(files.size() == 5U);

    for (const auto& file : files)
    {
        const std::string name = file.stem().string();
        CAPTURE(name);
        auto chunk = Membrum::TestHelpers::componentChunkFromFile(file);
        REQUIRE(chunk != nullptr);
        KitSnapshot shipped;
        REQUIRE(Membrum::State::readComponentState(chunk, shipped) == kResultOk);

        const auto v6 = asVersion6KitBlob(shipped);
        for (const double rate : kHostRates)
        {
            CAPTURE(rate);
            const KitSnapshot loaded = loadThroughProcessor(v6, rate);
            const LevelCheck r = checkKitKeepsOldBodyLevel(loaded, rate, name);
            WARN(name << " at " << rate << " Hz: " << r.pads << " pads compared (" << r.silent
                      << " silent), " << r.trimmedUp3 << " trimmed by +3 dB or more, worst |old - loaded| "
                      << r.worstDb << " dB");
            CHECK(r.pads > 0);
        }
    }
}

/// A Controller and a Processor connected as a host wires them, so the
/// processor's "BodyTrimMigrated" reaches the controller.
struct ConnectedPair
{
    HostApplication host;
    Membrum::Processor proc;
    Membrum::Controller ctrl;

    ConnectedPair()
    {
        REQUIRE(proc.initialize(&host) == kResultOk);
        REQUIRE(ctrl.initialize(&host) == kResultOk);
        ctrl.connect(static_cast<IConnectionPoint*>(static_cast<AudioEffect*>(&proc)));
        proc.connect(static_cast<IConnectionPoint*>(static_cast<EditControllerEx1*>(&ctrl)));
    }

    ~ConnectedPair()
    {
        proc.disconnect(static_cast<IConnectionPoint*>(static_cast<EditControllerEx1*>(&ctrl)));
        ctrl.disconnect(static_cast<IConnectionPoint*>(static_cast<AudioEffect*>(&proc)));
        ctrl.terminate();
        proc.terminate();
    }

    ConnectedPair(const ConnectedPair&) = delete;
    ConnectedPair& operator=(const ConnectedPair&) = delete;
    ConnectedPair(ConnectedPair&&) = delete;
    ConnectedPair& operator=(ConnectedPair&&) = delete;

    double shownTrim(int pad)
    {
        return ctrl.getParamNormalized(
            static_cast<ParamID>(Membrum::padParamId(pad, Membrum::kPadBodyTrim)));
    }

    /// Every pad's shown trim equals the processor's; returns how many differ
    /// from 0 dB.
    int checkControllerShowsProcessorTrims()
    {
        const KitSnapshot fromProcessor = processorKit(proc);
        int moved = 0;
        for (int p = 0; p < Membrum::kNumPads; ++p)
        {
            CAPTURE(p);
            const double want = fromProcessor.pads[static_cast<std::size_t>(p)].sound[kBodyTrimSlot];
            if (static_cast<float>(want) != Membrum::kBodyTrimNeutralNorm)
                ++moved;
            CHECK(static_cast<float>(shownTrim(p)) == static_cast<float>(want));
        }
        return moved;
    }
};

std::vector<std::uint8_t> acousticStudioV6()
{
    auto chunk = Membrum::TestHelpers::componentChunkFromFile(
        kitRoot() / "Acoustic" / "Acoustic Studio Kit.vstpreset");
    REQUIRE(chunk != nullptr);
    KitSnapshot shipped;
    REQUIRE(Membrum::State::readComponentState(chunk, shipped) == kResultOk);
    return asVersion6KitBlob(shipped);
}

std::vector<std::uint8_t> fileBytes(const std::filesystem::path& p)
{
    std::ifstream in(p, std::ios::binary);
    REQUIRE(in.good());
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::string readout(Membrum::Controller& c, ParamID tag, double norm)
{
    String128 s{};
    REQUIRE(c.getParamStringByValue(tag, norm, s) == kResultOk);
    return Steinberg::Vst::StringConvert::convert(s, 128);
}

} // namespace

// ------------------------------------------------------------------------------
// (a) The trim parameter
// ------------------------------------------------------------------------------

TEST_CASE("Body Trim raises a pad's body above its strike-ceiling level, after the ceiling (MB-284)",
          "[membrum][body_trim][level][MB284]")
{
    // A Membrane struck at the centre at velocity 1, Level low enough that a
    // +30 dB body stays off the per-voice rail.
    PadConfig cfg;
    cfg.bodyModel      = Membrum::BodyModelType::Membrane;
    cfg.size           = 0.6f;
    cfg.strikePosition = 0.1f;
    cfg.level          = 0.015f;

    struct Row { float db; };
    for (const Row row : {Row{12.0f}, Row{24.0f}, Row{30.0f}, Row{-12.0f}, Row{-30.0f}})
    {
        CAPTURE(row.db);
        PadConfig trimmed = cfg;
        trimmed.bodyTrim = Membrum::bodyTrimNormFromDb(row.db);
        const double at0  = bodyPeak(cfg, kMigrationSR, false);
        const double atDb = bodyPeak(trimmed, kMigrationSR, false);
        CHECK(std::abs((toDb(atDb) - toDb(at0)) - static_cast<double>(row.db)) <= 0.05);
    }

    // The trim acts after the ceiling: the strike-norm gain (ceiling applied)
    // is the same with and without it.
    auto a = std::make_unique<Membrum::DrumVoice>();
    auto b = std::make_unique<Membrum::DrumVoice>();
    a->prepare(kMigrationSR, 0u);
    b->prepare(kMigrationSR, 0u);
    PadConfig hot = cfg;
    hot.bodyTrim = Membrum::bodyTrimNormFromDb(30.0f);
    Membrum::applyPadConfigToVoice(*a, cfg);
    Membrum::applyPadConfigToVoice(*b, hot);
    a->noteOn(1.0f);
    b->noteOn(1.0f);
    CHECK(a->lastStrikeNormGains().body == b->lastStrikeNormGains().body);

    // The range: -30..+30 dB (user ruling 2026-11-26, third stop: Latin Perc
    // 22 / World Metal 21 needs +24.86 dB at 96 kHz), symmetric so the
    // default 0 dB sits at the neutral norm 0.5, exactly.
    CHECK(Membrum::bodyTrimDbFromNorm(Membrum::kBodyTrimNeutralNorm) == 0.0f);
    CHECK(Membrum::bodyTrimNormFromDb(0.0f) == Membrum::kBodyTrimNeutralNorm);
    CHECK(Membrum::bodyTrimDbFromNorm(0.0f) == Membrum::kBodyTrimMinDb);
    CHECK(Membrum::bodyTrimDbFromNorm(1.0f) == Membrum::kBodyTrimMaxDb);
    CHECK(Membrum::kBodyTrimMinDb == -30.0f);
    CHECK(Membrum::kBodyTrimMaxDb == 30.0f);
    CHECK(Membrum::kBodyTrimNeutralNorm == 0.5f);
    CHECK(PadConfig{}.bodyTrim == Membrum::kBodyTrimNeutralNorm);
}

TEST_CASE("Body Trim is a registered per-pad parameter with a selected-pad proxy, read in dB (MB-284)",
          "[membrum][body_trim][controller][MB284]")
{
    Membrum::Controller c;
    REQUIRE(c.initialize(nullptr) == kResultOk);

    for (const ParamID id : {static_cast<ParamID>(Membrum::padParamId(3, Membrum::kPadBodyTrim)),
                             static_cast<ParamID>(Membrum::kBodyTrimId)})
    {
        CAPTURE(id);
        auto* param = c.getParameterObject(id);
        REQUIRE(param != nullptr);
        CHECK(param->getInfo().defaultNormalizedValue == Membrum::kBodyTrimNeutralNorm);
        CHECK(readout(c, id, 0.5) == "+0.0 dB");
        CHECK(readout(c, id, 1.0) == "+30.0 dB");
        CHECK(readout(c, id, 0.0) == "-30.0 dB");
    }

    // The per-pad parameter carries automation (the proxy is hidden, T1.20).
    CHECK((c.getParameterObject(static_cast<ParamID>(Membrum::padParamId(3, Membrum::kPadBodyTrim)))
               ->getInfo().flags & ParameterInfo::kCanAutomate) != 0);

    REQUIRE(c.terminate() == kResultOk);

    // The processor routes the per-pad parameter into the pad's config.
    Membrum::Processor proc;
    REQUIRE(proc.initialize(nullptr) == kResultOk);
    proc.voicePoolForTest().setPadConfigField(7, Membrum::kPadBodyTrim, 0.75f);
    CHECK(proc.voicePoolForTest().padConfig(7).bodyTrim == 0.75f);
    REQUIRE(proc.terminate() == kResultOk);
}

// ------------------------------------------------------------------------------
// (b) A state saved before the strike ceiling keeps its body level
// ------------------------------------------------------------------------------

TEST_CASE("Body Trim: an Acoustic factory kit saved before the strike ceiling loads at its old body level (MB-284)",
          "[membrum][body_trim][state][migration][MB284]")
{
    checkFactoryCategory("Acoustic");
}

TEST_CASE("Body Trim: an Electronic factory kit saved before the strike ceiling loads at its old body level (MB-284)",
          "[membrum][body_trim][state][migration][MB284]")
{
    checkFactoryCategory("Electronic");
}

TEST_CASE("Body Trim: a Percussive factory kit saved before the strike ceiling loads at its old body level (MB-284)",
          "[membrum][body_trim][state][migration][MB284]")
{
    checkFactoryCategory("Percussive");
}

TEST_CASE("Body Trim: an Unnatural factory kit saved before the strike ceiling loads at its old body level (MB-284)",
          "[membrum][body_trim][state][migration][MB284]")
{
    checkFactoryCategory("Unnatural");
}

TEST_CASE("Body Trim: states of the released versions 1, 2 and 5 load at their old body level (MB-284)",
          "[membrum][body_trim][state][migration][MB284]")
{
    SECTION("version 5 (v0.12.x), with macros")
    {
        const auto bytes = fileBytes(goldenDir() / "state_v5_macros.bin");
        REQUIRE(bytes.size() > 4U);
        REQUIRE(bytes[0] == 5);
        const LevelCheck r =
            checkKitKeepsOldBodyLevel(loadThroughProcessor(bytes, 44100.0), 44100.0, "v5 state");
        WARN("v5 state: " << r.pads << " pads, worst " << r.worstDb << " dB");
        CHECK(r.pads > 0);
    }
    for (const char* file : {"kit_v1_v0.9.0_acoustic_studio.vstpreset",
                             "kit_v2_v0.10.2_acoustic_studio.vstpreset"})
    {
        CAPTURE(file);
        auto chunk = Membrum::TestHelpers::componentChunkFromFile(goldenDir() / file);
        REQUIRE(chunk != nullptr);
        const LevelCheck r =
            checkKitKeepsOldBodyLevel(loadThroughProcessor(streamBytes(*chunk), 96000.0), 96000.0, file);
        WARN(file << ": " << r.pads << " pads, worst " << r.worstDb << " dB");
        CHECK(r.pads > 0);
    }
}

TEST_CASE("Body Trim: a pad preset saved before the strike ceiling loads at its old body level (MB-284)",
          "[membrum][body_trim][state][pad_preset][migration][MB284]")
{
    // A small Plate struck near the edge: far from the reference configuration.
    PadConfig cfg;
    cfg.exciterType    = Membrum::ExciterType::Mallet;
    cfg.bodyModel      = Membrum::BodyModelType::Plate;
    cfg.size           = 0.15f;
    cfg.strikePosition = 0.85f;
    cfg.material       = 0.8f;
    cfg.decay          = 0.6f;

    MemoryStream current;
    REQUIRE(Membrum::State::writePadPresetBlob(&current,
                                               Membrum::State::toPadPresetSnapshot(cfg)) == kResultOk);
    auto bytes = streamBytes(current);
    REQUIRE(bytes.size() == 12U + kSlots * 8U);
    bytes.resize(12U + kV6Slots * 8U);  // version 6 had no slot 60, 61 or 62
    setVersion(bytes, 6);

    // A pad-preset browser load at 96 kHz: the controller hands the bytes to
    // the processor, which migrates the trim at its rate and sends it back.
    constexpr int kPad = 9;
    constexpr double kRate = 96000.0;
    ConnectedPair pair;
    setupAt(pair.proc, kRate);
    REQUIRE(pair.ctrl.setParamNormalized(Membrum::kSelectedPadId,
                                         static_cast<double>(kPad) / (Membrum::kNumPads - 1)) == kResultOk);
    auto s = streamOf(bytes);
    REQUIRE(pair.ctrl.padPresetLoadProvider(s));

    PadConfig loaded = pair.proc.voicePoolForTest().padConfig(kPad);
    CHECK(loaded.bodyTrim != Membrum::kBodyTrimNeutralNorm);  // the ceiling moved this pad
    CHECK(static_cast<float>(pair.shownTrim(kPad)) == loaded.bodyTrim);

    const double oldPk = bodyPeak(loaded, kRate, true);
    const double newPk = bodyPeak(loaded, kRate, false);
    CHECK(std::abs(toDb(newPk) - toDb(oldPk)) <= kBarDb);
}

TEST_CASE("Body Trim: the processor migrates at the host rate and the controller shows its trims (MB-284)",
          "[membrum][body_trim][state][migration][MB284]")
{
    const auto v6 = acousticStudioV6();

    SECTION("a host load into a running plugin: processor setState, then the controller's")
    {
        ConnectedPair pair;
        setupAt(pair.proc, 44100.0);
        REQUIRE(pair.proc.setState(streamOf(v6)) == kResultOk);
        REQUIRE(pair.ctrl.setComponentState(streamOf(v6)) == kResultOk);
        CHECK(pair.checkControllerShowsProcessorTrims() > 0);
        const LevelCheck r = checkKitKeepsOldBodyLevel(processorKit(pair.proc), 44100.0, "running");
        CHECK(r.pads > 0);
    }

    SECTION("a state loaded before setupProcessing migrates at the rate the host then gives, once")
    {
        ConnectedPair pair;
        REQUIRE(pair.proc.setState(streamOf(v6)) == kResultOk);
        REQUIRE(pair.ctrl.setComponentState(streamOf(v6)) == kResultOk);

        // A save before the rate is known keeps the migration (measured at
        // the processor's current rate, 44.1 kHz until setupProcessing).
        const LevelCheck early = checkKitKeepsOldBodyLevel(processorKit(pair.proc), 44100.0, "early save");
        CHECK(early.pads > 0);

        setupAt(pair.proc, 96000.0);
        CHECK(pair.checkControllerShowsProcessorTrims() > 0);
        const KitSnapshot at96 = processorKit(pair.proc);
        const LevelCheck r = checkKitKeepsOldBodyLevel(at96, 96000.0, "deferred");
        CHECK(r.pads > 0);

        // A later rate change does not re-migrate: the trim is a stored value.
        setupAt(pair.proc, 44100.0);
        const KitSnapshot after = processorKit(pair.proc);
        for (int p = 0; p < Membrum::kNumPads; ++p)
        {
            CAPTURE(p);
            CHECK(after.pads[static_cast<std::size_t>(p)].sound[kBodyTrimSlot] ==
                  at96.pads[static_cast<std::size_t>(p)].sound[kBodyTrimSlot]);
        }
        CHECK(pair.checkControllerShowsProcessorTrims() > 0);
    }

    SECTION("a kit-preset browser load")
    {
        ConnectedPair pair;
        setupAt(pair.proc, 96000.0);
        auto s = streamOf(v6);
        REQUIRE(pair.ctrl.kitPresetLoadProvider(s));
        CHECK(pair.checkControllerShowsProcessorTrims() > 0);
        const LevelCheck r = checkKitKeepsOldBodyLevel(processorKit(pair.proc), 96000.0, "browser");
        CHECK(r.pads > 0);
    }

    SECTION("the controller computes no trim of its own")
    {
        Membrum::Controller ctrl;
        REQUIRE(ctrl.initialize(nullptr) == kResultOk);
        REQUIRE(ctrl.setComponentState(streamOf(v6)) == kResultOk);
        for (int p = 0; p < Membrum::kNumPads; ++p)
        {
            CAPTURE(p);
            CHECK(static_cast<float>(ctrl.getParamNormalized(static_cast<ParamID>(
                      Membrum::padParamId(p, Membrum::kPadBodyTrim)))) == Membrum::kBodyTrimNeutralNorm);
        }
        REQUIRE(ctrl.terminate() == kResultOk);
    }
}

// ------------------------------------------------------------------------------
// (c) A state saved with the trim loads it unchanged
// ------------------------------------------------------------------------------

TEST_CASE("Body Trim: a state saved after the ceiling loads its trims unchanged (MB-284)",
          "[membrum][body_trim][state][MB284]")
{
    auto chunk = Membrum::TestHelpers::componentChunkFromFile(
        kitRoot() / "Acoustic" / "Acoustic Studio Kit.vstpreset");
    REQUIRE(chunk != nullptr);
    KitSnapshot kit;
    REQUIRE(Membrum::State::readComponentState(chunk, kit) == kResultOk);
    for (int p = 0; p < Membrum::kNumPads; ++p)
    {
        // Every value, the neutral one included: none is re-migrated.
        kit.pads[static_cast<std::size_t>(p)].sound[kBodyTrimSlot] =
            (p % 4 == 0) ? 0.5 : 0.1 + 0.025 * static_cast<double>(p);
    }

    MemoryStream s;
    REQUIRE(Membrum::State::writeKitBlob(&s, kit) == kResultOk);
    const auto bytes = streamBytes(s);
    REQUIRE(bytes[0] == static_cast<std::uint8_t>(Membrum::State::kBlobVersion));
    const KitSnapshot back = readKit(bytes);
    for (int p = 0; p < Membrum::kNumPads; ++p)
    {
        CAPTURE(p);
        CHECK(back.pads[static_cast<std::size_t>(p)].sound[kBodyTrimSlot] ==
              kit.pads[static_cast<std::size_t>(p)].sound[kBodyTrimSlot]);
    }

    // Through the processor too.
    Membrum::Processor proc;
    REQUIRE(proc.initialize(nullptr) == kResultOk);
    REQUIRE(proc.setState(streamOf(bytes)) == kResultOk);
    MemoryStream saved;
    REQUIRE(proc.getState(&saved) == kResultOk);
    const KitSnapshot fromProcessor = readKit(streamBytes(saved));
    for (int p = 0; p < Membrum::kNumPads; ++p)
    {
        CAPTURE(p);
        CHECK(static_cast<float>(fromProcessor.pads[static_cast<std::size_t>(p)].sound[kBodyTrimSlot]) ==
              static_cast<float>(kit.pads[static_cast<std::size_t>(p)].sound[kBodyTrimSlot]));
    }
    REQUIRE(proc.terminate() == kResultOk);

    // A pad preset of the current version too.
    PadConfig cfg;
    cfg.bodyTrim = 0.8125f;
    MemoryStream ps;
    REQUIRE(Membrum::State::writePadPresetBlob(&ps, Membrum::State::toPadPresetSnapshot(cfg)) ==
            kResultOk);
    ps.seek(0, IBStream::kIBSeekSet, nullptr);
    PadPresetSnapshot preset;
    REQUIRE(Membrum::State::readPadPresetBlob(&ps, preset) == kResultOk);
    PadConfig loaded;
    Membrum::State::applyPadPresetSnapshot(preset, loaded);
    CHECK(loaded.bodyTrim == 0.8125f);
}

// ------------------------------------------------------------------------------
// (d) state-path-audit T3 (F3): kit and pad presets are the processor's state
// ------------------------------------------------------------------------------
// A kit or pad preset save asks the processor to write it (kKitPresetKind /
// kPadPresetKind); the controller writes no blob. A kit loaded before
// setupProcessing waits for its Body Trim migration: the controller never holds
// the migrated trims, so a preset built from its parameters lost them (all 32
// pads on the old writer). The processor's own snapshot carries them, as its
// getState does.

namespace {

/// The Comp chunk of a saved .vstpreset.
std::vector<std::uint8_t> savedComponent(const std::filesystem::path& file)
{
    auto chunk = Membrum::TestHelpers::componentChunkFromFile(file);
    REQUIRE(chunk != nullptr);
    std::vector<std::uint8_t> bytes;
    std::uint8_t buffer[4096];
    Steinberg::int32 got = 0;
    while (chunk->read(buffer, static_cast<Steinberg::int32>(sizeof(buffer)), &got) == kResultOk && got > 0)
        bytes.insert(bytes.end(), buffer, buffer + got);
    return bytes;
}

/// A unique temporary preset root, removed on destruction.
struct TempPresetRoot
{
    std::filesystem::path root = std::filesystem::temp_directory_path() /
                                 ("membrum_t3_" + std::to_string(std::random_device{}()));
    TempPresetRoot() { std::filesystem::create_directories(root); }
    ~TempPresetRoot()
    {
        std::error_code ec;
        std::filesystem::remove_all(root, ec);
    }
    TempPresetRoot(const TempPresetRoot&) = delete;
    TempPresetRoot& operator=(const TempPresetRoot&) = delete;
    TempPresetRoot(TempPresetRoot&&) = delete;
    TempPresetRoot& operator=(TempPresetRoot&&) = delete;
};

} // namespace

TEST_CASE("Body Trim: kit and pad presets saved before setupProcessing keep the processor's trims (T3)",
          "[membrum][body_trim][state][preset][state-paths]")
{
    const auto v6 = acousticStudioV6();
    ConnectedPair pair;
    REQUIRE(pair.proc.setState(streamOf(v6)) == kResultOk);
    REQUIRE(pair.ctrl.setComponentState(streamOf(v6)) == kResultOk);
    const KitSnapshot processor = processorKit(pair.proc);
    const TempPresetRoot dirs;

    SECTION("a kit preset is the processor's kit, with the session fields")
    {
        auto* manager = pair.ctrl.kitPresetManagerForTest(dirs.root / "user", dirs.root / "factory");
        REQUIRE(manager != nullptr);
        const std::string sub = manager->getConfig().subcategoryNames.front();
        const bool saved = manager->savePreset("Kit", sub);
        INFO("savePreset error: " << manager->getLastError());
        REQUIRE(saved);
        KitSnapshot kit = readKit(savedComponent(dirs.root / "user" / sub / "Kit.vstpreset"));
        CHECK(kit.hasSession);
        int moved = 0;
        for (int p = 0; p < Membrum::kNumPads; ++p)
        {
            CAPTURE(p);
            const auto i = static_cast<std::size_t>(p);
            CHECK(kit.pads[i].sound == processor.pads[i].sound);
            if (kit.pads[i].sound[kBodyTrimSlot] != Membrum::kBodyTrimNeutralNorm)
                ++moved;
        }
        CHECK(moved > 0);  // the case reaches migrated trims, or it proves nothing
    }

    SECTION("a pad preset is the processor's pad sound")
    {
        constexpr int kPad = 3;
        REQUIRE(pair.ctrl.setParamNormalized(Membrum::kSelectedPadId,
                                             static_cast<double>(kPad) / (Membrum::kNumPads - 1)) == kResultOk);
        REQUIRE(pair.ctrl.selectedPadIndexForTest() == kPad);
        auto* manager = pair.ctrl.padPresetManagerForTest(dirs.root / "user", dirs.root / "factory");
        REQUIRE(manager != nullptr);
        const std::string sub = manager->getConfig().subcategoryNames.front();
        const bool saved = manager->savePreset("Pad", sub);
        INFO("savePreset error: " << manager->getLastError());
        REQUIRE(saved);
        const auto bytes = savedComponent(dirs.root / "user" / sub / "Pad.vstpreset");
        Membrum::State::PadPresetSnapshot preset;
        REQUIRE(Membrum::State::readPadPresetBlob(streamOf(bytes), preset) == kResultOk);
        const auto& pad = processor.pads[static_cast<std::size_t>(kPad)];
        CHECK(preset.exciterType == pad.exciterType);
        CHECK(preset.bodyModel == pad.bodyModel);
        CHECK(std::equal(preset.sound.begin(), preset.sound.end(), pad.sound.begin()));
    }
}

}} // namespace KRATE_UNITY_ID
