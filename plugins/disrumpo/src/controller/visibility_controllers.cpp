// ==============================================================================
// Visibility and Node Selection Implementation
// ==============================================================================

#include "controller/visibility_controllers.h"
#include "controller/views/spectrum_display.h"
#include "controller/views/sweep_indicator.h"
#include "dsp/sweep_morph_link.h"
#include "plugin_ids.h"
#include "state_codec.h"
#include "dsp/band_state.h"
#include "dsp/morph_node.h"
#include "dsp/shape_slot_descriptors.h"
#include "ui/editor_zoom.h"

#include <cmath>
#include <algorithm>

namespace Disrumpo {

// ==============================================================================
// Containers that a parameter shows and hides
// ==============================================================================

namespace {

constexpr std::int32_t kFirstBandContainerTag = 9000;  // Band1Container in editor.uidesc
constexpr std::int32_t kModPanelContainerTag = 9300;   // ModPanelContainer

} // namespace

VSTGUI::CViewContainer* findContainerHolding(VSTGUI::CViewContainer& root, std::int32_t tag) {
    for (VSTGUI::ViewIterator it(&root); *it; ++it) {
        if (const auto* control = dynamic_cast<VSTGUI::CControl*>(*it); control != nullptr && control->getTag() == tag)
            return &root;
        if (auto* child = (*it)->asViewContainer()) {
            if (auto* found = findContainerHolding(*child, tag)) return found;
        }
    }
    return nullptr;
}

void showContainer(const EditorWindows::Window& window, std::int32_t tag, bool visible) {
    auto* frame = window.frame();
    if (!frame) return;
    if (auto* container = findContainerHolding(*frame, tag)) container->setVisible(visible);
}

int bandCountFromNorm(double normalized) {
    return static_cast<int>(std::round(normalized * 3.0)) + 1;
}

void showBandCount(EditorWindows::Window& window, int bandCount) {
    for (int b = 0; b < kMaxBands; ++b)
        showContainer(window, kFirstBandContainerTag + b, b < bandCount);
    if (window->spectrum) window->spectrum->setNumBands(bandCount);
    if (window->keyboard) window->keyboard->setActiveBandCount(bandCount);
}

void showModPanel(EditorWindows::Window& window, bool shown) {
    showContainer(window, kModPanelContainerTag, shown);

    auto* editor = window.editor();
    auto* frame = window.frame();
    if (shown == window->modPanelShown || !editor || !frame) return;
    window->modPanelShown = shown;

    // In design coordinates: the frame's own size is the zoomed window.
    const auto currentWidth = Krate::Plugins::frameDesignRect(*frame).getWidth();
    const VSTGUI::CCoord extraHeight = shown ? ModPanelSize::kModPanelHeight : 0.0;
    editor->setEditorSizeConstrains(
        VSTGUI::CPoint(834, 500.0 + extraHeight),
        VSTGUI::CPoint(1400, 840.0 + extraHeight));

    // requestResize takes window pixels: the design size times the zoom.
    editor->requestResize(Krate::Plugins::frameWindowSize(
        *frame, VSTGUI::CPoint(currentWidth, ModPanelSize::kBaseHeight + extraHeight)));
}

// ==============================================================================
// Spectrum mode and sweep
// ==============================================================================

void showSpectrumMode(EditorWindows::Window& window, double normalized) {
    if (!window->spectrum) return;
    const int index = static_cast<int>(std::round(normalized * 2.0));
    switch (index) {
        case 1:  window->spectrum->setViewMode(SpectrumViewMode::kDry);  break;
        case 2:  window->spectrum->setViewMode(SpectrumViewMode::kBoth); break;
        default: window->spectrum->setViewMode(SpectrumViewMode::kWet);  break;
    }
}

void showSweep(EditorWindows::Window& window, Steinberg::Vst::EditController& controller) {
    SweepIndicator* const indicator = window->sweep;
    if (!indicator) return;

    const auto sweepParam = [&controller](SweepParamType type) {
        return static_cast<float>(controller.getParamNormalized(makeSweepParamId(type)));
    };
    const bool enabled = sweepParam(SweepParamType::kSweepEnable) >= 0.5f;
    const float centerHz = denormalizeSweepFrequency(
        static_cast<float>(controller.getParamNormalized(kSweepModulatedFrequencyOutputId)));
    const float widthOctaves = kSweepWidthOctRange.toPlain(sweepParam(SweepParamType::kSweepWidth));
    const float intensity = kSweepIntensityRange.toPlain(sweepParam(SweepParamType::kSweepIntensity));
    const bool smoothFalloff = sweepParam(SweepParamType::kSweepFalloff) >= 0.5f;

    indicator->setEnabled(enabled);
    indicator->setCenterFrequency(centerHz);
    indicator->setWidth(widthOctaves);
    indicator->setIntensity(intensity);
    indicator->setFalloffMode(smoothFalloff ? SweepFalloff::Smooth : SweepFalloff::Sharp);

    SpectrumDisplay* const display = window->spectrum;
    if (!display) return;
    display->setSweepEnabled(enabled);
    if (!enabled) return;

    const int numBands = display->getNumBands();
    std::array<float, 4> intensities{};
    for (int i = 0; i < numBands && i < 4; ++i) {
        const float lowFreq = (i == 0) ? 20.0f : display->getCrossoverFrequency(i - 1);
        const float highFreq = (i == numBands - 1) ? 20000.0f : display->getCrossoverFrequency(i);
        const float bandCenterHz = std::sqrt(lowFreq * highFreq);
        intensities[static_cast<size_t>(i)] = smoothFalloff
            ? calculateGaussianIntensity(bandCenterHz, centerHz, widthOctaves, intensity)
            : calculateLinearFalloff(bandCenterHz, centerHz, widthOctaves, intensity);
    }
    display->setSweepBandIntensities(intensities, numBands);
}

// ==============================================================================
// NodeSelectionController
// ==============================================================================

NodeSelectionController::NodeSelectionController(
    Steinberg::Vst::EditControllerEx1* controller,
    uint8_t band,
    NodeShapeShadows* shapeShadows)
: controller_(controller)
, band_(band)
, selectedNodeParam_(controller->getParameterObject(
      makeBandParamId(band, BandParamType::kBandSelectedNode)))
, shapeShadows_(shapeShadows)
{
    for (int i = 0; i < kNumDisplayedProxyParams; ++i) {
        proxyParams_[i] = controller_->getParameterObject(
            makeBandParamId(band, kProxyIndexToBandParam[i]));
    }

    if (selectedNodeParam_) {
        selectedNodeParam_->addRef();
        selectedNodeParam_->addDependent(this);
    }

    for (int n = 0; n < 4; ++n) {
        auto paramId = makeNodeParamId(band, static_cast<uint8_t>(n), NodeParamType::kNodeType);
        nodeTypeParams_[n] = controller_->getParameterObject(paramId);

        if (nodeTypeParams_[n]) {
            nodeTypeParams_[n]->addRef();
            nodeTypeParams_[n]->addDependent(this);
        }
    }

    displayedTypeParam_ = controller_->getParameterObject(
        makeBandParamId(band, BandParamType::kBandDisplayedType));
    if (displayedTypeParam_) {
        displayedTypeParam_->addRef();
        displayedTypeParam_->addDependent(this);
    }

    for (auto* proxyParam : proxyParams_) {
        if (proxyParam) {
            proxyParam->addRef();
            proxyParam->addDependent(this);
        }
    }

    // All four nodes are watched; update() ignores the ones that are not selected.
    for (int n = 0; n < kNumNodes; ++n) {
        for (int i = 0; i < kNumDisplayedProxyParams; ++i) {
            auto* nodeParam = controller_->getParameterObject(
                makeNodeParamId(band, static_cast<uint8_t>(n), kProxyIndexToNodeParam[i]));
            nodeParams_[n][i] = nodeParam;
            if (nodeParam) {
                nodeParam->addRef();
                nodeParam->addDependent(this);
            }
        }
    }

    if (selectedNodeParam_) {
        selectedNodeParam_->deferUpdate();
    }
}

NodeSelectionController::~NodeSelectionController() {
    deactivate();
    if (selectedNodeParam_) {
        selectedNodeParam_->release();
        selectedNodeParam_ = nullptr;
    }
    for (auto*& param : nodeTypeParams_) {
        if (param) {
            param->release();
            param = nullptr;
        }
    }
    if (displayedTypeParam_) {
        displayedTypeParam_->release();
        displayedTypeParam_ = nullptr;
    }
    for (auto*& param : proxyParams_) {
        if (param) {
            param->release();
            param = nullptr;
        }
    }
    for (auto& node : nodeParams_) {
        for (auto*& param : node) {
            if (param) {
                param->release();
                param = nullptr;
            }
        }
    }
}

void NodeSelectionController::deactivate() noexcept {
    if (isActive_.exchange(false, std::memory_order_acq_rel)) {
        if (selectedNodeParam_) {
            selectedNodeParam_->removeDependent(this);
        }
        for (auto* param : nodeTypeParams_) {
            if (param) {
                param->removeDependent(this);
            }
        }
        if (displayedTypeParam_) {
            displayedTypeParam_->removeDependent(this);
        }
        for (auto* param : proxyParams_) {
            if (param) {
                param->removeDependent(this);
            }
        }
        for (auto& node : nodeParams_) {
            for (auto* param : node) {
                if (param) {
                    param->removeDependent(this);
                }
            }
        }
    }
}

void PLUGIN_API NodeSelectionController::update(
    Steinberg::FUnknown* changedUnknown, Steinberg::int32 message) {
    if (!isActive_.load(std::memory_order_acquire)) {
        return;
    }
    if (message != IDependent::kChanged || !controller_) {
        return;
    }
    if (isUpdating_) {
        return;
    }

    isUpdating_ = true;

    auto* changedParam = Steinberg::FCast<Steinberg::Vst::Parameter>(changedUnknown);
    int changedNode = 0;
    int proxyIndex = 0;

    if (changedParam == displayedTypeParam_) {
        copyDisplayedTypeToSelectedNode();
    } else if (changedParam == selectedNodeParam_) {
        copySelectedNodeToDisplayedType();
        copySelectedNodeToProxies();
    } else if (isProxyParam(changedParam)) {
        copyProxyToSelectedNode(changedParam);
    } else if (findNodeParam(changedParam, changedNode, proxyIndex)) {
        if (changedNode == getSelectedNode()) {
            copySelectedNodeParamToProxy(proxyIndex);
        }
    } else {
        copySelectedNodeToDisplayedType();
        syncBiasProxy();
    }

    isUpdating_ = false;
}

int NodeSelectionController::getSelectedNode() const {
    if (!selectedNodeParam_) return 0;
    int sel = static_cast<int>(selectedNodeParam_->getNormalized() * 3.0 + 0.5);
    return std::clamp(sel, 0, 3);
}

bool NodeSelectionController::isProxyParam(Steinberg::Vst::Parameter* param) const {
    return std::ranges::any_of(proxyParams_, [param](const auto* p) { return p == param; });
}

bool NodeSelectionController::findNodeParam(Steinberg::Vst::Parameter* param, int& node, int& proxyIndex) const {
    if (!param) return false;
    for (int n = 0; n < kNumNodes; ++n) {
        for (int i = 0; i < kNumDisplayedProxyParams; ++i) {
            if (nodeParams_[n][i] == param) {
                node = n;
                proxyIndex = i;
                return true;
            }
        }
    }
    return false;
}

void NodeSelectionController::editParam(Steinberg::Vst::ParamID id, double normValue) {
    controller_->beginEdit(id);
    controller_->setParamNormalized(id, normValue);
    controller_->performEdit(id, normValue);
    controller_->endEdit(id);
}

void NodeSelectionController::copySelectedNodeToDisplayedType() {
    if (!selectedNodeParam_ || !displayedTypeParam_) return;

    int selectedNode = getSelectedNode();
    auto* nodeTypeParam = nodeTypeParams_[selectedNode];
    if (!nodeTypeParam) return;

    float nodeTypeNorm = static_cast<float>(nodeTypeParam->getNormalized());
    float currentDisplayedType = static_cast<float>(displayedTypeParam_->getNormalized());

    if (std::abs(currentDisplayedType - nodeTypeNorm) < 0.001f) return;

    editParam(makeBandParamId(band_, BandParamType::kBandDisplayedType), nodeTypeNorm);
}

void NodeSelectionController::copySelectedNodeToProxies() {
    int selectedNode = getSelectedNode();
    auto nodeIdx = static_cast<uint8_t>(selectedNode);

    for (int i = 0; i < kNumDisplayedProxyParams; ++i) {
        if (!proxyParams_[i]) continue;

        // The Bias knob shows the type's Bias slot where it has one (user ruling 2026-11-10)
        const int source = i == kBiasProxy && selectedBiasSlot() >= 0 ? kFirstShapeProxy + selectedBiasSlot() : i;
        auto* actualParam = controller_->getParameterObject(
            makeNodeParamId(band_, nodeIdx, kProxyIndexToNodeParam[source]));
        if (!actualParam) continue;

        float actualNorm = static_cast<float>(actualParam->getNormalized());
        float proxyNorm = static_cast<float>(proxyParams_[i]->getNormalized());

        if (std::abs(proxyNorm - actualNorm) < 0.0001f) continue;

        editParam(makeBandParamId(band_, kProxyIndexToBandParam[i]), actualNorm);
    }
}

void NodeSelectionController::copyProxyToSelectedNode(Steinberg::Vst::Parameter* changedProxy) {
    int selectedNode = getSelectedNode();
    auto nodeIdx = static_cast<uint8_t>(selectedNode);

    const int biasSlot = selectedBiasSlot();
    for (int i = 0; i < kNumDisplayedProxyParams; ++i) {
        if (proxyParams_[i] != changedProxy) continue;

        if (biasSlot >= 0 && (i == kBiasProxy || i == kFirstShapeProxy + biasSlot)) {
            // The header Bias knob and the type's Bias slot are one control (user ruling
            // 2026-11-10): either edits the slot, the other knob follows, and kNodeBias mirrors it
            editBiasSlot(changedProxy->getNormalized(), i == kBiasProxy ? kFirstShapeProxy + biasSlot : kBiasProxy);
            return;
        }

        float proxyNorm = static_cast<float>(changedProxy->getNormalized());
        auto actualId = makeNodeParamId(band_, nodeIdx, kProxyIndexToNodeParam[i]);

        auto* actualParam = controller_->getParameterObject(actualId);
        if (actualParam) {
            float actualNorm = static_cast<float>(actualParam->getNormalized());
            if (std::abs(actualNorm - proxyNorm) < 0.0001f) return;
        }

        editParam(actualId, proxyNorm);
        return;
    }
}

void NodeSelectionController::copySelectedNodeParamToProxy(int proxyIndex) {
    // The real param already changed (host automation, preset); only the
    // controller-side proxy follows, so the knob moves without a host edit.
    const int biasSlot = selectedBiasSlot();
    if (biasSlot >= 0 && (proxyIndex == kBiasProxy || proxyIndex == kFirstShapeProxy + biasSlot)) {
        // kNodeBias does not move a type with a Bias slot; the slot moves both knobs
        if (proxyIndex == kFirstShapeProxy + biasSlot) {
            auto* slotParam = nodeParams_[getSelectedNode()][proxyIndex];
            if (slotParam && proxyParams_[proxyIndex]) {
                controller_->setParamNormalized(makeBandParamId(band_, kProxyIndexToBandParam[proxyIndex]),
                                                slotParam->getNormalized());
            }
        }
        syncBiasProxy();
        return;
    }
    auto* nodeParam = nodeParams_[getSelectedNode()][proxyIndex];
    if (!nodeParam || !proxyParams_[proxyIndex]) return;
    controller_->setParamNormalized(makeBandParamId(band_, kProxyIndexToBandParam[proxyIndex]),
                                    nodeParam->getNormalized());
}

int NodeSelectionController::selectedBiasSlot() const {
    const auto* typeParam = nodeTypeParams_[getSelectedNode()];
    if (!typeParam) return -1;
    const int typeIdx = std::clamp(static_cast<int>(typeParam->getNormalized() * 25.0 + 0.5), 0, 25);
    return biasShapeSlot(static_cast<DistortionType>(typeIdx));
}

void NodeSelectionController::syncBiasProxy() {
    auto* proxy = proxyParams_[kBiasProxy];
    if (!proxy) return;
    const int biasSlot = selectedBiasSlot();
    const int source = biasSlot >= 0 ? kFirstShapeProxy + biasSlot : kBiasProxy;
    auto* nodeParam = nodeParams_[getSelectedNode()][source];
    if (!nodeParam || std::abs(proxy->getNormalized() - nodeParam->getNormalized()) < 1e-9) return;
    controller_->setParamNormalized(makeBandParamId(band_, kProxyIndexToBandParam[kBiasProxy]),
                                    nodeParam->getNormalized());
}

void NodeSelectionController::editBiasSlot(double value, int otherProxy) {
    const auto nodeIdx = static_cast<uint8_t>(getSelectedNode());
    const int biasSlot = selectedBiasSlot();
    const auto slotId = makeNodeParamId(band_, nodeIdx, kProxyIndexToNodeParam[kFirstShapeProxy + biasSlot]);
    const auto biasId = makeNodeParamId(band_, nodeIdx, NodeParamType::kNodeBias);
    if (std::abs(controller_->getParamNormalized(slotId) - value) >= 1e-9) editParam(slotId, value);
    if (std::abs(controller_->getParamNormalized(biasId) - value) >= 1e-9) editParam(biasId, value);
    if (proxyParams_[otherProxy] && std::abs(proxyParams_[otherProxy]->getNormalized() - value) >= 1e-9) {
        controller_->setParamNormalized(makeBandParamId(band_, kProxyIndexToBandParam[otherProxy]), value);
    }
}

void NodeSelectionController::copyDisplayedTypeToSelectedNode() {
    if (!selectedNodeParam_ || !displayedTypeParam_) return;

    int selectedNode = getSelectedNode();

    float displayedTypeNorm = static_cast<float>(displayedTypeParam_->getNormalized());
    auto* nodeTypeParam = nodeTypeParams_[selectedNode];
    if (!nodeTypeParam) return;

    float currentNodeType = static_cast<float>(nodeTypeParam->getNormalized());
    if (std::abs(currentNodeType - displayedTypeNorm) < 0.001f) return;

    int oldTypeIdx = static_cast<int>(currentNodeType * 25.0 + 0.5);
    int newTypeIdx = static_cast<int>(displayedTypeNorm * 25.0 + 0.5);
    oldTypeIdx = std::clamp(oldTypeIdx, 0, 25);
    newTypeIdx = std::clamp(newTypeIdx, 0, 25);

    const auto nodeIdx = static_cast<uint8_t>(selectedNode);

    if (shapeShadows_) {
        float currentSlots[MorphNode::kShapeSlotCount];
        for (int s = 0; s < MorphNode::kShapeSlotCount; ++s) {
            if (proxyParams_[4 + s])
                currentSlots[s] = static_cast<float>(proxyParams_[4 + s]->getNormalized());
            else
                currentSlots[s] = 0.5f;
        }
        (*shapeShadows_)[nodeIdx].save(oldTypeIdx, currentSlots);
    }

    auto nodeTypeId = makeNodeParamId(band_, nodeIdx, NodeParamType::kNodeType);
    editParam(nodeTypeId, displayedTypeNorm);

    if (shapeShadows_) {
        float newSlots[MorphNode::kShapeSlotCount];
        (*shapeShadows_)[nodeIdx].load(newTypeIdx, newSlots);
        for (int s = 0; s < MorphNode::kShapeSlotCount; ++s) {
            if (proxyParams_[4 + s]) {
                editParam(makeBandParamId(band_, kProxyIndexToBandParam[4 + s]),
                          newSlots[s]);
            }
            // The proxy edit re-enters update() behind isUpdating_, so the
            // node's real slot is written here rather than by the mirror.
            editParam(makeNodeParamId(band_, nodeIdx, kProxyIndexToNodeParam[4 + s]), newSlots[s]);
        }
    }
    syncBiasProxy();
}

// ==============================================================================
// CrossoverDragBridge
// ==============================================================================

CrossoverDragBridge::CrossoverDragBridge(Steinberg::Vst::EditControllerEx1* controller)
: controller_(controller) {}

void CrossoverDragBridge::onCrossoverChanged(int dividerIndex, float frequencyHz) {
    if (!controller_ || dividerIndex < 0 || dividerIndex >= kMaxBands - 1)
        return;

    auto paramId = makeCrossoverParamId(static_cast<uint8_t>(dividerIndex));

    const auto normalized = static_cast<double>(crossoverHzToNorm(frequencyHz));

    controller_->beginEdit(paramId);
    controller_->setParamNormalized(paramId, normalized);
    controller_->performEdit(paramId, normalized);
    controller_->endEdit(paramId);
}

void CrossoverDragBridge::onBandSelected(int /*bandIndex*/) {
    // No-op: band selection is handled elsewhere
}

} // namespace Disrumpo
