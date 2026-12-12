#pragma once

// ==============================================================================
// Preset state paths probe (specs/state-path-audit T8 part A)
// ==============================================================================
// Every plugin has ONE state writer (Processor::getState) and ONE apply path
// (Processor::setState), for host state and presets alike. This probe proves it
// with the plugin's real Controller and Processor, under a host component
// handler that does NOT answer IComponent (as real hosts build it, report F1):
//
//   1. One writer. A preset saved through the plugin's PresetManager holds a
//      Comp chunk byte-identical to Processor::getState, with the processor's
//      state reply delivered at once and delivered later.
//   2. No empty files. A save whose state request cannot reach the processor
//      leaves no file; an overwrite that fails keeps the old bytes.
//   3. One apply path. A preset-browser load and a host load of the same bytes
//      leave the processor with identical getState bytes, and the browser load
//      records zero performEdit / beginEdit calls. The host's parameter queue
//      from the browser load is delivered in both orders a host can produce:
//      in the first block after the load, and after one block has already run
//      (the audio thread keeps running while a controller replays edits).
//      getState equality alone cannot see every second apply: Seraphis's
//      getState serializes its message-thread mirror, so its factory re-seed
//      of the audio-side slots (report F6, found by T6) leaves the bytes
//      equal. A plugin with such state passes checkAudioSideEqual, which runs
//      for both orders.
//   4. One controller parser. After either load, every normalized parameter
//      value on the controller is identical.
//   5. Move C, a load is saved at once (block-rate T4.12). getState called
//      right after setState, with no process() in between, returns the state
//      just loaded: from a processor that has played (C1), with a parameter
//      value a zero-length call left pending (C2), and deactivated (C3). A
//      host may save straight after a load (offline, transport stopped, the
//      plugin deactivated).
//
// Sub-presets (Membrum kit / pad, Ruinae arp-only) have their own formats; their
// plugins test them separately. tools/lint-plugin-state-paths.js requires every
// plugin to call checkPresetStatePaths.
//
// Usage, in a plugin's test TU:
//   Krate::TestSupport::PresetStatePathsHooks<MyPlugin::Controller, MyPlugin::Processor> hooks;
//   hooks.presetManager = [](MyPlugin::Controller& c, const fs::path& user, const fs::path& factory) {
//       return c.presetManagerForTest(user, factory); };
//   Krate::TestSupport::checkPresetStatePaths(hooks);
// ==============================================================================

#include "preset/preset_manager.h"

#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/vstpresetfile.h"

#include "process_allocation_probe.h"
#include "vst_event_list.h"
#include "vst_param_changes.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace Krate::TestSupport {

template <typename Controller, typename Processor>
struct PresetStatePathsHooks {
    /// The controller's preset manager, pointed at the probe's temporary user and factory directories (the probe
    /// never writes to the real preset folders).
    std::function<Krate::Plugins::PresetManager*(Controller&, const std::filesystem::path& userDir,
                                                 const std::filesystem::path& factoryDir)>
        presetManager;
    /// Optional: parameters the state randomizer must leave at their defaults.
    std::function<bool(Steinberg::Vst::ParamID)> skipParam;
    /// Optional: state the processor holds outside getState's bytes (Seraphis: the audio-side spectral slots), checked
    /// after both loads (browser-loaded processor first).
    std::function<void(Processor& browserLoaded, Processor& hostLoaded)> checkAudioSideEqual;
    /// Optional: blanks identity bytes that name the processor rather than the patch (Disrumpo's instance ID,
    /// which a host load adopts and a browser load keeps), before the browser-load vs host-load comparison.
    std::function<void(std::string& state)> normalizeStateForCompare;
    /// Optional: maps a saved preset's Comp chunk to the getState bytes it must equal (Membrum: a kit preset also
    /// carries the session fields getState leaves out). Applied to the saved chunk in the one-writer checks.
    std::function<void(std::string& chunk)> normalizePresetChunk;
    double sampleRate = 48000.0;
    Steinberg::int32 blockSize = 256;
    std::uint32_t seed = 0x5EED5A7E;
    /// Switched on by a plugin whose Processor delivers through Krate::Plugins::BlockAutomation (its block-rate
    /// adoption step 3, specs/block-rate-audit design 2.3): two more moves run after checks 3 + 4. Move A: a parameter
    /// flushed in a zero-length call with no audio is in the next getState. Move B: a point, then setState, then audio
    /// leaves the loaded value standing.
    bool blockAutomationMoves = false;
};

namespace PresetStatePathsDetail {

/// The host's component handler as real hosts build it: IComponentHandler and IComponentHandler2, never IComponent.
class Handler final : public Steinberg::Vst::IComponentHandler, public Steinberg::Vst::IComponentHandler2 {
public:
    struct Edit {
        Steinberg::Vst::ParamID id;
        Steinberg::Vst::ParamValue value;
    };
    std::vector<Edit> performs;
    int begins = 0;
    std::vector<Steinberg::int32> restarts;
    std::vector<Steinberg::TBool> dirtyCalls;

    Steinberg::tresult PLUGIN_API beginEdit(Steinberg::Vst::ParamID) override {
        ++begins;
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API performEdit(Steinberg::Vst::ParamID id, Steinberg::Vst::ParamValue value) override {
        performs.push_back({id, value});
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API endEdit(Steinberg::Vst::ParamID) override { return Steinberg::kResultOk; }
    Steinberg::tresult PLUGIN_API restartComponent(Steinberg::int32 flags) override {
        restarts.push_back(flags);
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API setDirty(Steinberg::TBool state) override {
        dirtyCalls.push_back(state);
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API requestOpenEditor(Steinberg::FIDString) override { return Steinberg::kResultOk; }
    Steinberg::tresult PLUGIN_API startGroupEdit() override { return Steinberg::kResultOk; }
    Steinberg::tresult PLUGIN_API finishGroupEdit() override { return Steinberg::kResultOk; }

    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID iid, void** obj) override {
        if (Steinberg::FUnknownPrivate::iidEqual(iid, Steinberg::Vst::IComponentHandler::iid) ||
            Steinberg::FUnknownPrivate::iidEqual(iid, Steinberg::FUnknown::iid)) {
            *obj = static_cast<Steinberg::Vst::IComponentHandler*>(this);
            return Steinberg::kResultOk;
        }
        if (Steinberg::FUnknownPrivate::iidEqual(iid, Steinberg::Vst::IComponentHandler2::iid)) {
            *obj = static_cast<Steinberg::Vst::IComponentHandler2*>(this);
            return Steinberg::kResultOk;
        }
        *obj = nullptr;  // in particular NOT IComponent (report F1)
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
};

/// Holds every message until deliver(): a host whose connection proxy delivers notify() later.
class QueuedConnection final : public Steinberg::Vst::IConnectionPoint {
public:
    Steinberg::Vst::IConnectionPoint* target = nullptr;

    Steinberg::tresult PLUGIN_API connect(Steinberg::Vst::IConnectionPoint*) override { return Steinberg::kResultOk; }
    Steinberg::tresult PLUGIN_API disconnect(Steinberg::Vst::IConnectionPoint*) override {
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override {
        queued_.emplace_back(message);
        return Steinberg::kResultOk;
    }
    [[nodiscard]] std::size_t pending() const { return queued_.size(); }
    void deliver() {
        auto messages = std::move(queued_);
        queued_.clear();
        for (auto& m : messages) {
            target->notify(m);
        }
    }

    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID, void** obj) override {
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }

private:
    std::vector<Steinberg::IPtr<Steinberg::Vst::IMessage>> queued_;
};

/// A unique temporary directory with user/ and factory/ inside, removed on destruction.
class TempPresetDirs {
public:
    TempPresetDirs() {
        std::random_device rd;
        std::ostringstream name;
        name << "krate_state_paths_probe_" << std::uniform_int_distribution<>(100000, 999999)(rd);
        root_ = std::filesystem::temp_directory_path() / name.str();
        std::filesystem::create_directories(root_ / "user");
        std::filesystem::create_directories(root_ / "factory");
    }
    ~TempPresetDirs() {
        std::error_code ec;
        std::filesystem::remove_all(root_, ec);
    }
    TempPresetDirs(const TempPresetDirs&) = delete;
    TempPresetDirs& operator=(const TempPresetDirs&) = delete;
    TempPresetDirs(TempPresetDirs&&) = delete;
    TempPresetDirs& operator=(TempPresetDirs&&) = delete;

    [[nodiscard]] std::filesystem::path user() const { return root_ / "user"; }
    [[nodiscard]] std::filesystem::path factory() const { return root_ / "factory"; }

private:
    std::filesystem::path root_;
};

inline std::string bytesOf(Steinberg::MemoryStream& stream) {
    return {stream.getData(), static_cast<std::size_t>(stream.getSize())};
}

inline std::vector<char> readFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// The Comp chunk of a .vstpreset file (empty when it has none).
inline std::string componentChunkOf(const std::filesystem::path& path) {
    auto* stream = Steinberg::Vst::FileStream::open(path.string().c_str(), "rb");
    REQUIRE(stream != nullptr);
    std::string bytes;
    {
        Steinberg::Vst::PresetFile file(stream);
        if (file.readChunkList() && file.seekToComponentState()) {
            if (const auto* entry = file.getEntry(Steinberg::Vst::kComponentState)) {
                bytes.resize(static_cast<std::size_t>(entry->size));
                Steinberg::int32 got = 0;
                stream->read(bytes.data(), static_cast<Steinberg::int32>(entry->size), &got);
                bytes.resize(static_cast<std::size_t>(got < 0 ? 0 : got));
            }
        }
    }
    stream->release();
    return bytes;
}

inline Steinberg::IPtr<Steinberg::MemoryStream> streamOf(std::string bytes) {
    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    Steinberg::int32 written = 0;
    stream->write(bytes.data(), static_cast<Steinberg::int32>(bytes.size()), &written);
    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    return stream;
}

/// A real Processor + Controller pair, connected as a host connects them, the processor -> controller direction
/// either direct or through a QueuedConnection.
template <typename Controller, typename Processor>
class Instance {
public:
    Instance(const PresetStatePathsHooks<Controller, Processor>& hooks, bool lateReplies)
        : hooks_(hooks), late_(lateReplies) {
        REQUIRE(proc->initialize(&host) == Steinberg::kResultOk);
        activateBuses(true);
        Steinberg::Vst::ProcessSetup setup{};
        setup.processMode = Steinberg::Vst::kRealtime;
        setup.symbolicSampleSize = Steinberg::Vst::kSample32;
        setup.maxSamplesPerBlock = hooks.blockSize;
        setup.sampleRate = hooks.sampleRate;
        REQUIRE(proc->setupProcessing(setup) == Steinberg::kResultOk);
        REQUIRE(proc->setActive(true) == Steinberg::kResultOk);
        proc->setProcessing(true);

        REQUIRE(ctrl->initialize(&host) == Steinberg::kResultOk);
        ctrl->setComponentHandler(&handler);
        queue.target = ctrl.get();
        REQUIRE(ctrl->connect(proc.get()) == Steinberg::kResultOk);
        REQUIRE(proc->connect(late_ ? static_cast<Steinberg::Vst::IConnectionPoint*>(&queue)
                                    : static_cast<Steinberg::Vst::IConnectionPoint*>(ctrl.get())) ==
                Steinberg::kResultOk);

        // A host hands the controller the processor's state after creating the pair.
        ctrl->setComponentState(streamOf(getState()));
    }
    ~Instance() {
        proc->setProcessing(false);
        proc->setActive(false);
        ctrl->disconnect(proc.get());
        proc->disconnect(late_ ? static_cast<Steinberg::Vst::IConnectionPoint*>(&queue)
                               : static_cast<Steinberg::Vst::IConnectionPoint*>(ctrl.get()));
        ctrl->setComponentHandler(nullptr);
        ctrl->terminate();
        proc->terminate();
    }
    Instance(const Instance&) = delete;
    Instance& operator=(const Instance&) = delete;
    Instance(Instance&&) = delete;
    Instance& operator=(Instance&&) = delete;

    [[nodiscard]] std::string getState() {
        auto stream = Steinberg::owned(new Steinberg::MemoryStream());
        REQUIRE(proc->getState(stream) == Steinberg::kResultOk);
        return bytesOf(*stream);
    }

    /// One block of silence through every audio bus, with @p changes as the host's parameter queue.
    void processBlock(Krate::Test::ParameterChanges& changes) { processBlock(changes, hooks_.blockSize); }

    /// One block of @p n samples of silence (0: a zero-length call), with @p changes as the host's parameter queue:
    /// multi-point queues with offsets (ProcessAllocationDetail::Changes) for the BlockAutomation moves.
    void processBlock(Steinberg::Vst::IParameterChanges& changes, Steinberg::int32 n) {
        std::vector<std::vector<float>> storage;
        std::vector<std::vector<float*>> channelPtrs;
        std::vector<Steinberg::Vst::AudioBusBuffers> ins = buses(Steinberg::Vst::kInput, n, storage, channelPtrs);
        std::vector<Steinberg::Vst::AudioBusBuffers> outs = buses(Steinberg::Vst::kOutput, n, storage, channelPtrs);

        Krate::Test::EventList events;
        Steinberg::Vst::ProcessContext context{};
        context.sampleRate = hooks_.sampleRate;
        context.tempo = 120.0;
        context.timeSigNumerator = 4;
        context.timeSigDenominator = 4;
        context.state = Steinberg::Vst::ProcessContext::kTempoValid | Steinberg::Vst::ProcessContext::kTimeSigValid;

        Steinberg::Vst::ProcessData data{};
        data.processMode = Steinberg::Vst::kRealtime;
        data.symbolicSampleSize = Steinberg::Vst::kSample32;
        data.numSamples = n;
        data.numInputs = static_cast<Steinberg::int32>(ins.size());
        data.inputs = ins.empty() ? nullptr : ins.data();
        data.numOutputs = static_cast<Steinberg::int32>(outs.size());
        data.outputs = outs.empty() ? nullptr : outs.data();
        data.inputParameterChanges = &changes;
        data.inputEvents = &events;
        data.processContext = &context;
        REQUIRE(proc->process(data) == Steinberg::kResultOk);
    }

    void processBlock() {
        Krate::Test::ParameterChanges none;
        processBlock(none);
    }

    /// Moves every parameter the hooks allow to a seeded random value, on the processor (through one block, as host
    /// automation) and on the controller, so getState is far from the defaults.
    void randomize(std::uint32_t seed) {
        std::mt19937 rng(seed);
        std::uniform_real_distribution<double> unit(0.0, 1.0);
        Krate::Test::ParameterChanges changes;
        const Steinberg::int32 count = ctrl->getParameterCount();
        for (Steinberg::int32 i = 0; i < count; ++i) {
            Steinberg::Vst::ParameterInfo info{};
            if (ctrl->getParameterInfo(i, info) != Steinberg::kResultOk) {
                continue;
            }
            if ((info.flags & (Steinberg::Vst::ParameterInfo::kIsReadOnly |
                               Steinberg::Vst::ParameterInfo::kIsProgramChange |
                               Steinberg::Vst::ParameterInfo::kIsBypass)) != 0) {
                continue;
            }
            if (hooks_.skipParam && hooks_.skipParam(info.id)) {
                continue;
            }
            double value = unit(rng);
            if (info.stepCount > 0) {
                value = std::round(value * info.stepCount) / static_cast<double>(info.stepCount);
            }
            changes.addChange(info.id, value);
            ctrl->setParamNormalized(info.id, value);
        }
        processBlock(changes);
        processBlock();
    }

    /// Every parameter whose normalized value differs from @p other's: "<id>: <mine> vs <theirs>".
    [[nodiscard]] std::vector<std::string> parameterDifferences(Instance& other) {
        std::vector<std::string> lines;
        const Steinberg::int32 count = ctrl->getParameterCount();
        for (Steinberg::int32 i = 0; i < count; ++i) {
            Steinberg::Vst::ParameterInfo info{};
            if (ctrl->getParameterInfo(i, info) != Steinberg::kResultOk) {
                continue;
            }
            const double mine = ctrl->getParamNormalized(info.id);
            const double theirs = other.ctrl->getParamNormalized(info.id);
            if (mine != theirs) {
                char line[128];
                std::snprintf(line, sizeof(line), "%u: %.9f vs %.9f", static_cast<unsigned>(info.id), mine, theirs);
                lines.emplace_back(line);
            }
        }
        return lines;
    }

    Steinberg::Vst::HostApplication host;
    std::unique_ptr<Processor> proc = std::make_unique<Processor>();
    std::unique_ptr<Controller> ctrl = std::make_unique<Controller>();
    Handler handler;
    QueuedConnection queue;

private:
    void activateBuses(bool on) {
        for (const auto type : {Steinberg::Vst::kAudio, Steinberg::Vst::kEvent}) {
            for (const auto dir : {Steinberg::Vst::kInput, Steinberg::Vst::kOutput}) {
                const Steinberg::int32 count = proc->getBusCount(type, dir);
                for (Steinberg::int32 b = 0; b < count; ++b) {
                    proc->activateBus(type, dir, b, on);
                }
            }
        }
    }

    std::vector<Steinberg::Vst::AudioBusBuffers> buses(Steinberg::Vst::BusDirection dir, Steinberg::int32 n,
                                                       std::vector<std::vector<float>>& storage,
                                                       std::vector<std::vector<float*>>& channelPtrs) {
        std::vector<Steinberg::Vst::AudioBusBuffers> result;
        const Steinberg::int32 count = proc->getBusCount(Steinberg::Vst::kAudio, dir);
        storage.reserve(storage.size() + 64);
        channelPtrs.reserve(channelPtrs.size() + 16);
        for (Steinberg::int32 b = 0; b < count; ++b) {
            Steinberg::Vst::BusInfo info{};
            proc->getBusInfo(Steinberg::Vst::kAudio, dir, b, info);
            std::vector<float*> ptrs;
            for (Steinberg::int32 c = 0; c < info.channelCount; ++c) {
                storage.emplace_back(static_cast<std::size_t>(n), 0.0f);
                ptrs.push_back(storage.back().data());
            }
            channelPtrs.push_back(std::move(ptrs));
            Steinberg::Vst::AudioBusBuffers bus{};
            bus.numChannels = info.channelCount;
            bus.channelBuffers32 = channelPtrs.back().empty() ? nullptr : channelPtrs.back().data();
            result.push_back(bus);
        }
        return result;
    }

    const PresetStatePathsHooks<Controller, Processor>& hooks_;
    bool late_;
};

}  // namespace PresetStatePathsDetail

/// Runs checks 1-4 (see the banner) on the plugin's real Controller and Processor.
template <typename Controller, typename Processor>
void checkPresetStatePaths(const PresetStatePathsHooks<Controller, Processor>& hooks) {
    using namespace PresetStatePathsDetail;
    REQUIRE(hooks.presetManager);
    const TempPresetDirs dirs;

    // --- 1. One writer, the state reply delivered at once ---------------------------------------------------------
    std::filesystem::path savedPath;
    std::string savedState;
    {
        Instance<Controller, Processor> a(hooks, /*lateReplies*/ false);
        a.randomize(hooks.seed);
        Krate::Plugins::PresetManager* manager = hooks.presetManager(*a.ctrl, dirs.user(), dirs.factory());
        REQUIRE(manager != nullptr);
        REQUIRE_FALSE(manager->getConfig().subcategoryNames.empty());
        const std::string sub = manager->getConfig().subcategoryNames.front();

        const bool saved = manager->savePreset("Probe Immediate", sub);
        INFO("savePreset error: " << manager->getLastError());
        REQUIRE(saved);
        savedPath = dirs.user() / sub / "Probe Immediate.vstpreset";
        savedState = a.getState();
        INFO("one writer: the preset's Comp chunk must be Processor::getState's bytes");
        std::string chunk = componentChunkOf(savedPath);
        if (hooks.normalizePresetChunk) {
            hooks.normalizePresetChunk(chunk);
        }
        CHECK(chunk == savedState);

        // --- 2. No empty files: the state request cannot reach the processor ----------------------------------------
        const std::vector<char> before = readFile(savedPath);
        a.ctrl->disconnect(a.proc.get());
        CHECK_FALSE(manager->savePreset("Probe Unreachable", sub));
        CHECK_FALSE(std::filesystem::exists(dirs.user() / sub / "Probe Unreachable.vstpreset"));
        const auto list = manager->scanPresets();
        const Krate::Plugins::PresetInfo* mine = nullptr;
        for (const auto& p : list) {
            if (p.path == savedPath) {
                mine = &p;
            }
        }
        REQUIRE(mine != nullptr);
        CHECK_FALSE(manager->overwritePreset(*mine));
        CHECK(readFile(savedPath) == before);
        REQUIRE(a.ctrl->connect(a.proc.get()) == Steinberg::kResultOk);
    }

    // --- 1. One writer, the state reply delivered later -------------------------------------------------------------
    {
        Instance<Controller, Processor> late(hooks, /*lateReplies*/ true);
        late.randomize(hooks.seed + 1);
        Krate::Plugins::PresetManager* manager = hooks.presetManager(*late.ctrl, dirs.user(), dirs.factory());
        REQUIRE(manager != nullptr);
        const std::string sub = manager->getConfig().subcategoryNames.front();
        CHECK_FALSE(manager->savePreset("Probe Late", sub));
        INFO("savePreset error: " << manager->getLastError());
        REQUIRE(manager->hasPendingSave());
        REQUIRE(late.queue.pending() > 0U);
        late.queue.deliver();
        CHECK_FALSE(manager->hasPendingSave());
        INFO("one writer (late reply): the preset's Comp chunk must be Processor::getState's bytes");
        std::string chunk = componentChunkOf(dirs.user() / sub / "Probe Late.vstpreset");
        if (hooks.normalizePresetChunk) {
            hooks.normalizePresetChunk(chunk);
        }
        CHECK(chunk == late.getState());
    }

    // --- 3 + 4. One apply path, one controller parser ---------------------------------------------------------------
    Instance<Controller, Processor> host(hooks, /*lateReplies*/ false);
    REQUIRE(host.proc->setState(streamOf(savedState)) == Steinberg::kResultOk);
    REQUIRE(host.ctrl->setComponentState(streamOf(savedState)) == Steinberg::kResultOk);
    host.processBlock();
    host.processBlock();

    for (const bool blockBeforeEdits : {false, true}) {
        INFO((blockBeforeEdits ? "order: one block runs between the load and the host's parameter queue"
                               : "order: the host's parameter queue arrives in the first block after the load"));
        Instance<Controller, Processor> browser(hooks, /*lateReplies*/ false);
        Krate::Plugins::PresetManager* manager = hooks.presetManager(*browser.ctrl, dirs.user(), dirs.factory());
        REQUIRE(manager != nullptr);
        const auto list = manager->scanPresets();
        const Krate::Plugins::PresetInfo* preset = nullptr;
        for (const auto& p : list) {
            if (p.path == savedPath) {
                preset = &p;
            }
        }
        REQUIRE(preset != nullptr);
        browser.handler.performs.clear();
        browser.handler.begins = 0;
        browser.handler.restarts.clear();
        {
            const bool loaded = manager->loadPreset(*preset);
            INFO("loadPreset error: " << manager->getLastError());
            REQUIRE(loaded);
        }
        {
            INFO("one apply path: a browser load must not replay parameters through performEdit");
            CHECK(browser.handler.performs.empty());
            CHECK(browser.handler.begins == 0);
            CHECK(std::find(browser.handler.restarts.begin(), browser.handler.restarts.end(),
                            Steinberg::Vst::kParamValuesChanged) != browser.handler.restarts.end());
        }
        if (blockBeforeEdits) {
            browser.processBlock();
        }
        {
            Krate::Test::ParameterChanges hostQueue;  // whatever the load handed the host, delivered as a host would
            for (const auto& e : browser.handler.performs) {
                hostQueue.addChange(e.id, e.value);
            }
            browser.processBlock(hostQueue);
        }
        if (!blockBeforeEdits) {
            browser.processBlock();
        }

        {
            std::string browserState = browser.getState();
            std::string hostState = host.getState();
            if (hooks.normalizeStateForCompare) {
                hooks.normalizeStateForCompare(browserState);
                hooks.normalizeStateForCompare(hostState);
            }
            INFO("one apply path: browser load and host load must leave the same processor state");
            CHECK(browserState == hostState);
        }
        {
            const std::vector<std::string> differences = browser.parameterDifferences(host);
            std::string joined;
            for (const auto& d : differences) {
                joined += d + "\n";
            }
            INFO("one controller parser: parameters that differ after a browser load vs a host load:\n" << joined);
            CHECK(differences.empty());
        }
        if (hooks.checkAudioSideEqual) {
            hooks.checkAudioSideEqual(*browser.proc, *host.proc);
        }
    }

    // P: the first parameter a host automates as a curve.
    Steinberg::Vst::ParamID p = Steinberg::Vst::kNoParamId;
    {
        Instance<Controller, Processor> pick(hooks, /*lateReplies*/ false);
        const Steinberg::int32 count = pick.ctrl->getParameterCount();
        for (Steinberg::int32 i = 0; i < count && p == Steinberg::Vst::kNoParamId; ++i) {
            Steinberg::Vst::ParameterInfo info{};
            if (pick.ctrl->getParameterInfo(i, info) != Steinberg::kResultOk ||
                (info.flags & Steinberg::Vst::ParameterInfo::kCanAutomate) == 0 || info.stepCount != 0 ||
                (info.flags & (Steinberg::Vst::ParameterInfo::kIsReadOnly |
                               Steinberg::Vst::ParameterInfo::kIsProgramChange |
                               Steinberg::Vst::ParameterInfo::kIsBypass)) != 0 ||
                (hooks.skipParam && hooks.skipParam(info.id))) {
                continue;
            }
            p = info.id;
        }
    }
    REQUIRE(p != Steinberg::Vst::kNoParamId);
    // P as a fresh Controller reads it from @p state.
    const auto controllerReads = [&](const std::string& state) {
        Instance<Controller, Processor> reader(hooks, /*lateReplies*/ false);
        REQUIRE(reader.ctrl->setComponentState(streamOf(state)) == Steinberg::kResultOk);
        return reader.ctrl->getParamNormalized(p);
    };

    // --- 5. Move C: getState right after setState, before the next process(), returns the loaded state -------------
    {
        // The reference loads Y and processes one empty block: a zero-length call, so no audio time moves state the
        // plugin saves (Profundum's morph runtime, mid-ramp in Y, moves on in a rendered block).
        Instance<Controller, Processor> ref(hooks, /*lateReplies*/ false);
        REQUIRE(ref.proc->setState(streamOf(savedState)) == Steinberg::kResultOk);
        {
            Krate::Test::ParameterChanges none;
            ref.processBlock(none, 0);
        }
        std::string expected = ref.getState();
        if (hooks.normalizeStateForCompare) {
            hooks.normalizeStateForCompare(expected);  // the processor's identity (Disrumpo's instance ID)
        }
        const double loadedP = controllerReads(savedState);
        for (const int move : {1, 2, 3}) {
            INFO("move C" << move
                          << (move == 1   ? " (plain): a processor that has played loads Y, then getState at once"
                              : move == 2 ? " (pending value): a zero-length call leaves a point pending, then setState"
                                          : " (inactive): setProcessing(false), setActive(false), then setState")
                          << "; getState must equal a reference that loaded Y and processed one zero-length block");
            Instance<Controller, Processor> c(hooks, /*lateReplies*/ false);
            c.randomize(hooks.seed + 2);  // X: defaults plus edits, audio processed
            if (move == 2) {
                INFO("param " << p);
                ProcessAllocationDetail::Changes changes(1);
                changes.add(p, 0, loadedP < 0.5 ? 0.75 : 0.25);
                c.processBlock(changes, 0);
            }
            if (move == 3) {
                c.proc->setProcessing(false);
                REQUIRE(c.proc->setActive(false) == Steinberg::kResultOk);
            }
            REQUIRE(c.proc->setState(streamOf(savedState)) == Steinberg::kResultOk);
            std::string got = c.getState();
            if (hooks.normalizeStateForCompare) {
                hooks.normalizeStateForCompare(got);
            }
            std::size_t firstDifference = 0;
            while (firstDifference < got.size() && firstDifference < expected.size() &&
                   got[firstDifference] == expected[firstDifference]) {
                ++firstDifference;
            }
            INFO("getState " << got.size() << " bytes, reference " << expected.size()
                             << " bytes, first difference at byte " << firstDifference);
            const bool loadedStateSaved = got == expected;  // a bool: the bytes themselves are binary
            CHECK(loadedStateSaved);
            if (move == 3) {
                REQUIRE(c.proc->setActive(true) == Steinberg::kResultOk);
                c.proc->setProcessing(true);
            }
        }
    }

    // --- 6. BlockAutomation moves (opt-in, specs/block-rate-audit design 2.3) ---------------------------------------
    if (!hooks.blockAutomationMoves) {
        return;
    }
    {
        INFO("block-automation move A (a flush is saved): param " << p
             << " sent in a zero-length call, no audio, must be in the next getState");
        Instance<Controller, Processor> a(hooks, /*lateReplies*/ false);
        const double v1 = a.ctrl->getParamNormalized(p) < 0.5 ? 0.75 : 0.25;
        ProcessAllocationDetail::Changes changes(1);
        changes.add(p, 0, v1);
        a.processBlock(changes, 0);
        const double saved = controllerReads(a.getState());
        INFO("sent " << v1 << ", saved " << saved);
        CHECK(std::abs(saved - v1) <= 1e-4);
    }
    {
        INFO("block-automation move B (a load wins over a stale point): param " << p
             << " sent at the last sample of a block, then setState, then audio, must keep the loaded value");
        Instance<Controller, Processor> b(hooks, /*lateReplies*/ false);
        const std::string loaded = b.getState();
        const double d = controllerReads(loaded);
        const double v1 = d < 0.5 ? 0.75 : 0.25;
        ProcessAllocationDetail::Changes changes(1);
        changes.add(p, hooks.blockSize - 1, v1);
        b.processBlock(changes, hooks.blockSize);
        REQUIRE(b.proc->setState(streamOf(loaded)) == Steinberg::kResultOk);
        const auto minSamples = static_cast<std::int64_t>(std::ceil(2.0 * 512.0 * hooks.sampleRate / 44100.0));
        for (std::int64_t done = 0; done < minSamples; done += hooks.blockSize) {
            b.processBlock();
        }
        const double after = controllerReads(b.getState());
        INFO("loaded " << d << ", point " << v1 << ", saved after audio " << after);
        CHECK(std::abs(after - d) <= 1e-4);
    }
}

}  // namespace Krate::TestSupport
