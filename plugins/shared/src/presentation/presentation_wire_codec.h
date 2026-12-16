#pragma once
// Presentation API wire codec: the typed contract structures to and from their JSON documents
// (specs/krate-demo-phase3 plan §3.2 "presentation/presentation_wire_codec.h"; FR-021, FR-024, FR-025, SC-011).
// Standard library only here; the JSON library is used only in the .cpp. Part of krate_presentation_vst3, which
// exists only in a Windows presentation build (FR-111).

#include "presentation/presentation_contract.h"

#include <optional>
#include <string>
#include <string_view>
#include <variant>

namespace Krate::Plugins::Presentation::Wire {

// Result of a decode: the value, or the step-1 error (code invalid_action_arguments, a static field name).
template <typename T>
struct Decoded {
    std::optional<T> value;
    std::optional<PresentationError> error;
};

// Requests: host encodes, plugin decodes.
[[nodiscard]] std::string encodePresentationRequest(const VersionRange& offered);         // negotiate
[[nodiscard]] std::string encodePresentationRequest(const StateQuery& query);             // get_presentation_state
[[nodiscard]] std::string encodePresentationRequest(const ActionRequest& request);        // perform
[[nodiscard]] std::string encodePresentationRequest(const StateChangeRequest& request);   // set_presentation_state
[[nodiscard]] std::string encodePresentationRequest(const OperationOptions& options);     // clear_all / reset
[[nodiscard]] std::string encodeOperationIdRequest(OperationId operationId);              // get_operation_status/cancel
[[nodiscard]] std::string encodeEmptyRequest();                           // capabilities, lifecycle, schema
[[nodiscard]] Decoded<VersionRange> decodeNegotiateRequest(std::string_view json) noexcept;
[[nodiscard]] Decoded<StateQuery> decodeStateQueryRequest(std::string_view json) noexcept;
[[nodiscard]] Decoded<ActionRequest> decodeActionRequest(std::string_view json) noexcept;
[[nodiscard]] Decoded<StateChangeRequest> decodeStateChangeRequest(std::string_view json) noexcept;
[[nodiscard]] Decoded<OperationOptions> decodeOperationOptionsRequest(std::string_view json) noexcept;
[[nodiscard]] Decoded<OperationId> decodeOperationIdRequest(std::string_view json) noexcept;
[[nodiscard]] Decoded<std::monostate> decodeEmptyRequest(std::string_view json) noexcept;

// Responses and events: plugin encodes, host decodes. A response whose apiVersion.major is not kApiVersion.major
// fails to decode (Contracts table: "codec decode rejects another major"). Event documents carry no apiVersion
// (event.schema.json requires only type and sequence, additionalProperties false); the event path's version is the
// IPresentationEventReceiver IID (kPresentationEventReceiverUuid).
[[nodiscard]] std::string encodePresentationResponse(const NegotiateResponse& response);
[[nodiscard]] std::string encodePresentationResponse(const CapabilitiesResponse& response);
[[nodiscard]] std::string encodePresentationResponse(const LifecycleResponse& response);
[[nodiscard]] std::string encodePresentationResponse(const SchemaResponse& response);
[[nodiscard]] std::string encodePresentationResponse(const StateResponse& response);
[[nodiscard]] std::string encodePresentationResponse(const OperationStatusResponse& response);
[[nodiscard]] std::string encodePresentationResponse(const CancelResponse& response);
[[nodiscard]] std::string encodePresentationResponse(const ActionResponse& response);
[[nodiscard]] std::string encodePresentationResponse(const StateChangeResponse& response);
[[nodiscard]] std::string encodePresentationEvent(const PresentationEvent& event);
// The errorResponseV1 document; its apiVersion.major is kApiVersion.major.
[[nodiscard]] std::string encodePresentationError(const PresentationError& error);
[[nodiscard]] Decoded<NegotiateResponse> decodeNegotiateResponse(std::string_view json) noexcept;
[[nodiscard]] Decoded<CapabilitiesResponse> decodeCapabilitiesResponse(std::string_view json) noexcept;
[[nodiscard]] Decoded<LifecycleResponse> decodeLifecycleResponse(std::string_view json) noexcept;
[[nodiscard]] Decoded<SchemaResponse> decodeSchemaResponse(std::string_view json) noexcept;
[[nodiscard]] Decoded<StateResponse> decodeStateResponse(std::string_view json) noexcept;
[[nodiscard]] Decoded<OperationStatusResponse> decodeOperationStatusResponse(std::string_view json) noexcept;
[[nodiscard]] Decoded<CancelResponse> decodeCancelResponse(std::string_view json) noexcept;
[[nodiscard]] Decoded<ActionResponse> decodeActionResponse(std::string_view json) noexcept;
[[nodiscard]] Decoded<StateChangeResponse> decodeStateChangeResponse(std::string_view json) noexcept;
[[nodiscard]] Decoded<PresentationEvent> decodePresentationEvent(std::string_view json) noexcept;

} // namespace Krate::Plugins::Presentation::Wire
