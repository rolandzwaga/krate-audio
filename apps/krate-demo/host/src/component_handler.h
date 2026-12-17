// Krate Demo host: the component handler (plan §3.17; FR-060, FR-061, PD6, SC-020). beginEdit / performEdit / endEdit
// log {id, value, thread, tNs, origin: "plugin"} and notify plugin.edit; performEdit enqueues a live point
// (ProcessLoop::enqueueLivePoint, origin plugin). restartComponent names the RestartFlags bits it sees, handles
// kParamValuesChanged / kParamTitlesChanged (dump stale) and kLatencyChanged (latency re-read on the UI thread into
// stats), and reports every other set bit in `unhandled`. Every method first reads sync::thisThreadRole():
//   Ui     as above;
//   Audio  only a POD live_point record (origin 2) to the audio log and sync::noteHandlerCallOnAudio(); no lock,
//          no stdout, no post, the edit is not forwarded;
//   other  sync::noteHandlerCallOffUi(), and the log line, notification and live-point enqueue are posted to the UI
//          thread with the values captured (the UI thread stays the live ring's only producer).
#pragma once

#include "host_sync.h"

#include "pluginterfaces/vst/ivsteditcontroller.h"

#include <nlohmann/json.hpp>

#include <cstdint>

namespace Krate::DemoHost {

class HostLog;
class PluginSession;
class ProcessLoop;
class RpcServer;
class UiDispatcher;

class HostComponentHandler final : public Steinberg::Vst::IComponentHandler, public Steinberg::Vst::IComponentHandler2 {
public:
    HostComponentHandler(HostLog& log, UiDispatcher& dispatcher);
    HostComponentHandler(const HostComponentHandler&) = delete;
    HostComponentHandler& operator=(const HostComponentHandler&) = delete;

    // Once, by HostApp::start, after the three exist (they need the handler first).
    void bind(RpcServer& server, ProcessLoop& loop, PluginSession& session) noexcept;

    // The RestartFlags names of `flags`'s set bits, in the enum's order (SC-020: ["kParamValuesChanged", ...]).
    [[nodiscard]] static nlohmann::json restartFlagNames(Steinberg::int32 flags);

    // IComponentHandler
    Steinberg::tresult PLUGIN_API beginEdit(Steinberg::Vst::ParamID id) override;
    Steinberg::tresult PLUGIN_API performEdit(Steinberg::Vst::ParamID id,
                                              Steinberg::Vst::ParamValue valueNormalized) override;
    Steinberg::tresult PLUGIN_API endEdit(Steinberg::Vst::ParamID id) override;
    Steinberg::tresult PLUGIN_API restartComponent(Steinberg::int32 flags) override;

    // IComponentHandler2 (logged; kResultOk / kNotImplemented as the SDK's editorhost answers)
    Steinberg::tresult PLUGIN_API setDirty(Steinberg::TBool state) override;
    Steinberg::tresult PLUGIN_API requestOpenEditor(Steinberg::FIDString name) override;
    Steinberg::tresult PLUGIN_API startGroupEdit() override;
    Steinberg::tresult PLUGIN_API finishGroupEdit() override;

    // FUnknown: the host owns the handler; addRef / release return fixed values.
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID iid, void** obj) override;
    Steinberg::uint32 PLUGIN_API addRef() override;
    Steinberg::uint32 PLUGIN_API release() override;

private:
    friend struct HostTestAccess;

    enum class EditPhase : std::uint8_t { Begin, Perform, End };
    // One begin / perform / end call, captured on the calling thread (posted to the UI thread when that is not UI).
    struct EditCall {
        EditPhase phase;
        Steinberg::Vst::ParamID id;
        Steinberg::Vst::ParamValue value; // perform only
        sync::ThreadRole thread;          // the calling thread
        std::int64_t tNs;                 // steadyNowNs() at the call
    };

    Steinberg::tresult edit(EditPhase phase, Steinberg::Vst::ParamID id, Steinberg::Vst::ParamValue value);
    void editOnUi(const EditCall& call);                                    // log, notify, forward (perform)
    void forwardOnUi(Steinberg::Vst::ParamID id, Steinberg::Vst::ParamValue value); // the live point, origin plugin
    void restartOnUi(Steinberg::int32 flags);                               // dump stale, latency, log, notify
    // The IComponentHandler2 log line: written here on the UI thread, posted from any other (never the audio thread).
    void lineOnUi(sync::ThreadRole role, const char* event, nlohmann::json fields);

    HostLog& log_;
    UiDispatcher& dispatcher_;
    RpcServer* server_ = nullptr;
    ProcessLoop* loop_ = nullptr;
    PluginSession* session_ = nullptr;
};

} // namespace Krate::DemoHost
