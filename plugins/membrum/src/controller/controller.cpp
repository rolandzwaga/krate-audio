// ==============================================================================
// Membrum Controller -- Phase 4 per-pad parameter registration + proxy logic
// ==============================================================================

#include "controller.h"
#include "plugin_ids.h"
#include "dsp/pad_config.h"
#include "dsp/exciter_type.h"
#include "dsp/body_model_type.h"
#include "state/default_kit_snapshot.h"
#include "state/state_codec.h"
#include "controller_state_codec.h"
#include "proxy_mappings.h"
#include "pad_param_specs.h"
#include "ui/pad_grid_view.h"
#include "ui/kit_meters_view.h"
#include "ui/polyphony_slider.h"
#include "ui/pitch_envelope_display.h"  // shared PitchEnvelopeDisplay (Krate::Plugins)
#include "ui/xy_morph_pad.h"             // shared XYMorphPad (Krate::Plugins)
#include "ui/adsr_display.h"             // shared ADSRDisplay   (Krate::Plugins)
#include "ui/adsr_expanded_overlay.h"    // Krate::Plugins::ADSRExpandedOverlayView
#include "ui/membrum_buttons.h"          // Membrum::UI::IconExpandActionButton + shared OutlineActionButton
#include "preset/membrum_preset_config.h"

#include "preset/preset_manager.h"
#include "preset/preset_info.h"
#include "preset/preset_state_transport.h"
#include "ui/preset_browser_view.h"
#include "ui/save_preset_dialog_view.h"
#include "ui/update_banner_view.h"
#include "ui/editor_zoom.h"
#include "ui/krate_vst3_editor.h"
#include "ui/zoom_control_view.h"
#include "update/update_checker.h"
#include "update/membrum_update_config.h"
#include "version.h"

#include "public.sdk/source/vst/vstparameters.h"
#include "public.sdk/source/common/memorystream.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ustring.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "base/source/fstring.h"

#include "vstgui/plugin-bindings/vst3editor.h"
#include "vstgui/uidescription/uiattributes.h"

#include "ui/ui_mode.h"
#include "../ui/preset_inline_browser_view.h"
#include "vstgui/lib/controls/ctextlabel.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/cframe.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <span>
#include <utility>
#include <vector>

namespace Membrum {
using namespace Steinberg;
using namespace Steinberg::Vst;

// ==============================================================================
// Controller: init, proxy/pad sync, view creation + local helper data, editor lifecycle, messaging
// ==============================================================================

using namespace Steinberg;
using namespace Steinberg::Vst;

// ==============================================================================
// Constructor / Destructor (defined in .cpp so unique_ptr<PresetManager>
// destruction sees the complete type).
// ==============================================================================
Controller::Controller() = default;
Controller::~Controller() = default;

// ==============================================================================
// Global proxy parameter mapping table: kProxyMappings (proxy_mappings.h)
// maps each global parameter ID to its corresponding PadParamOffset.
// ==============================================================================
namespace {

/// Row of `tag` in kProxyMappings, or -1 when it is not a proxy.
int proxyRowIndex(ParamID tag) noexcept
{
    return proxyMappingRow(tag);
}

const ProxyMapping* findProxyMapping(ParamID tag) noexcept
{
    const int row = proxyRowIndex(tag);
    return row >= 0 ? &kProxyMappings[static_cast<std::size_t>(row)] : nullptr;
}

/// The proxy row bound to a pad-parameter offset, or nullptr when the offset
/// has no selected-pad proxy.
const ProxyMapping* findProxyMappingForPadOffset(int padOffset) noexcept
{
    for (const auto& mapping : kProxyMappings)
    {
        if (mapping.padOffset == padOffset)
            return &mapping;
    }
    return nullptr;
}

/// MB-101 / MB-157: the pad-parameter offsets the pad grid draws from: the
/// category glyph (exciter, body, pitch-envelope time), the CG / BUS
/// indicators and the enable glyph.
constexpr bool padOffsetShownOnGrid(int padOffset) noexcept
{
    return padOffset == kPadExciterType || padOffset == kPadBodyModel
        || padOffset == kPadTSPitchEnvTime || padOffset == kPadChokeGroup
        || padOffset == kPadOutputBus || padOffset == kPadEnabled;
}

// MB-072 / MB-163: the selected-pad proxies and Selected Pad are UI-only
// binding targets, registered hidden and without kCanAutomate. A gesture on a
// proxy reaches the host on the selected pad's per-pad ID (see beginEdit /
// performEdit / endEdit), so automation is recorded on, and plays back to, the
// pad that was edited. Not kIsReadOnly: the grid's Selected Pad performEdit
// must still reach the processor (it saves selectedPadIndex in the kit blob).
constexpr int32 kProxyParamFlags = ParameterInfo::kIsHidden;

// Helper: convert narrow string to TChar buffer
void narrowToTChar(const char* src, TChar* dst, int maxLen)
{
    int i = 0;
    for (; i < maxLen - 1 && src[i] != '\0'; ++i)
        dst[i] = static_cast<TChar>(src[i]);
    dst[i] = 0;
}

// Fix plan T6.3 (MB-079 / MB-111): every per-pad parameter and every
// selected-pad proxy is registered from one spec row (pad_param_specs.h,
// proxy_mappings.h); the default is padParamDefaultNorm, the PadConfig{}
// encoding, so a proxy's reset value is its per-pad twin's registration
// default.

/// A StringListParameter with the given entries and normalised default.
StringListParameter* makeListParameter(const TChar* title, ParamID id, const TChar* unit,
                                       std::span<const char* const> names, double defaultNorm,
                                       int32 flags)
{
    auto* list = new StringListParameter(title, id, unit, flags | ParameterInfo::kIsList);
    for (const char* name : names)
    {
        String128 entry{};
        narrowToTChar(name, entry, 128);
        list->appendString(entry);
    }
    list->getInfo().defaultNormalizedValue = defaultNorm;
    list->setNormalized(defaultNorm);
    return list;
}

/// A RangeParameter over [0, 1] (continuous) or [0, steps] (stepped).
RangeParameter* makeRangeParameter(const TChar* title, ParamID id, const TChar* unit,
                                   int steps, double defaultNorm, int32 flags)
{
    const double maxPlain = steps > 0 ? static_cast<double>(steps) : 1.0;
    return new RangeParameter(title, id, unit, 0.0, maxPlain, defaultNorm * maxPlain, steps,
                              flags);
}

/// The selected-pad proxy of kProxyMappings[row]: hidden, not automatable
/// (kProxyParamFlags); default and step count from its per-pad row.
Parameter* makeProxyParameter(std::size_t row)
{
    const ProxyMapping& m = kProxyMappings[row];
    const PadParamSpec& spec = *padParamSpecForOffset(m.padOffset);
    TChar title[64];
    narrowToTChar(m.title != nullptr ? m.title : spec.name, title, 64);
    TChar unitBuf[16] = {0};
    const TChar* unit = nullptr;
    if (m.unit != nullptr)
    {
        narrowToTChar(m.unit, unitBuf, 16);
        unit = unitBuf;
    }
    const double defaultNorm = padParamDefaultNorm(m.padOffset);
    if (!m.list.empty())
        return makeListParameter(title, m.globalId, unit, m.list, defaultNorm, kProxyParamFlags);
    return makeRangeParameter(title, m.globalId, unit, padParamStepCount(spec), defaultNorm,
                              kProxyParamFlags);
}

/// The per-pad parameter of `spec` on `pad`: automatable, titled "Pad NN <name>".
Parameter* makePadParameter(int pad, const PadParamSpec& spec)
{
    const auto paramId = static_cast<ParamID>(padParamId(pad, spec.offset));
    char nameBuf[64];
    std::snprintf(nameBuf, sizeof(nameBuf), "Pad %02d %s", pad + 1, spec.name);
    TChar title[64];
    narrowToTChar(nameBuf, title, 64);
    const double defaultNorm = padParamDefaultNorm(spec.offset);
    if (!spec.list.empty())
        return makeListParameter(title, paramId, nullptr, spec.list, defaultNorm,
                                 ParameterInfo::kCanAutomate);
    return makeRangeParameter(title, paramId, nullptr, padParamStepCount(spec), defaultNorm,
                              ParameterInfo::kCanAutomate);
}

// PadSnapshot <-> Controller-param bridging and KitSnapshot encode/decode
// live in `controller_state_codec.{h,cpp}` (Membrum::ControllerState namespace)
// so all three kit-level codec entry points share a single source of truth
// and adding a new per-pad / kit-level field is a one-place edit.

} // namespace

int Controller::selectedPadProxyOffset(ParamID tag) noexcept
{
    const auto* mapping = findProxyMapping(tag);
    return mapping != nullptr ? mapping->padOffset : -1;
}

tresult PLUGIN_API Controller::initialize(FUnknown* context)
{
    auto result = EditControllerEx1::initialize(context);
    if (result != kResultOk)
        return result;

    // ---- Selected-pad proxies (proxy_mappings.h), in the table's order ----
    // Every selected-pad proxy is registered with kProxyParamFlags: a UI-only
    // binding target, hidden and not automatable (MB-072 / MB-163). The rows
    // before Choke Group come first; Choke Group follows Voice Stealing and
    // the rows from Output Bus on follow UI Mode.
    const auto chokeRow = static_cast<std::size_t>(proxyMappingRow(kChokeGroupId));
    const auto busRow = static_cast<std::size_t>(proxyMappingRow(kOutputBusId));
    for (std::size_t row = 0; row < chokeRow; ++row)
        parameters.addParameter(makeProxyParameter(row));

    // ---- Phase 3 parameters (polyphony / stealing / choke) ----
    parameters.addParameter(
        new RangeParameter(STR16("Max Polyphony"), kMaxPolyphonyId, STR16("voices"),
                           4.0, 16.0, 8.0, /*stepCount=*/12,
                           ParameterInfo::kCanAutomate));
    {
        auto* stealList = new StringListParameter(
            STR16("Voice Stealing"), kVoiceStealingId, nullptr,
            ParameterInfo::kCanAutomate | ParameterInfo::kIsList);
        stealList->appendString(STR16("Oldest"));
        stealList->appendString(STR16("Quietest"));
        stealList->appendString(STR16("Priority"));
        parameters.addParameter(stealList);
    }
    // Audit finding 17: Choke Group is a StringListParameter so the bound
    // COptionMenu (ChokeGroupSel, tag 252) shows "None"/"CG1".."CG8"; its 9
    // entries give the per-pad twin's stepCount 8.
    parameters.addParameter(makeProxyParameter(chokeRow));

    // ---- Phase 4: kSelectedPadId ----
    // Editor state, not sound: hidden and not automatable (MB-072), like the
    // proxies it steers; its performEdit still reaches the processor.
    parameters.addParameter(
        new RangeParameter(STR16("Selected Pad"), kSelectedPadId, nullptr,
                           0.0, 31.0, 0.0, /*stepCount=*/31,
                           kProxyParamFlags));

    // ---- Phase 5: Cross-Pad Coupling parameters ----
    // Coupling sends: register with [0, 100] + "%" so the ArcKnob popup and
    // any CParamDisplay show "37 %" instead of raw "0.37". The wire format
    // is still normalized [0..1] (VST3 contract), so processor code that
    // reads fValue stays correct.
    {
        auto* p = new RangeParameter(STR16("Global Coupling"), kGlobalCouplingId, STR16("%"),
                                     0.0, 100.0, 0.0, 0, ParameterInfo::kCanAutomate);
        p->setPrecision(0);
        parameters.addParameter(p);
    }
    {
        auto* p = new RangeParameter(STR16("Snare Buzz"), kSnareBuzzId, STR16("%"),
                                     0.0, 100.0, 0.0, 0, ParameterInfo::kCanAutomate);
        p->setPrecision(0);
        parameters.addParameter(p);
    }
    {
        auto* p = new RangeParameter(STR16("Tom Resonance"), kTomResonanceId, STR16("%"),
                                     0.0, 100.0, 0.0, 0, ParameterInfo::kCanAutomate);
        p->setPrecision(0);
        parameters.addParameter(p);
    }
    // Coupling delay: register with the real ms range [0.5, 2.0] so the
    // popup shows "1.00 ms". Processor still receives normalized [0..1] and
    // denormalizes via 0.5 + norm * 1.5.
    {
        auto* p = new RangeParameter(STR16("Coupling Delay"), kCouplingDelayId, STR16("ms"),
                                     0.5, 2.0, 1.0, 0, ParameterInfo::kCanAutomate);
        p->setPrecision(2);
        parameters.addParameter(p);
    }

    // ---- Phase 9: global master output gain ----
    // Range [-24, +12] dB, default -6 dB. Templates run hot at 0 dB master, so
    // -6 dB gives kits a sensible headroom margin out-of-the-box.
    {
        auto* p = new RangeParameter(STR16("Master Gain"), kMasterGainId, STR16("dB"),
                                     -24.0, 12.0, -6.0, 0, ParameterInfo::kCanAutomate);
        p->setPrecision(1);
        parameters.addParameter(p);
    }

    // ---- Phase 6 (US1 / T026): session-scoped UI Mode parameter ----
    // Registered as an automatable StringListParameter. Carried in kit
    // presets via the state codec's hasSession flag (so a kit author can
    // specify whether the kit opens in Acoustic or Extended mode).
    {
        auto* uiModeList = new StringListParameter(
            STR16("UI Mode"), kUiModeId, nullptr,
            ParameterInfo::kCanAutomate | ParameterInfo::kIsList);
        uiModeList->appendString(STR16("Simple"));
        uiModeList->appendString(STR16("Advanced"));
        parameters.addParameter(uiModeList);
    }

    // ---- Output Bus (FR-065) and the later selected-pad proxies ----
    // Audit finding 19: the Output Bus proxy is a 16-entry StringListParameter
    // (Main, Aux 1..Aux 15) while kPadOutputBus is a stepped RangeParameter
    // (stepCount 15); the normalised mapping is bit-identical. Do not "unify"
    // the types (proxy_mappings.h).
    for (std::size_t row = busRow; row < std::size(kProxyMappings); ++row)
        parameters.addParameter(makeProxyParameter(row));

    // ---- Per-pad parameters (pad_param_specs.h): 32 pads x 70 offsets ----
    for (int pad = 0; pad < kNumPads; ++pad)
    {
        for (const auto& spec : kPadParamSpecs)
            parameters.addParameter(makePadParameter(pad, spec));
    }

    // T2.7 (MB-090): a fresh controller shows the kit a fresh processor plays
    // (Processor::initialize installs the default kit), through the same
    // apply setComponentState uses. Each per-pad parameter's default becomes
    // its default-kit value too, so reset-to-default lands on the kit. The
    // global proxies keep their registered defaults.
    {
        const auto kit = Membrum::State::makeDefaultKitSnapshot();
        Membrum::ControllerState::ParamSetter setKitValue =
            [this](ParamID id, double v) {
                EditControllerEx1::setParamNormalized(id, v);
                if (padIndexFromParamId(static_cast<int>(id)) >= 0)
                {
                    if (auto* param = getParameterObject(id))
                        param->getInfo().defaultNormalizedValue = v;
                }
            };
        Membrum::ControllerState::applySnapshot(kit, setKitValue,
                                                {.applySelectedPad = true});
        selectedPadIndex_ = kit.selectedPadIndex;
        syncGlobalProxyFromPad(selectedPadIndex_);
    }

    // ==========================================================================
    // Phase 6 (T052..T056): create kit + per-pad PresetManager instances.
    // Two managers, two roots, two browsers.
    // ==========================================================================
    createKitPresetManager({}, {});
    createPadPresetManager({}, {});

    // Update checker
    updateChecker_ = std::make_unique<Krate::Plugins::UpdateChecker>(makeMembrumUpdateConfig());

    return kResultOk;
}

// One state writer (state-path-audit T3): a kit or pad preset save asks the
// processor to write it (kKitPresetKind with the session UI mode, kPadPresetKind
// with the selected pad); the controller writes no blob and only stores the
// reply. A load goes through the shared single path (the load providers).
void Controller::createKitPresetManager(std::filesystem::path userDirOverride,
                                        std::filesystem::path factoryDirOverride)
{
    kitPresetManager_ = std::make_unique<Krate::Plugins::PresetManager>(
        kitPresetConfig(), std::move(userDirOverride), std::move(factoryDirOverride));
    kitPresetManager_->setStateRequester([this](std::uint32_t requestId) {
        const bool advanced =
            UI::uiModeFromNormalized(static_cast<float>(getParamNormalized(kUiModeId))) == UI::UiMode::Advanced;
        return Krate::Plugins::requestProcessorState(
            *this, requestId, Krate::Plugins::PresetSaveKind{.kind = kKitPresetKind, .arg = advanced ? 1 : 0});
    });
    kitPresetManager_->setLoadProvider(
        [this](Steinberg::IBStream* stream,
               const Krate::Plugins::PresetInfo& info) -> bool {
            return kitPresetLoadProvider(stream, info);
        });
}

void Controller::createPadPresetManager(std::filesystem::path userDirOverride,
                                        std::filesystem::path factoryDirOverride)
{
    padPresetManager_ = std::make_unique<Krate::Plugins::PresetManager>(
        padPresetConfig(), std::move(userDirOverride), std::move(factoryDirOverride));
    padPresetManager_->setStateRequester([this](std::uint32_t requestId) {
        return Krate::Plugins::requestProcessorState(
            *this, requestId, Krate::Plugins::PresetSaveKind{.kind = kPadPresetKind, .arg = selectedPadIndex_});
    });
    padPresetManager_->setLoadProvider(
        [this](Steinberg::IBStream* stream,
               const Krate::Plugins::PresetInfo& info) -> bool {
            // FR-042 / FR-061: per-pad load applies sound params only; the
            // pad keeps its routing, coupling, macros, enable state and pan.
            // The processor's apply resyncs the pad's macro cache (R-203).
            return padPresetLoadProvider(stream, info);
        });
}

// ==============================================================================
// setParamNormalized override -- Phase 4 proxy logic
// ==============================================================================

tresult PLUGIN_API Controller::setParamNormalized(ParamID tag, ParamValue value)
{
    // First, let the base class update the parameter value.
    auto result = EditControllerEx1::setParamNormalized(tag, value);

    // Power toggle for the Material Morph section: whenever kMorphEnabledId
    // changes (user toggle, automation, preset load, or pad-switch sync via
    // syncGlobalProxyFromPad -> EditControllerEx1::setParamNormalized), cascade
    // the new state across the cached section views.
    if (tag == static_cast<ParamID>(kMorphEnabledId))
        requestViewRefresh(kRefreshMorphControls);

    // MB-085: the context-only controls (exciter-secondary knobs, Air, Tens,
    // the shell knobs, the noise-layer knobs and Wire) follow the exciter,
    // the body, 2nd, Shell and the noise mix. Re-dim them when any of those
    // proxies moves (user, automation, preset load, the MB-099 mirror).
    if (tag == static_cast<ParamID>(kExciterTypeId)
        || tag == static_cast<ParamID>(kBodyModelId)
        || tag == static_cast<ParamID>(kSecondaryEnabledId)
        || tag == static_cast<ParamID>(kCouplingStrengthId)
        || tag == static_cast<ParamID>(kNoiseLayerMixId))
    {
        requestViewRefresh(kRefreshContextControls);
    }

    // Tone Shaper filter-envelope display: repaint the curve whenever any of
    // the four A/D/S/R parameters moves, regardless of source (knob edit,
    // automation, preset load, or the direct-setter pad-switch sync path).
    if (tag == static_cast<ParamID>(kToneShaperFilterEnvAttackId)
        || tag == static_cast<ParamID>(kToneShaperFilterEnvDecayId)
        || tag == static_cast<ParamID>(kToneShaperFilterEnvSustainId)
        || tag == static_cast<ParamID>(kToneShaperFilterEnvReleaseId))
    {
        requestViewRefresh(kRefreshFilterEnvDisplay);
    }

    // Tone Shaper pitch-envelope display: same treatment for the original four
    // start/end/time/curve params plus the Phase 10 knee/mid/curve2 fields.
    // The display holds its values independently of CControl's single-tag
    // value_, so we push the new value through by hand on every source of
    // change (knob/drag edit, automation, preset load, pad-switch sync).
    if (tag == static_cast<ParamID>(kToneShaperPitchEnvStartId)
        || tag == static_cast<ParamID>(kToneShaperPitchEnvEndId)
        || tag == static_cast<ParamID>(kToneShaperPitchEnvTimeId)
        || tag == static_cast<ParamID>(kToneShaperPitchEnvCurveId)
        || tag == static_cast<ParamID>(kPitchEnvKneeEnabledId)
        || tag == static_cast<ParamID>(kPitchEnvMidPitchId)
        || tag == static_cast<ParamID>(kPitchEnvMidFractionId)
        || tag == static_cast<ParamID>(kPitchEnvCurve2Id))
    {
        requestViewRefresh(kRefreshPitchEnvDisplay);
    }
    // MB-083: Size stops setting the pitch while the envelope's Time is > 0.
    if (tag == static_cast<ParamID>(kToneShaperPitchEnvTimeId))
        requestViewRefresh(kRefreshSizePitch);

    // MB-098: the Material Morph XY pad draws its own cursor from X / Y it
    // holds itself; move it on every source of change (automation, a per-pad
    // write for the selected pad through the MB-099 mirror below, the pad's
    // own Y edit). Pad selection and state loads reach it through
    // syncGlobalProxyFromPad.
    if (tag == static_cast<ParamID>(kMorphStartId)
        || tag == static_cast<ParamID>(kMorphEndId))
    {
        requestViewRefresh(kRefreshMorphPad);
    }

    // If we're in the middle of a pad switch, don't recurse.
    if (suppressProxyForward_)
        return result;

    // Handle kSelectedPadId change: sync global proxies to new pad's values
    if (tag == kSelectedPadId)
    {
        // Convert normalized [0,1] to pad index [0,31]
        selectedPadIndex_ = stepFromNormalized(value, 31);
        // Audit finding 6: the grid highlight is otherwise only moved by a
        // mouse-down, so host automation / a remote selection change would
        // leave it stale. The sync requests kRefreshPadGrid, which moves the
        // highlight on the UI thread (MB-157).
        syncGlobalProxyFromPad(selectedPadIndex_);
        // MB-103: the pad browser shows the newly selected pad's preset.
        requestViewRefresh(kRefreshPresetBrowserNames);
        return result;
    }

    // Handle global proxy param change: forward to selected pad's per-pad param.
    // The proxies are UI-only binding targets (MB-072 / MB-163): this mirror
    // keeps the controller's per-pad value in step with the control, and the
    // gesture itself reaches the host and the processor on the per-pad ID
    // (beginEdit / performEdit / endEdit below). The processor ignores proxy IDs.
    for (const auto& mapping : kProxyMappings)
    {
        if (mapping.globalId == tag)
        {
            const auto padId = static_cast<ParamID>(
                padParamId(selectedPadIndex_, mapping.padOffset));
            // Update the per-pad param to match the global proxy
            suppressProxyForward_ = true;
            EditControllerEx1::setParamNormalized(padId, value);
            suppressProxyForward_ = false;

            // Spec 141 FR-011 (MB-101 / MB-157): the pad grid draws the
            // category glyph, the CG / BUS indicators and the enable glyph
            // from these fields; refresh it on the UI thread.
            if (padOffsetShownOnGrid(mapping.padOffset))
                requestViewRefresh(kRefreshPadGrid);
            // FR-066: when the Output Bus proxy changes, refresh the warning
            // tooltip on the Output Bus selector in case the new selection
            // targets an inactive aux bus.
            if (mapping.globalId == kOutputBusId)
                updateOutputBusTooltip();
            return result;
        }
    }

    // MB-099: a per-pad write for the selected pad (host automation, a generic
    // editor, host undo) refreshes the proxy the editor's control and displays
    // are bound to. Through the derived setter, so the refresh hooks above run
    // for the proxy tag; suppressProxyForward_ stops it forwarding back.
    const int padOffset = padOffsetFromParamId(static_cast<int>(tag));
    if (padOffset >= 0
        && padIndexFromParamId(static_cast<int>(tag)) == selectedPadIndex_)
    {
        if (const auto* mapping = findProxyMappingForPadOffset(padOffset))
        {
            suppressProxyForward_ = true;
            setParamNormalized(mapping->globalId, value);
            suppressProxyForward_ = false;
            if (mapping->globalId == kOutputBusId)
                updateOutputBusTooltip();
        }
    }

    // Direct per-pad edit of a field the grid draws (automation targeting a
    // pad's per-pad parameter, the grid's enable glyph): the category glyph,
    // the CG / BUS indicators (spec 141 FR-011) and the Phase 8F enable state
    // follow every source of change. Applied on the UI thread (MB-157).
    if (padOffsetShownOnGrid(padOffset))
        requestViewRefresh(kRefreshPadGrid);

    return result;
}

// ==============================================================================
// Edit gestures -- MB-072 / MB-163: a proxy gesture edits the per-pad ID
// ==============================================================================
// VST3Editor (and the custom views) bracket a control edit on its proxy tag
// with beginEdit / performEdit / endEdit. The host must record it on the pad
// that was edited, so a proxy tag is replaced by the per-pad ID of the pad
// selected at beginEdit; that pad stays the target until endEdit. A
// performEdit without a beginEdit targets the selected pad.

tresult Controller::beginEdit(ParamID tag)
{
    static_assert(std::size(kProxyMappings) == kSelectedPadProxyCount,
                  "kSelectedPadProxyCount must match the proxy table");
    const int row = proxyRowIndex(tag);
    if (row < 0)
        return EditControllerEx1::beginEdit(tag);
    const auto r = static_cast<std::size_t>(row);
    proxyGesturePad_[r] = selectedPadIndex_;
    return EditControllerEx1::beginEdit(static_cast<ParamID>(
        padParamId(selectedPadIndex_, kProxyMappings[r].padOffset)));
}

tresult Controller::performEdit(ParamID tag, ParamValue valueNormalized)
{
    const int row = proxyRowIndex(tag);
    if (row < 0)
        return EditControllerEx1::performEdit(tag, valueNormalized);
    const auto r = static_cast<std::size_t>(row);
    const int pad = proxyGesturePad_[r] >= 0 ? proxyGesturePad_[r] : selectedPadIndex_;
    return EditControllerEx1::performEdit(
        static_cast<ParamID>(padParamId(pad, kProxyMappings[r].padOffset)),
        valueNormalized);
}

tresult Controller::endEdit(ParamID tag)
{
    const int row = proxyRowIndex(tag);
    if (row < 0)
        return EditControllerEx1::endEdit(tag);
    const auto r = static_cast<std::size_t>(row);
    const int pad = proxyGesturePad_[r] >= 0 ? proxyGesturePad_[r] : selectedPadIndex_;
    proxyGesturePad_[r] = -1;
    return EditControllerEx1::endEdit(
        static_cast<ParamID>(padParamId(pad, kProxyMappings[r].padOffset)));
}

// ==============================================================================
// activateBus -- FR-043: track bus activation for Output Bus param validity
// ==============================================================================
//
// T2.31 (MB-100), FR-043 decision: the production source of bus activation is
// MetersBlock::busActiveMask, applied by applyBusActivationMask() below. It
// updates busActive_ and the Output Bus tooltip (FR-066) only; it does NOT run
// the reset-to-Main loop of notifyBusActivation(). FR-043's audible purpose is
// already met by the processor: every voice is always written to the main bus
// and an inactive aux bus is skipped (VoicePool::processBlock, the
// busActive[bus] check). The loop writes EditControllerEx1::setParamNormalized
// without performEdit, so it would split the controller's value from the
// processor's, and it would permanently rewrite a user's saved routing
// whenever a host toggles a bus. notifyBusActivation() keeps that loop for the
// tests that call it; wiring it into production needs a user ruling.

void Controller::applyBusActivationMask(std::uint16_t mask) noexcept
{
    for (std::size_t b = 0; b < busActive_.size(); ++b)
        busActive_[b] = ((mask >> b) & 1u) != 0;
    busActive_[0] = true;  // FR-043: bus 0 is always active
    appliedBusActiveMask_ = mask;
    updateOutputBusTooltip();
}

void Controller::notifyBusActivation(int32 busIndex, bool active)
{
    if (busIndex < 0 || std::cmp_greater_equal(busIndex, busActive_.size()))
        return;
    busActive_[static_cast<std::size_t>(busIndex)] = active;
    // FR-043: bus 0 is always active
    busActive_[0] = true;

    // FR-043: When a bus is deactivated, reset any pads currently assigned to
    // that bus back to bus 0 (main). This ensures the Output Bus parameter
    // only holds values corresponding to active buses.
    if (!active && busIndex > 0)
    {
        const double deactivatedNorm =
            static_cast<double>(busIndex) / static_cast<double>(kMaxOutputBuses - 1);
        for (int pad = 0; pad < kNumPads; ++pad)
        {
            const auto outputBusParamId =
                static_cast<ParamID>(padParamId(pad, kPadOutputBus));
            const double currentValue = getParamNormalized(outputBusParamId);
            // Compare with tolerance for floating-point normalization
            if (std::abs(currentValue - deactivatedNorm) < 0.001)
            {
                EditControllerEx1::setParamNormalized(outputBusParamId, 0.0);
            }
        }
    }

    // FR-066: bus activation state changed -- refresh the Output Bus
    // selector tooltip so any "Host must activate Aux N bus" warning
    // disappears or appears as appropriate.
    updateOutputBusTooltip();
}

// ==============================================================================
// Proxy helpers
// ==============================================================================

void Controller::syncGlobalProxyFromPad(int padIndex)
{
    suppressProxyForward_ = true;
    for (const auto& mapping : kProxyMappings)
    {
        const auto padId = static_cast<ParamID>(
            padParamId(padIndex, mapping.padOffset));
        const double padValue = getParamNormalized(padId);
        EditControllerEx1::setParamNormalized(mapping.globalId, padValue);
    }
    suppressProxyForward_ = false;
    // FR-066: after syncing the proxies to a newly selected pad, refresh the
    // Output Bus tooltip so it reflects that pad's assigned bus.
    updateOutputBusTooltip();
    // The sync loop above calls the base class setter directly, which bypasses
    // the derived setParamNormalized() override and its per-tag hooks. Reflect
    // the freshly-synced state onto every gated section/display so the visuals
    // track pad selection: Material Morph dim/enable, the filter- and
    // pitch-envelope displays, the context-only control dimming, and the pad
    // grid (selection highlight, enable flags, category glyphs and CG / BUS
    // indicators, which the load paths write through the base setter). Routed
    // through requestViewRefresh so a non-compliant host calling
    // setComponentState off the UI thread defers the mutation (finding 12,
    // MB-157).
    requestViewRefresh(kRefreshMorphControls | kRefreshFilterEnvDisplay
                       | kRefreshPitchEnvDisplay | kRefreshContextControls
                       | kRefreshMorphPad | kRefreshPadGrid | kRefreshSizePitch);
}

IPlugView* PLUGIN_API Controller::createView(const char* name)
{
    // Phase 6 (T028, FR-001): return a VST3Editor backed by editor.uidesc.
    if (name && std::strcmp(name, Steinberg::Vst::ViewType::kEditor) == 0)
    {
        auto* editor = new Krate::Plugins::KrateVST3Editor(this, "EditorDefault", "editor.uidesc");
        editor->enableZoom(makeMembrumUpdateConfig().pluginName);
        return editor;
    }
    return nullptr;
}

// ==============================================================================
// IVST3EditorDelegate implementations (T028)
// ==============================================================================

VSTGUI::CView* Controller::createCustomView(
    VSTGUI::UTF8StringPtr name,
    const VSTGUI::UIAttributes& attributes,
    const VSTGUI::IUIDescription* /*description*/,
    VSTGUI::VST3Editor* editor)
{
    if (!name)
        return nullptr;

    VSTGUI::CPoint origin(0, 0);
    VSTGUI::CPoint size(100, 100);
    attributes.getPointAttribute("origin", origin);
    attributes.getPointAttribute("size", size);
    const VSTGUI::CRect viewRect(
        origin.x, origin.y,
        origin.x + size.x, origin.y + size.y);

    // The update banner, the manual check button and the version label: the shared
    // views every Krate editor carries.
    if (auto* shared = Krate::Plugins::createSharedEditorView(
            name, attributes, updateChecker_.get(), VERSION_STR, updateBannerView_))
        return shared;

    // The editor zoom segment button (specs/ui-zoom), in the selected-pad panel's top strip.
    if (auto* zoom = Krate::Plugins::createZoomControlView(name, attributes, editor))
        return zoom;

    if (std::strcmp(name, "PadGridView") == 0)
    {
        // The view's PadGlowPublisher pointer is the controller-side
        // `padGlowMirror_`, not the real processor-side publisher (which lives
        // on the audio thread across the separate-component boundary). The
        // MetersBlock DataExchange stream carries a snapshot of the real
        // publisher each audio block; onDataExchangeBlocksReceived() re-applies
        // those buckets to `padGlowMirror_` so the view's existing 30 Hz
        // snapshot()-based polling path lights up pads in sync with audio.
        //
        // MB-101: the meta provider reads gridMeta_, the controller's decode
        // of each pad's exciter, body, pitch-envelope time, choke group and
        // output bus, so the grid draws the category glyph and the CG / BUS
        // indicators (spec 141 FR-011 (c)(d)(e)). kRefreshPadGrid keeps it
        // current; padConfigFor bounds-checks the index first.
        refreshGridMeta();
        auto* view = new UI::PadGridView(
            viewRect,
            /*glowPublisher*/ &padGlowMirror_,
            /*metaProvider*/ [this](int pad) -> const PadConfig* {
                return &gridMeta_[static_cast<std::size_t>(pad)];
            });

        // FR-012: clicking a pad drives kSelectedPadId through the standard
        // beginEdit/performEdit/endEdit sequence.
        view->setSelectCallback([this](int padIndex) {
            const auto normalised =
                static_cast<Steinberg::Vst::ParamValue>(padIndex) /
                static_cast<Steinberg::Vst::ParamValue>(kNumPads - 1);
            beginEdit(kSelectedPadId);
            performEdit(kSelectedPadId, normalised);
            setParamNormalized(kSelectedPadId, normalised);
            endEdit(kSelectedPadId);
        });

        // Audition: click or shift/right-click sends "AuditionPad" IMessage
        // to the processor so the drum sound plays on every pad interaction.
        // Velocity arrives normalized [0,1] from PadGridView; the processor
        // side stores a 7-bit MIDI value, so scale back to 0-127.
        view->setAuditionCallback([this](int padIndex, float velocityNormalized) {
            if (padIndex < 0 || padIndex >= kNumPads) return;
            const int midi = 36 + padIndex;
            int velocity7 = static_cast<int>(
                std::clamp(velocityNormalized, 0.0f, 1.0f) * 127.0f + 0.5f);
            if (velocity7 <= 0) velocity7 = 100; // guard against zero -> noteOff
            auto* msg = allocateMessage();
            if (msg == nullptr) return;
            Steinberg::IPtr<Steinberg::Vst::IMessage> owned(msg, false);
            owned->setMessageID("AuditionPad");
            auto* attrs = owned->getAttributes();
            if (attrs == nullptr) return;
            attrs->setInt("midi",     static_cast<Steinberg::int64>(midi));
            attrs->setInt("velocity", static_cast<Steinberg::int64>(velocity7));
            sendMessage(owned);
        });

        // Mouse-up after an audition: send an AuditionPadOff message so the
        // processor releases the held voice. Lets the user sustain a pad
        // for as long as the mouse button is down (essential for hearing
        // long morph / pitch-envelope trajectories).
        view->setAuditionOffCallback([this](int padIndex) {
            if (padIndex < 0 || padIndex >= kNumPads) return;
            const int midi = 36 + padIndex;
            auto* msg = allocateMessage();
            if (msg == nullptr) return;
            Steinberg::IPtr<Steinberg::Vst::IMessage> owned(msg, false);
            owned->setMessageID("AuditionPadOff");
            auto* attrs = owned->getAttributes();
            if (attrs == nullptr) return;
            attrs->setInt("midi", static_cast<Steinberg::int64>(midi));
            sendMessage(owned);
        });

        // Phase 8F: power-glyph click toggles the per-pad enable parameter
        // directly (no proxy detour). The toggle goes through the standard
        // beginEdit/performEdit/endEdit gesture so DAW automation lanes
        // record correctly, and the per-pad ID writes the per-pad config
        // even when the affected pad is not the currently selected one.
        view->setEnableToggleCallback([this](int padIndex, bool newState) {
            if (padIndex < 0 || padIndex >= kNumPads) return;
            const auto pid = static_cast<ParamID>(
                padParamId(padIndex, kPadEnabled));
            const ParamValue norm = newState ? 1.0 : 0.0;
            beginEdit(pid);
            performEdit(pid, norm);
            setParamNormalized(pid, norm);
            endEdit(pid);
            // If the toggled pad is the currently selected one, also keep
            // the global proxy in sync so any future UI bound to it sees
            // the same value.
            if (padIndex == selectedPadIndex_)
            {
                EditControllerEx1::setParamNormalized(
                    static_cast<ParamID>(kPadEnabledId), norm);
            }
        });

        // Push the initial enabled state into the view so disabled pads
        // render correctly the moment the editor opens.
        for (int i = 0; i < kNumPads; ++i)
        {
            const auto norm = getParamNormalized(static_cast<ParamID>(
                padParamId(i, kPadEnabled)));
            view->setPadEnabled(i, norm >= 0.5);
        }

        // Audit finding 6: seed the highlight from the persisted selection so
        // a re-opened editor (after a project load) shows the correct pad.
        view->setSelectedPadIndex(selectedPadIndex_);

        padGridView_ = view;
        return view;
    }
    // Phase 9 (T080, Spec 141 US8): PitchEnvelopeDisplay is now a registered
    // shared VSTGUI class (Krate::Plugins::PitchEnvelopeDisplay); the uidesc
    // factory constructs it directly. Parameter-edit callbacks are wired in
    // verifyView() below.
    if (std::strcmp(name, "MetersView") == 0)
    {
        // T046: kit-column peak meter. The size below is a placeholder; the
        // uidesc view frame overrides it.
        auto* view = new UI::KitMetersView(viewRect);
        kitMetersView_ = view;
        return view;
    }
    if (std::strcmp(name, "PolyphonySlider") == 0)
    {
        // Horizontal integer slider for kMaxPolyphonyId. The uidesc declares it
        // as a plain CView, so no control creator sets its listener: set the
        // editor here, so VST3Editor::verifyView binds its
        // ParameterChangeListener (edits reach setParamNormalized + performEdit,
        // and the slider follows automation, kit loads and setComponentState).
        auto* view = new UI::PolyphonySliderView(viewRect, kMaxPolyphonyId);
        view->setValueNormalized(
            static_cast<float>(getParamNormalized(kMaxPolyphonyId)));
        view->setListener(editor);
        return view;
    }
    if (std::strcmp(name, "ModeToggleButton") == 0)
    {
        // Label shows the target state, not the current one: when the Simple
        // view is active the button reads "Advanced" (where the click will
        // take you), and vice versa.
        auto* view = new UI::OutlineActionButton(
            viewRect,
            UI::uiModeFromNormalized(static_cast<float>(getParamNormalized(kUiModeId)))
                    == UI::UiMode::Advanced ? "Simple" : "Advanced");
        // No title update after the write: setParamNormalized reaches the
        // selected-pad UIViewSwitchContainer, which destroys this very button
        // with its outgoing template (and builds a new one with the right label)
        // before the call returns. The action closure dies with the button, so
        // `this` is copied to a local first and neither the button nor a capture
        // is touched afterwards (a use-after-free found by "Membrum editor
        // survives Simple/Advanced toggles while open" under ASan).
        view->setAction([this]() {
            Controller* const self = this;
            const auto cur = self->getParamNormalized(kUiModeId);
            const double next = UI::uiModeToNormalized(
                UI::uiModeFromNormalized(static_cast<float>(cur)) == UI::UiMode::Advanced
                    ? UI::UiMode::Simple : UI::UiMode::Advanced);
            self->beginEdit(kUiModeId);
            self->performEdit(kUiModeId, next);
            self->setParamNormalized(kUiModeId, next);
            self->endEdit(kUiModeId);
        });
        return view;
    }
    // Expand button for the Tone Shaper filter envelope. Clicking opens the
    // modal ADSRExpandedOverlayView created in didOpen(); the overlay can be
    // re-opened any number of times. The action is a no-op until didOpen()
    // has added the overlay to the frame.
    if (std::strcmp(name, "FilterEnvExpandButton") == 0)
    {
        auto* btn = new UI::IconExpandActionButton(viewRect);
        btn->setAction([this]() {
            if (filterEnvOverlay_ != nullptr && !filterEnvOverlay_->isOpen())
                filterEnvOverlay_->open();
        });
        return btn;
    }
    // Inline kit-column browser widgets (Spec 141 US4): composite of a
    // current-preset-name label + Prev / Next / Browse buttons. Browse opens
    // the modal PresetBrowserView overlay that is added to the frame in
    // didOpen(); prev/next cycle through scanPresets() directly through the
    // PresetManager. The load providers push the loaded name back into the
    // label so modal loads and prev/next both stay in sync.
    if (std::strcmp(name, "KitBrowserView") == 0)
    {
        auto* view = new UI::InlinePresetBrowserView(
            viewRect,
            kitPresetManager_.get(),
            [this]() {
                if (kitPresetBrowserView_ && !kitPresetBrowserView_->isOpen())
                    kitPresetBrowserView_->open();
            });
        view->setCurrentPreset(lastKitPresetName_, lastKitPresetPath_);
        kitInlineBrowser_ = view;
        return view;
    }
    if (std::strcmp(name, "PadBrowserView") == 0)
    {
        auto* view = new UI::InlinePresetBrowserView(
            viewRect,
            padPresetManager_.get(),
            [this]() {
                if (padPresetBrowserView_ && !padPresetBrowserView_->isOpen())
                    padPresetBrowserView_->open();
            });
        const auto pad = static_cast<std::size_t>(std::clamp(selectedPadIndex_, 0, kNumPads - 1));
        view->setCurrentPreset(padPresetNames_[pad], padPresetPaths_[pad]);
        padInlineBrowser_ = view;
        return view;
    }
    return nullptr;
}

// ------------------------------------------------------------------------------
// verifyView (T046): discover the CPU text label by its title prefix "CPU".
// Called for every view the editor builds from uidesc.
// ------------------------------------------------------------------------------
VSTGUI::CView* Controller::verifyView(VSTGUI::CView* view,
                                      const VSTGUI::UIAttributes& /*attributes*/,
                                      const VSTGUI::IUIDescription* /*description*/,
                                      VSTGUI::VST3Editor* /*editor*/)
{
    if (auto* label = dynamic_cast<VSTGUI::CTextLabel*>(view))
    {
        VSTGUI::UTF8StringPtr title = label->getText();
        if (title != nullptr && std::strncmp(title, "CPU", 3) == 0)
        {
            cpuLabel_ = label;
        }
        // T060/T062 (Phase 6 / US5): active-voices readout label. Template
        // authors mark the label with a title prefix of "ActiveVoices" so it
        // is discovered here without relying on a control-tag.
        else if (title != nullptr
                 && std::strncmp(title, "ActiveVoices", 12) == 0)
        {
            activeVoicesLabel_ = label;
        }
        // T056: status label for preset load failures. Template authors mark
        // the label with a title prefix of "PresetStatus" so it is discovered
        // here without relying on a control-tag. Initial text is cleared.
        else if (title != nullptr
                 && std::strncmp(title, "PresetStatus", 12) == 0)
        {
            presetStatusLabel_ = label;
            presetStatusLabel_->setText("");
        }
    }
    // Phase 8 (T074 / US7 / FR-066): cache the Output Bus selector control so
    // setParamNormalized() can push a warning tooltip when the selected aux
    // bus is not host-activated. The Acoustic and Extended templates both
    // contain this control with control-tag == kOutputBusId; verifyView()
    // fires for each one as the editor builds the view tree. The most
    // recently-built template's control wins -- correct because
    // UIViewSwitchContainer only shows one at a time.
    if (auto* ctrl = dynamic_cast<VSTGUI::CControl*>(view))
    {
        if (ctrl->getTag() == static_cast<int32>(kOutputBusId))
        {
            outputBusSelView_ = ctrl;
            ctrl->registerViewListener(this);
            updateOutputBusTooltip();
        }
    }

    // Phase 9 (T080 / US8): PitchEnvelopeDisplay is a registered shared view
    // class. When the uidesc factory hands us back an instance, attach the
    // parameter callbacks that bridge to beginEdit / performEdit / endEdit on
    // the tone-shaper pitch-envelope param IDs. Both the Acoustic and Extended
    // templates contain one; the most-recently-built template's view wins
    // (correct because UIViewSwitchContainer only shows one at a time).
    if (auto* pev = dynamic_cast<Krate::Plugins::PitchEnvelopeDisplay*>(view))
    {
        pev->setParameterCallback(
            [this](uint32_t paramId, float value) {
                const auto tag = static_cast<Steinberg::Vst::ParamID>(paramId);
                const auto v   = static_cast<Steinberg::Vst::ParamValue>(value);
                performEdit(tag, v);
                setParamNormalized(tag, v);
            });
        pev->setBeginEditCallback(
            [this](uint32_t paramId) {
                beginEdit(static_cast<Steinberg::Vst::ParamID>(paramId));
            });
        pev->setEndEditCallback(
            [this](uint32_t paramId) {
                endEdit(static_cast<Steinberg::Vst::ParamID>(paramId));
            });
        pitchEnvelopeDisplay_ = pev;
        pev->registerViewListener(this);
        // Push current parameter state into the freshly-built display so a
        // Simple<->Advanced template switch (or any other rebuild) does not
        // strand it at its hard-coded constructor defaults.
        updatePitchEnvelopeDisplay();
    }

    // MB-085: a context-only control starts dimmed or live for the selected
    // pad as the template (re)builds; no pointer is cached.
    if (auto* ctrl = dynamic_cast<VSTGUI::CControl*>(view))
        applyContextControlState(ctrl);

    // MaterialMorph XY pad (Advanced template). The shared XYMorphPad drives
    // its X-axis via the CControl tag (MaterialMorph -> kMorphStartId) and its
    // Y-axis through setParamNormalized() + performEdit() on this edit
    // controller; updateMorphPadPosition() moves its cursor afterwards. The
    // secondary-tag="MorphEnd" attribute wires Y to kMorphEndId via the
    // ViewCreator; the controller pointer must be wired here.
    // Track whether any Material Morph view was just cached so we can apply
    // the current MorphEnabled state immediately -- verifyView() fires as the
    // template is (re)built (including lazy rebuilds by UIViewSwitchContainer
    // after didOpen has already run), so didOpen's one-shot state sync is not
    // enough on its own.
    bool morphViewCached = false;

    if (auto* xyPad = dynamic_cast<Krate::Plugins::XYMorphPad*>(view))
    {
        xyPad->setController(this);
        xyPad->setSecondaryParamId(kMorphEndId);

        const auto startNorm = getParamNormalized(kMorphStartId);
        const auto endNorm   = getParamNormalized(kMorphEndId);
        xyPad->setMorphPosition(static_cast<float>(startNorm),
                                static_cast<float>(endNorm));
        xyMorphPad_ = xyPad;
        xyPad->registerViewListener(this);
        morphViewCached = true;
    }

    // Material Morph knob + menu: discover by control-tag so updateMorphControlsEnabled()
    // can cascade the MorphEnabled (power) toggle state across the whole section.
    if (auto* ctrl = dynamic_cast<VSTGUI::CControl*>(view))
    {
        const auto tag = ctrl->getTag();
        if (tag == static_cast<int32>(kMorphDurationMsId))
        {
            morphDurationView_ = ctrl;
            ctrl->registerViewListener(this);
            morphViewCached = true;
        }
        else if (tag == static_cast<int32>(kMorphCurveId))
        {
            morphCurveView_ = ctrl;
            ctrl->registerViewListener(this);
            morphViewCached = true;
        }
    }

    // "Dur" label sits next to the MorphDuration knob; dim it alongside the
    // controls when the power toggle is off. It is the only CTextLabel in the
    // uidesc with this title, so a title match is unambiguous.
    if (auto* label = dynamic_cast<VSTGUI::CTextLabel*>(view))
    {
        VSTGUI::UTF8StringPtr t = label->getText();
        if (t != nullptr && std::strcmp(t, "Dur") == 0)
        {
            morphDurLabel_ = label;
            label->registerViewListener(this);
            morphViewCached = true;
        }
    }

    if (morphViewCached)
        updateMorphControlsEnabled();

    // MB-083 (fix plan T5.4): the Size knob and its label, by control tag and
    // by the exact title "Size" (never the "Body Size" macro label), so the
    // freshly built template shows whether Size sets the pitch.
    bool sizeViewCached = false;
    if (auto* ctrl = dynamic_cast<VSTGUI::CControl*>(view);
        ctrl != nullptr && ctrl->getTag() == static_cast<int32>(kSizeId))
    {
        sizeKnobView_ = ctrl;
        ctrl->registerViewListener(this);
        sizeViewCached = true;
    }
    if (auto* label = dynamic_cast<VSTGUI::CTextLabel*>(view))
    {
        VSTGUI::UTF8StringPtr t = label->getText();
        if (t != nullptr && std::strcmp(t, "Size") == 0)
        {
            sizeLabelView_ = label;
            label->registerViewListener(this);
            sizeViewCached = true;
        }
    }
    if (sizeViewCached)
        updateSizePitchIndicator();

    // Tone Shaper Filter ADSR display (Advanced template). Membrum's filter
    // envelope times are decoded cubically with asymmetric maxima: attack
    // n^3 x 500 ms, decay/release n^3 x 2000 ms (see dsp/pad_config_apply.h). The shared ADSRDisplay exposes
    // per-segment max-time setters so its cubic drag->callback encoding lines
    // up with these ranges; we configure them here, wire the param IDs, and
    // forward edits back to the host via performEdit().
    if (auto* adsr = dynamic_cast<Krate::Plugins::ADSRDisplay*>(view))
    {
        adsr->setAttackMaxMs(500.0f);
        adsr->setDecayMaxMs(2000.0f);
        adsr->setReleaseMaxMs(2000.0f);
        adsr->setAdsrBaseParamId(kToneShaperFilterEnvAttackId);
        adsr->setParameterCallback(
            [this](uint32_t paramId, float normalizedValue) {
                const auto tag = static_cast<Steinberg::Vst::ParamID>(paramId);
                const auto v   = static_cast<Steinberg::Vst::ParamValue>(normalizedValue);
                performEdit(tag, v);
                setParamNormalized(tag, v);
            });
        adsr->setBeginEditCallback(
            [this](uint32_t paramId) {
                beginEdit(static_cast<Steinberg::Vst::ParamID>(paramId));
            });
        adsr->setEndEditCallback(
            [this](uint32_t paramId) {
                endEdit(static_cast<Steinberg::Vst::ParamID>(paramId));
            });
        filterEnvDisplay_ = adsr;
        adsr->registerViewListener(this);
        updateFilterEnvDisplay();
    }

    return view;
}

// ------------------------------------------------------------------------------
// IViewListener::viewWillDelete
//
// Fired by VSTGUI just before destroying a view we registered as a listener
// on. UIViewSwitchContainer destroys the outgoing template's view tree on
// every Simple<->Advanced toggle, so without this hook the cached raw
// pointers in the controller go dangling between destruction and the
// rebuild's verifyView() reassignment -- and quick toggling crashes when a
// parameter write hits one of those stale pointers.
// ------------------------------------------------------------------------------
void Controller::viewWillDelete(VSTGUI::CView* view)
{
    if (view == nullptr)
        return;

    if (view == outputBusSelView_)         outputBusSelView_         = nullptr;
    if (view == pitchEnvelopeDisplay_)     pitchEnvelopeDisplay_     = nullptr;
    if (view == xyMorphPad_)               xyMorphPad_               = nullptr;
    if (view == morphDurationView_)        morphDurationView_        = nullptr;
    if (view == morphCurveView_)           morphCurveView_           = nullptr;
    if (view == morphDurLabel_)            morphDurLabel_            = nullptr;
    if (view == filterEnvDisplay_)         filterEnvDisplay_         = nullptr;
    if (view == sizeKnobView_)             sizeKnobView_             = nullptr;
    if (view == sizeLabelView_)            sizeLabelView_            = nullptr;

    view->unregisterViewListener(this);
}

void Controller::didOpen(VSTGUI::VST3Editor* editor)
{
    // Phase 6 (T028): cache the editor pointer and start a 30 Hz poll timer
    // for PadGlowPublisher / MatrixActivityPublisher snapshots. The actual
    // view invalidation lives in later phases; the body here is intentionally
    // minimal but the timer lifecycle is fully correct today so we do not
    // leak a timer between editor instances.
    activeEditor_ = editor;

    // Audit finding 12: didOpen() is a guaranteed UI-thread callback. Record
    // the UI thread id so requestViewRefresh() can tell an off-thread caller
    // (non-compliant host) from the normal in-thread case.
    uiThreadId_ = std::this_thread::get_id();

    // The Acoustic/Extended view swap is driven entirely by the uidesc:
    // UIViewSwitchContainer's template-switch-control="UiMode" follows a hidden
    // CParamDisplay proxy bound to kUiModeId (see editor.uidesc). No C++
    // sub-controller is needed for it.
    pollTimer_ = VSTGUI::owned(new VSTGUI::CVSTGUITimer(
        [this](VSTGUI::CVSTGUITimer* /*timer*/) {
            // T046 / T2.31: push the MetersBlocks folded since the last tick
            // into the kit-column meter / CPU views. PadGridView drives its
            // own 30 Hz poll against PadGlowPublisher.
            if (activeEditor_ == nullptr)
                return;
            // Audit finding 12: drain any view refreshes queued by an
            // off-UI-thread setParamNormalized()/setComponentState() and apply
            // them here on the UI thread.
            drainPendingViewRefresh();
            consumeMetersForUiTick();
        },
        33 /* ~30 Hz */,
        true /* start immediately */));

    // Phase 6 (T053..T054): create the two PresetBrowserView instances (kit +
    // per-pad scope) and the two SavePresetDialogView overlays, parented to
    // the editor's frame. VSTGUI takes ownership; willClose() zeros the raw
    // pointers before the frame tears the views down.
    auto* frame = editor->getFrame();
    if (frame == nullptr)
        return;

    const auto frameSize = Krate::Plugins::frameDesignRect(*frame);

    if (kitPresetManager_ && kitPresetBrowserView_ == nullptr)
    {
        // Shared PresetBrowserView convention: tabLabels_[0] = "All",
        // remaining entries must match PresetManager::subcategoryNames (see
        // plugins/shared/src/ui/preset_browser_view.cpp parsing + filtering).
        kitPresetBrowserView_ = new Krate::Plugins::PresetBrowserView(
            frameSize, kitPresetManager_.get(),
            std::vector<std::string>{
                "All", "Acoustic", "Electronic",
                "Percussive", "Unnatural"});
        frame->addView(kitPresetBrowserView_);
    }
    if (kitPresetManager_ && kitSaveDialogView_ == nullptr)
    {
        kitSaveDialogView_ = new Krate::Plugins::SavePresetDialogView(
            frameSize, kitPresetManager_.get(),
            kitPresetConfig().subcategoryNames);
        frame->addView(kitSaveDialogView_);
    }

    if (padPresetManager_ && padPresetBrowserView_ == nullptr)
    {
        padPresetBrowserView_ = new Krate::Plugins::PresetBrowserView(
            frameSize, padPresetManager_.get(),
            std::vector<std::string>{
                "All", "Kick", "Snare", "Tom",
                "Hat", "Cymbal", "Perc", "Tonal", "FX"});
        frame->addView(padPresetBrowserView_);
    }
    if (padPresetManager_ && padSaveDialogView_ == nullptr)
    {
        padSaveDialogView_ = new Krate::Plugins::SavePresetDialogView(
            frameSize, padPresetManager_.get(),
            padPresetConfig().subcategoryNames);
        frame->addView(padSaveDialogView_);
    }

    // Expanded filter-envelope overlay. Opened by the FilterEnvExpandButton
    // (see createCustomView). Wire its internal ADSRDisplay with the same
    // per-segment max times, base param ID, and edit callbacks as the inline
    // display so edits in either view reach the same parameters and the
    // shape stays synchronised.
    if (filterEnvOverlay_ == nullptr)
    {
        filterEnvOverlay_ = new Krate::Plugins::ADSRExpandedOverlayView(frameSize, "Filter Envelope");
        filterEnvOverlayDisplay_ = filterEnvOverlay_->getDisplay();
        if (filterEnvOverlayDisplay_ != nullptr)
        {
            filterEnvOverlayDisplay_->setAttackMaxMs(500.0f);
            filterEnvOverlayDisplay_->setDecayMaxMs(2000.0f);
            filterEnvOverlayDisplay_->setReleaseMaxMs(2000.0f);
            filterEnvOverlayDisplay_->setAdsrBaseParamId(kToneShaperFilterEnvAttackId);
            filterEnvOverlayDisplay_->setParameterCallback(
                [this](uint32_t paramId, float normalizedValue) {
                    const auto tag = static_cast<Steinberg::Vst::ParamID>(paramId);
                    const auto v   = static_cast<Steinberg::Vst::ParamValue>(normalizedValue);
                    performEdit(tag, v);
                    setParamNormalized(tag, v);
                });
            filterEnvOverlayDisplay_->setBeginEditCallback(
                [this](uint32_t paramId) {
                    beginEdit(static_cast<Steinberg::Vst::ParamID>(paramId));
                });
            filterEnvOverlayDisplay_->setEndEditCallback(
                [this](uint32_t paramId) {
                    endEdit(static_cast<Steinberg::Vst::ParamID>(paramId));
                });
        }
        frame->addView(filterEnvOverlay_);
    }

    // Reflect the current power-toggle state onto the Material Morph controls
    // now that verifyView() has populated the cached view pointers for the
    // freshly-built template.
    updateMorphControlsEnabled();
    // Push current filter-envelope values into both displays -- the overlay
    // was just built and needs its initial shape / labels.
    updateFilterEnvDisplay();
    // Same for the pitch-envelope display in whichever template was just
    // built (Simple or Advanced).
    updatePitchEnvelopeDisplay();
    // MB-083: Size's dim and label for the selected pad's pitch envelope.
    updateSizePitchIndicator();
    // Dim the context-only controls for the selected pad's exciter, body,
    // shell and noise settings, and re-dim them whenever VST3Editor's
    // parameter listener re-enables one (see update()).
    updateContextControlsEnabled();
    setContextParamDependency(true);

    // Start update check and banner polling
    if (updateChecker_)
        updateChecker_->checkForUpdate(false);
    if (updateBannerView_)
        updateBannerView_->startPolling();
}

void Controller::willClose(VSTGUI::VST3Editor* /*editor*/)
{
    // Phase 6 (T028, SC-014): cancel the poll timer and zero the raw view
    // pointer BEFORE the editor tears down the view tree, so no background
    // tick can dereference a dead view.
    if (pollTimer_)
    {
        pollTimer_->stop();
        pollTimer_ = nullptr;
    }
    // Stop update banner polling (view is owned by frame)
    if (updateBannerView_)
    {
        updateBannerView_->stopPolling();
        updateBannerView_ = nullptr;
    }
    activeEditor_      = nullptr;
    setContextParamDependency(false);
    // Audit finding 12: drop any queued view refreshes and forget the UI thread
    // id so a refresh queued against this (now torn-down) editor cannot leak
    // into a freshly-opened one. didOpen() re-applies all sections directly.
    pendingViewRefresh_.store(0, std::memory_order_relaxed);
    uiThreadId_ = std::thread::id{};
    padGridView_       = nullptr;
    kitMetersView_     = nullptr;
    pitchEnvelopeDisplay_ = nullptr;
    cpuLabel_          = nullptr;
    activeVoicesLabel_ = nullptr;
    presetStatusLabel_ = nullptr;
    outputBusSelView_  = nullptr;
    xyMorphPad_              = nullptr;
    morphDurationView_       = nullptr;
    morphCurveView_          = nullptr;
    morphDurLabel_           = nullptr;
    sizeKnobView_            = nullptr;
    sizeLabelView_           = nullptr;
    filterEnvDisplay_        = nullptr;
    filterEnvOverlay_        = nullptr;
    filterEnvOverlayDisplay_ = nullptr;

    // T053..T054: VSTGUI owns the views; just drop our raw pointers so the
    // 30 Hz poll timer (already cancelled above) and any future code can not
    // dereference dead memory.
    kitPresetBrowserView_ = nullptr;
    padPresetBrowserView_ = nullptr;
    kitSaveDialogView_    = nullptr;
    padSaveDialogView_    = nullptr;
    kitInlineBrowser_     = nullptr;
    padInlineBrowser_     = nullptr;
}

// ==============================================================================
// IDataExchangeReceiver -- T046 (following Innexus controller.cpp:1703-1740)
// ==============================================================================
void PLUGIN_API Controller::queueOpened(
    Steinberg::Vst::DataExchangeUserContextID /*userContextID*/,
    Steinberg::uint32 /*blockSize*/,
    Steinberg::TBool& dispatchOnBackgroundThread)
{
    // Dispatch on the UI thread so we can update cachedMeters_ without a
    // mutex (the poll timer also runs on the UI thread).
    dispatchOnBackgroundThread = static_cast<Steinberg::TBool>(false);
}

void PLUGIN_API Controller::queueClosed(
    Steinberg::Vst::DataExchangeUserContextID /*userContextID*/)
{
    // Nothing to clean up -- cachedMeters_ is a POD value.
}

void PLUGIN_API Controller::onDataExchangeBlocksReceived(
    Steinberg::Vst::DataExchangeUserContextID /*userContextID*/,
    Steinberg::uint32 numBlocks,
    Steinberg::Vst::DataExchangeBlock* blocks,
    Steinberg::TBool /*onBackgroundThread*/)
{
    // T2.31 (MB-065 / MB-102): fold every block into pendingMeters_ until the
    // next UI tick consumes it: the max of the peaks and of each pad's glow
    // bucket (a drum transient sits in one block of many), the last value of
    // the voice count, CPU load and bus mask. cachedMeters_ keeps the last
    // block received.
    bool received = false;
    for (Steinberg::uint32 i = 0; i < numBlocks; ++i)
    {
        if (blocks[i].data != nullptr
            && blocks[i].size >= sizeof(MetersBlock))
        {
            std::memcpy(&cachedMeters_, blocks[i].data, sizeof(MetersBlock));
            pendingMeters_.peakL = std::max(pendingMeters_.peakL, cachedMeters_.peakL);
            pendingMeters_.peakR = std::max(pendingMeters_.peakR, cachedMeters_.peakR);
            for (int pad = 0; pad < kNumPads; ++pad)
            {
                pendingMeters_.padGlowBuckets[pad] = std::max(
                    pendingMeters_.padGlowBuckets[pad], cachedMeters_.padGlowBuckets[pad]);
            }
            pendingMeters_.activeVoices  = cachedMeters_.activeVoices;
            pendingMeters_.cpuPermille   = cachedMeters_.cpuPermille;
            pendingMeters_.busActiveMask = cachedMeters_.busActiveMask;
            received = true;
        }
    }
    if (!received)
        return;

    if (pendingMeters_.busActiveMask != appliedBusActiveMask_)
        applyBusActivationMask(pendingMeters_.busActiveMask);

    // Mirror the folded pad-glow buckets into our controller-side publisher
    // so PadGridView's polling path picks them up. The publish API wants a
    // float amplitude; bucket/31 round-trips back to the same bucket on the
    // next snapshot().
    for (int pad = 0; pad < kNumPads; ++pad)
    {
        const std::uint8_t bucket = pendingMeters_.padGlowBuckets[pad];
        const float amp = (bucket == 0)
                        ? 0.0f
                        : static_cast<float>(bucket) / 31.0f;
        padGlowMirror_.publish(pad, amp);
    }
}

void Controller::consumeMetersForUiTick() noexcept
{
    updateMeterViews(pendingMeters_);
    lastPushedMeters_ = pendingMeters_;
    // The next tick shows only what arrives after this one; voice count, CPU
    // load and bus mask keep their last values.
    pendingMeters_.peakL = 0.0f;
    pendingMeters_.peakR = 0.0f;
    std::fill(std::begin(pendingMeters_.padGlowBuckets),
              std::end(pendingMeters_.padGlowBuckets), std::uint8_t{0});
}

// ==============================================================================
// IMessage notify pass-through (DataExchange IMessage fallback for hosts that
// don't implement the native DataExchange API).
// ==============================================================================

tresult PLUGIN_API Controller::notify(Steinberg::Vst::IMessage* message)
{
    if (message == nullptr)
        return EditControllerEx1::notify(message);

    // DataExchange IMessage fallback: hosts without the DataExchange API send
    // blocks as IMessage payloads. The SDK helper decodes them and invokes
    // onDataExchangeBlocksReceived(). Returns true iff the message was a
    // DataExchange fallback payload.
    if (dataExchangeReceiver_.onMessage(message))
        return kResultOk;

    // The processor's reply to a kit- or pad-preset save (state-path-audit T3):
    // each manager finishes the save whose request it made, and drops the other.
    if (kitPresetManager_ && padPresetManager_ &&
        Krate::Plugins::forwardStateBytes(message, *kitPresetManager_))
    {
        Krate::Plugins::forwardStateBytes(message, *padPresetManager_);
        return kResultOk;
    }

    // T4.36 (MB-284): the processor's migrated Body Trims of a load saved
    // before the strike ceiling, measured at the host rate.
    if (const char* id = message->getMessageID();
        id != nullptr && std::strcmp(id, "BodyTrimMigrated") == 0)
        return receiveBodyTrims(message) ? kResultOk : kResultFalse;

    return EditControllerEx1::notify(message);
}
} // namespace Membrum
