#pragma once

// ==============================================================================
// Profundum presentation tests - the oracle (Krate Demo Phase 11 T022, plan section 7.1)
// ==============================================================================
// What the live editor shows, and what a user does to it. Everything is computed from the live views, the controller's
// getters and the frame's children; nothing is asked from the code under test. The three lists are written by hand from
// spec FR-012 to FR-014 and editor.uidesc, not read from the plugin's row table, so that a wrong row differs from them.
//
// UI thread only. Every function needs an open editor and an element identifier that exists; it REQUIREs both.
// ==============================================================================

#if KRATE_PRESENTATION_API

#include "presentation_session.h"

#include "controller/presentation_schema.h"  // ViewKeyKind and ViewClass, the two vocabularies; never a row
#include "plugin_ids.h"
#include "presentation/presentation_contract.h"
#include "ui/presentation_overlays.h"

#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cview.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace ProfundumPluginTest {

// ==============================================================================
// The elements, by hand
// ==============================================================================

struct OracleElement {
    std::string_view id;
    std::string_view label;
    std::string_view parent;  // element identifier, "" = none
    std::string_view anchor;  // uidesc-label of the nearest labelled ancestor, "" = none
    ::Profundum::ViewKeyKind kind;
    std::int32_t tag;       // ControlTag, SessionTag; -1 otherwise
    std::string_view name;  // CustomView, Label; "" otherwise, and for a section without a view of its own (DS9)
    ::Profundum::ViewClass viewClass;
};

namespace oracle_detail {

constexpr OracleElement menu(std::string_view id, std::string_view label, std::string_view parent,
                             std::string_view anchor, Steinberg::Vst::ParamID parameter) {
    return {.id = id,
            .label = label,
            .parent = parent,
            .anchor = anchor,
            .kind = ::Profundum::ViewKeyKind::ControlTag,
            .tag = static_cast<std::int32_t>(parameter),
            .name = "",
            .viewClass = ::Profundum::ViewClass::OptionMenu};
}

constexpr OracleElement session(std::string_view id, std::string_view label, std::string_view parent,
                                std::string_view anchor, std::int32_t tag, ::Profundum::ViewClass viewClass) {
    return {.id = id,
            .label = label,
            .parent = parent,
            .anchor = anchor,
            .kind = ::Profundum::ViewKeyKind::SessionTag,
            .tag = tag,
            .name = "",
            .viewClass = viewClass};
}

constexpr OracleElement custom(std::string_view id, std::string_view label, std::string_view parent,
                               std::string_view anchor, std::string_view customViewName,
                               ::Profundum::ViewClass viewClass) {
    return {.id = id,
            .label = label,
            .parent = parent,
            .anchor = anchor,
            .kind = ::Profundum::ViewKeyKind::CustomView,
            .tag = -1,
            .name = customViewName,
            .viewClass = viewClass};
}

constexpr OracleElement section(std::string_view id, std::string_view label, std::string_view parent,
                                std::string_view anchor, std::string_view uidescLabel) {
    return {.id = id,
            .label = label,
            .parent = parent,
            .anchor = anchor,
            .kind = ::Profundum::ViewKeyKind::Label,
            .tag = -1,
            .name = uidescLabel,
            .viewClass = ::Profundum::ViewClass::Container};
}

}  // namespace oracle_detail

/// The 13 option menus, in editor.uidesc order. The label is the sidecar's title of the parameter (DS14).
inline constexpr std::array<OracleElement, 13> kOracleMenus{{
    oracle_detail::menu("the_anchor.anchor_waveform", "Anchor Waveform", "section.the_anchor", "anchor-group",
                        ::Profundum::kAnchorWaveformId),
    oracle_detail::menu("bass_morph.morph_mod_source", "Morph Mod Source", "section.bass_morph", "morph-band",
                        ::Profundum::kMorphModSourceId),
    oracle_detail::menu("shape_character.character_type", "Character", "section.shape_character",
                        "section-shape-character", ::Profundum::kCharacterId),
    oracle_detail::menu("sub_anchor.anchor_waveform", "Anchor Waveform", "section.sub_anchor", "section-sub-anchor",
                        ::Profundum::kAnchorWaveformId),
    oracle_detail::menu("stereo_output.field_sync_rate", "Field Sync Rate", "section.stereo_output",
                        "section-stereo-output", ::Profundum::kFieldSyncRateId),
    oracle_detail::menu("stereo_output.global_polyphony", "Polyphony", "section.stereo_output",
                        "section-stereo-output", ::Profundum::kPolyphonyId),
    oracle_detail::menu("pitch_envelopes.note_memory", "Note Memory", "section.pitch_envelopes",
                        "section-pitch-envelopes", ::Profundum::kNoteMemoryId),
    oracle_detail::menu("motion.motion_target", "Motion Target", "section.motion", "tab-modulation",
                        ::Profundum::kMotionTargetId),
    oracle_detail::menu("motion.motion_cycle_shape", "Cycle Shape", "section.motion", "tab-modulation",
                        ::Profundum::kMotionCycleShapeId),
    oracle_detail::menu("motion.motion_cycle_sync_rate", "Cycle Sync Rate", "section.motion", "tab-modulation",
                        ::Profundum::kMotionCycleSyncRateId),
    oracle_detail::menu("morph_modulation.morph_mod_source", "Morph Mod Source", "section.morph_modulation",
                        "tab-modulation", ::Profundum::kMorphModSourceId),
    oracle_detail::menu("morph_modulation.morph_mod_cycle_shape", "Morph Cycle Shape", "section.morph_modulation",
                        "tab-modulation", ::Profundum::kMorphModCycleShapeId),
    oracle_detail::menu("morph_modulation.morph_mod_cycle_sync_rate", "Morph Cycle Sync Rate",
                        "section.morph_modulation", "tab-modulation", ::Profundum::kMorphModCycleSyncRateId),
}};

/// The 18 regions (FR-014), in editor.uidesc order. The label is what the editor or the manual calls the view (FR-016),
/// "\xE2\x86\x92" being the arrow of the copy buttons.
inline constexpr std::array<OracleElement, 18> kOracleRegions{{
    oracle_detail::session("header.page_switch", "Page Switch", "section.header", "header", 9100,
                           ::Profundum::ViewClass::SegmentButton),
    oracle_detail::custom("header.zoom", "Zoom", "section.header", "header", "ZoomSegments",
                          ::Profundum::ViewClass::SegmentButton),
    oracle_detail::custom("the_mass.harmonic_display", "Harmonic Display", "section.the_mass", "mass-group",
                          "HarmonicBarView", ::Profundum::ViewClass::CustomView),
    oracle_detail::session("bass_morph.endpoint_name_a", "Endpoint A Name", "section.bass_morph", "morph-band", 9210,
                           ::Profundum::ViewClass::TextEdit),
    oracle_detail::session("bass_morph.endpoint_name_b", "Endpoint B Name", "section.bass_morph", "morph-band", 9211,
                           ::Profundum::ViewClass::TextEdit),
    oracle_detail::session("bass_morph.endpoint_caption_a", "Endpoint A Caption", "section.bass_morph", "morph-band",
                           9220, ::Profundum::ViewClass::TextLabel),
    oracle_detail::session("bass_morph.endpoint_caption_b", "Endpoint B Caption", "section.bass_morph", "morph-band",
                           9221, ::Profundum::ViewClass::TextLabel),
    oracle_detail::session("bass_morph.compare", "Compare", "section.bass_morph", "morph-band", 9200,
                           ::Profundum::ViewClass::SegmentButton),
    oracle_detail::session("bass_morph.copy_a_to_b", "Copy A \xE2\x86\x92 B", "section.bass_morph", "morph-band", 9201,
                           ::Profundum::ViewClass::TextButton),
    oracle_detail::session("bass_morph.copy_b_to_a", "Copy B \xE2\x86\x92 A", "section.bass_morph", "morph-band", 9202,
                           ::Profundum::ViewClass::TextButton),
    oracle_detail::session("advanced.tab_switch", "Advanced Tabs", "page.advanced", "page-advanced", 9110,
                           ::Profundum::ViewClass::SegmentButton),
    oracle_detail::custom("core_spectrum.harmonic_display", "Harmonic Display", "section.core_spectrum",
                          "section-core-spectrum", "HarmonicBarView", ::Profundum::ViewClass::CustomView),
    oracle_detail::custom("stereo_output.spread_curve", "Spread Curve", "section.stereo_output",
                          "section-stereo-output", "SpreadCurveView", ::Profundum::ViewClass::CustomView),
    oracle_detail::session("morph_behaviour.compare", "Compare", "section.morph_behaviour", "section-morph-behaviour",
                           9203, ::Profundum::ViewClass::SegmentButton),
    oracle_detail::session("morph_behaviour.copy_a_to_b", "Copy A \xE2\x86\x92 B", "section.morph_behaviour",
                           "section-morph-behaviour", 9204, ::Profundum::ViewClass::TextButton),
    oracle_detail::session("morph_behaviour.copy_b_to_a", "Copy B \xE2\x86\x92 A", "section.morph_behaviour",
                           "section-morph-behaviour", 9205, ::Profundum::ViewClass::TextButton),
    oracle_detail::custom("settings.zoom", "Zoom", "page.settings", "tab-settings", "ZoomSegments",
                          ::Profundum::ViewClass::SegmentButton),
    oracle_detail::custom("settings.update_check", "Check for Updates", "page.settings", "tab-settings",
                          "CheckForUpdatesButton", ::Profundum::ViewClass::CustomView),
}};

/// The 14 sections (FR-012), in the spec's order. The last two share the container `tab-modulation` and are the union of
/// the views of their child elements (DS9): their name is empty.
inline constexpr std::array<OracleElement, 14> kOracleSections{{
    oracle_detail::section("section.header", "Header", "", "", "header"),
    oracle_detail::section("section.the_mass", "The Mass", "page.main", "page-main", "mass-group"),
    oracle_detail::section("section.the_anchor", "The Anchor", "page.main", "morph-anchor", "anchor-group"),
    oracle_detail::section("section.bass_morph", "Bass Morph", "page.main", "morph-anchor", "morph-band"),
    oracle_detail::section("section.core_spectrum", "Core Spectrum", "page.sections", "tab-sections",
                           "section-core-spectrum"),
    oracle_detail::section("section.excitation_fold", "Excitation & Fold", "page.sections", "tab-sections",
                           "section-excitation-fold"),
    oracle_detail::section("section.shape_character", "Shape & Character", "page.sections", "tab-sections",
                           "section-shape-character"),
    oracle_detail::section("section.mass", "Mass", "page.sections", "tab-sections", "section-mass"),
    oracle_detail::section("section.sub_anchor", "Sub Anchor", "page.sections", "tab-sections", "section-sub-anchor"),
    oracle_detail::section("section.stereo_output", "Stereo & Output", "page.sections", "tab-sections",
                           "section-stereo-output"),
    oracle_detail::section("section.pitch_envelopes", "Pitch & Envelopes", "page.sections", "tab-sections",
                           "section-pitch-envelopes"),
    oracle_detail::section("section.morph_behaviour", "Morph Behaviour", "page.sections", "tab-sections",
                           "section-morph-behaviour"),
    oracle_detail::section("section.motion", "Motion", "page.modulation", "tab-modulation", ""),
    oracle_detail::section("section.morph_modulation", "Morph Modulation", "page.modulation", "tab-modulation", ""),
}};

// ==============================================================================
// Reading the live editor
// ==============================================================================

/// The one live view of a control, popup, region or section; for a tab, the strip it is a segment of. nullptr for the two
/// sections without a view of their own.
[[nodiscard]] VSTGUI::CView* viewOf(PresentationSession& session, std::string_view elementId);

/// The element's rectangle in design coordinates: the sum of the origins from the template root; for a tab the strip's
/// width divided by its segment count; for the two DS9 sections the union of their children. Not for a tooltip.
[[nodiscard]] VSTGUI::CRect expectedRect(PresentationSession& session, std::string_view elementId);

/// The rectangles of the highlight views in the frame, in design coordinates and child order.
[[nodiscard]] std::vector<VSTGUI::CRect> overlayRects(VSTGUI::CFrame* frame);
/// Highlight views and tooltip views together: 0 = nothing of the Presentation API is left in the frame.
[[nodiscard]] std::size_t overlayCount(VSTGUI::CFrame* frame);
/// The API tooltip that shows, or nullptr. REQUIREs at most one.
[[nodiscard]] ::Profundum::UI::PresentationTooltipView* tooltipView(VSTGUI::CFrame* frame);

/// The state of all 275 elements, in schema order, read from the strips, the visible containers, the modal view, the
/// preset browser and the overlay views. A view cannot show that a highlight is timed: `persistent` is always true.
[[nodiscard]] Presentation::PresentationState readViews(PresentationSession& session);

// ==============================================================================
// User-side changes: direct calls on the live views, never operating-system input
// ==============================================================================

void userSelectPage(PresentationSession& session, int page);  // 0 MAIN, 1 ADVANCED
void userSelectTab(PresentationSession& session, int tab);    // 0 SECTIONS, 1 MODULATION, 2 SETTINGS
/// Opens one of the 13 menus as a click does. Returns while it is still fading in.
void userOpenMenu(PresentationSession& session, std::string_view elementId);
/// Picks a row of the open menu with the Return key. Returns while the pick is still fading.
void userPickRow(PresentationSession& session, std::int32_t row);
/// Dismisses the open menu with the Escape key. Returns while it is still fading out.
void userDismissMenu(PresentationSession& session);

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
[[nodiscard]] RenderedFrame renderFrame(VSTGUI::CFrame* frame, double scale = 1.0);
/// REQUIREs that the pixel exists.
[[nodiscard]] VSTGUI::CColor pixelAt(const RenderedFrame& rendered, int x, int y);

}  // namespace ProfundumPluginTest

#endif  // KRATE_PRESENTATION_API
