// Krate Demo fixture: transport candidate (c), the transport interface answered by the editor's IPlugView (plan §3.5
// row (c); FR-013, FR-016; tasks.md T033). FixtureEditor::queryInterface asks here first; the object is created on the
// first query, cached in the editor and forwards to the evaluation responder with the same few lines candidate (a)
// uses (fixture_candidate_a.cpp), copied so this file stands alone as evidence. Deleted by T040 after its copy to
// specs/krate-demo/probes/records/P3-01/candidates/ (FR-106).

#include "fixture_candidate_view.h"

#include "fixture_candidate_responder.h"
#include "fixture_candidate_transport.h"

#include "presentation/presentation_contract.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <new>
#include <string>
#include <string_view>
#include <thread>

namespace Krate::DemoFixture {

namespace {

using Steinberg::char8;
using Steinberg::FUnknown;
using Steinberg::IBStream;
using Steinberg::int32;
using Steinberg::IPtr;
using Steinberg::kInternalError;
using Steinberg::kInvalidArgument;
using Steinberg::kNoInterface;
using Steinberg::kResultFalse;
using Steinberg::kResultOk;
using Steinberg::tresult;
using Steinberg::TUID;
using Steinberg::uint32;

bool isWireOperationName(std::string_view name) noexcept {
    const auto& names = Plugins::Presentation::WireNameTable<Plugins::Presentation::PresentationOperation>::kNames;
    return std::find(names.begin(), names.end(), name) != names.end();
}

// The transport object of candidate (c). It lives with the view that answered it (the editor caches it) and with any
// host reference to it; it holds the responder by raw pointer, which the controller owns until terminate().
class FixtureCandidateViewTransport final : public IFixtureCandidateTransport {
public:
    // Created on the first IPlugView query; its thread is taken as the UI thread (the responder exposes none).
    explicit FixtureCandidateViewTransport(FixtureCandidateResponder& responder)
        : responder_(&responder), uiThread_(std::this_thread::get_id()) {}
    FixtureCandidateViewTransport(const FixtureCandidateViewTransport&) = delete;
    FixtureCandidateViewTransport& operator=(const FixtureCandidateViewTransport&) = delete;
    FixtureCandidateViewTransport(FixtureCandidateViewTransport&&) = delete;
    FixtureCandidateViewTransport& operator=(FixtureCandidateViewTransport&&) = delete;

    // FUnknown (hand-written reference count)
    tresult PLUGIN_API queryInterface(const TUID iid, void** obj) override {
        if (obj == nullptr)
            return kInvalidArgument;
        if (Steinberg::FUnknownPrivate::iidEqual(iid, FUnknown::iid) ||
            Steinberg::FUnknownPrivate::iidEqual(iid, IFixtureCandidateTransport::iid)) {
            addRef();
            *obj = static_cast<IFixtureCandidateTransport*>(this);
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

    // IFixtureCandidateTransport: candidate (a)'s invoke (fixture_candidate_a.cpp), over the view's responder.
    tresult PLUGIN_API invokeCandidateOperation(const char8* operationName, const char8* request, int32 requestBytes,
                                                IBStream* response) override {
        if (operationName == nullptr || response == nullptr || requestBytes < 0 ||
            (request == nullptr && requestBytes > 0))
            return kInvalidArgument;
        const std::string_view name(operationName);
        if (!isWireOperationName(name))
            return kInvalidArgument;   // the stream is untouched
        const std::string_view requestJson =
            requestBytes > 0 ? std::string_view(request, static_cast<std::size_t>(requestBytes)) : std::string_view{};
        std::string document = responder_->respond(name, requestJson);
        const auto size = static_cast<int32>(document.size());
        int32 written = 0;
        if (response->write(document.data(), size, &written) != kResultOk || written != size)
            return kInternalError;
        return kResultOk;
    }

    // IFixtureCandidateTransport: candidate (a)'s receiver registration, with the slot on this object.
    tresult PLUGIN_API setCandidateEventReceiver(FUnknown* receiver) override {
        if (std::this_thread::get_id() != uiThread_)
            return kResultFalse;
        if (receiver == nullptr) {
            receiver_ = nullptr;
            responder_->setEventOut({});
            return kResultOk;
        }
        void* raw = nullptr;
        if (receiver->queryInterface(IFixtureCandidateEventReceiver::iid, &raw) != kResultOk || raw == nullptr)
            return kNoInterface;
        receiver_ = Steinberg::owned(static_cast<IFixtureCandidateEventReceiver*>(raw));
        // The event-out holds its own reference, so it never calls a receiver this object has dropped.
        IPtr<IFixtureCandidateEventReceiver> target = receiver_;
        responder_->setEventOut([target](const std::string& document) {
            target->onCandidateEventDocument(document.data(), static_cast<int32>(document.size()));
        });
        return kResultOk;
    }

private:
    ~FixtureCandidateViewTransport() = default;   // destroyed by release() only

    FixtureCandidateResponder* responder_;   // never null; owned by the controller
    std::thread::id uiThread_;
    IPtr<IFixtureCandidateEventReceiver> receiver_;
    std::atomic<uint32> refCount_{1};
};

} // namespace

Steinberg::tresult fixtureCandidateCQueryInterface(FixtureCandidateResponder* responder,
                                                   Steinberg::IPtr<Steinberg::FUnknown>& cache,
                                                   const Steinberg::TUID iid, void** obj) noexcept {
    if (!Steinberg::FUnknownPrivate::iidEqual(iid, IFixtureCandidateTransport::iid))
        return kNoInterface;   // FixtureEditor falls back to its base for every other interface
    if (obj == nullptr)
        return kInvalidArgument;
    if (responder == nullptr) {
        *obj = nullptr;
        return kNoInterface;
    }
    if (!cache) {
        try {
            cache = Steinberg::owned(static_cast<FUnknown*>(new FixtureCandidateViewTransport(*responder)));
        } catch (const std::bad_alloc&) {
            *obj = nullptr;
            return Steinberg::kOutOfMemory;
        }
    }
    return cache->queryInterface(iid, obj);
}

} // namespace Krate::DemoFixture
