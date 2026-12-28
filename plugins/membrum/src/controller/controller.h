#pragma once

// ==============================================================================
// Membrum Controller -- Phase 4 (per-pad parameters + proxy logic)
// ==============================================================================

#include "public.sdk/source/vst/vsteditcontroller.h"
#include "public.sdk/source/vst/utility/dataexchange.h"
#include "pluginterfaces/vst/ivstdataexchange.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "controller/controller_state_codec.h"
#include "controller/editor_views.h"
#include "dsp/pad_config.h"
#include "dsp/pad_glow_publisher.h"
#include "preset/preset_info.h"
#include "processor/meters_block.h"

#include "vstgui/plugin-bindings/vst3editor.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <utility>

namespace Krate::Plugins {
class PresetManager;
class UpdateChecker;
} // namespace Krate::Plugins

namespace Steinberg { class IBStream; }  // NOLINT(cppcoreguidelines-virtual-class-destructor): SDK interface

namespace Membrum {

class Controller : public Steinberg::Vst::EditControllerEx1,
                    public VSTGUI::VST3EditorDelegate,
                    public Steinberg::Vst::IDataExchangeReceiver
{
public:
    Controller();
    ~Controller() override;

    static Steinberg::FUnknown* createInstance(void*)
    {
        return static_cast<Steinberg::Vst::IEditController*>(new Controller());
    }

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API terminate() override;
    Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) override;
    Steinberg::IPlugView* PLUGIN_API createView(const char* name) override;

    // IMessage receiver pass-through (DataExchange IMessage fallback).
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;

    // ==========================================================================
    // Phase 6 (T028) -- IVST3EditorDelegate hooks.
    // VST3Editor auto-discovers the delegate via dynamic_cast on the controller
    // supplied to its constructor, so these methods are called by the editor.
    // ==========================================================================
    VSTGUI::CView* createCustomView(
        VSTGUI::UTF8StringPtr name,
        const VSTGUI::UIAttributes& attributes,
        const VSTGUI::IUIDescription* description,
        VSTGUI::VST3Editor* editor) override;

    void didOpen(VSTGUI::VST3Editor* editor) override;
    void willClose(VSTGUI::VST3Editor* editor) override;

    // T046: capture references to named/tagged views as the editor builds the
    // view tree so the 30 Hz timer can push MetersBlock values into them.
    VSTGUI::CView* verifyView(VSTGUI::CView* view,
                              const VSTGUI::UIAttributes& attributes,
                              const VSTGUI::IUIDescription* description,
                              VSTGUI::VST3Editor* editor) override;

    // IDependent: while an editor is open the controller depends on the
    // context-only proxies (MB-085). VST3Editor's ParameterChangeListener
    // re-enables the mouse on every control of a parameter that changes (and
    // on each control it binds while a template builds), so each change queues
    // kRefreshContextControls for the poll timer, which re-dims after the
    // listener has run. Forwards to EditControllerEx1::update.
    void PLUGIN_API update(Steinberg::FUnknown* changedUnknown,
                           Steinberg::int32 message) override;

    // Phase 4: Override setParamNormalized to implement proxy logic
    Steinberg::tresult PLUGIN_API setParamNormalized(Steinberg::Vst::ParamID tag,
                                                      Steinberg::Vst::ParamValue value) override;

    // MB-072 / MB-163: the selected-pad proxies are UI-only binding targets.
    // A gesture on a proxy tag (VST3Editor controls, the custom views) is sent
    // to the host on the selected pad's per-pad ID, latched at beginEdit so a
    // gesture never splits across pads; every other tag passes through.
    Steinberg::tresult beginEdit(Steinberg::Vst::ParamID tag) override;
    Steinberg::tresult performEdit(Steinberg::Vst::ParamID tag,
                                   Steinberg::Vst::ParamValue valueNormalized) override;
    Steinberg::tresult endEdit(Steinberg::Vst::ParamID tag) override;

    // Override to produce human-readable value-popup strings for the ArcKnobs
    // in the Acoustic view (Hz / dB / bipolar % / Wood-Metal labels, etc.).
    // Falls back to EditControllerEx1's default formatting for all other tags.
    Steinberg::tresult PLUGIN_API getParamStringByValue(
        Steinberg::Vst::ParamID tag,
        Steinberg::Vst::ParamValue valueNormalized,
        Steinberg::Vst::String128 string) override;

    // Phase 4: Track bus activation state (FR-043).
    // In VST3 separate-component mode, activateBus is only called on the
    // processor (IComponent). The production source is the processor's
    // MetersBlock::busActiveMask, applied in onDataExchangeBlocksReceived()
    // through applyBusActivationMask() (T2.31; busActive_ and the FR-066
    // tooltip only). This single-bus setter also resets pads routed to a
    // deactivated bus to Main; only tests call it (see the FR-043 decision
    // above its definition in controller.cpp).
    void notifyBusActivation(Steinberg::int32 busIndex, bool active);

    /// Query whether a specific output bus is currently active.
    [[nodiscard]] bool isBusActive(int busIndex) const noexcept
    {
        if (busIndex < 0 || std::cmp_greater_equal(busIndex, busActive_.size()))
            return false;
        return busActive_[static_cast<std::size_t>(busIndex)];
    }

    // T056: latched preset-load failure status (read by tests / UI). Cleared
    // after the status label countdown expires (see poll timer).
    [[nodiscard]] bool kitPresetLoadFailed() const noexcept { return kitPresetLoadFailed_; }
    [[nodiscard]] bool padPresetLoadFailed() const noexcept { return padPresetLoadFailed_; }

    /// Test only: rebuild the kit / pad preset manager over @p userDir and
    /// @p factoryDir (the state-paths probe never writes to the real preset
    /// folders). Never with an editor open: its views hold the old manager.
    Krate::Plugins::PresetManager* kitPresetManagerForTest(std::filesystem::path userDir,
                                                           std::filesystem::path factoryDir)
    {
        createKitPresetManager(std::move(userDir), std::move(factoryDir));
        return kitPresetManager_.get();
    }
    Krate::Plugins::PresetManager* padPresetManagerForTest(std::filesystem::path userDir,
                                                           std::filesystem::path factoryDir)
    {
        createPadPresetManager(std::move(userDir), std::move(factoryDir));
        return padPresetManager_.get();
    }

    // Phase 4: kit preset providers (FR-052). A kit preset save is the
    // processor's own (kKitPresetKind, state-path-audit T3): the controller
    // only stores the reply and writes no blob.
    /// Loads a kit preset blob through the shared single path: the processor
    /// applies it (kKitPresetKind, the setState path, the only apply), the
    /// controller mirrors it into its params with the plain setter (no
    /// performEdit, MB-152), the host hears restartComponent(kParamValuesChanged)
    /// and setDirty
    bool kitPresetLoadProvider(Steinberg::IBStream* stream);
    /// What the PresetManager's load provider calls: the load above, then, on
    /// success, the kit entry of the inline browser (MB-103). A kit load
    /// replaces every pad's sound, so it clears every pad's entry.
    bool kitPresetLoadProvider(Steinberg::IBStream* stream,
                               const Krate::Plugins::PresetInfo& info);

    /// MB-103 test-only: the names the inline browsers cycle from.
    [[nodiscard]] const std::string& lastKitPresetNameForTest() const noexcept
    {
        return lastKitPresetName_;
    }
    [[nodiscard]] const std::string& padPresetNameForTest(int pad) const noexcept
    {
        return padPresetNames_[static_cast<std::size_t>(pad)];
    }

    // Phase 6 (T046): IDataExchangeReceiver for MetersBlock.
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

    // --- Interface support (Phase 6) ---
    OBJ_METHODS(Controller, EditControllerEx1)
    DEFINE_INTERFACES
        DEF_INTERFACE(Steinberg::Vst::IDataExchangeReceiver)
    END_DEFINE_INTERFACES(EditControllerEx1)
    DELEGATE_REFCOUNT(EditControllerEx1)

    // Test-only accessors for cached meters.
    [[nodiscard]] const MetersBlock& cachedMetersForTest() const noexcept { return cachedMeters_; }
    /// T2.31: the meter values the last UI tick pushed into the views.
    [[nodiscard]] const MetersBlock& lastPushedMetersForTest() const noexcept { return lastPushedMeters_; }
    /// T2.31: the controller-side glow mirror PadGridView polls.
    [[nodiscard]] const PadGlowPublisher& padGlowMirrorForTest() const noexcept { return padGlowMirror_; }

    /// T2.31 (MB-065 / MB-102): the poll timer's meter step. Pushes the
    /// meters folded since the previous tick into the kit column of every
    /// window, then clears the folded peaks and glow buckets. UI thread.
    void consumeMetersForUiTick() noexcept;
    [[nodiscard]] int selectedPadIndexForTest() const noexcept { return selectedPadIndex_; }

    /// MB-085: true when the control bound to `tag` acts on the selected pad's
    /// sound in its current context. Context-only controls: FM / FB / Burst /
    /// Press (202-205) only on their own exciter; Air (302) and Tens (308)
    /// only on Membrane; Shell (304) only with 2nd on; 2Sz / 2Mat (306 / 307)
    /// only with 2nd on and Shell > 0; noise Cutf / Res / Dec / Color
    /// (291-294) only at noise mix > 0; Wire (326) only at noise mix > 0 on a
    /// body other than String. Every other tag is live. Reads only the
    /// selected-pad proxies; used by the editor's dimming and by tests. Not
    /// const because EditController::getParamNormalized() is not const.
    [[nodiscard]] bool isContextControlLiveForTest(Steinberg::Vst::ParamID tag) noexcept;

    /// MB-083 (fix plan T5.4, ruling 2B): true while the selected pad's
    /// PitchEnv Time is above 0. The envelope is absolute Hz, so the body's
    /// pitch then comes from Start / End and Size sets only the decay and the
    /// strike (drum_voice.h setPitchRatio: pitchHz / naturalFundamentalHz_).
    /// Reads the selected-pad proxy with the processor's decode
    /// (pad_config_apply.h: Time ms = norm * 500, active when > 0). The editor
    /// dims the Size knobs and relabels them from it. Not const because
    /// EditController::getParamNormalized() is not const.
    [[nodiscard]] bool isSizePitchOverriddenForTest() noexcept;

    /// Test-only: applies the view refreshes queued for the poll timer, as its
    /// next tick does (no timer runs in a headless test).
    void drainPendingViewRefreshForTest() noexcept { drainPendingViewRefresh(); }

    /// Test-only: one whole tick of the poll timer, which runs while a window is open.
    void uiTickForTest() { windows_.tickForTest(); }

    /// Test-only: reads and clears the deferred view-refresh word (filled when
    /// setParamNormalized runs off the UI thread, as in a test); true when the
    /// pitch-envelope display refresh was queued.
    [[nodiscard]] bool takePitchEnvDisplayRefreshForTest() noexcept
    {
        return (pendingViewRefresh_.exchange(0) & kRefreshPitchEnvDisplay) != 0;
    }

    /// The pad-parameter offset a selected-pad proxy ID stands for, or -1 when
    /// `tag` is not a proxy. The proxies are UI-only binding targets: a
    /// gesture on one is sent to the host on the selected pad's per-pad ID.
    [[nodiscard]] static int selectedPadProxyOffset(Steinberg::Vst::ParamID tag) noexcept;

    // Phase 4: pad preset providers (FR-060 through FR-063). A pad preset
    // save is the processor's own (kPadPresetKind with the selected pad,
    // state-path-audit T3): the controller only stores the reply.
    /// Loads a pad preset blob onto the selected pad through the shared single
    /// path: the processor applies it (kPadPresetKind,
    /// State::applyPadPresetSnapshot, the only apply), the controller mirrors
    /// it into its params with the plain setter (no performEdit, MB-152), the
    /// host hears restartComponent(kParamValuesChanged) and setDirty
    bool padPresetLoadProvider(Steinberg::IBStream* stream);
    /// What the PresetManager's load provider calls: the load above, then, on
    /// success, the loaded pad's entry of the inline browser (MB-103).
    bool padPresetLoadProvider(Steinberg::IBStream* stream,
                               const Krate::Plugins::PresetInfo& info);

private:
    void configureWindows();
    /// Adds the overlays of a window that has just opened, and shows the present state in it.
    void windowOpened(EditorWindows::Window& window);

    // Phase 4: selected pad proxy logic helpers
    void syncGlobalProxyFromPad(int padIndex);


    int selectedPadIndex_ = 0;
    // Number of rows in the selected-pad proxy table (controller.cpp,
    // kProxyMappings; a static_assert there keeps the two in step).
    static constexpr std::size_t kSelectedPadProxyCount = 70;
    // Pad latched at beginEdit per proxy-table row; -1 while no gesture is
    // open on that proxy.
    std::array<int, kSelectedPadProxyCount> proxyGesturePad_ = [] {
        std::array<int, kSelectedPadProxyCount> pads{};
        pads.fill(-1);
        return pads;
    }();
    // Fix plan T4.36 (MB-284): a load saved before the strike ceiling shows
    // the Body Trims the processor migrated at the host rate
    // ("BodyTrimMigrated"); the controller computes none itself. The message
    // can arrive before the load path mirrors the blob (a host's setState) or
    // after it (a state loaded before setupProcessing), so both sides are
    // kept and matched by State::bodyTrimMigrationKey.
    std::uint64_t bodyTrimAwaitKey_ = 0;      ///< key of the newest such load mirrored
    std::uint32_t bodyTrimAwaitMask_ = 0;     ///< its pads still showing 0 dB
    std::uint64_t bodyTrimReceivedKey_ = 0;   ///< key of the newest message
    std::uint32_t bodyTrimReceivedMask_ = 0;  ///< pads that message carries
    std::array<double, kNumPads> bodyTrimReceived_{};
    /// A load path mirrored a blob: `pads` (bit p = pad p) await their trims
    /// under `key` when it was saved before the ceiling, else stop waiting.
    void awaitBodyTrims(bool savedBeforeCeiling, std::uint64_t key, std::uint32_t pads) noexcept;
    /// Shows the received trims of the awaited pads; true when one changed.
    bool applyReceivedBodyTrims() noexcept;
    /// notify("BodyTrimMigrated"): stores the processor's trims and shows
    /// those of an awaited load. False on a malformed message.
    bool receiveBodyTrims(Steinberg::Vst::IMessage* message);

    bool suppressProxyForward_ = false;  // prevent re-entrancy during pad switch
    std::array<bool, kMaxOutputBuses> busActive_ = {true}; // bus 0 always active

    // Audit finding 12: the UI thread, recorded when the first view of a window
    // is made and forgotten when the last window has closed, and the bitmask of
    // ViewRefreshFlags queued from any other thread (setParamNormalized() /
    // setComponentState()), drained by the poll timer. See requestViewRefresh().
    std::atomic<std::thread::id>     uiThreadId_{};
    std::atomic<std::uint32_t>       pendingViewRefresh_{0};

    // MB-101: what the pad grid draws for each pad, decoded from the
    // controller's own per-pad parameters by refreshGridMeta(): exciterType,
    // bodyModel and tsPitchEnvTime (the category glyph), chokeGroup and
    // outputBus (the CG / BUS indicators). The grid's meta provider returns
    // &gridMeta_[pad]. Written on the UI thread only (createCustomView,
    // kRefreshPadGrid).
    std::array<PadConfig, kNumPads>  gridMeta_{};

    /// Decode gridMeta_ from the per-pad parameters with the processor's
    /// decodes; nothing crosses into the processor.
    void refreshGridMeta() noexcept;

    // Each of the update functions below shows the present state in one window,
    // and tolerates the views that the window does not have. UI thread.

    /// Reflect the current kMorphEnabledId value onto the Material Morph
    /// views: ON -> alpha 1.0, mouse enabled; OFF -> alpha 0.35, mouse
    /// disabled.
    void updateMorphControlsEnabled(EditorWindows::Window& window) noexcept;

    /// MB-085: walk the window's view tree and apply
    /// applyContextControlState() to every CControl.
    void updateContextControlsEnabled(EditorWindows::Window& window) noexcept;

    /// For a context-only control (see isContextControlLiveForTest): alpha 1.0
    /// and mouse on when live, alpha 0.35 and mouse off when not; invalid()
    /// only when either changed. Leaves every other control untouched.
    void applyContextControlState(VSTGUI::CControl* control) noexcept;

    /// Add (first window opens) or remove (last one closes) the controller as a
    /// dependent of the context-only proxy Parameter objects; see update().
    void setContextParamDependency(bool on) noexcept;
    bool contextParamDependency_ = false;

    /// Push the current tone-shaper filter-envelope norm values into both
    /// ADSRDisplays, converting to true DSP milliseconds (attack x500,
    /// decay/release x2000) so the displayed shape and time labels match
    /// what the processor actually applies.
    void updateFilterEnvDisplay(EditorWindows::Window& window) noexcept;

    /// Push the current tone-shaper pitch-envelope norm values
    /// (kToneShaperPitchEnv{Start,End,Time,Curve}Id) into the
    /// PitchEnvelopeDisplay. The display holds its four normalised values
    /// independently of CControl's single-tag value_, so nothing syncs them
    /// automatically when the host (preset load), a pad switch, or
    /// UIViewSwitchContainer rebuilds the template.
    void updatePitchEnvelopeDisplay(EditorWindows::Window& window) noexcept;

    /// MB-098: place the Material Morph XY pad's cursor at the current
    /// kMorphStartId / kMorphEndId values (the selected pad's, through the
    /// proxies), so it follows pad selection, automation and preset loads and
    /// the pad's relative edits (wheel, Escape) start from the shown pad.
    /// Leaves the cursor alone while the user drags it.
    void updateMorphPadPosition(EditorWindows::Window& window) noexcept;

    /// MB-083 (kRefreshSizePitch): while isSizePitchOverriddenForTest() holds,
    /// the Size knob is drawn at alpha 0.6 (never mouse-disabled: Size still
    /// sets the decay and the strike) and its label reads "Size (decay)" with a
    /// tooltip; otherwise alpha 1.0, "Size" and no tooltip.
    void updateSizePitchIndicator(EditorWindows::Window& window) noexcept;

    /// MB-103: push the kit entry and the selected pad's entry into the two
    /// inline browsers.
    void updatePresetBrowserNames(EditorWindows::Window& window) noexcept;

    /// MB-103: forget every browser-loaded preset (kit and all pads).
    void clearPresetBrowserEntries() noexcept;

    /// Audit finding 12: view mutations triggered by the SDK-`[UI-thread]`
    /// callbacks setParamNormalized() / setComponentState() are applied
    /// immediately when we are on the UI thread (the compliant-host case) and
    /// otherwise deferred to the UI-thread poll timer. This is defense-in-depth
    /// against non-compliant hosts that drive those callbacks from a worker
    /// thread; the cached views must only ever be mutated on the UI thread.
    // Unscoped on purpose: the flags are OR-ed together into one std::uint32_t mask.
    enum ViewRefreshFlags : std::uint32_t  // NOLINT(cppcoreguidelines-use-enum-class,performance-enum-size)
    {
        kRefreshMorphControls    = 1u << 0,
        kRefreshContextControls  = 1u << 1,
        kRefreshPadGrid          = 1u << 2,
        kRefreshFilterEnvDisplay = 1u << 3,
        kRefreshPitchEnvDisplay  = 1u << 4,
        kRefreshMorphPad         = 1u << 5,
        kRefreshPresetBrowserNames = 1u << 6,
        kRefreshSizePitch        = 1u << 7,
        kRefreshOutputBusTooltip = 1u << 8,
    };

    /// On the recorded UI thread: apply now, in every window. On any other
    /// thread, or while none is recorded: only queue, whether a window is open,
    /// being built or closed. The poll timer or the next window applies it.
    void requestViewRefresh(std::uint32_t flags) noexcept;

    /// Invoke the helper for each set bit, for every window. Always runs on the
    /// UI thread.
    void applyViewRefresh(std::uint32_t flags) noexcept;

    /// Take the queued refresh word and apply it; first in the poll timer's tick.
    void drainPendingViewRefresh() noexcept;

    /// MB-101 / MB-157 (kRefreshPadGrid, after refreshGridMeta()): push the
    /// selected pad and the 32 enable flags into the grid and invalidate it.
    /// Spec 141 FR-011 / Phase 8F.
    void updatePadGrid(EditorWindows::Window& window) noexcept;

    /// Phase 8 (T074 / US7 / FR-066, kRefreshOutputBusTooltip): push a warning
    /// tooltip onto the Output Bus selector when the selected aux bus index
    /// >= 1 and the corresponding bus is not host-activated. Clears the tooltip
    /// otherwise.
    void updateOutputBusTooltip(EditorWindows::Window& window) noexcept;

    // T056: the status line of every window, "" most of the time. A failed
    // preset load writes it for ~3 s; when presetStatusClearTicks_ reaches 0,
    // the text is cleared and the failure flags are reset.
    const char*                      presetStatusText_ = "";
    int                              presetStatusClearTicks_ = 0;
    /// Once per tick of the poll timer, however many windows are open.
    void stepPresetStatus() noexcept;

    // Phase 6 (T046): last MetersBlock received via DataExchange. Updated on
    // the UI thread by onDataExchangeBlocksReceived(); read by tests. The
    // 30 Hz poll timer pushes pendingMeters_ (the fold) instead.
    MetersBlock                      cachedMeters_{};

    // T2.31: every block received since the last UI tick, folded (max of the
    // peaks and glow buckets, last voice count / CPU / bus mask). Consumed and
    // its peaks cleared by consumeMetersForUiTick(). UI thread only.
    MetersBlock                      pendingMeters_{};

    // T2.31: what the last UI tick pushed (read by tests).
    MetersBlock                      lastPushedMeters_{};

    // T2.31: the bus mask last applied to busActive_ (bus 0 only at start,
    // matching busActive_'s initial value).
    std::uint16_t                    appliedBusActiveMask_ = 1;

    /// T2.31 (MB-100): set busActive_ from a MetersBlock bus mask (bus 0
    /// always active) and refresh the Output Bus tooltip. Runs no FR-043
    /// reset-to-Main loop (see the decision in controller.cpp).
    void applyBusActivationMask(std::uint16_t mask) noexcept;

    // Controller-side mirror of the processor's PadGlowPublisher. The real
    // publisher lives on the audio thread inside the Processor; the UI cannot
    // reach it across the separate-component boundary. Each MetersBlock we
    // receive carries a snapshot of the publisher's buckets, which we re-apply
    // here so PadGridView's existing publisher-based glow path keeps working.
    PadGlowPublisher                 padGlowMirror_{};

    // SDK helper that routes host DataExchange deliveries (and the IMessage
    // fallback for hosts without the DataExchange API) into this controller's
    // IDataExchangeReceiver entry points. Without this member the receiver
    // interface is advertised but never actually invoked.
    Steinberg::Vst::DataExchangeReceiverHandler dataExchangeReceiver_{this};

    /// T046: push the `pendingMeters_` values and the status line into the kit
    /// column of one window.
    void updateMeterViews(EditorWindows::Window& window) noexcept;

    // ==========================================================================
    // Phase 6 (T052..T056): two PresetManager instances (kit + per-pad scope).
    // Created in initialize(). Two corresponding PresetBrowserView +
    // SavePresetDialogView instances are added to each editor's frame in
    // windowOpened() and never cached (ui/preset_overlays.h).
    // ==========================================================================
    std::unique_ptr<Krate::Plugins::PresetManager> kitPresetManager_;
    std::unique_ptr<Krate::Plugins::PresetManager> padPresetManager_;

    /// Build the kit / pad preset manager and its save / load wiring (empty
    /// paths: the platform preset folders).
    void createKitPresetManager(std::filesystem::path userDirOverride, std::filesystem::path factoryDirOverride);
    void createPadPresetManager(std::filesystem::path userDirOverride, std::filesystem::path factoryDirOverride);

    // Update checker: created in initialize().
    std::unique_ptr<Krate::Plugins::UpdateChecker> updateChecker_;

    // MB-103: the preset each browser last loaded, by name (the label) and path
    // (what Prev / Next cycle from). Pad entries are per pad: the pad browser
    // shows the selected pad's. A kit load, a project load and a pad switch
    // keep them true to what the pad actually holds.
    std::string lastKitPresetName_;
    std::filesystem::path lastKitPresetPath_;
    std::array<std::string, kNumPads> padPresetNames_{};
    std::array<std::filesystem::path, kNumPads> padPresetPaths_{};

    // T056: latched flag indicating the most recent PresetManager load failed
    // (e.g. malformed/truncated blob). Tests can poll this; UI surfaces it via
    // the browser view's error indicator.
    bool padPresetLoadFailed_ = false;
    bool kitPresetLoadFailed_ = false;

    EditorWindows windows_;
};

} // namespace Membrum
