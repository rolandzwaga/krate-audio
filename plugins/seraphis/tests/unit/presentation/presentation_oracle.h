#pragma once

// ==============================================================================
// Seraphis presentation tests - the oracle (Krate Demo Phase 13 T022, plan section 7.1)
// ==============================================================================
// What the live editor shows, and what a user does to it. Everything is computed from the live views and the frame's
// children; nothing is asked from the code under test. The list of elements is written by hand from editor.uidesc and
// the spec (FR-011 to FR-016, Appendix A), not read from the plugin's row table, so that a wrong row differs from it.
//
// UI thread only. Every function needs the editor it names to be open and an element identifier that exists; it REQUIREs
// both.
// ==============================================================================

#if KRATE_PRESENTATION_API

#include "presentation_session.h"

#include "plugin_ids.h"
#include "presentation/helper/presentation_element_table.h"  // ViewKey and EnclosingPlace, the vocabulary; never a row
#include "presentation/helper/presentation_overlays.h"
#include "presentation/presentation_contract.h"
#include "test_helpers/presentation_frame_walker.h"
#include "ui/edit_sub_controller.h"

#include "pluginterfaces/vst/vsttypes.h"
#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cview.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace SeraphisTest {

// ==============================================================================
// The elements, by hand
// ==============================================================================

// The class of a view that has no tag. The oracle's own tests: with the plugin's, a wrong one would agree with itself.
[[nodiscard]] bool hasCloudViewClass(const VSTGUI::CView& view);
[[nodiscard]] bool hasDrawerClass(const VSTGUI::CView& view);
[[nodiscard]] bool hasZoomMenuClass(const VSTGUI::CView& view);
[[nodiscard]] bool hasUpdateButtonClass(const VSTGUI::CView& view);

struct OracleElement {
    std::string_view id;
    Presentation::ElementType type;
    std::string_view parent;  // element identifier, "" = none
    /// A tag or a class, and where the view lies: outside the drawer, on one of its pages, or in it outside its pages.
    /// The drawer itself lies nowhere.
    Presentation::ViewKey key;
    int segment;      // tabs: the segment of the strip and the page; -1 otherwise
    bool hasTooltip;  // the view has a tooltip in editor.uidesc, and with it the element `<id>.tooltip`
};

/// On the surface. Every other element is the drawer or moves with it.
[[nodiscard]] constexpr bool isOutsideDrawer(const OracleElement& element) {
    return element.key.inside.outsideContainer;
}
/// The page of the drawer that the element lies on, 0 Cloud .. 6; -1 = on none.
[[nodiscard]] constexpr int drawerPageOf(const OracleElement& element) { return element.key.inside.childOfContainer; }
/// True for the view of a parameter: its tag is the parameter's ID. A session tag is no parameter's.
[[nodiscard]] constexpr bool hasParameterTag(const OracleElement& element) {
    return element.key.controlTag != Presentation::kNoTag &&
           element.key.controlTag < ::Seraphis::UI::kSessionTagBase;
}

namespace oracle_detail {

using Presentation::ElementType;

/// What the elements of one part of the editor have in common.
struct Area {
    std::string_view parent;
    Presentation::EnclosingPlace inside;
};

constexpr Area page(std::string_view parent, int number) {
    return {.parent = parent, .inside = {.container = hasDrawerClass, .childOfContainer = number}};
}

inline constexpr Area kSurface{.parent = "", .inside = {.container = hasDrawerClass, .outsideContainer = true}};
inline constexpr Area kDrawerItself{.parent = "", .inside = {}};
inline constexpr Area kDrawer{.parent = "", .inside = {.container = hasDrawerClass}};
inline constexpr Area kCloud = page("page.cloud", 0);
inline constexpr Area kMorph = page("page.morph", 1);
inline constexpr Area kBody = page("page.body", 2);
inline constexpr Area kAtmos = page("page.atmos", 3);
inline constexpr Area kAether = page("page.aether", 4);
inline constexpr Area kFx = page("page.fx", 5);
inline constexpr Area kLifeEnv = page("page.life_env", 6);

constexpr OracleElement parameterView(ElementType type, std::string_view id, const Area& area,
                                      Steinberg::Vst::ParamID parameter) {
    return {.id = id,
            .type = type,
            .parent = area.parent,
            .key = {.controlTag = static_cast<std::int32_t>(parameter), .inside = area.inside},
            .segment = -1,
            .hasTooltip = true};
}

constexpr OracleElement control(std::string_view id, const Area& area, Steinberg::Vst::ParamID parameter) {
    return parameterView(ElementType::Control, id, area, parameter);
}

constexpr OracleElement menu(std::string_view id, const Area& area, Steinberg::Vst::ParamID parameter) {
    return parameterView(ElementType::Popup, id, area, parameter);
}

constexpr OracleElement session(ElementType type, std::string_view id, const Area& area, std::int32_t tag,
                                bool hasTooltip) {
    return {.id = id,
            .type = type,
            .parent = area.parent,
            .key = {.controlTag = tag, .inside = area.inside},
            .segment = -1,
            .hasTooltip = hasTooltip};
}

constexpr OracleElement tab(std::string_view id, int segment) {
    return {.id = id,
            .type = ElementType::Tab,
            .parent = "drawer",
            .key = {.controlTag = ::Seraphis::UI::kTabBarTag, .inside = kDrawer.inside},
            .segment = segment,
            .hasTooltip = false};
}

constexpr OracleElement typed(ElementType type, std::string_view id, const Area& area,
                              Presentation::ViewClassTest viewClass, bool hasTooltip) {
    return {.id = id,
            .type = type,
            .parent = area.parent,
            .key = {.inside = area.inside, .viewClass = viewClass},
            .segment = -1,
            .hasTooltip = hasTooltip};
}

}  // namespace oracle_detail

/// All 128 elements that are not tooltips, in the order of the schema (plan section 3.2): the drawer, the tabs, the
/// header, the macros, the constellation's views, the drawer's own strip, the seven pages, the update button.
inline constexpr std::array<OracleElement, 128> kOracleElements{{
    oracle_detail::typed(Presentation::ElementType::Panel, "drawer", oracle_detail::kDrawerItself,
                         hasDrawerClass, false),
    oracle_detail::tab("page.cloud", 0),
    oracle_detail::tab("page.morph", 1),
    oracle_detail::tab("page.body", 2),
    oracle_detail::tab("page.atmos", 3),
    oracle_detail::tab("page.aether", 4),
    oracle_detail::tab("page.fx", 5),
    oracle_detail::tab("page.life_env", 6),
    oracle_detail::typed(Presentation::ElementType::Region, "header.zoom", oracle_detail::kSurface,
                         hasZoomMenuClass, true),
    oracle_detail::control("header.global_master_gain", oracle_detail::kSurface, ::Seraphis::kMasterGainId),
    oracle_detail::menu("header.global_polyphony", oracle_detail::kSurface, ::Seraphis::kPolyphonyId),
    oracle_detail::control("header.global_soft_limit", oracle_detail::kSurface, ::Seraphis::kSoftLimitId),
    oracle_detail::menu("header.global_seed", oracle_detail::kSurface, ::Seraphis::kSeedId),
    oracle_detail::control("header.atmos_freeze", oracle_detail::kSurface, ::Seraphis::kAtmosFreezeId),
    oracle_detail::control("header.aether_freeze", oracle_detail::kSurface, ::Seraphis::kAetherFreezeId),
    oracle_detail::control("header.fx_spectral_freeze", oracle_detail::kSurface, ::Seraphis::kFxSpectralFreezeId),
    oracle_detail::session(Presentation::ElementType::Popup, "header.preset_browser", oracle_detail::kSurface,
                           ::Seraphis::UI::kPresetButtonTag, false),
    oracle_detail::control("macros.macro_dream", oracle_detail::kSurface, ::Seraphis::kMacroDreamId),
    oracle_detail::control("macros.macro_bloom", oracle_detail::kSurface, ::Seraphis::kMacroBloomId),
    oracle_detail::control("macros.macro_gravity", oracle_detail::kSurface, ::Seraphis::kMacroGravityId),
    oracle_detail::control("macros.macro_dissolve", oracle_detail::kSurface, ::Seraphis::kMacroDissolveId),
    oracle_detail::control("macros.macro_entropy", oracle_detail::kSurface, ::Seraphis::kMacroEntropyId),
    oracle_detail::typed(Presentation::ElementType::Region, "cloud_view.constellation", oracle_detail::kSurface,
                         hasCloudViewClass, false),
    oracle_detail::session(Presentation::ElementType::Region, "cloud_view.edit_mode", oracle_detail::kSurface,
                           ::Seraphis::UI::kModeToggleTag, true),
    oracle_detail::session(Presentation::ElementType::Region, "cloud_view.blend", oracle_detail::kSurface,
                           ::Seraphis::UI::kBlendTag, true),
    oracle_detail::session(Presentation::ElementType::Region, "cloud_view.tilt", oracle_detail::kSurface,
                           ::Seraphis::UI::kTiltTag, true),
    oracle_detail::session(Presentation::ElementType::Region, "drawer.handle", oracle_detail::kDrawer,
                           ::Seraphis::UI::kDrawerHandleTag, true),
    oracle_detail::session(Presentation::ElementType::Region, "drawer.tab_switch", oracle_detail::kDrawer,
                           ::Seraphis::UI::kTabBarTag, true),
    oracle_detail::control("cloud.cloud_richness", oracle_detail::kCloud, ::Seraphis::kCloudRichnessId),
    oracle_detail::control("cloud.cloud_inharmonicity", oracle_detail::kCloud, ::Seraphis::kCloudInharmonicityId),
    oracle_detail::control("cloud.cloud_tilt", oracle_detail::kCloud, ::Seraphis::kCloudTiltId),
    oracle_detail::control("cloud.cloud_mutation", oracle_detail::kCloud, ::Seraphis::kCloudMutationId),
    oracle_detail::control("cloud.cloud_gravity", oracle_detail::kCloud, ::Seraphis::kCloudGravityId),
    oracle_detail::control("cloud.cloud_drift_depth", oracle_detail::kCloud, ::Seraphis::kCloudDriftDepthId),
    oracle_detail::control("cloud.cloud_drift_smoothness", oracle_detail::kCloud, ::Seraphis::kCloudDriftSmoothnessId),
    oracle_detail::control("cloud.cloud_stereo_spread", oracle_detail::kCloud, ::Seraphis::kCloudStereoSpreadId),
    oracle_detail::control("cloud.cloud_attack", oracle_detail::kCloud, ::Seraphis::kCloudAttackId),
    oracle_detail::control("cloud.cloud_decay", oracle_detail::kCloud, ::Seraphis::kCloudDecayId),
    oracle_detail::control("cloud.cloud_env_offset_spread", oracle_detail::kCloud, ::Seraphis::kCloudEnvOffsetSpreadId),
    oracle_detail::control("morph.morph_entropy", oracle_detail::kMorph, ::Seraphis::kMorphEntropyId),
    oracle_detail::control("morph.morph_bloom", oracle_detail::kMorph, ::Seraphis::kMorphBloomId),
    oracle_detail::control("morph.morph_position", oracle_detail::kMorph, ::Seraphis::kMorphPositionId),
    oracle_detail::menu("morph.morph_travel_mode", oracle_detail::kMorph, ::Seraphis::kMorphTravelModeId),
    oracle_detail::control("morph.morph_travel_rate", oracle_detail::kMorph, ::Seraphis::kMorphTravelRateId),
    oracle_detail::control("morph.morph_sync", oracle_detail::kMorph, ::Seraphis::kMorphSyncId),
    oracle_detail::menu("morph.morph_sync_note", oracle_detail::kMorph, ::Seraphis::kMorphSyncNoteId),
    oracle_detail::control("morph.morph_waypoint_interval", oracle_detail::kMorph,
                           ::Seraphis::kMorphWaypointIntervalId),
    oracle_detail::menu("morph.morph_state_count", oracle_detail::kMorph, ::Seraphis::kMorphStateCountId),
    oracle_detail::menu("morph.morph_state_a", oracle_detail::kMorph, ::Seraphis::kMorphState0Id),
    oracle_detail::menu("morph.morph_state_b", oracle_detail::kMorph, ::Seraphis::kMorphState1Id),
    oracle_detail::menu("morph.morph_state_c", oracle_detail::kMorph, ::Seraphis::kMorphState2Id),
    oracle_detail::menu("morph.morph_state_d", oracle_detail::kMorph, ::Seraphis::kMorphState3Id),
    oracle_detail::session(Presentation::ElementType::Region, "morph.edit_slot", oracle_detail::kMorph,
                           ::Seraphis::UI::kSlotBarTag, true),
    oracle_detail::menu("body.body_material", oracle_detail::kBody, ::Seraphis::kBodyMaterialId),
    oracle_detail::control("body.body_resonance", oracle_detail::kBody, ::Seraphis::kBodyResonanceId),
    oracle_detail::control("body.body_damping", oracle_detail::kBody, ::Seraphis::kBodyDampingId),
    oracle_detail::control("body.body_key_tracking", oracle_detail::kBody, ::Seraphis::kBodyKeyTrackingId),
    oracle_detail::control("body.body_drive", oracle_detail::kBody, ::Seraphis::kBodyDriveId),
    oracle_detail::control("body.body_mix", oracle_detail::kBody, ::Seraphis::kBodyMixId),
    oracle_detail::control("body.body_cloud_mix", oracle_detail::kBody, ::Seraphis::kBodyCloudMixId),
    oracle_detail::control("body.body_cloud_decay", oracle_detail::kBody, ::Seraphis::kBodyCloudDecayId),
    oracle_detail::control("body.body_cloud_size", oracle_detail::kBody, ::Seraphis::kBodyCloudSizeId),
    oracle_detail::control("body.body_cloud_damping", oracle_detail::kBody, ::Seraphis::kBodyCloudDampingId),
    oracle_detail::control("body.body_width", oracle_detail::kBody, ::Seraphis::kBodyWidthId),
    oracle_detail::control("body.body_input_agc", oracle_detail::kBody, ::Seraphis::kBodyInputAgcId),
    oracle_detail::control("body.body_resonator_bypass", oracle_detail::kBody, ::Seraphis::kBodyResonatorBypassId),
    oracle_detail::control("atmos.atmos_level", oracle_detail::kAtmos, ::Seraphis::kAtmosLevelId),
    oracle_detail::control("atmos.atmos_blur", oracle_detail::kAtmos, ::Seraphis::kAtmosBlurId),
    oracle_detail::control("atmos.atmos_density", oracle_detail::kAtmos, ::Seraphis::kAtmosDensityId),
    oracle_detail::control("atmos.atmos_grain_size", oracle_detail::kAtmos, ::Seraphis::kAtmosGrainSecondsId),
    oracle_detail::control("atmos.atmos_drift_depth", oracle_detail::kAtmos, ::Seraphis::kAtmosDriftDepthId),
    oracle_detail::control("atmos.atmos_pan_spread", oracle_detail::kAtmos, ::Seraphis::kAtmosPanSpreadId),
    oracle_detail::control("atmos.atmos_decorrelation", oracle_detail::kAtmos, ::Seraphis::kAtmosDecorrelationId),
    oracle_detail::control("atmos.atmos_freeze_mix", oracle_detail::kAtmos, ::Seraphis::kAtmosFreezeMixId),
    oracle_detail::control("atmos.atmos_freeze", oracle_detail::kAtmos, ::Seraphis::kAtmosFreezeId),
    oracle_detail::control("atmos.atmos_drift_smoothness", oracle_detail::kAtmos, ::Seraphis::kAtmosDriftSmoothnessId),
    oracle_detail::control("atmos.atmos_drift_range", oracle_detail::kAtmos, ::Seraphis::kAtmosDriftRangeId),
    oracle_detail::control("atmos.atmos_jitter", oracle_detail::kAtmos, ::Seraphis::kAtmosJitterId),
    oracle_detail::control("atmos.atmos_position", oracle_detail::kAtmos, ::Seraphis::kAtmosPositionId),
    oracle_detail::control("atmos.atmos_position_spread", oracle_detail::kAtmos, ::Seraphis::kAtmosPositionSpreadId),
    oracle_detail::control("atmos.atmos_pitch", oracle_detail::kAtmos, ::Seraphis::kAtmosPitchId),
    oracle_detail::control("atmos.atmos_pitch_spread", oracle_detail::kAtmos, ::Seraphis::kAtmosPitchSpreadId),
    oracle_detail::menu("atmos.atmos_grain_envelope", oracle_detail::kAtmos, ::Seraphis::kAtmosGrainEnvelopeId),
    oracle_detail::control("aether.aether_mix", oracle_detail::kAether, ::Seraphis::kAetherMixId),
    oracle_detail::control("aether.aether_size", oracle_detail::kAether, ::Seraphis::kAetherSizeId),
    oracle_detail::control("aether.aether_density", oracle_detail::kAether, ::Seraphis::kAetherDensityId),
    oracle_detail::control("aether.aether_decay", oracle_detail::kAether, ::Seraphis::kAetherDecayId),
    oracle_detail::control("aether.aether_freeze", oracle_detail::kAether, ::Seraphis::kAetherFreezeId),
    oracle_detail::control("aether.aether_dimensionality", oracle_detail::kAether, ::Seraphis::kAetherDimensionalityId),
    oracle_detail::control("aether.aether_damping", oracle_detail::kAether, ::Seraphis::kAetherDampingId),
    oracle_detail::control("aether.aether_pre_delay", oracle_detail::kAether, ::Seraphis::kAetherPreDelayId),
    oracle_detail::control("aether.aether_mod_depth", oracle_detail::kAether, ::Seraphis::kAetherModDepthId),
    oracle_detail::control("aether.aether_mod_smoothness", oracle_detail::kAether, ::Seraphis::kAetherModSmoothnessId),
    oracle_detail::control("aether.aether_shimmer_octave", oracle_detail::kAether, ::Seraphis::kAetherShimmerOctaveId),
    oracle_detail::control("aether.aether_shimmer_fifth", oracle_detail::kAether, ::Seraphis::kAetherShimmerFifthId),
    oracle_detail::control("aether.aether_bloom_send", oracle_detail::kAether, ::Seraphis::kAetherBloomSendId),
    oracle_detail::control("aether.aether_bloom_decay", oracle_detail::kAether, ::Seraphis::kAetherBloomDecayId),
    oracle_detail::control("aether.aether_spectral_diffusion", oracle_detail::kAether,
                           ::Seraphis::kAetherSpectralDiffusionId),
    oracle_detail::control("aether.aether_size_breath", oracle_detail::kAether, ::Seraphis::kAetherSizeBreathDepthId),
    oracle_detail::control("aether.aether_tide_depth", oracle_detail::kAether, ::Seraphis::kAetherTideDepthId),
    oracle_detail::control("aether.aether_width", oracle_detail::kAether, ::Seraphis::kAetherWidthId),
    oracle_detail::control("fx.fx_saturation", oracle_detail::kFx, ::Seraphis::kFxSaturationId),
    oracle_detail::control("fx.fx_delay_mix", oracle_detail::kFx, ::Seraphis::kFxDelayMixId),
    oracle_detail::control("fx.fx_delay_time", oracle_detail::kFx, ::Seraphis::kFxDelayTimeId),
    oracle_detail::control("fx.fx_delay_spread", oracle_detail::kFx, ::Seraphis::kFxDelaySpreadId),
    oracle_detail::menu("fx.fx_delay_spread_direction", oracle_detail::kFx, ::Seraphis::kFxDelaySpreadDirectionId),
    oracle_detail::control("fx.fx_delay_feedback", oracle_detail::kFx, ::Seraphis::kFxDelayFeedbackId),
    oracle_detail::control("fx.fx_delay_tilt", oracle_detail::kFx, ::Seraphis::kFxDelayTiltId),
    oracle_detail::control("fx.fx_delay_diffusion", oracle_detail::kFx, ::Seraphis::kFxDelayDiffusionId),
    oracle_detail::control("fx.fx_delay_width", oracle_detail::kFx, ::Seraphis::kFxDelayWidthId),
    oracle_detail::control("fx.fx_delay_sync", oracle_detail::kFx, ::Seraphis::kFxDelaySyncId),
    oracle_detail::menu("fx.fx_delay_sync_note", oracle_detail::kFx, ::Seraphis::kFxDelaySyncNoteId),
    oracle_detail::control("fx.fx_spectral_freeze", oracle_detail::kFx, ::Seraphis::kFxSpectralFreezeId),
    oracle_detail::control("fx.fx_stereo_width", oracle_detail::kFx, ::Seraphis::kFxWidthId),
    oracle_detail::control("fx.fx_wander_depth", oracle_detail::kFx, ::Seraphis::kFxWanderDepthId),
    oracle_detail::control("fx.fx_wander_rate", oracle_detail::kFx, ::Seraphis::kFxWanderRateId),
    oracle_detail::control("fx.fx_azimuth_depth", oracle_detail::kFx, ::Seraphis::kFxAzimuthDepthId),
    oracle_detail::control("life_env.life_spatial_depth", oracle_detail::kLifeEnv, ::Seraphis::kLifeSpatialDepthId),
    oracle_detail::control("life_env.life_spatial_rate", oracle_detail::kLifeEnv, ::Seraphis::kLifeSpatialRateId),
    oracle_detail::control("life_env.life_spatial_coupling", oracle_detail::kLifeEnv,
                           ::Seraphis::kLifeSpatialCouplingId),
    oracle_detail::control("life_env.life_spatial_growth", oracle_detail::kLifeEnv, ::Seraphis::kLifeSpatialGrowthId),
    oracle_detail::control("life_env.life_voice_width", oracle_detail::kLifeEnv, ::Seraphis::kLifeVoiceWidthId),
    oracle_detail::menu("life_env.env_mode", oracle_detail::kLifeEnv, ::Seraphis::kEnvModeId),
    oracle_detail::control("life_env.env_growth_duration", oracle_detail::kLifeEnv, ::Seraphis::kEnvGrowthDurationId),
    oracle_detail::control("life_env.env_stage_one", oracle_detail::kLifeEnv, ::Seraphis::kEnvStage0MsId),
    oracle_detail::control("life_env.env_stage_two", oracle_detail::kLifeEnv, ::Seraphis::kEnvStage1MsId),
    oracle_detail::control("life_env.env_release", oracle_detail::kLifeEnv, ::Seraphis::kEnvReleaseMsId),
    oracle_detail::typed(Presentation::ElementType::Region, "editor.update_check", oracle_detail::kSurface,
                         hasUpdateButtonClass, false),
}};

static_assert(std::ranges::count(kOracleElements, Presentation::ElementType::Panel, &OracleElement::type) == 1);
static_assert(std::ranges::count(kOracleElements, Presentation::ElementType::Tab, &OracleElement::type) == 7);
static_assert(std::ranges::count(kOracleElements, Presentation::ElementType::Control, &OracleElement::type) == 96);
static_assert(std::ranges::count(kOracleElements, Presentation::ElementType::Popup, &OracleElement::type) == 15);
static_assert(std::ranges::count(kOracleElements, Presentation::ElementType::Region, &OracleElement::type) == 9);
static_assert(std::ranges::count(kOracleElements, true, &OracleElement::hasTooltip) == 117);

// ==============================================================================
// Reading the live editor
// ==============================================================================

/// The one live view of an element that is not a tooltip; for a tab, the strip it is a segment of.
[[nodiscard]] VSTGUI::CView* viewOf(PresentationSession& session, std::string_view elementId,
                                    WhichEditor which = WhichEditor::First);

/// The element's rectangle in design coordinates, read now: the sum of the origins from the frame's child down to the
/// view; for a tab the strip's width divided by its seven segments. Not for a tooltip.
[[nodiscard]] VSTGUI::CRect expectedRect(PresentationSession& session, std::string_view elementId,
                                         WhichEditor which = WhichEditor::First);

/// What of expectedRect the drawer leaves visible where it is now (spec DS9): inside the drawer the part within it,
/// outside it the part above its top edge. An empty rectangle = the element does not show.
[[nodiscard]] VSTGUI::CRect expectedShownPart(PresentationSession& session, std::string_view elementId,
                                              WhichEditor which = WhichEditor::First);

/// expectedShownPart(), or nothing when the drawer covers all of it or its page is not the selected one.
[[nodiscard]] std::optional<VSTGUI::CRect> expectedPartIfShown(PresentationSession& session,
                                                               std::string_view elementId);

/// The element's rectangle of each highlight view that is drawn, in design coordinates and child order; the look can
/// draw more than that. A view that is in the frame but hidden is left out.
[[nodiscard]] std::vector<VSTGUI::CRect> overlayRects(VSTGUI::CFrame* frame);
/// True for a view that draws a highlight or its darkness.
[[nodiscard]] bool isHighlightOverlay(const VSTGUI::CView& view);
/// Those of the frame, hidden ones included.
[[nodiscard]] std::size_t highlightOverlayCount(VSTGUI::CFrame* frame);
/// The same and the tooltip views together: 0 = nothing of the Presentation API is left in the frame.
[[nodiscard]] std::size_t overlayCount(VSTGUI::CFrame* frame);
/// The API tooltip that shows, or nullptr. REQUIREs at most one.
[[nodiscard]] Presentation::PresentationTooltipView* tooltipView(VSTGUI::CFrame* frame);
/// The preset browsers that are children of the frame, open or hidden.
[[nodiscard]] std::size_t browserCount(VSTGUI::CFrame* frame);

/// The state of all 245 elements, in schema order, read from the visible page container, the drawer's rectangle, the
/// modal view, the preset browser and the overlay views. The style of a highlight is the name of the look that its view
/// draws. A view cannot show that a highlight is timed: `persistent` is always true. A highlight that is not drawn has no
/// rectangle to find its element by, so its element is without one here.
[[nodiscard]] Presentation::PresentationState readViews(PresentationSession& session,
                                                        WhichEditor which = WhichEditor::First);

/// Each view of the frame with its element, or the reason why it has none, and each element with the way it shows
/// (FR-032). The shared walker goes through the frame with this oracle's list. For the frame of an open editor.
[[nodiscard]] Krate::TestSupport::FrameWalk walkLiveEditor(VSTGUI::CFrame& frame);

// ==============================================================================
// User-side changes: direct calls on the live views, never operating-system input
// ==============================================================================

void userPressHandle(PresentationSession& session, WhichEditor which = WhichEditor::First);  // flips the DEEP handle
void userPressTab(PresentationSession& session, int tab, WhichEditor which = WhichEditor::First);  // 0 Cloud .. 6
/// Opens one of the 14 option menus as a click does. Returns while it is still fading in.
void userOpenMenu(PresentationSession& session, std::string_view elementId, WhichEditor which = WhichEditor::First);
/// Picks a row of the open menu with the Return key. Returns while the pick is still fading.
void userPickRow(PresentationSession& session, std::int32_t row, WhichEditor which = WhichEditor::First);
/// Dismisses the open menu with the Escape key. Returns while it is still fading out.
void userDismissMenu(PresentationSession& session, WhichEditor which = WhichEditor::First);
/// One press of the Presets button.
void userPressPresets(PresentationSession& session, WhichEditor which = WhichEditor::First);

// ==============================================================================
// Offscreen rendering
// ==============================================================================

struct RenderedFrame {
    int width = 0;  // pixels
    int height = 0;
    double scale = 1.0;                  // pixels per design unit
    std::vector<VSTGUI::CColor> pixels;  // row by row from the top left
};

/// Draws the whole frame with its overlays into memory, in design coordinates times `scale`. Independent of the window.
/// With `partAgain`, in design coordinates, the frame is drawn whole and then, onto the same bitmap, once more with every
/// child's clip bounded by that rectangle, as CViewContainer does for an update region. An update region is whole pixels,
/// so the edges go to the nearest ones.
[[nodiscard]] RenderedFrame renderFrame(VSTGUI::CFrame* frame, double scale = 1.0,
                                        const std::optional<VSTGUI::CRect>& partAgain = std::nullopt);
/// REQUIREs that the pixel exists.
[[nodiscard]] VSTGUI::CColor pixelAt(const RenderedFrame& rendered, int x, int y);

}  // namespace SeraphisTest

#endif  // KRATE_PRESENTATION_API
