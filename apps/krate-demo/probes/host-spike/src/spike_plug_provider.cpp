#if defined(_WIN32)

#include "spike_plug_provider.h"

#include "thread_log.h"

#include "pluginterfaces/base/funknownimpl.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"

#include <nlohmann/json.hpp>

#include <string>
#include <string_view>
#include <utility>

namespace KrateDemo::Probe {

namespace {

// No C++ exception crosses a PLUGIN_API boundary (plan §3.2.9): a log line that cannot be written is dropped.
void logLine(ThreadLog& log, std::string_view event, const nlohmann::json& fields) noexcept
{
    try {
        log.line(event, fields);
    } catch (...) { // NOLINT(bugprone-empty-catch) a probe log failure must not unwind into the plugin
    }
}

} // namespace

LoggingConnectionProxy::LoggingConnectionProxy(Steinberg::Vst::IConnectionPoint* src, ThreadLog& log,
                                               const char* direction)
: Steinberg::Vst::ConnectionProxy(src), log_(log), direction_(direction)
{
}

Steinberg::tresult PLUGIN_API LoggingConnectionProxy::notify(Steinberg::Vst::IMessage* message)
{
    // The same test ConnectionProxy::notify makes (connectionproxy.cpp:76); test() without a fail message only
    // compares thread IDs (threadchecker_win32.cpp:32-41).
    const bool onUiThread = threadChecker && threadChecker->test();
    const bool connected = dstConnection.get() != nullptr;
    const Steinberg::tresult result = Steinberg::Vst::ConnectionProxy::notify(message);
    try {
        const Steinberg::FIDString id = message != nullptr ? message->getMessageID() : nullptr;
        logLine(log_, "message",
                {{"id", id != nullptr ? std::string(id) : std::string("<null>")},
                 {"direction", direction_},
                 {"uiThread", onUiThread},
                 {"discarded", connected && !onUiThread},
                 {"result", result}});
    } catch (...) { // NOLINT(bugprone-empty-catch) the message was already forwarded; only its log line is lost
    }
    return result;
}

SpikePlugProvider::SpikePlugProvider(const PluginFactory& factory, ClassInfo info, bool plugIsGlobal)
: Steinberg::Vst::PlugProvider(factory, std::move(info), plugIsGlobal)
{
}

bool SpikePlugProvider::initializeWithLogging(ThreadLog& log)
{
    const bool initialized = initialize();
    log.line("provider_initialize", {{"ok", initialized}});
    if (!initialized)
        return false;

    // A single-component plugin (the controller is the component) gets no proxies (plugprovider.cpp:160-163, :219).
    if (!componentCP && !controllerCP) {
        log.line("provider_connection", {{"proxies", false}, {"reason", "no ConnectionProxy (single component)"}});
        return true;
    }

    const bool disconnected = disconnectComponents();
    log.line("provider_disconnect", {{"ok", disconnected}});
    if (!disconnected)
        return false;

    auto compICP = Steinberg::U::cast<Steinberg::Vst::IConnectionPoint>(component);
    auto contrICP = Steinberg::U::cast<Steinberg::Vst::IConnectionPoint>(controller);
    if (!compICP || !contrICP) {
        log.line("provider_connection", {{"proxies", false}, {"reason", "no IConnectionPoint"}});
        return false;
    }

    // Created on this (the UI) thread, as connectComponents creates its own (plugprovider.cpp:236-237).
    componentCP = Steinberg::owned(new LoggingConnectionProxy(compICP, log, "component->controller"));
    controllerCP = Steinberg::owned(new LoggingConnectionProxy(contrICP, log, "controller->component"));

    const Steinberg::tresult componentConnect = componentCP->connect(contrICP);
    // As connectComponents: the second connect only after the first succeeded (plugprovider.cpp:239-256).
    if (componentConnect != Steinberg::kResultTrue) {
        log.line("provider_connection", {{"proxies", true}, {"componentConnect", componentConnect}});
        return false;
    }
    const Steinberg::tresult controllerConnect = controllerCP->connect(compICP);
    log.line("provider_connection", {{"proxies", true},
                                     {"componentConnect", componentConnect},
                                     {"controllerConnect", controllerConnect}});
    return controllerConnect == Steinberg::kResultTrue;
}

} // namespace KrateDemo::Probe

#endif // defined(_WIN32)
