#pragma once

// ==============================================================================
// Controller-side KitSnapshot bridge.
// ==============================================================================
// This module is the single source of truth for translating between
// `Membrum::State::KitSnapshot` (the on-wire data POD) and the controller's
// VST3 parameter values, in the one direction the controller needs: a loaded
// state into its parameters. It is shared by both kit-level entry points on
// the controller side:
//
//   * `Controller::setComponentState`    — host-driven DAW project load
//   * `Controller::kitPresetLoadProvider` — controller-driven kit preset load
//
// Kit and pad preset saves are the processor's own (state-path-audit T3): no
// controller code encodes a state.
//
// Side effects that depend on cached `Controller` state (PadGridView mirror,
// `syncGlobalProxyFromPad`, `selectedPadIndex_` field, session-scoped uiMode)
// stay at the call sites because they cannot be expressed without access to
// `Controller`. The kit-level helpers below cover everything that is purely
// a function of (KitSnapshot, ParamSetter).
// ==============================================================================

#include "state/state_codec.h"

#include "public.sdk/source/vst/vsteditcontroller.h"
#include "pluginterfaces/vst/vsttypes.h"

#include <functional>

namespace Membrum::ControllerState {

/// Type-erased parameter writer. Every caller (setComponentState and the kit
/// and pad preset load providers) passes a plain
/// `EditControllerEx1::setParamNormalized`: the processor already holds the
/// values (host setState, or the shared preset load with kKitPresetKind /
/// kPadPresetKind), so a load performs no `beginEdit / performEdit / endEdit`
/// (MB-152). The preset load providers tell the host through
/// `restartComponent(kParamValuesChanged)` and `setDirty` instead.
using ParamSetter =
    std::function<void(Steinberg::Vst::ParamID, double)>;

/// Apply a `PadSnapshot` to a single pad's controller parameters. Writes
/// every active offset -- adding a new offset only requires adding its row to
/// the field table (dsp/pad_field_table.h, fix plan T6.1).
void applyPadSnapshotToParams(
    int pad,
    const Membrum::State::PadSnapshot& snap,
    const ParamSetter& setter) noexcept;

/// Apply a `PadPresetSnapshot` to a single pad's controller parameters.
/// The controller mirror of `State::applyPadPresetSnapshot` (R-203): writes
/// the sound-domain offsets that function applies, and SKIPS what it skips:
///   * `kPadChokeGroup`, `kPadOutputBus` (FR-061: kit-level routing)
///   * `kPadCouplingAmount`             (FR-061: kit-level coupling)
///   * Phase 6 macros                   (FR-061: kit-level macros)
///   * `kPadEnabled`, `kPadPan`         (FR-061: the target pad keeps its
///                                       on/off state and position)
/// so that loading a per-pad preset onto a pad changes its sound but not
/// its kit-level role, its on/off state or its pan.
void applyPadPresetSnapshotToParams(
    int pad,
    const Membrum::State::PadPresetSnapshot& preset,
    const ParamSetter& setter) noexcept;

/// Behavioural switches for `applySnapshot`. Both default to false; each
/// call site enables only the parts it needs.
struct ApplyOptions {
    /// When true, the helper writes `kSelectedPadId` from
    /// `kit.selectedPadIndex`. setComponentState=true; kit-preset
    /// load=false (per FR-052: a kit-preset load preserves the user's
    /// current pad selection).
    bool applySelectedPad = false;
};

/// Decode a `KitSnapshot` into the controller's parameters via `setter`.
/// Writes:
///   * Polyphony / voice stealing
///   * Phase 5 globals (4 coupling params)
///   * 32 per-pad parameter blocks via `applyPadSnapshotToParams`
///   * `kSelectedPadId` if `opts.applySelectedPad` is set
///
/// Does NOT touch `kUiModeId` (session-scoped, handled at call sites with
/// path-specific semantics) and does NOT call `syncGlobalProxyFromPad` or
/// `PadGridView::setPadEnabled` (side effects outside the parameter system,
/// handled at call sites).
void applySnapshot(const Membrum::State::KitSnapshot& kit,
                   const ParamSetter& setter,
                   const ApplyOptions& opts) noexcept;

} // namespace Membrum::ControllerState
