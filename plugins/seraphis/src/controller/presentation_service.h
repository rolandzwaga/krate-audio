#pragma once

// ==============================================================================
// Seraphis - the Presentation API behind the controller (Krate Demo Phase 13)
// ==============================================================================
// Spec: specs/krate-demo-phase13/spec.md (FR-007, FR-032, FR-049 to FR-052)
// Plan: specs/krate-demo-phase13/plan.md (sections 2.2, 3.6)
//
// The controller's one presentation member. It owns the provider, the transport adapter, the facade of the served
// editor and the timer, and decides when a call may enter them.
//
// Compiled only when KRATE_PRESENTATION_API is ON (Windows presentation builds, never a product build).
// ==============================================================================

#if KRATE_PRESENTATION_API

#include "controller/presentation_test_seams.h"

#include "pluginterfaces/base/funknown.h"
#include "vstgui/lib/cvstguitimer.h"

#include <atomic>
#include <cstdint>
#include <memory>

namespace Steinberg {
class IBStream;  // NOLINT(cppcoreguidelines-virtual-class-destructor): SDK interface, refcounted
}

namespace VSTGUI {
class VST3Editor;  // NOLINT(cppcoreguidelines-virtual-class-destructor): VSTGUI's class, protected virtual dtor by design
}

namespace Krate::Plugins::Presentation {
// plugins/shared/src/presentation/vst3/presentation_controller_adapter.h
class PresentationControllerAdapter;  // NOLINT(cppcoreguidelines-virtual-class-destructor): the class is final
}

namespace Seraphis {

class Controller;
// controller/presentation_provider.h
class PresentationProvider;  // NOLINT(cppcoreguidelines-virtual-class-destructor): the class is final

namespace UI {
class PresentationEditor;  // ui/presentation_editor.h
}

class PresentationService {
public:
    explicit PresentationService(Controller& controller) noexcept;
    ~PresentationService();
    PresentationService(const PresentationService&) = delete;
    PresentationService& operator=(const PresentationService&) = delete;
    PresentationService(PresentationService&&) = delete;
    PresentationService& operator=(PresentationService&&) = delete;

    void start();          // initialize, UI thread
    void stop() noexcept;  // terminate, UI thread
    /// didOpen. The editor that opened last is served; one without a frame, or nullptr, changes nothing (FR-051).
    void editorOpened(VSTGUI::VST3Editor* editor);
    void editorClosing(VSTGUI::VST3Editor* editor) noexcept;  // willClose; nothing unless `editor` is served
    [[nodiscard]] bool presetBrowserOpening() noexcept;       // true = a hidden browser was opened again

    /// Any non-audio thread. kNotInitialized while the service is not started.
    Steinberg::tresult invoke(const Steinberg::char8* name, const Steinberg::char8* request, Steinberg::int32 bytes,
                              Steinberg::IBStream* response) noexcept;
    /// UI thread.
    Steinberg::tresult setReceiver(Steinberg::FUnknown* receiver) noexcept;

private:
    friend struct PresentationTestAccess;

    void releaseEditor() noexcept;  // an editor is served and its popup has been dealt with
    void tick() noexcept;

    Controller& controller_;
    PresentationTestSeams seams_;                    // set before start(); survives stop()
    Presentation::OperationId nextOperationId_ = 1;  // survives stop(): an identifier is never reused

    /// Shared around each transport call, exclusive while stop() destroys the adapter and the provider.
    PresentationTrackedMutex lifetime_;
    std::atomic<bool> accepting_{false};

    // Written on the UI thread. Another thread reads only adapter_, under lifetime_ and while accepting_ is true.
    std::unique_ptr<PresentationProvider> provider_;
    std::unique_ptr<Presentation::PresentationControllerAdapter> adapter_;  // refers to provider_, so it goes first
    std::unique_ptr<UI::PresentationEditor> editor_;                        // while an editor is served
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_;                     // while an editor is served
    VSTGUI::VST3Editor* served_ = nullptr;  // compared in editorClosing, never dereferenced there
    std::uint64_t tickCount_ = 0;           // raised once per finished tick, UI thread
};

}  // namespace Seraphis

#endif  // KRATE_PRESENTATION_API
