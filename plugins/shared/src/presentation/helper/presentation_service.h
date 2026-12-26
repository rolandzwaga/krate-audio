#pragma once

// ==============================================================================
// Presentation helper - the Presentation API behind a controller (Krate Demo Phase 17)
// ==============================================================================
// Spec: specs/krate-demo-phase17/spec.md (FR-003, FR-007, FR-009, FR-013)
// Plan: specs/krate-demo-phase17/plan.md (sections 2.3, 3.5)
//
// The controller's one presentation member. It owns the provider, the transport adapter, the plugin's editor adapter,
// the facade of the served editor and the timer, and decides when a call may enter them.
//
// Thread: UI thread, except invokeTransport: any thread but audio.
// ==============================================================================

#include "presentation/helper/presentation_editor_adapter.h"
#include "presentation/helper/presentation_element_table.h"
#include "presentation/helper/presentation_test_seams.h"
#include "presentation/presentation_contract.h"

#include "pluginterfaces/base/funknown.h"
#include "vstgui/lib/cvstguitimer.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace Steinberg {
class IBStream;  // NOLINT(cppcoreguidelines-virtual-class-destructor): SDK interface, refcounted
}

namespace VSTGUI {
class VST3Editor;  // NOLINT(cppcoreguidelines-virtual-class-destructor): VSTGUI's class, protected virtual dtor by design
}

namespace Krate::Plugins::Presentation {

// presentation/vst3/presentation_controller_adapter.h
class PresentationControllerAdapter;  // NOLINT(cppcoreguidelines-virtual-class-destructor): the class is final
// presentation/helper/presentation_provider.h
class PresentationProvider;  // NOLINT(cppcoreguidelines-virtual-class-destructor): the class is final
class PresentationEditor;    // presentation/helper/presentation_editor.h

/// Makes the plugin's half for an editor that has a frame. Called on the UI thread.
using EditorAdapterFactory = std::function<std::unique_ptr<EditorAdapter>(VSTGUI::VST3Editor& editor)>;

/// UI thread, except invokeTransport.
class PresentationService {
public:
    /// What `table` points to is static data of the plugin.
    PresentationService(const ElementTable& table, EditorAdapterFactory makeAdapter);
    ~PresentationService();  // stopService()
    PresentationService(const PresentationService&) = delete;
    PresentationService& operator=(const PresentationService&) = delete;
    PresentationService(PresentationService&&) = delete;
    PresentationService& operator=(PresentationService&&) = delete;

    // UI thread:
    void startService();          // initialize; with a refused table the service stays stopped
    void stopService() noexcept;  // terminate; waits for a call that is still inside
    /// didOpen. The editor that opened last is served; one without a frame, or nullptr, changes nothing.
    void editorOpened(VSTGUI::VST3Editor* editor);
    void editorClosing(VSTGUI::VST3Editor* editor) noexcept;  // willClose; nothing unless `editor` is served
    [[nodiscard]] bool presetBrowserOpening() noexcept;       // true = a hidden browser was shown again

    /// Any thread but audio. kNotInitialized while the service is not started.
    Steinberg::tresult invokeTransport(const Steinberg::char8* name, const Steinberg::char8* request,
                                       Steinberg::int32 bytes, Steinberg::IBStream* response) noexcept;
    /// UI thread. kNotInitialized while the service is not started.
    Steinberg::tresult setReceiver(Steinberg::FUnknown* receiver) noexcept;
    /// Any thread: they do not change after the constructor. Not empty = the table is refused.
    [[nodiscard]] std::span<const TableProblem> tableProblems() const noexcept;

private:
    friend struct PresentationTestAccess;
    struct Internals;  // the private helpers, defined in the .cpp

    EditorAdapterFactory makeAdapter_;
    LookNames lookNames_;
    PresentationTestSeams seams_;         // set before startService(); survives stopService()
    std::vector<TableProblem> problems_;  // never changes after the constructor
    std::optional<ElementModel> model_;   // nullopt = the table is refused
    OperationId nextOperationId_ = 1;     // survives stopService(): an identifier is never reused

    /// Shared around each transport call, exclusive while stopService() destroys the adapter and the provider.
    PresentationTrackedMutex lifetime_;
    std::atomic<bool> accepting_{false};

    // Written on the UI thread. Another thread reads only adapter_, under lifetime_ and while accepting_ is true.
    std::unique_ptr<PresentationProvider> provider_;
    std::unique_ptr<PresentationControllerAdapter> adapter_;  // refers to provider_, so it goes first
    std::unique_ptr<EditorAdapter> editorAdapter_;            // while an editor is served
    std::unique_ptr<PresentationEditor> editor_;              // refers to editorAdapter_, so it goes first
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_;       // while an editor is served
    VSTGUI::VST3Editor* served_ = nullptr;                    // compared in editorClosing, never dereferenced there
    std::uint64_t tickCount_ = 0;                             // raised once per finished tick
};

}  // namespace Krate::Plugins::Presentation
