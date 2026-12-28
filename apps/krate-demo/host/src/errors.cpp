// Krate Demo host: error names and codes (plan §3.3).
#include "errors.h"

namespace Krate::DemoHost {

int codeOf(HostErrorName name) noexcept
{
    switch (name) {
    case HostErrorName::ProtocolVersionMismatch: return -32001;
    case HostErrorName::ModulePathRefused: return -32002;
    case HostErrorName::ModuleLoadFailed: return -32003;
    case HostErrorName::ClassNotFound: return -32004;
    case HostErrorName::NoPluginLoaded: return -32005;
    case HostErrorName::PluginAlreadyLoaded: return -32006;
    case HostErrorName::UnknownParameter: return -32007;
    case HostErrorName::ValueOutOfRange: return -32008;
    case HostErrorName::ParameterReadOnly: return -32009;
    case HostErrorName::RampNotAutomatable: return -32010;
    case HostErrorName::UnsupportedEventType: return -32011;
    case HostErrorName::NoEventBus: return -32012;
    case HostErrorName::ScheduleInPast: return -32013;
    case HostErrorName::BlockCapacityExceeded: return -32014;
    case HostErrorName::NotProcessing: return -32015;
    case HostErrorName::ProcessingActive: return -32016;
    case HostErrorName::PresetRefused: return -32017;
    case HostErrorName::EditorUnavailable: return -32018;
    case HostErrorName::Unsupported: return -32019;
    case HostErrorName::InvalidConfiguration: return -32020;
    case HostErrorName::PresentationNotSupported: return -32021;
    case HostErrorName::PresentationTransportFailed: return -32022;
    case HostErrorName::ControllerNotMapped: return -32023;
    case HostErrorName::InvalidParams: return kRpcInvalidParams;
    }
    return kRpcInternalError; // unreachable for a valid enumerator
}

std::string_view nameOf(HostErrorName name) noexcept
{
    switch (name) {
    case HostErrorName::ProtocolVersionMismatch: return "protocol_version_mismatch";
    case HostErrorName::ModulePathRefused: return "module_path_refused";
    case HostErrorName::ModuleLoadFailed: return "module_load_failed";
    case HostErrorName::ClassNotFound: return "class_not_found";
    case HostErrorName::NoPluginLoaded: return "no_plugin_loaded";
    case HostErrorName::PluginAlreadyLoaded: return "plugin_already_loaded";
    case HostErrorName::UnknownParameter: return "unknown_parameter";
    case HostErrorName::ValueOutOfRange: return "value_out_of_range";
    case HostErrorName::ParameterReadOnly: return "parameter_read_only";
    case HostErrorName::RampNotAutomatable: return "ramp_not_automatable";
    case HostErrorName::UnsupportedEventType: return "unsupported_event_type";
    case HostErrorName::NoEventBus: return "no_event_bus";
    case HostErrorName::ScheduleInPast: return "schedule_in_past";
    case HostErrorName::BlockCapacityExceeded: return "block_capacity_exceeded";
    case HostErrorName::NotProcessing: return "not_processing";
    case HostErrorName::ProcessingActive: return "processing_active";
    case HostErrorName::PresetRefused: return "preset_refused";
    case HostErrorName::EditorUnavailable: return "editor_unavailable";
    case HostErrorName::Unsupported: return "unsupported";
    case HostErrorName::InvalidConfiguration: return "invalid_configuration";
    case HostErrorName::PresentationNotSupported: return "presentation_not_supported";
    case HostErrorName::PresentationTransportFailed: return "presentation_transport_failed";
    case HostErrorName::ControllerNotMapped: return "controller_not_mapped";
    case HostErrorName::InvalidParams: return "invalid_params";
    }
    return {}; // unreachable for a valid enumerator
}

RpcError toRpcError(const HostError& error)
{
    // A reserved code's data is {path} closed (plan §4, common.schema.json error_reserved).
    if (error.name == HostErrorName::InvalidParams)
        return RpcError{.code = kRpcInvalidParams, .message = error.message,
                        .data = nlohmann::json{{"path", error.path}}};

    nlohmann::json data = error.data.is_object() ? error.data : nlohmann::json::object();
    data["name"] = std::string(nameOf(error.name));
    data["path"] = error.path;
    return RpcError{.code = codeOf(error.name), .message = error.message, .data = std::move(data)};
}

} // namespace Krate::DemoHost
