// ==============================================================================
// Membrum on the shared HostBlockSlicer (block-rate fix plan T3.12, step 1)
// ==============================================================================
// What the slicer wiring changes for a call that is not well-formed or longer
// than the coupling cap; every well-formed call renders exactly as before (the
// rest of membrum_tests and the block-rate baseline prove that):
//   - a main bus without channel buffers is guarded (BR-134, resolveMainOut);
//     its events and parameters still apply (the slicer's zero-length rule);
//   - an event list out of offset order is sorted (BR-037, BlockEventCursor),
//     never clamped to the current position;
//   - the coupling receivers run in pieces of kVoicePoolMaxBlock, a constant,
//     so a host block above it keeps its coupling input (BR-135).
// ==============================================================================

#include "membrum_processor_rig.h"

#include "plugin_ids.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Membrum;
using namespace Membrum::TestRig;
using Steinberg::Vst::ParamID;

namespace {

constexpr double kRate = 44100.0;

struct Stereo
{
    std::vector<float> L, R;
};

/// One process() call of n samples on the rig's main bus (n <= rig.blockSize); appends the output to `out`.
void runCall(ProcessorRig& rig, int n, Stereo& out)
{
    std::fill(rig.mainBuf.begin(), rig.mainBuf.end(), 0.0f);
    rig.buses.clear(n);
    rig.data.numSamples = n;
    REQUIRE(rig.proc->process(rig.data) == Steinberg::kResultOk);
    out.L.insert(out.L.end(), rig.mainL(), rig.mainL() + n);
    out.R.insert(out.R.end(), rig.mainR(), rig.mainR() + n);
    rig.events.clear();
    rig.params.clear();
}

double peakOf(const Stereo& s, std::size_t from = 0, std::size_t to = static_cast<std::size_t>(-1))
{
    double p = 0.0;
    to = std::min(to, s.L.size());
    for (std::size_t i = from; i < to; ++i)
        p = std::max({p, std::abs(static_cast<double>(s.L[i])), std::abs(static_cast<double>(s.R[i]))});
    return p;
}

double maxDiff(const Stereo& a, const Stereo& b, std::size_t from = 0, std::size_t to = static_cast<std::size_t>(-1))
{
    REQUIRE(a.L.size() == b.L.size());
    double d = 0.0;
    to = std::min(to, a.L.size());
    for (std::size_t i = from; i < to; ++i)
    {
        d = std::max(d, std::abs(static_cast<double>(a.L[i]) - static_cast<double>(b.L[i])));
        d = std::max(d, std::abs(static_cast<double>(a.R[i]) - static_cast<double>(b.R[i])));
    }
    return d;
}

bool allFinite(const Stereo& s)
{
    for (std::size_t i = 0; i < s.L.size(); ++i)
        if (!Krate::DSP::detail::isFinite(s.L[i]) || !Krate::DSP::detail::isFinite(s.R[i]))
            return false;
    return true;
}

} // namespace

// BR-134: a main bus whose channel buffers are absent (an inactive bus) is not written; the call's note and
// parameter change still apply. The slicer treats the call as zero-length for the timeline (block_slicer.h): the
// events and the parameters are applied at once, exactly as if they had arrived at offset 0 of the next call. So
// the valid call after it renders what a valid call carrying the same note and parameter at offset 0 renders.
TEST_CASE("Membrum_NullMainBusIsGuarded", "[membrum][block-rate][contract]")
{
    constexpr int kBlock = 512;
    constexpr int kTailCalls = 8;
    const double gainNorm = 0.8;  // Master Gain: +4.8 dB instead of the default -6 dB

    // The call under test: the main bus has two channels and no channel buffers.
    ProcessorRig a(kRate, kBlock);
    a.events.addNoteOn(36, 1.0f, 10);
    a.params.addChange(kMasterGainId, gainNorm);
    Steinberg::Vst::AudioBusBuffers& mainBus = a.buses.main();
    Steinberg::Vst::Sample32** const validChannels = mainBus.channelBuffers32;
    mainBus.numChannels = 2;
    mainBus.channelBuffers32 = nullptr;
    a.data.numSamples = kBlock;
    REQUIRE(a.proc->process(a.data) == Steinberg::kResultOk);
    a.events.clear();
    a.params.clear();
    mainBus.channelBuffers32 = validChannels;
    Stereo outA;
    for (int c = 0; c < kTailCalls; ++c)
        runCall(a, kBlock, outA);

    // Reference: the same note and parameter at offset 0 of a valid call.
    ProcessorRig b(kRate, kBlock);
    b.events.addNoteOn(36, 1.0f, 0);
    b.params.addChange(kMasterGainId, gainNorm);
    Stereo outB;
    for (int c = 0; c < kTailCalls; ++c)
        runCall(b, kBlock, outB);

    // Without the parameter the level differs: the comparison sees whether it was applied.
    ProcessorRig noParam(kRate, kBlock);
    noParam.events.addNoteOn(36, 1.0f, 0);
    Stereo outNoParam;
    for (int c = 0; c < kTailCalls; ++c)
        runCall(noParam, kBlock, outNoParam);

    REQUIRE(allFinite(outA));
    const double peak = peakOf(outB);
    INFO("peak " << peak << ", max |A - B| " << maxDiff(outA, outB) << ", max |noParam - B| "
                 << maxDiff(outNoParam, outB));
    REQUIRE(peak > 1e-3);  // the kick sounds
    REQUIRE(maxDiff(outNoParam, outB) > 1e-2 * peak);  // the parameter is audible
    REQUIRE(maxDiff(outA, outB) <= 1e-4 * peak);
}

// BR-037: an event list out of offset order is sorted by offset (stable at equal offsets), never clamped forward.
TEST_CASE("Membrum_UnsortedEventListIsSorted", "[membrum][block-rate][events]")
{
    constexpr int kBlock = 512;
    constexpr int kCalls = 8;

    ProcessorRig unsorted(kRate, kBlock);
    unsorted.events.addNoteOn(38, 0.9f, 300);
    unsorted.events.addNoteOn(36, 1.0f, 100);
    Stereo outU;
    for (int c = 0; c < kCalls; ++c)
        runCall(unsorted, kBlock, outU);

    ProcessorRig sorted(kRate, kBlock);
    sorted.events.addNoteOn(36, 1.0f, 100);
    sorted.events.addNoteOn(38, 0.9f, 300);
    Stereo outS;
    for (int c = 0; c < kCalls; ++c)
        runCall(sorted, kBlock, outS);

    const double peak = peakOf(outS);
    INFO("peak " << peak << ", max |unsorted - sorted| " << maxDiff(outU, outS) << ", peak of samples 100-299 "
                 << peakOf(outU, 100, 300));
    REQUIRE(peak > 1e-3);
    REQUIRE(peakOf(outU, 100, 300) > 1e-3);  // the kick starts at 100, not at 300
    REQUIRE(maxDiff(outU, outS) <= 1e-4 * peak);
}

// BR-135: the coupling block is the constant kVoicePoolMaxBlock (8192), never the host's declared maximum; a host
// block above it is processed in pieces, so the receivers keep their input over the whole block.
TEST_CASE("Membrum_CouplingCoversHostBlocksAboveTheCap", "[membrum][block-rate][coupling]")
{
    constexpr int kMax = 2 * kVoicePoolMaxBlock;  // 16384
    // The first factory kit whose Global Coupling and Snare Buzz are both on.
    FactoryKit kit;
    for (int i = 0; i < static_cast<int>(kFactoryKits.size()) && !(kit.ok && kit.snap.globalCoupling > 0.0
                                                                   && kit.snap.snareBuzz > 0.0); ++i)
        kit = loadFactoryKit(i);
    REQUIRE(kit.ok);
    INFO(kit.name << ": Global Coupling " << kit.snap.globalCoupling << ", Snare Buzz " << kit.snap.snareBuzz);
    REQUIRE(kit.snap.globalCoupling > 0.0);
    REQUIRE(kit.snap.snareBuzz > 0.0);

    // coupling: 1 = the kit's Global Coupling, 0 = Global Coupling sent to 0 with the kick.
    // calls: the kick at offset 0 of one 16384-sample call, or of the first of two 8192-sample calls.
    const auto renderKick = [&kit](bool coupling, bool oneCall) {
        ProcessorRig rig(kRate, kMax);
        loadKitInto(rig, kit);
        rig.events.addNoteOn(36, 1.0f, 0);
        if (!coupling)
            rig.params.addChange(kGlobalCouplingId, 0.0);
        Stereo out;
        if (oneCall)
        {
            runCall(rig, kMax, out);
        }
        else
        {
            runCall(rig, kVoicePoolMaxBlock, out);
            runCall(rig, kVoicePoolMaxBlock, out);
        }
        return out;
    };

    const Stereo one = renderKick(true, true);
    const Stereo two = renderKick(true, false);
    const Stereo dryOne = renderKick(false, true);
    const Stereo dryTwo = renderKick(false, false);
    REQUIRE(allFinite(one));

    // The coupling return: the render minus the same render with Global Coupling at 0.
    const auto returnOf = [](const Stereo& wet, const Stereo& dry) {
        Stereo r;
        r.L.resize(wet.L.size());
        r.R.resize(wet.R.size());
        for (std::size_t i = 0; i < wet.L.size(); ++i)
        {
            r.L[i] = wet.L[i] - dry.L[i];
            r.R[i] = wet.R[i] - dry.R[i];
        }
        return r;
    };
    const Stereo returnOne = returnOf(one, dryOne);
    const Stereo returnTwo = returnOf(two, dryTwo);

    constexpr auto kCap = static_cast<std::size_t>(kVoicePoolMaxBlock);
    constexpr auto kEnd = static_cast<std::size_t>(kMax);
    const double peak = peakOf(two);
    const double returnPeak = peakOf(returnTwo);
    const double returnSecondHalf = peakOf(returnOne, kCap, kEnd);
    const double secondHalfDiff = maxDiff(one, two, kCap, kEnd);
    INFO("peak " << peak << ", coupling return peak " << returnPeak << ", in samples 8192-16383 "
                 << returnSecondHalf << ", max |one call - two calls| " << maxDiff(one, two)
                 << ", in samples 8192-16383 " << secondHalfDiff);
    REQUIRE(peak > 1e-3);
    REQUIRE(returnSecondHalf > 1e-6);
    REQUIRE(maxDiff(one, two) <= 1e-4 * peak);
    // At the coupling return's own scale too: the second half carries the same coupling as the two-call render.
    REQUIRE(secondHalfDiff <= 1e-4 * returnPeak);
}

}} // namespace KRATE_UNITY_ID
