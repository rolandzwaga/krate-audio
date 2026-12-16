// Krate Demo fixture tests: transport candidate (c), the transport interface answered by the editor's IPlugView
// (specs/krate-demo-phase3 tasks.md T033; plan §3.5 row (c) and "View lifetime (FR-016)"; FR-013, FR-014, FR-016,
// SC-013). One case measures FR-014's eight checks and FR-016's four view-lifetime rows, prints one P3-01-ROW line per
// row, and REQUIREs that every row was measured and at least one failed. Deleted by T040 after its copy to
// specs/krate-demo/probes/records/P3-01/candidates/ (FR-106).
//
// arrivalThread: the candidate's entry points are synchronous virtual calls, so each runs on the thread that made it;
// the case records that thread at every call site (the view object of (c) is file-local to the candidate and has no
// accessor, fixture_candidate_view.h being frozen).

#include "fixture_test_support.h"

#include "fixture_candidate_transport.h"

#include "editor_lifecycle_harness.h"
#include "presentation/presentation_contract.h"

#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "public.sdk/source/vst/hosting/connectionproxy.h"
#include "public.sdk/source/vst/vsteditcontroller.h"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <future>
#include <iomanip>
#include <iostream>
#include <latch>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace Krate::DemoFixture::Test {

using namespace Steinberg;
using Json = nlohmann::json;

namespace {

constexpr std::string_view kNegotiateRequest = R"({"min":{"major":0,"minor":0},"max":{"major":9,"minor":9}})";
constexpr std::string_view kEmptyRequest = "{}";
constexpr std::string_view kSelectAboutRequest = R"({"elementId":"main.about_tab","action":"select"})";
constexpr std::string_view kSelectControlsRequest = R"({"elementId":"main.controls_tab","action":"select"})";
constexpr std::string_view kStateRequest = R"({"elementIds":["main.controls_tab","main.about_tab"]})";
constexpr std::string_view kOperationRequest = R"({"operationId":1})";
constexpr auto kHangGuard = std::chrono::seconds{10};   // FR-014 check 5: a hang guard, not a timing bar
constexpr std::size_t kDocumentExcerpt = 240;
constexpr std::size_t kExpectedRows = 12;              // FR-014 checks 1 to 8, FR-016 rows 1 to 4

struct EditorIndependentOperation {
    std::string_view name;
    std::string_view request;
};

// The six editor-independent operations (spec.md:172; plan.md §7.4, the SC-019 list).
constexpr std::array<EditorIndependentOperation, 6> kEditorIndependent{{
    {.name = "negotiate_presentation_version", .request = kNegotiateRequest},
    {.name = "get_presentation_capabilities", .request = kEmptyRequest},
    {.name = "get_lifecycle_status", .request = kEmptyRequest},
    {.name = "get_presentation_schema", .request = kEmptyRequest},
    {.name = "get_operation_status", .request = kOperationRequest},
    {.name = "cancel_operation", .request = kOperationRequest},
}};

// A std::string-backed IBStream for one response document. Stack-owned by the call that passes it: the reference
// count is kept for the interface's sake and never deletes.
class CandidateCResponseStream final : public IBStream {
public:
    CandidateCResponseStream() = default;
    CandidateCResponseStream(const CandidateCResponseStream&) = delete;
    CandidateCResponseStream& operator=(const CandidateCResponseStream&) = delete;
    CandidateCResponseStream(CandidateCResponseStream&&) = delete;
    CandidateCResponseStream& operator=(CandidateCResponseStream&&) = delete;
    ~CandidateCResponseStream() = default;

    tresult PLUGIN_API queryInterface(const TUID iid, void** obj) override {
        if (obj == nullptr)
            return kInvalidArgument;
        if (FUnknownPrivate::iidEqual(iid, FUnknown::iid) || FUnknownPrivate::iidEqual(iid, IBStream::iid)) {
            addRef();
            *obj = static_cast<IBStream*>(this);
            return kResultOk;
        }
        *obj = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return ++refCount_; }
    uint32 PLUGIN_API release() override { return --refCount_; }

    tresult PLUGIN_API read(void* buffer, int32 numBytes, int32* numBytesRead) override {
        if (buffer == nullptr || numBytes < 0)
            return kInvalidArgument;
        const auto available = static_cast<std::int64_t>(data_.size()) - position_;
        const auto count = std::max<std::int64_t>(0, std::min<std::int64_t>(numBytes, available));
        if (count > 0)
            std::memcpy(buffer, data_.data() + position_, static_cast<std::size_t>(count));
        position_ += count;
        if (numBytesRead != nullptr)
            *numBytesRead = static_cast<int32>(count);
        return kResultOk;
    }

    tresult PLUGIN_API write(void* buffer, int32 numBytes, int32* numBytesWritten) override {
        if (numBytes < 0 || (buffer == nullptr && numBytes > 0))
            return kInvalidArgument;
        const auto end = static_cast<std::size_t>(position_) + static_cast<std::size_t>(numBytes);
        if (end > data_.size())
            data_.resize(end);
        if (numBytes > 0)
            std::memcpy(data_.data() + position_, buffer, static_cast<std::size_t>(numBytes));
        position_ = static_cast<std::int64_t>(end);
        if (numBytesWritten != nullptr)
            *numBytesWritten = numBytes;
        return kResultOk;
    }

    tresult PLUGIN_API seek(int64 pos, int32 mode, int64* result) override {
        std::int64_t target = 0;
        if (mode == IBStream::kIBSeekSet)
            target = pos;
        else if (mode == IBStream::kIBSeekCur)
            target = position_ + pos;
        else if (mode == IBStream::kIBSeekEnd)
            target = static_cast<std::int64_t>(data_.size()) + pos;
        else
            return kInvalidArgument;
        if (target < 0)
            return kInvalidArgument;
        position_ = target;
        if (result != nullptr)
            *result = position_;
        return kResultOk;
    }

    tresult PLUGIN_API tell(int64* pos) override {
        if (pos == nullptr)
            return kInvalidArgument;
        *pos = position_;
        return kResultOk;
    }

    [[nodiscard]] const std::string& document() const { return data_; }

private:
    std::string data_;
    std::int64_t position_ = 0;
    uint32 refCount_ = 1;
};

std::string resultName(tresult result) {
    switch (result) {
    case kResultOk:
        return "kResultOk";
    case kResultFalse:
        return "kResultFalse";
    case kNoInterface:
        return "kNoInterface";
    case kInvalidArgument:
        return "kInvalidArgument";
    case kNotImplemented:
        return "kNotImplemented";
    case kInternalError:
        return "kInternalError";
    case kNotInitialized:
        return "kNotInitialized";
    default:
        break;
    }
    std::ostringstream text;
    text << "0x" << std::hex << std::setw(8) << std::setfill('0') << static_cast<std::uint32_t>(result);
    return text.str();
}

std::string excerpt(const std::string& document) {
    if (document.empty())
        return "<empty>";
    if (document.size() <= kDocumentExcerpt)
        return document;
    return document.substr(0, kDocumentExcerpt) + "...";
}

struct CallReply {
    tresult result = kResultFalse;
    std::string document;
};

std::string describe(const CallReply& reply) {
    return resultName(reply.result) + " document=" + excerpt(reply.document);
}

// One call through the candidate on the calling thread, which is appended to `arrivals`.
CallReply callTransport(IFixtureCandidateTransport& transport, std::string_view operation, std::string_view request,
                        std::vector<std::thread::id>& arrivals) {
    CandidateCResponseStream response;
    const std::string name(operation);
    arrivals.push_back(std::this_thread::get_id());
    const tresult result = transport.invokeCandidateOperation(name.c_str(), request.data(),
                                                              static_cast<int32>(request.size()), &response);
    return CallReply{.result = result, .document = response.document()};
}

Json parseDocument(const std::string& document) {
    return Json::parse(document, nullptr, false);   // discarded (not an object) on a parse error
}

bool answered(const CallReply& reply) {
    const Json doc = parseDocument(reply.document);
    return reply.result == kResultOk && doc.is_object() && doc.contains("apiVersion");
}

std::optional<std::uint64_t> unsignedMember(const Json& object, const char* name) {
    if (!object.is_object())
        return std::nullopt;
    const auto it = object.find(name);
    if (it == object.end() || !it->is_number_unsigned())
        return std::nullopt;
    return it->get<std::uint64_t>();
}

std::string stringMember(const Json& object, const char* name) {
    if (!object.is_object())
        return {};
    const auto it = object.find(name);
    if (it == object.end() || !it->is_string())
        return {};
    return it->get<std::string>();
}

std::optional<std::uint64_t> resultMajor(const Json& doc) {
    if (!doc.is_object())
        return std::nullopt;
    const auto it = doc.find("result");
    if (it == doc.end())
        return std::nullopt;
    return unsignedMember(*it, "major");
}

// A mutating answer: accepted or pending, with an operation id.
std::optional<std::uint64_t> acceptedOperationId(const CallReply& reply) {
    const Json doc = parseDocument(reply.document);
    if (reply.result != kResultOk || !doc.is_object())
        return std::nullopt;
    const auto status = doc.find("status");
    if (status == doc.end() || !status->is_string())
        return std::nullopt;
    const auto text = status->get<std::string>();
    if (text != "accepted" && text != "pending")
        return std::nullopt;
    return unsignedMember(doc, "operationId");
}

std::string idText(const std::optional<std::uint64_t>& id) {
    return id ? std::to_string(*id) : std::string("none");
}

struct TransportQuery {
    tresult result = kResultFalse;
    bool outNull = true;
    IPtr<IFixtureCandidateTransport> transport;
};

// The host's discovery of (c): queryInterface for the transport IID on an IPlugView.
TransportQuery queryTransport(IPlugView* view) {
    TransportQuery query;
    if (view == nullptr)
        return query;
    void* raw = nullptr;
    query.result = view->queryInterface(IFixtureCandidateTransport::iid, &raw);
    query.outNull = raw == nullptr;
    if (raw != nullptr)
        query.transport = owned(static_cast<IFixtureCandidateTransport*>(raw));
    return query;
}

std::string describe(const TransportQuery& query) {
    return resultName(query.result) + (query.outNull ? " out=null" : " out=non-null");
}

bool found(const TransportQuery& query) {
    return query.result == kResultOk && query.transport.get() != nullptr;
}

// A host-held editor view: createView, attached headless (FR-008), then removed and released by the host.
struct HostView {
    IPtr<IPlugView> view;
    tresult attachResult = kResultFalse;
};

HostView createAttachedView(FixtureController& controller) {
    Krate::TestSupport::ensureVstguiInitialized();
    HostView host;
    host.view = owned(controller.createView(Vst::ViewType::kEditor));
    if (host.view)
        host.attachResult = host.view->attached(nullptr, Krate::TestSupport::nativePlatformType());
    return host;
}

void closeView(HostView& host) {
    if (!host.view)
        return;
    if (host.attachResult == kResultTrue)
        host.view->removed();
    host.view = nullptr;
}

std::string describe(const HostView& host) {
    return std::string("createView=") + (host.view ? "non-null" : "null") +
           " attached=" + resultName(host.attachResult);
}

// The P3-01-ROW lines of this case (tasks.md "G4", plan §3.5).
class CandidateCRows {
public:
    explicit CandidateCRows(std::thread::id uiThread) : uiThread_(uiThread) {}

    void addRequestThread(std::thread::id thread) { requestThreads_.push_back(thread); }

    void add(Json check, bool pass, std::string measured, const std::vector<std::thread::id>& arrivals) {
        const Json line = {{"candidate", "c"},
                           {"check", check},
                           {"pass", pass},
                           {"measured", measured},
                           {"arrivalThread", classify(arrivals)}};
        std::cout << "P3-01-ROW " << line.dump() << '\n' << std::flush;
        rows_.push_back(Row{.check = std::move(check), .pass = pass, .measured = std::move(measured)});
    }

    [[nodiscard]] std::size_t count() const { return rows_.size(); }
    [[nodiscard]] bool everyRowMeasured() const {
        return std::all_of(rows_.begin(), rows_.end(), [](const Row& row) { return !row.measured.empty(); });
    }
    [[nodiscard]] bool anyRowFailed() const {
        return std::any_of(rows_.begin(), rows_.end(), [](const Row& row) { return !row.pass; });
    }

private:
    struct Row {
        Json check;
        bool pass = false;
        std::string measured;
    };

    [[nodiscard]] std::vector<std::string> classify(const std::vector<std::thread::id>& arrivals) const {
        std::vector<std::string> classes;
        for (const std::thread::id thread : arrivals) {
            std::string name = "other";
            if (thread == uiThread_)
                name = "ui";
            else if (std::find(requestThreads_.begin(), requestThreads_.end(), thread) != requestThreads_.end())
                name = "request";
            if (std::find(classes.begin(), classes.end(), name) == classes.end())
                classes.push_back(name);
        }
        return classes;
    }

    std::thread::id uiThread_;
    std::vector<std::thread::id> requestThreads_;
    std::vector<Row> rows_;
};

// Check 5's state, shared with the request thread so a hung thread never outlives what it writes.
struct OffThreadCall {
    IPtr<IFixtureCandidateTransport> transport;
    CallReply perform;
    CallReply query;
    std::vector<std::thread::id> arrivals;
    std::promise<void> returned;
    std::latch released{1};
};

} // namespace

TEST_CASE("KrateDemoFixture_TransportCandidateC", "[krate-demo][fixture][transport-eval]") {
    FixtureDs7DeltaGuard ds7(Ds7Mode::ViolationsOnly);   // the responder mutates no view
    FixtureSession session;
    FixtureController& controller = session.controller();
    const std::thread::id uiThread = FixtureTestAccess::uiThread(controller);
    REQUIRE(uiThread == std::this_thread::get_id());   // this test thread is the UI thread
    CandidateCRows rows(uiThread);

    // ---- Checks 1 and 2: discovery given the view, and the API version read through it ----
    {
        std::vector<std::thread::id> arrivals{std::this_thread::get_id()};
        HostView host = createAttachedView(controller);
        const TransportQuery query = queryTransport(host.view.get());
        rows.add(1, host.view.get() != nullptr && host.attachResult == kResultTrue && found(query),
                 describe(host) + " queryInterface(IPlugView, IFixtureCandidateTransport::iid)=" + describe(query),
                 arrivals);

        std::vector<std::thread::id> negotiateArrivals;
        CallReply negotiate;
        if (query.transport)
            negotiate = callTransport(*query.transport, "negotiate_presentation_version", kNegotiateRequest,
                                      negotiateArrivals);
        const std::optional<std::uint64_t> major = resultMajor(parseDocument(negotiate.document));
        rows.add(2, negotiate.result == kResultOk && major == Presentation::kApiVersion.major,
                 query.transport ? "negotiate_presentation_version " + describe(negotiate) +
                                       " result.major=" + idText(major) +
                                       " kApiVersion.major=" + std::to_string(Presentation::kApiVersion.major)
                                 : std::string("no transport from check 1: nothing to call"),
                 negotiateArrivals);
        closeView(host);
    }

    // ---- Check 3: a clean "not supported" from a plugin without (c) ----
    {
        std::vector<std::thread::id> arrivals{std::this_thread::get_id()};
        IPtr<Vst::EditControllerEx1> plain = owned(new Vst::EditControllerEx1());
        const tresult initialized = plain->initialize(nullptr);
        IPlugView* plainCreated = plain->createView(Vst::ViewType::kEditor);
        const bool createdNull = plainCreated == nullptr;
        if (plainCreated != nullptr)
            plainCreated->release();
        // A view that does not implement the transport: the SDK's default EditorView over the plain controller.
        IPtr<Vst::EditorView> plainView = owned(new Vst::EditorView(plain.get()));
        const TransportQuery query = queryTransport(static_cast<IPlugView*>(plainView.get()));
        plainView = nullptr;
        plain->terminate();
        rows.add(3, query.result == kNoInterface && query.outNull,
                 "plain EditControllerEx1 initialize=" + resultName(initialized) +
                     " createView=" + (createdNull ? "null" : "non-null") +
                     "; plain EditorView queryInterface(IFixtureCandidateTransport::iid)=" + describe(query) +
                     " (kNoInterface=" + resultName(kNoInterface) + ", funknown.h:165)",
                 arrivals);
    }

    // ---- Check 4 (FR-016, first half): the six editor-independent operations with no view ----
    // (c) is reached only through IPlugView::queryInterface, and no IPlugView exists here (the host released the
    // one of checks 1 and 2), so the host holds no object to call: no route, recorded as failed.
    {
        std::string measured = std::string("editorOpen=") + (session.editorOpen() ? "true" : "false") +
                               "; no IPlugView exists, and candidate (c) is reached only through "
                               "IPlugView::queryInterface:";
        for (const EditorIndependentOperation& operation : kEditorIndependent)
            measured += " " + std::string(operation.name) + "=no route;";
        rows.add(4, false, measured, {});
    }

    // ---- Checks 5, 6 and 7 share one view ----
    HostView host = createAttachedView(controller);
    const TransportQuery viewQuery = queryTransport(host.view.get());
    IPtr<FixtureRecordingReceiver> receiver = owned(new FixtureRecordingReceiver());

    // Check 6's receiver is registered on the UI thread before check 5 queues its select.
    std::vector<std::thread::id> receiverArrivals;
    tresult receiverSet = kResultFalse;
    if (viewQuery.transport) {
        receiverArrivals.push_back(std::this_thread::get_id());
        receiverSet = viewQuery.transport->setCandidateEventReceiver(
            static_cast<IFixtureCandidateEventReceiver*>(receiver.get()));
    }

    // ---- Check 5: a call made off the UI thread returns while the UI thread is held ----
    std::optional<std::uint64_t> check5Id;
    {
        auto call = std::make_shared<OffThreadCall>();
        call->transport = viewQuery.transport;
        std::future<void> returned = call->returned.get_future();
        std::thread request([call] {
            if (call->transport) {
                call->perform = callTransport(*call->transport, "perform_presentation_action", kSelectAboutRequest,
                                              call->arrivals);
                call->query = callTransport(*call->transport, "get_presentation_state", kStateRequest,
                                            call->arrivals);
            }
            call->returned.set_value();
            call->released.count_down();
        });
        rows.addRequestThread(request.get_id());
        // The UI thread blocks from here until the latch opens: no drain can run in between.
        if (returned.wait_for(kHangGuard) != std::future_status::ready) {
            request.detach();   // `call` is shared, so the hung thread never writes freed memory
            FAIL("check 5: the off-UI-thread call did not return within the 10 s hang guard (FR-014 item 5)");
        }
        call->released.wait();
        request.join();

        check5Id = acceptedOperationId(call->perform);
        const Json state = parseDocument(call->query.document);
        const bool queryAnswered = call->query.result == kResultOk && state.is_object() && state.contains("result") &&
                                   !state.contains("error");
        rows.add(5, call->transport.get() != nullptr && check5Id.has_value() && queryAnswered,
                 call->transport ? "with the UI thread held: perform_presentation_action select main.about_tab " +
                                       describe(call->perform) + " operationId=" + idText(check5Id) +
                                       "; get_presentation_state " + describe(call->query)
                                 : "no transport from the view: " + describe(viewQuery),
                 call->arrivals);
        session.drain();   // applies the queued select on the UI thread
    }

    // ---- Check 6: a route for events from plugin to host ----
    {
        bool delivered = false;
        std::vector<std::thread::id> arrivals = receiverArrivals;
        std::string deliveries;
        for (const FixtureRecordingReceiver::Record& record : receiver->records()) {
            arrivals.push_back(record.thread);
            deliveries += " " + excerpt(record.document) + (record.thread == uiThread ? "@ui" : "@other");
            const Json event = parseDocument(record.document);
            if (stringMember(event, "type") == "action_completed" && check5Id &&
                unsignedMember(event, "operationId") == check5Id && record.thread == uiThread)
                delivered = true;
        }
        rows.add(6, receiverSet == kResultOk && delivered,
                 "setCandidateEventReceiver=" + resultName(receiverSet) + " after drain(): " +
                     std::to_string(receiver->count()) + " event(s)" + (deliveries.empty() ? "" : ":" + deliveries) +
                     "; expected action_completed operationId=" + idText(check5Id) + " on the UI thread",
                 arrivals);
        if (viewQuery.transport)
            static_cast<void>(viewQuery.transport->setCandidateEventReceiver(nullptr));
    }

    // ---- Check 7: editor destroy and recreate with an operation queued ----
    {
        std::vector<std::thread::id> arrivals;
        CallReply queued;
        CallReply next;
        if (viewQuery.transport)
            queued = callTransport(*viewQuery.transport, "perform_presentation_action", kSelectControlsRequest,
                                   arrivals);
        const std::optional<std::uint64_t> queuedId = acceptedOperationId(queued);
        closeView(host);   // the host closes and releases the editor with the select still queued
        // With no view the host's only route is a reference it kept from the closed view.
        if (viewQuery.transport)
            next = callTransport(*viewQuery.transport, "get_lifecycle_status", kEmptyRequest, arrivals);

        HostView reopened = createAttachedView(controller);
        arrivals.push_back(std::this_thread::get_id());
        const TransportQuery reopenedQuery = queryTransport(reopened.view.get());
        CallReply again;
        if (reopenedQuery.transport)
            again = callTransport(*reopenedQuery.transport, "perform_presentation_action", kSelectAboutRequest,
                                  arrivals);
        const std::optional<std::uint64_t> againId = acceptedOperationId(again);
        session.drain();
        rows.add(7,
                 answered(next) && found(reopenedQuery) && againId.has_value() && queuedId.has_value() &&
                     *againId > *queuedId,
                 "queued select main.controls_tab operationId=" + idText(queuedId) +
                     "; view removed and released; next request (through the reference kept from the closed view; "
                     "without it no route) get_lifecycle_status " +
                     describe(next) + "; reopened " + describe(reopened) + " queryInterface=" +
                     describe(reopenedQuery) + " select main.about_tab " + describe(again) +
                     " operationId=" + idText(againId),
                 arrivals);
        closeView(reopened);
    }

    // ---- Check 8: the SDK's PlugProvider connection proxies in place (plugprovider.cpp:226-237) ----
    {
        std::vector<std::thread::id> arrivals{std::this_thread::get_id()};
        auto* componentPoint = static_cast<Vst::IConnectionPoint*>(&session.processor());
        auto* controllerPoint = static_cast<Vst::IConnectionPoint*>(&controller);
        IPtr<Vst::ConnectionProxy> componentProxy = owned(new Vst::ConnectionProxy(componentPoint));
        IPtr<Vst::ConnectionProxy> controllerProxy = owned(new Vst::ConnectionProxy(controllerPoint));
        const tresult componentConnect = componentProxy->connect(controllerPoint);
        const tresult controllerConnect = controllerProxy->connect(componentPoint);

        HostView proxied = createAttachedView(controller);
        const TransportQuery query = queryTransport(proxied.view.get());
        CallReply negotiate;
        if (query.transport)
            negotiate =
                callTransport(*query.transport, "negotiate_presentation_version", kNegotiateRequest, arrivals);
        const std::optional<std::uint64_t> major = resultMajor(parseDocument(negotiate.document));
        closeView(proxied);
        static_cast<void>(componentProxy->disconnect());
        static_cast<void>(controllerProxy->disconnect());

        rows.add(8,
                 componentConnect == kResultTrue && controllerConnect == kResultTrue && found(query) &&
                     negotiate.result == kResultOk && major == Presentation::kApiVersion.major,
                 "componentProxy.connect=" + resultName(componentConnect) +
                     " controllerProxy.connect=" + resultName(controllerConnect) + "; " + describe(proxied) +
                     " queryInterface=" + describe(query) + " negotiate_presentation_version " + describe(negotiate) +
                     " result.major=" + idText(major),
                 arrivals);
    }

    // ---- FR-016 view-lifetime rows (plan §3.5 "View lifetime (FR-016)") ----
    // "pass" on these rows means the transport was reachable, or answered, at that point of the view's life.
    {
        Krate::TestSupport::ensureVstguiInitialized();
        std::vector<std::thread::id> arrivals{std::this_thread::get_id()};
        IPlugView* view = controller.createView(Vst::ViewType::kEditor);   // the host's one IPlugView reference

        TransportQuery beforeAttached = queryTransport(view);
        rows.add("FR-016-before-attached", found(beforeAttached),
                 std::string("createView=") + (view != nullptr ? "non-null" : "null") +
                     "; queryInterface before attached()=" + describe(beforeAttached),
                 arrivals);

        tresult attachResult = kResultFalse;
        if (view != nullptr)
            attachResult = view->attached(nullptr, Krate::TestSupport::nativePlatformType());
        TransportQuery afterAttached = queryTransport(view);
        rows.add("FR-016-after-attached", found(afterAttached),
                 "attached=" + resultName(attachResult) + "; queryInterface after attached()=" +
                     describe(afterAttached),
                 arrivals);

        tresult removedResult = kResultFalse;
        if (view != nullptr && attachResult == kResultTrue)
            removedResult = view->removed();
        TransportQuery afterRemoved = queryTransport(view);
        rows.add("FR-016-after-removed", found(afterRemoved),
                 "removed=" + resultName(removedResult) + " (iplugview.h:153); queryInterface after removed()=" +
                     describe(afterRemoved),
                 arrivals);

        // Hold only the reference obtained after attached(); then the host releases its IPlugView.
        beforeAttached.transport = nullptr;
        afterRemoved.transport = nullptr;
        std::string viewRelease = "no view";
        if (view != nullptr)
            viewRelease = std::to_string(view->release());   // the host drops its last view reference

        std::vector<std::thread::id> callArrivals;
        CallReply lifecycle;
        std::string heldRelease = "no reference held";
        if (afterAttached.transport) {
            lifecycle = callTransport(*afterAttached.transport, "get_lifecycle_status", kEmptyRequest, callArrivals);
            heldRelease = std::to_string(afterAttached.transport.take()->release());
        }
        std::string measured = "the host's last IPlugView release() returned " + viewRelease;
        measured += "; get_lifecycle_status through the reference held from after attached(): " + describe(lifecycle);
        measured += "; that reference's release() returned " + heldRelease;
        rows.add("FR-016-after-view-release", answered(lifecycle), std::move(measured), callArrivals);
    }

    REQUIRE(rows.count() == kExpectedRows);
    REQUIRE(rows.everyRowMeasured());
    INFO("NOT A CODE DEFECT: STOP AND SURFACE (candidate (c) passed every check; DS1 needs the user)");
    REQUIRE(rows.anyRowFailed());
    ds7.requireClean();
}

} // namespace Krate::DemoFixture::Test
