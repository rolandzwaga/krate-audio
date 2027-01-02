// ==============================================================================
// Seraphis - Audio Processor implementation
// ==============================================================================
// Phase 8 scaffold. initialize()/terminate() own the two heap-allocated DSP
// components; every other override is filled in by a later, test-first task
// (each is marked with the task that owns it).
// ==============================================================================

#include "processor/processor.h"

#include "engine/seraphis_engine_config.h"
#include "parameters/dropdown_mappings.h"
#include "parameters/component_state.h"
#include "plugin_ids.h"

// Phase 11 C-5 (plan 6.1, T010). THE ONE HEADER UNDER src/ui/ THE PROCESSOR MAY
// SEE, and it is deliberate rather than a boundary violation: edit_message.h
// declares a POD plus two constexpr strings, includes only <cstdint>, and names
// no VSTGUI type. It is the WIRE FORMAT, shared by both sides - the same
// sanctioned shared-POD exception as processor/cloud_frame.h in the other
// direction.
#include "ui/edit_message.h"

#include "preset/preset_state_transport.h"  // preset save request / browser load (notify)

#include "pluginterfaces/vst/ivstevents.h"            // IEventList / Vst::Event (FR-025, FR-031)
#include "pluginterfaces/vst/ivstparameterchanges.h"  // IParameterChanges/IParamValueQueue

// Phase 11 FR-011 (plan 5.2): DataExchangeHandler's definition. processor.h
// only forward-declares it, so this is the ONE translation unit that sees it.
#include "public.sdk/source/vst/utility/dataexchange.h"

// Phase 11 C-5 (T010). The DEFINITION site of detail::isNaN (:54) /
// detail::isInf (:175) - the bit-pattern finiteness tests applyEditMessage()
// screens EditMessage::a / ::b with. std::isnan is NOT usable: the macOS leg
// builds with -ffast-math, under which it is optimised away.
#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/scoped_denormal_mode.h>

#include <algorithm>
#include <atomic>
#include <bit>  // block-rate T5.4: std::bit_ceil (the send FIFO capacity)
#include <cassert>
#include <chrono>  // Phase 10 FR-041 clause 1: the effects-stage scoped timer
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>      // Phase 11 C-2: memset/memcpy of the CloudFrame payload
#include <limits>       // std::numeric_limits (nextCut()'s "no cut")
#include <type_traits>  // std::is_trivially_copyable_v (the CloudFrame memset guard)
#include <utility>      // std::cmp_greater (C++20 mixed-sign integer comparison)

namespace Seraphis {

using namespace Steinberg;

// ==============================================================================
// FR-031 velocity mapping (plan 1.3 C-3, 3.2)
// ==============================================================================
// Declared and defined at NAMESPACE scope, deliberately NOT in an anonymous
// namespace: SC-022 clause 6 asserts the upper clamp ("127, not 128") and that
// has no behavioural proxy anywhere in the chain - SeraphisEngine::dispatch
// computes `static_cast<float>(e.velocity) / 127.0f` (seraphis_engine.h:1137)
// and SeraphisVoice::noteOn clamps that to [0, 1] (seraphis_voice.h:527), so a
// mapped 128 and a mapped 127 render bit-identical audio. The test TU declares
// this prototype itself and calls it directly.
//
// The `+ 0.5f` rounding and the FLOOR OF 1 are load-bearing, not stylistic: a
// truncating uint8(velocity * 127.0f) turns a legal velocity of 0.003 into 0,
// which SeraphisEngine::noteOn maps to noteOff (seraphis_engine.h:374-377) - a
// note-on that releases.
//
// Only ever reached with `velocity > 0.0f`, so a NaN velocity (for which that
// test is false) never gets here; +inf clamps to 127.
//
// NOLINTBEGIN(misc-use-internal-linkage) -- external linkage is REQUIRED, not an
// oversight: tests/unit/midi_event_test.cpp:46 re-declares this prototype and
// calls Seraphis::mapNoteOnVelocity directly (:361-368) to assert the clamp.
// Internal linkage (static / anonymous namespace) would make that an unresolved
// external at link time.
[[nodiscard]] std::uint8_t mapNoteOnVelocity(float velocity) noexcept;

[[nodiscard]] std::uint8_t mapNoteOnVelocity(float velocity) noexcept {
    return static_cast<std::uint8_t>(std::clamp(velocity * 127.0f + 0.5f, 1.0f, 127.0f));
}
// NOLINTEND(misc-use-internal-linkage)

namespace {

/// Phase 11.5 Step 0. Close one decomposition timer region: add the elapsed ns
/// since `start` into `slot` and return a fresh start point for the next
/// region. Only ever called behind the processDecompInstrumented_ gate, so no
/// shipping path reaches the clock read (Constitution II).
[[nodiscard]] std::chrono::steady_clock::time_point decompLap(
    double& slot, std::chrono::steady_clock::time_point start) noexcept {
    const auto now = std::chrono::steady_clock::now();
    slot += std::chrono::duration<double, std::nano>(now - start).count();
    return now;
}

/// FR-031's translation table, in whole:
///
///   kNoteOnEvent  + velocity >  0  -> noteOn(pitch, mapNoteOnVelocity(v))
///   kNoteOnEvent  + velocity <= 0  -> noteOff(pitch)
///   kNoteOffEvent                  -> noteOff(pitch)
///   anything else                  -> ignored
///
/// The velocity-0 branch is redundant with the engine's own guard
/// (seraphis_engine.h:374-377) and is written explicitly anyway, so SC-022
/// clause 2 tests THIS WRAPPER's behaviour rather than the engine's.
///
/// Pitch is range-guarded before the uint8_t cast: Event::noteOn.pitch is an
/// int16 and a host is free to put anything in it.
void dispatchEvent(Krate::DSP::SeraphisEngine& engine, const Vst::Event& event) noexcept {
    if (event.type == Vst::Event::kNoteOnEvent) {
        const int16 pitch = event.noteOn.pitch;
        if (pitch < 0 || pitch > 127) {
            return;
        }
        const auto note = static_cast<std::uint8_t>(pitch);
        if (event.noteOn.velocity > 0.0f) {
            engine.noteOn(note, mapNoteOnVelocity(event.noteOn.velocity));  // :370
        } else {
            engine.noteOff(note);  // :415
        }
        return;
    }
    if (event.type == Vst::Event::kNoteOffEvent) {
        const int16 pitch = event.noteOff.pitch;
        if (pitch < 0 || pitch > 127) {
            return;
        }
        engine.noteOff(static_cast<std::uint8_t>(pitch));
    }
    // Every other event type (controller, poly-pressure, data, ...) is ignored:
    // Phase 8's whole note surface is the event-input bus (FR-019).
}

// ==============================================================================
// FR-042 / spec C-6: the route table (plan 3.2)
// ==============================================================================
// This switch is the ONE transcription of C-6's *Route* column. markDirty() is
// its only consumer, so the classification cannot be restated - and
// desynchronised - at three call sites.
//
//   VP    -> SeraphisVoiceParams broadcast          (37 IDs)
//   MB    -> SeraphisMacroMatrix::setTargetBase     (27 IDs)
//   AE    -> applyAetherParams                      (10 IDs)
//   CFG   -> configure-time spectral slots          ( 5 IDs)
//   ENG   -> a direct SeraphisEngine setter         ( 5 IDs, own trackers)
//   FX    -> pushEffectsParams() / the send stage   (15 IDs, own trackers)
//   Local -> consumed inside the processor          ( 8 IDs)
enum class Route : std::uint8_t { VP, MB, AE, CFG, ENG, FX, Local };

[[nodiscard]] constexpr Route routeOf(Vst::ParamID id) noexcept {
    switch (id) {
        // --- Global (0-99) ---------------------------------------------------
        case kPolyphonyId:
        case kSoftLimitId:
        case kSeedId:
            return Route::ENG;

        // --- Harmonic Cloud (200-399) ---------------------------------------
        case kCloudRichnessId:
        case kCloudInharmonicityId:
        case kCloudTiltId:
        case kCloudMutationId:
        case kCloudGravityId:
        case kCloudDriftDepthId:
        case kCloudStereoSpreadId:
        case kCloudAttackId:
            return Route::MB;
        case kCloudDriftSmoothnessId:
        case kCloudDecayId:
        case kCloudEnvOffsetSpreadId:
            return Route::VP;

        // --- Spectral Morph (400-599) ---------------------------------------
        case kMorphEntropyId:
        case kMorphPositionId:
            return Route::MB;
        case kMorphBloomId:
        case kMorphTravelModeId:
        case kMorphTravelRateId:
        case kMorphWaypointIntervalId:
            return Route::VP;
        case kMorphStateCountId:
        case kMorphState0Id:
        case kMorphState1Id:
        case kMorphState2Id:
        case kMorphState3Id:
            return Route::CFG;

        // --- Life Modulators + Voice Envelope (600-799) ----------------------
        case kLifeSpatialDepthId:
        case kLifeVoiceWidthId:
        case kEnvStage0MsId:
        case kEnvStage1MsId:
        case kEnvReleaseMsId:
            return Route::MB;
        case kLifeSpatialRateId:
        case kLifeSpatialCouplingId:
        case kLifeSpatialGrowthId:
        case kEnvModeId:
        case kEnvGrowthDurationId:
            return Route::VP;

        // --- Continuous Body (800-999) --------------------------------------
        case kBodyDampingId:
            return Route::MB;
        case kBodyMaterialId:
        case kBodyResonanceId:
        case kBodyKeyTrackingId:
        case kBodyDriveId:
        case kBodyMixId:
        case kBodyCloudMixId:
        case kBodyCloudDecayId:
        case kBodyCloudSizeId:
        case kBodyCloudDampingId:
        case kBodyWidthId:
        case kBodyInputAgcId:
        case kBodyResonatorBypassId:
            return Route::VP;

        // --- Granular Atmosphere (1000-1199) --------------------------------
        case kAtmosLevelId:
        case kAtmosBlurId:
        case kAtmosDriftDepthId:
            return Route::MB;
        case kAtmosFreezeId:
            return Route::ENG;
        case kAtmosDensityId:
        case kAtmosGrainSecondsId:
        case kAtmosPanSpreadId:
        case kAtmosDecorrelationId:
        case kAtmosFreezeMixId:
        case kAtmosDriftSmoothnessId:
        case kAtmosDriftRangeId:
        case kAtmosJitterId:
        case kAtmosPositionId:
        case kAtmosPositionSpreadId:
        case kAtmosPitchId:
        case kAtmosPitchSpreadId:
        case kAtmosGrainEnvelopeId:
            return Route::VP;

        // --- Aether Space (1200-1399) ---------------------------------------
        case kAetherMixId:
        case kAetherSizeId:
        case kAetherShimmerOctaveId:
        case kAetherShimmerFifthId:
        case kAetherBloomSendId:
        case kAetherSizeBreathDepthId:
        case kAetherTideDepthId:
        case kAetherWidthId:
            return Route::MB;
        case kAetherDensityId:
        case kAetherDecayId:
        case kAetherFreezeId:
        case kAetherDimensionalityId:
        case kAetherDampingId:
        case kAetherPreDelayId:
        case kAetherModDepthId:
        case kAetherModSmoothnessId:
        case kAetherBloomDecayId:
        case kAetherSpectralDiffusionId:
            return Route::AE;

        // --- Effects (1400-1443) --------------------------------------------
        // ID 1400 is ENG and is listed EXPLICITLY, not left to the default arm.
        // Its target is a SeraphisEngine setter, so C-6's Route column says ENG;
        // the default below returns Route::Local, which would classify it wrongly
        // the moment anything distinguishes the two. Today markDirty()'s ENG and
        // Local arms share one `break;`, so the mistake would be invisible - which
        // is exactly why the case is written now rather than when it starts to
        // matter.
        case kFxSaturationId:
            return Route::ENG;
        case kFxDelayMixId:
        case kFxDelayTimeId:
        case kFxDelaySpreadId:
        case kFxDelaySpreadDirectionId:
        case kFxDelayFeedbackId:
        case kFxDelayTiltId:
        case kFxDelayDiffusionId:
        case kFxDelayWidthId:
        case kFxDelaySyncId:
        case kFxDelaySyncNoteId:
        case kFxSpectralFreezeId:
        case kFxWidthId:
        case kFxWanderDepthId:
        case kFxWanderRateId:
        case kFxAzimuthDepthId:
            return Route::FX;

        // --- Processor-local: 0, 100-104, 405, 406 --------------------------
        default:
            return Route::Local;
    }
}

/// IDs 409-412 -> slot 0..3. Only ever called for a `CFG` slot ID.
[[nodiscard]] constexpr int spectralSlotIndexOf(Vst::ParamID id) noexcept {
    const auto raw = static_cast<int>(id) - static_cast<int>(kMorphState0Id);
    return std::clamp(raw, 0, 3);
}

/// Clamp into [0, kSpectralStateCount). The pack handler already clamps, so this
/// is the belt to its braces: a corrupt state stream must never index past the
/// factory table.
[[nodiscard]] constexpr std::size_t clampFactoryIndex(int stateId) noexcept {
    const int hi = static_cast<int>(Krate::DSP::kSpectralStateCount) - 1;
    return static_cast<std::size_t>(std::clamp(stateId, 0, hi));
}

/// Clamp into [0, kSeedValues.size()). C-10's table is the only seed source.
[[nodiscard]] constexpr std::size_t clampSeedIndex(int index) noexcept {
    const int hi = static_cast<int>(kSeedValues.size()) - 1;
    return static_cast<std::size_t>(std::clamp(index, 0, hi));
}

/// Clamp into [0, kSyncNoteBeats.size()).
[[nodiscard]] constexpr std::size_t clampSyncNoteIndex(int index) noexcept {
    const int hi = static_cast<int>(kSyncNoteBeats.size()) - 1;
    return static_cast<std::size_t>(std::clamp(index, 0, hi));
}

/// FR-056 / C-3 amendment 2. The change threshold on the DERIVED travel rate:
/// 0.1 % of kMinTravelRate (spectral_morph_engine.h:101), i.e. ~1.67e-6. Far
/// below any audible change in a 600-second journey, and ~10x above the float
/// noise of the division (values <= 1.0, relative error ~1e-7).
inline constexpr float kSyncedRateEpsilon =
    Krate::DSP::SpectralMorphEngine::kMinTravelRate * 1.0e-3f;

/// FR-041b. The ten factory states, evaluated ONCE (in the constructor).
/// makeFactoryState() is documented "Deterministic and stateless"
/// (spectral_state.h:349-351), so this table is exactly what a per-change call
/// would have produced - at ~200 std::pow/std::exp per entry, paid once.
static_assert(Krate::DSP::kSpectralStateCount == 10,
              "FR-041b: factoryStates_ is sized by kSpectralStateCount in processor.h; "
              "an eleventh factory state must widen BOTH tables together, or the table "
              "silently drops it");

// SC-023 clause 6 / clause 7(d) NEGATIVE-CONTROL SEAM (see processor.h's
// setSurfacePushDisabledForTest banner for why this is a runtime pair rather
// than the compile-time switch plan 7.13 words it as). Both default to false,
// no shipping path writes them, and the only readers are setState()'s
// requestPushAllSurfaces() call and setupProcessing()'s pushAllSurfaces() call.
// std::atomic, because the test thread writes them while a prepared processor
// may still be reachable from another thread; relaxed, because they order
// nothing.
// Mutability is the whole point of the seam, per the banner above.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
std::atomic<bool> gDisablePresetLoadPush{false};
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
std::atomic<bool> gDisableRepreparePush{false};

[[nodiscard]] std::array<Krate::DSP::SpectralState, Krate::DSP::kSpectralStateCount>
makeFactoryStateTable() {
    std::array<Krate::DSP::SpectralState, Krate::DSP::kSpectralStateCount> table{};
    for (std::size_t i = 0; i < table.size(); ++i) {
        table[i] = Krate::DSP::makeFactoryState(static_cast<Krate::DSP::SpectralStateId>(i));
    }
    return table;
}

// ==============================================================================
// FR-050. The five macro knobs -> SeraphisMacroMatrix::setMacros (plan 3.5.5)
// ==============================================================================

/// Krate::DSP::SeraphisMacroValues is a plain aggregate of five floats with no
/// operator== declared and none defaulted (seraphis_macro_matrix.h:122-128), and
/// C++20 does NOT synthesise == for such an aggregate - `m != lastPushedMacros_`
/// does not compile. Defaulting == in the DSP struct would touch a FIFTH dsp/
/// file, which FR-071 restricts to four, so the compare is field by field and it
/// lives in THIS TU.
[[nodiscard]] bool macrosEqual(const Krate::DSP::SeraphisMacroValues& a,
                               const Krate::DSP::SeraphisMacroValues& b) noexcept {
    return a.dream == b.dream && a.bloom == b.bloom && a.dissolve == b.dissolve
           && a.gravity == b.gravity && a.entropy == b.entropy;
}

/// FR-050. The five knobs as the CLASS-(b) SMOOTHERS currently hold them - never
/// straight off macroParams_.
///
/// IDs 100-104 are class (b) (FR-059): they reach BodyDamping,
/// AetherSizeBreathDepth and AetherDimensionalityTideDepth, which are themselves
/// class (b), so smoothing the five knobs is what covers every macro row
/// uniformly. Reading the atomics here would deliver the full step on the chunk
/// the host moved the knob and defeat that.
///
/// The array order is SeraphisMacro's: Dream, Bloom, Dissolve, Gravity, Entropy
/// (processor.h's macroSm_ banner states the same order).
[[nodiscard]] Krate::DSP::SeraphisMacroValues readSmoothedMacros(
    const std::array<Krate::DSP::GridDeliveredValue, 5>& smoothers) noexcept {
    return Krate::DSP::SeraphisMacroValues{.dream = smoothers[0].cellEnd(),
                                           .bloom = smoothers[1].cellEnd(),
                                           .dissolve = smoothers[2].cellEnd(),
                                           .gravity = smoothers[3].cellEnd(),
                                           .entropy = smoothers[4].cellEnd()};
}

// ==============================================================================
// Phase 11 FR-034a (plan 6.4) - the [partials] block
// ==============================================================================
// The block's format (64 pans, then the two 64-bit masks) lives in
// parameters/component_state.h (readPartialOverrides / writeComponentState).
// The atomics are the same ones the C-5 edit channel writes (plan 6.2 kinds 2
// and 3) and the audio thread reads under partialOverridesPending_'s
// release/acquire handshake; `relaxed` is correct for exactly that reason.

static_assert(Krate::DSP::HarmonicCloud::kMaxPartials == 64,
              "FR-034a: the [partials] block is 64 pan floats + two 64-bit masks = 272 "
              "bytes; a wider cloud changes the block and needs a spec amendment");

// ==============================================================================
// Block-rate design 2.3 (T3.11) - getState's pending-value lay-on
// ==============================================================================
// One pending host value laid onto ONE pack of a state image: the image's pack
// goes into a local Params, the parameter's own handler (the taper onParam()
// uses) writes the value there, and the pack comes back out. The live packs
// and their dirty generations are never touched.
template <class Params, class State>
void layPendingOnPack(State& state, Vst::ParamID id, double normalized,
                      void (*apply)(const State&, Params&),
                      void (*handle)(Params&, Vst::ParamID, Vst::ParamValue),
                      State (*to)(const Params&)) {
    Params local;
    apply(state, local);
    handle(local, id, normalized);
    state = to(local);
}

// The same range ladder as Processor::routeParam(); an ID outside every shipped
// range is ignored there and here.
void layPendingValue(ComponentState& image, Vst::ParamID id, double normalized) {
    if (id < kGlobalParamRangeEnd) {
        layPendingOnPack<GlobalParams>(image.global, id, normalized, applyGlobalState,
                                       handleGlobalParamChange, toGlobalState);
    } else if (id < kMacroParamRangeEnd) {
        layPendingOnPack<MacroParams>(image.macro, id, normalized, applyMacroState,
                                      handleMacroParamChange, toMacroState);
    } else if (id < kCloudParamRangeEnd) {
        layPendingOnPack<CloudParams>(image.cloud, id, normalized, applyCloudState,
                                      handleCloudParamChange, toCloudState);
    } else if (id < kMorphParamRangeEnd) {
        layPendingOnPack<MorphParams>(image.morph, id, normalized, applyMorphState,
                                      handleMorphParamChange, toMorphState);
    } else if (id < kLifeModParamRangeEnd) {
        layPendingOnPack<LifeModParams>(image.life, id, normalized, applyLifeModState,
                                        handleLifeModParamChange, toLifeModState);
    } else if (id < kBodyParamRangeEnd) {
        layPendingOnPack<BodyParams>(image.body, id, normalized, applyBodyState,
                                     handleBodyParamChange, toBodyState);
    } else if (id < kAtmosParamRangeEnd) {
        layPendingOnPack<AtmosphereParams>(image.atmosphere, id, normalized,
                                           applyAtmosphereState, handleAtmosphereParamChange,
                                           toAtmosphereState);
    } else if (id < kAetherParamRangeEnd) {
        layPendingOnPack<AetherParams>(image.aether, id, normalized, applyAetherState,
                                       handleAetherParamChange, toAetherState);
    } else if (id < kEffectsParamRangeEnd) {
        layPendingOnPack<EffectsParams>(image.effects, id, normalized, applyEffectsState,
                                        handleEffectsParamChange, toEffectsState);
    }
}

}  // namespace

Processor::Processor() {
    setControllerClass(kControllerUID);

    // FR-041b. The factory table is built HERE, not in setupProcessing(): it needs
    // no sample rate, and deferring it would leave a window - construction through
    // the host's first prepare - in which getState() would serialize four VALID,
    // EMPTY payloads. It is immutable from this point on, which is what lets both
    // threads read it without synchronisation (plan 3.7).
    factoryStates_ = makeFactoryStateTable();

    // The audio-thread-owned live slots start at C-6's registered slot defaults,
    // so applySpectralStates() can never hand SpectralMorphEngine::setState a
    // default-constructed (all-zero, invalid) payload. lastPushedSlotStateId_
    // stays at its -1 sentinel, so the first push of even a DEFAULT slot value
    // still refreshes - which costs one 540 B copy and keeps the tracker honest.
    for (std::size_t s = 0; s < spectralSlots_.size(); ++s) {
        spectralSlots_[s] = factoryStates_[clampFactoryIndex(kMorphSlotDefaultIndices[s])];
    }

    // Phase 11 plan 6.2a. The MESSAGE-THREAD mirror starts on exactly the same
    // four states, so a kind-7 BlendBegin or a kind-1 edit that arrives before
    // the host has ever moved a dropdown authors from the registered defaults
    // rather than from a default-constructed (all-zero) payload. The companion
    // tracker records what each entry was seeded from, so
    // syncAuthoringMirrorFromDropdowns() does not re-seed until a dropdown
    // actually moves and silently discard an edit.
    for (std::size_t s = 0; s < spectralSlotsAuthoring_.size(); ++s) {
        spectralSlotsAuthoring_[s] = spectralSlots_[s];
        lastAuthoredSlotStateId_[s] = kMorphSlotDefaultIndices[s];
    }
}

Processor::~Processor() = default;

void Processor::setSurfacePushDisabledForTest(bool onPresetLoad, bool onReprepare) noexcept {
    gDisablePresetLoadPush.store(onPresetLoad, std::memory_order_relaxed);
    gDisableRepreparePush.store(onReprepare, std::memory_order_relaxed);
}

tresult PLUGIN_API Processor::initialize(FUnknown* context) {
    const tresult result = AudioEffect::initialize(context);
    if (result != kResultOk) {
        return result;
    }

    // FR-020: instrument shape - one event input, one stereo audio output.
    // There is deliberately NO addAudioInput(): Seraphis takes no audio in, and
    // an auxiliary input bus would also make the AU wrapper create an IO element
    // that au-info.plist's "Inputs 0 / Outputs 2" does not declare (-10875).
    // Model: plugins/membrum/src/processor/processor.cpp:117, 120.
    // Anti-model: plugins/ruinae/src/processor/processor.cpp:56.
    addEventInput(STR16("Event In"));
    addAudioOutput(STR16("Main Out"), Vst::SpeakerArr::kStereo);

    // FR-022: heap, non-RT, exactly once.
    engine_ = std::make_unique<Krate::DSP::SeraphisEngine>();
    reverb_ = std::make_unique<Krate::DSP::AetherReverb>();

    // Block-rate step 3 (T3.11, design 2.3): the automation policy of every ID,
    // from ONE source of truth - the register*Params functions the controller
    // runs (controller.cpp), read here off the audio thread. An ID registered
    // with stepCount > 0 (a list, a toggle, a seed) is Discrete; every other ID
    // is Continuous. policyOf() only indexes the table, so process() allocates
    // nothing.
    {
        Vst::ParameterContainer registered;
        registerGlobalParams(registered);
        registerMacroParams(registered);
        registerCloudParams(registered);
        registerMorphParams(registered);
        registerLifeModParams(registered);
        registerBodyParams(registered);
        registerAtmosphereParams(registered);
        registerAetherParams(registered);
        registerEffectsParams(registered);
        discreteIds_.reset();
        for (int32 i = 0; i < registered.getParameterCount(); ++i) {
            const Vst::Parameter* p = registered.getParameterByIndex(i);
            if (p == nullptr) {
                continue;
            }
            const Vst::ParameterInfo& info = p->getInfo();
            if (info.stepCount > 0 && info.id < kEffectsParamRangeEnd) {
                discreteIds_.set(info.id);
            }
        }
    }

    return kResultOk;
}

tresult PLUGIN_API Processor::terminate() {
    // `= nullptr`, not `.reset()`: both pointees expose their own reset() member,
    // so `engine_.reset()` reads as "reset the engine's DSP state" when it in
    // fact DESTROYS the engine (readability-ambiguous-smartptr-reset-call).
    // Assignment says the intended thing unambiguously and is identical in effect.
    engine_ = nullptr;
    reverb_ = nullptr;
    return AudioEffect::terminate();
}

// FR-021. The base AudioEffect::setBusArrangements accepts whatever the host
// proposes, so it is overridden here with three rejections, each guarding a
// distinct failure:
//   (a) no audio input bus exists to arrange;
//   (b) EXACTLY one output bus exists - accepting numOuts == 2 would let a host
//       successfully negotiate a bus that does not exist. (The model rejects
//       numOuts > kMaxOutputBuses at plugins/membrum/src/processor/processor.cpp:
//       1058-1059 because Membrum has 16 buses; Seraphis has one.)
//   (c) the render path reads channelBuffers32[0] and [1] unconditionally, so
//       accepting a mono arrangement is an out-of-bounds read on the audio
//       thread (the model's own rationale, membrum processor.cpp:1044-1049).
// The rejection is NOT the guard: a host may ignore kResultFalse and still
// present a mono bus, so process() carries an independent
// data.outputs[0].numChannels < 2 early-out (added by T018).
tresult PLUGIN_API Processor::setBusArrangements(
    Vst::SpeakerArrangement* /*inputs*/, int32 numIns,
    Vst::SpeakerArrangement* outputs, int32 numOuts) {
    if (numIns != 0) {
        return kResultFalse;
    }
    if (numOuts != 1) {
        return kResultFalse;
    }
    if (outputs == nullptr || outputs[0] != Vst::SpeakerArr::kStereo) {
        return kResultFalse;
    }
    return kResultTrue;
}

// FR-023 / FR-028 / FR-053, in exactly the order FR-023 lists.
tresult PLUGIN_API Processor::setupProcessing(Vst::ProcessSetup& setup) {
    // 0. Out-of-order host calls - setupProcessing() before initialize(), or
    //    after terminate() - are exactly what pluginval strictness 5 probes.
    //    Returning here leaves prepared_ false, so process()'s readiness guard
    //    still fires and getLatencySamples() still reports 0 (no reverb_).
    //    There is deliberately NO MXCSR/denormal call in this function: the
    //    flush-to-zero mode is PER-THREAD, and setupProcessing() runs on the
    //    host's setup thread, never the audio thread. Setting it here would
    //    never reach the render (plugins/membrum/src/processor/processor.cpp:
    //    1073-1075); ScopedDenormalMode inside process() is the real guard.
    if (engine_ == nullptr || reverb_ == nullptr) {
        return AudioEffect::setupProcessing(setup);
    }

    sampleRate_ = setup.sampleRate;

    // 1. The block bound is the CONSTANT 2048 (seraphis_engine_config.h:40),
    //    never setup.maxSamplesPerBlock: FR-026's slice loop and FR-028's
    //    scratch must not change shape when a host renegotiates its block size.
    const std::size_t bound = kMaxBlockSamples;

    // 2. Polyphony is seeded FROM THE PARAMETER - setState() may legally
    //    precede setupProcessing() - through the ONE clamping conversion
    //    (parameters/global_params.h:62), never a bare cast.
    const std::size_t poly =
        clampPolyphony(globalParams_.polyphony.load(std::memory_order_relaxed));

    // 3. The two prepares. Both are non-RT and allocate; this is the only place
    //    either is called.
    engine_->prepare(sampleRate_, makeSeraphisEngineConfig(poly, kEngineSeed, bound));
    reverb_->prepare(sampleRate_, makeSeraphisReverbConfig(bound));

    // DEBUG-ONLY: the two components must have adopted the SAME rate. Neither
    // exposes a sample-rate getter, so the agreement is asserted on the one
    // input that decides it: AetherReverb::prepare clamps into
    // [kMinSampleRate, kMaxSampleRate] (aether_reverb.h:1615-1616) while
    // SeraphisEngine::prepare only floors at 1.0 (seraphis_engine.h:202). Inside
    // that window - and only inside it - both adopt sampleRate_ verbatim.
    assert(sampleRate_ >= static_cast<double>(Krate::DSP::AetherReverb::kMinSampleRate) &&
           sampleRate_ <= static_cast<double>(Krate::DSP::AetherReverb::kMaxSampleRate) &&
           "engine and reverb adopt different sample rates outside the reverb's clamp window");

    // 3b. FR-047 (plan 3.4). THE shared invalidation sequence, Reprepared arm:
    //     the DSP objects really were re-initialised, so every surface must be
    //     re-pushed on the first process() after this call. It touches no DSP
    //     object of its own - it only resets the lastPushed* trackers - which is
    //     why it is safe here, with the audio thread stopped, AND from
    //     process(). Step 4's polyphony line below is Phase 8's ONE documented
    //     exception to it and must stay AFTER it.
    if (!gDisableRepreparePush.load(std::memory_order_relaxed)) {
        pushAllSurfaces(SurfaceInvalidation::Reprepared);
    }

    // 3c. FR-041b (plan 3.7). The live slots are re-seeded FROM THE CURRENT
    //     ATOMICS, never from the registered defaults: setState() may legally
    //     precede setupProcessing(), and a defaults-seeding prepare would
    //     silently overwrite a preset that had already been loaded with nothing
    //     ever re-deriving it (refreshSpectralSlotFromFactory() runs only on a
    //     CFG parameter change). Reading the atomics makes the two orders
    //     converge on the same result. factoryStates_ is NOT rebuilt - it was
    //     built in the constructor and is immutable.
    for (std::size_t s = 0; s < spectralSlots_.size(); ++s) {
        const int stateId = morphParams_.slot[s].load(std::memory_order_relaxed);
        spectralSlots_[s] = factoryStates_[clampFactoryIndex(stateId)];
        lastPushedSlotStateId_[s] = stateId;
    }

    // 4. Seed the push trackers with what prepare() ACTUALLY delivered - read
    //    back from the engine, not from `poly`, so the tracker records the
    //    engine's own clamp (seraphis_engine.h:665). NEVER 8, and never a
    //    force-push sentinel: prepare() already installed this voice count, so
    //    the first process() must NOT re-call setPolyphony(), which would
    //    re-arm sumGain_ (seraphis_engine.h:349) on every host prepare.
    lastPushedPolyphony_ = engine_->getPolyphony();
    lastPushedSoftLimit_ = globalParams_.softLimit.load(std::memory_order_relaxed);

    // KNOWN RESIDUAL (plan §8.3), recorded rather than hidden: when the composed
    // amount below is 0, this push RAMPS instead of snapping. SeraphisEngine::
    // prepare() sets satL_/satR_.setSaturation(kOutputSaturation) BEFORE
    // satL_.prepare() precisely so the saturator's smoothers are snapped
    // (seraphis_engine.h:225-231); this setter necessarily runs AFTER prepare()
    // - calling it before is useless, because prepare() re-applies
    // kOutputSaturation unconditionally - and post-prepare
    // TapeSaturator::setSaturation takes the ramping branch
    // (tape_saturator.h:248-252). Effect: the first kDefaultSmoothingMs = 5.0f
    // of the render carries a decaying <= 0.15 tanh/linear blend that should
    // have been 0. Removing it requires threading outputSaturation through
    // SeraphisEngineConfig - a dsp/ change the phase scope forbids.
    //
    // PHASE 10 D-2 / FR-021: WRITER 1 OF THE SINGLE WRITER, in the SAME COMPOSED
    // FORM pushEffectsParams() uses - ID 2 (kSoftLimitId) is the GATE, ID 1400
    // (kFxSaturationId) is the AMOUNT that gate passes. Pushing the literal
    // kOutputSaturation here instead would install 0.15 on a prepare whose
    // ID 1400 says 0.8, and the render would only converge on the first
    // process(). At the C-6 defaults the two forms are bit-identical: soft is
    // true and kFxSaturationDefault IS SeraphisEngine::kOutputSaturation
    // (effects_params.h:104).
    const float saturationAmount =
        lastPushedSoftLimit_ ? effectsParams_.saturation.load(std::memory_order_relaxed)
                             : 0.0f;
    engine_->setOutputSaturation(saturationAmount);
    // FR-045's shape: the VALUE is seeded, the CADENCE COUNTER is not. A
    // re-prepare really did re-initialise the saturator, so leaving the validity
    // flag false makes the first process() after every prepare push exactly once
    // and count it once - the cadence engSoftLimitPushCountForTest() (and
    // SC-007's ENG clause) is asserted against.
    lastPushedSaturation_ = saturationAmount;
    lastPushedSaturationValid_ = false;

    // 5. FR-028: scratch sized ONCE, to the constant - never to the host block.
    dryL_.assign(bound, 0.0f);
    dryR_.assign(bound, 0.0f);
    wetL_.assign(bound, 0.0f);
    wetR_.assign(bound, 0.0f);

    // 5b. Phase 10 FR-041 clause 6 / FR-028. The pre-output-stage tap takes the
    //     SAME constant bound - deliberately NOT setup.maxSamplesPerBlock. A host
    //     block larger than 2048 is legal (the slice loop's own cap at :832 is the
    //     branch it enters), and the tap then holds the FIRST 2048 samples of the
    //     block with preOutTapTruncated_ raised, so a criterion that measured half
    //     a render fails loudly instead of silently.
    preOutTapL_.assign(bound, 0.0f);
    preOutTapR_.assign(bound, 0.0f);
    preOutTapCursor_ = 0;
    preOutTapSize_ = 0;
    preOutTapTruncated_ = false;

    // 5c. Phase 10 C-1 STEP 4 - THE SEND. The three setters run BEFORE
    //     prepare(), and THAT ORDER IS LOAD-BEARING, not stylistic: prepare()
    //     ends in snapParameters() (spectral_delay.h:212, :621), whereas a
    //     post-prepare setDryWetMix() only sets a smoother TARGET (:562-564)
    //     that ramps per sample over 50 ms (:200, :442). Pushed after prepare it
    //     would ramp from kDefaultDryWet = 0.5f (:110) toward 1.0 - ~50 ms of
    //     un-aligned CURRENT-BLOCK dry leaking into the bus, the comb C-2 exists
    //     to prevent (FR-004). Pushed before, prepare()'s own setTarget (:208)
    //     plus snapParameters() snap it to 1.0.
    //     This is the same hazard seraphis_engine.h:331-333 already records for
    //     the saturator.
    spectralDelay_.setFFTSize(Krate::DSP::SpectralDelay::kDefaultFFTSize);  // :408
    spectralDelay_.setDryWetMix(1.0f);                                      // :500
    spectralDelay_.setSpreadCurve(Krate::DSP::SpreadCurve::Logarithmic);    // :448
    spectralDelay_.prepare(sampleRate_, bound);                             // :131

    // 5d. FR-027. THE SEND IS NOT DETERMINISTIC AS PREPARED: its RNG is seeded
    //     from reinterpret_cast<uintptr_t>(this) ^ sampleRate
    //     (spectral_delay.h:223-224), i.e. from an ASLR-dependent address, and
    //     reset() re-draws 2 x numBins stereo phases from it (:279-284). The
    //     shipped kSeedValues table is the ONLY seed source, exactly as it is for
    //     engine_/reverb_.
    //
    //     seedRng THEN reset, which is the order the header itself documents
    //     (:295-296). The reason is NOT that the reverse order leaves stale
    //     ASLR-seeded phases - it does not, seedRng() re-draws them itself
    //     (:297-304) - it is that reset() then re-draws them AGAIN from the
    //     freshly seeded stream, making the post-prepare state a pure function of
    //     the seed. One order, stated once, so pushEffectsParams()' seed-change
    //     burst can be literally the same two calls.
    const std::size_t fxSeedIndex =
        clampSeedIndex(globalParams_.seedIndex.load(std::memory_order_relaxed));
    spectralDelay_.seedRng(kSeedValues[fxSeedIndex]);  // :297
    spectralDelay_.reset();                            // :242
    lastPushedFxSeedIndex_ = static_cast<int>(fxSeedIndex);

    // 5e. The send accumulator (C-2 clause 5, plan section 3.1). assign(), NEVER
    //     resize(): the FIFOs must start ZEROED, because the output side is read
    //     one whole chunk ahead of the first chunk the component ever produces
    //     and resize() would leave whatever the previous prepare left behind in
    //     the low indices of a grown vector.
    //
    //     Block-rate T5.4 (BR-098, BR-215): the chunk follows the rate-scaled
    //     FFT (its hop), and the pre-fill carries a pad so the send's fixed
    //     lateness - SpectralDelay's wet pre-fill (getLatencySamples() - hop)
    //     plus chunk + pad - is the 44.1 kHz 1536 samples (34.83 ms) at every
    //     rate (ruling R14 c: kept, not subtracted). The pad rides the
    //     accumulator's existing pre-fill rather than a ReferenceLatencyPad
    //     (design 2.17): the accumulator already is an exact integer delay.
    //     44.1 kHz: chunk 512, pad 0 (1536 - 1024 - 512).
    fxSendChunk_ = spectralDelay_.getFFTSize() / 2u;
    {
        const std::size_t spectralLateness = spectralDelay_.getLatencySamples() - fxSendChunk_;
        const std::int64_t reference = Krate::DSP::referenceScaledSamples(
            static_cast<double>(Krate::DSP::SpectralDelay::kDefaultFFTSize + kFxSendChunkSamples),
            sampleRate_);
        const std::int64_t pad = reference - static_cast<std::int64_t>(spectralLateness + fxSendChunk_);
        fxSendPad_ = static_cast<std::size_t>(std::max<std::int64_t>(pad, 0));
    }
    assert(fxSendPad_ < fxSendChunk_ && "T5.4: the pad is a remainder below one chunk");
    fxFreezePrimeSamples_ = 2u * static_cast<std::uint64_t>(spectralDelay_.getFFTSize());
    fxFifoCapacity_ = std::bit_ceil(fxSendChunk_ + fxSendPad_ + kMaxBlockSamples);
    fxFifoMask_ = fxFifoCapacity_ - 1u;

    fxInL_.assign(fxFifoCapacity_, 0.0f);
    fxInR_.assign(fxFifoCapacity_, 0.0f);
    fxOutL_.assign(fxFifoCapacity_, 0.0f);
    fxOutR_.assign(fxFifoCapacity_, 0.0f);
    fxChunkL_.assign(fxSendChunk_, 0.0f);
    fxChunkR_.assign(fxSendChunk_, 0.0f);

    // FR-009a's window, in samples at THIS rate - hence a member and not a
    // constant. std::llround, not a truncating cast: the window is a wall-clock
    // quantity and 2000 ms at 44 100 Hz is 88 200 exactly only in real
    // arithmetic.
    fxSendDrainSamples_ = static_cast<std::int64_t>(
        std::llround(static_cast<double>(kFxSendDrainMs) * 0.001 * sampleRate_));

    // SER-028 / SER-037. Both freezes wait for sound; rounded up to whole cells.
    constexpr std::size_t kCell = Krate::DSP::SeraphisEngine::kControlChunkSamples;
    aetherFedCellsNeeded_ =
        (static_cast<std::size_t>(std::llround(kAetherFreezeFedSeconds * sampleRate_)) + kCell - 1u)
        / kCell;
    fxFreezeMaxRiseSamples_ =
        static_cast<std::uint64_t>(std::llround(kFxFreezeMaxRiseSeconds * sampleRate_));
    clearFreezeGates();

    fxSendState_ = FxSendState::Bypassed;
    fxBypassedSamples_ = 0;
    fxLiveSamplesSinceEngage_ = 0;
    fxDrainRemaining_ = 0;
    fxResetDue_ = false;
    fxFifoClearDue_ = false;
    // DELIBERATELY ABOVE kFxSendDrainFloor. A drain that has not yet run a chunk
    // must never take the energy exit, which would annihilate the tail FR-008 and
    // FR-009a exist to preserve.
    fxDrainPeak_ = 1.0f;
    fxEffectiveReturnGain_ = 0.0f;
    fxSendRuns_ = false;

    // THE one establishing point of the section 3.1 invariant - shared verbatim
    // with setActive(false) and the single deferred mid-render site.
    clearFifos();

    // 5f. Phase 10 C-1 STEP 5 - the wander (FR-006, FR-011, FR-024, FR-024a).
    //
    //     The two drift SOURCES advance on EVERY block whatever the bypass
    //     state (FR-011), so a re-engaged wander continues a walk that was
    //     conceptually running instead of restarting one - on the absolute
    //     64-sample control grid from inside runWanderStage() while the stage
    //     runs, and by the whole call from the pre-slice block while it does not.
    //
    //     setMean(0.0f) is pushed EXPLICITLY (brownian_drift.h:165): the wander
    //     is a BIPOLAR excursion around identity, and a non-zero mean would bias
    //     the stereo image permanently rather than let it wander back.
    //
    //     The two seeds are the ONE shipped kSeedValues entry XORed with TWO
    //     DISTINCT salts (C-5 / FR-024a clause 3). Identical salts would make
    //     width and azimuth walk in lockstep off one stream, which reads as a
    //     single moving object rather than as two independent ones.
    widthDrift_.prepare(sampleRate_);    // brownian_drift.h:121
    azimuthDrift_.prepare(sampleRate_);
    widthDrift_.setMean(0.0f);           // :165
    azimuthDrift_.setMean(0.0f);
    widthDrift_.setSeed(kSeedValues[fxSeedIndex] ^ kFxWidthDriftSalt);      // :145
    azimuthDrift_.setSeed(kSeedValues[fxSeedIndex] ^ kFxAzimuthDriftSalt);
    widthDrift_.reset();                 // :133
    azimuthDrift_.reset();

    //     The GLOBAL width stage. setWidth() BEFORE reset(), because reset()
    //     SNAPS the width smoother onto width_ (midside_processor.h:114-120) -
    //     the same "setters run before the snap" rule C-2 clause 1 states for
    //     the send and seraphis_engine.h:331-333 records for the saturator. The
    //     other four smoothers reset() snaps (mid gain, side gain, both solos)
    //     are Seraphis-untouched, so those snaps are no-ops.
    globalMs_.prepare(static_cast<float>(sampleRate_), kMaxBlockSamples);  // :96
    globalMs_.setWidth(effectsParams_.width.load(std::memory_order_relaxed));  // :133
    globalMs_.reset();                                                     // :114

    //     C-5's azimuth pan pair, at kParamSmoothMs and SNAPPED to unity. They
    //     are NOT in classBSmoothers() - runWanderStage()'s per-sample
    //     .process() is their sole advance - so the snap here is what makes
    //     wanderAtIdentity() true from the very first block at the C-6 defaults,
    //     which is in turn what keeps SC-002's skip bit-exact.
    azimuthGainLSm_.configure(kParamSmoothMs, static_cast<float>(sampleRate_));
    azimuthGainRSm_.configure(kParamSmoothMs, static_cast<float>(sampleRate_));
    azimuthGainLSm_.snapTo(1.0f);
    azimuthGainRSm_.snapTo(1.0f);

    //     FR-010a's disengage window: THREE TIME CONSTANTS of the SLOWER of the
    //     two smoothers the stage owns - MidSideProcessor's own
    //     kDefaultSmoothingMs (10 ms, midside_processor.h:73), which prepare()
    //     above configured, and kParamSmoothMs (20 ms) on the azimuth pair and
    //     on the two depth smoothers. Three constants is 95 % of the step for a
    //     one-pole, and the smoothers' own isComplete() closes the remainder -
    //     this countdown exists only because MidSideProcessor has no equivalent
    //     query and the Non-goals forbid adding one.
    {
        const double slowestMs =
            std::max(static_cast<double>(Krate::DSP::MidSideProcessor::kDefaultSmoothingMs),
                     static_cast<double>(kParamSmoothMs));
        fxWanderSettleSamples_ =
            static_cast<std::int64_t>(std::llround(slowestMs * 3.0 * 0.001 * sampleRate_));
    }
    fxWanderSettleRemaining_ = 0;
    fxWanderRuns_ = false;
    fxWanderRunsEffective_ = false;
    fxWanderWasActive_ = false;
    fxWidthBase_ = effectsParams_.width.load(std::memory_order_relaxed);
    wanderControlUpdates_ = 0;

    // 6. Master-gain smoother, then arm the FR-024a clause 3 first-block snap.
    masterGain_.configure(kMasterGainSmoothMs, static_cast<float>(sampleRate_));

    // 6b. FR-059(b) (plan 3.5.2). The nine class-(b) smoothers take the per-ID
    //     time constant FR-059(b) clause 2's second form allows - TWO values, not
    //     one, and the split is measured rather than assumed (the derivation and
    //     the numbers are on kParamSmoothMs / kAetherDepthSmoothMs in
    //     processor.h). The body coefficients (801, 802) keep the 20 ms family of
    //     kMasterGainSmoothMs immediately above; the two aether depths and the
    //     five macros that reach them take AetherReverb::kSizeSmoothingMs's
    //     300 ms, because their stair lands on an exponentially-mapped delay READ
    //     LENGTH. Configured HERE, beside the master gain, so the set cannot
    //     drift apart and a sample-rate change re-derives every coefficient.
    //     Block-rate T3.8: each is a GridDeliveredValue whose cell is the
    //     engine's control chunk; it moves only at that grid's ticks
    //     (onControlTick), so the per-cell retention is derived here too.
    //
    //     Step 3b's pushAllSurfaces(Reprepared) already raised
    //     snapParamSmoothers_, so the first process() call after this one
    //     SNAPS all twelve onto the current atomics rather than ramping from
    //     the pre-prepare values.
    {
        const auto sr = static_cast<float>(sampleRate_);
        constexpr std::size_t kCell = Krate::DSP::SeraphisEngine::kControlChunkSamples;
        resonanceSm_.configure(kParamSmoothMs, sr, kCell);           // ID 801
        bodyDampingSm_.configure(kParamSmoothMs, sr, kCell);         // ID 802
        breathDepthSm_.configure(kAetherDepthSmoothMs, sr, kCell);   // ID 1215
        tideDepthSm_.configure(kAetherDepthSmoothMs, sr, kCell);     // ID 1216
        for (Krate::DSP::GridDeliveredValue& s : macroSm_) {         // IDs 100-104
            s.configure(kAetherDepthSmoothMs, sr, kCell);
        }

        // Phase 10 FR-038b clause 2's THREE. Configured HERE, beside Phase 9's
        // nine, for the same stated reason: the set cannot drift apart and a
        // sample-rate change re-derives every coefficient. ID 1410 takes
        // kFxReturnRampMs, which IS kParamSmoothMs by construction (the
        // static_assert beside it in processor.h) - FR-038b clause 2 gives ID
        // 1410 ONE smoother, not a class-(b) smoother plus a second private
        // engage ramp that would fight it.
        fxReturnGainSm_.configure(kFxReturnRampMs, sr, kCell);   // ID 1410
        fxWanderDepthSm_.configure(kParamSmoothMs, sr, kCell);   // ID 1441
        fxAzimuthDepthSm_.configure(kParamSmoothMs, sr, kCell);  // ID 1443
        // The send is Bypassed at prepare, so its return gain starts at silence
        // and the first engage RAMPS from 0 rather than stepping in at target.
        fxReturnGainSm_.snapTo(0.0f);
    }

    // Block-rate design 2.4 / 2.9 (T3.7). The shared slicer, with the reference
    // cell and the SAME constant cap the engine and the reverb were prepared
    // with (kMaxBlockSamples = `bound`, step 1), cut on absolute multiples -
    // never setup.maxSamplesPerBlock. Design 2.8 (T3.8): the controller clock is
    // the ENGINE's 64-sample grid, which the engine advances inside
    // processStereoBlock() and rewinds in prepare() / silence(); the slicer only
    // reads it, so the processor keeps no second grid counter (BR-131).
    cell_.prepare(Krate::DSP::ControlClock::referenceTime(512, sampleRate_));
    slicer_->prepare(sampleRate_,
                     {.cell = {.clock = &cell_, .slicerAdvances = true},
                      .controller = {.clock = &engine_->controlClock(), .slicerAdvances = false},
                      .maxSlice = kMaxBlockSamples});
    // The cap's absolute grid restarts with the prepared configuration: an
    // absolute grid is a property of one prepared run. Dereferenced form:
    // `slicer_->reset()` is ambiguous with unique_ptr's own reset()
    // (readability-ambiguous-smartptr-reset-call).
    (*slicer_).reset();

    // Phase 11 C-2 (plan 5.1's padding discipline). The frame is zeroed ONCE,
    // HERE, and only field-assigned thereafter, so CloudFrame's 4 interior
    // padding bytes are deterministically zero in every block that crosses the
    // process boundary by memcpy - and two frames may therefore be memcmp'd.
    //
    // THE `void*` CAST IS DELIBERATE AND MUST STAY. CloudFrame carries default
    // member initializers, which makes its default constructor non-trivial, and
    // GCC's -Wclass-memaccess fires on the implicit CloudFrame* -> void*
    // conversion, suggesting "assignment or value-initialization instead". That
    // suggestion is wrong HERE: `pendingFrame_ = CloudFrame{}` leaves the 4
    // interior padding bytes indeterminate, which is precisely what this line
    // exists to prevent. The type IS trivially copyable (asserted below), so the
    // memset is well-defined; the explicit cast says "yes, on purpose".
    static_assert(std::is_trivially_copyable_v<CloudFrame>,
                  "CloudFrame is memset and memcpy'd across the process boundary");
    std::memset(static_cast<void*>(&pendingFrame_), 0, sizeof(CloudFrame));
    cloudFrameFocusVoice_ = 0;

    // Phase 11 FR-030 / FR-043 (plan 6.3, T011). CALL SITE 6 of six:
    // setupProcessing RE-ENTRY, i.e. a sample-rate or block-size change. Step 3b
    // above reached engine_->prepare(), which reaches HarmonicCloud::reset() and
    // therefore cleared BOTH override halves (harmonic_cloud.h:331-332). The
    // authored table is a UI-owned quantity that must outlive a re-prepare -
    // FR-043's only criterion - so it is pushed back HERE, at the end, after
    // every component has been prepared.
    //
    // HOST THREAD, WITH THE AUDIO THREAD STOPPED - the same per-site exception
    // setActive's branch takes.
    //
    // The composed-spread tracker is SEEDED HERE with what prepare() actually
    // left in the cloud (SeraphisVoice::prepare pushes its own component default),
    // and NOT invalidated. Invalidating it would arm the tracker on the first
    // slice WITHOUT re-pushing, so a configuration whose composed spread differs
    // from the prepared default would clear the table on that very first apply()
    // and never restore it. Seeding makes the first slice fire if and only if
    // apply() genuinely moved the value - which is exactly the clearing event.
    repushPartialOverrides();
    lastPushedComposedSpread_ = engine_->getVoice(0).cloud().getStereoSpread();  // :549
    lastPushedSpreadVoiceCount_ = engine_->getPolyphony();                       // :665
    lastPushedComposedSpreadValid_ = true;

    prepared_ = true;

    // 7. No latency announcement: the reported value is the constant 1024 in
    //    every reachable state, and this component has no IComponentHandler to
    //    announce on (plan §1.3 C-1/C-2).
    return AudioEffect::setupProcessing(setup);
}

// FR-032. Both branches run on the host thread with the audio thread stopped,
// which is what makes the deactivate branch legal at all.
tresult PLUGIN_API Processor::setActive(TBool state) {
    if (state != 0) {
        // Block-rate design 2.4 (T3.7): rewind the slicer's clocks and its
        // absolute cap grid; nothing is pending. Dereferenced form, as for
        // reverb_ below: the arrow spelling reads as unique_ptr::reset().
        // reset() also re-arms the FR-024a clause 3 seam: the first slice after
        // it runs snapToParameters(), so the first process() after (re-)
        // activation SNAPS the master-gain smoother to the current parameter
        // instead of ramping from the pre-deactivation value (T3.11).
        (*slicer_).reset();
        // T3.11: one push at the first slice, so what setupProcessing()'s
        // pushAllSurfaces(Reprepared) invalidated reaches the DSP before the
        // first sample, whether or not the host sends a point.
        slicer_->requestParamPush();
        bloomDeliveredAtSlice_ = false;

        // Phase 11 FR-011 (plan 5.2). Open the DataExchange queue.
        //
        // AMENDED COMMENT (Phase 11, plan 5.2). This branch used to say
        // "Activation does exactly ONE thing, and it allocates nothing (SC-026
        // clause 2)". That is no longer true and the honest statement is:
        // ACTIVATION ALLOCATES ONLY IN THE DataExchange QUEUE-OPEN PATH BELOW,
        // on the HOST thread, inside the window the deactivate branch's own
        // banner already relies on. In the SDK's fallback path (a host with no
        // IDataExchangeHandler) onActivate -> Impl::openQueue does make_unique +
        // Timer::create + aligned_alloc x numBlocks + allocateMessage
        // (extern/vst3sdk/public.sdk/source/vst/utility/dataexchange.cpp:76-105).
        // NO AUDIO-THREAD-REACHABLE PATH GAINS AN ALLOCATION - which is what
        // SC-026 clause 2 is narrowed to, and why
        // Seraphis_SetActiveDoesNotAllocate (tests/unit/lifecycle_test.cpp)
        // keeps its exact `== 0u` form: it measures a DISCONNECTED instance,
        // i.e. exactly the audio-thread-reachable configuration.
        if (dataExchangeHandler_ != nullptr) {
            Vst::ProcessSetup setup{};
            setup.processMode = Vst::kRealtime;
            setup.symbolicSampleSize = Vst::kSample32;
            // kMaxBlockSamples, not the host's negotiated block: it is the SAME
            // constant setupProcessing() prepares both components with
            // (seraphis_engine_config.h:40), and the queue's own sizing does not
            // depend on it at all - only blockSize/numBlocks from the config
            // callback do.
            setup.maxSamplesPerBlock = static_cast<int32>(kMaxBlockSamples);
            setup.sampleRate = sampleRate_;
            dataExchangeHandler_->onActivate(setup);
        }
    } else {
        // Phase 11 FR-011. Close the queue before the tails are cleared below,
        // so no block is handed out across the deactivated window.
        if (dataExchangeHandler_ != nullptr) {
            dataExchangeHandler_->onDeactivate();
        }

        // Block-rate design 2.4 (T3.7, T3.11): no process() runs now, so any value
        // the slicer still holds goes to the parameter packs (and the next
        // getState() saves it); no event waits. No call renders now, so the
        // flush's onParamsDelivered() pushes as a call with no samples does.
        callRenders_ = false;
        slicer_->flushPending(*this);
        numDueEvents_ = 0;

        // Deactivation must leave no ringing tail (SC-026 clause 1).
        // SeraphisEngine::silence() is documented NOT an audio-thread operation
        // (seraphis_engine.h:306-307; ~32 MiB of capture-ring clearing) - which
        // is correct HERE and only here.
        if (engine_ != nullptr) {
            engine_->silence();

            // Phase 11 FR-030 (plan 6.3, T011). CALL SITE 4 of six: an engine
            // RESET. silence() runs voices_[v].reset() on every slot
            // (seraphis_engine.h:414-420), and HarmonicCloud::reset() does
            // positionOverridden_.fill(false); masked_.fill(false)
            // (harmonic_cloud.h:331-332) - it clears BOTH halves of the table.
            //
            // HOST THREAD, WITH THE AUDIO THREAD STOPPED, which is what makes it
            // legal here and what makes the exception PER-SITE: any
            // message-thread path must publish partialOverridesPending_ and let
            // process() do the fan-out instead.
            repushPartialOverrides();

            // silence() returned every body's resonator-bypass flag to its
            // default (ContinuousBody::reset, design 2.20). A reactivation
            // without setupProcessing() raises no pushAllSurfaces(), so the VP
            // tracker is invalidated here: the first slice re-pushes the 37 VP
            // values, as on a fresh instance.
            lastAppliedVoiceParamGeneration_ = kGenerationSentinel;
        }
        if (reverb_ != nullptr) {
            // Dereferenced form, not `reverb_->reset()`: the arrow spelling is
            // ambiguous with unique_ptr's OWN reset() (which would destroy the
            // reverb here), and clang-tidy flags it for exactly that reason
            // (readability-ambiguous-smartptr-reset-call). This clears the
            // reverb's tail - aether_reverb.h:1971 - and keeps the object.
            (*reverb_).reset();
            // Empty again, so a Freeze that is on waits for the next sound.
            clearFreezeGates();
        }

        // Phase 10 FR-035. The send is the third tail on this bus and it is the
        // longest-lived of the three: at kFxDelayFeedbackMax the per-bin
        // recursion decays over seconds, and its accumulator would additionally
        // hold up to one whole chunk of the pre-deactivation render. Clearing the
        // component WITHOUT clearing the FIFOs would leave that chunk to be
        // played out on re-activation, so the two go together - and the state
        // re-initialisation goes with them, because a send left "Draining" across
        // a deactivation would resume draining audio that no longer exists.
        //
        // spectralDelay_ is a VALUE member, so unlike engine_/reverb_ there is no
        // null check to make here.
        //
        // seedRng THEN reset - the SAME two calls, in the SAME order, that
        // setupProcessing() step 5d (:631-634) and pushEffectsParams()' seed burst
        // (:1619-1624) make, and the order the header itself documents (:295-296).
        // reset() ALONE would not restore the post-prepare state: it does not
        // rewind the RNG, it CONSUMES the next 2 x numBins draws to re-randomize
        // the stereo phase walk (:279-284) off a stream the pre-deactivation
        // render has already advanced by a further 2 x numBins per frame
        // (:704-708). Those phases reach the output at any stereo width above
        // 0.001 (:864-870) - and the C-6 default is 0.5 - so a send re-activated
        // after reset() alone would decorrelate with DIFFERENT phases than a fresh
        // prepare, which is precisely the "same state a fresh setupProcessing()
        // would leave" that FR-035 requires. Re-seeding first makes the
        // re-activated state a pure function of the seed again.
        //
        // spectralDelayResets_ is deliberately NOT incremented: FR-041 clause 2
        // counts the FR-008 idle-reset and the seed-change burst, both of which are
        // audio-thread events a cadence test observes across a render. A
        // deactivation is neither.
        const std::size_t fxDeactivateSeedIndex =
            clampSeedIndex(globalParams_.seedIndex.load(std::memory_order_relaxed));
        spectralDelay_.seedRng(kSeedValues[fxDeactivateSeedIndex]);  // :297
        spectralDelay_.reset();  // spectral_delay.h:242 - allocation-free
        lastPushedFxSeedIndex_ = static_cast<int>(fxDeactivateSeedIndex);

        // ...and the SEVEN PARAMETER SMOOTHERS, which reset() likewise does not
        // touch (it clears the STFT, the accumulator and the per-bin delay lines,
        // :242-291, and nothing else). They are the second half of the same FR-035
        // defect: every registered row reaches the component as a smoother TARGET
        // only, advanced once per spectral frame over 50 ms (spectral_delay.h:194-199),
        // so a pre-deactivation render that ended within 50 ms of a change leaves
        // them part-way along a ramp that a fresh setupProcessing() has never started.
        //
        // The state a fresh setupProcessing() DOES leave is the one prepare()'s own
        // setTarget-then-snapParameters() pair produces (:197-206), and at that
        // moment the only rows anything has pushed are the three C-2/C-7 pre-prepare
        // ones. Every registered row is therefore snapped to the component's
        // CONSTRUCTION default (:936-944: 250 ms, 0 spread, 0 feedback, 0 tilt,
        // 0 diffusion, 0 width) with dry/wet at the 1.0 FR-004 pushes before
        // prepare - which is exactly what the seven calls below reinstate.
        //
        // These are deliberately the CTOR defaults and NOT the registered values: a
        // snap to the registered set would leave the send running parameters a
        // freshly prepared one is still ramping toward, i.e. a DIFFERENT state, and
        // FR-035's contract is equality with the prepare, not an improvement on it.
        // (The prepare-time ramp-in itself is pre-existing Phase 10 behaviour that
        // SC-019's 22 s settle window and SC-008's click bound are both calibrated
        // against; changing it is not this path's business.)
        spectralDelay_.setBaseDelayMs(Krate::DSP::SpectralDelay::kDefaultDelayMs);  // :425
        spectralDelay_.setSpreadMs(0.0f);                                           // :432
        spectralDelay_.setFeedback(0.0f);                                           // :460
        spectralDelay_.setFeedbackTilt(0.0f);                                       // :468
        spectralDelay_.setDiffusion(0.0f);                                          // :489
        spectralDelay_.setStereoWidth(0.0f);                                        // :512
        // The seventh smoother. Its target is ALREADY 1.0 (FR-004 pushes it before
        // prepare and no parameter can reach it, C-2 clause 1), so this is a
        // restatement rather than a correction - written out so the list covers all
        // seven and a future push cannot silently leave one behind.
        spectralDelay_.setDryWetMix(1.0f);  // :500
        spectralDelay_.snapParameters();    // :595 - the setTarget/snap pair, as prepare()

        // ...and therefore the trackers, or the next process() would see "nothing
        // changed" against the pre-deactivation values and leave every target at the
        // ctor default just installed. Raising the first-push flag makes that call
        // deliver the WHOLE registered set - targets only, exactly as the first
        // process() after a prepare does.
        lastPushedFxValid_ = false;
        clearFifos();            // plan section 3.1 - restores the one-chunk pre-fill
        fxSendState_ = FxSendState::Bypassed;
        fxBypassedSamples_ = 0;
        fxLiveSamplesSinceEngage_ = 0;
        fxDrainRemaining_ = 0;
        fxResetDue_ = false;
        fxFifoClearDue_ = false;
        fxDrainPeak_ = 1.0f;  // above kFxSendDrainFloor - see setupProcessing()
        fxEffectiveReturnGain_ = 0.0f;
        fxSendRuns_ = false;
        // FR-035's RETURN-GAIN RAMP clause. snapTo, not setTarget: a deactivated
        // send holds nothing, so re-activation must RAMP UP from silence rather
        // than resume mid-ramp at whatever gain the pre-deactivation render had
        // reached. Pairing it with fxEffectiveReturnGain_ = 0.0f keeps the
        // smoother and the value setParamSmootherTargets() will re-target it to
        // consistent across the deactivated window.
        fxReturnGainSm_.snapTo(0.0f);

        // FR-011's two drift sources. They advance every block regardless of
        // bypass, so they are genuinely running state and a deactivation must
        // clear them like any other (brownian_drift.h:133). Their SEEDS are not
        // re-pushed here: setupProcessing() owns that, and re-activation without
        // a re-prepare must not silently re-phase a deterministic walk.
        widthDrift_.reset();
        azimuthDrift_.reset();

        // FR-035's WANDER clause. The width smoother and the azimuth pair are
        // running state exactly as the drifts are, and a deactivated bus holds
        // nothing - so both SNAP back to identity rather than resuming a ramp
        // from wherever the pre-deactivation render left them. The latch state
        // goes with them: a stage left "effective" across a deactivation would
        // run its disengage tail against audio that no longer exists, and
        // fxWanderWasActive_ left true would skip FR-010a's ENGAGE snap on the
        // first re-activated block that engages.
        //
        // IDENTITY, not the current ID-1440 atomic: a deactivated stage renders
        // nothing, so the state it must be restored to is the one the FR-010
        // skip leaves the bus in - unity width, unity gains. FR-010a's ENGAGE
        // arm makes the same choice for the same reason, and the plan's FR-035
        // row asserts exactly `globalMs_.getWidth() == kDefaultWidth`.
        globalMs_.setWidth(Krate::DSP::MidSideProcessor::kDefaultWidth);
        globalMs_.reset();  // midside_processor.h:114 - snaps every smoother
        azimuthGainLSm_.snapTo(1.0f);
        azimuthGainRSm_.snapTo(1.0f);
        fxWanderSettleRemaining_ = 0;
        fxWanderRuns_ = false;
        fxWanderRunsEffective_ = false;
        fxWanderWasActive_ = false;
        wanderControlUpdates_ = 0;
    }
    return AudioEffect::setActive(state);
}

// ==============================================================================
// Phase 11 FR-011 (plan 5.2) - the DataExchange lifecycle.
// ==============================================================================
// Shape copied verbatim from Membrum
// (plugins/membrum/src/processor/processor.cpp:1136-1164). The handler is built
// here and released in disconnect(); setActive() opens and closes the queue.
//
// A CONNECTED instance is the ONLY configuration in which any of this runs: the
// headless ProcessorFixture never calls connect(), so dataExchangeHandler_ stays
// null through every plugin-side test and publishCloudFrame() takes its
// skipped-block accounting instead. That is by design, not an accident - see
// publishCloudFrame()'s body-order banner.
tresult PLUGIN_API Processor::connect(Vst::IConnectionPoint* other) {
    const tresult result = AudioEffect::connect(other);
    if (result == kResultTrue) {
        auto configCallback = [](Vst::DataExchangeHandler::Config& config,
                                 const Vst::ProcessSetup& /*setup*/) {
            // sizeof(CloudFrame) rounded UP to the alignment: the SDK fallback
            // allocates each block with std::aligned_alloc(alignment, blockSize),
            // and macOS returns null for a size that is not a multiple of the
            // alignment (808 % 32 = 8), so every lockBlock() failed and no cloud
            // frame ever reached the controller there.
            constexpr uint32 kAlignment = 32;
            constexpr uint32 kBlockSize =
                ((static_cast<uint32>(sizeof(CloudFrame)) + kAlignment - 1u) / kAlignment) *
                kAlignment;
            static_assert(kBlockSize % kAlignment == 0 && kBlockSize >= sizeof(CloudFrame));
            config.blockSize = kBlockSize;
            config.numBlocks = 4;
            config.alignment = kAlignment;
            config.userContextID = kCloudFrameUserContextId;
            return true;
        };
        dataExchangeHandler_ =
            std::make_unique<Vst::DataExchangeHandler>(this, configCallback);
        dataExchangeHandler_->onConnect(other, getHostContext());
    }
    return result;
}

tresult PLUGIN_API Processor::disconnect(Vst::IConnectionPoint* other) {
    if (dataExchangeHandler_ != nullptr) {
        dataExchangeHandler_->onDisconnect(other);
        // RELEASED, not merely idled: dataExchangeHandlerLiveForTest() must go
        // false and publishCloudFrame() must resume its skipped-block accounting
        // (SC-006 arm (i)).
        dataExchangeHandler_.reset();
    }
    return AudioEffect::disconnect(other);
}

// ==============================================================================
// Phase 11 C-5 / FR-036 (plan 6.2) - the edit channel's entry point.
// ==============================================================================
// MESSAGE THREAD. The shared preset state messages are answered first (a save
// asks for getState's bytes; a browser load hands over a whole component state
// and takes setState, the host-load path - state-path-audit). Beyond those,
// exactly one message ID is understood; everything else - a null message, a null
// ID, another plugin-defined ID - delegates to the SDK base, which is what keeps
// any future channel working.
//
// A message is UNTRUSTED INPUT. A malformed payload (no such attribute, a null
// pointer, a size that is not exactly sizeof(EditMessage)) is DROPPED SILENTLY
// with kResultOk: the sender is the plugin's own controller, so there is no
// caller to report to and no recovery to perform, and returning an error would
// have hosts log a fault for a message the plugin itself chose to ignore.
//
// The memcpy into a local is not decorative: `data` points into the host's
// attribute list with no alignment guarantee for a struct, and reading through a
// reinterpret_cast<const EditMessage*> would be UB on a strict-alignment target.
tresult PLUGIN_API Processor::notify(Vst::IMessage* message) {
    if (message == nullptr) {
        return AudioEffect::notify(message);
    }
    {
        tresult result = kResultFalse;
        if (Krate::Plugins::handlePresetStateMessage(*this, message, result)) {
            return result;
        }
    }
    const char* id = message->getMessageID();
    if (id == nullptr || std::strcmp(id, UI::kSeraphisEditMessageId) != 0) {
        return AudioEffect::notify(message);
    }

    Vst::IAttributeList* attributes = message->getAttributes();
    if (attributes == nullptr) {
        return kResultOk;  // malformed -> dropped
    }

    const void* data = nullptr;
    uint32 size = 0;
    if (attributes->getBinary(UI::kSeraphisEditAttributeId, data, size) != kResultOk
        || data == nullptr || size != static_cast<uint32>(sizeof(UI::EditMessage))) {
        return kResultOk;  // malformed -> dropped (C-5 clause 5)
    }

    UI::EditMessage edit{};
    std::memcpy(&edit, data, sizeof(edit));

    applyEditMessage(edit);
    return kResultOk;
}

tresult PLUGIN_API Processor::process(Vst::ProcessData& data) {
    // FR-029. FTZ/DAZ is PER-THREAD, so it must be armed here, on the audio
    // thread, and not in setupProcessing() (plugins/membrum/src/processor/
    // processor.cpp:1073-1075). core/scoped_denormal_mode.h:60.
    const Krate::DSP::ScopedDenormalMode denormalGuard;

    // Phase 11.5 Step 0. FALSE on every shipping path; when armed by a test the
    // per-region laps attribute this call's wall time to DecompStage rows: the
    // hand-offs below to PreSlice, the delivery pushes (onParamsDelivered) to
    // Params, the per-cell work (onCell) to PreSlice.
    decompCall_ = processDecompInstrumented_;
    if (decompCall_) {
        decompT_ = std::chrono::steady_clock::now();
        ++decompProcessCalls_;
    }

    // Automation is latched BEFORE the shape guards: a block that renders
    // nothing must still not lose the host's parameter changes. Block-rate
    // design 2.3 / 2.4 / 2.6 (T3.7, T3.11): the shared HostBlockSlicer reads
    // every point of every queue (finite-checked and clamped to [0, 1]) and
    // every event in EVERY call, and resolveMainOut() is FR-030's bus guard
    // (outputs present, channelBuffers32 present, >= 2 channels, both pointers
    // non-null, in that order). A call without a usable output or without
    // samples renders nothing, but the slicer still delivers its Discrete
    // points and applies its events (onEvent dispatches them at once) and keeps
    // its Continuous values pending for the next call (design 2.4's zero-length
    // rule, BR-126).
    out_ = Krate::Plugins::resolveMainOut(data);
    const bool ready = prepared_ && engine_ != nullptr && reverb_ != nullptr;
    callRenders_ = ready && out_.valid && data.numSamples > 0;

    // ---- FR-047: consume the off-audio-thread force-push request -------------
    // The thread hand-offs, before run(). THE POSITION IS NORMATIVE: above every
    // push. pushAllSurfaces() invalidates the trackers, and setState() raised the
    // slicer's state-load request beside this flag, so the slicer gives one
    // onParamsDelivered() at the first slice (or in a call with no samples),
    // where the invalidated trackers push everything. Were the consume BELOW
    // pushGlobalParams(), the ENG sentinels would survive into the NEXT push,
    // where FR-045's code would re-run engine_->setSeed() and reverb_->setSeed()
    // for a seed that did not change - and AetherReverb::setSeed is documented
    // "Mid-render this is therefore a discontinuity in the drift and tide"
    // (aether_reverb.h:2351-2358). PresetLoad, not Reprepared: setState() wrote
    // the atomics before the release store, so the ordinary atomic-vs-tracker
    // compare already delivers anything that genuinely changed.
    if (ready) {
        if (forcePushAllPending_.exchange(false, std::memory_order_acquire)) {
            pushAllSurfaces(SurfaceInvalidation::PresetLoad);
        }
        consumeSpectralSlotHandoff();  // FR-041b, plan 3.7 steps 3-4
        // A spectral state waiting for its push (a handoff just consumed, a
        // re-prepare, a voice that rejected it) is pushed by the next
        // onParamsDelivered(): an edit message moves no host parameter, so it
        // asks the slicer for one push in this call (design 2.4's
        // requestParamPush), retried every call until every voice accepted.
        if (spectralStatesPending_) {
            slicer_->requestParamPush();
        }

        // Phase 11 FR-030 (plan 6.3, T011). CALL SITE 1 of six: an edit arrived
        // on the message thread. exchange(false, acquire) is CONSUME-AND-CLEAR - a
        // message that arrives DURING the fan-out sets the flag again and is
        // picked up next call, so no edit is lost and none is applied twice in one
        // block - and its ACQUIRE is what makes the relaxed pan/mask stores in
        // applyEditMessage() visible to the fan-out below.
        if (partialOverridesPending_.exchange(false, std::memory_order_acquire)) {
            repushPartialOverrides();  // the fan-out, on the AUDIO thread
        }

        // Block-rate T3.9: nextCut() names absolute positions through the
        // engine clock at offset 0 of this call.
        callStartPos_ = engine_->controlClock().position();
        // Whether onControlTick() runs at offset 0 (see tickPushesAtSlice_).
        tickPushesAtSlice_ = engine_->controlClock().atTick() && wantsControlTick();
    }

    if (callRenders_) {
        // FR-024's control-grid witness covers ONE process() call, exactly as the
        // pre-output tap does, so a case can assert "32 evaluations over this
        // 2048-sample block" rather than an accumulation across the render.
        wanderControlUpdates_ = 0;

        // Phase 10 FR-041 clauses 1 and 6. ONCE PER process() CALL, and that is
        // load-bearing for BOTH members it touches:
        //   - effectsStageProcessCalls_ is SC-012/SC-013's DIVISOR, and their
        //     budgets are PER BLOCK. renderSlice() runs once per SLICE - the
        //     slicer subdivides on every MIDI event, on the 2048 cap, on the
        //     reference cell, at Discrete points and, while any class-(b)
        //     smoother is unsettled, on the absolute 64-sample grid - so
        //     incrementing there would under-report the per-block cost and make
        //     SC-013's 2.5 % budget structurally unable to fail.
        //   - the tap cursor restarts per CALL, so preOutputTapLForTest() always
        //     describes the block just rendered rather than an accumulation, and
        //     the truncation flag is decided from the WHOLE block's length before
        //     any slice has been taken from it.
        preOutTapCursor_ = 0;
        preOutTapSize_ = 0;
        preOutTapTruncated_ = std::cmp_greater(data.numSamples, kMaxBlockSamples);
        ++effectsStageProcessCalls_;
    }

    if (decompCall_) {
        decompT_ = decompLap(decompNs_[static_cast<std::size_t>(DecompStage::PreSlice)], decompT_);
    }

    const tresult result = slicer_->run(data, *this);

    if (callRenders_) {
        // Phase 11 C-2 / FR-012. ONCE PER process() CALL, AFTER the slice loop and
        // before the silence-flag clause. It sits here, and never inside the loop,
        // for the reason its own banner states: the loop subdivides on every MIDI
        // event, on the 2048 cap and on the 64-sample control grid, so a per-slice
        // publish would issue up to 8x the frames for one block and exhaust the
        // 4-block queue inside one call.
        publishCloudFrame();

        // FR-024's silence-flag clause. Seraphis writes only the CLEARING half: it
        // never asserts silence, because deciding when the instance is genuinely
        // quiet needs a "reverb has decayed" predicate Phase 8 has no criterion for.
        // getTailSamples() therefore reports kInfiniteTail (BR-136). Leaving the
        // flags alone would let a host that reads a stale
        // "silent" flag cut the (by-design near-infinite) reverb tail.
        data.outputs[0].silenceFlags = 0;
    } else if (out_.valid && data.numSamples > 0) {
        // Not ready: render() zero-filled the block, so both channels ARE silent.
        data.outputs[0].silenceFlags = 3;
    }
    return result;
}

// Block-rate step 3 (T3.11, design 2.4 step 4, R13 (a)). The pushes happen
// where values are delivered: once per position with a delivery (a Discrete
// point at its own offset, the Continuous values at a reference-cell tick,
// ruling R1 (a)), once at the first slice after a state load or a push request,
// and in a call with no samples before its events. Values therefore reach the
// DSP at their delivery position, never at a bare host block start, and every
// push below is ON CHANGE ONLY, so a position where nothing of theirs changed
// costs one compare each.
//
// The slice-start order (block_slicer.h) puts this AFTER onCell() and
// onControlTick() at the same position and BEFORE the events of that sample,
// so a class-(a) VP / MB change (803, 200, a cloud control, ID 700) reaches the
// voices before a note at the same offset (Seraphis_GrowthNoteInParameterBlockSounds).
void Processor::onParamsDelivered(std::size_t /*offset*/) noexcept {
    if (!prepared_ || engine_ == nullptr || reverb_ == nullptr) {
        return;
    }
    std::chrono::steady_clock::time_point decompT{};
    if (decompCall_) {
        decompT = std::chrono::steady_clock::now();
    }

    pushGlobalParams();             // FR-024 step 0: polyphony, seed, atmosphere freeze
    pushAetherParamsIfDirty();      // FR-044: the 10 AE values
    pushSpectralStatesIfPending();  // FR-046: the 5 CFG values
    pushEffectsParams();            // Phase 10 D-2 / FR-021

    // FR-059(b): the class-(b) targets (and a pending snap) of the values
    // delivered here. A target set here makes the next engine tick advance
    // towards it; the slicer asks wantsControlTick() after this returns.
    const bool snapped = retargetParamSmoothers();

    // FR-024a clause 3, first half. The master-gain TARGET, where the value is
    // delivered: a 20 ms ramp from this position (the activation snap is
    // snapToParameters(), which the slicer runs right after this).
    masterGain_.setTarget(globalParams_.masterGain.load(std::memory_order_relaxed));  // smoother.h:170

    // FR-042 / FR-043: the VP / MB pushes, unless onCell() or onControlTick()
    // already made them at this position (Continuous values arrive before both
    // in the slice-start order, Discrete values before onControlTick): a second
    // push in the same sample would repeat a settling class-(b) value. A snap
    // here is pushed in any case. A call that renders nothing has no tick.
    const bool pushedHere = callRenders_ && (cell_.atTick() || tickPushesAtSlice_);
    if (!pushedHere || snapped) {
        pushVoiceParams();    // FR-042: the 37 VP values
        pushMacroSurfaces();  // FR-043: macros + the 27 VP/AE bases
    }

    if (decompCall_) {
        (void)decompLap(decompNs_[static_cast<std::size_t>(DecompStage::Params)], decompT);
    }
}

// FR-024a clause 3, second half (block-rate design 2.4: the slicer runs this on
// the first slice after reset(), i.e. after setupProcessing() / setActive(true)).
// SNAPPED, never ramped - the seam AetherReverb::applyControl uses
// (aether_reverb.h:2951-2956). Without it a render at kMasterGainId = 0 would
// ramp DOWN from the previous value and its first ~20 ms would be non-zero,
// failing SC-019 clause 1 for a correct implementation.
void Processor::snapToParameters() noexcept {
    masterGain_.snapTo(globalParams_.masterGain.load(std::memory_order_relaxed));  // smoother.h:263
}

// FR-025 / FR-026: the event-driven slice loop is the shared slicer's
// (block_slicer.h, T3.7). SeraphisEngine::noteOn / noteOff take NO sample
// offset (seraphis_engine.h:370, 415), so sub-division is the only way to
// deliver one: the slicer ends a slice at the next event's offset (clamped into
// [0, numSamples - 1], stable-sorted, none dropped), at the next ABSOLUTE
// multiple of kMaxBlockSamples and, while wantsControlTick(), at the next tick
// of the engine's 64-sample grid, and hands each event due at a slice start
// here, in list order, before it calls render() for that slice.
//
// QUEUED, NOT DISPATCHED. The events due at a slice start are dispatched in
// render(), AFTER the pushes that precede them at that position (onCell()'s,
// onControlTick()'s and onParamsDelivered()'s pushVoiceParams /
// pushMacroSurfaces) - THE SPLIT IS A FIX, NOT A REFACTOR. SeraphisVoice::noteOn()
// READS voice configuration at the instant it runs - `if (envMode_ == Growth)
// growth_.trigger()` (seraphis_voice.h:533-535) - so dispatching before the
// push gated a Growth-mode note on the PREVIOUS block's envelope mode. The
// trigger never fired, GrowthEnvelope held Idle at exactly 0
// (growth_envelope.h:239-241) and the Growth branch's
// `g = velocity_ * gGrowth * mse_.process()` (seraphis_voice.h:1065-1071) made
// the voice BIT-SILENT for its whole life. A host that loads a preset - setState()
// raises forcePushAllPending_, consumed before run() - or moves ID 700, and plays
// a note in the same buffer, hit it every time.
// Regression: Seraphis_GrowthNoteInParameterBlockSounds
// (integration/processor_audio_test.cpp).
//
// A CALL THAT RENDERS NOTHING (no samples, or no usable output) still applies
// its events (block-rate design 2.4's zero-length rule, bar B4, BR-126; T3.11):
// the slicer has already run that call's pushes (onParamsDelivered), so each
// event is dispatched here at once, after the bloom hand-off a note at offset 0
// of the next block would get - exactly as if the event had arrived there.
// Regression: Seraphis_ZeroLengthCallAppliesNotes (unit/midi_event_test.cpp).
void Processor::onEvent(const Vst::Event& event) noexcept {
    if (!callRenders_) {
        if (!prepared_ || engine_ == nullptr || reverb_ == nullptr) {
            return;  // not ready: there is no engine to hand the note to
        }
        if (!bloomDeliveredAtSlice_) {
            deliverBloomEvents();
            bloomDeliveredAtSlice_ = true;
        }
        dispatchEvent(*engine_, event);
        return;
    }
    // Block-rate T3.10 (design 2.9, BR-091): an event cut is a bloom hand-off
    // position. What the engine raised before this slice start reaches the
    // reverb here, once, before the slice's first event is dispatched; a steal's
    // note-off that event raises goes at the next hand-off position.
    if (!bloomDeliveredAtSlice_) {
        deliverBloomEvents();
        bloomDeliveredAtSlice_ = true;
    }
    if (numDueEvents_ < kMaxDueEvents) {
        (*dueEvents_)[numDueEvents_] = event;
        ++numDueEvents_;
        return;
    }
    // A full queue: 1024 events at ONE offset. Dispatching the rest at once
    // cannot reorder anything audible.
    dispatchEvent(*engine_, event);
}

void Processor::render(std::size_t offset, std::size_t n,
                       const Krate::DSP::BlockContext& /*ctx*/) noexcept {
    float* const outL = out_.left + offset;
    float* const outR = out_.right + offset;

    // Not ready -> SILENCE, not "leave the buffer alone". FR-030 says "by
    // producing silence", and VST3 does NOT guarantee zeroed output buffers, so
    // returning without writing hands the host back the previous plug-in's
    // content. Both wrapped components zero-fill on their own not-prepared path
    // (seraphis_engine.h:448-451, aether_reverb.h:2172-2176); so does this one.
    if (!prepared_ || engine_ == nullptr || reverb_ == nullptr) {
        std::fill_n(outL, n, 0.0f);
        std::fill_n(outR, n, 0.0f);
        numDueEvents_ = 0;
        bloomDeliveredAtSlice_ = false;
        return;
    }

    // Block-rate T3.10 (design 2.9, BR-091): a reference-cell tick is the other
    // bloom hand-off position (the slicer advances the cell clock after render(),
    // so atTick() describes this slice start). Unless onEvent() handed over at
    // this same position already. Nothing is handed over at a slice start that
    // is only a host block start, an engine tick, the 2048 cap or a send cut.
    if (!bloomDeliveredAtSlice_ && cell_.atTick()) {
        deliverBloomEvents();
    }
    bloomDeliveredAtSlice_ = false;

    // Dispatch every event due at this slice start, now that the surfaces those
    // events read are current (see onEvent()'s banner). FR-044 is satisfied
    // unchanged - macros_.apply() and applyAetherTargets() still run every
    // slice, at their existing positions inside renderSlice().
    for (std::size_t k = 0; k < numDueEvents_; ++k) {
        dispatchEvent(*engine_, (*dueEvents_)[k]);
    }
    numDueEvents_ = 0;

    renderSlice(outL, outR, n);
}

// FR-059(b) (plan 3.5.2/3.5.4), block-rate T3.8 (design 2.8 / 2.12). The
// class-(b) values move on the ENGINE's absolute 64-sample control grid, the
// slicer's controller clock (SeraphisEngine::kControlChunkSamples, the shared
// control clock every component in this engine already runs on). At a tick,
// every value advances one whole cell (GridDeliveredValue::onTick()), and the
// change-only pushes deliver the cell-end values before the events of that
// sample and before the engine renders the cell. A cell's value is therefore a
// function of the cell index and the targets in force, never of where the host
// cut the block or where a note landed inside a cell (BR-090); and since the
// grid is the engine's own clock, which silence() rewinds, the processor's grid
// cannot drift from the engine's across setActive(false) (BR-131).
//
// While wantsControlTick() is true the slicer ends a slice at the next engine
// tick, so no slice straddles a cell of a moving value.
void Processor::onControlTick(std::size_t /*offset*/) noexcept {
    std::chrono::steady_clock::time_point decompT{};
    if (decompCall_) {
        decompT = std::chrono::steady_clock::now();
    }
    for (Krate::DSP::GridDeliveredValue* s : classBSmoothers()) {
        s->onTick();
    }
    pushVoiceParams();    // FR-042: the 37 VP values
    pushMacroSurfaces();  // FR-043: macros + the 27 VP/AE bases
    if (decompCall_) {
        (void)decompLap(decompNs_[static_cast<std::size_t>(DecompStage::SlicePush)], decompT);
    }
}

// True while a class-(b) value still moves: its current cell is not flat on its
// target. A value whose cell END has landed still has one tick to go, which
// makes the next cell flat (the send's in-cell interpolation reads the start).
// When this is false - the steady state, i.e. all of ordinary playback - the
// slicer runs exactly one slice per event span and nothing ticks here.
bool Processor::wantsControlTick() const noexcept {
    if (!callRenders_) {
        return false;
    }
    return !resonanceSm_.isSettled() || !bodyDampingSm_.isSettled() || !breathDepthSm_.isSettled()
           || !tideDepthSm_.isSettled()
           || std::ranges::any_of(macroSm_, [](const Krate::DSP::GridDeliveredValue& s) noexcept {
                  return !s.isSettled();
              })
           || !fxReturnGainSm_.isSettled() || !fxWanderDepthSm_.isSettled() || !fxAzimuthDepthSm_.isSettled();
}

// Block-rate T3.9 (design 2.9, BR-092 / BR-093 / BR-212). The reference cell:
// a ControlClock of referenceTime(512, fs) samples (512, 557, 1024, 1115, 2048,
// 2229 at the six rates), handed to the slicer as SliceClocks::cell. The work
// that ran once per process() call - the effects composition, the send's
// three-state machine, the effects push, the wander predicate, the class-(b)
// targets and their snap - runs here once per cell tick, in that order (today's
// per-call order). Every send transition, counter step and composition is
// therefore at a position that is a function of absolute time, whatever the host
// block; at 44.1 kHz a 512-sample host block is one cell, so the 44.1 kHz / 512
// render keeps its cadence. The slicer runs onCell(p) before onControlTick(p) at
// the same sample and asks wantsControlTick() after it, so a target set here
// makes the engine tick at p advance towards it, as the per-call targets did.
// Never reads the cell's audio input.
//
// Block-rate T3.11: the tempo work runs here too, first - the synced travel
// rate (FR-056) and the send's BlockContext - so the tempo a cell renders with
// is read at the cell's own position.
void Processor::onCell(std::size_t offset) noexcept {
    if (!callRenders_) {
        return;
    }
    std::chrono::steady_clock::time_point decompT{};
    if (decompCall_) {
        decompT = std::chrono::steady_clock::now();
    }
    const std::size_t cellSamples = cell_.interval();

    restoreReverbAfterRecovery();  // SER-096, before this tick's bloom hand-off

    // FR-056; may dirty the VP generation, which the push at the end of this
    // function delivers. From the shared HostTransport (block-rate T3.41): the
    // cell's context, and whether this call's tempo is valid, which FR-056's
    // fallback to the free-running ID 404 rate needs (the kept tempo alone is
    // the last valid one, 120 before any).
    updateSyncedTravelRate(slicer_->transport().at(offset, cellSamples),
                           slicer_->transport().tempoValidThisCall());

    // Phase 10 FR-030. The send's BlockContext, from the shared HostTransport
    // (design 2.5, BR-141 / BR-142): one tempo validity rule (kTempoValid, finite,
    // above 0; else the last valid tempo, 120 before any) instead of the
    // hand-written guard this replaced. A host that stops sending a valid tempo
    // now keeps the last valid one (the design accepts it). SpectralDelay reads
    // only the tempo (spectral_delay.h:421).
    fxBlockCtx_ = slicer_->transport().at(offset, cellSamples);

    // Phase 10 FR-012 / plan section 3.3. The send's three-state machine, ONCE
    // PER reference-cell TICK and never per slice - `++bypassPredicateEvals_`
    // exactly once per tick, which SC-018 clause (c) asserts against the tick
    // count over a render whose blocks carry several MIDI slices. It runs BEFORE
    // pushEffectsParams() because it composes fxEffectiveReturnGain_ (FR-023a
    // lifts the return gain while the freeze is engaged) and raises the FR-008
    // reset request that onCut() takes at the next absolute chunk boundary, and
    // BEFORE setParamSmootherTargets() below, which targets that composed value
    // rather than the raw ID 1410 atomic.
    //
    // It takes the CELL's sample count: every counter it advances is a
    // wall-clock quantity advanced by the coming cell, so the bypass age, the
    // drain countdown and the freeze priming window count whole cells from
    // absolute tick positions, the same in every partition of the host's blocks.
    //
    // Phase 11 C-10 / FR-037-FR-039 (plan section 4). THE COMPOSED EFFECTS
    // TARGETS, and this is the ONLY place they are computed.
    //
    // ORDER IS NORMATIVE: it sits immediately ABOVE updateEffectsBypassState(),
    // which is the first of the three consumers, and therefore also above the
    // FR-010 wander ENGAGE predicate below and above setParamSmootherTargets().
    // All three read composedEffects_ instead of the raw ID 1410 / 1441 atomics.
    //
    // IT DOES NOT MOVE INTO THE SLICE LOOP. FR-012 fixes updateEffectsBypassState
    // at once per cell tick and the send's chunk machine (kFxSendChunkSamples) is
    // not slice-partitionable. The consequence - a MACRO first composes on the
    // NEXT cell tick, because macros_.setMacros() is refreshed by the engine-tick
    // pushes (onControlTick) and by the push at the end of this function - is the
    // RULED one-cell lag (ruling R13 (a), including the first cell after
    // activation, which composes from the matrix defaults): 11.6 ms at every
    // rate, the old one-block lag at 44.1 kHz / 512, well inside the class-(b)
    // smoothing both consumers already impose.
    //
    // THE DEEP HALF IS NOT LAGGED, and must not be: the two Effects-owned bases
    // ARE the raw ID 1410 / 1441 atomics, and FR-039 requires the send-stage skip
    // to be taken on exactly the same cells as before the composition existed.
    // pushEffectsMacroBases() is therefore called HERE, immediately above the
    // composition and above all three of its consumers - see its banner for the
    // three shipped Phase 10 properties a lagged deep path breaks.
    //
    // COST: one evaluateAll() (32 rows x one applyModCurve) per cell tick.
    pushEffectsMacroBases();
    composedEffects_ = macros_.computeEffectsTargets();
    ++composedEffectsRecomputes_;

    // BR-093: a Bypassed -> Active engage puts the chunk grid on absolute time
    // (the cell tick's position), so the send's STFT framing after a re-engage is
    // the same in every partition. A no-op where the fill already matches, which
    // is every engage at 44.1 kHz / 512.
    const bool sendWasBypassed = (fxSendState_ == FxSendState::Bypassed);
    updateEffectsBypassState(cellSamples);
    if (sendWasBypassed && fxSendRuns_) {
        anchorSendGrid(cell_.position());
    }

    advanceFxInputCells(cellSamples);              // SER-037, read by the push below
    pushEffectsParams();                           // Phase 10 D-2 / FR-021

    // Phase 10 FR-011. The two wander sources advance on EVERY block REGARDLESS
    // of any bypass state (C-3's final clause), so re-engaging the stage does not
    // restart a walk that was conceptually running - a restart would read as the
    // stereo image jumping rather than as one object that kept moving. This is
    // the counter SC-018 clause (b) compares against the cell-tick count under
    // BOTH bypass states, which is why the increment sits here and not inside
    // runWanderStage() - and it is incremented UNCONDITIONALLY. (Block-rate
    // T3.9: this region runs in onCell(), once per reference-cell tick, right
    // after the composition the wander predicate reads.)
    ++widthDriftBlocks_;

    // Block-rate T3.10 (BR-094): the wander predicate (FR-010 / FR-010a) and the
    // walks' advance are no longer decided here. Both run at every ENGINE tick
    // inside runWanderStage(), whatever the stage state (renderSlice() advances
    // the walks itself under the FR-040 probe), so the walk value at engine tick
    // k is a function of k alone and engage / disengage sit on engine ticks.

    // FR-059(b) (plan 3.5.4). THE TARGETS ARE SET AT EVERY cell TICK, HERE,
    // after the composition and the bypass machine they read
    // (fxEffectiveReturnGain_, composedEffects_.wanderDepth) - never from inside
    // onControlTick() - and at every position with a delivery
    // (onParamsDelivered(), block-rate T3.11), where an atomic can change.
    //
    // It is also LOAD-BEARING, not merely an optimisation. The slicer asks
    // wantsControlTick() AFTER this function returns, and an engine tick at
    // this same sample then advances every value towards the NEW target:
    // "targets set, then the tick advances" is what keeps the 44.1 kHz / 512
    // render's values in the same cells as before (block-rate T3.8). A target
    // set inside the tick would leave the predicate reading a settled value on
    // the first tick after every change.
    //
    // FR-047 / FR-059a. A preset load or a re-prepare (snapParamSmoothers_,
    // raised by pushAllSurfaces()) and the SC-005 bypass probe deliver the
    // whole step at once: every class-(b) value snaps onto the target just set,
    // so wantsControlTick() is false and the push below carries it.
    (void)retargetParamSmoothers();                // FR-059(b)

    // The push, unless an engine tick at this same sample will take it: a
    // snapped value reaches the voices at once, and the values delivered at this
    // tick reach them before the first note at this sample. Change-only: at a
    // tick where nothing moved it pushes nothing.
    if (!(engine_->controlClock().atTick() && wantsControlTick())) {
        pushVoiceParams();    // FR-042: the 37 VP values
        pushMacroSurfaces();  // FR-043: macros + the 27 VP/AE bases
    }

    if (decompCall_) {
        (void)decompLap(decompNs_[static_cast<std::size_t>(DecompStage::PreSlice)], decompT);
    }
}

// Block-rate T3.9 (BR-093). FR-008's deferred reset fires at an ABSOLUTE
// multiple of kFxSendChunkSamples: while it is due, the slicer ends a slice at
// the next one (callStartPos_ is the engine clock at offset 0 of this call), and
// onCut() takes it there. At 44.1 kHz / 512 the first multiple at or after an
// engage is the engage itself, where the old "next fill-chunk boundary" fired.
std::size_t Processor::nextCut(std::size_t from) const noexcept {
    if (!fxResetDue_) {
        return std::numeric_limits<std::size_t>::max();
    }
    const auto chunk = static_cast<std::int64_t>(fxSendChunk_);  // block-rate T5.4
    const std::int64_t absolute = callStartPos_ + static_cast<std::int64_t>(from);
    const std::int64_t toBoundary = (chunk - absolute % chunk) % chunk;
    return from + static_cast<std::size_t>(toBoundary);
}

// The reset at that boundary. The fill of an anchored grid is 0 on a multiple
// of kFxSendChunkSamples, so clearFifos() leaves the grid anchored.
void Processor::onCut(std::size_t /*offset*/) noexcept {
    if (!fxResetDue_) {
        return;
    }
    spectralDelay_.reset();  // spectral_delay.h:242 - allocation-free
    ++spectralDelayResets_;  // FR-041 clause 2
    fxResetDue_ = false;
    clearFifos();
}

// FR-033, in whole (amended by the block-rate audit, ruling R14 (a)).
// AetherReverb::getLatencySamples() returns `spectralEnabled_ ? diffusionLatency_
// : 0` and makeSeraphisReverbConfig pins the stage on at 1024 (the size at 44.1
// kHz), so this reports the diffusion latency, equal in ms at every rate (23.22
// ms: 1024 samples at 44.1 kHz, 1115 at 48, 2229 at 96, 4458 at 192 kHz) - 1024
// before the first prepare, and the prepared rate's value after every
// setupProcessing, unchanged by every parameter. It changes only with the rate,
// which the host re-reads after setupProcessing; no parameter moves it, hence no
// announcement (and no IComponentHandler to make one on; plan §1.3 C-1/C-2). The
// 0 branch is only reachable between construction and initialize(), or after
// terminate().
uint32 PLUGIN_API Processor::getLatencySamples() {
    if (reverb_ == nullptr) {
        return 0;
    }
    return static_cast<uint32>(reverb_->getLatencySamples());
}

// BR-136 (block-rate design 2.6): the reverb tail is by design near-infinite and
// the processor never asserts silence (process(), FR-024's silence-flag clause),
// so the tail is kInfiniteTail at every rate, as Iterum and Membrum report. No
// member is read, so any host thread may call it.
uint32 PLUGIN_API Processor::getTailSamples() {
    return Krate::Plugins::tailSamplesFromSeconds(0.0, processSetup.sampleRate, true);
}

// FR-090 - FR-094 (plan 5.5). Reading state is safe CONCURRENTLY WITH
// process(): no prepare() is reachable from here; every scalar written below is
// a std::atomic<> member of a parameter pack; the four SpectralState payloads go
// into a STAGING buffer the audio thread is not reading (plan 3.7's three-buffer
// ring); and the only thing written toward the audio thread is ONE release
// store, in requestPushAllSurfaces().
//
// (polyphony in particular enters the engine's domain only through
// pushGlobalParams(), on the audio thread, via clampPolyphony.)
tresult PLUGIN_API Processor::setState(IBStream* state) {
    if (state == nullptr) {
        return kResultFalse;
    }

    // The one reader of the Seraphis state layout (parameters/component_state.h).
    // The version int32 is the ONE mandatory field: a stream too short to carry
    // it, or from a FUTURE version, is refused before anything is stored
    // (FR-093). Every older version is a strict prefix of the current layout, so
    // there is no version-aware branch (Phase 10 C-8/FR-033): a short stream
    // leaves every field it does not reach at its registered default.
    ComponentState loaded;
    if (readComponentState(state, loaded) != kResultTrue) {
        return kResultFalse;
    }

    // Plan 3.7 step 1. Pick a staging buffer that is neither published nor being
    // copied, BEFORE any payload is written into it.
    const std::size_t w = pickStagingBuffer();

    applyGlobalState(loaded.global, globalParams_);
    applyMacroState(loaded.macro, macroParams_);
    applyCloudState(loaded.cloud, cloudParams_);
    applyMorphState(loaded.morph, morphParams_);
    applyLifeModState(loaded.life, lifeParams_);
    applyBodyState(loaded.body, bodyParams_);
    applyAtmosphereState(loaded.atmosphere, atmosParams_);
    applyAetherState(loaded.aether, aetherParams_);
    applyEffectsState(loaded.effects, effectsParams_);

    // A payload the stream did not carry (every version-1 stream, a truncated
    // v2) or that the decoder rejected takes the FACTORY state its dropdown
    // names, never the zero-initialised array: a published all-zero
    // SpectralState is valid (numPartials 0 skips the ratio loop) and would
    // install four SILENT slots (plan 3.7).
    for (std::size_t s = 0; s < spectralSlotsStaging_[w].size(); ++s) {
        spectralSlotsStaging_[w][s] =
            loaded.payloadLoaded[s] ? loaded.payloads[s]
                                    : factoryStates_[clampFactoryIndex(loaded.morph.slot[s])];
    }

    // Phase 11 FR-034a / plan 6.4. The stream's [partials] block replaces the
    // override table. A stream that carries none (anything saved before Phase
    // 11) reads as no overrides and CLEARS the instance's partial edits: a load
    // is decided by the stream alone (user ruling 2026-12-01).
    for (std::size_t i = 0; i < partialPanStaging_.size(); ++i) {
        partialPanStaging_[i].store(loaded.partials.pan[i], std::memory_order_relaxed);
    }
    partialPanOverrideBits_.store(loaded.partials.panOverrideBits, std::memory_order_relaxed);
    partialMaskBits_.store(loaded.partials.maskBits, std::memory_order_relaxed);

    // Phase 11 plan 6.2a. setState() OVERWRITES the message-thread mirror
    // wholesale, from the buffer it has just filled - AFTER the load chain, not
    // at the seeding loop above, so the mirror holds the stream's four payloads
    // rather than the factory states the seed put there. Both arrays are written
    // by THIS thread, so no synchronisation is involved.
    //
    // The dropdown tracker is re-armed in the same breath: without it the next
    // stageSlotEdit() would see morphParams_.slot[s] differing from a stale
    // lastAuthoredSlotStateId_ and re-seed the mirror from the factory table,
    // silently discarding the payloads this stream just loaded.
    spectralSlotsAuthoring_ = spectralSlotsStaging_[w];
    for (std::size_t s = 0; s < lastAuthoredSlotStateId_.size(); ++s) {
        lastAuthoredSlotStateId_[s] = morphParams_.slot[s].load(std::memory_order_relaxed);
    }

    // Plan 3.7 step 3: publish, then advance the cursor. The store is the ONLY
    // thing that makes the buffer visible to the audio thread, and it happens
    // after every byte of it has been written.
    spectralSlotsHandoff_.store(static_cast<int>(w), std::memory_order_release);
    stagingWriteCursor_ = static_cast<int>((w + 1u) % spectralSlotsStaging_.size());

    // FR-047 / SC-023. ONE release store. pushAllSurfaces()' body runs at the
    // top of process(); calling it here would be a data race on ~40 tracker
    // scalars, because setState() may legally run concurrently with process().
    if (!gDisablePresetLoadPush.load(std::memory_order_relaxed)) {
        requestPushAllSurfaces();
    }
    // Block-rate design 2.3 / 2.4 (T3.11). The slicer's atomic request: a host
    // curve value still waiting for its reference-cell tick was sent BEFORE this
    // load and must never overwrite it, so the audio thread drops every pending
    // value at its next call (and before every later curve delivery) and gives
    // one onParamsDelivered() at the first slice, where the trackers
    // pushAllSurfaces() invalidated push the loaded values.
    slicer_->requestStateLoaded();

    // Phase 11 FR-034a / plan 6.4. A LOADED override reaches the voices the ONE
    // legal way: the release store the next process() call consumes with
    // exchange(false, acquire) beside pushSpectralStatesIfPending(). setState()
    // runs on the MESSAGE thread, and repushPartialOverrides() writes
    // HarmonicCloud state process() concurrently reads and writes, so calling
    // the fan-out from here would be a data race - exactly what plan 6.2's
    // kinds 2 and 3 defer for. Published on every load, so an absent block's
    // cleared table reaches the voices too.
    partialOverridesPending_.store(true, std::memory_order_release);
    return kResultOk;
}

// FR-090 / FR-094. Stream layout is FIXED (Phase 10 spec C-8): little-endian,
// 2868 bytes = the version int32 + 85 floats + 22 int32 + four 541-byte
// SpectralState payloads (2596 through [effects]) + Phase 11's 272-byte
// [partials] block. Phase 9's v2 layout was 2532 bytes (73 floats + 18 int32);
// the [effects] block of 12 floats + 4 int32 is APPENDED after it, and FR-034a's
// [partials] block is APPENDED after THAT - which is what keeps every older
// stream a strict byte prefix from offset 4 on and lets the EOF-safe loader
// chain migrate with no version-aware branch.
//
// THE VERSION INT32 STILL READS 3. Phase 11 adds no format version: an append
// plus an EOF-safe loader is the whole migration (spec Non-goals, FR-034a).
//
// IT NEVER READS spectralSlots_. That array is audio-thread-owned (plan 3.7's
// ownership table) and a message-thread read of it would be a data race whose
// visible symptom is a TORN SpectralState in the saved preset - exactly what a
// host that automates a CFG dropdown while saving would hit. The two
// message-thread-safe sources are used instead: the published staging buffer
// while a handoff is outstanding, and (Phase 11 plan 6.2a) the message-thread
// authoring mirror otherwise - which is itself seeded from the immutable factory
// table, so pre-Phase-11 streams are byte-identical to what this wrote before.
tresult PLUGIN_API Processor::getState(IBStream* state) {
    if (state == nullptr) {
        return kResultFalse;
    }

    // Phase 11 plan 6.2a. Reconcile the message-thread mirror with the 409-412
    // dropdowns BEFORE it is read below. getState() runs on the message thread,
    // exactly like setState() and notify(), so this is the same owner writing.
    syncAuthoringMirrorFromDropdowns();

    ComponentState snapshot;
    snapshot.global = toGlobalState(globalParams_);
    snapshot.macro = toMacroState(macroParams_);
    snapshot.cloud = toCloudState(cloudParams_);
    snapshot.morph = toMorphState(morphParams_);
    snapshot.life = toLifeModState(lifeParams_);
    snapshot.body = toBodyState(bodyParams_);
    snapshot.atmosphere = toAtmosphereState(atmosParams_);
    snapshot.aether = toAetherState(aetherParams_);
    snapshot.effects = toEffectsState(effectsParams_);

    // Block-rate design 2.3 (T3.11). A host curve value still waiting for its
    // reference-cell tick (or flushed in a call with no samples) is part of the
    // state: each pending (id, normalized) pair is laid onto this LOCAL image
    // with the parameter's own taper - the same handler onParam() uses, applied
    // to a copy of the pack, never to the live packs and never through
    // markDirty(), so nothing the audio thread reads is written here. The
    // pairs are the slicer's atomics, read whole from any thread.
    slicer_->readPending([&snapshot](Vst::ParamID id, double normalized) {
        layPendingValue(snapshot, id, normalized);
    });

    // The four payloads that MorphParams has no source for (FR-041b). The
    // published staging buffer while a handoff is outstanding, else (Phase 11
    // plan 6.2a) the message-thread authoring mirror, kept in step with the
    // dropdowns by the sync above and with the stream by setState(); never the
    // audio-thread-owned spectralSlots_.
    const int published = spectralSlotsHandoff_.load(std::memory_order_acquire);
    // The negative test runs FIRST, so the width comparison is size_t vs size_t
    // and never a signed/unsigned mix.
    const bool havePublished =
        published >= 0
        && static_cast<std::size_t>(published) < spectralSlotsStaging_.size();
    for (std::size_t s = 0; s < snapshot.payloads.size(); ++s) {
        snapshot.payloads[s] = havePublished
                                   ? spectralSlotsStaging_[static_cast<std::size_t>(published)][s]
                                   : spectralSlotsAuthoring_[s];
    }

    // Phase 11 FR-034a: the message thread's own override table at this instant.
    for (std::size_t i = 0; i < snapshot.partials.pan.size(); ++i) {
        snapshot.partials.pan[i] = partialPanStaging_[i].load(std::memory_order_relaxed);
    }
    snapshot.partials.panOverrideBits = partialPanOverrideBits_.load(std::memory_order_relaxed);
    snapshot.partials.maskBits = partialMaskBits_.load(std::memory_order_relaxed);

    // The one writer of the Seraphis state layout (parameters/component_state.h)
    return writeComponentState(snapshot, state) == kResultTrue ? kResultOk : kResultFalse;
}

// ==============================================================================
// Private helpers
// ==============================================================================

// FR-042 / FR-043. The slicer hands each delivered value here (block-rate
// design 2.3, T3.7, T3.11): a Discrete point at its own offset, a Continuous
// value (the host's curve, linear between the points of a call and from the
// previous call's end value, ruling R21 (b)) at a reference-cell tick (ruling
// R1 (a)). The shared reader drops a non-finite point and clamps to [0, 1]
// (BR-144's hygiene). The value reaches the DSP in onParamsDelivered() at this
// same position, never at a bare host block start.
void Processor::onParam(Vst::ParamID id, double normalized,
                        Krate::Plugins::AutomationPolicy /*policy*/) noexcept {
    routeParam(id, normalized);
    // The slicer decides the engine tick at this position after this delivery
    // and before onParamsDelivered(); nothing in between moves a smoother.
    tickPushesAtSlice_ =
        engine_ != nullptr && engine_->controlClock().atTick() && wantsControlTick();
}

// Dispatch is by ID RANGE (plugin_ids.h:79-80), not by an enumeration of the
// eight IDs, so a Phase 9 parameter added inside 0-99 or 100-199 reaches its
// pack without touching this function; anything outside every range is ignored
// rather than misrouted.
//
// RT-safe: no allocation, no locking, no I/O. Every store beneath this is a
// relaxed std::atomic write in the parameter packs.
void Processor::routeParam(Vst::ParamID id, Vst::ParamValue value) noexcept {
    if (id < kGlobalParamRangeEnd) {
        // Every ID in this band is ENG or processor-local, so there is no
        // generation to bump: kSeedId, kPolyphonyId and kSoftLimitId are
        // delivered by pushGlobalParams()' own on-change trackers.
        handleGlobalParamChange(globalParams_, id, value);
    } else if (id < kMacroParamRangeEnd) {
        handleMacroParamChange(macroParams_, id, value);
    } else if (id < kCloudParamRangeEnd) {
        handleCloudParamChange(cloudParams_, id, value);
        markDirty(id);
    } else if (id < kMorphParamRangeEnd) {
        handleMorphParamChange(morphParams_, id, value);
        markDirty(id);
    } else if (id < kLifeModParamRangeEnd) {
        handleLifeModParamChange(lifeParams_, id, value);
        markDirty(id);
    } else if (id < kBodyParamRangeEnd) {
        handleBodyParamChange(bodyParams_, id, value);
        markDirty(id);
    } else if (id < kAtmosParamRangeEnd) {
        handleAtmosphereParamChange(atmosParams_, id, value);
        markDirty(id);
    } else if (id < kAetherParamRangeEnd) {
        handleAetherParamChange(aetherParams_, id, value);
        markDirty(id);
    } else if (id < kEffectsParamRangeEnd) {
        // FR-018. ONE MORE RUNG on the range ladder, never a 107-case switch.
        // handleEffectsParamChange ignores any ID inside 1400-1499 that C-6
        // does not name, so the reserved tail of the band costs one compare.
        handleEffectsParamChange(effectsParams_, id, value);
        markDirty(id);
    }
    // else: an ID outside every shipped range - ignored.
}

// FR-024a clauses 1-2. Called ONLY from process(), which has already
// established that engine_ is non-null and that the processor is prepared.
//
// Every push here is ON CHANGE ONLY. Re-calling setPolyphony() unconditionally
// is wrong twice over: it re-arms the voice-sum smoother (sumGain_.setTarget(...),
// seraphis_engine.h:349) every block, and setVoiceCount walks the allocator's
// excess-slot loop (:339-348) for nothing.
//
// clampPolyphony() (parameters/global_params.h:62) is MANDATORY here, not
// decorative. setPolyphony clamps to [1, kMaxVoices] (seraphis_engine.h:322)
// and getPolyphony() returns the CLAMPED value (:665), so if the stored atomic
// could hold an out-of-range number - which a hand-written or corrupt state
// stream carrying 0, 20 or a negative int32 can produce - the comparison below
// would be true on EVERY BLOCK, FOREVER: exactly the per-block sumGain_ re-arm
// and excess-slot walk this function exists to prevent. Clamping at the single
// conversion point puts both sides of the comparison in the same domain, so the
// detector converges after one push.
//
// setPolyphonyCalls_ is a test-only counter. It is a plain std::size_t written
// only from the audio thread and read only from the test thread once the render
// has completed; no atomic is needed.
//
// @par Real-Time Safety: allocation-free, lock-free, exception-free. Every
//      atomic is read relaxed; every engine setter is noexcept and
//      allocation-free (setPolyphony is documented allocation-free at
//      seraphis_engine.h:319-321 because prepare() prepares all kMaxVoices
//      slots).
void Processor::pushGlobalParams() noexcept {
    const std::size_t poly =
        clampPolyphony(globalParams_.polyphony.load(std::memory_order_relaxed));
    if (poly != lastPushedPolyphony_) {  // ON CHANGE ONLY
        engine_->setPolyphony(poly);     // seraphis_engine.h:321
        // Re-read POST-CLAMP rather than storing `poly`, so the tracker records
        // what the engine actually holds - the same value the comparison above
        // will be made against next block.
        lastPushedPolyphony_ = engine_->getPolyphony();  // :665
        ++setPolyphonyCalls_;
        // Phase 11 FR-030 (plan 6.3, T011). CALL SITE 5 of six: a POLYPHONY
        // change. The fan-outs already write all kMaxVoices slots
        // (seraphis_engine.h's "kMaxVoices, NOT getPolyphony()" banner), so a
        // newly usable slot carries the override the moment it becomes usable -
        // this re-push is the belt to that braces, and it costs nothing on the
        // steady-state path because setPolyphony itself is ON CHANGE ONLY.
        //
        // IT IS NOT SUFFICIENT ON ITS OWN, and must not be read as if it were:
        // it runs BEFORE this block's macros_.apply(), and apply() writes only
        // voices [0, getPolyphony()) - so the slots that just entered that loop
        // have their positionOverridden_ wiped by the first setStereoSpread they
        // ever receive, AFTER this call. The repair for that is the extent half
        // of the composed-spread tracker in renderSlice(), which fires on the
        // very next slice; see the banner at CALL SITE 2.
        repushPartialOverrides();
    }

    // NO setOutputSaturation BLOCK HERE. Phase 10 D-2 / FR-021 moved it to
    // pushEffectsParams(), which is now the SOLE writer on that setter: two
    // independent on-change trackers driving one setter is last-writer-wins with
    // no convergence, so toggling ID 2 off->on after setting ID 1400 to 0.8 used
    // to revert the engine to 0.15f until ID 1400 next moved. kSoftLimitId keeps
    // its shipped meaning as the GATE, read there.

    // FR-045, the two Phase 9 ENG values. BOTH are on-change only, and that is not
    // an optimisation: SeraphisEngine::setSeed re-derives all sixteen voice seeds
    // (seraphis_engine.h:352-357), AetherReverb::setSeed is documented a mid-render
    // drift/tide discontinuity (aether_reverb.h:2351-2358), and
    // setAtmosphereFreeze is configure-time on every voice. Re-pushing an
    // unchanged value is a discontinuity for nothing, which is also why kSeedId is
    // exempt from SC-005 clauses 1-3.
    const int seedIndex = globalParams_.seedIndex.load(std::memory_order_relaxed);
    if (seedIndex != lastPushedSeedIndex_) {  // ON CHANGE ONLY
        // C-10's curated table is the ONLY seed source; the parameter carries an
        // INDEX, never the constant.
        const std::uint32_t seed = kSeedValues[clampSeedIndex(seedIndex)];
        engine_->setSeed(seed);  // seraphis_engine.h:353
        reverb_->setSeed(seed);  // aether_reverb.h:2361
        lastPushedSeedIndex_ = seedIndex;
        ++engSeedPushes_;
        // Phase 11 FR-030 (plan 6.3, T011). CALL SITE 3 of six: the SEED BURST.
        // HarmonicCloud::setSeed does positionOverridden_.fill(false)
        // (harmonic_cloud.h:701-706) - it clears the PAN overrides only, masked_
        // is untouched - so an authored pan would silently revert to the freshly
        // re-drawn FR-021 scatter. On change only, like the burst itself.
        repushPartialOverrides();
    }

    const bool freeze = atmosParams_.freeze.load(std::memory_order_relaxed);
    if (!lastPushedFreezeValid_ || freeze != lastPushedFreeze_) {  // ON CHANGE ONLY
        engine_->setAtmosphereFreeze(freeze);  // seraphis_engine.h:551
        lastPushedFreeze_ = freeze;
        lastPushedFreezeValid_ = true;
        ++engFreezePushes_;
    }
}

// Phase 10 D-2 / FR-021 (plan 2.5.4). THE SINGLE WRITER on
// SeraphisEngine::setOutputSaturation on the audio thread. Called ONCE per
// process() call from the pre-slice block, never per slice - the hoist is valid
// for the same stated reason every other pre-slice push is hoisted:
// processParameterChanges() ran at the top of process() and took the LAST point
// of every queue, so neither atomic can change within a process() call.
//
// The pushed quantity is COMPOSED: kSoftLimitId (ID 2) keeps its shipped meaning
// as a GATE - off means no output saturation at all - and kFxSaturationId
// (ID 1400) supplies the amount that gate passes. Change detection is on the
// COMPOSED value, not on the two inputs separately: detecting on the gate as
// well would re-push kOutputSaturation the moment ID 2 was toggled off and on,
// silently discarding ID 1400's amount.
//
// engSoftLimitPushes_ is the EXISTING Phase 9 counter, incremented from here, so
// no Phase 9 cadence assertion moves.
//
// EVERYTHING BELOW STEP 1 IS FR-022 / FR-025 / FR-026 / FR-027, and every one of
// them is ON CHANGE ONLY against its own tracker, each push counted in
// effectsPushes_ (FR-041 clause 3). Re-pushing an unchanged value is not free:
// every SpectralDelay setter re-targets a parameter smoother the component
// advances once per spectral frame, and the seed burst below redraws ~2052 RNG values.
//
// IDs 1410, 1440, 1441 and 1443 are DELIBERATELY ABSENT. 1410, 1441 and 1443 are
// the three class-(b) smoothers (FR-038b clause 2) whose targets are set in
// setParamSmootherTargets(), and 1440 is pushed inside the wander stage on the
// 64-sample control grid. ID 1430 IS here (step 7), but as the COMPOSED
// `freezeReady` of plan D-5 rather than as a blind push of its atomic.
//
// @par Real-Time Safety: allocation-free, lock-free, exception-free. Every read
//      is a relaxed atomic load; every write is a component setter that stores a
//      scalar and re-targets a smoother. The ONE unbounded-looking step is the
//      seed burst, which is bounded by construction (2 x numBins) and is the
//      second burst site SC-011 gates.
void Processor::pushEffectsParams() noexcept {
    // ---- 1. ID 1400 - the composed single writer (D-2 / FR-021) -------------
    const bool soft = globalParams_.softLimit.load(std::memory_order_relaxed);
    const float amount =
        soft ? effectsParams_.saturation.load(std::memory_order_relaxed) : 0.0f;
    if (!lastPushedSaturationValid_ || amount != lastPushedSaturation_) {  // ON CHANGE ONLY
        engine_->setOutputSaturation(amount);  // seraphis_engine.h:672
        lastPushedSaturation_ = amount;
        lastPushedSaturationValid_ = true;
        ++engSoftLimitPushes_;
    }

    // ---- 2. The seed (FR-026, FR-027) --------------------------------------
    // The send's OWN tracker, not lastPushedSeedIndex_: setupProcessing() already
    // ran this burst once, so the first process() after a prepare must not repeat
    // it - and the engine/reverb tracker is invalidated on a Reprepared scope
    // while this one is not.
    //
    // seedRng THEN reset, the order the header documents (:295-296) and the same
    // two calls setupProcessing() makes, so the post-seed state is a pure function
    // of the seed rather than of ASLR (:223-224, :279-284).
    //
    // THE FIFOs ARE NOT CLEARED HERE. fxFifoClearDue_ defers that to the top of
    // runSendStage(), before any partial chunk-loop state is live: clearing them
    // from inside the loop would zero fxChunkFill_ and then subtract 512 from a
    // std::size_t, wrapping to ~2^64 and hanging the audio thread (plan R-13).
    const auto fxSeedIndex =
        static_cast<int>(clampSeedIndex(globalParams_.seedIndex.load(std::memory_order_relaxed)));
    if (fxSeedIndex != lastPushedFxSeedIndex_) {  // ON CHANGE ONLY
        const std::uint32_t seed = kSeedValues[static_cast<std::size_t>(fxSeedIndex)];
        spectralDelay_.seedRng(seed);  // spectral_delay.h:297
        spectralDelay_.reset();        // :242
        ++spectralDelayResets_;        // FR-041 clause 2
        fxFifoClearDue_ = true;

        // TWO DISTINCT SALTS (C-5 / FR-024a clause 3). Identical salts would make
        // width and azimuth walk in lockstep off one stream, which reads as a
        // single moving object rather than as two independent ones.
        widthDrift_.setSeed(seed ^ kFxWidthDriftSalt);  // brownian_drift.h:145
        widthDrift_.reset();                            // :133
        azimuthDrift_.setSeed(seed ^ kFxAzimuthDriftSalt);
        azimuthDrift_.reset();

        // reset() emptied the frozen spectrum too: a freeze that is on is primed
        // and captured again (step 7) instead of holding that silence.
        fxLiveSamplesSinceEngage_ = 0;

        lastPushedFxSeedIndex_ = fxSeedIndex;
        ++effectsPushes_;
    }

    // The first push after every prepare delivers the WHOLE registered set: the
    // component still holds its own construction defaults at this point, which
    // are not the C-6 ones (see the tracker banner in processor.h).
    const bool first = !lastPushedFxValid_;

    // ---- 3. IDs 1411, 1412, 1416, 1417 -------------------------------------
    const float delayTimeMs = effectsParams_.delayTimeMs.load(std::memory_order_relaxed);
    if (first || delayTimeMs != lastPushedFxDelayTimeMs_) {
        spectralDelay_.setBaseDelayMs(delayTimeMs);  // spectral_delay.h:425
        lastPushedFxDelayTimeMs_ = delayTimeMs;
        ++effectsPushes_;
    }

    const float spreadMs = effectsParams_.delaySpreadMs.load(std::memory_order_relaxed);
    if (first || spreadMs != lastPushedFxSpreadMs_) {
        spectralDelay_.setSpreadMs(spreadMs);  // :432
        lastPushedFxSpreadMs_ = spreadMs;
        ++effectsPushes_;
    }

    const float diffusion = effectsParams_.delayDiffusion.load(std::memory_order_relaxed);
    if (first || diffusion != lastPushedFxDiffusion_) {
        spectralDelay_.setDiffusion(diffusion);  // :489
        lastPushedFxDiffusion_ = diffusion;
        ++effectsPushes_;
    }

    const float stereoWidth = effectsParams_.delayWidth.load(std::memory_order_relaxed);
    if (first || stereoWidth != lastPushedFxStereoWidth_) {
        spectralDelay_.setStereoWidth(stereoWidth);  // :512
        lastPushedFxStereoWidth_ = stereoWidth;
        ++effectsPushes_;
    }

    // ---- 4. IDs 1414 + 1415 TOGETHER (FR-016a) ------------------------------
    // The compensated feedback is a function of BOTH, so it is recomputed and
    // re-pushed whenever EITHER moves. A build that recomputed only on a feedback
    // change would leave the uncompensated value installed when the tilt alone
    // moved - and at feedback 0.95 with tilt +1 that puts 243 of 513 bins above
    // unity loop gain, where tanh(delayedMag * binFeedback) (:751-767) has a
    // stable non-zero fixed point and the bins sustain forever.
    //
    // The divisor is the NAMED helper in effects_params.h - never an inline
    // literal here - because SC-005 clause 1's 513-bin sweep evaluates the same
    // expression from another translation unit.
    const float feedback = effectsParams_.delayFeedback.load(std::memory_order_relaxed);
    const float tilt = effectsParams_.delayTilt.load(std::memory_order_relaxed);
    const bool tiltMoved = first || tilt != lastPushedFxTilt_;
    if (tiltMoved || feedback != lastPushedFxFeedback_) {
        spectralDelay_.setFeedback(Seraphis::tiltCompensatedFeedback(feedback, tilt));  // :460
        lastPushedFxFeedback_ = feedback;
        ++effectsPushes_;
    }
    if (tiltMoved) {
        spectralDelay_.setFeedbackTilt(tilt);  // :468 - pushed UNCHANGED
        lastPushedFxTilt_ = tilt;
        ++effectsPushes_;
    }

    // ---- 5. IDs 1418 + 1419 -------------------------------------------------
    const bool sync = effectsParams_.delaySync.load(std::memory_order_relaxed);
    if (first || sync != lastPushedFxSync_) {
        spectralDelay_.setTimeMode(sync ? 1 : 0);  // :524
        lastPushedFxSync_ = sync;
        ++effectsPushes_;
    }

    const int syncNote = effectsParams_.delaySyncNote.load(std::memory_order_relaxed);
    if (first || syncNote != lastPushedFxSyncNote_) {
        spectralDelay_.setNoteValue(syncNote);  // :532 - clamps to [0, 9] itself
        lastPushedFxSyncNote_ = syncNote;
        ++effectsPushes_;
    }

    // ---- 6. ID 1413 ---------------------------------------------------------
    const int spreadDirection = effectsParams_.spreadDirection.load(std::memory_order_relaxed);
    if (first || spreadDirection != lastPushedFxSpreadDirection_) {
        // toSpreadDirection() clamps before the static_cast, which is what keeps a
        // corrupt state blob out of an out-of-range enum (dropdown_mappings.h:344).
        spectralDelay_.setSpreadDirection(toSpreadDirection(spreadDirection));  // :439
        lastPushedFxSpreadDirection_ = spreadDirection;
        ++effectsPushes_;
    }

    // ---- 7. ID 1430 - the PRIMED freeze push (FR-023a, plan D-5) ------------
    // WHY THIS IS NOT A BLIND PUSH OF THE ATOMIC. processSpectralFrame captures
    // on the first frame where `freezing && !wasFrozen_` (spectral_delay.h:
    // 677-688), reading the STFT's CURRENT analysis frame. From the C-6 defaults
    // the send has been bypassed since prepare (FR-023a's whole subject), so at
    // the instant of a freeze-FORCED engage that frame is prepare-time zeros or a
    // stale, fully-drained tail: capturing it gives a SILENT frozen spectrum, and
    // "engaging 1430 alone is audible" - the point of FR-023a - fails for an
    // implementation that follows it literally.
    //
    // So the engage waits until the send has consumed fxFreezePrimeSamples_ of
    // LIVE bus (2 x kDefaultFFTSize = four hops = two analyses on wholly-live
    // frames = 42.7 ms at 48 kHz, far inside SC-007's 200 ms measurement point).
    // updateEffectsBypassState() ran earlier in THIS call (:946), so both the
    // state and the counter are this block's.
    //
    // FREEZE-OFF IS NEVER DEFERRED: freezeReady falls in the same block freezeOn
    // does, because it is a conjunction with it. And the tracker holds the
    // COMPOSED value, so the deferred engage pushes exactly once.
    //
    // LIVE IS NOT ENOUGH, IT HAS TO SOUND (SER-037). A freeze stored in a preset or
    // a project is on before the first note, and the live bus it would capture is
    // silence. So a primed freeze over a silent input waits, with the send running
    // as a normal delay, until the input is above the floor and has stopped
    // rising, or has been above it for 2 s. A freeze pressed while sound is present
    // captures at once; one that is captured is never questioned again. The levels
    // are those of whole reference cells (advanceFxInputCells()).
    const bool freezeOn = effectsParams_.spectralFreeze.load(std::memory_order_relaxed);
    bool freezeReady = freezeOn && (fxSendState_ == FxSendState::Active)
                       && fxLiveSamplesSinceEngage_ >= fxFreezePrimeSamples_;
    if (freezeReady && !lastPushedFxFreezeReady_) {
        const bool sounds = fxInputLastCellPeak_ > kFreezeSoundFloor;
        const bool settled = fxInputLastCellPeak_ <= kFxFreezeSettledRatio * fxInputPrevCellPeak_
                             || fxSoundSamples_ >= fxFreezeMaxRiseSamples_;
        freezeReady = sounds && (!fxFreezeWaitsForSound_ || settled);
        fxFreezeWaitsForSound_ = !freezeReady;
    } else if (!freezeOn) {
        fxFreezeWaitsForSound_ = false;
    }
    if (first || freezeReady != lastPushedFxFreezeReady_) {  // ON CHANGE ONLY
        spectralDelay_.setFreezeEnabled(freezeReady);  // spectral_delay.h:479
        lastPushedFxFreezeReady_ = freezeReady;
        ++effectsPushes_;
    }

    // ---- 8. ID 1442 - ONE value, BOTH drifts (FR-025) -----------------------
    // The two differ ONLY by seed salt, so they never move in lockstep. A build
    // that pushed one drift only is invisible in audio - the other simply wanders
    // at its prepared kDefaultSmoothness - which is why FR-041 gives this its own
    // assertion rather than trusting the render.
    const float wanderRate = effectsParams_.wanderRate.load(std::memory_order_relaxed);
    if (first || wanderRate != lastPushedFxWanderRate_) {
        widthDrift_.setSmoothness(wanderRate);  // brownian_drift.h:152
        azimuthDrift_.setSmoothness(wanderRate);
        lastPushedFxWanderRate_ = wanderRate;
        ++effectsPushes_;
    }

    lastPushedFxValid_ = true;
}

// FR-024 steps 2-6, in the order tests/test_helpers/seraphis_chain.h:190-259
// models them. Called ONLY from process(), which has already established that
// engine_, reverb_, outL and outR are non-null and that 0 < n <= 2048.
//
// FR-027: nothing here mirrors processOutputStage's internal 64-sample loop.
// The engine's own banner (seraphis_engine.h:506-511) states it is "a CADENCE
// CHOICE, NOT A SIZE CONSTRAINT ... Phase 8 must not copy the loop as if it
// were a requirement."
//
// @par Real-Time Safety: allocation-free, lock-free, exception-free. The
//      scratch vectors were sized once in setupProcessing() and are indexed
//      through .data() / operator[], never .at() (which throws).
void Processor::renderSlice(float* outL, float* outR, std::size_t n) noexcept {
    // Phase 11 SC-007's strict `>`. ONE increment per SLICE - deliberately the
    // opposite cadence to effectsStageProcessCalls_ (once per CALL), because the
    // criterion is precisely that the slice count EXCEEDS the publish-attempt
    // count on any render carrying MIDI or an unsettled class-(b) smoother.
    ++renderSlices_;

    // Phase 11.5 Step 0, same gate as process()'s copy: FALSE on every shipping
    // path, so this function pays five always-false branches per slice and no
    // clock read.
    const bool decomp = processDecompInstrumented_;
    std::chrono::steady_clock::time_point decompT{};
    if (decomp) {
        decompT = std::chrono::steady_clock::now();
    }

    // 2. Macros -> engine, and the Aether-owned half -> reverb.
    //
    //    Applied EVERY SLICE even at Phase 8's neutral macro defaults (FR-034):
    //    computeAetherTargets() is what pushes the reverb's eight controls, and
    //    "inert" describes the macro VALUES, not the push.
    macros_.apply(*engine_);                                      // macro_matrix.h:623

    // Phase 11 FR-030 (plan 6.3, T011). CALL SITE 2 of six, and the one that
    // catches the defect this task exists for.
    //
    // apply() above just pushed the COMPOSED CloudStereoSpread into every voice,
    // and HarmonicCloud::setStereoSpread wipes positionOverridden_ on any VALUE
    // change (harmonic_cloud.h:535-547). The trigger is therefore keyed on the
    // composed value - read back as the value the cloud actually STORED - and
    // NOT on ParamID 207: Bloom writes this target through the macro matrix, so
    // a macro-ring sweep with the deep knob held still clears every authored pan
    // while a ParamID-keyed tracker sees nothing (SC-014 arm 6). The deep path is
    // covered too, because 207 is this target's setTargetBase origin.
    //
    // The re-push is IMMEDIATE, not deferred through partialOverridesPending_:
    // the clearing and the render it would corrupt are in this same slice, so a
    // flag consumed by the NEXT process() call would publish one whole block of
    // scattered pans. This is the audio thread, which is exactly where the
    // fan-out belongs.
    //
    // THE EXTENT OF apply()'s LOOP IS TRACKED ALONGSIDE ITS VALUE, and that is
    // load-bearing rather than defensive. apply() writes voices [0, getPolyphony())
    // only (seraphis_macro_matrix.h:712-715), so a POLYPHONY INCREASE is itself a
    // clearing event: the slots that just entered the loop are still holding the
    // spread SeraphisVoice::prepare() left them, and the first apply() to reach
    // them pushes a DIFFERENT value and wipes their positionOverridden_. Voice 0 -
    // the read-back below - has been inside the loop all along and does not move,
    // so a value-only tracker is blind to exactly the slots that were cleared, and
    // the re-push pushGlobalParams() fires beside engine_->setPolyphony() cannot
    // help: it runs BEFORE this apply(), i.e. before the clearing it would have to
    // repair. Comparing the extent as well makes the first slice after the change
    // re-push, AFTER apply() has written the newly in-range slots.
    {
        const std::size_t appliedVoices = engine_->getPolyphony();  // seraphis_engine.h:665
        const float composedSpread = engine_->getVoice(0).cloud().getStereoSpread();  // :549
        if (!lastPushedComposedSpreadValid_ || composedSpread != lastPushedComposedSpread_
            || appliedVoices != lastPushedSpreadVoiceCount_) {
            lastPushedComposedSpread_ = composedSpread;
            lastPushedSpreadVoiceCount_ = appliedVoices;
            lastPushedComposedSpreadValid_ = true;
            repushPartialOverrides();
        }
    }

    applyAetherTargets(*reverb_, macros_.computeAetherTargets());  // :667 + FR-034a
    if (decomp) {
        decompT = decompLap(decompNs_[static_cast<std::size_t>(DecompStage::MacroApply)],
                            decompT);
    }

    // 3. Voice sum only - no reverb, no output stage. The engine advances its
    //    control clock inside the call, so the slice's absolute position is
    //    taken first: the send mix and the wander stage read their in-cell
    //    phase from it (block-rate T3.8).
    slicePos_ = engine_->controlClock().position();
    engine_->processStereoBlock(dryL_.data(), dryR_.data(), n);  // engine.h:441
    if (decomp) {
        decompT = decompLap(decompNs_[static_cast<std::size_t>(DecompStage::Engine)], decompT);
    }

    // 4. The Layer 4 stage the engine cannot own.
    runReverb(n);
    if (decomp) {
        decompT = decompLap(decompNs_[static_cast<std::size_t>(DecompStage::Reverb)], decompT);
    }

    // 4b. FR-024a clause 3: master gain, ONCE PER OUTPUT SAMPLE, on the reverb
    //     return. Never advanceSamples(n) and never once per slice - a ramp
    //     advanced per slice is partition-dependent BY CONSTRUCTION and would
    //     fail SC-008's block-size gate for a correct implementation.
    //
    //     The placement is load-bearing: a post-limiter multiply is FORBIDDEN,
    //     because at master gain 2.0 it produces peaks up to ~1.78 and makes
    //     SC-006's ceiling bound unsatisfiable by construction.
    for (std::size_t s = 0; s < n; ++s) {
        const float g = masterGain_.process();  // smoother.h:197
        wetL_[s] *= g;
        wetR_[s] *= g;
    }
    if (decomp) {
        (void)decompLap(decompNs_[static_cast<std::size_t>(DecompStage::MasterGain)], decompT);
    }

    // 4c. Phase 10, C-1 STEPS 4 AND 5, plus FR-041 clause 6's pre-output tap -
    //     all inside ONE scoped timer (FR-041 clause 1).
    //
    //     THE TAP COPY IS DELIBERATELY INSIDE THE TIMED REGION. Hiding it would
    //     not make it free: it would charge it to SC-014's whole-render full-poly
    //     gate, which has the least headroom of any budget in this phase (4.09
    //     percentage points), instead of to SC-012/SC-013, which are the criteria
    //     sized to pay for this phase's per-block cost. That relationship is
    //     UNCHANGED by the instrumentation gate below: the gate is on for every
    //     measured figure (ProcessorFixture::prepare() sets it), so the tap is
    //     still paid for out of the scoped timer and never out of the ceiling.
    //
    //     CONSTITUTION II - THE GATE. `effectsStageInstrumented_` is FALSE on
    //     every shipping path, so the shipped plugin executes NO clock read and
    //     NO tap copy here; it pays one always-false branch per slice. The gate
    //     is not optional politeness: this function runs ONCE PER SLICE and the
    //     slice loop subdivides on the absolute 64-sample control grid whenever a
    //     class-(b) smoother is unsettled (:1298-1301), so unconditional
    //     instrumentation put up to 64 std::chrono::steady_clock::now() calls -
    //     a system call on every platform this plugin targets - plus 32 full-bus
    //     copies into a single 2048-sample host callback of the SHIPPED build,
    //     during any parameter ramp. Constitution II forbids system calls on the
    //     audio thread outright.
    //
    //     Real-time safety (FR-029), when the gate IS on: two clock reads, one
    //     add, one buffer copy. No allocation, no lock, no throw, no file I/O -
    //     preOutTapL_/preOutTapR_ were sized once in setupProcessing() and are
    //     indexed through .data().
    {
        const bool instrumented = effectsStageInstrumented_;
        std::chrono::steady_clock::time_point stageStart{};
        if (instrumented) {
            stageStart = std::chrono::steady_clock::now();
        }

        if (!effectsStageBypassed_) {                     // FR-040 capability 1
            // FR-007's EXACT prohibition. While the send is neither active nor
            // draining the stage is NOT CALLED: no SpectralDelay::process, no
            // copy of the bus into fxIn*, no read or write of any send buffer.
            // This is the only reason the C-6 default configuration costs
            // nothing, and sendChunkCountForTest() is its CI-gated observation.
            if (fxSendRuns_) {
                runSendStage(wetL_.data(), wetR_.data(), n);  // C-1 step 4
            }
            if (!effectsStageAfterOutput_) {              // FR-040 capability 2
                runWanderStage(wetL_.data(), wetR_.data(), n);  // C-1 step 5
            }
        }

        // The bus AS THE OUTPUT STAGE WILL SEE IT. The guard is what makes the
        // truncation flag honest rather than an out-of-bounds write: a host block
        // larger than 2048 arrives as several slices and the tap keeps the first
        // 2048 samples of it. A slice that straddles the capacity (the cell ticks
        // cut slices off the 2048 grid) is taped up to the capacity.
        if (instrumented && preOutTapCursor_ < preOutTapL_.size()) {
            const std::size_t taped = std::min(n, preOutTapL_.size() - preOutTapCursor_);
            std::copy_n(wetL_.data(), taped, preOutTapL_.data() + preOutTapCursor_);
            std::copy_n(wetR_.data(), taped, preOutTapR_.data() + preOutTapCursor_);
            preOutTapCursor_ += taped;
            preOutTapSize_ = preOutTapCursor_;
        }

        if (instrumented) {
            const std::chrono::steady_clock::time_point stageEnd =
                std::chrono::steady_clock::now();
            effectsStageNs_ +=
                std::chrono::duration<double, std::nano>(stageEnd - stageStart).count();
        }
    }

    // FR-011 under FR-040 capability 1 (block-rate T3.10, BR-094). With the
    // stage removed, runWanderStage() does not advance the walks, so they are
    // advanced here by 64 per engine tick in [slicePos_, slicePos_ + n): the
    // walk at engine tick k is the same function of k as on the shipping path.
    // Outside the scoped timer, as the per-cell advance it replaces was.
    if (effectsStageBypassed_ && !effectsStageAfterOutput_) {
        const auto start = static_cast<std::size_t>(slicePos_);
        constexpr std::size_t kTick = kWanderControlChunkSamples;
        const std::size_t ticks = (start + n + kTick - 1u) / kTick - (start + kTick - 1u) / kTick;
        widthDrift_.processBlock(ticks * kTick);  // brownian_drift.h:194
        azimuthDrift_.processBlock(ticks * kTick);
    }

    // 5. Output stage IN PLACE on the reverb return: tape saturator -> true-peak
    //    limiter. ALWAYS LAST.
    if (decomp) {
        decompT = std::chrono::steady_clock::now();
    }
    engine_->processOutputStage(wetL_.data(), wetR_.data(), n);  // engine.h:512
    if (decomp) {
        (void)decompLap(decompNs_[static_cast<std::size_t>(DecompStage::Output)], decompT);
    }

    // FR-040 capability 2, TEST PATHS ONLY. SC-003(a)'s positive control needs
    // the deliberately-wrong order - step 5 AFTER step 6 - to provably FAIL the
    // ceiling clause, which is what makes the shipped order's pass non-vacuous.
    // effectsStageAfterOutput_ is false on every shipping path.
    if (effectsStageAfterOutput_) {
        runWanderStage(wetL_.data(), wetR_.data(), n);
    }

    std::copy_n(wetL_.data(), n, outL);
    std::copy_n(wetR_.data(), n, outR);
}

// SER-028. A Freeze restored with a preset or a project used to latch before the
// first note: the frozen reverb takes no input, so it stayed empty for good. The
// fed time is counted on the engine's absolute 64-sample grid, and the one split of
// the reverb call sits on that grid too, so neither depends on the host's blocks.
// Once the count is full nothing is measured any more.
//
// @par Real-Time Safety: allocation-free, lock-free, exception-free.
void Processor::runReverb(std::size_t n) noexcept {
    constexpr std::size_t kCell = Krate::DSP::SeraphisEngine::kControlChunkSamples;
    const auto process = [this](std::size_t from, std::size_t to) noexcept {
        reverb_->processStereoBlock(dryL_.data() + from, dryR_.data() + from, wetL_.data() + from,
                                    wetR_.data() + from, to - from);  // reverb.h:2164
    };

    std::size_t rendered = 0;
    std::size_t scanned = 0;
    while (scanned < n && aetherFedCells_ < aetherFedCellsNeeded_) {
        const std::size_t phase = (static_cast<std::size_t>(slicePos_) + scanned) % kCell;
        const std::size_t end = std::min(n, scanned + (kCell - phase));
        for (std::size_t i = scanned; i < end; ++i) {
            aetherCellPeak_ = std::max({aetherCellPeak_, std::fabs(dryL_[i]), std::fabs(dryR_[i])});
        }
        const bool cellDone = phase + (end - scanned) == kCell;
        scanned = end;
        if (!cellDone) {
            break;  // the slice ends inside a cell
        }
        if (aetherCellPeak_ > kFreezeSoundFloor) {
            ++aetherFedCells_;
        }
        aetherCellPeak_ = 0.0f;
        if (aetherFedCells_ == aetherFedCellsNeeded_) {
            process(rendered, scanned);
            rendered = scanned;
            applyAetherFreeze();
        }
    }
    if (rendered < n) {
        process(rendered, n);
    }
}

void Processor::applyAetherFreeze() noexcept {
    const bool on = aetherParams_.freeze.load(std::memory_order_relaxed)
                    && (aetherFreezeEffective_ || aetherFedCells_ >= aetherFedCellsNeeded_);
    if (on != aetherFreezeEffective_) {
        reverb_->setFreeze(on);  // aether_reverb.h:2230 - a 50 ms latch
        aetherFreezeEffective_ = on;
    }
}

// SER-096. AetherReverb's recovery empties the network and with it drops the freeze
// latch and every bloom note, while Freeze stays on and the notes are still held.
// The fed time starts again: the Freeze waits until the emptied reverb holds sound.
void Processor::restoreReverbAfterRecovery() noexcept {
    const std::size_t recoveries = reverb_->getNonFiniteRecoveryCount();
    if (recoveries != seenReverbRecoveries_) {
        seenReverbRecoveries_ = recoveries;
        reverbRecoveryPending_ = true;
        aetherFreezeEffective_ = false;
    }
    if (!reverbRecoveryPending_) {
        return;
    }
    aetherFedCells_ = 0;  // what was fed during the recovery did not stay
    if (reverb_->isRecovering()) {
        return;
    }
    reverbRecoveryPending_ = false;
    bloomResendMask_ = bloomHeldMask_;
    lastAppliedAetherParamGeneration_ = kGenerationSentinel;
    pushAetherParamsIfDirty();
}

void Processor::advanceFxInputCells(std::size_t cellSamples) noexcept {
    fxInputPrevCellPeak_ = fxInputLastCellPeak_;
    fxInputLastCellPeak_ = fxInputCellPeak_;
    fxInputCellPeak_ = 0.0f;
    const bool rising = fxFreezeWaitsForSound_ && fxInputLastCellPeak_ > kFreezeSoundFloor;
    fxSoundSamples_ = rising ? fxSoundSamples_ + cellSamples : 0u;
}

void Processor::clearFreezeGates() noexcept {
    aetherFreezeEffective_ = false;
    aetherFedCells_ = 0;
    aetherCellPeak_ = 0.0f;
    seenReverbRecoveries_ = reverb_->getNonFiniteRecoveryCount();
    reverbRecoveryPending_ = false;
    bloomHeldMask_ = 0u;
    bloomResendMask_ = 0u;
    fxInputCellPeak_ = 0.0f;
    fxInputLastCellPeak_ = 0.0f;
    fxInputPrevCellPeak_ = 0.0f;
    fxFreezeWaitsForSound_ = false;
    fxSoundSamples_ = 0;
}

// Block-rate T3.10 (design 2.9, BR-091 / BR-216). The bloom lifecycle hand-off.
// The engine raises bloom note-ons at its absolute 64-sample grid points and
// note-offs at a retirement or a steal; this hands them to the reverb at a
// reference-cell tick (render()) and at an event cut (onEvent()), NEVER at a
// bare host block end: handed over at the slice end, the bloom onset moved with
// wherever the host cut its blocks (up to 2047 samples late at 2048 and above,
// none at 1). At a cell tick or an event the lateness is up to one reference
// cell and a function of absolute time, as the 512-sample render had it. The
// engine keeps the masks until they are read, so nothing raised between two
// hand-off positions is lost.
//
// Note-OFFs BEFORE note-ONs (seraphis_chain.h:236-254): a steal issues both in
// the same batch, and running the note-on first would release the resonator
// bank the note-on had just claimed.
//
// @par Real-Time Safety: allocation-free, lock-free, exception-free.
void Processor::deliverBloomEvents() noexcept {
    const auto bloom = engine_->consumeBloomEvents();  // engine.h:654
    for (std::size_t v = 0; v < Krate::DSP::SeraphisEngine::kMaxVoices; ++v) {
        const std::uint32_t bit = std::uint32_t{1} << static_cast<std::uint32_t>(v);
        if ((bloom.noteOffMask & bit) != 0u) {
            reverb_->bloomNoteOff(static_cast<std::int32_t>(v));  // reverb.h:2473
        }
    }
    // SER-096: after a recovery, the notes still held once more.
    bloomHeldMask_ &= ~bloom.noteOffMask;
    const std::uint32_t noteOnMask =
        bloom.noteOnMask | (bloomResendMask_ & bloomHeldMask_);
    bloomResendMask_ = 0u;
    bloomHeldMask_ |= noteOnMask;
    for (std::size_t v = 0; v < Krate::DSP::SeraphisEngine::kMaxVoices; ++v) {
        const std::uint32_t bit = std::uint32_t{1} << static_cast<std::uint32_t>(v);
        if ((noteOnMask & bit) == 0u) {
            continue;
        }
        std::size_t count = 0;
        engine_->collectHeldPartials(v, bloomPartials_.data(), bloomPartials_.size(),
                                     count);  // engine.h:596
        if (count > 0) {
            reverb_->bloomNoteOn(static_cast<std::int32_t>(v), bloomPartials_.data(),
                                 count);  // reverb.h:2392
        }
    }
}

// ==============================================================================
// Phase 10 - C-1 STEP 4: the fixed-size send accumulator (spec C-2, plan 3.1)
// ==============================================================================
// WHY THE ACCUMULATOR EXISTS. SpectralDelay::process is NOT partition-invariant.
// STFT::canAnalyze() requires samplesAvailable_ >= fftSize_ (stft.h:134-137),
// each analyze() consumes hopSize_ (:171), each synthesize() marks
// samplesReady_ += hopSize_ (:311), and process() pulls
// toPull = min(numSamples, availableL, availableR) (spectral_delay.h:366) while
// writing dryBuffer * dryMix - SILENCE at 100 % wet - into everything it cannot
// supply (:383-386). At fftSize 1024 / hop 512 a single 2048-sample call has
// three analyses ready and lands wet-stream sample 0 at output index 0; the SAME
// audio as four 512-blocks lands it at index 512. That is a PERMANENT one-hop
// offset of the whole send, not a start-up transient - and the Seraphis chain is
// documented block-size invariant. Hence: the component is called with a
// CONSTANT fxSendChunk_ (the rate-scaled hop, 512 at 44.1 / 48 kHz, block-rate
// T5.4), never with a slice length (FR-003a).
// (Since T2.31, Ruinae audit R-150, SpectralDelay itself holds its wet stream
// a fixed getLatencySamples() behind the input at any call length; the
// accumulator is kept and its invariant below still holds.)
//
// THE INVARIANT, PROVED - not merely asserted. Let C be fxSendChunk_, P be
// fxSendPad_ (P < C), inLen be fxChunkFill_ and outLen be fxOutFill_ after a
// slice. clearFifos() establishes inLen = 0, outLen = C + P (the pre-fill) and
// RE-establishes exactly that at every clear. One slice of n samples gives
// inLen' = inLen + n, k = floor(inLen'/C) chunks, inLen'' = inLen' - Ck,
// outLen'' = outLen + Ck - n. Substituting outLen = C + P - inLen:
//
//     outLen'' = C + P - inLen - n + Ck = C + P - inLen''
//
// so fxChunkFill_ + fxOutFill_ == C + P at EVERY slice boundary, inLen'' < C
// => outLen'' > P >= 0, and the output FIFO can never underflow. The pipeline
// delay is therefore exactly C + P samples IN EVERY PARTITION (512 at 44.1 kHz)
// - the property SC-017 tests, and the reason FR-005 keeps it out of the
// reported latency (it is a delay's own delay, absorbed into the delay time).
//
// The two assertions below GUARD that proof rather than restate it.
// fxChunkFill_ and fxOutFill_ are std::size_t, so a violated invariant is not a
// glitch but a wrap to ~2^64 that silently invalidates every later occupancy
// test and walks stale ring content into the bus. They cost nothing in Release
// and turn any future edit that breaks the proof into an immediate Debug
// failure. The path is reachable in the SHIPPING configuration - the 64-sample
// sub-slice subdivision runs for the whole of every engage/bypass ramp - so this
// is not a theoretical hazard.
//
// CAPACITY. Peak input occupancy before the chunk loop is
// C - 1 + kMaxBlockSamples; peak output occupancy before the mix loop is
// C + P + kMaxBlockSamples. fxFifoCapacity_ = bit_ceil of the latter (4096 at
// 44.1 kHz) is a power of two, so the ring index is a mask and never a modulo.
//
// @par Real-Time Safety: allocation-free, lock-free, exception-free. Every
//      buffer was sized once in setupProcessing() and is indexed through
//      .data() / operator[], never .at() (which throws).
void Processor::runSendStage(float* busL, float* busR, std::size_t n) noexcept {
    const std::size_t mask = fxFifoMask_;

    // ---- clear -------------------------------------------------------------
    // AT THE TOP, and NEVER inside the chunk loop. Inside the loop the guard
    // `fxChunkFill_ >= fxSendChunk_` has ALREADY passed, so a clear that
    // zeroes fxChunkFill_ is immediately followed by `-= 512` on a std::size_t,
    // which wraps to ~2^64, keeps the loop condition true forever and calls
    // SpectralDelay::process() without bound on the audio thread - a hard hang,
    // not a glitch (plan R-13).
    //
    // Block-rate T3.9 (BR-093): FR-008's deferred reset no longer fires here. Its
    // firing point is the next ABSOLUTE multiple of fxSendChunk_, a cut
    // the slicer makes through nextCut() / onCut(); the chunk grid itself is on
    // absolute time (anchorSendGrid), so that multiple is a fill-chunk boundary.
    // The seed-change clear below re-anchors the grid at this slice's absolute
    // position (slicePos_, the engine clock at the slice start), which is a
    // reference-cell tick or a later slice start of a send that just engaged.
    if (fxFifoClearDue_) {
        if (fxResetDue_) {
            spectralDelay_.reset();  // spectral_delay.h:242 - allocation-free
            ++spectralDelayResets_;  // FR-041 clause 2
            fxResetDue_ = false;
        }
        clearFifos();
        anchorSendGrid(slicePos_);
        fxFifoClearDue_ = false;
    }

    // ---- push --------------------------------------------------------------
    // FR-009a: while DRAINING the send is fed SILENCE, not the live bus. That is
    // what bounds a bypass excursion's cost by ENERGY rather than by wall clock -
    // the component's own per-bin feedback decays the tail, and the drain's
    // energy exit ends the window as soon as it has.
    const bool live = (fxSendState_ == FxSendState::Active);
    if (live) {  // SER-037; slices never straddle a reference cell
        for (std::size_t i = 0; i < n; ++i) {
            fxInputCellPeak_ = std::max({fxInputCellPeak_, std::fabs(busL[i]), std::fabs(busR[i])});
        }
    }
    for (std::size_t i = 0; i < n; ++i) {
        const std::size_t w = (fxInWrite_ + i) & mask;
        fxInL_[w] = live ? busL[i] : 0.0f;
        fxInR_[w] = live ? busR[i] : 0.0f;
    }
    fxInWrite_ += n;
    fxChunkFill_ += n;

    // ---- run ---------------------------------------------------------------
    while (fxChunkFill_ >= fxSendChunk_) {
        for (std::size_t i = 0; i < fxSendChunk_; ++i) {
            const std::size_t r = (fxInRead_ + i) & mask;
            fxChunkL_[i] = fxInL_[r];
            fxChunkR_[i] = fxInR_[r];
        }
        fxInRead_ += fxSendChunk_;
        fxChunkFill_ -= fxSendChunk_;

        // THE CONSTANT-LENGTH CALL. Never `n`.
        spectralDelay_.process(fxChunkL_.data(), fxChunkR_.data(), fxSendChunk_,
                               fxBlockCtx_);  // spectral_delay.h:315
        ++sendChunks_;                        // FR-041 clause 7 / FR-007

        // FR-009a's energy measurement, taken on what the send PRODUCED. Read
        // only by the Draining arm of updateEffectsBypassState().
        float peak = 0.0f;
        for (std::size_t i = 0; i < fxSendChunk_; ++i) {
            peak = std::max({peak, std::fabs(fxChunkL_[i]), std::fabs(fxChunkR_[i])});
        }
        fxDrainPeak_ = peak;

        for (std::size_t i = 0; i < fxSendChunk_; ++i) {
            const std::size_t w = (fxOutWrite_ + i) & mask;
            fxOutL_[w] = fxChunkL_[i];
            fxOutR_[w] = fxChunkR_[i];
        }
        fxOutWrite_ += fxSendChunk_;
        fxOutFill_ += fxSendChunk_;
    }

    // ---- mix ---------------------------------------------------------------
    assert(fxOutFill_ >= n && "plan 3.1: the output FIFO cannot underflow");

    // READ, NEVER advanced here. fxReturnGainSm_ is in classBSmoothers(), so
    // it moves only in onControlTick(), one whole engine cell per tick. See the
    // invariant banner beside the declaration in processor.h.
    //
    // FR-040 capability 3 (SC-008's positive control (b)): the probe snaps the
    // ramp to its target so the deliberately un-ramped engage can be shown to
    // click. It is false on every shipping path.
    if (effectsReturnRampSnap_) {
        fxReturnGainSm_.snapTo(fxReturnGainSm_.target());
    }
    // Per sample, linear across the engine cell from its start value to its end
    // value, on the ABSOLUTE in-cell phase (R-195, block-rate T3.8): sample s of
    // a cell reads cellStart + (cellEnd - cellStart) x (phase(s) + 1) / 64,
    // whatever slice the host cut s into. While the value moves no slice
    // straddles a cell (wantsControlTick()); a settled value is flat.
    constexpr std::size_t kCell = Krate::DSP::SeraphisEngine::kControlChunkSamples;
    for (std::size_t i = 0; i < n; ++i) {
        const std::size_t r = (fxOutRead_ + i) & mask;
        const std::size_t phase = (static_cast<std::size_t>(slicePos_) + i) % kCell;
        const float g = fxReturnGainSm_.at(phase + 1u);
        busL[i] += fxOutL_[r] * g;
        busR[i] += fxOutR_[r] * g;
    }
    fxOutRead_ += n;
    fxOutFill_ -= n;

    assert(fxChunkFill_ + fxOutFill_ == fxSendChunk_ + fxSendPad_
           && "plan 3.1: inLen + outLen is invariant at every slice boundary");
}

// ==============================================================================
// Phase 10 - C-1 STEP 5: stereo wandering (spec C-5, plan 3.4)
// ==============================================================================
// It takes the POST-MASTER-GAIN bus and works IN PLACE on it, ALWAYS BEFORE the
// output stage - a width or azimuth change applied after the limiter re-inflates
// peaks above the ceiling. Its two BrownianDrift sources are prepared in
// setupProcessing() 5f and advanced on the ABSOLUTE 64-sample control grid
// below whether this stage runs or is skipped (block-rate T3.10, BR-094), because
// FR-011 requires them to advance regardless of any bypass state while SC-017
// requires the value the controls are computed from to depend on the absolute
// sample position and not on the host's block length.
//
// THE SKIP IS MANDATORY, NOT AN OPTIMISATION. Running MidSideProcessor at width
// 100 % is an ALGEBRAIC identity - mid = (L+R)*0.5, side = (L-R)*0.5
// (midside_processor.h:200-201), reconstructed as mid +/- side (:225-226) - but
// NOT an IEEE-754 bit identity: each of those operations rounds, so e.g.
// L = 1.0f, R = 2^-30 reconstructs R_out = 0.0f. SC-002 asserts
// max |a - b| == 0.0f over a 10 s render at the C-6 defaults, and an implementer
// who trusts the algebra and leaves the stage running fails it.
//
// THE BODY IS INTERLEAVED WITH THE AUDIO, AND IT MUST BE (plan R-14). An earlier
// revision ran the whole control loop first and called globalMs_.process(l, r,
// l, r, n) plus the azimuth multiply once AFTERWARDS. That shape delivers
// NOTHING: MidSideProcessor::setWidth() only stores width_ and calls
// widthSmoother_.setTarget() (midside_processor.h:133-136) and
// OnePoleSmoother::setTarget() only stores a target (primitives/smoother.h:170),
// so every iteration but the last is overwritten before a single sample is
// touched - and the net control grid becomes one update per SLICE (up to
// kMaxBlockSamples = 2048, i.e. ~43 ms at 48 kHz in the steady wander state),
// not 64 samples. C-5's and FR-024's "at most once per 64-sample control chunk,
// on the same absolute grid the engine and the reverb already use" would have
// been a claim the code did not deliver.
//
// PER-SAMPLE TRANSCENDENTALS ARE FORBIDDEN (C-5, FR-024): the cos/sin pair is
// evaluated ONCE PER CONTROL CHUNK and the two products are SMOOTHER TARGETS,
// which is what turns 2048 cos/sin pairs per block into 32.
//
// @par Real-Time Safety: allocation-free, lock-free, exception-free. Fixed-size
//      arithmetic over the caller's buffers; the only calls are into components
//      prepared in setupProcessing().
void Processor::runWanderStage(float* busL, float* busR, std::size_t n) noexcept {
    // The ABSOLUTE 64-sample control grid. slicePos_ is the engine clock's
    // position at this slice's first sample (renderSlice() takes it before the
    // engine renders), so slicePos_ + off is the absolute position of sample
    // `off` - the engine's own grid, which the class-(b) ticks run on, so a
    // control chunk never straddles a slice boundary while a value moves.
    //
    // Block-rate T3.10 (BR-094): this loop is entered whatever the stage state.
    // Every piece that starts on an engine tick advances the walks and decides
    // engage / disengage BEFORE its audio; a piece that starts off the grid (a
    // slice cut by an event, a reference-cell tick or the 2048 cap) keeps the
    // decision and the controls of the last tick, so the control evaluations
    // stay one per 64 samples of audio in every partition (FR-024).
    std::size_t off = 0;
    while (off < n) {
        const std::size_t phase =
            (static_cast<std::size_t>(slicePos_) + off) % kWanderControlChunkSamples;
        const std::size_t chunkLen =
            std::min(kWanderControlChunkSamples - phase, n - off);

        if (phase == 0) {
            // FR-011 + SC-017. ON AN ENGINE TICK, and only there, both walks step
            // by exactly ONE control chunk, in EVERY state of the stage: the
            // advance lands at absolute sample 64k in every partition and in
            // every engage history, so the walk value at tick k is a pure
            // function of k - identical whether the host delivered the render as
            // 1-sample calls or as 2048-sample ones, and whether the stage was
            // skipped for a while or not. (Under FR-040's probe the stage is not
            // called and renderSlice() advances the walks instead.)
            widthDrift_.processBlock(kWanderControlChunkSamples);   // brownian_drift.h:194
            azimuthDrift_.processBlock(kWanderControlChunkSamples);

            // Phase 10 FR-010 / FR-010a, in TWO PARTS, at every engine tick.
            //
            // Part 1 is FR-010's EXACT predicate on the RAW atomics. Exactness is
            // the whole point of FR-024a's plugin-side depth multiply: a depth
            // pushed through BrownianDrift::setDepth() would sit behind that
            // component's 150 ms kDriftOutputSmoothMs output smoother
            // (brownian_drift.h:103, :159), and at the C-6 defaults the skip must
            // be BIT-exact (SC-002). The stage runs unless ALL THREE controls sit
            // at identity, spelled as the disjunction of the three "not at
            // identity" tests. Phase 11 FR-038: the depth is the COMPOSED value
            // (onCell() assigns composedEffects_ at every reference-cell tick), so
            // an Entropy-macro-only move engages the stage.
            //
            // Part 2 is FR-010a's DISENGAGE arm. The raw predicate goes false the
            // instant a host writes kFxWanderDepthId = 0, but globalMs_'s width
            // smoother still holds the last modulated width, the azimuth pair its
            // last gains and the depth smoothers may be mid-ramp; an unlatched
            // skip would step the image in one sample.
            //
            // ORDER IS NORMATIVE: arm / decrement the countdown (in samples, one
            // tick = kWanderControlChunkSamples) BEFORE wanderAtIdentity() reads
            // it, so the first non-raw tick still sees a positive remainder and
            // keeps the stage running.
            constexpr auto kRelaxed = std::memory_order_relaxed;
            fxWidthBase_ = effectsParams_.width.load(kRelaxed);
            fxWanderRuns_ = fxWidthBase_ != Krate::DSP::MidSideProcessor::kDefaultWidth
                            || std::clamp(composedEffects_.wanderDepth, 0.0f, 1.0f) != 0.0f
                            || effectsParams_.azimuthDepth.load(kRelaxed) != 0.0f;
            if (fxWanderRuns_) {
                fxWanderSettleRemaining_ = fxWanderSettleSamples_;
            } else {
                fxWanderSettleRemaining_ -= static_cast<std::int64_t>(kWanderControlChunkSamples);
            }
            fxWanderRunsEffective_ = fxWanderRuns_ || !wanderAtIdentity();
        }

        // FR-010's skip, taken on fxWanderRunsEffective_ and NOT on the raw
        // fxWanderRuns_ - the raw predicate only arms and re-arms the disengage
        // latch (plan 3.4). A skipped piece is not touched at all.
        if (!fxWanderRunsEffective_) {
            fxWanderWasActive_ = false;
            off += chunkLen;
            continue;
        }

        // FR-010a's ENGAGE arm. globalMs_'s width smoother does NOT advance while
        // the stage is skipped (it advances only inside process(),
        // midside_processor.h:186-192), so on re-engage it would otherwise start
        // ramping from whatever width the LAST engaged span left in it - a value
        // with no relation to what the bus has been carrying since.
        //
        // WHAT IT SNAPS TO IS IDENTITY, and that is the load-bearing half. While
        // the stage was skipped the bus was passing through untouched, i.e. width
        // 100 % and unity gains; snapping to the NEW target instead would step the
        // image by the whole width change in one sample - which is precisely what
        // FR-010a and SC-008 forbid, and it would additionally defeat ID 1440's
        // declared continuity mechanism (FR-038b classifies 1440 as `Smoother`,
        // the component's own widthSmoother_). Snapped to identity, the first
        // setWidth() below ramps in over MidSideProcessor::kDefaultSmoothingMs =
        // 10 ms and the azimuth pair over kParamSmoothMs = kFxReturnRampMs = 20 ms.
        const bool engaging = !fxWanderWasActive_;
        if (engaging) {
            globalMs_.setWidth(Krate::DSP::MidSideProcessor::kDefaultWidth);  // :133
            globalMs_.reset();                                                // :114
            azimuthGainLSm_.snapTo(1.0f);
            azimuthGainRSm_.snapTo(1.0f);
        }

        if (phase == 0 || engaging) {
            // --- width -------------------------------------------------------
            // getCurrentValue() is a pure read (brownian_drift.h:212), so between
            // grid boundaries it returns the value the boundary above
            // established - no cache is needed for that, and none is kept. The
            // depth value is in classBSmoothers(), advanced one cell per engine
            // tick in onControlTick(), so it too is READ (the cell's end) and
            // never advanced here.
            const float driftW = widthDrift_.getCurrentValue();          // [-1, +1]
            const float depthW = fxWanderDepthSm_.cellEnd();             // ID 1441
            const float width = std::clamp(fxWidthBase_ + depthW * driftW * kWanderWidthSpanPercent,
                                           Krate::DSP::MidSideProcessor::kMinWidth,
                                           Krate::DSP::MidSideProcessor::kMaxWidth);
            globalMs_.setWidth(width);  // midside_processor.h:133 - a TARGET

            // --- azimuth -----------------------------------------------------
            const float driftA = azimuthDrift_.getCurrentValue();
            const float depthA = fxAzimuthDepthSm_.cellEnd();            // ID 1443
            const float position = std::clamp(0.5f + 0.5f * depthA * driftA, 0.0f, 1.0f);
            float gainL = 1.0f;
            float gainR = 1.0f;
            Krate::DSP::equalPowerGains(position, gainL, gainR);  // crossfade_utils.h:50
            // Plan D-4. equalPowerGains is a CROSSFADE law: across ONE stereo bus
            // the constant quantity is gL^2 + gR^2, so the raw pair drops the
            // whole bus -3.01 dB the instant kFxAzimuthDepthId leaves 0. With the
            // compensation gL^2 + gR^2 = 2 at every position and centre is unity
            // per channel.
            azimuthGainLSm_.setTarget(gainL * kFxAzimuthCentreComp);
            azimuthGainRSm_.setTarget(gainR * kFxAzimuthCentreComp);
        }

        // --- THIS sub-chunk's audio, before the next control update -----------
        globalMs_.process(busL + off, busR + off, busL + off, busR + off,
                          chunkLen);  // IN PLACE, midside_processor.h:181
        for (std::size_t i = off; i < off + chunkLen; ++i) {
            // These two are NOT in classBSmoothers(), so .process() here is
            // their sole advance and the "never advance a class-(b) smoother
            // twice" invariant is untouched.
            busL[i] *= azimuthGainLSm_.process();  // smoother.h:197
            busR[i] *= azimuthGainRSm_.process();
        }

        // FR-024's witness, written AFTER the audio it was applied to - which is
        // what makes it evidence of the INTERLEAVING and not merely of the
        // control loop's trip count (plan R-14). One entry per control
        // evaluation, carrying the audio it governed: a piece that continues the
        // chunk of the last tick (a slice cut off the grid) adds its length to
        // that entry.
        if (phase == 0 || engaging) {
            if (wanderControlUpdates_ < kWanderControlLogCapacity) {
                wanderAzimuthTargetL_[wanderControlUpdates_] = azimuthGainLSm_.getTarget();
                wanderAzimuthTargetR_[wanderControlUpdates_] = azimuthGainRSm_.getTarget();
                wanderChunkLengths_[wanderControlUpdates_] = static_cast<std::uint16_t>(chunkLen);
            }
            ++wanderControlUpdates_;
        } else if (wanderControlUpdates_ > 0 && wanderControlUpdates_ <= kWanderControlLogCapacity) {
            wanderChunkLengths_[wanderControlUpdates_ - 1u] =
                static_cast<std::uint16_t>(wanderChunkLengths_[wanderControlUpdates_ - 1u] + chunkLen);
        }

        fxWanderWasActive_ = true;
        off += chunkLen;
    }
}

// FR-010a's DISENGAGE arm (plan 3.4). Every clause is an EXACT comparison except
// the azimuth pair's, and that exception is measured rather than chosen - see
// kFxAzimuthIdentityEps in processor.h.
//
// @par Real-Time Safety: allocation-free, lock-free, exception-free.
bool Processor::wanderAtIdentity() const noexcept {
    // The countdown stands in for the one smoother that cannot be queried:
    // MidSideProcessor exposes getWidth() (the TARGET, :236) and no view of its
    // internal widthSmoother_'s progress, and the Non-goals forbid adding one.
    if (fxWanderSettleRemaining_ > 0) {
        return false;
    }
    if (globalMs_.getWidth() != Krate::DSP::MidSideProcessor::kDefaultWidth) {  // :236, :67
        return false;
    }
    // Both depth smoothers must have REACHED exactly zero, not merely be near
    // it: the width target is fxWidthBase_ + depthW * ... , so a residual depth
    // keeps the pushed width off kDefaultWidth and the clause above would in any
    // case still be false.
    if (!fxWanderDepthSm_.isSettled() || fxWanderDepthSm_.cellEnd() != 0.0f) {
        return false;
    }
    if (!fxAzimuthDepthSm_.isSettled() || fxAzimuthDepthSm_.cellEnd() != 0.0f) {
        return false;
    }
    if (!azimuthGainLSm_.isComplete() || !azimuthGainRSm_.isComplete()) {  // smoother.h:232
        return false;
    }
    return std::fabs(azimuthGainLSm_.getCurrentValue() - 1.0f) <= kFxAzimuthIdentityEps
           && std::fabs(azimuthGainRSm_.getCurrentValue() - 1.0f) <= kFxAzimuthIdentityEps;
}

// ==============================================================================
// Phase 10 - plan section 3.3: the send's three-state machine
// ==============================================================================
// FR-007, FR-008, FR-009, FR-009a and FR-023a in one place, evaluated ONCE per
// reference-cell tick (FR-012; block-rate T3.9, from onCell()), with
// `blockSamples` the cell length: every counter advances by the coming cell and
// the drain exit is checked at cell ticks, so each transition sits at an
// absolute position in every partition. Nothing here touches audio; it decides
// whether the send runs at all, at what return gain, and whether the next
// absolute chunk boundary must reset the component (nextCut() / onCut()).
//
// WHY THE RESET IS CONDITIONAL (FR-008). SpectralDelay::reset() clears wasFrozen_
// and freezeCrossfade_ (spectral_delay.h:276-277) and the frozen spectrum buffers
// (:256-257) along with all 4 x 513 per-bin DelayLines (:259-273), and
// re-randomizes 2 x numBins phases (:279-284). An UNCONDITIONAL reset would
// annihilate the tail and any captured freeze on EVERY automation curve that
// merely touches zero - and FR-007's predicate is exact `== 0.0f`, so a bipolar
// LFO crosses it twice per cycle.
//
// @par Real-Time Safety: allocation-free, lock-free, exception-free. One relaxed
//      atomic load (the freeze flag; Phase 11 replaced the ID 1410 load with a
//      read of composedEffects_) and integer arithmetic.
void Processor::updateEffectsBypassState(std::size_t blockSamples) noexcept {
    ++bypassPredicateEvals_;  // FR-041 clause 5 - EXACTLY ONCE PER reference-cell TICK

    // FR-007's predicate is an EXACT comparison against 0.0f, deliberately: the
    // whole point of the bypass is that the shipped default configuration costs
    // nothing, and an epsilon would leave a band of "almost off" settings paying
    // for a send nobody can hear.
    // Phase 11 FR-037 (plan section 4, substitution 1). THE COMPOSED send level,
    // not the raw ID 1410 atomic - `deep base + the Dissolve row`. The CLAMP is
    // required, not defensive: computeEffectsTargets() returns the RAW sum
    // (range clamping belongs to the consuming setter,
    // seraphis_macro_matrix.h:662-666) and everything downstream of `mix` here -
    // the FR-007 predicate, fxEffectiveReturnGain_ and hence
    // fxReturnGainSm_ - is unit-range. Same rule applyAetherTargets() follows.
    //
    // FR-039 falls out arithmetically: at the macro neutrals the composition IS
    // the atomic bit-for-bit and std::clamp on a value the parameter surface
    // already produced in [0, 1] is the identity, so this line is `==` to the
    // load it replaced at every shipped default.
    const float mix = std::clamp(composedEffects_.delaySend, 0.0f, 1.0f);
    const bool freezeOn = effectsParams_.spectralFreeze.load(std::memory_order_relaxed);

    // FR-023a. The freeze FORCES the send active even at mix 0, and lifts the
    // return gain to kFxFreezeMinReturnGain, so engaging it is audible rather
    // than a silent no-op the user cannot distinguish from a broken control.
    const bool wantActive = (mix != 0.0f) || freezeOn;
    fxEffectiveReturnGain_ = freezeOn ? std::max(mix, kFxFreezeMinReturnGain) : mix;

    const auto blockU64 = static_cast<std::uint64_t>(blockSamples);
    const auto blockI64 = static_cast<std::int64_t>(blockSamples);
    // Spelled as an expression rather than as the UINT64_MAX macro so the
    // saturation bound is a typed constant on every leg.
    constexpr std::uint64_t kU64Max = ~std::uint64_t{0};

    switch (fxSendState_) {
        case FxSendState::Bypassed:
            if (wantActive) {
                // FR-008: reset iff (a) the send has been bypassed for LONGER
                // than the whole drain window - i.e. whatever it still holds is
                // stale by construction - AND (b) the engage was not
                // freeze-forced, because a freeze engage must capture the live
                // spectrum rather than a freshly-emptied one.
                // std::cmp_greater, not a cast: the two counters are a uint64
                // and an int64, and a cast to silence the mixed-sign compare is
                // exactly what modernize-use-integer-sign-comparison rejects.
                // The saturating counter can reach UINT64_MAX (see the else
                // arm), which no int64 can represent, so the comparison has to
                // be done in the value domain rather than by converting either
                // side.
                fxResetDue_ = std::cmp_greater(fxBypassedSamples_, fxSendDrainSamples_) && !freezeOn;
                fxSendState_ = FxSendState::Active;
                fxLiveSamplesSinceEngage_ = 0;
            } else {
                // Saturating, never wrapping. At 192 kHz a uint64 covers ~3
                // million years, so the guard is belt-and-braces - but the
                // comparison above is an ORDERING on this counter, and a wrap
                // would invert it.
                if (fxBypassedSamples_ > kU64Max - blockU64) {
                    fxBypassedSamples_ = kU64Max;
                } else {
                    fxBypassedSamples_ += blockU64;
                }
            }
            break;

        case FxSendState::Active:
            if (!wantActive) {
                fxSendState_ = FxSendState::Draining;
                fxDrainRemaining_ = fxSendDrainSamples_;
                // RE-ARMED ABOVE THE FLOOR, and this is not cosmetic: a send
                // engaged and re-bypassed inside a single chunk period runs no
                // chunk at all, so without the re-arm the energy exit below
                // would read a STALE sub-floor value from a PREVIOUS drain and
                // terminate the new drain on its very first block - exactly the
                // tail annihilation FR-008/FR-009a exist to prevent. The value
                // 1.0f is arbitrary except that it must exceed the floor; the
                // first chunk of the new drain overwrites it with a real
                // measurement.
                fxDrainPeak_ = 1.0f;
            } else {
                if (fxLiveSamplesSinceEngage_ > kU64Max - blockU64) {
                    fxLiveSamplesSinceEngage_ = kU64Max;
                } else {
                    fxLiveSamplesSinceEngage_ += blockU64;
                }
            }
            break;

        case FxSendState::Draining:
            if (wantActive) {
                fxSendState_ = FxSendState::Active;
                fxLiveSamplesSinceEngage_ = 0;
            } else if (fxDrainRemaining_ <= 0 || fxDrainPeak_ < kFxSendDrainFloor) {
                fxSendState_ = FxSendState::Bypassed;
                fxBypassedSamples_ = 0;
            } else {
                fxDrainRemaining_ -= blockI64;
            }
            break;
    }

    fxSendRuns_ = (fxSendState_ != FxSendState::Bypassed);
}

// ==============================================================================
// Phase 11 C-10 / SC-021(b)(c) - the composed-effects test seams
// ==============================================================================
// Out-of-line so nothing in a shipping translation unit can inline them into the
// render path; none is ever called from process(). They report the RAW composed
// value - unclamped - because the clamp belongs to each consuming read site and
// SC-021(b)'s bit-equality is a statement about the composition itself.
float Processor::composedFxDelaySendForTest() const noexcept {
    return composedEffects_.delaySend;
}

float Processor::composedFxWanderDepthForTest() const noexcept {
    return composedEffects_.wanderDepth;
}

std::size_t Processor::composedEffectsRecomputeCountForTest() const noexcept {
    return composedEffectsRecomputes_;
}

// Plan section 3.1. THE ONE DEFINITION of the accumulator's start state, so the
// invariant has exactly one establishing point rather than three transcriptions
// that can drift. Three call sites: setupProcessing(), setActive(false), and the
// single deferred mid-render site at the top of runSendStage().
//
// THE OUTPUT COUNTERS ARE NOT ZEROED, and that is the whole point of writing this
// out once. The output FIFO is PRE-FILLED with one chunk of silence: the send
// reads its return one chunk AHEAD of the first chunk the component will ever
// produce, which is what makes the accumulator's pipeline delay a FIXED 512
// samples in every partition. Zeroing fxOutFill_ instead would make the first
// read of `fxOutFill_ - n` wrap a std::size_t (plan R-13) and would break the
// section 3.1 invariant outright.
//
// @par Real-Time Safety: allocation-free, lock-free, exception-free. The four
//      vectors were sized once in setupProcessing().
void Processor::clearFifos() noexcept {
    std::fill(fxInL_.begin(), fxInL_.end(), 0.0f);
    std::fill(fxInR_.begin(), fxInR_.end(), 0.0f);
    std::fill(fxOutL_.begin(), fxOutL_.end(), 0.0f);
    std::fill(fxOutR_.begin(), fxOutR_.end(), 0.0f);

    fxInWrite_ = 0;
    fxInRead_ = 0;
    fxChunkFill_ = 0;

    fxOutRead_ = 0;
    fxOutWrite_ = fxSendChunk_ + fxSendPad_;  // THE ONE-CHUNK PRE-FILL (+ the T5.4 pad)
    fxOutFill_ = fxSendChunk_ + fxSendPad_;
}

// Block-rate T3.9 (BR-093). The chunk grid on absolute time: the input FIFO
// holds exactly `absolutePosition mod fxSendChunk_` unread samples, so the next
// chunk completes on an absolute multiple of fxSendChunk_ in every partition.
// Only called where the send's input is silence or stale (an engage from
// Bypassed: the drain fed the FIFO zeros; right after clearFifos()), so the
// unread input is zeroed. The output side keeps the section 3.1 invariant: its
// read position moves by the same amount, dropping the oldest unread output
// samples (fill grows) or reading zeros placed before it (fill shrinks). The
// rings hold chunk + pad + a whole slice and at most one chunk is touched, so no unread sample
// is overwritten. Unsigned wrap of the ring cursors is modulo 2^64, a multiple
// of the power-of-two ring, so masking stays exact.
void Processor::anchorSendGrid(std::int64_t absolutePosition) noexcept {
    const std::size_t mask = fxFifoMask_;
    const auto chunk = static_cast<std::int64_t>(fxSendChunk_);
    const auto target = static_cast<std::size_t>(((absolutePosition % chunk) + chunk) % chunk);
    if (fxChunkFill_ == target) {
        return;
    }

    // Input: the `target` samples before the write position become the unread
    // input, all zero.
    fxInRead_ = fxInWrite_ - target;
    for (std::size_t i = 0; i < target; ++i) {
        const std::size_t w = (fxInRead_ + i) & mask;
        fxInL_[w] = 0.0f;
        fxInR_[w] = 0.0f;
    }

    // Output: fill becomes chunk + pad - target.
    const std::size_t newOutFill = fxSendChunk_ + fxSendPad_ - target;
    if (newOutFill < fxOutFill_) {
        fxOutRead_ += fxOutFill_ - newOutFill;  // drop the oldest unread output
    } else {
        const std::size_t pad = newOutFill - fxOutFill_;
        fxOutRead_ -= pad;
        for (std::size_t i = 0; i < pad; ++i) {
            const std::size_t r = (fxOutRead_ + i) & mask;
            fxOutL_[r] = 0.0f;
            fxOutR_[r] = 0.0f;
        }
    }
    fxChunkFill_ = target;
    fxOutFill_ = newOutFill;
    assert(fxChunkFill_ + fxOutFill_ == fxSendChunk_ + fxSendPad_
           && "plan 3.1: inLen + outLen is invariant at every slice boundary");
}

// ==============================================================================
// Phase 9 - routing (plan 3.2)
// ==============================================================================

// FR-042. `MB` DELIBERATELY BUMPS NO GENERATION COUNTER. It is pushed pre-slice,
// but by pushMacroSurfaces(), which change-detects on lastPushedBase_[] and never
// reads voiceParamGeneration_. A bump here would be purely spurious and would make
// every deep MB edit - 27 IDs, including the cloud controls users automate most -
// run applyVoiceParams, i.e. 37 setters x 16 voices = 592 setter calls it does not
// need.
//
// @par Real-Time Safety: allocation-free, lock-free, exception-free. Every arm is
//      an integer increment or a 540 B POD copy.
void Processor::markDirty(Vst::ParamID id) noexcept {
    switch (routeOf(id)) {
        case Route::VP:
            ++voiceParamGeneration_;
            break;
        case Route::MB:
            break;  // see the banner above
        case Route::AE:
            ++aetherParamGeneration_;
            break;
        case Route::CFG:
            refreshSpectralSlotFromFactory(id);
            break;
        // FR-019. `FX` BUMPS NO GENERATION COUNTER - neither voiceParamGeneration_
        // nor aetherParamGeneration_. The effects surface reaches the DSP through
        // pushEffectsParams()' own on-change trackers, once per process() call, so
        // a bump would only force an unrelated 37-setter x 16-voice or ten-control
        // reverb fan-out. It shares ENG's and Local's empty body deliberately: the
        // three are written as ONE branch because bugprone-branch-clone (correctly)
        // treats three consecutive `break;`s as a copy-paste smell, and the reason
        // each one is empty is recorded here rather than in three identical arms.
        case Route::FX:
        case Route::ENG:    // pushGlobalParams()' own trackers own these
        case Route::Local:  // consumed inside the processor (master gain, macros, sync pair)
            break;
    }
}

// FR-041b. `id` is one of 408-412. For the four slot IDs this reads the pack's
// already-clamped atomic and copies 540 B out of the prepare-time factory table -
// NO transcendentals. It must NOT call makeFactoryState(), whose own banner reads
// "CONFIGURATION-TIME, not audio-thread: ... it evaluates ~200 std::pow/std::exp
// calls" (spectral_state.h:371-372): nothing debounces markDirty(), so a host
// automating 409-412 would re-run those every block, inside
// processParameterChanges(), a region no SC-008 arm measures.
//
// kMorphStateCountId (408) changes no slot CONTENT, but it must still raise the
// pending flag: setSpectralStateCount is on the same configure-time gate and is
// pushed by the same fan-out.
void Processor::refreshSpectralSlotFromFactory(Vst::ParamID id) noexcept {
    if (id == kMorphStateCountId) {
        const int count = morphParams_.stateCount.load(std::memory_order_relaxed);
        if (count == lastPushedStateCount_) {
            return;  // an unchanged automation point costs nothing
        }
        lastPushedStateCount_ = count;
        spectralStatesPending_ = true;
        spectralRetryMask_ = 0xFFFFu;
        return;
    }

    const int slot = spectralSlotIndexOf(id);
    const int stateId =
        morphParams_.slot[static_cast<std::size_t>(slot)].load(std::memory_order_relaxed);
    if (stateId == lastPushedSlotStateId_[static_cast<std::size_t>(slot)]) {
        return;  // an unchanged automation point costs nothing
    }
    lastPushedSlotStateId_[static_cast<std::size_t>(slot)] = stateId;
    spectralSlots_[static_cast<std::size_t>(slot)] = factoryStates_[clampFactoryIndex(stateId)];
    spectralStatesPending_ = true;
    spectralRetryMask_ = 0xFFFFu;  // every voice must accept again
}

// ==============================================================================
// Phase 9 - the pre-slice pushes (plan 3.3)
// ==============================================================================

// FR-002. The 37 VP fields, gathered from the packs. NO FIELD HERE MAY NAME A
// SeraphisMacroTarget (spec C-1/FR-055): those 27 values reach the voices through
// setTargetBase, and a second write path would double-apply them.
//
// morphTravelRate is the ONE field with a second source: while morph sync is on
// and the host supplies a valid tempo, FR-056's derived rate supersedes ID 404.
// The -1.0f sentinel is below kMinTravelRate, so it can never be a legal rate.
Krate::DSP::SeraphisVoiceParams Processor::buildVoiceParams() const noexcept {
    constexpr auto kRelaxed = std::memory_order_relaxed;
    Krate::DSP::SeraphisVoiceParams p{};

    // -- HarmonicCloud (206, 209, 210) ---------------------------------------
    p.cloudDriftSmoothness = cloudParams_.driftSmoothness.load(kRelaxed);
    p.cloudDecaySec = cloudParams_.decaySec.load(kRelaxed);
    p.cloudEnvOffsetSpread = cloudParams_.envOffsetSpread.load(kRelaxed);

    // -- SpectralMorphEngine (401, 403, 404, 407) ----------------------------
    p.morphBloom = morphParams_.bloom.load(kRelaxed);
    p.morphTravelMode = toTravelMode(morphParams_.travelMode.load(kRelaxed));
    p.morphTravelRate = (lastSyncedTravelRate_ >= 0.0f)
                            ? lastSyncedTravelRate_
                            : morphParams_.travelRate.load(kRelaxed);
    p.morphWaypointSeconds = static_cast<double>(morphParams_.waypointSeconds.load(kRelaxed));

    // -- Spatial / life modulators (601, 602, 603) ---------------------------
    p.spatialRateHz = lifeParams_.spatialRateHz.load(kRelaxed);
    p.spatialCoupling = lifeParams_.spatialCoupling.load(kRelaxed);
    p.spatialGrowth = lifeParams_.spatialGrowth.load(kRelaxed);

    // -- Voice envelope (700, 701) -------------------------------------------
    p.envMode = toEnvelopeMode(lifeParams_.envMode.load(kRelaxed));
    p.envGrowthDurationSec = lifeParams_.growthDurationSec.load(kRelaxed);

    // -- ContinuousBody (800, 801, 803-812) ----------------------------------
    p.bodyMaterial = toBodyMaterial(bodyParams_.material.load(kRelaxed));
    // FR-059(b): ID 801 is the ONE class-(b) `VP` row, so the pushed value is
    // the SMOOTHER's current value, not the raw atomic. resonance_ is stored raw
    // inside ContinuousBody (it is absent from that class's ten-smoother list)
    // and read directly at the control step, so an un-smoothed push is a step in
    // the modal gain recompute.
    p.bodyResonance = resonanceSm_.cellEnd();
    p.bodyKeyTracking = bodyParams_.keyTracking.load(kRelaxed);
    p.bodyDrive = bodyParams_.drive.load(kRelaxed);
    p.bodyMix = bodyParams_.mix.load(kRelaxed);
    p.bodyCloudMix = bodyParams_.cloudMix.load(kRelaxed);
    p.bodyCloudDecaySec = bodyParams_.cloudDecaySec.load(kRelaxed);
    p.bodyCloudSize = bodyParams_.cloudSize.load(kRelaxed);
    p.bodyCloudDamping = bodyParams_.cloudDamping.load(kRelaxed);
    p.bodyWidth = bodyParams_.width.load(kRelaxed);
    p.bodyInputAgc = bodyParams_.inputAgc.load(kRelaxed);
    p.bodyResonatorBypass = bodyParams_.resonatorBypass.load(kRelaxed);

    // -- AtmosphereEngine (1002, 1003, 1005-1007, 1009-1016) -----------------
    p.atmosDensity = atmosParams_.density.load(kRelaxed);
    p.atmosGrainSeconds = atmosParams_.grainSeconds.load(kRelaxed);
    p.atmosPanSpread = atmosParams_.panSpread.load(kRelaxed);
    p.atmosDecorrelation = atmosParams_.decorrelation.load(kRelaxed);
    p.atmosFreezeMix = atmosParams_.freezeMix.load(kRelaxed);
    p.atmosDriftSmoothness = atmosParams_.driftSmoothness.load(kRelaxed);
    p.atmosDriftRangeSemis = atmosParams_.driftRangeSemitones.load(kRelaxed);
    p.atmosJitter = atmosParams_.jitter.load(kRelaxed);
    p.atmosPositionSeconds = atmosParams_.positionSeconds.load(kRelaxed);
    p.atmosPositionSpread = atmosParams_.positionSpread.load(kRelaxed);
    p.atmosPitchSemitones = atmosParams_.pitchSemitones.load(kRelaxed);
    p.atmosPitchSpread = atmosParams_.pitchSpread.load(kRelaxed);
    p.atmosGrainEnvelope = toGrainEnvelopeType(atmosParams_.grainEnvelope.load(kRelaxed));

    return p;
}

// FR-003. The SINGLE mapping from one of C-6's MB rows to its owning atomic - 27
// through Phase 10, 29 since Phase 11 / C-10 appended the two Effects-owned rows.
// FR-055's "never also through SeraphisVoiceParams" is checkable by construction:
// SeraphisVoiceParams has no field for any of them.
float Processor::baseValueForTarget(Krate::DSP::SeraphisMacroTarget target) const noexcept {
    using Target = Krate::DSP::SeraphisMacroTarget;
    constexpr auto kRelaxed = std::memory_order_relaxed;

    switch (target) {
        // -- Voice-owned (19) -------------------------------------------------
        case Target::CloudInharmonicity:  return cloudParams_.inharmonicity.load(kRelaxed);
        case Target::CloudMutation:       return cloudParams_.mutation.load(kRelaxed);
        case Target::CloudSpectralGravity:return cloudParams_.gravity.load(kRelaxed);
        case Target::CloudRichness:       return cloudParams_.richness.load(kRelaxed);
        case Target::CloudSpectralTiltDb: return cloudParams_.tiltDbPerOct.load(kRelaxed);
        case Target::CloudStereoSpread:   return cloudParams_.stereoSpread.load(kRelaxed);
        case Target::CloudAttackTimeSec:  return cloudParams_.attackSec.load(kRelaxed);
        case Target::CloudDriftDepthCents:return cloudParams_.driftDepthCents.load(kRelaxed);
        case Target::MorphEntropy:        return morphParams_.entropy.load(kRelaxed);
        case Target::MorphTargetPosition: return morphParams_.position.load(kRelaxed);
        // FR-059(b): ID 802 is class (b) - damping_ is stored RAW inside
        // ContinuousBody, so the base carries the smoother, not the atomic.
        case Target::BodyDamping:         return bodyDampingSm_.cellEnd();
        case Target::AtmosLevel:          return atmosParams_.level.load(kRelaxed);
        case Target::AtmosBlur:           return atmosParams_.blur.load(kRelaxed);
        case Target::AtmosDriftDepth:     return atmosParams_.driftDepth.load(kRelaxed);
        case Target::SpatialDepth:        return lifeParams_.spatialDepth.load(kRelaxed);
        case Target::VoiceWidth:          return lifeParams_.voiceWidthPercent.load(kRelaxed);
        case Target::EnvStage0Ms:         return lifeParams_.stage0Ms.load(kRelaxed);
        case Target::EnvStage1Ms:         return lifeParams_.stage1Ms.load(kRelaxed);
        case Target::EnvReleaseMs:        return lifeParams_.releaseMs.load(kRelaxed);
        // -- Aether-owned (8) -------------------------------------------------
        case Target::AetherMix:           return aetherParams_.mix.load(kRelaxed);
        case Target::AetherSize:          return aetherParams_.size.load(kRelaxed);
        case Target::AetherWidth:         return aetherParams_.width.load(kRelaxed);
        case Target::AetherShimmerOctaveSend:
            return aetherParams_.shimmerOctave.load(kRelaxed);
        case Target::AetherShimmerFifthSend:
            return aetherParams_.shimmerFifth.load(kRelaxed);
        case Target::AetherBloomSend:     return aetherParams_.bloomSend.load(kRelaxed);
        // FR-059(b): IDs 1215 and 1216 are class (b) - both are DIRECT unsmoothed
        // member stores inside AetherReverb that scale a live [-1,+1] modulator,
        // so a depth step is a delay-length step (1215) or a dimensionality step
        // (1216). The base carries the smoother, not the atomic.
        case Target::AetherSizeBreathDepth:
            return breathDepthSm_.cellEnd();
        case Target::AetherDimensionalityTideDepth:
            return tideDepthSm_.cellEnd();
        // -- Effects-owned (2), Phase 11 C-10 ---------------------------------
        // The RAW atomics, deliberately - unlike the four class-(b) rows above,
        // these two are not smoothed on the way IN. Their smoothing happens
        // DOWNSTREAM of the composition (fxReturnGainSm_ / fxWanderDepthSm_
        // target the COMPOSED value), so the base has to be the unsmoothed
        // origin the macros move from or the smoothing would be applied twice.
        case Target::FxDelaySend:
            return effectsParams_.delayMix.load(kRelaxed);     // ID 1410
        case Target::FxWanderDepth:
            return effectsParams_.wanderDepth.load(kRelaxed);  // ID 1441
        case Target::Count:
        default:
            return 0.0f;
    }
}

// FR-042. ON CHANGE ONLY, plus the settling push.
//
// THE THIRD CLAUSE IS NOT REDUNDANT:
// GridDeliveredValue::onTick() lands the cell end on the target (by assignment)
// on the tick it converges, at which point the settled predicate is ALREADY
// true. Without the latch the converging tick is skipped - the generation
// compare is equal and `settling` is false - and the engine keeps the PREVIOUS
// cell's value, leaving the voice permanently ~1e-4 short of target until some
// unrelated VP parameter moves.
//
// @par Real-Time Safety: allocation-free, lock-free, exception-free.
void Processor::pushVoiceParams() noexcept {
    const bool settling = anyVoiceClassBSmootherUnsettled();
    if (voiceParamGeneration_ == lastAppliedVoiceParamGeneration_ && !settling
        && !wasVoiceClassBSettling_) {
        return;
    }
    engine_->applyVoiceParams(buildVoiceParams());  // FR-002
    lastAppliedVoiceParamGeneration_ = voiceParamGeneration_;
    wasVoiceClassBSettling_ = settling;
    ++applyVoiceParamsCalls_;
}

// FR-043. The five macro knobs, then the 27 VOICE/AETHER-owned MB bases, each ON
// CHANGE ONLY. (Phase 11 / C-10's two Effects-owned bases belong to the
// pre-slice pushEffectsMacroBases() - see its banner for why they cannot live in
// this loop.)
//
// The macro push is its OWN owning push (the macros are route `processor`, not
// `MB`), so it deliberately does NOT increment setTargetBasePushes_ - which is
// what keeps SC-007's setTargetBase row exact at "kNumTargets at prepare, +1 for
// a class-(a) MB change".
//
// The base change detection is PER-TARGET. A single global settling flag would
// re-push all 27 of them for one class-(b) MB change, which SC-007's table
// forbids (it asserts Delta = +1 ... +N on ONE target, the others untouched).
//
// @par Real-Time Safety: allocation-free, lock-free, exception-free. setMacros and
//      setTargetBase are noexcept scalar stores.
void Processor::pushMacroSurfaces() noexcept {
    // --- the five macro knobs (FR-050) ---------------------------------------
    // The values come from macroSm_, NOT from macroParams_ - see
    // readSmoothedMacros()' banner for why IDs 100-104 are class (b).
    //
    // THE THIRD CLAUSE IS NOT REDUNDANT WITH macrosEqual(), for the same reason
    // pushVoiceParams() carries wasVoiceClassBSettling_: near convergence a
    // one-pole's successive chunk values differ by less than one float ULP and
    // compare EQUAL, so a change-only predicate can go quiet BEFORE the smoother
    // reaches its target and leave the matrix permanently short of it. While any
    // of the five is un-settled the push runs unconditionally, which guarantees
    // the tick on which GridDeliveredValue::onTick() lands the cell end on the
    // target is delivered.
    //
    // The macro push is its OWN owning push (the macros are route `processor`,
    // not `MB`), so it deliberately does NOT increment setTargetBasePushes_ -
    // which is what keeps SC-007's setTargetBase row exact at "27 at prepare,
    // +1 for a class-(a) MB change".
    const Krate::DSP::SeraphisMacroValues macros = readSmoothedMacros(macroSm_);
    if (!lastPushedMacrosValid_ || !macrosEqual(macros, lastPushedMacros_)
        || anyMacroSmootherUnsettled()) {
        macros_.setMacros(macros);  // seraphis_macro_matrix.h:599
        lastPushedMacros_ = macros;
        lastPushedMacrosValid_ = true;
    }

    // --- the 27 VOICE/AETHER-owned MB bases (FR-003) -------------------------
    // The loop stops at kFirstEffectsTarget. The two Effects-owned bases are NOT
    // pushed here: they are owned by pushEffectsMacroBases(), which runs in the
    // pre-slice block ABOVE the composition so that a deep-knob write reaches
    // composedEffects_ on the block the host delivered it (FR-039's "on exactly
    // the same blocks"). Pushing them from inside this loop would put them one
    // whole block behind the composition that reads them - see that function's
    // banner. There is still EXACTLY ONE base writer per target.
    for (std::size_t t = 0; t < Krate::DSP::SeraphisMacroMatrix::kFirstEffectsTarget; ++t) {
        const auto target = static_cast<Krate::DSP::SeraphisMacroTarget>(t);
        const float value = baseValueForTarget(target);
        // PER-TARGET settling (plan 3.5.5), and the macro smoothers are
        // deliberately NOT in this predicate - the macro push above owns them.
        // Exactly ONE target re-pushes per chunk per un-settled class-(b) `MB`
        // row, so SC-007's Delta is 1 ... N_chunk and the other 28 are untouched.
        if (lastPushedBaseValid_ && value == lastPushedBase_[t]
            && !targetClassBUnsettled(target)) {
            continue;  // ON CHANGE ONLY
        }
        macros_.setTargetBase(target, value);
        lastPushedBase_[t] = value;
        ++setTargetBasePushes_;  // INVOCATIONS, for SC-007
    }
    lastPushedBaseValid_ = true;
}

// Phase 11 C-10 / FR-038 / FR-039. THE TWO EFFECTS-OWNED BASES, and the reason
// they are not in pushMacroSurfaces()' loop.
//
// WHY THIS FUNCTION EXISTS. `composedEffects_ = macros_.computeEffectsTargets()`
// is evaluated ONCE per reference-cell tick, in onCell() (block-rate T3.9),
// because FR-012 fixes updateEffectsBypassState() at that cadence and the send's
// chunk machine is not slice-partitionable. pushMacroSurfaces() runs at the
// engine ticks (onControlTick) and at the END of onCell(). So a base pushed from
// there is always one whole cell behind the composition that reads it - and for
// the two Effects-owned targets the base IS the deep parameter
// (baseValueForTarget returns the raw ID 1410 / 1441 atomic), so that lag is a
// lag on the DEEP path, not on the macro path. It would break three shipped
// Phase 10 properties at once:
//
//   * FR-010's RAW wander predicate, which SC-018 takes on the first cell tick
//     after the host writes kFxWanderDepthId = 0 (integration/effects_chain_test.cpp's
//     "depth never reaches BrownianDrift::setDepth");
//   * FR-039's own "the send-stage skip is taken on exactly the same cells",
//     which is what keeps SC-001 exact;
//   * SC-017's block-size invariance - a lag of one more cell moves a
//     transition by a cell, a needless delay on the deep knob.
//
// The macro half keeps its ruled one-cell lag (ruling R13 (a), the old
// one-block lag at 44.1 kHz / 512): macros_.setMacros() is pushed after the
// composition, so a move on IDs 100-104 composes on the next cell tick, and a
// fresh instance composes its first cell from the matrix defaults. Only the deep
// origin is made current, which is the half FR-039 pins bit-for-bit.
//
// ON CHANGE ONLY, exactly like the loop it was split out of, and sharing
// lastPushedBase_[] / lastPushedBaseValid_ with it - so SC-007's table is
// unmoved: kNumTargets invocations at prepare (2 here + 27 there) and +1 for a
// class-(a) change. There is NO settling clause: unlike the four class-(b) `MB`
// rows whose base is a smoother read-back, these two bases are raw atomics that
// STEP, and their class-(b) smoothing (fxReturnGainSm_ / fxWanderDepthSm_)
// happens DOWNSTREAM of the composition. A settling clause here would re-push an
// unchanged value on every chunk of every send ramp for no observable at all.
//
// @par Real-Time Safety: allocation-free, lock-free, exception-free. Two relaxed
//      atomic loads and two noexcept scalar stores.
void Processor::pushEffectsMacroBases() noexcept {
    using Matrix = Krate::DSP::SeraphisMacroMatrix;
    for (std::size_t t = Matrix::kFirstEffectsTarget;
         t < Matrix::kFirstEffectsTarget + Matrix::kNumEffectsTargets; ++t) {
        const auto target = static_cast<Krate::DSP::SeraphisMacroTarget>(t);
        const float value = baseValueForTarget(target);
        if (lastPushedBaseValid_ && value == lastPushedBase_[t]) {
            continue;  // ON CHANGE ONLY
        }
        macros_.setTargetBase(target, value);
        lastPushedBase_[t] = value;
        ++setTargetBasePushes_;  // INVOCATIONS, for SC-007
    }
}

// FR-044. NO settling clause: no AE ID is class (b).
//
// @par Real-Time Safety: allocation-free, lock-free, exception-free.
void Processor::pushAetherParamsIfDirty() noexcept {
    if (aetherParamGeneration_ == lastAppliedAetherParamGeneration_) {
        return;
    }
    applyAetherParams(*reverb_, aetherParams_);  // FR-049
    applyAetherFreeze();                         // ID 1204
    lastAppliedAetherParamGeneration_ = aetherParamGeneration_;
    ++applyAetherParamsCalls_;
}

// FR-046. On PENDING only, retried once per process() call until every voice has
// accepted, then cleared.
//
// THE RETRY IS PER-VOICE, NEVER WHOLE-POOL. applySpectralStates writes all four
// slots to every voice in the mask, and SpectralMorphEngine::setState runs
// isValidSpectralState PLUS buildSanitized - a full 64-entry std::log2 pass
// (spectral_morph_engine.h:296-301, :537-543) - BEFORE the identity check at
// :302-304 that would make it a no-op. One whole-pool pass therefore costs
// 16 x 4 x 64 ~= 4096 std::log2.
//
// Phase 11 FR-033a (D-1) removed SeraphisVoice's configure-time gate from
// setSpectralState/setSpectralStateCount, so a SOUNDING voice accepts too: the
// mask now empties on the FIRST attempt and the loop below is a one-block
// convergence, not a per-block retry for the length of a held note. The retry
// machinery is kept because nothing here may assume it - a future rejecting
// caller would otherwise silently lose the push.
//
// THE PARAMETER ATOMICS ARE NEVER TOUCHED IN RESPONSE TO A REJECTION (FR-046
// clause 4): a rejected write is retried, not rolled back.
//
// @par Real-Time Safety: allocation-free, lock-free, exception-free. `before` is a
//      16-entry std::array by value on the audio stack, not a heap container.
void Processor::pushSpectralStatesIfPending() noexcept {
    if (!spectralStatesPending_) {
        return;
    }

    constexpr std::size_t kMaxVoices = Krate::DSP::SeraphisEngine::kMaxVoices;
    std::array<std::uint32_t, kMaxVoices> before{};
    for (std::size_t v = 0; v < kMaxVoices; ++v) {
        before[v] = engine_->getVoice(v).getRejectedConfigureTimeCallCount();  // :784
    }

    engine_->applySpectralStates(spectralSlots_.data(),
                                 morphParams_.stateCount.load(std::memory_order_relaxed),
                                 spectralRetryMask_);  // FR-005
    ++applySpectralStatesAttempts_;

    for (std::size_t v = 0; v < kMaxVoices; ++v) {
        const auto bit = static_cast<std::uint16_t>(std::uint16_t{1} << v);
        if ((spectralRetryMask_ & bit) == 0u) {
            continue;
        }
        if (engine_->getVoice(v).getRejectedConfigureTimeCallCount() == before[v]) {
            spectralRetryMask_ = static_cast<std::uint16_t>(spectralRetryMask_ & ~bit);
        }
    }

    if (spectralRetryMask_ == 0u) {  // FR-046 clause 3
        spectralStatesPending_ = false;
        ++applySpectralStatesCalls_;  // SC-007 counts SUCCESSES
    }
    // else: leave the flag set and retry NEXT BLOCK, to the remaining voices only.
}

// Phase 11 FR-030 / FR-043 (plan 6.3, T011). THE ONE CONSUMER of the per-partial
// override table - see the banner on the declaration in processor.h for the
// thread ownership, the mask polarity and the cost.
//
// THE LOOP IS UNCONDITIONAL OVER ALL 64 INDICES AND PUSHES BOTH POLARITIES.
// Walking only the set bits of partialMaskBits_ would make CLEARING a bit a
// no-op at the engine - there would be no call at all for the cleared index -
// and masked_[i] would stay true for the life of the instance. SC-033's unmask
// half is exactly that observation.
//
// The pan half IS conditional, and legitimately so: setPartialPosition RAISES
// positionOverridden_[i] (harmonic_cloud.h:1069-1079), so pushing an
// un-authored partial would install an override that the seeded FR-021 scatter
// never asked for. A partial with no authored pan must be left to the scatter,
// which is what the panBits test preserves. A pan the previous re-push installed
// and the table no longer carries (a state load that dropped it) is cleared back
// to the scatter.
void Processor::repushPartialOverrides() noexcept {
    const std::uint64_t panBits = partialPanOverrideBits_.load(std::memory_order_relaxed);
    const std::uint64_t maskBits = partialMaskBits_.load(std::memory_order_relaxed);
    const std::uint64_t droppedPanBits = pushedPanBits_ & ~panBits;

    for (std::size_t i = 0; i < Krate::DSP::HarmonicCloud::kMaxPartials; ++i) {
        const bool masked = ((maskBits >> i) & 1u) != 0u;
        // `active` is the INVERSE of "masked" (harmonic_cloud.h:1082-1089).
        engine_->setPartialMaskAllVoices(i, !masked);
        if (((panBits >> i) & 1u) != 0u) {
            engine_->setPartialPositionAllVoices(
                i, partialPanStaging_[i].load(std::memory_order_relaxed));
        } else if (((droppedPanBits >> i) & 1u) != 0u) {
            engine_->clearPartialPositionAllVoices(i);
        }
    }
    pushedPanBits_ = panBits;
}

// FR-041b (plan 3.7 steps 3-4). spectralSlotsConsuming_ is stored BEFORE the
// handoff is cleared; THAT ORDER IS THE WHOLE INTERLOCK - it is what stops the
// message-thread publisher from picking the buffer this copy is reading.
//
// The publisher half (setState -> staging write -> release store) lands with the
// v2 state stream; this consumer is complete and correct on its own, and is a
// no-op until a handoff is published.
//
// @par Real-Time Safety: allocation-free, lock-free, exception-free. The copy is
//      4 x 540 B of trivially-copyable POD.
void Processor::consumeSpectralSlotHandoff() noexcept {
    const int handoff = spectralSlotsHandoff_.load(std::memory_order_acquire);
    // Negative test first, so the width comparison is size_t vs size_t.
    if (handoff < 0
        || static_cast<std::size_t>(handoff) >= spectralSlotsStaging_.size()) {
        return;
    }
    spectralSlotsConsuming_.store(handoff, std::memory_order_release);
    spectralSlotsHandoff_.store(-1, std::memory_order_release);
    spectralSlots_ = spectralSlotsStaging_[static_cast<std::size_t>(handoff)];
    spectralSlotsConsuming_.store(-1, std::memory_order_release);
    spectralStatesPending_ = true;
    spectralRetryMask_ = 0xFFFFu;
    ++spectralHandoffConsumes_;  // SC-023 clause 5
}

// FR-056 / C-7 / C-3 amendment 2. TEMPO IS SAMPLED ONCE PER process() CALL, never
// per slice: ProcessContext carries one tempo per block by construction, so a
// per-slice read would re-derive the identical value for nothing.
//
// The FALLBACK is stated, not incidental: no context, no valid tempo or a
// non-positive tempo falls back to the free-running kMorphTravelRateId value.
// NEVER silence, never zero, and never a retained stale synced rate.
//
// Block-rate T3.41: the tempo, its validity and the time signature come from the
// shared HostTransport (ctx = transport.at(offset, cell), tempoValid =
// transport.tempoValidThisCall()), never from the raw ProcessContext. The kept
// tempo in ctx is the host's when tempoValid; the time signature is the host's
// when kTimeSigValid and in range, else 4/4 (bar = 4 beats, as before).
//
// @par Real-Time Safety: allocation-free, lock-free, exception-free. One division;
//      beatsPerJourney is never zero by construction (the smallest entry is 0.25,
//      bar-independent), so the division cannot produce a non-finite rate before
//      its clamp.
void Processor::updateSyncedTravelRate(const Krate::DSP::BlockContext& ctx, bool tempoValid) noexcept {
    using Morph = Krate::DSP::SpectralMorphEngine;

    if (!morphParams_.sync.load(std::memory_order_relaxed)) {
        if (lastSyncedTravelRate_ >= 0.0f) {
            lastSyncedTravelRate_ = -1.0f;
            ++voiceParamGeneration_;  // ID 404 is back in force; re-push it
        }
        return;
    }
    if (!tempoValid) {
        if (lastSyncedTravelRate_ >= 0.0f) {
            lastSyncedTravelRate_ = -1.0f;
            ++voiceParamGeneration_;
        }
        return;
    }

    // C-7's bar rule, and the ONLY reading of "bar" permitted. HostTransport
    // gives 4/4 (common time) when the host marks no valid time signature.
    const double barBeats = static_cast<double>(ctx.timeSignatureNumerator)
                            * (4.0 / static_cast<double>(ctx.timeSignatureDenominator));
    const std::size_t idx =
        clampSyncNoteIndex(morphParams_.syncNote.load(std::memory_order_relaxed));
    const double beats = kSyncNoteBeats[idx] * (kSyncNoteIsBarDenominated[idx] ? barBeats : 1.0);
    const auto rate = static_cast<float>(std::clamp(ctx.tempoBPM / (60.0 * beats),
                                                    static_cast<double>(Morph::kMinTravelRate),
                                                    static_cast<double>(Morph::kMaxTravelRate)));
    if (lastSyncedTravelRate_ < 0.0f
        || std::fabs(rate - lastSyncedTravelRate_) > kSyncedRateEpsilon) {
        lastSyncedTravelRate_ = rate;
        ++voiceParamGeneration_;  // FR-042 amendment 2
    }
}

// FR-047. THE shared invalidation sequence - one body, two situations. It is PURE
// INVALIDATION and touches no DSP object of its own: that is the only reading that
// is thread-safe, because setState() may legally run concurrently with process()
// and writing ~40 tracker scalars from the message thread would be a data race on
// every one of them. The message thread raises forcePushAllPending_ and nothing
// else; process() consumes it and calls this.
//
// @par Real-Time Safety: allocation-free, lock-free, exception-free.
void Processor::pushAllSurfaces(SurfaceInvalidation scope) noexcept {
    // The four slot ids are captured BEFORE the fill below, so the guard at the
    // bottom can tell "a slot actually moved" from "nothing changed".
    const std::array<int, 4> previousSlotIds = lastPushedSlotStateId_;

    ++voiceParamGeneration_;
    ++aetherParamGeneration_;
    lastAppliedVoiceParamGeneration_ = kGenerationSentinel;   // cannot compare equal
    lastAppliedAetherParamGeneration_ = kGenerationSentinel;
    lastPushedBaseValid_ = false;   // forces all kNumTargets setTargetBase pushes
    lastPushedMacros_ = Krate::DSP::SeraphisMacroValues{};
    lastPushedMacrosValid_ = false;
    // FR-034. Every effects push tracker is invalidated here, so a setState()
    // that arrives AFTER setupProcessing() re-pushes the whole effects surface
    // rather than leaving the DSP on the prepare-time values: the composed
    // saturation tracker, and the eleven SpectralDelay/drift trackers behind the
    // one shared first-call flag (T014's ten, plus T016's composed freeze).
    lastPushedSaturationValid_ = false;
    lastPushedFxValid_ = false;
    lastPushedFreezeValid_ = false;
    lastSyncedTravelRate_ = -1.0f;
    // A PRESET LOAD SNAPS; it does not ramp. SC-023 clause 4 asserts every
    // route's read-back after ONE block, and a 20 ms class-(b) ramp over a 512-
    // sample block reaches only ~93 % of target - the exact-equality read-back
    // would fail for a correct implementation. Consumed by onCell()'s snap
    // arm, right after setParamSmootherTargets().
    snapParamSmoothers_ = true;
    wasVoiceClassBSettling_ = false;  // the snap makes the settling latch moot
    // SER-028. A preset with Freeze on waits for its own first sound, not for what
    // was played before it and has long died away. A reverb that is frozen keeps
    // what it holds.
    if (aetherParams_.freeze.load(std::memory_order_relaxed) && !aetherFreezeEffective_) {
        aetherFedCells_ = 0;
    }
    lastPushedSlotStateId_.fill(-1);  // force the next CFG compare to miss
    lastPushedStateCount_ = -1;

    // --- Reprepared-ONLY invalidations ---------------------------------------
    // engine_->setSeed re-derives all sixteen voice seeds and AetherReverb::setSeed
    // is a documented mid-render drift/tide discontinuity; setPolyphony walks the
    // allocator's excess-slot loop and re-targets sumGain_. On the PresetLoad path
    // setState() wrote both atomics BEFORE the release store, so the ordinary
    // compare in pushGlobalParams() already delivers a changed value and forcing an
    // unchanged one is a discontinuity for nothing.
    if (scope == SurfaceInvalidation::Reprepared) {
        lastPushedSeedIndex_ = -1;
        lastPushedPolyphony_ = kPolyphonySentinel;  // 0: never a legal clamped value
    }

    // --- The spectral fan-out is raised ONLY when a slot actually differs ------
    // Raising it unconditionally costs 16 voices x 4 slots = 64 buildSanitized
    // calls = 4096 std::log2 in ONE process() call, on EVERY setState().
    bool slotsMoved = false;
    for (std::size_t s = 0; s < previousSlotIds.size(); ++s) {
        const int wanted =
            morphParams_.slot[s].load(std::memory_order_relaxed);
        if (wanted != previousSlotIds[s]) {
            slotsMoved = true;
            break;
        }
    }
    if (scope == SurfaceInvalidation::Reprepared || slotsMoved) {
        spectralStatesPending_ = true;  // pushes NOTHING spectral itself
        spectralRetryMask_ = 0xFFFFu;
    }
}

// FR-047. The message thread's ENTIRE contribution to the force-push: one
// release store. Everything it pairs with - the ~40 tracker scalars
// pushAllSurfaces() resets - is written only from the audio thread, which
// consumes this flag at the top of process() with an acquire exchange.
//
// @par Real-Time Safety: allocation-free, lock-free, exception-free (it is not
//      on the audio thread either way).
void Processor::requestPushAllSurfaces() noexcept {
    forcePushAllPending_.store(true, std::memory_order_release);
}

// Plan 3.7 step 1. MESSAGE THREAD ONLY.
//
// At most TWO of the three buffers can be excluded - the published one and the
// one being copied - so the bounded three-iteration scan always terminates with
// a free buffer and never waits on the audio thread's progress. That last part
// is what makes it correct when setState() arrives with the audio thread
// STOPPED, where a spin on the handoff flag would never clear.
//
// The two loads are ACQUIRE, and the order (handoff first, then consuming)
// pairs with the consumer's release stores: if `handoff` reads -1, that
// happens-after the consumer's release store of -1, which happens-after its
// release store of `consuming = idx`, so the `consuming` load below sees either
// `idx` (copy in flight, buffer excluded) or -1 (copy finished, buffer safe).
std::size_t Processor::pickStagingBuffer() noexcept {
    const auto count = static_cast<int>(spectralSlotsStaging_.size());
    const int published = spectralSlotsHandoff_.load(std::memory_order_acquire);
    const int consuming = spectralSlotsConsuming_.load(std::memory_order_acquire);

    for (int k = 0; k < count; ++k) {
        const int w = (stagingWriteCursor_ + k) % count;
        if (w != published && w != consuming) {
            return static_cast<std::size_t>(w);
        }
    }
    // Unreachable with three buffers and at most two exclusions; the fallback
    // exists so the function is total rather than falling off the end.
    return static_cast<std::size_t>(((stagingWriteCursor_ % count) + count) % count);
}

// ==============================================================================
// Phase 11 C-5 (plan 6.2, 6.2a) - the edit channel. MESSAGE THREAD ONLY.
// ==============================================================================

// Plan 6.2a. Lazy, message-thread reconciliation of the authoring mirror with
// the four slot dropdowns.
//
// The audio thread's own tracker for the same four IDs is
// lastPushedSlotStateId_, written by refreshSpectralSlotFromFactory() from
// processParameterChanges(); that function is NOT the place to seed this mirror,
// because it runs on the audio thread and the mirror is message-thread state.
// Reading morphParams_.slot[] here instead is legal from either thread - it is
// the pack's std::atomic<int>, which is what every other consumer already reads.
//
// factoryStates_ is immutable from the constructor on (see its banner), so the
// copy below needs no synchronisation either.
void Processor::syncAuthoringMirrorFromDropdowns() noexcept {
    for (std::size_t s = 0; s < spectralSlotsAuthoring_.size(); ++s) {
        const int stateId = morphParams_.slot[s].load(std::memory_order_relaxed);
        if (stateId == lastAuthoredSlotStateId_[s]) {
            continue;  // unchanged: an authored edit in this slot SURVIVES
        }
        lastAuthoredSlotStateId_[s] = stateId;
        spectralSlotsAuthoring_[s] = factoryStates_[clampFactoryIndex(stateId)];
    }
}

// Plan 6.2 steps 1-6. The second writer on the Phase 9 staging ring, using the
// identical published sequence: pick, seed, mutate, validity-gate, release-store,
// advance the cursor. No second interlock and no lock, because this runs on the
// same message thread setState() writes the ring from.
void Processor::stageSlotEdit(std::size_t slot,
                              const Krate::DSP::SpectralState& edited) noexcept {
    if (slot >= spectralSlotsAuthoring_.size()) {
        return;  // belt to applyEditMessage()'s braces
    }

    // (4) FIRST, because it is the only thing that can make this a no-op:
    // SpectralMorphEngine::setState rejects an invalid state wholesale
    // (spectral_morph_engine.h:296-298), so publishing one would be a silently
    // inert edit. Checking here turns it into a DROPPED one, and leaves both the
    // ring and the mirror untouched.
    if (!Krate::DSP::isValidSpectralState(edited)) {
        return;
    }

    // (1) The existing three-buffer chooser: neither published nor being copied.
    const std::size_t w = pickStagingBuffer();

    // (2) Seed the WHOLE buffer from the message-thread mirror, so the three
    // slots this edit does not touch are not lost. NEVER from spectralSlots_,
    // which is audio-thread-owned.
    spectralSlotsStaging_[w] = spectralSlotsAuthoring_;

    // (3)
    spectralSlotsStaging_[w][slot] = edited;

    // (5) Publish, then advance the cursor - plan 3.7 step 3's order exactly.
    spectralSlotsHandoff_.store(static_cast<int>(w), std::memory_order_release);
    stagingWriteCursor_ = static_cast<int>((w + 1u) % spectralSlotsStaging_.size());

    ++editStageWrites_;

    // (6) ...and the mirror follows the ring, so the NEXT edit in the same
    // gesture composes on top of this one rather than on top of a stale slot.
    spectralSlotsAuthoring_[slot] = edited;
}

// Plan 6.2. Validation first (C-5 clause 5), then the eight-row dispatch.
//
// EVERY rejection is a SILENT return: an EditMessage is untrusted input, and the
// mutators' own rejection (C-6) is the second line of defence, not the first.
void Processor::applyEditMessage(const UI::EditMessage& message) noexcept {
    // --- C-5 clause 5, in order --------------------------------------------
    if (message.kind >= UI::kEditKindCount) {
        return;  // unknown kind
    }
    const bool namesASlot = (message.kind == 1 || message.kind == 4 || message.kind == 5
                             || message.kind == 6 || message.kind == 7);
    if (namesASlot && message.slot > 3u) {
        return;
    }
    const bool namesAPartial = (message.kind == 1 || message.kind == 2 || message.kind == 3);
    if (namesAPartial
        && message.index >= static_cast<std::uint16_t>(Krate::DSP::HarmonicCloud::kMaxPartials)) {
        return;
    }
    // BIT PATTERN, never std::isnan: this TU is compiled with the plugin's normal
    // flags and the macOS leg is -ffast-math (spectral_state.h:21-23 states the
    // same rule for the mutators themselves).
    if (Krate::DSP::detail::isNaN(message.a) || Krate::DSP::detail::isInf(message.a)
        || Krate::DSP::detail::isNaN(message.b) || Krate::DSP::detail::isInf(message.b)) {
        return;
    }

    const auto slot = static_cast<std::size_t>(message.slot);
    const auto partial = static_cast<std::size_t>(message.index);

    switch (message.kind) {
        case 0: {  // EditorGate - C-2 clause 6's producer gate.
            cloudFrameEnabled_.store(message.a != 0.0f, std::memory_order_relaxed);
            return;
        }
        case 1: {  // PartialRatioAmp
            syncAuthoringMirrorFromDropdowns();
            Krate::DSP::SpectralState edited = spectralSlotsAuthoring_[slot];
            Krate::DSP::setPartial(edited, partial, message.a, message.b);
            stageSlotEdit(slot, edited);
            return;
        }
        case 2: {  // PartialPan - STAGED, no engine call (plan 6.2's reversal).
            partialPanStaging_[partial].store(std::clamp(message.a, -1.0f, 1.0f),
                                              std::memory_order_relaxed);
            const std::uint64_t bit = std::uint64_t{1} << partial;
            partialPanOverrideBits_.fetch_or(bit, std::memory_order_relaxed);
            partialOverridesPending_.store(true, std::memory_order_release);
            return;
        }
        case 3: {  // PartialMask - STAGED, no engine call.
            //
            // `a` is the TOGGLED value the controller computed from
            // CloudFrame::maskBits (Q5), never an unconditional mask, so both
            // directions are reachable and a masked partial can be un-masked.
            const std::uint64_t bit = std::uint64_t{1} << partial;
            if (message.a != 0.0f) {
                partialMaskBits_.fetch_or(bit, std::memory_order_relaxed);
            } else {
                partialMaskBits_.fetch_and(~bit, std::memory_order_relaxed);
            }
            // A mask edit is an override on that partial whichever way it went -
            // CloudFrame::overriddenBits is "pan AND/OR mask".
            partialOverridesPending_.store(true, std::memory_order_release);
            return;
        }
        case 4: {  // BlendStates - ABSOLUTE, from the latched pristine A (Q2).
            if (!blendSnapshotValid_) {
                return;  // no live kind-7 snapshot for this gesture -> DROPPED
            }
            // `b` carries slot B as a float. THE RANGE TEST HAPPENS IN FLOAT,
            // BEFORE the cast, and that order is load-bearing: `b` is only
            // screened for finiteness above, so a value like 1e30 is legal input
            // here, and static_cast<int> of a float outside int's range is
            // undefined behaviour - a fuzzed message must not be able to reach
            // it.
            if (!(message.b >= 0.0f) || !(message.b < 4.0f)) {
                return;
            }
            const auto bIndex = static_cast<std::size_t>(message.b);
            syncAuthoringMirrorFromDropdowns();
            const Krate::DSP::SpectralState blended = Krate::DSP::blendStates(
                blendSnapshotA_, spectralSlotsAuthoring_[bIndex], message.a);
            stageSlotEdit(slot, blended);
            return;
        }
        case 5: {  // TiltState - `a` is an ABSOLUTE dB/oct (C-6), never a delta.
            syncAuthoringMirrorFromDropdowns();
            Krate::DSP::SpectralState edited = spectralSlotsAuthoring_[slot];
            Krate::DSP::tiltState(edited, message.a);
            stageSlotEdit(slot, edited);
            return;
        }
        case 6: {  // SlotSelect - a slot change ENDS any gesture.
            selectedEditSlot_ = static_cast<int>(message.slot);
            blendSnapshotValid_ = false;
            return;
        }
        case 7: {  // BlendBegin - latches A and writes the ring NOT AT ALL.
            syncAuthoringMirrorFromDropdowns();
            blendSnapshotA_ = spectralSlotsAuthoring_[slot];
            blendSnapshotValid_ = true;
            return;
        }
        default:
            return;  // unreachable: kind was range-checked above
    }
}

// ==============================================================================
// FR-059 clause (b) - the class-(b) smoother machinery (plan 3.5)
// ==============================================================================

// The TWELVE class-(b) smoothers: Phase 9's nine in the order plan 3.5.3 lists
// the IDs - 801, 802, 1215, 1216, then the five macro knobs 100-104 - followed
// by Phase 10's three, IDs 1410, 1441 and 1443 (FR-038b clause 2).
//
// EVERY member of this array MOVES only in onControlTick() (one onTick() per
// engine tick) and is otherwise READ (cellEnd(), or at() for the send's in-cell
// interpolation). The invariant is written out beside the declarations in
// processor.h.
//
// @par Real-Time Safety: allocation-free, lock-free, exception-free. A
//      fixed-size array of twelve pointers, returned BY VALUE - see the banner
//      on the declaration for why the type is pinned.
std::array<Krate::DSP::GridDeliveredValue*, 12> Processor::classBSmoothers() noexcept {
    return {{&resonanceSm_, &bodyDampingSm_, &breathDepthSm_, &tideDepthSm_,
             macroSm_.data(), &macroSm_[1], &macroSm_[2], &macroSm_[3],
             &macroSm_[4], &fxReturnGainSm_, &fxWanderDepthSm_, &fxAzimuthDepthSm_}};
}

// Twelve setTarget() calls (grid_delivered_value.h) from the already-clamped
// atomics. The packs denormalize and clamp on the way in, so no clamp is
// repeated here - with TWO exceptions, both of which take a COMPOSED value rather
// than an atomic: ID 1410, whose target is fxEffectiveReturnGain_, and ID 1441,
// whose target is the Phase 11 macro composition. computeEffectsTargets()
// returns the RAW sum, so that one clamp is required
// (seraphis_macro_matrix.h:662-666).
//
// IT DOES NOT CONSUME snapParamSmoothers_. That flag is consumed by the snap arm
// that runs right AFTER this function in onCell() - the snap has to see the
// target set that precedes it, or a preset load would ramp.
//
// @par Real-Time Safety: allocation-free, lock-free, exception-free.
void Processor::setParamSmootherTargets() noexcept {
    constexpr auto kRelaxed = std::memory_order_relaxed;

    resonanceSm_.setTarget(bodyParams_.resonance.load(kRelaxed));           // ID 801
    bodyDampingSm_.setTarget(bodyParams_.damping.load(kRelaxed));           // ID 802
    breathDepthSm_.setTarget(aetherParams_.sizeBreathDepth.load(kRelaxed)); // ID 1215
    tideDepthSm_.setTarget(aetherParams_.tideDepth.load(kRelaxed));         // ID 1216

    macroSm_[0].setTarget(macroParams_.dream.load(kRelaxed));     // ID 100
    macroSm_[1].setTarget(macroParams_.bloom.load(kRelaxed));     // ID 101
    macroSm_[2].setTarget(macroParams_.dissolve.load(kRelaxed));  // ID 102
    macroSm_[3].setTarget(macroParams_.gravity.load(kRelaxed));   // ID 103
    macroSm_[4].setTarget(macroParams_.entropy.load(kRelaxed));   // ID 104

    // Phase 10, FR-038b clause 2. ID 1410 takes the COMPOSED value
    // updateEffectsBypassState() computed for this cell tick, NOT the raw
    // kFxDelayMixId atomic: FR-023a lifts the return gain to
    // kFxFreezeMinReturnGain while the freeze is engaged, and FR-008/FR-009's
    // engage/bypass ramp IS this smoother travelling to that composed value.
    // Targeting the raw atomic instead would make a freeze at mix 0 silent.
    // The state machine runs earlier in the same onCell(), so the value read
    // here is this cell tick's, never the previous one's.
    fxReturnGainSm_.setTarget(fxEffectiveReturnGain_);                        // ID 1410
    // Phase 11 FR-038 (plan section 4, substitution 2). ID 1441 takes the
    // COMPOSED depth - `deep base + the Entropy row` - clamped to the unit range
    // this smoother's consumer (runWanderStage's width multiply) assumes.
    // fxEffectiveReturnGain_ above needs no second substitution: it is DERIVED
    // from the already-composed `mix` inside updateEffectsBypassState(), so
    // substitution 1 carries through to the engage/bypass ramp and to FR-023a's
    // freeze-forced gain unchanged.
    fxWanderDepthSm_.setTarget(std::clamp(composedEffects_.wanderDepth, 0.0f, 1.0f));  // ID 1441
    fxAzimuthDepthSm_.setTarget(effectsParams_.azimuthDepth.load(kRelaxed));  // ID 1443
}

// Block-rate T3.11. The targets, then the snap arm that consumes
// snapParamSmoothers_ / paramSmootherBypass_ (it has to see the target set that
// precedes it, or a preset load would ramp). One member for onCell() and
// onParamsDelivered().
bool Processor::retargetParamSmoothers() noexcept {
    setParamSmootherTargets();
    if (!snapParamSmoothers_ && !paramSmootherBypass_) {
        return false;
    }
    for (Krate::DSP::GridDeliveredValue* s : classBSmoothers()) {
        s->snapTo(s->target());
    }
    snapParamSmoothers_ = false;
    return true;
}

// The settling clauses of the two pushes ask whether the DELIVERED value (the
// cell end) has reached its target: GridDeliveredValue lands it exactly on the
// target, by assignment, on the tick it converges (grid_delivered_value.h).
// wantsControlTick() asks the stricter isSettled() (the whole cell flat), which
// keeps the ticks running one cell longer; on that extra tick no value moves,
// so these clauses push nothing more.
//
// The ONLY class-(b) `VP` row is ID 801 (plan 3.5.3): the other eight are the
// five macro knobs and three `MB` bases, none of which travels through
// SeraphisVoiceParams.
bool Processor::anyVoiceClassBSmootherUnsettled() const noexcept {
    return resonanceSm_.cellEnd() != resonanceSm_.target();
}

bool Processor::anyMacroSmootherUnsettled() const noexcept {
    return std::ranges::any_of(macroSm_, [](const Krate::DSP::GridDeliveredValue& s) noexcept {
        return s.cellEnd() != s.target();
    });
}

// PER-TARGET, never one flag for all 29 - see pushMacroSurfaces()' banner. The
// other 24 targets are class (a): their component smooths, ramps, gates or
// snapshots the pushed value itself.
//
// Phase 11 C-10's two Effects-owned rows are DELIBERATELY ABSENT. IDs 1410 and
// 1441 are class-(b) IDs on the continuity surface (param_continuity_test.cpp's
// kContinuityMechanism[] names fxReturnGainSm_ / fxWanderDepthSm_ for them), but
// this predicate is not about an ID's continuity mechanism - it is about whether
// the value pushed as a BASE is a smoother read-back that can go quiet before it
// converges. For the four rows above it is (bodyDampingSm_ etc. are read through
// cellEnd()); for these two it is not - baseValueForTarget() returns the
// RAW atomic, which steps, and their smoothing happens DOWNSTREAM of the
// composition. They are also not pushed by pushMacroSurfaces() at all any more
// (pushEffectsMacroBases() owns them), so a clause here would be unreachable.
bool Processor::targetClassBUnsettled(Krate::DSP::SeraphisMacroTarget target) const noexcept {
    using Target = Krate::DSP::SeraphisMacroTarget;
    switch (target) {
        case Target::BodyDamping:
            return bodyDampingSm_.cellEnd() != bodyDampingSm_.target();
        case Target::AetherSizeBreathDepth:
            return breathDepthSm_.cellEnd() != breathDepthSm_.target();
        case Target::AetherDimensionalityTideDepth:
            return tideDepthSm_.cellEnd() != tideDepthSm_.target();
        default:
            return false;
    }
}

// ==============================================================================
// Phase 11 C-2 / FR-012 / FR-014 / FR-015 (plan 5.3) - the cloud-frame producer
// ==============================================================================
// THE BODY ORDER IS NORMATIVE, and every step of it is load-bearing:
//
//   1. the GATE, and it is the ONLY short-circuit;
//   2. the ATTEMPT counter - incremented whenever the GATE is open,
//      INDEPENDENTLY of whether a queue exists;
//   3. the FOCUS voice (C-2 clause 4's three clauses, in order);
//   4. fill the MEMBER pendingFrame_ field by field;
//   5. TRANSPORT ONLY FROM HERE DOWN.
//
// WHY THE HANDLER IS NOT A PRECONDITION OF THE ATTEMPT. The headless harness
// this phase's criteria run in - plugins/seraphis/tests/seraphis_test_fixture.h's
// ProcessorFixture - does initialize(nullptr) -> setupProcessing ->
// setActive(true) and NEVER calls connect(), so dataExchangeHandler_ is null in
// every plugin-side test. Returning early on a null handler would leave
// cloudFramePublishAttemptCountForTest() reading 0 and pendingFrame_ never
// written, on a CORRECT implementation - i.e. SC-001 arm A, SC-006, SC-007,
// SC-008, SC-014, SC-017 and SC-026 would all be unrunnable. A null handler is
// therefore accounted as a SKIPPED BLOCK, which C-2 clause 7 already says is
// recorded and never gating.
//
// @par Real-Time Safety: allocation-free, lock-free, exception-free, I/O-free.
//      A bounded <= 64-iteration read loop over const accessors that are plain
//      array indexes with a bounds test (harmonic_cloud.h:950-993), plus one
//      808-byte memcpy. No transcendental anywhere: fundamentalHz is a member
//      read (harmonic_cloud.h:405), not a 440 * exp2((note - 69)/12).
void Processor::publishCloudFrame() noexcept {
    // SC-009(b)/SC-010(b). The scoped timer opens OUTSIDE the gate predicate and
    // its divisor counts EVERY process() call, not every publish - that is what
    // keeps SC-010(b)'s reasoning honest, because with the gate closed the
    // measured stage time is exactly the cost of TESTING the gate.
    // Instrumentation is OFF by default, so no shipping path reads the clock.
    const bool instrumented = cloudFrameInstrumented_;
    std::chrono::steady_clock::time_point stageStart{};
    if (instrumented) {
        stageStart = std::chrono::steady_clock::now();
        ++cloudFrameStageProcessCalls_;
    }

    // --- 1. the gate, and it is the ONLY short-circuit --------------------
    //
    // Written as a WRAPPING `if` rather than an early return purely so the
    // instrumentation epilogue below is written once: the semantics are
    // identical, and the gate is still the only thing that can skip the body.
    //
    // There is deliberately NO engine_ null test: process() returns before the
    // slice loop unless prepared_ && engine_ && reverb_ (see its FR-030
    // early-outs), and this function is called only from after that loop. A
    // restated guard here would sit between the gate and the attempt counter and
    // break the normative body order for a branch that cannot be taken.
    if (cloudFrameEnabled_.load(std::memory_order_relaxed)) {
        // --- 2. the ATTEMPT counter ---------------------------------------
        ++cloudFramePublishAttempts_;

        // --- 3. the focus voice, C-2 clause 4 -----------------------------
        // (a) among slots the allocator does not report Idle, the one with the
        //     GREATEST allocation serial. Ties are impossible - the serial is
        //     documented "strictly increasing across note events"
        //     (seraphis_engine.h:1020-1031).
        // (b) else RETAIN the previous focus while its level is still above
        //     kCloudFrameSilenceLevel, so a release still animates.
        // (c) else slot 0.
        //
        // The loop bound is kMaxVoices, not getPolyphony(): a slot the allocator
        // has already handed out must not drop off the rule when polyphony
        // shrinks underneath it. At kPolyphonyId = 1 no slot above 0 is ever
        // allocated, so every arm degenerates to focus 0 by construction.
        std::size_t focus = 0;
        std::uint64_t bestSerial = 0;
        bool haveNonIdle = false;
        for (std::size_t v = 0; v < Krate::DSP::SeraphisEngine::kMaxVoices; ++v) {
            if (engine_->getVoiceState(v) == Krate::DSP::VoiceState::Idle) {
                continue;
            }
            const std::uint64_t serial = engine_->getVoiceAllocationSerial(v);
            if (!haveNonIdle || serial > bestSerial) {
                bestSerial = serial;
                focus = v;
                haveNonIdle = true;
            }
        }
        if (!haveNonIdle) {
            const std::size_t previous = cloudFrameFocusVoice_;
            focus =
                (engine_->getVoiceLevel(previous) > kCloudFrameSilenceLevel) ? previous : 0u;
        }
        cloudFrameFocusVoice_ = focus;

        // --- 4. fill the MEMBER frame, field by field ---------------------
        const Krate::DSP::HarmonicCloud& cloud = engine_->getVoice(focus).cloud();
        const std::size_t activeVoices = engine_->getActiveVoiceCount();
        const std::size_t n =
            std::min(cloud.getActivePartialCount(), Krate::DSP::HarmonicCloud::kMaxPartials);

        pendingFrame_.sequence = ++cloudFrameSequence_;
        pendingFrame_.activeVoices = static_cast<std::uint16_t>(activeVoices);
        pendingFrame_.focusVoice = static_cast<std::uint8_t>(focus);
        pendingFrame_.partialCount = static_cast<std::uint8_t>(n);
        // THE UNDETUNED f0, and NEVER frequencyHz[0] - which is drift-inclusive
        // by C-2 clause 3 and would silently defeat Q6/SC-024's drift-exclusion
        // guarantee. getFundamentalHz() (harmonic_cloud.h:405) returns the shadow
        // written only by setFundamentalHz (:383), whose sole caller in the whole
        // tree is SeraphisVoice::noteOn (seraphis_voice.h:529).
        //
        // The 0.0f-with-no-voice branch is DELIBERATE (SC-024 arm B): the shadow
        // otherwise retains the last note forever and the view's C4 fallback
        // becomes unreachable.
        pendingFrame_.fundamentalHz = (activeVoices > 0) ? cloud.getFundamentalHz() : 0.0f;
        pendingFrame_.voiceLevel = engine_->getVoiceLevel(focus);
        pendingFrame_.morphTravelPosition =
            engine_->getVoice(focus).morph().getTravelPosition();

        for (std::size_t i = 0; i < n; ++i) {
            // DRIFT-INCLUSIVE (C-2 clause 3): getPartialFrequencyHz is the
            // UNDETUNED synthesized frequency (harmonic_cloud.h:955) and
            // getPartialDriftDetune is a MULTIPLIER (:991), so the view draws
            // what is actually sounding.
            pendingFrame_.frequencyHz[i] =
                cloud.getPartialFrequencyHz(i) * cloud.getPartialDriftDetune(i);
            pendingFrame_.amplitude[i] =
                cloud.getPartialCurrentAmplitude(i) * cloud.getPartialAntiAliasGain(i);
            pendingFrame_.position[i] = cloud.getPartialPosition(i);  // already [-1, +1]
        }
        // NEVER STALE: entries above the active count are zeroed on every
        // publish, so a cloud that shrank cannot leave a previous frame's
        // partials on screen.
        for (std::size_t i = n; i < Krate::DSP::HarmonicCloud::kMaxPartials; ++i) {
            pendingFrame_.frequencyHz[i] = 0.0f;
            pendingFrame_.amplitude[i] = 0.0f;
            pendingFrame_.position[i] = 0.0f;
        }

        const std::uint64_t maskBits = partialMaskBits_.load(std::memory_order_relaxed);
        const std::uint64_t panBits = partialPanOverrideBits_.load(std::memory_order_relaxed);
        pendingFrame_.maskBits = maskBits;
        // "pan AND/OR mask" - FR-030's per-entry override flag read back out.
        pendingFrame_.overriddenBits = panBits | maskBits;

        // --- 5. TRANSPORT ONLY FROM HERE DOWN -----------------------------
        if (dataExchangeHandler_ == nullptr) {
            ++cloudFrameSkippedBlocks_;  // no queue: same accounting as no block
        } else {
            const Vst::DataExchangeBlock block = dataExchangeHandler_->getCurrentOrNewBlock();
            if (block.blockID == Vst::InvalidDataExchangeBlockID || block.data == nullptr
                || block.size < sizeof(CloudFrame)) {
                // RECORDED, never gating (C-2 clause 7): skipped, never retried,
                // never blocked on. At 512/48 kHz the ~94 Hz publish rate
                // deliberately outruns the 30 Hz consume rate, so this is
                // expected steady-state behaviour.
                ++cloudFrameSkippedBlocks_;
            } else {
                std::memcpy(block.data, &pendingFrame_, sizeof(CloudFrame));
                dataExchangeHandler_->sendCurrentBlock();
            }
        }
    }

    if (instrumented) {
        cloudFrameStageNs_ += std::chrono::duration<double, std::nano>(
                                  std::chrono::steady_clock::now() - stageStart)
                                  .count();
    }
}

}  // namespace Seraphis
