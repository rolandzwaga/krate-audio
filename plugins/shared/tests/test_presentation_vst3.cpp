// ==============================================================================
// Krate Demo Phase 3: the Presentation API's VST3 transport (the [presentation][vst3] cases of shared_tests)
// ==============================================================================
// Plan: specs/krate-demo-phase3/plan.md section 7.2 (every row), sections 3.2, 3.7 and PD3 to PD5, PD8; task T060.
// The cases cover the wire codec (plugins/shared/src/presentation/presentation_wire_codec.h) against the wire
// fixtures under KRATE_PRESENTATION_WIRE_DIR, the IIDs of the two transport interfaces, the plugin-side
// PresentationControllerAdapter driven with a counting test provider and counting test streams, the pre-sized
// PresentationResponseStream, and the host-side PresentationHostAdapter against a plain EditControllerEx1.
// Compiled only in a Windows presentation build (plugins/shared/tests/CMakeLists.txt, FR-111). Pure ASCII.
// ==============================================================================

#include "presentation/presentation_contract.h"
#include "presentation/presentation_wire_codec.h"
#include "presentation/vst3/presentation_controller_adapter.h"
#include "presentation/vst3/presentation_host_adapter.h"
#include "presentation/vst3/presentation_response_stream.h"
#include "presentation/vst3/presentation_transport.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/base/ibstream.h"
#include "public.sdk/source/vst/vsteditcontroller.h"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <variant>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

#ifndef KRATE_PRESENTATION_WIRE_DIR
#error "KRATE_PRESENTATION_WIRE_DIR must come from plugins/shared/tests/CMakeLists.txt"
#endif

using namespace Krate::Plugins::Presentation;
namespace Wire = Krate::Plugins::Presentation::Wire;
using nlohmann::json;
using Steinberg::int32;
using Steinberg::int64;
using Steinberg::tresult;
using Steinberg::uint32;

namespace {

// A std::optional the case requires. bugprone-unchecked-optional-access cannot see that a failed REQUIRE ends the case
// (the throw comes from a handler the analysis does not follow); the second check is one it follows and never fires.
template <class T>
[[nodiscard]] const T& requireValue(const std::optional<T>& value) {
    REQUIRE(value.has_value());
    if (!value.has_value())
        throw std::logic_error("requireValue: REQUIRE did not end the case");
    return *value;
}
template <class T>
void requireValue(const std::optional<T>&& value) = delete;   // a temporary would leave the reference dangling

// ------------------------------------------------------------------------------
// Files
// ------------------------------------------------------------------------------

std::filesystem::path wirePath(std::string_view relative) {
    return std::filesystem::path(KRATE_PRESENTATION_WIRE_DIR) / std::filesystem::path(relative);
}

// The raw text of a file: never parsed here, so a fixture such as the literal 1e999 reaches the decoder unchanged.
std::string readText(const std::filesystem::path& path) {
    INFO("wire file: " << path.string());
    std::ifstream in(path, std::ios::binary);
    REQUIRE(in.is_open());
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

// The regular files of a directory, sorted by name.
std::vector<std::filesystem::path> regularFiles(const std::filesystem::path& directory) {
    INFO("wire directory: " << directory.string());
    REQUIRE(std::filesystem::is_directory(directory));
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::directory_iterator(directory)) {
        if (entry.is_regular_file()) {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

// ------------------------------------------------------------------------------
// Codec table: one decoder (and its re-encoder) per wire document kind
// ------------------------------------------------------------------------------

struct DecodeOutcome {
    bool decoded = false;
    std::optional<PresentationError> error;
    std::string reencoded;   // set when decoded
};
using CodecFn = std::function<DecodeOutcome(std::string_view)>;

template <typename Decode, typename Encode>
CodecFn makeCodec(Decode decode, Encode encode) {
    return [decode, encode](std::string_view text) {
        DecodeOutcome outcome;
        auto decoded = decode(text);
        outcome.error = decoded.error;
        if (decoded.value.has_value()) {
            outcome.decoded = true;
            outcome.reencoded = encode(*decoded.value);
        }
        return outcome;
    };
}

// Keyed "<stem>/request", "<stem>/response" or "event".
const std::map<std::string, CodecFn>& wireCodecs() {
    static const std::map<std::string, CodecFn> codecs = [] {
        const auto request = [](const auto& value) { return Wire::encodePresentationRequest(value); };
        const auto response = [](const auto& value) { return Wire::encodePresentationResponse(value); };
        const auto empty = [](const std::monostate&) { return Wire::encodeEmptyRequest(); };
        const auto operationId = [](OperationId id) { return Wire::encodeOperationIdRequest(id); };
        std::map<std::string, CodecFn> table;
        table["negotiate-presentation-version/request"] = makeCodec(&Wire::decodeNegotiateRequest, request);
        table["get-presentation-capabilities/request"] = makeCodec(&Wire::decodeEmptyRequest, empty);
        table["get-lifecycle-status/request"] = makeCodec(&Wire::decodeEmptyRequest, empty);
        table["get-presentation-schema/request"] = makeCodec(&Wire::decodeEmptyRequest, empty);
        table["get-presentation-state/request"] = makeCodec(&Wire::decodeStateQueryRequest, request);
        table["perform-presentation-action/request"] = makeCodec(&Wire::decodeActionRequest, request);
        table["set-presentation-state/request"] = makeCodec(&Wire::decodeStateChangeRequest, request);
        table["get-operation-status/request"] = makeCodec(&Wire::decodeOperationIdRequest, operationId);
        table["cancel-operation/request"] = makeCodec(&Wire::decodeOperationIdRequest, operationId);
        table["clear-all-highlights/request"] = makeCodec(&Wire::decodeOperationOptionsRequest, request);
        table["reset-presentation-state/request"] = makeCodec(&Wire::decodeOperationOptionsRequest, request);

        table["negotiate-presentation-version/response"] = makeCodec(&Wire::decodeNegotiateResponse, response);
        table["get-presentation-capabilities/response"] = makeCodec(&Wire::decodeCapabilitiesResponse, response);
        table["get-lifecycle-status/response"] = makeCodec(&Wire::decodeLifecycleResponse, response);
        table["get-presentation-schema/response"] = makeCodec(&Wire::decodeSchemaResponse, response);
        table["get-presentation-state/response"] = makeCodec(&Wire::decodeStateResponse, response);
        table["perform-presentation-action/response"] = makeCodec(&Wire::decodeActionResponse, response);
        table["set-presentation-state/response"] = makeCodec(&Wire::decodeStateChangeResponse, response);
        table["get-operation-status/response"] = makeCodec(&Wire::decodeOperationStatusResponse, response);
        table["cancel-operation/response"] = makeCodec(&Wire::decodeCancelResponse, response);
        table["clear-all-highlights/response"] = makeCodec(&Wire::decodeActionResponse, response);
        table["reset-presentation-state/response"] = makeCodec(&Wire::decodeActionResponse, response);

        table["event"] = makeCodec(&Wire::decodePresentationEvent,
                                   [](const PresentationEvent& event) { return Wire::encodePresentationEvent(event); });
        return table;
    }();
    return codecs;
}

// "event.<type>.json" -> "event"; "<stem>.request[.<variant>].json" -> "<stem>/request" (and so for responses).
std::string codecKeyForFileName(const std::string& name) {
    if (name.starts_with("event.")) {
        return "event";
    }
    const std::size_t first = name.find('.');
    const std::size_t second = name.find('.', first + 1);
    if (first == std::string::npos || second == std::string::npos) {
        return {};
    }
    return name.substr(0, first) + "/" + name.substr(first + 1, second - first - 1);
}

// "<stem>#/$defs/request" -> "<stem>/request" (plan 3.8, the index.json "schema" column).
std::string codecKeyForSchemaRef(const std::string& schemaRef) {
    const std::size_t hash = schemaRef.find('#');
    const std::size_t slash = schemaRef.rfind('/');
    if (hash == std::string::npos || slash == std::string::npos || slash < hash) {
        return {};
    }
    const std::string stem = schemaRef.substr(0, hash);
    return stem == "event" ? std::string("event") : stem + "/" + schemaRef.substr(slash + 1);
}

bool isResponseKey(const std::string& key) {
    const std::string_view suffix = "/response";
    return key.size() > suffix.size() && key.ends_with(suffix);
}

// ------------------------------------------------------------------------------
// One schema-valid request document per operation (FR-104's eleven names)
// ------------------------------------------------------------------------------

struct OperationRequest {
    PresentationOperation operation;
    std::string_view request;
};

constexpr std::array<OperationRequest, 11> kOperationRequests{{
    {.operation = PresentationOperation::NegotiatePresentationVersion,
     .request = R"({"min":{"major":0,"minor":0},"max":{"major":9,"minor":9}})"},
    {.operation = PresentationOperation::GetPresentationCapabilities, .request = "{}"},
    {.operation = PresentationOperation::GetLifecycleStatus, .request = "{}"},
    {.operation = PresentationOperation::GetPresentationSchema, .request = "{}"},
    {.operation = PresentationOperation::GetPresentationState, .request = R"({"elementIds":["main.oscillator_tab"]})"},
    {.operation = PresentationOperation::PerformPresentationAction, .request = R"({"elementId":"main.oscillator_tab","action":"select"})"},
    {.operation = PresentationOperation::SetPresentationState,
     .request = R"({"changes":[{"elementId":"main.oscillator_tab","property":"selected","value":true}]})"},
    {.operation = PresentationOperation::GetOperationStatus, .request = R"({"operationId":1})"},
    {.operation = PresentationOperation::CancelOperation, .request = R"({"operationId":1})"},
    {.operation = PresentationOperation::ClearAllHighlights, .request = "{}"},
    {.operation = PresentationOperation::ResetPresentationState, .request = "{}"},
}};

// "negotiate_presentation_version" -> "negotiate-presentation-version".
std::string stemOfOperation(PresentationOperation operation) {
    std::string stem(toWireName(operation));
    std::replace(stem.begin(), stem.end(), '_', '-');
    return stem;
}

std::optional<std::string_view> validRequestForStem(const std::string& stem) {
    for (const auto& entry : kOperationRequests) {
        if (stemOfOperation(entry.operation) == stem) {
            return entry.request;
        }
    }
    return std::nullopt;
}

// ------------------------------------------------------------------------------
// Counting test provider
// ------------------------------------------------------------------------------

class PresentationCountingProvider final : public IPresentationProvider {
public:
    [[nodiscard]] std::size_t callsOf(PresentationOperation operation) const noexcept {
        return calls_[static_cast<std::size_t>(operation)];
    }
    [[nodiscard]] std::size_t totalCalls() const noexcept {
        std::size_t total = 0;
        for (const std::size_t callCount : calls_) {
            total += callCount;
        }
        return total;
    }
    [[nodiscard]] const std::optional<StateQuery>& lastStateQuery() const noexcept { return lastStateQuery_; }

    // Emits one event to the registered sink, on the calling thread (the tests' UI thread).
    void emitSelectedTabChanged(std::uint64_t sequence) {
        if (sink_ == nullptr) {
            return;
        }
        PresentationEvent event;
        event.type = EventType::SelectedTabChanged;
        event.sequence = sequence;
        event.elementId = "main.oscillator_tab";
        sink_->onPresentationEvent(event);
    }

    NegotiateResponse negotiatePresentationVersion(const VersionRange& /*offered*/) noexcept override {
        count(PresentationOperation::NegotiatePresentationVersion);
        NegotiateResponse response;
        response.result = kApiVersion;
        return response;
    }
    CapabilitiesResponse getPresentationCapabilities() noexcept override {
        count(PresentationOperation::GetPresentationCapabilities);
        PresentationCapabilities capabilities;
        capabilities.pluginId = "test_plugin";
        CapabilitiesResponse response;
        response.result = capabilities;
        return response;
    }
    LifecycleResponse getLifecycleStatus() noexcept override {
        count(PresentationOperation::GetLifecycleStatus);
        LifecycleResponse response;
        response.result = LifecycleStatus{};
        return response;
    }
    SchemaResponse getPresentationSchema() noexcept override {
        count(PresentationOperation::GetPresentationSchema);
        PresentationSchema schema;
        schema.pluginId = "test_plugin";
        SchemaResponse response;
        response.result = schema;
        return response;
    }
    StateResponse getPresentationState(const StateQuery& query) noexcept override {
        count(PresentationOperation::GetPresentationState);
        lastStateQuery_ = query;
        StateResponse response;
        response.result = StateReport{};
        return response;
    }
    OperationStatusResponse getOperationStatus(OperationId operationId) noexcept override {
        count(PresentationOperation::GetOperationStatus);
        OperationRecord record;
        record.operationId = operationId;
        record.status = OperationStatus::Completed;
        OperationStatusResponse response;
        response.result = record;
        return response;
    }
    ActionResponse performPresentationAction(const ActionRequest& /*request*/) noexcept override {
        count(PresentationOperation::PerformPresentationAction);
        return acceptedAction();
    }
    StateChangeResponse setPresentationState(const StateChangeRequest& /*request*/) noexcept override {
        count(PresentationOperation::SetPresentationState);
        StateChangeResponse response;
        response.operationId = 1;
        response.status = OperationStatus::Accepted;
        return response;
    }
    CancelResponse cancelOperation(OperationId operationId) noexcept override {
        count(PresentationOperation::CancelOperation);
        CancelResult result;
        result.operationId = operationId;
        result.status = OperationStatus::Cancelled;
        CancelResponse response;
        response.result = result;
        return response;
    }
    ActionResponse clearAllHighlights(const OperationOptions& /*options*/) noexcept override {
        count(PresentationOperation::ClearAllHighlights);
        return acceptedAction();
    }
    ActionResponse resetPresentationState(const OperationOptions& /*options*/) noexcept override {
        count(PresentationOperation::ResetPresentationState);
        return acceptedAction();
    }
    void setPresentationEventSink(IPresentationEventSink* sink) noexcept override { sink_ = sink; }

private:
    void count(PresentationOperation operation) noexcept { ++calls_[static_cast<std::size_t>(operation)]; }
    static ActionResponse acceptedAction() noexcept {
        ActionResponse response;
        response.operationId = 1;
        response.status = OperationStatus::Accepted;
        return response;
    }

    std::array<std::size_t, 11> calls_{};
    std::optional<StateQuery> lastStateQuery_;
    IPresentationEventSink* sink_ = nullptr;
};

// The controller's registration of the adapter as the provider's sink (plan 3.2: "setPresentationEventSink(&adapter)
// on the UI thread in initialize"). IPresentationEventSink is a private base of the frozen adapter header, so the
// pointer is formed with the C-style cast, the one standard conversion to an inaccessible unambiguous base
// ([expr.cast]/4).
void registerAdapterAsSink(IPresentationProvider& provider, PresentationControllerAdapter& adapter) {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-cstyle-cast): private base of the frozen adapter; see above
    auto* sink = (IPresentationEventSink*)&adapter;
    provider.setPresentationEventSink(sink);
}

// The provider and the adapter as a controller holds them; the calling thread is the UI thread.
struct AdapterRig {
    PresentationCountingProvider provider;
    PresentationControllerAdapter adapter{provider};
    AdapterRig() {
        adapter.setUiThread(std::this_thread::get_id());
        registerAdapterAsSink(provider, adapter);
    }
};

tresult invokeOperation(PresentationControllerAdapter& adapter, const char* name, std::string_view request,
                        Steinberg::IBStream* response) {
    return adapter.invokePresentationOperation(name, request.data(), static_cast<int32>(request.size()), response);
}

// ------------------------------------------------------------------------------
// Counting test streams. Both live on the stack: addRef / release count but never delete.
// ------------------------------------------------------------------------------

// Implements IBStream only: its queryInterface answers kNoInterface for ISizeableStream::iid.
class PresentationIbStreamOnly final : public Steinberg::IBStream {
public:
    tresult PLUGIN_API queryInterface(const Steinberg::TUID requested, void** obj) override {
        if (Steinberg::FUnknownPrivate::iidEqual(requested, Steinberg::FUnknown::iid) ||
            Steinberg::FUnknownPrivate::iidEqual(requested, Steinberg::IBStream::iid)) {
            addRef();
            *obj = static_cast<Steinberg::IBStream*>(this);
            return Steinberg::kResultOk;
        }
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return ++refCount_; }
    uint32 PLUGIN_API release() override { return --refCount_; }

    tresult PLUGIN_API read(void* /*buffer*/, int32 /*numBytes*/, int32* numBytesRead) override {
        if (numBytesRead != nullptr) {
            *numBytesRead = 0;
        }
        return Steinberg::kResultFalse;
    }
    tresult PLUGIN_API write(void* /*buffer*/, int32 numBytes, int32* numBytesWritten) override {
        ++writeCalls_;
        if (numBytesWritten != nullptr) {
            *numBytesWritten = numBytes;
        }
        return Steinberg::kResultOk;
    }
    tresult PLUGIN_API seek(int64 /*pos*/, int32 /*mode*/, int64* result) override {
        if (result != nullptr) {
            *result = 0;
        }
        return Steinberg::kResultOk;
    }
    tresult PLUGIN_API tell(int64* pos) override {
        if (pos != nullptr) {
            *pos = 0;
        }
        return Steinberg::kResultOk;
    }

    [[nodiscard]] std::size_t writeCalls() const noexcept { return writeCalls_; }

private:
    std::atomic<uint32> refCount_{1};
    std::size_t writeCalls_ = 0;
};

// Implements IBStream and ISizeableStream and records every call except addRef / release, in order:
// "queryInterface:<name>", "read:<n>", "write:<n>", "seek:<pos>", "tell", "getStreamSize", "setStreamSize:<n>".
class PresentationRecordingStream final : public Steinberg::IBStream, public Steinberg::ISizeableStream {
public:
    tresult PLUGIN_API queryInterface(const Steinberg::TUID requested, void** obj) override {
        if (Steinberg::FUnknownPrivate::iidEqual(requested, Steinberg::ISizeableStream::iid)) {
            calls_.emplace_back("queryInterface:ISizeableStream");
            addRef();
            *obj = static_cast<Steinberg::ISizeableStream*>(this);
            return Steinberg::kResultOk;
        }
        if (Steinberg::FUnknownPrivate::iidEqual(requested, Steinberg::IBStream::iid)) {
            calls_.emplace_back("queryInterface:IBStream");
            addRef();
            *obj = static_cast<Steinberg::IBStream*>(this);
            return Steinberg::kResultOk;
        }
        if (Steinberg::FUnknownPrivate::iidEqual(requested, Steinberg::FUnknown::iid)) {
            calls_.emplace_back("queryInterface:FUnknown");
            addRef();
            *obj = static_cast<Steinberg::IBStream*>(this);
            return Steinberg::kResultOk;
        }
        calls_.emplace_back("queryInterface:other");
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return ++refCount_; }
    uint32 PLUGIN_API release() override { return --refCount_; }

    tresult PLUGIN_API read(void* /*buffer*/, int32 numBytes, int32* numBytesRead) override {
        calls_.push_back("read:" + std::to_string(numBytes));
        if (numBytesRead != nullptr) {
            *numBytesRead = 0;
        }
        return Steinberg::kResultFalse;
    }
    tresult PLUGIN_API write(void* buffer, int32 numBytes, int32* numBytesWritten) override {
        calls_.push_back("write:" + std::to_string(numBytes));
        ++writeCalls_;
        if (numBytesWritten != nullptr) {
            *numBytesWritten = 0;
        }
        if (writeAnswer != Steinberg::kResultOk) {
            return writeAnswer;
        }
        if (buffer == nullptr || numBytes < 0) {
            return Steinberg::kInvalidArgument;
        }
        const auto start = static_cast<std::size_t>(position_);
        const auto count = static_cast<std::size_t>(numBytes);
        if (data_.size() < start + count) {
            data_.resize(start + count);
        }
        std::copy_n(static_cast<const char*>(buffer), count, data_.begin() + static_cast<std::ptrdiff_t>(start));
        position_ += numBytes;
        bytesWritten_ += count;
        if (numBytesWritten != nullptr) {
            *numBytesWritten = numBytes;
        }
        return Steinberg::kResultOk;
    }
    tresult PLUGIN_API seek(int64 pos, int32 mode, int64* result) override {
        calls_.push_back("seek:" + std::to_string(pos));
        int64 target = pos;
        if (mode == Steinberg::IBStream::kIBSeekCur) {
            target = position_ + pos;
        } else if (mode == Steinberg::IBStream::kIBSeekEnd) {
            target = static_cast<int64>(data_.size()) + pos;
        }
        if (target < 0) {
            return Steinberg::kResultFalse;
        }
        position_ = target;
        if (result != nullptr) {
            *result = position_;
        }
        return Steinberg::kResultOk;
    }
    tresult PLUGIN_API tell(int64* pos) override {
        calls_.emplace_back("tell");
        if (pos != nullptr) {
            *pos = position_;
        }
        return Steinberg::kResultOk;
    }
    tresult PLUGIN_API getStreamSize(int64& size) override {
        calls_.emplace_back("getStreamSize");
        size = static_cast<int64>(data_.size());
        return Steinberg::kResultOk;
    }
    tresult PLUGIN_API setStreamSize(int64 size) override {
        calls_.push_back("setStreamSize:" + std::to_string(size));
        ++setStreamSizeCalls_;
        if (setStreamSizeAnswer != Steinberg::kResultOk) {
            return setStreamSizeAnswer;
        }
        if (size < 0) {
            return Steinberg::kInvalidArgument;
        }
        data_.resize(static_cast<std::size_t>(size));
        return Steinberg::kResultOk;
    }

    // What setStreamSize and write answer (kResultOk: they behave as a memory stream).
    tresult setStreamSizeAnswer = Steinberg::kResultOk;
    tresult writeAnswer = Steinberg::kResultOk;

    [[nodiscard]] const std::vector<std::string>& calls() const noexcept { return calls_; }
    [[nodiscard]] const std::string& data() const noexcept { return data_; }
    [[nodiscard]] std::size_t writeCalls() const noexcept { return writeCalls_; }
    [[nodiscard]] std::size_t setStreamSizeCalls() const noexcept { return setStreamSizeCalls_; }
    [[nodiscard]] std::size_t bytesWritten() const noexcept { return bytesWritten_; }

    // The setStreamSize and write calls, in order.
    [[nodiscard]] std::vector<std::string> sizeAndWriteCalls() const {
        std::vector<std::string> filtered;
        for (const auto& call : calls_) {
            if (call.starts_with("setStreamSize:") || call.starts_with("write:")) {
                filtered.push_back(call);
            }
        }
        return filtered;
    }

private:
    std::atomic<uint32> refCount_{1};
    std::vector<std::string> calls_;
    std::string data_;
    int64 position_ = 0;
    std::size_t writeCalls_ = 0;
    std::size_t setStreamSizeCalls_ = 0;
    std::size_t bytesWritten_ = 0;
};

// ------------------------------------------------------------------------------
// Test receivers
// ------------------------------------------------------------------------------

// A host's event receiver: records every document. Lives on the stack; the count starts at 1 (the owner's).
class PresentationTestReceiver final : public IPresentationEventReceiver {
public:
    tresult PLUGIN_API queryInterface(const Steinberg::TUID requested, void** obj) override {
        if (Steinberg::FUnknownPrivate::iidEqual(requested, Steinberg::FUnknown::iid) ||
            Steinberg::FUnknownPrivate::iidEqual(requested, IPresentationEventReceiver::iid)) {
            addRef();
            *obj = static_cast<IPresentationEventReceiver*>(this);
            return Steinberg::kResultOk;
        }
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return ++refCount_; }
    uint32 PLUGIN_API release() override { return --refCount_; }

    void PLUGIN_API onPresentationEventDocument(const Steinberg::char8* document, int32 bytes) override {
        documents_.emplace_back(document == nullptr || bytes < 0
                                    ? std::string{}
                                    : std::string(document, static_cast<std::size_t>(bytes)));
    }

    [[nodiscard]] const std::vector<std::string>& documents() const noexcept { return documents_; }
    [[nodiscard]] uint32 refCount() const noexcept { return refCount_.load(); }

private:
    std::atomic<uint32> refCount_{1};
    std::vector<std::string> documents_;
};

// An FUnknown that is not an IPresentationEventReceiver (another major's receiver, plan 3.2).
class PresentationForeignUnknown final : public Steinberg::FUnknown {
public:
    tresult PLUGIN_API queryInterface(const Steinberg::TUID requested, void** obj) override {
        if (Steinberg::FUnknownPrivate::iidEqual(requested, Steinberg::FUnknown::iid)) {
            addRef();
            *obj = static_cast<Steinberg::FUnknown*>(this);
            return Steinberg::kResultOk;
        }
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return ++refCount_; }
    uint32 PLUGIN_API release() override { return --refCount_; }

    [[nodiscard]] uint32 refCount() const noexcept { return refCount_.load(); }

private:
    std::atomic<uint32> refCount_{1};
};

// The document's "type" and "sequence", or nullopt when it does not parse.
std::optional<std::pair<std::string, std::uint64_t>> eventTypeAndSequence(const std::string& document) {
    const json parsed = json::parse(document, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object() || !parsed.contains("type") || !parsed.contains("sequence") ||
        !parsed["type"].is_string() || !parsed["sequence"].is_number_unsigned()) {
        return std::nullopt;
    }
    return std::make_pair(parsed["type"].get<std::string>(), parsed["sequence"].get<std::uint64_t>());
}

// The contract error document of a transport answer: its error code, or "" when the document is not one.
std::string errorCodeOfDocument(const std::string& document) {
    const json parsed = json::parse(document, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object() || !parsed.contains("error") || !parsed["error"].is_object() ||
        !parsed["error"].contains("code") || !parsed["error"]["code"].is_string()) {
        return {};
    }
    return parsed["error"]["code"].get<std::string>();
}

std::optional<std::uint32_t> apiMajorOfDocument(const std::string& document) {
    const json parsed = json::parse(document, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object() || !parsed.contains("apiVersion") ||
        !parsed["apiVersion"].is_object() || !parsed["apiVersion"].contains("major") ||
        !parsed["apiVersion"]["major"].is_number_unsigned()) {
        return std::nullopt;
    }
    return parsed["apiVersion"]["major"].get<std::uint32_t>();
}

// ------------------------------------------------------------------------------
// IIDs (PD4)
// ------------------------------------------------------------------------------

// The UUID's bytes read big-endian in groups of four (PD4), derived here independently of the library's helpers.
std::array<std::uint32_t, 4> bigEndianLongs(const std::array<std::uint8_t, 16>& uuid) {
    std::array<std::uint32_t, 4> longs{};
    for (std::size_t i = 0; i < 4; ++i) {
        longs[i] = (static_cast<std::uint32_t>(uuid[i * 4]) << 24) |
                   (static_cast<std::uint32_t>(uuid[i * 4 + 1]) << 16) |
                   (static_cast<std::uint32_t>(uuid[i * 4 + 2]) << 8) | static_cast<std::uint32_t>(uuid[i * 4 + 3]);
    }
    return longs;
}

// The 16 bytes INLINE_UID stores for the UUID's longs (funknown.h:36-47 with COM_COMPATIBLE, :49-59 without).
std::array<std::uint8_t, 16> expectedTuidBytes(const std::array<std::uint8_t, 16>& uuid) {
#if COM_COMPATIBLE
    return {uuid[3], uuid[2], uuid[1], uuid[0], uuid[5],  uuid[4],  uuid[7],  uuid[6],
            uuid[8], uuid[9], uuid[10], uuid[11], uuid[12], uuid[13], uuid[14], uuid[15]};
#else
    return uuid;
#endif
}

std::array<std::uint8_t, 16> tuidBytes(const Steinberg::FUID& iid) {
    std::array<std::uint8_t, 16> bytes{};
    const Steinberg::TUID& tuid = iid.toTUID();
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        bytes[i] = static_cast<std::uint8_t>(tuid[i]);
    }
    return bytes;
}

std::string hexOf(const std::array<std::uint8_t, 16>& bytes) {
    constexpr std::string_view kDigits = "0123456789abcdef";
    std::string text;
    for (const std::uint8_t byte : bytes) {
        text += kDigits[byte >> 4];
        text += kDigits[byte & 0x0F];
    }
    return text;
}

std::string hexOf(std::uint32_t value) {
    constexpr std::string_view kDigits = "0123456789abcdef";
    std::string text = "0x";
    for (int shift = 28; shift >= 0; shift -= 4) {
        text += kDigits[(value >> static_cast<unsigned>(shift)) & 0x0Fu];
    }
    return text;
}

// Checks one interface's IID against its UUID and prints its P3-14-ROW line (plan 3.12).
void checkIidAgainstUuid(const char* caseName, const char* interfaceName, const Steinberg::FUID& iid,
                         const std::array<std::uint8_t, 16>& uuid, const std::array<std::uint32_t, 4>& helperLongs) {
    const std::array<std::uint32_t, 4> iidLongs{iid.getLong1(), iid.getLong2(), iid.getLong3(), iid.getLong4()};
    const std::array<std::uint32_t, 4> derived = bigEndianLongs(uuid);
    const std::array<std::uint8_t, 16> tuid = tuidBytes(iid);

    const json row = {
        {"entry", "P3-14"},
        {"case", caseName},
        {"interface", interfaceName},
        {"comCompatible", COM_COMPATIBLE != 0},
        {"uuid", hexOf(uuid)},
        {"tuid", hexOf(tuid)},
        {"iidLongs", {hexOf(iidLongs[0]), hexOf(iidLongs[1]), hexOf(iidLongs[2]), hexOf(iidLongs[3])}},
        {"helperLongs",
         {hexOf(helperLongs[0]), hexOf(helperLongs[1]), hexOf(helperLongs[2]), hexOf(helperLongs[3])}},
    };
    std::cout << "P3-14-ROW " << row.dump() << '\n' << std::flush;

    CHECK(helperLongs == derived);       // the library's helper is the PD4 rule over the UUID
    CHECK(iidLongs == helperLongs);      // the DECLARE_CLASS_IID literals are the helper's longs
    CHECK(tuid == expectedTuidBytes(uuid));   // the stored bytes follow this build's INLINE_UID order
}

// ------------------------------------------------------------------------------
// The maximal request (plan 3.2 "Request size bound")
// ------------------------------------------------------------------------------

// A distinct element id of exactly kMaxElementIdLength (128) characters: three 42-character segments of letters only,
// so no digit rule of FR-002 applies; the index is spelled in three base-26 letters (26^3 > 4096).
std::string maximalElementId(std::size_t index) {
    std::string id;
    id.reserve(PresentationLimits::kMaxElementIdLength);
    id += 'k';
    id += static_cast<char>('a' + (index / 676) % 26);
    id += static_cast<char>('a' + (index / 26) % 26);
    id += static_cast<char>('a' + index % 26);
    id.append(38, 'm');
    id += '.';
    id.append(42, 'n');
    id += '.';
    id.append(42, 'p');
    return id;
}

} // namespace

// ==============================================================================
// Codec (FR-024, FR-025)
// ==============================================================================

TEST_CASE("Presentation_CodecRoundTripsValidFixtures", "[presentation][vst3]") {
    const std::vector<std::filesystem::path> files = regularFiles(wirePath("fixtures/valid"));
    REQUIRE_FALSE(files.empty());

    std::size_t count = 0;
    for (const auto& path : files) {
        const std::string name = path.filename().string();
        INFO("fixture: " << name);
        const std::string key = codecKeyForFileName(name);
        const auto codec = wireCodecs().find(key);
        CHECK(codec != wireCodecs().end());   // every file names a decoder
        if (codec == wireCodecs().end()) {
            continue;
        }
        const std::string text = readText(path);
        const DecodeOutcome outcome = codec->second(text);
        if (outcome.error.has_value()) {
            INFO("decode error: " << toWireName(outcome.error->code) << " " << outcome.error->message);
            CHECK_FALSE(outcome.error.has_value());
        }
        CHECK(outcome.decoded);
        if (!outcome.decoded) {
            continue;
        }
        const json original = json::parse(text, nullptr, false);
        const json reencoded = json::parse(outcome.reencoded, nullptr, false);
        REQUIRE_FALSE(original.is_discarded());
        INFO("re-encoded: " << outcome.reencoded);
        CHECK_FALSE(reencoded.is_discarded());
        CHECK(reencoded == original);
        if (!reencoded.is_discarded() && reencoded == original) {
            ++count;
        }
    }
    REQUIRE(count == files.size());
}

TEST_CASE("Presentation_CodecRejectsInvalidFixtures", "[presentation][vst3]") {
    const std::filesystem::path directory = wirePath("fixtures/invalid");
    const json index = json::parse(readText(directory / "index.json"), nullptr, false);
    REQUIRE_FALSE(index.is_discarded());
    REQUIRE(index.is_array());
    REQUIRE_FALSE(index.empty());

    std::set<std::string> indexedFiles;
    std::set<std::string> targetKeys;
    for (const auto& row : index) {
        REQUIRE(row.is_object());
        REQUIRE(row.contains("file"));
        REQUIRE(row.contains("schema"));
        REQUIRE(row.contains("codecError"));
        const std::string file = row["file"].get<std::string>();
        const std::string schemaRef = row["schema"].get<std::string>();
        const std::string codecError = row["codecError"].get<std::string>();
        INFO("invalid fixture: " << file << " (" << schemaRef << ", " << codecError << ")");
        indexedFiles.insert(file);

        const std::string key = codecKeyForSchemaRef(schemaRef);
        const auto codec = wireCodecs().find(key);
        REQUIRE(codec != wireCodecs().end());
        targetKeys.insert(key);

        const DecodeOutcome outcome = codec->second(readText(directory / file));
        CHECK_FALSE(outcome.decoded);
        REQUIRE(outcome.error.has_value());
        if (codecError == "invalid_action_arguments") {
            CHECK_FALSE(isResponseKey(key));   // the plugin decodes requests (plan 3.8)
            CHECK(requireValue(outcome.error).code == ErrorCode::InvalidActionArguments);
        } else {
            CHECK(codecError == "decode");      // the host decodes responses: the decoder's error is enough
            CHECK(isResponseKey(key));
        }
    }

    // Every file of the directory except index.json has a row.
    for (const auto& path : regularFiles(directory)) {
        const std::string name = path.filename().string();
        if (name != "index.json") {
            INFO("unindexed invalid fixture: " << name);
            CHECK(indexedFiles.count(name) == 1);
        }
    }

    // Positive control: every decoder the index targets accepts a valid document, so the rejections above are the
    // decoder's judgement of the invalid shape, not a decoder that refuses everything.
    for (const std::string& key : targetKeys) {
        INFO("positive control for " << key);
        std::optional<std::string> validText;
        if (isResponseKey(key)) {
            const std::string prefix = key.substr(0, key.find('/')) + ".response";
            for (const auto& path : regularFiles(wirePath("fixtures/valid"))) {
                if (path.filename().string().starts_with(prefix)) {
                    validText = readText(path);
                    break;
                }
            }
        } else if (const auto request = validRequestForStem(key.substr(0, key.find('/')))) {
            validText = std::string(*request);
        }
        REQUIRE(validText.has_value());
        CHECK(wireCodecs().at(key)(*validText).decoded);
    }
}

TEST_CASE("Presentation_CodecRejectsOtherMajor", "[presentation][vst3]") {
    // Each response except negotiate_presentation_version, whose schema accepts any major (plan 3.8), is decoded
    // with the major one above and (when kApiVersion.major > 0) one below the plugin's. Written against
    // kApiVersion, so it holds before and after the v1 freeze (T151).
    std::vector<std::uint32_t> otherMajors{kApiVersion.major + 1};
    if constexpr (kApiVersion.major > 0) {
        otherMajors.push_back(kApiVersion.major - 1);
    }

    std::size_t tested = 0;
    for (const auto& path : regularFiles(wirePath("fixtures/valid"))) {
        const std::string name = path.filename().string();
        const std::string key = codecKeyForFileName(name);
        if (!isResponseKey(key) || key == "negotiate-presentation-version/response") {
            continue;
        }
        INFO("response fixture: " << name);
        const CodecFn& codec = wireCodecs().at(key);
        const std::string text = readText(path);
        CHECK(codec(text).decoded);   // positive control: the document as written decodes

        const json original = json::parse(text, nullptr, false);
        REQUIRE_FALSE(original.is_discarded());
        REQUIRE(original.contains("apiVersion"));
        for (const std::uint32_t major : otherMajors) {
            INFO("apiVersion.major = " << major);
            json changed = original;
            changed["apiVersion"]["major"] = major;
            const DecodeOutcome outcome = codec(changed.dump());
            CHECK_FALSE(outcome.decoded);
            CHECK(outcome.error.has_value());
        }
        ++tested;
    }
    REQUIRE(tested > 0);
}

// ==============================================================================
// IIDs (FR-073, FR-019 P3-14)
// ==============================================================================

TEST_CASE("Presentation_TransportIidMatchesUuid", "[presentation][vst3]") {
    checkIidAgainstUuid("Presentation_TransportIidMatchesUuid", "IPresentationTransport",
                        IPresentationTransport::iid, kPresentationInterfaceUuid, presentationIidLongs());
}

TEST_CASE("Presentation_EventReceiverIidMatchesUuid", "[presentation][vst3]") {
    REQUIRE(kPresentationEventReceiverUuid != kPresentationInterfaceUuid);
    const bool sameIid = IPresentationEventReceiver::iid == IPresentationTransport::iid;   // a bool: Catch never
    CHECK_FALSE(sameIid);                                                                // stringifies an FUID
    checkIidAgainstUuid("Presentation_EventReceiverIidMatchesUuid", "IPresentationEventReceiver",
                        IPresentationEventReceiver::iid, kPresentationEventReceiverUuid,
                        presentationReceiverIidLongs());
}

// ==============================================================================
// Plugin-side adapter (FR-020, FR-021, FR-023, FR-085, FR-104, SC-021)
// ==============================================================================

TEST_CASE("Presentation_TransportOperationNames", "[presentation][vst3]") {
    AdapterRig rig;

    // Each of the eleven names reaches its provider method once.
    for (std::size_t i = 0; i < kOperationRequests.size(); ++i) {
        const OperationRequest& entry = kOperationRequests[i];
        const std::string name(toWireName(entry.operation));
        INFO("operation: " << name);
        PresentationRecordingStream stream;
        CHECK(invokeOperation(rig.adapter, name.c_str(), entry.request, &stream) == Steinberg::kResultOk);
        CHECK(rig.provider.callsOf(entry.operation) == 1);
        CHECK(rig.provider.totalCalls() == i + 1);
        CHECK_FALSE(stream.data().empty());
        CHECK(apiMajorOfDocument(stream.data()) == std::optional<std::uint32_t>(kApiVersion.major));
    }
    REQUIRE(rig.provider.totalCalls() == kOperationRequests.size());

    // A name outside the closed set: a transport failure, no provider call, the stream untouched.
    AdapterRig fresh;
    const std::string_view anyRequest = R"({"operationId":1})";
    const std::array<const char*, 5> badNames{"do_something", "", nullptr, "Negotiate_presentation_version",
                                              "cancel_operation "};
    for (const char* badName : badNames) {
        INFO("name: " << (badName == nullptr ? "<null>" : "\"" + std::string(badName) + "\""));
        PresentationRecordingStream stream;
        CHECK(invokeOperation(fresh.adapter, badName, anyRequest, &stream) != Steinberg::kResultOk);
        CHECK(fresh.provider.totalCalls() == 0);
        CHECK(stream.calls().empty());
        CHECK(stream.data().empty());   // stream size 0
    }
}

TEST_CASE("Presentation_TransportArgumentFailures", "[presentation][vst3]") {
    const std::string lifecycle(toWireName(PresentationOperation::GetLifecycleStatus));
    const std::string request = "{}";   // NUL-terminated: data() goes to a char pointer below

    SECTION("a null response stream") {
        AdapterRig rig;
        CHECK(invokeOperation(rig.adapter, lifecycle.c_str(), request, nullptr) == Steinberg::kInvalidArgument);
        CHECK(rig.provider.totalCalls() == 0);
    }
    SECTION("a negative requestBytes") {
        AdapterRig rig;
        PresentationRecordingStream stream;
        CHECK(rig.adapter.invokePresentationOperation(lifecycle.c_str(), request.data(), -1, &stream) ==
              Steinberg::kInvalidArgument);
        CHECK(rig.provider.totalCalls() == 0);
        CHECK(stream.calls().empty());
        CHECK(stream.data().empty());
    }
    SECTION("a null request with requestBytes > 0") {
        AdapterRig rig;
        PresentationRecordingStream stream;
        CHECK(rig.adapter.invokePresentationOperation(lifecycle.c_str(), nullptr, 2, &stream) ==
              Steinberg::kInvalidArgument);
        CHECK(rig.provider.totalCalls() == 0);
        CHECK(stream.calls().empty());
        CHECK(stream.data().empty());
    }
    SECTION("a sizeable stream whose write refuses") {
        AdapterRig rig;
        PresentationRecordingStream stream;
        stream.writeAnswer = Steinberg::kResultFalse;
        CHECK(invokeOperation(rig.adapter, lifecycle.c_str(), request, &stream) == Steinberg::kInternalError);
        CHECK(stream.writeCalls() >= 1);   // the adapter passed the ISizeableStream query and reached the write
    }
    SECTION("setPresentationEventReceiver off the UI thread, and with a foreign FUnknown") {
        PresentationTestReceiver earlier;   // declared before the rig: they outlive the adapter that may hold one
        PresentationTestReceiver later;
        PresentationForeignUnknown foreign;
        AdapterRig rig;
        REQUIRE(rig.adapter.setPresentationEventReceiver(&earlier) == Steinberg::kResultOk);

        tresult offThread = Steinberg::kResultOk;
        std::thread worker(
            [&rig, &later, &offThread] { offThread = rig.adapter.setPresentationEventReceiver(&later); });
        worker.join();
        CHECK(offThread == Steinberg::kResultFalse);
        CHECK(later.refCount() == 1);

        rig.provider.emitSelectedTabChanged(1);
        CHECK(earlier.documents().size() == 1);   // the earlier receiver still receives the next event
        CHECK(later.documents().empty());

        CHECK(rig.adapter.setPresentationEventReceiver(&foreign) == Steinberg::kNoInterface);
        CHECK(foreign.refCount() == 1);
        rig.provider.emitSelectedTabChanged(2);
        CHECK(earlier.documents().size() == 2);   // receiver unchanged
        if (earlier.documents().size() == 2) {
            const auto event = eventTypeAndSequence(earlier.documents()[1]);
            REQUIRE(event.has_value());
            CHECK(requireValue(event).first == "selected_tab_changed");
            CHECK(requireValue(event).second == 2);
        }

        CHECK(rig.adapter.setPresentationEventReceiver(nullptr) == Steinberg::kResultOk);
    }
}

TEST_CASE("Presentation_ResponseStreamPreSized", "[presentation][vst3]") {
    const std::string lifecycle(toWireName(PresentationOperation::GetLifecycleStatus));
    const std::string_view request = "{}";

    SECTION("(a) a stream without ISizeableStream is refused before the provider runs") {
        AdapterRig rig;
        PresentationIbStreamOnly stream;
        CHECK(invokeOperation(rig.adapter, lifecycle.c_str(), request, &stream) == Steinberg::kInvalidArgument);
        CHECK(rig.provider.totalCalls() == 0);
        CHECK(stream.writeCalls() == 0);
    }
    SECTION("(b) PresentationResponseStream refuses a write past its size and never grows") {
        PresentationResponseStream stream;
        constexpr int64 kSize = 8;
        REQUIRE(stream.setStreamSize(kSize) == Steinberg::kResultOk);

        std::string first = "abcde";
        int32 written = -1;
        REQUIRE(stream.write(first.data(), 5, &written) == Steinberg::kResultOk);
        CHECK(written == 5);

        std::string past = "fghi";   // bytes 5 to 8: one past the end
        CHECK(stream.write(past.data(), 4, nullptr) == Steinberg::kResultFalse);
        int64 size = -1;
        REQUIRE(stream.getStreamSize(size) == Steinberg::kResultOk);
        CHECK(size == kSize);                                   // no growth
        CHECK(stream.bytes().compare(0, 5, "abcde") == 0);
        CHECK(stream.bytes().find('f') == std::string::npos);   // nothing of the refused write
        int64 position = -1;
        REQUIRE(stream.tell(&position) == Steinberg::kResultOk);
        CHECK(position == 5);

        std::string fits = "fgh";   // ends exactly at byte n
        CHECK(stream.write(fits.data(), 3, nullptr) == Steinberg::kResultOk);
        CHECK(stream.bytes() == "abcdefgh");
        REQUIRE(stream.getStreamSize(size) == Steinberg::kResultOk);
        CHECK(size == kSize);
    }
    SECTION("(c) one setStreamSize with the document's length before the first write; the document arrives whole") {
        AdapterRig rig;
        PresentationRecordingStream stream;
        REQUIRE(invokeOperation(rig.adapter, lifecycle.c_str(), request, &stream) == Steinberg::kResultOk);
        CHECK(rig.provider.callsOf(PresentationOperation::GetLifecycleStatus) == 1);

        const std::vector<std::string> ordered = stream.sizeAndWriteCalls();
        REQUIRE(ordered.size() >= 2);
        CHECK(stream.setStreamSizeCalls() == 1);
        CHECK(ordered.front() == "setStreamSize:" + std::to_string(stream.data().size()));
        CHECK(stream.bytesWritten() == stream.data().size());
        const json document = json::parse(stream.data(), nullptr, false);
        CHECK_FALSE(document.is_discarded());
        CHECK(apiMajorOfDocument(stream.data()) == std::optional<std::uint32_t>(kApiVersion.major));
    }
    SECTION("(d) setStreamSize answering kOutOfMemory is kInternalError with no write") {
        AdapterRig rig;
        PresentationRecordingStream stream;
        stream.setStreamSizeAnswer = Steinberg::kOutOfMemory;
        CHECK(invokeOperation(rig.adapter, lifecycle.c_str(), request, &stream) == Steinberg::kInternalError);
        CHECK(rig.provider.callsOf(PresentationOperation::GetLifecycleStatus) == 1);   // the provider has run (3.7)
        CHECK(stream.setStreamSizeCalls() == 1);
        CHECK(stream.writeCalls() == 0);
    }
}

TEST_CASE("Presentation_TransportRejectsOversize", "[presentation][vst3]") {
    AdapterRig rig;
    // A schema-valid request padded with insignificant whitespace to one byte over the bound: only the size refuses it.
    std::string request = R"({"elementId":"main.oscillator_tab","action":"select")";
    request.append(PresentationLimits::kMaxRequestBytes + 1 - request.size() - 1, ' ');
    request += '}';
    REQUIRE(request.size() == PresentationLimits::kMaxRequestBytes + 1);

    const std::string name(toWireName(PresentationOperation::PerformPresentationAction));
    PresentationResponseStream stream;
    REQUIRE(invokeOperation(rig.adapter, name.c_str(), request, &stream) == Steinberg::kResultOk);
    CHECK(rig.provider.totalCalls() == 0);
    CHECK(errorCodeOfDocument(stream.bytes()) == "invalid_action_arguments");
    CHECK(apiMajorOfDocument(stream.bytes()) == std::optional<std::uint32_t>(kApiVersion.major));
}

TEST_CASE("Presentation_TransportAnswersMaximalRequest", "[presentation][vst3]") {
    AdapterRig rig;
    constexpr std::size_t kIds = PresentationLimits::kMaxStateQueryElements;
    std::vector<std::string> ids;
    ids.reserve(kIds);
    std::string request = R"({"elementIds":[)";
    for (std::size_t i = 0; i < kIds; ++i) {
        ids.push_back(maximalElementId(i));
        REQUIRE(ids.back().size() == PresentationLimits::kMaxElementIdLength);
        REQUIRE(isValidElementId(ids.back()));
        if (i > 0) {
            request += ',';
        }
        request += '"';
        request += ids.back();
        request += '"';
    }
    request += "]}";
    REQUIRE(std::set<std::string>(ids.begin(), ids.end()).size() == kIds);   // distinct
    REQUIRE(request.size() >= 500000);                                     // really at the field bounds
    REQUIRE(request.size() <= PresentationLimits::kMaxRequestBytes);

    const std::string name(toWireName(PresentationOperation::GetPresentationState));
    PresentationResponseStream stream;
    REQUIRE(invokeOperation(rig.adapter, name.c_str(), request, &stream) == Steinberg::kResultOk);
    CHECK(rig.provider.callsOf(PresentationOperation::GetPresentationState) == 1);
    CHECK(rig.provider.totalCalls() == 1);
    REQUIRE(rig.provider.lastStateQuery().has_value());
    REQUIRE(requireValue(rig.provider.lastStateQuery()).elementIds.has_value());
    const std::vector<std::string>& received = *requireValue(rig.provider.lastStateQuery()).elementIds;
    REQUIRE(received.size() == kIds);
    CHECK(received.front() == ids.front());
    CHECK(received.back() == ids.back());

    const json document = json::parse(stream.bytes(), nullptr, false);
    REQUIRE_FALSE(document.is_discarded());
    CHECK(document.contains("apiVersion"));
    CHECK(document.contains("state"));
    CHECK_FALSE(document.contains("error"));
}

TEST_CASE("Presentation_TransportMalformedRequestIsDocument", "[presentation][vst3]") {
    const std::string name(toWireName(PresentationOperation::PerformPresentationAction));
    const std::array<std::string_view, 2> malformed{R"({"elementId":"main.oscillator_tab","action":)",
                                                    "not json at all"};
    for (const std::string_view request : malformed) {
        INFO("request: " << request);
        AdapterRig rig;
        PresentationResponseStream stream;
        REQUIRE(invokeOperation(rig.adapter, name.c_str(), request, &stream) == Steinberg::kResultOk);
        CHECK(rig.provider.totalCalls() == 0);
        CHECK(errorCodeOfDocument(stream.bytes()) == "invalid_action_arguments");
    }
}

// ==============================================================================
// Host-side adapter (FR-026)
// ==============================================================================

TEST_CASE("Presentation_HostAdapterNotSupported", "[presentation][vst3]") {
    const Steinberg::IPtr<Steinberg::Vst::EditControllerEx1> controller =
        Steinberg::owned(new Steinberg::Vst::EditControllerEx1());

    // The controller really lacks the interface.
    void* queried = nullptr;
    REQUIRE(controller->queryInterface(IPresentationTransport::iid, &queried) == Steinberg::kNoInterface);
    REQUIRE(queried == nullptr);

    PresentationHostAdapter host(controller.get());
    REQUIRE_FALSE(host.supported());

    const auto expectNotSupported = [](const auto& result) {
        CHECK_FALSE(result.response.has_value());
        REQUIRE(result.failure.has_value());
        CHECK(*result.failure == PresentationHostAdapter::HostCallError::NotSupported);
    };
    expectNotSupported(host.negotiatePresentationVersion(VersionRange{.min = {.major = 0, .minor = 0}, .max = {.major = 9, .minor = 9}}));
    expectNotSupported(host.getPresentationCapabilities());
    expectNotSupported(host.getLifecycleStatus());
    expectNotSupported(host.getPresentationSchema());
    expectNotSupported(host.getPresentationState(StateQuery{}));
    ActionRequest action;
    action.elementId = "main.oscillator_tab";
    expectNotSupported(host.performPresentationAction(action));
    StateChangeRequest change;
    change.changes.push_back(StateChange{.elementId = "main.oscillator_tab", .property = StateProperty::Selected, .value = true});
    expectNotSupported(host.setPresentationState(change));
    expectNotSupported(host.getOperationStatus(1));
    expectNotSupported(host.cancelOperation(1));
    expectNotSupported(host.clearAllHighlights(OperationOptions{}));
    expectNotSupported(host.resetPresentationState(OperationOptions{}));
    expectNotSupported(host.invokeRaw(toWireName(PresentationOperation::GetLifecycleStatus), "{}"));

    bool called = false;
    CHECK(host.setEventCallback([&called](std::string_view) { called = true; }) != Steinberg::kResultOk);
    CHECK_FALSE(called);
}

// ==============================================================================
// Event bridge (FR-023)
// ==============================================================================

TEST_CASE("Presentation_EventReceiverClearedNeverCalled", "[presentation][vst3]") {
    PresentationTestReceiver receiver;   // declared before the rig: it outlives the adapter
    AdapterRig rig;

    REQUIRE(rig.adapter.setPresentationEventReceiver(&receiver) == Steinberg::kResultOk);
    CHECK(receiver.refCount() == 2);   // the adapter holds one reference (plan 3.2)
    rig.provider.emitSelectedTabChanged(1);
    REQUIRE(receiver.documents().size() == 1);
    const auto event = eventTypeAndSequence(receiver.documents().front());
    REQUIRE(event.has_value());
    CHECK(requireValue(event).first == "selected_tab_changed");
    CHECK(requireValue(event).second == 1);

    REQUIRE(rig.adapter.setPresentationEventReceiver(nullptr) == Steinberg::kResultOk);
    CHECK(receiver.refCount() == 1);   // released on clear
    rig.provider.emitSelectedTabChanged(2);
    rig.provider.emitSelectedTabChanged(3);
    CHECK(receiver.documents().size() == 1);   // a later event reaches no receiver
}

}} // namespace KRATE_UNITY_ID
