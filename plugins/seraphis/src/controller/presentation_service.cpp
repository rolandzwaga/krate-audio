// ==============================================================================
// Seraphis - the Presentation API behind the controller (Krate Demo Phase 13, plan section 3.6)
// ==============================================================================

#include "controller/presentation_service.h"

#if KRATE_PRESENTATION_API

#include "controller/presentation_provider.h"
#include "controller/presentation_schema.h"
#include "ui/presentation_editor.h"

#include "presentation/vst3/presentation_controller_adapter.h"

#include "vstgui/plugin-bindings/vst3editor.h"

#include <cstddef>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <string_view>
#include <thread>
#include <utility>

namespace Seraphis {

namespace {

constexpr std::uint32_t kTickIntervalMs = 10;
constexpr std::string_view kPresetBrowserId = "header.preset_browser";

// The adapter is the provider's event sink, but it derives from IPresentationEventSink privately
// (presentation_controller_adapter.h). A C-style cast is the one conversion to an inaccessible base that the language
// allows ([expr.cast]/4); it yields the pointer that a static_cast inside the adapter would yield.
Presentation::IPresentationEventSink* presentationSinkOf(
    Presentation::PresentationControllerAdapter& adapter) noexcept {
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4243)  // C4243 names this conversion to a private base, which is the point (comment above)
#endif
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-cstyle-cast): the only conversion to a private base (comment above)
    return (Presentation::IPresentationEventSink*)&adapter;
#ifdef _MSC_VER
#pragma warning(pop)
#endif
}

/// Asks the served editor's own frame. The controller's browser pointer can belong to another editor (DS12).
[[nodiscard]] bool showsPresetBrowser(const UI::PresentationEditor& editor) {
    const std::optional<std::size_t> browserRow = findPresentationElement(kPresetBrowserId);
    return browserRow.has_value() && std::cmp_equal(*browserRow, editor.readState().openPopup);
}

}  // namespace

PresentationService::PresentationService(Controller& controller) noexcept : controller_(controller) {}

PresentationService::~PresentationService() { stop(); }

void PresentationService::start() {
    if (provider_ != nullptr) {
        return;
    }
    const std::thread::id uiThread = std::this_thread::get_id();
    PresentationUiThreadCheck::setUiThread(uiThread);
    provider_ = std::make_unique<PresentationProvider>(uiThread, nextOperationId_, seams_);
    adapter_ = std::make_unique<Presentation::PresentationControllerAdapter>(*provider_);
    adapter_->setUiThread(uiThread);
    provider_->setPresentationEventSink(presentationSinkOf(*adapter_));
    accepting_.store(true, std::memory_order_release);
}

// FR-052, in its order. The exclusive lock waits for every call that is still inside the adapter.
void PresentationService::stop() noexcept {
    accepting_.store(false, std::memory_order_release);
    if (provider_ == nullptr) {
        return;
    }
    if (served_ != nullptr) {
        // An open preset browser stays for willClose. At most one popup is open, so then no menu is.
        if (!showsPresetBrowser(*editor_)) {
            editor_->closePopup();
        }
        releaseEditor();
    }
    provider_->shutdown();
    adapter_->setPresentationEventReceiver(nullptr);
    provider_->setPresentationEventSink(nullptr);

    const std::scoped_lock lock(lifetime_);
    // Read under the lock: a call that was still inside may have taken an identifier.
    nextOperationId_ = provider_->nextOperationId();
    adapter_.reset();
    provider_.reset();
}

void PresentationService::editorOpened(VSTGUI::VST3Editor* editor) {
    if (provider_ == nullptr || editor == nullptr || editor->getFrame() == nullptr) {
        return;
    }
    if (served_ != nullptr) {  // still open, so its frame is alive
        editor_->closePopup();
        releaseEditor();
    }
    editor_ = std::make_unique<UI::PresentationEditor>(controller_, *editor, seams_);
    provider_->onEditorOpened(*editor_);
    timer_ = VSTGUI::owned(
        new VSTGUI::CVSTGUITimer([this](VSTGUI::CVSTGUITimer* /*timer*/) { tick(); }, kTickIntervalMs, true));
    served_ = editor;
}

void PresentationService::editorClosing(VSTGUI::VST3Editor* editor) noexcept {
    if (served_ == nullptr || editor != served_) {
        return;  // also after stop(), which has released it
    }
    editor_->closePopup();
    releaseEditor();
}

// The controller holds no browser when it calls this, so none is open in the served frame: closePopup closes a menu or
// nothing.
bool PresentationService::presetBrowserOpening() noexcept {
    if (served_ == nullptr) {
        return false;
    }
    editor_->closePopup();
    return editor_->reopenHiddenBrowser();
}

Steinberg::tresult PresentationService::invoke(const Steinberg::char8* name, const Steinberg::char8* request,
                                               Steinberg::int32 bytes, Steinberg::IBStream* response) noexcept {
    // Before the lock: a call that comes during stop() must not delay it.
    if (!accepting_.load(std::memory_order_acquire)) {
        return Steinberg::kNotInitialized;
    }
    const std::shared_lock lock(lifetime_);
    if (!accepting_.load(std::memory_order_acquire)) {
        return Steinberg::kNotInitialized;
    }
    return adapter_->invokePresentationOperation(name, request, bytes, response);
}

Steinberg::tresult PresentationService::setReceiver(Steinberg::FUnknown* receiver) noexcept {
    const std::shared_lock lock(lifetime_);
    if (!accepting_.load(std::memory_order_acquire)) {
        return Steinberg::kNotInitialized;
    }
    return adapter_->setPresentationEventReceiver(receiver);  // kResultFalse on any thread but the UI thread
}

// FR-049's order: the views first, the operations last. PresentationProvider::onEditorClosing therefore runs without an
// editor and must not touch the one it was given.
void PresentationService::releaseEditor() noexcept {
    served_ = nullptr;
    editor_.reset();
    timer_->stop();
    timer_ = nullptr;
    provider_->onEditorClosing();
}

void PresentationService::tick() noexcept {
    provider_->onUiTick();
    ++tickCount_;
}

}  // namespace Seraphis

#endif  // KRATE_PRESENTATION_API
