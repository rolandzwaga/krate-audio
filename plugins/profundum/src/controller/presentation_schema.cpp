// ==============================================================================
// Profundum - the element table and schema of the Presentation API (Krate Demo Phase 11, plan section 3.2)
// ==============================================================================
// The table is checked against the live editor by Profundum_PresentationSchemaMatchesEditor and against
// plugins/profundum/demo/metadata.json by Profundum_PresentationRelatedParameters.
//
// Order: tabs, sections, then every control, popup and region in the order of editor.uidesc. The order is part of the
// committed listing. The "Held at A" label is not an element (DS4).

#include "controller/presentation_schema.h"

#if KRATE_PRESENTATION_API

#include "controller/presentation_parameter_texts.h"
#include "plugin_ids.h"
#include "ui/panel_sub_controller.h"  // the session tags

#include <algorithm>
#include <string>
#include <vector>

namespace Profundum {

namespace {

using Presentation::ActionType;
using Presentation::ElementType;

constexpr std::string_view kPresentationPluginId = "profundum";
constexpr std::string_view kPresentationHighlightStyle = "demo_focus";
constexpr std::int64_t kMaxPresentationHighlights = 8;  // DS10
constexpr std::string_view kTooltipSuffix = ".tooltip";
constexpr std::string_view kTooltipLabelSuffix = " tooltip";

constexpr std::array<std::int32_t, 7> kNoParameters{-1, -1, -1, -1, -1, -1, -1};

// ==============================================================================
// Row builders
// ==============================================================================

/// Where the views of one area are: the element they belong to and the label of the container that holds them.
struct PresentationArea {
    std::string_view parent;
    std::string_view anchor;
};

constexpr PresentationArea kHeaderArea{.parent = "section.header", .anchor = "header"};
constexpr PresentationArea kTheMassArea{.parent = "section.the_mass", .anchor = "mass-group"};
constexpr PresentationArea kTheAnchorArea{.parent = "section.the_anchor", .anchor = "anchor-group"};
constexpr PresentationArea kBassMorphArea{.parent = "section.bass_morph", .anchor = "morph-band"};
constexpr PresentationArea kAdvancedArea{.parent = "page.advanced", .anchor = "page-advanced"};
constexpr PresentationArea kCoreSpectrumArea{.parent = "section.core_spectrum", .anchor = "section-core-spectrum"};
constexpr PresentationArea kExcitationFoldArea{.parent = "section.excitation_fold",
                                               .anchor = "section-excitation-fold"};
constexpr PresentationArea kShapeCharacterArea{.parent = "section.shape_character",
                                               .anchor = "section-shape-character"};
constexpr PresentationArea kMassArea{.parent = "section.mass", .anchor = "section-mass"};
constexpr PresentationArea kSubAnchorArea{.parent = "section.sub_anchor", .anchor = "section-sub-anchor"};
constexpr PresentationArea kStereoOutputArea{.parent = "section.stereo_output", .anchor = "section-stereo-output"};
constexpr PresentationArea kPitchEnvelopesArea{.parent = "section.pitch_envelopes",
                                               .anchor = "section-pitch-envelopes"};
constexpr PresentationArea kMorphBehaviourArea{.parent = "section.morph_behaviour",
                                               .anchor = "section-morph-behaviour"};
constexpr PresentationArea kMotionArea{.parent = "section.motion", .anchor = "tab-modulation"};
constexpr PresentationArea kMorphModulationArea{.parent = "section.morph_modulation", .anchor = "tab-modulation"};
constexpr PresentationArea kSettingsArea{.parent = "page.settings", .anchor = "tab-settings"};

constexpr ViewKey kPageStrip{.anchor = "header",
                             .kind = ViewKeyKind::SessionTag,
                             .tag = UI::kPageStripTag,
                             .name = "",
                             .viewClass = ViewClass::SegmentButton};
constexpr ViewKey kTabStrip{.anchor = "page-advanced",
                            .kind = ViewKeyKind::SessionTag,
                            .tag = UI::kTabStripTag,
                            .name = "",
                            .viewClass = ViewClass::SegmentButton};

constexpr PresentationRow tabRow(std::string_view id, std::string_view label, std::string_view parent, bool selected,
                                 const ViewKey& strip, std::uint8_t segment, std::string_view description) {
    return {.id = id,
            .type = ElementType::Tab,
            .parent = parent,
            .label = label,
            .description = description,
            .parameters = kNoParameters,
            .defaultSelected = selected,
            .rectSource = RectSource::StripSegment,
            .segment = segment,
            .key = strip};
}

constexpr PresentationRow sectionRow(std::string_view id, std::string_view label, std::string_view parent,
                                     std::string_view anchor, std::string_view container,
                                     std::string_view description) {
    return {.id = id,
            .type = ElementType::Section,
            .parent = parent,
            .label = label,
            .description = description,
            .parameters = kNoParameters,
            .defaultSelected = std::nullopt,
            .rectSource = RectSource::OwnView,
            .segment = 0,
            .key = {.anchor = anchor,
                    .kind = ViewKeyKind::Label,
                    .tag = -1,
                    .name = container,
                    .viewClass = ViewClass::Container}};
}

/// A section without a container of its own (DS9): its key matches nothing and is not used.
constexpr PresentationRow unionRow(std::string_view id, std::string_view label, std::string_view parent,
                                   std::string_view description) {
    PresentationRow row = sectionRow(id, label, parent, "", "", description);
    row.rectSource = RectSource::UnionOfChildren;
    return row;
}

/// A view that stands for one parameter: label and description are the parameter's.
constexpr PresentationRow controlRow(std::string_view id, const PresentationArea& area,
                                     Steinberg::Vst::ParamID parameter, ViewClass viewClass) {
    const auto tag = static_cast<std::int32_t>(parameter);
    return {.id = id,
            .type = ElementType::Control,
            .parent = area.parent,
            .label = "",
            .description = "",
            .parameters = {tag, -1, -1, -1, -1, -1, -1},
            .defaultSelected = std::nullopt,
            .rectSource = RectSource::OwnView,
            .segment = 0,
            .key = {.anchor = area.anchor,
                    .kind = ViewKeyKind::ControlTag,
                    .tag = tag,
                    .name = "",
                    .viewClass = viewClass}};
}

constexpr PresentationRow menuRow(std::string_view id, const PresentationArea& area,
                                  Steinberg::Vst::ParamID parameter) {
    PresentationRow row = controlRow(id, area, parameter, ViewClass::OptionMenu);
    row.type = ElementType::Popup;
    return row;
}

constexpr PresentationRow readoutRow(std::string_view id, const PresentationArea& area,
                                     Steinberg::Vst::ParamID parameter, std::string_view label,
                                     std::string_view description) {
    PresentationRow row = controlRow(id, area, parameter, ViewClass::ParamDisplay);
    row.label = label;
    row.description = description;
    return row;
}

constexpr PresentationRow regionRow(std::string_view id, const PresentationArea& area, const ViewKey& key,
                                    std::string_view label, std::string_view description) {
    return {.id = id,
            .type = ElementType::Region,
            .parent = area.parent,
            .label = label,
            .description = description,
            .parameters = kNoParameters,
            .defaultSelected = std::nullopt,
            .rectSource = RectSource::OwnView,
            .segment = 0,
            .key = key};
}

constexpr PresentationRow sessionRegionRow(std::string_view id, const PresentationArea& area, std::int32_t tag,
                                           ViewClass viewClass, std::string_view label,
                                           std::string_view description) {
    return regionRow(id, area,
                     {.anchor = area.anchor,
                      .kind = ViewKeyKind::SessionTag,
                      .tag = tag,
                      .name = "",
                      .viewClass = viewClass},
                     label, description);
}

constexpr PresentationRow customRegionRow(std::string_view id, const PresentationArea& area,
                                          std::string_view customView, ViewClass viewClass, std::string_view label,
                                          std::string_view description) {
    return regionRow(id, area,
                     {.anchor = area.anchor,
                      .kind = ViewKeyKind::CustomView,
                      .tag = -1,
                      .name = customView,
                      .viewClass = viewClass},
                     label, description);
}

/// The PRESETS button: a popup without a parameter.
constexpr PresentationRow presetBrowserRow() {
    PresentationRow row =
        customRegionRow("header.preset_browser", kHeaderArea, "PresetBrowserButton", ViewClass::CustomView,
                        "Preset Browser",
                        "Finds and loads factory and user presets by category, and saves the current sound as a user "
                        "preset.");
    row.type = ElementType::Popup;
    return row;
}

/// The drawing of the amp envelope stands for all seven of its parameters.
constexpr PresentationRow envelopeDisplayRow() {
    PresentationRow row =
        controlRow("pitch_envelopes.amp_envelope_display", kPitchEnvelopesArea, kAmpAttackId, ViewClass::AdsrDisplay);
    row.label = "Amp Envelope";
    row.description =
        "Draws the amp envelope with its three curves. Drag its points to set Attack, Decay, Sustain and Release.";
    row.parameters = {kAmpAttackId,      kAmpDecayId,      kAmpSustainId,     kAmpReleaseId,
                      kAmpAttackCurveId, kAmpDecayCurveId, kAmpReleaseCurveId};
    return row;
}

// ==============================================================================
// The table
// ==============================================================================

constexpr auto kPresentationRows = std::to_array<PresentationRow>({
    // The five tabs: each is one segment of a strip.
    tabRow("page.main", "MAIN", "", true, kPageStrip, 0,
           "The playing surface: THE MASS (the live harmonic display, six large knobs and the macros), THE ANCHOR "
           "and BASS MORPH. The header above it, with Voice Mode and the GLIDE knob, is shown on every page."),
    tabRow("page.advanced", "ADVANCED", "", false, kPageStrip, 1,
           "Every parameter, in three tabs: SECTIONS, MODULATION and SETTINGS. Its parameters are listed by those "
           "tabs."),
    tabRow("page.sections", "SECTIONS", "page.advanced", true, kTabStrip, 0,
           "The SECTIONS tab of the Advanced page: Core Spectrum, Excitation & Fold, Shape & Character, Mass, Sub "
           "Anchor, Stereo & Output, Pitch & Envelopes and Morph Behaviour."),
    tabRow("page.modulation", "MODULATION", "page.advanced", false, kTabStrip, 1,
           "The MODULATION tab of the Advanced page: the Motion source in full (SOURCE, CYCLE and ENV & DRIFT) and "
           "the nine Morph Modulation controls."),
    tabRow("page.settings", "SETTINGS", "page.advanced", false, kTabStrip, 2,
           "The SETTINGS tab of the Advanced page: the second zoom selector and a note about the harmonic displays. "
           "It holds no parameter."),

    // The 14 sections
    sectionRow("section.header", "Header", "", "", "header",
               "Shown on every page: Voice Mode, the GLIDE knob, the PRESETS button, the MAIN / ADVANCED page switch "
               "and the zoom selector."),
    sectionRow("section.the_mass", "The Mass", "page.main", "page-main", "mass-group",
               "The main playing controls: the live harmonic display, six large knobs, three macros and the Motion "
               "Source."),
    sectionRow("section.the_anchor", "The Anchor", "page.main", "morph-anchor", "anchor-group",
               "The stable sub tone under the Mass: how loud it is, its waveform and how it takes part in the morph."),
    sectionRow("section.bass_morph", "Bass Morph", "page.main", "morph-anchor", "morph-band",
               "Two complete sounds, endpoint A and endpoint B, and the travel between them. Name, compare, copy and "
               "edit the endpoints here, and let a source move the morph."),
    sectionRow("section.core_spectrum", "Core Spectrum", "page.sections", "tab-sections", "section-core-spectrum",
               "The harmonic recipe of the Mass: how its harmonics are balanced, stretched and turned, with a "
               "display of the result."),
    sectionRow("section.excitation_fold", "Excitation & Fold", "page.sections", "tab-sections",
               "section-excitation-fold",
               "Adds grit and new harmonics: how hard the excitation is driven, how much of it is heard, and how far "
               "the waveform is folded."),
    sectionRow("section.shape_character", "Shape & Character", "page.sections", "tab-sections",
               "section-shape-character",
               "The curve of the shaping stage, and the Character colouring stage with its type, amount and tone."),
    sectionRow("section.mass", "Mass", "page.sections", "tab-sections", "section-mass",
               "How each note hits: the level of its start and of the body that follows, in the dynamics stage that "
               "the Mass knob also drives."),
    sectionRow("section.sub_anchor", "Sub Anchor", "page.sections", "tab-sections", "section-sub-anchor",
               "The Anchor in full: its waveform and level, how it tracks the note, the Punch and Ghost settings, "
               "its feed into the fold and its part in the morph."),
    sectionRow("section.stereo_output", "Stereo & Output", "page.sections", "tab-sections", "section-stereo-output",
               "How wide the sound is, from which frequency upward and how the width moves, and the output: its "
               "gain, its ceiling and the number of voices."),
    sectionRow("section.pitch_envelopes", "Pitch & Envelopes", "page.sections", "tab-sections",
               "section-pitch-envelopes",
               "The pitch drop at the start of a note, the amp envelope, and how notes follow each other: priority, "
               "legato, glide, memory and retrigger."),
    sectionRow("section.morph_behaviour", "Morph Behaviour", "page.sections", "tab-sections", "section-morph-behaviour",
               "How the morph behaves: the Anchor's part in it and how quickly the sound follows, with the Compare "
               "and Copy controls of Bass Morph again."),
    unionRow("section.motion", "Motion", "page.modulation",
             "One modulation source per voice, aimed at one target: an envelope, a repeating cycle or a random "
             "drift, with its amount, timing and polarity."),
    unionRow("section.morph_modulation", "Morph Modulation", "page.modulation",
             "What moves the morph by itself and how far: the source, its amount, and the settings of the morph "
             "envelope and the morph cycle."),

    // Controls, popups and regions, in the order of the editor description
    controlRow("header.global_voice_mode", kHeaderArea, kVoiceModeId, ViewClass::SegmentButton),
    controlRow("header.note_portamento", kHeaderArea, kNotePortamentoId, ViewClass::ArcKnob),
    readoutRow("header.note_portamento_readout", kHeaderArea, kNotePortamentoId, "GLIDE Readout",
               "Shows the glide time that the GLIDE knob sets. Its unit follows Glide Mode."),
    sessionRegionRow("header.page_switch", kHeaderArea, UI::kPageStripTag, ViewClass::SegmentButton, "Page Switch",
                     "Switches the editor between the Main page and the Advanced page."),
    customRegionRow("header.zoom", kHeaderArea, "ZoomSegments", ViewClass::SegmentButton, "Zoom",
                    "Makes the whole editor larger or smaller. The choice is remembered on this computer, not saved "
                    "with the project."),
    presetBrowserRow(),

    customRegionRow("the_mass.harmonic_display", kTheMassArea, "HarmonicBarView", ViewClass::CustomView,
                    "Harmonic Display",
                    "Shows the measured harmonics of the sound you hear, with the Anchor in its own lane."),
    controlRow("the_mass.core_depth", kTheMassArea, kCoreDepthId, ViewClass::OffsetRingKnob),
    controlRow("the_mass.core_body", kTheMassArea, kCoreBodyId, ViewClass::OffsetRingKnob),
    controlRow("the_mass.core_edge", kTheMassArea, kCoreEdgeId, ViewClass::OffsetRingKnob),
    controlRow("the_mass.fold_amount", kTheMassArea, kFoldAmountId, ViewClass::OffsetRingKnob),
    controlRow("the_mass.macro_mass", kTheMassArea, kMassId, ViewClass::ArcKnob),
    controlRow("the_mass.drop_amount", kTheMassArea, kDropAmountId, ViewClass::ArcKnob),
    controlRow("the_mass.macro_weight", kTheMassArea, kMacroWeightId, ViewClass::ArcKnob),
    controlRow("the_mass.macro_dark_bright", kTheMassArea, kMacroDarkBrightId, ViewClass::BipolarSlider),
    controlRow("the_mass.macro_clean_violent", kTheMassArea, kMacroCleanViolentId, ViewClass::BipolarSlider),
    controlRow("the_mass.motion_source", kTheMassArea, kMotionSourceId, ViewClass::SegmentButton),

    controlRow("the_anchor.anchor_level", kTheAnchorArea, kAnchorLevelId, ViewClass::OffsetRingKnob),
    menuRow("the_anchor.anchor_waveform", kTheAnchorArea, kAnchorWaveformId),
    controlRow("the_anchor.morph_anchor_mode", kTheAnchorArea, kMorphAnchorModeId, ViewClass::SegmentButton),

    sessionRegionRow("bass_morph.endpoint_name_a", kBassMorphArea, UI::kNameATag, ViewClass::TextEdit,
                     "Endpoint A Name",
                     "The name of endpoint A. It can be edited and is saved with the preset."),
    sessionRegionRow("bass_morph.endpoint_name_b", kBassMorphArea, UI::kNameBTag, ViewClass::TextEdit,
                     "Endpoint B Name",
                     "The name of endpoint B. It can be edited and is saved with the preset."),
    sessionRegionRow("bass_morph.endpoint_caption_a", kBassMorphArea, UI::kCaptionATag, ViewClass::TextLabel,
                     "Endpoint A Caption",
                     "Describes how endpoint A sounds in three words: its shape, colour and force. It follows the "
                     "endpoint's settings and is never stored."),
    sessionRegionRow("bass_morph.endpoint_caption_b", kBassMorphArea, UI::kCaptionBTag, ViewClass::TextLabel,
                     "Endpoint B Caption",
                     "Describes how endpoint B sounds in three words: its shape, colour and force. It follows the "
                     "endpoint's settings and is never stored."),
    controlRow("bass_morph.macro_morph_position", kBassMorphArea, kMorphPositionId, ViewClass::MorphIndicatorSlider),
    readoutRow("bass_morph.macro_morph_position_readout", kBassMorphArea, kMorphPositionId, "Morph Position Readout",
               "Shows Morph Position as it is set, from 0 % for endpoint A to 100 % for endpoint B."),
    sessionRegionRow("bass_morph.compare", kBassMorphArea, UI::kCompareMainTag, ViewClass::SegmentButton, "Compare",
                     "Plays endpoint A alone, the morph, or endpoint B alone. Choosing A or B also switches Edit "
                     "Target to that side."),
    sessionRegionRow("bass_morph.copy_a_to_b", kBassMorphArea, UI::kCopyAToBMainTag, ViewClass::TextButton,
                     "Copy A \xE2\x86\x92 B",
                     "Copies endpoint A's sound onto endpoint B. The name is not copied."),
    sessionRegionRow("bass_morph.copy_b_to_a", kBassMorphArea, UI::kCopyBToAMainTag, ViewClass::TextButton,
                     "Copy B \xE2\x86\x92 A",
                     "Copies endpoint B's sound onto endpoint A. The name is not copied."),
    controlRow("bass_morph.morph_edit_target", kBassMorphArea, kMorphEditTargetId, ViewClass::SegmentButton),
    menuRow("bass_morph.morph_mod_source", kBassMorphArea, kMorphModSourceId),
    controlRow("bass_morph.morph_mod_amount", kBassMorphArea, kMorphModAmountId, ViewClass::ArcKnob),
    readoutRow("bass_morph.morph_mod_amount_readout", kBassMorphArea, kMorphModAmountId, "Morph Mod Amount Readout",
               "Shows how far and in which direction the source moves the morph, as Morph Mod Amount is set."),

    sessionRegionRow("advanced.tab_switch", kAdvancedArea, UI::kTabStripTag, ViewClass::SegmentButton, "Advanced Tabs",
                     "Switches the Advanced page between its SECTIONS, MODULATION and SETTINGS tabs."),

    customRegionRow("core_spectrum.harmonic_display", kCoreSpectrumArea, "HarmonicBarView", ViewClass::CustomView,
                    "Harmonic Display",
                    "Shows the measured harmonics of the sounding note after Fold and Character and before the amp "
                    "envelope, with the morph, the macros and Motion included."),
    controlRow("core_spectrum.core_depth", kCoreSpectrumArea, kCoreDepthId, ViewClass::OffsetRingKnob),
    controlRow("core_spectrum.core_body", kCoreSpectrumArea, kCoreBodyId, ViewClass::OffsetRingKnob),
    controlRow("core_spectrum.core_body_curvature", kCoreSpectrumArea, kCoreBodyCurvatureId, ViewClass::ArcKnob),
    controlRow("core_spectrum.core_body_emphasis", kCoreSpectrumArea, kCoreBodyEmphasisId, ViewClass::ArcKnob),
    controlRow("core_spectrum.core_edge", kCoreSpectrumArea, kCoreEdgeId, ViewClass::OffsetRingKnob),
    controlRow("core_spectrum.core_shift", kCoreSpectrumArea, kCoreShiftId, ViewClass::BipolarSlider),
    controlRow("core_spectrum.core_stiffness", kCoreSpectrumArea, kCoreStiffnessId, ViewClass::ArcKnob),
    controlRow("core_spectrum.core_phase", kCoreSpectrumArea, kCorePhaseId, ViewClass::ArcKnob),
    controlRow("core_spectrum.fold_amount", kCoreSpectrumArea, kFoldAmountId, ViewClass::OffsetRingKnob),
    controlRow("core_spectrum.macro_tight_loose", kCoreSpectrumArea, kMacroTightLooseId, ViewClass::BipolarSlider),

    controlRow("excitation_fold.core_excitation_drive", kExcitationFoldArea, kCoreExcitationDriveId,
               ViewClass::OffsetRingKnob),
    controlRow("excitation_fold.core_excitation_mix", kExcitationFoldArea, kCoreExcitationMixId,
               ViewClass::OffsetRingKnob),
    controlRow("excitation_fold.core_excitation_asymmetry", kExcitationFoldArea, kCoreExcitationAsymmetryId,
               ViewClass::ArcKnob),
    controlRow("excitation_fold.fold_amount", kExcitationFoldArea, kFoldAmountId, ViewClass::OffsetRingKnob),

    controlRow("shape_character.fold_shape", kShapeCharacterArea, kFoldShapeId, ViewClass::ArcKnob),
    menuRow("shape_character.character_type", kShapeCharacterArea, kCharacterId),
    controlRow("shape_character.character_amount", kShapeCharacterArea, kCharacterAmountId, ViewClass::OffsetRingKnob),
    controlRow("shape_character.character_tone", kShapeCharacterArea, kCharacterToneId, ViewClass::OffsetRingKnob),

    controlRow("mass.dynamics_transient_attack", kMassArea, kDynamicsTransientAttackId, ViewClass::OffsetRingKnob),
    controlRow("mass.dynamics_transient_sustain", kMassArea, kDynamicsTransientSustainId, ViewClass::ArcKnob),

    menuRow("sub_anchor.anchor_waveform", kSubAnchorArea, kAnchorWaveformId),
    controlRow("sub_anchor.anchor_level", kSubAnchorArea, kAnchorLevelId, ViewClass::OffsetRingKnob),
    controlRow("sub_anchor.anchor_fold_feed", kSubAnchorArea, kAnchorFoldFeedId, ViewClass::ArcKnob),
    controlRow("sub_anchor.anchor_mode", kSubAnchorArea, kAnchorModeId, ViewClass::SegmentButton),
    controlRow("sub_anchor.anchor_punch_boost", kSubAnchorArea, kAnchorPunchBoostId, ViewClass::ArcKnob),
    controlRow("sub_anchor.anchor_punch_time", kSubAnchorArea, kAnchorPunchTimeId, ViewClass::ArcKnob),
    controlRow("sub_anchor.anchor_ghost_time", kSubAnchorArea, kAnchorGhostTimeId, ViewClass::ArcKnob),
    controlRow("sub_anchor.morph_anchor_mode", kSubAnchorArea, kMorphAnchorModeId, ViewClass::SegmentButton),

    controlRow("stereo_output.field_image_mode", kStereoOutputArea, kFieldImageModeId, ViewClass::SegmentButton),
    customRegionRow("stereo_output.spread_curve", kStereoOutputArea, "SpreadCurveView", ViewClass::CustomView,
                    "Spread Curve",
                    "Shows how wide each frequency is for the endpoint being edited, from mono to fully wide. Field "
                    "Motion is not drawn."),
    controlRow("stereo_output.field_spread", kStereoOutputArea, kFieldSpreadId, ViewClass::ArcKnob),
    controlRow("stereo_output.field_gravity", kStereoOutputArea, kFieldGravityId, ViewClass::ArcKnob),
    controlRow("stereo_output.field_crossover", kStereoOutputArea, kFieldCrossoverId, ViewClass::ArcKnob),
    controlRow("stereo_output.field_curve", kStereoOutputArea, kFieldCurveId, ViewClass::ArcKnob),
    controlRow("stereo_output.field_motion_depth", kStereoOutputArea, kFieldMotionDepthId, ViewClass::ArcKnob),
    controlRow("stereo_output.field_motion_rate", kStereoOutputArea, kFieldMotionRateId, ViewClass::ArcKnob),
    controlRow("stereo_output.field_motion_source", kStereoOutputArea, kFieldMotionSourceId, ViewClass::SegmentButton),
    controlRow("stereo_output.field_sync", kStereoOutputArea, kFieldSyncId, ViewClass::SegmentButton),
    menuRow("stereo_output.field_sync_rate", kStereoOutputArea, kFieldSyncRateId),
    controlRow("stereo_output.global_output_gain", kStereoOutputArea, kOutputGainId, ViewClass::ArcKnob),
    menuRow("stereo_output.global_polyphony", kStereoOutputArea, kPolyphonyId),
    controlRow("stereo_output.global_output_ceiling", kStereoOutputArea, kOutputCeilingId, ViewClass::ArcKnob),

    controlRow("pitch_envelopes.drop_amount", kPitchEnvelopesArea, kDropAmountId, ViewClass::ArcKnob),
    controlRow("pitch_envelopes.drop_time", kPitchEnvelopesArea, kDropTimeId, ViewClass::ArcKnob),
    controlRow("pitch_envelopes.drop_shape", kPitchEnvelopesArea, kDropShapeId, ViewClass::ArcKnob),
    controlRow("pitch_envelopes.drop_rebound", kPitchEnvelopesArea, kDropReboundId, ViewClass::ArcKnob),
    envelopeDisplayRow(),
    controlRow("pitch_envelopes.amp_attack", kPitchEnvelopesArea, kAmpAttackId, ViewClass::OffsetRingKnob),
    controlRow("pitch_envelopes.amp_decay", kPitchEnvelopesArea, kAmpDecayId, ViewClass::OffsetRingKnob),
    controlRow("pitch_envelopes.amp_sustain", kPitchEnvelopesArea, kAmpSustainId, ViewClass::ArcKnob),
    controlRow("pitch_envelopes.amp_release", kPitchEnvelopesArea, kAmpReleaseId, ViewClass::OffsetRingKnob),
    controlRow("pitch_envelopes.amp_attack_curve", kPitchEnvelopesArea, kAmpAttackCurveId, ViewClass::ArcKnob),
    controlRow("pitch_envelopes.amp_decay_curve", kPitchEnvelopesArea, kAmpDecayCurveId, ViewClass::ArcKnob),
    controlRow("pitch_envelopes.amp_release_curve", kPitchEnvelopesArea, kAmpReleaseCurveId, ViewClass::ArcKnob),
    controlRow("pitch_envelopes.note_pitch_bend_range", kPitchEnvelopesArea, kNotePitchBendRangeId, ViewClass::ArcKnob),
    controlRow("pitch_envelopes.note_mono_priority", kPitchEnvelopesArea, kNoteMonoPriorityId,
               ViewClass::SegmentButton),
    controlRow("pitch_envelopes.note_legato", kPitchEnvelopesArea, kNoteLegatoId, ViewClass::SegmentButton),
    controlRow("pitch_envelopes.note_portamento", kPitchEnvelopesArea, kNotePortamentoId, ViewClass::ArcKnob),
    controlRow("pitch_envelopes.note_portamento_mode", kPitchEnvelopesArea, kNotePortamentoModeId,
               ViewClass::SegmentButton),
    controlRow("pitch_envelopes.note_glide_mode", kPitchEnvelopesArea, kNoteGlideModeId, ViewClass::SegmentButton),
    menuRow("pitch_envelopes.note_memory", kPitchEnvelopesArea, kNoteMemoryId),
    controlRow("pitch_envelopes.note_retrigger", kPitchEnvelopesArea, kNoteRetriggerId, ViewClass::SegmentButton),

    controlRow("morph_behaviour.morph_anchor_mode", kMorphBehaviourArea, kMorphAnchorModeId, ViewClass::SegmentButton),
    sessionRegionRow("morph_behaviour.compare", kMorphBehaviourArea, UI::kCompareAdvancedTag, ViewClass::SegmentButton,
                     "Compare",
                     "Plays endpoint A alone, the morph, or endpoint B alone. Choosing A or B also switches Edit "
                     "Target to that side."),
    controlRow("morph_behaviour.morph_ramp_time", kMorphBehaviourArea, kMorphRampTimeId, ViewClass::ArcKnob),
    sessionRegionRow("morph_behaviour.copy_a_to_b", kMorphBehaviourArea, UI::kCopyAToBAdvancedTag,
                     ViewClass::TextButton,
                     "Copy A \xE2\x86\x92 B",
                     "Copies endpoint A's sound onto endpoint B. The name is not copied."),
    sessionRegionRow("morph_behaviour.copy_b_to_a", kMorphBehaviourArea, UI::kCopyBToAAdvancedTag,
                     ViewClass::TextButton,
                     "Copy B \xE2\x86\x92 A",
                     "Copies endpoint B's sound onto endpoint A. The name is not copied."),

    controlRow("motion.motion_source", kMotionArea, kMotionSourceId, ViewClass::SegmentButton),
    menuRow("motion.motion_target", kMotionArea, kMotionTargetId),
    controlRow("motion.motion_amount", kMotionArea, kMotionAmountId, ViewClass::BipolarSlider),
    controlRow("motion.motion_depth", kMotionArea, kMotionDepthId, ViewClass::ArcKnob),
    controlRow("motion.motion_cycle_rate", kMotionArea, kMotionCycleRateId, ViewClass::ArcKnob),
    controlRow("motion.motion_cycle_phase", kMotionArea, kMotionCyclePhaseId, ViewClass::ArcKnob),
    menuRow("motion.motion_cycle_shape", kMotionArea, kMotionCycleShapeId),
    controlRow("motion.motion_cycle_sync", kMotionArea, kMotionCycleSyncId, ViewClass::SegmentButton),
    menuRow("motion.motion_cycle_sync_rate", kMotionArea, kMotionCycleSyncRateId),
    controlRow("motion.motion_cycle_retrigger", kMotionArea, kMotionCycleRetriggerId, ViewClass::SegmentButton),
    controlRow("motion.motion_cycle_fade_in", kMotionArea, kMotionCycleFadeInId, ViewClass::ArcKnob),
    controlRow("motion.motion_polarity", kMotionArea, kMotionPolarityId, ViewClass::SegmentButton),
    controlRow("motion.motion_env_attack", kMotionArea, kMotionEnvAttackId, ViewClass::ArcKnob),
    controlRow("motion.motion_env_decay", kMotionArea, kMotionEnvDecayId, ViewClass::ArcKnob),
    controlRow("motion.motion_drift_smoothness", kMotionArea, kMotionDriftSmoothnessId, ViewClass::ArcKnob),

    menuRow("morph_modulation.morph_mod_source", kMorphModulationArea, kMorphModSourceId),
    controlRow("morph_modulation.morph_mod_amount", kMorphModulationArea, kMorphModAmountId, ViewClass::BipolarSlider),
    controlRow("morph_modulation.morph_mod_attack", kMorphModulationArea, kMorphModAttackId, ViewClass::ArcKnob),
    controlRow("morph_modulation.morph_mod_decay", kMorphModulationArea, kMorphModDecayId, ViewClass::ArcKnob),
    controlRow("morph_modulation.morph_mod_sustain", kMorphModulationArea, kMorphModSustainId, ViewClass::ArcKnob),
    menuRow("morph_modulation.morph_mod_cycle_shape", kMorphModulationArea, kMorphModCycleShapeId),
    controlRow("morph_modulation.morph_mod_cycle_rate", kMorphModulationArea, kMorphModCycleRateId, ViewClass::ArcKnob),
    controlRow("morph_modulation.morph_mod_cycle_sync", kMorphModulationArea, kMorphModCycleSyncId,
               ViewClass::SegmentButton),
    menuRow("morph_modulation.morph_mod_cycle_sync_rate", kMorphModulationArea, kMorphModCycleSyncRateId),

    customRegionRow("settings.zoom", kSettingsArea, "ZoomSegments", ViewClass::SegmentButton, "Zoom",
                    "Makes the whole editor larger or smaller. The choice is remembered on this computer, not saved "
                    "with the project."),
    customRegionRow("settings.update_check", kSettingsArea, "CheckForUpdatesButton", ViewClass::CustomView,
                    "Check for Updates",
                    "Checks online for a newer version of Profundum. The editor also checks once a day when it opens."),
});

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
    const PresentationParameterText* text = parameterText(row.parameters.front());
    return text == nullptr ? std::string_view{} : text->title;
}

constexpr std::string_view descriptionOf(const PresentationRow& row) noexcept {
    if (!row.description.empty()) {
        return row.description;
    }
    const PresentationParameterText* text = parameterText(row.parameters.front());
    return text == nullptr ? std::string_view{} : text->description;
}

constexpr bool hasTooltip(ElementType type) noexcept {
    return type == ElementType::Control || type == ElementType::Popup || type == ElementType::Region;
}

/// The rows with a tooltip are the last ones of the table, so a tooltip's index follows from its parent's.
constexpr std::size_t kFirstRowWithTooltip = kNumPresentationRows - kNumPresentationTooltips;

// ==============================================================================
// Compile-time checks
// ==============================================================================

constexpr bool identifiersAreUnique() {
    for (std::size_t i = 0; i < kPresentationRows.size(); ++i) {
        for (std::size_t j = i + 1; j < kPresentationRows.size(); ++j) {
            if (kPresentationRows[i].id == kPresentationRows[j].id) {
                return false;
            }
        }
    }
    return true;
}

constexpr bool tooltipParentsAreLast() {
    for (std::size_t i = 0; i < kPresentationRows.size(); ++i) {
        if (hasTooltip(kPresentationRows[i].type) != (i >= kFirstRowWithTooltip)) {
            return false;
        }
    }
    return true;
}

constexpr bool everyRowHasItsTexts() {
    return std::ranges::all_of(kPresentationRows, [](const PresentationRow& row) {
        return !labelOf(row).empty() && !descriptionOf(row).empty() &&
               std::ranges::all_of(row.parameters, [](std::int32_t parameter) {
                   return parameter == -1 || parameterText(parameter) != nullptr;
               });
    });
}

static_assert(kPresentationRows.size() == kNumPresentationRows);
static_assert(kNumPresentationRows + kNumPresentationTooltips == kNumPresentationElements);
static_assert(identifiersAreUnique());
static_assert(tooltipParentsAreLast());
static_assert(everyRowHasItsTexts());

// ==============================================================================
// Building the schema
// ==============================================================================

/// FR-011 to FR-015: the actions are a function of the type.
std::vector<ActionType> actionsOf(ElementType type) {
    switch (type) {
    case ElementType::Tab:
        return {ActionType::Select, ActionType::Highlight, ActionType::ClearHighlight};
    case ElementType::Popup:
        return {ActionType::Open, ActionType::Close, ActionType::Highlight, ActionType::ClearHighlight};
    case ElementType::Section:
    case ElementType::Control:
    case ElementType::Region:
        return {ActionType::Highlight, ActionType::ClearHighlight};
    case ElementType::Tooltip:
        return {ActionType::ShowTooltip, ActionType::HideTooltip};
    case ElementType::Panel:
    case ElementType::ScrollContainer:
        break;  // Profundum has none
    }
    return {};
}

/// FR-009: everything but panel expansion and scrolling.
constexpr Presentation::CapabilitySet presentationCapabilitySet() noexcept {
    using Presentation::Capability;
    Presentation::CapabilitySet set;
    for (const Capability capability :
         {Capability::TabSelection, Capability::PopupControl, Capability::Highlighting, Capability::TooltipControl,
          Capability::StateInspection, Capability::StateRestoration, Capability::AsyncCompletion,
          Capability::EventNotifications}) {
        set.addCapability(capability);
    }
    return set;
}

Presentation::ElementDefinition rowElement(const PresentationRow& row) {
    Presentation::ElementDefinition element;
    element.elementId = row.id;
    element.type = row.type;
    element.label = labelOf(row);
    element.description = std::string(descriptionOf(row));
    if (!row.parent.empty()) {
        element.parent = std::string(row.parent);
    }
    element.actions = actionsOf(row.type);
    for (const std::int32_t parameter : row.parameters) {
        if (const PresentationParameterText* text = parameterText(parameter); text != nullptr) {
            element.relatedParameters.emplace_back(text->semanticId);
        }
    }
    if (row.defaultSelected.has_value()) {
        element.defaultState = Presentation::ElementDefault{.selected = row.defaultSelected, .expanded = std::nullopt};
    }
    return element;
}

/// FR-015, FR-016: the label names the parent and says "tooltip" where that still fits.
Presentation::ElementDefinition tooltipElement(const PresentationRow& parent) {
    const std::string parentLabel(labelOf(parent));
    Presentation::ElementDefinition element;
    element.elementId = std::string(parent.id) + std::string(kTooltipSuffix);
    element.type = ElementType::Tooltip;
    element.label = parentLabel;
    if (Presentation::detail::presentationCodePointCount(parentLabel) + kTooltipLabelSuffix.size() <=
        Presentation::PresentationLimits::kMaxLabelLength) {
        element.label += kTooltipLabelSuffix;
    }
    element.description = "Shows the editor's own help text for " + parentLabel + ".";
    element.parent = std::string(parent.id);
    element.actions = actionsOf(ElementType::Tooltip);
    return element;
}

}  // namespace

std::span<const PresentationRow> presentationRows() noexcept { return kPresentationRows; }

Presentation::PresentationSchema buildPresentationSchema(std::int64_t generation) {
    Presentation::PresentationSchema schema;
    schema.pluginId = kPresentationPluginId;
    schema.schemaRevision = kPresentationSchemaRevision;
    schema.schemaGeneration = generation;
    schema.elements.reserve(kNumPresentationElements);
    for (const PresentationRow& row : kPresentationRows) {
        schema.elements.push_back(rowElement(row));
    }
    for (const PresentationRow& row : presentationRows().subspan(kFirstRowWithTooltip)) {
        schema.elements.push_back(tooltipElement(row));
    }
    // The union over the elements, in the contract's order.
    schema.actionTypes = {ActionType::Select, ActionType::Open, ActionType::Close,
                          ActionType::Highlight, ActionType::ClearHighlight, ActionType::ShowTooltip,
                          ActionType::HideTooltip};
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

std::optional<std::size_t> findPresentationElement(std::string_view id) noexcept {
    const bool isTooltip = id.ends_with(kTooltipSuffix);
    if (isTooltip) {
        id.remove_suffix(kTooltipSuffix.size());
    }
    for (std::size_t row = 0; row < kPresentationRows.size(); ++row) {
        if (kPresentationRows[row].id != id) {
            continue;
        }
        if (!isTooltip) {
            return row;
        }
        if (row >= kFirstRowWithTooltip) {
            return kNumPresentationRows + (row - kFirstRowWithTooltip);
        }
        break;  // a tab or a section has no tooltip
    }
    return std::nullopt;
}

}  // namespace Profundum

#endif  // KRATE_PRESENTATION_API
