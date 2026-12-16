// ==============================================================================
// Coupling receivers (fix plan T4.1: MB-004, MB-167, MB-168, MB-232, MB-233,
// MB-258)
// ==============================================================================
// Cross-pad coupling is the forced response of the UNSTRUCK pads: every pad
// the category matrix routes to rings at its own resting modes, with its own
// damping (Fletcher & Rossing, The Physics of Musical Instruments, 2nd ed.,
// 1998, §18.10), and a snare answers with wire buzz once its head passes a
// critical amplitude (F&R §18.13). Snare Buzz (Kick -> Snare), Tom Resonance
// (Tom -> Tom) and the per-pad Coupling Amount scale that drive.
//
// Default kit, 48 kHz, block 256, every pad's Coupling Amount 1.0 unless a
// case says otherwise. Snares are pads 2 and 4, toms 5, 7, 9, 11, 12, 14
// (T3.3). Windows start 30 ms after the strike (the source's own click).
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "coupling_integration_fixture.h"

#include "dsp/default_kit.h"
#include "dsp/macro_offsets.h"
#include "dsp/pad_category.h"
#include "dsp/pad_config.h"
#include "dsp/pad_receivers.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "preset_save_support.h"
#include "state/state_codec.h"

#include "../bodies/body_test_helpers.h"
#include "allocation_detector.h"
#include "reverb_metrics.h"
#include "vst_param_changes.h"

#include <krate/dsp/core/db_utils.h>

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

constexpr double kRxRate  = 48000.0;
constexpr int32  kRxBlock = 256;
constexpr double kRxSkipSec = 0.030;  // the source's own click

using ParamList = std::vector<std::pair<ParamID, double>>;

ParamID padId(int pad, int offset)
{
    return static_cast<ParamID>(Membrum::padParamId(pad, offset));
}

/// Applies every change in one block (no notes).
void applyParams(CouplingIntegrationFixture& fix, const ParamList& params)
{
    Krate::Test::ParameterChanges changes;
    for (const auto& [id, v] : params)
        changes.add(id, v);
    fix.data.inputParameterChanges = &changes;
    fix.clearBuffers();
    fix.events.clear();
    fix.processor.process(fix.data);
    fix.data.inputParameterChanges = nullptr;
}

/// Every pad's Coupling Amount at `amount`.
void addAllAmounts(ParamList& params, double amount)
{
    for (int pad = 0; pad < Membrum::kNumPads; ++pad)
        params.emplace_back(padId(pad, Membrum::kPadCouplingAmount), amount);
}

struct Render
{
    std::vector<float> l;
    std::vector<float> r;
    std::vector<float> mid;  // (L + R) / 2
};

/// Strikes `notes` at `velocity` in the first block and renders `seconds`.
Render renderNotes(CouplingIntegrationFixture& fix, const std::vector<int16>& notes,
                   float velocity, double seconds)
{
    Render out;
    const int blocks = static_cast<int>(std::ceil(seconds * kRxRate / kRxBlock));
    for (const int16 n : notes)
        fix.events.addNoteOn(n, velocity);
    for (int b = 0; b < blocks; ++b)
    {
        fix.processBlock();
        fix.events.clear();
        out.l.insert(out.l.end(), fix.outL.begin(), fix.outL.end());
        out.r.insert(out.r.end(), fix.outR.begin(), fix.outR.end());
    }
    out.mid.resize(out.l.size());
    for (std::size_t i = 0; i < out.l.size(); ++i)
        out.mid[i] = 0.5f * (out.l[i] + out.r[i]);
    return out;
}

std::vector<float> difference(const std::vector<float>& a, const std::vector<float>& b)
{
    std::vector<float> d(a.size());
    for (std::size_t i = 0; i < a.size(); ++i)
        d[i] = a[i] - b[i];
    return d;
}

int skipSamples() { return static_cast<int>(kRxSkipSec * kRxRate); }

/// Goertzel energy (magnitude squared) at `hz` over [30 ms, end).
double energyAt(const std::vector<float>& x, double hz)
{
    const int start = skipSamples();
    const int len = static_cast<int>(x.size()) - start;
    const double m = membrum_body_tests::goertzelWindowMag(x.data(), start, len, kRxRate, hz);
    return m * m;
}

/// Energy in the 4-8 kHz wire band (the 4 kHz and 8 kHz octave bands) over
/// [30 ms, end).
double wireBandEnergy(const std::vector<float>& x)
{
    auto b4 = Krate::DSP::TestUtils::makeOctaveBand(kRxRate, 4000.0);
    auto b8 = Krate::DSP::TestUtils::makeOctaveBand(kRxRate, 8000.0);
    double e = 0.0;
    const auto start = static_cast<std::size_t>(skipSamples());
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        const double y4 = b4.process(x[i]);
        const double y8 = b8.process(x[i]);
        if (i >= start)
            e += y4 * y4 + y8 * y8;
    }
    return e;
}

double dB(double ratio) { return 10.0 * std::log10(std::max(ratio, 1e-300)); }

/// T60 at `hz`: an 8 Hz wide RBJ band-pass (constant 0 dB peak), energy over
/// 10 ms hops, Schroeder backward integration (reverb_metrics.h).
double t60At(const std::vector<float>& x, double hz)
{
    const double w0 = 2.0 * 3.14159265358979323846 * hz / kRxRate;
    const double q = hz / 8.0;
    const double alpha = std::sin(w0) / (2.0 * q);
    const double a0 = 1.0 + alpha;
    Krate::DSP::TestUtils::Biquad bp;
    bp.b0 = static_cast<float>(alpha / a0);
    bp.b1 = 0.0f;
    bp.b2 = static_cast<float>(-alpha / a0);
    bp.a1 = static_cast<float>(-2.0 * std::cos(w0) / a0);
    bp.a2 = static_cast<float>((1.0 - alpha) / a0);
    const auto hop = static_cast<std::size_t>(0.010 * kRxRate);
    std::vector<double> hops;
    double acc = 0.0;
    std::size_t inHop = 0;
    for (const float s : x)
    {
        const double y = bp.process(s);
        acc += y * y;
        if (++inHop == hop)
        {
            hops.push_back(acc);
            acc = 0.0;
            inHop = 0;
        }
    }
    return Krate::DSP::TestUtils::schroederT60(hops, 0.010);
}

/// The coupled default kit: Global Coupling, Snare Buzz, Tom Resonance and
/// every Coupling Amount as given.
ParamList couplingParams(double global, double buzz, double tom, double amounts = 1.0)
{
    ParamList p{{Membrum::kGlobalCouplingId, global},
                {Membrum::kSnareBuzzId, buzz},
                {Membrum::kTomResonanceId, tom}};
    addAllAmounts(p, amounts);
    return p;
}

Render renderCase(const ParamList& params, const std::vector<int16>& notes,
                  float velocity, double seconds, float* rxF0 = nullptr, int rxPad = -1)
{
    CouplingIntegrationFixture fix(kRxBlock, kRxRate);
    applyParams(fix, params);
    if (rxF0 != nullptr && rxPad >= 0)
        *rxF0 = fix.processor.receiversForTest().modeFrequency(rxPad, 0);
    return renderNotes(fix, notes, velocity, seconds);
}

/// The receiving pad's fundamental, read from a fixture where it receives.
float receiverF0(const ParamList& params, int pad)
{
    CouplingIntegrationFixture fix(kRxBlock, kRxRate);
    applyParams(fix, params);
    REQUIRE(fix.processor.receiversForTest().isPadReceiving(pad));
    return fix.processor.receiversForTest().modeFrequency(pad, 0);
}

double maxAbsDiff(const std::vector<float>& a, const std::vector<float>& b)
{
    double m = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i)
        m = std::max(m, std::abs(static_cast<double>(a[i]) - b[i]));
    return m;
}

/// Knob law on the coupling component (user ruling 2026-11-26, T4.1 Q1): a
/// receiver is a linear filter of the struck pad, so on the output its answer
/// stays far below the source's own content at that frequency. The tonal
/// clause is therefore measured on the coupling component, the render with
/// the knob at k minus the same render with the knob at 0; its energy at the
/// idle pad's fundamental rises 12 dB (+/- 0.5) from k = 0.25 to k = 1.
/// `withKnob(k)` returns the case's parameters with the knob at k.
template <typename WithKnob>
double componentKnobRiseDb(const WithKnob& withKnob, const std::vector<int16>& notes,
                           float velocity, double hz)
{
    const Render k0   = renderCase(withKnob(0.0), notes, velocity, 1.0);
    const Render k025 = renderCase(withKnob(0.25), notes, velocity, 1.0);
    const Render k1   = renderCase(withKnob(1.0), notes, velocity, 1.0);
    const double e025 = energyAt(difference(k025.mid, k0.mid), hz);
    const double e1   = energyAt(difference(k1.mid, k0.mid), hz);
    return dB(e1 / e025);
}

} // namespace

TEST_CASE("Snare Buzz drives the idle snare's wires from a kick hit",
          "[coupling][receiver]")
{
    const float snareF0 = receiverF0(couplingParams(1.0, 1.0, 0.0), 2);
    REQUIRE(snareF0 > 0.0f);

    const Render buzz1 = renderCase(couplingParams(1.0, 1.0, 0.0), {36}, 1.0f, 1.0);
    const Render buzz0 = renderCase(couplingParams(1.0, 0.0, 0.0), {36}, 1.0f, 1.0);
    const Render off   = renderCase(couplingParams(0.0, 0.0, 0.0), {36}, 1.0f, 1.0);

    const double wire1 = wireBandEnergy(buzz1.mid);
    const double wire0 = wireBandEnergy(buzz0.mid);
    const double wireRiseDb = dB(wire1 / wire0);
    const double toneRiseDb = componentKnobRiseDb(
        [](double buzz) { return couplingParams(1.0, buzz, 0.0); }, {36}, 1.0f, snareF0);
    const double diffL = maxAbsDiff(buzz0.l, off.l);
    const double diffR = maxAbsDiff(buzz0.r, off.r);
    // The coupling-only component relative to the dry kick (report probe
    // coupling:kick-added-energy), for the record.
    double eComp = 0.0;
    double eDry = 0.0;
    for (std::size_t i = 0; i < off.mid.size(); ++i)
    {
        const double c = static_cast<double>(buzz1.mid[i]) - off.mid[i];
        eComp += c * c;
        eDry += static_cast<double>(off.mid[i]) * off.mid[i];
    }
    const double componentDb = dB(eComp / eDry);
    CAPTURE(snareF0, wire1, wire0, wireRiseDb, toneRiseDb, diffL, diffR, componentDb);

    CHECK(wireRiseDb >= 20.0);   // MB-232, MB-233
    // MB-258: the idle snare's tonal answer follows Snare Buzz (ruling Q1).
    CHECK(toneRiseDb >= 11.5);
    CHECK(toneRiseDb <= 12.5);
    CHECK(diffL <= 1e-6);        // Snare Buzz 0 == Global Coupling 0 (-120 dBFS)
    CHECK(diffR <= 1e-6);
}

TEST_CASE("Tom Resonance rings an idle tom from a struck tom",
          "[coupling][receiver]")
{
    const float tomF0 = receiverF0(couplingParams(1.0, 0.0, 1.0), 9);
    REQUIRE(tomF0 > 0.0f);

    // MB-258 (MB-167 asked for 6 dB): the idle tom's answer follows Tom
    // Resonance, measured on the coupling component (ruling Q1).
    const double riseDb = componentKnobRiseDb(
        [](double tom) { return couplingParams(1.0, 0.0, tom); }, {41}, 1.0f, tomF0);
    CAPTURE(tomF0, riseDb);
    CHECK(riseDb >= 11.5);
    CHECK(riseDb <= 12.5);
}

TEST_CASE("SC-008: coupling peaks at the never-struck receiver's own mode",
          "[coupling][receiver]")
{
    // Pad 5 (Tom, struck) at Size 0.7; pad 9 (Tom, never struck) tuned by
    // its Size. Both pitch envelopes off so Size sets the pitch. Only pads 5
    // and 9 couple (every other Coupling Amount 0), so the coupling
    // component is pad 9's answer alone, not the other toms' receivers.
    const auto baseParams = [](double pad9Size, double tom) {
        ParamList p = couplingParams(tom > 0.0 ? 1.0 : 0.0, 0.0, tom, 0.0);
        p.emplace_back(padId(5, Membrum::kPadCouplingAmount), 1.0);
        p.emplace_back(padId(9, Membrum::kPadCouplingAmount), 1.0);
        p.emplace_back(padId(5, Membrum::kPadSize), 0.7);
        p.emplace_back(padId(5, Membrum::kPadTSPitchEnvTime), 0.0);
        p.emplace_back(padId(9, Membrum::kPadTSPitchEnvTime), 0.0);
        p.emplace_back(padId(9, Membrum::kPadSize), pad9Size);
        return p;
    };

    // Pad 5's modes after a note-on.
    std::vector<float> pad5Modes;
    {
        CouplingIntegrationFixture fix(kRxBlock, kRxRate);
        applyParams(fix, baseParams(0.5, 1.0));
        fix.events.addNoteOn(41, 1.0f);
        fix.processBlock();
        fix.events.clear();
        auto& pool = fix.processor.voicePoolForTest();
        int slot = -1;
        for (int s = 0; s < pool.maxPolyphony(); ++s)
            if (pool.voiceMeta(s).originatingNote == 41
                && pool.voiceMeta(s).state == Membrum::VoiceSlotState::Active)
                slot = s;
        REQUIRE(slot >= 0);
        const auto& bank = pool.mainVoiceRef(slot).bodyBank().getSharedBank();
        for (int k = 0; k < 2; ++k)
            pad5Modes.push_back(bank.getModeFrequency(k));
    }
    REQUIRE(pad5Modes[0] > 0.0f);
    REQUIRE(pad5Modes[1] > pad5Modes[0]);

    // Membrane f0 = 500 x 0.1^size (natural_fundamental.h).
    const auto sizeFor = [](double hz) { return std::log10(500.0 / hz); };
    const double coincidentHz = pad5Modes[1];
    const double gapHz = 0.5 * (pad5Modes[0] + pad5Modes[1]);

    struct Result { double f0; double energy; double peakHz; };
    const auto run = [&](double targetHz) {
        const double size = sizeFor(targetHz);
        float f0 = 0.0f;
        const Render on = renderCase(baseParams(size, 1.0), {41}, 1.0f, 1.0, &f0, 9);
        const Render off = renderCase(baseParams(size, 0.0), {41}, 1.0f, 1.0);
        const auto component = difference(on.mid, off.mid);
        const int start = skipSamples();
        const int len = static_cast<int>(component.size()) - start;
        // Ruling Q2 (2026-11-26): the peak is searched within 10 % of pad 9's
        // fundamental; pad 5's own partials sit outside that window.
        const double peakHz = membrum_body_tests::findPeakFrequency(
            component.data() + start, len, kRxRate, 0.9 * f0, 1.1 * f0, 513);
        return Result{f0, energyAt(component, f0), peakHz};
    };

    const Result coincident = run(coincidentHz);
    const Result gap = run(gapHz);
    const double ratioDb = dB(coincident.energy / gap.energy);
    CAPTURE(pad5Modes[0], pad5Modes[1], coincident.f0, coincident.energy, coincident.peakHz,
            gap.f0, gap.energy, gap.peakHz, ratioDb);

    // The receiver sits where its Size puts it (within 1 %).
    CHECK(std::abs(coincident.f0 - coincidentHz) <= 0.01 * coincidentHz);
    CHECK(std::abs(gap.f0 - gapHz) <= 0.01 * gapHz);
    CHECK(ratioDb >= 12.0);
    CHECK(std::abs(coincident.peakHz - coincident.f0) <= 0.01 * coincident.f0);
    CHECK(std::abs(gap.peakHz - gap.f0) <= 0.01 * gap.f0);
}

TEST_CASE("Coupling Amount scales send and receive monotonically",
          "[coupling][receiver]")
{
    // Only pad 5 (source) and pad 9 (receiver) couple: every other pad's
    // amount is 0, so the component at pad 9's fundamental is pad 9's alone.
    const auto params = [](double global, double amount5, double amount9) {
        ParamList p{{Membrum::kGlobalCouplingId, global},
                    {Membrum::kSnareBuzzId, 0.0},
                    {Membrum::kTomResonanceId, 1.0}};
        addAllAmounts(p, 0.0);
        p.emplace_back(padId(5, Membrum::kPadCouplingAmount), amount5);
        p.emplace_back(padId(9, Membrum::kPadCouplingAmount), amount9);
        return p;
    };
    const float f0 = receiverF0(params(1.0, 1.0, 1.0), 9);
    REQUIRE(f0 > 0.0f);
    const Render off = renderCase(params(0.0, 1.0, 1.0), {41}, 1.0f, 1.0);

    const auto componentEnergy = [&](double a5, double a9) {
        const Render on = renderCase(params(1.0, a5, a9), {41}, 1.0f, 1.0);
        const auto c = difference(on.mid, off.mid);
        return std::pair{energyAt(c, f0), maxAbsDiff(on.mid, off.mid)};
    };

    SECTION("receiver amount")
    {
        const auto e0  = componentEnergy(1.0, 0.0);
        const auto e02 = componentEnergy(1.0, 0.2);
        const auto e05 = componentEnergy(1.0, 0.5);
        const auto e1  = componentEnergy(1.0, 1.0);
        CAPTURE(e0.first, e0.second, e02.first, e05.first, e1.first, dB(e1.first / e02.first));
        CHECK(e0.second <= 1e-6);
        CHECK(e02.first < e05.first);
        CHECK(e05.first < e1.first);
        CHECK(dB(e1.first / e02.first) > 1.0);
    }
    SECTION("source amount")
    {
        const auto e0  = componentEnergy(0.0, 1.0);
        const auto e02 = componentEnergy(0.2, 1.0);
        const auto e05 = componentEnergy(0.5, 1.0);
        const auto e1  = componentEnergy(1.0, 1.0);
        CAPTURE(e0.first, e0.second, e02.first, e05.first, e1.first, dB(e1.first / e02.first));
        CHECK(e0.second <= 1e-6);
        CHECK(e02.first < e05.first);
        CHECK(e05.first < e1.first);
        CHECK(dB(e1.first / e02.first) > 1.0);
    }
}

TEST_CASE("Receiver ring is bounded by the receiving pad's own decay",
          "[coupling][receiver]")
{
    const float f0 = receiverF0(couplingParams(1.0, 0.0, 1.0), 9);
    REQUIRE(f0 > 0.0f);
    constexpr double kSeconds = 4.0;
    const Render on  = renderCase(couplingParams(1.0, 0.0, 1.0), {41}, 1.0f, kSeconds);
    const Render off = renderCase(couplingParams(1.0, 0.0, 0.0), {41}, 1.0f, kSeconds);
    const auto component = difference(on.mid, off.mid);
    const Render alone = renderCase(couplingParams(0.0, 0.0, 0.0), {45}, 1.0f, kSeconds);

    const double t60Coupling = t60At(component, f0);
    const double t60Alone = t60At(alone.mid, f0);
    CAPTURE(f0, t60Coupling, t60Alone);
    REQUIRE(t60Alone > 0.0);
    REQUIRE(t60Coupling > 0.0);
    CHECK(t60Coupling <= 1.5 * t60Alone);  // MB-232 (F&R §18.10)
}

TEST_CASE("Snare wires stay silent below the critical amplitude",
          "[coupling][receiver]")
{
    const float snareF0 = receiverF0(couplingParams(1.0, 1.0, 0.0), 2);
    const Render buzz1 = renderCase(couplingParams(1.0, 1.0, 0.0), {36}, 0.05f, 1.0);
    const Render buzz0 = renderCase(couplingParams(1.0, 0.0, 0.0), {36}, 0.05f, 1.0);
    const double wireRiseDb = dB(wireBandEnergy(buzz1.mid) / wireBandEnergy(buzz0.mid));
    // The head still answers tonally: measured on the coupling component
    // (ruling Q1), its energy at the snare's fundamental follows Snare Buzz.
    const double toneRiseDb = componentKnobRiseDb(
        [](double buzz) { return couplingParams(1.0, buzz, 0.0); }, {36}, 0.05f, snareF0);
    CAPTURE(snareF0, wireRiseDb, toneRiseDb);
    CHECK(wireRiseDb < 3.0);   // F&R §18.13: the wires do not engage
    CHECK(toneRiseDb >= 11.5);
    CHECK(toneRiseDb <= 12.5);
}

TEST_CASE("Coupling with no notes is exact silence; 16 coincident hits stay bounded",
          "[coupling][receiver]")
{
    {
        CouplingIntegrationFixture fix(kRxBlock, kRxRate);
        applyParams(fix, couplingParams(1.0, 1.0, 1.0));
        const Render r = renderNotes(fix, {}, 1.0f, 2.0);
        const bool allZero =
            std::all_of(r.l.begin(), r.l.end(), [](float v) { return v == 0.0f; })
            && std::all_of(r.r.begin(), r.r.end(), [](float v) { return v == 0.0f; });
        CHECK(allZero);
    }
    {
        CouplingIntegrationFixture fix(kRxBlock, kRxRate);
        applyParams(fix, couplingParams(1.0, 1.0, 1.0));
        fix.processor.resetCouplingReturnPeakForTest();
        std::vector<int16> notes;
        for (int16 n = 36; n <= 51; ++n)
            notes.push_back(n);
        const Render r = renderNotes(fix, notes, 1.0f, 2.0);
        bool finite = true;
        for (std::size_t i = 0; i < r.l.size(); ++i)
            finite = finite && Krate::DSP::detail::isFinite(r.l[i])
                            && Krate::DSP::detail::isFinite(r.r[i]);
        const float peak = fix.processor.couplingReturnPeakForTest();
        CAPTURE(peak);
        CHECK(finite);
        CHECK(peak > 0.0f);
        CHECK(peak <= 0.1f);  // the energy limiter's -20 dBFS
    }
}

TEST_CASE("Receiver coupling allocates nothing on the audio thread",
          "[coupling][receiver][allocation]")
{
    CouplingIntegrationFixture fix(kRxBlock, kRxRate);
    applyParams(fix, couplingParams(1.0, 1.0, 1.0));

    // The detector counts in this binary.
    {
        ::TestHelpers::ThreadScopedAllocationScope probe;
        ::TestHelpers::allocateObservably();
        REQUIRE(probe.getAllocationCount() > 0);
    }

    for (int16 n : {int16{36}, int16{38}, int16{41}, int16{45}})
        fix.events.addNoteOn(n, 1.0f);
    fix.processBlock();
    fix.events.clear();
    REQUIRE(fix.processor.receiversForTest().isRinging());

    {
        ::TestHelpers::ThreadScopedAllocationScope scope;
        for (int b = 0; b < 50; ++b)
            fix.processBlock();
        CHECK(scope.getAllocationCount() == 0);
    }

    // A kit load (the message thread parses; process() applies it, re-tunes
    // every receiver and flushes the coupling state).
    MemoryStream stream;
    REQUIRE(fix.processor.getState(&stream) == kResultOk);
    int64 size = 0;
    stream.seek(0, IBStream::kIBSeekEnd, &size);
    stream.seek(0, IBStream::kIBSeekSet, nullptr);
    std::vector<char> bytes(static_cast<std::size_t>(size));
    int32 read = 0;
    stream.read(bytes.data(), static_cast<int32>(size), &read);
    auto msg = Membrum::TestHelpers::presetLoadMessage(bytes, Membrum::kKitPresetKind);
    REQUIRE(fix.processor.notify(msg) == kResultOk);
    fix.events.addNoteOn(36, 1.0f);
    {
        ::TestHelpers::ThreadScopedAllocationScope scope;
        for (int b = 0; b < 20; ++b)
        {
            fix.processBlock();
            fix.events.clear();
        }
        CHECK(scope.getAllocationCount() == 0);
    }
}

// Block-rate T5.35 (BR-086): the wire noise is white noise in a band fixed in
// Hz, so without a rate factor its power falls as 1 / fs (about 2 dB down at
// 88.2 kHz, 4 to 6 dB at 192 kHz). The bank is driven directly, with the same
// drive at every rate; the wire component is the Snare receiver's output
// minus the same receiver configured as a Tom (same modes, no wires). Bar:
// within 0.5 dB of Membrum's 48 kHz level reference (ruling R12) at every rate.
TEST_CASE("Snare-wire buzz keeps its level at every sample rate",
          "[coupling][receiver][block-rate]")
{
    constexpr int kSrcPad   = 0;
    constexpr int kSnarePad = 2;
    constexpr int kBlock    = 512;
    std::array<Membrum::PadConfig, Membrum::kNumPads> pads{};
    Membrum::DefaultKit::apply(pads);
    const Membrum::PadConfig snareCfg = Membrum::applyMacroOffsets(pads[kSnarePad]);

    float gain[Membrum::kNumPads][Membrum::kNumPads]{};
    gain[kSrcPad][kSnarePad] = 1.0f;

    // Pad kSnarePad's left output for a 0.3 s sine burst at its first mode.
    const auto render = [&](double fs, Membrum::PadCategory category) {
        Membrum::PadReceiverBank bank;
        bank.prepare(fs, kBlock);
        bank.setGlobalAmount(1.0f);
        bank.reset();  // the Global Coupling smoother at its target
        bank.configurePad(kSnarePad, snareCfg, category, 1.0f, 1.0f);
        const double f0 = bank.modeFrequency(kSnarePad, 0);
        REQUIRE(f0 > 0.0);
        const int burst = static_cast<int>(0.3 * fs);
        const int total = burst + static_cast<int>(0.1 * fs);
        std::vector<float> drive(static_cast<std::size_t>(total), 0.0f);
        for (int s = 0; s < burst; ++s)
            drive[static_cast<std::size_t>(s)] = static_cast<float>(
                0.01 * std::sin(2.0 * 3.14159265358979323846 * f0 * s / fs));
        const std::vector<float> zeros(static_cast<std::size_t>(kBlock), 0.0f);
        std::vector<float> outL(static_cast<std::size_t>(total), 0.0f);
        std::vector<float> outR(static_cast<std::size_t>(total), 0.0f);
        std::array<const float*, Membrum::kNumPads> src{};
        for (int pos = 0; pos < total; pos += kBlock)
        {
            const int n = std::min(kBlock, total - pos);
            src.fill(zeros.data());
            src[kSrcPad] = drive.data() + pos;
            bank.process(src.data(), 1u << kSrcPad, gain, outL.data() + pos,
                         outR.data() + pos, n);
        }
        return outL;
    };

    // RMS of the wire component over the burst after its first 50 ms.
    const auto wireRms = [&](double fs) {
        const std::vector<float> snare = render(fs, Membrum::PadCategory::Snare);
        const std::vector<float> tom   = render(fs, Membrum::PadCategory::Tom);
        const int from = static_cast<int>(0.05 * fs);
        const int to   = static_cast<int>(0.3 * fs);
        double sum = 0.0;
        for (int s = from; s < to; ++s)
        {
            const double d = static_cast<double>(snare[static_cast<std::size_t>(s)])
                           - static_cast<double>(tom[static_cast<std::size_t>(s)]);
            sum += d * d;
        }
        return std::sqrt(sum / static_cast<double>(to - from));
    };

    const double ref = wireRms(48000.0);
    INFO("48 kHz wire RMS " << ref);
    REQUIRE(ref > 1.0e-4);  // the wires sound

    for (const double fs : {44100.0, 88200.0, 96000.0, 176400.0, 192000.0})
    {
        const double rms = wireRms(fs);
        const double db = 20.0 * std::log10(std::max(rms, 1.0e-30) / ref);
        INFO("fs " << fs << ": wire RMS " << rms << ", " << db << " dB re 48 kHz");
        CHECK(std::abs(db) <= 0.5);
    }
}

// Block-rate T9.22 (RULE-1210-OPEN-MEMBRUM-WIRE-CLOCK): the wire noise is read
// at an absolute clock that only prepare() rewound, so a re-activated instance
// (Processor::setActive(true) -> receivers_.reset(), no prepare) played the
// wires from the middle of the noise stream. reset() must return the bank to
// the state of a freshly prepared one.
TEST_CASE("Receiver bank reset replays the snare wires as a fresh bank",
          "[coupling][receiver][block-rate]")
{
    constexpr int kSrcPad   = 0;
    constexpr int kSnarePad = 2;
    constexpr int kBlock    = 512;
    constexpr double fs     = 44100.0;
    std::array<Membrum::PadConfig, Membrum::kNumPads> pads{};
    Membrum::DefaultKit::apply(pads);
    const Membrum::PadConfig snareCfg = Membrum::applyMacroOffsets(pads[kSnarePad]);
    float gain[Membrum::kNumPads][Membrum::kNumPads]{};
    gain[kSrcPad][kSnarePad] = 1.0f;

    Membrum::PadReceiverBank bank;
    bank.prepare(fs, kBlock);
    bank.setGlobalAmount(1.0f);
    bank.reset();
    bank.configurePad(kSnarePad, snareCfg, Membrum::PadCategory::Snare, 1.0f, 1.0f);
    const double f0 = bank.modeFrequency(kSnarePad, 0);
    REQUIRE(f0 > 0.0);

    // A 0.5 s sine burst at the first mode (the wires sound), rendered in blocks.
    const int total = static_cast<int>(0.5 * fs);
    std::vector<float> drive(static_cast<std::size_t>(total), 0.0f);
    for (int s = 0; s < total; ++s)
        drive[static_cast<std::size_t>(s)] = static_cast<float>(
            0.01 * std::sin(2.0 * 3.14159265358979323846 * f0 * s / fs));
    const std::vector<float> zeros(static_cast<std::size_t>(kBlock), 0.0f);
    const auto render = [&]() {
        std::vector<float> outL(static_cast<std::size_t>(total), 0.0f);
        std::vector<float> outR(static_cast<std::size_t>(total), 0.0f);
        std::array<const float*, Membrum::kNumPads> src{};
        for (int pos = 0; pos < total; pos += kBlock)
        {
            const int n = std::min(kBlock, total - pos);
            src.fill(zeros.data());
            src[kSrcPad] = drive.data() + pos;
            bank.process(src.data(), 1u << kSrcPad, gain, outL.data() + pos,
                         outR.data() + pos, n);
        }
        return outL;
    };

    const std::vector<float> fresh = render();
    double energy = 0.0;
    for (const float v : fresh)
        energy += static_cast<double>(v) * static_cast<double>(v);
    REQUIRE(energy > 0.0);

    bank.reset();
    const std::vector<float> again = render();
    REQUIRE(again.size() == fresh.size());
    for (std::size_t i = 0; i < fresh.size(); ++i)
    {
        INFO("sample " << i);
        REQUIRE(again[i] == fresh[i]);
    }
}

// Block-rate T9.23 (RULE-1210-OPEN-MEMBRUM-COUPLING-WIRE-BAND, BR-086): the
// processor's coupling scenario (Global Coupling, Snare Buzz and Tom Resonance
// at 1; kicks and a tom drive the idle pads) lost 3.4 to 4.8 dB in its 2-3.6
// kHz bands at 88.2 to 192 kHz. The wire component is the render minus the
// same render with every Snare receiver re-configured as a Tom (same modes, no
// wires), as T5.35's bank test does, here through the real drive path, delay
// and limiter. Its 2-4 kHz power, averaged over 4 clock offsets (wire-noise
// realisations), holds Membrum's 48 kHz level reference (ruling R12) within
// 0.5 dB at 88.2, 96 and 192 kHz (before the fix: -1.12, -1.21, -1.58 dB).
TEST_CASE("Snare-wire band keeps its level at every sample rate in the processor's coupling path",
          "[coupling][receiver][block-rate]")
{
    constexpr int32 kBlock = 512;
    constexpr int kOffsets = 4;

    // The mid of the scenario; `wires` false re-configures every Snare
    // receiver as a Tom after the processor configured it.
    const auto render = [&](double fs, int offset, bool wires) {
        CouplingIntegrationFixture fix(kBlock, fs);
        applyParams(fix, couplingParams(1.0, 1.0, 1.0));
        auto& bank = fix.processor.receiversForTest();
        int snares = 0;
        for (int pad = 0; pad < Membrum::kNumPads; ++pad)
        {
            const Membrum::PadConfig cfg =
                Membrum::applyMacroOffsets(fix.processor.voicePoolForTest().padConfig(pad));
            if (!bank.isPadReceiving(pad)
                || Membrum::classifyPad(cfg) != Membrum::PadCategory::Snare)
                continue;
            ++snares;
            if (wires)
                continue;
            float panL = 1.0f;
            float panR = 1.0f;
            Membrum::VoicePool::equalPowerPanGains(std::clamp(cfg.pan, 0.0f, 1.0f), panL, panR);
            bank.configurePad(pad, cfg, Membrum::PadCategory::Tom, panL, panR);
        }
        REQUIRE(snares > 0);
        // The clock offset: silent blocks before the first hit.
        for (int b = 0; b < 3 * offset; ++b)
            fix.processBlock();
        struct Hit { double t; int16 note; float velocity; };
        constexpr std::array<Hit, 3> kHits{{{0.0, 36, 0.9f}, {0.4, 36, 1.0f}, {0.8, 41, 0.9f}}};
        const int blocks = static_cast<int>(std::ceil(1.2 * fs / kBlock));
        std::vector<float> mid;
        mid.reserve(static_cast<std::size_t>(blocks) * static_cast<std::size_t>(kBlock));
        for (int b = 0; b < blocks; ++b)
        {
            for (const Hit& h : kHits)
                if (static_cast<int>(std::lround(h.t * fs / kBlock)) == b)
                    fix.events.addNoteOn(h.note, h.velocity);
            fix.processBlock();
            fix.events.clear();
            for (int32 s = 0; s < kBlock; ++s)
                mid.push_back(0.5f * (fix.outL[static_cast<std::size_t>(s)]
                                      + fix.outR[static_cast<std::size_t>(s)]));
        }
        return mid;
    };

    // Wire-component power in the 2-4 kHz octave, mean over the offsets.
    const auto wireBandDb = [&](double fs) {
        double sum = 0.0;
        for (int k = 0; k < kOffsets; ++k)
        {
            const std::vector<float> on  = render(fs, k, true);
            const std::vector<float> off = render(fs, k, false);
            auto band = Krate::DSP::TestUtils::makeOctaveBand(fs, 2000.0 * std::sqrt(2.0));
            double e = 0.0;
            for (std::size_t i = 0; i < on.size(); ++i)
            {
                const double y = band.process(on[i] - off[i]);
                e += y * y;
            }
            sum += e / fs;  // energy per second of signal
        }
        return dB(sum / kOffsets);
    };

    const double ref = wireBandDb(48000.0);
    INFO("48 kHz wire 2-4 kHz energy " << ref << " dB");
    REQUIRE(ref > -120.0);  // the wires sound
    for (const double fs : {88200.0, 96000.0, 192000.0})
    {
        const double db = wireBandDb(fs) - ref;
        INFO("fs " << fs << ": " << db << " dB re 48 kHz");
        CHECK(std::abs(db) <= 0.5);
    }
}

}} // namespace KRATE_UNITY_ID
