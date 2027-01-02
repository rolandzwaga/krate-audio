// =============================================================================
// Preset LOAD path - the browser's double-click seam (Phase 12 hotfix)
// =============================================================================
// Phase 12 shipped 42 factory presets and a harness that proves every one of
// them loads through Processor::setState() - and NOT ONE test drove the path a
// user actually clicks: PresetBrowserView double-click -> PresetManager::
// loadPreset() -> the controller's LOAD PROVIDER. That provider was never
// wired (Controller::initialize built the PresetManager with a null component
// and no callbacks), so loadPreset() failed its first guard, the browser
// stayed open, and no control moved. This TU is the missing seam coverage:
//
//   1. the provider is wired and a browser-shaped loadPreset() call really
//      applies the preset - to the PROCESSOR (full state, via the shared
//      preset load message, applied by the processor's own setState() on the
//      message thread), to the CONTROLLER (setComponentState), and the HOST
//      hears one restartComponent and no performEdit replay (state-path-audit
//      T5);
//   2. an AUTHORED spectral slot survives a save -> load round trip through a
//      real .vstpreset container (the full-fidelity ruling, 2026-08-05);
//   3. the [partials] override table is restored INCLUDING its override bits,
//      and a factory preset (all-zero block) CLEARS stale overrides - the
//      property the per-partial kinds 2/3 cannot express (kind 2 can only SET
//      a pan-override bit, never clear it).
// The save half (the preset is the processor's getState bytes, under a handler
// that does not answer IComponent) is preset_state_paths_test.cpp's probe.
//
// The pair is REAL on both sides: a real Processor (ProcessorFixture) and a
// real Controller, connected controller->processor so sendMessage() lands in
// Processor::notify() exactly as a host's connection proxy would deliver it.
// =============================================================================

#include <catch2/catch_test_macros.hpp>

#include "../seraphis_test_fixture.h"
#include "../preset_test_support.h"

#include "controller/controller.h"
#include "plugin_ids.h"
#include "ui/edit_message.h"

#include <krate/dsp/processors/spectral_state.h>

#include <base/source/fstreamer.h>
#include <public.sdk/source/common/memorystream.h>
#include <public.sdk/source/vst/hosting/hostclasses.h>
#include <public.sdk/source/vst/vstpresetfile.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

using Krate::DSP::SpectralState;
using SeraphisTest::ProcessorFixture;

// -----------------------------------------------------------------------------
// MEMBER-WISE state equality - partial_edit_test.cpp's rule: never memcmp a
// struct of floats (object representation is not value identity).
// -----------------------------------------------------------------------------
[[nodiscard]] bool statesEqual(const SpectralState& a, const SpectralState& b) noexcept {
    return a.ratios == b.ratios && a.amplitudes == b.amplitudes && a.name == b.name
           && a.tiltDbPerOct == b.tiltDbPerOct && a.inharmonicity == b.inharmonicity
           && a.numPartials == b.numPartials;
}

// -----------------------------------------------------------------------------
// Component handler stub: records begin/perform/endEdit and restartComponent.
// Like a real host's handler, it never answers IComponent.
// -----------------------------------------------------------------------------
struct EditRecord {
    enum class Action : std::uint8_t { Begin, Perform, End };
    Action action;
    Steinberg::Vst::ParamID id;
    Steinberg::Vst::ParamValue value;  // meaningful for Perform only
};

class MockComponentHandler final : public Steinberg::Vst::IComponentHandler {
public:
    std::vector<EditRecord> records;
    std::vector<Steinberg::int32> restarts;

    Steinberg::tresult PLUGIN_API beginEdit(Steinberg::Vst::ParamID id) override {
        records.push_back({.action = EditRecord::Action::Begin, .id = id, .value = 0.0});
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API performEdit(Steinberg::Vst::ParamID id,
                                              Steinberg::Vst::ParamValue value) override {
        records.push_back({.action = EditRecord::Action::Perform, .id = id, .value = value});
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API endEdit(Steinberg::Vst::ParamID id) override {
        records.push_back({.action = EditRecord::Action::End, .id = id, .value = 0.0});
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API restartComponent(Steinberg::int32 flags) override {
        restarts.push_back(flags);
        return Steinberg::kResultOk;
    }

    // FUnknown - stack-owned in every test, so ref counts are inert.
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID iid, void** obj) override {
        if (Steinberg::FUnknownPrivate::iidEqual(iid, Steinberg::Vst::IComponentHandler::iid)
            || Steinberg::FUnknownPrivate::iidEqual(iid, Steinberg::FUnknown::iid)) {
            *obj = static_cast<Steinberg::Vst::IComponentHandler*>(this);
            return Steinberg::kResultOk;
        }
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
};

// -----------------------------------------------------------------------------
// The connected pair: real Processor + real Controller, controller's
// sendMessage() delivered straight into Processor::notify().
// -----------------------------------------------------------------------------
struct ConnectedPair {
    ProcessorFixture fx;
    Steinberg::Vst::HostApplication hostApp;
    Seraphis::Controller ctrl;
    MockComponentHandler handler;

    [[nodiscard]] bool up(double sampleRate = 44100.0, Steinberg::int32 blockSize = 512) {
        if (fx.prepare(sampleRate, blockSize) != Steinberg::kResultOk) {
            return false;
        }
        if (ctrl.initialize(&hostApp) != Steinberg::kResultOk) {
            return false;
        }
        ctrl.setComponentHandler(&handler);
        // Controller -> processor, the direction the load provider sends on.
        return ctrl.connect(fx.proc.get()) == Steinberg::kResultOk;
    }

    void down() {
        ctrl.disconnect(fx.proc.get());
        ctrl.terminate();
    }
};

// -----------------------------------------------------------------------------
// Preset plumbing helpers
// -----------------------------------------------------------------------------
[[nodiscard]] Krate::Plugins::PresetInfo infoFor(const std::filesystem::path& path) {
    Krate::Plugins::PresetInfo info;
    info.name = path.stem().string();
    info.subcategory = path.parent_path().filename().string();
    info.path = path;
    info.isFactory = true;
    return info;
}

/// Serialize `proc`'s state into a REAL .vstpreset container on disk.
[[nodiscard]] std::filesystem::path writeTempPreset(Seraphis::Processor& proc,
                                                    const char* fileName) {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "seraphis_preset_load_test";
    fs::create_directories(dir);
    const fs::path path = dir / fileName;

    auto comp = Steinberg::owned(new Steinberg::MemoryStream());
    REQUIRE(proc.getState(comp) == Steinberg::kResultOk);
    REQUIRE(comp->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr) == Steinberg::kResultOk);

    auto* file = Steinberg::Vst::FileStream::open(path.string().c_str(), "wb");
    REQUIRE(file != nullptr);
    const bool saved = Steinberg::Vst::PresetFile::savePreset(
        file, Steinberg::FUID::fromTUID(Seraphis::kProcessorUID), comp);
    file->release();
    REQUIRE(saved);
    return path;
}

/// One authoring edit, byte-for-byte the controller's wire shape - the
/// partial_edit_test.cpp pattern.
void sendEdit(Seraphis::Processor& processor, std::uint8_t kind, std::uint8_t slot,
              std::uint16_t index, float a, float b) {
    auto message = Steinberg::owned(new Steinberg::Vst::HostMessage());
    message->setMessageID(Seraphis::UI::kSeraphisEditMessageId);
    Steinberg::Vst::IAttributeList* attributes = message->getAttributes();
    REQUIRE(attributes != nullptr);
    Seraphis::UI::EditMessage m{};
    m.kind = kind;
    m.slot = slot;
    m.index = index;
    m.a = a;
    m.b = b;
    REQUIRE(attributes->setBinary(Seraphis::UI::kSeraphisEditAttributeId, &m,
                                  static_cast<Steinberg::uint32>(sizeof(m)))
            == Steinberg::kResultOk);
    REQUIRE(processor.notify(message) == Steinberg::kResultOk);
}

/// Dropdown normalized value -> label index, the registration's own rounding.
[[nodiscard]] int dropdownIndex(double normalized, int labelCount) noexcept {
    return static_cast<int>(std::lround(normalized * static_cast<double>(labelCount - 1)));
}

}  // namespace

// =============================================================================
// 1. THE REGRESSION - the browser's own call, end to end
// =============================================================================
TEST_CASE("Seraphis_PresetLoad_BrowserLoadAppliesPresetToHostAndProcessor",
          "[preset_load][phase12]") {
    const auto files = SeraphisTest::allPresetFiles();
    REQUIRE_FALSE(files.empty());
    // A Bells preset: bell states make slot payloads distinctive.
    std::filesystem::path pick = files.front();
    for (const auto& f : files) {
        if (f.parent_path().filename() == "Bells") {
            pick = f;
            break;
        }
    }

    ConnectedPair pair;
    REQUIRE(pair.up());

    // The EXACT call PresetBrowserView::onPresetDoubleClicked makes. Before the
    // fix this returned false ("No component or load provider available") and
    // the browser stayed open.
    Krate::Plugins::PresetManager* manager = pair.ctrl.presetManagerForTest();
    REQUIRE(manager != nullptr);
    const bool loaded = manager->loadPreset(infoFor(pick));
    INFO("loadPreset error: " << manager->getLastError());
    REQUIRE(loaded);

    // --- The HOST hears one restart, no edit replay (state-path-audit T5) -----
    REQUIRE(pair.handler.records.empty());
    REQUIRE(pair.handler.restarts.size() == 1);
    REQUIRE((pair.handler.restarts.front() & Steinberg::Vst::kParamValuesChanged) != 0);

    // --- The CONTROLLER's params match the committed bytes -------------------
    const auto parsed = SeraphisTest::parseVstPreset(pick);
    INFO("parse error: " << parsed.parseError);
    REQUIRE(parsed.parseError.empty());
    SeraphisTest::DecodedPresetState decoded;
    std::string why;
    REQUIRE(SeraphisTest::decodePresetState(parsed.comp, decoded, why));
    SeraphisTest::decodeSpectralPayloads(parsed.comp, decoded.payloads, decoded.payloadDecoded);
    for (int s = 0; s < 4; ++s) {
        REQUIRE(decoded.payloadDecoded[static_cast<std::size_t>(s)]);
        const auto id = static_cast<Steinberg::Vst::ParamID>(Seraphis::kMorphState0Id + s);
        REQUIRE(dropdownIndex(pair.ctrl.getParamNormalized(id),
                              static_cast<int>(Krate::DSP::kSpectralStateCount))
                == decoded.morph.slot[static_cast<std::size_t>(s)].load());
    }

    // --- The PROCESSOR holds the preset's exact payloads (full fidelity) -----
    REQUIRE(pair.fx.processBlock(512) == Steinberg::kResultOk);
    for (int s = 0; s < 4; ++s) {
        INFO("slot " << s);
        REQUIRE(statesEqual(pair.fx.proc->spectralSlotForTest(s),
                            decoded.payloads[static_cast<std::size_t>(s)]));
    }

    pair.down();
}

// =============================================================================
// 2. FULL FIDELITY - an AUTHORED slot survives save -> container -> load
// =============================================================================
TEST_CASE("Seraphis_PresetLoad_AuthoredSlotStateSurvivesRoundTrip",
          "[preset_load][phase12]") {
    // --- Author on processor A ----------------------------------------------
    ProcessorFixture author;
    REQUIRE(author.prepare(44100.0, 512) == Steinberg::kResultOk);
    sendEdit(*author.proc, 1, /*slot*/ 1, /*partial*/ 5, /*ratio*/ 3.21f, /*amp*/ 0.5f);
    sendEdit(*author.proc, 1, /*slot*/ 1, /*partial*/ 9, /*ratio*/ 7.77f, /*amp*/ 0.25f);
    REQUIRE(author.processBlock(512) == Steinberg::kResultOk);
    const SpectralState authored = author.proc->spectralSlotForTest(1);
    // The edit really diverged from every factory state, or this test is vacuous.
    bool matchesAFactoryState = false;
    for (std::size_t i = 0; i < Krate::DSP::kSpectralStateCount; ++i) {
        matchesAFactoryState =
            matchesAFactoryState
            || statesEqual(authored, Krate::DSP::makeFactoryState(
                                         static_cast<Krate::DSP::SpectralStateId>(i)));
    }
    REQUIRE_FALSE(matchesAFactoryState);

    const auto path = writeTempPreset(*author.proc, "authored_roundtrip.vstpreset");

    // --- Load on a FRESH pair through the browser's call ---------------------
    ConnectedPair pair;
    REQUIRE(pair.up());
    Krate::Plugins::PresetManager* manager = pair.ctrl.presetManagerForTest();
    const bool loaded = manager->loadPreset(infoFor(path));
    INFO("loadPreset error: " << manager->getLastError());
    REQUIRE(loaded);

    REQUIRE(pair.fx.processBlock(512) == Steinberg::kResultOk);
    REQUIRE(statesEqual(pair.fx.proc->spectralSlotForTest(1), authored));

    pair.down();
    std::filesystem::remove(path);
}

// =============================================================================
// 3. OVERRIDE BITS - restored by an authored preset, CLEARED by a factory one
// =============================================================================
TEST_CASE("Seraphis_PresetLoad_OverrideBitsRestoredThenClearedByFactoryPreset",
          "[preset_load][phase12]") {
    // --- Author overrides on processor A ------------------------------------
    ProcessorFixture author;
    REQUIRE(author.prepare(44100.0, 512) == Steinberg::kResultOk);
    sendEdit(*author.proc, 2, 0, /*partial*/ 7, /*pan*/ 0.7f, 0.0f);   // pan override
    sendEdit(*author.proc, 3, 0, /*partial*/ 9, /*mask on*/ 1.0f, 0.0f);
    REQUIRE(author.processBlock(512) == Steinberg::kResultOk);
    const auto path = writeTempPreset(*author.proc, "authored_overrides.vstpreset");

    // --- Fresh pair: load the authored preset --------------------------------
    ConnectedPair pair;
    REQUIRE(pair.up());
    Krate::Plugins::PresetManager* manager = pair.ctrl.presetManagerForTest();
    REQUIRE(manager->loadPreset(infoFor(path)));

    pair.fx.proc->setCloudFrameGateForTest(true);
    REQUIRE(pair.fx.processBlock(512) == Steinberg::kResultOk);
    {
        const auto& frame = pair.fx.proc->lastPublishedFrameForTest();
        REQUIRE((frame.overriddenBits & (std::uint64_t{1} << 7)) != 0);
        REQUIRE((frame.maskBits & (std::uint64_t{1} << 9)) != 0);
    }

    // --- Same pair: a partials-free FACTORY preset must CLEAR the overrides --
    // FR-006a (OQ-4 re-ratified YES 2026-08-30): a factory preset's [partials]
    // block equals its DEFINITION, so factory presets may now carry live masks
    // and pans - this section therefore loads a NAMED partials-free preset
    // (Bronze Halo authors no partials), never allPresetFiles().front(), whose
    // sorted-first identity can land on an authored one. "Restored" must mean
    // the BITS too, not just the values: kind 2 can only set a pan-override
    // bit, so a load path built from the per-partial kinds would leave bit 7
    // stuck forever.
    const std::filesystem::path partialsFree =
        SeraphisTest::factoryPresetRoot() / "Bells" / "Bronze Halo.vstpreset";
    REQUIRE(std::filesystem::exists(partialsFree));
    REQUIRE(manager->loadPreset(infoFor(partialsFree)));
    REQUIRE(pair.fx.processBlock(512) == Steinberg::kResultOk);
    {
        const auto& frame = pair.fx.proc->lastPublishedFrameForTest();
        REQUIRE(frame.overriddenBits == 0);
        REQUIRE(frame.maskBits == 0);
    }

    pair.down();
    std::filesystem::remove(path);
}

// =============================================================================
// 3b. F6 (specs/state-path-audit T6): a browser load and a host load of the
//     same bytes must leave the processor holding the same edited slots
// =============================================================================
// Host load = Processor::setState() only, no parameter changes. Browser load =
// loadComponentStateWithNotify().
//
// CONFIRMED (T6, 2026-11-30), when a block ran between the load and the
// replayed edits: the browser load used to replay every parameter through
// performEdit, the host delivered those edits to process() later, and the slot
// dropdowns 409-412 among them re-seeded the four slots from the factory states
// over the edited payloads setState() had loaded (the handoff was consumed and
// the force-push had reset lastPushedSlotStateId_ to -1). getState() still wrote
// the edited payloads (it serializes the message-thread authoring mirror), so
// the F5 byte check below passed while the audio side played factory states.
// T5 removed the replay: the browser load sends no edits at all, in either
// ordering.
TEST_CASE("Seraphis_PresetLoad_BrowserLoadKeepsEditedSlotsLikeHostLoad",
          "[preset_load][state-paths]") {
    // --- Author all four slots on processor A --------------------------------
    // The slot dropdowns move OFF their defaults first: refreshSpectralSlotFromFactory()
    // re-seeds a slot only when its dropdown index differs from the last one it
    // pushed, so a preset on the default dropdowns, loaded into a default
    // processor, would never reach the suspected path.
    constexpr int kStateCount = static_cast<int>(Krate::DSP::kSpectralStateCount);
    ProcessorFixture author;
    REQUIRE(author.prepare(44100.0, 512) == Steinberg::kResultOk);
    std::array<double, 4> presetDropdowns{};
    {
        Seraphis::Controller defaults;
        Steinberg::Vst::HostApplication defaultsHost;
        REQUIRE(defaults.initialize(&defaultsHost) == Steinberg::kResultOk);
        for (int s = 0; s < 4; ++s) {
            const auto id = static_cast<Steinberg::Vst::ParamID>(Seraphis::kMorphState0Id + s);
            const int defaultIndex = dropdownIndex(defaults.getParamNormalized(id), kStateCount);
            const int index = (defaultIndex + 1 + s) % kStateCount;
            REQUIRE(index != defaultIndex);
            presetDropdowns[static_cast<std::size_t>(s)] =
                static_cast<double>(index) / static_cast<double>(kStateCount - 1);
            author.setParam(id, presetDropdowns[static_cast<std::size_t>(s)]);
        }
        defaults.terminate();
    }
    REQUIRE(author.processBlock(512) == Steinberg::kResultOk);
    for (std::uint8_t s = 0; s < 4; ++s) {
        sendEdit(*author.proc, 1, s, /*partial*/ 5, /*ratio*/ 3.21f + static_cast<float>(s), /*amp*/ 0.5f);
        sendEdit(*author.proc, 1, s, /*partial*/ 9, /*ratio*/ 7.77f + static_cast<float>(s), /*amp*/ 0.25f);
    }
    REQUIRE(author.processBlock(512) == Steinberg::kResultOk);
    std::array<SpectralState, 4> authored{};
    for (int s = 0; s < 4; ++s) {
        authored[static_cast<std::size_t>(s)] = author.proc->spectralSlotForTest(s);
        bool matchesAFactoryState = false;
        for (std::size_t i = 0; i < Krate::DSP::kSpectralStateCount; ++i) {
            matchesAFactoryState = matchesAFactoryState
                                   || statesEqual(authored[static_cast<std::size_t>(s)],
                                                  Krate::DSP::makeFactoryState(
                                                      static_cast<Krate::DSP::SpectralStateId>(i)));
        }
        INFO("slot " << s);
        REQUIRE_FALSE(matchesAFactoryState);  // or the comparison below proves nothing
    }
    auto presetBytes = Steinberg::owned(new Steinberg::MemoryStream());
    REQUIRE(author.proc->getState(presetBytes) == Steinberg::kResultOk);

    // --- Host load: setState only, one block --------------------------------
    ProcessorFixture host;
    REQUIRE(host.prepare(44100.0, 512) == Steinberg::kResultOk);
    REQUIRE(presetBytes->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr) == Steinberg::kResultOk);
    REQUIRE(host.proc->setState(presetBytes) == Steinberg::kResultOk);
    REQUIRE(host.processBlock(512) == Steinberg::kResultOk);

    // --- Browser load: the provider. It sends the host no edits, so nothing
    //     reaches process() as a parameter change (T5) ----------------------
    ConnectedPair pair;
    REQUIRE(pair.up());
    pair.handler.records.clear();
    REQUIRE(presetBytes->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr) == Steinberg::kResultOk);
    REQUIRE(pair.ctrl.loadComponentStateWithNotify(presetBytes));
    REQUIRE(pair.handler.records.empty());
    for (int s = 0; s < 4; ++s) {  // the controller mirrors the preset's dropdowns
        const auto id = static_cast<Steinberg::Vst::ParamID>(Seraphis::kMorphState0Id + s);
        INFO("slot dropdown " << id);
        REQUIRE(dropdownIndex(pair.ctrl.getParamNormalized(id), kStateCount)
                == dropdownIndex(presetDropdowns[static_cast<std::size_t>(s)], kStateCount));
    }
    REQUIRE(pair.fx.processBlock(512) == Steinberg::kResultOk);
    REQUIRE(pair.fx.processBlock(512) == Steinberg::kResultOk);  // let any staged slot push land

    // --- F6: the edited slots survive both loads -----------------------------
    for (int s = 0; s < 4; ++s) {
        INFO("slot " << s);
        CHECK(statesEqual(host.proc->spectralSlotForTest(s), authored[static_cast<std::size_t>(s)]));
        CHECK(statesEqual(pair.fx.proc->spectralSlotForTest(s), authored[static_cast<std::size_t>(s)]));
    }

    // --- F5: both loads leave the processor with the same state bytes --------
    auto hostState = Steinberg::owned(new Steinberg::MemoryStream());
    auto browserState = Steinberg::owned(new Steinberg::MemoryStream());
    REQUIRE(host.proc->getState(hostState) == Steinberg::kResultOk);
    REQUIRE(pair.fx.proc->getState(browserState) == Steinberg::kResultOk);
    REQUIRE(hostState->getSize() == browserState->getSize());
    CHECK(std::memcmp(hostState->getData(), browserState->getData(),
                      static_cast<std::size_t>(hostState->getSize()))
          == 0);

    pair.down();
}

// =============================================================================
// 4. A LOAD UNDER SOUND DOES NOT CLICK (Seraphis audit T1.3 and T1.11)
// =============================================================================
// No VST3 host silences notes for setState(), and the reverb tail always
// outlives a preset change. The click measure is the largest second difference
// |x[n] - 2x[n-1] + x[n-2]| of the pre-output tap: in the 50 ms after the load
// (which spans the 23 ms latency) against the larger of its maximum in the 1 s
// before and in 0.5 to 2 s after, i.e. against the music on both sides.
namespace {

struct LoadUnderSound {
    static constexpr double kRate = 48000.0;
    static constexpr Steinberg::int32 kBlock = 512;
    static constexpr double kAfterSeconds = 2.2;

    ProcessorFixture fx;
    std::array<std::vector<float>, 2> tap;  // the pre-output tap, left and right

    void renderSeconds(double seconds) {
        const auto blocks = static_cast<std::size_t>(std::ceil(seconds * kRate / kBlock));
        for (std::size_t b = 0; b < blocks; ++b) {
            REQUIRE(fx.processBlock(kBlock) == Steinberg::kResultOk);
            // NOLINTNEXTLINE(misc-confusable-identifiers): the other name is the template parameter I of the SDK's smart pointers
            const auto l = fx.proc->preOutputTapLForTest();
            const auto r = fx.proc->preOutputTapRForTest();
            REQUIRE(l.size() == static_cast<std::size_t>(kBlock));
            REQUIRE(r.size() == static_cast<std::size_t>(kBlock));
            tap[0].insert(tap[0].end(), l.begin(), l.end());
            tap[1].insert(tap[1].end(), r.begin(), r.end());
        }
    }

    void notes(Steinberg::uint16 type) {
        for (const Steinberg::int16 pitch : {48, 55, 60, 64}) {
            fx.pushEvent(type, pitch, 0.8f);
        }
    }

    // NOLINTNEXTLINE(readability-make-member-function-const): it loads a state into the processor
    void load(const std::vector<std::uint8_t>& comp) {
        std::vector<std::uint8_t> bytes = comp;  // MemoryStream wants a mutable pointer
        auto stream = Steinberg::owned(new Steinberg::MemoryStream(
            bytes.data(), static_cast<Steinberg::TSize>(bytes.size())));
        REQUIRE(fx.proc->setState(stream) == Steinberg::kResultOk);
    }

    /// The largest second difference over [from, to) seconds around sample `origin`.
    [[nodiscard]] double steepest(std::size_t channel, std::size_t origin, double from,
                                  double to) const {
        const std::vector<float>& x = tap[channel];
        const auto at = [&](double seconds) {
            return static_cast<std::size_t>(static_cast<double>(origin) + seconds * kRate);
        };
        REQUIRE(at(to) <= x.size());
        double worst = 0.0;
        for (std::size_t i = std::max<std::size_t>(at(from), 2); i < at(to); ++i) {
            const double d2 = static_cast<double>(x[i]) - 2.0 * static_cast<double>(x[i - 1])
                              + static_cast<double>(x[i - 2]);
            worst = std::max(worst, std::abs(d2));
        }
        return worst;
    }

    /// Asserts the load at sample `loadAt` stays below 2x the sound around it.
    void checkNoClick(std::size_t loadAt) const {
        for (std::size_t ch = 0; ch < tap.size(); ++ch) {
            const double after = steepest(ch, loadAt, 0.0, 0.05);
            const double around =
                std::max(steepest(ch, loadAt, -1.0, 0.0), steepest(ch, loadAt, 0.5, 2.0));
            REQUIRE(around > 0.0);
            INFO((ch == 0 ? "left" : "right")
                 << ": largest second difference in the 50 ms after the load " << after
                 << ", around it " << around << ", ratio " << after / around);
            CHECK(after < 2.0 * around);
        }
    }
};

[[nodiscard]] std::vector<std::uint8_t> factoryComp(const char* category, const char* name) {
    const auto preset = SeraphisTest::parseVstPreset(
        SeraphisTest::factoryPresetRoot() / category / (std::string(name) + ".vstpreset"));
    INFO(name << ": " << preset.parseError);
    REQUIRE(preset.parseError.empty());
    REQUIRE(preset.comp.size() == SeraphisTest::kSeraphisStateBytes);
    return preset.comp;
}

}  // namespace

// T1.3, SER-F201: the same preset with another Seed, over a held chord. Setting
// the seed of a sounding cloud redrew the phases of all 64 partials at once.
TEST_CASE("Seraphis_PresetLoad_SeedChangeUnderHeldChordDoesNotClick", "[preset_load][.][parked]") {
    constexpr std::size_t kSeedIndexOffset = 36;  // [version] 4 + [global] 12 + [macro] 20
    std::vector<std::uint8_t> comp = factoryComp("Drones", "Deep Well");
    std::uint32_t seedIndex = 0;
    REQUIRE(SeraphisTest::detail::readLE32(comp, kSeedIndexOffset, seedIndex));
    REQUIRE(seedIndex == 4u);

    LoadUnderSound render;
    REQUIRE(render.fx.prepare(LoadUnderSound::kRate, LoadUnderSound::kBlock) == Steinberg::kResultOk);
    render.load(comp);
    render.renderSeconds(1.0);
    render.notes(Steinberg::Vst::Event::kNoteOnEvent);
    render.renderSeconds(8.0);

    comp[kSeedIndexOffset] = 15u;  // little-endian int32 4 -> 15, nothing else
    const std::size_t loadAt = render.tap[0].size();
    render.load(comp);
    render.renderSeconds(LoadUnderSound::kAfterSeconds);
    render.checkNoClick(loadAt);
}

// T1.11, SER-F203: only the reverb tail still rings when the next state loads. A
// new Seed restarts the breath curve, a new Breath depth rescales it, and either
// went unsmoothed into the length of every delay line.
//
// Blue Hour with a 50 ms release, 20 s of decay and a fully wet reverb, and loads
// that change one word: the audit's own isolated case (13.9x for the seed, 6.6x
// and 10.4x for the depth). NOT the pair Stone Circle to Warm Static (9.4x),
// because that one also loads a smaller room: Size glides from 0.9 to 0.5 over
// 300 ms and sweeps the tail (second difference 0.084 for the Size word alone,
// breath untouched). Today the breath holds the lines at their cap for the 50 ms
// read here and so hides the sweep; without the breath in Size it shows at once.
TEST_CASE("Seraphis_PresetLoad_ReverbTailDoesNotPop", "[preset_load][.][parked]") {
    constexpr std::size_t kSeedIndexOffset = 36;       // [version] 4 + [global] 12 + [macro] 20
    constexpr std::size_t kSizeBreathDepthOffset = 2516;  // the 15th float of [aether] at 2460

    std::vector<std::uint8_t> ringing;  // what a user saves after turning the three knobs
    {
        LoadUnderSound author;
        REQUIRE(author.fx.prepare(LoadUnderSound::kRate, LoadUnderSound::kBlock)
                == Steinberg::kResultOk);
        author.load(factoryComp("Pads", "Blue Hour"));
        author.fx.setParam(Seraphis::kEnvReleaseMsId, std::log10(50.0) / 4.0);  // log [1, 1e4] ms
        author.fx.setParam(Seraphis::kAetherDecayId, std::log(40.0) / std::log(120.0));  // 20 s
        author.fx.setParam(Seraphis::kAetherMixId, 1.0);
        author.renderSeconds(0.1);
        auto stream = Steinberg::owned(new Steinberg::MemoryStream());
        REQUIRE(author.fx.proc->getState(stream) == Steinberg::kResultOk);
        const auto* bytes = reinterpret_cast<const std::uint8_t*>(stream->getData());
        ringing.assign(bytes, bytes + stream->getSize());
    }
    std::uint32_t seedIndex = 0;
    float storedDepth = 0.0f;
    REQUIRE(SeraphisTest::detail::readLE32(ringing, kSeedIndexOffset, seedIndex));
    REQUIRE(seedIndex < 16u);
    std::memcpy(&storedDepth, ringing.data() + kSizeBreathDepthOffset, sizeof(storedDepth));
    REQUIRE(storedDepth == 0.2f);

    const auto withDepth = [&ringing](float depth) {
        std::vector<std::uint8_t> comp = ringing;
        std::memcpy(comp.data() + kSizeBreathDepthOffset, &depth, sizeof(depth));
        return comp;
    };
    std::vector<std::uint8_t> otherSeed = ringing;
    otherSeed[kSeedIndexOffset] = static_cast<std::uint8_t>((seedIndex + 11u) % 16u);

    struct Load {
        const char* what;
        std::vector<std::uint8_t> comp;
    };
    for (const Load& next : {Load{.what = "another Seed", .comp = otherSeed},
                             Load{.what = "Breath depth 0.2 to 0.8", .comp = withDepth(0.8f)},
                             Load{.what = "Breath depth 0.2 to 0", .comp = withDepth(0.0f)}}) {
        INFO("the load changes: " << next.what);
        LoadUnderSound render;
        REQUIRE(render.fx.prepare(LoadUnderSound::kRate, LoadUnderSound::kBlock)
                == Steinberg::kResultOk);
        render.load(ringing);
        render.notes(Steinberg::Vst::Event::kNoteOnEvent);
        render.renderSeconds(6.0);
        render.notes(Steinberg::Vst::Event::kNoteOffEvent);
        render.renderSeconds(2.0);

        const std::size_t loadAt = render.tap[0].size();
        render.load(next.comp);
        render.renderSeconds(LoadUnderSound::kAfterSeconds);
        render.checkNoClick(loadAt);
    }
}

}} // namespace KRATE_UNITY_ID
