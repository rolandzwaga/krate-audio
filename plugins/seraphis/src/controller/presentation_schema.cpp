// ==============================================================================
// Seraphis - the element table of the Presentation API (Krate Demo Phase 17, plan section 3.11)
// ==============================================================================
// Order: the drawer, its seven tabs, then header, macros, cloud view, the drawer's own strip, the pages in the order of
// the tabs and the update button; inside an area as in editor.uidesc. The order is part of the committed listing.

#include "controller/presentation_schema.h"

#if KRATE_PRESENTATION_API

#include "controller/presentation_parameter_texts.h"
#include "plugin_ids.h"
#include "ui/cloud_view.h"
#include "ui/drawer_container.h"
#include "ui/edit_sub_controller.h"  // the session tags

// plugins/shared/src/ui
#include "ui/update_banner_view.h"
#include "ui/zoom_control_view.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <array>
#include <cstdint>
#include <string_view>

namespace Seraphis {

namespace {

namespace Presentation = Krate::Plugins::Presentation;
using Presentation::ElementRow;
using Presentation::ElementType;
using Presentation::ViewKey;

// ==============================================================================
// Row builders
// ==============================================================================

/// Where the views of one area lie, and the element they belong to.
struct PresentationPlace {
    std::string_view parent;
    Presentation::EnclosingPlace inside;
};

/// The drawer's child containers are its pages, counted as DrawerContainer::tabPage does.
constexpr PresentationPlace pagePlace(std::string_view parent, int page) {
    return {.parent = parent, .inside = {.container = isDrawer, .childOfContainer = page}};
}

constexpr PresentationPlace kSurface{.parent = "", .inside = {.container = isDrawer, .outsideContainer = true}};
constexpr PresentationPlace kDrawerStrip{.parent = "", .inside = {.container = isDrawer}};
constexpr PresentationPlace kCloudPage = pagePlace("page.cloud", 0);
constexpr PresentationPlace kMorphPage = pagePlace("page.morph", 1);
constexpr PresentationPlace kBodyPage = pagePlace("page.body", 2);
constexpr PresentationPlace kAtmosPage = pagePlace("page.atmos", 3);
constexpr PresentationPlace kAetherPage = pagePlace("page.aether", 4);
constexpr PresentationPlace kFxPage = pagePlace("page.fx", 5);
constexpr PresentationPlace kLifeEnvPage = pagePlace("page.life_env", 6);

/// A view that stands for one parameter: label and description are the parameter's.
constexpr ElementRow controlRow(std::string_view id, const PresentationPlace& place,
                                Steinberg::Vst::ParamID parameter) {
    const auto tag = static_cast<std::int32_t>(parameter);
    ElementRow row{.id = id, .type = ElementType::Control, .parent = place.parent, .hasTooltip = true};
    row.parameters[0] = tag;
    row.key = {.controlTag = tag, .inside = place.inside};
    return row;
}

constexpr ElementRow menuRow(std::string_view id, const PresentationPlace& place, Steinberg::Vst::ParamID parameter) {
    ElementRow row = controlRow(id, place, parameter);
    row.type = ElementType::Popup;
    return row;
}

/// The header's second view of a page's switch.
constexpr ElementRow headerSwitchRow(std::string_view id, Steinberg::Vst::ParamID parameter, std::string_view note) {
    ElementRow row = controlRow(id, kSurface, parameter);
    row.note = note;
    return row;
}

/// An element that the open drawer covers completely. Its label also stands in the drawer's description.
constexpr ElementRow coveredRow(ElementRow row) {
    row.note = "The open drawer covers it: it cannot be shown while the drawer is open. Collapse the drawer first.";
    return row;
}

constexpr ElementRow viewRow(std::string_view id, ElementType type, std::string_view parent, bool hasTooltip,
                             const ViewKey& key, std::string_view label, std::string_view description) {
    return {.id = id,
            .type = type,
            .parent = parent,
            .label = label,
            .description = description,
            .hasTooltip = hasTooltip,
            .key = key};
}

constexpr ViewKey sessionKey(const PresentationPlace& place, std::int32_t tag) {
    return {.controlTag = tag, .inside = place.inside};
}

/// A view without a tag, outside the drawer.
constexpr ViewKey classKey(Presentation::ViewClassTest viewClass) {
    return {.inside = kSurface.inside, .viewClass = viewClass};
}

constexpr ElementRow sessionRegionRow(std::string_view id, const PresentationPlace& place, std::int32_t tag,
                                      std::string_view label, std::string_view description) {
    return viewRow(id, ElementType::Region, place.parent, true, sessionKey(place, tag), label, description);
}

/// A tab is one segment of the strip, and the page of the same number.
constexpr ElementRow tabRow(std::string_view id, int segment, std::string_view label, std::string_view description) {
    ElementRow row = viewRow(id, ElementType::Tab, "drawer", false, sessionKey(kDrawerStrip, UI::kTabBarTag), label,
                             description);
    row.selectedByDefault = segment == 0;
    row.rect = Presentation::RectSource::StripSegment;
    row.segment = segment;
    return row;
}

/// The one popup that is not a menu: its button belongs to no parameter.
constexpr ElementRow presetBrowserRow(std::string_view id, std::int32_t tag, std::string_view label,
                                      std::string_view description) {
    ElementRow row = viewRow(id, ElementType::Popup, "", false, sessionKey(kSurface, tag), label, description);
    row.isPresetBrowser = true;
    return row;
}

// ==============================================================================
// The table
// ==============================================================================

constexpr auto kPresentationRows = std::to_array<ElementRow>({
    viewRow("drawer", ElementType::Panel, "", false, {.viewClass = isDrawer}, "Drawer",
            "The panel along the bottom edge that holds every deep parameter on seven pages. Collapsed, it shows only "
            "its handle and its tabs; selecting a page does not open it. While it is open it covers Gravity, Dissolve, "
            "Entropy, EDIT, Blend A to B and Tilt dB/oct completely, and the lower part of the constellation. Clear "
            "every highlight on something that opening or closing the drawer hides before the drawer moves."),

    tabRow("page.cloud", 0, "Cloud",
           "The Cloud page of the drawer: the harmonic cloud, the additive core of 64 partials per voice, with its "
           "spectrum, drift, stereo spread and partial envelopes."),
    tabRow("page.morph", 1, "Morph",
           "The Morph page of the drawer: the travel between up to four spectral slots, how it is driven, and the "
           "spectrum in each slot."),
    tabRow("page.body", 2, "Body",
           "The Body page of the drawer: the resonant body that the cloud speaks through, its material, and the "
           "diffuse wash behind it."),
    tabRow("page.atmos", 3, "Atmos",
           "The Atmos page of the drawer: the granular atmosphere, a layer of grains that are captured from the sound "
           "itself and scattered again."),
    tabRow("page.aether", 4, "Aether",
           "The Aether page of the drawer: the space engine, a reverb with shimmer, bloom, spectral diffusion and a "
           "slow movement of its own."),
    tabRow("page.fx", 5, "FX",
           "The FX page of the drawer: the final stage with saturation, the spectral delay, the spectral freeze and "
           "the stereo stage."),
    tabRow("page.life_env", 6, "Life/Env",
           "The Life/Env page of the drawer: the slow orbit of each voice across the stereo field, and the voice "
           "envelope."),

    // Header
    viewRow("header.zoom", ElementType::Region, "", true, classKey(isZoomMenu), "Zoom",
            "Makes the whole editor larger, from 100 to 200 %. The choice is remembered on this computer, not saved "
            "with the project."),
    controlRow("header.global_master_gain", kSurface, kMasterGainId),
    menuRow("header.global_polyphony", kSurface, kPolyphonyId),
    controlRow("header.global_soft_limit", kSurface, kSoftLimitId),
    menuRow("header.global_seed", kSurface, kSeedId),
    headerSwitchRow("header.atmos_freeze", kAtmosFreezeId,
                    "This is the header's switch, within reach on every page; the Atmos page has the same one."),
    headerSwitchRow("header.aether_freeze", kAetherFreezeId,
                    "This is the header's switch, within reach on every page; the Aether page has the same one."),
    headerSwitchRow("header.fx_spectral_freeze", kFxSpectralFreezeId,
                    "This is the header's switch, within reach on every page; the FX page has the same one."),
    presetBrowserRow("header.preset_browser", UI::kPresetButtonTag, "Preset Browser",
                     "Finds and loads factory and user presets by category, and saves the current sound as a user "
                     "preset."),

    // Macros
    controlRow("macros.macro_dream", kSurface, kMacroDreamId),
    controlRow("macros.macro_bloom", kSurface, kMacroBloomId),
    coveredRow(controlRow("macros.macro_gravity", kSurface, kMacroGravityId)),
    coveredRow(controlRow("macros.macro_dissolve", kSurface, kMacroDissolveId)),
    coveredRow(controlRow("macros.macro_entropy", kSurface, kMacroEntropyId)),

    // Cloud view. The constellation's text follows the code where MANUAL.md differs: the frame is the newest voice's
    // (Processor::publishCloudFrame, step 3), and a silent partial is not drawn (CloudView::emit).
    viewRow("cloud_view.constellation", ElementType::Region, "", false,
            classKey(isCloudView), "Constellation",
            "The live picture of the sound: one point for each partial of the newest sounding voice. Left and right is "
            "its place in the stereo field, up and down its frequency, and the size of the point its level. It needs a "
            "sounding note: in silence it can be empty. Its lower part is covered while the drawer is open."),
    coveredRow(sessionRegionRow("cloud_view.edit_mode", kSurface, UI::kModeToggleTag, "EDIT",
                                "Switches the constellation between watching and editing. In Edit mode partials can be "
                                "dragged to another frequency, stereo position or level, and clicked to mute them.")),
    coveredRow(sessionRegionRow("cloud_view.blend", kSurface, UI::kBlendTag, "Blend A to B",
                                "Blends the edited spectrum from the slot chosen with Edit slot toward the next one: "
                                "from slot A toward slot B while Edit slot is at A.")),
    coveredRow(sessionRegionRow("cloud_view.tilt", kSurface, UI::kTiltTag, "Tilt dB/oct",
                                "Tilts the whole edited spectrum, in dB per octave: darker one way, brighter the "
                                "other.")),

    // The drawer's own strip
    sessionRegionRow("drawer.handle", kDrawerStrip, UI::kDrawerHandleTag, "DEEP",
                     "The handle that opens and closes the drawer with the deep parameters. It stays in view while the "
                     "drawer is collapsed."),
    sessionRegionRow("drawer.tab_switch", kDrawerStrip, UI::kTabBarTag, "Drawer Tabs",
                     "The row of seven tabs that chooses the page of the drawer. It stays in view while the drawer is "
                     "collapsed."),

    // Page Cloud
    controlRow("cloud.cloud_richness", kCloudPage, kCloudRichnessId),
    controlRow("cloud.cloud_inharmonicity", kCloudPage, kCloudInharmonicityId),
    controlRow("cloud.cloud_tilt", kCloudPage, kCloudTiltId),
    controlRow("cloud.cloud_mutation", kCloudPage, kCloudMutationId),
    controlRow("cloud.cloud_gravity", kCloudPage, kCloudGravityId),
    controlRow("cloud.cloud_drift_depth", kCloudPage, kCloudDriftDepthId),
    controlRow("cloud.cloud_drift_smoothness", kCloudPage, kCloudDriftSmoothnessId),
    controlRow("cloud.cloud_stereo_spread", kCloudPage, kCloudStereoSpreadId),
    controlRow("cloud.cloud_attack", kCloudPage, kCloudAttackId),
    controlRow("cloud.cloud_decay", kCloudPage, kCloudDecayId),
    controlRow("cloud.cloud_env_offset_spread", kCloudPage, kCloudEnvOffsetSpreadId),

    // Page Morph
    controlRow("morph.morph_entropy", kMorphPage, kMorphEntropyId),
    controlRow("morph.morph_bloom", kMorphPage, kMorphBloomId),
    controlRow("morph.morph_position", kMorphPage, kMorphPositionId),
    menuRow("morph.morph_travel_mode", kMorphPage, kMorphTravelModeId),
    controlRow("morph.morph_travel_rate", kMorphPage, kMorphTravelRateId),
    controlRow("morph.morph_sync", kMorphPage, kMorphSyncId),
    menuRow("morph.morph_sync_note", kMorphPage, kMorphSyncNoteId),
    controlRow("morph.morph_waypoint_interval", kMorphPage, kMorphWaypointIntervalId),
    menuRow("morph.morph_state_count", kMorphPage, kMorphStateCountId),
    menuRow("morph.morph_state_a", kMorphPage, kMorphState0Id),
    menuRow("morph.morph_state_b", kMorphPage, kMorphState1Id),
    menuRow("morph.morph_state_c", kMorphPage, kMorphState2Id),
    menuRow("morph.morph_state_d", kMorphPage, kMorphState3Id),
    sessionRegionRow("morph.edit_slot", kMorphPage, UI::kSlotBarTag, "Edit slot",
                     "Chooses the morph slot, A to D, that editing in the constellation writes to."),

    // Page Body
    menuRow("body.body_material", kBodyPage, kBodyMaterialId),
    controlRow("body.body_resonance", kBodyPage, kBodyResonanceId),
    controlRow("body.body_damping", kBodyPage, kBodyDampingId),
    controlRow("body.body_key_tracking", kBodyPage, kBodyKeyTrackingId),
    controlRow("body.body_drive", kBodyPage, kBodyDriveId),
    controlRow("body.body_mix", kBodyPage, kBodyMixId),
    controlRow("body.body_cloud_mix", kBodyPage, kBodyCloudMixId),
    controlRow("body.body_cloud_decay", kBodyPage, kBodyCloudDecayId),
    controlRow("body.body_cloud_size", kBodyPage, kBodyCloudSizeId),
    controlRow("body.body_cloud_damping", kBodyPage, kBodyCloudDampingId),
    controlRow("body.body_width", kBodyPage, kBodyWidthId),
    controlRow("body.body_input_agc", kBodyPage, kBodyInputAgcId),
    controlRow("body.body_resonator_bypass", kBodyPage, kBodyResonatorBypassId),

    // Page Atmos
    controlRow("atmos.atmos_level", kAtmosPage, kAtmosLevelId),
    controlRow("atmos.atmos_blur", kAtmosPage, kAtmosBlurId),
    controlRow("atmos.atmos_density", kAtmosPage, kAtmosDensityId),
    controlRow("atmos.atmos_grain_size", kAtmosPage, kAtmosGrainSecondsId),
    controlRow("atmos.atmos_drift_depth", kAtmosPage, kAtmosDriftDepthId),
    controlRow("atmos.atmos_pan_spread", kAtmosPage, kAtmosPanSpreadId),
    controlRow("atmos.atmos_decorrelation", kAtmosPage, kAtmosDecorrelationId),
    controlRow("atmos.atmos_freeze_mix", kAtmosPage, kAtmosFreezeMixId),
    controlRow("atmos.atmos_freeze", kAtmosPage, kAtmosFreezeId),
    controlRow("atmos.atmos_drift_smoothness", kAtmosPage, kAtmosDriftSmoothnessId),
    controlRow("atmos.atmos_drift_range", kAtmosPage, kAtmosDriftRangeId),
    controlRow("atmos.atmos_jitter", kAtmosPage, kAtmosJitterId),
    controlRow("atmos.atmos_position", kAtmosPage, kAtmosPositionId),
    controlRow("atmos.atmos_position_spread", kAtmosPage, kAtmosPositionSpreadId),
    controlRow("atmos.atmos_pitch", kAtmosPage, kAtmosPitchId),
    controlRow("atmos.atmos_pitch_spread", kAtmosPage, kAtmosPitchSpreadId),
    menuRow("atmos.atmos_grain_envelope", kAtmosPage, kAtmosGrainEnvelopeId),

    // Page Aether
    controlRow("aether.aether_mix", kAetherPage, kAetherMixId),
    controlRow("aether.aether_size", kAetherPage, kAetherSizeId),
    controlRow("aether.aether_density", kAetherPage, kAetherDensityId),
    controlRow("aether.aether_decay", kAetherPage, kAetherDecayId),
    controlRow("aether.aether_freeze", kAetherPage, kAetherFreezeId),
    controlRow("aether.aether_dimensionality", kAetherPage, kAetherDimensionalityId),
    controlRow("aether.aether_damping", kAetherPage, kAetherDampingId),
    controlRow("aether.aether_pre_delay", kAetherPage, kAetherPreDelayId),
    controlRow("aether.aether_mod_depth", kAetherPage, kAetherModDepthId),
    controlRow("aether.aether_mod_smoothness", kAetherPage, kAetherModSmoothnessId),
    controlRow("aether.aether_shimmer_octave", kAetherPage, kAetherShimmerOctaveId),
    controlRow("aether.aether_shimmer_fifth", kAetherPage, kAetherShimmerFifthId),
    controlRow("aether.aether_bloom_send", kAetherPage, kAetherBloomSendId),
    controlRow("aether.aether_bloom_decay", kAetherPage, kAetherBloomDecayId),
    controlRow("aether.aether_spectral_diffusion", kAetherPage, kAetherSpectralDiffusionId),
    controlRow("aether.aether_size_breath", kAetherPage, kAetherSizeBreathDepthId),
    controlRow("aether.aether_tide_depth", kAetherPage, kAetherTideDepthId),
    controlRow("aether.aether_width", kAetherPage, kAetherWidthId),

    // Page FX
    controlRow("fx.fx_saturation", kFxPage, kFxSaturationId),
    controlRow("fx.fx_delay_mix", kFxPage, kFxDelayMixId),
    controlRow("fx.fx_delay_time", kFxPage, kFxDelayTimeId),
    controlRow("fx.fx_delay_spread", kFxPage, kFxDelaySpreadId),
    menuRow("fx.fx_delay_spread_direction", kFxPage, kFxDelaySpreadDirectionId),
    controlRow("fx.fx_delay_feedback", kFxPage, kFxDelayFeedbackId),
    controlRow("fx.fx_delay_tilt", kFxPage, kFxDelayTiltId),
    controlRow("fx.fx_delay_diffusion", kFxPage, kFxDelayDiffusionId),
    controlRow("fx.fx_delay_width", kFxPage, kFxDelayWidthId),
    controlRow("fx.fx_delay_sync", kFxPage, kFxDelaySyncId),
    menuRow("fx.fx_delay_sync_note", kFxPage, kFxDelaySyncNoteId),
    controlRow("fx.fx_spectral_freeze", kFxPage, kFxSpectralFreezeId),
    controlRow("fx.fx_stereo_width", kFxPage, kFxWidthId),
    controlRow("fx.fx_wander_depth", kFxPage, kFxWanderDepthId),
    controlRow("fx.fx_wander_rate", kFxPage, kFxWanderRateId),
    controlRow("fx.fx_azimuth_depth", kFxPage, kFxAzimuthDepthId),

    // Page Life/Env
    controlRow("life_env.life_spatial_depth", kLifeEnvPage, kLifeSpatialDepthId),
    controlRow("life_env.life_spatial_rate", kLifeEnvPage, kLifeSpatialRateId),
    controlRow("life_env.life_spatial_coupling", kLifeEnvPage, kLifeSpatialCouplingId),
    controlRow("life_env.life_spatial_growth", kLifeEnvPage, kLifeSpatialGrowthId),
    controlRow("life_env.life_voice_width", kLifeEnvPage, kLifeVoiceWidthId),
    menuRow("life_env.env_mode", kLifeEnvPage, kEnvModeId),
    controlRow("life_env.env_growth_duration", kLifeEnvPage, kEnvGrowthDurationId),
    controlRow("life_env.env_stage_one", kLifeEnvPage, kEnvStage0MsId),
    controlRow("life_env.env_stage_two", kLifeEnvPage, kEnvStage1MsId),
    controlRow("life_env.env_release", kLifeEnvPage, kEnvReleaseMsId),

    viewRow("editor.update_check", ElementType::Region, "", false,
            classKey(isUpdateCheckButton), "Check for Updates",
            "Checks online for a newer version of Seraphis."),
});

template <class T>
[[nodiscard]] bool isA(const VSTGUI::CView& view) {
    return dynamic_cast<const T*>(&view) != nullptr;
}

/// Everything but scrolling.
constexpr Presentation::CapabilitySet presentationCapabilitySet() noexcept {
    using Presentation::Capability;
    Presentation::CapabilitySet set;
    for (const Capability capability :
         {Capability::TabSelection, Capability::PanelExpansion, Capability::PopupControl, Capability::Highlighting,
          Capability::TooltipControl, Capability::StateInspection, Capability::StateRestoration,
          Capability::AsyncCompletion, Capability::EventNotifications}) {
        set.addCapability(capability);
    }
    return set;
}

}  // namespace

// ==============================================================================
// Class tests
// ==============================================================================

bool isCloudView(const VSTGUI::CView& view) { return isA<UI::CloudView>(view); }
bool isDrawer(const VSTGUI::CView& view) { return isA<UI::DrawerContainer>(view); }
bool isZoomMenu(const VSTGUI::CView& view) { return isA<Krate::Plugins::ZoomOptionMenu>(view); }
bool isUpdateCheckButton(const VSTGUI::CView& view) { return isA<Krate::Plugins::CheckForUpdatesButton>(view); }

const Presentation::ElementTable& presentationTable() noexcept {
    static constexpr Presentation::ElementTable kTable{.pluginId = "seraphis",
                                                       .schemaRevision = 2,
                                                       .capabilities = presentationCapabilitySet(),
                                                       .maxHighlights = 8,
                                                       .look = {},  // editor.uidesc has the default names
                                                       .rows = kPresentationRows,
                                                       .parameterTexts = kPresentationParameterTexts};
    return kTable;
}

}  // namespace Seraphis

#endif  // KRATE_PRESENTATION_API
