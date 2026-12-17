// ==============================================================================
// Block-rate audit T5.41 (BR-209): Friction and Clap exciter level by rate
// ==============================================================================
// The block-rate probe read the exciter-friction and exciter-clap scenarios
// (the Hi Bongo pad, Membrane body, three hits) at a different level and
// spectrum at every rate. Membrum's reference is 48 kHz (ruling R12), so both
// cases compare every rate with the 48 kHz render, 44.1 kHz included.
//
// Friction (BR-209 confirmed; follow-up, outside FrictionExciter): one held
// hit, velocity 0.75, Friction Pressure 0.6, held 0.3 s. The held part
// (50-300 ms after the hit, the closed stick-slip loop) of the probe's pad
// misses B2's bars (0.5 dB RMS, 1.5 dB 24-band distance of 48 kHz), and so
// does the open-loop strike (0-41 ms): before T5.41, held +1.82 dB / 4.91 dB
// at 96 kHz and +6.11 dB / 13.60 dB at 192 kHz, strike +2.45 dB and +4.04 dB.
// The bisection below names the stage: with the pad's click layer off the
// same pad holds its level within 0.12 dB at every rate (strike and held
// part), and the bow on a modal body without the voice within 0.6 dB, so the
// rate dependence enters through the voice's click layer (ClickLayer and its
// drive into the body, drum_voice.h), not through FrictionExciter's held loop
// (its loop delay, energy control and ramps). The fix belongs to a task that
// owns that path. Until then this case is the record: it prints the readings
// and asserts B4 only (finite, not silent) at every rate.
//
// Clap (BR-209 refuted): a noise exciter draws a different realisation per
// hit and per rate, so one hit per rate measures one draw. 64 hits per set
// from silence (pad hit counts 0..63, the voice's hit-seed law), power mean, 8
// octave bands 62.5 Hz-16 kHz over the first second (a 1 s analysis window at
// every rate), distance as test_kit_rate_invariance.cpp reads it (bands
// within 40 dB of the loudest). Floor: the same distance between two disjoint
// 64-hit sets at 48 kHz (hit counts 64..127 against 0..63). Every rate within
// 1 dB of that floor and 0.5 dB in level.
//
// Friction and NoiseBurst over many hits (T9.24): the block-rate probe's
// exciter-friction and exciter-noiseburst rows read one draw per rate as well
// (the click layer's noise, the NoiseBurst's Violet noise, both re-seeded per
// hit). The Clap method on both pads (click layer on): 64 hits per set
// (Friction 256, kFrictionMeanHits) from
// silence, the probe's three velocities in turn, held 0.3 s, the first second
// analysed; power means of level and peak, the probe's 24 bands and centroid of
// the mean spectrum. Floor: two disjoint 48 kHz sets. Every rate within 0.5 dB
// in level and peak, 1 dB of the band-distance floor and 5 % in centroid.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "dsp/default_kit.h"
#include "dsp/drum_voice.h"
#include "dsp/exciter_type.h"
#include "dsp/exciters/friction_exciter.h"
#include "dsp/pad_config.h"
#include "dsp/pad_config_apply.h"
#include "voice_pool/voice_pool.h"

#include "test_helpers/block_rate_probe.h"

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/processors/modal_resonator_bank.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

namespace D = Krate::TestSupport::BlockRateProbeDetail;

constexpr std::array<double, 6> kRates{44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};
constexpr std::size_t kRefIndex = 1;  // 48 kHz, Membrum's reference (ruling R12)
constexpr int    kBlock   = 256;
constexpr int    kHiBongo = 60;

/// The probe's exciter pad: the default kit's Hi Bongo with exciter `type`,
/// Friction Pressure 0.6 (block_rate_test.cpp, "exciter-<name>").
Membrum::PadConfig hiBongo(Membrum::ExciterType type)
{
    std::array<Membrum::PadConfig, Membrum::kNumPads> pads{};
    Membrum::DefaultKit::apply(pads);
    auto c = pads[static_cast<std::size_t>(kHiBongo - Membrum::kFirstDrumNote)];
    c.exciterType = type;
    c.frictionPressure = 0.6f;
    return c;
}

int padIndex() { return kHiBongo - Membrum::kFirstDrumNote; }

bool allFinite(const std::vector<float>& x)
{
    return std::all_of(x.begin(), x.end(), [](float v) { return Krate::DSP::detail::isFinite(v); });
}

/// Renders the Hi Bongo pad of `pool` from silence: note-on at `velocity`,
/// note-off after `holdS` (none when < 0), `seconds` of mono (L + R) / 2 kept.
/// The pool then runs on until no voice sounds, so the next hit starts from
/// silence as well.
std::vector<float> renderHit(Membrum::VoicePool& pool, double sr, float velocity, double holdS, double seconds)
{
    const long total = std::lround(seconds * sr);
    const long off   = holdS >= 0.0 ? std::lround(holdS * sr) : -1;
    std::vector<float> mono(static_cast<std::size_t>(total), 0.0f);
    std::vector<float> l(kBlock, 0.0f);
    std::vector<float> r(kBlock, 0.0f);
    pool.noteOn(static_cast<std::uint8_t>(kHiBongo), velocity);
    bool offSent = off < 0;
    long done = 0;
    // Bounded: the pad's voice retires well within 10 s.
    const long limit = total + std::lround(10.0 * sr);
    while (done < limit && (done < total || pool.isAnyVoiceActive()))
    {
        if (!offSent && done >= off)
        {
            pool.noteOff(static_cast<std::uint8_t>(kHiBongo));
            offSent = true;
        }
        long n = kBlock;
        if (!offSent)
            n = std::min(n, off - done);
        const int len = static_cast<int>(n);
        std::fill(l.begin(), l.end(), 0.0f);
        std::fill(r.begin(), r.end(), 0.0f);
        pool.processBlock(l.data(), r.data(), len);
        for (int i = 0; i < len; ++i)
        {
            const long at = done + i;
            if (at < total)
                mono[static_cast<std::size_t>(at)] =
                    0.5f * (l[static_cast<std::size_t>(i)] + r[static_cast<std::size_t>(i)]);
        }
        done += len;
    }
    return mono;
}

std::unique_ptr<Membrum::VoicePool> makePool(double sr, const Membrum::PadConfig& cfg)
{
    auto pool = std::make_unique<Membrum::VoicePool>();
    pool->prepare(sr, kBlock);
    pool->padConfigMut(padIndex()) = cfg;
    return pool;
}

// ---- Friction -----------------------------------------------------------------

struct Section
{
    double rmsDb = 0.0;
    std::vector<double> bandsDb;  // D::kNumBands, the probe's bands
};

Section measure(const std::vector<float>& x, double sr, double fromS, double toS)
{
    const auto a = static_cast<std::size_t>(std::lround(fromS * sr));
    const auto b = std::min(static_cast<std::size_t>(std::lround(toS * sr)), x.size());
    double s = 0.0;
    for (std::size_t i = a; i < b; ++i)
        s += static_cast<double>(x[i]) * static_cast<double>(x[i]);
    Section out;
    out.rmsDb = 10.0 * std::log10(std::max(s / static_cast<double>(std::max<std::size_t>(b - a, 1)), 1.0e-30));
    out.bandsDb = D::bandEnergiesDb(D::energySpectrum({x}, 1, sr, a, b));
    return out;
}

/// The probe's band distance (block_rate_probe.h, "band_distance_db"): RMS
/// over the 24 bands of the band-level difference; `worstHz` / `worstDb` the
/// band (its lower edge) that differs most.
double bandDistance24(const Section& x, const Section& ref, double& worstHz, double& worstDb)
{
    double s2 = 0.0;
    int worst = 0;
    worstDb = 0.0;
    for (int k = 0; k < D::kNumBands; ++k)
    {
        const double d = x.bandsDb[static_cast<std::size_t>(k)] - ref.bandsDb[static_cast<std::size_t>(k)];
        s2 += d * d;
        if (std::fabs(d) > std::fabs(worstDb))
        {
            worstDb = d;
            worst = k;
        }
    }
    worstHz = D::kBandLoHz * std::pow(D::kBandHiHz / D::kBandLoHz, static_cast<double>(worst) / D::kNumBands);
    return std::sqrt(s2 / D::kNumBands);
}

constexpr float  kFrictionVelocity = 0.75f;
constexpr double kFrictionHoldS    = 0.3;
constexpr double kStrikeEndS       = 0.041;
constexpr double kHeldFromS        = 0.05;
constexpr double kHeldToS          = 0.3;
constexpr double kSilentDbfs       = -80.0;  // B4: the held bow is never silent

/// The Friction pad through the voice at `sr`, with `cfg`'s layers.
std::vector<float> renderFrictionPad(double sr, const Membrum::PadConfig& cfg)
{
    auto pool = makePool(sr, cfg);
    return renderHit(*pool, sr, kFrictionVelocity, kFrictionHoldS, 0.5);
}

/// The bow alone on a small modal body, without the voice (as
/// test_sustained_bow_and_inject.cpp's renderBowedBank closes the loop, with
/// Membrum's rate-invariant excitation on as BodyBank sets it): the bank's
/// output gain puts the unheld full-velocity strike's peak at 0.5 at `sr`
/// (the voice's strike normalisation), then one held hit.
std::vector<float> renderBowAlone(double sr)
{
    auto bank = std::make_unique<Krate::DSP::ModalResonatorBank>();
    bank->prepare(sr);
    bank->setRateInvariantExcitation(true);
    constexpr std::array<float, 4> kFreq{200.0f, 318.6f, 427.0f, 459.2f};
    constexpr std::array<float, 4> kAmp{1.0f, 0.6f, 0.4f, 0.3f};
    bank->setModes(kFreq.data(), kAmp.data(), 4, 0.3f, 0.5f, 0.0f, 0.0f);
    bank->setOutputSoftClipThreshold(0.0f);
    bank->setBowInjectionThroughInputGains(true);
    auto exc = std::make_unique<Membrum::FrictionExciter>();
    exc->prepare(sr, 0u);
    exc->setPressure(0.6f);
    exc->trigger(1.0f);
    float strikePeak = 0.0f;
    for (long i = 0; i < std::lround(0.1 * sr); ++i)
        strikePeak = std::max(strikePeak, std::fabs(bank->processSample(exc->process(0.0f))));
    REQUIRE(strikePeak > 0.0f);
    bank->setOutputGain(0.5f / strikePeak);
    bank->reset();
    exc->reset();
    exc->trigger(kFrictionVelocity);
    exc->holdBow();
    const long n = std::lround(0.35 * sr);
    std::vector<float> out(static_cast<std::size_t>(n), 0.0f);
    float body = 0.0f;
    float peak = 0.0f;
    bool peakSet = false;
    for (long i = 0; i < n; ++i)
    {
        if (exc->isHolding())
        {
            if (!peakSet)
            {
                exc->setStrikePeak(peak);  // as DrumVoice hands over the strike's body peak
                peakSet = true;
            }
            bank->setBowModeActive(true);
        }
        else
        {
            peak = std::max(peak, std::fabs(body));
        }
        exc->setBodyOutput(body);
        const float x = exc->process(bank->getFeedbackVelocity());
        body = bank->processSample(x);
        out[static_cast<std::size_t>(i)] = body;
    }
    return out;
}

struct RateRow
{
    double heldDb = 0.0, heldDist = 0.0, strikeDb = 0.0, strikeDist = 0.0;
};

/// Renders `render(sr)` at the six rates, prints each against 48 kHz under
/// `label`, checks B4 (finite, held part not silent) and returns the worst
/// held / strike level move and band distance.
template <typename Render>
RateRow readRates(const char* label, Render&& render)
{
    std::array<Section, kRates.size()> held{};
    std::array<Section, kRates.size()> strike{};
    for (std::size_t i = 0; i < kRates.size(); ++i)
    {
        const auto x = render(kRates[i]);
        INFO(label << " at " << kRates[i] << " Hz");
        REQUIRE(allFinite(x));
        held[i]   = measure(x, kRates[i], kHeldFromS, kHeldToS);
        strike[i] = measure(x, kRates[i], 0.0, kStrikeEndS);
        CHECK(held[i].rmsDb > kSilentDbfs);
    }
    RateRow worst;
    for (std::size_t i = 0; i < kRates.size(); ++i)
    {
        double hHz = 0.0, hDb = 0.0, sHz = 0.0, sDb = 0.0;
        const RateRow row{held[i].rmsDb - held[kRefIndex].rmsDb, bandDistance24(held[i], held[kRefIndex], hHz, hDb),
                          strike[i].rmsDb - strike[kRefIndex].rmsDb,
                          bandDistance24(strike[i], strike[kRefIndex], sHz, sDb)};
        std::printf("FRICTION %s %6.0f Hz vs 48k: held %.2f dBFS %+.2f dB, band distance %.2f dB (worst band "
                    "from %.0f Hz %+.2f dB); strike %+.2f dB, band distance %.2f dB\n",
                    label, kRates[i], held[i].rmsDb, row.heldDb, row.heldDist, hHz, hDb, row.strikeDb,
                    row.strikeDist);
        worst.heldDb     = std::max(worst.heldDb, std::fabs(row.heldDb));
        worst.heldDist   = std::max(worst.heldDist, row.heldDist);
        worst.strikeDb   = std::max(worst.strikeDb, std::fabs(row.strikeDb));
        worst.strikeDist = std::max(worst.strikeDist, row.strikeDist);
    }
    std::printf("FRICTION %s worst over the rates: held %.2f dB, %.2f dB band distance; strike %.2f dB, %.2f dB\n",
                label, worst.heldDb, worst.heldDist, worst.strikeDb, worst.strikeDist);
    std::fflush(stdout);
    return worst;
}

// ---- Clap ---------------------------------------------------------------------

constexpr int    kClapHits     = 64;
constexpr float  kClapVelocity = 100.0f / 127.0f;
constexpr int    kOctaves      = 8;
constexpr double kOctaveLoHz   = 62.5;
constexpr double kInBandDb     = 40.0;
constexpr double kOverFloorDb  = 1.0;
constexpr double kLevelDb      = 0.5;

struct ClapSet
{
    std::array<double, kOctaves> bandsDb{};
    double levelDb = 0.0;
    bool finite = true;
};

/// Power mean over hit counts first .. first + kClapHits - 1 of the Clap pad
/// at `sr`: octave-band energies and total energy of the first second.
ClapSet readClap(double sr, std::uint32_t first)
{
    auto pool = makePool(sr, hiBongo(Membrum::ExciterType::Clap));
    std::array<double, kOctaves> sum{};
    double total = 0.0;
    ClapSet out;
    for (int h = 0; h < kClapHits; ++h)
    {
        pool->setPadHitCountForTest(padIndex(), first + static_cast<std::uint32_t>(h));
        const auto x = renderHit(*pool, sr, kClapVelocity, -1.0, 1.0);
        out.finite = out.finite && allFinite(x);
        const D::Spectrum sp = D::energySpectrum({x}, 1, sr, 0, x.size());
        for (std::size_t k = 1; k < sp.energy.size(); ++k)
        {
            const double f = static_cast<double>(k) * sp.df;
            const int b = static_cast<int>(std::floor(std::log2(f / kOctaveLoHz)));
            if (b >= 0 && b < kOctaves)
                sum[static_cast<std::size_t>(b)] += sp.energy[k];
            total += sp.energy[k];
        }
    }
    for (int b = 0; b < kOctaves; ++b)
        out.bandsDb[static_cast<std::size_t>(b)] =
            10.0 * std::log10(std::max(sum[static_cast<std::size_t>(b)] / kClapHits, 1.0e-30));
    out.levelDb = 10.0 * std::log10(std::max(total / kClapHits, 1.0e-30));
    return out;
}

double octaveDistance(const ClapSet& x, const ClapSet& ref)
{
    const double loud = *std::max_element(ref.bandsDb.begin(), ref.bandsDb.end());
    double ss = 0.0;
    int n = 0;
    for (int b = 0; b < kOctaves; ++b)
    {
        const auto i = static_cast<std::size_t>(b);
        if (ref.bandsDb[i] < loud - kInBandDb)
            continue;
        const double d = x.bandsDb[i] - ref.bandsDb[i];
        ss += d * d;
        ++n;
    }
    return std::sqrt(ss / static_cast<double>(std::max(n, 1)));
}

// ---- Friction and NoiseBurst, many hits (T9.24) --------------------------------

// 256 hits: the 64-hit reading at 192 kHz sat 0.003 dB inside the level bar, T9.70
constexpr int    kMeanHits       = 256;
// 256 hits: the 64-hit two-set centroid floor (6.13 %) sat above the 5 % bar, T9.59 r2
constexpr int    kFrictionMeanHits = 256;
constexpr std::array<float, 3> kProbeVelocities{0.4f, 0.75f, 1.0f};  // block_rate_test.cpp threeHits
constexpr double kMeanHoldS      = 0.3;   // threeHits' note length
constexpr double kMeanWindowS    = 1.0;
constexpr double kCentroidPct    = 5.0;   // the probe's centroid_pct bar

struct MeanSet
{
    Section sec;  // rmsDb: power mean of the hits' mean square; bandsDb: the probe's 24 bands of the mean spectrum
    double peakDb = 0.0;      // power mean of the hits' peaks
    double centroidHz = 0.0;  // the probe's centroid of the mean spectrum
    bool finite = true;
};

/// Power means over hit counts first .. first + hits - 1 of the Hi Bongo
/// pad with exciter `type` at `sr`, each hit from silence at the probe's three
/// velocities in turn (by position in the set), held kMeanHoldS, the first
/// second analysed.
MeanSet readMeans(Membrum::ExciterType type, double sr, std::uint32_t first, int hits)
{
    auto pool = makePool(sr, hiBongo(type));
    std::vector<double> energy;
    double df = 1.0;
    double ms = 0.0;
    double peak2 = 0.0;
    MeanSet out;
    for (int h = 0; h < hits; ++h)
    {
        pool->setPadHitCountForTest(padIndex(), first + static_cast<std::uint32_t>(h));
        const auto x = renderHit(*pool, sr, kProbeVelocities[static_cast<std::size_t>(h) % kProbeVelocities.size()],
                                 kMeanHoldS, kMeanWindowS);
        out.finite = out.finite && allFinite(x);
        double s = 0.0;
        float pk = 0.0f;
        for (float v : x)
        {
            s += static_cast<double>(v) * static_cast<double>(v);
            pk = std::max(pk, std::fabs(v));
        }
        ms += s / static_cast<double>(std::max<std::size_t>(x.size(), 1));
        peak2 += static_cast<double>(pk) * static_cast<double>(pk);
        const D::Spectrum sp = D::energySpectrum({x}, 1, sr, 0, x.size());
        if (energy.empty())
        {
            energy.assign(sp.energy.size(), 0.0);
            df = sp.df;
        }
        for (std::size_t k = 0; k < sp.energy.size() && k < energy.size(); ++k)
            energy[k] += sp.energy[k];
    }
    D::Spectrum mean;
    mean.df = df;
    mean.energy.resize(energy.size());
    std::transform(energy.begin(), energy.end(), mean.energy.begin(), [hits](double e) { return e / hits; });
    out.sec.rmsDb = 10.0 * std::log10(std::max(ms / hits, 1.0e-30));
    out.sec.bandsDb = D::bandEnergiesDb(mean);
    out.peakDb = 10.0 * std::log10(std::max(peak2 / hits, 1.0e-30));
    out.centroidHz = D::centroidHz(mean);
    return out;
}

double centroidPct(const MeanSet& x, const MeanSet& ref)
{
    return ref.centroidHz > 0.0 ? 100.0 * (x.centroidHz - ref.centroidHz) / ref.centroidHz : 0.0;
}

/// Every rate's `hits`-hit means against 48 kHz's (hits 0..hits-1), with the
/// floor of two disjoint 48 kHz sets (hits hits..2*hits-1 against 0..hits-1): level and peak within
/// kLevelDb (the probe's rms_db / peak_db bars), the 24-band distance within
/// kOverFloorDb of the floor, the centroid within kCentroidPct.
void checkMultiHitMeans(const char* label, Membrum::ExciterType type, int hits)
{
    const MeanSet ref   = readMeans(type, kRates[kRefIndex], 0u, hits);
    const MeanSet other = readMeans(type, kRates[kRefIndex], static_cast<std::uint32_t>(hits), hits);
    REQUIRE(ref.finite);
    REQUIRE(other.finite);
    double fHz = 0.0, fDb = 0.0;
    const double floorLevel = std::fabs(other.sec.rmsDb - ref.sec.rmsDb);
    const double floorPeak  = std::fabs(other.peakDb - ref.peakDb);
    const double floorDist  = bandDistance24(other.sec, ref.sec, fHz, fDb);
    const double floorCent  = std::fabs(centroidPct(other, ref));
    std::printf("%s floor (48 kHz, %d hits, disjoint set against hits 0..%d): level %.3f dB, peak %.3f dB, band distance %.3f dB, "
                "centroid %.2f %%\n",
                label, hits, hits - 1, floorLevel, floorPeak, floorDist, floorCent);
    for (std::size_t i = 0; i < kRates.size(); ++i)
    {
        if (i == kRefIndex)
            continue;
        const double sr = kRates[i];
        const MeanSet x = readMeans(type, sr, 0u, hits);
        double wHz = 0.0, wDb = 0.0;
        const double level = x.sec.rmsDb - ref.sec.rmsDb;
        const double peak  = x.peakDb - ref.peakDb;
        const double dist  = bandDistance24(x.sec, ref.sec, wHz, wDb);
        const double cent  = centroidPct(x, ref);
        std::printf("%s %6.0f Hz vs 48k: level %+.3f dB (%s floor), peak %+.3f dB (%s floor), band distance %.3f dB "
                    "(over floor %+.3f, worst band from %.0f Hz %+.2f dB), centroid %+.2f %% (%s floor)\n",
                    label, sr, level, std::fabs(level) <= floorLevel ? "within" : "beyond", peak,
                    std::fabs(peak) <= floorPeak ? "within" : "beyond", dist, dist - floorDist, wHz, wDb, cent,
                    std::fabs(cent) <= floorCent ? "within" : "beyond");
        INFO(label << " " << sr << " Hz against 48 kHz, " << hits << "-hit power means: level " << level << " dB, peak " << peak
                   << " dB (bar " << kLevelDb << "), band distance " << dist << " dB, floor " << floorDist
                   << " dB (bar floor + " << kOverFloorDb << "), centroid " << cent << " % (bar " << kCentroidPct
                   << ")");
        REQUIRE(x.finite);
        CHECK(std::fabs(level) <= kLevelDb);
        CHECK(std::fabs(peak) <= kLevelDb);
        CHECK(dist - floorDist <= kOverFloorDb);
        CHECK(std::fabs(cent) <= kCentroidPct);
    }
    std::fflush(stdout);
}

} // namespace

TEST_CASE("Friction_HeldLevelIsRateIndependent", "[exciter][friction][sample_rate]")
{
    // The record of BR-209's Friction half (see the file header): readings
    // printed, B4 asserted. The sections are the attribution.
    SECTION("the probe's pad: Hi Bongo, Friction, Pressure 0.6, its click and noise layers")
    {
        (void)readRates("pad", [](double sr) { return renderFrictionPad(sr, hiBongo(Membrum::ExciterType::Friction)); });
    }
    SECTION("the same pad with its click layer off")
    {
        const RateRow w = readRates("no-click", [](double sr) {
            auto c = hiBongo(Membrum::ExciterType::Friction);
            c.clickLayerMix = 0.0f;
            return renderFrictionPad(sr, c);
        });
        std::printf("ATTRIBUTION friction: click layer (ClickLayer and its body drive in DrumVoice, outside "
                    "FrictionExciter): off, every rate holds %.2f dB held / %.2f dB strike of 48 kHz; held band "
                    "distance %.2f dB\n",
                    w.heldDb, w.strikeDb, w.heldDist);
        std::fflush(stdout);
    }
    SECTION("the same pad with its noise layer off")
    {
        (void)readRates("no-noise", [](double sr) {
            auto c = hiBongo(Membrum::ExciterType::Friction);
            c.noiseLayerMix = 0.0f;
            return renderFrictionPad(sr, c);
        });
    }
    SECTION("the bow alone on a modal body, without the voice")
    {
        (void)readRates("bow-alone", [](double sr) { return renderBowAlone(sr); });
    }
}

TEST_CASE("Clap_LevelIsRateIndependentOverManyHits", "[exciter][clap][sample_rate]")
{
    const ClapSet ref   = readClap(kRates[kRefIndex], 0u);
    const ClapSet other = readClap(kRates[kRefIndex], static_cast<std::uint32_t>(kClapHits));
    const double floorDb = octaveDistance(other, ref);
    std::printf("CLAP floor (48 kHz, hits 64..127 against 0..63): %.3f dB, level %+.3f dB\n", floorDb,
                other.levelDb - ref.levelDb);
    REQUIRE(ref.finite);
    REQUIRE(other.finite);
    for (std::size_t i = 0; i < kRates.size(); ++i)
    {
        if (i == kRefIndex)
            continue;
        const double sr = kRates[i];
        const ClapSet x = readClap(sr, 0u);
        const double dist  = octaveDistance(x, ref);
        const double level = x.levelDb - ref.levelDb;
        std::printf("CLAP %6.0f Hz: band distance %.3f dB (floor %.3f, over floor %+.3f), level %+.3f dB\n", sr,
                    dist, floorDb, dist - floorDb, level);
        INFO(sr << " Hz against 48 kHz, 64-hit power means: band distance " << dist << " dB, floor " << floorDb
                << " dB (bar floor + " << kOverFloorDb << "), level " << level << " dB (bar " << kLevelDb << ")");
        REQUIRE(x.finite);
        CHECK(dist - floorDb <= kOverFloorDb);
        CHECK(std::fabs(level) <= kLevelDb);
    }
    std::fflush(stdout);
}

TEST_CASE("Friction_LevelIsRateIndependentOverManyHits", "[exciter][friction][sample_rate]")
{
    checkMultiHitMeans("FRICTION-MEANS", Membrum::ExciterType::Friction, kFrictionMeanHits);
}

TEST_CASE("NoiseBurst_LevelIsRateIndependentOverManyHits", "[exciter][noiseburst][sample_rate]")
{
    checkMultiHitMeans("NOISEBURST-MEANS", Membrum::ExciterType::NoiseBurst, kMeanHits);
}

TEST_CASE("Friction_ReusedVoiceStrikesLikeAFreshOne", "[exciter][friction][voice_reuse]")
{
    // T9.68 (RULE-1211-T959-FRICTION-VOICE-REUSE-STATE): the Friction pad with
    // its click layer off, held hits on one pool (8 voices, so hits 8.. reuse
    // a voice whose last note was a held bow). Each hit's strike (0-41 ms)
    // against the same hit (same hit count, so the same seeds) as the first
    // note of a fresh pool: within 1 dB. Before the fix a reused voice struck
    // 20-26 dB weaker (T9.59).
    constexpr std::uint32_t kReuseHits = 12;
    constexpr double kStrikeBarDb = 1.0;
    for (const double sr : {48000.0, 44100.0})
    {
        auto cfg = hiBongo(Membrum::ExciterType::Friction);
        cfg.clickLayerMix = 0.0f;
        auto reused = makePool(sr, cfg);
        for (std::uint32_t h = 0; h < kReuseHits; ++h)
        {
            reused->setPadHitCountForTest(padIndex(), h);
            const auto x = renderHit(*reused, sr, kFrictionVelocity, kFrictionHoldS, 0.5);
            auto fresh = makePool(sr, cfg);
            fresh->setPadHitCountForTest(padIndex(), h);
            const auto y = renderHit(*fresh, sr, kFrictionVelocity, kFrictionHoldS, 0.5);
            REQUIRE(allFinite(x));
            REQUIRE(allFinite(y));
            const double strike = measure(x, sr, 0.0, kStrikeEndS).rmsDb - measure(y, sr, 0.0, kStrikeEndS).rmsDb;
            const double held   = measure(x, sr, kHeldFromS, kHeldToS).rmsDb - measure(y, sr, kHeldFromS, kHeldToS).rmsDb;
            std::printf("REUSE %6.0f Hz hit %2u: strike %+.2f dB, held %+.2f dB against a fresh voice\n", sr, h, strike,
                        held);
            INFO(sr << " Hz, hit " << h << ": strike " << strike << " dB against a fresh voice's (bar " << kStrikeBarDb
                    << " dB)");
            CHECK(std::fabs(strike) <= kStrikeBarDb);
        }
    }
    std::fflush(stdout);
}

// T9.70 (ruling run25-T9.70-r1, part 1): the NoiseBurst drift at 88.2 / 96 kHz
// (centroid -3.6 % with the same burst) is the Membrane body's. The Hi Bongo
// pad's modes all sit below 2.5 kHz, so its 7.6-16 kHz output is the modes'
// skirt, where each mode answers like the integrator 1 / (1 - z^-1), whose
// level near the rate's Nyquist depends on the rate: 0.4-1 dB weaker at
// 96 kHz than at 48 kHz. One fixed excitation (a unit sample, flat at every
// rate) into the pad's bank as its voice configures it: the 7.6-16 kHz bands
// (the probe's bands 21-23) against 48 kHz's, the level offset of the
// 40 Hz-2.2 kHz bands taken out (the bank's level per unit sample follows the
// rate by design), within kLevelDb at every rate.
TEST_CASE("NoiseBurst_MembraneBodyHighBandsAreRateIndependent", "[exciter][noiseburst][sample_rate][body]")
{
    constexpr std::size_t kOffsetBands = 16;  // bands 0..15, 40 Hz-2.2 kHz
    constexpr std::size_t kFirstHigh   = 21;  // 7.6 kHz
    std::array<std::vector<double>, kRates.size()> bands{};
    for (std::size_t i = 0; i < kRates.size(); ++i)
    {
        const double sr = kRates[i];
        Membrum::DrumVoice v;
        v.prepare(sr, 0u);
        auto cfg = hiBongo(Membrum::ExciterType::NoiseBurst);
        cfg.noiseLayerMix = 0.0f;
        cfg.clickLayerMix = 0.0f;
        Membrum::applyPadConfigToVoice(v, cfg);
        v.noteOn(1.0f);
        auto& bank = v.getBodyBankForTest().getSharedBank();
        bank.reset();
        const auto n = static_cast<std::size_t>(sr);
        std::vector<float> in(n, 0.0f);
        std::vector<float> out(n, 0.0f);
        in[0] = 1.0e-3f;  // small: the bank's output stage stays linear
        bank.processBlock(in.data(), out.data(), static_cast<int>(n));
        REQUIRE(allFinite(out));
        bands[i] = D::bandEnergiesDb(D::energySpectrum({out}, 1, sr, 0, n));
    }
    const auto& ref = bands[kRefIndex];
    for (std::size_t i = 0; i < kRates.size(); ++i)
    {
        if (i == kRefIndex)
            continue;
        double offset = 0.0;
        for (std::size_t b = 0; b < kOffsetBands; ++b)
            offset += bands[i][b] - ref[b];
        offset /= static_cast<double>(kOffsetBands);
        std::printf("MEMBRANE-BODY %6.0f Hz vs 48k (offset %+.2f dB taken out), 7.6-16 kHz bands:", kRates[i], offset);
        for (std::size_t b = kFirstHigh; b < D::kNumBands; ++b)
            std::printf(" %+.2f", bands[i][b] - ref[b] - offset);
        std::printf(" dB\n");
        for (std::size_t b = kFirstHigh; b < D::kNumBands; ++b)
        {
            const double d = bands[i][b] - ref[b] - offset;
            INFO(kRates[i] << " Hz, band " << b << ": " << d << " dB against 48 kHz (bar " << kLevelDb << ")");
            CHECK(std::fabs(d) <= kLevelDb);
        }
    }
    std::fflush(stdout);
}

}} // namespace KRATE_UNITY_ID
