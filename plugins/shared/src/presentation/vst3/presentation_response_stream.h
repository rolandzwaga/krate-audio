#pragma once
// Presentation API VST3 transport: the response stream a host passes to IPresentationTransport
// (specs/krate-demo-phase3 plan §3.2 "presentation/vst3/presentation_response_stream.h", PD3, PD5; FR-085).
// A std::string-backed IBStream that is pre-sized: setStreamSize is the one allocation, write copies into the reserved
// bytes only and refuses past the end (PD5, ruling 2026-12-15). Plain reference counting, implemented by hand.

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/base/ibstream.h"

#include <atomic>
#include <string>

namespace Krate::Plugins::Presentation {

class PresentationResponseStream final : public Steinberg::IBStream, public Steinberg::ISizeableStream {
public:
    PresentationResponseStream() noexcept = default;
    ~PresentationResponseStream() = default;
    PresentationResponseStream(const PresentationResponseStream&) = delete;
    PresentationResponseStream& operator=(const PresentationResponseStream&) = delete;

    // FUnknown: answers FUnknown, IBStream and ISizeableStream.
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID iid, void** obj) override;
    Steinberg::uint32 PLUGIN_API addRef() override;
    Steinberg::uint32 PLUGIN_API release() override;

    // IBStream (pluginterfaces/base/ibstream.h:44-60)
    Steinberg::tresult PLUGIN_API read(void* buffer, Steinberg::int32 numBytes,
                                       Steinberg::int32* numBytesRead = nullptr) override;
    Steinberg::tresult PLUGIN_API write(void* buffer, Steinberg::int32 numBytes,
                                        Steinberg::int32* numBytesWritten = nullptr) override;
    Steinberg::tresult PLUGIN_API seek(Steinberg::int64 pos, Steinberg::int32 mode,
                                       Steinberg::int64* result = nullptr) override;
    Steinberg::tresult PLUGIN_API tell(Steinberg::int64* pos) override;

    // ISizeableStream (pluginterfaces/base/ibstream.h:72-84)
    Steinberg::tresult PLUGIN_API getStreamSize(Steinberg::int64& size) override;
    Steinberg::tresult PLUGIN_API setStreamSize(Steinberg::int64 size) override;

    // The document written so far.
    [[nodiscard]] const std::string& bytes() const noexcept;

private:
    std::atomic<Steinberg::uint32> refCount_{1};
    std::string bytes_;               // the reserved bytes: sized once by setStreamSize, never grown by write
    Steinberg::int64 position_ = 0;   // the read-write position (IBStream::seek / tell); may lie past the end
};

} // namespace Krate::Plugins::Presentation
