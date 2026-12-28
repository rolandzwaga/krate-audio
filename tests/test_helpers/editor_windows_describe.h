// ==============================================================================
// Editor windows probe, part: what the shared custom views show, as text
// ==============================================================================
// editor_windows_probe.h includes this file; a caller includes that one.
//
// The text holds what the public getters of a class tell, numbers with nine significant digits. What only the mouse
// changes (hover, a drag, a pressed face) and what only an animation timer changes is left out: neither is state that
// two windows share. Value, visibility and child views are records of their own (editor_windows_snapshot.h).
//
// Shown, but told by no getter:
//   UpdateBannerView, CheckForUpdatesButton, VersionLabel                      their text
//   LfoWaveformDisplay, RunglerDisplay, SampleHoldDisplay, RandomModDisplay    everything but the colour
//   ChaosModDisplay                      model, depth
//   ADSRDisplay                          the Bezier handles
//   StepPatternEditor                    playing, Euclidean on, hits, rotation; the scroll position
//   the arp lanes                        speed, trail, skipped steps, paste enabled; why a lane is disabled
//   CategoryTabBar, PresetBrowserView    the labels of the tabs; the rows of the list
// ==============================================================================

#include "editor_windows_probe.h"  // includes this file again, after its types: so no #pragma once here

#ifndef KRATE_EDITOR_WINDOWS_DESCRIBE_H
#define KRATE_EDITOR_WINDOWS_DESCRIBE_H

#include "ui/action_button.h"
#include "ui/adsr_display.h"
#include "ui/adsr_expanded_overlay.h"
#include "ui/arc_knob.h"
#include "ui/arp_chord_lane.h"
#include "ui/arp_condition_lane.h"
#include "ui/arp_inversion_lane.h"
#include "ui/arp_lane.h"
#include "ui/arp_lane_container.h"
#include "ui/arp_lane_editor.h"
#include "ui/arp_modifier_lane.h"
#include "ui/bipolar_slider.h"
#include "ui/category_tab_bar.h"
#include "ui/chaos_mod_display.h"
#include "ui/euclidean_dot_display.h"
#include "ui/fieldset_container.h"
#include "ui/icon_segment_button.h"
#include "ui/lfo_shape_selector.h"
#include "ui/lfo_waveform_display.h"
#include "ui/mod_heatmap.h"
#include "ui/mod_matrix_grid.h"
#include "ui/mod_matrix_types.h"
#include "ui/mod_ring_indicator.h"
#include "ui/oscillator_type_selector.h"
#include "ui/outline_button.h"
#include "ui/pitch_envelope_display.h"
#include "ui/preset_browser_view.h"
#include "ui/random_mod_display.h"
#include "ui/rungler_display.h"
#include "ui/sample_hold_display.h"
#include "ui/save_preset_dialog_view.h"
#include "ui/step_pattern_editor.h"
#include "ui/syncable_arc_knob.h"
#include "ui/toggle_button.h"
#include "ui/update_banner_view.h"
#include "ui/xy_morph_pad.h"
#include "ui/zoom_control_view.h"

#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/cpoint.h"
#include "vstgui/lib/cview.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace Krate::TestSupport::EditorWindowsProbeDetail {

/// "<class> <name>=<value> <name>=<value> ..."
class DescriptionText {
public:
    explicit DescriptionText(std::string_view className) : text_(className) {}

    template <typename Value>
    DescriptionText& add(std::string_view name, const Value& value) {
        startField(name);
        append(value);
        return *this;
    }

    /// `at` gives the value of each index below `count`.
    template <typename At>
    DescriptionText& addEach(std::string_view name, int count, At at) {
        startField(name);
        text_ += '[';
        for (int i = 0; i < count; ++i) {
            if (i > 0)
                text_ += ' ';
            append(at(i));
        }
        text_ += ']';
        return *this;
    }

    [[nodiscard]] std::string take() { return std::move(text_); }

private:
    void startField(std::string_view name) {
        text_ += ' ';
        text_ += name;
        text_ += '=';
    }

    template <typename Value>
    void append(const Value& value) {
        if constexpr (std::is_same_v<Value, bool>) {
            text_ += value ? "yes" : "no";
        } else if constexpr (std::is_floating_point_v<Value>) {
            std::array<char, 32> digits{};
            std::snprintf(digits.data(), digits.size(), "%.9g", static_cast<double>(value));
            const std::string_view number(digits.data());
            text_ += number == "-0" ? std::string_view("0") : number;
        } else if constexpr (std::is_enum_v<Value>) {
            text_ += std::to_string(static_cast<int>(value));
        } else if constexpr (std::is_integral_v<Value>) {
            text_ += std::to_string(value);
        } else if constexpr (std::is_same_v<Value, VSTGUI::CColor>) {
            constexpr std::string_view kHexDigits = "0123456789abcdef";
            text_ += '#';
            for (const std::uint8_t part : {value.red, value.green, value.blue, value.alpha}) {
                text_ += kHexDigits[static_cast<std::size_t>(part) / 16];
                text_ += kHexDigits[static_cast<std::size_t>(part) % 16];
            }
        } else if constexpr (std::is_same_v<Value, VSTGUI::CPoint>) {
            append(value.x);
            text_ += ',';
            append(value.y);
        } else {
            text_ += '"';
            text_ += value;
            text_ += '"';
        }
    }

    std::string text_;
};

[[nodiscard]] inline DescriptionText describeKnob(std::string_view className, const Krate::Plugins::ArcKnob& knob) {
    DescriptionText text(className);
    text.add("modulation", knob.getModulationRange())
        .add("arc", knob.getArcColor())
        .add("mod-arc", knob.getModColor())
        .add("guide", knob.getGuideColor())
        .add("indicator", knob.getIndicatorLength())
        .add("arc-width", knob.getArcLineWidth())
        .add("mod-arc-width", knob.getModArcLineWidth())
        .add("popup-at", knob.getPopupPosition());
    return text;
}

[[nodiscard]] inline DescriptionText describeSteps(std::string_view className,
                                                   const Krate::Plugins::StepPatternEditor& steps) {
    DescriptionText text(className);
    text.addEach("steps", steps.getNumSteps(), [&](int i) { return steps.getStepLevel(i); })
        .add("visible-steps", steps.getVisibleStepCount())
        .add("playhead", steps.getPlaybackStep())
        .add("phase", steps.getPhaseOffset())
        .add("modified", steps.isPatternModified())
        .add("grid-top", steps.getGridTopLabel())
        .add("grid-bottom", steps.getGridBottomLabel())
        .add("bars-left", steps.getBarAreaLeftOffset())
        .add("accent-bar", steps.getBarColorAccent())
        .add("normal-bar", steps.getBarColorNormal())
        .add("ghost-bar", steps.getBarColorGhost())
        .add("silent", steps.getSilentOutlineColor())
        .add("grid", steps.getGridColor())
        .add("background", steps.getEditorBackgroundColor())
        .add("playhead-color", steps.getPlaybackColor())
        .add("text", steps.getTextColor());
    return text;
}

/// What every arp lane has.
inline void addLane(DescriptionText& text, const Krate::Plugins::IArpLane& lane) {
    text.add("lane", lane.getLaneTypeId()).add("collapsed", lane.isCollapsed()).add("disabled", lane.isDisabled());
}

/// ArpModifierLane, ArpConditionLane, ArpChordLane and ArpInversionLane.
template <typename Lane>
[[nodiscard]] std::string describeLane(std::string_view className, const Lane& lane) {
    DescriptionText text(className);
    addLane(text, lane);
    text.addEach("steps", lane.getNumSteps(), [&](int i) { return lane.getNormalizedStepValue(i); })
        .add("playhead", lane.getPlayheadStep())
        .add("accent", lane.getAccentColor());
    return text.take();
}

/// The routes in use; an empty slot shows nothing.
template <typename RouteAt>
void addRoutes(DescriptionText& text, std::string_view name, int slots, RouteAt routeAt) {
    for (int slot = 0; slot < slots; ++slot) {
        const Krate::Plugins::ModRoute route = routeAt(slot);
        if (!route.active)
            continue;
        text.add(name, slot)
            .add("source", route.source)
            .add("destination", route.destination)
            .add("amount", route.amount)
            .add("curve", route.curve)
            .add("smooth", route.smoothMs)
            .add("scale", route.scale)
            .add("bypass", route.bypass);
    }
}

[[nodiscard]] inline std::string describeGrid(const Krate::Plugins::ModMatrixGrid& grid) {
    DescriptionText text("ModMatrixGrid");
    text.add("tab", grid.getActiveTab())
        .add("selected", grid.getSelectedSlot())
        .add("scroll", grid.getScrollOffset())
        .addEach("expanded", Krate::Plugins::kMaxVoiceRoutes, [&](int slot) { return grid.isExpanded(slot); });
    addRoutes(text, "global", Krate::Plugins::kMaxGlobalRoutes, [&](int slot) { return grid.getGlobalRoute(slot); });
    addRoutes(text, "voice", Krate::Plugins::kMaxVoiceRoutes, [&](int slot) { return grid.getVoiceRoute(slot); });
    return text.take();
}

[[nodiscard]] inline std::string describeHeatmap(const Krate::Plugins::ModHeatmap& heatmap) {
    using Krate::Plugins::ModHeatmap;
    DescriptionText text("ModHeatmap");
    text.add("mode", heatmap.getMode());
    for (int row = 0; row < ModHeatmap::kMaxSources; ++row) {
        for (int column = 0; column < ModHeatmap::kMaxDestinations; ++column) {
            const ModHeatmap::CellData cell = heatmap.cellAt(row, column);
            if (cell.active)
                text.add("row", row).add("column", column).add("amount", cell.amount);
        }
    }
    return text.take();
}

[[nodiscard]] inline std::string describeModRing(const Krate::Plugins::ModRingIndicator& ring) {
    DescriptionText text("ModRingIndicator");
    text.add("base", ring.getBaseValue())
        .add("destination", ring.getDestinationIndex())
        .add("width", ring.getStrokeWidth());
    for (const auto& arc : ring.getArcs()) {
        text.add("arc", arc.amount)
            .add("color", arc.color)
            .add("from", arc.sourceIndex)
            .add("to", arc.destIndex)
            .add("bypassed", arc.bypassed);
    }
    return text.take();
}

[[nodiscard]] inline std::string describeEnvelope(const Krate::Plugins::ADSRDisplay& envelope) {
    DescriptionText text("ADSRDisplay");
    text.add("attack", envelope.getAttackMs())
        .add("decay", envelope.getDecayMs())
        .add("sustain", envelope.getSustainLevel())
        .add("release", envelope.getReleaseMs())
        .add("peak", envelope.getPeakLevel())
        .add("attack-curve", envelope.getAttackCurve())
        .add("decay-curve", envelope.getDecayCurve())
        .add("release-curve", envelope.getReleaseCurve())
        .add("bezier", envelope.getBezierEnabled())
        .add("attack-max", envelope.getAttackMaxMs())
        .add("decay-max", envelope.getDecayMaxMs())
        .add("release-max", envelope.getReleaseMaxMs())
        .add("dot", envelope.isPlaybackDotVisible());
    if (envelope.isPlaybackDotVisible())
        text.add("dot-at", envelope.getPlaybackDotPosition());
    text.add("fill", envelope.getFillColor())
        .add("stroke", envelope.getStrokeColor())
        .add("background", envelope.getBackgroundColor())
        .add("grid", envelope.getGridColor())
        .add("points", envelope.getControlPointColor())
        .add("text", envelope.getTextColor())
        .add("attack-band", envelope.getAttackBandColor())
        .add("decay-band", envelope.getDecayBandColor())
        .add("sustain-band", envelope.getSustainBandColor())
        .add("release-band", envelope.getReleaseBandColor());
    return text.take();
}

[[nodiscard]] inline std::string describePitchEnvelope(const Krate::Plugins::PitchEnvelopeDisplay& envelope) {
    return DescriptionText("PitchEnvelopeDisplay")
        .add("start", envelope.getStartNormalized())
        .add("end", envelope.getEndNormalized())
        .add("time", envelope.getTimeNormalized())
        .add("curve", envelope.getCurveNormalized())
        .add("knee", envelope.getKneeEnabled())
        .add("mid-pitch", envelope.getMidPitchNormalized())
        .add("mid-fraction", envelope.getMidFractionNormalized())
        .add("curve-2", envelope.getCurve2Normalized())
        .add("background", envelope.getBackgroundColor())
        .add("grid", envelope.getGridColor())
        .add("stroke", envelope.getStrokeColor())
        .add("fill", envelope.getFillColor())
        .add("handle", envelope.getHandleColor())
        .add("active-handle", envelope.getHandleActiveColor())
        .add("text", envelope.getTextColor())
        .take();
}

[[nodiscard]] inline std::string describeToggle(const Krate::Plugins::ToggleButton& toggle) {
    DescriptionText text("ToggleButton");
    text.add("title", toggle.getTitle())
        .add("title-at", toggle.getTitlePosition())
        .add("icon", toggle.getIconStyle())
        .add("on-points", toggle.getOnOrientation())
        .add("off-points", toggle.getOffOrientation())
        .add("on", toggle.getOnColor())
        .add("off", toggle.getOffColor())
        .add("frame", toggle.getFrameColor())
        .add("hover", toggle.getHoverColor())
        .add("icon-size", toggle.getIconSize())
        .add("stroke-width", toggle.getStrokeWidth())
        .add("radius", toggle.getCornerRadius());
    if (const auto* font = toggle.getFont())
        text.add("font", font->getName().getString()).add("font-size", font->getSize());
    return text.take();
}

[[nodiscard]] inline std::string describeIconSegments(const Krate::Plugins::IconSegmentButton& segments) {
    return DescriptionText("IconSegmentButton")
        .add("selected", segments.getSelectedSegment())
        .add("names", segments.getSegmentNames())
        .add("icons", segments.getSegmentIcons())
        .add("layout", segments.getLayoutMode())
        .add("selected-color", segments.getSelectedColor())
        .add("unselected-color", segments.getUnselectedColor())
        .add("frame", segments.getFrameColor())
        .add("highlight", segments.getHighlightColor())
        .add("radius", segments.getRoundRadius())
        .add("icon-size", segments.getIconSize())
        .add("stroke-width", segments.getStrokeWidth())
        .add("font", segments.getTextFontName())
        .add("font-size", segments.getTextFontSize())
        .take();
}

[[nodiscard]] inline std::string describeMorphPad(const Krate::Plugins::XYMorphPad& pad) {
    return DescriptionText("XYMorphPad")
        .add("x", pad.getMorphX())
        .add("y", pad.getMorphY())
        .add("modulation-x", pad.getModulationRangeX())
        .add("modulation-y", pad.getModulationRangeY())
        .add("bottom-left", pad.getColorBottomLeft())
        .add("bottom-right", pad.getColorBottomRight())
        .add("top-left", pad.getColorTopLeft())
        .add("top-right", pad.getColorTopRight())
        .add("cursor", pad.getCursorColor())
        .add("label", pad.getLabelColor())
        .add("crosshair", pad.getCrosshairOpacity())
        .add("grid", pad.getGridSize())
        .take();
}

/// The controls of plugins/shared/src/ui. A derived class stands before its base.
[[nodiscard]] inline std::optional<std::string> describeSharedControl(const VSTGUI::CView& view) {
    namespace Shared = Krate::Plugins;

    if (const auto* knob = dynamic_cast<const Shared::SyncableArcKnob*>(&view))
        return describeKnob("SyncableArcKnob", *knob).add("sync-parameter", knob->getSyncParamId()).take();
    if (const auto* knob = dynamic_cast<const Shared::ArcKnob*>(&view))
        return describeKnob("ArcKnob", *knob).take();
    if (const auto* lane = dynamic_cast<const Shared::ArpLaneEditor*>(&view)) {
        DescriptionText text = describeSteps("ArpLaneEditor", *lane);
        addLane(text, *lane);
        return text.add("name", lane->getLaneName())
            .add("accent", lane->getAccentColor())
            .add("minimum", lane->getDisplayMin())
            .add("maximum", lane->getDisplayMax())
            .add("top", lane->getTopLabel())
            .add("bottom", lane->getBottomLabel())
            .add("scale", lane->getScaleType())
            .add("euclidean", lane->isEuclideanEnabled())
            .add("euclidean-hits", lane->getEuclideanHits())
            .add("euclidean-steps", lane->getEuclideanSteps())
            .add("euclidean-rotation", lane->getEuclideanRotation())
            .take();
    }
    if (const auto* steps = dynamic_cast<const Shared::StepPatternEditor*>(&view))
        return describeSteps("StepPatternEditor", *steps).take();
    if (const auto* lane = dynamic_cast<const Shared::ArpModifierLane*>(&view))
        return describeLane("ArpModifierLane", *lane);
    if (const auto* lane = dynamic_cast<const Shared::ArpConditionLane*>(&view))
        return describeLane("ArpConditionLane", *lane);
    if (const auto* lane = dynamic_cast<const Shared::ArpChordLane*>(&view))
        return describeLane("ArpChordLane", *lane);
    if (const auto* lane = dynamic_cast<const Shared::ArpInversionLane*>(&view))
        return describeLane("ArpInversionLane", *lane);
    if (const auto* envelope = dynamic_cast<const Shared::ADSRDisplay*>(&view))
        return describeEnvelope(*envelope);
    if (const auto* envelope = dynamic_cast<const Shared::PitchEnvelopeDisplay*>(&view))
        return describePitchEnvelope(*envelope);
    if (const auto* pad = dynamic_cast<const Shared::XYMorphPad*>(&view))
        return describeMorphPad(*pad);
    if (const auto* toggle = dynamic_cast<const Shared::ToggleButton*>(&view))
        return describeToggle(*toggle);
    if (const auto* segments = dynamic_cast<const Shared::IconSegmentButton*>(&view))
        return describeIconSegments(*segments);
    if (const auto* button = dynamic_cast<const Shared::ActionButton*>(&view)) {
        return DescriptionText("ActionButton")
            .add("icon", button->getIconStyle())
            .add("color", button->getColor())
            .add("pressed-color", button->getPressedColor())
            .add("icon-size", button->getIconSize())
            .add("stroke-width", button->getStrokeWidth())
            .take();
    }
    if (const auto* button = dynamic_cast<const Shared::OutlineBrowserButton*>(&view))
        return DescriptionText("OutlineBrowserButton").add("title", button->title()).take();
    if (const auto* slider = dynamic_cast<const Shared::BipolarSlider*>(&view)) {
        return DescriptionText("BipolarSlider")
            .add("bipolar", slider->getBipolarValue())
            .add("fill", slider->getFillColor())
            .add("track", slider->getTrackColor())
            .add("center", slider->getCenterTickColor())
            .take();
    }
    if (const auto* selector = dynamic_cast<const Shared::OscillatorTypeSelector*>(&view)) {
        return DescriptionText("OscillatorTypeSelector")
            .add("type", selector->getCurrentIndex())
            .add("open", selector->isPopupOpen())
            .add("identity", selector->getIdentity())
            .add("color", selector->getIdentityColor())
            .take();
    }
    if (const auto* selector = dynamic_cast<const Shared::LfoShapeSelector*>(&view)) {
        return DescriptionText("LfoShapeSelector")
            .add("shape", selector->getCurrentIndex())
            .add("open", selector->isPopupOpen())
            .add("color", selector->getHighlightColor())
            .take();
    }
    if (const auto* zoom = dynamic_cast<const Shared::ZoomSegmentButton*>(&view))
        return DescriptionText("ZoomSegmentButton").add("step", zoom->getSelectedSegment()).take();
    if (const auto* zoom = dynamic_cast<const Shared::ZoomOptionMenu*>(&view))
        return DescriptionText("ZoomOptionMenu").add("step", zoom->getCurrentIndex()).take();
    return std::nullopt;
}

/// The views of plugins/shared/src/ui that are no CControl.
[[nodiscard]] inline std::optional<std::string> describeSharedDisplay(const VSTGUI::CView& view) {
    namespace Shared = Krate::Plugins;

    if (const auto* fieldset = dynamic_cast<const Shared::FieldsetContainer*>(&view)) {
        return DescriptionText("FieldsetContainer")
            .add("title", fieldset->getTitle())
            .add("color", fieldset->getColor())
            .add("title-color", fieldset->getTitleColor())
            .add("radius", fieldset->getCornerRadius())
            .add("line-width", fieldset->getLineWidth())
            .add("font-size", fieldset->getTitleFontSize())
            .take();
    }
    if (const auto* button = dynamic_cast<const Shared::OutlineButton*>(&view))  // OutlineActionButton too
        return DescriptionText("OutlineButton").add("title", button->title()).take();
    if (const auto* overlay = dynamic_cast<const Shared::ADSRExpandedOverlayView*>(&view))
        return DescriptionText("ADSRExpandedOverlayView").add("open", overlay->isOpen()).take();
    if (const auto* browser = dynamic_cast<const Shared::PresetBrowserView*>(&view)) {
        return DescriptionText("PresetBrowserView")
            .add("open", browser->isOpen())
            .add("description", browser->descriptionTextForTest())
            .add("load-error", browser->loadErrorShownForTest())
            .take();
    }
    if (const auto* dialog = dynamic_cast<const Shared::SavePresetDialogView*>(&view))
        return DescriptionText("SavePresetDialogView").add("open", dialog->isOpen()).take();
    if (const auto* tabs = dynamic_cast<const Shared::CategoryTabBar*>(&view))
        return DescriptionText("CategoryTabBar").add("selected", tabs->getSelectedTab()).take();
    if (const auto* lanes = dynamic_cast<const Shared::ArpLaneContainer*>(&view)) {
        return DescriptionText("ArpLaneContainer")
            .add("lanes", lanes->getLaneCount())
            .add("scroll", lanes->getScrollOffset())
            .add("content", lanes->getTotalContentHeight())
            .add("viewport", lanes->getViewportHeight())
            .take();
    }
    if (const auto* grid = dynamic_cast<const Shared::ModMatrixGrid*>(&view))
        return describeGrid(*grid);
    if (const auto* heatmap = dynamic_cast<const Shared::ModHeatmap*>(&view))
        return describeHeatmap(*heatmap);
    if (const auto* ring = dynamic_cast<const Shared::ModRingIndicator*>(&view))
        return describeModRing(*ring);
    if (const auto* dots = dynamic_cast<const Shared::EuclideanDotDisplay*>(&view)) {
        return DescriptionText("EuclideanDotDisplay")
            .add("hits", dots->getHits())
            .add("steps", dots->getSteps())
            .add("rotation", dots->getRotation())
            .add("radius", dots->getDotRadius())
            .add("accent", dots->getAccentColor())
            .take();
    }
    if (const auto* chaos = dynamic_cast<const Shared::ChaosModDisplay*>(&view)) {
        return DescriptionText("ChaosModDisplay")
            .add("speed", chaos->getSpeed())
            .add("color", chaos->getColor())
            .take();
    }
    if (const auto* lfo = dynamic_cast<const Shared::LfoWaveformDisplay*>(&view))
        return DescriptionText("LfoWaveformDisplay").add("color", lfo->getColor()).take();
    if (const auto* rungler = dynamic_cast<const Shared::RunglerDisplay*>(&view))
        return DescriptionText("RunglerDisplay").add("color", rungler->getColor()).take();
    if (const auto* sampleHold = dynamic_cast<const Shared::SampleHoldDisplay*>(&view))
        return DescriptionText("SampleHoldDisplay").add("color", sampleHold->getColor()).take();
    if (const auto* randomMod = dynamic_cast<const Shared::RandomModDisplay*>(&view))
        return DescriptionText("RandomModDisplay").add("color", randomMod->getColor()).take();
    if (const auto* banner = dynamic_cast<const Shared::UpdateBannerView*>(&view))
        return DescriptionText("UpdateBannerView").add("shown", banner->isVisible()).take();
    if (dynamic_cast<const Shared::CheckForUpdatesButton*>(&view) != nullptr)
        return DescriptionText("CheckForUpdatesButton").take();
    if (dynamic_cast<const Shared::VersionLabel*>(&view) != nullptr)
        return DescriptionText("VersionLabel").take();
    return std::nullopt;
}

/// Everything that the public getters of a custom view of plugins/shared/src/ui tell; nullopt for a class that is not
/// one of them. The plugin's own `describe` hook is asked first: a plugin's class that derives from a shared one is
/// described here as its base, without what it adds.
[[nodiscard]] inline std::optional<std::string> describeSharedView(VSTGUI::CView& view) {
    if (auto text = describeSharedControl(view))
        return text;
    return describeSharedDisplay(view);
}

} // namespace Krate::TestSupport::EditorWindowsProbeDetail

#endif
