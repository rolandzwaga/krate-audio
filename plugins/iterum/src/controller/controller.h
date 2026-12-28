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
#include "vstgui/plugin-bindings/vst3editor.h"
#include "preset/preset_manager.h"
#include "update/update_checker.h"
#include "controller/editor_views.h"

#include <filesystem>
#include <memory>

namespace Iterum {

// Forward declarations
class TapPatternEditor;

// ==============================================================================
// Controller Class
// ==============================================================================

class Controller : public Steinberg::Vst::EditControllerEx1,
                   public VSTGUI::VST3EditorDelegate {
public:
    Controller() = default;
    ~Controller() override;  // Defined in cpp to allow unique_ptr with forward declaration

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

    /// The processor's preset state replies (KratePresetStateBytes) go to the preset manager
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;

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

    /// Handle parameter changes - DEBUG: logs all Mode parameter changes
    Steinberg::tresult PLUGIN_API setParamNormalized(
        Steinberg::Vst::ParamID id,
        Steinberg::Vst::ParamValue value) override;

    /// A user gesture on a bound control: VST3Editor calls setParamNormalized, then performEdit. A Taps increase
    /// made this way places the revealed taps that collide (specs/iterum-tap-editor/design.md 3.3).
    Steinberg::tresult performEdit(Steinberg::Vst::ParamID tag,
                                   Steinberg::Vst::ParamValue valueNormalized) override;

    // ===========================================================================
    // VST3EditorDelegate (VSTGUI)
    // ===========================================================================

    /// Create custom views based on view name
    /// Constitution Principle V: Implement for custom view creation
    VSTGUI::CView* createCustomView(
        VSTGUI::UTF8StringPtr name,
        const VSTGUI::UIAttributes& attributes,
        const VSTGUI::IUIDescription* description,
        VSTGUI::VST3Editor* editor) override;

    /// Called when the editor is opened
    void didOpen(VSTGUI::VST3Editor* editor) override;

    /// Called when the editor is about to close
    void willClose(VSTGUI::VST3Editor* editor) override;

    /// Create sub-controllers for delay time sync (DelegationController pattern)
    VSTGUI::IController* createSubController(
        VSTGUI::UTF8StringPtr name,
        const VSTGUI::IUIDescription* description,
        VSTGUI::VST3Editor* editor) override;

    // ===========================================================================
    // Preset Browser (Spec 042)
    // ===========================================================================

    /// Open the preset browser of @p window
    void openPresetBrowser(const EditorWindows::Window& window);

    /// Open the standalone save dialog of @p window (quick save from main UI)
    void openSavePresetDialog(const EditorWindows::Window& window);

    /// Get the preset manager instance
    Krate::Plugins::PresetManager* getPresetManager() const { return presetManager_.get(); }

    /// Test only: rebuilds the preset manager over @p userDir / @p factoryDir (the state-paths probe never writes
    /// to the real preset folders). Never with an editor open: its views hold the old manager.
    Krate::Plugins::PresetManager* presetManagerForTest(std::filesystem::path userDir,
                                                        std::filesystem::path factoryDir) {
        createPresetManager(std::move(userDir), std::move(factoryDir));
        return presetManager_.get();
    }

    // ===========================================================================
    // Custom Pattern Editor (Spec 046)
    // ===========================================================================

    /// Copy current timing pattern to custom pattern parameters: the times and levels that play at the current
    /// tempo, on a synced Length when no clamp engages, else Free (specs/iterum-tap-editor/design.md 2.6)
    void copyCurrentPatternToCustom();

    /// Reset the active custom taps to the even division of the playable length at 0 dB (design 3.4), through the tap
    /// editor of the window that shows @p view, the pressed button
    void resetPatternToDefault(const VSTGUI::CView* view);
    /// The same in the window that was made last; nothing without one
    void resetPatternToDefaultForTest();

    /// True while setComponentState loads parameters in bulk
    [[nodiscard]] bool isBulkParamLoad() const { return bulkParamLoad_; }

    /// Test counters of the pushes into the tap editor: full pushes, and per-id pushes outside a full push
    [[nodiscard]] size_t tapEditorFullPushCountForTest() const { return tapEditorFullPushCount_; }
    [[nodiscard]] size_t tapEditorIdPushCountForTest() const { return tapEditorIdPushCount_; }

    // ===========================================================================
    // Factory
    // ===========================================================================

    static FUnknown* createInstance(void*) {
        return static_cast<Steinberg::Vst::IEditController*>(new Controller());
    }

    // ===========================================================================
    // Interface Support
    // ===========================================================================

    // Declare COM-style interface support
    DEFINE_INTERFACES
        DEF_INTERFACE(Steinberg::Vst::IEditController)
        DEF_INTERFACE(Steinberg::Vst::IEditController2)
    END_DEFINE_INTERFACES(EditController)  // NOLINT(bugprone-parent-virtual-call): SDK macro, forwards to the base on purpose

    DELEGATE_REFCOUNT(EditController)  // NOLINT(bugprone-parent-virtual-call): SDK macro, forwards to the base on purpose

private:
    // ==========================================================================
    // Editor Windows
    // ==========================================================================

    /// Every open window: the visibility rules, the tap editor's watcher, the preset overlays
    void windowOpened(EditorWindows::Window& window);

    // ==========================================================================
    // Custom Pattern Editor (Spec 046)
    // ==========================================================================

    /// The tap pattern editor of the MultiTap panel in @p window, looked up by its tag (920) on every call; null when
    /// the MultiTap panel is not up. UI thread only.
    [[nodiscard]] static TapPatternEditor* tapEditor(const EditorWindows::Window& window);
    /// The tap editor of the window whose control edits parameter @p id, else the first one there is; null without one
    [[nodiscard]] TapPatternEditor* tapEditorOfEdit(Steinberg::Vst::ParamID id);

    /// The tap count before the last setParamNormalized(902), for the placement of a user Taps gesture (3.3)
    int tapCountBeforeSet_ = 4;

    size_t tapEditorFullPushCount_ = 0;
    size_t tapEditorIdPushCount_ = 0;

    /// One parameter that the tap editor of @p window shows has changed (skipped during bulk loads)
    void onTapEditorParamChanged(const EditorWindows::Window& window, Steinberg::Vst::ParamID id);
    /// Pushes parameter @p id into @p view (and, for the read-only triggers, the read-only pattern)
    void pushToTapEditor(Steinberg::Vst::ParamID id, TapPatternEditor& view);
    /// Pushes every parameter the view shows, then the read-only pattern; one full push
    void pushAllToTapEditor(TapPatternEditor& view);
    /// The read-only display of the current preset pattern, computed as Copy computes it (design 5.9)
    void pushPresetPatternToTapEditor(TapPatternEditor& view);
    void pushToTapEditorImpl(Steinberg::Vst::ParamID id, TapPatternEditor& view);

    // ==========================================================================
    // Preset Browser (Spec 042)
    // ==========================================================================

    std::unique_ptr<Krate::Plugins::PresetManager> presetManager_;
    /// The preset subcategory of the current delay mode.
    std::string currentModeSubcategory();

    // ==========================================================================
    // Update Checker
    // ==========================================================================
    std::unique_ptr<Krate::Plugins::UpdateChecker> updateChecker_;

    // ==========================================================================
    // Bulk Parameter Load Guard
    // ==========================================================================

    /// Guard flag: when true, setParamNormalized() skips per-param view updates.
    /// Set during bulk parameter loads (setComponentState)
    /// to avoid thousands of individual invalidRect() calls that crash VSTGUI.
    bool bulkParamLoad_ = false;

    /// Batch-sync all custom views of every window from current parameter state.
    /// Called once after bulk parameter loads instead of per-param updates.
    void syncAllViews();

    /// Builds the preset manager and its save / load wiring (empty paths: the platform preset folders)
    void createPresetManager(std::filesystem::path userDirOverride, std::filesystem::path factoryDirOverride);

    // ==========================================================================
    // Edit Helpers
    // ==========================================================================

    /// Edit a parameter with full notification (beginEdit + setParamNormalized + performEdit + endEdit)
    /// Used by the tap editor's Copy to notify the host of parameter changes
    void editParamWithNotify(Steinberg::Vst::ParamID id, Steinberg::Vst::ParamValue value);

    EditorWindows windows_;
};

} // namespace Iterum
