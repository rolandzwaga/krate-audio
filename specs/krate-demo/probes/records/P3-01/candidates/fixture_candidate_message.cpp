// Krate Demo fixture: transport candidate (b) (plan §3.5 row (b); tasks.md T032). Deleted by T040.
// A request is the IMessage "krate.presentation" with attributes "op" (UTF-16 string, the wire name) and "req"
// (binary, the request document, IAttributeList::setBinary, ivstattributes.h:68). The answer is the IMessage
// "krate.presentation.reply" with attribute "resp" (binary, the response document), allocated through the host's
// IHostApplication (ComponentBase::allocateMessage, vstcomponentbase.cpp:111-116) and sent to the controller's one peer
// (ComponentBase::sendMessage, vstcomponentbase.cpp:119-124), inline on the thread that called notify.

#include "fixture_candidate_message.h"

#include "fixture_candidate_responder.h"

#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/vst/ivstattributes.h"
#include "pluginterfaces/vst/vsttypes.h"

#include <string>
#include <string_view>

namespace Krate::DemoFixture {

namespace {

constexpr std::string_view kRequestId = "krate.presentation";
constexpr const char* kReplyId = "krate.presentation.reply";

} // namespace

Steinberg::tresult fixtureCandidateBNotify(Steinberg::Vst::ComponentBase& self, FixtureCandidateResponder& responder,
                                           Steinberg::Vst::IMessage* message) noexcept {
    using namespace Steinberg;
    using namespace Steinberg::Vst;

    // kResultFalse = not a candidate message: FixtureController::notify falls back to its base class.
    if (message == nullptr || message->getMessageID() == nullptr || message->getMessageID() != kRequestId)
        return kResultFalse;

    IAttributeList* attributes = message->getAttributes();
    if (attributes == nullptr)
        return kInvalidArgument;

    // The buffer's last code unit stays 0: getString copies at most the size it is given (hostclasses.cpp:278-291).
    TChar operation16[128] = {};
    if (attributes->getString("op", operation16, static_cast<uint32>(sizeof(operation16) - sizeof(TChar))) != kResultOk)
        return kInvalidArgument;
    std::string operation;
    for (const TChar* c = operation16; *c != 0; ++c) {
        if (*c > 0x7F)   // wire names are ASCII
            return kInvalidArgument;
        operation.push_back(static_cast<char>(*c));
    }

    const void* request = nullptr;
    uint32 requestBytes = 0;
    if (attributes->getBinary("req", request, requestBytes) != kResultOk || (request == nullptr && requestBytes > 0))
        return kInvalidArgument;
    const std::string_view requestJson =
        request != nullptr ? std::string_view(static_cast<const char*>(request), requestBytes) : std::string_view{};

    const std::string response = responder.respond(operation, requestJson);

    // No IHostApplication context (allocateMessage answers nullptr) or no attribute list: the reply cannot be built.
    const IPtr<IMessage> reply = owned(self.allocateMessage());
    if (!reply)
        return kInternalError;
    reply->setMessageID(kReplyId);
    IAttributeList* replyAttributes = reply->getAttributes();
    if (replyAttributes == nullptr ||
        replyAttributes->setBinary("resp", response.data(), static_cast<uint32>(response.size())) != kResultOk)
        return kInternalError;

    // kInternalError, not kResultFalse, when the peer did not take the reply (no peer, or a ConnectionProxy that
    // discarded it off its thread, connectionproxy.cpp:71-80): the request was handled, its answer was lost.
    return self.sendMessage(reply) == kResultOk ? kResultOk : kInternalError;
}

} // namespace Krate::DemoFixture
