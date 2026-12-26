// ==============================================================================
// Seraphis - the element table and schema of the Presentation API (Krate Demo Phase 13, plan section 3.2)
// ==============================================================================
// The table is checked against the live editor by Seraphis_PresentationSchemaMatchesEditor and against the parameters
// of the controller by Seraphis_PresentationRelatedParameters.
//
// Order: the drawer, its seven tabs, then header, macros, cloud view, the drawer's own strip, the pages in the order of
// the tabs and the update button; inside an area as in editor.uidesc. The order is part of the committed listing.

#include "controller/presentation_schema.h"

#if KRATE_PRESENTATION_API

#include "controller/presentation_parameter_texts.h"
#include "plugin_ids.h"
#include "ui/edit_sub_controller.h"  // the session tags

#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace Seraphis {

namespace {

using Presentation::ActionType;
using Presentation::ElementType;

constexpr std::string_view kPresentationPluginId = "seraphis";
constexpr std::string_view kPresentationHighlightStyle = "demo_focus";
constexpr std::int64_t kMaxPresentationHighlights = 8;  // FR-009
constexpr std::string_view kTooltipSuffix = ".tooltip";
constexpr std::string_view kTooltipLabelSuffix = " tooltip";
constexpr std::string_view kDefaultPage = "page.cloud";

/// FR-017: added to the description of every element in kCoveredByOpenDrawer.
constexpr std::string_view kCoveredSentence =
    "The open drawer covers it: it cannot be shown while the drawer is open. Collapse the drawer first.";

/// The elements that the open drawer covers completely. Their labels also stand in the drawer's description.
constexpr std::array<std::string_view, 6> kCoveredByOpenDrawer{
    "macros.macro_gravity", "macros.macro_dissolve", "macros.macro_entropy",
    "cloud_view.edit_mode", "cloud_view.blend",      "cloud_view.tilt"};

// ==============================================================================
// Row builders
// ==============================================================================

/// Where the views of one area lie, and the element they belong to.
struct PresentationPlace {
    std::string_view parent;
    ViewPlace place;
};

constexpr PresentationPlace kSurface{.parent = "", .place = ViewPlace::Surface};
constexpr PresentationPlace kDrawerStrip{.parent = "", .place = ViewPlace::Drawer};
constexpr PresentationPlace kCloudPage{.parent = "page.cloud", .place = ViewPlace::Page0};
constexpr PresentationPlace kMorphPage{.parent = "page.morph", .place = ViewPlace::Page1};
constexpr PresentationPlace kBodyPage{.parent = "page.body", .place = ViewPlace::Page2};
constexpr PresentationPlace kAtmosPage{.parent = "page.atmos", .place = ViewPlace::Page3};
constexpr PresentationPlace kAetherPage{.parent = "page.aether", .place = ViewPlace::Page4};
constexpr PresentationPlace kFxPage{.parent = "page.fx", .place = ViewPlace::Page5};
constexpr PresentationPlace kLifeEnvPage{.parent = "page.life_env", .place = ViewPlace::Page6};

/// A view that stands for one parameter: label and description are the parameter's.
constexpr PresentationRow controlRow(std::string_view id, const PresentationPlace& place,
                                     Steinberg::Vst::ParamID parameter) {
    const auto tag = static_cast<std::int32_t>(parameter);
    return {.id = id,
            .type = ElementType::Control,
            .parent = place.parent,
            .label = "",
            .description = "",
            .parameter = tag,
            .segment = -1,
            .hasTooltip = true,
            .key = {.place = place.place, .kind = ViewKeyKind::ControlTag, .tag = tag, .type = ViewType::None}};
}

constexpr PresentationRow menuRow(std::string_view id, const PresentationPlace& place,
                                  Steinberg::Vst::ParamID parameter) {
    PresentationRow row = controlRow(id, place, parameter);
    row.type = ElementType::Popup;
    return row;
}

/// The header's second view of a page's switch. `note` is added to the parameter's description.
constexpr PresentationRow headerSwitchRow(std::string_view id, Steinberg::Vst::ParamID parameter,
                                          std::string_view note) {
    PresentationRow row = controlRow(id, kSurface, parameter);
    row.description = note;
    return row;
}

constexpr PresentationRow viewRow(std::string_view id, ElementType type, std::string_view parent, bool hasTooltip,
                                  const ViewKey& key, std::string_view label, std::string_view description) {
    return {.id = id,
            .type = type,
            .parent = parent,
            .label = label,
            .description = description,
            .parameter = -1,
            .segment = -1,
            .hasTooltip = hasTooltip,
            .key = key};
}

constexpr ViewKey sessionKey(ViewPlace place, std::int32_t tag) {
    return {.place = place, .kind = ViewKeyKind::SessionTag, .tag = tag, .type = ViewType::None};
}

constexpr ViewKey typeKey(ViewPlace place, ViewType type) {
    return {.place = place, .kind = ViewKeyKind::ViewType, .tag = -1, .type = type};
}

constexpr PresentationRow sessionRegionRow(std::string_view id, const PresentationPlace& place, std::int32_t tag,
                                           std::string_view label, std::string_view description) {
    return viewRow(id, ElementType::Region, place.parent, true, sessionKey(place.place, tag), label, description);
}

/// A tab is one segment of the strip, and the page of the same number.
constexpr PresentationRow tabRow(std::string_view id, int segment, std::string_view label,
                                 std::string_view description) {
    PresentationRow row = viewRow(id, ElementType::Tab, "drawer", false,
                                  sessionKey(ViewPlace::Drawer, UI::kTabBarTag), label, description);
    row.segment = segment;
    return row;
}

// ==============================================================================
// The table
// ==============================================================================

constexpr auto kPresentationRows = std::to_array<PresentationRow>({
    viewRow("drawer", ElementType::Panel, "", false, typeKey(ViewPlace::Drawer, ViewType::DrawerContainer), "Drawer",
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
    viewRow("header.zoom", ElementType::Region, "", true, typeKey(ViewPlace::Surface, ViewType::ZoomOptionMenu), "Zoom",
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
    viewRow("header.preset_browser", ElementType::Popup, "", false,
            sessionKey(ViewPlace::Surface, UI::kPresetButtonTag), "Preset Browser",
            "Finds and loads factory and user presets by category, and saves the current sound as a user preset."),

    // Macros
    controlRow("macros.macro_dream", kSurface, kMacroDreamId),
    controlRow("macros.macro_bloom", kSurface, kMacroBloomId),
    controlRow("macros.macro_gravity", kSurface, kMacroGravityId),
    controlRow("macros.macro_dissolve", kSurface, kMacroDissolveId),
    controlRow("macros.macro_entropy", kSurface, kMacroEntropyId),

    // Cloud view. The constellation's text follows the code where MANUAL.md differs: the frame is the newest voice's
    // (Processor::publishCloudFrame, step 3), and a silent partial is not drawn (CloudView::emit).
    viewRow("cloud_view.constellation", ElementType::Region, "", false,
            typeKey(ViewPlace::Surface, ViewType::CloudView), "Constellation",
            "The live picture of the sound: one point for each partial of the newest sounding voice. Left and right is "
            "its place in the stereo field, up and down its frequency, and the size of the point its level. It needs a "
            "sounding note: in silence it can be empty. Its lower part is covered while the drawer is open."),
    sessionRegionRow("cloud_view.edit_mode", kSurface, UI::kModeToggleTag, "EDIT",
                     "Switches the constellation between watching and editing. In Edit mode partials can be dragged to "
                     "another frequency, stereo position or level, and clicked to mute them."),
    sessionRegionRow("cloud_view.blend", kSurface, UI::kBlendTag, "Blend A to B",
                     "Blends the edited spectrum from the slot chosen with Edit slot toward the next one: from slot A "
                     "toward slot B while Edit slot is at A."),
    sessionRegionRow("cloud_view.tilt", kSurface, UI::kTiltTag, "Tilt dB/oct",
                     "Tilts the whole edited spectrum, in dB per octave: darker one way, brighter the other."),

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
            typeKey(ViewPlace::Surface, ViewType::UpdateCheckButton), "Check for Updates",
            "Checks online for a newer version of Seraphis."),
});

static_assert(kPresentationRows.size() == kNumPresentationRows);
static_assert(static_cast<std::size_t>(std::ranges::count(kPresentationRows, true, &PresentationRow::hasTooltip)) ==
              kNumPresentationTooltips);
static_assert(kNumPresentationRows + kNumPresentationTooltips == kNumPresentationElements);

/// PD3: the rows without a tooltip are spread over the table, so the tooltips have an index of their own.
constexpr std::array<std::uint16_t, kNumPresentationTooltips> kTooltipRows = [] {
    std::array<std::uint16_t, kNumPresentationTooltips> rows{};
    std::size_t next = 0;
    for (std::size_t row = 0; row < kPresentationRows.size(); ++row) {
        if (kPresentationRows[row].hasTooltip) {
            rows[next++] = static_cast<std::uint16_t>(row);
        }
    }
    return rows;
}();

// ==============================================================================
// Reading a row
// ==============================================================================

/// nullptr when the parameter has no text; the checks below prove that no row has such a parameter.
constexpr const PresentationParameterText* parameterText(std::int32_t parameter) noexcept {
    for (const PresentationParameterText& text : kPresentationParameterTexts) {
        if (text.parameter == parameter) {
            return &text;
        }
    }
    return nullptr;
}

constexpr std::string_view labelOf(const PresentationRow& row) noexcept {
    if (!row.label.empty()) {
        return row.label;
    }
    const PresentationParameterText* text = parameterText(row.parameter);
    return text == nullptr ? std::string_view{} : text->title;
}

/// The up to three parts of a description, "" = none: the parameter's text, the row's own, the covered sentence.
constexpr std::array<std::string_view, 3> descriptionParts(const PresentationRow& row) noexcept {
    const PresentationParameterText* text = parameterText(row.parameter);
    const bool covered = std::ranges::find(kCoveredByOpenDrawer, row.id) != kCoveredByOpenDrawer.end();
    return {text == nullptr ? std::string_view{} : text->description, row.description,
            covered ? kCoveredSentence : std::string_view{}};
}

std::string descriptionOf(const PresentationRow& row) {
    std::string description;
    for (const std::string_view part : descriptionParts(row)) {
        if (!description.empty() && !part.empty()) {
            description += ' ';
        }
        description += part;
    }
    return description;
}

// ==============================================================================
// Compile-time checks
// ==============================================================================

constexpr bool rowsAreUnique() {
    for (std::size_t i = 0; i < kPresentationRows.size(); ++i) {
        const PresentationRow& a = kPresentationRows[i];
        for (std::size_t j = i + 1; j < kPresentationRows.size(); ++j) {
            const PresentationRow& b = kPresentationRows[j];
            const bool sameView = a.key.place == b.key.place && a.key.kind == b.key.kind && a.key.tag == b.key.tag &&
                                  a.key.type == b.key.type && a.segment == b.segment;
            if (sameView || a.id == b.id) {
                return false;
            }
        }
    }
    return true;
}

/// The texts are ASCII, so their size is their length.
constexpr bool everyRowHasItsTexts() {
    return std::ranges::all_of(kPresentationRows, [](const PresentationRow& row) {
        std::size_t length = 0;
        for (const std::string_view part : descriptionParts(row)) {
            length += part.empty() ? 0 : part.size() + 1;  // with the space between two parts
        }
        const std::size_t label = labelOf(row).size();
        return (row.parameter == -1 || parameterText(row.parameter) != nullptr) && label > 0 &&
               label + kTooltipLabelSuffix.size() <= Presentation::PresentationLimits::kMaxLabelLength && length > 0 &&
               length <= Presentation::PresentationLimits::kMaxDescriptionLength;
    });
}

constexpr bool coveredElementsExist() {
    return std::ranges::all_of(kCoveredByOpenDrawer, [](std::string_view id) {
        return std::ranges::any_of(kPresentationRows, [id](const PresentationRow& row) {
            return row.id == id && row.key.place == ViewPlace::Surface;
        });
    });
}

static_assert(rowsAreUnique());
static_assert(everyRowHasItsTexts());
static_assert(coveredElementsExist());

// ==============================================================================
// Building the schema
// ==============================================================================

/// FR-011 to FR-016: the actions are a function of the type.
std::vector<ActionType> actionsOf(ElementType type) {
    switch (type) {
    case ElementType::Panel:
        return {ActionType::Expand, ActionType::Collapse, ActionType::Highlight, ActionType::ClearHighlight};
    case ElementType::Tab:
        return {ActionType::Select, ActionType::Highlight, ActionType::ClearHighlight};
    case ElementType::Popup:
        return {ActionType::Open, ActionType::Close, ActionType::Highlight, ActionType::ClearHighlight};
    case ElementType::Control:
    case ElementType::Region:
        return {ActionType::Highlight, ActionType::ClearHighlight};
    case ElementType::Tooltip:
        return {ActionType::ShowTooltip, ActionType::HideTooltip};
    case ElementType::Section:
    case ElementType::ScrollContainer:
        break;  // Seraphis has none
    }
    return {};
}

/// FR-009: everything but scrolling.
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

Presentation::ElementDefinition rowElement(const PresentationRow& row) {
    Presentation::ElementDefinition element;
    element.elementId = row.id;
    element.type = row.type;
    element.label = labelOf(row);
    element.description = descriptionOf(row);
    if (!row.parent.empty()) {
        element.parent = std::string(row.parent);
    }
    element.actions = actionsOf(row.type);
    if (const PresentationParameterText* text = parameterText(row.parameter); text != nullptr) {
        element.relatedParameters.emplace_back(text->semanticId);
    }
    if (row.type == ElementType::Tab) {
        element.defaultState =
            Presentation::ElementDefault{.selected = row.id == kDefaultPage, .expanded = std::nullopt};
    } else if (row.type == ElementType::Panel) {
        element.defaultState = Presentation::ElementDefault{.selected = std::nullopt, .expanded = false};
    }
    return element;
}

/// FR-016, FR-017.
Presentation::ElementDefinition tooltipElement(const PresentationRow& parent) {
    const std::string parentLabel(labelOf(parent));
    Presentation::ElementDefinition element;
    element.elementId = std::string(parent.id) + std::string(kTooltipSuffix);
    element.type = ElementType::Tooltip;
    element.label = parentLabel + std::string(kTooltipLabelSuffix);
    element.description = "Shows the editor's own help text for " + parentLabel + ".";
    element.parent = std::string(parent.id);
    element.actions = actionsOf(ElementType::Tooltip);
    return element;
}

}  // namespace

std::span<const PresentationRow> presentationRows() noexcept { return kPresentationRows; }

std::span<const std::uint16_t> tooltipRows() noexcept { return kTooltipRows; }

std::size_t rowOfElement(std::size_t element) noexcept {
    return element < kNumPresentationRows ? element : kTooltipRows[element - kNumPresentationRows];
}

std::optional<std::size_t> findPresentationElement(std::string_view id) noexcept {
    const bool isTooltip = id.ends_with(kTooltipSuffix);
    if (isTooltip) {
        id.remove_suffix(kTooltipSuffix.size());
    }
    const auto found = std::ranges::find(kPresentationRows, id, &PresentationRow::id);
    if (found == kPresentationRows.end()) {
        return std::nullopt;
    }
    const auto row = static_cast<std::size_t>(found - kPresentationRows.begin());
    if (!isTooltip) {
        return row;
    }
    if (!found->hasTooltip) {
        return std::nullopt;
    }
    const auto tooltip = std::ranges::lower_bound(kTooltipRows, row);
    return kNumPresentationRows + static_cast<std::size_t>(tooltip - kTooltipRows.begin());
}

Presentation::PresentationSchema buildPresentationSchema(std::int64_t generation) {
    Presentation::PresentationSchema schema;
    schema.pluginId = kPresentationPluginId;
    schema.schemaRevision = kPresentationSchemaRevision;
    schema.schemaGeneration = generation;
    schema.elements.reserve(kNumPresentationElements);
    for (const PresentationRow& row : kPresentationRows) {
        schema.elements.push_back(rowElement(row));
    }
    for (const std::uint16_t row : kTooltipRows) {
        schema.elements.push_back(tooltipElement(kPresentationRows[row]));
    }
    // The union over the elements, in the contract's order.
    schema.actionTypes = {ActionType::Select,         ActionType::Open,        ActionType::Close,
                          ActionType::Expand,         ActionType::Collapse,    ActionType::Highlight,
                          ActionType::ClearHighlight, ActionType::ShowTooltip, ActionType::HideTooltip};
    schema.capabilities = presentationCapabilitySet();
    schema.highlightStyles.emplace_back(kPresentationHighlightStyle);
    return schema;
}

Presentation::PresentationCapabilities presentationCapabilities() {
    using Presentation::PresentationOperation;
    Presentation::PresentationCapabilities report;
    report.pluginId = kPresentationPluginId;
    report.capabilities = presentationCapabilitySet();
    report.highlightStyles.emplace_back(kPresentationHighlightStyle);
    report.maxHighlights = kMaxPresentationHighlights;
    report.editorIndependentOperations = {
        PresentationOperation::NegotiatePresentationVersion, PresentationOperation::GetPresentationCapabilities,
        PresentationOperation::GetLifecycleStatus,           PresentationOperation::GetPresentationSchema,
        PresentationOperation::GetOperationStatus,           PresentationOperation::CancelOperation};
    return report;
}

}  // namespace Seraphis

#endif  // KRATE_PRESENTATION_API
