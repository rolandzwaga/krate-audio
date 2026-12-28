#pragma once

// ==============================================================================
// Edit Controller
// ==============================================================================
// Constitution Principle I: VST3 Architecture Separation
// - This is the Controller component (IEditController)
// - MUST be completely separate from Processor
// - Runs on UI thread, NOT audio thread
//
// Constitution Principle V: VSTGUI Development
// - Use UIDescription for UI layout
// - Implement VST3EditorDelegate for custom views
// - UI thread MUST NEVER directly access audio data
// ==============================================================================

#include "public.sdk/source/vst/vsteditcontroller.h"
#include "public.sdk/source/common/memorystream.h"
#include "vstgui/plugin-bindings/vst3editor.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "parameters/arpeggiator_params.h"
#include "preset/preset_manager.h"
#include "update/update_checker.h"
#include "ui/arp_lane.h"
#include "ui/mod_matrix_types.h"
#include "controller/editor_views.h"

#include <array>
#include <atomic>
#include <filesystem>
#include <memory>
#include <cstdint>
#include <utility>
#include <vector>

namespace Ruinae {

template <typename RouteTable>
struct StatePackSet;
struct ScratchVoiceRoutes;
using ScratchStatePacks = StatePackSet<ScratchVoiceRoutes>;  // parameters/component_state.h

// ==============================================================================
// Controller Class
// ==============================================================================

class Controller : public Steinberg::Vst::EditControllerEx1,
                   public Steinberg::Vst::IMidiMapping,
                   public VSTGUI::VST3EditorDelegate {
public:
    Controller() = default;
    ~Controller() override;

    // ===========================================================================
    // IPluginBase
    // ===========================================================================

    /// Called when the controller is first loaded
    Steinberg::tresult PLUGIN_API initialize(FUnknown* context) override;

    /// Called when the controller is unloaded
    Steinberg::tresult PLUGIN_API terminate() override;

    // ===========================================================================
    // IEditController
    // ===========================================================================

    /// Receive processor state and synchronize controller
    /// Constitution Principle I: Controller syncs TO processor state
    Steinberg::tresult PLUGIN_API setComponentState(
        Steinberg::IBStream* state) override;

    /// Save controller-specific state (UI settings, etc.)
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) override;

    /// Restore controller-specific state
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) override;

    /// Create the plugin editor (UI)
    /// Constitution Principle V: Use VSTGUI UIDescription
    Steinberg::IPlugView* PLUGIN_API createView(
        Steinberg::FIDString name) override;

    /// Convert normalized parameter value to string for display
    Steinberg::tresult PLUGIN_API getParamStringByValue(
        Steinberg::Vst::ParamID id,
        Steinberg::Vst::ParamValue valueNormalized,
        Steinberg::Vst::String128 string) override;

    /// Convert string to normalized parameter value
    Steinberg::tresult PLUGIN_API getParamValueByString(
        Steinberg::Vst::ParamID id,
        Steinberg::Vst::TChar* string,
        Steinberg::Vst::ParamValue& valueNormalized) override;

    // ===========================================================================
    // IEditController (parameter sync)
    // ===========================================================================

    /// Push host parameter changes to custom views (StepPatternEditor)
    Steinberg::tresult PLUGIN_API setParamNormalized(
        Steinberg::Vst::ParamID tag,
        Steinberg::Vst::ParamValue value) override;

    /// Receive IMessage from processor (playback position, transport state)
    Steinberg::tresult PLUGIN_API notify(
        Steinberg::Vst::IMessage* message) override;

    // ===========================================================================
    // IMidiMapping (R-030, R-042)
    // ===========================================================================

    /// Bus 0, every channel: pitch bend -> kMidiPitchBendId, channel aftertouch
    /// -> kMidiAftertouchId, CC 1 -> kMidiModWheelId; anything else kResultFalse.
    Steinberg::tresult PLUGIN_API getMidiControllerAssignment(
        Steinberg::int32 busIndex, Steinberg::int16 channel,
        Steinberg::Vst::CtrlNumber midiControllerNumber,
        Steinberg::Vst::ParamID& id) override;

    // ===========================================================================
    // VST3EditorDelegate (VSTGUI)
    // ===========================================================================

    /// Called when the editor is opened
    void didOpen(VSTGUI::VST3Editor* editor) override;

    /// Called when the editor is about to close
    void willClose(VSTGUI::VST3Editor* editor) override;

    /// Called for each view created by UIDescription - wire custom controls
    VSTGUI::CView* verifyView(VSTGUI::CView* view,
                               const VSTGUI::UIAttributes& attributes,
                               const VSTGUI::IUIDescription* description,
                               VSTGUI::VST3Editor* editor) override;

    /// Create custom views (preset browser/save buttons)
    VSTGUI::CView* createCustomView(
        VSTGUI::UTF8StringPtr name,
        const VSTGUI::UIAttributes& attributes,
        const VSTGUI::IUIDescription* description,
        VSTGUI::VST3Editor* editor) override;

    // ===========================================================================
    // Preset Browser (Spec 083)
    // ===========================================================================

    // Each acts on the overlays of @p editor's window; a window without them is left alone.

    /// Open the synth preset browser; closes the arp one (one browser at a time)
    static void openPresetBrowser(VSTGUI::VST3Editor* editor);

    /// Open the ARP preset browser; closes the synth one
    static void openArpPresetBrowser(VSTGUI::VST3Editor* editor);

    /// Open the ARP preset browser with save dialog shown
    static void openArpSavePresetDialog(VSTGUI::VST3Editor* editor);

    /// Open the save preset dialog overlay
    static void openSavePresetDialog(VSTGUI::VST3Editor* editor);

    /// Get the preset manager instance (for custom view buttons)
    Krate::Plugins::PresetManager* getPresetManager() { return presetManager_.get(); }

    /// Rebuilds presetManager_ exactly as initialize() does, but over the given user and factory preset
    /// directories, so a test that opens the browsers never touches the machine's real preset trees.
    /// Call it before the editor opens: the synth and arp preset browsers it builds hold the manager they were given.
    void replacePresetManagerForTest(std::filesystem::path userDir, std::filesystem::path factoryDir) {
        createPresetManager(std::move(userDir), std::move(factoryDir));
    }

    // ===========================================================================
    // ADSR Expanded Overlay
    // ===========================================================================

    /// Open the ADSR expanded overlay of `window` for a specific envelope
    void openAdsrExpandedOverlay(EditorWindows::Window& window, EnvelopeType env);

    // ===========================================================================
    // Action controls (drawer, dice, trance gate patterns)
    // ===========================================================================

    /// What a press of an action control does, in the window that shows it. A control in no window can only roll the
    /// dice. The windows listen to their own controls (verifyView) and do not come through here.
    void valueChanged(VSTGUI::CControl* control);

    // ===========================================================================
    // Factory
    // ===========================================================================

    static FUnknown* createInstance(void*) {
        return static_cast<Steinberg::Vst::IEditController*>(new Controller());
    }

    // ===========================================================================
    // Interface Support
    // ===========================================================================

    DEFINE_INTERFACES
        DEF_INTERFACE(Steinberg::Vst::IEditController)
        DEF_INTERFACE(Steinberg::Vst::IEditController2)
        DEF_INTERFACE(Steinberg::Vst::IMidiMapping)
    END_DEFINE_INTERFACES(EditController)  // NOLINT(bugprone-parent-virtual-call): SDK macro, forwards to the base on purpose

    DELEGATE_REFCOUNT(EditController)  // NOLINT(bugprone-parent-virtual-call): SDK macro, forwards to the base on purpose

    // ===========================================================================
    // Test hooks
    // ===========================================================================

    /// Every cached view pointer of the window made last, by name. The editor-lifecycle tests compare it with the
    /// live frame tree: a pointer that is non-null but not in the tree passes every `if (ptr)`
    /// guard at the deref sites, so it is a use-after-free waiting for the next sync.
    std::vector<std::pair<const char*, VSTGUI::CView*>> cachedViewPointerInventoryForTest() const;

    /// One ~30 fps poll of the eight arp lane playhead parameters, for every editor window (the
    /// tick calls it; public so a test can drive it without a run loop).
    void pollArpLanePlayheads();

    /// One ~30 fps poll of every processor display-data output parameter (trance-gate step,
    /// transport, envelope playback dots, morph pad) and the arp playheads, for every editor window:
    /// the body of the tick, public so a test can drive it without a run loop (R-005).
    void pollProcessorDisplays();

    /// One step of every settings drawer that moves (its timer fires in a run loop only).
    void stepSettingsDrawersForTest() {
        windows_.forEach([](EditorWindows::Window& window) {
            if (window->overlay.drawer.animation) stepSettingsDrawer(window);
        });
    }

    /// The voice route the controller last loaded from a state or received from the processor.
    [[nodiscard]] const Krate::Plugins::ModRoute& cachedVoiceRouteForTest(int index) const {
        return cachedVoiceRoutes_.at(static_cast<size_t>(index));
    }

private:
    // ===========================================================================
    // Editor windows (editor_views.h)
    // ===========================================================================

    EditorWindows windows_;

    void configureWindows();
    void windowOpened(EditorWindows::Window& window);

    /// Handles a change of an action control in `window`
    void actionControlChanged(EditorWindows::Window& window, VSTGUI::CControl& control);

    /// True when `control` is the dice button and was pressed: its parameter is back at 0 then
    bool resetPressedDice(const VSTGUI::CControl& control);

    /// Tells the processor whether any editor window is open (FR-012)
    void sendEditorState(bool open);

    /// Shows one parameter change in `window` (setParamNormalized)
    void showParameter(EditorWindows::Window& window, Steinberg::Vst::ParamID tag, Steinberg::Vst::ParamValue value);

    /// Shows every parameter in `window` (syncAllViews)
    void syncWindow(EditorWindows::Window& window);

    /// Shows the processor's display data in `window`, without the arp lanes
    void showProcessorDisplays(EditorWindows::Window& window);

    /// Shows the arp playheads, and the skips that are new for `window`
    void showArpPlayheads(EditorWindows::Window& window, const ArpViews::SkipCodes& skipCodes);
    static void clearLaneTrails(ArpViews& arp);

    /// Arp Euclidean parameters: dot display, overlays of the lanes, controls group
    void showArpEuclidean(EditorViews& views);

    /// Dims the harmonizer rows above the number of voices
    void dimHarmonizerRows(EditorViews& views);

    /// Wire an ADSRDisplay of `window` based on its control-tag
    void wireAdsrDisplay(EditorWindows::Window& window, Krate::Plugins::ADSRDisplay* display);

    /// Update a sidechain indicator text label (active/inactive)
    void updateSidechainIndicator(VSTGUI::CView* indicator) const;

    /// Sync an ADSRDisplay from current parameter state
    void syncAdsrDisplay(Krate::Plugins::ADSRDisplay* display,
                         uint32_t adsrBaseId, uint32_t curveBaseId,
                         uint32_t bezierEnabledId, uint32_t bezierBaseId);

    /// Rate (Hz) a mod-source display shows: the note value at the display tempo when
    /// synced, else rateFromNormalized(rate). One rule for live edit, state load and
    /// editor open (R-108).
    float modSourceDisplayRateHz(Steinberg::Vst::ParamID syncId, Steinberg::Vst::ParamID rateId,
                                 Steinberg::Vst::ParamID noteValueId,
                                 float (*rateFromNormalized)(double));

    /// Full sync of a mod-source display from parameter state (state load and editor
    /// open share these; R-108). lfoIndex: 0 = LFO 1, 1 = LFO 2.
    void syncLfoWaveformDisplay(Krate::Plugins::LfoWaveformDisplay* display, int lfoIndex);
    void syncChaosModDisplay(Krate::Plugins::ChaosModDisplay* display);
    void syncRunglerDisplay(Krate::Plugins::RunglerDisplay* display);
    void syncSampleHoldDisplay(Krate::Plugins::SampleHoldDisplay* display);
    void syncRandomModDisplay(Krate::Plugins::RandomModDisplay* display);

    /// Push a single parameter change to an ADSRDisplay if it matches
    static void syncAdsrParamToDisplay(Steinberg::Vst::ParamID tag,
                                        Steinberg::Vst::ParamValue value,
                                        Krate::Plugins::ADSRDisplay* display,
                                        uint32_t adsrBaseId, uint32_t curveBaseId,
                                        uint32_t bezierEnabledId, uint32_t bezierBaseId);

    /// Wire the ModMatrixGrid of `window` with callbacks for parameter editing
    void wireModMatrixGrid(EditorWindows::Window& window, Krate::Plugins::ModMatrixGrid* grid);

    /// Show the global routes of the current parameter state in the grid of `window`, unless it is the source
    void syncModMatrixGrid(EditorWindows::Window& window);

    /// Show the cached voice routes in the grid of `window`, unless it is the source
    void showVoiceRoutes(EditorWindows::Window& window);

    /// End the gesture that the grid of `window` holds open, if there is one
    void endGridGesture(const EditorWindows::Window& window);

    /// Push all seven parameters of every global route slot from the state of `grid` to VST params
    void pushAllGlobalRouteParams(const Krate::Plugins::ModMatrixGrid& grid);

    /// Push the seven parameters of one global route slot: setParamNormalized, then
    /// performEdit. With onlyIfChanged, a value equal to the controller's current one
    /// is not sent.
    void pushGlobalRouteSlot(int slot, const Krate::Plugins::ModRoute& route, bool onlyIfChanged);

    /// Push one global route parameter: setParamNormalized, then performEdit inside its
    /// own gesture, or inside a grid's gesture when one is open for that ID.
    void pushGlobalRouteParam(Steinberg::Vst::ParamID id, double value, bool onlyIfChanged);

    /// Send one voice route slot to the processor (VoiceModRouteUpdate IMessage).
    /// An inactive route clears the slot there.
    void sendVoiceRouteToProcessor(int slot, const Krate::Plugins::ModRoute& route);

    /// Wire a ModRingIndicator instance of `window` found in verifyView()
    void wireModRingIndicator(EditorWindows::Window& window, Krate::Plugins::ModRingIndicator* indicator);

    /// Rebuild ArcInfo lists for all ModRingIndicator instances of `window` from current params
    void rebuildRingIndicators(EditorWindows::Window& window);

    /// Select a modulation route in the grid of `window`, for cross-component communication (FR-027)
    static void selectModulationRoute(EditorWindows::Window& window, int sourceIndex, int destIndex);

    /// Toggle the settings drawer of `window` open/closed with animation
    static void toggleSettingsDrawer(EditorWindows::Window& window);

    /// One step of that animation; the last one stops it
    static void stepSettingsDrawer(EditorWindows::Window& window);

    // ==========================================================================
    // UI State
    // ==========================================================================

    /// The window whose grid is changing global routes right now, null otherwise. Reentrancy guard for the
    /// grid→param→sync loop: its grid is not written back, the grids of the other windows are.
    EditorWindows::WindowRef modMatrixSource_;
    /// The same for the voice routes and their IMessage round-trip
    EditorWindows::WindowRef voiceRouteSource_;

    /// The global route parameter whose gesture a grid holds open (amount or smooth drag), and the grid's window
    struct GridGesture {
        EditorWindows::WindowRef window;
        Steinberg::Vst::ParamID id = Steinberg::Vst::kNoParamId;
    };
    GridGesture openGridGesture_;

    /// The voice routes that every grid shows. They arrive via IMessage from the
    /// processor or in a state, also while no grid exists (editor not open):
    /// wireModMatrixGrid() replays them.
    std::array<Krate::Plugins::ModRoute, Krate::Plugins::kMaxVoiceRoutes> cachedVoiceRoutes_{};

    static constexpr int kMaxRingIndicators = 7;

    /// Sidechain active state (updated from processor output parameter)
    bool sidechainActive_ = false;

    /// Guard flag: when true, setParamNormalized() skips per-param view updates.
    /// Set during bulk parameter loads (setComponentState, loadComponentStateWithNotify)
    /// to avoid thousands of individual invalidRect() calls that crash VSTGUI.
    bool bulkParamLoad_ = false;

    /// Batch-sync all custom views of every window from current parameter state.
    /// Called once after bulk parameter loads instead of per-param updates, with
    /// the frames hidden (EditorWindows::hideFrames): a hidden frame ignores the
    /// hundreds of invalidRect() calls that the parameters' dependents make.
    void syncAllViews();

    /// True once the processor has published a modulated morph position
    /// (kMorphPadModXId / kMorphPadModYId): the morph pad then follows those
    /// values, not the Mixer Position / Tilt parameters.
    bool morphPadFollowsProcessor_ = false;

    // ==========================================================================
    // Arp Interaction Polish (Phase 11c)
    // ==========================================================================

    /// Mark a skipped step in a lane of `window` (UI thread; called from showArpPlayheads)
    static void handleArpSkipEvent(EditorWindows::Window& window, int lane, int step);

    /// The raw code of a lane's skip output parameter (kArpSkipLane0Id + lane):
    /// step + 1 + 33 * (seq & 3), or 0 for none (R-069)
    long readArpSkipCode(int lane);
    ArpViews::SkipCodes readArpSkipCodes();

    /// Copy the values of a lane of `window` to the clipboard; every window then offers Paste (Phase 11c, T059)
    void onLaneCopy(EditorWindows::Window& window, int laneIndex);

    /// Paste clipboard values to a lane of `window` (Phase 11c, T060)
    void onLanePaste(EditorWindows::Window& window, int targetLaneIndex);

    /// Wire copy/paste callbacks on all 8 lanes of `window` (Phase 11c, T061)
    void wireCopyPasteCallbacks(EditorWindows::Window& window);

    /// Get a lane of `window` by index (0-7), null while the Seq page does not show
    static Krate::Plugins::IArpLane* getArpLane(EditorWindows::Window& window, int index);

    /// Get the step base parameter ID for a given lane index (0-7)
    static uint32_t getArpLaneStepBaseParamId(int index);

    /// Get the length parameter ID for a given lane index (0-7)
    static uint32_t getArpLaneLengthParamId(int index);

    /// One for all windows, from a copy to the last close
    Krate::Plugins::LaneClipboard clipboard_;

    static constexpr int kArpLaneCount = ArpViews::kLaneCount;
    bool wasTransportPlaying_ = false;  ///< Track transport state for stop→clear

    // ==========================================================================
    // Preset Browser (Spec 083)
    // ==========================================================================

    /// Builds presetManager_ with its state/load providers. Empty paths keep the platform preset
    /// directories; replacePresetManagerForTest() passes temp ones.
    void createPresetManager(std::filesystem::path userDirOverride, std::filesystem::path factoryDirOverride);

    std::unique_ptr<Krate::Plugins::PresetManager> presetManager_;

    // Update Checker
    std::unique_ptr<Krate::Plugins::UpdateChecker> updateChecker_;

protected:
    // ==========================================================================
    // Preset Loading Helpers (Spec 083)
    // ==========================================================================
    // Protected (not private) to enable test subclass access via `using` pattern.

    /// The preset browser's load (state-path-audit T5, R-196): the processor applies the state through its
    /// setState (arp-only: only its arp pack, kPresetLoadArpOnlyKind), the controller mirrors the same bytes
    /// through applyComponentState, and the host hears one restartComponent + setDirty. No performEdit replay.
    /// @param state Stream containing component state in Processor::getState() format
    /// @param arpOnly If true, only arp parameters are applied; all others are read but discarded
    /// @return true when the processor and the controller both accepted the state
    bool loadComponentStateWithNotify(Steinberg::IBStream* state, bool arpOnly = false);

    /// The one controller parser of a component state: setComponentState (a host load) and the preset
    /// browser's mirror both run it. @p refuseUnreadable: an empty or unknown-version stream is refused (a
    /// preset) instead of keeping the current values (a host load).
    Steinberg::tresult applyComponentState(Steinberg::IBStream* state, bool arpOnly, bool refuseUnreadable);

    /// The one state -> normalized-parameter mapping: what readComponentState read (every pack, the ones
    /// the stream lacks at their defaults, R-212) set as parameters, and the voice routes cached and shown.
    /// @p arpOnly: only the arp pack is applied.
    void applyStateToParams(const ScratchStatePacks& packs, const ArpeggiatorParams& arp, bool arpOnly);
};

} // namespace Ruinae
