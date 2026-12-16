// ==============================================================================
// Sustained bow and held Mode Inject (fix plan T6.11, user rulings 2026-11-25
// and 2026-11-27, option A)
// ==============================================================================
// The user ruled (T6.10, MB-184) to build the behaviour the documents
// describe: Friction bows while the note is held and releases at note-off;
// modeInject > 0 holds a flat plateau until note-off, then decays with
// T60 = 0.3 + 4.7 x decay^2 s. A NoteOn-only hit on such a pad sustains by
// design.
//
// Friction (ruling 2026-11-27, option A): the first 41 ms stay the open-loop
// strike; after it, while the note is held, the bow runs stick-slip against
// the body's velocity (the bank's bowed-mode taps, the String's feedback
// velocity). The plan's first design, a bow envelope held at a sustain level
// with the body never heard (design C), held the voice at -68.3 dBFS at
// 2.5-3.0 s, 57.2 dB under its -11.1 dBFS onset (f:/tmp/membrum-fix/T6.11/
// diag1.log): a stationary noise floor that a 3 dB stationarity bar alone
// passes. kHeldBelowOnsetMaxDb is the bar that reading fails.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "dsp/body_model_type.h"
#include "dsp/exciter_type.h"
#include "dsp/exciters/friction_exciter.h"
#include "dsp/pad_config.h"
#include "dsp/unnatural/mode_inject.h"
#include "voice_pool/voice_pool.h"

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/processors/modal_resonator_bank.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

constexpr double kSr = 48000.0;
constexpr int    kBlock = 256;

/// The held voice's level over 2.5-3.0 s may sit at most this far under its
/// onset peak (0-0.1 s). Design C read 57.2 dB under it.
constexpr double kHeldBelowOnsetMaxDb = 40.0;

long samplesAt(double seconds) { return static_cast<long>(std::lround(seconds * kSr)); }

double rmsOf(const std::vector<float>& x, double fromS, double toS)
{
    const long a = samplesAt(fromS);
    const long b = std::min<long>(samplesAt(toS), static_cast<long>(x.size()));
    double acc = 0.0;
    for (long i = a; i < b; ++i)
        acc += static_cast<double>(x[static_cast<std::size_t>(i)]) * static_cast<double>(x[static_cast<std::size_t>(i)]);
    return b > a ? std::sqrt(acc / static_cast<double>(b - a)) : 0.0;
}

double dbOf(double v) { return 20.0 * std::log10(std::max(v, 1.0e-15)); }

double peakOf(const std::vector<float>& x, double fromS, double toS)
{
    const long a = samplesAt(fromS);
    const long b = std::min<long>(samplesAt(toS), static_cast<long>(x.size()));
    float p = 0.0f;
    for (long i = a; i < b; ++i)
        p = std::max(p, std::fabs(x[static_cast<std::size_t>(i)]));
    return static_cast<double>(p);
}

bool allFinite(const std::vector<float>& x)
{
    return std::all_of(x.begin(), x.end(), [](float v) { return Krate::DSP::detail::isFinite(v); });
}

// The Friction exciter bowing a small modal body (four membrane-ratio modes
// at 200 Hz, 0.3 s decay: the strike has rung out by 0.2 s), the loop closed
// as DrumVoice closes it: the bank's bowed-mode taps switch on when the held
// stage starts and the exciter reads their velocity. The bank's output gain
// puts a full-velocity strike's peak at 0.5, as DrumVoice's strike
// normalisation does (kBodyHeadroom). Triggered at `velocity` with
// `pressure` and the rosin-noise seed `seed` (a hit's draw), held for
// `seconds`; returns the body's output (the regulated bow force itself is a
// train of slips whose short-window RMS says little; what the bow sustains is
// the body).
std::vector<float> renderBowedBank(float pressure, float velocity, double seconds, std::uint32_t seed)
{
    auto bank = std::make_unique<Krate::DSP::ModalResonatorBank>();
    bank->prepare(kSr);
    constexpr std::array<float, 4> kFreq{200.0f, 318.6f, 427.0f, 459.2f};  // J01, J11, J21, J02 ratios
    constexpr std::array<float, 4> kAmp{1.0f, 0.6f, 0.4f, 0.3f};
    bank->setModes(kFreq.data(), kAmp.data(), 4, 0.3f, 0.5f, 0.0f, 0.0f);
    bank->setOutputSoftClipThreshold(0.0f);
    bank->setBowInjectionThroughInputGains(true);  // as Membrum's BodyBank

    auto exc = std::make_unique<Membrum::FrictionExciter>();
    exc->prepare(kSr, 0u);
    exc->setPressure(pressure);

    // Normalise: the unheld full-velocity strike, 100 ms, peaks at 0.5.
    exc->trigger(1.0f);
    float strikePeak = 0.0f;
    for (long i = 0; i < samplesAt(0.1); ++i)
        strikePeak = std::max(strikePeak, std::fabs(bank->processSample(exc->process(0.0f))));
    REQUIRE(strikePeak > 0.0f);
    bank->setOutputGain(0.5f / strikePeak);
    bank->reset();
    exc->reset();

    exc->setHitSeed(seed);
    exc->trigger(velocity);
    exc->holdBow();

    const long n = samplesAt(seconds);
    std::vector<float> out(static_cast<std::size_t>(n), 0.0f);
    float body = 0.0f;
    for (long i = 0; i < n; ++i)
    {
        if (exc->isHolding())
            bank->setBowModeActive(true);  // idempotent once on
        exc->setBodyOutput(body);
        const float x = exc->process(bank->getFeedbackVelocity());
        body = bank->processSample(x);
        out[static_cast<std::size_t>(i)] = body;
    }
    return out;
}

// A Friction pad on `body`: no noise or click layer (so the voice output is
// the body the bow drives), Friction Pressure 0.5.
Membrum::PadConfig frictionPad(Membrum::BodyModelType body)
{
    Membrum::PadConfig c;
    c.exciterType = Membrum::ExciterType::Friction;
    c.bodyModel = body;
    c.frictionPressure = 0.5f;
    c.noiseLayerMix = 0.0f;
    c.clickLayerMix = 0.0f;
    return c;
}

struct PoolRender
{
    std::vector<float> left;
    long retiredAt = -1;  // first block end after the note-off at which no voice was active
    bool activeAtEnd = false;
};

// VoicePool at 48 kHz, pad 0 = `cfg`, note 36 at `velocity`, the MIDI note-off
// (VoicePool::noteOff) at `noteOffS` (never when < 0), `seconds` rendered in
// 256-sample blocks (the block split at the note-off). `hit` is the pad's hit
// count before the note (VoicePool::setPadHitCountForTest), so a set of hits
// plays different noise draws.
PoolRender renderPool(const Membrum::PadConfig& cfg, float velocity, double seconds, double noteOffS,
                      std::uint32_t hit = 0)
{
    auto pool = std::make_unique<Membrum::VoicePool>();
    pool->prepare(kSr, kBlock);
    pool->padConfigMut(0) = cfg;
    pool->setPadHitCountForTest(0, hit);
    pool->noteOn(36, velocity);

    const long total = samplesAt(seconds);
    const long off = noteOffS >= 0.0 ? samplesAt(noteOffS) : -1;
    PoolRender r;
    r.left.assign(static_cast<std::size_t>(total), 0.0f);
    std::vector<float> l(kBlock, 0.0f);
    std::vector<float> rr(kBlock, 0.0f);
    long rendered = 0;
    bool offSent = off < 0;
    while (rendered < total)
    {
        if (!offSent && rendered >= off)
        {
            pool->noteOff(36);
            offSent = true;
        }
        long limit = total - rendered;
        if (!offSent)
            limit = std::min(limit, off - rendered);
        const int n = static_cast<int>(std::min<long>(kBlock, limit));
        std::fill(l.begin(), l.end(), 0.0f);
        std::fill(rr.begin(), rr.end(), 0.0f);
        pool->processBlock(l.data(), rr.data(), n);
        std::copy(l.begin(), l.begin() + n, r.left.begin() + static_cast<std::ptrdiff_t>(rendered));
        rendered += n;
        if (off >= 0 && offSent && r.retiredAt < 0 && !pool->isAnyVoiceActive())
            r.retiredAt = rendered;
    }
    r.activeAtEnd = pool->isAnyVoiceActive();
    return r;
}

const char* bodyName(Membrum::BodyModelType b)
{
    switch (b)
    {
    case Membrum::BodyModelType::Membrane:  return "Membrane";
    case Membrum::BodyModelType::Plate:     return "Plate";
    case Membrum::BodyModelType::Shell:     return "Shell";
    case Membrum::BodyModelType::String:    return "String";
    case Membrum::BodyModelType::Bell:      return "Bell";
    case Membrum::BodyModelType::NoiseBody: return "NoiseBody";
    case Membrum::BodyModelType::kCount:    break;
    }
    return "?";
}

constexpr std::array<Membrum::BodyModelType, 6> kBodies{
    Membrum::BodyModelType::Membrane, Membrum::BodyModelType::Plate,
    Membrum::BodyModelType::Shell,    Membrum::BodyModelType::String,
    Membrum::BodyModelType::Bell,     Membrum::BodyModelType::NoiseBody};

} // namespace

// ------------------------------------------------------------------------------
// Friction
// ------------------------------------------------------------------------------

TEST_CASE("Sustained bow: a held Friction exciter keeps bowing a body at a steady level",
          "[exciter][friction][sustain][t6_11]")
{
    // Power means over 8 rosin-noise draws (hit seeds 0-7): one draw's level
    // wanders by a couple of dB as the slips lock to one mode or another.
    constexpr std::uint32_t kHits = 8;
    for (const float velocity : {0.5f, 0.8f, 1.0f})
    {
        double earlySq = 0.0, lateSq = 0.0;
        for (std::uint32_t h = 0; h < kHits; ++h)
        {
            const auto x = renderBowedBank(0.5f, velocity, 3.0, h);
            REQUIRE(allFinite(x));
            const double e = rmsOf(x, 0.2, 0.5);
            const double l = rmsOf(x, 2.5, 3.0);
            earlySq += e * e;
            lateSq += l * l;
        }
        const double early = std::sqrt(earlySq / kHits);
        const double late = std::sqrt(lateSq / kHits);
        // A free ring of this 0.3 s body would fall over 400 dB between the
        // two windows: within 3 dB, the bow sustains it.
        INFO("velocity " << velocity << ": bowed body rms (8-draw power means) 0.2-0.5 s " << dbOf(early)
                         << " dB, rms 2.5-3.0 s " << dbOf(late) << " dB, late - early "
                         << dbOf(late) - dbOf(early) << " dB");
        CHECK(early > 0.0);
        CHECK(std::abs(dbOf(late) - dbOf(early)) <= 3.0);
    }
}

TEST_CASE("Sustained bow: a NoteOn-only Friction hit keeps sounding on every body",
          "[voice_pool][friction][sustain][t6_11]")
{
    // Each hit plays its own noise draw (T2.23) and a bowed Bell's level
    // wanders by a few dB over seconds (its inharmonic modes take turns in
    // the stick-slip loop), so the readings are power means over 8 hits.
    constexpr std::uint32_t kHits = 8;
    for (const auto body : kBodies)
    {
        double onsetSq = 0.0, midSq = 0.0, lateSq = 0.0;
        bool activeAtEnd = true;
        for (std::uint32_t h = 0; h < kHits; ++h)
        {
            const PoolRender r = renderPool(frictionPad(body), 0.8f, 3.0, -1.0, h);
            REQUIRE(allFinite(r.left));
            const double on = peakOf(r.left, 0.0, 0.1);
            const double mid = rmsOf(r.left, 1.0, 1.5);
            const double late = rmsOf(r.left, 2.5, 3.0);
            onsetSq += on * on;
            midSq += mid * mid;
            lateSq += late * late;
            activeAtEnd = activeAtEnd && r.activeAtEnd;
        }
        const double onsetPeak = std::sqrt(onsetSq / kHits);
        const double mid = std::sqrt(midSq / kHits);
        const double late = std::sqrt(lateSq / kHits);
        INFO(bodyName(body) << " (8-hit power means): onset peak " << dbOf(onsetPeak) << " dBFS, rms 1.0-1.5 s "
                            << dbOf(mid) << " dBFS, rms 2.5-3.0 s " << dbOf(late) << " dBFS ("
                            << dbOf(late) - dbOf(onsetPeak) << " dB re onset; bar -" << kHeldBelowOnsetMaxDb
                            << " dB)");
        CHECK(activeAtEnd);
        CHECK(late > 0.0);
        CHECK(std::abs(dbOf(late) - dbOf(mid)) <= 3.0);
        // Design C's noise floor (57.2 dB under the onset) fails this.
        CHECK(dbOf(late) - dbOf(onsetPeak) >= -kHeldBelowOnsetMaxDb);
    }
}

TEST_CASE("Sustained bow: a Friction pad released at 1 s falls silent by its retirement bound",
          "[voice_pool][friction][sustain][retirement][t6_11]")
{
    // T1.7 / T1.16: a voice retires within 20 s, and nothing audible
    // (-90 dBFS) is cut.
    constexpr double kOffS = 1.0;
    constexpr double kBoundS = 20.0;
    for (const auto body : kBodies)
    {
        const PoolRender r = renderPool(frictionPad(body), 0.8f, kOffS + kBoundS, kOffS);
        REQUIRE(allFinite(r.left));
        const double retireS = r.retiredAt >= 0 ? static_cast<double>(r.retiredAt) / kSr : -1.0;
        const double beforeOff = rmsOf(r.left, kOffS - 0.3, kOffS);
        INFO(bodyName(body) << ": rms over the 300 ms before the note-off " << dbOf(beforeOff)
                            << " dBFS; retired at " << retireS << " s; peak over the 100 ms before it "
                            << (r.retiredAt >= 0 ? dbOf(peakOf(r.left, std::max(0.0, retireS - 0.1), retireS))
                                                 : 0.0)
                            << " dBFS");
        CHECK(beforeOff > 0.0);
        CHECK(r.retiredAt >= 0);
        CHECK_FALSE(r.activeAtEnd);
        if (r.retiredAt >= 0)
            CHECK(peakOf(r.left, std::max(0.0, retireS - 0.1), retireS) < 3.16e-5);
    }
}

namespace {

// Held-bow process() calls after which the force first answers a step in the
// body velocity it is fed, at `sampleRate`: two identical exciters (same
// pressure, velocity and rosin-noise seed) bow in their held stage on a
// constant velocity, then one is fed 0.01 more from call 0 on; the first call
// whose outputs differ is the answer.
int heldBowAnswerCalls(double sampleRate)
{
    auto a = std::make_unique<Membrum::FrictionExciter>();
    auto b = std::make_unique<Membrum::FrictionExciter>();
    for (auto* e : {a.get(), b.get()})
    {
        e->prepare(sampleRate, 0u);
        e->setPressure(0.5f);
        e->setHitSeed(3u);
        e->trigger(0.8f);
        e->holdBow();
    }
    constexpr float kFeed = 0.02f;
    while (!a->isHolding())
    {
        (void)a->process(0.0f);
        (void)b->process(0.0f);
    }
    // Past the held stage's 20 ms fade-in.
    for (long i = 0; i < std::lround(0.05 * sampleRate); ++i)
    {
        (void)a->process(kFeed);
        (void)b->process(kFeed);
    }
    for (int k = 0; k < 64; ++k)
        if (a->process(kFeed + 0.01f) != b->process(kFeed))
            return k;
    return -1;
}

} // namespace

TEST_CASE("Sustained bow: the held bow's loop delay is the same in seconds at every sample rate",
          "[exciter][friction][sustain][sample_rate][t6_11]")
{
    // The bow reads the body's velocity of the previous sample (DrumVoice
    // feeds process() the bowed-mode taps after the last body sample), so the
    // loop closes one sample plus the bow's answer calls late. At 48 kHz
    // that is one sample, 20.8 us; the stick-slip limit cycle depends on it
    // (the slip's phase against a mode at f is 2 pi f x delay), so it is held
    // to that time at every rate: within half a sample, and never under the
    // one sample a 44.1 kHz render needs. Before the fix a 96 kHz render
    // closed it in 10.4 us and Glass Bell Garden 61's held tone sat 2.5-3.9 dB
    // under 48 kHz's above 500 Hz (T4.39's rate sweep, over-floor 1.06 dB).
    constexpr double kRefDelayS = 1.0 / 48000.0;
    for (const double sr : {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0})
    {
        const int calls = heldBowAnswerCalls(sr);
        const double delayS = static_cast<double>(calls + 1) / sr;
        INFO(sr << " Hz: the bow answers a body-velocity step after " << calls << " call(s); loop delay "
                << delayS * 1.0e6 << " us against " << kRefDelayS * 1.0e6 << " us (bar: half a sample, "
                << 0.5e6 / sr << " us)");
        REQUIRE(calls >= 0);
        CHECK(std::abs(delayS - kRefDelayS) <= 0.5 / sr);
    }
}

// ------------------------------------------------------------------------------
// Mode Inject
// ------------------------------------------------------------------------------

namespace {

// The injected series alone (ModeInject, amount 0.5, 200 Hz), T60 `t60S`,
// held from trigger() and released at `releaseS` (never when < 0).
std::vector<float> renderInject(float t60S, double seconds, double releaseS)
{
    Membrum::ModeInject inject;
    inject.prepare(kSr, 3u);
    inject.setAmount(0.5f);
    inject.setFundamentalHz(200.0f);
    inject.setDecaySeconds(t60S);
    inject.trigger();
    inject.hold();
    const long n = samplesAt(seconds);
    const long off = releaseS >= 0.0 ? samplesAt(releaseS) : -1;
    std::vector<float> out(static_cast<std::size_t>(n), 0.0f);
    for (long i = 0; i < n; ++i)
    {
        if (i == off)
            inject.release();
        out[static_cast<std::size_t>(i)] = inject.process();
    }
    return out;
}

// T60 from two 50 ms RMS readings `dt` apart.
double t60From(double rmsA, double rmsB, double dt)
{
    const double dropDb = dbOf(rmsA) - dbOf(rmsB);
    return dropDb > 0.0 ? 60.0 * dt / dropDb : -1.0;
}

// A Membrane pad with modeInject 0.5 and a short body (decay 0.1), no noise
// or click layer: by 0.3 s the injected series dominates the voice output.
// (At decay 0.2 the body's tail still sums with the series at 0.3 s, by
// -0.4..-0.8 dB depending on the hit's partial phases.)
constexpr double kInjectPadDecay = 0.1;
Membrum::PadConfig injectPad()
{
    Membrum::PadConfig c;
    c.exciterType = Membrum::ExciterType::Impulse;
    c.bodyModel = Membrum::BodyModelType::Membrane;
    c.decay = static_cast<float>(kInjectPadDecay);
    c.modeInjectAmount = 0.5f;
    c.noiseLayerMix = 0.0f;
    c.clickLayerMix = 0.0f;
    return c;
}

} // namespace

TEST_CASE("Held Mode Inject: the injected series holds a flat plateau until release, then decays at its T60 law",
          "[unnatural][modeinject][sustain][t6_11]")
{
    constexpr float kT60 = 0.3f + 4.7f * 0.2f * 0.2f;  // DrumVoice's law at decay 0.2
    SECTION("held 3 s: level at 2.5 s within 1 dB of the level at 0.3 s")
    {
        const auto x = renderInject(kT60, 3.0, -1.0);
        REQUIRE(allFinite(x));
        const double a = rmsOf(x, 0.275, 0.325);
        const double b = rmsOf(x, 2.475, 2.525);
        INFO("0.3 s " << dbOf(a) << " dB, 2.5 s " << dbOf(b) << " dB");
        CHECK(a > 0.0);
        CHECK(std::abs(dbOf(b) - dbOf(a)) <= 1.0);
    }
    SECTION("released at 1 s: decays with T60 = 0.3 + 4.7 x decay^2 s within 10 %")
    {
        const auto x = renderInject(kT60, 2.0, 1.0);
        REQUIRE(allFinite(x));
        const double a = rmsOf(x, 1.075, 1.125);
        const double b = rmsOf(x, 1.375, 1.425);
        const double t60 = t60From(a, b, 0.3);
        INFO("T60 measured " << t60 << " s against " << kT60 << " s");
        CHECK(std::abs(t60 / static_cast<double>(kT60) - 1.0) <= 0.10);
    }
}

TEST_CASE("Held Mode Inject: a Membrane pad with modeInject 0.5 holds until the MIDI note-off",
          "[voice_pool][modeinject][sustain][t6_11]")
{
    // DrumVoice's law (modeInjectDecaySeconds) at the pad's decay.
    constexpr double kT60 = 0.3 + 4.7 * kInjectPadDecay * kInjectPadDecay;
    SECTION("held 3 s")
    {
        // Power means over 8 hits: each hit draws its own partial phases,
        // which sum with the body's last tail at 0.3 s.
        constexpr std::uint32_t kHits = 8;
        double aSq = 0.0, bSq = 0.0;
        bool activeAtEnd = true;
        for (std::uint32_t h = 0; h < kHits; ++h)
        {
            const PoolRender r = renderPool(injectPad(), 1.0f, 3.0, -1.0, h);
            REQUIRE(allFinite(r.left));
            const double a = rmsOf(r.left, 0.275, 0.325);
            const double b = rmsOf(r.left, 2.475, 2.525);
            aSq += a * a;
            bSq += b * b;
            activeAtEnd = activeAtEnd && r.activeAtEnd;
        }
        const double a = std::sqrt(aSq / kHits);
        const double b = std::sqrt(bSq / kHits);
        INFO("voice rms (8-hit power means) at 0.3 s " << dbOf(a) << " dBFS, at 2.5 s " << dbOf(b) << " dBFS");
        CHECK(a > 0.0);
        CHECK(std::abs(dbOf(b) - dbOf(a)) <= 1.0);
        CHECK(activeAtEnd);
    }
    SECTION("note-off at 1 s")
    {
        // The plateau sits near -24 dBFS; the voice's own auto-release
        // (T1.13, -60 dBFS) ends the note about 0.25 s after the note-off,
        // so both windows sit in the first 0.2 s of the decay.
        const PoolRender r = renderPool(injectPad(), 1.0f, 3.0, 1.0);
        REQUIRE(allFinite(r.left));
        const double a = rmsOf(r.left, 1.025, 1.075);
        const double b = rmsOf(r.left, 1.125, 1.175);
        const double t60 = t60From(a, b, 0.1);
        INFO("voice T60 after the note-off " << t60 << " s against " << kT60 << " s");
        CHECK(std::abs(t60 / kT60 - 1.0) <= 0.10);
    }
}

}} // namespace KRATE_UNITY_ID
