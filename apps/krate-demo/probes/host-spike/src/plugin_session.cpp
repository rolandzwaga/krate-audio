#if defined(_WIN32)

#include "plugin_session.h"

#include "logging_component_handler.h"
#include "rpc_server.h"
#include "thread_log.h"

#include "public.sdk/samples/vst-hosting/editorhost/source/platform/iplatform.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/plugprovider.h"
#include "public.sdk/source/vst/utility/stringconvert.h"
#include "public.sdk/source/vst/vstpresetfile.h"
#include "pluginterfaces/base/funknownimpl.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ipluginbase.h"

#include <nlohmann/json.hpp>

#include <cstring>
#include <utility>

namespace KrateDemo::Probe {

namespace {

using Steinberg::tresult;

std::string toUtf8(const std::wstring& text)
{
    // wchar_t is UTF-16 on Windows; stringconvert.h:36.
    return Steinberg::Vst::StringConvert::convert(std::u16string(text.begin(), text.end()));
}

std::string threadNameOrEmpty()
{
    const char* name = ThreadLog::threadName();
    return name != nullptr ? std::string(name) : std::string();
}

RpcError vstCallFailed(const std::string& call, const nlohmann::json& result)
{
    return RpcError{.code = -32012, .message = "VST call failed: " + call,
                    .data = {{"call", call}, {"tresult", result}}};
}

RpcError notLoaded()
{
    return RpcError{.code = -32010, .message = "no plugin loaded", .data = nlohmann::json::object()};
}

// A readable stream over a copy of the bytes (MemoryStream does not own given memory, memorystream.cpp:27-35).
Steinberg::IPtr<Steinberg::IBStream> readStream(std::vector<uint8_t>& copy)
{
    return Steinberg::owned(
        new Steinberg::MemoryStream(copy.data(), static_cast<Steinberg::TSize>(copy.size())));
}

nlohmann::json setupCallsJson(const std::vector<PluginSession::SetupCall>& calls)
{
    auto list = nlohmann::json::array();
    for (const auto& c : calls)
        list.push_back({{"call", c.call}, {"tresult", c.result}, {"thread", c.thread}, {"callNs", std::to_string(c.ns)}});
    return list;
}

// FR-041 / FR-043: PresetFile::loadPreset calls the component and the controller it is given directly
// (vstpresetfile.cpp:142-153: component setState, controller setComponentState, then controller setState when the
// preset holds controller state). These two forwarders stand in for them during the load, so each of those calls is
// recorded with its result and thread; every other method forwards unchanged. Never kept past the load.
std::string stateCall(const char* call, tresult result)
{
    return std::string(call) + " tresult=" + std::to_string(result) + " thread=" + threadNameOrEmpty();
}

class PresetLoadComponentProxy final
: public Steinberg::U::Implements<Steinberg::U::Directly<Steinberg::Vst::IComponent>,
                                  Steinberg::U::Indirectly<Steinberg::IPluginBase>> {
public:
    PresetLoadComponentProxy(Steinberg::Vst::IComponent& target, std::vector<std::string>& calls)
    : target_(target), calls_(calls) {}

    tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override { return target_.initialize(context); }
    tresult PLUGIN_API terminate() override { return target_.terminate(); }
    tresult PLUGIN_API getControllerClassId(Steinberg::TUID classId) override
    {
        return target_.getControllerClassId(classId);
    }
    tresult PLUGIN_API setIoMode(Steinberg::Vst::IoMode mode) override { return target_.setIoMode(mode); }
    Steinberg::int32 PLUGIN_API getBusCount(Steinberg::Vst::MediaType type, Steinberg::Vst::BusDirection dir) override
    {
        return target_.getBusCount(type, dir);
    }
    tresult PLUGIN_API getBusInfo(Steinberg::Vst::MediaType type, Steinberg::Vst::BusDirection dir,
                                  Steinberg::int32 index, Steinberg::Vst::BusInfo& bus) override
    {
        return target_.getBusInfo(type, dir, index, bus);
    }
    tresult PLUGIN_API getRoutingInfo(Steinberg::Vst::RoutingInfo& inInfo, Steinberg::Vst::RoutingInfo& outInfo) override
    {
        return target_.getRoutingInfo(inInfo, outInfo);
    }
    tresult PLUGIN_API activateBus(Steinberg::Vst::MediaType type, Steinberg::Vst::BusDirection dir,
                                   Steinberg::int32 index, Steinberg::TBool state) override
    {
        return target_.activateBus(type, dir, index, state);
    }
    tresult PLUGIN_API setActive(Steinberg::TBool state) override { return target_.setActive(state); }
    tresult PLUGIN_API setState(Steinberg::IBStream* state) override
    {
        const tresult result = target_.setState(state);
        calls_.push_back(stateCall("IComponent::setState", result));
        return result;
    }
    tresult PLUGIN_API getState(Steinberg::IBStream* state) override { return target_.getState(state); }

private:
    Steinberg::Vst::IComponent& target_;
    std::vector<std::string>& calls_;
};

class PresetLoadControllerProxy final
: public Steinberg::U::Implements<Steinberg::U::Directly<Steinberg::Vst::IEditController>,
                                  Steinberg::U::Indirectly<Steinberg::IPluginBase>> {
public:
    PresetLoadControllerProxy(Steinberg::Vst::IEditController& target, std::vector<std::string>& calls)
    : target_(target), calls_(calls) {}

    tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override { return target_.initialize(context); }
    tresult PLUGIN_API terminate() override { return target_.terminate(); }
    tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) override
    {
        const tresult result = target_.setComponentState(state);
        calls_.push_back(stateCall("IEditController::setComponentState", result));
        return result;
    }
    tresult PLUGIN_API setState(Steinberg::IBStream* state) override
    {
        const tresult result = target_.setState(state);
        calls_.push_back(stateCall("IEditController::setState", result));
        return result;
    }
    tresult PLUGIN_API getState(Steinberg::IBStream* state) override { return target_.getState(state); }
    Steinberg::int32 PLUGIN_API getParameterCount() override { return target_.getParameterCount(); }
    tresult PLUGIN_API getParameterInfo(Steinberg::int32 paramIndex, Steinberg::Vst::ParameterInfo& info) override
    {
        return target_.getParameterInfo(paramIndex, info);
    }
    tresult PLUGIN_API getParamStringByValue(Steinberg::Vst::ParamID id, Steinberg::Vst::ParamValue valueNormalized,
                                             Steinberg::Vst::String128 string) override
    {
        return target_.getParamStringByValue(id, valueNormalized, string);
    }
    tresult PLUGIN_API getParamValueByString(Steinberg::Vst::ParamID id, Steinberg::Vst::TChar* string,
                                             Steinberg::Vst::ParamValue& valueNormalized) override
    {
        return target_.getParamValueByString(id, string, valueNormalized);
    }
    Steinberg::Vst::ParamValue PLUGIN_API normalizedParamToPlain(Steinberg::Vst::ParamID id,
                                                                 Steinberg::Vst::ParamValue valueNormalized) override
    {
        return target_.normalizedParamToPlain(id, valueNormalized);
    }
    Steinberg::Vst::ParamValue PLUGIN_API plainParamToNormalized(Steinberg::Vst::ParamID id,
                                                                 Steinberg::Vst::ParamValue plainValue) override
    {
        return target_.plainParamToNormalized(id, plainValue);
    }
    Steinberg::Vst::ParamValue PLUGIN_API getParamNormalized(Steinberg::Vst::ParamID id) override
    {
        return target_.getParamNormalized(id);
    }
    tresult PLUGIN_API setParamNormalized(Steinberg::Vst::ParamID id, Steinberg::Vst::ParamValue value) override
    {
        return target_.setParamNormalized(id, value);
    }
    tresult PLUGIN_API setComponentHandler(Steinberg::Vst::IComponentHandler* handler) override
    {
        return target_.setComponentHandler(handler);
    }
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString name) override { return target_.createView(name); }

private:
    Steinberg::Vst::IEditController& target_;
    std::vector<std::string>& calls_;
};

} // namespace

PluginSession::PluginSession(ThreadLog& log, LoggingComponentHandler& handler, Steinberg::Vst::HostApplication& hostApp)
: log_(log), handler_(handler), hostApp_(hostApp)
{
}

PluginSession::~PluginSession()
{
    try {
        terminate();
    } catch (...) { // NOLINT(bugprone-empty-catch) a destructor must not throw; terminate() logs what it can
    }
}

PluginSession::SetupCall PluginSession::setupCall(const char* call, tresult result)
{
    SetupCall entry {.call = call, .result = result, .thread = threadNameOrEmpty(), .ns = ThreadLog::nowNs()};
    log_.line("setup_call", {{"call", entry.call}, {"tresult", result}});
    return entry;
}

void PluginSession::logStateTransfer(const char* where, size_t bytes, tresult result)
{
    // FR-043: every place the spike itself moves component state to the controller.
    log_.line("state_transfer", {{"where", where}, {"bytes", bytes}, {"tresult", result}});
}

void PluginSession::requireLoaded() const
{
    if (!module_ || !component_ || !controller_ || !processor_)
        throw notLoaded();
}

PluginSession::LoadResult PluginSession::load(const std::wstring& path, const std::optional<std::string>& uid,
                                              double sr, int32_t block)
{
    if (module_)
        throw RpcError{.code = -32010, .message = "a plugin is already loaded", .data = nlohmann::json::object()};
    const int64_t startNs = ThreadLog::nowNs();

    std::optional<VST3::UID> wanted;
    if (uid) {
        auto parsed = VST3::UID::fromString(*uid); // uid.h:205 (32 hex digits)
        if (!parsed)
            throw RpcError{.code = -32602, .message = "classId is not 32 hex digits", .data = {{"classId", *uid}}};
        wanted = *parsed;
    }

    // As editorhost.cpp:272; SpikeApp sets it too (plan §3.2.3). PlugProvider::initialize reads it
    // (plugprovider.cpp:61-68).
    Steinberg::Vst::PluginContextFactory::instance().setPluginContext(&hostApp_);

    const std::string utf8Path = toUtf8(path);
    std::string error;
    auto module = VST3::Hosting::Module::create(utf8Path, error); // module.h:160
    log_.line("module_create", {{"path", utf8Path}, {"ok", module != nullptr}, {"error", error}});
    if (!module)
        throw ModuleLoadError{"Module::create failed: " + error};

    const auto& factory = module->getFactory();
    // editorhost.cpp:151-152 (the Win32 platform returns nullptr, win32/platform.cpp:102-105).
    if (auto* factoryContext = Steinberg::Vst::EditorHost::IPlatform::instance().getPluginFactoryContext())
        factory.setHostContext(factoryContext);

    // editorhost.cpp:153-167: the first kVstAudioEffectClass, or the one whose ID equals uid.
    std::optional<VST3::Hosting::ClassInfo> picked;
    for (const auto& classInfo : factory.classInfos()) {
        if (classInfo.category() != kVstAudioEffectClass)
            continue;
        if (wanted && *wanted != classInfo.ID())
            continue;
        picked = classInfo;
        break;
    }
    if (!picked) {
        log_.line("class_pick", {{"found", false}, {"classId", uid ? nlohmann::json(*uid) : nlohmann::json()}});
        throw ModuleLoadError{uid ? "no audio module class with UID " + *uid : std::string("no audio module class")};
    }
    log_.line("class_pick", {{"found", true}, {"cid", picked->ID().toString()}, {"name", picked->name()}});

    module_ = std::move(module);
    classInfo_ = *picked;
    sampleRate_ = sr;
    blockSize_ = block;
    // Contents/Resources/moduleinfo.json when it exists (module_win32.cpp:615-635).
    moduleInfoPath_.reset();
    if (auto infoPath = VST3::Hosting::Module::getModuleInfoPath(utf8Path))
        moduleInfoPath_ = *infoPath;

    try {
        return createInstance(startNs);
    } catch (...) {
        releaseInstance();
        module_.reset();
        throw;
    }
}

PluginSession::LoadResult PluginSession::createInstance(int64_t startNs)
{
    std::vector<SetupCall> setup;
    auto require = [&](const char* call, tresult result) {
        setup.push_back(setupCall(call, result));
        if (result != Steinberg::kResultOk)
            throw vstCallFailed(call, result);
    };

    // PD3: PlugProvider creates and initialises component and controller; the connection is re-made through
    // logging proxies.
    provider_ = Steinberg::owned(new SpikePlugProvider(module_->getFactory(), classInfo_, true));
    const bool initialized = provider_->initializeWithLogging(log_);
    setup.push_back(setupCall("SpikePlugProvider::initializeWithLogging",
                              initialized ? Steinberg::kResultOk : Steinberg::kResultFalse));
    if (!initialized)
        throw vstCallFailed("SpikePlugProvider::initializeWithLogging", Steinberg::kResultFalse);

    component_ = provider_->getComponentPtr();
    controller_ = provider_->getControllerPtr();
    processor_ = Steinberg::U::cast<Steinberg::Vst::IAudioProcessor>(component_);
    if (!component_ || !controller_ || !processor_)
        throw vstCallFailed("queryInterface (IComponent, IEditController, IAudioProcessor)", Steinberg::kNoInterface);

    // FR-020 step 1 (ivsteditcontroller.h:531).
    require("IEditController::setComponentHandler", controller_->setComponentHandler(&handler_));

    // FR-020 step 2: component state to the controller (ivstcomponent.h:204, ivsteditcontroller.h:474).
    {
        auto stream = Steinberg::owned(new Steinberg::MemoryStream());
        require("IComponent::getState", component_->getState(stream));
        stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
        const tresult transfer = controller_->setComponentState(stream);
        logStateTransfer("FR-020 step 2 (after initialize)", static_cast<size_t>(stream->getSize()), transfer);
        require("IEditController::setComponentState", transfer);
    }

    // FR-020 step 3 (ivstcomponent.h:191). A bus the plugin does not have is recorded as skipped, not called.
    using Steinberg::Vst::BusDirections;
    using Steinberg::Vst::MediaTypes;
    if (component_->getBusCount(MediaTypes::kEvent, BusDirections::kInput) > 0)
        require("IComponent::activateBus(kEvent, kInput, 0, true)",
                component_->activateBus(MediaTypes::kEvent, BusDirections::kInput, 0, true));
    else
        setup.push_back(setupCall("IComponent::activateBus(kEvent, kInput, 0) skipped: no event input bus",
                                  Steinberg::kResultOk));
    if (component_->getBusCount(MediaTypes::kAudio, BusDirections::kOutput) > 0)
        require("IComponent::activateBus(kAudio, kOutput, 0, true)",
                component_->activateBus(MediaTypes::kAudio, BusDirections::kOutput, 0, true));
    else
        setup.push_back(setupCall("IComponent::activateBus(kAudio, kOutput, 0) skipped: no audio output bus",
                                  Steinberg::kResultOk));

    // FR-020 step 4 (ivstaudioprocessor.h:331).
    Steinberg::Vst::ProcessSetup processSetup {.processMode = Steinberg::Vst::kRealtime,
                                               .symbolicSampleSize = Steinberg::Vst::kSample32,
                                               .maxSamplesPerBlock = blockSize_,
                                               .sampleRate = sampleRate_};
    require("IAudioProcessor::setupProcessing", processor_->setupProcessing(processSetup));

    // FR-020 step 5, on the UI thread before the audio thread starts (ivstcomponent.h:196, ivstaudioprocessor.h:343).
    require("IComponent::setActive(true)", component_->setActive(true));
    active_ = true;
    {
        // The SDK's own AudioEffect::setProcessing returns kNotImplemented (vstaudioeffect.cpp:164-167), so a host
        // must accept it: recorded as returned, not an error.
        const tresult processing = processor_->setProcessing(true);
        setup.push_back(setupCall("IAudioProcessor::setProcessing(true)", processing));
        if (processing != Steinberg::kResultOk && processing != Steinberg::kNotImplemented)
            throw vstCallFailed("IAudioProcessor::setProcessing(true)", processing);
        processing_ = true;
    }

    // Every ParameterInfo (SC-010 readback, edge case "Unknown parameter ID").
    params_.clear();
    const int32_t paramCount = controller_->getParameterCount();
    auto paramList = nlohmann::json::array();
    for (int32_t index = 0; index < paramCount; ++index) {
        Steinberg::Vst::ParameterInfo info {};
        const tresult result = controller_->getParameterInfo(index, info);
        if (result != Steinberg::kResultOk) {
            paramList.push_back({{"index", index}, {"tresult", result}});
            continue;
        }
        params_[info.id] = info;
        paramList.push_back({{"index", index},
                             {"id", info.id},
                             {"title", Steinberg::Vst::StringConvert::convert(info.title)},
                             {"units", Steinberg::Vst::StringConvert::convert(info.units)},
                             {"stepCount", info.stepCount},
                             {"defaultNormalizedValue", info.defaultNormalizedValue},
                             {"flags", info.flags}});
    }
    log_.line("parameters", {{"count", paramCount}, {"parameters", paramList}});

    // The controller class: the ID the component names (ivstcomponent.h:164, as plugprovider.cpp:169 asks it),
    // looked up among the factory's kVstComponentControllerClass class infos.
    controllerUid_.reset();
    Steinberg::TUID controllerTuid {};
    const tresult cidResult = component_->getControllerClassId(controllerTuid);
    bool inFactory = false;
    if (cidResult == Steinberg::kResultOk) {
        const VST3::UID named(controllerTuid);
        for (const auto& classInfo : module_->getFactory().classInfos()) {
            if (classInfo.category() == kVstComponentControllerClass && classInfo.ID() == named) {
                controllerUid_ = classInfo.ID();
                inFactory = true;
                break;
            }
        }
    }
    const std::string controllerCid = controllerUid_ ? controllerUid_->toString() : std::string();
    log_.line("controller_class", {{"getControllerClassId", cidResult}, {"cid", controllerCid}, {"inFactory", inFactory}});

    LoadResult result {.loadNs = ThreadLog::nowNs() - startNs,
                       .info = classInfo_,
                       .controllerCid = controllerCid,
                       .moduleInfoPath = moduleInfoPath_,
                       .paramCount = paramCount,
                       .setup = std::move(setup)};
    log_.line("load", {{"loadNs", std::to_string(result.loadNs)},
                       {"cid", classInfo_.ID().toString()},
                       {"controllerCid", controllerCid},
                       {"moduleInfoPath", moduleInfoPath_ ? nlohmann::json(*moduleInfoPath_) : nlohmann::json()},
                       {"paramCount", paramCount},
                       {"setupCalls", setupCallsJson(result.setup)}});
    return result;
}

std::vector<uint8_t> PluginSession::getState()
{
    requireLoaded();
    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    const tresult result = component_->getState(stream);
    const auto size = static_cast<size_t>(stream->getSize());
    log_.line("get_state", {{"tresult", result}, {"bytes", size}});
    if (result != Steinberg::kResultOk)
        throw vstCallFailed("IComponent::getState", result);
    std::vector<uint8_t> bytes(size);
    if (size > 0)
        std::memcpy(bytes.data(), stream->getData(), size);
    return bytes;
}

Steinberg::tresult PluginSession::setState(std::span<const uint8_t> bytes, bool transferToController)
{
    requireLoaded();
    std::vector<uint8_t> copy(bytes.begin(), bytes.end());
    const tresult result = component_->setState(readStream(copy));
    log_.line("set_state", {{"tresult", result}, {"bytes", copy.size()}, {"transferToController", transferToController}});
    if (result != Steinberg::kResultOk || !transferToController)
        return result;
    const tresult transfer = controller_->setComponentState(readStream(copy));
    logStateTransfer("after IComponent::setState (FR-042 route 1)", copy.size(), transfer);
    return transfer;
}

std::map<Steinberg::Vst::ParamID, double> PluginSession::freshReadback(std::span<const Steinberg::Vst::ParamID> ids)
{
    const std::vector<uint8_t> state = getState();
    return freshReadback(ids, state);
}

std::map<Steinberg::Vst::ParamID, double> PluginSession::freshReadback(std::span<const Steinberg::Vst::ParamID> ids,
                                                                       std::span<const uint8_t> state)
{
    requireLoaded();
    if (!controllerUid_)
        throw vstCallFailed("IComponent::getControllerClassId (no controller class in the factory)", nullptr);

    // PluginFactory::createInstance hides the factory's tresult (module.h:185-192): a failure is reported without one.
    auto freshController = module_->getFactory().createInstance<Steinberg::Vst::IEditController>(*controllerUid_);
    if (!freshController)
        throw vstCallFailed("IPluginFactory::createInstance<IEditController>", nullptr);
    auto base = Steinberg::U::cast<Steinberg::IPluginBase>(freshController);
    if (!base)
        throw vstCallFailed("queryInterface (IPluginBase)", Steinberg::kNoInterface);
    const tresult initResult = base->initialize(&hostApp_);
    if (initResult != Steinberg::kResultOk) {
        log_.line("fresh_readback", {{"initialize", initResult}});
        throw vstCallFailed("IPluginBase::initialize (fresh controller)", initResult);
    }

    std::map<Steinberg::Vst::ParamID, double> values;
    std::vector<uint8_t> copy(state.begin(), state.end());
    const tresult stateResult = freshController->setComponentState(readStream(copy));
    if (stateResult == Steinberg::kResultOk) {
        for (const auto id : ids)
            values[id] = freshController->getParamNormalized(id);
    }
    const tresult terminateResult = base->terminate();
    log_.line("fresh_readback", {{"initialize", initResult},
                                 {"setComponentState", stateResult},
                                 {"terminate", terminateResult},
                                 {"stateBytes", copy.size()},
                                 {"ids", ids.size()}});
    if (stateResult != Steinberg::kResultOk)
        throw vstCallFailed("IEditController::setComponentState (fresh controller)", stateResult);
    return values;
}

PluginSession::PresetResult PluginSession::loadPreset(const std::wstring& path)
{
    requireLoaded();
    PresetResult result {.ok = false, .calls = {}};
    const std::string utf8Path = toUtf8(path);

    // FileStream::open calls fopen (vstpresetfile.cpp:664-668), which reads the name in the process's ANSI code page:
    // a path outside it fails here and is reported as an open failure.
    auto stream = Steinberg::owned(Steinberg::Vst::FileStream::open(utf8Path.c_str(), "rb"));
    if (!stream) {
        result.calls.emplace_back("FileStream::open failed");
        log_.line("load_preset", {{"path", utf8Path}, {"ok", false}, {"calls", result.calls}});
        return result;
    }
    result.calls.emplace_back("FileStream::open");

    (void)handler_.takeCalls(); // every earlier call is already in the log; keep only the ones this load causes
    // vstpresetfile.h:186; the class check, component setState, controller setComponentState and controller state
    // are vstpresetfile.cpp:122-155.
    std::vector<std::string> stateCalls;
    auto componentProxy = Steinberg::owned(new PresetLoadComponentProxy(*component_, stateCalls));
    auto controllerProxy = Steinberg::owned(new PresetLoadControllerProxy(*controller_, stateCalls));
    result.ok = Steinberg::Vst::PresetFile::loadPreset(stream, Steinberg::FUID::fromTUID(classInfo_.ID().data()),
                                                       componentProxy, controllerProxy);
    result.calls.insert(result.calls.end(), stateCalls.begin(), stateCalls.end());
    result.calls.push_back(std::string("PresetFile::loadPreset -> ") + (result.ok ? "true" : "false"));
    for (const auto& call : handler_.takeCalls()) {
        result.calls.push_back("handler " + call.call + " id=" + std::to_string(call.id) +
                               " value=" + std::to_string(call.value) + " flags=" + std::to_string(call.flags) +
                               " thread=" + call.thread);
    }
    // FR-043: PresetFile moves the component state to the controller itself (vstpresetfile.cpp:148), observed through
    // PresetLoadControllerProxy. A refused preset (another class ID) reaches neither call: no transfer is logged.
    for (const auto& call : stateCalls) {
        if (call.rfind("IEditController::setComponentState", 0) == 0)
            log_.line("state_transfer", {{"where", "PresetFile::loadPreset (component state to controller)"},
                                          {"observed", true}, {"call", call}, {"loadPresetOk", result.ok}});
    }
    log_.line("load_preset", {{"path", utf8Path}, {"ok", result.ok}, {"calls", result.calls}});
    return result;
}

PluginSession::LoadResult PluginSession::recreate()
{
    requireLoaded();
    const int64_t startNs = ThreadLog::nowNs();
    log_.line("recreate", {{"step", "release instance"}});
    releaseInstance();
    // The module stays loaded: the instance is destroyed and re-created, as a host re-instantiating a plugin does.
    try {
        return createInstance(startNs);
    } catch (...) {
        releaseInstance();
        throw;
    }
}

void PluginSession::deactivate()
{
    if (processing_ && processor_) {
        const tresult result = processor_->setProcessing(false);
        log_.line("deactivate", {{"call", "IAudioProcessor::setProcessing(false)"}, {"tresult", result}});
    }
    processing_ = false;
    if (active_ && component_) {
        const tresult result = component_->setActive(false);
        log_.line("deactivate", {{"call", "IComponent::setActive(false)"}, {"tresult", result}});
    }
    active_ = false;
}

void PluginSession::markDeactivated() noexcept
{
    processing_ = false;
    active_ = false;
}

void PluginSession::releaseInstance()
{
    deactivate();
    params_.clear();
    controllerUid_.reset();
    processor_ = nullptr;
    controller_ = nullptr;
    component_ = nullptr;
    if (provider_) {
        provider_ = nullptr; // ~PlugProvider: disconnect, terminate, release (plugprovider.cpp:46-49, :276-311)
        log_.line("provider_released", nlohmann::json::object());
    }
}

void PluginSession::terminate()
{
    if (!module_ && !provider_)
        return;
    releaseInstance();
    module_.reset();
    log_.line("terminate", {{"step", "PlugProvider released, module released"}});
}

std::optional<Steinberg::Vst::ParameterInfo> PluginSession::paramInfo(Steinberg::Vst::ParamID id)
{
    const auto it = params_.find(id);
    if (it == params_.end())
        return std::nullopt;
    return it->second;
}

Steinberg::Vst::IComponent* PluginSession::component()
{
    return component_.get();
}

Steinberg::Vst::IAudioProcessor* PluginSession::processor()
{
    return processor_.get();
}

Steinberg::Vst::IEditController* PluginSession::controller()
{
    return controller_.get();
}

} // namespace KrateDemo::Probe

#endif // defined(_WIN32)
