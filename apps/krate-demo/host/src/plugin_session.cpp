// Krate Demo host: the one loaded plugin instance (plan §3.16; FR-002 to FR-006, DS4, DS15). Load order (FR-003,
// plugprovider.cpp:127-224 setupPlugin, :226-237 connectComponents): class pick, setPluginContext(&hostApp_)
// (plugprovider.h:99), PlugProvider(factory, classInfo, true) (:44), initialize() (:47), setComponentHandler, component
// getState -> controller setComponentState, activateBus, setBusArrangements, setupProcessing, setActive(true),
// setProcessing(true); every call one setupCalls row with its tresult and thread, in the reply and in the host log's
// setup_calls line (recreate: its recreate line). Controller and component-state calls
// go through PluginUiCalls / PluginComponentCalls (plugin_ui_calls.cpp, FR-124). Thread: UI.
//
// A call fails the load when it answers neither kResultOk nor kNotImplemented: FR-003 accepts setProcessing's
// kNotImplemented (P1-01, results.md:33), and the SDK's own Component::getState and EditController::setComponentState
// answer kNotImplemented for a plugin without state (vsteditcontroller.cpp:54-57), which the in-process double is.
#include "plugin_session.h"

#include "component_handler.h"
#include "host_log.h"
#include "host_sync.h"
#include "module_path_guard.h"
#include "process_config.h"
#include "state_blob.h"

#include "pluginterfaces/base/funknownimpl.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/vstspeaker.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/utility/stringconvert.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Krate::DemoHost {

namespace {

using Steinberg::tresult;
using Steinberg::Vst::BusDirections;
using Steinberg::Vst::MediaTypes;

// The `path` of the `load` log line for a factory that came from no module (DS15).
constexpr const char* kInProcessFactoryPath = "in-process factory";

const char* resultName(tresult result) noexcept
{
    switch (result) {
    case Steinberg::kResultOk: return "kResultOk";
    case Steinberg::kResultFalse: return "kResultFalse";
    case Steinberg::kNotImplemented: return "kNotImplemented";
    case Steinberg::kInvalidArgument: return "kInvalidArgument";
    case Steinberg::kNoInterface: return "kNoInterface";
    case Steinberg::kInternalError: return "kInternalError";
    case Steinberg::kNotInitialized: return "kNotInitialized";
    case Steinberg::kOutOfMemory: return "kOutOfMemory";
    default: return "unknown";
    }
}

const char* threadName() noexcept
{
    return sync::roleName(sync::thisThreadRole());
}

nlohmann::json stepRow(std::string_view step)
{
    return {{"step", std::string(step)}, {"thread", threadName()}};
}

bool acceptable(tresult result) noexcept
{
    return result == Steinberg::kResultOk || result == Steinberg::kNotImplemented;
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept
{
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (std::toupper(static_cast<unsigned char>(a[i])) != std::toupper(static_cast<unsigned char>(b[i])))
            return false;
    }
    return true;
}

std::string joined(const std::vector<std::string>& items)
{
    std::string out;
    for (const std::string& item : items) {
        if (!out.empty())
            out += ", ";
        out += item;
    }
    return out;
}

HostError loadFailed(const std::string& reason)
{
    HostError error{.name = HostErrorName::ModuleLoadFailed, .message = "the plugin did not load: " + reason,
                    .path = "/params/path"};
    error.data = {{"reason", reason}};
    return error;
}

// A read stream over a copy of `bytes` (MemoryStream copies on write, memorystream.cpp).
Steinberg::IPtr<Steinberg::MemoryStream> streamOf(const std::vector<std::byte>& bytes)
{
    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    Steinberg::int32 written = 0;
    std::vector<std::byte> copy = bytes; // IBStream::write takes a non-const buffer
    stream->write(copy.data(), static_cast<Steinberg::int32>(copy.size()), &written);
    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    return stream;
}

std::string busName(const Steinberg::Vst::BusInfo& info)
{
    return Steinberg::Vst::StringConvert::convert(info.name, 128);
}

} // namespace

PluginSession::PluginSession(HostLog& log, HostComponentHandler& handler) : log_(log), handler_(handler) {}

PluginSession::~PluginSession()
{
    try {
        unload();
    } catch (...) { // NOLINT(bugprone-empty-catch) a destructor must not throw; unload() releases before it logs
    }
}

Outcome<nlohmann::json> PluginSession::loadFromModule(const std::wstring& checkedPath,
                                                      const std::optional<std::string>& classId)
{
    if (loaded())
        return Outcome<nlohmann::json>::failure(
            HostError{.name = HostErrorName::PluginAlreadyLoaded,
                      .message = "a plugin is already loaded; plugin.unload it first",
                      .path = "/params/path"});

    // FR-002: the system VST3 folders are refused before Module::create, which is never logged for a refusal.
    Outcome<SystemRoots> roots = systemRootsFromEnvironment();
    if (!roots.ok())
        return Outcome<nlohmann::json>::failure(*roots.error);
    Outcome<std::wstring> allowed = checkModulePath(checkedPath, *roots.value);
    if (!allowed.ok())
        return Outcome<nlohmann::json>::failure(*allowed.error);

    const std::u8string u8path = std::filesystem::path(allowed.take()).u8string();
    const std::string path(u8path.begin(), u8path.end());
    std::string error;
    VST3::Hosting::Module::Ptr module = VST3::Hosting::Module::create(path, error); // module.h:160
    log_.line("Module::create", {{"path", path}, {"ok", module != nullptr}, {"error", error}});
    if (!module)
        return Outcome<nlohmann::json>::failure(loadFailed(error.empty() ? "Module::create failed" : error));

    module_ = std::move(module);
    Outcome<nlohmann::json> result = loadTail(module_->getFactory(), classId, path); // getFactory: module.h:170
    if (!result.ok())
        module_.reset(); // a class-pick refusal leaves the module here; a failed setup released it already
    return result;
}

Outcome<nlohmann::json> PluginSession::loadFromFactory(const VST3::Hosting::PluginFactory& factory,
                                                       const std::optional<std::string>& classId)
{
    if (loaded())
        return Outcome<nlohmann::json>::failure(
            HostError{.name = HostErrorName::PluginAlreadyLoaded,
                      .message = "a plugin is already loaded; plugin.unload it first",
                      .path = "/params"});
    return loadTail(factory, classId, kInProcessFactoryPath);
}

Outcome<nlohmann::json> PluginSession::loadTail(const VST3::Hosting::PluginFactory& factory,
                                                const std::optional<std::string>& classId, const std::string& logPath)
{
    // FR-003: the given class ID, or the only audio-module class; several and none given -> class_not_found naming
    // them.
    std::vector<VST3::Hosting::ClassInfo> audioClasses;
    for (const VST3::Hosting::ClassInfo& info : factory.classInfos()) {
        if (info.category() == kVstAudioEffectClass)
            audioClasses.push_back(info);
    }
    std::vector<std::string> ids;
    ids.reserve(audioClasses.size());
    for (const VST3::Hosting::ClassInfo& info : audioClasses)
        ids.push_back(info.ID().toString());

    std::optional<VST3::Hosting::ClassInfo> picked;
    if (classId) {
        for (std::size_t i = 0; i < audioClasses.size(); ++i) {
            if (equalsIgnoreCase(ids[i], *classId)) {
                picked = audioClasses[i];
                break;
            }
        }
        if (!picked)
            return Outcome<nlohmann::json>::failure(HostError{
                .name = HostErrorName::ClassNotFound,
                .message = "no audio module class " + *classId + " in the module; its audio module classes: " +
                    (ids.empty() ? std::string("none") : joined(ids)),
                .path = "/params/classId"});
    } else if (audioClasses.size() == 1) {
        picked = audioClasses.front();
    } else {
        return Outcome<nlohmann::json>::failure(HostError{
            .name = HostErrorName::ClassNotFound,
            .message = audioClasses.empty() ? std::string("the module holds no audio module class")
                                 : "the module holds " + std::to_string(audioClasses.size()) +
                                       " audio module classes (" + joined(ids) + "); plugin.load needs a classId",
            .path = "/params"});
    }

    factory_.emplace(factory);
    loadedClass_ = LoadedClass{*picked};
    // FR-003: PlugProvider takes no context; initialize() reads the process global (plugprovider.cpp:62-67).
    Steinberg::Vst::PluginContextFactory::instance().setPluginContext(&hostApp_);

    nlohmann::json calls = nlohmann::json::array();
    Outcome<void> setup = setupInstance(nullptr, calls);
    const std::string loadedId = picked->ID().toString();
    const nlohmann::json lastResult = calls.empty() ? nlohmann::json(0) : calls.back().at("result");
    // FR-003: every call with its tresult and thread in the host log, whether the load succeeded or not.
    log_.line("setup_calls", {{"classId", loadedId}, {"calls", calls}, {"ok", setup.ok()}});
    if (!setup.ok()) {
        // A successful load is logged once, by HostMethods (its "load" line and host.log notification).
        log_.line("load", {{"path", logPath}, {"classId", loadedId}, {"result", lastResult}});
        (void)releaseAll(); // the instance, the factory, the module and the context
        return Outcome<nlohmann::json>::failure(*setup.error);
    }
    unloadSteps_ = nlohmann::json::array();
    return Outcome<nlohmann::json>::success(loadReply(*picked, calls));
}

Outcome<void> PluginSession::setupInstance(const StateBlobs* apply, nlohmann::json& calls)
{
    if (!loadedClass_.has_value()) // both callers pick the class first
        return Outcome<void>::failure(loadFailed("no class is picked"));
    const auto record = [&calls](std::string_view call, tresult result) {
        calls.push_back({{"call", std::string(call)},
                         {"result", static_cast<std::int64_t>(result)},
                         {"resultName", resultName(result)},
                         {"thread", threadName()}});
        return acceptable(result);
    };
    const auto failed = [](std::string_view call, tresult result) {
        return Outcome<void>::failure(
            loadFailed(std::string(call) + " answered " + resultName(result) + " (" + std::to_string(result) + ")"));
    };

    // PlugProvider::initialize creates, initializes and connects component and controller (plugprovider.cpp:127-237).
    provider_ = Steinberg::owned(new Steinberg::Vst::PlugProvider(*factory_, loadedClass_->info, true));
    constexpr std::string_view kInitialize = "initialize";
    const tresult initialized = provider_->initialize() ? Steinberg::kResultOk : Steinberg::kResultFalse;
    if (!record(kInitialize, initialized) || initialized != Steinberg::kResultOk)
        return failed(kInitialize, initialized);

    component_ = provider_->getComponentPtr();
    const Steinberg::IPtr<Steinberg::Vst::IEditController> controller = provider_->getControllerPtr();
    processor_ = Steinberg::U::cast<Steinberg::Vst::IAudioProcessor>(component_);
    if (!component_ || !controller || !processor_) {
        constexpr std::string_view kInterfaces = "queryInterface (IComponent, IEditController, IAudioProcessor)";
        record(kInterfaces, Steinberg::kNoInterface);
        return failed(kInterfaces, Steinberg::kNoInterface);
    }
    ui_.rebind(controller.get());

    constexpr std::string_view kHandler = "setComponentHandler";
    const tresult handler = ui_.setComponentHandler(static_cast<Steinberg::Vst::IComponentHandler*>(&handler_));
    if (!record(kHandler, handler))
        return failed(kHandler, handler);

    // P1-01, hosting.md:77-78: the component state to the controller once after initialize.
    PluginComponentCalls componentCalls(component_.get());
    {
        auto stream = Steinberg::owned(new Steinberg::MemoryStream());
        constexpr std::string_view kGetState = "getState";
        const tresult got = componentCalls.getState(stream);
        if (!record(kGetState, got))
            return failed(kGetState, got);
        constexpr std::string_view kTransfer = "setComponentState";
        if (got == Steinberg::kResultOk) {
            stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
            const tresult transferred = ui_.setComponentState(stream);
            if (!record(kTransfer, transferred))
                return failed(kTransfer, transferred);
        } else {
            record("setComponentState skipped: no component state", Steinberg::kResultOk);
        }
    }

    // DS4 (state.apply): the given state before activation, in vstpresetfile.cpp's order: component setState,
    // controller setComponentState, controller setState. An empty blob is not sent.
    if (apply != nullptr) {
        if (!apply->component.empty()) {
            const auto stream = streamOf(apply->component);
            constexpr std::string_view kSetState = "setState";
            const tresult set = componentCalls.setState(stream);
            if (!record(kSetState, set))
                return failed(kSetState, set);
            stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
            constexpr std::string_view kTransfer = "setComponentState (applied)";
            const tresult transferred = ui_.setComponentState(stream);
            if (!record(kTransfer, transferred))
                return failed(kTransfer, transferred);
        }
        if (!apply->controller.empty()) {
            const auto stream = streamOf(apply->controller);
            constexpr std::string_view kControllerState = "setState";
            const tresult set = ui_.setControllerState(stream);
            if (!record(kControllerState, set))
                return failed(kControllerState, set);
        }
    }

    // FR-003: the event input and the main audio output (ivstcomponent.h activateBus); an absent bus is skipped.
    const Steinberg::int32 eventInputs = component_->getBusCount(MediaTypes::kEvent, BusDirections::kInput);
    const Steinberg::int32 audioInputs = component_->getBusCount(MediaTypes::kAudio, BusDirections::kInput);
    const Steinberg::int32 audioOutputs = component_->getBusCount(MediaTypes::kAudio, BusDirections::kOutput);
    if (eventInputs > 0) {
        constexpr std::string_view kEventBus = "activateBus(kEvent, kInput, 0, true)";
        const tresult activated = component_->activateBus(MediaTypes::kEvent, BusDirections::kInput, 0, 1u);
        if (!record(kEventBus, activated))
            return failed(kEventBus, activated);
    } else {
        record("activateBus(kEvent, kInput, 0) skipped: no event input bus", Steinberg::kResultOk);
    }
    if (audioOutputs > 0) {
        constexpr std::string_view kOutputBus = "activateBus(kAudio, kOutput, 0, true)";
        const tresult activated = component_->activateBus(MediaTypes::kAudio, BusDirections::kOutput, 0, 1u);
        if (!record(kOutputBus, activated))
            return failed(kOutputBus, activated);
    } else {
        record("activateBus(kAudio, kOutput, 0) skipped: no audio output bus", Steinberg::kResultOk);
    }

    // Each bus keeps the arrangement it reports; the main output is stereo, the default layout (FR-020).
    std::vector<Steinberg::Vst::SpeakerArrangement> inputs(static_cast<std::size_t>(std::max(audioInputs, 0)));
    std::vector<Steinberg::Vst::SpeakerArrangement> outputs(static_cast<std::size_t>(std::max(audioOutputs, 0)));
    for (std::size_t i = 0; i < inputs.size(); ++i) {
        if (processor_->getBusArrangement(BusDirections::kInput, static_cast<Steinberg::int32>(i), inputs[i]) !=
            Steinberg::kResultOk)
            inputs[i] = Steinberg::Vst::SpeakerArr::kStereo;
    }
    for (std::size_t i = 0; i < outputs.size(); ++i) {
        if (processor_->getBusArrangement(BusDirections::kOutput, static_cast<Steinberg::int32>(i), outputs[i]) !=
            Steinberg::kResultOk)
            outputs[i] = Steinberg::Vst::SpeakerArr::kStereo;
    }
    if (!outputs.empty())
        outputs.front() = Steinberg::Vst::SpeakerArr::kStereo;
    constexpr std::string_view kArrangements = "setBusArrangements";
    const tresult arranged =
        processor_->setBusArrangements(inputs.data(), static_cast<Steinberg::int32>(inputs.size()), outputs.data(),
                                       static_cast<Steinberg::int32>(outputs.size()));
    if (!record(kArrangements, arranged))
        return failed(kArrangements, arranged);

    // The default configuration (FR-020, PD18); process.configure sets the effective one.
    const ProcessConfig defaults{};
    Steinberg::Vst::ProcessSetup processSetup{.processMode = Steinberg::Vst::kRealtime,
                                              .symbolicSampleSize = Steinberg::Vst::kSample32,
                                              .maxSamplesPerBlock = static_cast<Steinberg::int32>(defaults.blockSize),
                                              .sampleRate = static_cast<double>(defaults.sampleRate)};
    constexpr std::string_view kSetup = "setupProcessing";
    const tresult setupResult = processor_->setupProcessing(processSetup);
    if (!record(kSetup, setupResult))
        return failed(kSetup, setupResult);

    constexpr std::string_view kActive = "setActive(true)";
    const tresult active = component_->setActive(1u);
    if (!record(kActive, active))
        return failed(kActive, active);

    // FR-003: kNotImplemented is logged, not an error (P1-01: a product plugin answers 0x80004001).
    constexpr std::string_view kProcessing = "setProcessing(true)";
    const tresult processing = processor_->setProcessing(1u);
    if (!record(kProcessing, processing))
        return failed(kProcessing, processing);

    // The dump the protocol lists and the snapshot the IPC thread validates against (plan §3.12).
    dump_.setHasEventBus(eventInputs > 0);
    rebuildDump();
    if (onInstanceReady_)
        onInstanceReady_(controller.get());
    return Outcome<void>::success();
}

nlohmann::json PluginSession::releaseInstance()
{
    if (beforeInstanceRelease_)
        beforeInstanceRelease_(); // while the controller still lives
    nlohmann::json steps = nlohmann::json::array();
    // Plan §3.12: an upload arriving from now on is refused no_plugin_loaded, never validated against freed state.
    dump_.publishNull();
    steps.push_back(stepRow("publish null dump snapshot"));
    if (processor_) {
        (void)processor_->setProcessing(0u);
        steps.push_back(stepRow("setProcessing(false)"));
    }
    if (component_) {
        (void)component_->setActive(0u);
        steps.push_back(stepRow("setActive(false)"));
    }
    ui_.rebind(nullptr);
    processor_ = nullptr;
    component_ = nullptr;
    if (provider_) {
        provider_ = nullptr; // ~PlugProvider: disconnect, terminate, release (plugprovider.cpp:46-49, :276-311)
        steps.push_back(stepRow("terminate and release component and controller (PlugProvider)"));
    }
    return steps;
}

nlohmann::json PluginSession::releaseAll()
{
    nlohmann::json steps = releaseInstance();
    loadedClass_.reset();
    factory_.reset(); // before the module: the factory lives in the module's code
    if (module_) {
        module_.reset();
        steps.push_back(stepRow("release module"));
    }
    // FR-003: after the instance is released.
    Steinberg::Vst::PluginContextFactory::instance().setPluginContext(nullptr);
    steps.push_back(stepRow("setPluginContext(nullptr)"));
    return steps;
}

nlohmann::json PluginSession::loadReply(const VST3::Hosting::ClassInfo& info, const nlohmann::json& calls)
{
    const std::string classId = info.ID().toString();
    std::string controllerClassId = classId; // a single-component plugin is its own controller
    Steinberg::TUID controllerTuid{};
    if (component_->getControllerClassId(controllerTuid) == Steinberg::kResultOk)
        controllerClassId = VST3::UID(controllerTuid).toString();

    const auto busesOf = [this](Steinberg::Vst::BusDirection direction) {
        nlohmann::json buses = nlohmann::json::array();
        const Steinberg::int32 count = component_->getBusCount(MediaTypes::kAudio, direction);
        for (Steinberg::int32 i = 0; i < count; ++i) {
            Steinberg::Vst::BusInfo bus{};
            if (component_->getBusInfo(MediaTypes::kAudio, direction, i, bus) != Steinberg::kResultOk)
                continue;
            buses.push_back({{"name", busName(bus)}, {"channels", std::max(bus.channelCount, 0)}});
        }
        return buses;
    };

    return {
        {"classInfo",
         {{"name", info.name()},
          {"vendor", info.vendor()},
          {"version", info.version()},
          {"sdkVersion", info.sdkVersion()},
          {"category", info.category()},
          {"classId", classId},
          {"controllerClassId", controllerClassId}}},
        {"parameterCount", dump_.toJson().size()},
        {"tailSamples", std::to_string(processor_->getTailSamples())},
        {"latencySamples", processor_->getLatencySamples()},
        {"buses",
         {{"audioInputs", busesOf(BusDirections::kInput)},
          {"audioOutputs", busesOf(BusDirections::kOutput)},
          {"eventInputs", std::max(component_->getBusCount(MediaTypes::kEvent, BusDirections::kInput), 0)}}},
        {"setupCalls", calls},
    };
}

void PluginSession::unload()
{
    if (!loaded())
        return;
    // The "unload" line is written once, by the caller (HostMethods::unloadNow, HostApp::finishShutdown).
    unloadSteps_ = releaseAll();
}

nlohmann::json PluginSession::unloadSteps() const
{
    return unloadSteps_;
}

Outcome<void> PluginSession::recreate(const StateBlobs* apply)
{
    if (!loaded())
        return Outcome<void>::failure(HostError{.name = HostErrorName::NoPluginLoaded, .message = "no plugin is loaded",
                                                .path = "/params"});

    // DS4: the instance is destroyed and re-created from the same factory and class; the module stays loaded.
    nlohmann::json steps = releaseInstance();
    Steinberg::Vst::PluginContextFactory::instance().setPluginContext(&hostApp_);
    nlohmann::json calls = nlohmann::json::array();
    Outcome<void> setup = setupInstance(apply, calls);
    log_.line("recreate", {{"steps", steps}, {"setupCalls", calls}, {"ok", setup.ok()}});
    if (!setup.ok()) {
        nlohmann::json released = releaseAll(); // nothing is loaded after a failed recreate
        log_.line("unload", {{"steps", released}});
        unloadSteps_ = std::move(released);
        return setup;
    }
    return Outcome<void>::success();
}

bool PluginSession::loaded() const noexcept
{
    return provider_ != nullptr;
}

const LoadedClass* PluginSession::loadedClass() const noexcept
{
    return loadedClass_ ? &*loadedClass_ : nullptr;
}

Steinberg::Vst::IComponent* PluginSession::component() const
{
    return component_.get();
}

Steinberg::Vst::IAudioProcessor* PluginSession::processor() const
{
    return processor_.get();
}

PluginUiCalls& PluginSession::ui()
{
    return ui_;
}

ParameterDump& PluginSession::dump()
{
    return dump_;
}

void PluginSession::rebuildDump()
{
    dump_.rebuild(ui_);
    dump_.publish(readMidiMapping(ui_, dump_.draft(), log_));
}

void PluginSession::rereadMidiMapping()
{
    if (dump_.snapshot() == nullptr)
        return;
    dump_.publish(readMidiMapping(ui_, dump_.draft(), log_));
}

} // namespace Krate::DemoHost
