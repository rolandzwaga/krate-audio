// ==============================================================================
// Two-mass head pair coupling (fix plan T4.20: MB-231, PLAUSIBLE, VERIFY-FIRST)
// ==============================================================================
// MB-231 (CONFIRMED by the verification on 95e68b5b: with the shell at coupling
// 0.5 the only head peaks were 200.00 and 318.75 Hz, nothing within 1 % of
// f2 = 293.89 Hz, and at 0.05 no beat trough): the head-to-shell stage is
// feedforward only, so a coupled Membrane kept exactly the modes of the
// uncoupled head. User ruling 2026-11-27 (pre-authorized): build the two-mass
// head pair on a new per-pad Head Coupling (offset 69, default 0); the beating
// bar is the spacing between the first two troughs, 1 / (f2 - f1). Fletcher
// and Rossing (The Physics of Musical Instruments, 2nd ed., 1998, sec. 18.9)
// model the coupled (0,1) pair of a two-headed drum as a two-mass oscillator:
//     f1 = f0,   f2 = sqrt(f0^2 + 2 fc^2)
// and measure a bass drum with fc = 67 Hz whose (0,1) pair sits at 44 and
// 104 Hz. The mapping the plan defines: fc = c x kHeadPairFcRatio x f0 with
// kHeadPairFcRatio = 67 / 44 (the F&R bass drum), c = Head Coupling.
//
// Setup (plan T4.20 step 1, the control per the ruling): DrumVoice at 48 kHz,
// Membrane, Impulse, size 0.398 (natural f0 = 500 x 0.1^0.398 = 200 Hz,
// natural_fundamental.h), airLoading 0, modeScatter 0, decay 1, noise and
// click mix 0, velocity 1, shell off, Head Coupling 0.5 -> fc = 152.3 Hz,
// f2 = 293.6 Hz. A Hann-windowed DFT of the whole 2 s
// render, evaluated on a 0.25 Hz grid over 150-350 Hz, must show a peak within
// 1 % of each of f1 and f2, each at least 20 dB above the band's median.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "dsp/bodies/membrane_mapper.h"
#include "dsp/body_model_type.h"
#include "dsp/drum_voice.h"
#include "dsp/exciter_type.h"

#include <krate/dsp/core/window_functions.h>
#include <krate/dsp/primitives/biquad.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <numbers>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

constexpr double kHpSampleRate   = 48000.0;
constexpr int    kHpBlock        = 256;
constexpr int    kHpRenderLength = 96000;   // 2 s at 48 kHz
constexpr float  kHpSize         = 0.398f;  // natural f0 = 200 Hz
constexpr float  kHpF0           = 200.0f;

// Fletcher and Rossing, The Physics of Musical Instruments, 2nd ed., sec. 18.9:
// bass drum (0,1) pair at 44 and 104 Hz with fc = 67 Hz. Typed from the source.
constexpr float kFrBassF1Hz = 44.0f;
constexpr float kFrBassF2Hz = 104.0f;
constexpr float kFrBassFcHz = 67.0f;
// F&R sec. 18.9: the same bass drum's (1,1) pair at 76 and 82 Hz.
constexpr float kFrBass11F1Hz = 76.0f;
constexpr float kFrBass11F2Hz = 82.0f;
// F&R Table 18.6 (36 cm side drum, "Drum" column): (0,1) pair 182 and 330 Hz.
constexpr float kFrSideF1Hz = 182.0f;
constexpr float kFrSideF2Hz = 330.0f;

// The plan's mapping constant: fc / f0 of the F&R bass drum.
constexpr float kPlanHeadPairFcRatio = kFrBassFcHz / kFrBassF1Hz;  // 1.523

// Two-mass normal mode (F&R sec. 18.9), typed here independently of the
// production helper DrumVoice::headPairUpperHz, which the second SECTION checks.
float twoMassUpperHz(float f0, float fc) noexcept
{
    return std::sqrt(f0 * f0 + 2.0f * fc * fc);
}

std::vector<float> renderCoupledMembrane(float headCoupling)
{
    Membrum::DrumVoice v;
    v.prepare(kHpSampleRate, 0u);
    v.setMaterial(0.5f);
    v.setSize(kHpSize);
    v.setDecay(1.0f);
    v.setStrikePosition(0.3f);
    v.setLevel(0.8f);
    v.setAirLoading(0.0f);
    v.setModeScatter(0.0f);
    v.setTensionModAmt(0.0f);
    v.setNoiseLayerMix(0.0f);
    v.setClickLayerMix(0.0f);
    v.setExciterType(Membrum::ExciterType::Impulse);
    v.setBodyModel(Membrum::BodyModelType::Membrane);
    v.setHeadCoupling(headCoupling);
    v.noteOn(1.0f);

    std::vector<float> out(static_cast<std::size_t>(kHpRenderLength), 0.0f);
    int pos = 0;
    while (pos < kHpRenderLength)
    {
        const int n = std::min(kHpBlock, kHpRenderLength - pos);
        v.processBlock(out.data() + pos, n);
        pos += n;
    }
    return out;
}

struct BandSpectrum
{
    std::vector<float> freqHz;
    std::vector<float> magDb;
};

// Hann-windowed DFT of the whole render, evaluated on a fine grid (the 2 s
// render resolves 0.5 Hz; a 0.25 Hz grid interpolates between bins). The FFT
// class caps at 8192 points (5.9 Hz bins), too coarse for a 1 % window at
// 200 Hz, so the band is evaluated directly.
BandSpectrum bandSpectrum(const std::vector<float>& x, float loHz, float hiHz, float stepHz)
{
    const std::size_t n = x.size();
    std::vector<float> w(n);
    Krate::DSP::Window::generateHann(w.data(), n);
    std::vector<double> xw(n);
    for (std::size_t i = 0; i < n; ++i)
        xw[i] = static_cast<double>(x[i]) * static_cast<double>(w[i]);

    BandSpectrum s;
    for (float f = loHz; f <= hiHz + 1e-3f; f += stepHz)
    {
        const double dphi = 2.0 * std::numbers::pi * static_cast<double>(f) / kHpSampleRate;
        const double cr = std::cos(dphi);
        const double ci = std::sin(dphi);
        double pr = 1.0;  // rotating phasor e^{-j k dphi}
        double pim = 0.0;
        double re = 0.0;
        double im = 0.0;
        for (std::size_t k = 0; k < n; ++k)
        {
            re += xw[k] * pr;
            im += xw[k] * pim;
            const double npr = pr * cr + pim * ci;
            const double npi = pim * cr - pr * ci;
            pr = npr;
            pim = npi;
        }
        const double mag = std::sqrt(re * re + im * im);
        s.freqHz.push_back(f);
        s.magDb.push_back(static_cast<float>(20.0 * std::log10(std::max(mag, 1e-20))));
    }
    return s;
}

float medianDb(std::vector<float> v)
{
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

struct PeakReading
{
    bool  found   = false;  // a local maximum inside the window
    float freqHz  = 0.0f;
    float magDb   = -400.0f;
};

// Highest local maximum of the grid inside [target (1 - tol), target (1 + tol)].
PeakReading peakNear(const BandSpectrum& s, float targetHz, float tol)
{
    PeakReading r;
    const float lo = targetHz * (1.0f - tol);
    const float hi = targetHz * (1.0f + tol);
    for (std::size_t i = 1; i + 1 < s.freqHz.size(); ++i)
    {
        if (s.freqHz[i] < lo || s.freqHz[i] > hi)
            continue;
        const bool localMax = s.magDb[i] > s.magDb[i - 1] && s.magDb[i] >= s.magDb[i + 1];
        if (localMax && s.magDb[i] > r.magDb)
        {
            r.found  = true;
            r.freqHz = s.freqHz[i];
            r.magDb  = s.magDb[i];
        }
    }
    return r;
}

} // namespace

TEST_CASE("Coupled Membrane shows the two-mass (01) doublet at f0 and sqrt(f0^2 + 2 fc^2) (MB-231)",
          "[membrum][drum_voice][coupling][MB231][physics]")
{
    SECTION("c = 0.5: peaks at f0 = 200 Hz and f2 = 293.6 Hz, each 20 dB above the 150-350 Hz median")
    {
        constexpr float c  = 0.5f;
        const float fc     = c * kPlanHeadPairFcRatio * kHpF0;     // 152.3 Hz
        const float f2     = twoMassUpperHz(kHpF0, fc);            // 293.6 Hz

        const auto x = renderCoupledMembrane(c);
        const auto s = bandSpectrum(x, 150.0f, 350.0f, 0.25f);
        const float med = medianDb(s.magDb);

        const PeakReading p1 = peakNear(s, kHpF0, 0.01f);
        const PeakReading p2 = peakNear(s, f2, 0.01f);

        // Evidence: every local maximum within 60 dB of the band's top, and
        // the level at f2 itself.
        const float top = *std::max_element(s.magDb.begin(), s.magDb.end());
        for (std::size_t i = 1; i + 1 < s.freqHz.size(); ++i)
        {
            if (std::abs(s.freqHz[i] - f2) < 0.13f)
                std::printf("MB231 c=0.5 level at f2 (%.2f Hz): %.2f dB above median, %.2f dB re top\n",
                            static_cast<double>(s.freqHz[i]),
                            static_cast<double>(s.magDb[i] - med),
                            static_cast<double>(s.magDb[i] - top));
            if (s.magDb[i] > s.magDb[i - 1] && s.magDb[i] >= s.magDb[i + 1]
                && s.magDb[i] > top - 60.0f)
                std::printf("MB231 c=0.5 local max %.2f Hz  %.2f dB above median\n",
                            static_cast<double>(s.freqHz[i]),
                            static_cast<double>(s.magDb[i] - med));
        }
        std::printf("MB231 c=0.5 fc=%.2f Hz f2=%.2f Hz | f1 peak found=%d at %.2f Hz, +%.2f dB | "
                    "f2 peak found=%d at %.2f Hz, +%.2f dB (bar 20 dB above median)\n",
                    static_cast<double>(fc), static_cast<double>(f2),
                    p1.found ? 1 : 0, static_cast<double>(p1.freqHz),
                    static_cast<double>(p1.magDb - med),
                    p2.found ? 1 : 0, static_cast<double>(p2.freqHz),
                    static_cast<double>(p2.magDb - med));

        INFO("f2 = " << f2 << " Hz, median " << med << " dB");
        INFO("f1 peak found " << p1.found << " at " << p1.freqHz << " Hz, " << (p1.magDb - med) << " dB above median");
        INFO("f2 peak found " << p2.found << " at " << p2.freqHz << " Hz, " << (p2.magDb - med) << " dB above median");
        CHECK(p1.found);
        CHECK(p1.magDb - med >= 20.0f);
        CHECK(p2.found);
        CHECK(p2.magDb - med >= 20.0f);
    }

    SECTION("F&R values: the coded constants and the two-mass law reproduce the bass drum pairs")
    {
        // The coded ratios against the F&R numbers typed above.
        CHECK(Membrum::Bodies::kHeadPairFcRatio01 == kPlanHeadPairFcRatio);
        CHECK(Membrum::Bodies::kHeadPairAmplitudeShare == 0.5f);

        // (0,1): DrumVoice::headPairUpperHz(44, 1) against F&R's 104 Hz
        // (sqrt(44^2 + 2 x 67^2) = 104.47 Hz).
        const float bassF2 = Membrum::DrumVoice::headPairUpperHz(kFrBassF1Hz, 1.0f);
        INFO("bass drum (0,1) f2 " << bassF2 << " Hz against F&R " << kFrBassF2Hz << " Hz");
        CHECK(std::abs(bassF2 - kFrBassF2Hz) <= 0.02f * kFrBassF2Hz);
        CHECK(std::abs(bassF2 - twoMassUpperHz(kFrBassF1Hz, kFrBassFcHz)) <= 0.01f);

        // (1,1): the coded (1,1) ratio at Head Coupling 1 against F&R's 82 Hz.
        const float bass11F2 = Membrum::Bodies::headPairUpperHz(
            kFrBass11F1Hz, 1.0f, Membrum::Bodies::kHeadPairFcRatio11);
        INFO("bass drum (1,1) f2 " << bass11F2 << " Hz against F&R " << kFrBass11F2Hz << " Hz");
        CHECK(std::abs(bass11F2 - kFrBass11F2Hz) <= 0.02f * kFrBass11F2Hz);

        // Side drum (INFO only: its lower mode is not the uncoupled batter
        // frequency, 227 Hz, so the formula is not an equality there).
        const float sideF2 = twoMassUpperHz(kFrSideF1Hz, kPlanHeadPairFcRatio * kFrSideF1Hz);
        const float sideFcImplied =
            std::sqrt((kFrSideF2Hz * kFrSideF2Hz - kFrSideF1Hz * kFrSideF1Hz) / 2.0f);
        std::printf("MB231 F&R bass (0,1) f2=%.2f Hz (F&R 104) | bass (1,1) f2=%.2f Hz (F&R 82) | "
                    "side f2 at ratio=%.2f Hz (F&R 330), side implied fc=%.2f Hz (fc/f1 %.3f vs %.3f)\n",
                    static_cast<double>(bassF2), static_cast<double>(bass11F2),
                    static_cast<double>(sideF2), static_cast<double>(sideFcImplied),
                    static_cast<double>(sideFcImplied / kFrSideF1Hz),
                    static_cast<double>(kPlanHeadPairFcRatio));
        INFO("side drum f2 at the plan ratio " << sideF2 << " Hz against F&R " << kFrSideF2Hz
             << " Hz; implied fc " << sideFcImplied << " Hz");
        SUCCEED();
    }

    SECTION("c = 0.05: the 190-210 Hz band beats, troughs 1 / (f2 - f1) = 0.87 s apart (+-10 %)")
    {
        constexpr float c   = 0.05f;
        const float fc      = c * kPlanHeadPairFcRatio * kHpF0;    // 15.2 Hz
        const float f2      = twoMassUpperHz(kHpF0, fc);           // 201.15 Hz
        const float period  = 1.0f / (f2 - kHpF0);                 // 0.87 s

        const auto x = renderCoupledMembrane(c);

        // Band-pass 190-210 Hz (centre 200 Hz, Q 10), then 10 ms RMS frames.
        Krate::DSP::Biquad bp;
        bp.configure(Krate::DSP::FilterType::Bandpass, 200.0f, 10.0f, 0.0f,
                     static_cast<float>(kHpSampleRate));
        constexpr int kFrame = 480;  // 10 ms
        std::vector<float> env;
        double acc = 0.0;
        int    cnt = 0;
        for (float sample : x)
        {
            const float y = bp.process(sample);
            acc += static_cast<double>(y) * y;
            if (++cnt == kFrame)
            {
                env.push_back(static_cast<float>(std::sqrt(acc / kFrame)));
                acc = 0.0;
                cnt = 0;
            }
        }

        // Attack = the envelope's maximum. A beat trough is a local minimum
        // that the envelope later rises from by at least 3 dB (a trough, not
        // a ripple on a monotonic decay).
        const auto peakIt = std::max_element(env.begin(), env.end());
        const std::size_t peakIdx = static_cast<std::size_t>(peakIt - env.begin());
        int firstMinFrame = -1;
        int secondMinFrame = -1;
        for (std::size_t i = peakIdx + 1; i + 1 < env.size(); ++i)
        {
            if (!(env[i] < env[i - 1] && env[i] <= env[i + 1]))
                continue;
            float later = 0.0f;
            for (std::size_t j = i + 1; j < env.size(); ++j)
                later = std::max(later, env[j]);
            if (later < env[i] * 1.4125f)  // +3 dB
                continue;
            if (firstMinFrame < 0)
                firstMinFrame = static_cast<int>(i);
            else if (secondMinFrame < 0 && static_cast<int>(i) > firstMinFrame + 5)
            {
                secondMinFrame = static_cast<int>(i);
                break;
            }
        }
        const float firstMinS = firstMinFrame < 0 ? -1.0f
            : (static_cast<float>(firstMinFrame) + 0.5f) * kFrame / static_cast<float>(kHpSampleRate);
        const float secondMinS = secondMinFrame < 0 ? -1.0f
            : (static_cast<float>(secondMinFrame) + 0.5f) * kFrame / static_cast<float>(kHpSampleRate);
        const float envEndDb = 20.0f * std::log10(std::max(env.back(), 1e-20f) / std::max(*peakIt, 1e-20f));
        std::printf("MB231 c=0.05 f2=%.3f Hz beat period %.3f s | attack frame %zu | "
                    "first trough %.3f s, second %.3f s (-1 = none), spacing %.3f s | envelope end %.1f dB re peak\n",
                    static_cast<double>(f2), static_cast<double>(period), peakIdx,
                    static_cast<double>(firstMinS), static_cast<double>(secondMinS),
                    static_cast<double>(secondMinS - firstMinS), static_cast<double>(envEndDb));

        INFO("beat period " << period << " s; troughs at " << firstMinS << " and " << secondMinS
             << " s (-1 = none)");
        REQUIRE(firstMinFrame >= 0);
        REQUIRE(secondMinFrame >= 0);
        CHECK(std::abs((secondMinS - firstMinS) - period) <= 0.10f * period);
    }
}

}} // namespace KRATE_UNITY_ID
