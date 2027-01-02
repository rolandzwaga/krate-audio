// ==============================================================================
// What the factory presets hold (Gradus audit T4.3, T4.5)
// ==============================================================================
// The preset generator copied plugin data by hand or left it out: speed curves without a shape, a Markov preset
// without its cells, a gate scale in another unit, chord lanes in a mode that ignores them. Every case reads each
// shipped file with the plugin's own reader, readComponentState.
// ==============================================================================

#include "parameters/arpeggiator_params.h"
#include "parameters/component_state.h"
#include "ui/speed_curve_data.h"
#include "ui/speed_curve_presets.h"

#include <krate/dsp/core/curve_table.h>
#include <krate/dsp/processors/arpeggiator_core.h>
#include <krate/dsp/processors/markov_matrices.h>

#include <public.sdk/source/common/memorystream.h>
#include <public.sdk/source/vst/vstpresetfile.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using namespace Steinberg::Vst;

struct FactoryPreset {
    std::string name;
    std::unique_ptr<Gradus::ArpeggiatorParams> params;
};

/// Every shipped preset, as Processor::setState reads it.
std::vector<FactoryPreset> readFactoryPresets()
{
    std::vector<FactoryPreset> presets;
    const std::filesystem::path root = std::filesystem::path(GRADUS_RESOURCES_DIR) / "presets";
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".vstpreset") continue;
        INFO(entry.path().string());
        IPtr<IBStream> stream = owned(FileStream::open(entry.path().string().c_str(), "rb"));
        REQUIRE(stream != nullptr);
        PresetFile file(stream);
        REQUIRE(file.readChunkList());
        const PresetFile::Entry* chunk = file.getEntry(kComponentState);
        REQUIRE(chunk != nullptr);
        auto state = owned(new ReadOnlyBStream(stream, chunk->offset, chunk->size));
        auto params = std::make_unique<Gradus::ArpeggiatorParams>();
        REQUIRE(Gradus::readComponentState(state, *params));
        presets.push_back({entry.path().stem().string(), std::move(params)});
    }
    REQUIRE(presets.size() == 60u);
    return presets;
}

// GRA-017
TEST_CASE("Gradus factory presets: every enabled speed curve is not flat", "[gradus][preset][speed-curve]")
{
    size_t enabled = 0;
    for (const FactoryPreset& preset : readFactoryPresets()) {
        for (size_t lane = 0; lane < preset.params->speedCurves.size(); ++lane) {
            const Gradus::SpeedCurveData& curve = preset.params->speedCurves[lane];
            if (!curve.enabled) continue;
            ++enabled;
            INFO(preset.name << ", lane " << lane << ", curve preset " << curve.presetIndex);
            std::array<float, Krate::DSP::kCurveTableSize> table{};
            curve.bakeToTable(table);
            const auto [low, high] = std::minmax_element(table.begin(), table.end());
            CHECK(*high - *low > 0.1f);
            // The shape the editor gives a curve of this name
            CHECK(curve.points == Gradus::generatePreset(static_cast<Gradus::SpeedCurvePreset>(curve.presetIndex)));
        }
    }
    CHECK(enabled == 9u);
}

// GRA-018
TEST_CASE("Gradus factory presets: Markov preset matches its cells", "[gradus][preset][markov]")
{
    for (const FactoryPreset& preset : readFactoryPresets()) {
        const int index = preset.params->markovPreset.load();
        if (index < 0 || index > 4) continue;  // 5: cells of its own
        const auto& expected = Krate::DSP::getMarkovPresetMatrix(static_cast<Krate::DSP::MarkovPreset>(index));
        size_t wrong = 0;
        for (size_t cell = 0; cell < expected.size(); ++cell) {
            if (preset.params->markovMatrix[cell].load() != expected[cell]) ++wrong;
        }
        INFO(preset.name << ", Markov preset " << index << ": cells that are not its own");
        CHECK(wrong == 0u);
    }
}

// GRA-U02
TEST_CASE("Gradus factory presets: an inactive delay step holds gate scale 1.0x", "[gradus][preset][delay]")
{
    for (const FactoryPreset& preset : readFactoryPresets()) {
        size_t wrong = 0;
        float last = 1.0f;
        for (size_t step = 0; step < preset.params->midiDelayActiveSteps.size(); ++step) {
            if (preset.params->midiDelayActiveSteps[step].load() != 0) continue;
            const float scale = preset.params->midiDelayGateScaleSteps[step].load();
            if (scale == 1.0f) continue;
            ++wrong;
            last = scale;
        }
        INFO(preset.name << ": inactive delay steps at another gate scale, the last of them at " << last);
        CHECK(wrong == 0u);
    }
}

// GRA-050: Chord mode plays the held keys as they are; the chord, inversion and voicing lanes act in every other mode.
TEST_CASE("Gradus factory presets: a programmed chord lane is reachable", "[gradus][preset][chord]")
{
    size_t withChords = 0;
    for (const FactoryPreset& preset : readFactoryPresets()) {
        const auto length = static_cast<size_t>(preset.params->chordLaneLength.load());
        const auto& steps = preset.params->chordLaneSteps;
        REQUIRE(length <= steps.size());
        if (std::none_of(steps.begin(), steps.begin() + static_cast<std::ptrdiff_t>(length),
                         [](const auto& step) { return step.load() != 0; })) {
            continue;
        }
        ++withChords;
        INFO(preset.name);
        CHECK(preset.params->mode.load() != static_cast<int>(Krate::DSP::ArpMode::Chord));
    }
    CHECK(withChords > 2u);
}

}} // namespace KRATE_UNITY_ID
