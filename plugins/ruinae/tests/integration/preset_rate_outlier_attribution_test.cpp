// ==============================================================================
// Ruinae: which section carries the rate outliers of three factory presets (BR-182)
// ==============================================================================
// Block-rate audit task T5.38. Pads/Xenoform, Experimental/Glass_Automaton and
// Textures/Vowel_Ghost change level and timbre with the sample rate far beyond bar B2.
// The real Processor renders each preset with the probe's preset phrase (two
// overlapping notes at 120 BPM, as block_rate_test.cpp's presetScenario) at 44.1, 48,
// 96 and 192 kHz (512-sample blocks), first as saved, then with one section taken
// out (each alone, on top of the preset): delay off, reverb off, distortion Clean,
// every global mod-matrix amount 0, filter envelope amount 0, mixer Crossfade,
// OSC B level 0, OSC A level 0. Per (section, rate) it prints the RMS difference,
// the band distance (the probe's 24 bands, 40 Hz-16 kHz) and the stereo correlation
// difference against the same section's 44.1 kHz render. A section whose removal
// brings the preset within the bars (0.5 dB, 1.5 dB, 0.05) at every rate names the
// stage: "ATTRIBUTION <preset>: <section>" (printed with -s; "none" when no single
// section does). The case asserts bar B4 only: every render is finite, and not
// silent where its 44.1 kHz render sounds (taking out a preset's only source is
// silent at every rate, which is the section's effect, not a defect).
// ==============================================================================

#include "controller/controller.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "test_helpers/block_rate_probe.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

namespace R = Ruinae;
namespace T = Krate::TestSupport;
namespace D = Krate::TestSupport::BlockRateProbeDetail;
using OutlierHooks = T::BlockRateHooks<R::Controller, R::Processor>;
using Steinberg::Vst::ParamID;
using OutlierPatch = std::vector<std::pair<ParamID, double>>;

OutlierHooks makeOutlierHooks() {
    OutlierHooks hooks;
    hooks.plugin = "ruinae";
    return hooks;
}

/// The preset state with `patch` applied at offset 0 of one 64-sample block at 44.1 kHz.
std::string presetStateWith(const std::string& presetChunk, const OutlierPatch& patch) {
    if (patch.empty()) return presetChunk;
    const OutlierHooks hooks = makeOutlierHooks();
    D::Instance<R::Controller, R::Processor> donor(hooks);
    REQUIRE(donor.loadState(presetChunk));
    REQUIRE(donor.configure(44100.0, 512));
    T::ProbeScenario s;
    s.lasting(64.0 / 44100.0);
    for (const auto& [id, v] : patch) s.param(0.0, id, v);
    const D::Timeline tl = D::buildTimeline(s, 44100.0, {}, {});
    (void)donor.play(tl, s, D::fixedPlan(64));
    std::string chunk = donor.saveState();
    REQUIRE_FALSE(chunk.empty());
    return chunk;
}

struct Section {
    std::string name;
    OutlierPatch patch;
};

std::vector<Section> sections() {
    return {
        {"full preset", {}},
        {"delay off", {{R::kDelayEnabledId, 0.0}}},
        {"reverb off", {{R::kReverbEnabledId, 0.0}}},
        {"distortion Clean", {{R::kDistortionTypeId, 0.0}}},
        {"mod-matrix amounts 0",
         {{R::kModMatrixSlot0AmountId, 0.5}, {R::kModMatrixSlot1AmountId, 0.5}, {R::kModMatrixSlot2AmountId, 0.5},
          {R::kModMatrixSlot3AmountId, 0.5}, {R::kModMatrixSlot4AmountId, 0.5}, {R::kModMatrixSlot5AmountId, 0.5},
          {R::kModMatrixSlot6AmountId, 0.5}, {R::kModMatrixSlot7AmountId, 0.5}}},
        {"filter env amount 0", {{R::kFilterEnvAmountId, 0.5}}},
        {"mixer Crossfade", {{R::kMixerModeId, 0.0}}},
        {"OSC B level 0", {{R::kOscBLevelId, 0.0}}},
        {"OSC A level 0", {{R::kOscALevelId, 0.0}}},
    };
}

}  // namespace

TEST_CASE("Ruinae_PresetRateOutlierAttribution", "[ruinae][sample_rate][attribution]") {
    const std::array<const char*, 3> presets{"Pads/Xenoform", "Experimental/Glass_Automaton", "Textures/Vowel_Ghost"};
    constexpr std::array<double, 4> kRates{44100.0, 48000.0, 96000.0, 192000.0};
    const OutlierHooks hooks = makeOutlierHooks();

    std::string table = "preset | section | rate | rms vs 44.1k dB | band distance dB | correlation vs 44.1k\n";
    std::string verdicts;
    for (const char* preset : presets) {
        const std::filesystem::path file =
            std::filesystem::path(RUINAE_RESOURCES_DIR "/presets") / (std::string(preset) + ".vstpreset");
        const std::string presetChunk = T::ProcessAllocationDetail::componentChunkOf(file);
        INFO("preset " << file.string());
        REQUIRE_FALSE(presetChunk.empty());

        std::string attribution;
        for (const auto& sec : sections()) {
            T::ProbeScenario s;
            s.named(sec.name).lasting(2.5).state(presetStateWith(presetChunk, sec.patch));
            s.note(0.05, 60, 0.8f, 1.3).note(0.4, 64, 0.7f, 0.9);
            D::Features ref;
            bool refSounds = false;
            bool withinBars = true;
            for (const double sr : kRates) {
                const D::Timeline tl = D::buildTimeline(s, sr, {}, {});
                const D::Render r = D::freshRender(hooks, s, tl, sr, D::fixedPlan(512));
                INFO(preset << ", " << sec.name << " at " << sr << " Hz");
                REQUIRE_FALSE(r.stateRefused);
                REQUIRE_FALSE(r.setupRefused);
                CHECK(r.processErrors == 0);
                CHECK(r.nonFinite == 0u);
                const bool sounds = r.peak() > 1e-4;
                if (sr == kRates[0]) {
                    refSounds = sounds;
                    if (sec.name == "full preset") CHECK(sounds);
                    ref = D::extractFeatures(r, s, true);
                    REQUIRE(ref.bandsDb.size() == static_cast<std::size_t>(D::kNumBands));
                    continue;
                }
                if (refSounds) CHECK(sounds);
                const D::Features f = D::extractFeatures(r, s, true);
                double s2 = 0.0;
                for (std::size_t b = 0; b < ref.bandsDb.size(); ++b) {
                    const double d = f.bandsDb[b] - ref.bandsDb[b];
                    s2 += d * d;
                }
                const double rms = f.rmsDb - ref.rmsDb;
                const double dist = std::sqrt(s2 / D::kNumBands);
                const double corr = f.correlation - ref.correlation;
                if (!refSounds || std::fabs(rms) > 0.5 || dist > 1.5 || std::fabs(corr) > 0.05) withinBars = false;
                table += std::string(preset) + " | " + sec.name + " | " + D::fmt(sr / 1000.0, 4) + "k | " +
                         D::fmt(rms, 3) + " | " + D::fmt(dist, 3) + " | " + D::fmt(corr, 3) +
                         (refSounds ? "" : " (silent at 44.1k)") + "\n";
            }
            if (sec.name != "full preset" && withinBars) attribution += (attribution.empty() ? "" : ", ") + sec.name;
        }
        verdicts += "ATTRIBUTION " + std::string(preset) + ": " + (attribution.empty() ? "none" : attribution) + "\n";
    }
    WARN(table + verdicts);
}

}} // namespace KRATE_UNITY_ID
