#pragma once

// ==============================================================================
// Seraphis presentation tests - the session (Krate Demo Phase 13 T022, FR-053, plan sections 6 and 7.1)
// ==============================================================================
// The only presentation test code that creates a controller or an editor. It keeps every case off the user's files and
// off the network: the settings root is a temporary directory whose update state says "checked just now", so the update
// checker's cooldown runs and no check starts; the zoom store is in memory; the preset directories are temporary. Real
// editors are attached to windows that are never shown.
//
// The destructor makes the SC-039 comparison, so no case can leave it out.
//
// The whole class belongs to the UI thread, the thread that created it. A case that sends requests from another thread
// does so on transport(), without Catch2 assertions there; endedOperations() may be read while it does.
//
// A file that uses call() includes <nlohmann/json.hpp> itself.
// ==============================================================================

#if KRATE_PRESENTATION_API

#include "presentation_test_window.h"

#include "controller/controller.h"
#include "presentation/presentation_contract.h"
#include "presentation/vst3/presentation_transport.h"
#include "ui/krate_vst3_editor.h"

#include "pluginterfaces/vst/vsttypes.h"
#include "vstgui/lib/cframe.h"

#include <nlohmann/json_fwd.hpp>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace SeraphisTest {

namespace Presentation = Krate::Plugins::Presentation;

/// SC-039: what differs in the redirected settings folder from the seed alone, one line per difference; empty =
/// unchanged. `seedBefore` is the exact text the session wrote to Krate Audio/Seraphis/update_state.json.
[[nodiscard]] std::vector<std::string> compareSettings(const std::string& seedBefore,
                                                       const std::filesystem::path& folder);

/// The decoded form of what takeEvents() returns, in order. REQUIREs that every document decodes.
[[nodiscard]] std::vector<Presentation::PresentationEvent> decodeEvents(const std::vector<std::string>& documents);

/// One edit call that reached the host, with its value (0 for begin and end).
struct HostEdit {
    enum class Call : std::uint8_t { Begin, Perform, End };
    Call call = Call::Begin;
    Steinberg::Vst::ParamID id = 0;
    Steinberg::Vst::ParamValue value = 0.0;
};

/// The editor a session opens. Real: on a never-shown window. Headless: without a platform frame, for SC-026 only.
/// None: no editor until openEditor(), which then opens a real one.
enum class SessionEditor : std::uint8_t { Real, Headless, None };

/// The two editors a session can hold at once. Each can be closed and opened again.
enum class WhichEditor : std::uint8_t { First, Second };

struct PresentationSessionOptions {
    SessionEditor editor = SessionEditor::Real;
    /// false: the controller is created but not initialised, and no editor opens. reinitialize() then starts it.
    bool startController = true;
};

class PresentationSession {
public:
    PresentationSession();  // the default options: the editor is open when it returns
    explicit PresentationSession(const PresentationSessionOptions& options);
    ~PresentationSession();  // closes every editor that is still open; never throws

    PresentationSession(const PresentationSession&) = delete;
    PresentationSession& operator=(const PresentationSession&) = delete;
    PresentationSession(PresentationSession&&) = delete;
    PresentationSession& operator=(PresentationSession&&) = delete;

    // ---- Lifecycle ----
    /// Opens the first editor as the options ask. false when it refuses to attach. REQUIREs that it is closed.
    [[nodiscard]] bool openEditor();
    /// Opens the second editor, always a real one, on a window of its own and on the same controller; the API then
    /// serves it. false when it refuses to attach. REQUIREs that it is closed.
    [[nodiscard]] bool openSecondEditor();
    /// Closes the editor as a host does, also after terminateController(). Does nothing when it is not open.
    void closeEditor(WhichEditor which = WhichEditor::First);
    /// terminate() on the controller, which stays alive; an open editor stays open. A second call does nothing.
    void terminateController();
    /// Closes the open editors, terminates the controller when it is initialised, then initialises the same one again,
    /// with the temporary preset directories and the event receiver. Opens no editor.
    void reinitialize();
    /// Pumps messages until the service has finished one more tick; REQUIREs it within 10 s. Needs a served editor.
    void drain();
    /// Dispatches what waits and finishes one more tick without waiting until the timer is due. For a case with thousands
    /// of ticks; every other case uses drain(), which proves the timer itself. Needs an open editor.
    void tickNow() const;

    /// One of the five zoom steps, 100 to 200, set on the first editor.
    void setZoom(int percent);
    /// What a host sets through IPlugViewContentScaleSupport, on the first editor.
    void setContentScale(float scale);

    // ---- Requests, through the real transport and wire codec ----
    /// Borrowed from the controller, also before it is initialised and after terminate. nullptr when the controller does
    /// not have the interface.
    [[nodiscard]] Presentation::IPresentationTransport* transport() const;
    /// One request document in, the response document out. REQUIREs kResultOk; a contract error is a response.
    nlohmann::json call(std::string_view operationName, const nlohmann::json& request);

    // One typed helper per operation. Each REQUIREs a response that decodes, and returns contract errors in it.
    Presentation::NegotiateResponse negotiate(const Presentation::VersionRange& offered = {
                                                  .min = Presentation::kApiVersion, .max = Presentation::kApiVersion});
    Presentation::CapabilitiesResponse capabilities();
    Presentation::LifecycleResponse lifecycle();
    Presentation::SchemaResponse schema();
    Presentation::StateResponse state();  // of every element
    Presentation::StateResponse state(const std::vector<std::string>& elementIds);
    Presentation::ActionResponse perform(const Presentation::ActionRequest& request);
    Presentation::ActionResponse perform(std::string_view elementId, Presentation::ActionType action);
    Presentation::StateChangeResponse setState(const Presentation::StateChangeRequest& request);
    Presentation::OperationStatusResponse operation(Presentation::OperationId operationId);
    Presentation::CancelResponse cancel(Presentation::OperationId operationId);
    Presentation::ActionResponse clearAll(const Presentation::OperationOptions& options = {});
    Presentation::ActionResponse reset(const Presentation::OperationOptions& options = {});

    // ---- What the plugin sent ----
    /// The raw event documents received since the last call, in order. decodeEvents() gives the typed events.
    std::vector<std::string> takeEvents();
    /// Called with each raw document while the plugin's receiver call is still running, so it sees the views and the
    /// state at that moment (SC-008). Replaces the previous one; empty = none. takeEvents() still returns the document.
    void setEventObserver(std::function<void(const std::string& document)> observer);
    /// Every final operation record since the session began, in the order of ending. From the tracker's own observer, so
    /// it also holds what `terminate` ended.
    [[nodiscard]] std::vector<Presentation::OperationRecord> endedOperations() const;

    /// Every edit call since the start or the last clearEdits(), in order, from both editors.
    [[nodiscard]] std::vector<HostEdit> edits() const;
    void clearEdits();

    // ---- The service's clock ----
    // The real steady clock until the first of the two calls; from then on it moves only when a case moves it.
    void setClock(std::chrono::steady_clock::time_point now);
    void advanceClock(std::chrono::milliseconds by);

    // ---- The objects under test ----
    [[nodiscard]] ::Seraphis::Controller& controller() const;
    /// nullptr while that editor is closed.
    [[nodiscard]] Krate::Plugins::KrateVST3Editor* editor(WhichEditor which = WhichEditor::First) const;
    [[nodiscard]] VSTGUI::CFrame* frame(WhichEditor which = WhichEditor::First) const;

    /// The settings root of this session: the seeded update state and nothing else.
    [[nodiscard]] const std::filesystem::path& redirectedFolder() const;
    /// Holds this session's preset directories `user` and `factory`, both empty at the start.
    [[nodiscard]] const std::filesystem::path& presetFolder() const;

private:
    struct Impl;  // the redirect, the controller, the recordings and the two editors; defined in the .cpp
    std::unique_ptr<Impl> impl_;
};

}  // namespace SeraphisTest

#endif  // KRATE_PRESENTATION_API
