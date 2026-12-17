// ==============================================================================
// The shared preset state transport (specs/state-path-audit T1 shared step, T5 shared load)
// ==============================================================================
// Save: the controller asks the processor for its getState bytes (KratePresetRequestState) and the save finishes when
// the reply (KratePresetStateBytes) arrives, immediately or later. Nothing asks the host's component handler for
// IComponent, which real hosts do not answer (report F1).
// Load: the bytes go to the processor's setState by one message (KratePresetLoadState), the controller mirrors them
// through its own parser, then tells the host once (restartComponent + setDirty), with no performEdit replay
// (report F5, ruling R3).
// ==============================================================================

#include "preset/preset_manager.h"
#include "preset/preset_manager_config.h"
#include "preset/preset_state_transport.h"
#include "ui/preset_browser_view.h"
#include "ui/save_preset_dialog_view.h"

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "public.sdk/source/vst/vstpresetfile.h"
#include "test_helpers/editor_lifecycle_harness.h"   // ensureVstguiInitialized

#include "vstgui/lib/controls/cbuttons.h"
#include "vstgui/lib/controls/ctextlabel.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

namespace fs = std::filesystem;
using Steinberg::kResultFalse;
using Steinberg::kResultOk;
using Steinberg::tresult;

Krate::Plugins::PresetManagerConfig transportConfig() {
    return Krate::Plugins::PresetManagerConfig{
        .processorUID = Steinberg::FUID(0x7EA45001, 0x7EA45002, 0x7EA45003, 0x7EA45004),
        .pluginName = "TransportTest",
        .pluginCategoryDesc = "Synth",
        .subcategoryNames = {"Alpha", "Beta"}};
}

class TransportDirs {
public:
    TransportDirs() {
        std::random_device rd;
        std::ostringstream name;
        name << "krate_preset_transport_" << std::uniform_int_distribution<>(100000, 999999)(rd);
        root_ = fs::temp_directory_path() / name.str();
        fs::create_directories(root_ / "user");
        fs::create_directories(root_ / "factory");
    }
    ~TransportDirs() {
        std::error_code ec;
        fs::remove_all(root_, ec);
    }
    TransportDirs(const TransportDirs&) = delete;
    TransportDirs& operator=(const TransportDirs&) = delete;
    TransportDirs(TransportDirs&&) = delete;
    TransportDirs& operator=(TransportDirs&&) = delete;

    [[nodiscard]] fs::path user() const { return root_ / "user"; }
    [[nodiscard]] fs::path factory() const { return root_ / "factory"; }

private:
    fs::path root_;
};

std::string readStream(Steinberg::IBStream* stream) {
    std::string bytes;
    char chunk[256];
    Steinberg::int32 got = 0;
    while (stream->read(chunk, static_cast<Steinberg::int32>(sizeof(chunk)), &got) == kResultOk && got > 0) {
        bytes.append(chunk, static_cast<std::size_t>(got));
    }
    return bytes;
}

/// A processor whose state is a plain byte string; it answers the shared preset messages.
class FakeProcessor final : public Steinberg::Vst::AudioEffect {
public:
    std::string state = "processor-state-v1";
    std::string received;      // the last bytes setState() was given
    int setStateCalls = 0;
    bool acceptLoad = true;
    bool hasSubPresetLoader = true;
    struct SubLoad {
        std::int64_t kind;
        std::int64_t arg;
        std::string bytes;
    };
    std::vector<SubLoad> subLoads;  // sub-presets (Ruinae arp-only, Membrum pad) the loader was given
    bool hasSubPresetWriter = true;
    struct SubSave {
        std::int64_t kind;
        std::int64_t arg;
    };
    std::vector<SubSave> subSaves;  // sub-preset saves (Membrum kit / pad) the writer was asked for

    tresult PLUGIN_API getState(Steinberg::IBStream* stream) override {
        Steinberg::int32 written = 0;
        return stream->write(state.data(), static_cast<Steinberg::int32>(state.size()), &written);
    }
    tresult PLUGIN_API setState(Steinberg::IBStream* stream) override {
        ++setStateCalls;
        received = readStream(stream);
        return acceptLoad ? kResultOk : kResultFalse;
    }
    tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override {
        tresult result = kResultFalse;
        Krate::Plugins::SubPresetLoader loader;
        if (hasSubPresetLoader) {
            loader = [this](std::int64_t kind, std::int64_t arg, Steinberg::IBStream* stream) {
                subLoads.push_back({.kind = kind, .arg = arg, .bytes = readStream(stream)});
                return kResultOk;
            };
        }
        Krate::Plugins::SubPresetWriter writer;
        if (hasSubPresetWriter) {
            writer = [this](std::int64_t kind, std::int64_t arg, Steinberg::IBStream* out) {
                subSaves.push_back({.kind = kind, .arg = arg});
                std::string bytes = "sub-preset-" + std::to_string(kind) + "-" + std::to_string(arg);
                Steinberg::int32 written = 0;
                return out->write(bytes.data(), static_cast<Steinberg::int32>(bytes.size()), &written);
            };
        }
        if (Krate::Plugins::handlePresetStateMessage(*this, message, result, loader, writer)) {
            return result;
        }
        return AudioEffect::notify(message);
    }
};

/// A controller that forwards the processor's state replies to its preset manager.
class FakeController final : public Steinberg::Vst::EditControllerEx1 {
public:
    Krate::Plugins::PresetManager* manager = nullptr;

    tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override {
        if (manager != nullptr && Krate::Plugins::forwardStateBytes(message, *manager)) {
            return kResultOk;
        }
        return EditControllerEx1::notify(message);
    }
};

/// The host's component handler as real hosts build it: it does NOT answer IComponent (report F1).
class RecordingHandler final : public Steinberg::Vst::IComponentHandler, public Steinberg::Vst::IComponentHandler2 {
public:
    int beginEdits = 0;
    int performEdits = 0;
    int endEdits = 0;
    std::vector<Steinberg::int32> restarts;
    std::vector<Steinberg::TBool> dirtyCalls;

    tresult PLUGIN_API beginEdit(Steinberg::Vst::ParamID) override { ++beginEdits; return kResultOk; }
    tresult PLUGIN_API performEdit(Steinberg::Vst::ParamID, Steinberg::Vst::ParamValue) override {
        ++performEdits;
        return kResultOk;
    }
    tresult PLUGIN_API endEdit(Steinberg::Vst::ParamID) override { ++endEdits; return kResultOk; }
    tresult PLUGIN_API restartComponent(Steinberg::int32 flags) override {
        restarts.push_back(flags);
        return kResultOk;
    }
    tresult PLUGIN_API setDirty(Steinberg::TBool state) override {
        dirtyCalls.push_back(state);
        return kResultOk;
    }
    tresult PLUGIN_API requestOpenEditor(Steinberg::FIDString) override { return kResultOk; }
    tresult PLUGIN_API startGroupEdit() override { return kResultOk; }
    tresult PLUGIN_API finishGroupEdit() override { return kResultOk; }

    tresult PLUGIN_API queryInterface(const Steinberg::TUID iid, void** obj) override {
        if (Steinberg::FUnknownPrivate::iidEqual(iid, Steinberg::Vst::IComponentHandler::iid) ||
            Steinberg::FUnknownPrivate::iidEqual(iid, Steinberg::FUnknown::iid)) {
            *obj = static_cast<Steinberg::Vst::IComponentHandler*>(this);
            return kResultOk;
        }
        if (Steinberg::FUnknownPrivate::iidEqual(iid, Steinberg::Vst::IComponentHandler2::iid)) {
            *obj = static_cast<Steinberg::Vst::IComponentHandler2*>(this);
            return kResultOk;
        }
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
};

/// A connection that holds every message until deliver(): a host whose proxy delivers notify() later.
class QueuedConnection final : public Steinberg::Vst::IConnectionPoint {
public:
    explicit QueuedConnection(Steinberg::Vst::IConnectionPoint* target) : target_(target) {}

    tresult PLUGIN_API connect(Steinberg::Vst::IConnectionPoint*) override { return kResultOk; }
    tresult PLUGIN_API disconnect(Steinberg::Vst::IConnectionPoint*) override { return kResultOk; }
    tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override {
        queued_.emplace_back(message);
        return kResultOk;
    }
    [[nodiscard]] std::size_t pending() const { return queued_.size(); }
    void deliver() {
        auto messages = std::move(queued_);
        queued_.clear();
        for (auto& m : messages) {
            target_->notify(m);
        }
    }

    tresult PLUGIN_API queryInterface(const Steinberg::TUID, void** obj) override {
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }

private:
    Steinberg::Vst::IConnectionPoint* target_;
    std::vector<Steinberg::IPtr<Steinberg::Vst::IMessage>> queued_;
};

/// Processor + controller + manager, the controller -> processor direction connected directly and the reply
/// direction either directly or through a QueuedConnection.
struct TransportPair {
    explicit TransportPair(const TransportDirs& dirs, bool lateReplies = false)
        : manager(transportConfig(), dirs.user(), dirs.factory()), queue(&controller), late(lateReplies) {
        REQUIRE(processor.initialize(&host) == kResultOk);
        REQUIRE(controller.initialize(&host) == kResultOk);
        controller.setComponentHandler(&handler);
        controller.manager = &manager;
        manager.setStateRequester(
            [this](std::uint32_t id) { return Krate::Plugins::requestProcessorState(controller, id); });
        REQUIRE(controller.connect(&processor) == kResultOk);
        if (lateReplies) {
            REQUIRE(processor.connect(&queue) == kResultOk);
        } else {
            REQUIRE(processor.connect(&controller) == kResultOk);
        }
    }
    ~TransportPair() {
        controller.disconnect(&processor);
        if (late) {
            processor.disconnect(&queue);
        } else {
            processor.disconnect(&controller);
        }
        controller.terminate();
        processor.terminate();
    }
    TransportPair(const TransportPair&) = delete;
    TransportPair& operator=(const TransportPair&) = delete;
    TransportPair(TransportPair&&) = delete;
    TransportPair& operator=(TransportPair&&) = delete;

    Steinberg::Vst::HostApplication host;
    FakeProcessor processor;
    FakeController controller;
    RecordingHandler handler;
    Krate::Plugins::PresetManager manager;
    QueuedConnection queue;
    bool late;
};

/// The Comp chunk of a .vstpreset file, or empty when the file has none.
std::string componentChunkOf(const fs::path& path) {
    auto* stream = Steinberg::Vst::FileStream::open(path.string().c_str(), "rb");
    REQUIRE(stream != nullptr);
    std::string bytes;
    {
        Steinberg::Vst::PresetFile file(stream);
        if (file.readChunkList() && file.seekToComponentState()) {
            const auto* entry = file.getEntry(Steinberg::Vst::kComponentState);
            REQUIRE(entry != nullptr);
            bytes.resize(static_cast<std::size_t>(entry->size));
            Steinberg::int32 got = 0;
            stream->read(bytes.data(), static_cast<Steinberg::int32>(entry->size), &got);
            bytes.resize(static_cast<std::size_t>(got < 0 ? 0 : got));
        }
    }
    stream->release();
    return bytes;
}

std::vector<char> readAll(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::vector<std::string> filesUnder(const fs::path& dir) {
    std::vector<std::string> names;
    std::error_code ec;
    for (const auto& entry : fs::recursive_directory_iterator(dir, ec)) {
        if (entry.is_regular_file()) {
            names.push_back(entry.path().filename().string());
        }
    }
    return names;
}

VSTGUI::CViewContainer* holderOfLabelContaining(VSTGUI::CViewContainer& container, const std::string& needle) {
    VSTGUI::CViewContainer* found = nullptr;
    container.forEachChild([&](VSTGUI::CView* child) {
        if (found != nullptr) {
            return;
        }
        if (auto* label = dynamic_cast<VSTGUI::CTextLabel*>(child);
            label != nullptr && dynamic_cast<VSTGUI::CTextEdit*>(child) == nullptr &&
            label->getText().getString().find(needle) != std::string::npos) {
            found = &container;
        } else if (auto* inner = dynamic_cast<VSTGUI::CViewContainer*>(child)) {
            found = holderOfLabelContaining(*inner, needle);
        }
    });
    return found;
}

void press(VSTGUI::IControlListener& listener, int32_t tag) {
    auto button = VSTGUI::makeOwned<VSTGUI::CTextButton>(VSTGUI::CRect(0, 0, 10, 10), nullptr, tag, "press");
    listener.valueChanged(button);
}

Steinberg::IPtr<Steinberg::MemoryStream> streamOf(const std::string& bytes) {
    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    Steinberg::int32 written = 0;
    std::string copy = bytes;
    stream->write(copy.data(), static_cast<Steinberg::int32>(copy.size()), &written);
    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    return stream;
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------------
// T1: save
// ---------------------------------------------------------------------------------------------------------------------

TEST_CASE("Krate_PresetSaveWritesProcessorStateWithoutIComponent", "[preset][shared][state-paths]") {
    const TransportDirs dirs;
    TransportPair pair(dirs);

    REQUIRE(pair.manager.savePreset("Mine", "Alpha"));
    CHECK_FALSE(pair.manager.hasPendingSave());
    CHECK(componentChunkOf(dirs.user() / "Alpha" / "Mine.vstpreset") == pair.processor.state);
}

TEST_CASE("Krate_PresetSaveFinishesOnLateStateReply", "[preset][shared][state-paths]") {
    const TransportDirs dirs;
    TransportPair pair(dirs, /*lateReplies*/ true);
    const fs::path path = dirs.user() / "Alpha" / "Mine.vstpreset";

    std::vector<bool> completions;
    CHECK_FALSE(pair.manager.savePreset("Mine", "Alpha", "", [&](bool ok) { completions.push_back(ok); }));
    CHECK(pair.manager.hasPendingSave());
    CHECK(filesUnder(dirs.user()).empty());  // nothing touches the target before the bytes are in hand
    REQUIRE(pair.queue.pending() == 1U);

    pair.queue.deliver();
    CHECK_FALSE(pair.manager.hasPendingSave());
    CHECK(completions == std::vector<bool>{true});
    CHECK(componentChunkOf(path) == pair.processor.state);
    CHECK(filesUnder(dirs.user()) == std::vector<std::string>{"Mine.vstpreset"});

    SECTION("a late overwrite keeps the old bytes until the reply, then replaces them") {
        const std::vector<char> before = readAll(path);
        const auto list = pair.manager.scanPresets();
        REQUIRE(list.size() == 1U);
        pair.processor.state = "processor-state-v2-longer";
        CHECK_FALSE(pair.manager.overwritePreset(list.front(), [&](bool ok) { completions.push_back(ok); }));
        CHECK(pair.manager.hasPendingSave());
        CHECK(readAll(path) == before);
        pair.queue.deliver();
        CHECK(completions == std::vector<bool>{true, true});
        CHECK(componentChunkOf(path) == "processor-state-v2-longer");
    }
}

TEST_CASE("Krate_PresetSaveDropsStaleStateReply", "[preset][shared][state-paths]") {
    const TransportDirs dirs;
    TransportPair pair(dirs, /*lateReplies*/ true);

    CHECK_FALSE(pair.manager.savePreset("Mine", "Alpha"));
    REQUIRE(pair.manager.hasPendingSave());
    const std::string other = "not-the-reply";
    pair.manager.onStateBytes(0xFFFFFFF0U, other.data(), other.size());  // an ID this manager never issued
    CHECK(pair.manager.hasPendingSave());
    CHECK(filesUnder(dirs.user()).empty());

    pair.queue.deliver();
    CHECK(componentChunkOf(dirs.user() / "Alpha" / "Mine.vstpreset") == pair.processor.state);
}

TEST_CASE("Krate_PresetSaveTimesOutWithoutStateReply", "[preset][shared][state-paths]") {
    const TransportDirs dirs;
    TransportPair pair(dirs, /*lateReplies*/ true);

    std::vector<bool> completions;
    CHECK_FALSE(pair.manager.savePreset("Mine", "Alpha", "", [&](bool ok) { completions.push_back(ok); }));
    REQUIRE(pair.manager.hasPendingSave());

    pair.manager.pollPendingSave(std::chrono::steady_clock::now());  // well inside the timeout: still waiting
    CHECK(pair.manager.hasPendingSave());
    CHECK(completions.empty());

    pair.manager.pollPendingSave(std::chrono::steady_clock::now() + Krate::Plugins::PresetManager::kStateReplyTimeout +
                                 std::chrono::milliseconds(1));
    CHECK_FALSE(pair.manager.hasPendingSave());
    CHECK(completions == std::vector<bool>{false});
    CHECK_FALSE(pair.manager.getLastError().empty());

    pair.queue.deliver();  // the reply after the timeout is stale: no file
    CHECK(filesUnder(dirs.user()).empty());
    CHECK(completions == std::vector<bool>{false});
}

TEST_CASE("Krate_PresetSaveCancelledWhilePendingWritesNothing", "[preset][shared][state-paths]") {
    const TransportDirs dirs;
    TransportPair pair(dirs, /*lateReplies*/ true);

    std::vector<bool> completions;
    CHECK_FALSE(pair.manager.savePreset("Mine", "Alpha", "", [&](bool ok) { completions.push_back(ok); }));
    REQUIRE(pair.manager.hasPendingSave());
    pair.manager.cancelPendingSave();
    CHECK_FALSE(pair.manager.hasPendingSave());

    pair.queue.deliver();
    CHECK(filesUnder(dirs.user()).empty());
    CHECK(completions.empty());
}

TEST_CASE("Krate_PresetSaveRefusesSecondSaveWhilePending", "[preset][shared][state-paths]") {
    const TransportDirs dirs;
    TransportPair pair(dirs, /*lateReplies*/ true);

    CHECK_FALSE(pair.manager.savePreset("First", "Alpha"));
    REQUIRE(pair.manager.hasPendingSave());
    CHECK_FALSE(pair.manager.savePreset("Second", "Alpha"));
    CHECK_FALSE(pair.manager.getLastError().empty());

    pair.queue.deliver();
    CHECK(filesUnder(dirs.user()) == std::vector<std::string>{"First.vstpreset"});
}

TEST_CASE("Krate_PresetSaveFailsWhenStateRequestCannotBeSent", "[preset][shared][state-paths]") {
    const TransportDirs dirs;
    Krate::Plugins::PresetManager manager(transportConfig(), dirs.user(), dirs.factory());
    manager.setStateRequester([](std::uint32_t) { return false; });  // no processor connected

    CHECK_FALSE(manager.savePreset("Mine", "Alpha"));
    CHECK_FALSE(manager.hasPendingSave());
    CHECK_FALSE(manager.getLastError().empty());
    CHECK(filesUnder(dirs.user()).empty());
}

TEST_CASE("Krate_PresetSaveCarriesSubPresetKind", "[preset][shared][state-paths]") {
    // Membrum's kit and pad presets: the processor writes them (its SubPresetWriter), the controller only stores the
    // reply.
    const TransportDirs dirs;
    TransportPair pair(dirs);
    pair.manager.setStateRequester([&pair](std::uint32_t id) {
        return Krate::Plugins::requestProcessorState(pair.controller, id,
                                                     Krate::Plugins::PresetSaveKind{.kind = 2, .arg = 7});
    });

    SECTION("the processor's writer gets the kind and the argument; its bytes are the preset") {
        REQUIRE(pair.manager.savePreset("Pad", "Alpha"));
        REQUIRE(pair.processor.subSaves.size() == 1U);
        CHECK(pair.processor.subSaves[0].kind == 2);
        CHECK(pair.processor.subSaves[0].arg == 7);
        CHECK(componentChunkOf(dirs.user() / "Alpha" / "Pad.vstpreset") == "sub-preset-2-7");
    }
    SECTION("a processor without a writer refuses the kind: no file") {
        pair.processor.hasSubPresetWriter = false;
        CHECK_FALSE(pair.manager.savePreset("Pad", "Alpha"));
        CHECK_FALSE(pair.manager.hasPendingSave());
        CHECK(filesUnder(dirs.user()).empty());
    }
}

TEST_CASE("Krate_StateRequestIdsAreUniqueAcrossManagers", "[preset][shared][state-paths]") {
    // Membrum runs two managers on one controller: a reply meant for one must never complete the other's save.
    const TransportDirs dirs;
    Krate::Plugins::PresetManager first(transportConfig(), dirs.user(), dirs.factory());
    Krate::Plugins::PresetManager second(transportConfig(), dirs.user(), dirs.factory());
    std::vector<std::uint32_t> ids;
    first.setStateRequester([&ids](std::uint32_t id) { ids.push_back(id); return true; });
    second.setStateRequester([&ids](std::uint32_t id) { ids.push_back(id); return true; });

    CHECK_FALSE(first.savePreset("A", "Alpha"));
    CHECK_FALSE(second.savePreset("B", "Alpha"));
    REQUIRE(ids.size() == 2U);
    CHECK(ids[0] != ids[1]);

    const std::string bytes = "for-the-first";
    second.onStateBytes(ids[0], bytes.data(), bytes.size());
    CHECK(second.hasPendingSave());
    first.onStateBytes(ids[0], bytes.data(), bytes.size());
    CHECK_FALSE(first.hasPendingSave());
    CHECK(componentChunkOf(dirs.user() / "Alpha" / "A.vstpreset") == bytes);
}

// ---------------------------------------------------------------------------------------------------------------------
// T1: the dialogs while a save waits for its reply
// ---------------------------------------------------------------------------------------------------------------------

TEST_CASE("Krate_PresetBrowserWaitsForLateStateReply", "[preset][shared][state-paths][ui]") {
    Krate::TestSupport::ensureVstguiInitialized();
    const TransportDirs dirs;
    TransportPair pair(dirs, /*lateReplies*/ true);

    Krate::Plugins::PresetBrowserView view(VSTGUI::CRect(0, 0, 960, 600), &pair.manager, {"All", "Alpha", "Beta"});
    view.openWithSaveDialog("Alpha");
    press(view, Krate::Plugins::kSaveDialogSaveTag);

    auto* dialog = holderOfLabelContaining(view, "Saving");
    REQUIRE(dialog != nullptr);
    CHECK(dialog->isVisible());

    SECTION("the reply closes the dialog and the preset is listed") {
        pair.queue.deliver();
        CHECK_FALSE(dialog->isVisible());
        CHECK(componentChunkOf(dirs.user() / "Alpha" / "New Preset.vstpreset") == pair.processor.state);
    }
    SECTION("no reply: the timeout shows the error in the open dialog") {
        pair.manager.pollPendingSave(std::chrono::steady_clock::now() +
                                     Krate::Plugins::PresetManager::kStateReplyTimeout + std::chrono::milliseconds(1));
        const std::string error = pair.manager.getLastError();
        REQUIRE_FALSE(error.empty());
        auto* errorDialog = holderOfLabelContaining(view, error);
        REQUIRE(errorDialog == dialog);
        CHECK(dialog->isVisible());
        CHECK(filesUnder(dirs.user()).empty());
    }
    view.close();
}

TEST_CASE("Krate_PresetBrowserOverwriteWaitsForLateStateReply", "[preset][shared][state-paths][ui]") {
    Krate::TestSupport::ensureVstguiInitialized();
    const TransportDirs dirs;
    TransportPair pair(dirs, /*lateReplies*/ true);
    CHECK_FALSE(pair.manager.savePreset("Mine", "Alpha"));
    pair.queue.deliver();
    const fs::path path = dirs.user() / "Alpha" / "Mine.vstpreset";
    REQUIRE(fs::exists(path));

    Krate::Plugins::PresetBrowserView view(VSTGUI::CRect(0, 0, 960, 600), &pair.manager, {"All", "Alpha", "Beta"});
    view.open("Alpha");
    view.onPresetSelected(0);
    view.onSaveClicked();  // the selected user preset asks to overwrite
    pair.processor.state = "processor-state-v2";
    press(view, Krate::Plugins::kOverwriteDialogConfirmTag);

    auto* dialog = holderOfLabelContaining(view, "Saving");
    REQUIRE(dialog != nullptr);
    CHECK(dialog->isVisible());
    pair.queue.deliver();
    CHECK_FALSE(dialog->isVisible());
    CHECK(componentChunkOf(path) == "processor-state-v2");
    view.close();
}

TEST_CASE("Krate_SavePresetDialogWaitsForLateStateReply", "[preset][shared][state-paths][ui]") {
    Krate::TestSupport::ensureVstguiInitialized();
    const TransportDirs dirs;
    TransportPair pair(dirs, /*lateReplies*/ true);

    auto dialog = VSTGUI::makeOwned<Krate::Plugins::SavePresetDialogView>(
        VSTGUI::CRect(0, 0, 960, 600), &pair.manager, std::vector<std::string>{"Alpha", "Beta"});
    dialog->open("Alpha");
    press(*dialog, Krate::Plugins::kSavePresetDialogSaveTag);
    CHECK(dialog->isOpen());
    CHECK(holderOfLabelContaining(*dialog, "Saving") != nullptr);

    pair.queue.deliver();
    CHECK_FALSE(dialog->isOpen());
    CHECK(componentChunkOf(dirs.user() / "Alpha" / "New Preset.vstpreset") == pair.processor.state);
}

// ---------------------------------------------------------------------------------------------------------------------
// T5: the single load path
// ---------------------------------------------------------------------------------------------------------------------

TEST_CASE("Krate_SinglePathLoadAppliesOnceAndTellsTheHostOnce", "[preset][shared][state-paths]") {
    const TransportDirs dirs;
    TransportPair pair(dirs);
    const std::string preset = "a-preset-state";

    std::vector<std::string> mirrored;
    const auto mirror = [&mirrored](Steinberg::IBStream* stream) {
        mirrored.push_back(readStream(stream));
        return kResultOk;
    };

    SECTION("the processor and the mirror get the same bytes; the host hears one restart, no edits") {
        REQUIRE(Krate::Plugins::loadPresetStateSinglePath(pair.controller, streamOf(preset), mirror));
        CHECK(pair.processor.setStateCalls == 1);
        CHECK(pair.processor.received == preset);
        CHECK(mirrored == std::vector<std::string>{preset});
        CHECK(pair.handler.restarts == std::vector<Steinberg::int32>{Steinberg::Vst::kParamValuesChanged});
        CHECK(pair.handler.dirtyCalls == std::vector<Steinberg::TBool>{true});
        CHECK(pair.handler.beginEdits == 0);
        CHECK(pair.handler.performEdits == 0);
        CHECK(pair.handler.endEdits == 0);
    }
    SECTION("a processor that refuses the state leaves the controller and the host untouched") {
        pair.processor.acceptLoad = false;
        CHECK_FALSE(Krate::Plugins::loadPresetStateSinglePath(pair.controller, streamOf(preset), mirror));
        CHECK(pair.processor.setStateCalls == 1);
        CHECK(mirrored.empty());
        CHECK(pair.handler.restarts.empty());
        CHECK(pair.handler.dirtyCalls.empty());
    }
    SECTION("a mirror that refuses the state reports failure") {
        const auto refusing = [](Steinberg::IBStream*) { return kResultFalse; };
        CHECK_FALSE(Krate::Plugins::loadPresetStateSinglePath(pair.controller, streamOf(preset), refusing));
    }
}

TEST_CASE("Krate_SinglePathLoadCarriesSubPresetKind", "[preset][shared][state-paths]") {
    // Ruinae's arp-only load and Membrum's pad preset travel the same single path, with their kind and argument.
    const TransportDirs dirs;
    TransportPair pair(dirs);
    const std::string pad = "a-pad-preset";
    int mirrored = 0;
    const auto mirror = [&mirrored](Steinberg::IBStream*) {
        ++mirrored;
        return kResultOk;
    };

    SECTION("the processor's sub-preset loader gets the bytes, the kind and the argument; setState does not run") {
        REQUIRE(Krate::Plugins::loadPresetStateSinglePath(pair.controller, streamOf(pad), mirror,
                                                          Krate::Plugins::PresetLoadKind{.kind = 2, .arg = 7}));
        REQUIRE(pair.processor.subLoads.size() == 1U);
        CHECK(pair.processor.subLoads[0].kind == 2);
        CHECK(pair.processor.subLoads[0].arg == 7);
        CHECK(pair.processor.subLoads[0].bytes == pad);
        CHECK(pair.processor.setStateCalls == 0);
        CHECK(mirrored == 1);
        CHECK(pair.handler.restarts == std::vector<Steinberg::int32>{Steinberg::Vst::kParamValuesChanged});
        CHECK(pair.handler.performEdits == 0);
    }
    SECTION("a processor without a sub-preset loader refuses the kind") {
        pair.processor.hasSubPresetLoader = false;
        CHECK_FALSE(Krate::Plugins::loadPresetStateSinglePath(pair.controller, streamOf(pad), mirror,
                                                              Krate::Plugins::PresetLoadKind{.kind = 1}));
        CHECK(pair.processor.setStateCalls == 0);
        CHECK(mirrored == 0);
        CHECK(pair.handler.restarts.empty());
    }
}

TEST_CASE("Krate_SinglePathLoadThroughPresetManager", "[preset][shared][state-paths]") {
    const TransportDirs dirs;
    TransportPair pair(dirs);
    REQUIRE(pair.manager.savePreset("Mine", "Alpha"));

    std::vector<std::string> mirrored;
    pair.manager.setLoadProvider([&](Steinberg::IBStream* stream, const Krate::Plugins::PresetInfo&) {
        return Krate::Plugins::loadPresetStateSinglePath(pair.controller, stream, [&](Steinberg::IBStream* s) {
            mirrored.push_back(readStream(s));
            return kResultOk;
        });
    });
    pair.processor.state = "something-else-now";
    const auto list = pair.manager.scanPresets();
    REQUIRE(list.size() == 1U);
    REQUIRE(pair.manager.loadPreset(list.front()));
    CHECK(pair.processor.received == "processor-state-v1");
    CHECK(mirrored == std::vector<std::string>{"processor-state-v1"});
}

// ---------------------------------------------------------------------------------------------------------------------
// The preset state cap (orchestrator ruling, 2026-11-30): the browser never writes a preset it cannot load, and never
// reads an over-cap Comp chunk into memory. Host getState / setState stay uncapped.
// ---------------------------------------------------------------------------------------------------------------------

namespace {

/// A .vstpreset at @p path whose Comp chunk is @p comp, written directly (the manager refuses to write an over-cap one).
void writePresetWithComponentChunk(const fs::path& path, const std::string& comp) {
    fs::create_directories(path.parent_path());
    auto* file = Steinberg::Vst::FileStream::open(path.string().c_str(), "wb");
    REQUIRE(file != nullptr);
    const bool saved =
        Steinberg::Vst::PresetFile::savePreset(file, transportConfig().processorUID, streamOf(comp), nullptr);
    file->release();
    REQUIRE(saved);
}

const std::string kCapText = std::to_string(Krate::Plugins::kMaxPresetStateBytes);

}  // namespace

TEST_CASE("Krate_PresetStateCap_LoadOverCapIsRefusedBeforeTheProcessor", "[preset][shared][state-paths]") {
    const TransportDirs dirs;
    TransportPair pair(dirs);
    const std::string overCap(Krate::Plugins::kMaxPresetStateBytes + 1, 'x');
    const std::string atCap(Krate::Plugins::kMaxPresetStateBytes, 'y');
    int mirrored = 0;
    const auto mirror = [&mirrored](Steinberg::IBStream*) {
        ++mirrored;
        return kResultOk;
    };

    SECTION("the preset manager refuses the file with an error naming the size and the cap") {
        int provided = 0;
        pair.manager.setLoadProvider([&](Steinberg::IBStream* stream, const Krate::Plugins::PresetInfo&) {
            ++provided;
            return Krate::Plugins::loadPresetStateSinglePath(pair.controller, stream, mirror);
        });
        writePresetWithComponentChunk(dirs.user() / "Alpha" / "Huge.vstpreset", overCap);
        const auto list = pair.manager.scanPresets();
        REQUIRE(list.size() == 1U);
        CHECK_FALSE(pair.manager.loadPreset(list.front()));
        const std::string error = pair.manager.getLastError();
        INFO(error);
        CHECK(error.find("too large") != std::string::npos);
        CHECK(error.find(std::to_string(overCap.size())) != std::string::npos);
        CHECK(error.find(kCapText) != std::string::npos);
        CHECK(provided == 0);
        CHECK(pair.processor.setStateCalls == 0);
        CHECK(mirrored == 0);
        CHECK(pair.handler.restarts.empty());
    }
    SECTION("the single path refuses an over-cap stream without sending it") {
        CHECK_FALSE(Krate::Plugins::loadPresetStateSinglePath(pair.controller, streamOf(overCap), mirror));
        CHECK(pair.processor.setStateCalls == 0);
        CHECK(mirrored == 0);
        CHECK(pair.handler.restarts.empty());
    }
    SECTION("the processor's handler refuses an over-cap load message") {
        auto message = Steinberg::owned(new Steinberg::Vst::HostMessage());
        message->setMessageID(Krate::Plugins::kPresetLoadStateMsgId);
        REQUIRE(message->getAttributes()->setBinary(Krate::Plugins::kPresetStateAttr, overCap.data(),
                                                    static_cast<Steinberg::uint32>(overCap.size())) == kResultOk);
        CHECK(pair.processor.notify(message) != kResultOk);
        CHECK(pair.processor.setStateCalls == 0);
    }
    SECTION("a state of exactly the cap loads") {
        REQUIRE(Krate::Plugins::loadPresetStateSinglePath(pair.controller, streamOf(atCap), mirror));
        CHECK(pair.processor.setStateCalls == 1);
        CHECK(pair.processor.received.size() == atCap.size());
        CHECK(mirrored == 1);
    }
}

TEST_CASE("Krate_PresetStateCap_SaveOverCapWritesNoFile", "[preset][shared][state-paths]") {
    const TransportDirs dirs;

    SECTION("an immediate reply") {
        TransportPair pair(dirs);
        pair.processor.state.assign(Krate::Plugins::kMaxPresetStateBytes + 1, 'x');
        CHECK_FALSE(pair.manager.savePreset("Huge", "Alpha"));
        const std::string error = pair.manager.getLastError();
        INFO(error);
        CHECK(error.find("too large") != std::string::npos);
        CHECK(error.find(std::to_string(pair.processor.state.size())) != std::string::npos);
        CHECK(error.find(kCapText) != std::string::npos);
        CHECK(filesUnder(dirs.user()).empty());
    }
    SECTION("a late reply") {
        TransportPair pair(dirs, /*lateReplies*/ true);
        pair.processor.state.assign(Krate::Plugins::kMaxPresetStateBytes + 1, 'x');
        bool completed = true;
        CHECK_FALSE(pair.manager.savePreset("Huge", "Alpha", "", [&completed](bool ok) { completed = ok; }));
        pair.queue.deliver();
        CHECK_FALSE(completed);
        CHECK(pair.manager.getLastError().find("too large") != std::string::npos);
        CHECK(filesUnder(dirs.user()).empty());
    }
    SECTION("a state of exactly the cap saves") {
        TransportPair pair(dirs);
        pair.processor.state.assign(Krate::Plugins::kMaxPresetStateBytes, 'y');
        REQUIRE(pair.manager.savePreset("AtCap", "Alpha"));
        CHECK(componentChunkOf(dirs.user() / "Alpha" / "AtCap.vstpreset").size() == pair.processor.state.size());
    }
}

TEST_CASE("Krate_PresetStateCap_SaveDialogShowsTheError", "[preset][shared][state-paths][ui]") {
    Krate::TestSupport::ensureVstguiInitialized();
    const TransportDirs dirs;
    TransportPair pair(dirs);
    pair.processor.state.assign(Krate::Plugins::kMaxPresetStateBytes + 1, 'x');

    Krate::Plugins::PresetBrowserView view(VSTGUI::CRect(0, 0, 960, 600), &pair.manager, {"All", "Alpha", "Beta"});
    view.openWithSaveDialog("Alpha");
    press(view, Krate::Plugins::kSaveDialogSaveTag);

    const std::string error = pair.manager.getLastError();
    INFO(error);
    REQUIRE(error.find("too large") != std::string::npos);
    auto* dialog = holderOfLabelContaining(view, error);
    REQUIRE(dialog != nullptr);
    CHECK(dialog->isVisible());
    CHECK(filesUnder(dirs.user()).empty());
    view.close();
}

TEST_CASE("Krate_PresetBrowserShowsLoadError", "[preset][shared][state-paths][ui]") {
    // A refused browser load shows the manager's error in the browser (the description area, in the save dialog's
    // error colour), and the browser stays open on it.
    Krate::TestSupport::ensureVstguiInitialized();
    const TransportDirs dirs;
    TransportPair pair(dirs);
    pair.manager.setLoadProvider([&pair](Steinberg::IBStream* stream, const Krate::Plugins::PresetInfo&) {
        return Krate::Plugins::loadPresetStateSinglePath(pair.controller, stream,
                                                         [](Steinberg::IBStream*) { return kResultOk; });
    });

    SECTION("an over-cap preset") {
        writePresetWithComponentChunk(dirs.user() / "Alpha" / "Huge.vstpreset",
                                      std::string(Krate::Plugins::kMaxPresetStateBytes + 1, 'x'));
    }
    SECTION("a preset the processor refuses") {
        REQUIRE(pair.manager.savePreset("Refused", "Alpha"));
        pair.processor.acceptLoad = false;
    }

    Krate::Plugins::PresetBrowserView view(VSTGUI::CRect(0, 0, 960, 600), &pair.manager, {"All", "Alpha", "Beta"});
    view.open("Alpha");
    view.onPresetSelected(0);
    view.onPresetDoubleClicked(0);

    const std::string error = pair.manager.getLastError();
    INFO(error);
    REQUIRE_FALSE(error.empty());
    CHECK(view.isOpen());
    std::string shown = view.descriptionTextForTest();
    std::replace(shown.begin(), shown.end(), '\n', ' ');  // the area wraps long text into lines
    INFO(shown);
    CHECK(shown.find("Load failed") != std::string::npos);
    CHECK(shown.find(error) != std::string::npos);
    CHECK(view.loadErrorShownForTest());

    // Selecting a preset again shows its description, no longer the error.
    view.onPresetSelected(0);
    CHECK_FALSE(view.loadErrorShownForTest());
    CHECK(view.descriptionTextForTest().find("Load failed") == std::string::npos);
    view.close();
}

}} // namespace KRATE_UNITY_ID
