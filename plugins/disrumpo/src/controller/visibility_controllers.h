#pragma once

// ==============================================================================
// What a parameter shows and hides in an editor window, and the logic of the selected node
// ==============================================================================
// Each show...() function brings one window up to date. The controller watches the parameters for every open window
// and calls them (Controller::watchParameters).
//
// A container is found by a marker: a control without size that carries the container's tag. It is looked up at every
// change, because VSTGUI builds and deletes pages while the window is open.
//
// setParamNormalized() is a call of the UI thread, and so is everything here.
// ==============================================================================

#include "public.sdk/source/vst/vsteditcontroller.h"
#include "public.sdk/source/vst/vstparameters.h"
#include "vstgui/lib/cviewcontainer.h"

#include "controller/editor_views.h"
#include "controller/mod_panel_size.h"
#include "controller/views/spectrum_display.h"
#include "ui/window_watcher.h"

#include <array>
#include <atomic>
#include <cstdint>

namespace Disrumpo {

/// The container below (or at) @p root that directly holds the first control with @p tag, or nullptr.
[[nodiscard]] VSTGUI::CViewContainer* findContainerHolding(VSTGUI::CViewContainer& root, std::int32_t tag);

/// Shows or hides the container that holds the control with @p tag.
void showContainer(const EditorWindows::Window& window, std::int32_t tag, bool visible);

/// The number of bands [1-4] at the normalized value of Band Count.
[[nodiscard]] int bandCountFromNorm(double normalized);

/// The band containers, the dividers of the spectrum, and the bands that Tab cycles over (D-068).
void showBandCount(EditorWindows::Window& window, int bandCount);

/// The view mode (Wet / Dry / Both) at the normalized value of Spectrum Mode.
void showSpectrumMode(EditorWindows::Window& window, double normalized);

/// The modulation panel. When it opens or closes, the window asks its host for the size that fits.
void showModPanel(EditorWindows::Window& window, bool shown);

/// The sweep indicator, and how much the sweep adds to each band of the spectrum.
void showSweep(EditorWindows::Window& window, Steinberg::Vst::EditController& controller);

using ModPanelToggleController = ModPanelSize;  ///< the old name of the two heights

// ==============================================================================
// NodeSelectionController: Bidirectional sync between DisplayedType and nodes
// ==============================================================================

struct ShapeShadowStorage;

/// It writes parameters, so it exists once per band however many windows are open.
class NodeSelectionController : public Krate::Plugins::ParameterLogic {
public:
    static constexpr int kNumNodes = 4;
    /// Per-type shape memory of each node of one band (indexed by node).
    using NodeShapeShadows = std::array<ShapeShadowStorage, kNumNodes>;

    NodeSelectionController(
        Steinberg::Vst::EditControllerEx1* controller,
        uint8_t band,
        NodeShapeShadows* shapeShadows = nullptr);

    ~NodeSelectionController() override;
    void deactivate() noexcept override;
    void PLUGIN_API update(Steinberg::FUnknown* changedUnknown, Steinberg::int32 message) override;

    OBJ_METHODS(NodeSelectionController, Krate::Plugins::ParameterLogic)

private:
    int getSelectedNode() const;
    bool isProxyParam(Steinberg::Vst::Parameter* param) const;
    bool findNodeParam(Steinberg::Vst::Parameter* param, int& node, int& proxyIndex) const;
    void editParam(Steinberg::Vst::ParamID id, double normValue);
    void copySelectedNodeToDisplayedType();
    void copySelectedNodeToProxies();
    void copyProxyToSelectedNode(Steinberg::Vst::Parameter* changedProxy);
    void copySelectedNodeParamToProxy(int proxyIndex);
    void copyDisplayedTypeToSelectedNode();
    /// The selected node's type's Bias slot (biasShapeSlot), or -1.
    int selectedBiasSlot() const;
    /// Show on the Bias knob what sets the selected node's bias: its type's Bias slot, else kNodeBias.
    void syncBiasProxy();
    /// Edit the selected node's Bias slot to @p value (and kNodeBias, which mirrors it), and move
    /// the knob of proxy @p otherProxy (the Bias knob or the slot's) to it (user ruling 2026-11-10).
    void editBiasSlot(double value, int otherProxy);

    static constexpr int kBiasProxy = 3;        // index of the Bias proxy (kProxyIndexToNodeParam)
    static constexpr int kFirstShapeProxy = 4;  // index of the Shape0 proxy

    Steinberg::Vst::EditControllerEx1* controller_;
    uint8_t band_;
    Steinberg::Vst::Parameter* selectedNodeParam_ = nullptr;
    Steinberg::Vst::Parameter* nodeTypeParams_[kNumNodes] = {nullptr, nullptr, nullptr, nullptr};
    Steinberg::Vst::Parameter* displayedTypeParam_ = nullptr;
    static constexpr int kNumProxyParams = 14;  // Drive, Mix, Tone, Bias, Shape0-9
    Steinberg::Vst::Parameter* proxyParams_[kNumProxyParams] = {};
    /// Real node params behind the proxies, [node][proxy index]; watched so automation moves the knobs.
    Steinberg::Vst::Parameter* nodeParams_[kNumNodes][kNumProxyParams] = {};
    std::atomic<bool> isActive_{true};
    bool isUpdating_ = false;
    NodeShapeShadows* shapeShadows_ = nullptr;
};

// ==============================================================================
// CrossoverDragBridge: Propagates SpectrumDisplay crossover drags to parameters
// ==============================================================================

class CrossoverDragBridge : public Steinberg::FObject, public SpectrumDisplayListener {
public:
    CrossoverDragBridge(Steinberg::Vst::EditControllerEx1* controller);

    void onCrossoverChanged(int dividerIndex, float frequencyHz) override;
    void onBandSelected(int bandIndex) override;

    OBJ_METHODS(CrossoverDragBridge, FObject)

private:
    Steinberg::Vst::EditControllerEx1* controller_ = nullptr;
};

} // namespace Disrumpo
