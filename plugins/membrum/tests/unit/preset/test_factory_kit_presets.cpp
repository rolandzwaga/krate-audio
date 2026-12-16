// ==============================================================================
// Factory kit preset round-trip test.
//
// Every resources/presets/**/*.vstpreset file must:
//   1. Parse through the standard VST3 PresetFile loader.
//   2. Carry Membrum's processor UID.
//   3. Hold a component-state chunk that reads + round-trips bit-exact
//      through readComponentState / writeKitBlob.
//
// Earlier revisions shipped raw KitSnapshot blobs with a .memkit extension.
// Those are not VST3 presets (the shared PresetBrowserView scans only
// .vstpreset files) and have been converted via tools/convert-memkit.js.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "dsp/bodies/body_damping_encoding.h"
#include "dsp/macro_offsets.h"
#include "dsp/pad_category.h"
#include "dsp/pad_config.h"
#include "plugin_ids.h"
#include "preset/membrum_preset_config.h"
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

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using namespace Steinberg::Vst;
using Membrum::State::KitSnapshot;
using Membrum::State::readComponentState;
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
    // MEMBRUM_RESOURCES_DIR is the compile definition of membrum_tests (tests/CMakeLists.txt).
    return std::filesystem::path(MEMBRUM_RESOURCES_DIR) / "presets" / "Kit Presets";
}

} // namespace

TEST_CASE("Factory kit presets: every .vstpreset under resources/ parses as a "
          "VST3 preset and round-trips through the state codec",
          "[membrum][preset][factory][kit_preset]")
{
    const auto root = factoryPresetRoot();
    REQUIRE(std::filesystem::is_directory(root));

    const auto subcategories = Membrum::kitPresetConfig().subcategoryNames;
    std::vector<int> perFolder(subcategories.size(), 0);
    std::vector<std::vector<std::uint8_t>> componentStates;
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
        REQUIRE(readComponentState(&componentStream, kit) == kResultOk);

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

        // The kit sits in one of the four fixed category folders and its MetaInfo
        // names that folder as its MusicalCategory.
        const std::string folder = entry.path().parent_path().filename().string();
        const auto sub = std::find(subcategories.begin(), subcategories.end(), folder);
        CHECK(entry.path().parent_path().parent_path() == root);
        CHECK(sub != subcategories.end());
        if (sub != subcategories.end())
            ++perFolder[static_cast<std::size_t>(sub - subcategories.begin())];

        const auto* metaEntry = pf.getEntry(kMetaInfo);
        REQUIRE(metaEntry != nullptr);
        std::string metaXml(static_cast<std::size_t>(metaEntry->size), 0);
        presetStream->seek(metaEntry->offset, IBStream::kIBSeekSet, nullptr);
        int32 metaGot = 0;
        REQUIRE(presetStream->read(metaXml.data(), static_cast<int32>(metaXml.size()), &metaGot) == kResultOk);
        CHECK(metaGot == static_cast<int32>(metaXml.size()));
        CHECK(metaXml.find("MusicalCategory\" value=\"" + folder + "\"") != std::string::npos);

        componentStates.push_back(componentBytes);
        ++count;
    }

    // 20 factory kits, 5 in each of the four fixed category folders, nothing elsewhere.
    CHECK(count == 20);
    for (std::size_t i = 0; i < subcategories.size(); ++i)
    {
        INFO("category folder " << subcategories[i]);
        CHECK(perFolder[i] == 5);
    }

    // Twenty distinct kits: no two component-state chunks are byte-identical. Compared
    // pairwise: std::sort on byte vectors trips GCC 13's -Wstringop-overread false positive.
    for (std::size_t a = 0; a < componentStates.size(); ++a)
        for (std::size_t b = a + 1; b < componentStates.size(); ++b)
        {
            INFO("component states " << a << " and " << b);
            CHECK(componentStates[a] != componentStates[b]);
        }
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
// reached the sound (MB-084). Fix plan T5.14: three Vintage Wood macros whose
// base T5.14's restored fields make reproducible are kept (136 kept, 145 reset,
// Brightness 58); every pad still plays the fields below.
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
    {"Acoustic", "Vintage Wood", 25, 14}, {"Electronic", "808 Electronic Kit", 3, 0},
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
// Fix plan T5.14: the Hand Drums udu (pad 13) sits about 4 semitones under the
// djembe bass (46), its pitch envelope 118 -> 66 Hz (slots 11, 12; was 149 -> 85).
// Fix plan T5.14 round 2 (the generator's kKitRestoreKnobs): the Mallet /
// Membrane toms' filter envelope (amount 8, decay 16), Feedback Amount (31) on
// Chaos Engine 37, Drone and Sustain 45 / 47, and Chaos Engine 39's Drive (9).
// Fix plan T8.7 (user ruling 2026-11-28, on the retirement fourth stop): the
// Orchestral gong (pad 13) is struck at 0.35 (slot 3, was 0.60), a lower
// onset crest that the tail-relative auto-release no longer cuts early.
// NOLINTBEGIN(modernize-use-designated-initializers) -- table rows
constexpr std::array<RuledEdit, 151> kRuledEdits{{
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
    {"Hand Drums", 13, 11, 0.385426015f},
    {"Hand Drums", 13, 12, 0.259256959f},
    {"Acoustic Studio Kit", 7, 8, 1.0f},
    {"Acoustic Studio Kit", 7, 16, 0.45f},
    {"Rock Big Room", 5, 8, 1.0f},
    {"Rock Big Room", 5, 16, 0.60f},
    {"Vintage Wood", 7, 8, 1.0f},
    {"Vintage Wood", 7, 16, 0.45f},
    {"808 Electronic Kit", 5, 8, 1.0f},
    {"808 Electronic Kit", 5, 16, 0.45f},
    {"Chaos Engine", 1, 31, 0.75f},
    {"Chaos Engine", 3, 9, 0.0f},
    {"Drone and Sustain", 9, 31, 1.0f},
    {"Drone and Sustain", 11, 31, 1.0f},
    {"Orchestral", 13, 3, 0.35f},
}};
// NOLINTEND(modernize-use-designated-initializers)

// Fix plan T5.14 (the phase-5 kit review rulings, 2026-11-25): every pad the
// generator's kKitRestores moved back toward its pre-audit level, ring and
// brightness, with the fields it now plays (macro offsets folded in): Level
// (slot 4, after the limiter-headroom trims, which it replaces here), String
// Decay (2), tone-shaper cutoff (6), noise mix (34), noise decay (37), click mix
// (39), click brightness (41), and the body damping law in the v5 absolute
// encoding (42, 43). -1 keeps the fixture or an earlier row.
// Fix plan T8.7 (user ruling 2026-11-28, on the retirement fourth stop): the
// Drone and Sustain 27 row also plays its 0.85 ring (String Decay 2, noise
// decay 37), so its tail retires before 7 s.
struct RestoredPad
{
    const char* kit;
    int pad;
    float level, decay, cutoff, noiseMix, noiseDecay, click, clickBright, b1, b3;
};

// NOLINTBEGIN(modernize-use-designated-initializers,modernize-use-std-numbers) -- generated table
// (played values read from the regenerated kits); a value near a std::numbers constant is a coincidence
constexpr std::array<RestoredPad, 299> kRestoredPads{{
{"Acoustic Studio Kit", 0, 0.644790947f, -1.0f, -1.0f, -1.0f, 0.168005392f, -1.0f, -1.0f, 0.15127486f, 0.486674637f},
    {"Acoustic Studio Kit", 1, 1.0f, -1.0f, -1.0f, -1.0f, 0.200014681f, 0.949999988f, 1.0f, 0.667958617f, 0.158478513f},
    {"Acoustic Studio Kit", 2, 0.899058223f, -1.0f, -1.0f, 0.449999988f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Acoustic Studio Kit", 3, 0.613889217f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Acoustic Studio Kit", 4, 1.0f, -1.0f, -1.0f, -1.0f, 0.144209906f, 0.980000019f, 1.0f, 1.02880359f, 0.163934723f},
    {"Acoustic Studio Kit", 5, 0.387337893f, -1.0f, 0.440739751f, -1.0f, 0.26674363f, -1.0f, -1.0f, 0.0647672191f, 0.174825072f},
    {"Acoustic Studio Kit", 6, 0.649131238f, -1.0f, -1.0f, -1.0f, 0.0446508527f, 0.479999989f, -1.0f, 0.710843563f, 0.0f},
    {"Acoustic Studio Kit", 7, 0.635462582f, -1.0f, 0.289939404f, -1.0f, 0.277121246f, -1.0f, -1.0f, 0.0615573525f, 0.166666687f},
    {"Acoustic Studio Kit", 8, 0.613068402f, -1.0f, -1.0f, -1.0f, 0.0444508791f, -1.0f, -1.0f, 0.56293124f, 0.0f},
    {"Acoustic Studio Kit", 9, 0.713000774f, -1.0f, -1.0f, -1.0f, 0.254510432f, 0.800000012f, 0.850000024f, 0.0687534288f, 0.184956968f},
    {"Acoustic Studio Kit", 10, 0.498118311f, -1.0f, 0.365848124f, -1.0f, 0.663685203f, -1.0f, -1.0f, 0.355341047f, 0.0f},
    {"Acoustic Studio Kit", 11, 0.566356599f, -1.0f, 0.929153502f, -1.0f, 0.270755708f, -1.0f, -1.0f, 0.0635080189f, 0.171624616f},
    {"Acoustic Studio Kit", 12, 0.729608655f, -1.0f, -1.0f, -1.0f, 0.257435918f, 0.800000012f, 1.0f, 0.067779623f, 0.182481885f},
    {"Acoustic Studio Kit", 13, 0.736770928f, -1.0f, -1.0f, -1.0f, 0.927843869f, -1.0f, -1.0f, 0.0668766052f, 8.85850386e-05f},
    {"Acoustic Studio Kit", 14, 0.713000774f, -1.0f, -1.0f, -1.0f, 0.252897948f, 0.730000019f, -1.0f, 0.069295831f, 0.186335325f},
    {"Acoustic Studio Kit", 15, 0.817207813f, -1.0f, 0.823274016f, -1.0f, 0.932460606f, -1.0f, -1.0f, 0.0772604719f, 0.0f},
    {"Acoustic Studio Kit", 17, 0.402005255f, -1.0f, 0.96697104f, -1.0f, 0.781348705f, -1.0f, -1.0f, 0.0593940057f, 0.0f},
    {"Acoustic Studio Kit", 18, 0.849633694f, -1.0f, -1.0f, -1.0f, 0.268256873f, -1.0f, -1.0f, 0.463595122f, 0.0f},
    {"Acoustic Studio Kit", 19, 0.881247759f, -1.0f, -1.0f, -1.0f, 0.565983057f, -1.0f, -1.0f, 0.0591606162f, 0.000116865078f},
    {"Acoustic Studio Kit", 20, 1.0f, -1.0f, -1.0f, -1.0f, 0.0f, -1.0f, -1.0f, 1.2128998f, 0.0f},
    {"Acoustic Studio Kit", 22, 0.638407588f, -1.0f, -1.0f, -1.0f, 0.0499102511f, -1.0f, -1.0f, 0.693737268f, 0.0629719943f},
    {"Acoustic Studio Kit", 23, 0.896050513f, -1.0f, -1.0f, -1.0f, 0.878502369f, -1.0f, -1.0f, 0.0938340351f, 0.0f},
    {"Acoustic Studio Kit", 24, 1.0f, -1.0f, -1.0f, -1.0f, 0.260843247f, 0.879999995f, 1.0f, 0.47983557f, 0.0958083794f},
    {"Acoustic Studio Kit", 25, 1.0f, -1.0f, -1.0f, -1.0f, 0.266236871f, 0.870000005f, 0.879999995f, 0.44460094f, 0.0934578255f},
    {"Acoustic Studio Kit", 26, 1.0f, -1.0f, 0.89131397f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Acoustic Studio Kit", 27, 1.0f, -1.0f, 0.931496024f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Acoustic Studio Kit", 28, 1.0f, -1.0f, -1.0f, -1.0f, 0.0599139966f, 0.910000026f, 1.0f, 1.51869094f, 0.302114666f},
    {"Jazz Brushes", 1, 1.0f, -1.0f, -1.0f, -1.0f, 0.168198258f, 0.879999995f, 1.0f, 0.920784295f, 0.183486104f},
    {"Jazz Brushes", 2, 0.594001889f, -1.0f, 0.365646482f, -1.0f, 0.520258248f, -1.0f, -1.0f, 0.344626278f, 0.0458714403f},
    {"Jazz Brushes", 3, 0.377912879f, -1.0f, 0.999998629f, -1.0f, 0.471004039f, 0.600000024f, 1.0f, 0.457716614f, 0.114285886f},
    {"Jazz Brushes", 6, 0.391299158f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Jazz Brushes", 8, 0.351018369f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Jazz Brushes", 10, 0.515832722f, -1.0f, -1.0f, -1.0f, 0.700992405f, -1.0f, -1.0f, 0.793129265f, 0.287769794f},
    {"Jazz Brushes", 13, 0.859471977f, -1.0f, 0.942671716f, -1.0f, 0.864968836f, -1.0f, -1.0f, 0.092577599f, 0.0f},
    {"Jazz Brushes", 15, 0.489889383f, -1.0f, -1.0f, -1.0f, 0.559015155f, -1.0f, -1.0f, 0.483925909f, 0.362318754f},
    {"Jazz Brushes", 16, 1.0f, -1.0f, 0.817262173f, -1.0f, 0.414584845f, -1.0f, -1.0f, 0.104548007f, 0.0f},
    {"Jazz Brushes", 17, 0.78178978f, -1.0f, -1.0f, -1.0f, 0.393788904f, -1.0f, -1.0f, 0.152774051f, 0.0f},
    {"Jazz Brushes", 18, 0.721256912f, -1.0f, -1.0f, -1.0f, 0.834322214f, 0.600000024f, 1.0f, 0.299118012f, 0.0f},
    {"Jazz Brushes", 19, 1.0f, -1.0f, -1.0f, -1.0f, 0.233733743f, 0.949999988f, 1.0f, 0.571310997f, 0.135685131f},
    {"Jazz Brushes", 20, 1.0f, -1.0f, -1.0f, -1.0f, 0.0583974868f, -1.0f, -1.0f, 0.731729209f, 0.0f},
    {"Orchestral", 0, 1.0f, -1.0f, -1.0f, -1.0f, 0.162913784f, -1.0f, -1.0f, 0.143096685f, 0.118623964f},
    {"Orchestral", 1, 0.288468271f, -1.0f, -1.0f, -1.0f, 0.78225553f, -1.0f, -1.0f, 0.069776386f, 0.0f},
    {"Orchestral", 2, 1.0f, -1.0f, 0.868985116f, 0.300000012f, 0.552804708f, -1.0f, -1.0f, 0.611992002f, 0.296150237f},
    {"Orchestral", 3, 1.0f, -1.0f, -1.0f, -1.0f, 0.190877691f, 0.899999976f, 1.0f, 0.911712885f, 0.330578864f},
    {"Orchestral", 4, 0.775323033f, -1.0f, 0.371314436f, -1.0f, 0.392397672f, -1.0f, -1.0f, 0.0468523316f, 0.717079461f},
    {"Orchestral", 5, 0.974571824f, -1.0f, 0.736505032f, -1.0f, 0.155045271f, -1.0f, -1.0f, 0.123924986f, 0.123001225f},
    {"Orchestral", 6, 0.664341986f, -1.0f, 0.58178705f, -1.0f, 1.0f, -1.0f, -1.0f, 0.022592837f, 0.0f},
    {"Orchestral", 7, 1.0f, -1.0f, -1.0f, -1.0f, 0.171747252f, -1.0f, -1.0f, 0.137232319f, 0.113895163f},
    {"Orchestral", 8, 0.703706682f, -1.0f, 0.513142645f, -1.0f, 0.257249624f, -1.0f, -1.0f, 0.143349931f, 0.0f},
    {"Orchestral", 9, 1.0f, -1.0f, 0.956801295f, -1.0f, 0.170507118f, -1.0f, -1.0f, 0.16095075f, 0.114547521f},
    {"Orchestral", 10, 0.94914484f, -1.0f, -1.0f, -1.0f, 0.884615839f, -1.0f, -1.0f, 0.406816483f, 0.0f},
    {"Orchestral", 11, 1.0f, -1.0f, 0.742628872f, -1.0f, 0.179759189f, -1.0f, -1.0f, 0.187000424f, 0.109769374f},
    {"Orchestral", 12, 1.0f, -1.0f, 0.371314436f, -1.0f, 0.164453849f, -1.0f, -1.0f, 0.224506974f, 0.11778567f},
    {"Orchestral", 13, 0.997272491f, -1.0f, 0.802180052f, -1.0f, 0.984683812f, -1.0f, -1.0f, 0.0138132339f, 0.0f},
    {"Orchestral", 14, 1.0f, -1.0f, 0.834596872f, -1.0f, 0.196938455f, -1.0f, -1.0f, 0.213038743f, 0.101419747f},
    {"Orchestral", 15, 0.982499838f, -1.0f, 0.832770169f, -1.0f, 0.927152991f, -1.0f, -1.0f, 0.225377008f, 0.0f},
    {"Orchestral", 16, 1.0f, -1.0f, 0.555425406f, -1.0f, 0.241830721f, -1.0f, -1.0f, 0.0535212681f, 0.0f},
    {"Orchestral", 17, 0.836242974f, -1.0f, 0.48816061f, -1.0f, 0.274695009f, -1.0f, -1.0f, 0.0454401821f, 0.0f},
    {"Orchestral", 18, 1.0f, -1.0f, -1.0f, -1.0f, -1.0f, 0.980000019f, 1.0f, -1.0f, -1.0f},
    {"Orchestral", 19, 0.807963431f, -1.0f, 0.366015375f, -1.0f, 0.826879859f, -1.0f, -1.0f, 0.200673684f, 0.0f},
    {"Orchestral", 23, 1.0f, 0.221029997f, 0.954043806f, -1.0f, 0.0f, -1.0f, -1.0f, 0.300000072f, 0.200000033f},
    {"Rock Big Room", 1, 1.0f, -1.0f, -1.0f, -1.0f, 0.200014681f, 0.939999998f, 1.0f, 0.667958617f, 0.158478513f},
    {"Rock Big Room", 2, -1.0f, -1.0f, 0.729828835f, -1.0f, 0.580348909f, -1.0f, -1.0f, 0.434258819f, 0.347826093f},
    {"Rock Big Room", 3, 0.593048215f, -1.0f, -1.0f, -1.0f, 0.59687984f, -1.0f, -1.0f, 0.723476887f, 0.333704054f},
    {"Rock Big Room", 4, 1.0f, -1.0f, -1.0f, -1.0f, 0.142139643f, 0.980000019f, 1.0f, 0.596002996f, 0.357142627f},
    {"Rock Big Room", 5, 0.456477016f, -1.0f, 0.371314436f, -1.0f, 0.230767205f, -1.0f, -1.0f, 0.077161476f, 0.206327334f},
    {"Rock Big Room", 6, 0.414089859f, -1.0f, -1.0f, -1.0f, 0.0574359074f, -1.0f, -1.0f, 0.609142125f, 0.0f},
    {"Rock Big Room", 7, 0.555160999f, -1.0f, -1.0f, -1.0f, 0.24798736f, 0.819999993f, 1.0f, 0.0709725767f, 0.190597162f},
    {"Rock Big Room", 8, 0.584917486f, -1.0f, -1.0f, -1.0f, 0.0263766516f, -1.0f, -1.0f, 0.795514584f, 0.0f},
    {"Rock Big Room", 9, 0.581324875f, -1.0f, 0.465979993f, -1.0f, 0.266236871f, -1.0f, -1.0f, 0.0649279356f, 0.175233766f},
    {"Rock Big Room", 10, 0.695175707f, -1.0f, 0.973200321f, -1.0f, 0.573226154f, -1.0f, -1.0f, 0.33989355f, 0.0f},
    {"Rock Big Room", 11, 0.690905929f, -1.0f, 0.410149634f, -1.0f, 0.271499783f, -1.0f, -1.0f, 0.0632770583f, 0.171037614f},
    {"Rock Big Room", 12, 0.784185708f, -1.0f, -1.0f, -1.0f, 0.260322511f, 0.819999993f, 0.99000001f, 0.0668315738f, 0.180072054f},
    {"Rock Big Room", 13, 0.937766254f, -1.0f, 0.965692341f, -1.0f, 0.729042947f, -1.0f, -1.0f, 0.0664862171f, 8.80953885e-05f},
    {"Rock Big Room", 14, -1.0f, -1.0f, -1.0f, -1.0f, 0.27663818f, -1.0f, -1.0f, 0.0617033802f, 0.167037681f},
    {"Rock Big Room", 15, 0.521308243f, -1.0f, 0.839065313f, -1.0f, 0.840778887f, -1.0f, -1.0f, 0.103960253f, 5.26877375e-05f},
    {"Rock Big Room", 17, 0.845462978f, -1.0f, -1.0f, -1.0f, 0.149670273f, 0.720000029f, 1.0f, 0.0975967497f, 0.00012699423f},
    {"Rock Big Room", 18, 1.0f, -1.0f, -1.0f, -1.0f, -1.0f, 0.730000019f, -1.0f, -1.0f, -1.0f},
    {"Rock Big Room", 20, 0.706694543f, -1.0f, 0.971447706f, -1.0f, 0.267249227f, -1.0f, -1.0f, 0.465770066f, 0.0f},
    {"Vintage Wood", 1, 1.0f, -1.0f, -1.0f, -1.0f, 0.0944158658f, 0.910000026f, 1.0f, 1.16612816f, 0.257731646f},
    {"Vintage Wood", 2, -1.0f, -1.0f, 0.71734947f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Vintage Wood", 3, 1.0f, -1.0f, -1.0f, -1.0f, 0.138346806f, 0.910000026f, 1.0f, 0.951807022f, 0.210526094f},
    {"Vintage Wood", 5, 0.454040498f, -1.0f, 0.961220503f, -1.0f, 0.265219808f, -1.0f, -1.0f, 0.0652516037f, 0.176056489f},
    {"Vintage Wood", 6, 0.400251061f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Vintage Wood", 7, 0.49214673f, -1.0f, 0.32499066f, -1.0f, 0.251001447f, -1.0f, -1.0f, 0.069938913f, 0.187969998f},
    {"Vintage Wood", 8, 0.361337781f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Vintage Wood", 9, 0.515340865f, -1.0f, 0.440739751f, -1.0f, 0.242397681f, -1.0f, -1.0f, 0.0729279369f, 0.195567101f},
    {"Vintage Wood", 10, 0.470254004f, -1.0f, -1.0f, -1.0f, 0.379015177f, -1.0f, -1.0f, 0.36315307f, 0.0f},
    {"Vintage Wood", 11, 0.641349256f, -1.0f, 0.440739751f, -1.0f, 0.268005401f, -1.0f, -1.0f, 0.0643687174f, 0.173812315f},
    {"Vintage Wood", 12, 0.671575129f, -1.0f, -1.0f, -1.0f, 0.270507127f, -1.0f, -1.0f, 0.0635853782f, 0.171821296f},
    {"Vintage Wood", 14, 0.703225493f, -1.0f, -1.0f, -1.0f, 0.27566877f, -1.0f, -1.0f, 0.0619974248f, 0.167785004f},
    {"Vintage Wood", 15, 0.817207813f, -1.0f, 0.823274016f, -1.0f, 0.932460606f, -1.0f, -1.0f, 0.0772604719f, 0.0f},
    {"Vintage Wood", 17, 1.0f, -1.0f, -1.0f, -1.0f, 0.241546676f, 0.850000024f, 0.819999993f, 0.524800897f, 0.0f},
    {"808 Electronic Kit", 0, 0.784185708f, -1.0f, -1.0f, -1.0f, 0.262656033f, -1.0f, -1.0f, 0.475813091f, 0.47505933f},
    {"808 Electronic Kit", 1, 1.0f, -1.0f, -1.0f, -1.0f, 0.189798251f, 0.939999998f, 1.0f, 0.833219826f, 0.0996677205f},
    {"808 Electronic Kit", 2, -1.0f, -1.0f, 0.779172659f, -1.0f, 0.376879841f, -1.0f, -1.0f, 0.20067364f, 0.0556173958f},
    {"808 Electronic Kit", 3, 0.612483799f, -1.0f, -1.0f, -1.0f, 0.52952069f, -1.0f, -1.0f, 0.714682877f, 0.329670578f},
    {"808 Electronic Kit", 4, -1.0f, -1.0f, 0.793637335f, -1.0f, 0.349592298f, -1.0f, -1.0f, 0.156556442f, 0.0436299704f},
    {"808 Electronic Kit", 5, 1.0f, -1.0f, 0.299940169f, -1.0f, 0.481065691f, -1.0f, -1.0f, 0.138863176f, 0.137362704f},
    {"808 Electronic Kit", 6, 0.716244459f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"808 Electronic Kit", 7, 1.0f, -1.0f, -1.0f, -1.0f, 0.512398005f, 0.49000001f, -1.0f, 0.17911844f, 0.118906006f},
    {"808 Electronic Kit", 8, 0.525245905f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"808 Electronic Kit", 9, 1.0f, -1.0f, -1.0f, -1.0f, 0.507699907f, 0.370000005f, -1.0f, 0.243877128f, 0.121506758f},
    {"808 Electronic Kit", 10, 0.325336277f, -1.0f, 0.451349497f, -1.0f, 0.630833685f, -1.0f, -1.0f, 0.274423689f, 0.0f},
    {"808 Electronic Kit", 11, 1.0f, -1.0f, 0.371314436f, -1.0f, 0.512139618f, -1.0f, -1.0f, 0.298384041f, 0.119047672f},
    {"808 Electronic Kit", 12, 1.0f, -1.0f, 0.617086112f, -1.0f, 0.522487938f, -1.0f, -1.0f, 0.363766164f, 0.113507502f},
    {"808 Electronic Kit", 13, 0.822428286f, -1.0f, -1.0f, -1.0f, 0.569109619f, -1.0f, -1.0f, 0.0888954997f, 0.000116070267f},
    {"808 Electronic Kit", 14, 1.0f, -1.0f, 0.80991745f, -1.0f, 0.521004021f, -1.0f, -1.0f, 0.480573803f, 0.114285722f},
    {"808 Electronic Kit", 15, 0.504090965f, -1.0f, -1.0f, -1.0f, 0.591098607f, -1.0f, -1.0f, 0.142817661f, 0.0f},
    {"808 Electronic Kit", 20, 1.0f, -1.0f, 0.840814769f, -1.0f, 0.0f, -1.0f, -1.0f, 0.92974782f, 0.0f},
    {"808 Electronic Kit", 21, 0.641961396f, -1.0f, -1.0f, -1.0f, 0.425254196f, 0.680000007f, 1.0f, 0.109689184f, 0.000142131874f},
    {"808 Electronic Kit", 23, 0.676178336f, -1.0f, -1.0f, -1.0f, 0.274206489f, -1.0f, -1.0f, 0.450956911f, 0.0f},
    {"909 Drum Machine", 2, 0.954992592f, -1.0f, -1.0f, -1.0f, 0.43451044f, -1.0f, -1.0f, 0.469493359f, 0.246609211f},
    {"909 Drum Machine", 4, 1.0f, -1.0f, -1.0f, -1.0f, 0.191594347f, 0.980000019f, 1.0f, 0.826323271f, 0.494234025f},
    {"909 Drum Machine", 5, 1.0f, -1.0f, -1.0f, -1.0f, 0.201728553f, 0.730000019f, 1.0f, 0.662675917f, 0.283018857f},
    {"909 Drum Machine", 6, 0.44908908f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"909 Drum Machine", 7, 1.0f, -1.0f, -1.0f, -1.0f, 0.216892183f, 0.379999995f, -1.0f, 0.52973181f, 0.263929486f},
    {"909 Drum Machine", 8, 0.369310528f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"909 Drum Machine", 9, 1.0f, -1.0f, -1.0f, -1.0f, 0.275425732f, -1.0f, -1.0f, 0.33642754f, 0.20156765f},
    {"909 Drum Machine", 10, 0.433842897f, -1.0f, -1.0f, -1.0f, 0.346880883f, -1.0f, -1.0f, 0.384254813f, 0.0f},
    {"909 Drum Machine", 11, 1.0f, -1.0f, -1.0f, -1.0f, 0.267501563f, 0.819999993f, 1.0f, 0.465224445f, 0.813008189f},
    {"909 Drum Machine", 12, 1.0f, -1.0f, 0.852502406f, -1.0f, 0.0f, -1.0f, -1.0f, 0.92974782f, 0.0f},
    {"909 Drum Machine", 13, 0.807853281f, -1.0f, -1.0f, -1.0f, 0.5401209f, -1.0f, -1.0f, 0.0803265944f, 0.000105446023f},
    {"909 Drum Machine", 14, 0.971253276f, -1.0f, 0.843826294f, -1.0f, 0.880971551f, -1.0f, -1.0f, 0.0990091115f, 0.0f},
    {"909 Drum Machine", 15, 0.598541975f, -1.0f, -1.0f, -1.0f, 0.52952069f, -1.0f, -1.0f, 0.714682877f, 0.329670578f},
    {"LinnDrum CR-78", 1, 1.0f, -1.0f, -1.0f, -1.0f, 0.170969546f, 0.980000019f, 1.0f, 0.909056604f, 0.54347831f},
    {"LinnDrum CR-78", 3, 0.634007812f, -1.0f, -1.0f, -1.0f, 0.496879846f, -1.0f, -1.0f, 0.723476887f, 0.333704054f},
    {"LinnDrum CR-78", 5, 1.0f, -1.0f, -1.0f, -1.0f, 0.224709705f, 0.379999995f, -1.0f, 0.454280972f, 0.282885313f},
    {"LinnDrum CR-78", 6, 0.421791703f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"LinnDrum CR-78", 7, 1.0f, -1.0f, 0.969494998f, -1.0f, 0.273226142f, -1.0f, -1.0f, 0.362518013f, 0.226244479f},
    {"LinnDrum CR-78", 8, 0.39166373f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"LinnDrum CR-78", 9, 1.0f, -1.0f, -1.0f, -1.0f, 0.270507127f, -1.0f, -1.0f, 0.367136449f, 0.229094923f},
    {"LinnDrum CR-78", 10, 0.512977183f, -1.0f, -1.0f, -1.0f, 0.339015156f, -1.0f, -1.0f, 0.363153189f, 0.0f},
    {"LinnDrum CR-78", 11, 1.0f, -1.0f, -1.0f, -1.0f, 0.246325523f, -1.0f, -1.0f, 0.41085723f, 0.256082028f},
    {"LinnDrum CR-78", 12, 1.0f, -1.0f, -1.0f, -1.0f, 0.220053047f, 0.769999981f, -1.0f, 0.464215249f, 0.289017558f},
    {"LinnDrum CR-78", 13, 0.881247759f, -1.0f, -1.0f, -1.0f, 0.517501593f, -1.0f, -1.0f, 0.0703347698f, 9.28913578e-05f},
    {"LinnDrum CR-78", 14, 1.0f, -1.0f, -1.0f, -1.0f, 0.21910961f, 0.769999981f, 0.819999993f, 0.466253966f, 0.290275872f},
    {"LinnDrum CR-78", 15, 1.0f, -1.0f, 0.755723894f, -1.0f, 0.870921791f, -1.0f, -1.0f, 0.103889264f, 0.0f},
    {"LinnDrum CR-78", 16, 0.928781092f, -1.0f, 0.970563412f, -1.0f, 0.0553122014f, -1.0f, -1.0f, 0.676593482f, 0.0f},
    {"LinnDrum CR-78", 17, 1.0f, -1.0f, -1.0f, -1.0f, 0.166598633f, -1.0f, -1.0f, 0.557936013f, 0.0f},
    {"LinnDrum CR-78", 18, 1.0f, -1.0f, 0.953446031f, -1.0f, 0.226603374f, -1.0f, -1.0f, 0.512628555f, 0.0f},
    {"LinnDrum CR-78", 19, 1.0f, -1.0f, -1.0f, -1.0f, 0.160492867f, 0.699999988f, -1.0f, 0.573961377f, 0.0f},
    {"LinnDrum CR-78", 20, 1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"LinnDrum CR-78", 21, 1.0f, -1.0f, -1.0f, -1.0f, 0.267501563f, 0.819999993f, 1.0f, 0.465224445f, 0.813008189f},
    {"LinnDrum CR-78", 22, 0.998950422f, -1.0f, 0.952645063f, -1.0f, 0.0374359079f, -1.0f, -1.0f, 0.669969559f, 0.0f},
    {"LinnDrum CR-78", 24, 1.0f, -1.0f, -1.0f, -1.0f, 0.244930863f, 0.49000001f, -1.0f, 0.387757242f, 0.128866136f},
    {"Modular West Coast", 0, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, 0.720000029f, 1.0f, -1.0f, -1.0f},
    {"Modular West Coast", 3, 1.0f, -1.0f, -1.0f, -1.0f, 0.0309639201f, 0.959999979f, 1.0f, 0.867984056f, 0.173010513f},
    {"Modular West Coast", 4, 1.0f, -1.0f, -1.0f, -1.0f, 0.168596327f, -1.0f, -1.0f, 0.552789807f, 0.0f},
    {"Modular West Coast", 5, 0.891376674f, -1.0f, -1.0f, -1.0f, 0.0f, 0.720000029f, 1.0f, 0.845880926f, 0.838670254f},
    {"Modular West Coast", 6, 1.0f, -1.0f, 0.872333467f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Modular West Coast", 7, -1.0f, -1.0f, -1.0f, -1.0f, 0.135122925f, 0.720000029f, 1.0f, 0.709693432f, 0.641025722f},
    {"Modular West Coast", 8, 0.856069267f, -1.0f, 0.923125803f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Modular West Coast", 9, 1.0f, -1.0f, -1.0f, -1.0f, 0.213037401f, 0.720000029f, 1.0f, 0.539291441f, 0.447761178f},
    {"Modular West Coast", 10, 1.0f, -1.0f, 0.80665189f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Modular West Coast", 11, -1.0f, -1.0f, -1.0f, -1.0f, 0.0870156363f, 0.720000029f, 1.0f, 0.96287787f, 0.736184001f},
    {"Modular West Coast", 12, 1.0f, -1.0f, -1.0f, -1.0f, 0.213037401f, 0.720000029f, 1.0f, 0.628843904f, 0.447761357f},
    {"Modular West Coast", 14, -1.0f, -1.0f, -1.0f, -1.0f, 0.0f, 0.720000029f, 1.0f, 1.08002424f, 0.716301322f},
    {"Modular West Coast", 15, 1.0f, -1.0f, -1.0f, -1.0f, 0.0494850017f, 0.800000012f, 1.0f, 0.444407731f, 0.0f},
    {"Modular West Coast", 16, 1.0f, -1.0f, 0.88375932f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Modular West Coast", 17, 1.0f, -1.0f, -1.0f, -1.0f, 0.168198258f, -1.0f, -1.0f, 0.553811491f, 0.0f},
    {"Trap Modern", 1, 1.0f, -1.0f, -1.0f, -1.0f, 0.222549021f, 0.939999998f, 1.0f, 0.601721227f, 0.0f},
    {"Trap Modern", 2, 0.860993743f, -1.0f, 0.90083468f, 0.100000001f, 0.20578751f, -1.0f, -1.0f, 0.465144515f, 0.154321f},
    {"Trap Modern", 3, 1.0f, -1.0f, 0.850076139f, -1.0f, 0.0f, -1.0f, -1.0f, 0.92974782f, 0.0f},
    {"Trap Modern", 4, 1.0f, -1.0f, -1.0f, -1.0f, 0.191594347f, 0.980000019f, 1.0f, 0.826323271f, 0.494234025f},
    {"Trap Modern", 6, 0.503886223f, -1.0f, -1.0f, -1.0f, 0.0139417052f, -1.0f, -1.0f, 0.921622992f, 0.0f},
    {"Trap Modern", 8, 0.613889217f, -1.0f, -1.0f, -1.0f, 0.52952069f, -1.0f, -1.0f, 0.714682877f, 0.329670578f},
    {"Trap Modern", 10, 0.58523798f, -1.0f, -1.0f, -1.0f, 0.4739618f, -1.0f, -1.0f, 0.338730395f, 0.0f},
    {"Trap Modern", 13, 1.0f, -1.0f, 0.968238533f, -1.0f, 0.760944009f, -1.0f, -1.0f, 0.0443344377f, 6.03851695e-05f},
    {"Trap Modern", 16, 0.72843647f, -1.0f, -1.0f, -1.0f, 0.0474348292f, -1.0f, -1.0f, 0.701737046f, 0.0f},
    {"Cajon and Frames", 0, 0.932006478f, -1.0f, -1.0f, -1.0f, 0.239547938f, 0.5f, -1.0f, 0.397590399f, 0.132100537f},
    {"Cajon and Frames", 2, 1.0f, -1.0f, -1.0f, -1.0f, 0.240120888f, 0.939999998f, 1.0f, 0.396532178f, 0.131752521f},
    {"Cajon and Frames", 5, 1.0f, -1.0f, 0.815201402f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Cajon and Frames", 6, 0.713000774f, -1.0f, -1.0f, -1.0f, 0.274695009f, 0.25f, -1.0f, 0.337575108f, 0.61797744f},
    {"Cajon and Frames", 7, 1.0f, -1.0f, 0.955232024f, -1.0f, 0.143685177f, -1.0f, -1.0f, 0.37898162f, 0.0f},
    {"Cajon and Frames", 8, 0.713000774f, -1.0f, -1.0f, -1.0f, 0.256376654f, 0.939999998f, 0.99000001f, 0.367641687f, 0.488997787f},
    {"Cajon and Frames", 9, 1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Cajon and Frames", 10, -1.0f, -1.0f, -1.0f, -1.0f, 0.218794212f, 0.800000012f, -1.0f, 0.43786779f, 0.145348877f},
    {"Cajon and Frames", 11, 1.0f, -1.0f, -1.0f, -1.0f, 0.27566877f, 0.769999981f, -1.0f, 0.336046606f, 0.111856684f},
    {"Cajon and Frames", 12, 1.0f, -1.0f, 0.843826294f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Cajon and Frames", 13, 1.0f, -1.0f, -1.0f, -1.0f, 0.0f, -1.0f, -1.0f, 1.3592844f, 0.0f},
    {"Cajon and Frames", 14, 1.0f, -1.0f, 0.766073048f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Cajon and Frames", 15, 1.0f, -1.0f, 0.831848085f, -1.0f, 0.0296962447f, -1.0f, -1.0f, 1.05159521f, 0.0f},
    {"Cajon and Frames", 16, 1.0f, -1.0f, -1.0f, -1.0f, 0.0829239115f, 0.819999993f, 1.0f, 1.09385371f, 0.461956233f},
    {"Cajon and Frames", 18, 1.0f, -1.0f, -1.0f, -1.0f, 0.0663255155f, -1.0f, -1.0f, 0.705351532f, 0.0f},
    {"Cajon and Frames", 19, 0.998662949f, -1.0f, -1.0f, -1.0f, 0.132628024f, 0.939999998f, 1.0f, 0.560680449f, 0.124377944f},
    {"Hand Drums", 1, 0.811393857f, -1.0f, -1.0f, -1.0f, 0.273226142f, -1.0f, -1.0f, 0.509576678f, 0.113122337f},
    {"Hand Drums", 2, 1.0f, -1.0f, -1.0f, -1.0f, 0.267501563f, 0.75999999f, -1.0f, 0.349080503f, 0.116143994f},
    {"Hand Drums", 3, 1.0f, -1.0f, -1.0f, -1.0f, 0.275182426f, 0.800000012f, -1.0f, 0.336809069f, 0.112107724f},
    {"Hand Drums", 4, 0.964759171f, -1.0f, -1.0f, -1.0f, 0.249088243f, 0.939999998f, 1.0f, 0.569961369f, 0.126422122f},
    {"Hand Drums", 5, 0.861188114f, -1.0f, -1.0f, -1.0f, 0.269759625f, -1.0f, -1.0f, 0.575312793f, 0.114942253f},
    {"Hand Drums", 6, 1.0f, -1.0f, -1.0f, -1.0f, 0.287715912f, 0.819999993f, 1.0f, 0.317694098f, 0.105820157f},
    {"Hand Drums", 7, 1.0f, -1.0f, -1.0f, -1.0f, 0.227153018f, 0.939999998f, 1.0f, 0.630971491f, 0.139860004f},
    {"Hand Drums", 8, 1.0f, -1.0f, -1.0f, -1.0f, 0.277843863f, 0.819999993f, 0.800000012f, 0.332657307f, 0.110741943f},
    {"Hand Drums", 9, 1.0f, -1.0f, -1.0f, -1.0f, 0.233438909f, 0.939999998f, 1.0f, 0.612853587f, 0.135869741f},
    {"Hand Drums", 11, 1.0f, -1.0f, 0.926772416f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Hand Drums", 12, 0.766335487f, -1.0f, -1.0f, -1.0f, 0.227153018f, 0.939999998f, 1.0f, 0.630971313f, 0.139860064f},
    {"Hand Drums", 14, 1.0f, -1.0f, -1.0f, -1.0f, 0.269509882f, 0.75f, -1.0f, 0.345829874f, 0.0920600742f},
    {"Latin Perc", 5, -1.0f, -1.0f, -1.0f, 0.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"World Metal", 0, 1.0f, -1.0f, -1.0f, -1.0f, 0.177603275f, 0.0599999987f, -1.0f, 0.199992836f, 0.110864855f},
    {"World Metal", 1, 1.0f, -1.0f, 0.970740676f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"World Metal", 2, 1.0f, -1.0f, -1.0f, -1.0f, 0.176396221f, 0.0599999987f, -1.0f, 0.201130047f, 0.111482687f},
    {"World Metal", 3, 1.0f, -1.0f, -1.0f, -1.0f, 0.178803638f, 0.670000017f, -1.0f, 0.198868245f, 0.110253692f},
    {"World Metal", 4, 1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"World Metal", 5, 0.906426311f, -1.0f, -1.0f, -1.0f, 0.179520696f, -1.0f, -1.0f, 0.198199391f, 0.109890088f},
    {"World Metal", 6, 0.817207813f, -1.0f, -1.0f, -1.0f, 0.178803638f, -1.0f, -1.0f, 0.198868215f, 0.110253744f},
    {"World Metal", 7, 0.807853281f, -1.0f, 0.971447706f, -1.0f, 0.176879853f, -1.0f, -1.0f, 0.20067364f, 0.111234903f},
    {"World Metal", 8, 1.0f, 0.451172829f, 0.966606855f, -1.0f, 0.185586423f, -1.0f, -1.0f, 0.399999946f, 0.400000066f},
    {"World Metal", 9, 1.0f, 0.363198787f, 0.947119832f, -1.0f, 0.141599387f, -1.0f, -1.0f, 0.399999976f, 0.400000036f},
    {"World Metal", 10, 1.0f, 0.301138073f, 0.925567091f, -1.0f, 0.110569045f, -1.0f, -1.0f, 0.400000095f, 0.400000155f},
    {"World Metal", 11, 1.0f, 0.239392489f, -1.0f, -1.0f, 0.0796962455f, -1.0f, -1.0f, 0.399999946f, 0.399999946f},
    {"World Metal", 13, 0.641700685f, -1.0f, -1.0f, -1.0f, -1.0f, 0.769999981f, 0.860000014f, -1.0f, -1.0f},
    {"World Metal", 14, 1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"World Metal", 16, 1.0f, -1.0f, -1.0f, -1.0f, 0.126123175f, 0.910000026f, 1.0f, 1.11851394f, 0.222717419f},
    {"World Metal", 17, 1.0f, -1.0f, -1.0f, -1.0f, 0.214651883f, 0.910000026f, 1.0f, 0.742674232f, 0.148148075f},
    {"World Metal", 18, 1.0f, -1.0f, -1.0f, -1.0f, 0.263685167f, 0.75999999f, 0.899999976f, 0.0952936932f, 0.0472813025f},
    {"World Metal", 19, 1.0f, -1.0f, 0.371314436f, -1.0f, 0.309765846f, -1.0f, -1.0f, 0.171907485f, 0.0573613271f},
    {"World Metal", 20, 1.0f, -1.0f, 0.447474241f, -1.0f, 0.879997432f, -1.0f, -1.0f, 0.329334974f, 0.0f},
    {"World Metal", 21, 1.0f, -1.0f, -1.0f, -1.0f, 0.220992401f, 0.980000019f, 1.0f, 0.433417082f, 0.0287769493f},
    {"World Metal", 22, 1.0f, 0.240146279f, 0.937191665f, -1.0f, 0.0f, -1.0f, -1.0f, 0.400000006f, 0.399999976f},
    {"World Metal", 23, 1.0f, -1.0f, -1.0f, -1.0f, 0.0f, -1.0f, -1.0f, 1.27875221f, 0.0f},
    {"World Metal", 24, 1.0f, -1.0f, 0.872333467f, -1.0f, 0.0532525145f, -1.0f, -1.0f, 0.943074226f, 0.0f},
    {"World Metal", 25, 1.0f, -1.0f, 0.884082139f, -1.0f, 0.294947296f, -1.0f, -1.0f, 0.327627867f, 0.0f},
    {"World Metal", 26, 0.644513071f, -1.0f, -1.0f, -1.0f, 0.275425732f, -1.0f, -1.0f, 0.33642751f, 0.0f},
    {"World Metal", 27, 1.0f, -1.0f, -1.0f, -1.0f, 0.0612221174f, 0.800000012f, 1.0f, 0.908944964f, 0.0f},
    {"World Metal", 28, 0.649131238f, -1.0f, 0.820299268f, -1.0f, 0.655292988f, -1.0f, -1.0f, 0.152397752f, 0.0f},
    {"World Metal", 29, 1.0f, -1.0f, 0.665211737f, -1.0f, 0.188713416f, -1.0f, -1.0f, 0.33657831f, 0.0f},
    {"World Metal", 30, 0.627093792f, -1.0f, -1.0f, -1.0f, 0.173961803f, -1.0f, -1.0f, 0.203442872f, 0.1127396f},
    {"World Metal", 31, 1.0f, -1.0f, 0.728230476f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Chaos Engine", 0, 0.645799994f, -1.0f, -1.0f, -1.0f, 0.110068031f, 0.74000001f, 1.0f, 0.725039363f, 0.719424486f},
    {"Chaos Engine", 1, -1.0f, -1.0f, 0.743948698f, -1.0f, 0.465969652f, -1.0f, -1.0f, 0.220349967f, 0.14760153f},
    {"Chaos Engine", 2, 1.0f, -1.0f, -1.0f, -1.0f, 0.144209906f, 0.75999999f, 1.0f, 0.823885441f, 0.61475426f},
    {"Chaos Engine", 3, -1.0f, -1.0f, 0.755916476f, -1.0f, 0.371038228f, -1.0f, -1.0f, 0.25122264f, 0.144196182f},
    {"Chaos Engine", 4, 1.0f, -1.0f, -1.0f, -1.0f, 0.396283716f, 0.720000029f, 1.0f, 0.191116154f, 0.0f},
    {"Chaos Engine", 6, 1.0f, -1.0f, 0.848022699f, -1.0f, 0.160014629f, -1.0f, -1.0f, 0.408612341f, 0.0f},
    {"Chaos Engine", 7, 1.0f, -1.0f, 0.92868042f, -1.0f, 0.172172755f, -1.0f, -1.0f, 0.422543377f, 0.0f},
    {"Chaos Engine", 8, 1.0f, -1.0f, 0.782768309f, -1.0f, 0.517637968f, -1.0f, -1.0f, 0.172840312f, 0.0f},
    {"Chaos Engine", 9, 1.0f, -1.0f, -1.0f, -1.0f, 0.0829239115f, 0.720000029f, 1.0f, 1.09385371f, 0.815217435f},
    {"Chaos Engine", 10, 1.0f, -1.0f, -1.0f, -1.0f, 0.213037401f, 0.720000029f, 1.0f, 0.598992944f, 0.447761089f},
    {"Chaos Engine", 11, 1.0f, -1.0f, -1.0f, -1.0f, 0.213037401f, 0.720000029f, 1.0f, 0.628843963f, 0.447761178f},
    {"Drone and Sustain", 8, -1.0f, -1.0f, 0.593122542f, -1.0f, 0.994348109f, -1.0f, -1.0f, 0.152370781f, 0.102880657f},
    {"Drone and Sustain", 9, -1.0f, -1.0f, 0.640598476f, -1.0f, 1.0f, -1.0f, -1.0f, 0.146412492f, 0.0989608988f},
    {"Drone and Sustain", 10, -1.0f, -1.0f, 0.648677707f, -1.0f, 1.0f, -1.0f, -1.0f, 0.0335678272f, 0.0247249641f},
    {"Drone and Sustain", 11, -1.0f, -1.0f, 0.632845163f, -1.0f, 0.982172728f, -1.0f, -1.0f, 0.161389872f, 0.108813897f},
    {"Drone and Sustain", 12, -1.0f, -1.0f, 0.658036411f, -1.0f, 1.0f, -1.0f, -1.0f, 0.0232853014f, 0.0192252621f},
    {"Drone and Sustain", 13, -1.0f, -1.0f, 0.648581862f, -1.0f, 1.0f, -1.0f, -1.0f, 0.116577402f, 0.0793336257f},
    {"Drone and Sustain", 20, 1.0f, -1.0f, 0.365647256f, -1.0f, 0.824694991f, -1.0f, -1.0f, 0.39375478f, 0.449438274f},
    {"Drone and Sustain", 21, 0.893675745f, 0.326339275f, 0.365647256f, -1.0f, 0.613169611f, -1.0f, -1.0f, 0.350000024f, 0.400000036f},
    {"Drone and Sustain", 22, 1.0f, -1.0f, 0.365668237f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Drone and Sustain", 24, 0.912010849f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Drone and Sustain", 25, 0.870963573f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Drone and Sustain", 26, 1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Drone and Sustain", 27, 0.785235643f, 0.849418938f, 0.953246176f, -1.0f, 0.264709473f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Drone and Sustain", 28, 0.548964083f, -1.0f, 0.782117665f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Drone and Sustain", 29, 0.581492245f, -1.0f, 0.759584546f, -1.0f, 0.277362406f, -1.0f, -1.0f, 0.311207026f, 0.44395113f},
    {"Experimental FX Kit", 0, 0.891452134f, -1.0f, -1.0f, -1.0f, 0.10265252f, 0.779999971f, -1.0f, 0.452599436f, 0.620347321f},
    {"Experimental FX Kit", 2, -1.0f, -1.0f, 0.999997377f, 0.100000001f, 0.200963914f, -1.0f, -1.0f, 0.487361342f, 0.0692041889f},
    {"Experimental FX Kit", 4, 1.0f, -1.0f, -1.0f, -1.0f, 0.183948815f, -1.0f, -1.0f, 0.514782548f, 0.307167381f},
    {"Experimental FX Kit", 5, 1.0f, -1.0f, -1.0f, -1.0f, 0.247158036f, -1.0f, -1.0f, 0.383759558f, 0.1275509f},
    {"Experimental FX Kit", 7, 1.0f, -1.0f, -1.0f, -1.0f, 0.24660337f, -1.0f, -1.0f, 0.435902208f, 0.127877325f},
    {"Experimental FX Kit", 9, 1.0f, -1.0f, -1.0f, -1.0f, 0.22067973f, -1.0f, -1.0f, 0.549321294f, 0.144092232f},
    {"Experimental FX Kit", 11, 1.0f, -1.0f, -1.0f, -1.0f, 0.204779863f, 0.550000012f, -1.0f, 0.65337342f, 0.1550387f},
    {"Experimental FX Kit", 12, 1.0f, -1.0f, -1.0f, -1.0f, 0.11214105f, 0.75f, -1.0f, 0.958774507f, 0.207490966f},
    {"Experimental FX Kit", 13, 1.0f, -1.0f, 0.826668978f, -1.0f, 0.699042916f, -1.0f, -1.0f, 0.330803424f, 0.0f},
    {"Experimental FX Kit", 14, 1.0f, -1.0f, -1.0f, -1.0f, 0.197940007f, -1.0f, -1.0f, 0.80240953f, 0.160000101f},
    {"Experimental FX Kit", 29, 1.0f, -1.0f, 0.365647256f, -1.0f, 0.868114769f, -1.0f, -1.0f, 0.321665585f, 0.0f},
    {"Experimental FX Kit", 30, 0.713000774f, -1.0f, -1.0f, -1.0f, 0.553226113f, -1.0f, -1.0f, 0.735821128f, 0.339366466f},
    {"Ghost Bones", 0, 1.0f, -1.0f, 0.365631819f, -1.0f, 0.858725369f, -1.0f, -1.0f, 0.316844672f, 0.0f},
    {"Ghost Bones", 2, 1.0f, -1.0f, 0.365647256f, -1.0f, 0.902414203f, -1.0f, -1.0f, 0.274079859f, 0.0f},
    {"Ghost Bones", 3, 0.875773251f, 0.38032946f, 0.36565271f, -1.0f, 0.620164752f, -1.0f, -1.0f, 0.399999946f, 0.400000185f},
    {"Ghost Bones", 4, 1.0f, -1.0f, 0.628160775f, -1.0f, 0.845169425f, -1.0f, -1.0f, 0.357963622f, 0.0f},
    {"Ghost Bones", 5, 0.817319155f, 0.283318341f, 0.365668118f, -1.0f, 0.576659143f, -1.0f, -1.0f, 0.400000066f, 0.399999976f},
    {"Ghost Bones", 6, 1.0f, -1.0f, 0.391955495f, -1.0f, 0.817249238f, 0.0599999987f, -1.0f, 0.419258535f, 0.0f},
    {"Ghost Bones", 7, 0.7627666f, 0.440136045f, 0.365692347f, -1.0f, 0.660068035f, -1.0f, -1.0f, 0.400000006f, 0.399999946f},
    {"Ghost Bones", 8, 0.597282767f, -1.0f, -1.0f, -1.0f, 0.801544964f, -1.0f, -1.0f, 0.463504016f, 0.0f},
    {"Ghost Bones", 9, 0.514256716f, -1.0f, -1.0f, -1.0f, 0.804510415f, -1.0f, -1.0f, 0.457162946f, 0.0f},
    {"Ghost Bones", 10, 1.0f, -1.0f, 0.450888544f, -1.0f, 0.816236854f, -1.0f, -1.0f, 0.421236396f, 0.0f},
    {"Ghost Bones", 12, 1.0f, -1.0f, 0.510906875f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Ghost Bones", 13, 0.922571421f, 0.431443781f, 0.365567058f, -1.0f, 0.665721893f, -1.0f, -1.0f, 0.400000095f, 0.399999857f},
    {"Ghost Bones", 14, 1.0f, -1.0f, 0.483715773f, -1.0f, 0.871681154f, -1.0f, -1.0f, 0.325410306f, 0.0f},
    {"Ghost Bones", 15, 1.0f, 0.339827985f, 0.365612566f, -1.0f, 0.609914005f, -1.0f, -1.0f, 0.400000006f, 0.399999917f},
    {"Glass Bell Garden", 0, 1.0f, -1.0f, -1.0f, -1.0f, 0.270009071f, 0.150000006f, -1.0f, 0.345026523f, 0.0f},
    {"Glass Bell Garden", 1, 1.0f, -1.0f, 0.934713125f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Glass Bell Garden", 2, 1.0f, -1.0f, -1.0f, -1.0f, 0.278564095f, 0.119999997f, -1.0f, 0.331542581f, 0.0f},
    {"Glass Bell Garden", 3, 1.0f, -1.0f, -1.0f, -1.0f, -1.0f, 0.550000012f, -1.0f, -1.0f, -1.0f},
    {"Glass Bell Garden", 4, 1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Glass Bell Garden", 5, 0.900624871f, -1.0f, -1.0f, -1.0f, 0.333162963f, -1.0f, -1.0f, 0.256941885f, 0.0f},
    {"Glass Bell Garden", 11, 0.896414578f, -1.0f, 0.7814641f, -1.0f, 0.272487968f, -1.0f, -1.0f, 0.341064602f, 0.0f},
    {"Glass Bell Garden", 14, 1.0f, -1.0f, 0.690627337f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f},
    {"Glass Bell Garden", 15, 1.0f, -1.0f, 0.823274016f, -1.0f, 0.79993391f, -1.0f, -1.0f, 0.206375659f, 0.0f},
    {"Glass Bell Garden", 21, 1.0f, -1.0f, 0.371314436f, -1.0f, 0.342109352f, -1.0f, -1.0f, 0.147562221f, 0.0494233854f},
    {"Glass Bell Garden", 22, 1.0f, -1.0f, 0.365652442f, -1.0f, 0.851730287f, -1.0f, -1.0f, 0.34719047f, 0.0f},
    {"Glass Bell Garden", 23, 1.0f, -1.0f, 0.365647256f, -1.0f, 0.819009542f, -1.0f, -1.0f, 0.404307038f, 0.0f},
    {"Glass Bell Garden", 24, 1.0f, -1.0f, 0.365668237f, -1.0f, 0.870696366f, -1.0f, -1.0f, 0.317816854f, 0.0f},
    {"Glass Bell Garden", 27, 1.0f, -1.0f, 0.822289228f, -1.0f, 0.78954792f, -1.0f, -1.0f, 0.397590309f, 0.0f},
    {"Glass Bell Garden", 28, 0.756569982f, -1.0f, 0.879828811f, -1.0f, 0.788108945f, -1.0f, -1.0f, 0.400260568f, 0.0f},
    {"Glass Bell Garden", 29, 0.856069267f, -1.0f, 0.921392024f, -1.0f, 0.786078155f, -1.0f, -1.0f, 0.40405935f, 0.0f},
    {"Glass Bell Garden", 30, 0.851138055f, -1.0f, 0.847608447f, -1.0f, 0.792963147f, -1.0f, -1.0f, 0.391323328f, 0.0f},
    {"Glass Bell Garden", 31, 0.932274759f, -1.0f, 0.863316536f, -1.0f, 0.80953902f, -1.0f, -1.0f, 0.362268358f, 0.0f},
}};
// NOLINTEND(modernize-use-designated-initializers,modernize-use-std-numbers)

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
    // T5.14's rows hold the value the pad plays (its Level after every trim).
    for (const auto& r : kRestoredPads)
    {
        if (std::string(r.kit) != kit || r.pad != pad)
            continue;
        float restored = -1.0f;
        switch (slot)
        {
        case 4: restored = r.level; break;
        case 2: restored = r.decay; break;
        case 6: restored = r.cutoff; break;
        case 34: restored = r.noiseMix; break;
        case 37: restored = r.noiseDecay; break;
        case 39: restored = r.click; break;
        case 41: restored = r.clickBright; break;
        case 42: restored = r.b1; break;
        case 43: restored = r.b3; break;
        default: break;
        }
        if (restored >= 0.0f)
            return restored;
        break;
    }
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
    REQUIRE(readComponentState(&componentStream, kit) == kResultOk);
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
    CHECK(totalKept == 136);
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

// Factory kits are generated only by tools/membrum_preset_generator.cpp (CMake target
// generate_membrum_presets); there is no test that rewrites them.

}} // namespace KRATE_UNITY_ID
