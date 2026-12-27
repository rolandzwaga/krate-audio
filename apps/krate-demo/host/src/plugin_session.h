// Krate Demo host: the one loaded plugin instance (plan §3.16, §3.12 "immutable snapshot"; FR-002 to FR-006, DS4,
// DS15). Load order (FR-003, plugprovider.cpp:127-224 setupPlugin, :226-237 connectComponents): pick the class
// (kVstAudioEffectClass, the given ID, or the only one; several and none given -> class_not_found naming them);
// PluginContextFactory::instance().setPluginContext(&hostApp_); PlugProvider(factory, classInfo, true); initialize();
// setComponentHandler; component getState -> controller setComponentState; activateBus on event input 0 and audio
// output 0 (skipped when absent); setBusArrangements; setupProcessing; setActive(true); setProcessing(true). Each call
// is a `setupCalls` row with its tresult and thread. One instance per process (FR-006). Thread: UI, except process().
#pragma once

#include "errors.h"
#include "midi_mapping.h"
#include "parameter_dump.h"
#include "plugin_ui_calls.h"

#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/plugprovider.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Krate::DemoHost {

class HostComponentHandler;
class HostLog;
struct StateBlobs; // state_blob.h

// What the IPC thread validates an upload against (plan §3.12): published by ParameterDump::publish, immutable.
struct DumpSnapshot {
    std::unordered_map<Steinberg::Vst::ParamID, std::int32_t> indexOf; // ParamID -> dump index
    std::vector<std::int32_t> flags;                                   // ParameterInfo::flags per dump index
    bool hasEventBus = false;
    // specs/krate-demo-phase25 plan §3.2: one entry per dump index each, and the plugin's MIDI mapping onto them.
    std::vector<Steinberg::Vst::ParamID> ids;
    std::vector<double> defaults; // defaultNormalizedValue
    std::vector<std::int32_t> stepCounts;
    std::vector<Steinberg::Vst::UnitID> units;
    MidiMapping midi;
};

struct LoadedClass {
    VST3::Hosting::ClassInfo info;
};

class PluginSession {
public:
    explicit PluginSession(HostLog& log, HostComponentHandler& handler);
    ~PluginSession();
    PluginSession(const PluginSession&) = delete;
    PluginSession& operator=(const PluginSession&) = delete;

    // checkModulePath first (FR-002: a refusal logs no Module::create line), then Module::create (module.h:160),
    // getFactory (:170) and loadFromFactory's tail. The result is plugin.load's (plan §3.5).
    Outcome<nlohmann::json> loadFromModule(const std::wstring& checkedPath, const std::optional<std::string>& classId);
    // DS15 seam: the shared tail over any factory (tests: an in-process test-double factory).
    Outcome<nlohmann::json> loadFromFactory(const VST3::Hosting::PluginFactory& factory,
                                            const std::optional<std::string>& classId);
    // Editor closed and the audio thread stopped by the caller first; publishes a null dump snapshot, then
    // setProcessing(false), setActive(false), terminate and release (PlugProvider), the module,
    // setPluginContext(nullptr), each step recorded with its thread; the caller logs the one `unload` line. Nothing
    // loaded: no step.
    void unload();
    // The steps the last unload() ran, as plugin.unload's `steps` ([{step, thread}]); cleared by the next load.
    [[nodiscard]] nlohmann::json unloadSteps() const;
    // DS4: a fresh component and controller of the loaded class (null snapshot first, the new dump published after),
    // `apply` given: its component / controller state applied. The editor is handled by the caller (FR-066).
    Outcome<void> recreate(const StateBlobs* apply);

    [[nodiscard]] bool loaded() const noexcept;
    [[nodiscard]] const LoadedClass* loadedClass() const noexcept; // null when nothing is loaded
    [[nodiscard]] Steinberg::Vst::IComponent* component() const;
    [[nodiscard]] Steinberg::Vst::IAudioProcessor* processor() const;
    PluginUiCalls& ui();       // one object for the session's life (rebound on load / unload / recreate)
    ParameterDump& dump();     // one object for the session's life
    // UI thread: the parameters and the MIDI mapping read again from the plugin, and a new snapshot published.
    void rebuildDump();
    // UI thread: keeps the dump, reads the MIDI mapping again and publishes; no-op while the snapshot is null.
    void rereadMidiMapping();

    // The birth and the death of every controller (specs/krate-demo-phase12 plan §3.1 "Attach", PD1): load, recreate,
    // unload and shutdown all pass here. Set once by HostApp; both run on the UI thread. onInstanceReady: the end of
    // setupInstance, after the dump is published. beforeInstanceRelease: the first statement of releaseInstance, while
    // the controller still lives.
    using InstanceReadyFn = std::function<void(Steinberg::Vst::IEditController* controller)>;
    using InstanceReleaseFn = std::function<void()>;
    void setInstanceHooks(InstanceReadyFn onInstanceReady, InstanceReleaseFn beforeInstanceRelease)
    {
        onInstanceReady_ = std::move(onInstanceReady);
        beforeInstanceRelease_ = std::move(beforeInstanceRelease);
    }

private:
    friend struct HostTestAccess;

    // The shared tail of load and recreate: class pick done, factory_ and loadedClass_ set, the context set. Creates
    // the instance through PlugProvider and runs the FR-003 order, one `calls` row per call; `apply` given, its state
    // is set after the component -> controller transfer, before activation (DS4).
    Outcome<void> setupInstance(const StateBlobs* apply, nlohmann::json& calls);
    // Null snapshot, deactivation, PlugProvider release; the steps it ran. The module and the context stay.
    nlohmann::json releaseInstance();
    // releaseInstance, then the factory, the module and the context: nothing is loaded after it.
    nlohmann::json releaseAll();
    Outcome<nlohmann::json> loadTail(const VST3::Hosting::PluginFactory& factory,
                                     const std::optional<std::string>& classId, const std::string& logPath);
    [[nodiscard]] nlohmann::json loadReply(const VST3::Hosting::ClassInfo& info, const nlohmann::json& calls);

    HostLog& log_;
    HostComponentHandler& handler_;
    VST3::Hosting::Module::Ptr module_;
    std::optional<VST3::Hosting::PluginFactory> factory_;
    Steinberg::IPtr<Steinberg::Vst::PlugProvider> provider_;
    Steinberg::Vst::HostApplication hostApp_;
    std::optional<LoadedClass> loadedClass_;
    Steinberg::IPtr<Steinberg::Vst::IComponent> component_;      // released before provider_
    Steinberg::IPtr<Steinberg::Vst::IAudioProcessor> processor_;
    nlohmann::json unloadSteps_ = nlohmann::json::array();
    PluginUiCalls ui_{nullptr};
    ParameterDump dump_;
    InstanceReadyFn onInstanceReady_;
    InstanceReleaseFn beforeInstanceRelease_;
};

} // namespace Krate::DemoHost
