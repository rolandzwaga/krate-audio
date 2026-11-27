// ==============================================================================
// Factory kit state pin (fix plan T6.1)
// ==============================================================================
// Phase 6 changes no behaviour: every factory kit loaded into the processor
// must save the same bytes before and after each phase-6 refactor. The digest
// covers stored values (the state bytes), not float arithmetic.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "processor/processor.h"
#include "membrum_processor_rig.h"

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/vstpresetfile.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

std::vector<std::uint8_t> pinReadFile(const std::filesystem::path& p)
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

std::filesystem::path pinPresetRoot()
{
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

/// The component-state chunk of a .vstpreset file.
std::vector<std::uint8_t> componentChunk(const std::vector<std::uint8_t>& bytes)
{
    auto presetStream = owned(new MemoryStream(const_cast<std::uint8_t*>(bytes.data()),
                                               static_cast<TSize>(bytes.size())));
    presetStream->seek(0, IBStream::kIBSeekSet, nullptr);
    PresetFile pf(presetStream);
    REQUIRE(pf.readChunkList());
    const auto* entry = pf.getEntry(kComponentState);
    REQUIRE(entry != nullptr);
    std::vector<std::uint8_t> chunk(static_cast<std::size_t>(entry->size));
    presetStream->seek(entry->offset, IBStream::kIBSeekSet, nullptr);
    int32 got = 0;
    REQUIRE(presetStream->read(chunk.data(), static_cast<int32>(chunk.size()), &got) == kResultOk);
    REQUIRE(got == static_cast<int32>(chunk.size()));
    return chunk;
}

[[nodiscard]] std::uint64_t fnv1a64(const char* data, std::size_t size)
{
    std::uint64_t hash = 0xCBF29CE484222325ULL;
    for (std::size_t i = 0; i < size; ++i)
    {
        hash ^= static_cast<unsigned char>(data[i]);
        hash *= 0x100000001B3ULL;
    }
    return hash;
}

constexpr int32 kPinBlock = 256;

/// Processor::setState(chunk), one process() block (the load is applied on
/// the audio thread, fix plan T1.1), then the getState bytes.
std::vector<char> processorStateAfterLoad(const std::vector<std::uint8_t>& chunk)
{
    Membrum::Processor proc;
    REQUIRE(proc.initialize(nullptr) == kResultOk);
    ProcessSetup setup{};
    setup.processMode = kRealtime;
    setup.symbolicSampleSize = kSample32;
    setup.maxSamplesPerBlock = kPinBlock;
    setup.sampleRate = 48000.0;
    REQUIRE(proc.setupProcessing(setup) == kResultOk);
    REQUIRE(proc.setActive(true) == kResultOk);

    MemoryStream in;
    int32 written = 0;
    in.write(const_cast<std::uint8_t*>(chunk.data()), static_cast<int32>(chunk.size()), &written);
    in.seek(0, IBStream::kIBSeekSet, nullptr);
    REQUIRE(proc.setState(&in) == kResultOk);

    std::array<float, kPinBlock> outL{};
    std::array<float, kPinBlock> outR{};
    Membrum::TestRig::OutputBuses bus(outL.data(), outR.data(), kPinBlock);
    ProcessData data{};
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numSamples = kPinBlock;
    bus.attach(data);
    proc.process(data);

    MemoryStream out;
    REQUIRE(proc.getState(&out) == kResultOk);
    const auto size = static_cast<std::size_t>(out.getSize());
    std::vector<char> bytes(out.getData(), out.getData() + size);

    proc.setActive(false);
    proc.terminate();
    return bytes;
}

struct KitPin
{
    const char* path;  ///< relative to "Kit Presets"
    std::size_t length;
    std::uint64_t digest;
};

const std::array<KitPin, 20> kKitPins{{
    {"Acoustic/Acoustic Studio Kit.vstpreset", 18040, 0xcb3dd7e1d1c0c522ULL},
    {"Acoustic/Jazz Brushes.vstpreset", 18040, 0x69eaf64a81c28ba1ULL},
    {"Acoustic/Orchestral.vstpreset", 18040, 0xd3580427e6fe2c67ULL},
    {"Acoustic/Rock Big Room.vstpreset", 18040, 0xccacbffb1066dd45ULL},
    {"Acoustic/Vintage Wood.vstpreset", 18040, 0xf5ac0c553c5c4bb8ULL},
    {"Electronic/808 Electronic Kit.vstpreset", 18040, 0xfde8ca7b753f8e23ULL},
    {"Electronic/909 Drum Machine.vstpreset", 18040, 0x7adbb5dd9104dfdULL},
    {"Electronic/LinnDrum CR-78.vstpreset", 18040, 0xf5366593d933a1deULL},
    {"Electronic/Modular West Coast.vstpreset", 18040, 0xac5c2bd5a0c52f29ULL},
    {"Electronic/Trap Modern.vstpreset", 18040, 0xeb2d012c23757e2bULL},
    {"Percussive/Cajon and Frames.vstpreset", 18040, 0x996f99dc2994cb0aULL},
    {"Percussive/Hand Drums.vstpreset", 18040, 0x9443d43fefc547beULL},
    {"Percussive/Latin Perc.vstpreset", 18040, 0x50a2eed58ab0c5b6ULL},
    {"Percussive/Tabla.vstpreset", 18040, 0xb565f0c68ede53f3ULL},
    {"Percussive/World Metal.vstpreset", 18040, 0xaa5ae41612ab5b85ULL},
    {"Unnatural/Chaos Engine.vstpreset", 18040, 0x435e0b6f87332025ULL},
    {"Unnatural/Drone and Sustain.vstpreset", 18040, 0x205011b1f1488226ULL},
    {"Unnatural/Experimental FX Kit.vstpreset", 18040, 0xa5112595cbb256e3ULL},
    {"Unnatural/Ghost Bones.vstpreset", 18040, 0x6e7de32615881002ULL},
    {"Unnatural/Glass Bell Garden.vstpreset", 18040, 0xe3c686898523b493ULL},
}};

} // namespace

TEST_CASE("Factory kits: processor state bytes are pinned", "[preset][factory][state_pin]")
{
    const auto root = pinPresetRoot();
    REQUIRE(!root.empty());

    // The table names every factory kit.
    int onDisk = 0;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root))
        if (entry.is_regular_file() && entry.path().extension() == ".vstpreset")
            ++onDisk;
    CHECK(onDisk == static_cast<int>(kKitPins.size()));

    for (const auto& pin : kKitPins)
    {
        INFO("kit " << pin.path);
        const auto bytes = pinReadFile(root / pin.path);
        REQUIRE(!bytes.empty());
        const auto state = processorStateAfterLoad(componentChunk(bytes));
        const std::uint64_t digest = fnv1a64(state.data(), state.size());
        CHECK(state.size() == pin.length);
        CHECK(digest == pin.digest);
    }
}
