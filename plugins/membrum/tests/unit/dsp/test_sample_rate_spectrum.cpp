// ==============================================================================
// A pad sounds the same at every sample rate (fix plan T4.28: MB-276)
// ==============================================================================
// T2.21's diagnostics found the same voice up to 4.1 dB apart per octave band
// between 44.1 and 96 kHz with no retune at all. T4.28's verification
// (2026-11-26) attributed it: the modal bank's magic circle turns an injected
// value g into a ring of amplitude g / cos(pi f/fs) (16 kHz mode: +1.6 dB at
// 44.1 kHz, -4.8 dB at 96 kHz against 48 kHz), and the Impulse exciter's Hertz
// contact noise had a fixed per-sample variance, so its share of the strike
// fell 3 dB per doubling of the rate; the strike normalisation is
// rate-consistent (gain * fs within 0.28 dB) and the transient emphasis moves
// <= 0.1 dB. The pitch-held 2 kHz pad showed two more: its heavily damped
// modes near Nyquist (8-20 kHz, tau 0.7-0.125 ms) sit at another frequency and
// pass the strike's low frequencies at another level at each rate, and the
// pink shaper of the contact noise lost up to 0.55 dB above 2 kHz at 96 kHz.
//
// The fix (user ruling Q1 (a), 2026-11-27): the bank's opt-in
// setRateInvariantExcitation, which Membrum's BodyBank enables (each mode
// rings at the 48 kHz mode's frequency and amplitude, plus a direct term for
// the heavily damped modes' response at 0 Hz; its bank cases are in
// dsp_processors_tests), and on the Hertz contact noise sqrt(fs / 48 kHz) and
// a trim of the shaper's direct term, all exactly neutral at 48 kHz.
//
// The voice case renders three pads at 44.1, 48 and 96 kHz and requires every
// octave band within 30 dB of the pad's loudest to sit within 0.5 dB of the
// 48 kHz render (ruling Q2 (a)). The attribution cases measure the strike
// normalisation (rate-normalised: the bank integrates g*x per sample, so a
// rate-invariant engine keeps gain * fs) and the Impulse exciter's strike
// spectrum (every band down to 60 dB under its loudest).
//
// Energies are continuous-time: sum(x^2) / fs, so a rate-invariant signal
// reads the same at every rate. Noise realisations differ per voiceId (T2.13:
// 1-2 dB per hit), so every level is the power mean over many voiceIds, and
// the spread over those hits is reported.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "dsp/body_model_type.h"
#include "dsp/drum_voice.h"
#include "dsp/exciter_bank.h"
#include "dsp/exciter_type.h"

#include <octave_band_energy.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

using Krate::Test::kNumOctaveBands;  // 62.5 Hz .. 16 kHz
using Krate::Test::octaveBandEnergies;
using Krate::Test::octaveBandLoHz;
using Bands = Krate::Test::OctaveBands;

constexpr double kRefRate = 48000.0;
constexpr std::array<double, 3> kRates = {44100.0, 48000.0, 96000.0};
constexpr std::uint32_t kHits = 32;
// The pitch-held 2 kHz pad rings its modes from the contact noise more than
// from the pulse (its 1-4 kHz octaves spread 15-20 dB from hit to hit): eight
// disjoint sets of 64 hits read its 1 kHz octave at 96 kHz from -1.50 to
// +0.45 dB against 48 kHz (T4.28, 2026-11-27). 512 hits bring that spread
// down by a factor of about 2.8; its modes are gone within 0.1 s (the 2 kHz
// mode decays with tau = 12 ms), so a 0.5 s render holds all of it.
constexpr std::uint32_t kHits2k = 512;
// The exciter case: its 1-8 kHz octaves are contact noise, 3-8 dB apart from
// hit to hit, and two disjoint sets of 32 hits read up to 0.8 dB apart at
// 48 kHz; 1024 hits bring that well under the bar (3.5 s for all three rates).
constexpr std::uint32_t kExciterHits = 1024;
constexpr double kBandBarDb = 0.5;
constexpr double kBandFloorDb = -30.0;  // bands this far under the loudest are not judged (T4.28 ruling Q2)
constexpr double kExciterFloorDb = -60.0;  // the exciter case judges every band down to -60 dB

double db10(double v) { return 10.0 * std::log10(std::max(v, 1e-30)); }

struct PadSpec
{
    const char* name;
    float heldPitchHz;  // 0 = pitch envelope off
    std::uint32_t hits;
    double seconds;     // render length, and the minimum transform length
};

constexpr std::array<PadSpec, 3> kPads{{
    {"default voice (Impulse / Membrane)", 0.0f, kHits, 2.0},
    {"pitch held at 2000 Hz", 2000.0f, kHits2k, 0.5},
    {"pitch held at 100 Hz", 100.0f, kHits, 2.0},
}};

struct VoiceReading
{
    Bands meanDb{};    // power mean over hits, dB
    Bands spreadDb{};  // max - min over hits, dB
    double peakDb = 0.0;      // mean output peak, dBFS
    double gainFsDb = 0.0;    // strike-norm body gain * fs / 48 kHz, dB
};

VoiceReading renderPad(const PadSpec& pad, double fs)
{
    VoiceReading r;
    Bands sum{};
    Bands lo{};
    Bands hi{};
    lo.fill(1e300);
    hi.fill(-1e300);
    double peakSum = 0.0;
    double gainSum = 0.0;
    const auto total = static_cast<std::size_t>(fs * pad.seconds);
    std::vector<float> out(total, 0.0f);
    for (std::uint32_t h = 0; h < pad.hits; ++h)
    {
        auto v = std::make_unique<Membrum::DrumVoice>();
        v->prepare(fs, h);
        if (pad.heldPitchHz > 0.0f)
        {
            v->toneShaper().setPitchEnvStartHz(pad.heldPitchHz);
            v->toneShaper().setPitchEnvEndHz(pad.heldPitchHz);
            v->toneShaper().setPitchEnvTimeMs(50.0f);
        }
        v->noteOn(1.0f);
        std::fill(out.begin(), out.end(), 0.0f);
        std::size_t pos = 0;
        while (pos < total)
        {
            const int n = static_cast<int>(std::min<std::size_t>(256, total - pos));
            v->processBlock(out.data() + pos, n);
            pos += static_cast<std::size_t>(n);
        }
        double pk = 0.0;
        for (float s : out)
            pk = std::max(pk, static_cast<double>(std::fabs(s)));
        peakSum += pk;
        gainSum += static_cast<double>(v->lastStrikeNormGains().body);
        const Bands e = octaveBandEnergies(out, fs, pad.seconds);
        for (int b = 0; b < kNumOctaveBands; ++b)
        {
            const auto bi = static_cast<std::size_t>(b);
            sum[bi] += e[bi];
            lo[bi] = std::min(lo[bi], db10(e[bi]));
            hi[bi] = std::max(hi[bi], db10(e[bi]));
        }
    }
    for (int b = 0; b < kNumOctaveBands; ++b)
    {
        const auto bi = static_cast<std::size_t>(b);
        r.meanDb[bi] = db10(sum[bi] / pad.hits);
        r.spreadDb[bi] = hi[bi] - lo[bi];
    }
    r.peakDb = 20.0 * std::log10(peakSum / pad.hits);
    r.gainFsDb = 20.0 * std::log10(gainSum / pad.hits * fs / kRefRate);
    return r;
}

std::string bandsLine(const Bands& b)
{
    std::string s;
    char buf[32];
    for (double v : b)
    {
        std::snprintf(buf, sizeof(buf), " %+.2f", v);
        s += buf;
    }
    return s;
}

} // namespace

TEST_CASE("MB-276: a pad's octave-band spectrum is the same at 44.1 / 48 / 96 kHz",
          "[membrum][audit][sample_rate]")
{
    for (const PadSpec& pad : kPads)
    {
        DYNAMIC_SECTION(pad.name)
        {
            std::array<VoiceReading, kRates.size()> rd{};
            for (std::size_t i = 0; i < kRates.size(); ++i)
                rd[i] = renderPad(pad, kRates[i]);
            const VoiceReading& ref = rd[1];
            const double loudest = *std::max_element(ref.meanDb.begin(), ref.meanDb.end());
            Bands refLevel{};
            for (int b = 0; b < kNumOctaveBands; ++b)
                refLevel[static_cast<std::size_t>(b)] = ref.meanDb[static_cast<std::size_t>(b)] - loudest;
            for (std::size_t i = 0; i < kRates.size(); ++i)
            {
                Bands rel{};
                for (int b = 0; b < kNumOctaveBands; ++b)
                    rel[static_cast<std::size_t>(b)] = rd[i].meanDb[static_cast<std::size_t>(b)]
                                                       - ref.meanDb[static_cast<std::size_t>(b)];
                std::printf("T4.28 voice | %s | sr %.0f | bands vs 48k (62.5..8k Hz lo edges):%s | "
                            "spread over %u hits:%s | 48k band level re loudest:%s | peak %.2f dBFS | "
                            "gain*fs vs 48k %+.2f dB\n",
                            pad.name, kRates[i], bandsLine(rel).c_str(), pad.hits,
                            bandsLine(rd[i].spreadDb).c_str(), bandsLine(refLevel).c_str(), rd[i].peakDb,
                            rd[i].gainFsDb - ref.gainFsDb);
                if (i == 1)
                    continue;
                // The strike normalisation alone: the bank integrates g*x per
                // sample, so a rate-consistent gain keeps gain * fs.
                {
                    INFO(pad.name << " sr=" << kRates[i] << " strike-norm gain*fs vs 48 kHz "
                                  << (rd[i].gainFsDb - ref.gainFsDb) << " dB");
                    CHECK(std::fabs(rd[i].gainFsDb - ref.gainFsDb) <= kBandBarDb);
                }
                for (int b = 0; b < kNumOctaveBands; ++b)
                {
                    const auto bi = static_cast<std::size_t>(b);
                    if (refLevel[bi] < kBandFloorDb)
                        continue;
                    INFO(pad.name << " sr=" << kRates[i] << " band from " << octaveBandLoHz(b) << " Hz: "
                                  << rel[bi] << " dB vs 48 kHz (spread " << rd[i].spreadDb[bi] << " dB, 48k "
                                  << ref.spreadDb[bi] << " dB)");
                    CHECK(std::fabs(rel[bi]) <= kBandBarDb);
                }
            }
        }
    }
}

TEST_CASE("MB-276 attribution: the Impulse exciter's strike spectrum at 44.1 / 48 / 96 kHz",
          "[membrum][audit][sample_rate]")
{
    // The exciter is a force signal the bank integrates per sample, so a
    // rate-invariant exciter has the same continuous-time energy per band.
    // Membrane contact at the default Strike Position, velocity 1, the voice's
    // first-hit seed of voiceId h, power mean over kExciterHits voiceIds.
    auto measure = [](double fs, Bands& spread) {
        Bands sum{};
        Bands lo{};
        Bands hi{};
        lo.fill(1e300);
        hi.fill(-1e300);
        std::vector<float> out(static_cast<std::size_t>(fs * 0.1), 0.0f);
        for (std::uint32_t h = 0; h < kExciterHits; ++h)
        {
            auto e = std::make_unique<Membrum::ExciterBank>();
            e->prepare(fs, h);
            e->setExciterType(Membrum::ExciterType::Impulse);
            e->setMalletBodySizeHint(0.5f);
            e->setContactStiffness(Membrum::DrumVoice::contactStiffnessFor(Membrum::BodyModelType::Membrane, 0.3f));
            e->setHitSeed(Membrum::hitNoiseSeed(Membrum::kNumPads + static_cast<int>(h), 0u));
            e->trigger(1.0f);
            for (float& s : out)
                s = e->process(0.0f);
            const Bands b = octaveBandEnergies(out, fs, 0.1);
            for (int k = 0; k < kNumOctaveBands; ++k)
            {
                const auto ki = static_cast<std::size_t>(k);
                sum[ki] += b[ki];
                lo[ki] = std::min(lo[ki], db10(b[ki]));
                hi[ki] = std::max(hi[ki], db10(b[ki]));
            }
        }
        Bands m{};
        for (int k = 0; k < kNumOctaveBands; ++k)
        {
            const auto ki = static_cast<std::size_t>(k);
            m[ki] = db10(sum[ki] / kExciterHits);
            spread[ki] = hi[ki] - lo[ki];
        }
        return m;
    };
    Bands refSpread{};
    const Bands ref = measure(kRefRate, refSpread);
    const double loudest = *std::max_element(ref.begin(), ref.end());
    for (double fs : {44100.0, 96000.0})
    {
        Bands spread{};
        const Bands m = measure(fs, spread);
        Bands rel{};
        for (int k = 0; k < kNumOctaveBands; ++k)
            rel[static_cast<std::size_t>(k)] = m[static_cast<std::size_t>(k)] - ref[static_cast<std::size_t>(k)];
        std::printf("T4.28 exciter | Impulse, Membrane contact | sr %.0f | bands vs 48k:%s | spread:%s\n", fs,
                    bandsLine(rel).c_str(), bandsLine(spread).c_str());
        for (int k = 0; k < kNumOctaveBands; ++k)
        {
            const auto ki = static_cast<std::size_t>(k);
            if (ref[ki] - loudest < kExciterFloorDb)
                continue;
            INFO("exciter sr=" << fs << " band from " << octaveBandLoHz(k) << " Hz: " << rel[ki] << " dB vs 48 kHz");
            CHECK(std::fabs(rel[ki]) <= kBandBarDb);
        }
    }
}

TEST_CASE("MB-276 shell: the secondary shell's octave-band spectrum is the same at 44.1 / 48 / 96 kHz",
          "[membrum][audit][sample_rate]")
{
    // Fix plan T4.20: the shell's own ModalResonatorBank (secondaryBank_)
    // takes the opt-in T4.28 gave the body bank. The shell is a feedforward
    // stage (the body drives it, nothing returns), so the shell's output is
    // exactly the shell-on render minus the shell-off render of the same hit
    // (same voiceId, same seed). A bright, small shell (Size 0, Material 1)
    // on a small head (Size 0.2), Shell 1, so its modes reach the kHz bands
    // where the magic circle's 1/cos(pi f/fs) ring amplitude differs by rate.
    // Same bar as the voice case: every band within 30 dB of the shell's
    // loudest within 0.5 dB of the 48 kHz render (power mean over kHits).
    // The shell's energy sits at 250 Hz - 1 kHz, where 1/cos moves under
    // 0.1 dB, so the band check guards the shell's rate consistency and the
    // first check pins the wiring (red before T4.20).
    for (double fs : kRates)
    {
        auto v = std::make_unique<Membrum::DrumVoice>();
        v->prepare(fs, 0u);
        INFO("shell bank rate-invariant excitation at " << fs << " Hz");
        CHECK(v->getSecondaryBankForTest().getRateInvariantExcitation());
    }
    constexpr double kSeconds = 1.0;
    auto measure = [](double fs, Bands& spread) {
        Bands sum{};
        Bands lo{};
        Bands hi{};
        lo.fill(1e300);
        hi.fill(-1e300);
        const auto total = static_cast<std::size_t>(fs * kSeconds);
        std::vector<float> on(total, 0.0f);
        std::vector<float> off(total, 0.0f);
        auto render = [&](std::uint32_t h, bool shell, std::vector<float>& out) {
            auto v = std::make_unique<Membrum::DrumVoice>();
            v->prepare(fs, h);
            v->setSize(0.2f);
            v->setSecondaryEnabled(shell ? 1.0f : 0.0f);
            v->setCouplingStrength(shell ? 1.0f : 0.0f);
            v->setSecondarySize(0.0f);
            v->setSecondaryMaterial(1.0f);
            v->noteOn(1.0f);
            std::fill(out.begin(), out.end(), 0.0f);
            std::size_t pos = 0;
            while (pos < total)
            {
                const int n = static_cast<int>(std::min<std::size_t>(256, total - pos));
                v->processBlock(out.data() + pos, n);
                pos += static_cast<std::size_t>(n);
            }
        };
        for (std::uint32_t h = 0; h < kHits; ++h)
        {
            render(h, true, on);
            render(h, false, off);
            for (std::size_t i = 0; i < total; ++i)
                on[i] -= off[i];
            const Bands e = octaveBandEnergies(on, fs, kSeconds);
            for (int b = 0; b < kNumOctaveBands; ++b)
            {
                const auto bi = static_cast<std::size_t>(b);
                sum[bi] += e[bi];
                lo[bi] = std::min(lo[bi], db10(e[bi]));
                hi[bi] = std::max(hi[bi], db10(e[bi]));
            }
        }
        Bands m{};
        for (int b = 0; b < kNumOctaveBands; ++b)
        {
            const auto bi = static_cast<std::size_t>(b);
            m[bi] = db10(sum[bi] / kHits);
            spread[bi] = hi[bi] - lo[bi];
        }
        return m;
    };
    Bands refSpread{};
    const Bands ref = measure(kRefRate, refSpread);
    const double loudest = *std::max_element(ref.begin(), ref.end());
    Bands refLevel{};
    for (int b = 0; b < kNumOctaveBands; ++b)
        refLevel[static_cast<std::size_t>(b)] = ref[static_cast<std::size_t>(b)] - loudest;
    for (double fs : {44100.0, 96000.0})
    {
        Bands spread{};
        const Bands m = measure(fs, spread);
        Bands rel{};
        for (int b = 0; b < kNumOctaveBands; ++b)
            rel[static_cast<std::size_t>(b)] = m[static_cast<std::size_t>(b)] - ref[static_cast<std::size_t>(b)];
        std::printf("T4.20 shell | sr %.0f | bands vs 48k:%s | spread over %u hits:%s | 48k band level re loudest:%s\n",
                    fs, bandsLine(rel).c_str(), kHits, bandsLine(spread).c_str(), bandsLine(refLevel).c_str());
        for (int b = 0; b < kNumOctaveBands; ++b)
        {
            const auto bi = static_cast<std::size_t>(b);
            if (refLevel[bi] < kBandFloorDb)
                continue;
            INFO("shell sr=" << fs << " band from " << octaveBandLoHz(b) << " Hz: " << rel[bi]
                             << " dB vs 48 kHz (spread " << spread[bi] << " dB)");
            CHECK(std::fabs(rel[bi]) <= kBandBarDb);
        }
    }
}

}} // namespace KRATE_UNITY_ID
