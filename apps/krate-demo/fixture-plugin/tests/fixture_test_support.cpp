// Krate Demo fixture tests: shared test support (plan §7.1 "Shared test support", PD7, DS5; tasks.md T087).
// The PD7 bundle locator, the recording receiver (raw document, delivering thread, decoded event), FixtureSession's
// wire call and typed calls (the codec and PresentationResponseStream through IPresentationTransport), the DS7 delta
// guard, the FR-052 comparison and the FR-054 issuer.
//
// Catch2 assertions are not thread-safe in this build: FixtureSession::call and the issuer thread of
// runIssuerWhileDraining use no Catch2 macro, so a request thread may call them. The typed calls REQUIRE.

#include "fixture_test_optional.h"
#include "fixture_test_support.h"

#include "editor_lifecycle_harness.h"

#include "presentation/presentation_wire_codec.h"
#include "presentation/vst3/presentation_response_stream.h"

#include "pluginterfaces/vst/ivsteditcontroller.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/interfaces/catch_interfaces_capture.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cwctype>
#include <deque>
#include <exception>
#include <iostream>
#include <sstream>
#include <system_error>
#include <utility>

namespace Krate::DemoFixture::Test {

using namespace Steinberg;

namespace {

namespace fs = std::filesystem;
namespace Wire = Presentation::Wire;

using Presentation::OperationId;
using Presentation::OperationStatus;

constexpr std::string_view kConfig = KRATE_DEMO_FIXTURE_CONFIG;   // the test executable's own configuration (PD7)
constexpr int kMaxWalkLevels = 3;                                  // PD7: 1 to 3 levels up from the executable

// The fixture's elements (FR-004). Fixture test support knows its own fixture: the gated bundle, which has no probe
// element (FR-103).
constexpr std::string_view kControlsTab = "main.controls_tab";
constexpr std::string_view kAboutTab = "main.about_tab";
constexpr std::string_view kModePopup = "controls.mode_popup";
constexpr std::string_view kGainControl = "controls.gain_control";
constexpr std::string_view kGainTooltip = "controls.gain_control.tooltip";
// specs/krate-demo-phase12 plan §3.15.
constexpr std::string_view kTonePanel = "controls.tone_panel";
constexpr std::string_view kScrollArea = "about.scroll_area";
constexpr std::string_view kNotesRegion = "about.notes_region";
constexpr std::string_view kHeaderSection = "main.header_section";   // specs/krate-demo-phase17 FR-056
constexpr double kFractionTolerance = 1e-6;   // the view's position, sent through the codec

// FR-054 issuer: alternating between the two tabs, starting away from the default (main.controls_tab, FR-004), so every
// select is a real change.
constexpr std::array<std::string_view, 2> kIssuerTabs{kAboutTab, kControlsTab};
constexpr std::string_view kTooManyPendingReason = "too_many_pending_operations";   // presentation-api.md:440

std::string jsonEscaped(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (const char c : text) {
        if (c == '"' || c == '\\')
            out.push_back('\\');
        out.push_back(c);
    }
    return out;
}

bool isTerminal(OperationStatus status) {
    return status == OperationStatus::Completed || status == OperationStatus::Failed ||
           status == OperationStatus::Cancelled;
}

// ------------------------------------------------------------------------------
// PD7 helpers
// ------------------------------------------------------------------------------

std::string utf8(const fs::path& path) {
    const std::u8string text = path.u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
}

FixtureBundleLocation refuse(std::string reason) {
    return {.path = {}, .refusal = std::move(reason)};
}

// An environment variable as a path; empty when unset. _wgetenv_s, not std::getenv (C4996); the size it reports counts
// the terminating null (https://learn.microsoft.com/en-us/cpp/c-runtime-library/reference/getenv-s-wgetenv-s).
fs::path environmentPath(const wchar_t* name) {
    std::size_t needed = 0;
    if (_wgetenv_s(&needed, nullptr, 0, name) != 0 || needed == 0)
        return {};
    std::wstring value(needed, L'\0');
    if (_wgetenv_s(&needed, value.data(), value.size(), name) != 0 || needed == 0)
        return {};
    value.resize(needed - 1);
    return {value};
}

// Canonical where the path exists, lexically normal beyond (std::filesystem::weakly_canonical); empty on error.
fs::path canonicalOrEmpty(const fs::path& path) {
    std::error_code error;
    fs::path result = fs::weakly_canonical(path, error);
    if (error)
        return {};
    return result;
}

// One path element folded for a Windows comparison: case-insensitive, either separator.
std::wstring folded(const fs::path& element) {
    std::wstring text = element.native();
    for (wchar_t& c : text)
        c = c == L'/' ? L'\\' : static_cast<wchar_t>(std::towlower(static_cast<std::wint_t>(c)));
    return text;
}

// True when path equals root or lies under it, element by element. An empty root contains nothing.
bool isWithin(const fs::path& path, const fs::path& root) {
    if (root.empty())
        return false;
    auto element = path.begin();
    for (const fs::path& rootElement : root) {
        if (rootElement.empty())
            continue;   // the empty last element of a path with a trailing separator
        if (element == path.end() || folded(*element) != folded(rootElement))
            return false;
        ++element;
    }
    return true;
}

bool samePath(const fs::path& a, const fs::path& b) {
    return isWithin(a, b) && isWithin(b, a);
}

// The three system VST3 roots of apps/krate-demo/probes/driver/launch-env.mjs:169-178, canonical. An unset variable
// yields no root.
std::vector<fs::path> systemVst3Roots() {
    struct Root {
        const wchar_t* variable;
        fs::path relative;
    };
    const std::array<Root, 3> roots{{
        {.variable = L"LOCALAPPDATA", .relative = fs::path("Programs") / "Common" / "VST3"},
        {.variable = L"CommonProgramFiles", .relative = fs::path("VST3")},
        {.variable = L"CommonProgramFiles(x86)", .relative = fs::path("VST3")},
    }};
    std::vector<fs::path> result;
    for (const Root& root : roots) {
        const fs::path base = environmentPath(root.variable);
        if (base.empty())
            continue;
        fs::path canonical = canonicalOrEmpty(base / root.relative);
        result.push_back(canonical.empty() ? (base / root.relative).lexically_normal() : std::move(canonical));
    }
    return result;
}

// The running executable's directory. GetModuleFileNameW truncates to the buffer and returns its size when the buffer
// is too small (https://learn.microsoft.com/en-us/windows/win32/api/libloaderapi/nf-libloaderapi-getmodulefilenamew).
fs::path executableDirectory() {
    constexpr std::size_t kLongestPath = 32768;   // the extended-length path limit
    std::wstring buffer(MAX_PATH, L'\0');
    while (buffer.size() <= kLongestPath) {
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0)
            return {};
        if (length < buffer.size()) {
            buffer.resize(length);
            return fs::path(buffer).parent_path();
        }
        buffer.resize(buffer.size() * 2);
    }
    return {};
}

// The directory that holds bin/: the parent of the nearest ancestor of the executable's directory named bin (locally
// <tree>/bin/<config>, in CI's Ninja tree build/bin). Empty when there is none within the walk.
fs::path treeRootOf(const fs::path& executableDir) {
    fs::path dir = executableDir;
    for (int level = 0; level <= kMaxWalkLevels && !dir.empty(); ++level) {
        if (folded(dir.filename()) == L"bin")
            return dir.parent_path();
        const fs::path parent = dir.parent_path();
        if (parent == dir)
            break;
        dir = parent;
    }
    return {};
}

FixtureBundleLocation acceptFound(const fs::path& candidate, const fs::path& treeRoot) {
    FixtureBundleLocation location = checkBundlePath(candidate, treeRoot);
    if (location.refusal.empty())
        std::cout << "FIXTURE-BUNDLE " << utf8(location.path) << '\n' << std::flush;
    return location;
}

// ------------------------------------------------------------------------------
// Typed-call helpers
// ------------------------------------------------------------------------------

template <typename R>
R requireDecoded(std::string_view operation, const FixtureTransportReply& reply, Wire::Decoded<R> decoded) {
    std::string decodeError;
    if (decoded.error)
        decodeError = std::string(Presentation::toWireName(decoded.error->code)) + ": " + decoded.error->message;
    INFO(operation << ": tresult " << reply.result << ", document " << reply.document << ", decode error "
                   << decodeError);
    REQUIRE(reply.result == kResultOk);
    REQUIRE(decoded.value.has_value());
    return std::move(*decoded.value);
}

std::string_view operationName(Presentation::PresentationOperation operation) {
    return Presentation::toWireName(operation);
}

// ------------------------------------------------------------------------------
// FR-054 issuer (no Catch2 macro: it runs on a request thread)
// ------------------------------------------------------------------------------

struct IssuerRun {
    FixtureIssuerResult result;
    bool hung = false;           // a wait passed its hang guard, the run was aborted, or the issuer threw
    std::string firstProblem;    // the first outcome that was not completed, for the failure message
};

void noteProblem(IssuerRun& run, std::string text) {
    if (run.firstProblem.empty())
        run.firstProblem = std::move(text);
}

std::optional<Presentation::OperationRecord> queryRecord(FixtureSession& session, OperationId operationId,
                                                         bool& noRecord) {
    noRecord = false;
    const FixtureTransportReply reply =
        session.call(operationName(Presentation::PresentationOperation::GetOperationStatus),
                     Wire::encodeOperationIdRequest(operationId));
    if (reply.result != kResultOk)
        return std::nullopt;
    const Wire::Decoded<Presentation::OperationStatusResponse> decoded =
        Wire::decodeOperationStatusResponse(reply.document);
    if (!decoded.value)
        return std::nullopt;
    if (decoded.value->error) {
        noRecord = true;
        return std::nullopt;
    }
    return decoded.value->result;
}

// Waits until the oldest operation in flight is terminal, read through get_operation_status (FR-054), and counts it;
// false when the run must stop.
bool retireOldest(FixtureSession& session, std::deque<OperationId>& inFlight, const FixtureIssuerOptions& options,
                  const std::atomic<bool>& abort, IssuerRun& run) {
    const OperationId operationId = inFlight.front();
    const auto deadline = std::chrono::steady_clock::now() + options.hangGuard;
    for (;;) {
        bool noRecord = false;
        const std::optional<Presentation::OperationRecord> record = queryRecord(session, operationId, noRecord);
        if (noRecord) {
            ++run.result.failed;
            noteProblem(run, "operation " + std::to_string(operationId) + " has no record");
            inFlight.pop_front();
            return true;
        }
        if (record && isTerminal(record->status)) {
            if (record->status == OperationStatus::Completed) {
                ++run.result.completed;
            } else {
                ++run.result.failed;
                noteProblem(run, "operation " + std::to_string(operationId) + " ended " +
                                     std::string(Presentation::toWireName(record->status)));
            }
            inFlight.pop_front();
            return true;
        }
        if (abort.load(std::memory_order_acquire)) {
            run.hung = true;
            noteProblem(run, "the issuer was aborted by the UI thread");
            return false;
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            run.hung = true;
            noteProblem(run, "operation " + std::to_string(operationId) + " not terminal within the hang guard");
            return false;
        }
        std::this_thread::yield();
    }
}

void issueAlternatingSelects(FixtureSession& session, const FixtureIssuerOptions& options,
                             const std::atomic<bool>& abort, IssuerRun& run) noexcept {
    try {
        std::deque<OperationId> inFlight;
        const auto maxInFlight = static_cast<std::size_t>(options.maxInFlight);
        for (int i = 0; i < options.operations; ++i) {
            while (inFlight.size() >= maxInFlight) {
                if (!retireOldest(session, inFlight, options, abort, run))
                    return;
            }
            Presentation::ActionRequest request;
            request.elementId = std::string(kIssuerTabs[static_cast<std::size_t>(i) % kIssuerTabs.size()]);
            request.action = Presentation::ActionType::Select;
            const FixtureTransportReply reply =
                session.call(operationName(Presentation::PresentationOperation::PerformPresentationAction),
                             Wire::encodePresentationRequest(request));
            const Wire::Decoded<Presentation::ActionResponse> decoded =
                reply.result == kResultOk ? Wire::decodeActionResponse(reply.document)
                                          : Wire::Decoded<Presentation::ActionResponse>{};
            if (decoded.value && (decoded.value->status == OperationStatus::Accepted ||
                                  decoded.value->status == OperationStatus::Pending)) {
                inFlight.push_back(decoded.value->operationId);
                continue;
            }
            ++run.result.rejected;
            if (decoded.value && decoded.value->error && decoded.value->error->reason == kTooManyPendingReason)
                ++run.result.tooManyPending;
            noteProblem(run, "select " + request.elementId + " rejected: " + reply.document);
        }
        while (!inFlight.empty()) {
            if (!retireOldest(session, inFlight, options, abort, run))
                return;
        }
    } catch (const std::exception& error) {
        run.hung = true;
        noteProblem(run, std::string("the issuer threw: ") + error.what());
    } catch (...) {
        run.hung = true;
        noteProblem(run, "the issuer threw an unknown exception");
    }
}

// Aborts and joins the issuer thread when the UI thread leaves runIssuerWhileDraining, by return or by an exception.
class IssuerJoinOnExit {
public:
    IssuerJoinOnExit(std::atomic<bool>& abort, std::thread& thread) noexcept : abort_(abort), thread_(thread) {}
    ~IssuerJoinOnExit() {
        abort_.store(true, std::memory_order_release);
        if (thread_.joinable())
            thread_.join();
    }
    IssuerJoinOnExit(const IssuerJoinOnExit&) = delete;
    IssuerJoinOnExit& operator=(const IssuerJoinOnExit&) = delete;
    IssuerJoinOnExit(IssuerJoinOnExit&&) = delete;
    IssuerJoinOnExit& operator=(IssuerJoinOnExit&&) = delete;

private:
    std::atomic<bool>& abort_;
    std::thread& thread_;
};

} // namespace

// ------------------------------------------------------------------------------
// PD7 bundle locator (FR-007)
// ------------------------------------------------------------------------------

FixtureBundleLocation findFixtureBundle(std::string_view bundleName) {
    const fs::path executableDir = executableDirectory();
    if (executableDir.empty())
        return refuse("GetModuleFileNameW gave no path for the test executable");
    const fs::path treeRoot = treeRootOf(executableDir);
    if (treeRoot.empty())
        return refuse("the test executable " + utf8(executableDir) + " is not under a bin/ directory of a build tree");

    const fs::path bundleFile = fs::path(std::string(bundleName) + ".vst3");
    const fs::path configDir = fs::path(std::string(kConfig));

    // 1 to 3 levels up from the executable, the first VST3/<config>/<name>.vst3 that exists; only this configuration.
    std::error_code error;
    fs::path dir = executableDir;
    for (int level = 1; level <= kMaxWalkLevels; ++level) {
        const fs::path parent = dir.parent_path();
        if (parent.empty() || parent == dir)
            break;
        dir = parent;
        const fs::path candidate = dir / "VST3" / configDir / bundleFile;
        if (fs::exists(candidate, error))
            return acceptFound(candidate, treeRoot);
    }

    // Fallback: the bundle directory of this configuration, resolved at build time.
    const fs::path fallback = fs::path(KRATE_DEMO_FIXTURE_BUILD_BUNDLE_DIR) / bundleFile;
    if (fs::exists(fallback, error))
        return acceptFound(fallback, treeRoot);

    return refuse("no " + utf8(bundleFile) + " under VST3/" + std::string(kConfig) + " within " +
                  std::to_string(kMaxWalkLevels) + " levels of " + utf8(executableDir) + ", nor at " + utf8(fallback));
}

FixtureBundleLocation checkBundlePath(const fs::path& candidate, const fs::path& allowedRoot) {
    const fs::path bundle = canonicalOrEmpty(candidate);
    if (bundle.empty())
        return refuse("cannot resolve " + utf8(candidate));
    const fs::path root = canonicalOrEmpty(allowedRoot);
    if (root.empty())
        return refuse("cannot resolve the allowed root " + utf8(allowedRoot));

    for (const fs::path& systemRoot : systemVst3Roots()) {
        if (isWithin(bundle, systemRoot))
            return refuse(utf8(bundle) + " lies under the system VST3 folder " + utf8(systemRoot));
    }
    if (!isWithin(bundle, root))
        return refuse(utf8(bundle) + " lies outside the build tree " + utf8(root));
    const fs::path expectedDir = root / "VST3" / fs::path(std::string(kConfig));
    if (!samePath(bundle.parent_path(), expectedDir))
        return refuse(utf8(bundle) + " is not in " + utf8(expectedDir) +
                      ", the bundle directory of this configuration");
    if (folded(bundle.extension()) != L".vst3")
        return refuse(utf8(bundle) + " is not a .vst3 bundle");
    return {.path = bundle, .refusal = {}};
}

// ------------------------------------------------------------------------------
// FixtureRecordingReceiver
// ------------------------------------------------------------------------------

tresult PLUGIN_API FixtureRecordingReceiver::queryInterface(const TUID iid, void** obj) {
    if (obj == nullptr)
        return kInvalidArgument;
    if (FUnknownPrivate::iidEqual(iid, FUnknown::iid) ||
        FUnknownPrivate::iidEqual(iid, Presentation::IPresentationEventReceiver::iid)) {
        addRef();
        *obj = static_cast<Presentation::IPresentationEventReceiver*>(this);
        return kResultOk;
    }
    *obj = nullptr;
    return kNoInterface;
}

uint32 PLUGIN_API FixtureRecordingReceiver::addRef() {
    return refCount_.fetch_add(1, std::memory_order_relaxed) + 1;
}

uint32 PLUGIN_API FixtureRecordingReceiver::release() {
    const uint32 remaining = refCount_.fetch_sub(1, std::memory_order_acq_rel) - 1;
    if (remaining == 0)
        delete this;
    return remaining;
}

void PLUGIN_API FixtureRecordingReceiver::onPresentationEventDocument(const char8* json, int32 bytes) {
    std::string document;
    if (json != nullptr && bytes > 0)
        document.assign(json, static_cast<std::size_t>(bytes));
    record(document);
}

// Decoded outside the lock; a document that does not decode is recorded with no event.
void FixtureRecordingReceiver::record(const std::string& document) {
    Wire::Decoded<Presentation::PresentationEvent> decoded = Wire::decodePresentationEvent(document);
    {
        const std::scoped_lock lock(mutex_);
        records_.push_back(Record{.document = document, .thread = std::this_thread::get_id(), .event = std::move(decoded.value)});
    }
    if (onEvent)
        onEvent(document);
}

std::vector<FixtureRecordingReceiver::Record> FixtureRecordingReceiver::records() const {
    const std::scoped_lock lock(mutex_);
    return records_;
}

std::size_t FixtureRecordingReceiver::count() const {
    const std::scoped_lock lock(mutex_);
    return records_.size();
}

void FixtureRecordingReceiver::clear() {
    const std::scoped_lock lock(mutex_);
    records_.clear();
}

// ------------------------------------------------------------------------------
// FixtureSession
// ------------------------------------------------------------------------------

FixtureSession::FixtureSession(Drain drain)
    : processor_(Steinberg::owned(new FixtureProcessor())),
      controller_(Steinberg::owned(new FixtureController())),
      receiver_(Steinberg::owned(new FixtureRecordingReceiver())) {
    FixtureTestAccess::setUidescPath(*controller_, KRATE_DEMO_FIXTURE_UIDESC);
    REQUIRE(processor_->initialize(nullptr) == kResultOk);
    REQUIRE(controller_->initialize(nullptr) == kResultOk);
    // The seams live in the provider, which initialize() creates.
    if (drain == Drain::Explicit)
        FixtureTestAccess::seams(*controller_).drain = DrainTrigger::Explicit;
    // The event route, on this (the UI) thread. The result is not a precondition: a case that needs events requires
    // them to arrive.
    static_cast<void>(controller_->setPresentationEventReceiver(
        static_cast<Presentation::IPresentationEventReceiver*>(receiver_.get())));
}

FixtureSession::~FixtureSession() {
    closeEditor();
    controller_->terminate();
    processor_->terminate();
}

FixtureController& FixtureSession::controller() {
    return *controller_;
}

FixtureProcessor& FixtureSession::processor() {
    return *processor_;
}

void FixtureSession::openEditor() {
    if (editor_)
        return;
    Krate::TestSupport::ensureVstguiInitialized();
    IPlugView* view = controller_->createView(Vst::ViewType::kEditor);
    REQUIRE(view != nullptr);
    const tresult attached = view->attached(nullptr, Krate::TestSupport::nativePlatformType());
    if (attached != kResultTrue) {
        view->release();
        FAIL("FixtureSession::openEditor: attached() did not return kResultTrue");
    }
    editor_ = Steinberg::owned(view);
}

void FixtureSession::closeEditor() {
    if (!editor_)
        return;
    editor_->removed();
    editor_ = nullptr;
}

bool FixtureSession::editorOpen() const {
    return static_cast<bool>(editor_);
}

void FixtureSession::drain() {
    FixtureTestAccess::drain(*controller_);
}

FixtureRecordingReceiver& FixtureSession::receiver() {
    return *receiver_;
}

// queryInterface for IPresentationTransport::iid, then invokePresentationOperation into a PresentationResponseStream.
// Any thread; no Catch2 macro. The name is copied so the transport gets the NUL-terminated string it requires.
FixtureTransportReply FixtureSession::call(std::string_view operation, std::string_view requestJson) {
    void* object = nullptr;
    const tresult queried = controller_->queryInterface(Presentation::IPresentationTransport::iid, &object);
    if (queried != kResultOk || object == nullptr)
        return {.result = queried == kResultOk ? kNoInterface : queried, .document = {}};
    const IPtr<Presentation::IPresentationTransport> transport =
        Steinberg::owned(static_cast<Presentation::IPresentationTransport*>(object));

    const IPtr<Presentation::PresentationResponseStream> stream =
        Steinberg::owned(new Presentation::PresentationResponseStream());
    const std::string name(operation);
    const tresult result = transport->invokePresentationOperation(
        name.c_str(), requestJson.data(), static_cast<int32>(requestJson.size()), static_cast<IBStream*>(stream.get()));
    return {.result = result, .document = stream->bytes()};
}

Presentation::NegotiateResponse FixtureSession::negotiate(Presentation::VersionRange offered) {
    const std::string_view name = operationName(Presentation::PresentationOperation::NegotiatePresentationVersion);
    const FixtureTransportReply reply = call(name, Wire::encodePresentationRequest(offered));
    return requireDecoded(name, reply, Wire::decodeNegotiateResponse(reply.document));
}

Presentation::CapabilitiesResponse FixtureSession::capabilities() {
    const std::string_view name = operationName(Presentation::PresentationOperation::GetPresentationCapabilities);
    const FixtureTransportReply reply = call(name, Wire::encodeEmptyRequest());
    return requireDecoded(name, reply, Wire::decodeCapabilitiesResponse(reply.document));
}

Presentation::LifecycleResponse FixtureSession::lifecycle() {
    const std::string_view name = operationName(Presentation::PresentationOperation::GetLifecycleStatus);
    const FixtureTransportReply reply = call(name, Wire::encodeEmptyRequest());
    return requireDecoded(name, reply, Wire::decodeLifecycleResponse(reply.document));
}

Presentation::SchemaResponse FixtureSession::schema() {
    const std::string_view name = operationName(Presentation::PresentationOperation::GetPresentationSchema);
    const FixtureTransportReply reply = call(name, Wire::encodeEmptyRequest());
    return requireDecoded(name, reply, Wire::decodeSchemaResponse(reply.document));
}

Presentation::StateResponse FixtureSession::state(const Presentation::StateQuery& query) {
    const std::string_view name = operationName(Presentation::PresentationOperation::GetPresentationState);
    const FixtureTransportReply reply = call(name, Wire::encodePresentationRequest(query));
    return requireDecoded(name, reply, Wire::decodeStateResponse(reply.document));
}

Presentation::OperationStatusResponse FixtureSession::status(OperationId operationId) {
    const std::string_view name = operationName(Presentation::PresentationOperation::GetOperationStatus);
    const FixtureTransportReply reply = call(name, Wire::encodeOperationIdRequest(operationId));
    return requireDecoded(name, reply, Wire::decodeOperationStatusResponse(reply.document));
}

Presentation::ActionResponse FixtureSession::perform(const Presentation::ActionRequest& request) {
    const std::string_view name = operationName(Presentation::PresentationOperation::PerformPresentationAction);
    const FixtureTransportReply reply = call(name, Wire::encodePresentationRequest(request));
    return requireDecoded(name, reply, Wire::decodeActionResponse(reply.document));
}

Presentation::StateChangeResponse FixtureSession::setState(const Presentation::StateChangeRequest& request) {
    const std::string_view name = operationName(Presentation::PresentationOperation::SetPresentationState);
    const FixtureTransportReply reply = call(name, Wire::encodePresentationRequest(request));
    return requireDecoded(name, reply, Wire::decodeStateChangeResponse(reply.document));
}

Presentation::CancelResponse FixtureSession::cancel(OperationId operationId) {
    const std::string_view name = operationName(Presentation::PresentationOperation::CancelOperation);
    const FixtureTransportReply reply = call(name, Wire::encodeOperationIdRequest(operationId));
    return requireDecoded(name, reply, Wire::decodeCancelResponse(reply.document));
}

Presentation::ActionResponse FixtureSession::clearAll(const Presentation::OperationOptions& options) {
    const std::string_view name = operationName(Presentation::PresentationOperation::ClearAllHighlights);
    const FixtureTransportReply reply = call(name, Wire::encodePresentationRequest(options));
    return requireDecoded(name, reply, Wire::decodeActionResponse(reply.document));
}

Presentation::ActionResponse FixtureSession::reset(const Presentation::OperationOptions& options) {
    const std::string_view name = operationName(Presentation::PresentationOperation::ResetPresentationState);
    const FixtureTransportReply reply = call(name, Wire::encodePresentationRequest(options));
    return requireDecoded(name, reply, Wire::decodeActionResponse(reply.document));
}

// UI thread: get_operation_status, then one drain, until the record is terminal; FAILs at the guard.
Presentation::OperationRecord FixtureSession::waitTerminal(OperationId operationId, std::chrono::seconds guard) {
    INFO("waitTerminal: operation " << operationId);
    const auto deadline = std::chrono::steady_clock::now() + guard;
    for (;;) {
        const Presentation::OperationStatusResponse response = status(operationId);
        if (response.error)
            FAIL("get_operation_status answered " << Presentation::toWireName(response.error->code) << ": "
                                                  << response.error->message);
        REQUIRE(response.result.has_value());
        if (isTerminal(requireValue(response.result).status))
            return *response.result;
        if (std::chrono::steady_clock::now() >= deadline)
            FAIL("not terminal within the " << guard.count() << " s guard; last status "
                                            << Presentation::toWireName(requireValue(response.result).status));
        drain();
    }
}

// ------------------------------------------------------------------------------
// FixtureDs7DeltaGuard
// ------------------------------------------------------------------------------

FixtureDs7DeltaGuard::FixtureDs7DeltaGuard(Ds7Mode mode)
    : mode_(mode),
      violationsAtStart_(FixtureTestAccess::uiThreadViolations()),
      checkedAtStart_(FixtureTestAccess::checkedMutations()),
      uncaughtAtStart_(std::uncaught_exceptions()) {}

FixtureDs7DeltaGuard::~FixtureDs7DeltaGuard() {
    if (clean_ || std::uncaught_exceptions() > uncaughtAtStart_)
        return;
    const std::uint64_t violationDelta = FixtureTestAccess::uiThreadViolations() - violationsAtStart_;
    const std::uint64_t checkedDelta = FixtureTestAccess::checkedMutations() - checkedAtStart_;
    CHECK(violationDelta == 0u);
    if (mode_ == Ds7Mode::Default)
        CHECK(checkedDelta >= 1u);
}

void FixtureDs7DeltaGuard::requireClean() {
    const std::uint64_t violationDelta = FixtureTestAccess::uiThreadViolations() - violationsAtStart_;
    const std::uint64_t checkedDelta = FixtureTestAccess::checkedMutations() - checkedAtStart_;
    std::ostringstream line;
    line << R"(P3-04-RESULT {"case":")" << jsonEscaped(Catch::getResultCapture().getCurrentTestName())
         << R"(","checkedDelta":)" << checkedDelta << ",\"violationDelta\":" << violationDelta << R"(,"mode":")"
         << (mode_ == Ds7Mode::Default ? "default" : "violationsOnly") << "\"}";
    std::cout << line.str() << '\n';
    clean_ = true;   // the checks below run here; the destructor never repeats them
    REQUIRE(violationDelta == 0u);
    if (mode_ == Ds7Mode::Default)
        REQUIRE(checkedDelta >= 1u);
}

// ------------------------------------------------------------------------------
// FR-052 comparison
// ------------------------------------------------------------------------------

// Exactly FR-052's four view fields against get_presentation_state for every element: the visible page (each tab's
// selected, the top-level selectedTab, and the visible flag of the elements on the controls page), whether the popup
// overlay is attached (open), whether the highlight overlay is attached (highlighted present), whether the tooltip view
// is shown (tooltipVisible). No control value: elementState has none, and a value is parameter state.
void requireStateEqualsViews(FixtureSession& session) {
    FixtureController& controller = session.controller();
    REQUIRE(std::this_thread::get_id() == FixtureTestAccess::uiThread(controller));
    const FixtureViewState views = FixtureTestAccess::views(controller);
    REQUIRE(views.editorOpen);

    const Presentation::StateResponse response = session.state();
    if (response.error)
        FAIL("get_presentation_state answered " << Presentation::toWireName(response.error->code) << ": "
                                                << response.error->message);
    REQUIRE(response.result.has_value());
    const Presentation::PresentationState& state = requireValue(response.result).state;
    REQUIRE_FALSE(state.elements.empty());

    if (state.selectedTab)
        REQUIRE(*state.selectedTab == views.selectedTab);

    const auto highlightedInViews = [&views](std::string_view id) {
        return std::find(views.highlighted.begin(), views.highlighted.end(), id) != views.highlighted.end();
    };

    for (const Presentation::ElementStateEntry& entry : state.elements) {
        const std::string_view id = entry.elementId;
        const Presentation::ElementState& element = entry.state;
        INFO("element " << entry.elementId);

        if (id == kControlsTab || id == kAboutTab) {
            // A top-level tab: visible whenever the editor exists (presentation-api.md:353-356).
            REQUIRE(element.visible == std::optional<bool>{views.editorOpen});
            REQUIRE(element.selected.has_value());
            REQUIRE(*element.selected == (views.selectedTab == id));
        } else if (id == kModePopup || id == kGainControl || id == kGainTooltip || id == kTonePanel) {
            // On the controls page (FR-004): visible exactly while that page is shown.
            REQUIRE(element.visible == std::optional<bool>{views.controlsPageVisible});
        } else if (id == kScrollArea || id == kNotesRegion) {
            // On the about page. Visibility follows the parents alone: scrolled out of view is still visible.
            REQUIRE(element.visible == std::optional<bool>{views.selectedTab == kAboutTab});
        } else if (id == kHeaderSection) {
            // Top level, on no page: visible whenever the editor exists. A section reports no expansion.
            REQUIRE(element.visible == std::optional<bool>{views.editorOpen});
            REQUIRE_FALSE(element.expanded.has_value());
        } else {
            FAIL("get_presentation_state names an element the fixture does not have");
        }

        if (id == kModePopup)
            REQUIRE(element.open == std::optional<bool>{views.modePopupOpen});

        REQUIRE(element.highlighted.has_value() == highlightedInViews(id));

        if (id == kGainTooltip)
            REQUIRE(element.tooltipVisible == std::optional<bool>{views.tooltipShown});

        if (id == kTonePanel)
            REQUIRE(element.expanded == std::optional<bool>{views.panelExpanded});

        if (id == kScrollArea) {
            REQUIRE(element.scrollFraction.has_value());
            REQUIRE(requireValue(element.scrollFraction).vertical ==
                    Catch::Approx(views.scrollVertical).margin(kFractionTolerance));
        }
    }

    // Every highlight overlay attached in the views belongs to an element the answer lists.
    for (const std::string& highlighted : views.highlighted) {
        INFO("highlighted in the views: " << highlighted);
        const bool listed = std::any_of(state.elements.begin(), state.elements.end(),
                                        [&highlighted](const Presentation::ElementStateEntry& entry) {
                                            return entry.elementId == highlighted;
                                        });
        REQUIRE(listed);
    }
}

// ------------------------------------------------------------------------------
// FR-054 issuer
// ------------------------------------------------------------------------------

// A request thread issues select, alternating between the two tabs, at most maxInFlight non-terminal, each wait under
// the hang guard; this thread (the UI thread) drains until the issuer is done. If this thread unwinds (an assertion in
// onEachDrain), the issuer is aborted and joined before the session can be touched again.
FixtureIssuerResult runIssuerWhileDraining(FixtureSession& session, FixtureIssuerOptions options,
                                           const std::function<void()>& onEachDrain) {
    REQUIRE(options.operations >= 0);
    REQUIRE(options.maxInFlight >= 1);
    REQUIRE(std::this_thread::get_id() == FixtureTestAccess::uiThread(session.controller()));

    IssuerRun run;
    std::atomic<bool> abort{false};
    std::atomic<bool> done{false};
    std::thread issuer([&session, &options, &abort, &done, &run] {
        issueAlternatingSelects(session, options, abort, run);
        done.store(true, std::memory_order_release);
    });
    const IssuerJoinOnExit joinOnExit(abort, issuer);

    while (!done.load(std::memory_order_acquire)) {
        session.drain();
        if (onEachDrain)
            onEachDrain();
        std::this_thread::yield();
    }
    issuer.join();

    INFO("issuer: completed " << run.result.completed << ", rejected " << run.result.rejected << ", failed "
                              << run.result.failed << ", too_many_pending_operations " << run.result.tooManyPending
                              << "; first problem: " << run.firstProblem);
    if (run.hung)
        FAIL("the FR-054 issuer did not finish");
    return run.result;
}

} // namespace Krate::DemoFixture::Test
