#pragma once

// ==============================================================================
// Preset state transport (Shared) - specs/state-path-audit T1 / T5
// ==============================================================================
// Every plugin has ONE state writer (Processor::getState) and ONE apply path
// (Processor::setState) for host state and presets alike.
//
// Save: the controller cannot reach the processor's getState through the host:
// real hosts do not answer IComponent on their component handler (report F1).
// So it asks by message, and the processor answers with its own getState bytes:
//
//   controller --KratePresetRequestState {requestId}-------------> processor
//   controller <--KratePresetStateBytes  {requestId, state}------- processor
//
// The reply usually arrives inside sendMessage(), but the VST3 spec does not
// promise that; PresetManager keeps the save pending until it does.
//
// Load: the bytes reach the processor's setState by one message, the controller
// mirrors them through its own parser, then the host is told once
// (restartComponent(kParamValuesChanged) + setDirty). No per-parameter
// performEdit replay, which would apply the preset a second time through
// processParameterChanges (report F5, ruling R3):
//
//   controller --KratePresetLoadState {state}--------------------> processor
//
// Wiring per plugin:
//   Controller::initialize: presetManager_->setStateRequester(
//       [this](std::uint32_t id) { return requestProcessorState(*this, id); });
//   Controller::notify:     if (forwardStateBytes(message, *presetManager_)) return kResultOk;
//   load provider:          return loadPresetStateSinglePath(*this, stream, <mirror>);
//   Processor::notify:      tresult r; if (handlePresetStateMessage(*this, message, r)) return r;
// ==============================================================================

#include "pluginterfaces/base/funknown.h"

#include <cstddef>
#include <cstdint>
#include <functional>

namespace Steinberg {
class IBStream;  // NOLINT(cppcoreguidelines-virtual-class-destructor): SDK interface, refcounted
}

namespace Steinberg::Vst {
class Component;
class EditController;
class IMessage;  // NOLINT(cppcoreguidelines-virtual-class-destructor): SDK interface, refcounted
}

namespace Krate::Plugins {

class PresetManager;

inline constexpr const char* kPresetRequestStateMsgId = "KratePresetRequestState";
inline constexpr const char* kPresetStateBytesMsgId = "KratePresetStateBytes";
inline constexpr const char* kPresetLoadStateMsgId = "KratePresetLoadState";
inline constexpr const char* kPresetRequestIdAttr = "requestId";
inline constexpr const char* kPresetStateAttr = "state";
inline constexpr const char* kPresetLoadKindAttr = "loadKind";
inline constexpr const char* kPresetLoadArgAttr = "loadArg";

/// The largest component state a preset file may carry: the browser refuses to save a larger one and refuses to load
/// one (PresetManager, loadPresetStateSinglePath, the processor's load handler), so it never writes a file it cannot
/// load, and a corrupt multi-GB Comp chunk is never read into memory. Host getState / setState stay uncapped (the
/// host is trusted). Every fixed-layout state is at most ~20 KB (largest factory preset 2026-11-30: Disrumpo, 19 KB).
/// Innexus is the only unbounded one: getState writes every residual frame of the analysed sample, 69 B per 512-sample
/// hop (16 bands x 4 B + total energy 4 B + transient flag 1 B), ~6.5 KB/s at 48 kHz, so 16 MiB is ~43 min of audio
/// at 48 kHz (~22 min at 96 kHz). A longer analysis is saved with the project but not as a preset.
inline constexpr std::size_t kMaxPresetStateBytes = std::size_t{16} * 1024 * 1024;

/// What a KratePresetLoadState carries. kFullState is a whole component state, applied by setState. Any other kind is
/// a plugin's sub-preset (Ruinae arp-only, Membrum kit / pad preset), applied by the SubPresetLoader the processor
/// passes to handlePresetStateMessage; @c arg is the plugin's own (Membrum: the target pad).
struct PresetLoadKind {
    static constexpr std::int64_t kFullState = 0;
    std::int64_t kind = kFullState;
    std::int64_t arg = 0;
};

/// Processor side: applies a sub-preset of @p kind (never kFullState) on the message thread.
using SubPresetLoader =
    std::function<Steinberg::tresult(std::int64_t kind, std::int64_t arg, Steinberg::IBStream* state)>;

inline constexpr const char* kPresetSaveKindAttr = "saveKind";
inline constexpr const char* kPresetSaveArgAttr = "saveArg";

/// What a KratePresetRequestState asks for, symmetric to PresetLoadKind. kFullState is the processor's getState.
/// Any other kind is a plugin's sub-preset (Membrum kit preset: arg = the UI mode; pad preset: arg = the pad), which
/// the processor writes itself through the SubPresetWriter it passes to handlePresetStateMessage: the controller
/// only stores the reply, never writes a state of its own.
struct PresetSaveKind {
    static constexpr std::int64_t kFullState = 0;
    std::int64_t kind = kFullState;
    std::int64_t arg = 0;
};

/// Processor side: writes the sub-preset of @p kind (never kFullState) into @p out, on the message thread.
using SubPresetWriter =
    std::function<Steinberg::tresult(std::int64_t kind, std::int64_t arg, Steinberg::IBStream* out)>;

/// Controller side: asks the processor for its getState bytes (or, with @p kind, a sub-preset it writes). False when
/// the message could not be sent or the processor refused it; the reply arrives through forwardStateBytes.
bool requestProcessorState(Steinberg::Vst::EditController& controller, std::uint32_t requestId,
                           PresetSaveKind kind = {});

/// Controller side, first thing in notify(): hands a KratePresetStateBytes reply to @p manager.
/// @return true when @p message was such a reply (handled), false for any other message.
bool forwardStateBytes(Steinberg::Vst::IMessage* message, PresetManager& manager);

/// Processor side, first thing in notify(): answers KratePresetRequestState with getState's bytes (a sub-preset kind:
/// with @p subPresetWriter's) and applies KratePresetLoadState: a full state through setState (message thread, where
/// hosts call both), a sub-preset through @p subPresetLoader. A sub-preset kind with no loader / writer is refused.
/// @return true when @p message was one of the two (@p result then holds the answer for notify), false otherwise.
bool handlePresetStateMessage(Steinberg::Vst::Component& processor, Steinberg::Vst::IMessage* message,
                              Steinberg::tresult& result, const SubPresetLoader& subPresetLoader = {},
                              const SubPresetWriter& subPresetWriter = {});

/// The plugin's controller parser for a component state (usually its setComponentState).
using StateMirror = std::function<Steinberg::tresult(Steinberg::IBStream*)>;

/// Controller side, the preset browser's load: sends @p state to the processor (setState, or the sub-preset loader for
/// a @p kind other than kFullState), mirrors the same bytes through @p mirror, then calls
/// restartComponent(kParamValuesChanged) and setDirty(true) on the host's handler. Nothing is mirrored or announced
/// when the processor refuses the state.
/// @return true when the processor and the mirror both accepted the state.
bool loadPresetStateSinglePath(Steinberg::Vst::EditController& controller, Steinberg::IBStream* state,
                               const StateMirror& mirror, PresetLoadKind kind = {});

}  // namespace Krate::Plugins
