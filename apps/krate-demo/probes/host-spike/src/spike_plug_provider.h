// Krate Demo Phase 1 host spike: PlugProvider whose component / controller connection is logged (PD3). Never shipped.
#pragma once

#include "public.sdk/source/vst/hosting/connectionproxy.h"
#include "public.sdk/source/vst/hosting/plugprovider.h"
#include "pluginterfaces/vst/ivstmessage.h"

namespace KrateDemo::Probe {

class ThreadLog;

// Logs every message that crosses the component / controller connection, then forwards it
// (connectionproxy.h:37 notify). The forward goes through ConnectionProxy::notify, so its discard of a message sent
// off the UI thread (connectionproxy.cpp:71-77) is unchanged; the log line says whether it happened.
class LoggingConnectionProxy : public Steinberg::Vst::ConnectionProxy {
public:
    // direction: a string literal naming the sender and the receiver, e.g. "component->controller".
    LoggingConnectionProxy(Steinberg::Vst::IConnectionPoint* src, ThreadLog& log, const char* direction);

    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;

private:
    ThreadLog& log_;
    const char* direction_;
};

class SpikePlugProvider : public Steinberg::Vst::PlugProvider {
public:
    SpikePlugProvider(const PluginFactory& factory, ClassInfo info, bool plugIsGlobal = true); // plugprovider.h:44

    // PD3: initialize() (plugprovider.h:47), then disconnectComponents() (:72), then two LoggingConnectionProxy
    // objects in place of componentCP / controllerCP (:83-84), connected as connectComponents does
    // (plugprovider.cpp:226-258). UI thread: the proxies' thread checkers bind to the calling thread
    // (connectionproxy.h:45). false = initialize or a connect failed (logged).
    bool initializeWithLogging(ThreadLog& log);
};

} // namespace KrateDemo::Probe
