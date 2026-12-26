// ==============================================================================
// Profundum - the element table of the Presentation API (Krate Demo Phase 17, plan section 3.11)
// ==============================================================================
// Order: tabs, sections, then every control, popup and region in the order of editor.uidesc. The order is part of the
// committed listing. The "Held at A" label is not an element (Phase 11, DS4).

#include "controller/presentation_schema.h"

#if KRATE_PRESENTATION_API

#include "controller/presentation_parameter_texts.h"
#include "plugin_ids.h"
#include "ui/morph_indicator_slider.h"
#include "ui/offset_ring_knob.h"
#include "ui/panel_sub_controller.h"  // the session tags

// plugins/shared/src/ui
#include "ui/adsr_display.h"
#include "ui/arc_knob.h"
#include "ui/bipolar_slider.h"

#include "pluginterfaces/vst/vsttypes.h"
#include "vstgui/lib/controls/cbuttons.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/controls/cparamdisplay.h"
#include "vstgui/lib/controls/csegmentbutton.h"
#include "vstgui/lib/controls/ctextedit.h"
#include "vstgui/lib/controls/ctextlabel.h"
#include "vstgui/lib/cview.h"

#include <array>
#include <cstdint>
#include <string_view>

namespace Profundum {

namespace {

namespace Presentation = Krate::Plugins::Presentation;
using Presentation::ElementRow;
using Presentation::ElementType;
using Presentation::RectSource;
using Presentation::ViewClassTest;
using Presentation::ViewKey;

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

/// `tag` = a parameter or a session tag.
constexpr ViewKey tagKey(std::string_view anchor, std::int32_t tag, ViewClassTest viewClass) {
    return {.controlTag = tag, .inside = {.label = anchor}, .viewClass = viewClass};
}

constexpr ViewKey kPageStrip = tagKey("header", UI::kPageStripTag, isSegmentButton);
constexpr ViewKey kTabStrip = tagKey("page-advanced", UI::kTabStripTag, isSegmentButton);

constexpr ElementRow tabRow(std::string_view id, std::string_view label, std::string_view parent, bool selected,
                            const ViewKey& strip, int segment, std::string_view description) {
    return {.id = id,
            .type = ElementType::Tab,
            .parent = parent,
            .label = label,
            .description = description,
            .selectedByDefault = selected,
            .rect = RectSource::StripSegment,
            .segment = segment,
            .key = strip};
}

constexpr ElementRow sectionRow(std::string_view id, std::string_view label, std::string_view parent,
                                std::string_view anchor, std::string_view container, std::string_view description) {
    return {.id = id,
            .type = ElementType::Section,
            .parent = parent,
            .label = label,
            .description = description,
            .key = {.label = container, .inside = {.label = anchor}, .viewClass = isContainer}};
}

/// A section without a container of its own.
constexpr ElementRow unionRow(std::string_view id, std::string_view label, std::string_view parent,
                              std::string_view description) {
    return {.id = id,
            .type = ElementType::Section,
            .parent = parent,
            .label = label,
            .description = description,
            .rect = RectSource::UnionOfChildren};
}

/// A view that stands for one parameter: label and description are the parameter's.
constexpr ElementRow controlRow(std::string_view id, const PresentationArea& area, Steinberg::Vst::ParamID parameter,
                                ViewClassTest viewClass) {
    const auto tag = static_cast<std::int32_t>(parameter);
    ElementRow row{.id = id, .type = ElementType::Control, .parent = area.parent, .hasTooltip = true};
    row.parameters[0] = tag;
    row.key = tagKey(area.anchor, tag, viewClass);
    return row;
}

constexpr ElementRow menuRow(std::string_view id, const PresentationArea& area, Steinberg::Vst::ParamID parameter) {
    ElementRow row = controlRow(id, area, parameter, isOptionMenu);
    row.type = ElementType::Popup;
    return row;
}

constexpr ElementRow readoutRow(std::string_view id, const PresentationArea& area, Steinberg::Vst::ParamID parameter,
                                std::string_view label, std::string_view description) {
    ElementRow row = controlRow(id, area, parameter, isParamDisplay);
    row.label = label;
    row.description = description;
    return row;
}

constexpr ElementRow regionRow(std::string_view id, const PresentationArea& area, const ViewKey& key,
                               std::string_view label, std::string_view description) {
    return {.id = id,
            .type = ElementType::Region,
            .parent = area.parent,
            .label = label,
            .description = description,
            .hasTooltip = true,
            .key = key};
}

constexpr ElementRow sessionRegionRow(std::string_view id, const PresentationArea& area, std::int32_t tag,
                                      ViewClassTest viewClass, std::string_view label, std::string_view description) {
    return regionRow(id, area, tagKey(area.anchor, tag, viewClass), label, description);
}

/// `viewClass` = nullptr: the name is enough.
constexpr ElementRow customRegionRow(std::string_view id, const PresentationArea& area, std::string_view customView,
                                     ViewClassTest viewClass, std::string_view label, std::string_view description) {
    return regionRow(id, area,
                     {.customViewName = customView, .inside = {.label = area.anchor}, .viewClass = viewClass}, label,
                     description);
}

/// The PRESETS button: a popup without a parameter.
constexpr ElementRow presetBrowserRow() {
    ElementRow row =
        customRegionRow("header.preset_browser", kHeaderArea, "PresetBrowserButton", nullptr, "Preset Browser",
                        "Finds and loads factory and user presets by category, and saves the current sound as a user "
                        "preset.");
    row.type = ElementType::Popup;
    row.isPresetBrowser = true;
    return row;
}

/// The drawing of the amp envelope stands for all seven of its parameters.
constexpr ElementRow envelopeDisplayRow() {
    ElementRow row =
        controlRow("pitch_envelopes.amp_envelope_display", kPitchEnvelopesArea, kAmpAttackId, isAdsrDisplay);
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

constexpr auto kPresentationRows = std::to_array<ElementRow>({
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
    controlRow("header.global_voice_mode", kHeaderArea, kVoiceModeId, isSegmentButton),
    controlRow("header.note_portamento", kHeaderArea, kNotePortamentoId, isArcKnob),
    readoutRow("header.note_portamento_readout", kHeaderArea, kNotePortamentoId, "GLIDE Readout",
               "Shows the glide time that the GLIDE knob sets. Its unit follows Glide Mode."),
    sessionRegionRow("header.page_switch", kHeaderArea, UI::kPageStripTag, isSegmentButton, "Page Switch",
                     "Switches the editor between the Main page and the Advanced page."),
    customRegionRow("header.zoom", kHeaderArea, "ZoomSegments", isSegmentButton, "Zoom",
                    "Makes the whole editor larger or smaller. The choice is remembered on this computer, not saved "
                    "with the project."),
    presetBrowserRow(),

    customRegionRow("the_mass.harmonic_display", kTheMassArea, "HarmonicBarView", nullptr,
                    "Harmonic Display",
                    "Shows the measured harmonics of the sound you hear, with the Anchor in its own lane."),
    controlRow("the_mass.core_depth", kTheMassArea, kCoreDepthId, isOffsetRingKnob),
    controlRow("the_mass.core_body", kTheMassArea, kCoreBodyId, isOffsetRingKnob),
    controlRow("the_mass.core_edge", kTheMassArea, kCoreEdgeId, isOffsetRingKnob),
    controlRow("the_mass.fold_amount", kTheMassArea, kFoldAmountId, isOffsetRingKnob),
    controlRow("the_mass.macro_mass", kTheMassArea, kMassId, isArcKnob),
    controlRow("the_mass.drop_amount", kTheMassArea, kDropAmountId, isArcKnob),
    controlRow("the_mass.macro_weight", kTheMassArea, kMacroWeightId, isArcKnob),
    controlRow("the_mass.macro_dark_bright", kTheMassArea, kMacroDarkBrightId, isBipolarSlider),
    controlRow("the_mass.macro_clean_violent", kTheMassArea, kMacroCleanViolentId, isBipolarSlider),
    controlRow("the_mass.motion_source", kTheMassArea, kMotionSourceId, isSegmentButton),

    controlRow("the_anchor.anchor_level", kTheAnchorArea, kAnchorLevelId, isOffsetRingKnob),
    menuRow("the_anchor.anchor_waveform", kTheAnchorArea, kAnchorWaveformId),
    controlRow("the_anchor.morph_anchor_mode", kTheAnchorArea, kMorphAnchorModeId, isSegmentButton),

    sessionRegionRow("bass_morph.endpoint_name_a", kBassMorphArea, UI::kNameATag, isTextEdit,
                     "Endpoint A Name",
                     "The name of endpoint A. It can be edited and is saved with the preset."),
    sessionRegionRow("bass_morph.endpoint_name_b", kBassMorphArea, UI::kNameBTag, isTextEdit,
                     "Endpoint B Name",
                     "The name of endpoint B. It can be edited and is saved with the preset."),
    sessionRegionRow("bass_morph.endpoint_caption_a", kBassMorphArea, UI::kCaptionATag, isTextLabel,
                     "Endpoint A Caption",
                     "Describes how endpoint A sounds in three words: its shape, colour and force. It follows the "
                     "endpoint's settings and is never stored."),
    sessionRegionRow("bass_morph.endpoint_caption_b", kBassMorphArea, UI::kCaptionBTag, isTextLabel,
                     "Endpoint B Caption",
                     "Describes how endpoint B sounds in three words: its shape, colour and force. It follows the "
                     "endpoint's settings and is never stored."),
    controlRow("bass_morph.macro_morph_position", kBassMorphArea, kMorphPositionId, isMorphIndicatorSlider),
    readoutRow("bass_morph.macro_morph_position_readout", kBassMorphArea, kMorphPositionId, "Morph Position Readout",
               "Shows Morph Position as it is set, from 0 % for endpoint A to 100 % for endpoint B."),
    sessionRegionRow("bass_morph.compare", kBassMorphArea, UI::kCompareMainTag, isSegmentButton, "Compare",
                     "Plays endpoint A alone, the morph, or endpoint B alone. Choosing A or B also switches Edit "
                     "Target to that side."),
    sessionRegionRow("bass_morph.copy_a_to_b", kBassMorphArea, UI::kCopyAToBMainTag, isTextButton,
                     "Copy A \xE2\x86\x92 B",
                     "Copies endpoint A's sound onto endpoint B. The name is not copied."),
    sessionRegionRow("bass_morph.copy_b_to_a", kBassMorphArea, UI::kCopyBToAMainTag, isTextButton,
                     "Copy B \xE2\x86\x92 A",
                     "Copies endpoint B's sound onto endpoint A. The name is not copied."),
    controlRow("bass_morph.morph_edit_target", kBassMorphArea, kMorphEditTargetId, isSegmentButton),
    menuRow("bass_morph.morph_mod_source", kBassMorphArea, kMorphModSourceId),
    controlRow("bass_morph.morph_mod_amount", kBassMorphArea, kMorphModAmountId, isArcKnob),
    readoutRow("bass_morph.morph_mod_amount_readout", kBassMorphArea, kMorphModAmountId, "Morph Mod Amount Readout",
               "Shows how far and in which direction the source moves the morph, as Morph Mod Amount is set."),

    sessionRegionRow("advanced.tab_switch", kAdvancedArea, UI::kTabStripTag, isSegmentButton, "Advanced Tabs",
                     "Switches the Advanced page between its SECTIONS, MODULATION and SETTINGS tabs."),

    customRegionRow("core_spectrum.harmonic_display", kCoreSpectrumArea, "HarmonicBarView", nullptr,
                    "Harmonic Display",
                    "Shows the measured harmonics of the sounding note after Fold and Character and before the amp "
                    "envelope, with the morph, the macros and Motion included."),
    controlRow("core_spectrum.core_depth", kCoreSpectrumArea, kCoreDepthId, isOffsetRingKnob),
    controlRow("core_spectrum.core_body", kCoreSpectrumArea, kCoreBodyId, isOffsetRingKnob),
    controlRow("core_spectrum.core_body_curvature", kCoreSpectrumArea, kCoreBodyCurvatureId, isArcKnob),
    controlRow("core_spectrum.core_body_emphasis", kCoreSpectrumArea, kCoreBodyEmphasisId, isArcKnob),
    controlRow("core_spectrum.core_edge", kCoreSpectrumArea, kCoreEdgeId, isOffsetRingKnob),
    controlRow("core_spectrum.core_shift", kCoreSpectrumArea, kCoreShiftId, isBipolarSlider),
    controlRow("core_spectrum.core_stiffness", kCoreSpectrumArea, kCoreStiffnessId, isArcKnob),
    controlRow("core_spectrum.core_phase", kCoreSpectrumArea, kCorePhaseId, isArcKnob),
    controlRow("core_spectrum.fold_amount", kCoreSpectrumArea, kFoldAmountId, isOffsetRingKnob),
    controlRow("core_spectrum.macro_tight_loose", kCoreSpectrumArea, kMacroTightLooseId, isBipolarSlider),

    controlRow("excitation_fold.core_excitation_drive", kExcitationFoldArea, kCoreExcitationDriveId,
               isOffsetRingKnob),
    controlRow("excitation_fold.core_excitation_mix", kExcitationFoldArea, kCoreExcitationMixId,
               isOffsetRingKnob),
    controlRow("excitation_fold.core_excitation_asymmetry", kExcitationFoldArea, kCoreExcitationAsymmetryId,
               isArcKnob),
    controlRow("excitation_fold.fold_amount", kExcitationFoldArea, kFoldAmountId, isOffsetRingKnob),

    controlRow("shape_character.fold_shape", kShapeCharacterArea, kFoldShapeId, isArcKnob),
    menuRow("shape_character.character_type", kShapeCharacterArea, kCharacterId),
    controlRow("shape_character.character_amount", kShapeCharacterArea, kCharacterAmountId, isOffsetRingKnob),
    controlRow("shape_character.character_tone", kShapeCharacterArea, kCharacterToneId, isOffsetRingKnob),

    controlRow("mass.dynamics_transient_attack", kMassArea, kDynamicsTransientAttackId, isOffsetRingKnob),
    controlRow("mass.dynamics_transient_sustain", kMassArea, kDynamicsTransientSustainId, isArcKnob),

    menuRow("sub_anchor.anchor_waveform", kSubAnchorArea, kAnchorWaveformId),
    controlRow("sub_anchor.anchor_level", kSubAnchorArea, kAnchorLevelId, isOffsetRingKnob),
    controlRow("sub_anchor.anchor_fold_feed", kSubAnchorArea, kAnchorFoldFeedId, isArcKnob),
    controlRow("sub_anchor.anchor_mode", kSubAnchorArea, kAnchorModeId, isSegmentButton),
    controlRow("sub_anchor.anchor_punch_boost", kSubAnchorArea, kAnchorPunchBoostId, isArcKnob),
    controlRow("sub_anchor.anchor_punch_time", kSubAnchorArea, kAnchorPunchTimeId, isArcKnob),
    controlRow("sub_anchor.anchor_ghost_time", kSubAnchorArea, kAnchorGhostTimeId, isArcKnob),
    controlRow("sub_anchor.morph_anchor_mode", kSubAnchorArea, kMorphAnchorModeId, isSegmentButton),

    controlRow("stereo_output.field_image_mode", kStereoOutputArea, kFieldImageModeId, isSegmentButton),
    customRegionRow("stereo_output.spread_curve", kStereoOutputArea, "SpreadCurveView", nullptr,
                    "Spread Curve",
                    "Shows how wide each frequency is for the endpoint being edited, from mono to fully wide. Field "
                    "Motion is not drawn."),
    controlRow("stereo_output.field_spread", kStereoOutputArea, kFieldSpreadId, isArcKnob),
    controlRow("stereo_output.field_gravity", kStereoOutputArea, kFieldGravityId, isArcKnob),
    controlRow("stereo_output.field_crossover", kStereoOutputArea, kFieldCrossoverId, isArcKnob),
    controlRow("stereo_output.field_curve", kStereoOutputArea, kFieldCurveId, isArcKnob),
    controlRow("stereo_output.field_motion_depth", kStereoOutputArea, kFieldMotionDepthId, isArcKnob),
    controlRow("stereo_output.field_motion_rate", kStereoOutputArea, kFieldMotionRateId, isArcKnob),
    controlRow("stereo_output.field_motion_source", kStereoOutputArea, kFieldMotionSourceId, isSegmentButton),
    controlRow("stereo_output.field_sync", kStereoOutputArea, kFieldSyncId, isSegmentButton),
    menuRow("stereo_output.field_sync_rate", kStereoOutputArea, kFieldSyncRateId),
    controlRow("stereo_output.global_output_gain", kStereoOutputArea, kOutputGainId, isArcKnob),
    menuRow("stereo_output.global_polyphony", kStereoOutputArea, kPolyphonyId),
    controlRow("stereo_output.global_output_ceiling", kStereoOutputArea, kOutputCeilingId, isArcKnob),

    controlRow("pitch_envelopes.drop_amount", kPitchEnvelopesArea, kDropAmountId, isArcKnob),
    controlRow("pitch_envelopes.drop_time", kPitchEnvelopesArea, kDropTimeId, isArcKnob),
    controlRow("pitch_envelopes.drop_shape", kPitchEnvelopesArea, kDropShapeId, isArcKnob),
    controlRow("pitch_envelopes.drop_rebound", kPitchEnvelopesArea, kDropReboundId, isArcKnob),
    envelopeDisplayRow(),
    controlRow("pitch_envelopes.amp_attack", kPitchEnvelopesArea, kAmpAttackId, isOffsetRingKnob),
    controlRow("pitch_envelopes.amp_decay", kPitchEnvelopesArea, kAmpDecayId, isOffsetRingKnob),
    controlRow("pitch_envelopes.amp_sustain", kPitchEnvelopesArea, kAmpSustainId, isArcKnob),
    controlRow("pitch_envelopes.amp_release", kPitchEnvelopesArea, kAmpReleaseId, isOffsetRingKnob),
    controlRow("pitch_envelopes.amp_attack_curve", kPitchEnvelopesArea, kAmpAttackCurveId, isArcKnob),
    controlRow("pitch_envelopes.amp_decay_curve", kPitchEnvelopesArea, kAmpDecayCurveId, isArcKnob),
    controlRow("pitch_envelopes.amp_release_curve", kPitchEnvelopesArea, kAmpReleaseCurveId, isArcKnob),
    controlRow("pitch_envelopes.note_pitch_bend_range", kPitchEnvelopesArea, kNotePitchBendRangeId, isArcKnob),
    controlRow("pitch_envelopes.note_mono_priority", kPitchEnvelopesArea, kNoteMonoPriorityId,
               isSegmentButton),
    controlRow("pitch_envelopes.note_legato", kPitchEnvelopesArea, kNoteLegatoId, isSegmentButton),
    controlRow("pitch_envelopes.note_portamento", kPitchEnvelopesArea, kNotePortamentoId, isArcKnob),
    controlRow("pitch_envelopes.note_portamento_mode", kPitchEnvelopesArea, kNotePortamentoModeId,
               isSegmentButton),
    controlRow("pitch_envelopes.note_glide_mode", kPitchEnvelopesArea, kNoteGlideModeId, isSegmentButton),
    menuRow("pitch_envelopes.note_memory", kPitchEnvelopesArea, kNoteMemoryId),
    controlRow("pitch_envelopes.note_retrigger", kPitchEnvelopesArea, kNoteRetriggerId, isSegmentButton),

    controlRow("morph_behaviour.morph_anchor_mode", kMorphBehaviourArea, kMorphAnchorModeId, isSegmentButton),
    sessionRegionRow("morph_behaviour.compare", kMorphBehaviourArea, UI::kCompareAdvancedTag, isSegmentButton,
                     "Compare",
                     "Plays endpoint A alone, the morph, or endpoint B alone. Choosing A or B also switches Edit "
                     "Target to that side."),
    controlRow("morph_behaviour.morph_ramp_time", kMorphBehaviourArea, kMorphRampTimeId, isArcKnob),
    sessionRegionRow("morph_behaviour.copy_a_to_b", kMorphBehaviourArea, UI::kCopyAToBAdvancedTag,
                     isTextButton,
                     "Copy A \xE2\x86\x92 B",
                     "Copies endpoint A's sound onto endpoint B. The name is not copied."),
    sessionRegionRow("morph_behaviour.copy_b_to_a", kMorphBehaviourArea, UI::kCopyBToAAdvancedTag,
                     isTextButton,
                     "Copy B \xE2\x86\x92 A",
                     "Copies endpoint B's sound onto endpoint A. The name is not copied."),

    controlRow("motion.motion_source", kMotionArea, kMotionSourceId, isSegmentButton),
    menuRow("motion.motion_target", kMotionArea, kMotionTargetId),
    controlRow("motion.motion_amount", kMotionArea, kMotionAmountId, isBipolarSlider),
    controlRow("motion.motion_depth", kMotionArea, kMotionDepthId, isArcKnob),
    controlRow("motion.motion_cycle_rate", kMotionArea, kMotionCycleRateId, isArcKnob),
    controlRow("motion.motion_cycle_phase", kMotionArea, kMotionCyclePhaseId, isArcKnob),
    menuRow("motion.motion_cycle_shape", kMotionArea, kMotionCycleShapeId),
    controlRow("motion.motion_cycle_sync", kMotionArea, kMotionCycleSyncId, isSegmentButton),
    menuRow("motion.motion_cycle_sync_rate", kMotionArea, kMotionCycleSyncRateId),
    controlRow("motion.motion_cycle_retrigger", kMotionArea, kMotionCycleRetriggerId, isSegmentButton),
    controlRow("motion.motion_cycle_fade_in", kMotionArea, kMotionCycleFadeInId, isArcKnob),
    controlRow("motion.motion_polarity", kMotionArea, kMotionPolarityId, isSegmentButton),
    controlRow("motion.motion_env_attack", kMotionArea, kMotionEnvAttackId, isArcKnob),
    controlRow("motion.motion_env_decay", kMotionArea, kMotionEnvDecayId, isArcKnob),
    controlRow("motion.motion_drift_smoothness", kMotionArea, kMotionDriftSmoothnessId, isArcKnob),

    menuRow("morph_modulation.morph_mod_source", kMorphModulationArea, kMorphModSourceId),
    controlRow("morph_modulation.morph_mod_amount", kMorphModulationArea, kMorphModAmountId, isBipolarSlider),
    controlRow("morph_modulation.morph_mod_attack", kMorphModulationArea, kMorphModAttackId, isArcKnob),
    controlRow("morph_modulation.morph_mod_decay", kMorphModulationArea, kMorphModDecayId, isArcKnob),
    controlRow("morph_modulation.morph_mod_sustain", kMorphModulationArea, kMorphModSustainId, isArcKnob),
    menuRow("morph_modulation.morph_mod_cycle_shape", kMorphModulationArea, kMorphModCycleShapeId),
    controlRow("morph_modulation.morph_mod_cycle_rate", kMorphModulationArea, kMorphModCycleRateId, isArcKnob),
    controlRow("morph_modulation.morph_mod_cycle_sync", kMorphModulationArea, kMorphModCycleSyncId,
               isSegmentButton),
    menuRow("morph_modulation.morph_mod_cycle_sync_rate", kMorphModulationArea, kMorphModCycleSyncRateId),

    customRegionRow("settings.zoom", kSettingsArea, "ZoomSegments", isSegmentButton, "Zoom",
                    "Makes the whole editor larger or smaller. The choice is remembered on this computer, not saved "
                    "with the project."),
    customRegionRow("settings.update_check", kSettingsArea, "CheckForUpdatesButton", nullptr,
                    "Check for Updates",
                    "Checks online for a newer version of Profundum. The editor also checks once a day when it opens."),
});

template <class T>
[[nodiscard]] bool isA(const VSTGUI::CView& view) {
    return dynamic_cast<const T*>(&view) != nullptr;
}

/// Everything but panel expansion and scrolling.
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

}  // namespace

// ==============================================================================
// Class tests
// ==============================================================================

// A knob and its readout, or a menu and a label, can share a tag, so a base class must not pass for a derived one: an
// OffsetRingKnob is an ArcKnob, a CTextEdit is a CTextLabel, and a COptionMenu and a CTextLabel are CParamDisplays.
bool isContainer(const VSTGUI::CView& view) { return view.asViewContainer() != nullptr; }
bool isSegmentButton(const VSTGUI::CView& view) { return isA<VSTGUI::CSegmentButton>(view); }
bool isArcKnob(const VSTGUI::CView& view) { return isA<Krate::Plugins::ArcKnob>(view) && !isOffsetRingKnob(view); }
bool isOffsetRingKnob(const VSTGUI::CView& view) { return isA<OffsetRingKnob>(view); }
bool isBipolarSlider(const VSTGUI::CView& view) { return isA<Krate::Plugins::BipolarSlider>(view); }
bool isMorphIndicatorSlider(const VSTGUI::CView& view) { return isA<MorphIndicatorSlider>(view); }
bool isParamDisplay(const VSTGUI::CView& view) {
    return isA<VSTGUI::CParamDisplay>(view) && !isOptionMenu(view) && !isA<VSTGUI::CTextLabel>(view);
}
bool isAdsrDisplay(const VSTGUI::CView& view) { return isA<Krate::Plugins::ADSRDisplay>(view); }
bool isOptionMenu(const VSTGUI::CView& view) { return isA<VSTGUI::COptionMenu>(view); }
bool isTextButton(const VSTGUI::CView& view) { return isA<VSTGUI::CTextButton>(view); }
bool isTextEdit(const VSTGUI::CView& view) { return isA<VSTGUI::CTextEdit>(view); }
bool isTextLabel(const VSTGUI::CView& view) { return isA<VSTGUI::CTextLabel>(view) && !isTextEdit(view); }

const Presentation::ElementTable& presentationTable() noexcept {
    static constexpr Presentation::ElementTable kTable{.pluginId = "profundum",
                                                       .schemaRevision = 1,
                                                       .capabilities = presentationCapabilitySet(),
                                                       .maxHighlights = 8,
                                                       .look = {},  // editor.uidesc has the default names
                                                       .rows = kPresentationRows,
                                                       .parameterTexts = kPresentationParameterTexts};
    return kTable;
}

}  // namespace Profundum

#endif  // KRATE_PRESENTATION_API
