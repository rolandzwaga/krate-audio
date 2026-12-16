// ==============================================================================
// No sub-audio DC-blocker tail (fix plan T4.27, MB-275)
// ==============================================================================
// The tone shaper ran a 5 Hz DC blocker whenever Drive or Fold was above 0. A
// high-pass turns sub-audio content of its input (here the Friction burst's
// one-signed push) into a recovery tail with its own ~32 ms time constant, so
// pads with Drive or Fold rang on about 38 dB under the peak for ~100 ms
// whatever Decay was set to (Chaos Engine 41, Experimental FX Kit 47, 48, 50).
//
// The run measured both suspected sources (ruling (A), 2026-11-26):
//   - Drive and Fold add no DC: both curves are odd (ReciprocalSqrt with
//     asymmetry 0, sine fold), so the blocker had nothing of theirs to remove
//     (case 2 asserts it, without any blocker);
//   - the Friction burst carries the DC, and that is physical: a one-signed bow
//     push carries area, as every strike exciter does (case 1 records it, no
//     bar).
// The blocker is therefore removed; case 3 is the red that it caused.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "membrum_processor_rig.h"

#include "dsp/exciters/friction_exciter.h"
#include "dsp/pad_config.h"
#include "dsp/tone_shaper.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

using Membrum::TestRig::FactoryKit;
using Membrum::TestRig::ProcessorRig;

constexpr double kSR     = 48000.0;
constexpr int    kBS     = 256;
constexpr float  kVel100 = 100.0f / 127.0f;
constexpr int    kFrame  = 480;  // 10 ms

/// The factory pads' Friction Pressure values and (Drive, Fold) pairs.
struct DcTailFactorySettings
{
    std::vector<float> frictionPressures;
    std::vector<std::pair<float, float>> driveFold;
};

DcTailFactorySettings collectDcTailFactorySettings()
{
    DcTailFactorySettings fs;
    for (int k = 0; k < static_cast<int>(Membrum::TestRig::kFactoryKits.size()); ++k)
    {
        const FactoryKit kit = Membrum::TestRig::loadFactoryKit(k);
        REQUIRE(kit.ok);
        ProcessorRig rig(kSR, kBS);
        Membrum::TestRig::loadKitInto(rig, kit);
        for (int pad = 0; pad < Membrum::kNumPads; ++pad)
        {
            const auto& cfg = rig.proc->voicePoolForTest().padConfig(pad);
            if (cfg.enabled < 0.5f)
                continue;
            if (cfg.exciterType == Membrum::ExciterType::Friction &&
                std::find(fs.frictionPressures.begin(), fs.frictionPressures.end(),
                          cfg.frictionPressure) == fs.frictionPressures.end())
                fs.frictionPressures.push_back(cfg.frictionPressure);
            if (cfg.tsDriveAmount > 0.0f || cfg.tsFoldAmount > 0.0f)
            {
                const std::pair<float, float> p{cfg.tsDriveAmount, cfg.tsFoldAmount};
                if (std::find(fs.driveFold.begin(), fs.driveFold.end(), p) == fs.driveFold.end())
                    fs.driveFold.push_back(p);
            }
        }
    }
    return fs;
}

/// One Friction burst, every sample while the exciter is active (at most 1 s).
std::vector<float> renderFrictionBurst(float pressure, float velocity)
{
    Membrum::FrictionExciter e;
    e.prepare(kSR, 0);
    e.setPressure(pressure);
    e.trigger(velocity);
    std::vector<float> y;
    y.reserve(static_cast<std::size_t>(kSR));
    for (int n = 0; n < static_cast<int>(kSR); ++n)
    {
        y.push_back(e.process(0.0f));
        if (!e.isActive())
            break;
    }
    return y;
}

/// Double-precision RBJ lowpass biquad, used to read a signal's content below 20 Hz.
struct DcTailLowpass
{
    double b0 = 0.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;

    DcTailLowpass(double fc, double q)
    {
        const double w0 = 2.0 * std::numbers::pi * fc / kSR;
        const double alpha = std::sin(w0) / (2.0 * q);
        const double c = std::cos(w0);
        const double a0 = 1.0 + alpha;
        b0 = (1.0 - c) / 2.0 / a0;
        b1 = (1.0 - c) / a0;
        b2 = b0;
        a1 = -2.0 * c / a0;
        a2 = (1.0 - alpha) / a0;
    }

    void run(std::vector<double>& x) const
    {
        double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
        for (double& s : x)
        {
            const double y = b0 * s + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1;
            x1 = s;
            y2 = y1;
            y1 = y;
            s = y;
        }
    }
};

/// RMS of the content below 20 Hz of `y` over [t0, t1) seconds, in dB re the
/// peak |y|: a 4th-order Butterworth lowpass at 20 Hz run forward and backward
/// (zero phase, 8th-order magnitude).
double subAudioDbRePeak(const std::vector<float>& y, double t0, double t1)
{
    double peak = 0.0;
    for (float s : y)
        peak = std::max(peak, static_cast<double>(std::abs(s)));
    std::vector<double> x(y.begin(), y.end());
    const DcTailLowpass s1(20.0, 0.5411961001461970);
    const DcTailLowpass s2(20.0, 1.3065629648763766);
    s1.run(x);
    s2.run(x);
    std::reverse(x.begin(), x.end());
    s1.run(x);
    s2.run(x);
    std::reverse(x.begin(), x.end());
    const auto i0 = static_cast<std::size_t>(t0 * kSR);
    const auto i1 = std::min(x.size(), static_cast<std::size_t>(t1 * kSR));
    double acc = 0.0;
    for (std::size_t i = i0; i < i1; ++i)
        acc += x[i] * x[i];
    const double rms = std::sqrt(acc / static_cast<double>(std::max<std::size_t>(1, i1 - i0)));
    return 20.0 * std::log10(std::max(rms, 1.0e-30) / std::max(peak, 1.0e-30));
}

/// decay60 (T1.23's measure): 10 ms RMS frames; from the loudest frame to where
/// the envelope falls 60 dB below it for good, interpolated in dB. `envelope`
/// receives the first 16 frame levels (dB).
double decay60(const std::vector<float>& y, std::string& envelope)
{
    const std::size_t frames = y.size() / kFrame;
    std::vector<double> db(frames, -300.0);
    for (std::size_t f = 0; f < frames; ++f)
    {
        double acc = 0.0;
        for (int i = 0; i < kFrame; ++i)
        {
            const double s = y[f * kFrame + static_cast<std::size_t>(i)];
            acc += s * s;
        }
        const double rms = std::sqrt(acc / kFrame);
        db[f] = rms > 1.0e-15 ? 20.0 * std::log10(rms) : -300.0;
    }
    std::size_t peak = 0;
    for (std::size_t f = 1; f < frames; ++f)
        if (db[f] > db[peak])
            peak = f;
    for (std::size_t f = 0; f < std::min<std::size_t>(frames, 16); ++f)
        envelope += std::to_string(static_cast<int>(std::lround(db[f]))) + " ";
    const double floorDb = db[peak] - 60.0;
    std::size_t last = peak;
    for (std::size_t f = peak; f < frames; ++f)
        if (db[f] > floorDb)
            last = f;
    const double frameS = static_cast<double>(kFrame) / kSR;
    if (last + 1 >= frames)
        return static_cast<double>(frames - peak) * frameS;
    const double a = db[last];
    const double b = std::max(db[last + 1], floorDb - 60.0);
    const double t = (a - floorDb) / std::max(1.0e-9, a - b);
    return (static_cast<double>(last - peak) + std::clamp(t, 0.0, 1.0)) * frameS;
}

/// One hit of `note` (velocity 100) on a fresh processor holding factory kit
/// `kitIndex`, per-pad Decay 0.2, noise and click mixes 0 (T1.23's fresh-processor
/// measurement); the pad's Drive / Fold kept (`keepShaper`) or set to 0. Mono, 3 s
/// from the note-on.
///
/// The reference (Drive and Fold at 0) is level-matched to the shaper (second
/// ruling, 2026-11-26): its Level is scaled by the shaper's small-signal gain,
/// 1 + fold x (fold x pi - 1) (the sine fold's slope fold x pi, mixed by fold;
/// Drive's makeup already gives 1). Otherwise a quieter render ends one 10 ms
/// frame earlier at decay60's floor (FX 50, Fold 0.18: gain 0.9218, -0.7 dB).
std::vector<float> renderDcTailPad(int kitIndex, int note, bool keepShaper)
{
    using Membrum::TestRig::paramAt;
    const FactoryKit kit = Membrum::TestRig::loadFactoryKit(kitIndex);
    REQUIRE(kit.ok);
    ProcessorRig rig(kSR, kBS);
    Membrum::TestRig::loadKitInto(rig, kit);
    const int pad = note - 36;
    double referenceLevel = 0.0;
    {
        const auto& cfg = rig.proc->voicePoolForTest().padConfig(pad);
        REQUIRE((cfg.tsDriveAmount > 0.0f || cfg.tsFoldAmount > 0.0f));
        const double fold = cfg.tsFoldAmount;
        const double gain = 1.0 + fold * (fold * std::numbers::pi - 1.0);
        referenceLevel = static_cast<double>(cfg.level) * gain;
        REQUIRE(referenceLevel > 0.0);
        REQUIRE(referenceLevel <= 1.0);
    }
    const auto id = [pad](int offset) {
        return static_cast<Steinberg::Vst::ParamID>(Membrum::padParamId(pad, offset));
    };
    std::vector<Membrum::TestRig::RigEvent> evs{paramAt(0, id(Membrum::kPadDecay), 0.2),
                                                paramAt(0, id(Membrum::kPadNoiseLayerMix), 0.0),
                                                paramAt(0, id(Membrum::kPadClickLayerMix), 0.0)};
    if (!keepShaper)
    {
        evs.push_back(paramAt(0, id(Membrum::kPadTSDriveAmount), 0.0));
        evs.push_back(paramAt(0, id(Membrum::kPadTSFoldAmount), 0.0));
        evs.push_back(paramAt(0, id(Membrum::kPadLevel), referenceLevel));
    }
    // The parameters land one block before the note-on.
    evs.push_back(Membrum::TestRig::onAt(kBS, note, kVel100));
    const auto r = Membrum::TestRig::render(rig, evs, kBS + static_cast<int>(3.0 * kSR), false);
    REQUIRE(r.nonFinite == 0);
    std::vector<float> mono;
    mono.reserve(r.L.size() - kBS);
    for (std::size_t i = kBS; i < r.L.size(); ++i)
        mono.push_back(0.5f * (r.L[i] + r.R[i]));
    return mono;
}

} // namespace

// ------------------------------------------------------------------------------
// 1. The Friction burst's DC is recorded, not bounded (ruling (A), 2026-11-26:
//    a one-signed bow push carries area; it is the physical excitation).
// ------------------------------------------------------------------------------
TEST_CASE("DC tail: the Friction burst's mean is recorded (physical push, no bar)",
          "[dc_tail][exciter][friction]")
{
    const DcTailFactorySettings fs = collectDcTailFactorySettings();
    std::vector<float> pressures{0.0f};
    for (float p : fs.frictionPressures)
        if (std::find(pressures.begin(), pressures.end(), p) == pressures.end())
            pressures.push_back(p);
    REQUIRE(pressures.size() > 1);  // the factory kits hold Friction pads

    double worst = 0.0;
    std::string worstAt;
    for (float pressure : pressures)
    {
        for (float velocity : {0.3f, 1.0f})
        {
            const std::vector<float> y = renderFrictionBurst(pressure, velocity);
            double sum = 0.0;
            double peak = 0.0;
            for (float s : y)
            {
                sum += s;
                peak = std::max(peak, static_cast<double>(std::abs(s)));
            }
            const auto n = static_cast<double>(y.size());
            const double ratio = std::abs(sum / n) / std::max(peak, 1.0e-30);
            INFO("pressure " << pressure << " velocity " << velocity << ": active " << y.size()
                             << " samples, mean " << sum / n << ", peak " << peak);
            CHECK(peak > 0.0);
            CHECK(Krate::DSP::detail::isFinite(static_cast<float>(sum)));
            if (ratio > worst)
            {
                worst = ratio;
                worstAt = "pressure " + std::to_string(pressure) + " velocity " +
                          std::to_string(velocity);
            }
        }
    }
    WARN(pressures.size() << " pressures x velocities 0.3 / 1.0: worst burst |mean| / peak "
                          << worst << " (" << worstAt << "), recorded only");
}

// ------------------------------------------------------------------------------
// 2. Drive and Fold add no sub-audio content to a zero-mean burst.
// ------------------------------------------------------------------------------
TEST_CASE("DC tail: tone-shaper Drive and Fold add no sub-audio tail to a zero-mean burst",
          "[dc_tail][tone_shaper]")
{
    // Zero-mean decaying 200 Hz burst, peak 0.5, decay time constant 50 ms: the
    // first difference of e^(-t/50ms) sin(2 pi 200 t), which starts and ends at
    // 0, so its samples sum to zero.
    const int n = static_cast<int>(0.5 * kSR);
    std::vector<float> burst(static_cast<std::size_t>(n));
    {
        std::vector<double> d(static_cast<std::size_t>(n));
        double prev = 0.0;
        double peak = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / kSR;
            const double s = std::exp(-t / 0.05) * std::sin(2.0 * std::numbers::pi * 200.0 * t);
            d[static_cast<std::size_t>(i)] = s - prev;
            prev = s;
            peak = std::max(peak, std::abs(d[static_cast<std::size_t>(i)]));
        }
        for (int i = 0; i < n; ++i)
            burst[static_cast<std::size_t>(i)] =
                static_cast<float>(0.5 * d[static_cast<std::size_t>(i)] / peak);
    }

    const DcTailFactorySettings fs = collectDcTailFactorySettings();
    std::vector<std::pair<float, float>> pairs{{0.30f, 0.30f}};
    for (const auto& p : fs.driveFold)
        if (std::find(pairs.begin(), pairs.end(), p) == pairs.end())
            pairs.push_back(p);
    REQUIRE(pairs.size() > 1);  // the factory kits use Drive / Fold

    // The input's own content below 20 Hz, for reference.
    const double inputDb = subAudioDbRePeak(burst, 0.050, 0.150);

    double worst = -1000.0;
    std::string worstPair;
    for (const auto& [drive, fold] : pairs)
    {
        Membrum::ToneShaper ts;
        ts.prepare(kSR);
        ts.setDriveAmount(drive);
        ts.setFoldAmount(fold);
        std::vector<float> out(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i)
            out[static_cast<std::size_t>(i)] = ts.processSample(burst[static_cast<std::size_t>(i)]);
        const double db = subAudioDbRePeak(out, 0.050, 0.150);
        INFO("drive " << drive << " fold " << fold << ": energy below 20 Hz over 50-150 ms "
                      << db << " dB re peak (input alone " << inputDb << " dB)");
        CHECK(db <= -60.0);
        if (db > worst)
        {
            worst = db;
            worstPair = std::to_string(drive) + " / " + std::to_string(fold);
        }
    }
    WARN(pairs.size() << " drive / fold pairs; worst sub-20 Hz level " << worst << " dB re peak ("
                      << worstPair << "); input alone " << inputDb << " dB");
}

// ------------------------------------------------------------------------------
// 3. Through the full voice, Drive and Fold leave decay60 alone.
// ------------------------------------------------------------------------------
TEST_CASE("DC tail: a pad's Drive and Fold do not lengthen its decay60 at Decay 0.2",
          "[dc_tail][tone_shaper][preset]")
{
    struct Pad
    {
        int kitIndex;  // into Membrum::TestRig::kFactoryKits
        int note;
    };
    // Chaos Engine (15) 41: NoiseBody + Friction, Drive 0.30 / Fold 0.30;
    // Experimental FX Kit (17) 47, 48, 50.
    static constexpr std::array<Pad, 4> kPads{{{15, 41}, {17, 47}, {17, 48}, {17, 50}}};
    for (const auto& p : kPads)
    {
        const auto& ref = Membrum::TestRig::kFactoryKits[static_cast<std::size_t>(p.kitIndex)];
        std::string envWith;
        std::string envWithout;
        const double with = decay60(renderDcTailPad(p.kitIndex, p.note, true), envWith);
        const double without = decay60(renderDcTailPad(p.kitIndex, p.note, false), envWithout);
        const double ratio = with / without;
        INFO(ref.name << " " << p.note << ": decay60 with Drive / Fold " << with
                      << " s, with Drive and Fold at 0 (level-matched) " << without
                      << " s, ratio " << ratio
                      << "\n  env with:    " << envWith << "\n  env without: " << envWithout);
        WARN(ref.name << " " << p.note << ": decay60 ratio " << ratio << " (" << with << " / "
                      << without << " s)");
        CHECK(ratio <= 1.10);
        CHECK(ratio >= 0.90);
    }
}

}} // namespace KRATE_UNITY_ID
