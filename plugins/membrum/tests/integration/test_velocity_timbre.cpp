// ==============================================================================
// Velocity timbre through the processor (T8.4, MB-267)
// ==============================================================================
// The exciter-level SC-004 test (unit/exciters/test_velocity_mapping.cpp) measures
// a bare ExciterBank, and the old processor case accepted an inversion, so every
// velocity test stayed green while factory pads got darker when hit harder. These
// cases measure the instrument: the 16-bus processor, master at its default -6 dB,
// 48 kHz, block 256, 300 ms, the centroid of the first 200 ms read WITHOUT the
// 200 ms truncation (user ruling 2026-11-26, T4.13's second ruling point 1: the
// zeroed edge of the truncated frames dominates a low kick).
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "dsp/default_kit.h"
#include "dsp/pad_config.h"
#include "state/state_codec.h"

#include "membrum_processor_rig.h"

#include "public.sdk/source/common/memorystream.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace Membrum::TestRig;

constexpr double kSR = 48000.0;
constexpr int kBS = 256;
constexpr int kRenderSamples = 14400; // 300 ms

struct Hit
{
    double centroidHz = 0.0;
    double peakDb = -160.0;
};

Hit hitOf(const FactoryKit& kit, int note, float velocity)
{
    ProcessorRig rig(kSR, kBS);
    loadKitInto(rig, kit);
    const auto r = render(rig, {onAt(0, note, velocity)}, kRenderSamples);
    const auto f = analyseHit(r.L, r.R, kSR, false, r.nonFinite, true);
    return {f.centroidHz, f.peakDb};
}

// The vel 127 peak of a configuration row is the mean of the dBFS peaks of 8 hits (hit numbers 0..7, each
// seeds the hit's noise) (T4.38, user ruling 2026-11-27, Q6: the MARGIN rule's context; a single Clap hit
// swings about 2.4 dB with its noise draw).
constexpr int kPeakHits = 8;

double meanPeakDb(const FactoryKit& kit, int note, float velocity)
{
    ProcessorRig rig(kSR, kBS);
    double sum = 0.0;
    for (int hit = 0; hit < kPeakHits; ++hit)
    {
        loadKitInto(rig, kit);
        rig.proc->voicePoolForTest().setPadHitCountForTest(note - 36, static_cast<std::uint32_t>(hit));
        const auto r = render(rig, {onAt(0, note, velocity)}, kRenderSamples);
        const auto f = analyseHit(r.L, r.R, kSR, false, r.nonFinite, true);
        sum += f.peakDb;
    }
    return sum / kPeakHits;
}

// The factory check reads the mean of 32 hits (T4.13's probe-8 method, widened): the pad's hit number is
// set per hit (0..31, it seeds the hit's noise), the untruncated magnitude spectra of the hits are averaged
// and the centroid is taken of the mean. One hit sits inside the per-hit spread (Ghost Bones 38 reads 0.885
// on hit 0 and 0.936 on the 8-hit mean). 32, not 8 (T8.6, the user's margin rule 2026-11-26): over eight
// disjoint hit sets the ratio of one pad spread up to 0.66 dB on 8-hit means (Ghost Bones 38) and up to
// 0.47 dB on 32-hit means (Latin Perc 42), and six pads that were inside twice their 8-hit spread clear it.
constexpr int kMeanHits = 32;

double meanCentroidHz(ProcessorRig& rig, const FactoryKit& kit, int note, float velocity)
{
    constexpr int n200 = static_cast<int>(kSR * 0.2);
    std::vector<double> acc;
    for (int hit = 0; hit < kMeanHits; ++hit)
    {
        loadKitInto(rig, kit);
        rig.proc->voicePoolForTest().setPadHitCountForTest(note - 36, static_cast<std::uint32_t>(hit));
        const auto r = render(rig, {onAt(0, note, velocity)}, kRenderSamples);
        std::vector<float> mono(r.L.size());
        for (std::size_t i = 0; i < mono.size(); ++i)
            mono[i] = 0.5f * (r.L[i] + r.R[i]);
        const auto mag = detail::avgSpectrum(mono, n200, 4096, 1024, false, static_cast<int>(mono.size()));
        if (acc.empty())
            acc.assign(mag.size(), 0.0);
        for (std::size_t k = 0; k < mag.size(); ++k)
            acc[k] += mag[k] / kMeanHits;
    }
    const double binHz = kSR / 4096.0;
    double num = 0.0;
    double den = 0.0;
    for (std::size_t k = 1; k < acc.size(); ++k)
    {
        num += static_cast<double>(k) * binHz * acc[k];
        den += acc[k];
    }
    return den > 0.0 ? num / den : 0.0;
}

// The default kit with pad 0 (note 36) edited, written as a kit blob (reaches fields with no parameter).
FactoryKit kitWithPad0(const std::function<void(Membrum::PadConfig&)>& edit)
{
    std::array<Membrum::PadConfig, Membrum::kNumPads> pads{};
    Membrum::DefaultKit::apply(pads);
    edit(pads[0]);
    Membrum::State::KitSnapshot snap;
    for (std::size_t p = 0; p < pads.size(); ++p)
        snap.pads[p] = Membrum::State::toPadSnapshot(pads[p]);
    Steinberg::MemoryStream ms;
    Membrum::State::writeKitBlob(&ms, snap);
    FactoryKit k;
    k.name = "synthetic pad 0";
    const auto* data = reinterpret_cast<const std::uint8_t*>(ms.getData());
    k.comp.assign(data, data + ms.getSize());
    k.ok = !k.comp.empty();
    return k;
}

struct Config
{
    const char* name;
    std::function<void(Membrum::PadConfig&)> edit;
};

std::vector<Config> sevenConfigs()
{
    using Membrum::BodyModelType;
    using Membrum::ExciterType;
    std::vector<Config> c;
    // The two Impulse / Membrane rows set tsPitchEnvTime 0 (user ruling 2026-11-26, Q5 b): with the default
    // pitch glide, size 0.2 and 0.85 read as one sound. Size 0.2 then read 0.759 (inverted); T4.38 (fixed
    // Hertz contact-noise fraction, click drive at the strike level) brings it above 1.
    c.push_back({"Impulse/Membrane size 0.2", [](Membrum::PadConfig& p) {
                     p.exciterType = ExciterType::Impulse;
                     p.bodyModel = BodyModelType::Membrane;
                     p.size = 0.2f;
                     p.tsPitchEnvTime = 0.0f;
                 }});
    c.push_back({"Impulse/Membrane size 0.85", [](Membrum::PadConfig& p) {
                     p.exciterType = ExciterType::Impulse;
                     p.bodyModel = BodyModelType::Membrane;
                     p.size = 0.85f;
                     p.tsPitchEnvTime = 0.0f;
                 }});
    c.push_back({"Mallet/Membrane pitch envelope", [](Membrum::PadConfig& p) {
                     p.exciterType = ExciterType::Mallet;
                     p.bodyModel = BodyModelType::Membrane;
                     p.tsPitchEnvTime = 0.3f;
                     p.tsPitchEnvStart = 0.7f;
                     p.tsPitchEnvEnd = 0.3f;
                 }});
    c.push_back({"NoiseBurst/Membrane snare", [](Membrum::PadConfig& p) {
                     p.exciterType = ExciterType::NoiseBurst;
                     p.bodyModel = BodyModelType::Membrane;
                     p.noiseLayerMix = 0.65f;
                     p.noiseLayerGain = 6.2f;
                 }});
    c.push_back({"Impulse/Bell", [](Membrum::PadConfig& p) {
                     p.exciterType = ExciterType::Impulse;
                     p.bodyModel = BodyModelType::Bell;
                 }});
    c.push_back({"Friction/String", [](Membrum::PadConfig& p) {
                     p.exciterType = ExciterType::Friction;
                     p.bodyModel = BodyModelType::String;
                 }});
    c.push_back({"Clap/NoiseBody", [](Membrum::PadConfig& p) {
                     p.exciterType = ExciterType::Clap;
                     p.bodyModel = BodyModelType::NoiseBody;
                 }});
    return c;
}

void checkKit(int kitIndex)
{
    constexpr std::array<int, 3> kNotes{36, 38, 42};
    const auto kit = loadFactoryKit(kitIndex);
    REQUIRE(kit.ok);
    ProcessorRig rig(kSR, kBS);
    for (const int note : kNotes)
    {
        const double lo = meanCentroidHz(rig, kit, note, 40.0f / 127.0f);
        const double hi = meanCentroidHz(rig, kit, note, 1.0f);
        INFO("kit " << kit.name << " note " << note << " " << kMeanHits << "-hit mean centroid(vel 40) " << lo
                    << " Hz, centroid(vel 127) " << hi << " Hz, ratio " << (lo > 0.0 ? hi / lo : 0.0));
        REQUIRE(lo > 0.0);
        CHECK(hi / lo >= 1.0);
    }
}

} // namespace

// Instrument-level bar (user ruling 2026-11-26): direction, ratio > 1.0. The 2x value of SC-005 / FR-016
// holds only at exciter level (unit/exciters/test_velocity_mapping.cpp); each reading is printed against 2x.
// Mallet/Membrane with the pitch envelope read 0.339 until T4.43 (the soft Hertz contact barely excited the
// envelope's 501 Hz start); the envelope's depth now follows the strike energy (v^2), 1.774 on hit 0 (1.745
// to 1.880 over hits 0..7). The vel 127 peak is the 8-hit mean (meanPeakDb).
TEST_CASE("Velocity timbre (SC-005): a vel 127 hit is brighter than vel 30 through the processor",
          "[membrum][processor][velocity][sc005]")
{
    for (const auto& cfg : sevenConfigs())
    {
        const auto kit = kitWithPad0(cfg.edit);
        REQUIRE(kit.ok);
        const Hit lo = hitOf(kit, 36, 30.0f / 127.0f);
        const Hit hi = hitOf(kit, 36, 1.0f);
        const double hiPeakDb = meanPeakDb(kit, 36, 1.0f);
        REQUIRE(lo.centroidHz > 0.0);
        const double ratio = hi.centroidHz / lo.centroidHz;
        std::printf("SC-005 processor | %s | centroid(vel 30) %.1f Hz | centroid(vel 127) %.1f Hz | ratio %.3f | 2x %s"
                    " | vel 127 peak hit 0 %.2f dBFS, %d-hit mean %.2f dBFS\n",
                    cfg.name, lo.centroidHz, hi.centroidHz, ratio, ratio >= 2.0 ? "met" : "not met", hi.peakDb,
                    kPeakHits, hiPeakDb);
        INFO(cfg.name << ": centroid(vel 30) " << lo.centroidHz << " Hz, centroid(vel 127) " << hi.centroidHz
                      << " Hz, ratio " << ratio << " (2x bar: " << (ratio >= 2.0 ? "met" : "not met")
                      << "), vel 127 peak " << kPeakHits << "-hit mean " << hiPeakDb << " dBFS");
        CHECK(ratio > 1.0);
        CHECK(hiPeakDb - (-7.0) < -0.5);
    }
}

// One case per factory kit, per-push. Known-red pads (kit data, owned by T5.14): World Metal 36 / 38,
// Ghost Bones 38 / 42, Glass Bell Garden 36 / 38, Experimental FX Kit 38. The note-42 hats of eight kits and
// Cajon and Frames 38, red since T4.5, brighten with velocity since T4.38 (wash and NoiseBurst noise at the
// measured strike level, Hertz contact noise a fixed fraction of the pulse).
#define VELOCITY_TIMBRE_KIT_CASE(idx, kitName)                                                          \
    TEST_CASE("Velocity timbre: no pad of " kitName " gets darker when hit harder",                     \
              "[membrum][processor][velocity][factory]")                                                \
    {                                                                                                   \
        static_assert(std::string_view(kFactoryKits[idx].name) == kitName);                             \
        checkKit(idx);                                                                                  \
    }

VELOCITY_TIMBRE_KIT_CASE(0, "Acoustic Studio Kit")
VELOCITY_TIMBRE_KIT_CASE(1, "Jazz Brushes")
VELOCITY_TIMBRE_KIT_CASE(2, "Orchestral")
VELOCITY_TIMBRE_KIT_CASE(3, "Rock Big Room")
VELOCITY_TIMBRE_KIT_CASE(4, "Vintage Wood")
VELOCITY_TIMBRE_KIT_CASE(5, "808 Electronic Kit")
VELOCITY_TIMBRE_KIT_CASE(6, "909 Drum Machine")
VELOCITY_TIMBRE_KIT_CASE(7, "LinnDrum CR-78")
VELOCITY_TIMBRE_KIT_CASE(8, "Modular West Coast")
VELOCITY_TIMBRE_KIT_CASE(9, "Trap Modern")
VELOCITY_TIMBRE_KIT_CASE(10, "Cajon and Frames")
VELOCITY_TIMBRE_KIT_CASE(11, "Hand Drums")
VELOCITY_TIMBRE_KIT_CASE(12, "Latin Perc")
VELOCITY_TIMBRE_KIT_CASE(13, "Tabla")
VELOCITY_TIMBRE_KIT_CASE(14, "World Metal")
VELOCITY_TIMBRE_KIT_CASE(15, "Chaos Engine")
VELOCITY_TIMBRE_KIT_CASE(16, "Drone and Sustain")
VELOCITY_TIMBRE_KIT_CASE(17, "Experimental FX Kit")
VELOCITY_TIMBRE_KIT_CASE(18, "Ghost Bones")
VELOCITY_TIMBRE_KIT_CASE(19, "Glass Bell Garden")
