// ==============================================================================
// Presentation helper - the Presentation API behind a controller (Krate Demo Phase 17, plan section 3.5)
// ==============================================================================

#include "presentation/helper/presentation_service.h"

#include "presentation/helper/presentation_editor.h"
#include "presentation/helper/presentation_menus.h"
#include "presentation/helper/presentation_provider.h"
#include "presentation/vst3/presentation_controller_adapter.h"

#include "vstgui/plugin-bindings/vst3editor.h"

#include <cstddef>
#include <mutex>
#include <shared_mutex>
#include <thread>
#include <utility>

namespace Krate::Plugins::Presentation {

namespace {

constexpr std::uint32_t kTickIntervalMs = 10;

// The adapter is the provider's event sink, but it derives from IPresentationEventSink privately
// (presentation_controller_adapter.h). A C-style cast is the one conversion to an inaccessible base that the language
// allows ([expr.cast]/4); it yields the pointer that a static_cast inside the adapter would yield.
IPresentationEventSink* presentationSinkOf(PresentationControllerAdapter& adapter) noexcept {
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4243)  // C4243 names this conversion to a private base, which is the point (comment above)
#endif
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-cstyle-cast): the only conversion to a private base (comment above)
    return (IPresentationEventSink*)&adapter;
#ifdef _MSC_VER
#pragma warning(pop)
#endif
}

/// Asks the served editor's own frame. A controller's browser pointer can belong to another editor.
[[nodiscard]] bool showsPresetBrowser(const std::optional<ElementModel>& model, const PresentationEditor& editor) {
    if (!model.has_value()) {
        return false;
    }
    const std::optional<std::size_t> browserRow = model->browserRow();
    return browserRow.has_value() && std::cmp_equal(*browserRow, editor.readViewState().openPopup);
}

}  // namespace

struct PresentationService::Internals {
    /// An editor is served and its popup has been dealt with. The views go first, the operations last:
    /// PresentationProvider::onEditorClosing therefore runs without an editor and must not touch the one it was given.
    static void releaseEditor(PresentationService& service) noexcept {
        service.served_ = nullptr;
        service.editor_.reset();
        service.editorAdapter_.reset();
        service.timer_->stop();
        service.timer_ = nullptr;
        service.provider_->onEditorClosing();
    }

    static void runTick(PresentationService& service) noexcept {
        service.provider_->onUiTick();
        ++service.tickCount_;
    }
};

PresentationService::PresentationService(const ElementTable& table, EditorAdapterFactory makeAdapter)
    : makeAdapter_(std::move(makeAdapter)), lookNames_(table.look), problems_(checkElementTable(table)) {
    if (problems_.empty()) {
        model_.emplace(table);
    }
}

PresentationService::~PresentationService() { stopService(); }

void PresentationService::startService() {
    if (!model_.has_value() || provider_ != nullptr) {
        return;
    }
    const std::thread::id uiThread = std::this_thread::get_id();
    PresentationUiThreadCheck::setUiThread(uiThread);
    provider_ = std::make_unique<PresentationProvider>(*model_, uiThread, nextOperationId_, seams_);
    adapter_ = std::make_unique<PresentationControllerAdapter>(*provider_);
    adapter_->setUiThread(uiThread);
    provider_->setPresentationEventSink(presentationSinkOf(*adapter_));
    accepting_.store(true, std::memory_order_release);
}

// The exclusive lock waits for every call that is still inside the adapter.
void PresentationService::stopService() noexcept {
    accepting_.store(false, std::memory_order_release);
    if (provider_ == nullptr) {
        return;
    }
    if (served_ != nullptr) {
        // An open preset browser stays for willClose. At most one popup is open, so then no menu is.
        if (!showsPresetBrowser(model_, *editor_)) {
            editor_->closeOpenPopup();
        }
        Internals::releaseEditor(*this);
    }
    provider_->shutdownProvider();
    adapter_->setPresentationEventReceiver(nullptr);
    provider_->setPresentationEventSink(nullptr);

    const std::scoped_lock lock(lifetime_);
    // Read under the lock: a call that was still inside may have taken an identifier.
    nextOperationId_ = provider_->nextOperationId();
    adapter_.reset();
    provider_.reset();
}

void PresentationService::editorOpened(VSTGUI::VST3Editor* editor) {
    if (!model_.has_value() || provider_ == nullptr || editor == nullptr || editor->getFrame() == nullptr) {
        return;
    }
    if (served_ != nullptr) {  // still open, so its frame is alive
        editor_->closeOpenPopup();
        Internals::releaseEditor(*this);
    }
    editorAdapter_ = makeAdapter_(*editor);
    editor_ = std::make_unique<PresentationEditor>(*model_, *editor->getFrame(),
                                                   makeEditorLook(*editor->getUIDescription(), lookNames_),
                                                   *editorAdapter_, seams_);
    provider_->onEditorOpened(*editor_);
    timer_ = VSTGUI::owned(new VSTGUI::CVSTGUITimer(
        [this](VSTGUI::CVSTGUITimer* /*timer*/) { Internals::runTick(*this); }, kTickIntervalMs, true));
    served_ = editor;
}

void PresentationService::editorClosing(VSTGUI::VST3Editor* editor) noexcept {
    if (served_ == nullptr || editor != served_) {
        return;  // also after stopService(), which has released it
    }
    editor_->closeOpenPopup();
    Internals::releaseEditor(*this);
}

// The controller holds no browser when it calls this, so none is open in the served frame: closeOpenPopup closes a menu
// or nothing.
bool PresentationService::presetBrowserOpening() noexcept {
    if (served_ == nullptr) {
        return false;
    }
    editor_->closeOpenPopup();
    return editor_->reopenHiddenBrowser();
}

Steinberg::tresult PresentationService::invokeTransport(const Steinberg::char8* name, const Steinberg::char8* request,
                                                        Steinberg::int32 bytes,
                                                        Steinberg::IBStream* response) noexcept {
    // Before the lock: a call that comes during stopService() must not delay it.
    if (!accepting_.load(std::memory_order_acquire)) {
        return Steinberg::kNotInitialized;
    }
    const std::shared_lock lock(lifetime_);
    if (!accepting_.load(std::memory_order_acquire)) {
        return Steinberg::kNotInitialized;
    }
    return adapter_->invokePresentationOperation(name, request, bytes, response);
}

// Checked before and under the lock, as in invokeTransport: the adapter itself refuses a call from a wrong thread.
Steinberg::tresult PresentationService::setReceiver(Steinberg::FUnknown* receiver) noexcept {
    if (!accepting_.load(std::memory_order_acquire)) {
        return Steinberg::kNotInitialized;
    }
    const std::shared_lock lock(lifetime_);
    if (!accepting_.load(std::memory_order_acquire)) {
        return Steinberg::kNotInitialized;
    }
    return adapter_->setPresentationEventReceiver(receiver);  // kResultFalse on any thread but the UI thread
}

std::span<const TableProblem> PresentationService::tableProblems() const noexcept { return problems_; }

}  // namespace Krate::Plugins::Presentation
