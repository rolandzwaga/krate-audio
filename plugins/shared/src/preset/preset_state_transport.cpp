#include "preset_state_transport.h"
#include "preset_manager.h"

#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/vstcomponent.h"
#include "public.sdk/source/vst/vsteditcontroller.h"

#include <algorithm>
#include <cstring>
#include <vector>

namespace Krate::Plugins {

namespace {

bool isMessage(Steinberg::Vst::IMessage* message, const char* id) {
    return message != nullptr && message->getMessageID() != nullptr &&
           std::strcmp(message->getMessageID(), id) == 0;
}

/// Every byte left in @p stream, but never more than kMaxPresetStateBytes + 1: a longer stream stops there, so the
/// caller sees it is over the cap without reading all of it. A short read that still delivered bytes (FileStream
/// answers kResultFalse at the end) keeps them.
std::vector<char> readRemainingUpToCap(Steinberg::IBStream* stream) {
    std::vector<char> bytes;
    char chunk[4096];
    while (bytes.size() <= kMaxPresetStateBytes) {
        Steinberg::int32 got = 0;
        const Steinberg::tresult r = stream->read(chunk, static_cast<Steinberg::int32>(sizeof(chunk)), &got);
        if (got > 0) {
            bytes.insert(bytes.end(), chunk, chunk + got);
        }
        if (r != Steinberg::kResultOk || got <= 0) {
            break;
        }
    }
    return bytes;
}

/// A MemoryStream that doubles its block when a write outgrows it. The SDK's grows by 4 KB per realloc, so a
/// multi-MB getState (Innexus with a long analysis) reallocated and copied thousands of times on the message thread.
class GrowingMemoryStream final : public Steinberg::MemoryStream {
public:
    Steinberg::tresult PLUGIN_API write(void* buffer, Steinberg::int32 numBytes,
                                        Steinberg::int32* numBytesWritten) override {
        const Steinberg::TSize needed = static_cast<Steinberg::TSize>(cursor) + numBytes;
        if (ownMemory && numBytes > 0 && needed > memorySize) {
            const Steinberg::TSize used = size;
            setSize(std::max(needed, memorySize * 2));  // one realloc to the larger block
            setSize(used);  // the stream's size back; setSize never shrinks the block
        }
        return MemoryStream::write(buffer, numBytes, numBytesWritten);
    }
};

/// An owned memory stream holding a copy of @p size bytes at @p data, positioned at its start.
Steinberg::IPtr<Steinberg::MemoryStream> copyToStream(const void* data, std::size_t size) {
    auto stream = Steinberg::owned(new Steinberg::MemoryStream());
    std::vector<char> copy(static_cast<const char*>(data), static_cast<const char*>(data) + size);
    Steinberg::int32 written = 0;
    stream->write(copy.data(), static_cast<Steinberg::int32>(copy.size()), &written);
    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    return stream;
}

}  // namespace

bool requestProcessorState(Steinberg::Vst::EditController& controller, std::uint32_t requestId,
                           PresetSaveKind kind) {
    Steinberg::IPtr<Steinberg::Vst::IMessage> message = Steinberg::owned(controller.allocateMessage());
    Steinberg::Vst::IAttributeList* attributes = message ? message->getAttributes() : nullptr;
    if (attributes == nullptr) {
        return false;  // no host context to build a message with
    }
    message->setMessageID(kPresetRequestStateMsgId);
    if (attributes->setInt(kPresetRequestIdAttr, static_cast<Steinberg::int64>(requestId)) != Steinberg::kResultOk ||
        attributes->setInt(kPresetSaveKindAttr, kind.kind) != Steinberg::kResultOk ||
        attributes->setInt(kPresetSaveArgAttr, kind.arg) != Steinberg::kResultOk) {
        return false;
    }
    return controller.sendMessage(message) == Steinberg::kResultOk;
}

bool forwardStateBytes(Steinberg::Vst::IMessage* message, PresetManager& manager) {
    if (!isMessage(message, kPresetStateBytesMsgId)) {
        return false;
    }
    Steinberg::Vst::IAttributeList* attributes = message->getAttributes();
    Steinberg::int64 requestId = 0;
    const void* data = nullptr;
    Steinberg::uint32 size = 0;
    if (attributes != nullptr && attributes->getInt(kPresetRequestIdAttr, requestId) == Steinberg::kResultOk &&
        attributes->getBinary(kPresetStateAttr, data, size) == Steinberg::kResultOk) {
        manager.onStateBytes(static_cast<std::uint32_t>(requestId), data, size);
    }
    return true;
}

bool handlePresetStateMessage(Steinberg::Vst::Component& processor, Steinberg::Vst::IMessage* message,
                              Steinberg::tresult& result, const SubPresetLoader& subPresetLoader,
                              const SubPresetWriter& subPresetWriter) {
    if (isMessage(message, kPresetRequestStateMsgId)) {
        Steinberg::Vst::IAttributeList* attributes = message->getAttributes();
        Steinberg::int64 requestId = 0;
        if (attributes == nullptr || attributes->getInt(kPresetRequestIdAttr, requestId) != Steinberg::kResultOk) {
            result = Steinberg::kInvalidArgument;
            return true;
        }
        Steinberg::int64 kind = PresetSaveKind::kFullState;
        Steinberg::int64 arg = 0;
        attributes->getInt(kPresetSaveKindAttr, kind);  // absent: the full state
        attributes->getInt(kPresetSaveArgAttr, arg);
        auto state = Steinberg::owned(new GrowingMemoryStream());
        Steinberg::tresult written = Steinberg::kNotImplemented;
        if (kind == PresetSaveKind::kFullState) {
            written = processor.getState(state);
        } else if (subPresetWriter) {
            written = subPresetWriter(kind, arg, state);
        }
        if (written != Steinberg::kResultOk) {
            result = written == Steinberg::kNotImplemented ? Steinberg::kNotImplemented : Steinberg::kResultFalse;
            return true;
        }
        Steinberg::IPtr<Steinberg::Vst::IMessage> reply = Steinberg::owned(processor.allocateMessage());
        Steinberg::Vst::IAttributeList* replyAttributes = reply ? reply->getAttributes() : nullptr;
        if (replyAttributes == nullptr) {
            result = Steinberg::kResultFalse;
            return true;
        }
        reply->setMessageID(kPresetStateBytesMsgId);
        replyAttributes->setInt(kPresetRequestIdAttr, requestId);
        replyAttributes->setBinary(kPresetStateAttr, state->getData(), static_cast<Steinberg::uint32>(state->getSize()));
        result = processor.sendMessage(reply);
        return true;
    }

    if (isMessage(message, kPresetLoadStateMsgId)) {
        Steinberg::Vst::IAttributeList* attributes = message->getAttributes();
        const void* data = nullptr;
        Steinberg::uint32 size = 0;
        if (attributes == nullptr || attributes->getBinary(kPresetStateAttr, data, size) != Steinberg::kResultOk ||
            data == nullptr || size == 0 || size > kMaxPresetStateBytes) {
            result = Steinberg::kInvalidArgument;
            return true;
        }
        Steinberg::int64 kind = PresetLoadKind::kFullState;
        Steinberg::int64 arg = 0;
        attributes->getInt(kPresetLoadKindAttr, kind);  // absent: a full state
        attributes->getInt(kPresetLoadArgAttr, arg);
        if (kind == PresetLoadKind::kFullState) {
            result = processor.setState(copyToStream(data, size));
        } else if (subPresetLoader) {
            result = subPresetLoader(kind, arg, copyToStream(data, size));
        } else {
            result = Steinberg::kNotImplemented;
        }
        return true;
    }

    return false;
}

bool loadPresetStateSinglePath(Steinberg::Vst::EditController& controller, Steinberg::IBStream* state,
                               const StateMirror& mirror, PresetLoadKind kind) {
    if (state == nullptr) {
        return false;
    }
    const std::vector<char> bytes = readRemainingUpToCap(state);
    if (bytes.empty() || bytes.size() > kMaxPresetStateBytes) {
        return false;  // nothing to load, or over the preset cap: nothing is sent
    }

    // 1. The processor first: its setState is the host-load path, so a preset applies exactly as a project does.
    Steinberg::IPtr<Steinberg::Vst::IMessage> message = Steinberg::owned(controller.allocateMessage());
    Steinberg::Vst::IAttributeList* attributes = message ? message->getAttributes() : nullptr;
    if (attributes == nullptr) {
        return false;
    }
    message->setMessageID(kPresetLoadStateMsgId);
    if (attributes->setBinary(kPresetStateAttr, bytes.data(), static_cast<Steinberg::uint32>(bytes.size())) !=
            Steinberg::kResultOk ||
        attributes->setInt(kPresetLoadKindAttr, kind.kind) != Steinberg::kResultOk ||
        attributes->setInt(kPresetLoadArgAttr, kind.arg) != Steinberg::kResultOk) {
        return false;
    }
    if (controller.sendMessage(message) != Steinberg::kResultOk) {
        return false;  // no processor, or it refused the state: the controller never runs ahead of it
    }

    // 2. The controller mirror, from the same bytes, through the plugin's one parser.
    const bool mirrored = mirror(copyToStream(bytes.data(), bytes.size())) == Steinberg::kResultOk;

    // 3. The host re-reads every parameter once and marks the project changed.
    if (Steinberg::Vst::IComponentHandler* handler = controller.getComponentHandler()) {
        handler->restartComponent(Steinberg::Vst::kParamValuesChanged);
        Steinberg::FUnknownPtr<Steinberg::Vst::IComponentHandler2> handler2(handler);
        if (handler2) {
            handler2->setDirty(static_cast<Steinberg::TBool>(true));
        }
    }
    return mirrored;
}

}  // namespace Krate::Plugins
