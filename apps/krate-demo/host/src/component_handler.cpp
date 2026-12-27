// Krate Demo host: the component handler (plan §3.17).
#include "component_handler.h"

#include "host_clock.h"
#include "host_log.h"
#include "plugin_session.h"
#include "process_loop.h"
#include "rpc_server.h"
#include "ui_dispatcher.h"

#include "pluginterfaces/vst/ivstaudioprocessor.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

namespace Krate::DemoHost {

namespace {

using Steinberg::int32;
using Steinberg::tresult;
using Steinberg::Vst::ParamID;
using Steinberg::Vst::ParamValue;

// AudioLogRecord::transition of a live_point the plugin made from inside process() (host_log.h).
constexpr std::uint32_t kOriginPluginFromAudio = 2;

struct RestartFlagName {
    int32 flag;
    const char* name;
};

// The RestartFlags enum in its declaration order (ivsteditcontroller.h:121-202).
constexpr std::array<RestartFlagName, 12> kRestartFlagNames{{
    {.flag = Steinberg::Vst::kReloadComponent, .name = "kReloadComponent"},
    {.flag = Steinberg::Vst::kIoChanged, .name = "kIoChanged"},
    {.flag = Steinberg::Vst::kParamValuesChanged, .name = "kParamValuesChanged"},
    {.flag = Steinberg::Vst::kLatencyChanged, .name = "kLatencyChanged"},
    {.flag = Steinberg::Vst::kParamTitlesChanged, .name = "kParamTitlesChanged"},
    {.flag = Steinberg::Vst::kMidiCCAssignmentChanged, .name = "kMidiCCAssignmentChanged"},
    {.flag = Steinberg::Vst::kNoteExpressionChanged, .name = "kNoteExpressionChanged"},
    {.flag = Steinberg::Vst::kIoTitlesChanged, .name = "kIoTitlesChanged"},
    {.flag = Steinberg::Vst::kPrefetchableSupportChanged, .name = "kPrefetchableSupportChanged"},
    {.flag = Steinberg::Vst::kRoutingInfoChanged, .name = "kRoutingInfoChanged"},
    {.flag = Steinberg::Vst::kKeyswitchChanged, .name = "kKeyswitchChanged"},
    {.flag = Steinberg::Vst::kParamIDMappingChanged, .name = "kParamIDMappingChanged"},
}};

// The bits restartComponent acts on (FR-061); every other set bit is reported in `unhandled`.
constexpr std::uint32_t kHandledRestartBits =
    static_cast<std::uint32_t>(Steinberg::Vst::kParamValuesChanged | Steinberg::Vst::kParamTitlesChanged |
                               Steinberg::Vst::kLatencyChanged | Steinberg::Vst::kMidiCCAssignmentChanged);

} // namespace

HostComponentHandler::HostComponentHandler(HostLog& log, UiDispatcher& dispatcher) : log_(log), dispatcher_(dispatcher)
{
}

void HostComponentHandler::bind(RpcServer& server, ProcessLoop& loop, PluginSession& session) noexcept
{
    server_ = &server;
    loop_ = &loop;
    session_ = &session;
}

nlohmann::json HostComponentHandler::restartFlagNames(Steinberg::int32 flags)
{
    nlohmann::json names = nlohmann::json::array();
    for (const RestartFlagName& entry : kRestartFlagNames)
        if ((flags & entry.flag) != 0)
            names.push_back(entry.name);
    return names;
}

// ------------------------------------------------------------------------------
// beginEdit / performEdit / endEdit
// ------------------------------------------------------------------------------

tresult HostComponentHandler::edit(EditPhase phase, ParamID id, ParamValue value)
{
    const sync::ThreadRole role = sync::thisThreadRole();
    if (role == sync::ThreadRole::Audio) {
        // From inside process(): a POD record and a counter only. No lock, no allocation, no post, no stdout; the edit
        // is not forwarded (plan §3.17). Only performEdit carries a value, so only it leaves a live_point record.
        sync::noteHandlerCallOnAudio();
        if (phase == EditPhase::Perform) {
            AudioLogRecord record{};
            record.tNs = steadyNowNs();
            record.kind = kAudioLogLivePoint;
            record.block = loop_ != nullptr ? loop_->blockCounter() : 0; // the handler knows no block start sample
            record.v = value;
            record.id = id;
            record.transition = kOriginPluginFromAudio;
            (void)log_.pushAudio(record); // a full ring counts the drop (HostLog::droppedRecords)
        }
        return Steinberg::kResultFalse;
    }

    const EditCall call{.phase = phase, .id = id, .value = value, .thread = role, .tNs = steadyNowNs()};
    if (role == sync::ThreadRole::Ui) {
        editOnUi(call);
        return Steinberg::kResultOk;
    }
    // A plugin worker or an unregistered thread: the UI thread stays the live ring's only producer (PD6).
    sync::noteHandlerCallOffUi();
    dispatcher_.post([this, call] { editOnUi(call); });
    return Steinberg::kResultOk;
}

void HostComponentHandler::editOnUi(const EditCall& call)
{
    const char* event = "endEdit";
    const char* phase = "end";
    switch (call.phase) {
    case EditPhase::Begin:
        event = "beginEdit";
        phase = "begin";
        break;
    case EditPhase::Perform:
        event = "performEdit";
        phase = "perform";
        break;
    case EditPhase::End:
        break;
    }
    const bool perform = call.phase == EditPhase::Perform;
    const char* thread = sync::roleName(call.thread);

    nlohmann::json fields{{"id", call.id}};
    if (perform)
        fields["value"] = call.value;
    fields["thread"] = thread;
    fields["tNs"] = std::to_string(call.tNs);
    fields["origin"] = "plugin";
    log_.line(event, std::move(fields));

    if (server_ != nullptr) {
        nlohmann::json params{{"phase", phase}, {"id", call.id}};
        if (perform)
            params["value"] = call.value;
        params["thread"] = thread;
        params["origin"] = "plugin";
        server_->notify("plugin.edit", params);
    }

    if (perform)
        forwardOnUi(call.id, call.value);
}

void HostComponentHandler::forwardOnUi(ParamID id, ParamValue value)
{
    if (loop_ == nullptr || session_ == nullptr)
        return;
    const std::shared_ptr<const DumpSnapshot> dump = session_->dump().snapshot();
    if (dump != nullptr) {
        if (const auto index = dump->indexOf.find(id); index != dump->indexOf.end()) {
            loop_->enqueueLivePoint(index->second, id, value, Origin::Plugin); // while stopped: the start queue (FR-143)
            return;
        }
    }
    // No published dump (an edit during load) or an ID the dump does not list: logged, never forwarded.
    log_.line("edit_not_forwarded",
              {{"id", id}, {"value", value}, {"reason", dump == nullptr ? "no_dump" : "not_in_dump"}});
}

Steinberg::tresult PLUGIN_API HostComponentHandler::beginEdit(Steinberg::Vst::ParamID id)
{
    return edit(EditPhase::Begin, id, 0.0);
}

Steinberg::tresult PLUGIN_API HostComponentHandler::performEdit(Steinberg::Vst::ParamID id,
                                                                Steinberg::Vst::ParamValue valueNormalized)
{
    return edit(EditPhase::Perform, id, valueNormalized);
}

Steinberg::tresult PLUGIN_API HostComponentHandler::endEdit(Steinberg::Vst::ParamID id)
{
    return edit(EditPhase::End, id, 0.0);
}

// ------------------------------------------------------------------------------
// restartComponent
// ------------------------------------------------------------------------------

Steinberg::tresult PLUGIN_API HostComponentHandler::restartComponent(Steinberg::int32 flags)
{
    const sync::ThreadRole role = sync::thisThreadRole();
    if (role == sync::ThreadRole::Audio) {
        sync::noteHandlerCallOnAudio(); // counted only: nothing is marked, logged or notified from the audio thread
        return Steinberg::kResultFalse;
    }
    if (role == sync::ThreadRole::Ui) {
        restartOnUi(flags);
        return Steinberg::kResultOk;
    }
    sync::noteHandlerCallOffUi();
    dispatcher_.post([this, flags] { restartOnUi(flags); });
    return Steinberg::kResultOk;
}

void HostComponentHandler::restartOnUi(Steinberg::int32 flags)
{
    // Handled first, so a plugin.listParameters the notification prompts already re-reads the dump.
    if (session_ != nullptr) {
        if ((flags & (Steinberg::Vst::kParamValuesChanged | Steinberg::Vst::kParamTitlesChanged)) != 0)
            session_->dump().markStale();
        if ((flags & Steinberg::Vst::kLatencyChanged) != 0 && loop_ != nullptr) {
            if (Steinberg::Vst::IAudioProcessor* processor = session_->processor())
                loop_->setLatencySamples(processor->getLatencySamples());
        }
        // FR-004 of specs/krate-demo-phase25: at once, so the next upload is resolved by the new mapping.
        if ((flags & Steinberg::Vst::kMidiCCAssignmentChanged) != 0)
            session_->rereadMidiMapping();
    }

    nlohmann::json unhandled = nlohmann::json::array();
    const auto bits = static_cast<std::uint32_t>(flags);
    for (unsigned shift = 0; shift < 32; ++shift) {
        const std::uint32_t bit = std::uint32_t{1} << shift;
        if ((bits & bit) != 0 && (bit & kHandledRestartBits) == 0)
            unhandled.push_back(static_cast<int32>(bit));
    }
    const nlohmann::json named = restartFlagNames(flags);
    const nlohmann::json fields{{"flags", flags}, {"named", named}};

    log_.line("restart", fields);
    if (server_ != nullptr) {
        // `restart` is a lifecycle line (plan §3.5, host.log row: fields {flags, named}).
        server_->notify("host.log", {{"event", "restart"},
                                     {"thread", sync::roleName(sync::thisThreadRole())},
                                     {"fields", fields}});
        server_->notify("plugin.restart", {{"flags", flags}, {"named", named}, {"unhandled", std::move(unhandled)}});
    }
}

// ------------------------------------------------------------------------------
// IComponentHandler2: logged only. The SDK's editorhost implements IComponentHandler alone and answers its calls
// kNotImplemented (editorhost.cpp:93-126); this host accepts dirty state and group edits (kResultOk) and never opens an
// editor on the plugin's request (editors open only through editor.open), so requestOpenEditor is kNotImplemented.
// ------------------------------------------------------------------------------

void HostComponentHandler::lineOnUi(sync::ThreadRole role, const char* event, nlohmann::json fields)
{
    fields["thread"] = sync::roleName(role);
    fields["tNs"] = std::to_string(steadyNowNs());
    if (role == sync::ThreadRole::Ui) {
        log_.line(event, std::move(fields));
        return;
    }
    sync::noteHandlerCallOffUi();
    dispatcher_.post([this, event, line = std::move(fields)] { log_.line(event, line); });
}

Steinberg::tresult PLUGIN_API HostComponentHandler::setDirty(Steinberg::TBool state)
{
    const sync::ThreadRole role = sync::thisThreadRole();
    if (role == sync::ThreadRole::Audio) {
        sync::noteHandlerCallOnAudio();
        return Steinberg::kResultFalse;
    }
    lineOnUi(role, "setDirty", {{"state", state != 0}});
    return Steinberg::kResultOk;
}

Steinberg::tresult PLUGIN_API HostComponentHandler::requestOpenEditor(Steinberg::FIDString name)
{
    const sync::ThreadRole role = sync::thisThreadRole();
    if (role == sync::ThreadRole::Audio) {
        sync::noteHandlerCallOnAudio();
        return Steinberg::kNotImplemented;
    }
    lineOnUi(role, "requestOpenEditor", {{"name", name != nullptr ? std::string(name) : std::string()}});
    return Steinberg::kNotImplemented;
}

Steinberg::tresult PLUGIN_API HostComponentHandler::startGroupEdit()
{
    const sync::ThreadRole role = sync::thisThreadRole();
    if (role == sync::ThreadRole::Audio) {
        sync::noteHandlerCallOnAudio();
        return Steinberg::kResultFalse;
    }
    lineOnUi(role, "startGroupEdit", nlohmann::json::object());
    return Steinberg::kResultOk;
}

Steinberg::tresult PLUGIN_API HostComponentHandler::finishGroupEdit()
{
    const sync::ThreadRole role = sync::thisThreadRole();
    if (role == sync::ThreadRole::Audio) {
        sync::noteHandlerCallOnAudio();
        return Steinberg::kResultFalse;
    }
    lineOnUi(role, "finishGroupEdit", nlohmann::json::object());
    return Steinberg::kResultOk;
}

// ------------------------------------------------------------------------------
// FUnknown
// ------------------------------------------------------------------------------

Steinberg::tresult PLUGIN_API HostComponentHandler::queryInterface(const Steinberg::TUID iid, void** obj)
{
    if (obj == nullptr)
        return Steinberg::kInvalidArgument;
    QUERY_INTERFACE(iid, obj, Steinberg::FUnknown::iid, Steinberg::Vst::IComponentHandler)
    QUERY_INTERFACE(iid, obj, Steinberg::Vst::IComponentHandler::iid, Steinberg::Vst::IComponentHandler)
    QUERY_INTERFACE(iid, obj, Steinberg::Vst::IComponentHandler2::iid, Steinberg::Vst::IComponentHandler2)
    *obj = nullptr;
    return Steinberg::kNoInterface;
}

// The host owns the handler; a plugin's release never destroys it (as editorhost.cpp's ComponentHandler).
Steinberg::uint32 PLUGIN_API HostComponentHandler::addRef()
{
    return 1;
}

Steinberg::uint32 PLUGIN_API HostComponentHandler::release()
{
    return 1;
}

} // namespace Krate::DemoHost
