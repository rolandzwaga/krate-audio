// ==============================================================================
// ModalResonatorBank: rate-invariant excitation (fix plan T4.28, MB-276)
// ==============================================================================
// The magic-circle kernel answers a unit sample with
// g R^n cos((n + 1/2) phi) / cos(phi / 2), sin^2(phi / 2) = R sin^2(pi f / fs):
// the same mode rang louder at 44.1 kHz and quieter at 96 kHz than at 48 kHz
// (16 kHz mode: +1.57 / -4.84 dB, measured on the unchanged bank by Membrum's
// verification case, 2026-11-27), and a heavily damped mode near Nyquist sat
// at another frequency and passed the strike's low frequencies at another
// level. setRateInvariantExcitation(true) references all three to 48 kHz.
//
// These cases pin the opt-in (one mode's continuous-time energy per unit
// impulse, and the octave-band answer of two mode sets logged from Membrum
// pads, one heavily damped up to 20 kHz and one gone within a sample, within
// 0.5 dB of 48 kHz) and that it is opt-in: off, the input gains are the
// amplitudes exactly; on, a 48 kHz bank renders bit-identically to one with it
// off, and getModeFrequency still returns what was set.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include <krate/dsp/primitives/fft.h>
#include <krate/dsp/processors/bow_exciter.h>
#include <krate/dsp/processors/modal_resonator_bank.h>

#include <octave_band_energy.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

using Bank = Krate::DSP::ModalResonatorBank;

constexpr double kRefRate = 48000.0;
constexpr double kBarDb = 0.5;
constexpr double kPi = 3.14159265358979323846;
// The bank boosts its input by 1 + 4 x (rise of a 5 ms envelope follower), which for one sample of
// height 1 is 1.0166 at 48 kHz and 1.0083 at 96 kHz (-0.07 dB; T4.28 ruled that source negligible and
// left it alone). A sample of this height keeps the boost under 2e-5, so these cases read the mode
// mapping alone.
constexpr float kUnitSample = 1.0e-3f;

// Continuous-time energy (sum y^2 / fs) of one mode, as Membrum configures the
// bank (unit output gain, no soft clip), answering a unit impulse. A mode of
// amplitude A and decay rate b holds A^2 / (2 b) at every rate, so the reading
// isolates the oscillator's injected amplitude.
double modeEnergy(double fs, float f, float decayRate, bool optIn)
{
    Bank bank;
    bank.prepare(fs);
    bank.setRateInvariantExcitation(optIn);
    const float freqs[1] = {f};
    const float amps[1] = {1.0f};
    bank.setModes(freqs, amps, 1, Bank::DampingLaw{.b1 = decayRate, .b3 = 0.0f}, 0.0f, 0.0f);
    bank.setOutputGain(1.0f);
    bank.setOutputSoftClipThreshold(0.0f);
    const int total = static_cast<int>(fs * std::min(4.0, 12.0 / static_cast<double>(decayRate)));
    double e = 0.0;
    for (int i = 0; i < total; ++i)
    {
        const double y = static_cast<double>(bank.processSample(i == 0 ? kUnitSample : 0.0f)) / kUnitSample;
        e += y * y;
    }
    return e / fs;
}

// As above, with the opt-in's reference rate passed (BR-189: Innexus references 44.1 kHz).
double modeEnergy(double fs, float f, float decayRate, bool optIn, double refFs)
{
    Bank bank;
    bank.prepare(fs);
    bank.setRateInvariantExcitation(optIn, refFs);
    const float freqs[1] = {f};
    const float amps[1] = {1.0f};
    bank.setModes(freqs, amps, 1, Bank::DampingLaw{.b1 = decayRate, .b3 = 0.0f}, 0.0f, 0.0f);
    bank.setOutputGain(1.0f);
    bank.setOutputSoftClipThreshold(0.0f);
    const int total = static_cast<int>(fs * std::min(4.0, 12.0 / static_cast<double>(decayRate)));
    double e = 0.0;
    for (int i = 0; i < total; ++i)
    {
        const double y = static_cast<double>(bank.processSample(i == 0 ? kUnitSample : 0.0f)) / kUnitSample;
        e += y * y;
    }
    return e / fs;
}

double db10(double v) { return 10.0 * std::log10(std::max(v, 1e-30)); }

// The modes of Membrum's default Membrane pad with its pitch held at 2 kHz
// (fix plan T4.28's third pad): 44 modes from 2 to 20.1 kHz whose decay runs
// from tau = 12 ms at 2 kHz to 0.125 ms at 20 kHz (logged by the T4.28 probe,
// 2026-11-27: frequency Hz, input gain). The law b1 + b3 f^2 with b1 = 3.1 /s
// and b3 = 2.005e-5 s reproduces the logged decays within 1 %.
constexpr int kNumHeavyModes = 44;
constexpr std::array<float, kNumHeavyModes> kHeavyFreqs = {
    2000.0f,  3188.0f,  4276.0f,  4599.0f,  5321.0f,  5858.0f,  6345.0f,  7050.0f,  7262.0f,
    7377.0f,  8228.0f,  8396.0f,  8620.0f,  9403.0f,  9450.0f,  9938.0f,  10120.0f, 10532.0f,
    10670.0f, 11301.0f, 11618.0f, 11696.0f, 11955.0f, 12704.0f, 12857.0f, 13208.0f, 13299.0f,
    13470.0f, 14317.0f, 14708.0f, 14964.0f, 15282.0f, 15972.0f, 16300.0f, 16762.0f, 17314.0f,
    17538.0f, 17868.0f, 18120.0f, 18913.0f, 19475.0f, 19767.0f, 19970.0f, 20113.0f};
constexpr std::array<float, kNumHeavyModes> kHeavyAmps = {
    0.897f,   0.451f,   0.204f,   0.517f,    0.0882f,  0.581f,  0.0371f,  0.409f,  0.036f,
    0.0153f,  0.242f,   0.00623f, 0.427f,    0.13f,    0.00251f, 0.486f,  0.316f,  0.001f,
    0.0662f,  0.389f,   0.0966f,  0.000399f, 0.0322f,  0.263f,  0.000157f, 0.365f, 0.0152f,
    0.395f,   0.161f,   0.00701f, 0.431f,    0.216f,   0.092f,  0.00317f, 0.374f,  0.099f,
    0.216f,   0.0499f,  0.00141f, 0.277f,    0.318f,   0.0261f, 0.346f,   0.000619f};
constexpr Bank::DampingLaw kHeavyLaw{.b1 = 3.1f, .b3 = 2.005e-5f};

// The modal bank of a factory pad whose modes are gone within a sample or
// two: LinnDrum CR-78 note 57 (Impulse, Size 0, body damping b3 at 0.56),
// logged by the T4.28 diagnostic, 2026-11-27: frequency Hz, input gain; the
// decay runs from tau = 0.63 ms at 1.5 kHz to 3 microseconds at 20.3 kHz
// (b1 + b3 f^2 with b3 = 7.09e-4 s). The last two modes exist only above
// 48 kHz (28.5 and 38.2 kHz): a 48 kHz render has no such mode, and at 96 kHz
// each is a direct path from the strike to the output.
constexpr int kNumBlipModes = 7;
constexpr std::array<float, kNumBlipModes> kBlipFreqs = {1501.0f,  4145.0f,  8146.0f, 13518.0f,
                                                         20292.0f, 28509.0f, 38218.0f};
constexpr std::array<float, kNumBlipModes> kBlipAmps = {0.4462f, 0.0836f, 0.2263f, 0.4671f,
                                                        0.6162f, 0.6608f, 0.6005f};
constexpr Bank::DampingLaw kBlipLaw{.b1 = 3.0f, .b3 = 7.09e-4f};

// Continuous-time octave-band energies (sum y^2 / fs per band) of the bank's
// answer to a unit sample. A strike is a force the bank integrates per sample
// (Membrum's strike normalisation divides the sample count out), so a
// rate-invariant bank answers one sample with the same ring at every rate and
// these energies read the same.
Krate::Test::OctaveBands unitSampleBands(double fs, bool optIn, const float* freqs, const float* amps,
                                         int numModes, Bank::DampingLaw law)
{
    Bank bank;
    bank.prepare(fs);
    bank.setRateInvariantExcitation(optIn);
    bank.setModes(freqs, amps, numModes, law, 0.0f, 0.0f);
    bank.setOutputGain(1.0f);
    bank.setOutputSoftClipThreshold(0.0f);
    std::vector<float> y(static_cast<std::size_t>(fs * 0.15));
    for (std::size_t i = 0; i < y.size(); ++i)
        y[i] = bank.processSample(i == 0 ? kUnitSample : 0.0f) / kUnitSample;
    return Krate::Test::octaveBandEnergies(y, fs, 0.3);
}

Krate::Test::OctaveBands heavyBands(double fs, bool optIn)
{
    return unitSampleBands(fs, optIn, kHeavyFreqs.data(), kHeavyAmps.data(), kNumHeavyModes, kHeavyLaw);
}

Krate::Test::OctaveBands blipBands(double fs, bool optIn)
{
    return unitSampleBands(fs, optIn, kBlipFreqs.data(), kBlipAmps.data(), kNumBlipModes, kBlipLaw);
}

// Prints and checks one mode set: every octave of the opt-in bank within the
// bar of the 48 kHz bank, and returns the worst octave without the opt-in.
template <typename BandsFn>
double checkBandsAgainst48k(const char* label, BandsFn bands)
{
    const Krate::Test::OctaveBands ref = bands(kRefRate, true);
    double worstOff = 0.0;
    for (double fs : {44100.0, 96000.0})
    {
        const Krate::Test::OctaveBands on = bands(fs, true);
        const Krate::Test::OctaveBands off = bands(fs, false);
        char line[256];
        int n = std::snprintf(line, sizeof(line), "T4.28 bank %s | sr %.0f | opt-in:", label, fs);
        for (int b = 0; b < Krate::Test::kNumOctaveBands; ++b)
        {
            const auto bi = static_cast<std::size_t>(b);
            n += std::snprintf(line + n, sizeof(line) - static_cast<std::size_t>(n), " %+.2f",
                               db10(on[bi] / ref[bi]));
        }
        n += std::snprintf(line + n, sizeof(line) - static_cast<std::size_t>(n), " | off:");
        for (int b = 0; b < Krate::Test::kNumOctaveBands; ++b)
        {
            const auto bi = static_cast<std::size_t>(b);
            n += std::snprintf(line + n, sizeof(line) - static_cast<std::size_t>(n), " %+.2f",
                               db10(off[bi] / ref[bi]));
        }
        std::printf("%s\n", line);
        for (int b = 0; b < Krate::Test::kNumOctaveBands; ++b)
        {
            const auto bi = static_cast<std::size_t>(b);
            const double d = db10(on[bi] / ref[bi]);
            worstOff = std::max(worstOff, std::fabs(db10(off[bi] / ref[bi])));
            INFO(label << " sr=" << fs << " octave from " << Krate::Test::octaveBandLoHz(b) << " Hz: " << d
                       << " dB vs 48 kHz (opt-in off: " << db10(off[bi] / ref[bi]) << " dB)");
            CHECK(std::fabs(d) <= kBarDb);
        }
    }
    return worstOff;
}

// The frequency (Hz) of mode k's pole, from the coefficients the bank holds:
// the kernel's poles sit at radius R and angle phi, cos(phi) = 1 - R eps^2 / 2.
double poleHz(const Bank& bank, int k, double fs)
{
    const double eps = bank.getEpsilonTargets()[k];
    const double r = bank.getRadiusTargets()[k];
    return std::acos(std::clamp(1.0 - 0.5 * r * eps * eps, -1.0, 1.0)) * fs / (2.0 * kPi);
}

} // namespace

TEST_CASE("MB-276 bank: one mode's energy per unit excitation is the same at 44.1 / 48 / 96 kHz",
          "[modal_bank][sample_rate]")
{
    constexpr std::array<float, 8> kFreqs = {125.0f,  500.0f,   2000.0f,  4000.0f,
                                             8000.0f, 12000.0f, 16000.0f, 20000.0f};
    // Light, heavy and very heavy damping (tau 200 ms, 0.33 ms, 0.125 ms).
    constexpr std::array<float, 3> kRates = {5.0f, 3000.0f, 8000.0f};
    for (float rate : kRates)
        for (float f : kFreqs)
        {
            const double ref = modeEnergy(kRefRate, f, rate, true);
            for (double fs : {44100.0, 96000.0})
            {
                const double on = db10(modeEnergy(fs, f, rate, true) / ref);
                const double off = db10(modeEnergy(fs, f, rate, false) / ref);
                std::printf("T4.28 bank | rate %.0f/s | f %.0f Hz | sr %.0f | opt-in %+.3f dB | off %+.3f dB\n",
                            static_cast<double>(rate), static_cast<double>(f), fs, on, off);
                INFO("damping " << rate << "/s f=" << f << " sr=" << fs << ": " << on << " dB vs 48 kHz (off: "
                                << off << " dB)");
                CHECK(std::fabs(on) <= kBarDb);
            }
        }
}

TEST_CASE("MB-276 bank: heavily damped modes near Nyquist answer a strike as at 48 kHz",
          "[modal_bank][sample_rate]")
{
    const double worstOff = checkBandsAgainst48k("heavy", heavyBands);
    // The case can fail: without the opt-in the same set is over a decibel off.
    INFO("worst octave without the opt-in: " << worstOff << " dB");
    CHECK(worstOff > 1.0);
}

TEST_CASE("MB-276 bank: modes gone within a sample answer a strike as at 48 kHz",
          "[modal_bank][sample_rate]")
{
    // The ring-amplitude law alone fits an exponential through a mode that
    // is one sample long and reads it back half a sample early: on this set
    // it rang the 20.3 kHz mode 4.5 times too loud at 96 kHz (first build of
    // T4.28, kit probe: LinnDrum CR-78 57 +2.3 dB below 500 Hz at 96 kHz).
    // The response-at-the-pole law tends to fs / 48 kHz for such a mode, and
    // the direct term removes the two modes above 48 kHz's Nyquist guard.
    const double worstOff = checkBandsAgainst48k("blip", blipBands);
    INFO("worst octave without the opt-in: " << worstOff << " dB");
    CHECK(worstOff > 0.25);

    // The gains: a mode gone within a sample tends to amp * fs / 48 kHz.
    Bank bank;
    bank.prepare(96000.0);
    bank.setRateInvariantExcitation(true);
    bank.setModes(kBlipFreqs.data(), kBlipAmps.data(), kNumBlipModes, kBlipLaw, 0.0f, 0.0f);
    const float* g = bank.getInputGainTargets();
    INFO("20.3 kHz mode: gain " << g[4] << " for amplitude " << kBlipAmps[4] << " (x" << g[4] / kBlipAmps[4]
                                << "); direct term " << bank.getDirectGain());
    CHECK(g[4] / kBlipAmps[4] > 1.8f);
    CHECK(g[4] / kBlipAmps[4] < 2.05f);
    // The modes above 23.52 kHz ring as set; their 0 Hz response (their
    // amplitude, for a mode this short) leaves through the direct term.
    CHECK(g[5] == kBlipAmps[5]);
    CHECK(g[6] == kBlipAmps[6]);
    CHECK(bank.getDirectGain() < -1.0f);
    CHECK(bank.getDirectGain() > -1.4f);
}

TEST_CASE("MB-276 bank: a heavily damped mode's pole sits where the 48 kHz pole does",
          "[modal_bank][sample_rate]")
{
    // An 18 kHz mode with tau = 0.2 ms (5000 /s). From sin^2(phi / 2) =
    // R sin^2(pi f / fs), R = exp(-5000 / fs): 16.34 kHz at 48 kHz and
    // 17.48 kHz at 96 kHz (typed from the formula, not from the code).
    const float freqs[1] = {18000.0f};
    const float amps[1] = {1.0f};
    const Bank::DampingLaw law{.b1 = 5000.0f, .b3 = 0.0f};
    const auto pole = [&](double fs, bool optIn) {
        Bank bank;
        bank.prepare(fs);
        bank.setRateInvariantExcitation(optIn);
        bank.setModes(freqs, amps, 1, law, 0.0f, 0.0f);
        return poleHz(bank, 0, fs);
    };
    const double p48 = pole(48000.0, true);
    const double p96off = pole(96000.0, false);
    const double p96on = pole(96000.0, true);
    const double p44on = pole(44100.0, true);
    INFO("pole: 48 kHz " << p48 << " Hz, 96 kHz off " << p96off << " Hz, 96 kHz on " << p96on
                         << " Hz, 44.1 kHz on " << p44on << " Hz");
    CHECK(std::fabs(p48 - 16341.0) < 10.0);
    CHECK(std::fabs(p96off - 17479.0) < 10.0);
    CHECK(std::fabs(p96on - p48) < 2.0);
    CHECK(std::fabs(p44on - p48) < 2.0);
}

TEST_CASE("MB-276 bank: a pitch sweep through heavily damped modes sounds the same at 44.1 / 48 / 96 kHz",
          "[modal_bank][sample_rate]")
{
    // The heavy set swept from 1.08 to 0.85 of its pitch in 60 ms, retuned
    // every 2/3 ms (Membrum's control grid) while a 30 ms burst of three
    // tones drives it. The opt-in moves eps toward 2 for the heavily damped
    // modes near 44.1 kHz's Nyquist, where the plain retune's 1 - eps^2 / 4
    // is 0.001 and rescales a driven mode's state on every step: Membrum's
    // Experimental FX 50 read +12 dB in the 8-16 kHz octave at 44.1 kHz
    // against 48 kHz before `retuneModes` took the opt-in's form (T4.28, kit
    // probe, 2026-11-27).
    const auto sweep = [](double fs) {
        Bank bank;
        bank.prepare(fs);
        bank.setRateInvariantExcitation(true);
        bank.setOutputGain(1.0f);
        bank.setOutputSoftClipThreshold(0.0f);
        std::array<float, kNumHeavyModes> f{};
        const auto scaled = [&f](double ratio) {
            for (std::size_t k = 0; k < f.size(); ++k)
                f[k] = static_cast<float>(kHeavyFreqs[k] * ratio);
        };
        scaled(1.08);
        bank.setModes(f.data(), kHeavyAmps.data(), kNumHeavyModes, kHeavyLaw, 0.0f, 0.0f);
        const auto total = static_cast<std::size_t>(fs * 0.12);
        const auto step = static_cast<std::size_t>(std::lround(fs * 32.0 / 48000.0));
        std::vector<float> y(total);
        // A force is integrated per sample: the same force at another rate is
        // the same waveform, and the answer divided by the sample count.
        const double scale = (kRefRate / fs) / kUnitSample;
        for (std::size_t i = 0; i < total; ++i)
        {
            const double t = static_cast<double>(i) / fs;
            if (i > 0 && i % step == 0 && t < 0.06)
            {
                scaled(1.08 * std::pow(0.85 / 1.08, t / 0.06));
                bank.retuneModes(f.data(), kHeavyAmps.data(), kNumHeavyModes, kHeavyLaw, 0.0f, 0.0f);
            }
            double x = 0.0;
            if (t < 0.03)
            {
                const double env = 0.5 - 0.5 * std::cos(2.0 * kPi * t / 0.03);
                x = env * (std::sin(2.0 * kPi * 400.0 * t) + std::sin(2.0 * kPi * 1300.0 * t)
                           + std::sin(2.0 * kPi * 2900.0 * t));
            }
            y[i] = static_cast<float>(bank.processSample(static_cast<float>(x) * kUnitSample) * scale);
        }
        return Krate::Test::octaveBandEnergies(y, fs, 0.3);
    };
    const Krate::Test::OctaveBands ref = sweep(kRefRate);
    const double loudest = *std::max_element(ref.begin(), ref.end());
    for (double fs : {44100.0, 96000.0})
    {
        const Krate::Test::OctaveBands on = sweep(fs);
        char line[256];
        int n = std::snprintf(line, sizeof(line), "T4.28 bank sweep | sr %.0f | vs 48k:", fs);
        for (int b = 0; b < Krate::Test::kNumOctaveBands; ++b)
            n += std::snprintf(line + n, sizeof(line) - static_cast<std::size_t>(n), " %+.2f",
                               db10(on[static_cast<std::size_t>(b)] / ref[static_cast<std::size_t>(b)]));
        n += std::snprintf(line + n, sizeof(line) - static_cast<std::size_t>(n), " | 48k re loudest:");
        for (int b = 0; b < Krate::Test::kNumOctaveBands; ++b)
            n += std::snprintf(line + n, sizeof(line) - static_cast<std::size_t>(n), " %+.1f",
                               db10(ref[static_cast<std::size_t>(b)] / loudest));
        std::printf("%s\n", line);
        for (int b = 0; b < Krate::Test::kNumOctaveBands; ++b)
        {
            const auto bi = static_cast<std::size_t>(b);
            const double d = db10(on[bi] / ref[bi]);
            INFO("sr=" << fs << " octave from " << Krate::Test::octaveBandLoHz(b) << " Hz: " << d
                       << " dB vs 48 kHz (48 kHz level " << db10(ref[bi] / loudest) << " dB re loudest)");
            // Octaves the burst reaches: the bar. The octaves above it hold
            // only what the retunes add: no more than at 48 kHz, within 3 dB.
            if (ref[bi] >= loudest * 1.0e-3)
                CHECK(std::fabs(d) <= kBarDb);
            else
                CHECK(d <= 3.0);
        }
    }
}

TEST_CASE("MB-276 bank: the amplitude reading of a struck heavily damped set does not blow up",
          "[modal_bank][sample_rate]")
{
    // getModalAmplitudeSq weighs a mode by 1 / (1 - eps^2 / 4): 1000 at the
    // eps the opt-in gives a heavily damped mode near 44.1 kHz's Nyquist.
    // With the opt-in at a rate other than 48 kHz it weighs by the damped
    // pole's 1 / (1 - R eps^2 / 4) instead. The reading drives Membrum's
    // tension modulation and Nonlinear Coupling, so it must stay near the
    // 48 kHz one. Read right after one unit sample (every mode just struck).
    const auto reading = [](double fs, bool optIn) {
        Bank bank;
        bank.prepare(fs);
        bank.setRateInvariantExcitation(optIn);
        bank.setModes(kHeavyFreqs.data(), kHeavyAmps.data(), kNumHeavyModes, kHeavyLaw, 0.0f, 0.0f);
        bank.setOutputGain(1.0f);
        bank.setOutputSoftClipThreshold(0.0f);
        (void)bank.processSample(kUnitSample);
        return static_cast<double>(bank.getModalAmplitudeSq()) / (kUnitSample * kUnitSample);
    };
    const double ref = reading(kRefRate, true);
    for (double fs : {44100.0, 96000.0})
    {
        const double on = db10(reading(fs, true) / ref);
        const double off = db10(reading(fs, false) / ref);
        std::printf("T4.28 bank amplitude reading | sr %.0f | opt-in %+.2f dB | off %+.2f dB vs 48 kHz\n", fs, on,
                    off);
        INFO("sr=" << fs << ": " << on << " dB vs 48 kHz (opt-in off: " << off << " dB)");
        // Measured -1.35 dB at 44.1 kHz and -0.27 dB at 96 kHz (without the
        // opt-in +1.76 / -2.38 dB; with the opt-in's coefficients and the
        // plain weight +10.80 dB at 44.1 kHz), 2026-11-27.
        CHECK(std::fabs(on) <= 3.0);
    }
}

TEST_CASE("MB-276 bank: rate-invariant excitation is opt-in and exact at 48 kHz", "[modal_bank][sample_rate]")
{
    const float freqs[4] = {180.0f, 2500.0f, 15000.0f, 30000.0f};
    const float amps[4] = {1.0f, 0.5f, 0.25f, 0.125f};
    const Bank::DampingLaw law{.b1 = 8.0f, .b3 = 1.0e-6f};

    SECTION("off (the default): every input gain is its amplitude, at every rate")
    {
        for (double fs : {44100.0, 48000.0, 96000.0})
        {
            Bank bank;
            bank.prepare(fs);
            REQUIRE_FALSE(bank.getRateInvariantExcitation());
            bank.setModes(freqs, amps, 4, law, 0.0f, 0.0f);
            const float* g = bank.getInputGainTargets();
            for (int k = 0; k < 4; ++k)
            {
                if (freqs[k] >= 0.49f * static_cast<float>(fs))
                    continue;  // Nyquist-culled
                INFO("sr=" << fs << " mode " << k);
                CHECK(g[k] == amps[k]);
            }
        }
    }

    SECTION("on: a 48 kHz bank renders bit-identically to one with it off")
    {
        Bank a;
        Bank b;
        a.prepare(kRefRate);
        b.prepare(kRefRate);
        b.setRateInvariantExcitation(true);
        a.setModes(kHeavyFreqs.data(), kHeavyAmps.data(), kNumHeavyModes, kHeavyLaw, 0.0f, 0.0f);
        b.setModes(kHeavyFreqs.data(), kHeavyAmps.data(), kNumHeavyModes, kHeavyLaw, 0.0f, 0.0f);
        std::vector<float> ya(4096);
        std::vector<float> yb(4096);
        for (std::size_t i = 0; i < ya.size(); ++i)
        {
            const float x = i < 32 ? 0.5f * std::sin(0.1f * static_cast<float>(i)) : 0.0f;
            ya[i] = a.processSample(x);
            yb[i] = b.processSample(x);
        }
        CHECK(std::memcmp(ya.data(), yb.data(), ya.size() * sizeof(float)) == 0);
        std::vector<float> in(512, 0.0f);
        in[0] = 1.0f;
        std::vector<float> za(512);
        std::vector<float> zb(512);
        a.processBlock(in.data(), za.data(), 512);
        b.processBlock(in.data(), zb.data(), 512);
        CHECK(std::memcmp(za.data(), zb.data(), za.size() * sizeof(float)) == 0);
        CHECK(b.getDirectGain() == 0.0f);
    }

    SECTION("off: no direct term at any rate")
    {
        for (double fs : {44100.0, 96000.0})
        {
            Bank bank;
            bank.prepare(fs);
            bank.setModes(kBlipFreqs.data(), kBlipAmps.data(), kNumBlipModes, kBlipLaw, 0.0f, 0.0f);
            CHECK(bank.getDirectGain() == 0.0f);
        }
    }

    SECTION("on: only modes below 48 kHz's Nyquist guard (23.52 kHz) are referenced")
    {
        Bank bank;
        bank.prepare(96000.0);
        bank.setRateInvariantExcitation(true);
        const float f2[2] = {16000.0f, 30000.0f};
        const float a2[2] = {1.0f, 1.0f};
        bank.setModes(f2, a2, 2, law, 0.0f, 0.0f);
        const float* g = bank.getInputGainTargets();
        const float* eps = bank.getEpsilonTargets();
        // The lightly damped limit of the gain is cos(pi f / fs) / cos(pi f /
        // 48 kHz) = 0.866 / 0.5 (this mode decays at 264 /s, which moves it by
        // under 1 %).
        const double lightLimit = std::cos(kPi * 16000.0 / 96000.0) / std::cos(kPi * 16000.0 / 48000.0);
        INFO("16 kHz gain " << g[0] << " (light-damping limit " << lightLimit << ")");
        CHECK(std::fabs(static_cast<double>(g[0]) / lightLimit - 1.0) < 0.01);
        CHECK(g[1] == 1.0f);
        CHECK(std::fabs(static_cast<double>(eps[1]) - 2.0 * std::sin(kPi * 30000.0 / 96000.0)) < 1e-6);
    }

    SECTION("on: getModeFrequency returns the frequency that was set")
    {
        for (double fs : {44100.0, 96000.0})
        {
            Bank bank;
            bank.prepare(fs);
            bank.setRateInvariantExcitation(true);
            bank.setModes(kHeavyFreqs.data(), kHeavyAmps.data(), kNumHeavyModes, kHeavyLaw, 0.0f, 0.0f);
            for (int k = 0; k < kNumHeavyModes; ++k)
            {
                const auto ki = static_cast<std::size_t>(k);
                // Below 48 kHz a heavily damped pole cannot reach the 48 kHz
                // one near Nyquist: eps is capped there and the set frequency
                // is not recoverable.
                if (bank.getEpsilonTargets()[k] >= 2.0f * 0.9995f)
                    continue;
                INFO("sr=" << fs << " mode " << k << " set " << kHeavyFreqs[ki] << " Hz, read "
                           << bank.getModeFrequency(k) << " Hz");
                CHECK(std::fabs(static_cast<double>(bank.getModeFrequency(k)) / kHeavyFreqs[ki] - 1.0) < 1e-4);
            }
            // Modes gone within a sample, and (at 96 kHz) the two above
            // 48 kHz's Nyquist guard.
            bank.setModes(kBlipFreqs.data(), kBlipAmps.data(), kNumBlipModes, kBlipLaw, 0.0f, 0.0f);
            for (int k = 0; k < kNumBlipModes; ++k)
            {
                const auto ki = static_cast<std::size_t>(k);
                if (kBlipFreqs[ki] >= 0.49f * static_cast<float>(fs))
                    continue;  // Nyquist-culled
                INFO("sr=" << fs << " blip mode " << k << " set " << kBlipFreqs[ki] << " Hz, read "
                           << bank.getModeFrequency(k) << " Hz");
                CHECK(std::fabs(static_cast<double>(bank.getModeFrequency(k)) / kBlipFreqs[ki] - 1.0) < 1e-4);
            }
        }
    }
}

// BR-189 (block-rate audit T5.20): the opt-in takes its reference rate. Innexus voices at 44.1 kHz
// (ruling B3), Membrum keeps 48 kHz (ruling R12, the default).
TEST_CASE("BR-189 bank: a 44.1 kHz reference keeps 44.1 kHz exact and matches it at every other rate",
          "[modal_bank][sample_rate]")
{
    constexpr double kRef44k = 44100.0;

    SECTION("one mode's energy per unit excitation matches 44.1 kHz at 48 / 88.2 / 96 / 176.4 / 192 kHz")
    {
        // The grid of "MB-276 bank: one mode's energy per unit excitation is the same at 44.1 / 48 / 96 kHz".
        constexpr std::array<float, 8> kFreqs = {125.0f,  500.0f,   2000.0f,  4000.0f,
                                                 8000.0f, 12000.0f, 16000.0f, 20000.0f};
        constexpr std::array<float, 3> kRates = {5.0f, 3000.0f, 8000.0f};
        for (float rate : kRates)
            for (float f : kFreqs)
            {
                const double ref = modeEnergy(kRef44k, f, rate, true, kRef44k);
                for (double fs : {48000.0, 88200.0, 96000.0, 176400.0, 192000.0})
                {
                    const double on = db10(modeEnergy(fs, f, rate, true, kRef44k) / ref);
                    const double off = db10(modeEnergy(fs, f, rate, false, kRef44k) / ref);
                    std::printf("BR-189 bank | rate %.0f/s | f %.0f Hz | sr %.0f | opt-in %+.3f dB | off %+.3f dB\n",
                                static_cast<double>(rate), static_cast<double>(f), fs, on, off);
                    INFO("damping " << rate << "/s f=" << f << " sr=" << fs << ": " << on
                                    << " dB vs 44.1 kHz (off: " << off << " dB)");
                    CHECK(std::fabs(on) <= kBarDb);
                }
            }
    }

    SECTION("exact at the reference: a 44.1 kHz bank with a 44.1 kHz reference renders as one with it off")
    {
        Bank a;
        Bank b;
        a.prepare(kRef44k);
        b.prepare(kRef44k);
        b.setRateInvariantExcitation(true, kRef44k);
        a.setModes(kHeavyFreqs.data(), kHeavyAmps.data(), kNumHeavyModes, kHeavyLaw, 0.0f, 0.0f);
        b.setModes(kHeavyFreqs.data(), kHeavyAmps.data(), kNumHeavyModes, kHeavyLaw, 0.0f, 0.0f);
        std::vector<float> ya(4096);
        std::vector<float> yb(4096);
        for (std::size_t i = 0; i < ya.size(); ++i)
        {
            const float x = i < 32 ? 0.5f * std::sin(0.1f * static_cast<float>(i)) : 0.0f;
            ya[i] = a.processSample(x);
            yb[i] = b.processSample(x);
        }
        CHECK(std::memcmp(ya.data(), yb.data(), ya.size() * sizeof(float)) == 0);
        CHECK(b.getDirectGain() == 0.0f);
    }

    SECTION("the default keeps 48 kHz: a 48 kHz bank with the one-argument opt-in renders as one with it off")
    {
        Bank a;
        Bank b;
        a.prepare(kRefRate);
        b.prepare(kRefRate);
        b.setRateInvariantExcitation(true);
        a.setModes(kHeavyFreqs.data(), kHeavyAmps.data(), kNumHeavyModes, kHeavyLaw, 0.0f, 0.0f);
        b.setModes(kHeavyFreqs.data(), kHeavyAmps.data(), kNumHeavyModes, kHeavyLaw, 0.0f, 0.0f);
        std::vector<float> ya(4096);
        std::vector<float> yb(4096);
        for (std::size_t i = 0; i < ya.size(); ++i)
        {
            const float x = i < 32 ? 0.5f * std::sin(0.1f * static_cast<float>(i)) : 0.0f;
            ya[i] = a.processSample(x);
            yb[i] = b.processSample(x);
        }
        CHECK(std::memcmp(ya.data(), yb.data(), ya.size() * sizeof(float)) == 0);
        CHECK(b.getDirectGain() == 0.0f);
    }
}

// RULE-1207-BOW-VOICING (block-rate audit T5.54): Innexus's bowed modal voice, as the plugin wires it (BowExciter
// driving the bank in bow mode, the bow fed the bank's bowed-mode velocity taps), at 44.1 kHz with Innexus's opt-in.
// The batch verifier read pm-bow-modal at 213.74 Hz / centroid 476.1 Hz before T5.20 and 217.49 Hz / 503.8 Hz after
// it, with the opt-in off as well. That loop was chaotic: the impulse input gains were added to the bow injection, so
// its pitch and centroid followed rounding (CI read 7.7 to 11.3 cents and 9.8 to 25.7 % against constants harvested on
// MSVC). User ruling 2026-12-12 ("fix, level-match, re-pin"): the bow injects through the bow weights only and the
// output is level-matched (ModalResonatorBank::kBowedOutputLevel). The constants are this render on the fixed bank
// (harvested in this binary, 2026-12-12); the bars are B2's (3 cents, 5 %), unchanged.
namespace {

constexpr double kBowFs = 44100.0;
constexpr double kPreT520BowPitchHz = 219.9382;
constexpr double kPreT520BowCentroidHz = 466.701;

std::vector<float> renderInnexusBowedModal()
{
    constexpr int kModes = 16;
    std::array<float, kModes> freqs{};
    std::array<float, kModes> amps{};
    for (int k = 0; k < kModes; ++k)
    {
        freqs[static_cast<std::size_t>(k)] = 220.0f * static_cast<float>(k + 1);
        amps[static_cast<std::size_t>(k)] = 1.0f / static_cast<float>(k + 1);
    }
    Bank bank;
    bank.prepare(kBowFs);
    bank.setDynamicsEnabled(false);                  // InnexusVoice::kPhysicalModelDynamics
    bank.setRateInvariantExcitation(true, kBowFs);  // InnexusVoice::prepare
    bank.setModes(freqs.data(), amps.data(), kModes, 0.5f, 0.5f, 0.0f, 0.0f);
    bank.setBowModeActive(true);
    bank.setBowPosition(0.13f);
    Krate::DSP::BowExciter bow;
    bow.prepare(kBowFs);
    bow.setPressure(0.3f);
    bow.setSpeed(0.5f);
    bow.setPosition(0.13f);
    bow.trigger(0.9f);
    std::vector<float> y(static_cast<std::size_t>(2.0 * kBowFs));
    for (float& s : y)
    {
        bow.setEnvelopeValue(1.0f);
        bow.setResonatorEnergy(bank.getControlEnergy());
        const float ex = bow.process(bank.getFeedbackVelocity());
        s = bank.processSample(ex, 1.0f);
    }
    return y;
}

// Fundamental of the last 16384 samples: the normalized autocorrelation's peak between 150 and 400 Hz, refined by
// a parabola through its neighbours.
double bowedPitchHz(const std::vector<float>& y)
{
    constexpr std::size_t kWin = 16384;
    const float* x = y.data() + (y.size() - kWin);
    const auto lagMin = static_cast<std::size_t>(kBowFs / 400.0);
    const auto lagMax = static_cast<std::size_t>(kBowFs / 150.0);
    std::vector<double> r(lagMax + 2, 0.0);
    for (std::size_t lag = lagMin - 1; lag <= lagMax + 1; ++lag)
    {
        double acc = 0.0;
        for (std::size_t i = 0; i + lag < kWin; ++i)
            acc += static_cast<double>(x[i]) * static_cast<double>(x[i + lag]);
        r[lag] = acc / static_cast<double>(kWin - lag);
    }
    std::size_t best = lagMin;
    for (std::size_t lag = lagMin; lag <= lagMax; ++lag)
        if (r[lag] > r[best]) best = lag;
    const double a = r[best - 1];
    const double b = r[best];
    const double c = r[best + 1];
    const double den = a - 2.0 * b + c;
    const double shift = den != 0.0 ? 0.5 * (a - c) / den : 0.0;
    return kBowFs / (static_cast<double>(best) + shift);
}

// Power-weighted spectral centroid of the last 32768 samples (Hann window).
double bowedCentroidHz(const std::vector<float>& y)
{
    constexpr std::size_t kN = 32768;
    std::vector<float> w(kN);
    for (std::size_t i = 0; i < kN; ++i)
        w[i] = y[y.size() - kN + i]
               * static_cast<float>(0.5 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(i) / kN));
    Krate::DSP::FFT fft;
    fft.prepare(kN);
    std::vector<Krate::DSP::Complex> spec(fft.numBins());
    fft.forward(w.data(), spec.data());
    double num = 0.0;
    double den = 0.0;
    for (std::size_t k = 1; k < spec.size(); ++k)
    {
        const double p = static_cast<double>(spec[k].real) * spec[k].real
                         + static_cast<double>(spec[k].imag) * spec[k].imag;
        num += p * (static_cast<double>(k) * kBowFs / kN);
        den += p;
    }
    return den > 0.0 ? num / den : 0.0;
}

} // namespace

TEST_CASE("RULE-1207-BOW-VOICING bank: Innexus's bowed modes at 44.1 kHz ring as the bank before T5.20 did",
          "[modal_bank][sample_rate]")
{
    const auto y = renderInnexusBowedModal();
    const double pitch = bowedPitchHz(y);
    const double centroid = bowedCentroidHz(y);
    const double cents = 1200.0 * std::log2(pitch / kPreT520BowPitchHz);
    const double centroidPct = 100.0 * (centroid / kPreT520BowCentroidHz - 1.0);
    std::printf("RULE-1207-BOW-VOICING | pitch %.4f Hz (%+.2f cents) | centroid %.3f Hz (%+.3f %%)\n", pitch, cents,
                centroid, centroidPct);
    CHECK(std::fabs(cents) <= 3.0);
    CHECK(std::fabs(centroidPct) <= 5.0);
}

}} // namespace KRATE_UNITY_ID
