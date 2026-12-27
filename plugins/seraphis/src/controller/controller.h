#pragma once

// ==============================================================================
// Seraphis - Edit Controller (UI thread)
// ==============================================================================
// Constitution Principle I: VST3 Architecture Separation.
// This header includes NO processor TYPE - the single file it takes from
// src/processor/ is cloud_frame.h, the shared wire-format POD (see below).
//
// NO INoteExpressionController (FR-019 - a knowing Phase 9 decision; see
// plugins/seraphis/CLAUDE.md).
//
// Phase 11 (specs/seraphis-phase11-ui) opens the custom-view surface: this
// controller is now an IDataExchangeReceiver and caches the processor's
// CloudFrame for the cloud view (FR-016, SC-006 arm (h)). The Phase 8/9 banner
// that used to read "NO createCustomView / verifyView overrides - there are no
// custom views until Phase 11" is retired with this change; Phase 11 IS that
// phase, and a header that contradicts its own contents misleads the next
// reader (FR-052).
//
// cloud_frame.h lives under src/processor/ but is included here on purpose:
// it is a payload header with NO processor dependency (<cstdint> only), the
// same sanctioned shared-POD exception as Membrum's meters_block.h. The
// Constitution's rule forbids crossing the boundary with the processor's or
// controller's OWN headers, not with a shared wire-format POD.
// ==============================================================================

#include "preset/preset_manager.h"
#include "update/update_checker.h"
#include "processor/cloud_frame.h"
#include "ui/edit_message.h"
#include "ui/per_editor_views.h"  // plugins/shared/src
#if KRATE_PRESENTATION_API
#include "presentation/vst3/presentation_transport.h"  // plugins/shared/src (Krate Demo Phase 3)
#endif

#include <krate/dsp/processors/spectral_state.h>

#include "pluginterfaces/vst/ivstdataexchange.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "public.sdk/source/vst/utility/dataexchange.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "vstgui/plugin-bindings/vst3editor.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <utility>

namespace Krate::Plugins {
class PresetBrowserView;
class UpdateBannerView;
}  // namespace Krate::Plugins
#if KRATE_PRESENTATION_API
namespace Krate::Plugins::Presentation {
class PresentationService;      // plugins/shared/src/presentation/helper/presentation_service.h; held by pointer only
struct PresentationTestAccess;  // defined only in plugins/seraphis/tests
}  // namespace Krate::Plugins::Presentation
#endif

namespace VSTGUI {
class CControl;  // NOLINT(cppcoreguidelines-virtual-class-destructor): VSTGUI's class, protected virtual dtor by design
}  // namespace VSTGUI

namespace Seraphis::UI {
// Forward-declared on purpose: controller.h names these three only as raw cache
// pointers, so none of the VSTGUI view headers has to be pulled in here.
class CloudView;
class DrawerContainer;
class MacroRingKnob;
}  // namespace Seraphis::UI

namespace Seraphis {

#if KRATE_PRESENTATION_API
namespace Presentation = Krate::Plugins::Presentation;
#endif

// ==============================================================================
// Phase 11 T018 - the gesture throttle (FR-048, SC-027, plan 7.4)
// ==============================================================================
// C-8's 30 Hz redraw rate, reused verbatim as the message rate so a drag can
// never send faster than the view can show. NOT A LEVER: T023's SC-031 measures
// the processor-side cost of an edit stream at exactly this rate.
inline constexpr std::chrono::milliseconds kEditThrottleInterval{33};

/// One in-flight drag/slider gesture. UI thread only; the controller owns
/// exactly one, because only one pointer gesture can be in flight at a time.
struct EditThrottle {
    std::chrono::steady_clock::time_point lastSend{};
    UI::EditMessage pending{};
    bool hasPending = false;
    bool active = false;

    /// TRUE once this gesture has staged at least one value.
    ///
    /// The plan's flush condition is written `hasPending || active`. Taken
    /// literally that flushes a DEFAULT-CONSTRUCTED EditMessage for a gesture
    /// that begins and ends without staging anything - and a default
    /// EditMessage is `kind = 0, a = 0`, i.e. the C-5 editor-CLOSE message,
    /// which would shut the cloud-frame producer down on an empty click. This
    /// flag narrows `active` to "active AND has something to flush" and changes
    /// nothing else: with one or more values staged, the flush is still
    /// unconditional, which is the half FR-048 exists for.
    bool sawValue = false;
};

class Controller : public Steinberg::Vst::EditControllerEx1,
                   public VSTGUI::VST3EditorDelegate,
                   public Steinberg::Vst::IDataExchangeReceiver
#if KRATE_PRESENTATION_API
                 , public Krate::Plugins::Presentation::IPresentationTransport
#endif
{
public:
#if KRATE_PRESENTATION_API
    // ---- Krate Demo Phase 13 (specs/krate-demo-phase13 plan 3.1): Windows presentation builds only ----
    Controller();
    ~Controller() override;  // both out of line: PresentationService is incomplete here
    /// IPresentationTransport, forwarded to the service. Any non-audio thread.
    Steinberg::tresult PLUGIN_API invokePresentationOperation(const Steinberg::char8* operationName,
                                                              const Steinberg::char8* request,
                                                              Steinberg::int32 requestBytes,
                                                              Steinberg::IBStream* response) override;
    /// UI thread.
    Steinberg::tresult PLUGIN_API setPresentationEventReceiver(Steinberg::FUnknown* receiver) override;

private:
    friend struct Presentation::PresentationTestAccess;
    std::unique_ptr<Presentation::PresentationService> presentation_;  // never null

public:
#else
    Controller() = default;
    ~Controller() override = default;
#endif

    static Steinberg::FUnknown* createInstance(void* /*context*/) {
        return static_cast<Steinberg::Vst::IEditController*>(new Controller());
    }

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API terminate() override;
    Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) override;

    /// Phase 11 T018, FR-046 re-seed source 1. The ONLY reason this is
    /// overridden: IDs 409-412 re-seed slotMirror_ from makeFactoryState(), the
    /// same factory function the processor's own derivation path uses
    /// (processor.cpp:3631), so the display and the audio cannot disagree about
    /// what "Glass" means. Every other ID goes straight to the base.
    ///
    /// It is the right hook rather than the sub-controller's valueChanged
    /// because it catches HOST automation and setComponentState()'s replay as
    /// well as a UI move, and the slot dropdowns are ordinary tagged controls
    /// whose valueChanged the sub-controller deliberately does not claim.
    Steinberg::tresult PLUGIN_API setParamNormalized(
        Steinberg::Vst::ParamID tag, Steinberg::Vst::ParamValue value) override;

    /// Drops VSTGUI's echo, so that a user's edit reaches the host once. VST3Editor's performEdit calls
    /// setParamNormalized first (vst3editor.cpp:226-233). The synchronous update then calls valueChanged() on the
    /// control that is still editing (:349), which performs the same edit again. UI thread.
    Steinberg::tresult performEdit(Steinberg::Vst::ParamID tag, Steinberg::Vst::ParamValue valueNormalized) override;

    Steinberg::tresult PLUGIN_API getParamStringByValue(
        Steinberg::Vst::ParamID id,
        Steinberg::Vst::ParamValue valueNormalized,
        Steinberg::Vst::String128 string) override;
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString name) override;

    // ==========================================================================
    // Phase 11 - VST3EditorDelegate (T017; C-7a, C-7b, C-7c)
    // ==========================================================================
    // VST3EditorDelegate is ALREADY a base (see the class head above) - these
    // are overrides of it, not a second inheritance.
    //
    // createCustomView owns the TWO custom-view-name classes (CloudView,
    // DrawerContainer). MacroRingKnob is deliberately NOT here: it is a
    // ViewCreatorAdapter (C-7a, ui/macro_ring_knob.h:117-140) so that it accepts
    // control-tag and every other CControl attribute from the uidesc, which a
    // createCustomView view never gets.
    VSTGUI::CView* createCustomView(VSTGUI::UTF8StringPtr name,
                                    const VSTGUI::UIAttributes& attributes,
                                    const VSTGUI::IUIDescription* description,
                                    VSTGUI::VST3Editor* editor) override;

    /// Answers exactly ONE name, "SeraphisEdit" (the uidesc puts it on the
    /// TEMPLATE ROOT, D-4, so the whole document is inside its sub-tree).
    /// The returned object is owned by the view that carries the attribute -
    /// UIDescription stores it as kCViewControllerAttribute and CView's
    /// destructor deletes it (uidescription.cpp:741-755).
    VSTGUI::IController* createSubController(VSTGUI::UTF8StringPtr name,
                                             const VSTGUI::IUIDescription* description,
                                             VSTGUI::VST3Editor* editor) override;

    void didOpen(VSTGUI::VST3Editor* editor) override;
    void willClose(VSTGUI::VST3Editor* editor) override;

    // ==========================================================================
    // Phase 11 - session state the sub-controller drives (C-7b)
    // ==========================================================================
    // Session state, every one of them: no ParamID is involved, nothing here is
    // serialized, and nothing here reaches the audio thread except through
    // sendEditMessage(). UI thread only.
    //
    // `editor` is the window whose control was used: a host may show two windows
    // of one instance, and each acts on its own views.

    /// The Presets button: opens the window's browser, or closes it when it is
    /// open. A browser that closed itself opens again on the next press.
    void togglePresetBrowser(VSTGUI::VST3Editor* editor);
    /// Opens the browser of `frame` on "All" with nothing selected. The first
    /// call for a frame creates it; from then on it stays there, hidden while
    /// closed. False when there is no preset manager.
    bool openPresetBrowserIn(VSTGUI::CFrame& frame);
    void toggleDrawer(VSTGUI::VST3Editor* editor);
    void setDrawerTab(VSTGUI::VST3Editor* editor, int index);
    void setCloudViewEditMode(VSTGUI::VST3Editor* editor, bool edit) noexcept;

    /// Selects a morph slot in every open window and tells the processor
    /// (EditMessage kind 6).
    void setSelectedSlot(int slot);

    [[nodiscard]] int selectedSlot() const noexcept { return selectedSlot_; }

    /// The Blend A->B gesture's B endpoint. The selected slot is BOTH the
    /// pristine-A source and the destination (spec C-4's blend row), so B is the
    /// next slot cyclically - the phase's convention, chosen here once so the
    /// kind 7 snapshot and the kind 4 steps of one gesture can never disagree.
    [[nodiscard]] int blendSourceSlot() const noexcept {
        return (selectedSlot_ + 1) % 4;
    }

    /// Called from SeraphisEditSubController::verifyView for each of the five
    /// rings as the tree is built (they arrive through the ViewCreatorAdapter,
    /// so createCustomView never sees them).
    void registerMacroRing(VSTGUI::VST3Editor* editor, UI::MacroRingKnob* ring) noexcept;
    /// Also from verifyView: the two session controls that show state the
    /// controller changes, the drawer handle and the slot bar.
    void registerDrawerHandle(VSTGUI::VST3Editor* editor, VSTGUI::CControl* handle);
    void registerSlotBar(VSTGUI::VST3Editor* editor, VSTGUI::CControl* slotBar);

    /// The views of the window that opened last; nullptr when none is open.
    [[nodiscard]] UI::CloudView* cloudView() const noexcept {
        return views_.newest() == nullptr ? nullptr : views_.newest()->cloudView;
    }
    [[nodiscard]] UI::DrawerContainer* drawer() const noexcept {
        return views_.newest() == nullptr ? nullptr : views_.newest()->drawer;
    }

    // --- T017 test seams ------------------------------------------------------
    /// Over all open windows.
    [[nodiscard]] int subControllerInstanceCountForTest() const noexcept {
        int count = 0;
        views_.forEach([&count](const EditorViews& views) { count += views.subControllerInstances; });
        return count;
    }
    /// The browser of the window that opened last, open or hidden.
    [[nodiscard]] Krate::Plugins::PresetBrowserView* presetBrowserForTest() const;
    [[nodiscard]] Krate::Plugins::PresetManager* presetManagerForTest() const noexcept {
        return presetManager_.get();
    }
    /// Rebuilds presetManager_ exactly as initialize() does, but over the given user and factory preset
    /// directories, so a test that loads through the browser never touches the machine's real preset trees.
    /// Call it before the preset browser opens: an open browser holds the manager it was given.
    void replacePresetManagerForTest(std::filesystem::path userDir, std::filesystem::path factoryDir) {
        createPresetManager(std::move(userDir), std::move(factoryDir));
    }
    [[nodiscard]] std::array<UI::MacroRingKnob*, 5> macroRingsForTest() const noexcept {
        return views_.newest() == nullptr ? std::array<UI::MacroRingKnob*, 5>{} : views_.newest()->macroRings;
    }

    // ==========================================================================
    // Phase 12 hotfix (2026-08-05) - the preset browser's load provider.
    // ==========================================================================
    // Public because the preset tests drive it directly (the Ruinae/Innexus
    // precedent). The save half is the preset manager's state requester
    // (createPresetManager), answered by the processor's getState.

    /// The LOAD half (state-path-audit T5): the shared single path. The whole
    /// stream goes to the processor, applied there by setState() (the
    /// project-load path), and this controller mirrors it with
    /// setComponentState(); the host hears restartComponent + setDirty, never a
    /// performEdit replay.
    bool loadComponentStateWithNotify(Steinberg::IBStream* state);

    // ==========================================================================
    // Phase 11 - IMessage fallback for hosts without the native DataExchange API
    // ==========================================================================
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;

    // ==========================================================================
    // Phase 11 - IDataExchangeReceiver (FR-016)
    // ==========================================================================
    // All THREE are pure virtual
    // (extern/vst3sdk/pluginterfaces/vst/ivstdataexchange.h:184, :192, :207).
    // Omit any one and Controller stays abstract, so createInstance's
    // `new Controller()` above does not compile.
    void PLUGIN_API queueOpened(Steinberg::Vst::DataExchangeUserContextID userContextID,
                                Steinberg::uint32 blockSize,
                                Steinberg::TBool& dispatchOnBackgroundThread) override;
    void PLUGIN_API queueClosed(
        Steinberg::Vst::DataExchangeUserContextID userContextID) override;
    void PLUGIN_API onDataExchangeBlocksReceived(
        Steinberg::Vst::DataExchangeUserContextID userContextID,
        Steinberg::uint32 numBlocks,
        Steinberg::Vst::DataExchangeBlock* blocks,
        Steinberg::TBool onBackgroundThread) override;

    OBJ_METHODS(Controller, EditControllerEx1)
    DEFINE_INTERFACES
        DEF_INTERFACE(Steinberg::Vst::IDataExchangeReceiver)
#if KRATE_PRESENTATION_API
        DEF_INTERFACE(Krate::Plugins::Presentation::IPresentationTransport)
#endif
    END_DEFINE_INTERFACES(EditControllerEx1)
    DELEGATE_REFCOUNT(EditControllerEx1)

    /// The most recently received cloud frame. UI thread only - queueOpened
    /// answers `dispatchOnBackgroundThread = false`, which is what makes this
    /// mutex-free.
    [[nodiscard]] const CloudFrame& cachedCloudFrame() const noexcept {
        return cachedCloudFrame_;
    }

    // ==========================================================================
    // Phase 11 - the controller -> processor edit wire (T015 form, T018 EXTENDED)
    // ==========================================================================
    // T018 added the per-gesture throttle and the terminal flush BESIDE this
    // function (see beginEditGesture / onEditGestureValue / endEditGesture
    // below), not inside it: sendEditMessage stays the raw, unthrottled wire
    // call every immediate (non-gesture) send uses, and the throttle is the
    // gesture-shaped path layered on top. FR-048's rate limit applies to a
    // drag/slider gesture, which is exactly what that path is.
    //
    // It records what it was ASKED to send BEFORE the connection test, which is
    // what makes a gesture observable in a headless controller with no
    // processor attached; otherwise both SC-032 and SC-027 would be asserting
    // about a call that provably does nothing.
    //
    // UI thread only.
    void sendEditMessage(const UI::EditMessage& m) {
        lastSentEditMessage_ = m;
        ++editMessagesSent_;

        Steinberg::Vst::IMessage* msg = allocateMessage();
        if (msg == nullptr) {
            return;  // no host context (headless): recording already happened
        }
        msg->setMessageID(UI::kSeraphisEditMessageId);
        if (auto* attributes = msg->getAttributes()) {
            attributes->setBinary(UI::kSeraphisEditAttributeId, &m,
                                  static_cast<Steinberg::uint32>(sizeof(UI::EditMessage)));
        }
        sendMessage(msg);
        msg->release();
    }

    [[nodiscard]] const UI::EditMessage& lastSentEditMessageForTest() const noexcept {
        return lastSentEditMessage_;
    }

    /// Counts CALLS, not deliveries.
    [[nodiscard]] std::size_t editMessageSendCountForTest() const noexcept {
        return editMessagesSent_;
    }

    // ==========================================================================
    // Phase 11 T018 - the gesture path (FR-048, FR-046 clause 3, SC-027)
    // ==========================================================================
    // A drag or slider gesture is bracketed by beginEditGesture() /
    // endEditGesture() and streams its values through onEditGestureValue(). The
    // rate limit is kEditThrottleInterval; the gesture-end flush is
    // UNCONDITIONAL, so the value the user released the drag at can never be
    // swallowed by a window that had not expired.
    //
    // This is also FR-046 clause 3's mutation site: every value staged here is
    // applied to slotMirror_ with the SAME Layer 2 function the processor will
    // apply, IN ADDITION to being sent (FR-029 - the local write never
    // substitutes for the send). The two are never reconciled; C-11 clause 4
    // makes that divergence cosmetic by construction.

    void beginEditGesture() noexcept;
    void onEditGestureValue(const UI::EditMessage& m);
    void endEditGesture();

    /// An immediate (non-gesture) edit that the display mirror must also take: the Blend slider's kind 7, which
    /// latches the pristine A the gesture's kind 4 values blend from. Applied to slotMirror_ and sent unthrottled.
    void sendEditAndMirror(const UI::EditMessage& m) {
        applyEditToMirror(m);
        sendEditMessage(m);
    }

    [[nodiscard]] bool editGestureActiveForTest() const noexcept {
        return editThrottle_.active;
    }

    /// SC-026's observable. Counts OPEN EDITORS, and is reset in terminate() -
    /// never in willClose(), which fires once per closing view.
    [[nodiscard]] int editorOpenCountForTest() const noexcept { return editorOpenCount_; }

    /// The DISPLAY-ONLY SpectralState mirror (C-11, FR-046) - never serialized,
    /// never in process(), never read back from the processor. T018 added its
    /// two re-seed sources: the 409-412 dropdowns (setParamNormalized above,
    /// via makeFactoryState) and the state stream (setComponentState, via
    /// readComponentState's payload decode). T015 only needs to read
    /// it, because a gesture carries the field it is NOT moving through
    /// unchanged.
    [[nodiscard]] const Krate::DSP::SpectralState& slotMirror(int slot) const noexcept {
        const std::size_t i =
            (slot < 0 || slot > 3) ? std::size_t{0} : static_cast<std::size_t>(slot);
        return slotMirror_[i];
    }

    void setSlotMirror(int slot, const Krate::DSP::SpectralState& s) noexcept {
        if (slot < 0 || slot > 3) {
            return;
        }
        slotMirror_[static_cast<std::size_t>(slot)] = s;
    }

private:
    /// FR-046 re-seed source 1's body. `slot` is 0..3; anything else is dropped.
    void reseedSlotMirrorFromDropdown(int slot, Steinberg::Vst::ParamValue value) noexcept;

    /// FR-046 clause 3. Apply one authoring gesture value to slotMirror_, using
    /// the SAME Layer 2 mutator Processor::applyEditMessage will apply
    /// (processor.cpp:3706-3781). Kinds that carry no SpectralState change -
    /// the editor gate, pan and mask - are no-ops here by design.
    void applyEditToMirror(const UI::EditMessage& m) noexcept;

    /// Builds presetManager_ with its state/load providers. Empty paths keep the platform preset
    /// directories; replacePresetManagerForTest() passes temp ones.
    void createPresetManager(std::filesystem::path userDirOverride, std::filesystem::path factoryDirOverride);

    std::unique_ptr<Krate::Plugins::PresetManager> presetManager_;
    std::unique_ptr<Krate::Plugins::UpdateChecker> updateChecker_;

    // SDK helper that routes host DataExchange deliveries (and the IMessage
    // fallback in notify()) into this controller's IDataExchangeReceiver entry
    // points. WITHOUT THIS MEMBER the interface is advertised but never called.
    Steinberg::Vst::DataExchangeReceiverHandler dataExchangeReceiver_{this};

    CloudFrame cachedCloudFrame_{};

    // Phase 11 (T015 minimal form; T018 extends). UI thread only.
    UI::EditMessage lastSentEditMessage_{};
    std::size_t editMessagesSent_ = 0;
    std::array<Krate::DSP::SpectralState, 4> slotMirror_{};

    /// T018. Which factory index each slot's mirror was last seeded from, so a
    /// dropdown that DID NOT MOVE does not discard an authored mirror. Mirrors
    /// the processor's own lastAuthoredSlotStateId_ (processor.h:1553) exactly:
    /// FR-035 is about MOVING the dropdown, and a host re-sending the value a
    /// parked control already has must not wipe the user's authoring.
    /// Seeded from kMorphSlotDefaultIndices in initialize(), alongside the
    /// mirror itself.
    std::array<int, 4> lastSlotStateIndex_{-1, -1, -1, -1};

    /// T018 (FR-048). The one in-flight gesture, and Q2's pristine-A snapshot
    /// for the mirror's local blend - the display-side counterpart of the
    /// processor's blendSnapshotA_ / blendSnapshotValid_ (processor.h:1558-1559).
    EditThrottle editThrottle_{};
    Krate::DSP::SpectralState mirrorBlendSnapshot_{};
    bool mirrorBlendSnapshotValid_ = false;

    /// T018 (FR-047). Editors currently open. Incremented in didOpen,
    /// decremented in willClose (floored at 0), RESET in terminate().
    int editorOpenCount_ = 0;

    // ==========================================================================
    // Phase 11 T017 - editor session state (C-7c, FR-041). UI thread only.
    // ==========================================================================
    // Every pointer in EditorViews is a RAW, NON-OWNING cache of a view VSTGUI
    // owns, and willClose() forgets the closing window's whole set - which is the
    // point of the teardown discipline: a cached pointer that outlives its frame
    // is the editor-lifecycle use-after-free the ASan/valgrind lanes exist to
    // catch. The preset browser is not here: it is looked up in its frame.
    struct EditorViews {
        UI::CloudView* cloudView = nullptr;
        UI::DrawerContainer* drawer = nullptr;
        VSTGUI::CControl* drawerHandle = nullptr;
        VSTGUI::CControl* slotBar = nullptr;
        std::array<UI::MacroRingKnob*, 5> macroRings{};
        Krate::Plugins::UpdateBannerView* updateBanner = nullptr;
        int subControllerInstances = 0;  ///< counted up in createSubController
    };
    Krate::Plugins::PerEditorViews<EditorViews> views_;

    /// The handle's chevron shows where the drawer is, whatever moved it.
    static void showDrawerState(const EditorViews& views);
    /// The cloud view and the slot bar show the selected slot.
    void showSelectedSlot(const EditorViews& views) const;

    Steinberg::Vst::ParamID paramBeingSet_ = Steinberg::Vst::kNoParamId;  ///< the tag inside setParamNormalized

    /// The morph slot every authoring gesture writes to. Session state: never a
    /// ParamID, never serialized.
    int selectedSlot_ = 0;
};

}  // namespace Seraphis
