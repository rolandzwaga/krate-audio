// Krate Demo host tests: the in-process test-double plugin (specs/krate-demo-phase5 spec DS15; plan §7.1; tasks.md
// T003 item 5, T058). TestDoubleProcessor is a Steinberg::Vst::AudioEffect (vstaudioeffect.h:33) whose process() records
// into the handle's fixed arrays without allocation or lock; TestDoubleController is a Steinberg::Vst::EditController
// whose createView stays the SDK's nullptr (vsteditcontroller.h:60). Both come from an in-process CPluginFactory
// (pluginfactory.h:41) whose class entries carry the handle as their create context (registerClass,
// pluginfactory.cpp:84).

#include "test_double_plugin.h"

#include "presentation/presentation_contract.h"
#include "presentation/presentation_wire_codec.h"
#include "presentation/vst3/presentation_transport.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/vstspeaker.h"
#include "base/source/fstreamer.h"
#include "public.sdk/source/main/pluginfactory.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include "public.sdk/source/vst/vsteditcontroller.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <map>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>
#include <variant>

namespace Krate::DemoHost::Test {

namespace {

namespace Pres = Krate::Plugins::Presentation;
namespace Wire = Krate::Plugins::Presentation::Wire;

using Steinberg::int32;
using Steinberg::tresult;
using Steinberg::uint32;
using Steinberg::Vst::ParamID;
using Steinberg::Vst::ParamValue;

// 16 random bytes each (generated 2026-12-17 for this file; no other class in the repo uses them).
const Steinberg::FUID kProcessorClassA(0x710870ea, 0x1d3973fd, 0x5b7cca0c, 0x06ae3e50);
const Steinberg::FUID kProcessorClassB(0xb506614e, 0x83c35bb5, 0xedfb4770, 0x6fb12d9a);
const Steinberg::FUID kControllerClass(0x52801c63, 0xcbdd6cb2, 0x0d7cc86b, 0x1fe0d06f);

// The factory keeps the handle alive for as long as a host holds it; each class entry's create context is &handle_.
class TestDoubleFactory final : public Steinberg::CPluginFactory {
public:
    TestDoubleFactory(const Steinberg::PFactoryInfo& info, std::shared_ptr<TestDoubleHandle> handle)
        : CPluginFactory(info), handle_(std::move(handle))
    {
    }

    [[nodiscard]] void* createContext() noexcept { return &handle_; }

private:
    std::shared_ptr<TestDoubleHandle> handle_;
};

[[nodiscard]] const std::shared_ptr<TestDoubleHandle>& handleFrom(void* context)
{
    return *static_cast<const std::shared_ptr<TestDoubleHandle>*>(context);
}

} // namespace

std::vector<TestDoubleParam> defaultTestDoubleParams()
{
    using Steinberg::Vst::ParameterInfo;
    return {
        {.id = 10, .title = u"Continuous", .stepCount = 0, .defaultValue = 0.0, .flags = ParameterInfo::kCanAutomate},
        {.id = 11, .title = u"Not Automatable", .stepCount = 0, .defaultValue = 0.0, .flags = 0},
        {.id = 12, .title = u"Read Only", .stepCount = 0, .defaultValue = 0.0, .flags = ParameterInfo::kIsReadOnly},
        {.id = 13, .title = u"Steps 256", .stepCount = 256, .defaultValue = 0.0, .flags = ParameterInfo::kCanAutomate},
        {.id = 14, .title = u"Steps 300", .stepCount = 300, .defaultValue = 0.0, .flags = ParameterInfo::kCanAutomate},
        {.id = 15,
         .title = u"Hidden",
         .stepCount = 0,
         .defaultValue = 0.0,
         .flags = ParameterInfo::kCanAutomate | ParameterInfo::kIsHidden},
    };
}

// ------------------------------------------------------------------------------
// TestDoublePresentation (specs/krate-demo-phase12 tasks.md T010)
// ------------------------------------------------------------------------------

namespace {

using Operation = Pres::PresentationOperation;

constexpr std::string_view kTabId = "main_tab";
constexpr std::string_view kPopupId = "main_tab.mode_popup";
constexpr std::string_view kControlId = "main_tab.level";

// The default and the two measuring styles (specs/krate-demo-phase23 FR-008).
constexpr std::array<std::string_view, 3> kStyles{"demo_focus", "measure_dark", "measure_light"};

// What the double remembers of one controller. A new controller starts with a new one.
struct PresentationInstance {
    const void* owner = nullptr; // the controller; nullptr: none is initialized
    std::thread::id uiThread;    // the thread that called its initialize()
    Pres::ApiVersion pluginVersion = Pres::kApiVersion;
    bool negotiated = false;
    Steinberg::IPtr<Pres::IPresentationEventReceiver> receiver;
    std::uint64_t sequence = 0; // of the last event delivered
    std::int64_t schemaRevision = 1;
    std::int64_t schemaGeneration = 1;
    Pres::OperationId lastOperation = 0;
    std::map<Pres::OperationId, Pres::OperationRecord> operations;
};

[[nodiscard]] bool isEnded(Pres::OperationStatus status) noexcept
{
    return status != Pres::OperationStatus::Accepted && status != Pres::OperationStatus::Pending;
}

[[nodiscard]] Pres::PresentationError contractError(Pres::ErrorCode code, std::string message)
{
    Pres::PresentationError error;
    error.code = code;
    error.message = std::move(message);
    return error;
}

// Why a document did not decode; empty when it did.
template <typename T>
[[nodiscard]] std::string problemOf(const Wire::Decoded<T>& decoded)
{
    if (decoded.value.has_value())
        return {};
    if (decoded.error.has_value() && !decoded.error->message.empty())
        return decoded.error->message;
    return "decode failed";
}

[[nodiscard]] std::string responseProblem(Operation operation, std::string_view document)
{
    switch (operation) {
    case Operation::NegotiatePresentationVersion: return problemOf(Wire::decodeNegotiateResponse(document));
    case Operation::GetPresentationCapabilities: return problemOf(Wire::decodeCapabilitiesResponse(document));
    case Operation::GetLifecycleStatus: return problemOf(Wire::decodeLifecycleResponse(document));
    case Operation::GetPresentationSchema: return problemOf(Wire::decodeSchemaResponse(document));
    case Operation::GetPresentationState: return problemOf(Wire::decodeStateResponse(document));
    case Operation::GetOperationStatus: return problemOf(Wire::decodeOperationStatusResponse(document));
    case Operation::CancelOperation: return problemOf(Wire::decodeCancelResponse(document));
    case Operation::SetPresentationState: return problemOf(Wire::decodeStateChangeResponse(document));
    case Operation::PerformPresentationAction:
    case Operation::ClearAllHighlights:
    case Operation::ResetPresentationState: return problemOf(Wire::decodeActionResponse(document));
    }
    return "unknown operation";
}

// ---- The default answers ------------------------------------------------------

[[nodiscard]] Pres::CapabilitySet defaultCapabilities()
{
    using Pres::Capability;
    Pres::CapabilitySet set;
    for (const Capability capability :
         {Capability::TabSelection, Capability::PopupControl, Capability::Highlighting, Capability::StateInspection,
          Capability::StateRestoration, Capability::AsyncCompletion, Capability::EventNotifications})
        set.addCapability(capability);
    return set;
}

[[nodiscard]] Pres::CapabilitiesResponse defaultCapabilitiesResponse()
{
    Pres::PresentationCapabilities capabilities;
    capabilities.pluginId = "test_double";
    capabilities.capabilities = defaultCapabilities();
    capabilities.highlightStyles.assign(kStyles.begin(), kStyles.end());
    capabilities.maxHighlights = 4;
    capabilities.editorIndependentOperations = {
        Operation::NegotiatePresentationVersion, Operation::GetPresentationCapabilities,
        Operation::GetLifecycleStatus,           Operation::GetPresentationSchema,
        Operation::GetOperationStatus,           Operation::CancelOperation};
    Pres::CapabilitiesResponse response;
    response.result = std::move(capabilities);
    return response;
}

[[nodiscard]] Pres::ElementDefinition defaultElement(std::string_view id, Pres::ElementType type, std::string label,
                                                     std::vector<Pres::ActionType> actions)
{
    Pres::ElementDefinition element;
    element.elementId = std::string(id);
    element.type = type;
    element.label = std::move(label);
    element.actions = std::move(actions);
    if (type == Pres::ElementType::Tab)
        element.defaultState = Pres::ElementDefault{.selected = true, .expanded = std::nullopt};
    else
        element.parent = std::string(kTabId);
    return element;
}

[[nodiscard]] Pres::SchemaResponse defaultSchemaResponse(const PresentationInstance& instance)
{
    using Pres::ActionType;
    Pres::PresentationSchema schema;
    schema.pluginId = "test_double";
    schema.schemaRevision = instance.schemaRevision;
    schema.schemaGeneration = instance.schemaGeneration;
    schema.elements.push_back(defaultElement(kTabId, Pres::ElementType::Tab, "Main",
                                             {ActionType::Select, ActionType::Highlight, ActionType::ClearHighlight}));
    schema.elements.push_back(
        defaultElement(kPopupId, Pres::ElementType::Popup, "Mode", {ActionType::Open, ActionType::Close}));
    schema.elements.push_back(defaultElement(kControlId, Pres::ElementType::Control, "Level",
                                             {ActionType::Highlight, ActionType::ClearHighlight}));
    schema.actionTypes = {ActionType::Select, ActionType::Open, ActionType::Close, ActionType::Highlight,
                          ActionType::ClearHighlight};
    schema.capabilities = defaultCapabilities();
    schema.highlightStyles.assign(kStyles.begin(), kStyles.end());
    Pres::SchemaResponse response;
    response.result = std::move(schema);
    return response;
}

[[nodiscard]] Pres::StateResponse defaultStateResponse(const PresentationInstance& instance,
                                                       const Pres::StateQuery& query)
{
    std::vector<Pres::ElementStateEntry> elements(3);
    elements[0].elementId = std::string(kTabId);
    elements[0].state.selected = true;
    elements[0].state.visible = true;
    elements[1].elementId = std::string(kPopupId);
    elements[1].state.open = false;
    elements[1].state.visible = false;
    elements[2].elementId = std::string(kControlId);
    elements[2].state.visible = true;
    for (Pres::ElementStateEntry& entry : elements)
        entry.state.available = true;

    Pres::StateResponse response;
    if (query.elementIds.has_value()) {
        const std::vector<std::string>& wanted = *query.elementIds;
        for (const std::string& id : wanted) {
            if (std::ranges::find(elements, id, &Pres::ElementStateEntry::elementId) == elements.end()) {
                Pres::PresentationError error =
                    contractError(Pres::ErrorCode::UnknownElement, "elementIds[]: unknown element");
                error.elementId = id;
                response.error = std::move(error);
                return response;
            }
        }
        std::erase_if(elements, [&wanted](const Pres::ElementStateEntry& entry) {
            return std::ranges::find(wanted, entry.elementId) == wanted.end();
        });
    }
    Pres::StateReport report;
    report.schemaRevision = instance.schemaRevision;
    report.schemaGeneration = instance.schemaGeneration;
    report.state.elements = std::move(elements);
    report.state.selectedTab = std::string(kTabId);
    response.result = std::move(report);
    return response;
}

// The contract's action_failed event of a cancelled operation is the test's to send (sendEvent).
[[nodiscard]] Pres::CancelResponse defaultCancelResponse(PresentationInstance& instance, Pres::OperationId id)
{
    Pres::CancelResponse response;
    const auto found = instance.operations.find(id);
    if (found == instance.operations.end()) {
        response.error = contractError(Pres::ErrorCode::InvalidActionArguments, "operationId: unknown");
        return response;
    }
    Pres::OperationRecord& record = found->second;
    const bool alreadyTerminal = isEnded(record.status);
    if (!alreadyTerminal) {
        Pres::PresentationError error = contractError(Pres::ErrorCode::OperationCancelled, "cancelled by the host");
        error.operationId = id;
        record.status = Pres::OperationStatus::Cancelled;
        record.error = std::move(error);
    }
    response.result =
        Pres::CancelResult{.operationId = id, .status = record.status, .alreadyTerminal = alreadyTerminal};
    return response;
}

// The document for one decoded request, or the contract's error document for one that did not decode.
template <typename T, typename Answer>
[[nodiscard]] std::string answerTo(const Wire::Decoded<T>& request, Answer answer)
{
    if (!request.value.has_value())
        return Wire::encodePresentationError(
            contractError(Pres::ErrorCode::InvalidActionArguments, problemOf(request)));
    return answer(*request.value);
}

// A started operation is `accepted` and stays so until an event or a cancel ends it.
[[nodiscard]] std::string defaultAnswer(PresentationInstance& instance, Operation operation, std::string_view request)
{
    const auto started = [&instance](const auto& /*request*/) {
        Pres::ActionResponse response;
        response.operationId = instance.lastOperation + 1;
        return Wire::encodePresentationResponse(response);
    };
    switch (operation) {
    case Operation::NegotiatePresentationVersion:
        return answerTo(Wire::decodeNegotiateRequest(request), [&instance](const Pres::VersionRange& offered) {
            const Pres::NegotiationOutcome outcome = Pres::negotiateVersion(offered, instance.pluginVersion);
            Pres::NegotiateResponse response;
            response.apiVersion = instance.pluginVersion;
            if (outcome.error.has_value())
                response.error = contractError(*outcome.error, "no common API version");
            else
                response.result = outcome.agreed;
            return Wire::encodePresentationResponse(response);
        });
    case Operation::GetPresentationCapabilities:
        return answerTo(Wire::decodeEmptyRequest(request), [](const std::monostate& /*request*/) {
            return Wire::encodePresentationResponse(defaultCapabilitiesResponse());
        });
    case Operation::GetLifecycleStatus:
        return answerTo(Wire::decodeEmptyRequest(request), [&instance](const std::monostate& /*request*/) {
            Pres::LifecycleStatus status;
            status.editorExists = true;
            status.editorVisible = true;
            status.operationsAvailable = true;
            status.nonTerminalOperations = std::ranges::count_if(
                instance.operations, [](const auto& entry) { return !isEnded(entry.second.status); });
            Pres::LifecycleResponse response;
            response.result = status;
            return Wire::encodePresentationResponse(response);
        });
    case Operation::GetPresentationSchema:
        return answerTo(Wire::decodeEmptyRequest(request), [&instance](const std::monostate& /*request*/) {
            return Wire::encodePresentationResponse(defaultSchemaResponse(instance));
        });
    case Operation::GetPresentationState:
        return answerTo(Wire::decodeStateQueryRequest(request), [&instance](const Pres::StateQuery& query) {
            return Wire::encodePresentationResponse(defaultStateResponse(instance, query));
        });
    case Operation::GetOperationStatus:
        return answerTo(Wire::decodeOperationIdRequest(request), [&instance](Pres::OperationId id) {
            Pres::OperationStatusResponse response;
            if (const auto found = instance.operations.find(id); found != instance.operations.end())
                response.result = found->second;
            else
                response.error = contractError(Pres::ErrorCode::InvalidActionArguments, "operationId: unknown");
            return Wire::encodePresentationResponse(response);
        });
    case Operation::CancelOperation:
        return answerTo(Wire::decodeOperationIdRequest(request), [&instance](Pres::OperationId id) {
            return Wire::encodePresentationResponse(defaultCancelResponse(instance, id));
        });
    case Operation::PerformPresentationAction: return answerTo(Wire::decodeActionRequest(request), started);
    case Operation::SetPresentationState: return answerTo(Wire::decodeStateChangeRequest(request), started);
    case Operation::ClearAllHighlights:
    case Operation::ResetPresentationState:
        return answerTo(Wire::decodeOperationOptionsRequest(request), started);
    }
    return {};
}

// ---- What an answer or an event changes in the instance -----------------------

void recordStarted(PresentationInstance& instance, Pres::OperationKind kind, std::string_view request,
                   Pres::OperationId id, Pres::OperationStatus status,
                   const std::optional<Pres::PresentationError>& error)
{
    Pres::OperationRecord record;
    record.operationId = id;
    record.operation = kind;
    record.status = status;
    record.error = error;
    if (kind == Pres::OperationKind::PerformPresentationAction) {
        if (const auto action = Wire::decodeActionRequest(request); action.value.has_value()) {
            record.elementId = action.value->elementId;
            record.action = action.value->action;
        }
    }
    instance.lastOperation = std::max(instance.lastOperation, id);
    instance.operations[id] = std::move(record);
}

// Reads a scripted answer as it reads a default one, so both leave the same record behind.
void applyAnswer(PresentationInstance& instance, Operation operation, std::string_view request,
                 std::string_view document)
{
    const auto startedAction = [&](Pres::OperationKind kind) {
        if (const auto decoded = Wire::decodeActionResponse(document); decoded.value.has_value())
            recordStarted(instance, kind, request, decoded.value->operationId, decoded.value->status,
                          decoded.value->error);
    };
    switch (operation) {
    case Operation::NegotiatePresentationVersion: {
        const auto decoded = Wire::decodeNegotiateResponse(document);
        instance.negotiated = decoded.value.has_value() && decoded.value->result.has_value();
        break;
    }
    case Operation::PerformPresentationAction:
        startedAction(Pres::OperationKind::PerformPresentationAction);
        break;
    case Operation::ClearAllHighlights: startedAction(Pres::OperationKind::ClearAllHighlights); break;
    case Operation::ResetPresentationState: startedAction(Pres::OperationKind::ResetPresentationState); break;
    case Operation::SetPresentationState:
        if (const auto decoded = Wire::decodeStateChangeResponse(document); decoded.value.has_value())
            recordStarted(instance, Pres::OperationKind::SetPresentationState, request, decoded.value->operationId,
                          decoded.value->status, decoded.value->error);
        break;
    default: break; // a query, or the cancel, which changed its record already
    }
}

void applyEvent(PresentationInstance& instance, const Pres::PresentationEvent& event)
{
    if (event.type == Pres::EventType::SchemaChanged) {
        instance.schemaRevision = event.schemaRevision.value_or(instance.schemaRevision);
        instance.schemaGeneration = event.schemaGeneration.value_or(instance.schemaGeneration);
    }
    if (!event.operationId.has_value() || !event.status.has_value())
        return;
    if (const auto found = instance.operations.find(*event.operationId); found != instance.operations.end()) {
        found->second.status = *event.status;
        found->second.error = event.error;
    }
}

// A valid request of each operation, for selfCheck, which starts operation 1 first.
[[nodiscard]] std::string sampleRequest(Operation operation)
{
    switch (operation) {
    case Operation::NegotiatePresentationVersion:
        return Wire::encodePresentationRequest(Pres::VersionRange{.min = Pres::kApiVersion, .max = Pres::kApiVersion});
    case Operation::PerformPresentationAction: {
        Pres::ActionRequest request;
        request.elementId = std::string(kControlId);
        request.action = Pres::ActionType::Highlight;
        return Wire::encodePresentationRequest(request);
    }
    case Operation::SetPresentationState: {
        Pres::StateChangeRequest request;
        request.changes.push_back(Pres::StateChange{
            .elementId = std::string(kPopupId), .property = Pres::StateProperty::Open, .value = true});
        return Wire::encodePresentationRequest(request);
    }
    case Operation::GetOperationStatus:
    case Operation::CancelOperation: return Wire::encodeOperationIdRequest(1);
    default: return Wire::encodeEmptyRequest();
    }
}

} // namespace

struct TestDoublePresentation::Impl {
    std::mutex mutex; // guards everything below; never held while the receiver runs
    std::map<Operation, std::string> script;
    std::vector<Call> calls;
    std::vector<std::string> errors;
    std::size_t callsWhileDelivering = 0;
    bool delivering = false;
    PresentationInstance instance;

    void beginInstance(const void* owner, TestDoublePresentationMode mode)
    {
        const std::scoped_lock lock(mutex);
        instance = PresentationInstance{};
        instance.owner = owner;
        instance.uiThread = std::this_thread::get_id();
        if (mode == TestDoublePresentationMode::RefusesMajor1)
            instance.pluginVersion = Pres::ApiVersion{.major = Pres::kApiVersion.major + 1, .minor = 0};
    }

    void endInstance(const void* owner)
    {
        const std::scoped_lock lock(mutex);
        if (instance.owner == owner)
            instance = PresentationInstance{};
    }

    // The argument checks and the stream protocol are PresentationControllerAdapter's.
    tresult invoke(const Steinberg::char8* name, const Steinberg::char8* request, int32 bytes,
                   Steinberg::IBStream* response)
    {
        if (name == nullptr)
            return Steinberg::kInvalidArgument;
        const Steinberg::FUnknownPtr<Steinberg::ISizeableStream> sizeable(response);
        std::string document;
        {
            const std::scoped_lock lock(mutex);
            calls.push_back(Call{.operation = name, .thread = std::this_thread::get_id()});
            if (delivering)
                ++callsWhileDelivering;
            const std::optional<Operation> operation = Pres::parseWireName<Operation>(name);
            if (!operation.has_value() || bytes < 0 || (request == nullptr && bytes > 0) || !sizeable)
                return Steinberg::kInvalidArgument;
            const std::string_view text =
                request == nullptr ? std::string_view{} : std::string_view(request, static_cast<std::size_t>(bytes));
            const auto scripted = script.find(*operation);
            document = scripted != script.end() ? scripted->second : defaultAnswer(instance, *operation, text);
            applyAnswer(instance, *operation, text, document);
        }
        const auto size = static_cast<int32>(document.size());
        int32 written = 0;
        if (sizeable->setStreamSize(size) != Steinberg::kResultOk ||
            response->write(document.data(), size, &written) != Steinberg::kResultOk || written != size)
            return Steinberg::kInternalError;
        return Steinberg::kResultOk;
    }

    tresult setReceiver(const void* owner, Steinberg::FUnknown* receiver)
    {
        const std::scoped_lock lock(mutex);
        if (instance.owner != owner || std::this_thread::get_id() != instance.uiThread)
            return Steinberg::kResultFalse;
        if (receiver == nullptr) {
            instance.receiver.reset();
            return Steinberg::kResultOk;
        }
        const Steinberg::FUnknownPtr<Pres::IPresentationEventReceiver> typed(receiver);
        if (!typed)
            return Steinberg::kNoInterface;
        instance.receiver = typed;
        return Steinberg::kResultOk;
    }

    // False when the event was refused; the reason is in `errors`.
    bool deliver(const std::string& eventJson)
    {
        Steinberg::IPtr<Pres::IPresentationEventReceiver> receiver;
        std::string document;
        {
            const std::scoped_lock lock(mutex);
            const auto refuse = [this](const std::string& why) {
                errors.push_back("event refused: " + why);
                return false;
            };
            if (!instance.negotiated)
                return refuse("no version is negotiated");
            if (std::this_thread::get_id() != instance.uiThread)
                return refuse("not on the UI thread");
            if (!instance.receiver)
                return refuse("no receiver is registered");
            auto json = nlohmann::ordered_json::parse(eventJson, nullptr, false);
            if (!json.is_object())
                return refuse("the document is no JSON object");
            json["sequence"] = instance.sequence + 1;
            document = json.dump();
            const auto event = Wire::decodePresentationEvent(document);
            if (!event.value.has_value())
                return refuse(problemOf(event));
            ++instance.sequence;
            applyEvent(instance, *event.value);
            receiver = instance.receiver;
            delivering = true;
        }
        receiver->onPresentationEventDocument(document.data(), static_cast<int32>(document.size()));
        const std::scoped_lock lock(mutex);
        delivering = false;
        return true;
    }
};

TestDoublePresentation::TestDoublePresentation() : impl_(std::make_unique<Impl>()) {}

TestDoublePresentation::~TestDoublePresentation() = default;

void TestDoublePresentation::setAnswer(std::string operation, std::string responseJson)
{
    const std::scoped_lock lock(impl_->mutex);
    const std::optional<Operation> known = Pres::parseWireName<Operation>(operation);
    if (!known.has_value()) {
        impl_->errors.push_back("setAnswer: unknown operation " + std::move(operation));
        return;
    }
    if (const std::string problem = responseProblem(*known, responseJson); !problem.empty())
        impl_->errors.push_back(std::string("setAnswer: ").append(operation).append(": ").append(problem));
    impl_->script[*known] = std::move(responseJson);
}

void TestDoublePresentation::plantInvalidAnswer(std::string operation, std::string document)
{
    const std::scoped_lock lock(impl_->mutex);
    const std::optional<Operation> known = Pres::parseWireName<Operation>(operation);
    if (!known.has_value()) {
        impl_->errors.push_back("plantInvalidAnswer: unknown operation " + std::move(operation));
        return;
    }
    impl_->script[*known] = std::move(document);
}

void TestDoublePresentation::sendEvent(const std::string& eventJson)
{
    static_cast<void>(impl_->deliver(eventJson)); // a refusal is in errors()
}

void TestDoublePresentation::sendBurst(std::size_t count)
{
    Pres::ElementState state;
    state.visible = true;
    state.available = true;
    Pres::PresentationEvent event;
    event.type = Pres::EventType::PresentationStateChanged;
    event.elementId = std::string(kControlId);
    event.state = std::move(state);
    const std::string document = Wire::encodePresentationEvent(event);
    for (std::size_t i = 0; i < count; ++i)
        if (!impl_->deliver(document))
            return; // one recorded error, not `count` of them
}

std::vector<TestDoublePresentation::Call> TestDoublePresentation::calls() const
{
    const std::scoped_lock lock(impl_->mutex);
    return impl_->calls;
}

std::size_t TestDoublePresentation::callCount(std::string_view operation) const
{
    const std::scoped_lock lock(impl_->mutex);
    return static_cast<std::size_t>(
        std::ranges::count_if(impl_->calls, [operation](const Call& call) { return call.operation == operation; }));
}

std::size_t TestDoublePresentation::callsDuringDelivery() const
{
    const std::scoped_lock lock(impl_->mutex);
    return impl_->callsWhileDelivering;
}

std::vector<std::string> TestDoublePresentation::errors() const
{
    const std::scoped_lock lock(impl_->mutex);
    return impl_->errors;
}

// The scripted documents went through their decoder in setAnswer, which records a failure in errors().
bool TestDoublePresentation::selfCheck() const
{
    if (!errors().empty())
        return false;
    PresentationInstance instance;
    const std::string start = sampleRequest(Operation::PerformPresentationAction);
    applyAnswer(instance, Operation::PerformPresentationAction, start,
                defaultAnswer(instance, Operation::PerformPresentationAction, start));
    return std::ranges::all_of(Pres::WireNameTable<Operation>::kNames, [&instance](std::string_view name) {
        const std::optional<Operation> operation = Pres::parseWireName<Operation>(name);
        return operation.has_value() &&
               responseProblem(*operation, defaultAnswer(instance, *operation, sampleRequest(*operation))).empty();
    });
}

// ------------------------------------------------------------------------------
// The recorded data and the hooks
// ------------------------------------------------------------------------------

struct TestDoubleHandle::State {
    explicit State(const TestDoubleOptions& o)
        : options(o), blocks(kMaxBlocks), points(kMaxPoints), events(kMaxEvents), latency(o.latencySamples),
          midiMapping(o.midiMapping.value_or(std::vector<TestDoubleAssignment>{})), params(o.params)
    {
    }

    const TestDoubleOptions options;

    // Sized here, written only by process() (one audio thread), each count published with release after its element.
    std::vector<TestDoubleBlockRecord> blocks;
    std::vector<ReceivedPoint> points;
    std::vector<ReceivedEvent> events;
    std::atomic<std::uint64_t> processCalls{0};
    std::atomic<std::size_t> blocksRecorded{0};
    std::atomic<std::size_t> pointsRecorded{0};
    std::atomic<std::size_t> eventsRecorded{0};

    std::atomic<std::uint32_t> latency;
    std::atomic<TestDoubleController*> controller{nullptr}; // the initialized controller, else nullptr

    // performEditFromProcessOnce: armed by the test, taken by the next process().
    std::atomic<bool> editArmed{false};
    std::atomic<ParamID> editId{0};
    std::atomic<double> editValue{0.0};

    std::mutex titlesMutex;
    std::map<ParamID, std::u16string> titles; // renameParameter's titles

    std::atomic<std::int32_t> componentValue{0};          // options.componentState: the processor's state
    std::atomic<bool> failSetComponentState{false};       // failNextSetComponentState, taken by the next call

    // The handle's lock (specs/krate-demo-phase25 plan §3.16): the four members below, and the controller's parameters.
    // Never taken by process().
    std::mutex tablesMutex;
    std::vector<TestDoubleAssignment> midiMapping; // answered only with options.midiMapping
    std::vector<TestDoubleParam> params;
    std::uint64_t paramsRevision = 0; // raised by setParams; each controller then takes the new list at its next call
    std::vector<TestDoubleMidiCall> midiCalls;

    TestDoublePresentation presentation;
};

// ------------------------------------------------------------------------------
// TestDoubleController
// ------------------------------------------------------------------------------

class TestDoubleController final : public Steinberg::Vst::EditController,
                                   public Pres::IPresentationTransport,
                                   public Steinberg::Vst::IMidiMapping,
                                   public Steinberg::Vst::IUnitInfo {
public:
    explicit TestDoubleController(std::shared_ptr<TestDoubleHandle> handle) : handle_(std::move(handle)) {}

    static Steinberg::FUnknown* create(void* context)
    {
        return static_cast<Steinberg::Vst::IEditController*>(new TestDoubleController(handleFrom(context)));
    }

    tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override
    {
        const tresult result = EditController::initialize(context);
        if (result != Steinberg::kResultOk)
            return result;
        {
            const std::scoped_lock lock(handle_->state_->tablesMutex);
            fillParametersLocked();
        }
        presentation().beginInstance(this, handle_->state_->options.presentation);
        handle_->state_->controller.store(this, std::memory_order_release);
        return Steinberg::kResultOk;
    }

    tresult PLUGIN_API terminate() override
    {
        TestDoubleController* self = this;
        handle_->state_->controller.compare_exchange_strong(self, nullptr, std::memory_order_acq_rel);
        presentation().endInstance(this);
        return EditController::terminate();
    }

    int32 PLUGIN_API getParameterCount() override
    {
        const std::scoped_lock lock(handle_->state_->tablesMutex);
        refreshParametersLocked();
        return EditController::getParameterCount();
    }

    ParamValue PLUGIN_API getParamNormalized(ParamID tag) override
    {
        const std::scoped_lock lock(handle_->state_->tablesMutex);
        refreshParametersLocked();
        return EditController::getParamNormalized(tag);
    }

    tresult PLUGIN_API setParamNormalized(ParamID tag, ParamValue value) override
    {
        const std::scoped_lock lock(handle_->state_->tablesMutex);
        refreshParametersLocked();
        return EditController::setParamNormalized(tag, value);
    }

    // The SDK's info, with the title renameParameter set (kParamTitlesChanged, SC-037).
    tresult PLUGIN_API getParameterInfo(int32 paramIndex, Steinberg::Vst::ParameterInfo& info) override
    {
        TestDoubleHandle::State& state = *handle_->state_;
        {
            const std::scoped_lock lock(state.tablesMutex);
            refreshParametersLocked();
            const tresult result = EditController::getParameterInfo(paramIndex, info);
            if (result != Steinberg::kResultOk)
                return result;
        }
        const std::scoped_lock lock(state.titlesMutex);
        if (const auto renamed = state.titles.find(info.id); renamed != state.titles.end()) {
            const std::size_t length = std::min<std::size_t>(renamed->second.size(), 127);
            std::copy_n(renamed->second.data(), length, info.title);
            info.title[length] = 0;
        }
        return Steinberg::kResultOk;
    }

    // "<id>:<value>" (DS15), so a value change always changes the string.
    tresult PLUGIN_API getParamStringByValue(ParamID tag, ParamValue valueNormalized,
                                             Steinberg::Vst::String128 string) override
    {
        {
            const std::scoped_lock lock(handle_->state_->tablesMutex);
            refreshParametersLocked();
            if (parameters.getParameter(tag) == nullptr)
                return Steinberg::kResultFalse;
        }
        char text[64] = {};
        std::snprintf(text, sizeof(text), "%u:%.6f", static_cast<unsigned>(tag), valueNormalized);
        std::size_t i = 0;
        for (; i < 127 && text[i] != 0; ++i)
            string[i] = static_cast<Steinberg::Vst::TChar>(text[i]);
        string[i] = 0;
        return Steinberg::kResultOk;
    }

    // failNextSetComponentState: one kResultFalse, then the SDK's answer again (FR-062's rollback case).
    tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) override
    {
        if (handle_->state_->failSetComponentState.exchange(false, std::memory_order_acq_rel))
            return Steinberg::kResultFalse;
        return EditController::setComponentState(state);
    }

    // IPresentationTransport is there only when the options ask for it, so Absent is a plugin without the API; the same
    // holds for IMidiMapping (options.midiMapping) and IUnitInfo (options.unitByBus).
    tresult PLUGIN_API queryInterface(const Steinberg::TUID interfaceId, void** obj) override
    {
        const TestDoubleOptions& options = handle_->state_->options;
        if (obj != nullptr && options.presentation != TestDoublePresentationMode::Absent &&
            Steinberg::FUnknownPrivate::iidEqual(interfaceId, Pres::IPresentationTransport::iid)) {
            addRef();
            *obj = static_cast<Pres::IPresentationTransport*>(this);
            return Steinberg::kResultOk;
        }
        if (obj != nullptr && options.midiMapping.has_value() &&
            Steinberg::FUnknownPrivate::iidEqual(interfaceId, Steinberg::Vst::IMidiMapping::iid)) {
            addRef();
            *obj = static_cast<Steinberg::Vst::IMidiMapping*>(this);
            return Steinberg::kResultOk;
        }
        if (obj != nullptr && options.unitByBus.has_value() &&
            Steinberg::FUnknownPrivate::iidEqual(interfaceId, Steinberg::Vst::IUnitInfo::iid)) {
            addRef();
            *obj = static_cast<Steinberg::Vst::IUnitInfo*>(this);
            return Steinberg::kResultOk;
        }
        return EditController::queryInterface(interfaceId, obj);
    }
    DELEGATE_REFCOUNT(EditController)

    tresult PLUGIN_API invokePresentationOperation(const Steinberg::char8* operationName,
                                                   const Steinberg::char8* request, int32 requestBytes,
                                                   Steinberg::IBStream* response) override
    {
        return presentation().invoke(operationName, request, requestBytes, response);
    }

    tresult PLUGIN_API setPresentationEventReceiver(Steinberg::FUnknown* receiver) override
    {
        return presentation().setReceiver(this, receiver);
    }

    // IMidiMapping: the scripted table, event input bus 0 only.
    tresult PLUGIN_API getMidiControllerAssignment(int32 busIndex, Steinberg::int16 channel,
                                                   Steinberg::Vst::CtrlNumber midiControllerNumber,
                                                   ParamID& id) override
    {
        TestDoubleHandle::State& state = *handle_->state_;
        const std::scoped_lock lock(state.tablesMutex);
        recordMidiCallLocked("getMidiControllerAssignment");
        const auto found = std::ranges::find_if(state.midiMapping, [&](const TestDoubleAssignment& entry) {
            return busIndex == 0 && entry.channel == channel && entry.controller == midiControllerNumber;
        });
        if (found == state.midiMapping.end())
            return Steinberg::kResultFalse;
        id = found->id;
        return Steinberg::kResultTrue;
    }

    // IUnitInfo: getUnitByBus answers the scripted table; the rest answers for a plugin without units or program lists.
    tresult PLUGIN_API getUnitByBus(Steinberg::Vst::MediaType type, Steinberg::Vst::BusDirection dir, int32 busIndex,
                                    int32 channel, Steinberg::Vst::UnitID& unitId) override
    {
        recordMidiCall("getUnitByBus");
        const std::optional<std::vector<TestDoubleUnit>>& units = handle_->state_->options.unitByBus;
        if (!units.has_value() || type != Steinberg::Vst::kEvent || dir != Steinberg::Vst::kInput || busIndex != 0)
            return Steinberg::kResultFalse;
        const auto found = std::ranges::find(*units, channel, &TestDoubleUnit::channel);
        if (found == units->end())
            return Steinberg::kResultFalse;
        unitId = found->unit;
        return Steinberg::kResultTrue;
    }
    int32 PLUGIN_API getUnitCount() override
    {
        recordMidiCall("getUnitCount");
        return 0;
    }
    tresult PLUGIN_API getUnitInfo(int32 /*unitIndex*/, Steinberg::Vst::UnitInfo& /*info*/) override
    {
        recordMidiCall("getUnitInfo");
        return Steinberg::kResultFalse;
    }
    int32 PLUGIN_API getProgramListCount() override
    {
        recordMidiCall("getProgramListCount");
        return 0;
    }
    tresult PLUGIN_API getProgramListInfo(int32 /*listIndex*/, Steinberg::Vst::ProgramListInfo& /*info*/) override
    {
        recordMidiCall("getProgramListInfo");
        return Steinberg::kResultFalse;
    }
    tresult PLUGIN_API getProgramName(Steinberg::Vst::ProgramListID /*listId*/, int32 /*programIndex*/,
                                      Steinberg::Vst::String128 /*name*/) override
    {
        recordMidiCall("getProgramName");
        return Steinberg::kResultFalse;
    }
    tresult PLUGIN_API getProgramInfo(Steinberg::Vst::ProgramListID /*listId*/, int32 /*programIndex*/,
                                      Steinberg::Vst::CString /*attributeId*/,
                                      Steinberg::Vst::String128 /*attributeValue*/) override
    {
        recordMidiCall("getProgramInfo");
        return Steinberg::kResultFalse;
    }
    tresult PLUGIN_API hasProgramPitchNames(Steinberg::Vst::ProgramListID /*listId*/, int32 /*programIndex*/) override
    {
        recordMidiCall("hasProgramPitchNames");
        return Steinberg::kResultFalse;
    }
    tresult PLUGIN_API getProgramPitchName(Steinberg::Vst::ProgramListID /*listId*/, int32 /*programIndex*/,
                                           Steinberg::int16 /*midiPitch*/, Steinberg::Vst::String128 /*name*/) override
    {
        recordMidiCall("getProgramPitchName");
        return Steinberg::kResultFalse;
    }
    Steinberg::Vst::UnitID PLUGIN_API getSelectedUnit() override
    {
        recordMidiCall("getSelectedUnit");
        return Steinberg::Vst::kRootUnitId;
    }
    tresult PLUGIN_API selectUnit(Steinberg::Vst::UnitID /*unitId*/) override
    {
        recordMidiCall("selectUnit");
        return Steinberg::kResultFalse;
    }
    tresult PLUGIN_API setUnitProgramData(int32 /*listOrUnitId*/, int32 /*programIndex*/,
                                          Steinberg::IBStream* /*data*/) override
    {
        recordMidiCall("setUnitProgramData");
        return Steinberg::kResultFalse;
    }

    void restartFromTest(int32 flags)
    {
        if (componentHandler)
            componentHandler->restartComponent(flags);
    }

private:
    [[nodiscard]] TestDoublePresentation::Impl& presentation() const { return *handle_->state_->presentation.impl_; }

    void recordMidiCallLocked(const char* name) // under tablesMutex
    {
        handle_->state_->midiCalls.push_back({.name = name, .role = sync::thisThreadRole()});
    }
    void recordMidiCall(const char* name)
    {
        const std::scoped_lock lock(handle_->state_->tablesMutex);
        recordMidiCallLocked(name);
    }

    // Under tablesMutex: `parameters` from the handle's list. An ID that was there before keeps its value.
    void fillParametersLocked()
    {
        const TestDoubleHandle::State& state = *handle_->state_;
        std::map<ParamID, ParamValue> values;
        for (int32 i = 0; i < parameters.getParameterCount(); ++i) {
            const Steinberg::Vst::Parameter* parameter = parameters.getParameterByIndex(i);
            values[parameter->getInfo().id] = parameter->getNormalized();
        }
        parameters.removeAll();
        for (const TestDoubleParam& param : state.params) {
            Steinberg::Vst::Parameter* added =
                parameters.addParameter(param.title.c_str(), nullptr, param.stepCount, param.defaultValue, param.flags,
                                        static_cast<int32>(param.id), param.unitId);
            if (const auto kept = values.find(param.id); kept != values.end())
                added->setNormalized(kept->second);
        }
        paramsRevision_ = state.paramsRevision;
    }

    // Under tablesMutex: setParams' new list, taken by the first call that reads the parameters after it.
    void refreshParametersLocked()
    {
        if (paramsRevision_ != handle_->state_->paramsRevision)
            fillParametersLocked();
    }

    std::shared_ptr<TestDoubleHandle> handle_;
    std::uint64_t paramsRevision_ = 0; // under tablesMutex: the list `parameters` holds
};

// ------------------------------------------------------------------------------
// TestDoubleProcessor
// ------------------------------------------------------------------------------

class TestDoubleProcessor final : public Steinberg::Vst::AudioEffect {
public:
    explicit TestDoubleProcessor(std::shared_ptr<TestDoubleHandle> handle) : handle_(std::move(handle))
    {
        setControllerClass(kControllerClass);
    }

    static Steinberg::FUnknown* create(void* context)
    {
        return static_cast<Steinberg::Vst::IAudioProcessor*>(new TestDoubleProcessor(handleFrom(context)));
    }

    tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override
    {
        const tresult result = AudioEffect::initialize(context);
        if (result != Steinberg::kResultOk)
            return result;
        const TestDoubleOptions& options = handle_->state_->options;
        if (options.audioInput)
            addAudioInput(STR16("Audio In"), Steinberg::Vst::SpeakerArr::kStereo);
        addAudioOutput(STR16("Audio Out"), Steinberg::Vst::SpeakerArr::kStereo);
        if (options.eventInput)
            addEventInput(STR16("Event In"), 16);
        return Steinberg::kResultOk;
    }

    // options.componentState: one little-endian int32 (componentValue); else the SDK's kNotImplemented.
    tresult PLUGIN_API getState(Steinberg::IBStream* stream) override
    {
        const TestDoubleHandle::State& state = *handle_->state_;
        if (!state.options.componentState)
            return AudioEffect::getState(stream);
        if (stream == nullptr)
            return Steinberg::kInvalidArgument;
        Steinberg::IBStreamer streamer(stream, kLittleEndian);
        return streamer.writeInt32(state.componentValue.load(std::memory_order_relaxed)) ? Steinberg::kResultOk
                                                                                         : Steinberg::kResultFalse;
    }

    tresult PLUGIN_API setState(Steinberg::IBStream* stream) override
    {
        TestDoubleHandle::State& state = *handle_->state_;
        if (!state.options.componentState)
            return AudioEffect::setState(stream);
        if (stream == nullptr)
            return Steinberg::kInvalidArgument;
        Steinberg::IBStreamer streamer(stream, kLittleEndian);
        Steinberg::int32 value = 0;
        if (!streamer.readInt32(value))
            return Steinberg::kResultFalse;
        state.componentValue.store(value, std::memory_order_relaxed);
        return Steinberg::kResultOk;
    }

    uint32 PLUGIN_API getTailSamples() override { return handle_->state_->options.tailSamples; }
    uint32 PLUGIN_API getLatencySamples() override
    {
        return handle_->state_->latency.load(std::memory_order_relaxed);
    }

    // No allocation, no lock: element stores into the pre-sized arrays, then a release store of the count.
    tresult PLUGIN_API process(Steinberg::Vst::ProcessData& data) override
    {
        TestDoubleHandle::State& state = *handle_->state_;
        const std::uint64_t call = state.processCalls.fetch_add(1, std::memory_order_relaxed);
        const bool samples32 = data.symbolicSampleSize == Steinberg::Vst::kSample32;

        TestDoubleBlockRecord record{};
        if (data.processContext != nullptr)
            record.context = *data.processContext;
        if (data.numInputs > 0 && data.inputs != nullptr) {
            const Steinberg::Vst::AudioBusBuffers& input = data.inputs[0];
            record.inputSilenceFlags = static_cast<std::uint32_t>(input.silenceFlags);
            if (samples32 && input.channelBuffers32 != nullptr) {
                for (int32 c = 0; c < input.numChannels; ++c) {
                    const float* channel = input.channelBuffers32[c];
                    if (channel == nullptr)
                        continue;
                    for (int32 i = 0; i < data.numSamples; ++i)
                        record.inputMaxAbs = std::max(record.inputMaxAbs, std::abs(channel[i]));
                }
            }
        }

        if (Steinberg::Vst::IParameterChanges* changes = data.inputParameterChanges; changes != nullptr) {
            const int32 queues = changes->getParameterCount();
            for (int32 q = 0; q < queues; ++q) {
                Steinberg::Vst::IParamValueQueue* queue = changes->getParameterData(q);
                if (queue == nullptr)
                    continue;
                const ParamID id = queue->getParameterId();
                const int32 count = queue->getPointCount();
                for (int32 p = 0; p < count; ++p) {
                    int32 offset = 0;
                    ParamValue value = 0.0;
                    if (queue->getPoint(p, offset, value) != Steinberg::kResultOk)
                        continue;
                    ++record.pointCount;
                    const std::size_t at = state.pointsRecorded.load(std::memory_order_relaxed);
                    if (at < TestDoubleHandle::kMaxPoints) {
                        state.points[at] = {.block = call, .id = id, .sampleOffset = offset, .value = value};
                        state.pointsRecorded.store(at + 1, std::memory_order_release);
                    }
                }
            }
        }

        if (Steinberg::Vst::IEventList* events = data.inputEvents; events != nullptr) {
            const int32 count = events->getEventCount();
            for (int32 e = 0; e < count; ++e) {
                Steinberg::Vst::Event event{};
                if (events->getEvent(e, event) != Steinberg::kResultOk)
                    continue;
                ++record.eventCount;
                const std::size_t at = state.eventsRecorded.load(std::memory_order_relaxed);
                if (at < TestDoubleHandle::kMaxEvents) {
                    state.events[at] = {.block = call, .event = event};
                    state.eventsRecorded.store(at + 1, std::memory_order_release);
                }
            }
        }

        // Silent output on every bus.
        for (int32 b = 0; b < data.numOutputs && data.outputs != nullptr; ++b) {
            Steinberg::Vst::AudioBusBuffers& output = data.outputs[b];
            if (samples32 && output.channelBuffers32 != nullptr) {
                for (int32 c = 0; c < output.numChannels; ++c)
                    if (float* channel = output.channelBuffers32[c]; channel != nullptr)
                        std::fill_n(channel, data.numSamples, 0.0f);
            }
            output.silenceFlags = output.numChannels >= 64 ? ~std::uint64_t{0}
                                                           : (std::uint64_t{1} << output.numChannels) - 1;
        }

        // performEditFromProcessOnce: a handler call from the audio thread, as a misbehaving plugin makes (FR-061).
        if (state.editArmed.exchange(false, std::memory_order_acq_rel)) {
            if (TestDoubleController* controller = state.controller.load(std::memory_order_acquire))
                controller->performEdit(state.editId.load(std::memory_order_relaxed),
                                        state.editValue.load(std::memory_order_relaxed));
        }

        if (call < TestDoubleHandle::kMaxBlocks) {
            state.blocks[call] = record;
            state.blocksRecorded.store(call + 1, std::memory_order_release);
        }
        return Steinberg::kResultOk;
    }

private:
    std::shared_ptr<TestDoubleHandle> handle_;
};

// ------------------------------------------------------------------------------
// TestDoubleHandle
// ------------------------------------------------------------------------------

TestDoubleHandle::TestDoubleHandle(const TestDoubleOptions& options) : state_(std::make_unique<State>(options)) {}

TestDoubleHandle::~TestDoubleHandle() = default;

std::size_t TestDoubleHandle::blocks() const noexcept
{
    return state_->blocksRecorded.load(std::memory_order_acquire);
}

TestDoubleBlockRecord TestDoubleHandle::block(std::size_t index) const
{
    if (index >= blocks())
        return TestDoubleBlockRecord{};
    return state_->blocks[index];
}

std::vector<TestDoubleHandle::ReceivedPoint> TestDoubleHandle::points() const
{
    const std::size_t count = state_->pointsRecorded.load(std::memory_order_acquire);
    const auto first = state_->points.begin();
    return {first, first + static_cast<std::ptrdiff_t>(count)};
}

std::vector<TestDoubleHandle::ReceivedEvent> TestDoubleHandle::events() const
{
    const std::size_t count = state_->eventsRecorded.load(std::memory_order_acquire);
    const auto first = state_->events.begin();
    return {first, first + static_cast<std::ptrdiff_t>(count)};
}

void TestDoubleHandle::performEditFromProcessOnce(Steinberg::Vst::ParamID id, double value)
{
    state_->editId.store(id, std::memory_order_relaxed);
    state_->editValue.store(value, std::memory_order_relaxed);
    state_->editArmed.store(true, std::memory_order_release);
}

void TestDoubleHandle::performEditFromOwnThread(Steinberg::Vst::ParamID id, double value)
{
    TestDoubleController* controller = state_->controller.load(std::memory_order_acquire);
    if (controller == nullptr)
        return;
    // The thread holds a reference for the call; joined before returning, so the call has happened when this returns.
    std::thread caller([keep = Steinberg::IPtr<TestDoubleController>(controller), id, value] {
        keep->performEdit(id, value);
    });
    caller.join();
}

void TestDoubleHandle::restart(Steinberg::int32 flags)
{
    if (TestDoubleController* controller = state_->controller.load(std::memory_order_acquire))
        controller->restartFromTest(flags);
}

void TestDoubleHandle::renameParameter(Steinberg::Vst::ParamID id, std::u16string title)
{
    const std::scoped_lock lock(state_->titlesMutex);
    state_->titles[id] = std::move(title);
}

void TestDoubleHandle::setLatency(std::uint32_t samples)
{
    state_->latency.store(samples, std::memory_order_relaxed);
}

void TestDoubleHandle::setValue(Steinberg::Vst::ParamID id, double value)
{
    if (TestDoubleController* controller = state_->controller.load(std::memory_order_acquire))
        controller->setParamNormalized(id, value);
}

void TestDoubleHandle::setComponentValue(std::int32_t value)
{
    state_->componentValue.store(value, std::memory_order_relaxed);
}

void TestDoubleHandle::failNextSetComponentState()
{
    state_->failSetComponentState.store(true, std::memory_order_release);
}

void TestDoubleHandle::setMidiMapping(std::vector<TestDoubleAssignment> table)
{
    const std::scoped_lock lock(state_->tablesMutex);
    state_->midiMapping = std::move(table);
}

void TestDoubleHandle::setParams(std::vector<TestDoubleParam> params)
{
    const std::scoped_lock lock(state_->tablesMutex);
    state_->params = std::move(params);
    ++state_->paramsRevision;
}

std::vector<TestDoubleMidiCall> TestDoubleHandle::midiCalls() const
{
    const std::scoped_lock lock(state_->tablesMutex);
    return state_->midiCalls;
}

TestDoublePresentation& TestDoubleHandle::presentation() noexcept
{
    return state_->presentation;
}

// ------------------------------------------------------------------------------
// The factory
// ------------------------------------------------------------------------------

VST3::Hosting::PluginFactory makeTestDoubleFactory(const TestDoubleOptions& options,
                                                   std::shared_ptr<TestDoubleHandle>& out)
{
    out = std::make_shared<TestDoubleHandle>(options);
    const Steinberg::PFactoryInfo info("Krate Audio Test Double", "", "", Steinberg::PFactoryInfo::kNoFlags);
    auto* factory = new TestDoubleFactory(info, out);
    // The SDK's reference-counted pattern: owned() adopts the one reference new returned (smartpointer.h).
    const Steinberg::IPtr<Steinberg::IPluginFactory> adopted =
        Steinberg::owned(static_cast<Steinberg::IPluginFactory*>(factory));

    // One or two audio-module classes (FR-003, DS15), one controller class they share.
    const Steinberg::FUID* processorClasses[] = {&kProcessorClassA, &kProcessorClassB};
    const char* processorNames[] = {"Krate Demo Test Double A", "Krate Demo Test Double B"};
    const int classes = std::clamp(options.classCount, 1, 2);
    for (int i = 0; i < classes; ++i) {
        const Steinberg::PClassInfo2 processor(processorClasses[i]->toTUID(), Steinberg::PClassInfo::kManyInstances,
                                               kVstAudioEffectClass, processorNames[i], 0, "Fx", "Krate Audio",
                                               "0.1.0", kVstVersionString);
        factory->registerClass(&processor, &TestDoubleProcessor::create, factory->createContext());
    }
    const Steinberg::PClassInfo2 controller(kControllerClass.toTUID(), Steinberg::PClassInfo::kManyInstances,
                                            kVstComponentControllerClass, "Krate Demo Test Double Controller", 0, "",
                                            "Krate Audio", "0.1.0", kVstVersionString);
    factory->registerClass(&controller, &TestDoubleController::create, factory->createContext());
    return VST3::Hosting::PluginFactory(adopted);
}

} // namespace Krate::DemoHost::Test
