#pragma once
// Presentation API VST3 transport, plugin side: the body of IPresentationTransport on an edit controller, and the event
// bridge from the provider's sink to the host's IPresentationEventReceiver (specs/krate-demo-phase3 plan §3.2
// "presentation/vst3/presentation_controller_adapter.h", "Threads"; FR-021, FR-023, FR-085, FR-089). Not an FUnknown.
// The public declarations are frozen by T050; T094 adds private members only.

#include "presentation/presentation_contract.h"
#include "presentation/vst3/presentation_transport.h"

#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/smartpointer.h"

#include <thread>

namespace Krate::Plugins::Presentation {

class PresentationControllerAdapter final : private IPresentationEventSink {
public:
    explicit PresentationControllerAdapter(IPresentationProvider& provider) noexcept;
    ~PresentationControllerAdapter();      // clears the receiver
    PresentationControllerAdapter(const PresentationControllerAdapter&) = delete;
    PresentationControllerAdapter& operator=(const PresentationControllerAdapter&) = delete;

    // The body of IPresentationTransport::invokePresentationOperation (the controller forwards to it).
    Steinberg::tresult invokePresentationOperation(const Steinberg::char8* name, const Steinberg::char8* request,
                                                   Steinberg::int32 bytes, Steinberg::IBStream* response) noexcept;
    Steinberg::tresult setPresentationEventReceiver(Steinberg::FUnknown* receiver) noexcept;   // UI thread
    void setUiThread(std::thread::id id) noexcept;   // the thread that called IEditController::initialize (DS7)

private:
    void onPresentationEvent(const PresentationEvent& event) noexcept override;   // encode, forward on the UI thread

    IPresentationProvider& provider_;
    Steinberg::IPtr<IPresentationEventReceiver> receiver_;   // touched on the UI thread only
    bool delivering_ = false;                                // UI thread only: FR-089 re-entry flag
    std::thread::id uiThread_;
};

} // namespace Krate::Plugins::Presentation
