// Krate Demo host: the bridge to the plugin's Presentation API (specs/krate-demo-phase12 plan §3.1; FR-001 to FR-008).
// It owns the PresentationHostAdapter of the loaded instance: negotiation, the schema cache, the tracked operations and
// the event queue. Only this file and presentation_bridge.cpp name that adapter (host-source-rules.test.mjs). It passes
// raw contract documents and never re-encodes an answer (PD2). Nothing keyed by an operation identifier outlives its
// plugin instance, because identifiers start at 1 again in every controller (plan §3.1 "Detach").
#pragma once

#include "errors.h"

#include "presentation/presentation_contract.h"

#include "pluginterfaces/vst/ivsteditcontroller.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace Krate::DemoHost {

class HostLog;
class UiDispatcher;

namespace Pres = Krate::Plugins::Presentation;

// UI thread only. One object for the host's life, attached to one controller at a time.
class PresentationBridge {
public:
    enum class Support : std::uint8_t { Detached, Supported, NoInterface, UnsupportedApiVersion };
    struct Tracked {                // FR-005
        Pres::OperationId id = 0;
        std::string operation;      // the contract's operation name
        std::string status;         // the last status seen
        std::string elementId;      // empty: none
        std::string action;         // empty: none
        bool ended = false;
    };
    using Notify = std::function<void(std::string_view method, const nlohmann::json& params)>;
    using EndSink = std::function<void(Pres::OperationId)>; // called by flush(), after the events were sent
    using DetachSink = std::function<void()>;               // called by detach()

    PresentationBridge(HostLog& log, UiDispatcher& dispatcher);
    ~PresentationBridge();
    PresentationBridge(const PresentationBridge&) = delete;
    PresentationBridge& operator=(const PresentationBridge&) = delete;

    void setSinks(Notify notify, EndSink onEnd, DetachSink onDetach); // once, by HostMethods::bind

    void attach(Steinberg::Vst::IEditController* controller); // FR-001, FR-002: adapter, supported(), negotiate(1)
    void detach();                                            // before the controller is released
    [[nodiscard]] Support support() const noexcept;

    // One contract operation: the request document in, the response document out, unchanged (DS3).
    Outcome<nlohmann::json> invoke(std::string_view operation, const nlohmann::json& request);
    Outcome<nlohmann::json> schema();                             // FR-003: from the cache when it is valid
    Outcome<nlohmann::json> reset(const nlohmann::json& request); // FR-006: cancels what is unfinished, then resets
    Outcome<nlohmann::json> operationStatus(Pres::OperationId id);

    void editorRemoved(); // FR-005: reads each unfinished record after a close
    void flush();         // FR-008: sends queued events, then reports ends
    [[nodiscard]] const Tracked* find(Pres::OperationId id) const noexcept;

private:
    struct Impl; // presentation_bridge.cpp
    std::unique_ptr<Impl> impl_;
};

} // namespace Krate::DemoHost
