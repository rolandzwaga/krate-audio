#pragma once
// Presentation API VST3 transport: the two FUnknown interfaces between a host and a plugin's edit controller
// (specs/krate-demo-phase3 plan §3.2 "presentation/vst3/presentation_transport.h", PD3, PD4; FR-020, FR-023, FR-104).
// SDK pluginterfaces and the standard library only. Candidate (a) of the transport evaluation (P3-01).
// IID longs (PD4): the UUID's bytes read big-endian in groups of four. IPresentationTransport's come from
// kPresentationInterfaceUuid (the v1 UUID), IPresentationEventReceiver's from
// kPresentationEventReceiverUuid; presentationIidLongs() / presentationReceiverIidLongs() and the [presentation][vst3]
// cases tie the literals to the constants.

#include "presentation/presentation_contract.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/base/ibstream.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace Krate::Plugins::Presentation {

// Host-implemented. Called on the plugin's UI thread only (FR-023).
class IPresentationEventReceiver : public Steinberg::FUnknown {
public:
    virtual void PLUGIN_API onPresentationEventDocument(const Steinberg::char8* json, Steinberg::int32 bytes) = 0;
    static const Steinberg::FUID iid;

protected:
    // No virtual destructor: FUnknown interfaces keep the COM vtable layout, and an object is destroyed by its own
    // release(). Protected, so no caller deletes through the interface (cppcoreguidelines-virtual-class-destructor).
    ~IPresentationEventReceiver() = default;
};
DECLARE_CLASS_IID(IPresentationEventReceiver, 0x330854d8, 0x8dcc6783, 0x02c7c242, 0xe425c404)

// Plugin-implemented on the edit controller (candidate (a)). Callable from any non-audio thread (DS12).
class IPresentationTransport : public Steinberg::FUnknown {
public:
    // operationName: NUL-terminated UTF-8, exactly one of the eleven wire names (FR-104).
    // request: UTF-8 JSON, requestBytes long (not NUL-terminated). response: written from position 0.
    // kResultOk: a response document was written (it may be a contract error document).
    // kInvalidArgument: null name, unknown name, null request with requestBytes > 0, negative length, null response,
    // a response stream without ISizeableStream (checked before the provider is called; FR-085).
    // kInternalError: the response cannot be written: setStreamSize failed, write refused, or the encode ran out of
    // memory (3.7). No provider method is called for any kInvalidArgument result, and for every kInvalidArgument
    // result the stream is not touched.
    virtual Steinberg::tresult PLUGIN_API invokePresentationOperation(const Steinberg::char8* operationName,
                                                                      const Steinberg::char8* request,
                                                                      Steinberg::int32 requestBytes,
                                                                      Steinberg::IBStream* response) = 0;
    // receiver == nullptr clears. Must be called on the plugin's UI thread (presentation_contract.h:476);
    // a call from another thread returns kResultFalse and changes nothing. A receiver that does not implement
    // IPresentationEventReceiver::iid (another major's receiver) returns kNoInterface and changes nothing.
    virtual Steinberg::tresult PLUGIN_API setPresentationEventReceiver(Steinberg::FUnknown* receiver) = 0;
    static const Steinberg::FUID iid;

protected:
    // No virtual destructor: FUnknown interfaces keep the COM vtable layout, and an object is destroyed by its own
    // release(). Protected, so no caller deletes through the interface (cppcoreguidelines-virtual-class-destructor).
    ~IPresentationTransport() = default;
};
DECLARE_CLASS_IID(IPresentationTransport, 0xbf809938, 0xa324ae7d, 0x6889ed13, 0x17e6aec7)

// PD4: the four IID longs of kPresentationInterfaceUuid.
[[nodiscard]] constexpr std::array<std::uint32_t, 4> presentationIidLongs() noexcept {
    const auto& b = kPresentationInterfaceUuid;
    std::array<std::uint32_t, 4> longs{};
    for (std::size_t i = 0; i < longs.size(); ++i) {
        longs[i] = (std::uint32_t{b[i * 4]} << 24) | (std::uint32_t{b[i * 4 + 1]} << 16) |
                   (std::uint32_t{b[i * 4 + 2]} << 8) | std::uint32_t{b[i * 4 + 3]};
    }
    return longs;
}

// PD4 rule: the four IID longs of kPresentationEventReceiverUuid.
[[nodiscard]] constexpr std::array<std::uint32_t, 4> presentationReceiverIidLongs() noexcept {
    const auto& b = kPresentationEventReceiverUuid;
    std::array<std::uint32_t, 4> longs{};
    for (std::size_t i = 0; i < longs.size(); ++i) {
        longs[i] = (std::uint32_t{b[i * 4]} << 24) | (std::uint32_t{b[i * 4 + 1]} << 16) |
                   (std::uint32_t{b[i * 4 + 2]} << 8) | std::uint32_t{b[i * 4 + 3]};
    }
    return longs;
}

} // namespace Krate::Plugins::Presentation
