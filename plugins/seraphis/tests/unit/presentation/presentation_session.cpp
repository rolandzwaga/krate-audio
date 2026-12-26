// The session of the presentation cases (presentation_session.h).

#include "presentation_session.h"

#include "presentation_test_access.h"

#include "presentation/presentation_wire_codec.h"
#include "presentation/vst3/presentation_host_adapter.h"
#include "update/seraphis_update_config.h"

#include "test_helpers/editor_lifecycle_harness.h"
#include "test_helpers/editor_zoom_probe.h"  // StubPlugFrame, ScopedInMemoryEditorZoomStore
#include "test_helpers/scoped_settings_dir.h"

#include "pluginterfaces/base/funknownimpl.h"
#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <array>
#include <cstddef>
#include <exception>
#include <fstream>
#include <ios>
#include <iterator>
#include <mutex>
#include <optional>
#include <random>
#include <stdexcept>
#include <system_error>
#include <utility>

#if KRATE_PRESENTATION_API

namespace SeraphisTest {

namespace {

/// The update state under the settings root (plugins/shared/src/platform/preset_paths.cpp, getAppSettingsDirectory).
std::filesystem::path updateStateFile(const std::filesystem::path& settingsRoot) {
    return settingsRoot / "Krate Audio" / "Seraphis" / "update_state.json";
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

/// Empty user and factory preset directories, removed at the end.
struct PresetDirs {
    PresetDirs() {
        std::random_device random;
        root = std::filesystem::temp_directory_path() /
               ("krate-seraphis-presentation-" + std::to_string(random()) + "-" + std::to_string(random()));
        user = root / "user";
        factory = root / "factory";
        std::filesystem::create_directories(user);
        std::filesystem::create_directories(factory);
    }
    ~PresetDirs() {
        std::error_code ec;
        std::filesystem::remove_all(root, ec);
    }
    PresetDirs(const PresetDirs&) = delete;
    PresetDirs& operator=(const PresetDirs&) = delete;
    PresetDirs(PresetDirs&&) = delete;
    PresetDirs& operator=(PresetDirs&&) = delete;

    std::filesystem::path root;
    std::filesystem::path user;
    std::filesystem::path factory;
};

/// The host's component handler: records every edit call with its value, in order.
struct EditRecorder
    : Steinberg::U::Implements<
          Steinberg::U::Directly<Steinberg::Vst::IComponentHandler, Steinberg::Vst::IComponentHandler2>> {
    std::vector<HostEdit> edits;

    Steinberg::tresult PLUGIN_API beginEdit(Steinberg::Vst::ParamID id) override {
        edits.push_back({.call = HostEdit::Call::Begin, .id = id, .value = 0.0});
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API performEdit(Steinberg::Vst::ParamID id, Steinberg::Vst::ParamValue value) override {
        edits.push_back({.call = HostEdit::Call::Perform, .id = id, .value = value});
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API endEdit(Steinberg::Vst::ParamID id) override {
        edits.push_back({.call = HostEdit::Call::End, .id = id, .value = 0.0});
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API restartComponent(Steinberg::int32 /*flags*/) override { return Steinberg::kResultOk; }
    Steinberg::tresult PLUGIN_API setDirty(Steinberg::TBool /*state*/) override { return Steinberg::kResultOk; }
    Steinberg::tresult PLUGIN_API requestOpenEditor(Steinberg::FIDString /*name*/) override {
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API startGroupEdit() override { return Steinberg::kResultOk; }
    Steinberg::tresult PLUGIN_API finishGroupEdit() override { return Steinberg::kResultOk; }
};

/// The host's side of one editor: its window, its frame and the open view.
struct EditorSlot {
    NeverShownParentWindow window;
    Krate::TestSupport::StubPlugFrame plugFrame;
    Krate::Plugins::KrateVST3Editor* editor = nullptr;  // one reference, released by close()

    /// Gives the window the size of the editor, as a host does.
    void fitWindow() {
        Steinberg::IPlugView* const view = editor;
        Steinberg::ViewRect size;
        view->getSize(&size);
        window.setClientSize(size.getWidth(), size.getHeight());
    }

    /// Opens an editor as Controller::createView makes it, but on the uidesc of the source tree. A headless one gets no
    /// parent window, so it has no platform frame. false when it refuses to attach.
    [[nodiscard]] bool open(::Seraphis::Controller& controller, bool headless) {
        REQUIRE(editor == nullptr);
        Krate::TestSupport::ensureVstguiInitialized();
        const std::string uidescPath = std::string(SERAPHIS_RESOURCES_DIR) + "/editor.uidesc";
        editor = new Krate::Plugins::KrateVST3Editor(&controller, "editor", uidescPath.c_str());
        editor->enableZoom(::Seraphis::makeSeraphisUpdateConfig().pluginName);

        Steinberg::IPlugView* const view = editor;
        fitWindow();
        view->setFrame(&plugFrame);
        void* const parent = headless ? nullptr : window.handle();
        if (view->attached(parent, Krate::TestSupport::nativePlatformType()) != Steinberg::kResultTrue) {
            view->setFrame(nullptr);
            view->release();
            editor = nullptr;
            return false;
        }
        fitWindow();  // a remembered zoom step resizes the editor while it opens
        return true;
    }

    void close() {
        if (editor == nullptr) {
            return;
        }
        Steinberg::IPlugView* const view = editor;
        view->removed();
        view->setFrame(nullptr);
        view->release();
        editor = nullptr;
    }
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

}  // namespace

// ------------------------------------------------------------------------------
// The session's parts
// ------------------------------------------------------------------------------

struct PresentationSession::Impl {
    explicit Impl(const PresentationSessionOptions& sessionOptions);
    ~Impl() { shutDown(); }  // for a case that ends inside the session's constructor

    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;
    Impl(Impl&&) = delete;
    Impl& operator=(Impl&&) = delete;

    [[nodiscard]] EditorSlot& slot(WhichEditor which) { return slots.at(static_cast<std::size_t>(which)); }

    void closeEditors() {
        slot(WhichEditor::Second).close();
        slot(WhichEditor::First).close();
    }

    void terminateController() {
        if (!initialized) {
            return;
        }
        initialized = false;
        controller->terminate();  // with the component handler still set: a pick that is still fading reaches the host
    }

    /// Closes every editor and releases the controller, which joins the update checker's thread. A second call does
    /// nothing.
    void shutDown() {
        closeEditors();
        if (controller.get() == nullptr) {
            return;
        }
        terminateController();
        controller->setComponentHandler(nullptr);
        host.reset();  // its reference would keep the controller alive
        controller.reset();
    }

    void receive(std::string_view document) {
        // Copies, because the observer may cause another event or replace itself.
        const std::string received(document);
        const std::function<void(const std::string&)> observer = eventObserver;
        events.push_back(received);
        if (observer) {
            observer(received);
        }
    }

    // The order matters: the redirect outlives the controller, and the controller calls into everything between the two.
    Krate::TestSupport::ScopedSettingsDirRedirect redirect;
    std::string seed;  // written before the controller reads its update state in initialize()
    Krate::TestSupport::ScopedInMemoryEditorZoomStore zoomStore;
    PresetDirs presetDirs;
    PresentationSessionOptions options;

    // UI thread only, as the plugin's edits and event delivery are.
    EditRecorder handler;
    std::vector<std::string> events;  // not taken yet
    std::function<void(const std::string&)> eventObserver;
    Steinberg::tresult receiverResult = Steinberg::kResultOk;  // of the last registration

    // The plugin calls the two seams from any thread. Nothing is called with one of these locks held, so they cannot
    // deadlock with its own.
    std::mutex endedLock;
    std::vector<Presentation::OperationRecord> ended;
    std::mutex clockLock;
    std::optional<std::chrono::steady_clock::time_point> fixedNow;  // empty = the real clock

    Steinberg::IPtr<::Seraphis::Controller> controller;
    bool initialized = false;                                     // between initialize and terminate
    std::unique_ptr<Presentation::PresentationHostAdapter> host;  // holds a reference to the controller
    std::array<EditorSlot, 2> slots;                              // by WhichEditor
};

PresentationSession::Impl::Impl(const PresentationSessionOptions& sessionOptions)
    : seed(writeSeed(redirect.root())),
      options(sessionOptions),
      controller(Steinberg::owned(new ::Seraphis::Controller())) {
    // Before initialize, which starts the service.
    Presentation::PresentationTestSeams& seams = Presentation::PresentationTestAccess::seams(*controller);
    seams.clock = [this] {
        const std::scoped_lock lock(clockLock);
        return fixedNow.value_or(std::chrono::steady_clock::now());
    };
    seams.onOperationEnded = [this](const Presentation::OperationRecord& record) {
        const std::scoped_lock lock(endedLock);
        ended.push_back(record);
    };
    host = std::make_unique<Presentation::PresentationHostAdapter>(controller.get());
}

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

std::vector<Presentation::PresentationEvent> decodeEvents(const std::vector<std::string>& documents) {
    std::vector<Presentation::PresentationEvent> events;
    events.reserve(documents.size());
    for (const std::string& document : documents) {
        INFO("event " << document);
        events.push_back(requireValue(Presentation::Wire::decodePresentationEvent(document).value));
    }
    return events;
}

// ------------------------------------------------------------------------------
// Lifecycle
// ------------------------------------------------------------------------------

PresentationSession::PresentationSession() : PresentationSession(PresentationSessionOptions{}) {}

PresentationSession::PresentationSession(const PresentationSessionOptions& options)
    : impl_(std::make_unique<Impl>(options)) {
    if (!options.startController) {
        return;
    }
    reinitialize();
    if (options.editor != SessionEditor::None) {
        const bool opened = openEditor();
        REQUIRE(opened);
    }
}

PresentationSession::~PresentationSession() {
    try {
        std::vector<std::string> differences;
        try {
            impl_->shutDown();
            differences = compareSettings(impl_->seed, impl_->redirect.root());
        } catch (const std::exception& error) {
            differences.push_back(std::string("the session cannot be closed and compared: ") + error.what());
        }
        for (const std::string& difference : differences) {
            UNSCOPED_INFO(difference);
        }
        CHECK(differences.empty());  // SC-039
    } catch (...) {  // NOLINT(bugprone-empty-catch): a CHECK throws only when the run aborts, after it has reported
    }
}

void PresentationSession::reinitialize() {
    impl_->closeEditors();  // their preset browser and update banner point into what initialize replaces
    impl_->terminateController();
    const Steinberg::tresult started = impl_->controller->initialize(nullptr);
    REQUIRE(started == Steinberg::kResultOk);
    impl_->initialized = true;
    impl_->controller->replacePresetManagerForTest(impl_->presetDirs.user, impl_->presetDirs.factory);
    impl_->controller->setComponentHandler(&impl_->handler);
    // terminate dropped the receiver of an earlier start. takeEvents() checks the result.
    impl_->receiverResult = impl_->host->setEventCallback(
        [impl = impl_.get()](std::string_view document) { impl->receive(document); });
}

void PresentationSession::terminateController() { impl_->terminateController(); }

bool PresentationSession::openEditor() {
    return impl_->slot(WhichEditor::First).open(*impl_->controller, impl_->options.editor == SessionEditor::Headless);
}

bool PresentationSession::openSecondEditor() {
    return impl_->slot(WhichEditor::Second).open(*impl_->controller, false);
}

void PresentationSession::closeEditor(WhichEditor which) { impl_->slot(which).close(); }

void PresentationSession::drain() {
    using Access = Presentation::PresentationTestAccess;
    REQUIRE(Access::servedEditor(controller()) != nullptr);  // without one no tick comes
    const std::uint64_t before = Access::tickCount(controller());
    const bool ticked = pumpUntil([this, before] { return Access::tickCount(controller()) > before; });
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

void PresentationSession::setZoom(int percent) {
    EditorSlot& slot = impl_->slot(WhichEditor::First);
    REQUIRE(slot.editor != nullptr);
    slot.editor->setZoomStep(Krate::Plugins::nearestEditorZoomStep(percent / 100.0));
    // Fails for a percent that is no step, and when the editor kept its previous step.
    REQUIRE(slot.editor->getZoomFactor() * 100.0 == Catch::Approx(static_cast<double>(percent)));
    slot.fitWindow();
}

void PresentationSession::setContentScale(float scale) {
    EditorSlot& slot = impl_->slot(WhichEditor::First);
    REQUIRE(slot.editor != nullptr);
    Steinberg::IPlugView* const view = slot.editor;
    const Steinberg::FUnknownPtr<Steinberg::IPlugViewContentScaleSupport> support(view);
    REQUIRE(support.get() != nullptr);
    const Steinberg::tresult scaled = support->setContentScaleFactor(scale);
    REQUIRE(scaled == Steinberg::kResultOk);
    slot.fitWindow();
}

// ------------------------------------------------------------------------------
// Requests
// ------------------------------------------------------------------------------

Presentation::IPresentationTransport* PresentationSession::transport() const {
    void* queried = nullptr;
    if (controller().queryInterface(Presentation::IPresentationTransport::iid, &queried) != Steinberg::kResultOk ||
        queried == nullptr) {
        return nullptr;
    }
    auto* const found = static_cast<Presentation::IPresentationTransport*>(queried);
    found->release();  // borrowed: the session's own reference keeps the controller alive
    return found;
}

nlohmann::json PresentationSession::call(std::string_view operationName, const nlohmann::json& request) {
    const std::string document = responseOf(impl_->host->invokeRaw(operationName, request.dump()));
    INFO(operationName << " answered " << document);
    nlohmann::json response = nlohmann::json::parse(document, nullptr, false);
    const bool parsed = !response.is_discarded();
    REQUIRE(parsed);
    return response;
}

Presentation::NegotiateResponse PresentationSession::negotiate(const Presentation::VersionRange& offered) {
    return responseOf(impl_->host->negotiatePresentationVersion(offered));
}

Presentation::CapabilitiesResponse PresentationSession::capabilities() {
    return responseOf(impl_->host->getPresentationCapabilities());
}

Presentation::LifecycleResponse PresentationSession::lifecycle() {
    return responseOf(impl_->host->getLifecycleStatus());
}

Presentation::SchemaResponse PresentationSession::schema() {
    return responseOf(impl_->host->getPresentationSchema());
}

Presentation::StateResponse PresentationSession::state() {
    return responseOf(impl_->host->getPresentationState(Presentation::StateQuery{}));
}

Presentation::StateResponse PresentationSession::state(const std::vector<std::string>& elementIds) {
    Presentation::StateQuery query;
    query.elementIds = elementIds;
    return responseOf(impl_->host->getPresentationState(query));
}

Presentation::ActionResponse PresentationSession::perform(const Presentation::ActionRequest& request) {
    return responseOf(impl_->host->performPresentationAction(request));
}

Presentation::ActionResponse PresentationSession::perform(std::string_view elementId,
                                                          Presentation::ActionType action) {
    Presentation::ActionRequest request;
    request.elementId = std::string(elementId);
    request.action = action;
    return perform(request);
}

Presentation::StateChangeResponse PresentationSession::setState(const Presentation::StateChangeRequest& request) {
    return responseOf(impl_->host->setPresentationState(request));
}

Presentation::OperationStatusResponse PresentationSession::operation(Presentation::OperationId operationId) {
    return responseOf(impl_->host->getOperationStatus(operationId));
}

Presentation::CancelResponse PresentationSession::cancel(Presentation::OperationId operationId) {
    return responseOf(impl_->host->cancelOperation(operationId));
}

Presentation::ActionResponse PresentationSession::clearAll(const Presentation::OperationOptions& options) {
    return responseOf(impl_->host->clearAllHighlights(options));
}

Presentation::ActionResponse PresentationSession::reset(const Presentation::OperationOptions& options) {
    return responseOf(impl_->host->resetPresentationState(options));
}

// ------------------------------------------------------------------------------
// What the plugin sent, and the clock
// ------------------------------------------------------------------------------

std::vector<std::string> PresentationSession::takeEvents() {
    CHECK(impl_->receiverResult == Steinberg::kResultOk);  // a refused receiver would look like a silent plugin
    return std::exchange(impl_->events, {});
}

void PresentationSession::setEventObserver(std::function<void(const std::string& document)> observer) {
    impl_->eventObserver = std::move(observer);
}

std::vector<Presentation::OperationRecord> PresentationSession::endedOperations() const {
    const std::scoped_lock lock(impl_->endedLock);
    return impl_->ended;
}

std::vector<HostEdit> PresentationSession::edits() const { return impl_->handler.edits; }

void PresentationSession::clearEdits() { impl_->handler.edits.clear(); }

void PresentationSession::setClock(std::chrono::steady_clock::time_point now) {
    const std::scoped_lock lock(impl_->clockLock);
    impl_->fixedNow = now;
}

void PresentationSession::advanceClock(std::chrono::milliseconds by) {
    const std::scoped_lock lock(impl_->clockLock);
    impl_->fixedNow = impl_->fixedNow.value_or(std::chrono::steady_clock::now()) + by;
}

// ------------------------------------------------------------------------------
// The objects under test
// ------------------------------------------------------------------------------

::Seraphis::Controller& PresentationSession::controller() const { return *impl_->controller; }

Krate::Plugins::KrateVST3Editor* PresentationSession::editor(WhichEditor which) const {
    return impl_->slot(which).editor;
}

VSTGUI::CFrame* PresentationSession::frame(WhichEditor which) const {
    const Krate::Plugins::KrateVST3Editor* const open = editor(which);
    return open == nullptr ? nullptr : open->getFrame();
}

const std::filesystem::path& PresentationSession::redirectedFolder() const { return impl_->redirect.root(); }

const std::filesystem::path& PresentationSession::presetFolder() const { return impl_->presetDirs.root; }

}  // namespace SeraphisTest

#endif  // KRATE_PRESENTATION_API
