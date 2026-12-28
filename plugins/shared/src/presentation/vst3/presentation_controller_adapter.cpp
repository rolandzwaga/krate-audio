// Presentation API VST3 transport, plugin side (specs/krate-demo-phase3 plan §3.2
// "presentation/vst3/presentation_controller_adapter.h", §3.7, PD5; FR-020 to FR-023, FR-085, FR-089, FR-091, FR-104).
// Per request, in this order: the name by exact comparison with the eleven wire names; the argument checks; the
// ISizeableStream query on the response; the byte bound; the decode (step 1); the re-entry rule (FR-089); the provider
// method; the encode; one setStreamSize; one write of the whole document. Every kInvalidArgument result leaves the stream
// untouched and calls no provider method. Every function name here is distinctive (PD5): an unresolved call on the
// audio path reaches every function of its name (tools/lint-audio-thread-allocations.js).

#include "presentation/vst3/presentation_controller_adapter.h"

#include "presentation/presentation_wire_codec.h"

#include <cstddef>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace Krate::Plugins::Presentation {

using namespace Steinberg;

namespace {

// A contract error document's error: static text only.
PresentationError presentationAdapterError(ErrorCode code, std::string_view message,
                                           std::optional<std::string_view> reason) {
    PresentationError error;
    error.code = code;
    error.message = std::string(message);
    if (reason) {
        error.reason = std::string(*reason);
    }
    return error;
}

// The document of one decoded request: the step-1 error, the FR-089 rejection, or the provider's answer encoded.
// reentrant is true only for a mutating operation called on the UI thread while an event is being delivered.
template <typename Request, typename Answer>
std::string presentationAdapterAnswer(const Wire::Decoded<Request>& decoded, bool reentrant, Answer answer) {
    if (!decoded.value) {
        return Wire::encodePresentationError(
            decoded.error ? *decoded.error
                          : presentationAdapterError(ErrorCode::InvalidActionArguments, "document: decode_failed", {}));
    }
    if (reentrant) {
        return Wire::encodePresentationError(presentationAdapterError(
            ErrorCode::ActionExecutionFailed, "a mutating operation was called from inside the event receiver",
            "reentrant_call"));
    }
    return answer(*decoded.value);
}

// Decode, the re-entry rule for the five mutating operations (presentation-api.md "Operations"), the provider
// method, the encode. Throws only std::bad_alloc (or another exception of the encode); the caller catches it.
std::string presentationAdapterDocument(IPresentationProvider& provider, PresentationOperation operation,
                                        std::string_view request, bool delivering) {
    using Op = PresentationOperation;
    switch (operation) {
    case Op::NegotiatePresentationVersion:
        return presentationAdapterAnswer(Wire::decodeNegotiateRequest(request), false, [&](const VersionRange& offered) {
            return Wire::encodePresentationResponse(provider.negotiatePresentationVersion(offered));
        });
    case Op::GetPresentationCapabilities:
        return presentationAdapterAnswer(Wire::decodeEmptyRequest(request), false, [&](const std::monostate&) {
            return Wire::encodePresentationResponse(provider.getPresentationCapabilities());
        });
    case Op::GetLifecycleStatus:
        return presentationAdapterAnswer(Wire::decodeEmptyRequest(request), false, [&](const std::monostate&) {
            return Wire::encodePresentationResponse(provider.getLifecycleStatus());
        });
    case Op::GetPresentationSchema:
        return presentationAdapterAnswer(Wire::decodeEmptyRequest(request), false, [&](const std::monostate&) {
            return Wire::encodePresentationResponse(provider.getPresentationSchema());
        });
    case Op::GetPresentationState:
        return presentationAdapterAnswer(Wire::decodeStateQueryRequest(request), false, [&](const StateQuery& query) {
            return Wire::encodePresentationResponse(provider.getPresentationState(query));
        });
    case Op::GetOperationStatus:
        return presentationAdapterAnswer(Wire::decodeOperationIdRequest(request), false, [&](OperationId operationId) {
            return Wire::encodePresentationResponse(provider.getOperationStatus(operationId));
        });
    case Op::PerformPresentationAction:
        return presentationAdapterAnswer(Wire::decodeActionRequest(request), delivering,
                                         [&](const ActionRequest& action) {
                                             return Wire::encodePresentationResponse(
                                                 provider.performPresentationAction(action));
                                         });
    case Op::SetPresentationState:
        return presentationAdapterAnswer(Wire::decodeStateChangeRequest(request), delivering,
                                         [&](const StateChangeRequest& change) {
                                             return Wire::encodePresentationResponse(
                                                 provider.setPresentationState(change));
                                         });
    case Op::CancelOperation:
        return presentationAdapterAnswer(Wire::decodeOperationIdRequest(request), delivering,
                                         [&](OperationId operationId) {
                                             return Wire::encodePresentationResponse(
                                                 provider.cancelOperation(operationId));
                                         });
    case Op::ClearAllHighlights:
        return presentationAdapterAnswer(Wire::decodeOperationOptionsRequest(request), delivering,
                                         [&](const OperationOptions& options) {
                                             return Wire::encodePresentationResponse(
                                                 provider.clearAllHighlights(options));
                                         });
    case Op::ResetPresentationState:
        return presentationAdapterAnswer(Wire::decodeOperationOptionsRequest(request), delivering,
                                         [&](const OperationOptions& options) {
                                             return Wire::encodePresentationResponse(
                                                 provider.resetPresentationState(options));
                                         });
    }
    // Not reached: the name check admits only the eleven enumerators.
    return Wire::encodePresentationError(
        presentationAdapterError(ErrorCode::InvalidActionArguments, "operation: unknown", {}));
}

} // namespace

PresentationControllerAdapter::PresentationControllerAdapter(IPresentationProvider& provider) noexcept
    : provider_(provider) {}

PresentationControllerAdapter::~PresentationControllerAdapter() {
    receiver_.reset();   // the one reference, released
}

tresult PresentationControllerAdapter::invokePresentationOperation(const char8* name, const char8* request,
                                                                   int32 bytes, IBStream* response) noexcept {
    // 1. The name: exact comparison with the closed set of eleven (FR-104).
    if (name == nullptr) {
        return kInvalidArgument;
    }
    const std::optional<PresentationOperation> operation = parseWireName<PresentationOperation>(std::string_view(name));
    if (!operation) {
        return kInvalidArgument;
    }

    // 2. The arguments.
    if (bytes < 0 || (request == nullptr && bytes > 0) || response == nullptr) {
        return kInvalidArgument;
    }

    // 3. The response stream must be pre-sizeable (PD5, FR-085), checked before the provider runs.
    const FUnknownPtr<ISizeableStream> sizeable(response);
    if (!sizeable) {
        return kInvalidArgument;
    }

    // 4. to 7. The bound, the decode, the re-entry rule, the provider method and the encode.
    const auto requestBytes = static_cast<std::size_t>(bytes);
    // delivering_ is read on the UI thread only (FR-089): the thread test comes first.
    const bool delivering = std::this_thread::get_id() == uiThread_ && delivering_;
    std::string document;
    try {
        if (requestBytes > PresentationLimits::kMaxRequestBytes) {
            document = Wire::encodePresentationError(
                presentationAdapterError(ErrorCode::InvalidActionArguments, "request: too_long", {}));
        } else {
            const std::string_view text =
                request == nullptr ? std::string_view{} : std::string_view(request, requestBytes);
            document = presentationAdapterDocument(provider_, *operation, text, delivering);
        }
    } catch (...) {   // std::bad_alloc while producing the document: it cannot be written (plan §3.7)
        return kInternalError;
    }
    if (document.size() > static_cast<std::size_t>(std::numeric_limits<int32>::max())) {
        return kInternalError;
    }
    const auto documentBytes = static_cast<int32>(document.size());

    // 8. One setStreamSize, the stream's one allocation (PD5).
    if (sizeable->setStreamSize(documentBytes) != kResultOk) {
        return kInternalError;
    }

    // 9. One write of the whole document.
    int32 written = 0;
    if (response->write(document.data(), documentBytes, &written) != kResultOk || written != documentBytes) {
        return kInternalError;
    }
    return kResultOk;
}

tresult PresentationControllerAdapter::setPresentationEventReceiver(FUnknown* receiver) noexcept {
    if (std::this_thread::get_id() != uiThread_) {
        return kResultFalse;   // receiver unchanged
    }
    if (receiver == nullptr) {
        receiver_.reset();   // released; the old receiver is never called again (FR-023)
        return kResultOk;
    }
    FUnknownPtr<IPresentationEventReceiver> typed(receiver);   // the query's addRef is the adapter's one reference
    if (!typed) {
        return kNoInterface;   // another major's receiver: receiver unchanged
    }
    receiver_ = std::move(typed);
    return kResultOk;
}

void PresentationControllerAdapter::setUiThread(std::thread::id id) noexcept {
    uiThread_ = id;
}

void PresentationControllerAdapter::onPresentationEvent(const PresentationEvent& event) noexcept {
    // FR-023: delivered on the UI thread only; receiver_ and delivering_ are touched nowhere else.
    if (std::this_thread::get_id() != uiThread_ || !receiver_) {
        return;
    }
    std::string document;
    try {
        document = Wire::encodePresentationEvent(event);
    } catch (...) {   // std::bad_alloc: the event cannot be produced, and no exception leaves a noexcept function
        return;
    }
    if (document.size() > static_cast<std::size_t>(std::numeric_limits<int32>::max())) {
        return;
    }
    // Held for the call: a receiver that clears itself from inside the call stays alive until it returns.
    const IPtr<IPresentationEventReceiver> receiver = receiver_;
    const bool wasDelivering = delivering_;
    delivering_ = true;   // no lock is held while the receiver runs (FR-089)
    receiver->onPresentationEventDocument(document.data(), static_cast<int32>(document.size()));
    delivering_ = wasDelivering;
}

} // namespace Krate::Plugins::Presentation
