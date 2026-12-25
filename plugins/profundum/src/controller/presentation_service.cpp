// ==============================================================================
// Profundum - the Presentation API behind the controller (Krate Demo Phase 11, plan section 3.6)
// ==============================================================================

#include "controller/presentation_service.h"

#if KRATE_PRESENTATION_API

#include "controller/controller.h"
#include "controller/presentation_provider.h"
#include "ui/presentation_editor.h"

#include "presentation/vst3/presentation_controller_adapter.h"

#include <mutex>
#include <shared_mutex>
#include <thread>

namespace Profundum {

namespace {

constexpr std::uint32_t kTickIntervalMs = 10;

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

// FR-045, in its order. The exclusive lock waits for every call that is still inside the adapter.
void PresentationService::stop() noexcept {
    accepting_.store(false, std::memory_order_release);
    if (provider_ == nullptr) {
        return;
    }
    if (editor_ != nullptr) {
        // An open preset browser stays for willClose. At most one popup is open, so then no menu is.
        if (!controller_.presetBrowserIsOpen()) {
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

void PresentationService::editorOpened(VSTGUI::VST3Editor& editor) {
    if (provider_ == nullptr) {
        return;
    }
    editor_ = std::make_unique<UI::PresentationEditor>(controller_, editor);
    provider_->onEditorOpened(*editor_);
    timer_ = VSTGUI::owned(
        new VSTGUI::CVSTGUITimer([this](VSTGUI::CVSTGUITimer* /*timer*/) { tick(); }, kTickIntervalMs, true));
}

void PresentationService::editorClosing() noexcept {
    if (editor_ == nullptr) {
        return;  // also after stop(), which has released it
    }
    editor_->closePopup();
    releaseEditor();
}

void PresentationService::presetBrowserOpening() noexcept {
    if (editor_ != nullptr) {
        editor_->closePopup();  // the browser is not open yet, so this closes a menu or nothing
    }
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

// FR-042's order: the views first, the operations last. PresentationProvider::onEditorClosing therefore runs without an
// editor and must not touch the one it was given.
void PresentationService::releaseEditor() noexcept {
    editor_.reset();
    timer_->stop();
    timer_ = nullptr;
    provider_->onEditorClosing();
}

void PresentationService::tick() noexcept {
    provider_->onUiTick();
    ++tickCount_;
}

}  // namespace Profundum

#endif  // KRATE_PRESENTATION_API
