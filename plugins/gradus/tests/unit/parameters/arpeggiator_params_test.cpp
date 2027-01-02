// ==============================================================================
// Gradus Arpeggiator Parameter Round-Trip Tests (Wave 3 D3 guardrail)
// ==============================================================================
// Gradus and Ruinae SHARE arp param IDs 3000-3372 and independent copies of the
// arp save/load logic (plugins/{gradus,ruinae}/src/parameters/arpeggiator_params.h).
// Ruinae already has a save/load round-trip test; this adds the matching guardrail
// for Gradus so BOTH plugins lock in round-trip integrity over the shared range.
//
// This test MUST keep passing across any future unification of the shared arp-param
// core (the D3 CRTP extraction): its purpose is to prove that saveArpParams ->
// stream -> loadArpParams preserves every shared field byte-for-value, so a change
// to the shared serialization cannot silently break Gradus's state.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "controller/controller.h"
#include "parameters/arpeggiator_params.h"
#include "plugin_ids.h"

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/processors/arpeggiator_core.h>

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ustring.h"
#include "public.sdk/source/common/memorystream.h"

#include "test_helpers/arp_shared_prefix_golden.h"
#include "test_helpers/arp_shared_handle_golden.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Catch::Approx;
using namespace Steinberg;

// Fields shared with Ruinae over arp IDs 3000-3372. Setting them to non-default
// values and round-tripping guarantees the shared serialization is intact.
TEST_CASE("Gradus ArpParams_SaveLoad_RoundTrip (shared range)", "[arp][params][state]") {
    using namespace Gradus;

    ArpeggiatorParams original;
    original.operatingMode.store(kArpMIDI, std::memory_order_relaxed);
    original.mode.store(3, std::memory_order_relaxed);          // DownUp
    original.octaveRange.store(3, std::memory_order_relaxed);
    original.octaveMode.store(1, std::memory_order_relaxed);    // Interleaved
    original.tempoSync.store(false, std::memory_order_relaxed);
    original.noteValue.store(14, std::memory_order_relaxed);    // 1/4D
    original.freeRate.store(12.5f, std::memory_order_relaxed);
    original.gateLength.store(60.0f, std::memory_order_relaxed);
    original.swing.store(25.0f, std::memory_order_relaxed);
    original.latchMode.store(1, std::memory_order_relaxed);     // Hold
    original.retrigger.store(2, std::memory_order_relaxed);     // Beat

    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    {
        Steinberg::IBStreamer writeStream(stream, kLittleEndian);
        saveArpParams(original, writeStream);
    }

    ArpeggiatorParams loaded;
    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    {
        Steinberg::IBStreamer readStream(stream, kLittleEndian);
        bool ok = loadArpParams(loaded, readStream);
        REQUIRE(ok);
    }

    CHECK(loaded.operatingMode.load() == kArpMIDI);
    CHECK(loaded.mode.load() == 3);
    CHECK(loaded.octaveRange.load() == 3);
    CHECK(loaded.octaveMode.load() == 1);
    CHECK(loaded.tempoSync.load() == false);
    CHECK(loaded.noteValue.load() == 14);
    CHECK(loaded.freeRate.load() == Approx(12.5f).margin(0.001f));
    CHECK(loaded.gateLength.load() == Approx(60.0f).margin(0.001f));
    CHECK(loaded.swing.load() == Approx(25.0f).margin(0.001f));
    CHECK(loaded.latchMode.load() == 1);
    CHECK(loaded.retrigger.load() == 2);
}

// Empty / truncated stream must fail cleanly and leave params at defaults
// (matches Ruinae's backward-compatibility contract for the shared loader).
TEST_CASE("Gradus ArpParams_LoadArpParams_BackwardCompatibility", "[arp][params][state][compat]") {
    using namespace Gradus;

    SECTION("empty stream returns false, params remain at defaults") {
        ArpeggiatorParams params;
        const int defaultMode = params.mode.load();

        auto stream = Steinberg::owned(new Steinberg::MemoryStream());
        stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
        Steinberg::IBStreamer readStream(stream, kLittleEndian);
        bool ok = loadArpParams(params, readStream);

        CHECK_FALSE(ok);
        CHECK(params.mode.load() == defaultMode);
    }
}

// Cross-plugin byte-identity: the shared 200-byte save prefix must match Ruinae's
// (both go through Krate::Shared::saveArpParamsShared). Same golden constant is
// asserted in plugins/ruinae/.../arpeggiator_params_test.cpp.
TEST_CASE("Gradus arp shared-prefix save is byte-golden (D3)", "[arp][params][state][shared]") {
    using namespace Gradus;

    ArpeggiatorParams p;
    Krate::Test::setSharedArpFieldsDeterministic(p);

    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    {
        Steinberg::IBStreamer writeStream(stream, kLittleEndian);
        saveArpParams(p, writeStream);
    }
    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    std::vector<uint8_t> bytes(Krate::Test::kSharedArpPrefixBytes, 0);
    int32 numRead = 0;
    stream->read(bytes.data(), static_cast<int32>(bytes.size()), &numRead);
    REQUIRE(numRead == static_cast<int32>(Krate::Test::kSharedArpPrefixBytes));

    const uint32_t fnv = Krate::Test::fnv1a(bytes.data(), bytes.size());
    INFO("gradus shared-prefix FNV = 0x" << std::hex << fnv);
    CHECK(fnv == Krate::Test::kSharedArpPrefixGoldenFnv);
}

// Cross-plugin handler identity (R-098): every shared arp ID except the documented
// per-plugin exceptions (mode count, ratchet shuffle) denormalizes to the same
// atomics as in Ruinae. The same golden is asserted in Ruinae's
// arpeggiator_params_test.cpp.
TEST_CASE("Gradus shared arp IDs denormalize like Ruinae (R-098)", "[arp][params][shared]") {
    using namespace Gradus;

    const uint32_t fnv = Krate::Test::sharedArpHandleFingerprint<ArpeggiatorParams>(
        [](ArpeggiatorParams& p, uint32_t id, double v) { handleArpParamChange(p, id, v); },
        kArpBaseId, kArpInversionLaneSpeedId, {kArpModeId, kArpRatchetSwingId});
    INFO("gradus shared-handle FNV = 0x" << std::hex << fnv);
    CHECK(fnv == Krate::Test::kSharedArpHandleGoldenFnv);
}

// Block-rate audit BR-127: a Dice pulse {1.0 @ 10, 0.0 @ 20} inside one host block
// fires when the shared arp IDs are delivered through arpAutomationPolicy (Dice is
// Trigger: every point reaches the handler). The same check runs in Ruinae's
// arpeggiator_params_test.cpp.
TEST_CASE("Gradus arp Dice pulse inside one block fires through the shared policy (BR-127)",
          "[arp][params][shared]") {
    using namespace Gradus;
    const auto handle = [](ArpeggiatorParams& p, Steinberg::Vst::ParamID id, double v) {
        handleArpParamChange(p, id, v);
    };

    CHECK(Krate::Test::sharedArpDicePulseFires<ArpeggiatorParams>(
        handle,
        [](Steinberg::Vst::ParamID id) {
            return Krate::Shared::arpAutomationPolicy<ArpSharedScope>(id, kArpSharedConfig)
                .value_or(Krate::Plugins::AutomationPolicy::Continuous);
        },
        kArpDiceTriggerId));

    // Non-vacuity: a last-point reader (every ID Continuous, its held value delivered at once) loses the pulse.
    CHECK_FALSE(Krate::Test::sharedArpDicePulseFires<ArpeggiatorParams>(
        handle, [](Steinberg::Vst::ParamID) { return Krate::Plugins::AutomationPolicy::Continuous; },
        kArpDiceTriggerId));
}

// Block-rate audit design 2.7 / 5.1: the automation class of every shared arp ID
// follows Gradus's registered stepCount (Ratchet Swing is the 3-position Ratchet
// Shuffle here, so Discrete).
TEST_CASE("Gradus arp automation policy matches the registered step counts", "[arp][params][shared]") {
    using namespace Gradus;
    Steinberg::Vst::ParameterContainer container;
    registerArpParams(container);
    Krate::Test::checkArpPolicyMatchesRegistration<ArpSharedScope, ArpeggiatorParams>(kArpSharedConfig,
                                                                                     container);
    CHECK(Krate::Shared::arpAutomationPolicy<ArpSharedScope>(kArpRatchetSwingId, kArpSharedConfig) ==
          Krate::Plugins::AutomationPolicy::Discrete);
}

// R-098: the lane-speed set lives once, in plugins/shared, for Gradus and Ruinae.
TEST_CASE("Gradus lane speeds come from the shared table (R-098)", "[arp][params][shared]") {
    CHECK(&Gradus::kLaneSpeedValues[0] == &Krate::Shared::kLaneSpeedValues[0]);
    CHECK(Gradus::kLaneSpeedCount == Krate::Shared::kLaneSpeedCount);
    CHECK(Gradus::kLaneSpeedDefault == Krate::Shared::kLaneSpeedDefault);
}

// =============================================================================
// speedValueToNormalized (Gradus audit F10)
// =============================================================================
// The value->nearest-dropdown-index snap used to be copy-pasted three times in
// the load paths with drifted (dead) search seeds. This pins the single helper
// they now share; the existing save/load round-trip guardrails above cover the
// behaviour-identity of the refactor itself.

TEST_CASE("speedValueToNormalized snaps to the nearest kLaneSpeedValues entry",
          "[gradus][params][F10]")
{
    const auto normFor = [](int index) {
        return static_cast<double>(index)
             / static_cast<double>(Gradus::kLaneSpeedCount - 1);
    };

    // Exact entries map to their own index.
    for (int i = 0; i < Gradus::kLaneSpeedCount; ++i) {
        INFO("entry " << i << " = " << Gradus::kLaneSpeedValues[i]);
        CHECK(Gradus::speedValueToNormalized(Gradus::kLaneSpeedValues[i])
              == Catch::Approx(normFor(i)));
    }

    // Values between entries snap to the nearer one.
    CHECK(Gradus::speedValueToNormalized(0.26f) == Catch::Approx(normFor(0)));   // -> 0.25
    CHECK(Gradus::speedValueToNormalized(0.9f)  == Catch::Approx(normFor(3)));   // -> 1.0
    CHECK(Gradus::speedValueToNormalized(1.9f)  == Catch::Approx(normFor(7)));   // -> 2.0
    CHECK(Gradus::speedValueToNormalized(2.6f)  == Catch::Approx(normFor(8)));   // -> 3.0

    // Out-of-range values snap to the extremes rather than the default index.
    CHECK(Gradus::speedValueToNormalized(-100.0f) == Catch::Approx(normFor(0)));
    CHECK(Gradus::speedValueToNormalized(1.0e9f)
          == Catch::Approx(normFor(Gradus::kLaneSpeedCount - 1)));
}

// =============================================================================
// Lane speed registered default (same bug as Ruinae audit T2.34 / R-184)
// =============================================================================
// The eight lane-speed parameters are stepped RangeParameters. Their registered
// default must be 1.0x (index kLaneSpeedDefault), so a host "reset to default"
// plays the lane at the speed a fresh instance starts at.

TEST_CASE("Lane speed parameters register 1x as their default",
          "[gradus][params][defaults]")
{
    Steinberg::Vst::ParameterContainer parameters;
    Gradus::registerArpParams(parameters);

    const Steinberg::Vst::ParamID ids[] = {
        Gradus::kArpVelocityLaneSpeedId, Gradus::kArpGateLaneSpeedId,
        Gradus::kArpPitchLaneSpeedId, Gradus::kArpModifierLaneSpeedId,
        Gradus::kArpRatchetLaneSpeedId, Gradus::kArpConditionLaneSpeedId,
        Gradus::kArpChordLaneSpeedId, Gradus::kArpInversionLaneSpeedId};
    const double expected = static_cast<double>(Gradus::kLaneSpeedDefault)
                          / static_cast<double>(Gradus::kLaneSpeedCount - 1);

    for (const auto id : ids) {
        auto* param = parameters.getParameter(id);
        REQUIRE(param != nullptr);
        INFO("param " << id);
        CHECK(param->getInfo().defaultNormalizedValue == Catch::Approx(expected));
        CHECK(Gradus::kLaneSpeedValues[static_cast<size_t>(std::lround(
                  param->getInfo().defaultNormalizedValue * (Gradus::kLaneSpeedCount - 1)))]
              == Catch::Approx(1.0f));
    }
}

// Gradus audit GRA-080: Gradus always runs the arp and always sends its MIDI, so a host user who turned one of these two
// off saw no change. They keep their ID, their default and their field in the state.
TEST_CASE("Gradus: the two parameters without an effect are hidden from the host", "[arp][params][flags]") {
    using Steinberg::Vst::ParameterInfo;
    Steinberg::Vst::ParameterContainer container;
    Gradus::registerArpParams(container);

    for (const auto& [id, defaultValue] : {std::pair{Gradus::kArpOperatingModeId, 0.0}, {Gradus::kArpMidiOutId, 0.0}}) {
        INFO("parameter " << id);
        auto* param = container.getParameter(id);
        REQUIRE(param != nullptr);
        CHECK((param->getInfo().flags & ParameterInfo::kIsHidden) != 0);
        CHECK((param->getInfo().flags & ParameterInfo::kCanAutomate) == 0);
        CHECK(param->getInfo().defaultNormalizedValue == defaultValue);
    }

    // Slide Time moves the audition (GRA-075) and stays a parameter for the user.
    auto* slideTime = container.getParameter(Gradus::kArpSlideTimeId);
    REQUIRE(slideTime != nullptr);
    CHECK((slideTime->getInfo().flags & ParameterInfo::kIsHidden) == 0);
    CHECK((slideTime->getInfo().flags & ParameterInfo::kCanAutomate) != 0);
}

// =============================================================================
// Transpose and Swing show what they do (Gradus audit T5.5: GRA-067, GRA-068)
// =============================================================================

namespace {

std::string shownText(Steinberg::Vst::ParamID id, double normalized)
{
    Steinberg::Vst::String128 shown{};
    REQUIRE(Gradus::formatArpParam(id, normalized, shown) == kResultOk);
    char text[128] = {};
    UString(shown, 128).toAscii(text, 128);
    return text;
}

struct FiredNote {
    int64_t sample;
    int pitch;
};

/// The NoteOns of `steps` steps of 1/16 at 120 BPM and 48 kHz (6000 samples each) with the key 60.
std::vector<FiredNote> playSixteenths(Krate::DSP::ArpeggiatorCore& arp, int steps)
{
    using namespace Krate::DSP;
    arp.setNoteValue(NoteValue::Sixteenth, NoteModifier::None);
    arp.setEnabled(true);
    arp.noteOn(60, 100);
    BlockContext ctx{};
    ctx.sampleRate = 48000.0;
    ctx.blockSize = 500;
    ctx.tempoBPM = 120.0;
    ctx.isPlaying = true;
    std::vector<FiredNote> notes;
    std::array<ArpEvent, 128> events{};
    for (int block = 0; block < steps * 6000 / 500; ++block) {
        const size_t count = arp.processBlock(ctx, events);
        for (size_t i = 0; i < count; ++i) {
            if (events[i].type == ArpEvent::Type::NoteOn) {
                notes.push_back({static_cast<int64_t>(block) * 500 + events[i].sampleOffset, events[i].note});
            }
        }
    }
    return notes;
}

}  // namespace

// GRA-067: with a scale on, Transpose moves scale degrees, and the value still said semitones.
TEST_CASE("Gradus: the Transpose value counts steps, not semitones", "[arp][params][display]")
{
    using Krate::DSP::ArpeggiatorCore;
    using Krate::DSP::ScaleType;
    const auto pitchAt7 = [](ScaleType scale) {
        ArpeggiatorCore arp;
        arp.prepare(48000.0, 500);
        arp.setScaleType(scale);
        arp.setTranspose(7);
        const auto notes = playSixteenths(arp, 2);
        REQUIRE_FALSE(notes.empty());
        return notes.front().pitch;
    };
    REQUIRE(pitchAt7(ScaleType::Chromatic) == 67);
    REQUIRE(pitchAt7(ScaleType::Major) == 72);  // seven scale steps, an octave

    CHECK(shownText(Gradus::kArpTransposeId, (7.0 + 24.0) / 48.0) == "+7 steps");
    CHECK(shownText(Gradus::kArpTransposeId, 1.0) == "+24 steps");
    CHECK(shownText(Gradus::kArpTransposeId, 0.0) == "-24 steps");

    // The unit that a host writes beside the value, and the value typed there
    const auto controller = Steinberg::owned(new Gradus::Controller());
    REQUIRE(controller->initialize(nullptr) == kResultOk);
    auto* param = controller->getParameterObject(Gradus::kArpTransposeId);
    REQUIRE(param != nullptr);
    char unit[128] = {};
    UString(param->getInfo().units, 128).toAscii(unit, 128);
    CHECK(std::string(unit) != "st");
    for (const char* typedText : {"7", "+7", "+7 steps"}) {
        INFO("typed: " << typedText);
        Steinberg::Vst::String128 typed{};
        UString(typed, 128).fromAscii(typedText);
        double normalized = -1.0;
        CHECK(controller->getParamValueByString(Gradus::kArpTransposeId, typed, normalized) == kResultOk);
        CHECK(normalized == Approx(31.0 / 48.0).margin(1e-6));
    }
    controller->terminate();
}

// GRA-068: 33 % is the triplet, not 66 %, and nothing said so.
TEST_CASE("Gradus: the Swing value tells its ratio", "[arp][params][display]")
{
    const auto shownSwing = [](double percent) { return shownText(Gradus::kArpSwingId, percent / 75.0); };

    // What is shown is what is played.
    for (const double percent : {0.0, 20.0, 33.0, 50.0, 66.0, 75.0}) {
        Krate::DSP::ArpeggiatorCore arp;
        arp.prepare(48000.0, 500);
        arp.setSwing(static_cast<float>(percent));
        const auto notes = playSixteenths(arp, 6);
        REQUIRE(notes.size() >= 3);
        const double played = static_cast<double>(notes[1].sample - notes[0].sample) /
                              static_cast<double>(notes[2].sample - notes[1].sample);

        const std::string text = shownSwing(percent);
        INFO("swing " << percent << " % shows \"" << text << "\" and plays " << played << ":1");
        int shownPercent = -1;
        double shownRatio = 0.0;
        CHECK(std::sscanf(text.c_str(), "%d%% (%lf:1)", &shownPercent, &shownRatio) == 2);
        CHECK(shownPercent == static_cast<int>(percent));
        CHECK(shownRatio == Approx(played).margin(0.06));  // one decimal, and steps of whole samples
    }
    CHECK(shownSwing(0.0) == "0% (1.0:1)");
    CHECK(shownSwing(33.0) == "33% (2.0:1)");
    CHECK(shownSwing(50.0) == "50% (3.0:1)");
    CHECK(shownSwing(75.0) == "75% (7.0:1)");

    // A typed percentage, and the shown text itself, give that swing.
    const auto controller = Steinberg::owned(new Gradus::Controller());
    REQUIRE(controller->initialize(nullptr) == kResultOk);
    for (const char* typedText : {"33", "33%", "33 %", "33% (2.0:1)"}) {
        INFO("typed: " << typedText);
        Steinberg::Vst::String128 typed{};
        UString(typed, 128).fromAscii(typedText);
        double normalized = -1.0;
        CHECK(controller->getParamValueByString(Gradus::kArpSwingId, typed, normalized) == kResultOk);
        CHECK(normalized == Approx(33.0 / 75.0).margin(1e-6));
    }
    controller->terminate();

    // The manual names the two settings that players look for.
    std::ifstream in(std::string(GRADUS_RESOURCES_DIR) + "/../MANUAL.md", std::ios::binary);
    std::string line;
    while (std::getline(in, line) && line.find("**Swing** — Global") == std::string::npos) {}
    INFO("the manual says: " << line);
    CHECK(line.find("33") != std::string::npos);
    CHECK(line.find("triplet") != std::string::npos);
    CHECK(line.find("50") != std::string::npos);
    CHECK(line.find("dotted") != std::string::npos);
}

}} // namespace KRATE_UNITY_ID
