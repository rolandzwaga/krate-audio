#pragma once

// ==============================================================================
// Membrum Controller -- Phase 4 (per-pad parameters + proxy logic)
// ==============================================================================

#include "public.sdk/source/vst/vsteditcontroller.h"
#include "public.sdk/source/vst/utility/dataexchange.h"
#include "pluginterfaces/vst/ivstdataexchange.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "controller/controller_state_codec.h"
#include "dsp/pad_config.h"
#include "dsp/pad_glow_publisher.h"
#include "preset/preset_info.h"
#include "processor/meters_block.h"

#include "vstgui/plugin-bindings/vst3editor.h"
#include "vstgui/lib/cvstguitimer.h"
#include "vstgui/lib/iviewlistener.h"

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
class PresetBrowserView;
class SavePresetDialogView;
class UpdateChecker;
class UpdateBannerView;
} // namespace Krate::Plugins

namespace Steinberg { class IBStream; }  // NOLINT(cppcoreguidelines-virtual-class-destructor): SDK interface

namespace Membrum::UI { class PadGridView; class KitMetersView; class InlinePresetBrowserView; }
namespace Krate::Plugins { class PitchEnvelopeDisplay; class XYMorphPad; class ADSRDisplay; class ADSRExpandedOverlayView; }

namespace VSTGUI { class CTextLabel; class CControl; }  // NOLINT(cppcoreguidelines-virtual-class-destructor): VSTGUI classes

namespace Membrum {

class Controller : public Steinberg::Vst::EditControllerEx1,
                    public VSTGUI::VST3EditorDelegate,
                    public Steinberg::Vst::IDataExchangeReceiver,
                    public VSTGUI::ViewListenerAdapter
{
public:
    Controller();
    ~Controller() override;

    static Steinberg::FUnknown* createInstance(void*)
    {
        return static_cast<Steinberg::Vst::IEditController*>(new Controller());
    }

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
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

    // ViewListenerAdapter override: VSTGUI calls this just before destroying a
    // view we registered as a listener on. We use it to clear any cached raw
    // pointer matching the dying view -- otherwise quickly switching the
    // SelectedPad{Simple,Advanced} templates leaves dangling pointers in
    // {xyMorphPad_, morph*View_, filterEnv*Display_, pitchEnvelopeDisplay_,
    // outputBusSelView_, ...}, and the next setParamNormalized() crashes.
    void viewWillDelete(VSTGUI::CView* view) override;

    // IDependent: while the editor is open the controller depends on the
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
    /// meters folded since the previous tick into the kit-column views, then
    /// clears the folded peaks and glow buckets. UI thread.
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

    // Phase 6 (T028): editor lifecycle tracking. Raw pointers are owned by the
    // host / VSTGUI; we only cache them for use inside the 30 Hz poll timer.
    // Zeroed in willClose() so we never dereference a dead view (SC-014).
    VSTGUI::VST3Editor*              activeEditor_   = nullptr;
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> pollTimer_;

    // Audit finding 12: UI-thread id captured in didOpen() (a guaranteed
    // UI-thread callback) and the bitmask of ViewRefreshFlags queued from an
    // off-UI-thread setParamNormalized()/setComponentState(), drained by the
    // poll timer. See requestViewRefresh().
    std::thread::id                  uiThreadId_{};
    std::atomic<std::uint32_t>       pendingViewRefresh_{0};

    // Phase 6 (T042): raw pointer to the active PadGridView. Lifetime is
    // owned by VSTGUI's view tree; zeroed in willClose().
    Membrum::UI::PadGridView*        padGridView_    = nullptr;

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

    // Phase 6 (T046): cached view pointers (lifetime owned by VSTGUI view
    // tree; zeroed in willClose()). The KitMetersView is constructed from
    // createCustomView; the CPU label is a CTextLabel discovered via
    // verifyView() by matching its initial title prefix "CPU".
    Membrum::UI::KitMetersView*      kitMetersView_  = nullptr;

    // Phase 9 (T080 / US8): raw pointer to the active PitchEnvelopeDisplay.
    // The view is now a shared, registered VSTGUI class instantiated by the
    // uidesc factory; we cache a pointer via verifyView() and wire the edit
    // callbacks there. Lifetime is owned by VSTGUI's view tree; zeroed in
    // willClose().
    Krate::Plugins::PitchEnvelopeDisplay* pitchEnvelopeDisplay_ = nullptr;

    VSTGUI::CTextLabel*              cpuLabel_       = nullptr;

    // T060/T062 (Phase 6 / US5): active-voices readout label. Discovered in
    // verifyView() by the title prefix "ActiveVoices". Updated on the 30 Hz
    // timer from the last received activeVoices. Tolerant of a missing label.
    VSTGUI::CTextLabel*              activeVoicesLabel_ = nullptr;

    // T056: small status label surfacing preset load failures. Discovered in
    // verifyView() by its title prefix "PresetStatus". The 30 Hz poll timer
    // inspects kitPresetLoadFailed_ / padPresetLoadFailed_, sets the label
    // text on failure, and clears it after ~3 seconds. Tolerant of a missing
    // label view (templates without a PresetStatus label simply see no-ops).
    VSTGUI::CTextLabel*              presetStatusLabel_ = nullptr;

    // Phase 8 (T074 / US7 / FR-066): cached pointer to the Output Bus
    // selector COptionMenu (discovered via verifyView by matching
    // control-tag == kOutputBusId). Used to set a warning tooltip when the
    // selected aux bus is not activated by the host. Lifetime owned by
    // VSTGUI; zeroed in willClose().
    VSTGUI::CControl*                outputBusSelView_ = nullptr;

    // Material Morph section views (Advanced template). Cached in verifyView()
    // so that toggling the MorphEnabled (power) button can cascade a
    // disabled/dimmed visual state across every control inside the fieldset.
    // All four pointers are owned by VSTGUI's view tree; willClose() zeros them.
    Krate::Plugins::XYMorphPad*      xyMorphPad_           = nullptr;
    VSTGUI::CControl*                morphDurationView_    = nullptr;
    VSTGUI::CControl*                morphCurveView_       = nullptr;
    VSTGUI::CTextLabel*              morphDurLabel_        = nullptr;

    // MB-083 (fix plan T5.4): the Size knob (control-tag kSizeId) and its
    // label (exact title "Size", never the "Body Size" macro label) of the
    // Simple and Extended templates, cached in verifyView(). Only one template
    // exists at a time (UIViewSwitchContainer), so the newest built wins, as
    // for outputBusSelView_. Owned by VSTGUI; zeroed in viewWillDelete() and
    // willClose().
    VSTGUI::CControl*                sizeKnobView_         = nullptr;
    VSTGUI::CTextLabel*              sizeLabelView_        = nullptr;

    // Tone Shaper Filter ADSR display (Advanced template). Cached in
    // verifyView() so setParamNormalized() / syncGlobalProxyFromPad can push
    // the current attack/decay/sustain/release values into the display.
    // Membrum's filter envelope times are decoded cubically with asymmetric
    // maxima (attack n^3 x 500 ms, decay/release n^3 x 2000 ms, see
    // dsp/pad_config_apply.h). The shared
    // ADSRDisplay accepts per-segment max-time overrides via setAttackMaxMs /
    // setDecayMaxMs / setReleaseMaxMs, which align its cubic drag->normalised
    // encoding with those DSP ranges so drag edits round-trip correctly.
    Krate::Plugins::ADSRDisplay*     filterEnvDisplay_     = nullptr;

    // Expanded overlay for the Tone Shaper filter envelope. Opened via the
    // FilterEnvExpandButton in the inline section; the overlay hosts its own
    // large ADSRDisplay wired to the same param IDs and max-time ranges as
    // the inline display. Owned by the frame; nulled in willClose.
    Krate::Plugins::ADSRExpandedOverlayView* filterEnvOverlay_         = nullptr;
    Krate::Plugins::ADSRDisplay*             filterEnvOverlayDisplay_  = nullptr;

    /// Reflect the current kMorphEnabledId value onto the cached Material
    /// Morph views: ON -> alpha 1.0, mouse enabled; OFF -> alpha 0.35, mouse
    /// disabled. Tolerant of missing views (safe before didOpen / after
    /// willClose). Called from didOpen, syncGlobalProxyFromPad, and
    /// setParamNormalized on kMorphEnabledId writes.
    void updateMorphControlsEnabled() noexcept;

    /// MB-085: walk the open editor's view tree and apply
    /// applyContextControlState() to every CControl. Caches no view pointer,
    /// so a template swap cannot leave a dangling one. No-op without an open
    /// editor. Called from didOpen and through kRefreshContextControls.
    void updateContextControlsEnabled() noexcept;

    /// For a context-only control (see isContextControlLiveForTest): alpha 1.0
    /// and mouse on when live, alpha 0.35 and mouse off when not; invalid()
    /// only when either changed. Leaves every other control untouched.
    void applyContextControlState(VSTGUI::CControl* control) noexcept;

    /// Add (didOpen) or remove (willClose) the controller as a dependent of
    /// the context-only proxy Parameter objects; see update().
    void setContextParamDependency(bool on) noexcept;
    bool contextParamDependency_ = false;

    /// Push the current tone-shaper filter-envelope norm values into the
    /// cached ADSRDisplay, converting to true DSP milliseconds (attack x500,
    /// decay/release x2000) so the displayed shape and time labels match
    /// what the processor actually applies. Tolerant of a null display.
    void updateFilterEnvDisplay() noexcept;

    /// Push the current tone-shaper pitch-envelope norm values
    /// (kToneShaperPitchEnv{Start,End,Time,Curve}Id) into the cached
    /// PitchEnvelopeDisplay. The display holds its four normalised values
    /// independently of CControl's single-tag value_, so nothing syncs them
    /// automatically when the host (preset load), a pad switch, or
    /// UIViewSwitchContainer rebuilds the template. Tolerant of a null display.
    void updatePitchEnvelopeDisplay() noexcept;

    /// MB-098: place the Material Morph XY pad's cursor at the current
    /// kMorphStartId / kMorphEndId values (the selected pad's, through the
    /// proxies), so it follows pad selection, automation and preset loads and
    /// the pad's relative edits (wheel, Escape) start from the shown pad.
    /// Leaves the cursor alone while the user drags it. Tolerant of a null pad.
    void updateMorphPadPosition() noexcept;

    /// MB-083 (kRefreshSizePitch): while isSizePitchOverriddenForTest() holds,
    /// the cached Size knob is drawn at alpha 0.6 (never mouse-disabled: Size
    /// still sets the decay and the strike) and its label reads "Size (decay)"
    /// with a tooltip; otherwise alpha 1.0, "Size" and no tooltip. Tolerant of
    /// null views.
    void updateSizePitchIndicator() noexcept;

    /// MB-103: push the kit entry and the selected pad's entry into the two
    /// inline browsers. Tolerant of null views. UI thread.
    void updatePresetBrowserNames() noexcept;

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
    };

    /// Apply now (UI thread, or no editor open) or queue for the poll timer
    /// (another thread while an editor is open).
    void requestViewRefresh(std::uint32_t flags) noexcept;

    /// Invoke the helper for each set bit. Always runs on the UI thread.
    void applyViewRefresh(std::uint32_t flags) noexcept;

    /// Take the queued refresh word and apply it; the poll timer's tick.
    void drainPendingViewRefresh() noexcept;

    /// MB-101 / MB-157 (kRefreshPadGrid): refreshGridMeta(), then push the
    /// selected pad and the 32 enable flags into the grid and invalidate it.
    /// Spec 141 FR-011 / Phase 8F. Tolerant of a null grid view.
    void updatePadGrid() noexcept;

    /// Phase 8 (T074 / US7 / FR-066): push a warning tooltip onto the cached
    /// Output Bus selector view when the selected aux bus index >= 1 and the
    /// corresponding bus is not host-activated. Clears the tooltip otherwise.
    void updateOutputBusTooltip() noexcept;
    // Frames-until-clear counter for the status label. Decremented by the
    // poll timer; when it reaches 0 the label text is cleared and the
    // failure flags reset.
    int                              presetStatusClearTicks_ = 0;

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

    /// T046: push `cachedMeters_` values into the kit-column meter / CPU label
    /// views. Tolerant of missing views (safe when editor is not open).
    void updateMeterViews(const MetersBlock& meters) noexcept;

    // ==========================================================================
    // Phase 6 (T052..T056): two PresetManager instances (kit + per-pad scope).
    // Created in initialize(); destroyed in terminate(). Two corresponding
    // PresetBrowserView + SavePresetDialogView instances are added to the
    // frame in didOpen() and zeroed in willClose() (VSTGUI owns the views).
    // ==========================================================================
    std::unique_ptr<Krate::Plugins::PresetManager> kitPresetManager_;
    std::unique_ptr<Krate::Plugins::PresetManager> padPresetManager_;

    /// Build the kit / pad preset manager and its save / load wiring (empty
    /// paths: the platform preset folders).
    void createKitPresetManager(std::filesystem::path userDirOverride, std::filesystem::path factoryDirOverride);
    void createPadPresetManager(std::filesystem::path userDirOverride, std::filesystem::path factoryDirOverride);
    Krate::Plugins::PresetBrowserView*    kitPresetBrowserView_ = nullptr;
    Krate::Plugins::PresetBrowserView*    padPresetBrowserView_ = nullptr;
    Krate::Plugins::SavePresetDialogView* kitSaveDialogView_    = nullptr;
    Krate::Plugins::SavePresetDialogView* padSaveDialogView_    = nullptr;

    // Update checker: created in initialize(); the banner view is owned by the
    // frame, created by createCustomView("UpdateBanner") and zeroed in willClose().
    std::unique_ptr<Krate::Plugins::UpdateChecker> updateChecker_;
    Krate::Plugins::UpdateBannerView* updateBannerView_ = nullptr;

    // Inline kit-column browser widgets (name + prev/next/Browse). Constructed
    // by createCustomView() for the "KitBrowserView" and "PadBrowserView"
    // uidesc slots. Lifetime owned by VSTGUI's view tree; zeroed in
    // willClose(). The Browse button opens the corresponding modal overlay;
    // the load providers push the loaded preset name back into these widgets
    // so prev/next cycling and the modal load both keep the name display in
    // sync.
    Membrum::UI::InlinePresetBrowserView* kitInlineBrowser_ = nullptr;
    Membrum::UI::InlinePresetBrowserView* padInlineBrowser_ = nullptr;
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
};

} // namespace Membrum
