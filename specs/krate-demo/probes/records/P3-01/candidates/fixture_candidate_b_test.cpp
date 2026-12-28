// Krate Demo fixture tests: transport candidate (b), IMessage / IConnectionPoint (specs/krate-demo-phase3 tasks.md
// T032; plan §3.5 row (b); FR-013, FR-014, FR-015, SC-013). One case measures FR-014's eight checks and FR-015's three
// measurements for (b), prints one P3-01-ROW line per row, and REQUIREs that every row was measured and at least one
// failed. Deleted by T040 after a byte-for-byte copy into specs/krate-demo/probes/records/P3-01/candidates/.
//
// The host side here is what a real host does: every plugin instance is initialised with an IHostApplication context
// (ComponentBase::allocateMessage needs one, vstcomponentbase.cpp:111-116; FixtureSession passes nullptr, so it is not
// used), the request is an IMessage "krate.presentation" with attributes "op" (string) and "req" (binary), and the
// reply is the IMessage "krate.presentation.reply" with attribute "resp" (binary) that the plugin sends to its peer
// (ComponentBase::sendMessage, vstcomponentbase.cpp:119-124). The reply is delivered inline, on the thread that ran
// the plugin's notify, so the thread a reply arrives on is the candidate's entry thread (arrivalThread).

#include "fixture_test_support.h"

#include "editor_lifecycle_harness.h"

#include "public.sdk/source/vst/hosting/connectionproxy.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "pluginterfaces/vst/ivstattributes.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivsthostapplication.h"
#include "pluginterfaces/vst/ivstmessage.h"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <future>
#include <iostream>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace Krate::DemoFixture::Test {

namespace {

using namespace Steinberg;
using namespace Steinberg::Vst;
using nlohmann::json;

constexpr const char* kRequestId = "krate.presentation";
constexpr const char* kReplyId = "krate.presentation.reply";
constexpr const char* kEventProbeId = "krate.presentation.event";   // check 6: a plugin-originated message
constexpr auto kHangGuard = std::chrono::seconds{10};               // FR-014 item 5: a hang guard, not a timing bar

// presentation-api.md "Lifecycle status (FR-043)": the six editor-independent operations.
constexpr std::array<std::string_view, 6> kEditorIndependent{
    "negotiate_presentation_version", "get_presentation_capabilities", "get_lifecycle_status",
    "get_presentation_schema",        "get_operation_status",          "cancel_operation"};

constexpr std::string_view kNegotiateRequest = R"({"min":{"major":0,"minor":0},"max":{"major":9,"minor":9}})";
constexpr std::string_view kSelectAboutRequest = R"({"elementId":"main.about_tab","action":"select"})";
constexpr std::string_view kSelectControlsRequest = R"({"elementId":"main.controls_tab","action":"select"})";
constexpr std::string_view kStateRequest = R"({"elementIds":["main.controls_tab","main.about_tab"]})";

std::string_view requestFor(std::string_view operation) {
    if (operation == "negotiate_presentation_version")
        return kNegotiateRequest;
    if (operation == "get_operation_status" || operation == "cancel_operation")
        return R"({"operationId":1})";
    return "{}";
}

std::string resultName(tresult result) {
    if (result == kResultOk)
        return "kResultOk";
    if (result == kResultFalse)
        return "kResultFalse";
    if (result == kInvalidArgument)
        return "kInvalidArgument";
    if (result == kNotImplemented)
        return "kNotImplemented";
    if (result == kInternalError)
        return "kInternalError";
    if (result == kNotInitialized)
        return "kNotInitialized";
    if (result == kOutOfMemory)
        return "kOutOfMemory";
    if (result == kNoInterface)
        return "kNoInterface";
    return "tresult " + std::to_string(result);
}

// ------------------------------------------------------------------------------
// Host side of the connection
// ------------------------------------------------------------------------------

// The host's IConnectionPoint: records every message the plugin sends it, with the thread that delivered it.
class CandidateBHostPeer final : public IConnectionPoint {
public:
    struct Received {
        std::string id;
        std::optional<std::string> resp;   // the "resp" binary attribute, when present
        std::thread::id thread;
    };

    CandidateBHostPeer() = default;
    CandidateBHostPeer(const CandidateBHostPeer&) = delete;
    CandidateBHostPeer& operator=(const CandidateBHostPeer&) = delete;

    // FUnknown
    tresult PLUGIN_API queryInterface(const TUID iid, void** obj) override {
        if (obj == nullptr)
            return kInvalidArgument;
        if (FUnknownPrivate::iidEqual(iid, FUnknown::iid) || FUnknownPrivate::iidEqual(iid, IConnectionPoint::iid)) {
            addRef();
            *obj = static_cast<IConnectionPoint*>(this);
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

    // IConnectionPoint
    tresult PLUGIN_API connect(IConnectionPoint* other) override {
        if (other == nullptr)
            return kInvalidArgument;
        peer_ = other;
        return kResultTrue;
    }
    tresult PLUGIN_API disconnect(IConnectionPoint* other) override {
        if (other != nullptr && other == peer_.get()) {
            peer_ = nullptr;
            return kResultTrue;
        }
        return kResultFalse;
    }
    tresult PLUGIN_API notify(IMessage* message) override {
        if (message == nullptr)
            return kInvalidArgument;
        record(*message);
        return kResultOk;
    }

    void record(IMessage& message) {
        Received received;
        const char* id = message.getMessageID();
        received.id = id != nullptr ? id : "";
        if (IAttributeList* attributes = message.getAttributes()) {
            const void* data = nullptr;
            uint32 size = 0;
            if (attributes->getBinary("resp", data, size) == kResultOk)
                received.resp = data != nullptr ? std::string(static_cast<const char*>(data), size) : std::string{};
        }
        received.thread = std::this_thread::get_id();
        const std::scoped_lock lock(mutex_);
        received_.push_back(std::move(received));
    }

    [[nodiscard]] std::vector<Received> received() const {
        const std::scoped_lock lock(mutex_);
        return received_;
    }
    [[nodiscard]] std::size_t count() const {
        const std::scoped_lock lock(mutex_);
        return received_.size();
    }

private:
    ~CandidateBHostPeer() = default;   // destroyed by release() only

    std::atomic<uint32> refCount_{1};
    mutable std::mutex mutex_;
    std::vector<Received> received_;
    IPtr<IConnectionPoint> peer_;
};

// A host-owned replacement for PlugProvider's controller-side proxy, the way the spike subclasses ConnectionProxy
// (apps/krate-demo/probes/host-spike/src/spike_plug_provider.h:15): it hands the plugin's replies to the host and
// forwards every other message to the component unchanged (ConnectionProxy::notify, connectionproxy.cpp:71-80).
class CandidateBInterceptingProxy final : public ConnectionProxy {
public:
    CandidateBInterceptingProxy(IConnectionPoint* src, IPtr<CandidateBHostPeer> host)
        : ConnectionProxy(src), host_(std::move(host)) {}

    tresult PLUGIN_API notify(IMessage* message) override {
        if (message != nullptr && message->getMessageID() != nullptr &&
            std::string_view{message->getMessageID()} == kReplyId) {
            host_->record(*message);
            return kResultOk;
        }
        return ConnectionProxy::notify(message);
    }

private:
    IPtr<CandidateBHostPeer> host_;
};

// One fixture instance, created and initialised on the calling thread (the UI thread) the way a host does it, with an
// IHostApplication context. The editor opens headless (FR-008), as FixtureSession::openEditor does.
class CandidateBPlugin {
public:
    explicit CandidateBPlugin(HostApplication& host)
        : processor_(owned(new FixtureProcessor())), controller_(Steinberg::owned(new FixtureController())) {
        FixtureTestAccess::setUidescPath(*controller_, KRATE_DEMO_FIXTURE_UIDESC);
        REQUIRE(processor_->initialize(&host) == kResultOk);
        REQUIRE(controller_->initialize(&host) == kResultOk);
        FixtureTestAccess::seams(*controller_).drain = DrainTrigger::Explicit;
    }
    ~CandidateBPlugin() {
        closeEditor();
        controller_->terminate();
        processor_->terminate();
    }
    CandidateBPlugin(const CandidateBPlugin&) = delete;
    CandidateBPlugin& operator=(const CandidateBPlugin&) = delete;

    FixtureController& controller() { return *controller_; }
    IEditController* editController() { return static_cast<IEditController*>(controller_.get()); }
    IComponent* component() { return static_cast<IComponent*>(processor_.get()); }

    void openEditor() {
        if (editor_)
            return;
        Krate::TestSupport::ensureVstguiInitialized();
        IPlugView* view = controller_->createView(ViewType::kEditor);
        REQUIRE(view != nullptr);
        const tresult attached = view->attached(nullptr, Krate::TestSupport::nativePlatformType());
        if (attached != kResultTrue) {
            view->release();
            FAIL("CandidateBPlugin::openEditor: attached() did not return kResultTrue");
        }
        editor_ = owned(view);
    }
    void closeEditor() {
        if (!editor_)
            return;
        editor_->removed();
        editor_ = nullptr;
    }
    void drain() { FixtureTestAccess::drain(*controller_); }

private:
    IPtr<FixtureProcessor> processor_;
    IPtr<FixtureController> controller_;
    IPtr<IPlugView> editor_;
};

struct QueriedConnectionPoint {
    tresult result = kNoInterface;
    IPtr<IConnectionPoint> point;
};

QueriedConnectionPoint queryConnectionPoint(FUnknown* unknown) {
    QueriedConnectionPoint out;
    void* raw = nullptr;
    out.result = unknown->queryInterface(IConnectionPoint::iid, &raw);
    out.point = owned(static_cast<IConnectionPoint*>(raw));
    return out;
}

IPtr<IMessage> makeMessage(HostApplication& host, const char* messageId) {
    IPtr<IMessage> message = owned(Steinberg::Vst::allocateMessage(&host));
    if (message)
        message->setMessageID(messageId);
    return message;
}

// No Catch2 assertion here: it runs on request threads too.
IPtr<IMessage> makeRequest(HostApplication& host, std::string_view operation, std::string_view request) {
    IPtr<IMessage> message = makeMessage(host, kRequestId);
    if (!message)
        return {};
    IAttributeList* attributes = message->getAttributes();
    if (attributes == nullptr)
        return {};
    std::u16string operation16;   // wire names are ASCII
    for (const char c : operation)
        operation16.push_back(static_cast<char16_t>(static_cast<unsigned char>(c)));
    if (attributes->setString("op", operation16.c_str()) != kResultOk)
        return {};
    if (attributes->setBinary("req", request.data(), static_cast<uint32>(request.size())) != kResultOk)
        return {};
    return message;
}

// One request through `target`, and what the host received for it. No Catch2 assertion: request threads call it.
struct Exchange {
    bool built = false;
    tresult result = kResultFalse;
    std::size_t replies = 0;
    std::optional<std::string> reply;   // the last reply's "resp"
    std::vector<std::thread::id> replyThreads;
};

Exchange exchange(IConnectionPoint& target, HostApplication& host, CandidateBHostPeer& peer,
                  std::string_view operation, std::string_view request) {
    Exchange out;
    const IPtr<IMessage> message = makeRequest(host, operation, request);
    if (!message)
        return out;
    out.built = true;
    const std::size_t before = peer.count();
    out.result = target.notify(message);
    const std::vector<CandidateBHostPeer::Received> received = peer.received();
    for (std::size_t i = before; i < received.size(); ++i) {
        if (received[i].id != kReplyId)
            continue;
        ++out.replies;
        out.reply = received[i].resp;
        out.replyThreads.push_back(received[i].thread);
    }
    return out;
}

std::optional<json> parseDocument(const std::optional<std::string>& text) {
    if (!text)
        return std::nullopt;
    json document = json::parse(*text, nullptr, false);
    if (document.is_discarded() || !document.is_object())
        return std::nullopt;
    return document;
}

bool hasApiVersion(const json& document) {
    return document.contains("apiVersion") && document.at("apiVersion").is_object();
}

// A reply document with apiVersion and no error member.
bool answered(const Exchange& e) {
    if (e.result != kResultOk || e.replies != 1)
        return false;
    const std::optional<json> document = parseDocument(e.reply);
    return document && hasApiVersion(*document) && !document->contains("error");
}

// accepted / pending with an operation id; the id, else nullopt.
std::optional<std::int64_t> acceptedId(const Exchange& e) {
    if (e.result != kResultOk || e.replies != 1)
        return std::nullopt;
    const std::optional<json> document = parseDocument(e.reply);
    if (!document || !document->contains("status") || !document->contains("operationId"))
        return std::nullopt;
    const json& status = document->at("status");
    const json& id = document->at("operationId");
    if (!status.is_string() || !id.is_number_integer())
        return std::nullopt;
    const std::string statusText = status.get<std::string>();
    if (statusText != "accepted" && statusText != "pending")
        return std::nullopt;
    return id.get<std::int64_t>();
}

std::string describe(const Exchange& e) {
    std::ostringstream out;
    if (!e.built)
        return "request not built";
    out << "notify=" << resultName(e.result) << " replies=" << e.replies;
    if (e.reply)
        out << " reply=" << *e.reply;
    return out.str();
}

// ------------------------------------------------------------------------------
// Rows
// ------------------------------------------------------------------------------

struct ThreadIds {
    std::thread::id ui;
    std::thread::id request;
};

struct Row {
    json check;
    bool pass = false;
    std::string measured;
    std::vector<std::string> arrivalThread;
};

void addArrival(Row& row, const std::vector<std::thread::id>& threads, const ThreadIds& ids) {
    for (const std::thread::id thread : threads) {
        const char* name = "other";
        if (thread == ids.ui)
            name = "ui";
        else if (ids.request != std::thread::id{} && thread == ids.request)
            name = "request";
        if (std::find(row.arrivalThread.begin(), row.arrivalThread.end(), name) == row.arrivalThread.end())
            row.arrivalThread.emplace_back(name);
    }
}

// Runs `work` on a new thread while the calling (UI) thread waits without draining. Returns the request thread's id,
// or nullopt when the hang guard expired (the worker is then detached and the case fails).
std::optional<std::thread::id> runOnRequestThread(const std::function<void()>& work) {
    auto done = std::make_shared<std::promise<std::thread::id>>();
    std::future<std::thread::id> finished = done->get_future();
    std::thread worker([work, done] {
        work();
        done->set_value(std::this_thread::get_id());
    });
    if (finished.wait_for(kHangGuard) != std::future_status::ready) {
        worker.detach();
        return std::nullopt;
    }
    worker.join();
    return finished.get();
}

std::string paddedNegotiateRequest(std::size_t bytes) {
    const std::string head = R"({"min":{"major":0,"minor":0},"max":{"major":9,"minor":9},"pad":")";
    const std::string tail = R"("})";
    std::string document = head;
    document.append(bytes - head.size() - tail.size(), 'x');
    document += tail;
    return document;
}

void printRow(const Row& row) {
    const json line{{"candidate", "b"},
                    {"check", row.check},
                    {"pass", row.pass},
                    {"measured", row.measured},
                    {"arrivalThread", row.arrivalThread}};
    std::cout << "P3-01-ROW " << line.dump() << '\n';
}

} // namespace

TEST_CASE("KrateDemoFixture_TransportCandidateB", "[krate-demo][fixture][transport-eval]") {
    FixtureDs7DeltaGuard ds7(Ds7Mode::ViolationsOnly);
    const Krate::TestSupport::ScopedSettingsDirRedirect settings;
    HostApplication host;   // outlives every plugin instance below
    const ThreadIds uiOnly{std::this_thread::get_id(), {}};

    // Rows 0..7 are FR-014 checks 1..8; rows 8..10 are FR-015's three measurements.
    std::array<std::optional<Row>, 11> rows;
    bool live = false;   // the hook answered a request at all: without it the rows would measure the scaffold

    // --------------------------------------------------------------------------
    // Configuration H: the host is the controller's only peer (no component connected).
    // --------------------------------------------------------------------------
    {
        CandidateBPlugin plugin(host);
        const QueriedConnectionPoint controllerPoint = queryConnectionPoint(plugin.editController());
        REQUIRE(controllerPoint.point.get() != nullptr);
        IConnectionPoint& target = *controllerPoint.point;
        const IPtr<CandidateBHostPeer> peer = owned(new CandidateBHostPeer());
        const tresult hostConnect = target.connect(peer.get());

        // Check 1: discovery given only IEditController.
        const Exchange discovery =
            exchange(target, host, *peer, "negotiate_presentation_version", kNegotiateRequest);
        live = discovery.built && discovery.result == kResultOk && discovery.replies == 1;
        {
            Row row{1};
            row.pass = controllerPoint.result == kResultOk && hostConnect == kResultOk && answered(discovery);
            row.measured = "queryInterface(IConnectionPoint) on IEditController=" + resultName(controllerPoint.result) +
                           "; host connect (controller not connected to its component)=" + resultName(hostConnect) +
                           "; negotiate " + describe(discovery);
            addArrival(row, discovery.replyThreads, uiOnly);
            rows[0] = row;
        }

        // Check 2: API version read.
        {
            Row row{2};
            const std::optional<json> document = parseDocument(discovery.reply);
            std::string readMajor = "none";
            if (document && document->contains("result") && document->at("result").is_object() &&
                document->at("result").contains("major") && document->at("result").at("major").is_number_integer()) {
                const auto major = document->at("result").at("major").get<std::int64_t>();
                readMajor = std::to_string(major);
                row.pass = discovery.result == kResultOk &&
                           major == static_cast<std::int64_t>(Presentation::kApiVersion.major);
            }
            row.measured = "negotiate result.major=" + readMajor +
                           " (kApiVersion.major=" + std::to_string(Presentation::kApiVersion.major) + "); " +
                           describe(discovery);
            addArrival(row, discovery.replyThreads, uiOnly);
            rows[1] = row;
        }

        // Check 4: the six editor-independent operations with no editor.
        {
            Row row{4};
            row.pass = true;
            std::string failures;
            for (const std::string_view operation : kEditorIndependent) {
                const Exchange e = exchange(target, host, *peer, operation, requestFor(operation));
                const std::optional<json> document = parseDocument(e.reply);
                const bool ok = e.result == kResultOk && e.replies == 1 && document && hasApiVersion(*document);
                if (!ok) {
                    row.pass = false;
                    failures += std::string(operation) + ": " + describe(e) + "; ";
                }
                addArrival(row, e.replyThreads, uiOnly);
            }
            row.measured = row.pass ? "6 of 6 answered with an apiVersion document, no editor"
                                    : "failed: " + failures;
            rows[3] = row;
        }

        // FR-015 measurement 3: one whole wire document in IAttributeList::setBinary (ivstattributes.h:68).
        {
            Row row{"FR-015.3"};
            const std::string document = paddedNegotiateRequest(4096);
            const IPtr<IMessage> message = makeRequest(host, "negotiate_presentation_version", document);
            REQUIRE(message.get() != nullptr);
            const void* data = nullptr;
            uint32 size = 0;
            const tresult got = message->getAttributes()->getBinary("req", data, size);
            const bool roundTrip = got == kResultOk && size == document.size() && data != nullptr &&
                                   std::string_view(static_cast<const char*>(data), size) == document;
            const Exchange e = exchange(target, host, *peer, "negotiate_presentation_version", document);
            row.pass = roundTrip && answered(e);
            row.measured = "4096-byte document: host setBinary/getBinary round trip=" +
                           std::string(roundTrip ? "equal" : "NOT equal") + " (" + std::to_string(size) +
                           " bytes); sent as req to the plugin: " + describe(e);
            addArrival(row, e.replyThreads, uiOnly);
            rows[10] = row;
        }

        // Check 5: a call made off the UI thread, with the UI thread held (no drain until the request thread is done).
        plugin.openEditor();
        Exchange mutate;
        Exchange query;
        const std::optional<std::thread::id> requestThread = runOnRequestThread([&] {
            mutate = exchange(target, host, *peer, "perform_presentation_action", kSelectAboutRequest);
            query = exchange(target, host, *peer, "get_presentation_state", kStateRequest);
        });
        REQUIRE(requestThread.has_value());   // FR-014 item 5: a call that hangs past the guard fails the case
        const ThreadIds withRequest{uiOnly.ui, *requestThread};
        const std::optional<std::int64_t> firstId = acceptedId(mutate);
        {
            Row row{5};
            row.pass = firstId.has_value() && answered(query);
            row.measured = "UI thread held, no drain: select " + describe(mutate) + "; get_presentation_state " +
                           describe(query);
            addArrival(row, mutate.replyThreads, withRequest);
            addArrival(row, query.replyThreads, withRequest);
            rows[4] = row;
        }
        const std::size_t beforeDrain = peer->count();
        plugin.drain();

        // Check 6, configuration H half: an event after the drain, and a plugin-originated message to the peer.
        std::size_t eventsAfterDrain = 0;
        {
            const std::vector<CandidateBHostPeer::Received> received = peer->received();
            for (std::size_t i = beforeDrain; i < received.size(); ++i)
                if (received[i].id != kReplyId)
                    ++eventsAfterDrain;
        }
        const std::size_t beforeProbe = peer->count();
        const IPtr<IMessage> probeH = owned(plugin.controller().allocateMessage());
        REQUIRE(probeH.get() != nullptr);
        probeH->setMessageID(kEventProbeId);
        const tresult probeHResult = plugin.controller().sendMessage(probeH);
        const std::size_t probeHReceived = peer->count() - beforeProbe;
        std::vector<std::thread::id> probeHThreads;
        for (const auto& received : peer->received())
            if (received.id == kEventProbeId)
                probeHThreads.push_back(received.thread);

        // Check 7: editor destroy and recreate with an operation queued.
        {
            Row row{7};
            const Exchange queued =
                exchange(target, host, *peer, "perform_presentation_action", kSelectControlsRequest);
            const std::optional<std::int64_t> queuedId = acceptedId(queued);
            plugin.closeEditor();
            const Exchange lifecycle = exchange(target, host, *peer, "get_lifecycle_status", "{}");
            plugin.openEditor();
            const Exchange again = exchange(target, host, *peer, "perform_presentation_action", kSelectAboutRequest);
            const std::optional<std::int64_t> againId = acceptedId(again);
            plugin.drain();
            const bool idsContinue = firstId && queuedId && againId && *queuedId > *firstId && *againId > *queuedId;
            row.pass = answered(lifecycle) && idsContinue;
            row.measured = "select before close " + describe(queued) + "; lifecycle after close " +
                           describe(lifecycle) + "; select after reopen " + describe(again) +
                           "; ids continue=" + (idsContinue ? "yes" : "no");
            addArrival(row, queued.replyThreads, uiOnly);
            addArrival(row, lifecycle.replyThreads, uiOnly);
            addArrival(row, again.replyThreads, uiOnly);
            rows[6] = row;
        }
        plugin.closeEditor();
        target.disconnect(peer.get());

        // ----------------------------------------------------------------------
        // Configuration P: processor and controller connected through two ConnectionProxy objects on this thread,
        // exactly as PlugProvider::connectComponents does (plugprovider.cpp:226-258).
        // ----------------------------------------------------------------------
        tresult probePResult = kResultFalse;
        std::size_t probePReceived = 0;
        {
            CandidateBPlugin connected(host);
            const QueriedConnectionPoint componentPoint = queryConnectionPoint(connected.component());
            const QueriedConnectionPoint contrPoint = queryConnectionPoint(connected.editController());
            REQUIRE(componentPoint.point.get() != nullptr);
            REQUIRE(contrPoint.point.get() != nullptr);
            IConnectionPoint& compICP = *componentPoint.point;
            IConnectionPoint& contrICP = *contrPoint.point;
            const IPtr<CandidateBHostPeer> hostP = owned(new CandidateBHostPeer());

            {
                const IPtr<ConnectionProxy> componentCP = owned(new ConnectionProxy(&compICP));
                const IPtr<ConnectionProxy> controllerCP = owned(new ConnectionProxy(&contrICP));
                REQUIRE(componentCP->connect(&contrICP) == kResultTrue);
                REQUIRE(controllerCP->connect(&compICP) == kResultTrue);

                // FR-015 measurement 1 and check 8.
                const tresult connectP = contrICP.connect(hostP.get());
                const Exchange direct = exchange(contrICP, host, *hostP, "negotiate_presentation_version",
                                                 kNegotiateRequest);

                // Check 6, configuration P half: a plugin-originated message goes to the peer, the component.
                const std::size_t beforeP = hostP->count();
                const IPtr<IMessage> probeP = owned(connected.controller().allocateMessage());
                REQUIRE(probeP.get() != nullptr);
                probeP->setMessageID(kEventProbeId);
                probePResult = connected.controller().sendMessage(probeP);
                probePReceived = hostP->count() - beforeP;

                REQUIRE(componentCP->disconnect());
                REQUIRE(controllerCP->disconnect());

                // The host-interposed variant: a host-owned controller-side proxy hands replies to the host.
                const IPtr<ConnectionProxy> componentCP2 = owned(new ConnectionProxy(&compICP));
                const IPtr<CandidateBInterceptingProxy> interceptor =
                    owned(new CandidateBInterceptingProxy(&contrICP, hostP));
                REQUIRE(componentCP2->connect(&contrICP) == kResultTrue);
                REQUIRE(interceptor->connect(&compICP) == kResultTrue);
                const Exchange interposed =
                    exchange(contrICP, host, *hostP, "negotiate_presentation_version", kNegotiateRequest);
                REQUIRE(interceptor->disconnect());
                REQUIRE(componentCP2->disconnect());

                {
                    Row row{"FR-015.1"};
                    row.pass = connectP == kResultOk;
                    row.measured = "host connect to a controller already connected to its component=" +
                                   resultName(connectP) + " (expected kResultFalse, vstcomponentbase.cpp:72-73)";
                    rows[8] = row;
                }
                {
                    Row row{8};
                    row.pass = connectP == kResultOk && answered(direct);
                    row.measured = "SDK PlugProvider proxies in place: host connect=" + resultName(connectP) +
                                   "; negotiate sent straight to the controller's notify: " + describe(direct) +
                                   " (the reply goes to the controller's peer, the component proxy); with a "
                                   "host-owned intercepting controller proxy instead of PlugProvider's: " +
                                   describe(interposed);
                    addArrival(row, direct.replyThreads, uiOnly);
                    addArrival(row, interposed.replyThreads, uiOnly);
                    rows[7] = row;
                }
            }
        }

        {
            Row row{6};
            row.pass = eventsAfterDrain > 0 && probePReceived > 0;
            row.measured = "messages other than replies after select+drain (host as peer)=" +
                           std::to_string(eventsAfterDrain) + "; plugin sendMessage with the host as peer=" +
                           resultName(probeHResult) + ", host received " + std::to_string(probeHReceived) +
                           "; plugin sendMessage under PlugProvider proxies=" + resultName(probePResult) +
                           ", host received " + std::to_string(probePReceived) +
                           " (the controller has one peer, the component)";
            addArrival(row, probeHThreads, uiOnly);
            rows[5] = row;
        }
    }

    // --------------------------------------------------------------------------
    // Check 3: a clean "not supported" from a plain EditControllerEx1 without the hook.
    // --------------------------------------------------------------------------
    {
        const IPtr<EditControllerEx1> plain = owned(new EditControllerEx1());
        REQUIRE(plain->initialize(&host) == kResultOk);
        const QueriedConnectionPoint plainPoint = queryConnectionPoint(static_cast<IEditController*>(plain.get()));
        const IPtr<CandidateBHostPeer> peer = owned(new CandidateBHostPeer());
        tresult connectPlain = kNoInterface;
        Exchange e;
        if (plainPoint.point) {
            connectPlain = plainPoint.point->connect(peer.get());
            e = exchange(*plainPoint.point, host, *peer, "negotiate_presentation_version", kNegotiateRequest);
            plainPoint.point->disconnect(peer.get());
        }
        REQUIRE(plain->terminate() == kResultOk);
        Row row{3};
        row.pass = plainPoint.result == kResultOk && connectPlain == kResultOk && e.built && e.result != kResultOk &&
                   e.replies == 0;
        row.measured = "plain EditControllerEx1: queryInterface(IConnectionPoint)=" + resultName(plainPoint.result) +
                       "; connect=" + resultName(connectPlain) + "; negotiate " + describe(e) +
                       " (not supported = no reply; kResultFalse is also ComponentBase::notify's answer to any "
                       "unknown message, vstcomponentbase.cpp:91-108)";
        rows[2] = row;
    }

    // --------------------------------------------------------------------------
    // FR-015 measurement 2: messages through ConnectionProxy objects off the thread that created them.
    // --------------------------------------------------------------------------
    {
        CandidateBPlugin plugin(host);
        const QueriedConnectionPoint contrPoint = queryConnectionPoint(plugin.editController());
        REQUIRE(contrPoint.point.get() != nullptr);
        IConnectionPoint& contrICP = *contrPoint.point;
        const IPtr<CandidateBHostPeer> peer = owned(new CandidateBHostPeer());
        // Host -> controller and controller -> host, each through a proxy made on this (the UI) thread.
        const IPtr<ConnectionProxy> proxyIn = owned(new ConnectionProxy(peer.get()));
        const IPtr<ConnectionProxy> proxyOut = owned(new ConnectionProxy(&contrICP));
        REQUIRE(proxyIn->connect(&contrICP) == kResultTrue);
        REQUIRE(proxyOut->connect(peer.get()) == kResultTrue);

        const Exchange onUi = exchange(*proxyIn, host, *peer, "negotiate_presentation_version", kNegotiateRequest);
        Exchange offProxy;
        Exchange offDirect;
        const std::optional<std::thread::id> requestThread = runOnRequestThread([&] {
            offProxy = exchange(*proxyIn, host, *peer, "negotiate_presentation_version", kNegotiateRequest);
            offDirect = exchange(contrICP, host, *peer, "negotiate_presentation_version", kNegotiateRequest);
        });
        REQUIRE(requestThread.has_value());
        REQUIRE(proxyIn->disconnect());
        REQUIRE(proxyOut->disconnect());

        Row row{"FR-015.2"};
        row.pass = answered(offProxy) && answered(offDirect);
        row.measured = "UI thread through the proxy: " + describe(onUi) +
                       "; request thread through the proxy: " + describe(offProxy) +
                       "; request thread straight to the controller, reply through the proxy: " + describe(offDirect) +
                       " (expected discarded off the proxy's thread, connectionproxy.cpp:75-77)";
        const ThreadIds ids{uiOnly.ui, *requestThread};
        addArrival(row, onUi.replyThreads, ids);
        addArrival(row, offProxy.replyThreads, ids);
        addArrival(row, offDirect.replyThreads, ids);
        rows[9] = row;
    }

    for (const std::optional<Row>& row : rows)
        if (row)
            printRow(*row);
    std::cout.flush();

    {
        INFO("candidate (b) hook not live: a negotiate request with the host as the controller's peer got no reply, "
             "so the rows would measure the scaffold");
        REQUIRE(live);
    }
    const bool allMeasured =
        std::all_of(rows.begin(), rows.end(), [](const std::optional<Row>& row) { return row.has_value(); });
    REQUIRE(allMeasured);
    {
        const bool anyFailed =
            std::any_of(rows.begin(), rows.end(), [](const std::optional<Row>& row) { return row && !row->pass; });
        INFO("NOT A CODE DEFECT: STOP AND SURFACE (candidate (b) passed every check; DS1 needs the user)");
        REQUIRE(anyFailed);
    }
    ds7.requireClean();
}

} // namespace Krate::DemoFixture::Test
