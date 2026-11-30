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

#include "base/source/fstreamer.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "public.sdk/source/vst/utility/dataexchange.h"
#include "pluginterfaces/vst/ivstdataexchange.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "pluginterfaces/vst/ivstmidilearn.h"
#include "vstgui/plugin-bindings/vst3editor.h"
#include "vstgui/lib/cvstguitimer.h"
#include "vstgui/lib/iviewlistener.h"
#include "preset/preset_manager.h"
#include "update/update_checker.h"
#include "platform/accessibility_helper.h"
#include "midi/midi_cc_manager.h"
#include "controller/keyboard_shortcut_handler.h"
#include "controller/spectrum_block.h"
#include "shared_display.h"

#include "dsp/morph_node.h"

#include <krate/dsp/primitives/spectrum_fifo.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <vector>

namespace Krate::Plugins {
class PresetBrowserView;
class SavePresetDialogView;
class UpdateBannerView;
}

namespace Disrumpo {

// Forward declarations
class SpectrumDisplay;
class DynamicNodeSelector;
class MorphPad;
class SweepIndicator;

// ==============================================================================
// Controller Class
// ==============================================================================

class Controller : public Steinberg::Vst::EditControllerEx1,
                   public VSTGUI::VST3EditorDelegate,
                   public Steinberg::Vst::IMidiMapping,
                   public Steinberg::Vst::IMidiLearn,
                   public Steinberg::Vst::IDataExchangeReceiver,
                   private VSTGUI::ViewListenerAdapter {
public:
    Controller() = default;
    ~Controller() override;  // Defined in cpp to allow unique_ptr with forward declaration

    // ===========================================================================
    // IPluginBase
    // ===========================================================================

    /// Called when the controller is first loaded
    /// Registers all ~450 parameters for the Disrumpo plugin
    Steinberg::tresult PLUGIN_API initialize(FUnknown* context) override;

    /// Called when the controller is unloaded
    Steinberg::tresult PLUGIN_API terminate() override;

    // ===========================================================================
    // IEditController
    // ===========================================================================

    /// Receive processor state and synchronize controller
    /// FR-026: Sync from processor state
    Steinberg::tresult PLUGIN_API setComponentState(
        Steinberg::IBStream* state) override;

    /// Save controller-specific state (UI settings, etc.)
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) override;

    /// Restore controller-specific state
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) override;

    /// Create the plugin editor (UI)
    /// Returns VST3Editor with editor.uidesc
    Steinberg::IPlugView* PLUGIN_API createView(
        Steinberg::FIDString name) override;

    /// Convert normalized parameter value to string for display
    /// FR-027: Custom formatting for Drive, Mix, Gain, Type, Pan
    Steinberg::tresult PLUGIN_API getParamStringByValue(
        Steinberg::Vst::ParamID id,
        Steinberg::Vst::ParamValue valueNormalized,
        Steinberg::Vst::String128 string) override;

    /// Convert string to normalized parameter value
    Steinberg::tresult PLUGIN_API getParamValueByString(
        Steinberg::Vst::ParamID id,
        Steinberg::Vst::TChar* string,
        Steinberg::Vst::ParamValue& valueNormalized) override;

    /// A new value of the processor's latency output parameter (kLatencyOutputId) calls
    /// restartComponent(kLatencyChanged): the host re-queries getLatencySamples() from
    /// this thread, never from the audio thread (D-026, T2.10).
    Steinberg::tresult PLUGIN_API setParamNormalized(
        Steinberg::Vst::ParamID tag,
        Steinberg::Vst::ParamValue value) override;

    // ===========================================================================
    // VST3EditorDelegate (VSTGUI)
    // ===========================================================================

    /// Create custom views based on view name
    /// FR-013: Creates SpectrumDisplay, MorphPad (placeholder)
    VSTGUI::CView* createCustomView(
        VSTGUI::UTF8StringPtr name,
        const VSTGUI::UIAttributes& attributes,
        const VSTGUI::IUIDescription* description,
        VSTGUI::VST3Editor* editor) override;

    /// Called when the editor is opened
    /// FR-023: Creates visibility controllers
    void didOpen(VSTGUI::VST3Editor* editor) override;

    /// Called when the editor is about to close
    /// FR-024: Properly deactivates and cleans up visibility controllers
    void willClose(VSTGUI::VST3Editor* editor) override;

    /// Create sub-controllers for band parameter remapping
    /// Used by BandShapeTab, BandMainTab wrapper templates
    VSTGUI::IController* createSubController(
        VSTGUI::UTF8StringPtr name,
        const VSTGUI::IUIDescription* description,
        VSTGUI::VST3Editor* editor) override;

    /// Create context menu for MIDI Learn (Spec 012 FR-031)
    VSTGUI::COptionMenu* createContextMenu(
        const VSTGUI::CPoint& pos,
        VSTGUI::VST3Editor* editor) override;

    /// Find parameter under mouse position (Spec 012 FR-031)
    bool findParameter(
        const VSTGUI::CPoint& pos,
        Steinberg::Vst::ParamID& paramID,
        VSTGUI::VST3Editor* editor) override;

    /// Context-menu "MIDI Learn": arm a learn for paramId
    void startMidiLearn(Steinberg::Vst::ParamID paramId);

    /// Context-menu "Clear MIDI Learn": remove every mapping of paramId
    void clearMidiLearn(Steinberg::Vst::ParamID paramId);

    /// Context-menu "Save Mapping with Preset": move paramId's mapping between global and per-preset
    void toggleMidiMappingScope(Steinberg::Vst::ParamID paramId);

    // ===========================================================================
    // Preset Browser (Spec 010)
    // ===========================================================================

    /// Open the preset browser modal
    void openPresetBrowser();

    /// Close the preset browser modal
    void closePresetBrowser();

    /// Open standalone save preset dialog (quick save from main UI)
    void openSavePresetDialog();

    /// Get the preset manager instance
    Krate::Plugins::PresetManager* getPresetManager() const { return presetManager_.get(); }

    /// Test only: rebuilds the preset manager over @p userDir / @p factoryDir (the state-paths probe never writes
    /// to the real preset folders). Never with an editor open: its views hold the old manager.
    Krate::Plugins::PresetManager* presetManagerForTest(std::filesystem::path userDir,
                                                        std::filesystem::path factoryDir) {
        createPresetManager(std::move(userDir), std::move(factoryDir));
        return presetManager_.get();
    }

    /// Test seam: every DynamicNodeSelector view the controller holds a raw pointer to (D-061).
    [[nodiscard]] std::vector<const VSTGUI::CView*> cachedNodeSelectorsForTest() const;

    /// Test seam: one tick of the open editor's 33 ms timer (the headless frame runs no timers).
    void tickEditorTimerForTest() { onEditorTimer(); }

    /// Test seam: the spectrum display of the open editor (nullptr when closed).
    [[nodiscard]] const SpectrumDisplay* spectrumDisplayForTest() const { return spectrumDisplay_; }

    // ===========================================================================
    // IMidiMapping (FR-028, FR-029)
    // ===========================================================================

    /// Map MIDI CC to parameter ID for MIDI CC control of sweep frequency
    Steinberg::tresult PLUGIN_API getMidiControllerAssignment(
        Steinberg::int32 busIndex, Steinberg::int16 channel,
        Steinberg::Vst::CtrlNumber midiControllerNumber,
        Steinberg::Vst::ParamID& id) override;

    // ===========================================================================
    // IMidiLearn
    // ===========================================================================

    /// Live CC from the host (UI thread): completes an armed context-menu MIDI Learn
    Steinberg::tresult PLUGIN_API onLiveMIDIControllerInput(
        Steinberg::int32 busIndex, Steinberg::int16 channel,
        Steinberg::Vst::CtrlNumber midiCC) override;

    // ===========================================================================
    // IConnectionPoint (IMessage handling)
    // ===========================================================================

    /// Handle messages from Processor (the DataExchange IMessage fallback)
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;

    // ===========================================================================
    // IDataExchangeReceiver (spectrum audio data from Processor)
    // ===========================================================================

    void PLUGIN_API queueOpened(
        Steinberg::Vst::DataExchangeUserContextID userContextID,
        Steinberg::uint32 blockSize,
        Steinberg::TBool& dispatchOnBackgroundThread) override;

    void PLUGIN_API queueClosed(
        Steinberg::Vst::DataExchangeUserContextID userContextID) override;

    void PLUGIN_API onDataExchangeBlocksReceived(
        Steinberg::Vst::DataExchangeUserContextID userContextID,
        Steinberg::uint32 numBlocks,
        Steinberg::Vst::DataExchangeBlock* blocks,
        Steinberg::TBool onBackgroundThread) override;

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
        DEF_INTERFACE(Steinberg::Vst::IMidiLearn)
        DEF_INTERFACE(Steinberg::Vst::IDataExchangeReceiver)
    // The SDK macros forward queryInterface / addRef / release to the base on purpose.
    END_DEFINE_INTERFACES(EditController)  // NOLINT(bugprone-parent-virtual-call)

    DELEGATE_REFCOUNT(EditController)  // NOLINT(bugprone-parent-virtual-call)

    // ==========================================================================
    // Test Accessors
    // ==========================================================================

    /// @brief Check if spectrum data has been received via DataExchange.
    [[nodiscard]] bool isSpectrumDataAvailable() const { return spectrumDataAvailable_; }

    /// @brief Get controller-local input FIFO (for test verification).
    [[nodiscard]] Krate::DSP::SpectrumFIFO<8192>& getLocalInputFIFO() { return localInputFIFO_; }

    /// @brief Get controller-local output FIFO (for test verification).
    [[nodiscard]] Krate::DSP::SpectrumFIFO<8192>& getLocalOutputFIFO() { return localOutputFIFO_; }

    /// @brief Test seam: the displays are fed by DataExchange blocks (not the Tier-3 fallback).
    [[nodiscard]] bool isDataExchangeDeliveringForTest() const { return dataExchangeActive_; }

private:
    /// IViewListener: clears the dynamicNodeSelectors_ slot of a selector being deleted (D-061)
    void viewWillDelete(VSTGUI::CView* view) override;

    // ==========================================================================
    // Parameter Registration Helpers
    // ==========================================================================

    /// Register global parameters (Input Gain, Output Gain, Mix, Band Count, Oversample)
    void registerGlobalParams();

    /// Register sweep parameters (Enable, Frequency, Width, Intensity, MorphLink, Falloff)
    void registerSweepParams();

    /// Register modulation parameters (placeholder for Week 9)
    void registerModulationParams();

    /// Register per-band parameters for all 4 bands
    void registerBandParams();

    /// Register per-node parameters for all 4 bands x 4 nodes
    void registerNodeParams();

    // ==========================================================================
    // UI State
    // ==========================================================================

    /// Active editor instance (nullptr when editor is closed)
    VSTGUI::VST3Editor* activeEditor_ = nullptr;

    /// Pointer to the SpectrumDisplay instance (for listener registration)
    SpectrumDisplay* spectrumDisplay_ = nullptr;

    /// Pointer to the SweepIndicator instance (for sweep visualization)
    SweepIndicator* sweepIndicator_ = nullptr;

    // ==========================================================================
    // Spectrum DataExchange (received from Processor via DataExchange API)
    // ==========================================================================

    /// DataExchange fallback handler (IMessage transport for older hosts)
    Steinberg::Vst::DataExchangeReceiverHandler dataExchangeReceiver_{this};

    /// Controller-owned FIFOs populated from DataExchange blocks
    Krate::DSP::SpectrumFIFO<8192> localInputFIFO_;
    Krate::DSP::SpectrumFIFO<8192> localOutputFIFO_;

    /// Cached sample rate from most recent SpectrumBlock
    double cachedSpectrumSampleRate_ = 0.0;

    /// Whether we've received at least one spectrum block (for editor connection)
    bool spectrumDataAvailable_ = false;

    /// Guard: set true during willClose() to reject late DataExchange/message callbacks
    std::atomic<bool> editorClosing_{false};

    // ==========================================================================
    // SharedDisplayBridge (Tier 3 fallback)
    // ==========================================================================

    uint64_t instanceId_{0};
    /// The processor's SharedDisplay (shared_display.h), looked up by instanceId_
    /// again on every editor tick (the processor may have terminated since)
    SharedDisplay* sharedDisplay_{nullptr};
    /// A DataExchange block arrived within the last kDataExchangeStallTicks editor ticks
    bool dataExchangeActive_{false};
    /// Editor ticks since the last DataExchange block (stops counting at the stall)
    int fallbackTickCounter_{0};
    /// DataExchange stalled: every editor tick copies the processor's new shared-FIFO
    /// samples into the local FIFOs (which the spectrum display always reads) and reads
    /// its SharedMeters, until DataExchange blocks arrive again
    bool tier3Active_{false};
    /// The SharedDisplay tier3InputRead_ / tier3OutputRead_ count in
    const SharedDisplay* tier3Source_{nullptr};
    size_t tier3InputRead_{0};
    size_t tier3OutputRead_{0};
    /// Scratch for one tick's Tier-3 copy, at most a FIFO-full
    static constexpr size_t kTier3CopyMax = 8192;
    std::array<float, kTier3CopyMax> tier3Scratch_{};
    /// ~330 ms of the 33 ms editor timer without a DataExchange block: the 10th tick reads Tier 3
    static constexpr int kDataExchangeStallTicks = 10;
    /// Tier 3: copies the samples `from` received since `readPos` into `to`
    void copyTier3Samples(Krate::DSP::SpectrumFIFO<8192>& from, Krate::DSP::SpectrumFIFO<8192>& to, size_t& readPos);

    /// Magic marker for instanceId in state stream (must match processor)
    static constexpr Steinberg::int32 kInstanceIdMarker = 0x4B524154;
    /// Tags the MorphPad node positions that follow the instance ID in the processor state
    static constexpr Steinberg::int32 kNodePositionsMarker = 0x4E504F53;  // "NPOS"

    // ==========================================================================
    // Modulation Offset Visualization
    // ==========================================================================
    // Latest modulation offsets by ModDest index, copied from each SpectrumBlock (D-045),
    // or in Tier 3 from the processor's SharedDisplay every editor tick
    std::array<float, kSpectrumBlockModOffsets> cachedModOffsets_{};
    // Recursively walk view tree and update ModSlider offsets from cached array
    void updateModSliders(VSTGUI::CViewContainer* container);
    // Body of the open editor's 33 ms timer (sweep indicator, mod sliders, level meters, Tier 3 fallback)
    void onEditorTimer();

    // ==========================================================================
    // Level Meters
    // ==========================================================================
    // The meter windows received since the last editor tick (DataExchange blocks,
    // or SharedMeters in Tier 3), merged; handed to every LevelMeterView each tick.
    // The views own their ballistics, so the controller keeps no view pointer.
    MeterWindow pendingMeters_{};
    double pendingMeterSampleRate_ = 0.0;
    std::chrono::steady_clock::time_point lastMeterTick_{};
    // Recursively walk view tree: feed and advance every LevelMeterView
    void updateLevelMeters(VSTGUI::CViewContainer* container, double dtSeconds);

    // ==========================================================================
    // Visibility Controllers (FR-021, FR-022, FR-025)
    // ==========================================================================
    // Band visibility controllers - show/hide band containers based on Band Count
    // Using IDependent mechanism for thread-safe parameter observation

    static constexpr int kMaxBands = 4;
    std::array<Steinberg::IPtr<Steinberg::FObject>, kMaxBands> bandVisibilityControllers_;

    // ==========================================================================
    // Expanded State Visibility Controllers (T079, FR-015)
    // ==========================================================================
    // Expand/collapse visibility controllers - show/hide BandStripExpanded based on Band*Expanded
    std::array<Steinberg::IPtr<Steinberg::FObject>, kMaxBands> expandedVisibilityControllers_;

    // ==========================================================================
    // Node Selection Controllers (US7 FR-024/FR-025)
    // ==========================================================================
    // Updates DisplayedType proxy when SelectedNode changes
    std::array<Steinberg::IPtr<Steinberg::FObject>, kMaxBands> nodeSelectionControllers_;
    /// Per band: the header Bias knob's group shows only for types with a Bias slot (user ruling 2026-11-10)
    std::array<Steinberg::IPtr<Steinberg::FObject>, kMaxBands> biasKnobVisibilityControllers_;

    // ==========================================================================
    // Shape Shadow Storage (Phase 2: per-type slot isolation)
    // ==========================================================================
    // Stores per-type shape parameter values for each band/node.
    // Shared between Controller (state save/load) and NodeSelectionController (runtime).
    static constexpr int kMaxMorphNodesCtrl = 4;
    std::array<std::array<ShapeShadowStorage, kMaxMorphNodesCtrl>, kMaxBands> shapeShadowStorage_;

    // ==========================================================================
    // Dynamic Node Selectors (US6)
    // ==========================================================================
    // Custom CSegmentButton controls that show/hide A/B/C/D based on ActiveNodes.
    // Cleared by viewWillDelete when a selector dies. The compact (auto-hide)
    // selectors on the Shape pages are never cached: a UIViewSwitchContainer
    // frees them on every Main/Shape switch (D-061).
    std::array<DynamicNodeSelector*, kMaxBands> dynamicNodeSelectors_{};

    // ==========================================================================
    // MorphPads (US6)
    // ==========================================================================
    // MorphPad controls that show/hide nodes based on ActiveNodes
    std::array<MorphPad*, kMaxBands> morphPads_{};

    // ==========================================================================
    // Sweep Visualization (FR-047, FR-049)
    // ==========================================================================
    // Timer for consistent sweep indicator redraws (~30fps)
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> sweepVisualizationTimer_;

    // IDependent controller for sweep output parameter -> UI updates
    Steinberg::IPtr<Steinberg::FObject> sweepVisualizationController_;

    // ==========================================================================
    // Band Count Display Controller
    // ==========================================================================
    // Updates SpectrumDisplay band count when Bands dropdown changes
    Steinberg::IPtr<Steinberg::FObject> bandCountDisplayController_;

    // Moves the SpectrumDisplay dividers when a crossover parameter changes (D-071)
    Steinberg::IPtr<Steinberg::FObject> crossoverParamObserver_;

    // ==========================================================================
    // Spectrum Mode Controller
    // ==========================================================================
    // Updates SpectrumDisplay view mode (Wet/Dry/Both) when parameter changes
    Steinberg::IPtr<Steinberg::FObject> spectrumModeController_;

    // ==========================================================================
    // Crossover Drag Bridge
    // ==========================================================================
    // Bridges SpectrumDisplay crossover drag events to VST3 parameter changes
    Steinberg::IPtr<Steinberg::FObject> crossoverDragBridge_;

    // ==========================================================================
    // Window Size State (Spec 012 US2)
    // ==========================================================================
    // Persisted in controller state for session restore (FR-023)
    double lastWindowWidth_ = 1000.0;   // FR-020: Default 1000px
    double lastWindowHeight_ = 600.0;   // FR-020: Default 600px (5:3 ratio)

    // ==========================================================================
    // Keyboard Shortcut Handler (Spec 012 US4)
    // ==========================================================================
    std::unique_ptr<KeyboardShortcutHandler> keyboardHandler_;

    // ==========================================================================
    // MIDI CC Manager (Spec 012 US5)
    // ==========================================================================
    std::unique_ptr<Krate::Plugins::MidiCCManager> midiCCManager_;

    /// Tell the host to re-query IMidiMapping (restartComponent(kMidiCCAssignmentChanged))
    void notifyMidiMappingChanged();

    // ==========================================================================
    // Modulation Panel Visibility Controller (Spec 012 US3)
    // ==========================================================================
    Steinberg::IPtr<Steinberg::FObject> modPanelVisController_;

    // ==========================================================================
    // Accessibility Preferences Cache (Spec 012 US7)
    // ==========================================================================
    Krate::Plugins::AccessibilityPreferences accessibilityPrefs_;

    // ==========================================================================
    // Preset Browser (Spec 010)
    // ==========================================================================

    std::unique_ptr<Krate::Plugins::PresetManager> presetManager_;
    Krate::Plugins::PresetBrowserView* presetBrowserView_ = nullptr;  // Owned by frame
    Krate::Plugins::SavePresetDialogView* savePresetDialogView_ = nullptr;  // Owned by frame

    // Update Checker
    std::unique_ptr<Krate::Plugins::UpdateChecker> updateChecker_;
    Krate::Plugins::UpdateBannerView* updateBannerView_ = nullptr;  // Owned by frame

    // ==========================================================================
    // Bulk Parameter Load Guard
    // ==========================================================================

    /// Guard flag: when true, per-param view updates are suppressed.
    /// Set during bulk parameter loads (applyComponentState)
    /// to avoid thousands of individual invalidRect() calls that crash VSTGUI.
    bool bulkParamLoad_ = false;

    /// RAII guard that suppresses ALL VSTGUI invalidRect() calls during bulk
    /// parameter loads by hiding the CFrame. CFrame::invalidRect() short-circuits
    /// when isVisible() is false, preventing the IDependent notification chain
    /// (Parameter::changed -> ParameterChangeListener::update -> CControl::setValue
    /// -> invalidRect) from accumulating hundreds of platform invalidation calls.
    /// On destruction, restores visibility and triggers a single full-frame repaint.
    struct FrameInvalidationGuard {
        VSTGUI::CFrame* frame_ = nullptr;
        explicit FrameInvalidationGuard(VSTGUI::VST3Editor* editor) {
            if (editor) frame_ = editor->getFrame();
            if (frame_) frame_->setVisible(false);
        }
        ~FrameInvalidationGuard() {
            if (frame_) {
                frame_->setVisible(true);
                frame_->invalid();
            }
        }
        FrameInvalidationGuard(const FrameInvalidationGuard&) = delete;
        FrameInvalidationGuard& operator=(const FrameInvalidationGuard&) = delete;
    };

    /// Batch-sync all custom views from current parameter state.
    /// Called once after bulk parameter loads instead of per-param updates.
    void syncAllViews();

    // ==========================================================================
    // Preset Loading Helpers
    // ==========================================================================

    /// Builds the preset manager and its save / load wiring (empty paths: the platform preset folders)
    void createPresetManager(std::filesystem::path userDirOverride, std::filesystem::path factoryDirOverride);

    /// The one controller parser of a component state: setComponentState (a host load, which adopts the stream's
    /// instance ID) and a preset-browser load (which keeps this controller's) both run it.
    Steinberg::tresult applyComponentState(Steinberg::IBStream* state, bool adoptInstanceId);

    template <typename ParamSetter>
    bool parseComponentState(Steinberg::IBStreamer& streamer, int32_t version, ParamSetter&& setter);

    /// After parseComponentState: the state trailer's tagged blocks in either order, the MorphPad node positions
    /// (passed to @p setter; the corners for a state without them) and the instance ID (adopted when
    /// @p adoptInstanceId)
    template <typename ParamSetter>
    void parseStateTrailer(Steinberg::IBStreamer& streamer, const ParamSetter& setter, bool adoptInstanceId);
};

} // namespace Disrumpo
