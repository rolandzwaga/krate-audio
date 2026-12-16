#pragma once
// Presentation API VST3 transport, host side: typed calls over a plugin's IPresentationTransport, and an event receiver
// that forwards each event document to a callback (specs/krate-demo-phase3 plan §3.2
// "presentation/vst3/presentation_host_adapter.h", 3.7 "Host adapter"; FR-026). No plugin-specific name. The public
// declarations are frozen by T050; T095 adds private members only, and declares its internal receiver class
// PresentationHostEventReceiver in the .cpp.

#include "presentation/presentation_contract.h"
#include "presentation/vst3/presentation_transport.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace Krate::Plugins::Presentation {

class PresentationHostAdapter {
public:
    // queryInterface on the controller; never throws. supported() == false for kNoInterface.
    explicit PresentationHostAdapter(Steinberg::Vst::IEditController* controller) noexcept;
    ~PresentationHostAdapter();   // clears the receiver (must run on the plugin's UI thread)
    PresentationHostAdapter(const PresentationHostAdapter&) = delete;
    PresentationHostAdapter& operator=(const PresentationHostAdapter&) = delete;

    [[nodiscard]] bool supported() const noexcept;

    // Typed calls: encode, invoke, decode. HostCallError says why no contract response exists.
    enum class HostCallError : std::uint8_t { NotSupported, TransportFailed, MalformedResponse };
    template <typename R>
    struct HostResult {
        std::optional<R> response;
        std::optional<HostCallError> failure;
        Steinberg::tresult transportResult = Steinberg::kResultOk;
    };

    HostResult<NegotiateResponse> negotiatePresentationVersion(const VersionRange& offered) noexcept;
    HostResult<CapabilitiesResponse> getPresentationCapabilities() noexcept;
    HostResult<LifecycleResponse> getLifecycleStatus() noexcept;
    HostResult<SchemaResponse> getPresentationSchema() noexcept;
    HostResult<StateResponse> getPresentationState(const StateQuery& query) noexcept;
    HostResult<ActionResponse> performPresentationAction(const ActionRequest& request) noexcept;
    HostResult<StateChangeResponse> setPresentationState(const StateChangeRequest& request) noexcept;
    HostResult<OperationStatusResponse> getOperationStatus(OperationId operationId) noexcept;
    HostResult<CancelResponse> cancelOperation(OperationId operationId) noexcept;
    HostResult<ActionResponse> clearAllHighlights(const OperationOptions& options) noexcept;
    HostResult<ActionResponse> resetPresentationState(const OperationOptions& options) noexcept;

    // The raw form the spike uses: a name and a request document in, the response document out.
    HostResult<std::string> invokeRaw(std::string_view operationName, std::string_view requestJson) noexcept;

    // Registers a receiver that forwards each event document to the callback (UI thread). nullptr clears.
    Steinberg::tresult setEventCallback(std::function<void(std::string_view eventJson)> callback) noexcept;

private:
    Steinberg::IPtr<IPresentationTransport> transport_;   // null when the controller lacks the interface
    Steinberg::IPtr<Steinberg::FUnknown> receiver_;       // the registered PresentationHostEventReceiver, or null
};

} // namespace Krate::Plugins::Presentation
