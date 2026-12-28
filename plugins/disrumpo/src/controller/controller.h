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
#include "preset/preset_manager.h"
#include "update/update_checker.h"
#include "platform/accessibility_helper.h"
#include "midi/midi_cc_manager.h"
#include "controller/editor_views.h"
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

namespace Disrumpo {

// Forward declarations
class SpectrumDisplay;
struct ComponentState;         // state/component_state.h
struct ComponentStateTrailer;  // state/component_state.h

// ==============================================================================
// Controller Class
// ==============================================================================

class Controller : public Steinberg::Vst::EditControllerEx1,
                   public VSTGUI::VST3EditorDelegate,
                   public Steinberg::Vst::IMidiMapping,
                   public Steinberg::Vst::IMidiLearn,
                   public Steinberg::Vst::IDataExchangeReceiver {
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

    /// Called when an editor window has opened (windowOpened)
    void didOpen(VSTGUI::VST3Editor* editor) override;

    /// Called when an editor window is about to close (windowClosing)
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

    /// Get the preset manager instance
    Krate::Plugins::PresetManager* getPresetManager() const { return presetManager_.get(); }

    /// Test only: rebuilds the preset manager over @p userDir / @p factoryDir (the state-paths probe never writes
    /// to the real preset folders). Never with an editor open: its views hold the old manager.
    Krate::Plugins::PresetManager* presetManagerForTest(std::filesystem::path userDir,
                                                        std::filesystem::path factoryDir) {
        createPresetManager(std::move(userDir), std::move(factoryDir));
        return presetManager_.get();
    }

    /// Test seam: every DynamicNodeSelector view the controller keeps of the newest editor (D-061).
    [[nodiscard]] std::vector<const VSTGUI::CView*> cachedNodeSelectorsForTest() const;

    /// Test seam: one tick of the 33 ms timer of the open editors (the headless frame runs no timers).
    void tickEditorTimerForTest() { windows_.tickForTest(); }

    /// Test seam: the spectrum display of the newest editor (nullptr when none is open).
    [[nodiscard]] const SpectrumDisplay* spectrumDisplayForTest() const {
        const auto* views = windows_.newest();
        return views == nullptr ? nullptr : views->spectrum.get();
    }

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
    // Editor Windows
    // ==========================================================================

    static constexpr int kMaxBands = 4;

    /// The first of the open windows: what all of them share.
    void firstWindowOpened();
    void windowOpened(EditorWindows::Window& window);
    static void windowClosing(EditorWindows::Window& window);
    /// The last of the open windows has closed: the delivery of the processor's data ends.
    void lastWindowClosed();

    void hookKeyboard(EditorWindows::Window& window);
    void applyHighContrast(EditorWindows::Window& window) const;
    /// What the window shows of the parameters, now and at every change (visibility_controllers.h)
    void watchParameters(EditorWindows::Window& window);

    /// What belongs to one editor window, and the timer of them all
    EditorWindows windows_;

    // ==========================================================================
    // Spectrum DataExchange (received from Processor via DataExchange API)
    // ==========================================================================

    /// DataExchange fallback handler (IMessage transport for older hosts)
    Steinberg::Vst::DataExchangeReceiverHandler dataExchangeReceiver_{this};

    /// Controller-owned FIFOs populated from DataExchange blocks
    Krate::DSP::SpectrumFIFO<8192> localInputFIFO_;
    Krate::DSP::SpectrumFIFO<8192> localOutputFIFO_;

    /// Sample rate of what the local FIFOs hold (the most recent SpectrumBlock, or Tier 3)
    double cachedSpectrumSampleRate_ = 0.0;

    /// Whether the local FIFOs got samples since the first window opened
    bool spectrumDataAvailable_ = false;

    /// Gives a display the local FIFOs once they hold data. An analysis that runs is left alone.
    void startAnalysis(SpectrumDisplay& display);

    /// Rejects late DataExchange/message callbacks, from the last close (or terminate()) to the next first open.
    /// Not "no window is open": blocks that arrive before the very first open are kept.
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
    // The 33 ms timer of the open editors takes the processor's data once (with the Tier 3 fallback) ...
    void takeProcessorData();
    // ... and then shows it in each window (sweep indicator, spectrum, mod sliders, level meters)
    void showProcessorData(EditorWindows::Window& window);

    // ==========================================================================
    // Level Meters
    // ==========================================================================
    // The meter windows received since the last editor tick (DataExchange blocks,
    // or SharedMeters in Tier 3), merged; each tick takes them for the LevelMeterViews.
    // The views own their ballistics, so the controller keeps no view pointer.
    MeterWindow pendingMeters_{};
    double pendingMeterSampleRate_ = 0.0;
    std::chrono::steady_clock::time_point lastMeterTick_{};
    // What this tick shows in every window: the meters it took, and the time since the last tick
    MeterWindow shownMeters_{};
    double shownMeterSeconds_ = 0.0;
    // Recursively walk view tree: feed and advance every LevelMeterView
    void updateLevelMeters(VSTGUI::CViewContainer* container) const;

    // ==========================================================================
    // Shape Shadow Storage (Phase 2: per-type slot isolation)
    // ==========================================================================
    // Stores per-type shape parameter values for each band/node.
    // Shared between Controller (state save/load) and NodeSelectionController (runtime).
    static constexpr int kMaxMorphNodesCtrl = 4;
    std::array<std::array<ShapeShadowStorage, kMaxMorphNodesCtrl>, kMaxBands> shapeShadowStorage_;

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
    // MIDI CC Manager (Spec 012 US5)
    // ==========================================================================
    std::unique_ptr<Krate::Plugins::MidiCCManager> midiCCManager_;

    /// Tell the host to re-query IMidiMapping (restartComponent(kMidiCCAssignmentChanged))
    void notifyMidiMappingChanged();

    // ==========================================================================
    // Accessibility Preferences Cache (Spec 012 US7)
    // ==========================================================================
    // Read when the first editor opens
    Krate::Plugins::AccessibilityPreferences accessibilityPrefs_;

    // ==========================================================================
    // Preset Browser (Spec 010)
    // ==========================================================================

    std::unique_ptr<Krate::Plugins::PresetManager> presetManager_;

    // Update Checker
    std::unique_ptr<Krate::Plugins::UpdateChecker> updateChecker_;

    // ==========================================================================
    // Bulk Parameter Load Guard
    // ==========================================================================

    /// Guard flag: when true, per-param view updates are suppressed.
    /// Set during bulk parameter loads (applyComponentState)
    /// to avoid thousands of individual invalidRect() calls that crash VSTGUI.
    bool bulkParamLoad_ = false;

    /// Batch-sync all custom views from current parameter state.
    /// Called once after bulk parameter loads instead of per-param updates.
    void syncAllViews();

    // ==========================================================================
    // Preset Loading Helpers
    // ==========================================================================

    /// Builds the preset manager and its save / load wiring (empty paths: the platform preset folders)
    void createPresetManager(std::filesystem::path userDirOverride, std::filesystem::path factoryDirOverride);

    /// A component state -> the parameters: readComponentState (the one reader, state/component_state.h), then
    /// applyStateToParams. setComponentState (a host load, which adopts the stream's instance ID) and a
    /// preset-browser load (which keeps this controller's) both run it.
    Steinberg::tresult applyComponentState(Steinberg::IBStream* state, bool adoptInstanceId);

    /// The sections @p s carries -> the normalized parameters (the VST3 boundary's conversion), the shape shadow
    /// storage and the selected-node proxies; the trailer's instance ID when @p adoptInstanceId.
    void applyStateToParams(const ComponentState& s, const ComponentStateTrailer& trailer, bool adoptInstanceId);
};

} // namespace Disrumpo
