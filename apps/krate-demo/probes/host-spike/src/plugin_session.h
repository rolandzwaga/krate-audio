// Krate Demo Phase 1 host spike: load / setup / readback / state / preset / recreate, UI thread only (plan §3.2.6;
// FR-020, FR-030 to FR-043). Never shipped. It knows no plugin: every ID, path and class comes from the caller.
#pragma once

#include "spike_plug_provider.h"

#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/module.h"
#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/vsttypes.h"

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace KrateDemo::Probe {

class ThreadLog;
class LoggingComponentHandler;

// Thrown by load for the exit-code-4 cases of plan §3.2.9 (Module::create failed, no matching audio class). T016
// turns it into ExitCode::ModuleNotFound; every other failure is an RpcError (rpc_server.h).
struct ModuleLoadError { std::string message; };

class PluginSession {
public:
    struct SetupCall { std::string call; Steinberg::tresult result; std::string thread; int64_t ns; };
    // loadNs: steady_clock nanoseconds the load (or recreate) took, from its start to the last FR-020 step.
    struct LoadResult { int64_t loadNs; VST3::Hosting::ClassInfo info; std::string controllerCid;
                        std::optional<std::string> moduleInfoPath; int32_t paramCount; std::vector<SetupCall> setup; };

    PluginSession(ThreadLog& log, LoggingComponentHandler& handler, Steinberg::Vst::HostApplication& hostApp);
    ~PluginSession(); // terminate()
    PluginSession(const PluginSession&) = delete;
    PluginSession& operator=(const PluginSession&) = delete;

    // Module::create (module.h:160), the class pick (editorhost.cpp:153-167), SpikePlugProvider::initializeWithLogging,
    // then FR-020 steps 1 to 5. uid: 32 hex digits (editorhost.cpp:243-248 form), else the first audio class.
    // Throws ModuleLoadError, or RpcError -32010 (already loaded), -32602 (uid not 32 hex digits), -32012
    // ({call, tresult}: a VST call failed).
    LoadResult load(const std::wstring& path, const std::optional<std::string>& uid, double sr, int32_t block);
    // component->getState into a MemoryStream. Throws RpcError -32010 / -32012.
    [[nodiscard]] std::vector<uint8_t> getState();
    // FR-042 route 1. With transferToController, the controller's setComponentState follows, logged as a state
    // transfer (FR-043). Returns the first result that is not kResultOk, else kResultOk. Throws RpcError -32010.
    Steinberg::tresult setState(std::span<const uint8_t> bytes, bool transferToController);
    // A second controller from the factory: initialize(&hostApp), setComponentState, getParamNormalized per ID,
    // terminate(). Never connected, never given a handler. The first overload reads the state with getState();
    // the second uses the given bytes (so a caller can hash exactly the state it read back). Throws RpcError
    // -32010 / -32012.
    [[nodiscard]] std::map<Steinberg::Vst::ParamID, double> freshReadback(std::span<const Steinberg::Vst::ParamID> ids);
    [[nodiscard]] std::map<Steinberg::Vst::ParamID, double> freshReadback(std::span<const Steinberg::Vst::ParamID> ids,
                                                                          std::span<const uint8_t> state);
    struct PresetResult { bool ok; std::vector<std::string> calls; };
    // FileStream::open (vstpresetfile.h:216), then PresetFile::loadPreset (vstpresetfile.h:186) on observing proxies of
    // the component and the controller. calls: the steps taken, each state call loadPreset made (FR-041: component
    // setState, controller setComponentState / setState, with tresult and thread) and every handler call seen during
    // the load. Throws RpcError -32010.
    PresetResult loadPreset(const std::wstring& path);
    // FR-042 route 3: deactivate() if still active, release the instance, then a new instance from the loaded module
    // and FR-020 steps 1 to 5 again. Stopping and restarting the ProcessLoop is the caller's. Throws as load.
    LoadResult recreate();
    // FR-015 step 4 when no ProcessLoop stop made it: setProcessing(false), setActive(false), each only if the
    // session's own last call left it on. Logged.
    void deactivate();
    // The ProcessLoop's stop already called setProcessing(false) and setActive(false) (FR-015 step 4).
    void markDeactivated() noexcept;
    // nullopt for an ID no ParameterInfo of the loaded instance has (edge case "Unknown parameter ID").
    [[nodiscard]] std::optional<Steinberg::Vst::ParameterInfo> paramInfo(Steinberg::Vst::ParamID id);
    // FR-015 step 6: deactivate() if needed, release through PlugProvider (terminate, plugprovider.cpp:276-311),
    // then release the module. Safe to call twice.
    void terminate();

    // The loaded instance's interfaces; nullptr before load and after terminate.
    [[nodiscard]] Steinberg::Vst::IComponent* component();
    [[nodiscard]] Steinberg::Vst::IAudioProcessor* processor();
    [[nodiscard]] Steinberg::Vst::IEditController* controller();

private:
    LoadResult createInstance(int64_t startNs);
    void releaseInstance();
    void requireLoaded() const;
    SetupCall setupCall(const char* call, Steinberg::tresult result);
    void logStateTransfer(const char* where, size_t bytes, Steinberg::tresult result);

    ThreadLog& log_;
    LoggingComponentHandler& handler_;
    Steinberg::Vst::HostApplication& hostApp_;

    VST3::Hosting::Module::Ptr module_;
    VST3::Hosting::ClassInfo classInfo_;
    std::optional<std::string> moduleInfoPath_;
    double sampleRate_ = 0.0;
    int32_t blockSize_ = 0;

    Steinberg::IPtr<SpikePlugProvider> provider_;
    Steinberg::IPtr<Steinberg::Vst::IComponent> component_;
    Steinberg::IPtr<Steinberg::Vst::IAudioProcessor> processor_;
    Steinberg::IPtr<Steinberg::Vst::IEditController> controller_;
    std::optional<VST3::UID> controllerUid_;
    std::map<Steinberg::Vst::ParamID, Steinberg::Vst::ParameterInfo> params_;
    bool active_ = false;
    bool processing_ = false;
};

} // namespace KrateDemo::Probe
