#pragma once

// ==============================================================================
// Visibility rules: controls that a parameter shows and hides
// ==============================================================================
// The controller watches the parameter of each rule for every open window and applies the rule to the frame of that
// window (Controller::windowOpened).
//
// The mode switch destroys and builds the panels, so a control is looked up by its tag at every change and never kept.
// Several controls may have one tag (a knob and its readout).
//
// Delay Time / Note Value are not here: DelayTimeSyncController swaps their tags.
// ==============================================================================

#include "plugin_ids.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace Iterum {

struct VisibilityRule {
    /// What the rule shows and hides: every control with one of the tags, or the group that holds the first control
    /// with the first tag.
    enum class Target : std::uint8_t { Controls, Group };

    Steinberg::Vst::ParamID parameter = 0;
    float from = 0.0F;   ///< shown while from <= normalized value < below
    float below = 0.0F;
    Target target = Target::Controls;
    std::vector<std::int32_t> tags;
};

[[nodiscard]] inline std::vector<VisibilityRule> visibilityRules() {
    using Target = VisibilityRule::Target;
    constexpr float kNoLowerEnd = -1.0F;
    constexpr float kNoUpperEnd = 2.0F;
    constexpr std::int32_t kDigitalAgeLabelTag = 9902;  // DigitalAgeLabel in editor.uidesc
    constexpr float kFirstMathematical = 14.0F / 19.0F;
    constexpr float kCustom = 0.99F;  // pattern 18 is at 18/19 = 0.947, so this selects only 19

    return {
        // Age: hidden while Era is Pristine (0.0), shown for 80s (0.5) and Lo-Fi (1.0)
        {.parameter = kDigitalEraId, .from = 0.25F, .below = kNoUpperEnd, .tags = {kDigitalAgeLabelTag, kDigitalAgeId}},

        // Note Value: only the mathematical patterns (14-18) take their base time from it; Custom (19) has its editor
        {.parameter = kMultiTapTimingPatternId,
         .from = kFirstMathematical,
         .below = 1.0F,
         .target = Target::Group,
         .tags = {kMultiTapNoteValueId}},
        // TAP PATTERN (specs/iterum-tap-editor/design.md section 6): the group and the editor (920) are always
        // visible; Snap, Length, their labels and Reset show only for Custom, Copy for every other pattern
        {.parameter = kMultiTapTimingPatternId,
         .from = kCustom,
         .below = kNoUpperEnd,
         .tags = {kMultiTapSnapDivisionId, kMultiTapCustomLengthId, kMultiTapPatternEditorLabelTagId,
                  kMultiTapResetPatternButtonTagId}},
        {.parameter = kMultiTapTimingPatternId,
         .from = kNoLowerEnd,
         .below = kCustom,
         .tags = {kMultiTapCopyPatternButtonTagId}},

        // Freeze: one group per pattern type (0.0, 0.333, 0.667, 1.0), with the limits between them
        {.parameter = kFreezePatternTypeId,  // Euclidean
         .from = -0.01F,
         .below = 0.166F,
         .target = Target::Group,
         .tags = {kFreezeEuclideanStepsId}},
        {.parameter = kFreezePatternTypeId,  // Granular Scatter
         .from = 0.166F,
         .below = 0.5F,
         .target = Target::Group,
         .tags = {kFreezeGranularDensityId}},
        {.parameter = kFreezePatternTypeId,  // Harmonic Drones
         .from = 0.5F,
         .below = 0.833F,
         .target = Target::Group,
         .tags = {kFreezeDroneVoiceCountId}},
        {.parameter = kFreezePatternTypeId,  // Noise Bursts
         .from = 0.833F,
         .below = 1.01F,
         .target = Target::Group,
         .tags = {kFreezeNoiseColorId}},
    };
}

/// Shows or hides every control in @p frame that has one of @p tags.
inline void applyVisibility(const VSTGUI::CFrame& frame, const std::vector<std::int32_t>& tags, bool visible) {
    std::vector<VSTGUI::CControl*> controls;
    frame.getChildViewsOfType<VSTGUI::CControl>(controls, true);
    for (auto* control : controls) {
        if (std::find(tags.begin(), tags.end(), control->getTag()) != tags.end()) {
            control->setVisible(visible);
            control->invalid();
        }
    }
}

/// The container below @p container that holds the first control with @p tag, or nullptr. It walks down, because a view
/// knows its parent only while it is attached.
[[nodiscard]] inline VSTGUI::CViewContainer* findGroupOf(VSTGUI::CViewContainer& container, std::int32_t tag) {
    for (VSTGUI::ViewIterator it(&container); *it; ++it) {
        if (const auto* control = dynamic_cast<VSTGUI::CControl*>(*it); control != nullptr && control->getTag() == tag) {
            return &container;
        }
        if (auto* child = (*it)->asViewContainer()) {
            if (auto* found = findGroupOf(*child, tag)) {
                return found;
            }
        }
    }
    return nullptr;
}

/// Shows or hides the container of the first control in @p frame that has @p tag, with all that is in it.
inline void applyGroupVisibility(VSTGUI::CFrame& frame, std::int32_t tag, bool visible) {
    if (auto* group = findGroupOf(frame, tag)) {
        group->setVisible(visible);
        group->invalid();
    }
}

/// Shows what @p rule asks for at @p normalized, the value of its parameter.
inline void applyRule(VSTGUI::CFrame& frame, const VisibilityRule& rule, Steinberg::Vst::ParamValue normalized) {
    const auto value = static_cast<float>(normalized);
    const bool visible = value >= rule.from && value < rule.below;
    if (rule.target == VisibilityRule::Target::Group) {
        applyGroupVisibility(frame, rule.tags.front(), visible);
    } else {
        applyVisibility(frame, rule.tags, visible);
    }
}

} // namespace Iterum
