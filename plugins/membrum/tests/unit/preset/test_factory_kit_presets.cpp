// ==============================================================================
// Factory kit preset round-trip test.
//
// Every resources/presets/**/*.vstpreset file must:
//   1. Parse through the standard VST3 PresetFile loader.
//   2. Carry Membrum's processor UID.
//   3. Hold a component-state chunk that reads + round-trips bit-exact
//      through readKitBlob / writeKitBlob.
//
// Earlier revisions shipped raw KitSnapshot blobs with a .memkit extension.
// Those are not VST3 presets (the shared PresetBrowserView scans only
// .vstpreset files) and have been converted via tools/convert-memkit.js.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "dsp/bodies/body_damping_encoding.h"
#include "dsp/default_kit.h"
#include "dsp/macro_offsets.h"
#include "dsp/pad_category.h"
#include "dsp/pad_config.h"
#include "plugin_ids.h"
#include "preset/membrum_preset_container.h"
#include "state/state_codec.h"

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/vstpresetfile.h"
#include "pluginterfaces/base/ibstream.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;
using Membrum::State::KitSnapshot;
using Membrum::State::readKitBlob;
using Membrum::State::writeKitBlob;

namespace {

std::vector<std::uint8_t> readFile(const std::filesystem::path& p)
{
    std::ifstream in(p, std::ios::binary);
    if (!in)
        return {};
    in.seekg(0, std::ios::end);
    const auto size = static_cast<std::streamsize>(in.tellg());
    in.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> buf(static_cast<std::size_t>(size));
    if (size > 0)
        in.read(reinterpret_cast<char*>(buf.data()), size);
    return buf;
}

std::filesystem::path factoryPresetRoot()
{
    // The test binary runs from build/.../bin/Release, so walk up to find
    // plugins/membrum/resources/presets/Kit Presets.
    auto cur = std::filesystem::current_path();
    for (int i = 0; i < 8; ++i)
    {
        const auto candidate =
            cur / "plugins" / "membrum" / "resources" / "presets" / "Kit Presets";
        if (std::filesystem::exists(candidate))
            return candidate;
        if (!cur.has_parent_path() || cur.parent_path() == cur)
            break;
        cur = cur.parent_path();
    }
    return {};
}

} // namespace

TEST_CASE("Factory kit presets: every .vstpreset under resources/ parses as a "
          "VST3 preset and round-trips through the state codec",
          "[membrum][preset][factory][kit_preset]")
{
    const auto root = factoryPresetRoot();
    if (root.empty())
    {
        WARN("Factory preset root not found -- skipping (CI build running "
             "from an unexpected working directory).");
        return;
    }

    int count = 0;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root))
    {
        if (!entry.is_regular_file() || entry.path().extension() != ".vstpreset")
            continue;

        INFO("factory preset: " << entry.path().string());
        const auto bytes = readFile(entry.path());
        REQUIRE(!bytes.empty());

        // Parse as a VST3 PresetFile.
        auto presetStream = owned(new MemoryStream(
            const_cast<std::uint8_t*>(bytes.data()),
            static_cast<TSize>(bytes.size())));
        presetStream->seek(0, IBStream::kIBSeekSet, nullptr);

        PresetFile pf(presetStream);
        REQUIRE(pf.readChunkList());
        CHECK(pf.getClassID() == Membrum::kProcessorUID);

        const auto* compEntry = pf.getEntry(kComponentState);
        REQUIRE(compEntry != nullptr);

        // Pull out the component-state chunk bytes.
        std::vector<std::uint8_t> componentBytes(
            static_cast<std::size_t>(compEntry->size));
        presetStream->seek(compEntry->offset, IBStream::kIBSeekSet, nullptr);
        int32 got = 0;
        REQUIRE(presetStream->read(componentBytes.data(),
                                   static_cast<int32>(componentBytes.size()),
                                   &got) == kResultOk);
        CHECK(got == static_cast<int32>(componentBytes.size()));

        // Read -> KitSnapshot must succeed.
        MemoryStream componentStream;
        int32 written = 0;
        componentStream.write(componentBytes.data(),
                              static_cast<int32>(componentBytes.size()),
                              &written);
        componentStream.seek(0, IBStream::kIBSeekSet, nullptr);

        KitSnapshot kit;
        REQUIRE(readKitBlob(&componentStream, kit) == kResultOk);

        // Re-encode and require the bytes match the original component-state
        // chunk exactly. With a single supported on-wire version, every
        // factory preset must be byte-exact to its writer-emitted form.
        MemoryStream rewrite;
        REQUIRE(writeKitBlob(&rewrite, kit) == kResultOk);
        int64 rewriteSize = 0;
        rewrite.seek(0, IBStream::kIBSeekEnd, &rewriteSize);

        CHECK(static_cast<std::size_t>(rewriteSize) == componentBytes.size());
        rewrite.seek(0, IBStream::kIBSeekSet, nullptr);
        std::vector<std::uint8_t> rewriteBytes(
            static_cast<std::size_t>(rewriteSize));
        rewrite.read(rewriteBytes.data(),
                     static_cast<int32>(rewriteSize), &got);
        CHECK(rewriteBytes == componentBytes);
        ++count;
    }

    // All three factory kits must be present and verified.
    CHECK(count >= 3);
}

// ------------------------------------------------------------------------------
// Fix plan T1.22 (MB-084): the factory kits store base values and keep their
// macro positions, and every kit plays what it played before macros became
// offsets. golden/factory_kit_fields_v5.bin holds, per kit (the order below)
// and per pad, the 59 sound slots, couplingAmount and the five macros (float32)
// as the version-5 kits loaded before T1.22 (T4.7's slot 59, Kettle, is 0).
// ------------------------------------------------------------------------------
namespace {

// `nonNeutralMacros`: the kit's non-neutral macro values before T1.22 (281 in
// all). `keptMacros`: those the kit keeps. Under the offset model the
// generator sets back to 0.5 only a macro whose position no base in [0, 1]
// reproduces at the pad's written fields (user ruling 2026-11-24, option A:
// 148 values, Brightness 61, Complexity 85, Punch 2); those positions never
// reached the sound (MB-084).
struct FactoryKitRef
{
    const char* category;
    const char* name;
    int nonNeutralMacros;
    int keptMacros;
};

constexpr std::array<FactoryKitRef, 20> kFactoryKits{{
    {"Acoustic", "Acoustic Studio Kit", 0, 0}, {"Acoustic", "Jazz Brushes", 46, 32},
    {"Acoustic", "Orchestral", 23, 8}, {"Acoustic", "Rock Big Room", 27, 18},
    {"Acoustic", "Vintage Wood", 25, 11}, {"Electronic", "808 Electronic Kit", 3, 0},
    {"Electronic", "909 Drum Machine", 11, 7}, {"Electronic", "LinnDrum CR-78", 10, 6},
    {"Electronic", "Modular West Coast", 10, 2}, {"Electronic", "Trap Modern", 15, 11},
    {"Percussive", "Cajon and Frames", 5, 2}, {"Percussive", "Hand Drums", 6, 6},
    {"Percussive", "Latin Perc", 13, 5}, {"Percussive", "Tabla", 9, 2},
    {"Percussive", "World Metal", 5, 0}, {"Unnatural", "Chaos Engine", 15, 4},
    {"Unnatural", "Drone and Sustain", 14, 4}, {"Unnatural", "Experimental FX Kit", 25, 15},
    {"Unnatural", "Ghost Bones", 16, 0}, {"Unnatural", "Glass Bell Garden", 3, 0},
}};

constexpr std::size_t kFixtureFloatsPerPad = 59 + 1 + 5;

// Fix plan T4.8 (MB-236, user ruling 2026-11-25, option A): the kit data that
// deliberately moved since the fixture. Decay Skew now tilts per-mode decay, so
// the pads whose bars failed under the new law sit at the neutral 0.5 (slot
// 20), and Drone and Sustain pad 12's authored body b1 (slot 42, the v5
// absolute encoding) moved from 0.30 to 0.28, inside the relative encoding's
// range. Each listed pad must play the ruled value; every other field and pad
// still plays the fixture.
struct RuledEdit
{
    const char* kit;
    int pad;
    std::size_t slot;
    float value;
};

// Fix plan T4.32 (MB-280, user ruling 2026-11-26, option A, extending T4.8's):
// the Ghost Bones and Glass Bell Garden Bell pads whose per-pad Decay range fell
// under 2x sit at neutral Decay Skew (slot 20); the Cajon and Frames Clave (pad
// 16) and Drone and Sustain pads 14 / 18 carry a lower authored body b3 (slot 43,
// the v5 absolute encoding).
// Fix plan T5.13 (MB-192): Acoustic Studio Kit crash 2 (pad 21) is the darker,
// longer sister of crash 1: Size (slot 1), Decay (2), Level (4), noise cutoff
// (35), noise decay (37), noise colour (38), authored body b1 (42, v5 absolute
// encoding) and noiseLayerGain (57).
// Fix plan T5.7 (MB-186): the Experimental FX Kit closed (pad 6), pedal (8) and
// open (10) metal hats get their own authored body b1 (42, v5 absolute
// encoding) and noise decay (37); the pedal is darker (noise cutoff, 35) and
// quieter (Level, 4, authored before its limiter-headroom trims).
// Fix plan T5.9 (MB-187 to MB-191): the pedal hat (pad 8) of the 808, 909,
// Jazz Brushes, Vintage Wood and LinnDrum CR-78 kits is its own foot-closed
// chick instead of a copy of the closed hat: darker Material (slot 0), larger
// Size (1), quieter Level (4, authored before its limiter-headroom trims),
// darker noise layer (cutoff 35, colour 38; 909 also a smaller mix, 34), a
// darker click (brightness 41) where the closed hat has one, a higher authored
// body b1 (42, v5 absolute encoding); the 808 pedal also Decay (2), Decay Skew
// (20) and noise decay (37), the LinnDrum pedal a low-pass cutoff (6).
// Fix plan T5.10 (MB-239): the 909 Drum Machine kick (pad 0) ends its pitch
// sweep at 62 Hz (slot 12, toLogNorm(62); was 55), so it no longer settles at
// Trap Modern's kick pitch.
// Fix plan T5.11 (MB-185): the Tabla pads that rendered as near-duplicates get
// their own voices. Na (pad 2) is larger (Size, slot 1); Ge extreme gliss
// (pad 6) glides 280 -> 40 Hz over Time 0.45 (slots 11, 12, 13), struck nearer
// the edge (3) and louder (Level, 4); Dhin (pad 23) has a smaller head (1), a
// low, strong shell ring (coupling 46, shell size 48, shell material 49) and
// darker breath (noise mix 34, colour 38); the tarang top (pad 30) continues
// the tarang row upward (Size 1, pitch 590 -> 555 Hz, slots 11, 12).
// Fix plan T5.12 (MB-193, MB-194): Latin Perc. The congas and bongos (pads 0-4)
// are the Latin tuning instead of copies of Hand Drums pads: smaller heads
// (Size, slot 1), struck at 0.45 (3), Level 1.00 (4), higher pitch envelopes
// (Start / End, slots 11, 12); the hembra (pad 1) also a lighter air loading
// (44) and a darker click (41), the conga hi (2) a tighter authored body b1 /
// b3 (42, 43, v5 absolute encoding), the slap (4) a higher b1. The claves (11,
// 12) and castanets (27): click mix 0.45 (39), the claves a darker click (41),
// spread Sizes (1), the castanets a brighter Material (0) and a shorter contact
// (40). Cabasa (16) bright and short, shaker (17) dark and long: burst (32),
// noise cutoff (35), noise decay (37), noise colour (38), authored body b1
// (42); the shaker also Material (0). Conga bass (23): larger head (1), lower
// pitch envelope (11, 12).
constexpr std::array<RuledEdit, 136> kRuledEdits{{
    {"Orchestral", 16, 20, 0.5f},
    {"Orchestral", 17, 20, 0.5f},
    {"Orchestral", 18, 20, 0.5f},
    {"Experimental FX Kit", 13, 20, 0.5f},
    {"Drone and Sustain", 12, 42, 0.28f},
    {"Ghost Bones", 0, 20, 0.5f},
    {"Ghost Bones", 4, 20, 0.5f},
    {"Ghost Bones", 8, 20, 0.5f},
    {"Ghost Bones", 9, 20, 0.5f},
    {"Ghost Bones", 12, 20, 0.5f},
    {"Glass Bell Garden", 11, 20, 0.5f},
    {"Glass Bell Garden", 23, 20, 0.5f},
    {"Cajon and Frames", 16, 43, 0.17f},
    {"Drone and Sustain", 14, 43, 0.20f},
    {"Drone and Sustain", 18, 43, 0.20f},
    {"Acoustic Studio Kit", 21, 1, 0.50f},
    {"Acoustic Studio Kit", 21, 2, 1.00f},
    {"Acoustic Studio Kit", 21, 4, 0.54f},
    {"Acoustic Studio Kit", 21, 35, 0.55f},
    {"Acoustic Studio Kit", 21, 37, 1.00f},
    {"Acoustic Studio Kit", 21, 38, 0.62f},
    {"Acoustic Studio Kit", 21, 42, 0.030f},
    {"Acoustic Studio Kit", 21, 57, 6.5f},
    {"Experimental FX Kit", 6, 37, 0.26f},
    {"Experimental FX Kit", 6, 42, 0.55f},
    {"Experimental FX Kit", 8, 4, 0.62f},
    {"Experimental FX Kit", 8, 35, 0.65f},
    {"Experimental FX Kit", 8, 37, 0.08f},
    {"Experimental FX Kit", 8, 42, 0.85f},
    {"Experimental FX Kit", 10, 37, 0.90f},
    {"Experimental FX Kit", 10, 42, 0.06f},
    {"808 Electronic Kit", 8, 0, 0.72f},
    {"808 Electronic Kit", 8, 1, 0.13f},
    {"808 Electronic Kit", 8, 2, 0.05f},
    {"808 Electronic Kit", 8, 4, 0.55f},
    {"808 Electronic Kit", 8, 20, 0.55f},
    {"808 Electronic Kit", 8, 35, 0.80f},
    {"808 Electronic Kit", 8, 37, 0.06f},
    {"808 Electronic Kit", 8, 38, 0.70f},
    {"808 Electronic Kit", 8, 42, 0.85f},
    {"909 Drum Machine", 8, 0, 0.60f},
    {"909 Drum Machine", 8, 1, 0.14f},
    {"909 Drum Machine", 8, 4, 0.62f},
    {"909 Drum Machine", 8, 34, 0.65f},
    {"909 Drum Machine", 8, 35, 0.75f},
    {"909 Drum Machine", 8, 38, 0.70f},
    {"909 Drum Machine", 8, 42, 0.85f},
    {"Jazz Brushes", 8, 0, 0.65f},
    {"Jazz Brushes", 8, 1, 0.17f},
    {"Jazz Brushes", 8, 4, 0.61f},
    {"Jazz Brushes", 8, 35, 0.66f},
    {"Jazz Brushes", 8, 38, 0.50f},
    {"Jazz Brushes", 8, 41, 0.45f},
    {"Jazz Brushes", 8, 42, 0.80f},
    {"Vintage Wood", 8, 0, 0.65f},
    {"Vintage Wood", 8, 1, 0.17f},
    {"Vintage Wood", 8, 4, 0.65f},
    {"Vintage Wood", 8, 35, 0.60f},
    {"Vintage Wood", 8, 38, 0.40f},
    {"Vintage Wood", 8, 41, 0.45f},
    {"Vintage Wood", 8, 42, 0.80f},
    {"LinnDrum CR-78", 8, 0, 0.60f},
    {"LinnDrum CR-78", 8, 1, 0.16f},
    {"LinnDrum CR-78", 8, 4, 0.65f},
    {"LinnDrum CR-78", 8, 6, 0.82f},
    {"LinnDrum CR-78", 8, 35, 0.53f},
    {"LinnDrum CR-78", 8, 38, 0.35f},
    {"LinnDrum CR-78", 8, 41, 0.45f},
    {"LinnDrum CR-78", 8, 42, 0.80f},
    {"909 Drum Machine", 0, 12, 0.245681f},
    {"Tabla", 2, 1, 0.46f},
    {"Tabla", 6, 3, 0.35f},
    {"Tabla", 6, 4, 0.92f},
    {"Tabla", 6, 11, 0.5730640f},
    {"Tabla", 6, 12, 0.1505150f},
    {"Tabla", 6, 13, 0.45f},
    {"Tabla", 23, 1, 0.38f},
    {"Tabla", 23, 34, 0.20f},
    {"Tabla", 23, 38, 0.30f},
    {"Tabla", 23, 46, 0.60f},
    {"Tabla", 23, 48, 0.90f},
    {"Tabla", 23, 49, 0.30f},
    {"Tabla", 30, 1, 0.24f},
    {"Tabla", 30, 11, 0.7349110f},
    {"Tabla", 30, 12, 0.7216315f},
    {"Latin Perc", 0, 1, 0.27f},
    {"Latin Perc", 0, 3, 0.45f},
    {"Latin Perc", 0, 4, 1.00f},
    {"Latin Perc", 0, 11, 0.6989700f},
    {"Latin Perc", 0, 12, 0.6590317f},
    {"Latin Perc", 1, 1, 0.35f},
    {"Latin Perc", 1, 3, 0.45f},
    {"Latin Perc", 1, 4, 1.00f},
    {"Latin Perc", 1, 11, 0.6393768f},
    {"Latin Perc", 1, 12, 0.5979498f},
    {"Latin Perc", 1, 41, 0.55f},
    {"Latin Perc", 1, 44, 0.28f},
    {"Latin Perc", 2, 1, 0.45f},
    {"Latin Perc", 2, 3, 0.45f},
    {"Latin Perc", 2, 4, 1.00f},
    {"Latin Perc", 2, 11, 0.5986403f},
    {"Latin Perc", 2, 12, 0.5359410f},
    {"Latin Perc", 2, 42, 0.42f},
    {"Latin Perc", 2, 43, 0.22f},
    {"Latin Perc", 3, 1, 0.57f},
    {"Latin Perc", 3, 4, 1.00f},
    {"Latin Perc", 3, 11, 0.5377735f},
    {"Latin Perc", 3, 12, 0.4746950f},
    {"Latin Perc", 4, 1, 0.45f},
    {"Latin Perc", 4, 3, 0.45f},
    {"Latin Perc", 4, 4, 1.00f},
    {"Latin Perc", 4, 42, 0.55f},
    {"Latin Perc", 11, 1, 0.06f},
    {"Latin Perc", 11, 39, 0.45f},
    {"Latin Perc", 11, 41, 0.60f},
    {"Latin Perc", 12, 1, 0.30f},
    {"Latin Perc", 12, 39, 0.45f},
    {"Latin Perc", 12, 41, 0.50f},
    {"Latin Perc", 16, 32, 0.15f},
    {"Latin Perc", 16, 35, 0.85f},
    {"Latin Perc", 16, 37, 0.07f},
    {"Latin Perc", 16, 38, 0.85f},
    {"Latin Perc", 16, 42, 0.70f},
    {"Latin Perc", 17, 0, 0.68f},
    {"Latin Perc", 17, 32, 0.45f},
    {"Latin Perc", 17, 35, 0.50f},
    {"Latin Perc", 17, 37, 0.28f},
    {"Latin Perc", 17, 38, 0.50f},
    {"Latin Perc", 17, 42, 0.25f},
    {"Latin Perc", 23, 1, 0.66f},
    {"Latin Perc", 23, 11, 0.4746950f},
    {"Latin Perc", 23, 12, 0.4130374f},
    {"Latin Perc", 27, 0, 0.90f},
    {"Latin Perc", 27, 1, 0.12f},
    {"Latin Perc", 27, 39, 0.45f},
    {"Latin Perc", 27, 40, 0.03f},
}};

// Fix plan T4.29 (MB-277, user ruling 2026-11-27, Q1 (A)): the Level (slot 4)
// trims that keep a pad's single velocity-127 hit under the bus limiter
// (kLimiterHeadroomTrims in tools/membrum_preset_generator.cpp). Each listed pad
// plays the fixture's Level x 10^(dB / 20).
struct LevelTrim
{
    const char* kit;
    int pad;
    double levelDb;
};

constexpr std::size_t kLevelSlot = 4;
constexpr std::array<LevelTrim, 39> kLevelTrims{{
    {"Acoustic Studio Kit", 2, -1.2},  {"Acoustic Studio Kit", 5, -3.1},
    {"Acoustic Studio Kit", 7, -1.3},  {"Acoustic Studio Kit", 15, -0.7},
    {"Acoustic Studio Kit", 17, -0.6}, {"Jazz Brushes", 5, -1.4},
    {"Jazz Brushes", 17, -1.1},        {"Rock Big Room", 5, -2.9},
    {"Rock Big Room", 7, -2.3},        {"Rock Big Room", 9, -0.9},
    {"Rock Big Room", 17, -0.5},       {"Rock Big Room", 20, -0.8},
    {"Vintage Wood", 5, -1.1},         {"Vintage Wood", 15, -0.7},
    {"Orchestral", 1, -0.6},           {"Orchestral", 2, -3.0},
    {"Orchestral", 15, -0.7},          {"909 Drum Machine", 8, -0.4},
    {"909 Drum Machine", 10, -0.7},    {"LinnDrum CR-78", 0, -1.2},
    {"Hand Drums", 12, -1.2},          {"Latin Perc", 5, -0.2},
    {"Latin Perc", 19, -0.7},          {"Tabla", 21, -1.2},
    {"World Metal", 28, -1.7},         {"Cajon and Frames", 8, -0.5},
    {"Experimental FX Kit", 6, -1.5},  {"Experimental FX Kit", 8, -0.9},
    {"Experimental FX Kit", 10, -2.5}, {"Glass Bell Garden", 27, -1.0},
    {"Glass Bell Garden", 28, -0.5},   {"Glass Bell Garden", 30, -1.1},
    {"Glass Bell Garden", 31, -2.4},   {"Ghost Bones", 15, -0.2},
    // Fix plan T4.5: the pads Mode Stretch 1.0's neutral point lifted above
    // -1.5 dBTP; an entry for a pad already listed stacks on it.
    {"Orchestral", 1, -0.9},           {"Rock Big Room", 16, -1.1},
    {"Latin Perc", 20, -2.2},          {"Experimental FX Kit", 8, -0.3},
    {"Glass Bell Garden", 31, -0.5},
}};

float fixtureOrRuled(const char* kit, int pad, std::size_t slot, float fixture)
{
    float authored = fixture;
    for (const auto& e : kRuledEdits)
    {
        if (std::string(e.kit) == kit && e.pad == pad && e.slot == slot)
        {
            authored = e.value;
            break;
        }
    }
    if (slot == kLevelSlot)
    {
        // Applied in table order, as the generator applies them, on top of a
        // ruled Level too (the generator trims the authored Level).
        double level = static_cast<double>(authored);
        for (const auto& t : kLevelTrims)
        {
            if (std::string(t.kit) == kit && t.pad == pad)
                level *= std::pow(10.0, t.levelDb / 20.0);
        }
        return static_cast<float>(level);
    }
    return authored;
}

KitSnapshot loadKitPresetFile(const std::filesystem::path& file)
{
    const auto bytes = readFile(file);
    REQUIRE(!bytes.empty());
    auto presetStream = owned(new MemoryStream(const_cast<std::uint8_t*>(bytes.data()),
                                               static_cast<TSize>(bytes.size())));
    presetStream->seek(0, IBStream::kIBSeekSet, nullptr);
    PresetFile pf(presetStream);
    REQUIRE(pf.readChunkList());
    const auto* compEntry = pf.getEntry(kComponentState);
    REQUIRE(compEntry != nullptr);
    std::vector<std::uint8_t> comp(static_cast<std::size_t>(compEntry->size));
    presetStream->seek(compEntry->offset, IBStream::kIBSeekSet, nullptr);
    int32 got = 0;
    REQUIRE(presetStream->read(comp.data(), static_cast<int32>(comp.size()), &got) == kResultOk);
    MemoryStream componentStream;
    componentStream.write(comp.data(), static_cast<int32>(comp.size()), nullptr);
    componentStream.seek(0, IBStream::kIBSeekSet, nullptr);
    KitSnapshot kit;
    REQUIRE(readKitBlob(&componentStream, kit) == kResultOk);
    return kit;
}

KitSnapshot loadFactoryKit(const std::filesystem::path& root, const FactoryKitRef& ref)
{
    return loadKitPresetFile(root / ref.category / (std::string(ref.name) + ".vstpreset"));
}

} // namespace

TEST_CASE("Factory kit presets: stored macros reach the sound and every kit plays as before",
          "[membrum][preset][factory][kit_preset]")
{
    const auto root = factoryPresetRoot();
    REQUIRE(!root.empty());

    const auto fixtureBytes = readFile(std::filesystem::path(MEMBRUM_RESOURCES_DIR) / ".." /
                                       "tests" / "golden" / "factory_kit_fields_v5.bin");
    REQUIRE(fixtureBytes.size() ==
            kFactoryKits.size() * Membrum::kNumPads * kFixtureFloatsPerPad * sizeof(float));
    std::vector<float> fixture(fixtureBytes.size() / sizeof(float));
    std::memcpy(fixture.data(), fixtureBytes.data(), fixtureBytes.size());

    int totalNonNeutral = 0;
    int totalKept = 0;
    for (std::size_t k = 0; k < kFactoryKits.size(); ++k)
    {
        const auto& ref = kFactoryKits[k];
        CAPTURE(ref.name);
        const KitSnapshot kit = loadFactoryKit(root, ref);

        int nonNeutral = 0;
        int kept = 0;
        int mismatches = 0;
        double worst = 0.0;
        for (int p = 0; p < Membrum::kNumPads; ++p)
        {
            const auto* want =
                fixture.data() + (k * Membrum::kNumPads + static_cast<std::size_t>(p)) *
                                     kFixtureFloatsPerPad;
            Membrum::PadConfig stored;
            Membrum::State::applyPadSnapshot(kit.pads[static_cast<std::size_t>(p)], stored);

            // Every stored macro is the fixture's macro, or set back to
            // neutral (option A).
            const std::array<float, 5> macros{stored.macroTightness, stored.macroBrightness,
                                              stored.macroBodySize, stored.macroPunch,
                                              stored.macroComplexity};
            for (std::size_t m = 0; m < macros.size(); ++m)
            {
                if (macros[m] != want[60 + m] && macros[m] != 0.5f)
                {
                    ++mismatches;
                    UNSCOPED_INFO("pad " << p << " macro " << m << " stored " << macros[m]
                                  << ", was " << want[60 + m]);
                }
                if (want[60 + m] != 0.5f)
                    ++nonNeutral;
                if (macros[m] != 0.5f && macros[m] == want[60 + m])
                    ++kept;
            }

            // The macros applied to the stored base play the fixture's fields.
            const auto effective = Membrum::applyMacroOffsets(stored);
            const auto played = Membrum::State::toPadSnapshot(effective);

            // Fix plan T1.23: body damping (sound[Membrum::kSlotBodyDampingB1] / sound[Membrum::kSlotBodyDampingB3]) is stored
            // relative to the pad's derived law; the fixture holds the
            // version-5 ABSOLUTE encoding (b1 = 0.2 + n * 49.8 s^-1, b3 = n *
            // 1e-3 s). The law the pad plays must be that absolute law.
            {
                const auto law = Membrum::Bodies::playedBodyDamping(effective);
                const double wantB1 =
                    0.2 + static_cast<double>(fixtureOrRuled(ref.name, p, 42, want[42])) * 49.8;
                const double wantB3 =
                    static_cast<double>(fixtureOrRuled(ref.name, p, 43, want[43])) * 1.0e-3;
                const double dB1 = std::abs(static_cast<double>(law.b1) - wantB1) / wantB1;
                const double dB3 = std::abs(static_cast<double>(law.b3) - wantB3);
                if (dB1 > 1.0e-5 || dB3 > 1.0e-9)
                {
                    ++mismatches;
                    UNSCOPED_INFO("pad " << p << " damping plays b1 " << law.b1 << " b3 "
                                  << law.b3 << ", was " << wantB1 << " / " << wantB3);
                }
            }

            // The fixture holds the 59 version-5 slots; slot 59 (Kettle, fix
            // plan T4.7) did not exist and every factory pad keeps it at 0.
            constexpr std::size_t kFixtureSoundSlots = 59;
            if (played.sound[kFixtureSoundSlots] != 0.0)
            {
                ++mismatches;
                UNSCOPED_INFO("pad " << p << " Kettle " << played.sound[kFixtureSoundSlots]);
            }
            for (std::size_t i = 0; i < kFixtureSoundSlots; ++i)
            {
                if (i == 42 || i == 43)
                    continue;
                float expected = fixtureOrRuled(ref.name, p, i, want[i]);
                // Fix plan T5.6 (MB-156): the generator's FM Ratio default
                // moved from 0.5 (2.5x) to PadConfig's 0.133333 (1.4x). It is
                // inert on every pad but FMImpulse, and every FMImpulse pad
                // sets its own ratio, so a non-FMImpulse pad that left the
                // old default now stores the new one.
                constexpr std::size_t kFmRatioSlot = 30;
                if (i == kFmRatioSlot && stored.exciterType != Membrum::ExciterType::FMImpulse &&
                    expected == 0.5f)
                    expected = Membrum::PadConfig{}.fmRatio;
                // Fix plan T5.4 / T6.1 (regenerated by T5.13): the generator's
                // pitch-envelope Start / End defaults are PadConfig's
                // (0.451545 / 0.19897) where they were 0 / 0. They are inert
                // while the envelope's Time (slot 13) is 0, so a pad that left
                // Time at 0 and the old 0 default now stores the new one (a pad
                // that writes 0 itself still plays 0).
                constexpr std::size_t kPitchEnvStartSlot = 11;
                constexpr std::size_t kPitchEnvEndSlot = 12;
                constexpr std::size_t kPitchEnvTimeSlot = 13;
                if ((i == kPitchEnvStartSlot || i == kPitchEnvEndSlot) && expected == 0.0f &&
                    want[kPitchEnvTimeSlot] == 0.0f && played.sound[kPitchEnvTimeSlot] == 0.0 &&
                    played.sound[i] != 0.0)
                    expected = i == kPitchEnvStartSlot ? Membrum::PadConfig{}.tsPitchEnvStart
                                                       : Membrum::PadConfig{}.tsPitchEnvEnd;
                const double d = std::abs(played.sound[i] - static_cast<double>(expected));
                worst = std::max(worst, d);
                if (d > 1e-6)
                {
                    ++mismatches;
                    UNSCOPED_INFO("pad " << p << " sound[" << i << "] plays " << played.sound[i]
                                  << ", was " << expected);
                }
            }
            const double dc = std::abs(played.couplingAmount - static_cast<double>(want[59]));
            worst = std::max(worst, dc);
            if (dc > 1e-6)
                ++mismatches;
        }
        INFO("worst field difference " << worst);
        CHECK(mismatches == 0);
        CHECK(nonNeutral == ref.nonNeutralMacros);
        CHECK(kept == ref.keptMacros);
        totalNonNeutral += nonNeutral;
        totalKept += kept;
    }
    CHECK(totalNonNeutral == 281);
    CHECK(totalKept == 133);
}

// ------------------------------------------------------------------------------
// Fix plan T3.3 (MB-183): the coupling categories (Kick -> Snare carries Snare
// Buzz, Tom -> Tom carries Tom Resonance) follow what each factory pad is. The
// snares at note 38 (and Jazz Brushes 39 / 40, 808 40) are Snare whatever their
// exciter, the kicks at note 36 are Kick, and the congas, bongos, timbales and
// tablas of the three hand-drum kits are Tom, except a pad whose pitch envelope
// settles at or below the kick threshold (a bass drum of that kit; printed).
// ------------------------------------------------------------------------------
TEST_CASE("Factory kits: PadCategory matches each pad's role", "[preset][pad_category]")
{
    using Membrum::PadCategory;
    const auto root = factoryPresetRoot();
    REQUIRE(!root.empty());

    struct Expected
    {
        const char* kit;
        int note;
        PadCategory category;
    };
    constexpr std::array<Expected, 14> kExplicit{{
        {"Acoustic Studio Kit", 38, PadCategory::Snare}, {"Jazz Brushes", 38, PadCategory::Snare},
        {"Orchestral", 38, PadCategory::Snare},          {"Rock Big Room", 38, PadCategory::Snare},
        {"Vintage Wood", 38, PadCategory::Snare},        {"808 Electronic Kit", 38, PadCategory::Snare},
        {"909 Drum Machine", 38, PadCategory::Snare},    {"LinnDrum CR-78", 38, PadCategory::Snare},
        {"Trap Modern", 38, PadCategory::Snare},         {"Jazz Brushes", 39, PadCategory::Snare},
        {"Jazz Brushes", 40, PadCategory::Snare},        {"808 Electronic Kit", 40, PadCategory::Snare},
        {"Latin Perc", 41, PadCategory::Tom},            {"Latin Perc", 42, PadCategory::Tom},
    }};
    std::array<bool, kExplicit.size()> seen{};

    int kits = 0;
    int kicks = 0;
    int handDrumPads = 0;
    for (const char* category : {"Acoustic", "Electronic", "Percussive", "Unnatural"})
    {
        const auto dir = root / category;
        INFO("category folder " << dir.string());
        REQUIRE(std::filesystem::is_directory(dir));
        for (const auto& entry : std::filesystem::directory_iterator(dir))
        {
            if (!entry.is_regular_file() || entry.path().extension() != ".vstpreset")
                continue;
            ++kits;
            const std::string kitName = entry.path().stem().string();
            const KitSnapshot kit = loadKitPresetFile(entry.path());
            const bool kickKit = std::string(category) == "Acoustic" ||
                                 std::string(category) == "Electronic";
            const bool handDrumKit =
                kitName == "Hand Drums" || kitName == "Latin Perc" || kitName == "Tabla";

            for (int p = 0; p < Membrum::kNumPads; ++p)
            {
                const auto& snap = kit.pads[static_cast<std::size_t>(p)];
                if (snap.sound[Membrum::kSlotEnabled] < 0.5)
                    continue; // disabled pad
                Membrum::PadConfig base;
                Membrum::State::applyPadSnapshot(snap, base);
                const auto cfg = Membrum::applyMacroOffsets(base);
                const PadCategory got = Membrum::classifyPad(cfg);
                const int note = p + 36;
                const bool membrane = cfg.bodyModel == Membrum::BodyModelType::Membrane;
                INFO(kitName << " note " << note << ": exciter "
                     << static_cast<int>(cfg.exciterType) << ", pitch env time "
                     << cfg.tsPitchEnvTime << ", end "
                     << 20.0 * std::pow(100.0, static_cast<double>(cfg.tsPitchEnvEnd))
                     << " Hz, noise mix " << cfg.noiseLayerMix << ", noise gain "
                     << cfg.noiseLayerGain << ", wire coupling " << cfg.wireCoupling
                     << " -> category " << static_cast<int>(got));

                bool isExplicit = false;
                for (std::size_t e = 0; e < kExplicit.size(); ++e)
                {
                    if (kitName == kExplicit[e].kit && note == kExplicit[e].note)
                    {
                        CHECK(membrane);
                        CHECK(got == kExplicit[e].category);
                        seen[e] = true;
                        isExplicit = true;
                    }
                }
                if (isExplicit || !membrane)
                    continue;

                if (kickKit && note == 36)
                {
                    CHECK(got == PadCategory::Kick);
                    ++kicks;
                }
                else if (handDrumKit)
                {
                    ++handDrumPads;
                    const bool endsAtKickPitch = cfg.tsPitchEnvTime > 0.0f &&
                                                 cfg.tsPitchEnvEnd <= Membrum::kKickEndNorm;
                    if (got == PadCategory::Kick && endsAtKickPitch)
                        WARN("exception (bass drum of the kit): " << kitName << " note "
                             << note << " classifies Kick");
                    else
                        CHECK(got == PadCategory::Tom);
                }
            }
        }
    }
    CHECK(kits == 20);
    CHECK(kicks == 10);      // every Acoustic and Electronic kit has a Membrane kick at 36
    CHECK(handDrumPads > 0);
    for (std::size_t e = 0; e < kExplicit.size(); ++e)
    {
        INFO(kExplicit[e].kit << " note " << kExplicit[e].note << " is an enabled pad");
        CHECK(seen[e]);
    }
}

// ------------------------------------------------------------------------------
// Phase 8C: one-shot regenerator. Rebuilds the Acoustic / Electronic /
// Experimental kit presets straight from `DefaultKit::apply` so pad-level
// edits (e.g. Phase 8C noise/click rebalance, airLoading defaults) take
// effect without hand-editing the binary blobs. Hidden behind tag.
// ------------------------------------------------------------------------------
TEST_CASE("Factory kit presets: regenerate from DefaultKit::apply (hidden)",
          "[.regen_factory_presets]")
{
    const auto root = factoryPresetRoot();
    REQUIRE(!root.empty());

    std::array<Membrum::PadConfig, Membrum::kNumPads> pads;
    Membrum::DefaultKit::apply(pads);

    Membrum::State::KitSnapshot kit;
    for (int i = 0; i < Membrum::kNumPads; ++i)
        kit.pads[static_cast<std::size_t>(i)] =
            Membrum::State::toPadSnapshot(pads[static_cast<std::size_t>(i)]);

    // Write the freshly-generated kit to every known factory .vstpreset.
    int regenerated = 0;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root))
    {
        if (!entry.is_regular_file() || entry.path().extension() != ".vstpreset")
            continue;
        MemoryStream dst;
        REQUIRE(Membrum::State::writeKitBlob(&dst, kit) == kResultOk);
        const std::string name   = entry.path().stem().string();
        const std::string subcat = entry.path().parent_path().filename().string();
        REQUIRE(Membrum::Preset::writePresetFile(entry.path(), &dst, name, subcat));
        ++regenerated;
    }
    WARN("regenerated " << regenerated << " factory preset file(s) from DefaultKit");
    CHECK(regenerated >= 3);
}
