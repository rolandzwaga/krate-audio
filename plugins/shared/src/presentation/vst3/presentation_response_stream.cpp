// Presentation API VST3 transport: the pre-sized response stream (plan §3.2, PD5; FR-085).
// setStreamSize is the one allocation; write, read, seek and tell only copy into or out of the reserved bytes and move
// the position, so the IBStream::write override, which the audio-thread lint reaches by name, allocates nothing.

#include "presentation/vst3/presentation_response_stream.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <new>

namespace Krate::Plugins::Presentation {

using namespace Steinberg;

tresult PLUGIN_API PresentationResponseStream::queryInterface(const TUID iid, void** obj) {
    if (obj == nullptr)
        return kInvalidArgument;
    if (FUnknownPrivate::iidEqual(iid, FUnknown::iid) || FUnknownPrivate::iidEqual(iid, IBStream::iid)) {
        addRef();
        *obj = static_cast<IBStream*>(this);
        return kResultOk;
    }
    if (FUnknownPrivate::iidEqual(iid, ISizeableStream::iid)) {
        addRef();
        *obj = static_cast<ISizeableStream*>(this);
        return kResultOk;
    }
    *obj = nullptr;
    return kNoInterface;
}

uint32 PLUGIN_API PresentationResponseStream::addRef() {
    return refCount_.fetch_add(1, std::memory_order_relaxed) + 1;
}

uint32 PLUGIN_API PresentationResponseStream::release() {
    const uint32 remaining = refCount_.fetch_sub(1, std::memory_order_acq_rel) - 1;
    if (remaining == 0)
        delete this;
    return remaining;
}

tresult PLUGIN_API PresentationResponseStream::read(void* buffer, int32 numBytes, int32* numBytesRead) {
    if (numBytesRead != nullptr)
        *numBytesRead = 0;
    if (numBytes < 0 || (buffer == nullptr && numBytes > 0))
        return kInvalidArgument;
    const int64 available = static_cast<int64>(bytes_.size()) - position_;
    const auto count = static_cast<int32>(std::clamp<int64>(available, 0, numBytes));   // numBytes >= 0 (above)
    if (count > 0) {
        std::memcpy(buffer, bytes_.data() + position_, static_cast<std::size_t>(count));
        position_ += count;
    }
    if (numBytesRead != nullptr)
        *numBytesRead = count;
    return kResultOk;
}

// Copies into the reserved bytes at the position. A write that would pass the end writes nothing and returns
// kResultFalse: the stream never grows here (PD5).
tresult PLUGIN_API PresentationResponseStream::write(void* buffer, int32 numBytes, int32* numBytesWritten) {
    if (numBytesWritten != nullptr)
        *numBytesWritten = 0;
    if (numBytes < 0 || (buffer == nullptr && numBytes > 0))
        return kInvalidArgument;
    if (static_cast<int64>(numBytes) > static_cast<int64>(bytes_.size()) - position_)
        return kResultFalse;
    if (numBytes > 0) {
        std::memcpy(bytes_.data() + position_, buffer, static_cast<std::size_t>(numBytes));
        position_ += numBytes;
    }
    if (numBytesWritten != nullptr)
        *numBytesWritten = numBytes;
    return kResultOk;
}

// A position before the start, an unknown mode or an overflowing offset is refused and changes nothing.
tresult PLUGIN_API PresentationResponseStream::seek(int64 pos, int32 mode, int64* result) {
    int64 base = 0;
    switch (mode) {
        case IBStream::kIBSeekSet: base = 0; break;
        case IBStream::kIBSeekCur: base = position_; break;
        case IBStream::kIBSeekEnd: base = static_cast<int64>(bytes_.size()); break;
        default: return kInvalidArgument;
    }
    // base >= 0, so only a positive offset can overflow.
    if (pos > 0 && pos > std::numeric_limits<int64>::max() - base)
        return kInvalidArgument;
    const int64 target = base + pos;
    if (target < 0)
        return kInvalidArgument;
    position_ = target;
    if (result != nullptr)
        *result = position_;
    return kResultOk;
}

tresult PLUGIN_API PresentationResponseStream::tell(int64* pos) {
    if (pos == nullptr)
        return kInvalidArgument;
    *pos = position_;
    return kResultOk;
}

tresult PLUGIN_API PresentationResponseStream::getStreamSize(int64& size) {
    size = static_cast<int64>(bytes_.size());
    return kResultOk;
}

// The one allocation (PD5): the stream holds exactly size bytes afterwards, zero-filled past what was there.
tresult PLUGIN_API PresentationResponseStream::setStreamSize(int64 size) {
    if (size < 0)
        return kInvalidArgument;
    if (static_cast<std::uint64_t>(size) > bytes_.max_size())
        return kOutOfMemory;
    try {
        bytes_.resize(static_cast<std::size_t>(size));
    } catch (const std::bad_alloc&) {
        return kOutOfMemory;
    }
    return kResultOk;
}

const std::string& PresentationResponseStream::bytes() const noexcept {
    return bytes_;
}

} // namespace Krate::Plugins::Presentation
