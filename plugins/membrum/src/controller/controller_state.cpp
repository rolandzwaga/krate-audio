// ==============================================================================
// Membrum Controller -- setComponentState and the kit / pad preset providers
// ==============================================================================

#include "controller.h"
#include "plugin_ids.h"
#include "state/state_codec.h"
#include "controller_state_codec.h"
#include "ui/ui_mode.h"
#include "preset/preset_info.h"
#include "preset/preset_state_transport.h"
#include "public.sdk/source/common/memorystream.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include <krate/dsp/core/db_utils.h>

#include <algorithm>
#include <array>
#include <vector>

namespace Membrum {
using namespace Steinberg;
using namespace Steinberg::Vst;

// ==============================================================================
// Controller state + kit/pad preset providers
// ==============================================================================


// ==============================================================================
// setComponentState -- Phase 4: read state and sync all parameter values
// ==============================================================================

tresult PLUGIN_API Controller::setComponentState(IBStream* state)
{
    if (!state)
        return kResultFalse;

    Membrum::State::KitSnapshot kit;
    if (Membrum::State::readComponentState(state, kit) != kResultOk)
        return kResultFalse;

    // Phase 6 (T027): session-scoped kUiModeId always resets to Acoustic
    // (0.0) on state load. Kit presets may re-override it via a separate
    // preset-load callback (not through IBStream). uiMode lives outside
    // the snapshot helper because each load path has its own semantics
    // (host load forces 0; preset load reads from `kit.hasSession`).
    EditControllerEx1::setParamNormalized(
        kUiModeId, UI::uiModeToNormalized(UI::kDefaultUiMode));

    // Host-driven path: the processor has already consumed its own state via
    // IComponent::setState, so we just mirror the values into the
    // controller's parameter objects -- no performEdit chain.
    Membrum::ControllerState::ParamSetter setDirect =
        [this](Steinberg::Vst::ParamID id, double v) {
            Steinberg::Vst::EditControllerEx1::setParamNormalized(id, v);
        };
    Membrum::ControllerState::applySnapshot(
        kit, setDirect, {.applySelectedPad = true});
    // T4.36: a state saved before the strike ceiling shows the trims the
    // processor migrated (now, or when its message arrives).
    awaitBodyTrims(kit.savedBeforeCeiling, Membrum::State::bodyTrimMigrationKey(kit),
                   0xFFFFFFFFu);
    (void)applyReceivedBodyTrims();

    selectedPadIndex_ = kit.selectedPadIndex;
    // The sync requests kRefreshPadGrid: the grid takes the loaded enable
    // flags, category glyphs, CG / BUS indicators and (audit finding 6) the
    // loaded selection, on the UI thread (MB-157).
    syncGlobalProxyFromPad(selectedPadIndex_);

    // MB-103: a project load replaces every sound, so no browser-loaded
    // preset name is true any more.
    clearPresetBrowserEntries();
    requestViewRefresh(kRefreshPresetBrowserNames);

    return kResultOk;
}

void Controller::clearPresetBrowserEntries() noexcept
{
    lastKitPresetName_.clear();
    lastKitPresetPath_.clear();
    for (auto& name : padPresetNames_)
        name.clear();
    for (auto& path : padPresetPaths_)
        path.clear();
}

// ==============================================================================
// Kit Preset LoadProvider (FR-052, T033)
// ==============================================================================
// A kit or pad preset save is the processor's own (kKitPresetKind /
// kPadPresetKind, state-path-audit T3; createKitPresetManager): the controller
// writes no blob, so a preset holds exactly what the processor holds (the Body
// Trim migration included).

bool Controller::kitPresetLoadProvider(IBStream* stream,
                                       const Krate::Plugins::PresetInfo& info)
{
    const bool ok = kitPresetLoadProvider(stream);
    kitPresetLoadFailed_ = !ok;
    if (ok)
    {
        // MB-103: the kit replaced every pad's sound, so no pad entry holds.
        clearPresetBrowserEntries();
        lastKitPresetName_ = info.name;
        lastKitPresetPath_ = info.path;
        requestViewRefresh(kRefreshPresetBrowserNames);
    }
    return ok;
}

bool Controller::padPresetLoadProvider(IBStream* stream,
                                       const Krate::Plugins::PresetInfo& info)
{
    const bool ok = padPresetLoadProvider(stream);
    padPresetLoadFailed_ = !ok;
    if (ok)
    {
        const auto pad = static_cast<std::size_t>(std::clamp(selectedPadIndex_, 0, kNumPads - 1));
        padPresetNames_[pad] = info.name;
        padPresetPaths_[pad] = info.path;
        requestViewRefresh(kRefreshPresetBrowserNames);
    }
    return ok;
}

bool Controller::kitPresetLoadProvider(IBStream* stream)
{
    // One preset-load path (R-202, state-path-audit T5): the processor parses
    // and applies these bytes exactly as in setState (voice and coupling
    // flushes, every pad field including noiseLayerGain and the body-damping
    // sentinel, macro cache resync), keeping its selected pad (FR-052). The
    // mirror below then reads the same bytes, and the shared path tells the
    // host (restartComponent(kParamValuesChanged) + setDirty).
    return Krate::Plugins::loadPresetStateSinglePath(
        *this, stream,
        [this](IBStream* mirror) -> tresult {
            Membrum::State::KitSnapshot kit;
            if (Membrum::State::readComponentState(mirror, kit) != kResultOk)
                return kResultFalse;

            // The processor's apply above is the only one (MB-152): mirror the
            // values into the controller's parameters with the plain setter, as
            // setComponentState does. No begin / perform / endEdit: a replay
            // would apply the kit a second time and put every parameter into the
            // host's undo and automation.
            Membrum::ControllerState::ParamSetter setDirect =
                [this](Steinberg::Vst::ParamID id, double v) {
                    Steinberg::Vst::EditControllerEx1::setParamNormalized(id, v);
                };
            Membrum::ControllerState::applySnapshot(
                kit, setDirect, {.applySelectedPad = false});
            // T4.36: the processor's migrated trims of a kit saved before the
            // ceiling (its reply to the load, or a later one).
            awaitBodyTrims(kit.savedBeforeCeiling, Membrum::State::bodyTrimMigrationKey(kit),
                           0xFFFFFFFFu);
            (void)applyReceivedBodyTrims();

            // Session-scoped uiMode: kit presets restore it when present, but the
            // controller-side write is direct (no performEdit) because the
            // processor never consumes uiMode.
            if (kit.hasSession)
            {
                EditControllerEx1::setParamNormalized(kUiModeId,
                    UI::uiModeToNormalized(kit.uiMode >= 1 ? UI::UiMode::Advanced
                                                            : UI::UiMode::Simple));
            }

            // Kit preset deliberately preserves the user's current
            // selectedPadIndex_ (FR-052), so the global proxy sync uses the
            // EXISTING value. The sync also refreshes the pad grid
            // (kRefreshPadGrid).
            syncGlobalProxyFromPad(selectedPadIndex_);
            return kResultOk;
        },
        Krate::Plugins::PresetLoadKind{.kind = kKitPresetKind});
}

// ==============================================================================
// Pad Preset LoadProvider (FR-060 through FR-063, T040)
// ==============================================================================

bool Controller::padPresetLoadProvider(IBStream* stream)
{
    // One pad-preset apply (R-203, state-path-audit T5): the processor parses
    // these bytes and applies them to the selected pad through
    // State::applyPadPresetSnapshot (noiseLayerGain, the body-damping sentinel;
    // FR-061 keeps routing, coupling, macros, enabled and pan). The mirror below
    // then reads the same bytes, and the shared path tells the host
    // (restartComponent(kParamValuesChanged) + setDirty).
    const int pad = selectedPadIndex_;
    return Krate::Plugins::loadPresetStateSinglePath(
        *this, stream,
        [this, pad](IBStream* mirror) -> tresult {
            Membrum::State::PadPresetSnapshot preset;
            if (Membrum::State::readPadPresetBlob(mirror, preset) != kResultOk)
                return kResultFalse;

            // The processor's apply above is the only one (MB-152): mirror the
            // values into the controller's parameters with the plain setter, no
            // begin / perform / endEdit replay.
            Membrum::ControllerState::ParamSetter setDirect =
                [this](Steinberg::Vst::ParamID id, double v) {
                    Steinberg::Vst::EditControllerEx1::setParamNormalized(id, v);
                };

            Membrum::ControllerState::applyPadPresetSnapshotToParams(pad, preset, setDirect);
            // T4.36: a pad preset saved before the ceiling shows the processor's
            // migrated trim.
            awaitBodyTrims(preset.savedBeforeCeiling, Membrum::State::bodyTrimMigrationKey(preset),
                           1u << static_cast<std::uint32_t>(std::clamp(pad, 0, kNumPads - 1)));
            (void)applyReceivedBodyTrims();

            syncGlobalProxyFromPad(pad);
            return kResultOk;
        },
        Krate::Plugins::PresetLoadKind{.kind = kPadPresetKind, .arg = pad});
}

// ==============================================================================
// Body Trim migration (fix plan T4.36, MB-284)
// ==============================================================================

void Controller::awaitBodyTrims(bool savedBeforeCeiling, std::uint64_t key,
                                std::uint32_t pads) noexcept
{
    if (!savedBeforeCeiling)
    {
        bodyTrimAwaitMask_ &= ~pads;  // these pads loaded their stored trims
        return;
    }
    bodyTrimAwaitKey_ = key;
    bodyTrimAwaitMask_ |= pads;
}

bool Controller::applyReceivedBodyTrims() noexcept
{
    if (bodyTrimReceivedKey_ != bodyTrimAwaitKey_)
        return false;
    const std::uint32_t pads = bodyTrimAwaitMask_ & bodyTrimReceivedMask_;
    for (int pad = 0; pad < kNumPads; ++pad)
    {
        const auto p = static_cast<std::uint32_t>(pad);
        if ((pads & (1u << p)) != 0u)
        {
            EditControllerEx1::setParamNormalized(
                static_cast<ParamID>(padParamId(pad, kPadBodyTrim)),
                bodyTrimReceived_[static_cast<std::size_t>(pad)]);
        }
    }
    bodyTrimAwaitMask_ &= ~pads;
    return pads != 0u;
}

bool Controller::receiveBodyTrims(Steinberg::Vst::IMessage* message)
{
    auto* attrs = message->getAttributes();
    if (attrs == nullptr)
        return false;
    Steinberg::int64 key = 0;
    Steinberg::int64 mask = 0;
    const void* data = nullptr;
    Steinberg::uint32 size = 0;
    if (attrs->getInt("key", key) != kResultOk || attrs->getInt("mask", mask) != kResultOk ||
        attrs->getBinary("trims", data, size) != kResultOk || data == nullptr ||
        size != sizeof(double) * bodyTrimReceived_.size())
        return false;

    std::array<double, kNumPads> trims{};
    std::memcpy(trims.data(), data, size);
    for (double& t : trims)
        t = Krate::DSP::detail::isFinite(t) ? std::clamp(t, 0.0, 1.0)
                                            : static_cast<double>(kBodyTrimNeutralNorm);
    bodyTrimReceived_ = trims;
    bodyTrimReceivedKey_ = static_cast<std::uint64_t>(key);
    bodyTrimReceivedMask_ = static_cast<std::uint32_t>(mask);
    if (applyReceivedBodyTrims())
        syncGlobalProxyFromPad(selectedPadIndex_);
    return true;
}
} // namespace Membrum
