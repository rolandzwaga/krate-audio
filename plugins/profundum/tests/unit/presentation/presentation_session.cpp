// The session of the presentation cases (presentation_session.h).

#include "presentation_session.h"

#include "presentation_test_access.h"

#include "presentation/presentation_wire_codec.h"
#include "presentation/vst3/presentation_host_adapter.h"

#include "pluginterfaces/base/funknownimpl.h"
#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <chrono>
#include <cstddef>
#include <exception>
#include <fstream>
#include <functional>
#include <ios>
#include <iterator>
#include <mutex>
#include <optional>
#include <random>
#include <stdexcept>
#include <system_error>
#include <utility>

#if KRATE_PRESENTATION_API

namespace ProfundumPluginTest {

namespace {

/// The update state under the settings root (plugins/shared/src/platform/preset_paths.cpp, getAppSettingsDirectory).
std::filesystem::path updateStateFile(const std::filesystem::path& settingsRoot) {
    return settingsRoot / "Krate Audio" / "Profundum" / "update_state.json";
}

/// Writes an update state whose last check is now, so the checker's cooldown is running. Returns the exact text.
std::string writeSeed(const std::filesystem::path& settingsRoot) {
    const auto now = std::chrono::duration_cast<std::chrono::seconds>(
                         std::chrono::system_clock::now().time_since_epoch())
                         .count();
    std::string text = R"({"last_check_epoch":)" + std::to_string(now) + "}";
    const std::filesystem::path file = updateStateFile(settingsRoot);
    std::filesystem::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << text;
    out.close();
    REQUIRE(out.good());
    return text;
}

/// Records every edit call with its value, in order, and passes each call on to the session's counting handler.
struct EditRecorder
    : Steinberg::U::Implements<
          Steinberg::U::Directly<Steinberg::Vst::IComponentHandler, Steinberg::Vst::IComponentHandler2>> {
    std::vector<HostEdit> edits;
    RecordingComponentHandler* next = nullptr;  // set before the controller gets this handler

    Steinberg::tresult PLUGIN_API beginEdit(Steinberg::Vst::ParamID id) override {
        edits.push_back({.call = HostEdit::Call::Begin, .id = id, .value = 0.0});
        return next->beginEdit(id);
    }
    Steinberg::tresult PLUGIN_API performEdit(Steinberg::Vst::ParamID id, Steinberg::Vst::ParamValue value) override {
        edits.push_back({.call = HostEdit::Call::Perform, .id = id, .value = value});
        return next->performEdit(id, value);
    }
    Steinberg::tresult PLUGIN_API endEdit(Steinberg::Vst::ParamID id) override {
        edits.push_back({.call = HostEdit::Call::End, .id = id, .value = 0.0});
        return next->endEdit(id);
    }
    Steinberg::tresult PLUGIN_API restartComponent(Steinberg::int32 flags) override {
        return next->restartComponent(flags);
    }
    Steinberg::tresult PLUGIN_API setDirty(Steinberg::TBool state) override { return next->setDirty(state); }
    Steinberg::tresult PLUGIN_API requestOpenEditor(Steinberg::FIDString name) override {
        return next->requestOpenEditor(name);
    }
    Steinberg::tresult PLUGIN_API startGroupEdit() override { return next->startGroupEdit(); }
    Steinberg::tresult PLUGIN_API finishGroupEdit() override { return next->finishGroupEdit(); }
};

/// The value a case needs. The second check never fires: it repeats the REQUIRE in a form that clang-tidy follows
/// (bugprone-unchecked-optional-access).
template <typename T>
[[nodiscard]] T requireValue(std::optional<T> value) {
    REQUIRE(value.has_value());
    if (!value.has_value()) {
        throw std::logic_error("requireValue: REQUIRE did not end the test");
    }
    return std::move(*value);
}

/// The response of one call. A call without one (no interface, a transport failure, a document that does not decode)
/// ends the case; a contract error is a response.
template <typename Response>
[[nodiscard]] Response responseOf(Presentation::PresentationHostAdapter::HostResult<Response> result) {
    using Failure = Presentation::PresentationHostAdapter::HostCallError;
    const bool interfaceMissing = result.failure == Failure::NotSupported;
    const bool malformed = result.failure == Failure::MalformedResponse;
    INFO("transport result " << result.transportResult << ", interface missing " << interfaceMissing
                             << ", response malformed " << malformed);
    return requireValue(std::move(result.response));
}

/// Gives the parent window the size of the editor, as a host does.
void fitWindow(Steinberg::IPlugView& view, NeverShownParentWindow& window) {
    Steinberg::ViewRect size;
    view.getSize(&size);
    window.setClientSize(size.getWidth(), size.getHeight());
}

}  // namespace

struct PresentationSession::Recording {
    explicit Recording(const PresentationSessionOptions& sessionOptions) : options(sessionOptions) {}

    void receive(std::string_view document) {
        // Copies, because the observer may cause another event or replace itself.
        const std::string received(document);
        const std::function<void(const std::string&)> observer = eventObserver;
        events.push_back(received);
        if (observer) {
            observer(received);
        }
    }

    PresentationSessionOptions options;
    bool initialized = false;                                     // between initialize and terminate
    EditRecorder handler;                                         // the component handler the controller gets
    std::unique_ptr<Presentation::PresentationHostAdapter> host;  // holds a reference to the controller
    std::unique_ptr<HeadlessEditor> headless;                     // while the first editor is open and headless

    // UI thread only, as the plugin's event delivery is.
    std::vector<std::string> events;
    std::size_t eventsTaken = 0;     // by takeEvents
    std::size_t documentsTaken = 0;  // by takeEventDocuments
    std::function<void(const std::string&)> eventObserver;

    // The provider calls the two seams from any thread, with its own locks held. Nothing is called with one of these
    // locks held, so they cannot deadlock with it.
    std::mutex endedLock;
    std::vector<Presentation::OperationRecord> ended;
    std::mutex clockLock;
    std::optional<std::chrono::steady_clock::time_point> fixedNow;  // empty = the real clock
};

std::vector<std::string> compareSettings(const std::string& seedBefore, const std::filesystem::path& folder) {
    std::vector<std::string> differences;
    const std::filesystem::path seedFile = updateStateFile(folder);

    std::ifstream in(seedFile, std::ios::binary);
    if (!in.is_open()) {
        differences.emplace_back("the seeded update_state.json cannot be read");
    } else {
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        if (text != seedBefore) {
            std::string difference = "update_state.json changed from " + seedBefore;
            difference += " to " + text;
            differences.push_back(std::move(difference));
        }
    }

    std::error_code ec;
    std::filesystem::recursive_directory_iterator it(folder, ec);
    for (; !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
        std::error_code typeError;
        if (!it->is_directory(typeError) && it->path() != seedFile) {
            differences.push_back("an extra file: " + it->path().string());
        }
    }
    if (ec) {
        differences.push_back("the settings folder cannot be listed: " + ec.message());
    }
    return differences;
}

PresentationSession::PresetDirs::PresetDirs() {
    std::random_device random;
    root = std::filesystem::temp_directory_path() /
           ("krate-profundum-presentation-" + std::to_string(random()) + "-" + std::to_string(random()));
    user = root / "user";
    factory = root / "factory";
    std::filesystem::create_directories(user);
    std::filesystem::create_directories(factory);
}

PresentationSession::PresetDirs::~PresetDirs() {
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
}

// ------------------------------------------------------------------------------
// Lifecycle
// ------------------------------------------------------------------------------

PresentationSession::PresentationSession() : PresentationSession(PresentationSessionOptions{}) {}

PresentationSession::PresentationSession(const PresentationSessionOptions& options)
    : seed_(writeSeed(redirect_.root())),
      recording_(std::make_shared<Recording>(options)),
      controller_(Steinberg::owned(new ::Profundum::Controller())) {
    Recording* const recording = recording_.get();  // outlives the controller, and with it the seams
    recording->handler.next = &handler_;

    // Before initialize, which starts the service.
    Presentation::PresentationTestSeams& seams = Presentation::PresentationTestAccess::seams(*controller_);
    seams.clock = [recording] {
        const std::scoped_lock lock(recording->clockLock);
        return recording->fixedNow.value_or(std::chrono::steady_clock::now());
    };
    seams.onOperationEnded = [recording](const Presentation::OperationRecord& record) {
        const std::scoped_lock lock(recording->endedLock);
        recording->ended.push_back(record);
    };
    recording->host = std::make_unique<Presentation::PresentationHostAdapter>(controller_.get());

    if (!options.startController) {
        return;
    }
    try {
        reinitialize();
        if (options.editor != SessionEditor::None) {
            const bool opened = openEditor();
            REQUIRE(opened);
        }
    } catch (...) {
        // A throw here runs no destructor, and handler_ would go before the controller.
        closeEditors();
        releaseController();
        throw;
    }
}

PresentationSession::~PresentationSession() {
    closeEditors();
    releaseController();
    try {
        const std::vector<std::string> differences = compareSettings(seed_, redirect_.root());
        for (const std::string& difference : differences) {
            UNSCOPED_INFO(difference);
        }
        CHECK(differences.empty());  // SC-037; CHECK does not throw
    } catch (const std::exception& error) {
        FAIL_CHECK("SC-037: the settings folder cannot be compared: " << error.what());
    }
}

void PresentationSession::reinitialize() {
    closeEditors();  // their preset browser and update banner point into what initialize replaces
    terminateController();
    const Steinberg::tresult started = controller_->initialize(nullptr);
    REQUIRE(started == Steinberg::kResultOk);
    recording_->initialized = true;
    controller_->replacePresetManagerForTest(presetDirs_.user, presetDirs_.factory);
    controller_->setComponentHandler(&recording_->handler);
    // terminate dropped the receiver of an earlier start.
    const Steinberg::tresult received = recording_->host->setEventCallback(
        [recording = recording_.get()](std::string_view document) { recording->receive(document); });
    CHECK(received == Steinberg::kResultOk);
}

void PresentationSession::terminateController() {
    if (!recording_->initialized) {
        return;
    }
    recording_->initialized = false;
    controller_->terminate();  // with the component handler still set: a pick that is still fading reaches the host
}

bool PresentationSession::openEditor() {
    if (recording_->options.editor != SessionEditor::Headless) {
        return openRealEditor(WhichEditor::First);
    }
    EditorSlot& first = slot(WhichEditor::First);
    REQUIRE(first.editor == nullptr);
    auto headless = std::make_unique<HeadlessEditor>(controller_.get());
    if (headless->frame() == nullptr) {
        return false;
    }
    first.editor = headless->editor();
    recording_->headless = std::move(headless);
    return true;
}

bool PresentationSession::openSecondEditor() { return openRealEditor(WhichEditor::Second); }

bool PresentationSession::openRealEditor(WhichEditor which) {
    EditorSlot& opened = slot(which);
    REQUIRE(opened.editor == nullptr);
    Krate::TestSupport::ensureVstguiInitialized();
    const std::string uidescPath = std::string(PROFUNDUM_RESOURCES_DIR) + "/editor.uidesc";
    opened.editor = new Krate::Plugins::KrateVST3Editor(controller_.get(), "editor", uidescPath.c_str());
    ::Profundum::Controller::configureEditorZoom(*opened.editor);  // as Controller::createView does

    Steinberg::IPlugView* view = opened.editor;
    fitWindow(*view, opened.window);
    view->setFrame(&opened.plugFrame);
    if (view->attached(opened.window.handle(), Krate::TestSupport::nativePlatformType()) != Steinberg::kResultTrue) {
        view->setFrame(nullptr);
        view->release();
        opened.editor = nullptr;
        return false;
    }
    fitWindow(*view, opened.window);  // a remembered zoom step resizes the editor while it opens
    return true;
}

void PresentationSession::closeEditor(WhichEditor which) {
    EditorSlot& closing = slot(which);
    if (closing.editor == nullptr) {
        return;
    }
    if (which == WhichEditor::First && recording_->headless != nullptr) {
        recording_->headless.reset();  // holds the editor's one reference
        closing.editor = nullptr;
        return;
    }
    Steinberg::IPlugView* view = closing.editor;
    view->removed();
    view->setFrame(nullptr);
    view->release();
    closing.editor = nullptr;
}

void PresentationSession::closeEditors() {
    closeEditor(WhichEditor::Second);
    closeEditor(WhichEditor::First);
}

void PresentationSession::releaseController() {
    if (controller_.get() == nullptr) {
        return;
    }
    terminateController();
    controller_->setComponentHandler(nullptr);
    recording_->host.reset();  // its reference would keep the controller alive
    controller_.reset();
}

void PresentationSession::drain() {
    const bool anyOpen = editor(WhichEditor::First) != nullptr || editor(WhichEditor::Second) != nullptr;
    REQUIRE(anyOpen);  // without one no tick comes
    const std::uint64_t before = Presentation::PresentationTestAccess::tickCount(controller());
    const bool ticked =
        pumpUntil([this, before] { return Presentation::PresentationTestAccess::tickCount(controller()) > before; });
    REQUIRE(ticked);
}

void PresentationSession::tickNow() const {
    const std::uint64_t before = Presentation::PresentationTestAccess::tickCount(controller());
    dispatchWaitingMessages();
    if (Presentation::PresentationTestAccess::tickCount(controller()) == before) {
        Presentation::PresentationTestAccess::fireTimer(controller());
    }
    REQUIRE(Presentation::PresentationTestAccess::tickCount(controller()) > before);
}

void PresentationSession::setZoom(int percent, WhichEditor which) {
    EditorSlot& target = slot(which);
    REQUIRE(target.editor != nullptr);
    target.editor->setZoomStep(Krate::Plugins::nearestEditorZoomStep(percent / 100.0));
    // Fails for a percent that is no step, and when the editor kept its previous step.
    REQUIRE(target.editor->getZoomFactor() * 100.0 == Catch::Approx(static_cast<double>(percent)));
    fitWindow(*target.editor, target.window);
}

void PresentationSession::setContentScale(float scale, WhichEditor which) {
    EditorSlot& target = slot(which);
    REQUIRE(target.editor != nullptr);
    Steinberg::IPlugView* view = target.editor;
    const Steinberg::FUnknownPtr<Steinberg::IPlugViewContentScaleSupport> support(view);
    REQUIRE(support.get() != nullptr);
    const Steinberg::tresult scaled = support->setContentScaleFactor(scale);
    REQUIRE(scaled == Steinberg::kResultOk);
    fitWindow(*view, target.window);
}

// ------------------------------------------------------------------------------
// Requests
// ------------------------------------------------------------------------------

Presentation::IPresentationTransport* PresentationSession::transport() {
    void* queried = nullptr;
    if (controller_->queryInterface(Presentation::IPresentationTransport::iid, &queried) != Steinberg::kResultOk ||
        queried == nullptr) {
        return nullptr;
    }
    auto* found = static_cast<Presentation::IPresentationTransport*>(queried);
    found->release();  // borrowed: the session's own reference keeps the controller alive
    return found;
}

nlohmann::json PresentationSession::call(std::string_view operationName, const nlohmann::json& request) {
    const std::string document = responseOf(recording_->host->invokeRaw(operationName, request.dump()));
    INFO(operationName << " answered " << document);
    nlohmann::json response = nlohmann::json::parse(document, nullptr, false);
    const bool parsed = !response.is_discarded();
    REQUIRE(parsed);
    return response;
}

Presentation::NegotiateResponse PresentationSession::negotiate(const Presentation::VersionRange& offered) {
    return responseOf(recording_->host->negotiatePresentationVersion(offered));
}

Presentation::CapabilitiesResponse PresentationSession::capabilities() {
    return responseOf(recording_->host->getPresentationCapabilities());
}

Presentation::LifecycleResponse PresentationSession::lifecycle() {
    return responseOf(recording_->host->getLifecycleStatus());
}

Presentation::SchemaResponse PresentationSession::schema() {
    return responseOf(recording_->host->getPresentationSchema());
}

Presentation::StateResponse PresentationSession::state() {
    return responseOf(recording_->host->getPresentationState(Presentation::StateQuery{}));
}

Presentation::StateResponse PresentationSession::state(const std::vector<std::string>& elementIds) {
    Presentation::StateQuery query;
    query.elementIds = elementIds;
    return responseOf(recording_->host->getPresentationState(query));
}

Presentation::ActionResponse PresentationSession::perform(const Presentation::ActionRequest& request) {
    return responseOf(recording_->host->performPresentationAction(request));
}

Presentation::ActionResponse PresentationSession::perform(std::string_view elementId,
                                                          Presentation::ActionType action) {
    Presentation::ActionRequest request;
    request.elementId = std::string(elementId);
    request.action = action;
    return perform(request);
}

Presentation::StateChangeResponse PresentationSession::setState(const Presentation::StateChangeRequest& request) {
    return responseOf(recording_->host->setPresentationState(request));
}

Presentation::OperationStatusResponse PresentationSession::operation(Presentation::OperationId operationId) {
    return responseOf(recording_->host->getOperationStatus(operationId));
}

Presentation::CancelResponse PresentationSession::cancel(Presentation::OperationId operationId) {
    return responseOf(recording_->host->cancelOperation(operationId));
}

Presentation::ActionResponse PresentationSession::clearAll(const Presentation::OperationOptions& options) {
    return responseOf(recording_->host->clearAllHighlights(options));
}

Presentation::ActionResponse PresentationSession::reset(const Presentation::OperationOptions& options) {
    return responseOf(recording_->host->resetPresentationState(options));
}

// ------------------------------------------------------------------------------
// What the plugin sent, and the clock
// ------------------------------------------------------------------------------

std::vector<Presentation::PresentationEvent> PresentationSession::takeEvents() {
    std::vector<Presentation::PresentationEvent> taken;
    while (recording_->eventsTaken < recording_->events.size()) {
        const std::string& document = recording_->events[recording_->eventsTaken++];
        INFO("event " << document);
        taken.push_back(requireValue(Presentation::Wire::decodePresentationEvent(document).value));
    }
    return taken;
}

std::vector<std::string> PresentationSession::takeEventDocuments() {
    const auto first = recording_->events.cbegin() + static_cast<std::ptrdiff_t>(recording_->documentsTaken);
    recording_->documentsTaken = recording_->events.size();
    return {first, recording_->events.cend()};
}

std::vector<std::string> PresentationSession::eventDocuments() const { return recording_->events; }

void PresentationSession::setEventObserver(std::function<void(const std::string& document)> observer) {
    recording_->eventObserver = std::move(observer);
}

std::vector<Presentation::OperationRecord> PresentationSession::endedOperations() const {
    const std::scoped_lock lock(recording_->endedLock);
    return recording_->ended;
}

std::vector<HostEdit> PresentationSession::edits() const { return recording_->handler.edits; }

void PresentationSession::clearEdits() { recording_->handler.edits.clear(); }

void PresentationSession::setClock(std::chrono::steady_clock::time_point now) {
    const std::scoped_lock lock(recording_->clockLock);
    recording_->fixedNow = now;
}

void PresentationSession::advanceClock(std::chrono::milliseconds by) {
    const std::scoped_lock lock(recording_->clockLock);
    recording_->fixedNow = recording_->fixedNow.value_or(std::chrono::steady_clock::now()) + by;
}

}  // namespace ProfundumPluginTest

#endif  // KRATE_PRESENTATION_API
