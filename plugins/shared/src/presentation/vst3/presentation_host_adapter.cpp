// Presentation API VST3 transport, host side (plan §3.2 "presentation/vst3/presentation_host_adapter.h", 3.7
// "Host adapter"; FR-026). The adapter queries IPresentationTransport on the controller once; every typed call encodes
// its request with the wire codec, invokes the transport into a PresentationResponseStream and decodes the document.
// No plugin-specific name, element id or schema: the operation names come from the contract's wire-name table.

#include "presentation/vst3/presentation_host_adapter.h"

#include "presentation/presentation_wire_codec.h"
#include "presentation/vst3/presentation_response_stream.h"

#include <atomic>
#include <cstddef>
#include <limits>
#include <new>
#include <utility>

namespace Krate::Plugins::Presentation {

using namespace Steinberg;

namespace {

using Adapter = PresentationHostAdapter;

// The host-implemented event receiver: forwards each event document to the callback, on the thread the plugin calls
// it on (its UI thread, FR-023). The callback is fixed at construction, so delivery reads nothing another thread
// writes. Plain reference counting, implemented by hand.
class PresentationHostEventReceiver final : public IPresentationEventReceiver {
public:
    explicit PresentationHostEventReceiver(std::function<void(std::string_view)> callback) noexcept
        : callback_(std::move(callback)) {}
    PresentationHostEventReceiver(const PresentationHostEventReceiver&) = delete;
    PresentationHostEventReceiver& operator=(const PresentationHostEventReceiver&) = delete;

    tresult PLUGIN_API queryInterface(const TUID iid, void** obj) override {
        if (obj == nullptr)
            return kInvalidArgument;
        if (FUnknownPrivate::iidEqual(iid, FUnknown::iid) ||
            FUnknownPrivate::iidEqual(iid, IPresentationEventReceiver::iid)) {
            addRef();
            *obj = static_cast<IPresentationEventReceiver*>(this);
            return kResultOk;
        }
        *obj = nullptr;
        return kNoInterface;
    }

    uint32 PLUGIN_API addRef() override { return refCount_.fetch_add(1, std::memory_order_relaxed) + 1; }

    uint32 PLUGIN_API release() override {
        const uint32 remaining = refCount_.fetch_sub(1, std::memory_order_acq_rel) - 1;
        if (remaining == 0)
            delete this;
        return remaining;
    }

    void PLUGIN_API onPresentationEventDocument(const char8* json, int32 bytes) override {
        if (bytes < 0 || (json == nullptr && bytes > 0))
            return;
        const std::string_view document =
            bytes == 0 ? std::string_view{} : std::string_view(json, static_cast<std::size_t>(bytes));
        // A throwing callback drops that document: no exception crosses the module boundary into the plugin (plan 3.7).
        try {
            callback_(document);
        } catch (...) {   // NOLINT(bugprone-empty-catch): nothing to do but drop the document (comment above)
        }
    }

private:
    ~PresentationHostEventReceiver() = default;   // destroyed by release() only

    std::atomic<uint32> refCount_{1};
    std::function<void(std::string_view)> callback_;
};

template <typename R>
Adapter::HostResult<R> failed(Adapter::HostCallError error, tresult transportResult) noexcept {
    Adapter::HostResult<R> result;
    result.failure = error;
    result.transportResult = transportResult;
    return result;
}

// One transport call: the response document the plugin wrote, or why there is none.
Adapter::HostResult<std::string> invokeDocument(IPresentationTransport* transport, std::string_view operationName,
                                                std::string_view requestJson) noexcept {
    if (transport == nullptr)
        return failed<std::string>(Adapter::HostCallError::NotSupported, kNoInterface);
    // The transport carries an int32 length; a longer request cannot be passed (the plugin refuses far less, P3-01).
    if (requestJson.size() > static_cast<std::size_t>(std::numeric_limits<int32>::max()))
        return failed<std::string>(Adapter::HostCallError::TransportFailed, kInvalidArgument);
    try {
        const std::string name(operationName);   // the transport takes a NUL-terminated name
        const IPtr<PresentationResponseStream> stream = owned(new PresentationResponseStream());
        const tresult invoked = transport->invokePresentationOperation(
            name.c_str(), requestJson.data(), static_cast<int32>(requestJson.size()), stream.get());
        if (invoked != kResultOk)
            return failed<std::string>(Adapter::HostCallError::TransportFailed, invoked);
        Adapter::HostResult<std::string> result;
        result.response = stream->bytes();
        return result;
    } catch (const std::bad_alloc&) {
        return failed<std::string>(Adapter::HostCallError::TransportFailed, kOutOfMemory);
    }
}

// A typed call: encode, invoke, decode. A document that does not decode (including another major, which the decoder
// rejects) is MalformedResponse.
template <typename R, typename Encode>
Adapter::HostResult<R> typedCall(IPresentationTransport* transport, PresentationOperation operation, Encode encode,
                                 Wire::Decoded<R> (*decode)(std::string_view) noexcept) noexcept {
    if (transport == nullptr)
        return failed<R>(Adapter::HostCallError::NotSupported, kNoInterface);
    std::string request;
    try {
        request = encode();
    } catch (const std::bad_alloc&) {
        return failed<R>(Adapter::HostCallError::TransportFailed, kOutOfMemory);
    }
    const Adapter::HostResult<std::string> raw = invokeDocument(transport, toWireName(operation), request);
    if (!raw.response.has_value())
        return failed<R>(raw.failure.value_or(Adapter::HostCallError::TransportFailed), raw.transportResult);
    Wire::Decoded<R> decoded = decode(*raw.response);
    if (!decoded.value.has_value())
        return failed<R>(Adapter::HostCallError::MalformedResponse, raw.transportResult);
    Adapter::HostResult<R> result;
    result.response = std::move(decoded.value);
    result.transportResult = raw.transportResult;
    return result;
}

} // namespace

PresentationHostAdapter::PresentationHostAdapter(Vst::IEditController* controller) noexcept {
    if (controller == nullptr)
        return;
    void* queried = nullptr;
    if (controller->queryInterface(IPresentationTransport::iid, &queried) == kResultOk && queried != nullptr)
        transport_ = owned(static_cast<IPresentationTransport*>(queried));   // adopts the reference the query added
}

PresentationHostAdapter::~PresentationHostAdapter() {
    // Off the plugin's UI thread the clear is refused and the plugin keeps its reference; ours is released either way.
    if (receiver_.get() != nullptr && transport_.get() != nullptr)
        static_cast<void>(transport_->setPresentationEventReceiver(nullptr));
}

bool PresentationHostAdapter::supported() const noexcept {
    return transport_.get() != nullptr;
}

PresentationHostAdapter::HostResult<NegotiateResponse>
PresentationHostAdapter::negotiatePresentationVersion(const VersionRange& offered) noexcept {
    return typedCall(
        transport_.get(), PresentationOperation::NegotiatePresentationVersion,
        [&offered] { return Wire::encodePresentationRequest(offered); }, &Wire::decodeNegotiateResponse);
}

PresentationHostAdapter::HostResult<CapabilitiesResponse>
PresentationHostAdapter::getPresentationCapabilities() noexcept {
    return typedCall(
        transport_.get(), PresentationOperation::GetPresentationCapabilities,
        [] { return Wire::encodeEmptyRequest(); }, &Wire::decodeCapabilitiesResponse);
}

PresentationHostAdapter::HostResult<LifecycleResponse> PresentationHostAdapter::getLifecycleStatus() noexcept {
    return typedCall(
        transport_.get(), PresentationOperation::GetLifecycleStatus, [] { return Wire::encodeEmptyRequest(); },
        &Wire::decodeLifecycleResponse);
}

PresentationHostAdapter::HostResult<SchemaResponse> PresentationHostAdapter::getPresentationSchema() noexcept {
    return typedCall(
        transport_.get(), PresentationOperation::GetPresentationSchema, [] { return Wire::encodeEmptyRequest(); },
        &Wire::decodeSchemaResponse);
}

PresentationHostAdapter::HostResult<StateResponse>
PresentationHostAdapter::getPresentationState(const StateQuery& query) noexcept {
    return typedCall(
        transport_.get(), PresentationOperation::GetPresentationState,
        [&query] { return Wire::encodePresentationRequest(query); }, &Wire::decodeStateResponse);
}

PresentationHostAdapter::HostResult<ActionResponse>
PresentationHostAdapter::performPresentationAction(const ActionRequest& request) noexcept {
    return typedCall(
        transport_.get(), PresentationOperation::PerformPresentationAction,
        [&request] { return Wire::encodePresentationRequest(request); }, &Wire::decodeActionResponse);
}

PresentationHostAdapter::HostResult<StateChangeResponse>
PresentationHostAdapter::setPresentationState(const StateChangeRequest& request) noexcept {
    return typedCall(
        transport_.get(), PresentationOperation::SetPresentationState,
        [&request] { return Wire::encodePresentationRequest(request); }, &Wire::decodeStateChangeResponse);
}

PresentationHostAdapter::HostResult<OperationStatusResponse>
PresentationHostAdapter::getOperationStatus(OperationId operationId) noexcept {
    return typedCall(
        transport_.get(), PresentationOperation::GetOperationStatus,
        [operationId] { return Wire::encodeOperationIdRequest(operationId); }, &Wire::decodeOperationStatusResponse);
}

PresentationHostAdapter::HostResult<CancelResponse>
PresentationHostAdapter::cancelOperation(OperationId operationId) noexcept {
    return typedCall(
        transport_.get(), PresentationOperation::CancelOperation,
        [operationId] { return Wire::encodeOperationIdRequest(operationId); }, &Wire::decodeCancelResponse);
}

PresentationHostAdapter::HostResult<ActionResponse>
PresentationHostAdapter::clearAllHighlights(const OperationOptions& options) noexcept {
    return typedCall(
        transport_.get(), PresentationOperation::ClearAllHighlights,
        [&options] { return Wire::encodePresentationRequest(options); }, &Wire::decodeActionResponse);
}

PresentationHostAdapter::HostResult<ActionResponse>
PresentationHostAdapter::resetPresentationState(const OperationOptions& options) noexcept {
    return typedCall(
        transport_.get(), PresentationOperation::ResetPresentationState,
        [&options] { return Wire::encodePresentationRequest(options); }, &Wire::decodeActionResponse);
}

PresentationHostAdapter::HostResult<std::string>
PresentationHostAdapter::invokeRaw(std::string_view operationName, std::string_view requestJson) noexcept {
    return invokeDocument(transport_.get(), operationName, requestJson);
}

tresult PresentationHostAdapter::setEventCallback(std::function<void(std::string_view)> callback) noexcept {
    if (transport_.get() == nullptr)
        return kNoInterface;
    if (!callback) {
        const tresult cleared = transport_->setPresentationEventReceiver(nullptr);
        if (cleared == kResultOk)
            receiver_.reset();
        return cleared;
    }
    IPtr<PresentationHostEventReceiver> receiver;
    try {
        receiver = owned(new PresentationHostEventReceiver(std::move(callback)));
    } catch (const std::bad_alloc&) {
        return kOutOfMemory;
    }
    const tresult registered = transport_->setPresentationEventReceiver(receiver.get());
    if (registered == kResultOk)
        receiver_ = receiver;   // the previous receiver, if any, was released by the plugin when replaced
    return registered;
}

} // namespace Krate::Plugins::Presentation
