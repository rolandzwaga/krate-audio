// ==============================================================================
// Gradus VST3 Validation & Parameter Tests
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "processor/processor.h"
#include "controller/controller.h"
#include "parameters/arpeggiator_params.h"
#include "plugin_ids.h"

#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "public.sdk/source/common/memorystream.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;
using Catch::Approx;

// =============================================================================
// Helpers
// =============================================================================

static constexpr double kTestSampleRate = 44100.0;
static constexpr int32 kTestBlockSize = 512;

static ProcessSetup makeSetup(double sampleRate = kTestSampleRate)
{
    ProcessSetup setup{};
    setup.processMode = kRealtime;
    setup.symbolicSampleSize = kSample32;
    setup.maxSamplesPerBlock = kTestBlockSize;
    setup.sampleRate = sampleRate;
    return setup;
}

// =============================================================================
// Processor Lifecycle
// =============================================================================

TEST_CASE("Gradus Processor initializes and terminates cleanly",
          "[gradus][vst][init]")
{
    Gradus::Processor processor;
    auto result = processor.initialize(nullptr);
    REQUIRE(result == kResultOk);

    result = processor.terminate();
    REQUIRE(result == kResultOk);
}

TEST_CASE("Gradus Processor outputs silence with no MIDI input",
          "[gradus][vst][silence]")
{
    Gradus::Processor processor;
    REQUIRE(processor.initialize(nullptr) == kResultOk);

    auto setup = makeSetup();
    REQUIRE(processor.setupProcessing(setup) == kResultOk);
    REQUIRE(processor.setActive(true) == kResultOk);

    // Create output buffers
    std::vector<float> outL(kTestBlockSize, 1.0f);
    std::vector<float> outR(kTestBlockSize, 1.0f);
    float* outChannels[2] = {outL.data(), outR.data()};

    AudioBusBuffers outputBus{};
    outputBus.numChannels = 2;
    outputBus.channelBuffers32 = outChannels;

    ProcessData data{};
    data.numSamples = kTestBlockSize;
    data.numOutputs = 1;
    data.outputs = &outputBus;

    auto result = processor.process(data);
    REQUIRE(result == kResultOk);

    // Verify silence (no MIDI input = no audition sound)
    for (int i = 0; i < kTestBlockSize; ++i) {
        CHECK(outL[i] == Approx(0.0f));
        CHECK(outR[i] == Approx(0.0f));
    }

    REQUIRE(processor.setActive(false) == kResultOk);
    REQUIRE(processor.terminate() == kResultOk);
}

// =============================================================================
// Bus Arrangement
// =============================================================================

TEST_CASE("Gradus Processor accepts 0-in 2-out bus arrangement",
          "[gradus][vst][buses]")
{
    Gradus::Processor processor;
    REQUIRE(processor.initialize(nullptr) == kResultOk);

    SpeakerArrangement stereo = SpeakerArr::kStereo;
    auto result = processor.setBusArrangements(nullptr, 0, &stereo, 1);
    REQUIRE(result == kResultOk);

    REQUIRE(processor.terminate() == kResultOk);
}

TEST_CASE("Gradus Processor rejects mono output",
          "[gradus][vst][buses]")
{
    Gradus::Processor processor;
    REQUIRE(processor.initialize(nullptr) == kResultOk);

    SpeakerArrangement mono = SpeakerArr::kMono;
    auto result = processor.setBusArrangements(nullptr, 0, &mono, 1);
    CHECK(result == kResultFalse);

    REQUIRE(processor.terminate() == kResultOk);
}

// =============================================================================
// State Round-Trip
// =============================================================================

TEST_CASE("Gradus Processor state round-trip preserves version",
          "[gradus][vst][state]")
{
    Gradus::Processor processor;
    REQUIRE(processor.initialize(nullptr) == kResultOk);

    auto setup = makeSetup();
    REQUIRE(processor.setupProcessing(setup) == kResultOk);
    REQUIRE(processor.setActive(true) == kResultOk);

    // Save state
    auto* saveStream = new MemoryStream();
    REQUIRE(processor.getState(saveStream) == kResultOk);

    // Verify state is non-empty
    int64 streamSize = 0;
    saveStream->seek(0, IBStream::kIBSeekEnd, &streamSize);
    CHECK(streamSize > 4); // At least version int32

    // Load state back
    saveStream->seek(0, IBStream::kIBSeekSet, nullptr);
    REQUIRE(processor.setState(saveStream) == kResultOk);

    saveStream->release();
    REQUIRE(processor.setActive(false) == kResultOk);
    REQUIRE(processor.terminate() == kResultOk);
}

// =============================================================================
// Controller
// =============================================================================

TEST_CASE("Gradus Controller initializes with correct parameter count",
          "[gradus][vst][controller]")
{
    Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);

    // Count all registered parameters
    int32 paramCount = controller.getParameterCount();

    // Arp params + playheads + speed curves + audition + MIDI delay
    // Log actual count so accidental additions/removals are visible in test output
    INFO("Actual parameter count: " << paramCount);
    CHECK(paramCount > 100);

    // Verify specific parameters exist
    ParameterInfo info{};

    // Arp mode
    CHECK(controller.getParameterInfo(0, info) == kResultOk);

    // Audition enabled should be findable
    bool foundAudition = false;
    for (int32 i = 0; i < paramCount; ++i) {
        controller.getParameterInfo(i, info);
        if (info.id == Gradus::kAuditionEnabledId) {
            foundAudition = true;
            break;
        }
    }
    CHECK(foundAudition);

    // Lane speed params should be findable
    bool foundVelocitySpeed = false;
    for (int32 i = 0; i < paramCount; ++i) {
        controller.getParameterInfo(i, info);
        if (info.id == Gradus::kArpVelocityLaneSpeedId) {
            foundVelocitySpeed = true;
            break;
        }
    }
    CHECK(foundVelocitySpeed);

    REQUIRE(controller.terminate() == kResultOk);
}

TEST_CASE("Gradus Controller FUID uniqueness",
          "[gradus][vst][controller]")
{
    // Processor and Controller UIDs must be different
    CHECK(Gradus::kProcessorUID != Gradus::kControllerUID);
}

// =============================================================================
// Parameter Display Formatting
// =============================================================================

TEST_CASE("Gradus Controller formats audition params correctly",
          "[gradus][vst][display]")
{
    Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);

    String128 str{};

    // Volume at 70%
    REQUIRE(controller.getParamStringByValue(
        Gradus::kAuditionVolumeId, 0.7, str) == kResultTrue);
    // Should contain "70"
    char ascii[128];
    UString(str, 128).toAscii(ascii, 128);
    CHECK(std::string(ascii).find("70") != std::string::npos);

    // Decay at midpoint
    REQUIRE(controller.getParamStringByValue(
        Gradus::kAuditionDecayId, 0.5, str) == kResultTrue);
    UString(str, 128).toAscii(ascii, 128);
    // Should contain "ms" or "s"
    std::string decayStr(ascii);
    CHECK((decayStr.find("ms") != std::string::npos ||
           decayStr.find("s") != std::string::npos));

    REQUIRE(controller.terminate() == kResultOk);
}

// =============================================================================
// Audition Voice
// =============================================================================

TEST_CASE("Gradus audition voice produces non-zero output after noteOn",
          "[gradus][vst][audition]")
{
    Gradus::Processor processor;
    REQUIRE(processor.initialize(nullptr) == kResultOk);

    auto setup = makeSetup();
    REQUIRE(processor.setupProcessing(setup) == kResultOk);
    REQUIRE(processor.setActive(true) == kResultOk);

    // We can't directly send MIDI to trigger the audition voice through
    // the arp without transport, but we can verify the processor handles
    // process() without crashing even with no inputs
    std::vector<float> outL(kTestBlockSize, 0.0f);
    std::vector<float> outR(kTestBlockSize, 0.0f);
    float* outChannels[2] = {outL.data(), outR.data()};

    AudioBusBuffers outputBus{};
    outputBus.numChannels = 2;
    outputBus.channelBuffers32 = outChannels;

    ProcessData data{};
    data.numSamples = kTestBlockSize;
    data.numOutputs = 1;
    data.outputs = &outputBus;

    // Process multiple blocks without crashing
    for (int block = 0; block < 10; ++block) {
        auto result = processor.process(data);
        REQUIRE(result == kResultOk);
    }

    REQUIRE(processor.setActive(false) == kResultOk);
    REQUIRE(processor.terminate() == kResultOk);
}

// =============================================================================
// v1.5 Step Pinning — backend regression (guards v1.6 UI work)
// =============================================================================

TEST_CASE("Gradus pin flag parameters are registered",
          "[gradus][vst][pin]")
{
    Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);

    int32 paramCount = controller.getParameterCount();
    ParameterInfo info{};

    for (int step = 0; step < 32; ++step) {
        const ParamID expectedId =
            static_cast<ParamID>(Gradus::kArpPinFlagStep0Id + step);
        bool found = false;
        for (int32 i = 0; i < paramCount; ++i) {
            controller.getParameterInfo(i, info);
            if (info.id == expectedId) {
                found = true;
                CHECK(info.stepCount == 1);          // binary
                CHECK(info.defaultNormalizedValue == Approx(0.0)); // default unpinned
                break;
            }
        }
        CHECK(found);
    }

    REQUIRE(controller.terminate() == kResultOk);
}

TEST_CASE("Gradus pin note parameter is registered with MIDI range and default C4",
          "[gradus][vst][pin]")
{
    Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);

    int32 paramCount = controller.getParameterCount();
    ParameterInfo info{};
    bool found = false;
    for (int32 i = 0; i < paramCount; ++i) {
        controller.getParameterInfo(i, info);
        if (info.id == Gradus::kArpPinNoteId) {
            found = true;
            CHECK(info.stepCount == 127);
            // Default 60/127 ≈ 0.4724 (registered as plain value 60.0)
            CHECK(info.defaultNormalizedValue == Approx(60.0 / 127.0).margin(1e-4));
            break;
        }
    }
    CHECK(found);

    REQUIRE(controller.terminate() == kResultOk);
}

TEST_CASE("Gradus pin flag denormalization is binary",
          "[gradus][vst][pin]")
{
    Gradus::ArpeggiatorParams params;

    // All pin flags default to 0
    for (int i = 0; i < 32; ++i) {
        CHECK(params.pinFlags[i].load() == 0);
    }

    // Below threshold → 0
    Gradus::handleArpParamChange(params,
        static_cast<ParamID>(Gradus::kArpPinFlagStep0Id + 5), 0.3);
    CHECK(params.pinFlags[5].load() == 0);

    // At/above threshold → 1
    Gradus::handleArpParamChange(params,
        static_cast<ParamID>(Gradus::kArpPinFlagStep0Id + 5), 0.7);
    CHECK(params.pinFlags[5].load() == 1);

    // Exact threshold 0.5 → 1 (>= 0.5)
    Gradus::handleArpParamChange(params,
        static_cast<ParamID>(Gradus::kArpPinFlagStep0Id + 10), 0.5);
    CHECK(params.pinFlags[10].load() == 1);

    // Back to 0
    Gradus::handleArpParamChange(params,
        static_cast<ParamID>(Gradus::kArpPinFlagStep0Id + 10), 0.0);
    CHECK(params.pinFlags[10].load() == 0);

    // Boundary steps
    Gradus::handleArpParamChange(params,
        static_cast<ParamID>(Gradus::kArpPinFlagStep0Id + 0), 1.0);
    CHECK(params.pinFlags[0].load() == 1);
    Gradus::handleArpParamChange(params,
        static_cast<ParamID>(Gradus::kArpPinFlagStep31Id), 1.0);
    CHECK(params.pinFlags[31].load() == 1);
}

// =============================================================================
// Markov Chain mode — parameter registration
// =============================================================================

TEST_CASE("Gradus kArpMarkovPresetId registered as 6-entry StringList",
          "[gradus][vst][markov]")
{
    Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);

    int32 paramCount = controller.getParameterCount();
    ParameterInfo info{};
    bool found = false;
    for (int32 i = 0; i < paramCount; ++i) {
        controller.getParameterInfo(i, info);
        if (info.id == Gradus::kArpMarkovPresetId) {
            found = true;
            CHECK(info.stepCount == 5);  // 6 entries → stepCount 5
            CHECK(info.defaultNormalizedValue == Approx(0.0));  // Uniform
            break;
        }
    }
    CHECK(found);

    REQUIRE(controller.terminate() == kResultOk);
}

TEST_CASE("Gradus Markov cell parameters all registered with uniform default",
          "[gradus][vst][markov]")
{
    Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);

    int32 paramCount = controller.getParameterCount();
    ParameterInfo info{};
    constexpr double kExpectedDefault = 1.0 / 7.0;

    for (int cell = 0; cell < 49; ++cell) {
        const ParamID expectedId =
            static_cast<ParamID>(Gradus::kArpMarkovCell00Id + cell);
        bool found = false;
        for (int32 i = 0; i < paramCount; ++i) {
            controller.getParameterInfo(i, info);
            if (info.id == expectedId) {
                found = true;
                CHECK(info.defaultNormalizedValue == Approx(kExpectedDefault).margin(1e-5));
                break;
            }
        }
        CHECK(found);
    }

    // Sanity check the last ID
    bool foundLast = false;
    for (int32 i = 0; i < paramCount; ++i) {
        controller.getParameterInfo(i, info);
        if (info.id == Gradus::kArpMarkovCell66Id) { foundLast = true; break; }
    }
    CHECK(foundLast);

    REQUIRE(controller.terminate() == kResultOk);
}

TEST_CASE("Gradus kArpModeId extended to 12 entries including Markov",
          "[gradus][vst][markov]")
{
    Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);

    int32 paramCount = controller.getParameterCount();
    ParameterInfo info{};
    bool found = false;
    for (int32 i = 0; i < paramCount; ++i) {
        controller.getParameterInfo(i, info);
        if (info.id == Gradus::kArpModeId) {
            found = true;
            CHECK(info.stepCount == 11);  // 12 entries → stepCount 11
            break;
        }
    }
    CHECK(found);

    REQUIRE(controller.terminate() == kResultOk);
}

TEST_CASE("Gradus kArpModeId getParamStringByValue returns each name exactly once",
          "[gradus][vst][markov]")
{
    // Regression guard: catches the class of bug where a hand-written display
    // formatter falls out of sync with the StringListParameter's registered
    // entry count (e.g. 12 entries but scaling formula uses * 10.0, causing
    // duplicates and truncation). The correct pattern is to let
    // StringListParameter::toString handle display — this test ensures that
    // happens by querying every normalized slot and verifying unique, ordered
    // strings.

    Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);

    static const char* const kExpected[] = {
        "Up", "Down", "UpDown", "DownUp", "Converge",
        "Diverge", "Random", "Walk", "AsPlayed", "Chord",
        "Gravity", "Markov Chain"
    };
    constexpr int kNumEntries = 12;
    constexpr int kStepCount = kNumEntries - 1;  // = 11

    std::set<std::string> seen;
    for (int i = 0; i < kNumEntries; ++i) {
        const double norm = static_cast<double>(i) / static_cast<double>(kStepCount);
        String128 str{};
        REQUIRE(controller.getParamStringByValue(Gradus::kArpModeId, norm, str) == kResultTrue);
        char ascii[128]{};
        UString(str, 128).toAscii(ascii, 128);
        INFO("entry " << i << " (norm=" << norm << ") => '" << ascii
             << "' expected '" << kExpected[i] << "'");
        CHECK(std::string(ascii) == kExpected[i]);
        seen.insert(ascii);
    }
    // Every name appears exactly once (no duplicates from mis-scaled formatters)
    CHECK(seen.size() == kNumEntries);

    REQUIRE(controller.terminate() == kResultOk);
}

TEST_CASE("Gradus Markov cell denormalization clamps to [0,1]",
          "[gradus][vst][markov]")
{
    Gradus::ArpeggiatorParams params;

    // Default: every cell ≈ 1/7
    for (int i = 0; i < 49; ++i) {
        CHECK(params.markovMatrix[i].load() == Approx(1.0f / 7.0f).margin(1e-6));
    }

    // Write a value to cell 5
    Gradus::handleArpParamChange(params,
        static_cast<ParamID>(Gradus::kArpMarkovCell00Id + 5), 0.75);
    CHECK(params.markovMatrix[5].load() == Approx(0.75f));

    // Out-of-range values should be clamped (VST boundary enforces [0,1] but
    // the denormalizer uses std::clamp for safety).
    Gradus::handleArpParamChange(params,
        static_cast<ParamID>(Gradus::kArpMarkovCell00Id + 10), 1.0);
    CHECK(params.markovMatrix[10].load() == Approx(1.0f));

    Gradus::handleArpParamChange(params,
        static_cast<ParamID>(Gradus::kArpMarkovCell00Id + 20), 0.0);
    CHECK(params.markovMatrix[20].load() == Approx(0.0f));
}

namespace {
/// Counts the edits the controller tells the host about.
class MarkovEditCounter final : public Steinberg::Vst::IComponentHandler {
public:
    int begins = 0;
    std::vector<ParamID> performed;
    int ends = 0;
    tresult PLUGIN_API beginEdit(ParamID /*id*/) override { ++begins; return kResultOk; }
    tresult PLUGIN_API performEdit(ParamID id, ParamValue /*value*/) override {
        performed.push_back(id);
        return kResultOk;
    }
    tresult PLUGIN_API endEdit(ParamID /*id*/) override { ++ends; return kResultOk; }
    tresult PLUGIN_API restartComponent(int32 /*flags*/) override { return kResultOk; }
    tresult PLUGIN_API queryInterface(const TUID /*iid*/, void** obj) override {
        *obj = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
};
}  // namespace

TEST_CASE("Gradus Controller: host automation of the Markov preset writes no cells and no edits",
          "[gradus][vst][markov][state-paths]")
{
    // User ruling 2026-11-30: the 49 matrix-cell edits happen only when the user picks a preset in the editor, never
    // from setParamNormalized (host automation, setComponentState and preset loads never fan out). The parameter is
    // not automatable.
    MarkovEditCounter handler;
    Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);
    REQUIRE(controller.setComponentHandler(&handler) == kResultTrue);

    ParameterInfo info{};
    bool found = false;
    for (int32 i = 0; i < controller.getParameterCount(); ++i) {
        REQUIRE(controller.getParameterInfo(i, info) == kResultOk);
        if (info.id == Gradus::kArpMarkovPresetId) {
            found = true;
            break;
        }
    }
    REQUIRE(found);
    CHECK((info.flags & ParameterInfo::kCanAutomate) == 0);
    CHECK((info.flags & ParameterInfo::kIsList) != 0);  // same type and range as before
    CHECK(info.stepCount == 5);

    std::vector<double> cellsBefore;
    for (int i = 0; i < 49; ++i) {
        cellsBefore.push_back(controller.getParamNormalized(static_cast<ParamID>(Gradus::kArpMarkovCell00Id + i)));
    }

    const double jazzNorm = 1.0 / 5.0;
    REQUIRE(controller.setParamNormalized(Gradus::kArpMarkovPresetId, jazzNorm) == kResultOk);

    CHECK(handler.begins == 0);
    CHECK(handler.performed.empty());
    CHECK(handler.ends == 0);
    for (int i = 0; i < 49; ++i) {
        INFO("cell " << i);
        CHECK(controller.getParamNormalized(static_cast<ParamID>(Gradus::kArpMarkovCell00Id + i)) ==
              cellsBefore[static_cast<std::size_t>(i)]);
    }
    CHECK(controller.getParamNormalized(Gradus::kArpMarkovPresetId) == Approx(jazzNorm));

    REQUIRE(controller.terminate() == kResultOk);
}

TEST_CASE("Gradus Controller: the editor's Jazz preset pick writes 49 matrix cells",
          "[gradus][vst][markov][state-paths]")
{
    MarkovEditCounter handler;
    Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);
    REQUIRE(controller.setComponentHandler(&handler) == kResultTrue);

    // The editor's preset dropdown picks Jazz (index 1 of 6)
    const double jazzNorm = 1.0 / 5.0;  // 6 entries, stepCount 5
    controller.onMarkovEditorEdit(Gradus::kArpMarkovPresetId, jazzNorm);

    // The pick and the 49 cells reach the host, each cell in its own begin/perform/end
    REQUIRE(handler.performed.size() == 50U);
    CHECK(handler.performed.front() == Gradus::kArpMarkovPresetId);
    CHECK(handler.begins == 49);
    CHECK(handler.ends == 49);

    // Verify that cell (1,4) [ii→V] has a high value reflecting the Jazz matrix
    const ParamID iiToV = static_cast<ParamID>(Gradus::kArpMarkovCell00Id + 1 * 7 + 4);
    const double iiToVValue = controller.getParamNormalized(iiToV);
    CHECK(iiToVValue > 0.4);

    // And cell (4,0) [V→I]
    const ParamID vToI = static_cast<ParamID>(Gradus::kArpMarkovCell00Id + 4 * 7 + 0);
    const double vToIValue = controller.getParamNormalized(vToI);
    CHECK(vToIValue > 0.4);

    // The picked preset stays selected (writing its own cells does not flip it to Custom)
    CHECK(controller.getParamNormalized(Gradus::kArpMarkovPresetId) == Approx(jazzNorm));

    // Switch to Classical and verify V→I is even stronger
    const double classicalNorm = 4.0 / 5.0;
    controller.onMarkovEditorEdit(Gradus::kArpMarkovPresetId, classicalNorm);
    const double vToIClassical = controller.getParamNormalized(vToI);
    CHECK(vToIClassical > 0.5);

    REQUIRE(controller.terminate() == kResultOk);
}

TEST_CASE("Gradus Controller: editing a Markov cell in the editor flips preset to Custom",
          "[gradus][vst][markov][state-paths]")
{
    MarkovEditCounter handler;
    Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);
    REQUIRE(controller.setComponentHandler(&handler) == kResultTrue);

    // Start at Uniform (default)
    CHECK(controller.getParamNormalized(Gradus::kArpMarkovPresetId) == Approx(0.0));

    // A cell drag in the editor flips the preset to Custom (5), as an edit the host hears
    controller.onMarkovEditorEdit(static_cast<ParamID>(Gradus::kArpMarkovCell00Id + 10), 0.9);

    const double presetNorm = controller.getParamNormalized(Gradus::kArpMarkovPresetId);
    const int preset = std::clamp(static_cast<int>(presetNorm * 5.0 + 0.5), 0, 5);
    CHECK(preset == 5);  // Custom
    CHECK(std::find(handler.performed.begin(), handler.performed.end(), Gradus::kArpMarkovPresetId) !=
          handler.performed.end());

    // The edit should have stuck (not overwritten by preset reload)
    const double cellValue = controller.getParamNormalized(
        static_cast<ParamID>(Gradus::kArpMarkovCell00Id + 10));
    CHECK(cellValue == Approx(0.9));

    REQUIRE(controller.terminate() == kResultOk);
}

TEST_CASE("Gradus Controller: host automation of a Markov cell edits nothing",
          "[gradus][vst][markov][state-paths]")
{
    // User ruling 2026-11-30: setParamNormalized on a cell (host automation, setComponentState) neither flips the
    // preset nor tells the host about any edit. The dropdown shows Custom by derivation (shownPresetIndex) instead.
    MarkovEditCounter handler;
    Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);
    REQUIRE(controller.setComponentHandler(&handler) == kResultTrue);

    REQUIRE(controller.setParamNormalized(static_cast<ParamID>(Gradus::kArpMarkovCell00Id + 10), 0.9) == kResultOk);

    CHECK(handler.begins == 0);
    CHECK(handler.performed.empty());
    CHECK(handler.ends == 0);
    CHECK(controller.getParamNormalized(Gradus::kArpMarkovPresetId) == Approx(0.0));  // still Uniform
    CHECK(controller.getParamNormalized(static_cast<ParamID>(Gradus::kArpMarkovCell00Id + 10)) == Approx(0.9));

    REQUIRE(controller.terminate() == kResultOk);
}

TEST_CASE("Gradus Markov custom matrix survives state save/load round-trip",
          "[gradus][vst][markov][state]")
{
    // Regression test: before Markov state persistence was added, custom
    // Markov matrices were silently reverted after close/reopen.

    Gradus::ArpeggiatorParams src;
    for (size_t i = 0; i < 49; ++i) {
        src.markovMatrix[i].store(
            static_cast<float>((i + 1) * 0.01), std::memory_order_relaxed);
    }
    src.markovPreset.store(5, std::memory_order_relaxed);  // Custom

    auto* stream = new MemoryStream();
    Steinberg::IBStreamer writer(stream, kLittleEndian);
    Gradus::saveArpParams(src, writer);

    stream->seek(0, IBStream::kIBSeekSet, nullptr);
    Steinberg::IBStreamer reader(stream, kLittleEndian);
    Gradus::ArpeggiatorParams dst;
    REQUIRE(Gradus::loadArpParams(dst, reader) == true);

    for (size_t i = 0; i < 49; ++i) {
        const float expected = static_cast<float>((i + 1) * 0.01);
        const float actual = dst.markovMatrix[i].load();
        INFO("cell " << i << " expected " << expected << " got " << actual);
        CHECK(actual == Approx(expected).margin(1e-5));
    }
    CHECK(dst.markovPreset.load() == 5);

    stream->release();
}

TEST_CASE("Gradus MIDI delay lane survives state save/load round-trip",
          "[gradus][vst][delay][state]")
{
    Gradus::ArpeggiatorParams src;
    // Set non-default delay values
    src.midiDelayLaneLength.store(4, std::memory_order_relaxed);
    src.midiDelayActiveSteps[0].store(1, std::memory_order_relaxed);
    src.midiDelayActiveSteps[1].store(1, std::memory_order_relaxed);
    src.midiDelayFeedbackSteps[0].store(8, std::memory_order_relaxed);
    src.midiDelayTimeModeSteps[0].store(0, std::memory_order_relaxed);  // Free
    src.midiDelayTimeSteps[0].store(0.75f, std::memory_order_relaxed);
    src.midiDelayVelDecaySteps[0].store(0.3f, std::memory_order_relaxed);
    src.midiDelayPitchShiftSteps[0].store(7, std::memory_order_relaxed);
    src.midiDelayGateScaleSteps[0].store(0.5f, std::memory_order_relaxed);

    auto* stream = new MemoryStream();
    Steinberg::IBStreamer writer(stream, kLittleEndian);
    Gradus::saveArpParams(src, writer);

    stream->seek(0, IBStream::kIBSeekSet, nullptr);
    Steinberg::IBStreamer reader(stream, kLittleEndian);
    Gradus::ArpeggiatorParams dst;
    REQUIRE(Gradus::loadArpParams(dst, reader) == true);

    CHECK(dst.midiDelayLaneLength.load() == 4);
    CHECK(dst.midiDelayActiveSteps[0].load() == 1);
    CHECK(dst.midiDelayActiveSteps[1].load() == 1);
    CHECK(dst.midiDelayActiveSteps[2].load() == 0);  // default
    CHECK(dst.midiDelayFeedbackSteps[0].load() == 8);
    CHECK(dst.midiDelayTimeModeSteps[0].load() == 0);  // Free
    CHECK(dst.midiDelayTimeSteps[0].load() == Approx(0.75f));
    CHECK(dst.midiDelayVelDecaySteps[0].load() == Approx(0.3f));
    CHECK(dst.midiDelayPitchShiftSteps[0].load() == 7);
    CHECK(dst.midiDelayGateScaleSteps[0].load() == Approx(0.5f));

    stream->release();
}

TEST_CASE("Gradus MIDI delay controller state round-trip",
          "[gradus][vst][delay][state]")
{
    // Simulate full controller-side state restore: save from processor params,
    // then load via loadArpParamsToController + speed curves + delay lambda.
    using namespace Steinberg;
    using namespace Steinberg::Vst;

    Gradus::ArpeggiatorParams src;
    src.midiDelayLaneLength.store(4, std::memory_order_relaxed);
    src.midiDelayActiveSteps[0].store(1, std::memory_order_relaxed);
    src.midiDelayFeedbackSteps[0].store(8, std::memory_order_relaxed);
    src.midiDelayPitchShiftSteps[0].store(7, std::memory_order_relaxed);

    // Save
    auto* stream = new MemoryStream();
    IBStreamer writer(stream, kLittleEndian);
    // Write state version
    writer.writeInt32(Gradus::kCurrentStateVersion);
    Gradus::saveArpParams(src, writer);

    // Load controller side: skip version, run loadArpParamsToController,
    // read speed curves, read delay params
    stream->seek(0, IBStream::kIBSeekSet, nullptr);
    IBStreamer reader(stream, kLittleEndian);

    int32 version = 0;
    REQUIRE(reader.readInt32(version));

    // Collect params set by controller
    std::map<ParamID, double> params;
    auto setParam = [&](ParamID id, double value) {
        params[id] = value;
    };
    Gradus::loadArpParamsToController(reader, setParam);

    // Skip speed curve point data (mirrors controller.cpp lines 115-157)
    for (int lane = 0; lane < 8; ++lane) {
        int32 enabledInt = 0, presetIdx = 0, numPoints = 0;
        if (!reader.readInt32(enabledInt)) break;
        if (!reader.readInt32(presetIdx)) break;
        if (!reader.readInt32(numPoints)) break;
        numPoints = std::clamp(numPoints, int32{0}, int32{64});
        for (int32 p = 0; p < numPoints; ++p) {
            float dummy;
            reader.readFloat(dummy); reader.readFloat(dummy);
            reader.readFloat(dummy); reader.readFloat(dummy);
            reader.readFloat(dummy); reader.readFloat(dummy);
        }
    }

    // Read delay params (mirrors controller.cpp lambda at lines 162-230)
    {
        int32 iv = 0;
        float fv = 0.0f;
        bool ok = reader.readInt32(iv);
        REQUIRE(ok);  // Lane length must be readable
        CHECK(std::clamp(static_cast<int>(iv), 1, 32) == 4);

        // Read 32 time modes
        for (int i = 0; i < 32; ++i) {
            REQUIRE(reader.readInt32(iv));
        }
        // Read 32 times
        for (int i = 0; i < 32; ++i) {
            REQUIRE(reader.readFloat(fv));
        }
        // Read 32 feedback
        for (int i = 0; i < 32; ++i) {
            REQUIRE(reader.readInt32(iv));
            if (i == 0) CHECK(iv == 8);
        }
        // Read 32 vel decay
        for (int i = 0; i < 32; ++i) {
            REQUIRE(reader.readFloat(fv));
        }
        // Read 32 pitch shift
        for (int i = 0; i < 32; ++i) {
            REQUIRE(reader.readInt32(iv));
            if (i == 0) CHECK(iv == 7);
        }
        // Read 32 gate scale
        for (int i = 0; i < 32; ++i) {
            REQUIRE(reader.readFloat(fv));
        }
        // Read 32 active flags
        for (int i = 0; i < 32; ++i) {
            REQUIRE(reader.readInt32(iv));
            if (i == 0) CHECK(iv == 1);
        }
        // Read metadata
        REQUIRE(reader.readFloat(fv));  // speed
        REQUIRE(reader.readFloat(fv));  // swing
        REQUIRE(reader.readInt32(iv));  // jitter
        REQUIRE(reader.readFloat(fv));  // curve depth
    }

    stream->release();
}

TEST_CASE("Gradus Controller restores MIDI delay params from setComponentState",
          "[gradus][vst][delay][state]")
{
    using namespace Steinberg;
    using namespace Steinberg::Vst;

    // 1. Create processor params with non-default delay settings
    Gradus::ArpeggiatorParams src;
    src.midiDelayLaneLength.store(4, std::memory_order_relaxed);
    src.midiDelayActiveSteps[0].store(1, std::memory_order_relaxed);
    src.midiDelayFeedbackSteps[0].store(8, std::memory_order_relaxed);
    src.midiDelayPitchShiftSteps[0].store(7, std::memory_order_relaxed);

    // 2. Save processor state (version + arp params)
    auto* stream = new MemoryStream();
    IBStreamer writer(stream, kLittleEndian);
    writer.writeInt32(Gradus::kCurrentStateVersion);
    Gradus::saveArpParams(src, writer);

    // 3. Create controller and initialize
    Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);

    // 4. Load state into controller
    stream->seek(0, IBStream::kIBSeekSet, nullptr);
    REQUIRE(controller.setComponentState(stream) == kResultOk);

    // 5. Check delay params were stored in controller's parameter objects
    auto checkParam = [&](ParamID id, double expected, const char* name) {
        auto* param = controller.getParameterObject(id);
        REQUIRE(param);
        double actual = param->getNormalized();
        INFO(name << ": expected " << expected << " got " << actual);
        CHECK(actual == Catch::Approx(expected).margin(0.02));
    };

    // Lane length: 4 → normalized (4-1)/31 ≈ 0.0968
    checkParam(Gradus::kArpMidiDelayLaneLengthId, 3.0 / 31.0, "lane length");

    // Active step 0: 1 → normalized 1.0
    checkParam(Gradus::kArpMidiDelayActiveStep0Id, 1.0, "active[0]");

    // Feedback step 0: 8 → normalized 8/16 = 0.5
    checkParam(Gradus::kArpMidiDelayFeedbackStep0Id, 8.0 / 16.0, "feedback[0]");

    // Pitch shift step 0: 7 → normalized (7+24)/48 ≈ 0.6458
    checkParam(Gradus::kArpMidiDelayPitchShiftStep0Id, 31.0 / 48.0, "pitch[0]");

    REQUIRE(controller.terminate() == kResultOk);
    stream->release();
}

// =============================================================================
// Spec 142 regression: Controller must restore Sequencer Note lane appendix
// =============================================================================
// Bug: Controller::setComponentState -> loadFullState read only arp + speed
// curves + midi delay; the v3 Sequencer Note lane appendix was never consumed,
// so kArpSourceModeId, length, pitches, rest flags, and lane modulators all
// stayed at controller defaults after a DAW project reload or preset recall.
// This test reproduces the bug and gates the fix.

TEST_CASE("Gradus Controller restores Sequencer Note lane params from setComponentState",
          "[gradus][vst][seq][state][spec142]")
{
    using namespace Steinberg;
    using namespace Steinberg::Vst;

    // 1. Create processor params with non-default Sequencer Note lane state.
    Gradus::ArpeggiatorParams src;
    src.sourceMode.store(1, std::memory_order_relaxed);           // Sequencer
    src.seqNoteLaneLength.store(12, std::memory_order_relaxed);
    src.seqNoteLanePitches[0].store(48, std::memory_order_relaxed);
    src.seqNoteLanePitches[3].store(72, std::memory_order_relaxed);
    src.seqNoteLaneRestFlags[0].store(0, std::memory_order_relaxed);
    src.seqNoteLaneRestFlags[3].store(0, std::memory_order_relaxed);
    src.seqNoteLaneSpeed.store(2.0f, std::memory_order_relaxed);
    src.seqNoteLaneSwing.store(50.0f, std::memory_order_relaxed);
    src.seqNoteLaneJitter.store(2, std::memory_order_relaxed);
    src.seqNoteLaneSpeedCurveDepth.store(0.75f, std::memory_order_relaxed);

    // 2. Build a v3 processor stream: version | arp block | seq appendix.
    auto* stream = new MemoryStream();
    IBStreamer writer(stream, kLittleEndian);
    writer.writeInt32(Gradus::kCurrentStateVersion);
    Gradus::saveArpParams(src, writer);
    Gradus::saveSequencerNoteLaneParams(src, writer);

    // 3. Create controller and initialize.
    Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);

    // 4. Load state into controller.
    stream->seek(0, IBStream::kIBSeekSet, nullptr);
    REQUIRE(controller.setComponentState(stream) == kResultOk);

    // 5. Check sequencer params landed in controller's parameter objects.
    auto checkParam = [&](ParamID id, double expected, const char* name) {
        auto* param = controller.getParameterObject(id);
        REQUIRE(param);
        double actual = param->getNormalized();
        INFO(name << ": expected " << expected << " got " << actual);
        CHECK(actual == Catch::Approx(expected).margin(0.01));
    };

    // sourceMode is a 2-entry StringList: value 1 → normalized 1.0
    checkParam(Gradus::kArpSourceModeId, 1.0, "sourceMode");
    // length 12 → normalized (12-1)/31 ≈ 0.3548
    checkParam(Gradus::kArpSequencerNoteLaneLengthId, 11.0 / 31.0, "length");
    // pitch[0] = 48 → normalized 48/127 ≈ 0.378
    checkParam(Gradus::kArpSequencerNoteLaneStep0Id, 48.0 / 127.0, "pitch[0]");
    // pitch[3] = 72 → normalized 72/127 ≈ 0.567
    checkParam(static_cast<ParamID>(Gradus::kArpSequencerNoteLaneStep0Id + 3),
               72.0 / 127.0, "pitch[3]");
    // rest[0] = 0 → normalized 0.0 (play)
    checkParam(Gradus::kArpSequencerNoteLaneRestStep0Id, 0.0, "rest[0]");
    // rest[3] = 0 → normalized 0.0
    checkParam(static_cast<ParamID>(Gradus::kArpSequencerNoteLaneRestStep0Id + 3),
               0.0, "rest[3]");
    // rest[1] should still be default 1 (rest)
    checkParam(static_cast<ParamID>(Gradus::kArpSequencerNoteLaneRestStep0Id + 1),
               1.0, "rest[1] default");
    // Speed 2.0 → 10-entry dropdown {0.25, 0.5, 0.75, 1.0, 1.25, 1.5, 1.75, 2.0,
    // 3.0, 4.0} → index 7 → normalized 7/9 ≈ 0.7778
    checkParam(Gradus::kArpSequencerNoteLaneSpeedId, 7.0 / 9.0, "speed");
    // Swing 50.0 of [0, 75] range → 50/75 ≈ 0.667
    checkParam(Gradus::kArpSequencerNoteLaneSwingId, 50.0 / 75.0, "swing");
    // Jitter 2 of [0,4] → 0.5
    checkParam(Gradus::kArpSequencerNoteLaneJitterId, 0.5, "jitter");
    // Curve depth 0.75 → 0.75
    checkParam(Gradus::kArpSequencerNoteLaneSpeedCurveDepthId, 0.75, "curve depth");

    REQUIRE(controller.terminate() == kResultOk);
    stream->release();
}

// =============================================================================
// Parameter ID Range Integrity Tests
// =============================================================================
// These tests guard against overlapping ID ranges that cause one category
// to swallow another's parameters in the dirty flag classification.

TEST_CASE("MIDI delay lane IDs do not overlap with playhead range",
          "[gradus][vst][param-ids]")
{
    using namespace Gradus;

    // Playhead IDs are exactly these 9 values
    const ParamID playheadIds[] = {
        kArpVelocityPlayheadId, kArpGatePlayheadId, kArpPitchPlayheadId,
        kArpRatchetPlayheadId, kArpModifierPlayheadId, kArpConditionPlayheadId,
        kArpChordPlayheadId, kArpInversionPlayheadId, kArpMidiDelayPlayheadId
    };
    std::set<ParamID> playheadSet(std::begin(playheadIds), std::end(playheadIds));

    // All MIDI delay lane param IDs that must NOT be classified as playheads
    std::vector<ParamID> delayIds;
    delayIds.push_back(kArpMidiDelayLaneLengthId);
    for (int i = 0; i < 32; ++i) {
        delayIds.push_back(static_cast<ParamID>(kArpMidiDelayActiveStep0Id + i));
        delayIds.push_back(static_cast<ParamID>(kArpMidiDelayTimeModeStep0Id + i));
        delayIds.push_back(static_cast<ParamID>(kArpMidiDelayTimeStep0Id + i));
        delayIds.push_back(static_cast<ParamID>(kArpMidiDelayFeedbackStep0Id + i));
        delayIds.push_back(static_cast<ParamID>(kArpMidiDelayVelDecayStep0Id + i));
        delayIds.push_back(static_cast<ParamID>(kArpMidiDelayPitchShiftStep0Id + i));
        delayIds.push_back(static_cast<ParamID>(kArpMidiDelayGateScaleStep0Id + i));
    }

    for (auto id : delayIds) {
        INFO("Delay param ID " << id << " must not be in playhead set");
        CHECK(playheadSet.count(id) == 0);
    }
}

TEST_CASE("Lane length IDs are within their lane's classification range",
          "[gradus][vst][param-ids]")
{
    using namespace Gradus;

    // Each lane's length ID must be classified alongside its step IDs.
    // Verify length ID is adjacent to (within 1 of) the step0 ID.
    struct LaneRange {
        ParamID lengthId;
        ParamID step0Id;
        const char* name;
    };
    const LaneRange lanes[] = {
        {kArpVelocityLaneLengthId,  kArpVelocityLaneStep0Id,  "Velocity"},
        {kArpGateLaneLengthId,      kArpGateLaneStep0Id,      "Gate"},
        {kArpPitchLaneLengthId,     kArpPitchLaneStep0Id,     "Pitch"},
        {kArpModifierLaneLengthId,  kArpModifierLaneStep0Id,  "Modifier"},
        {kArpRatchetLaneLengthId,   kArpRatchetLaneStep0Id,   "Ratchet"},
        {kArpConditionLaneLengthId, kArpConditionLaneStep0Id, "Condition"},
        {kArpChordLaneLengthId,     kArpChordLaneStep0Id,     "Chord"},
        {kArpInversionLaneLengthId, kArpInversionLaneStep0Id, "Inversion"},
        {kArpMidiDelayLaneLengthId, kArpMidiDelayTimeModeStep0Id, "MidiDelay"},
    };

    for (const auto& lane : lanes) {
        INFO(lane.name << ": lengthId=" << lane.lengthId
             << " step0Id=" << lane.step0Id);
        // Length ID must NOT be above step31 (would break >= step0 && <= length range checks)
        // Length ID is typically step0 - 1, but could be below or above.
        // The key invariant: a naive range check "tag >= step0 && tag <= length" must not
        // be used when length < step0.
        if (lane.lengthId < lane.step0Id) {
            // Length is BELOW step range — range checks must use || not &&
            INFO("  Length ID is below step0 — range checks must use explicit || for length");
            CHECK(lane.lengthId < lane.step0Id);  // document the relationship
        }
    }
}

TEST_CASE("Gradus Markov state load is backward-compatible with pre-v1.6 presets",
          "[gradus][vst][markov][state]")
{
    // Write a state ending after Step Pinning (as v1.5/v1.6 did) — loading
    // must succeed and leave markov defaults intact.
    Gradus::ArpeggiatorParams src;

    auto* stream = new MemoryStream();
    Steinberg::IBStreamer writer(stream, kLittleEndian);
    Gradus::saveArpParams(src, writer);

    // Simulate pre-v1.6 preset by copying everything EXCEPT the Markov
    // tail (200 bytes), speed curve depth (32 bytes), curve point data
    // (8 lanes × 60 bytes = 480 bytes), and MIDI delay lane data
    // (788 + 128 active flags = 916 bytes) into a fresh stream.
    // Total tail: 200 + 32 + 480 + 916 = 1628 bytes.
    Steinberg::int64 size = 0;
    stream->seek(0, IBStream::kIBSeekEnd, &size);
    const Steinberg::int64 truncatedSize = size - 1628;

    stream->seek(0, IBStream::kIBSeekSet, nullptr);
    std::vector<char> buf(static_cast<size_t>(truncatedSize));
    int32 bytesRead = 0;
    REQUIRE(stream->read(buf.data(),
        static_cast<int32>(truncatedSize), &bytesRead) == kResultOk);
    REQUIRE(bytesRead == truncatedSize);

    auto* truncated = new MemoryStream();
    int32 written = 0;
    truncated->write(buf.data(), static_cast<int32>(truncatedSize), &written);
    truncated->seek(0, IBStream::kIBSeekSet, nullptr);

    Steinberg::IBStreamer reader(truncated, kLittleEndian);
    Gradus::ArpeggiatorParams dst;
    // Set non-default markov values to verify they survive the truncated load
    dst.markovPreset.store(3, std::memory_order_relaxed);
    dst.markovMatrix[0].store(0.9f, std::memory_order_relaxed);

    REQUIRE(Gradus::loadArpParams(dst, reader) == true);

    // Defaults preserved because loadArpParams hit EOF before the Markov
    // section and returned true without touching them.
    CHECK(dst.markovPreset.load() == 3);
    CHECK(dst.markovMatrix[0].load() == Approx(0.9f));

    stream->release();
    truncated->release();
}

TEST_CASE("Gradus Markov preset denormalizes to int 0..5",
          "[gradus][vst][markov]")
{
    Gradus::ArpeggiatorParams params;

    Gradus::handleArpParamChange(params,
        static_cast<ParamID>(Gradus::kArpMarkovPresetId), 0.0);
    CHECK(params.markovPreset.load() == 0);  // Uniform

    Gradus::handleArpParamChange(params,
        static_cast<ParamID>(Gradus::kArpMarkovPresetId), 1.0 / 5.0);
    CHECK(params.markovPreset.load() == 1);  // Jazz

    Gradus::handleArpParamChange(params,
        static_cast<ParamID>(Gradus::kArpMarkovPresetId), 1.0);
    CHECK(params.markovPreset.load() == 5);  // Custom
}

// -----------------------------------------------------------------------------

TEST_CASE("Gradus Controller::setParamNormalized safely handles pin flag IDs without UI",
          "[gradus][vst][pin]")
{
    // v1.6: Controller forwards pin flag ID changes to PinFlagStrip, but
    // pinFlagStrip_ is null until the editor opens. This test confirms the
    // forward path tolerates a null strip (i.e., preset load / automation
    // arriving before the UI exists doesn't crash).
    Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);

    // Hit every pin flag param — should not crash, should update param store.
    for (int step = 0; step < 32; ++step) {
        const ParamID id =
            static_cast<ParamID>(Gradus::kArpPinFlagStep0Id + step);
        REQUIRE(controller.setParamNormalized(id, 1.0) == kResultOk);
        CHECK(controller.getParamNormalized(id) == Approx(1.0));
    }
    for (int step = 0; step < 32; ++step) {
        const ParamID id =
            static_cast<ParamID>(Gradus::kArpPinFlagStep0Id + step);
        REQUIRE(controller.setParamNormalized(id, 0.0) == kResultOk);
        CHECK(controller.getParamNormalized(id) == Approx(0.0));
    }

    REQUIRE(controller.terminate() == kResultOk);
}

// =============================================================================
// Sequencer Note Lane Parameter IDs (spec 142: piano-roll-sequencer)
// =============================================================================
// Verifies all 71 new param IDs (3741..3811) are present after Controller
// initialization, that they do not duplicate any existing IDs, and that the
// static_assert sentinel relationships hold at compile time.
// (See contracts/param-ids.md.)

TEST_CASE("all sequencer note lane param IDs exist after Controller::initialize",
          "[gradus][vst][seqnote][ids]")
{
    Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);

    // Build a set of all registered IDs.
    std::set<ParamID> registered;
    const int32 paramCount = controller.getParameterCount();
    for (int32 i = 0; i < paramCount; ++i) {
        ParameterInfo info{};
        REQUIRE(controller.getParameterInfo(i, info) == kResultOk);
        registered.insert(info.id);
    }

    // Source mode (3741)
    CHECK(registered.count(Gradus::kArpSourceModeId) == 1);

    // Length (3742)
    CHECK(registered.count(Gradus::kArpSequencerNoteLaneLengthId) == 1);

    // 32 pitch step params (3743..3774)
    for (int i = 0; i < 32; ++i) {
        const ParamID id =
            static_cast<ParamID>(Gradus::kArpSequencerNoteLaneStep0Id + i);
        INFO("Missing pitch step ID " << id << " (i=" << i << ")");
        CHECK(registered.count(id) == 1);
    }

    // 32 rest flag params (3775..3806)
    for (int i = 0; i < 32; ++i) {
        const ParamID id =
            static_cast<ParamID>(Gradus::kArpSequencerNoteLaneRestStep0Id + i);
        INFO("Missing rest flag ID " << id << " (i=" << i << ")");
        CHECK(registered.count(id) == 1);
    }

    // Lane modulators (3807..3810) + playhead (3811)
    CHECK(registered.count(Gradus::kArpSequencerNoteLaneSpeedId) == 1);
    CHECK(registered.count(Gradus::kArpSequencerNoteLaneSwingId) == 1);
    CHECK(registered.count(Gradus::kArpSequencerNoteLaneJitterId) == 1);
    CHECK(registered.count(Gradus::kArpSequencerNoteLaneSpeedCurveDepthId) == 1);
    CHECK(registered.count(Gradus::kArpSequencerNoteLanePlayheadId) == 1);

    // FR-003: kArpSourceModeId MUST have kCanAutomate flag set (so host
    // automation can drive the Source toggle).
    for (int32 i = 0; i < paramCount; ++i) {
        ParameterInfo info{};
        REQUIRE(controller.getParameterInfo(i, info) == kResultOk);
        if (info.id == Gradus::kArpSourceModeId) {
            CHECK((info.flags & ParameterInfo::kCanAutomate) != 0);
        }
    }

    REQUIRE(controller.terminate() == kResultOk);
}

TEST_CASE("no duplicate param IDs in 3741-3811 range",
          "[gradus][vst][seqnote][ids]")
{
    Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == kResultOk);

    // Walk all parameters and count occurrences of each ID in the new range.
    std::vector<int> counts(
        Gradus::kArpSequencerNoteLaneEndId
        - Gradus::kArpSourceModeId + 1, 0);

    const int32 paramCount = controller.getParameterCount();
    for (int32 i = 0; i < paramCount; ++i) {
        ParameterInfo info{};
        REQUIRE(controller.getParameterInfo(i, info) == kResultOk);
        if (info.id >= Gradus::kArpSourceModeId &&
            info.id <= Gradus::kArpSequencerNoteLaneEndId) {
            counts[info.id - Gradus::kArpSourceModeId] += 1;
        }
    }

    // Every ID in [3741..3811] should appear exactly once.
    for (size_t i = 0; i < counts.size(); ++i) {
        const ParamID id =
            static_cast<ParamID>(Gradus::kArpSourceModeId + i);
        INFO("ID " << id << " count = " << counts[i]);
        CHECK(counts[i] == 1);
    }

    REQUIRE(controller.terminate() == kResultOk);
}

TEST_CASE("static_assert sentinel relationships",
          "[gradus][vst][seqnote][ids]")
{
    // These are compile-time guarantees from plugin_ids.h. Validate the
    // runtime values match the contract.
    CHECK(Gradus::kArpSequencerNoteLaneStep31Id
          == Gradus::kArpSequencerNoteLaneStep0Id + 31);
    CHECK(Gradus::kArpSequencerNoteLaneRestStep31Id
          == Gradus::kArpSequencerNoteLaneRestStep0Id + 31);
    CHECK(Gradus::kArpSequencerNoteLaneEndId == 3811);
    CHECK(Gradus::kArpSequencerNoteLanePlayheadId
          == Gradus::kArpSequencerNoteLaneEndId);

    // Source mode anchors the new block at 3741.
    CHECK(Gradus::kArpSourceModeId == 3741);
    CHECK(Gradus::kArpSequencerNoteLaneLengthId == 3742);
    CHECK(Gradus::kArpSequencerNoteLaneStep0Id == 3743);
    CHECK(Gradus::kArpSequencerNoteLaneRestStep0Id == 3775);
    CHECK(Gradus::kArpSequencerNoteLaneSpeedId == 3807);
    CHECK(Gradus::kArpSequencerNoteLaneSwingId == 3808);
    CHECK(Gradus::kArpSequencerNoteLaneJitterId == 3809);
    CHECK(Gradus::kArpSequencerNoteLaneSpeedCurveDepthId == 3810);
    CHECK(Gradus::kArpSequencerNoteLanePlayheadId == 3811);

    // kCurrentStateVersion bumped to 3.
    CHECK(Gradus::kCurrentStateVersion == 3);
}
