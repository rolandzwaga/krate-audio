// =============================================================================
// Factory Preset Mix Floor Test
// =============================================================================
// Loads every shipped .vstpreset the way a host does (the "Comp" chunk through Iterum::readComponentState and the
// controller's parameter mapping, as Controller::setComponentState does) and checks the Mix of the preset's own mode: a factory preset at 0 % Mix plays only
// the dry signal, so the preset does nothing. Prints every preset's mode and Mix.
//
// ITERUM_PRESET_DIR points the case at another preset tree (e.g. the installed one) instead of the resources folder.
// =============================================================================

#include "parameters/component_state.h"
#include "plugin_ids.h"

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/vsteditcontroller.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;

namespace {

/// Stores what the sync functions set, as the controller's parameters would hold it.
class ParamStore : public Vst::EditControllerEx1 {
public:
    std::map<Vst::ParamID, double> values;

    tresult PLUGIN_API setParamNormalized(Vst::ParamID id, Vst::ParamValue value) override {
        values[id] = value;
        return kResultOk;
    }

    Vst::ParamValue PLUGIN_API getParamNormalized(Vst::ParamID id) override {
        const auto it = values.find(id);
        return it != values.end() ? it->second : 0.0;
    }
};

/// The Mix parameter of each DelayMode, by mode index.
constexpr std::array<Vst::ParamID, 10> kModeMixIds = {
    Iterum::kGranularMixId, Iterum::kSpectralMixId, Iterum::kShimmerMixId, Iterum::kTapeMixId,
    Iterum::kBBDMixId,      Iterum::kDigitalMixId,  Iterum::kPingPongMixId, Iterum::kReverseMixId,
    Iterum::kMultiTapMixId, Iterum::kFreezeMixId,
};

/// The lowest Mix a factory preset may carry on its own mode.
constexpr double kMixFloor = 0.1;

/// The component-state chunk ("Comp") of a .vstpreset file; empty when the file has none.
[[nodiscard]] std::vector<char> componentChunk(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    const std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (bytes.size() < 48 || std::memcmp(bytes.data(), "VST3", 4) != 0) {
        return {};
    }
    int64_t listOffset = 0;
    std::memcpy(&listOffset, bytes.data() + 40, sizeof(listOffset));
    if (listOffset < 0 || static_cast<size_t>(listOffset) + 8 > bytes.size()
        || std::memcmp(bytes.data() + listOffset, "List", 4) != 0) {
        return {};
    }
    int32_t count = 0;
    std::memcpy(&count, bytes.data() + listOffset + 4, sizeof(count));
    for (int32_t i = 0; i < count; ++i) {
        const char* entry = bytes.data() + listOffset + 8 + static_cast<ptrdiff_t>(i) * 20;
        if (std::memcmp(entry, "Comp", 4) == 0) {
            int64_t offset = 0;
            int64_t size = 0;
            std::memcpy(&offset, entry + 4, sizeof(offset));
            std::memcpy(&size, entry + 12, sizeof(size));
            return {bytes.begin() + offset, bytes.begin() + offset + size};
        }
    }
    return {};
}

} // anonymous namespace

TEST_CASE("Every factory preset carries an audible Mix on its own mode", "[preset][mix]") {
    const char* overrideDir = std::getenv("ITERUM_PRESET_DIR");
    const std::filesystem::path root =
        overrideDir != nullptr ? std::filesystem::path(overrideDir)
                               : std::filesystem::path(ITERUM_RESOURCES_DIR) / "presets";
    REQUIRE(std::filesystem::is_directory(root));

    int presets = 0;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
        if (entry.path().extension() != ".vstpreset") {
            continue;
        }
        const std::string name = std::filesystem::relative(entry.path(), root).generic_string();
        CAPTURE(name);
        std::vector<char> chunk = componentChunk(entry.path());
        REQUIRE(!chunk.empty());

        auto* stream = new MemoryStream(chunk.data(), static_cast<TSize>(chunk.size()));
        ParamStore store;
        Iterum::ComponentState state;
        REQUIRE(Iterum::readComponentState(stream, state) == kResultTrue);
        Iterum::componentStateToController(state, [&](Vst::ParamID id, double value) { store.setParamNormalized(id, value); });
        const int32 mode = state.mode;
        stream->release();

        ++presets;
        if (mode < 0 || std::cmp_greater_equal(mode, kModeMixIds.size())) {
            std::printf("%-40s mode %d  (no such mode)\n", name.c_str(), mode);
            FAIL_CHECK("no such mode: " << mode);
            continue;
        }
        const double mix = store.getParamNormalized(kModeMixIds[static_cast<size_t>(mode)]);
        std::printf("%-40s mode %d  mix %5.1f %%\n", name.c_str(), mode, mix * 100.0);
        CHECK(mix >= kMixFloor);
    }
    REQUIRE(presets > 0);
}

// Every stored field in its parameter's unit (RULE-1211-ITERUM-TAPE-PRESET-UNITS): the generator once wrote Tape Motor
// Speed / Inertia as 0-1 multipliers into the millisecond fields (every Tape preset a 20 ms comb at the clamp floor) and
// Granular Pitch Spray in semitones into the 0-1 field (x 24 semitones).
TEST_CASE("Every factory preset stores Tape times in ms and Granular Pitch Spray in 0-1", "[preset][units]") {
    const std::filesystem::path root = std::filesystem::path(ITERUM_RESOURCES_DIR) / "presets";
    REQUIRE(std::filesystem::is_directory(root));

    int tapePresets = 0;
    int granularPresets = 0;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
        if (entry.path().extension() != ".vstpreset") {
            continue;
        }
        const std::string name = std::filesystem::relative(entry.path(), root).generic_string();
        CAPTURE(name);
        std::vector<char> chunk = componentChunk(entry.path());
        REQUIRE(!chunk.empty());

        auto* stream = new MemoryStream(chunk.data(), static_cast<TSize>(chunk.size()));
        Iterum::ComponentState state;
        REQUIRE(Iterum::readComponentState(stream, state) == kResultTrue);
        stream->release();

        // Every preset stores a Tape section (what Tape plays when the user switches to it), not only the Tape presets.
        std::printf("%-40s motor speed %7.1f ms  inertia %6.1f ms\n", name.c_str(), state.tape.motorSpeed,
                    state.tape.motorInertia);
        CHECK(state.tape.motorSpeed > 20.0f);  // above the 20 ms clamp floor
        CHECK(state.tape.motorSpeed <= 2000.0f);
        CHECK(state.tape.motorInertia >= 100.0f);
        CHECK(state.tape.motorInertia <= 1000.0f);
        if (state.mode == 3) {  // Tape
            ++tapePresets;
        } else if (state.mode == 0) {  // Granular
            ++granularPresets;
            std::printf("%-40s pitch spray %.4f\n", name.c_str(), state.granular.pitchSpray);
            CHECK(state.granular.pitchSpray >= 0.0f);
            CHECK(state.granular.pitchSpray <= 1.0f);
        }
    }
    CHECK(tapePresets == 10);
    CHECK(granularPresets == 10);
}

}} // namespace KRATE_UNITY_ID
