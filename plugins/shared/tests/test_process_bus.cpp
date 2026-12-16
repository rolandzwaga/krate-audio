// ==============================================================================
// Krate::Plugins process bus view - unit tests (block-rate audit T2.5, design 2.6)
// ==============================================================================
// Tests for: plugins/shared/src/processor/process_bus.h, the main-output guard
// (BR-134: an inactive main bus has null channel pointers), the silent-input
// fallback and the output silence flags (BR-137), and tailSamplesFromSeconds at
// the six rates.
//
// ProcessData / AudioBusBuffers are built by hand from stack arrays. NaN samples
// and NaN seconds are made from bit patterns through a volatile sink, never from
// numeric_limits (macOS builds with -ffast-math).
//
// ALLOCATION READING FORM: the count is read from the LIVE detector singleton
// INSIDE the scope and REQUIREd after it closes. This TU must NOT include
// <allocation_operator_overrides.h>; test_allocation_detector.cpp owns them.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "processor/process_bus.h"

#include <allocation_detector.h>

#include "pluginterfaces/vst/ivstaudioprocessor.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iomanip>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Krate::Plugins::resolveInputOrSilence;
using Krate::Plugins::resolveMainOut;
using Krate::Plugins::StereoOut;
using Krate::Plugins::tailSamplesFromMilliseconds;
using Krate::Plugins::tailSamplesFromSeconds;
using Krate::Plugins::writeSilenceFlags;
using Steinberg::Vst::AudioBusBuffers;
using Steinberg::Vst::kInfiniteTail;
using Steinberg::Vst::ProcessData;

namespace {

constexpr std::size_t kN = 64;

float floatFromBits(std::uint32_t bits) noexcept
{
    volatile std::uint32_t sink = bits;
    const std::uint32_t read = sink;  // the volatile load defeats constant folding
    float f = 0.0f;
    std::memcpy(&f, &read, sizeof(f));
    return f;
}

double doubleFromBits(std::uint64_t bits) noexcept
{
    volatile std::uint64_t sink = bits;
    const std::uint64_t read = sink;
    double d = 0.0;
    std::memcpy(&d, &read, sizeof(d));
    return d;
}

/// A stereo output bus over two stack buffers, and a ProcessData that points at it.
struct OutFixture {
    std::array<float, kN> left{};
    std::array<float, kN> right{};
    std::array<float*, 2> channels{left.data(), right.data()};
    AudioBusBuffers bus{};
    ProcessData data{};

    OutFixture()
    {
        bus.numChannels = 2;
        bus.channelBuffers32 = channels.data();
        data.numSamples = static_cast<Steinberg::int32>(kN);
        data.numOutputs = 1;
        data.outputs = &bus;
    }
};

void requireInvalid(const StereoOut& o)
{
    CHECK_FALSE(o.valid);
    CHECK(o.left == nullptr);
    CHECK(o.right == nullptr);
}

} // namespace

TEST_CASE("ProcessBus_ResolveMainOutGuards", "[shared][process-bus]")
{
    SECTION("a full stereo bus is valid and returns its pointers") {
        OutFixture f;
        const StereoOut o = resolveMainOut(f.data);
        CHECK(o.valid);
        CHECK(o.left == f.left.data());
        CHECK(o.right == f.right.data());
    }
    SECTION("numSamples 0 with a valid bus is still valid") {
        OutFixture f;
        f.data.numSamples = 0;
        const StereoOut o = resolveMainOut(f.data);
        CHECK(o.valid);
        CHECK(o.left == f.left.data());
        CHECK(o.right == f.right.data());
    }
    SECTION("numOutputs 0") {
        OutFixture f;
        f.data.numOutputs = 0;
        requireInvalid(resolveMainOut(f.data));
    }
    SECTION("outputs == nullptr") {
        OutFixture f;
        f.data.outputs = nullptr;
        requireInvalid(resolveMainOut(f.data));
    }
    SECTION("channelBuffers32 == nullptr") {
        OutFixture f;
        f.bus.channelBuffers32 = nullptr;
        requireInvalid(resolveMainOut(f.data));
    }
    SECTION("numChannels 1") {
        OutFixture f;
        f.bus.numChannels = 1;
        requireInvalid(resolveMainOut(f.data));
    }
    SECTION("left null") {
        OutFixture f;
        f.channels[0] = nullptr;
        requireInvalid(resolveMainOut(f.data));
    }
    SECTION("right null") {
        OutFixture f;
        f.channels[1] = nullptr;
        requireInvalid(resolveMainOut(f.data));
    }
    SECTION("it never writes the bus") {
        OutFixture f;
        f.left.fill(0.25f);
        f.right.fill(-0.5f);
        f.bus.silenceFlags = 0xA5u;
        (void)resolveMainOut(f.data);
        CHECK(f.bus.silenceFlags == 0xA5u);
        for (std::size_t i = 0; i < kN; ++i) {
            CHECK(f.left[i] == 0.25f);
            CHECK(f.right[i] == -0.5f);
        }
    }
}

TEST_CASE("ProcessBus_InactiveMainBusIsInvalid", "[shared][process-bus]")
{
    // BR-134's host shape: the main bus is deactivated, so the host passes two null sample pointers
    // (ivstaudioprocessor.h: "if an audio bus is currently inactive, the actual sample buffer addresses
    // are safe to be null").
    std::array<float*, 2> nulls{nullptr, nullptr};
    AudioBusBuffers bus{};
    bus.numChannels = 2;
    bus.channelBuffers32 = nulls.data();
    ProcessData data{};
    data.numSamples = 512;
    data.numOutputs = 1;
    data.outputs = &bus;

    requireInvalid(resolveMainOut(data));
}

TEST_CASE("ProcessBus_MissingInputResolvesToSilence", "[shared][process-bus]")
{
    std::array<float, kN> silence{};
    std::array<float, kN> inL{};
    std::array<float, kN> inR{};
    std::array<float*, 2> channels{inL.data(), inR.data()};
    AudioBusBuffers bus{};
    bus.numChannels = 2;
    bus.channelBuffers32 = channels.data();
    ProcessData data{};
    data.numSamples = static_cast<Steinberg::int32>(kN);
    data.numInputs = 1;
    data.inputs = &bus;

    SECTION("a valid input returns its pointer") {
        CHECK(resolveInputOrSilence(data, 0, 0, silence.data()) == inL.data());
        CHECK(resolveInputOrSilence(data, 0, 1, silence.data()) == inR.data());
    }
    SECTION("numInputs 0") {
        data.numInputs = 0;
        CHECK(resolveInputOrSilence(data, 0, 0, silence.data()) == silence.data());
        CHECK(resolveInputOrSilence(data, 0, 1, silence.data()) == silence.data());
    }
    SECTION("a bus index past numInputs") {
        CHECK(resolveInputOrSilence(data, 1, 0, silence.data()) == silence.data());
    }
    SECTION("inputs == nullptr") {
        data.inputs = nullptr;
        CHECK(resolveInputOrSilence(data, 0, 0, silence.data()) == silence.data());
    }
    SECTION("channelBuffers32 == nullptr") {
        bus.channelBuffers32 = nullptr;
        CHECK(resolveInputOrSilence(data, 0, 0, silence.data()) == silence.data());
    }
    SECTION("a null channel pointer (BR-137: the input bus is inactive)") {
        channels[0] = nullptr;
        channels[1] = nullptr;
        CHECK(resolveInputOrSilence(data, 0, 0, silence.data()) == silence.data());
        CHECK(resolveInputOrSilence(data, 0, 1, silence.data()) == silence.data());
    }
    SECTION("a channel index past numChannels") {
        bus.numChannels = 1;
        CHECK(resolveInputOrSilence(data, 0, 0, silence.data()) == inL.data());
        CHECK(resolveInputOrSilence(data, 0, 1, silence.data()) == silence.data());
    }
    SECTION("a negative bus or channel index") {
        CHECK(resolveInputOrSilence(data, -1, 0, silence.data()) == silence.data());
        CHECK(resolveInputOrSilence(data, 0, -1, silence.data()) == silence.data());
    }
    SECTION("the silence scratch is never written") {
        silence.fill(0.0f);
        data.numInputs = 0;
        (void)resolveInputOrSilence(data, 0, 0, silence.data());
        for (const float s : silence) CHECK(s == 0.0f);
    }
}

TEST_CASE("ProcessBus_SilenceFlagsReplaceHostBits", "[shared][process-bus]")
{
    constexpr Steinberg::uint64 kHostBits = 0xFFFFFFFFFFFFFFFFULL;
    std::array<float, kN> zero{};
    std::array<float, kN> sound{};
    sound[kN - 1] = 1.0e-6f;  // one non-zero sample, at the end
    AudioBusBuffers bus{};

    SECTION("zero left, non-zero right -> exactly 1") {
        bus.silenceFlags = kHostBits;
        writeSilenceFlags(bus, zero.data(), sound.data(), kN);
        CHECK(bus.silenceFlags == 1u);
    }
    SECTION("non-zero left, zero right -> exactly 2") {
        bus.silenceFlags = kHostBits;
        writeSilenceFlags(bus, sound.data(), zero.data(), kN);
        CHECK(bus.silenceFlags == 2u);
    }
    SECTION("both zero -> 3") {
        bus.silenceFlags = kHostBits;
        writeSilenceFlags(bus, zero.data(), zero.data(), kN);
        CHECK(bus.silenceFlags == 3u);
    }
    SECTION("both sounding -> 0") {
        bus.silenceFlags = kHostBits;
        writeSilenceFlags(bus, sound.data(), sound.data(), kN);
        CHECK(bus.silenceFlags == 0u);
    }
    SECTION("negative zero counts as zero") {
        std::array<float, kN> negZero{};
        negZero.fill(floatFromBits(0x80000000u));
        bus.silenceFlags = kHostBits;
        writeSilenceFlags(bus, negZero.data(), zero.data(), kN);
        CHECK(bus.silenceFlags == 3u);
    }
    SECTION("a NaN sample clears its bit") {
        std::array<float, kN> nanLeft{};
        nanLeft[kN / 2] = floatFromBits(0x7FC00000u);
        std::array<float, kN> nanRight{};
        nanRight[0] = floatFromBits(0xFFC00001u);
        bus.silenceFlags = kHostBits;
        writeSilenceFlags(bus, nanLeft.data(), zero.data(), kN);
        CHECK(bus.silenceFlags == 2u);
        bus.silenceFlags = kHostBits;
        writeSilenceFlags(bus, zero.data(), nanRight.data(), kN);
        CHECK(bus.silenceFlags == 1u);
    }
    SECTION("a null pointer sets its bit") {
        bus.silenceFlags = kHostBits;
        writeSilenceFlags(bus, nullptr, sound.data(), kN);
        CHECK(bus.silenceFlags == 1u);
        bus.silenceFlags = kHostBits;
        writeSilenceFlags(bus, sound.data(), nullptr, kN);
        CHECK(bus.silenceFlags == 2u);
        bus.silenceFlags = kHostBits;
        writeSilenceFlags(bus, nullptr, nullptr, kN);
        CHECK(bus.silenceFlags == 3u);
    }
    SECTION("only the first n samples count") {
        bus.silenceFlags = kHostBits;
        writeSilenceFlags(bus, sound.data(), sound.data(), kN - 1);  // the non-zero sample is sample kN - 1
        CHECK(bus.silenceFlags == 3u);
    }
}

TEST_CASE("ProcessBus_TailSamplesAtSixRates", "[shared][process-bus]")
{
    constexpr std::array<std::uint64_t, 6> kRatesHz{44100, 48000, 88200, 96000, 176400, 192000};
    struct Len {
        double seconds;
        std::uint64_t ms;
    };
    constexpr std::array<Len, 4> kLens{{{.seconds = 0.1, .ms = 100},
                                        {.seconds = 1.5, .ms = 1500},
                                        {.seconds = 2.0, .ms = 2000},
                                        {.seconds = 4.321, .ms = 4321}}};

    for (const std::uint64_t hz : kRatesHz) {
        for (const Len& len : kLens) {
            // ceil(ms x Hz / 1000) in integer arithmetic: the exact decimal product, rounded up.
            const std::uint64_t expected = (len.ms * hz + 999u) / 1000u;
            INFO("rate " << hz << " Hz, " << len.seconds << " s");
            CHECK(tailSamplesFromSeconds(len.seconds, static_cast<double>(hz), false) == expected);
        }
    }
    // The two spot values the contract names: 0.1 s at 44.1 kHz is 4410, not 4411.
    CHECK(tailSamplesFromSeconds(0.1, 44100.0, false) == 4410u);
    CHECK(tailSamplesFromSeconds(4.321, 44100.0, false) == 190557u);

    // Infinite, whatever the other arguments.
    CHECK(tailSamplesFromSeconds(1.0, 44100.0, true) == kInfiniteTail);
    CHECK(tailSamplesFromSeconds(0.0, 0.0, true) == kInfiniteTail);

    // Nothing to report: NaN, Inf, negative and zero seconds; a non-positive or NaN rate.
    const double nan = doubleFromBits(0x7FF8000000000000ULL);
    const double inf = doubleFromBits(0x7FF0000000000000ULL);
    CHECK(tailSamplesFromSeconds(nan, 44100.0, false) == 0u);
    CHECK(tailSamplesFromSeconds(inf, 44100.0, false) == 0u);
    CHECK(tailSamplesFromSeconds(-1.0, 44100.0, false) == 0u);
    CHECK(tailSamplesFromSeconds(0.0, 44100.0, false) == 0u);
    CHECK(tailSamplesFromSeconds(1.0, 0.0, false) == 0u);
    CHECK(tailSamplesFromSeconds(1.0, -48000.0, false) == 0u);
    CHECK(tailSamplesFromSeconds(1.0, nan, false) == 0u);

    // A finite tail never reads as infinite.
    CHECK(tailSamplesFromSeconds(1.0e12, 44100.0, false) == kInfiniteTail - 1u);
    CHECK(tailSamplesFromSeconds(1.0e300, 192000.0, false) == kInfiniteTail - 1u);

    // No allocation in any of the four helpers.
    std::size_t allocations = 0;
    {
        std::array<float, kN> l{};
        std::array<float, kN> r{};
        std::array<float*, 2> ch{l.data(), r.data()};
        AudioBusBuffers bus{};
        bus.numChannels = 2;
        bus.channelBuffers32 = ch.data();
        ProcessData data{};
        data.numSamples = static_cast<Steinberg::int32>(kN);
        data.numOutputs = 1;
        data.outputs = &bus;
        data.numInputs = 1;
        data.inputs = &bus;
        TestHelpers::AllocationScope scope;
        const StereoOut o = resolveMainOut(data);
        const float* in = resolveInputOrSilence(data, 0, 0, l.data());
        writeSilenceFlags(bus, o.left, in, kN);
        const Steinberg::uint32 tail = tailSamplesFromSeconds(2.0, 96000.0, false);
        allocations = scope.getAllocationCount();
        CHECK(tail == 192000u);
    }
    CHECK(allocations == 0);

    // Non-vacuity: the detector counts in this binary.
    std::size_t probe = 0;
    {
        TestHelpers::AllocationScope scope;
        TestHelpers::allocateObservably();
        probe = scope.getAllocationCount();
    }
    CHECK(probe > 0);
}

namespace {

/// ceil((f + offsetMs) x hz / 1000) in 64-bit integers, from the exact binary value of the float32 f (f = mant x
/// 2^e). Returns UINT64_MAX (never a uint32 tail) for an f that is not a positive normal float or is out of range.
std::uint64_t exactCeilMsTimesRate(float f, std::uint64_t offsetMs, std::uint64_t hz) noexcept
{
    const auto bits = std::bit_cast<std::uint32_t>(f);
    const std::uint32_t biased = (bits >> 23) & 0xFFu;
    if ((bits >> 31) != 0u || biased == 0u || biased == 0xFFu) return UINT64_MAX;
    const std::uint64_t mant = (bits & 0x7FFFFFu) | 0x800000u;
    const int e = static_cast<int>(biased) - 127 - 23;
    if (e >= 0 || e < -30) return UINT64_MAX;  // [0.1, 10000] ms has -27 <= e <= -10
    const int k = -e;
    const std::uint64_t num = (mant + (offsetMs << k)) * hz;  // < 2^60 for offsetMs <= 1250, hz <= 192000
    const std::uint64_t den = std::uint64_t{1000} << k;
    return (num + den - 1u) / den;
}

} // namespace

TEST_CASE("ProcessBus_TailFromMillisecondsIsTheExactCeiling", "[shared][process-bus][tail]")
{
    constexpr std::array<std::uint64_t, 6> kRatesHz{44100, 48000, 88200, 96000, 176400, 192000};

    // The T3.1 counterexamples: Profundum's tail, release + 1250 ms, where the seconds form's snap rounds down a
    // true tail that sits just above an integer.
    CHECK(tailSamplesFromMilliseconds(476.4399108886719 + 1250.0, 44100.0, false) == 76137u);
    CHECK(tailSamplesFromMilliseconds(1562.6417236328125 + 1250.0, 88200.0, false) == 248076u);
    CHECK(tailSamplesFromMilliseconds(0.18229177594184875 + 1250.0, 192000.0, false) == 240036u);

    // Exact integers stay exact: no sample added by an inexact division.
    CHECK(tailSamplesFromMilliseconds(100.0, 44100.0, false) == 4410u);
    CHECK(tailSamplesFromMilliseconds(1250.0, 48000.0, false) == 60000u);
    for (const std::uint64_t hz : kRatesHz) {
        for (const std::uint64_t ms : {std::uint64_t{1}, std::uint64_t{100}, std::uint64_t{1250},
                                       std::uint64_t{4321}, std::uint64_t{11250}}) {
            INFO("rate " << hz << " Hz, " << ms << " ms");
            CHECK(tailSamplesFromMilliseconds(static_cast<double>(ms), static_cast<double>(hz), false) ==
                  (ms * hz + 999u) / 1000u);
        }
    }
    // Just below the clamp: 97391000 ms at 44.1 kHz is 4294943100 samples.
    CHECK(tailSamplesFromMilliseconds(97391000.0, 44100.0, false) == 4294943100u);

    // 20,000 deterministic float32 lengths in [0.1, 10000] ms at the six rates, alone and with Profundum's 1250 ms
    // offset, each against the integer-exact ceiling.
    std::uint32_t state = 0x2545F491u;
    std::size_t checked = 0;
    std::size_t mismatches = 0;
    double firstMs = 0.0;
    std::uint64_t firstHz = 0;
    std::uint64_t firstGot = 0;
    std::uint64_t firstWant = 0;
    for (int i = 0; i < 20000; ++i) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        const float u = static_cast<float>(state >> 8) * 0x1.0p-24f;
        const float f = std::clamp(0.1f + u * 9999.9f, 0.1f, 10000.0f);
        for (const std::uint64_t hz : kRatesHz) {
            for (const std::uint64_t offsetMs : {std::uint64_t{0}, std::uint64_t{1250}}) {
                const double ms = static_cast<double>(f) + static_cast<double>(offsetMs);
                const std::uint64_t want = exactCeilMsTimesRate(f, offsetMs, hz);
                const std::uint64_t got = tailSamplesFromMilliseconds(ms, static_cast<double>(hz), false);
                ++checked;
                if (got != want) {
                    if (mismatches == 0) {
                        firstMs = ms;
                        firstHz = hz;
                        firstGot = got;
                        firstWant = want;
                    }
                    ++mismatches;
                }
            }
        }
    }
    INFO("first mismatch: " << std::setprecision(17) << firstMs << " ms at " << firstHz << " Hz: got " << firstGot
                            << ", exact " << firstWant);
    CHECK(checked == 240000u);
    CHECK(mismatches == 0u);

    // Infinite, whatever the other arguments.
    CHECK(tailSamplesFromMilliseconds(1000.0, 44100.0, true) == kInfiniteTail);
    CHECK(tailSamplesFromMilliseconds(0.0, 0.0, true) == kInfiniteTail);

    // Nothing to report: NaN, +Inf, -Inf, negative and zero milliseconds; a non-positive or non-finite rate.
    const double nan = doubleFromBits(0x7FF8000000000000ULL);
    const double inf = doubleFromBits(0x7FF0000000000000ULL);
    const double negInf = doubleFromBits(0xFFF0000000000000ULL);
    CHECK(tailSamplesFromMilliseconds(nan, 44100.0, false) == 0u);
    CHECK(tailSamplesFromMilliseconds(inf, 44100.0, false) == 0u);
    CHECK(tailSamplesFromMilliseconds(negInf, 44100.0, false) == 0u);
    CHECK(tailSamplesFromMilliseconds(-1.0, 44100.0, false) == 0u);
    CHECK(tailSamplesFromMilliseconds(0.0, 44100.0, false) == 0u);
    CHECK(tailSamplesFromMilliseconds(1000.0, 0.0, false) == 0u);
    CHECK(tailSamplesFromMilliseconds(1000.0, -48000.0, false) == 0u);
    CHECK(tailSamplesFromMilliseconds(1000.0, nan, false) == 0u);
    CHECK(tailSamplesFromMilliseconds(1000.0, inf, false) == 0u);

    // A finite tail never reads as infinite.
    CHECK(tailSamplesFromMilliseconds(1.0e15, 44100.0, false) == kInfiniteTail - 1u);
    CHECK(tailSamplesFromMilliseconds(1.0e300, 192000.0, false) == kInfiniteTail - 1u);

    // No allocation.
    std::size_t allocations = 0;
    {
        TestHelpers::AllocationScope scope;
        const Steinberg::uint32 tail = tailSamplesFromMilliseconds(2000.0, 96000.0, false);
        allocations = scope.getAllocationCount();
        CHECK(tail == 192000u);
    }
    CHECK(allocations == 0);
}

TEST_CASE("ProcessBus_ResolveMainOutAnyWidthAcceptsMono", "[shared][process-bus]")
{
    // T3.37 (ruling on T3.30): a plugin with a mono render path (Innexus FR-013) resolves a 1-channel main out.
    using Krate::Plugins::MainOut;
    using Krate::Plugins::resolveMainOutAnyWidth;
    const auto requireNone = [](const MainOut& o) {
        CHECK_FALSE(o.valid);
        CHECK(o.left == nullptr);
        CHECK(o.right == nullptr);
        CHECK(o.channels == 0);
    };

    SECTION("a 1-channel bus is valid: left = channel 0, right null, channels 1") {
        OutFixture f;
        f.bus.numChannels = 1;
        const MainOut o = resolveMainOutAnyWidth(f.data);
        CHECK(o.valid);
        CHECK(o.left == f.left.data());
        CHECK(o.right == nullptr);
        CHECK(o.channels == 1);
        // The stereo guard still rejects it.
        requireInvalid(resolveMainOut(f.data));
    }
    SECTION("a 2-channel bus gives both pointers, channels 2") {
        OutFixture f;
        const MainOut o = resolveMainOutAnyWidth(f.data);
        CHECK(o.valid);
        CHECK(o.left == f.left.data());
        CHECK(o.right == f.right.data());
        CHECK(o.channels == 2);
    }
    SECTION("a 2-channel bus with right null is used as mono") {
        OutFixture f;
        f.channels[1] = nullptr;
        const MainOut o = resolveMainOutAnyWidth(f.data);
        CHECK(o.valid);
        CHECK(o.left == f.left.data());
        CHECK(o.right == nullptr);
        CHECK(o.channels == 1);
    }
    SECTION("a wider bus uses its first two channels") {
        std::array<float, kN> third{};
        OutFixture f;
        std::array<float*, 3> wide{f.left.data(), f.right.data(), third.data()};
        f.bus.numChannels = 3;
        f.bus.channelBuffers32 = wide.data();
        const MainOut o = resolveMainOutAnyWidth(f.data);
        CHECK(o.valid);
        CHECK(o.left == f.left.data());
        CHECK(o.right == f.right.data());
        CHECK(o.channels == 2);
    }
    SECTION("0 channels") {
        OutFixture f;
        f.bus.numChannels = 0;
        requireNone(resolveMainOutAnyWidth(f.data));
    }
    SECTION("channelBuffers32 == nullptr") {
        OutFixture f;
        f.bus.numChannels = 1;
        f.bus.channelBuffers32 = nullptr;
        requireNone(resolveMainOutAnyWidth(f.data));
    }
    SECTION("channel 0 null (an inactive bus)") {
        OutFixture f;
        f.bus.numChannels = 1;
        f.channels[0] = nullptr;
        requireNone(resolveMainOutAnyWidth(f.data));
        f.bus.numChannels = 2;
        f.channels[1] = nullptr;
        requireNone(resolveMainOutAnyWidth(f.data));
    }
    SECTION("numOutputs 0 and outputs == nullptr") {
        OutFixture f;
        f.data.numOutputs = 0;
        requireNone(resolveMainOutAnyWidth(f.data));
        OutFixture g;
        g.data.outputs = nullptr;
        requireNone(resolveMainOutAnyWidth(g.data));
    }
    SECTION("it never writes the bus") {
        OutFixture f;
        f.bus.numChannels = 1;
        f.left.fill(0.25f);
        f.bus.silenceFlags = 0xA5u;
        (void)resolveMainOutAnyWidth(f.data);
        CHECK(f.bus.silenceFlags == 0xA5u);
        for (std::size_t i = 0; i < kN; ++i) CHECK(f.left[i] == 0.25f);
    }
}

}} // namespace KRATE_UNITY_ID
