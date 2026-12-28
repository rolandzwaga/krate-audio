// The rule registry (specs/krate-demo-phase7/plan.md section 3.3, PD17; spec FR-033; specs/krate-demo-phase12/plan.md
// section 3.8; specs/krate-demo-phase25/plan.md section 3.12; specs/krate-demo-phase22/plan.md section 3.1). For the
// rules and their number see `RULES`. `action_failed` is not in the registry (DS9): it is a run-time finding.

export type RuleId =
  // Errors.
  | 'file_too_large' | 'not_json' | 'schema_version_unsupported' | 'schema_violation' | 'noncanonical_name'
  | 'plugin_mismatch' | 'plugin_version_incompatible'
  | 'unknown_parameter' | 'parameter_read_only' | 'ramp_not_automatable' | 'value_out_of_range' | 'not_a_step_value'
  | 'ramp_on_stepped_parameter'
  | 'unknown_preset' | 'unknown_page'
  | 'action_not_supported' | 'midi_control_unavailable' | 'presentation_unavailable' | 'unknown_element'
  | 'unsupported_action' | 'invalid_action_arguments' | 'element_unavailable' | 'too_many_highlights'
  | 'midi_value_out_of_range' | 'midi_events_out_of_order' | 'unmatched_note_off' | 'note_retriggered' | 'unknown_pattern'
  | 'missing_note_off' | 'note_past_segment_end' | 'pedal_not_released'
  | 'segments_out_of_order' | 'segments_overlap' | 'contradictory_parameter' | 'transition_past_segment_end'
  | 'transition_crosses_state_change' | 'settle_too_short' | 'duplicate_marker' | 'segment_not_ended'
  | 'duration_out_of_limits' | 'narration_wait_not_quiet'
  | 'run_configuration_unsupported' | 'plugin_has_no_event_input' | 'plugin_has_no_audio_output'
  | 'unknown_narration_segment' | 'unknown_demo_segment' | 'narration_link_mismatch' | 'duplicate_id' | 'unsafe_key'
  | 'unknown_reference' | 'unknown_feature' | 'provenance_out_of_bounds'
  // Warnings.
  | 'plugin_version_differs' | 'run_differs_from_target' | 'too_many_simultaneous_changes' | 'feature_not_demonstrated'
  | 'change_not_heard' | 'narration_overruns_segment' | 'narration_wait_too_short' | 'narration_wait_missing'
  | 'controller_not_returned'
  // Review.
  | 'needs_review' | 'unreferenced_narration';
export type Severity = 'error' | 'warning' | 'review';
export type RulePhase = 'bytes' | 'version' | 'schema' | 'semantic' | 'quality';
export interface RuleDef {
  readonly id: RuleId; readonly severity: Severity; readonly phase: RulePhase;
  readonly planCheck: number | null;   // plan §11 check 1..16
  readonly constraint: number | null;  // plan §9.5 constraint 1..8
  readonly needsContext: boolean;      // FR-070: true exactly when the rule fixture has a context.json
  readonly trigger: string;            // FORMAT.md "Triggered when"
  readonly fixHint: string;            // the default fix hint; a finding may name the canonical form or value
}

/** One row; `needsContext` last because few rules set it. */
function rule(
  id: RuleId, severity: Severity, phase: RulePhase, planCheck: number | null, constraint: number | null,
  trigger: string, fixHint: string, needsContext = false,
): RuleDef {
  return Object.freeze({ id, severity, phase, planCheck, constraint, needsContext, trigger, fixHint });
}

// The text is written for the author of a demo file and printed by FORMAT.md's rule table: limits are named by their
// key in the limits table, never restated as numbers here.
export const RULES: readonly RuleDef[] = Object.freeze([
  // Check 1: the bytes, the version and the structure.
  rule('file_too_large', 'error', 'bytes', 1, null,
    'The file is larger than `fileBytesMax` bytes. Nothing else is checked.',
    'Make the file smaller: fewer segments or actions, or shorter narration text.'),
  rule('not_json', 'error', 'bytes', 1, null,
    'The bytes are not one JSON value in UTF-8: they do not decode as UTF-8 (UTF-16 is refused) or do not parse.',
    'Save the file as UTF-8 JSON (a leading byte order mark is ignored) and fix the syntax error the message names.'),
  rule('schema_version_unsupported', 'error', 'version', 1, null,
    '`schemaVersion` is present but is not 1, the only version read. Nothing else is checked.',
    'Write `"schemaVersion": 1` and follow the version 1 format.'),
  rule('schema_violation', 'error', 'schema', 1, null,
    'A member is missing, not allowed, of the wrong type, or outside a count, length or value bound of the format.',
    'Change the member at the path to match the field reference: the required members, the type and the bound the message names.'),
  rule('noncanonical_name', 'error', 'schema', 1, null,
    'A known alternative spelling is used, such as `"type": "parameter"`, `"args"` or a segment `description`. It is refused, never rewritten.',
    'Use the canonical name the finding gives, such as `"type": "set_parameter"`, `"arguments"` or `purpose`.'),
  // Check 2: plugin identity and version.
  rule('plugin_mismatch', 'error', 'semantic', 2, null,
    '`pluginId` is not the plugin ID of the catalog.',
    'Set `pluginId` to the plugin ID the authoring pack\'s catalog names.'),
  rule('plugin_version_incompatible', 'error', 'semantic', 2, null,
    '`pluginVersion` has another first component than the plugin build\'s version, or is newer than it (compared as dotted integers).',
    'Write the demo for the plugin build the finding names: set `pluginVersion` to its version and use its catalog.',
    true),
  // Checks 3 to 6: parameters.
  rule('unknown_parameter', 'error', 'semantic', 3, 1,
    'A `parameterId` (in an action or a segment\'s `entry`) names no parameter of the catalog.',
    'Use a parameter ID from the catalog; `allowed` lists the nearest ones.'),
  rule('parameter_read_only', 'error', 'semantic', 4, 2,
    'A set, ramp or sweep targets a parameter the catalog marks read-only.',
    'Remove the action: a read-only parameter only shows a value. Change a writable parameter instead.'),
  rule('ramp_not_automatable', 'error', 'semantic', 4, null,
    'A `set_parameter` with `rampDurationMs`, or a `sweep_parameter`, targets a parameter the catalog marks not automatable.',
    'Set the parameter instantly (leave out `rampDurationMs`) instead of ramping or sweeping it.'),
  rule('value_out_of_range', 'error', 'semantic', 5, 3,
    'A `value`, `from` or `to` is outside the normalized range 0 to 1.',
    'Write the normalized value, a number from 0 to 1.'),
  rule('not_a_step_value', 'error', 'semantic', 6, 3,
    'The value of a discrete, enumerated or boolean parameter is not within 1e-6 of one of its steps.',
    'Use one of the step values `allowed` lists, written as the normalized number (a step\'s name is not accepted).'),
  rule('ramp_on_stepped_parameter', 'error', 'semantic', 6, null,
    'A ramp or sweep targets a discrete, enumerated or boolean parameter.',
    'Set the parameter instantly to one of its step values: ramps and sweeps apply to continuous parameters only.'),
  // Checks 7 and 8: presets and pages.
  rule('unknown_preset', 'error', 'semantic', 7, null,
    'A `presetId` (in a segment\'s `entry` or a `load_preset` action) names no preset of the catalog.',
    'Use a preset ID from the catalog; `allowed` lists the nearest ones.'),
  rule('unknown_page', 'error', 'semantic', 8, null,
    'A `pageId` (in a segment\'s `entry` or a `select_page` action) names no page of the catalog.',
    'Use a page ID from the catalog; `allowed` lists the nearest ones.'),
  // Check 9: what the host supports.
  rule('action_not_supported', 'error', 'semantic', 9, 1,
    'A `pageId` (in a segment\'s `entry` or a `select_page` action) names a page that no tab of the plugin\'s presentation schema shows.',
    'Use a page `allowed` lists, or remove the `pageId` or the action: this page cannot be selected.',
    true),
  rule('midi_control_unavailable', 'error', 'semantic', 9, null,
    'The plugin does not listen to this controller on this channel, or has no programs there; the controller moves a parameter of the catalog; or the catalog does not say what the plugin listens to, because it has no `midiControllers`.',
    'Use a controller and a channel that `midiControllers` of the catalog lists without a `parameterId`, or for a `program_change` a channel of `midiPrograms`. Change a parameter of the catalog with `set_parameter`. When the catalog has neither list, run `krate-demo metadata` again.'),
  rule('presentation_unavailable', 'error', 'semantic', 9, null,
    'A `presentation` or `select_page` action, or a segment\'s `entry.pageId` or `entry.panels`, is used, but no presentation schema of API version 1 for this plugin is available to check it against: the catalog lists no `elements`.',
    'The snapshot has no presentation schema: it was made before Krate Demo stored one, or the plugin build has no Presentation API. Run `krate-demo metadata` again with a build that has it, or remove the presentation actions.'),
  rule('unknown_element', 'error', 'semantic', 9, 2,
    'An `elementId` (in a presentation action or a member of a segment\'s `entry.panels`) names no element of the plugin\'s presentation schema.',
    'Use an element ID from the presentation schema; `allowed` lists the nearest ones.',
    true),
  rule('unsupported_action', 'error', 'semantic', 9, null,
    'The presentation action is not one of the actions its element allows; a member of `entry.panels` needs an element that allows `expand` or `collapse`; or `clear_all_highlights` is used with a plugin that shows no highlights.',
    'Use an action the element allows (`allowed` lists them), or target another element.',
    true),
  rule('invalid_action_arguments', 'error', 'semantic', 9, null,
    'A presentation action carries `arguments` it does not take: only `highlight` takes them, a `style` from the schema\'s highlight styles and a `durationMs` from 1 to 600000.',
    'Remove `arguments`, or give `highlight` a `style` from the schema\'s highlight styles and a `durationMs` in range.',
    true),
  rule('element_unavailable', 'error', 'semantic', 9, null,
    'The element does not show at that point of the segment: a tab above it is not selected, a panel around it is collapsed, or an open panel covers it (`coveredWhileExpanded` of the catalog).',
    'Select the tab, expand the panel or collapse the covering panel that `allowed` names in an earlier action, or start the segment that way (`entry.pageId`, `entry.panels`).',
    true),
  rule('too_many_highlights', 'error', 'semantic', 9, null,
    'A `highlight` starts while as many other elements are highlighted as the plugin allows (`maxHighlights` of the catalog). A highlight with a `durationMs` counts until `settleMs` after its end.',
    'Remove a highlight that `allowed` names first (`clear_highlight`, `clear_all_highlights`), or give it a `durationMs` that ends earlier.',
    true),
  // Checks 10 and 11: MIDI.
  rule('midi_value_out_of_range', 'error', 'semantic', 10, null,
    'A MIDI number is missing or outside its range: note 0 to 127, velocity 1 to 127 (0 to 127 on a note-off), channel 0 to 15, controller 0 to 127, the value of a controller 0 to 127, of a pitch bend 0 to 16383, program 0 to the plugin\'s number of programs minus 1.',
    'Bring the number into the range `allowed` states.'),
  rule('midi_events_out_of_order', 'error', 'semantic', 10, null,
    'The `timeMs` values of one `play_events` list, or of a pattern, decrease.',
    'Order the events by `timeMs`, never decreasing.'),
  rule('unmatched_note_off', 'error', 'semantic', 10, null,
    'A `noteOff` has no earlier held `noteOn` of the same channel and note in the same action.',
    'Remove the note-off, or add the matching note-on before it in the same action.'),
  rule('note_retriggered', 'error', 'semantic', 10, null,
    'A `noteOn` comes for a channel and note that is still held (between its note-on and its note-off).',
    'Send the note-off before the next note-on of the same note, or play another note.'),
  rule('unknown_pattern', 'error', 'semantic', 10, null,
    'A `play_pattern` action\'s `patternId` names no pattern of the catalog.',
    'Use a pattern ID from the catalog; `allowed` lists the nearest ones.'),
  rule('missing_note_off', 'error', 'semantic', 11, 6,
    'A `noteOn` of `play_events` or of a pattern has no later `noteOff` of the same channel and note in the same action.',
    'Add the matching `noteOff` to the same action.'),
  rule('note_past_segment_end', 'error', 'semantic', 11, 7,
    'A note-off falls after the segment\'s end, the cursor after its last action.',
    'End the note earlier, or lengthen the segment with a `wait` after it.'),
  rule('pedal_not_released', 'error', 'semantic', null, 7,
    'The sustain pedal is still down (controller 64 at 64 or more) after its last movement in the segment.',
    'Lift the pedal before the segment ends: a `sustain_pedal` with `"down": false`.'),
  // Check 12: the timeline.
  rule('segments_out_of_order', 'error', 'semantic', 12, null,
    'The segments are not listed in increasing `startTimeMs`.',
    'List the segments in the order of their `startTimeMs`.'),
  rule('segments_overlap', 'error', 'semantic', 12, null,
    'A segment starts before the previous segment ends (its `startTimeMs` plus its duration).',
    'Move the later `startTimeMs` to or after the end of the previous segment, or shorten the previous segment.'),
  rule('contradictory_parameter', 'error', 'semantic', 12, 4,
    'Two ramps or sweeps of one parameter overlap, or the parameter is set while its ramp or sweep runs. The same holds for the ramps and values of one controller.',
    'Let the running transition end first (add a `wait`), or drop one of the two instructions.'),
  rule('transition_past_segment_end', 'error', 'semantic', 12, null,
    'A ramp or sweep of a parameter, or a movement of a controller, ends after the segment\'s end.',
    'Shorten the transition, or add a `wait` so the segment lasts until it ends.'),
  rule('transition_crosses_state_change', 'error', 'semantic', 12, null,
    'A ramp or sweep of any parameter, or a ramp of a controller, is still running at a `load_preset`, a `program_change` or an instant set of a non-automatable parameter; or a controller is not at its default, or the pedal is down, at a `load_preset` or a `program_change`.',
    'Add a `wait` so the transition ends before the preset load or the set.'),
  rule('settle_too_short', 'error', 'semantic', 12, null,
    'After a must-complete action or a `program_change`, the next fixed-time or must-complete action of the segment comes less than `settleMs` later; or a parameter change or a movement of a controller comes less than `settleMs` before or after a `program_change`.',
    'Put a `wait` of at least `settleMs` after the must-complete action.'),
  rule('duplicate_marker', 'error', 'semantic', 12, null,
    'Two `capture_marker` actions of one segment have the same `marker`.',
    'Give each marker of a segment its own ID.'),
  rule('segment_not_ended', 'error', 'semantic', 12, null,
    'A note\'s release (its note-off plus the plugin\'s tail, or `releaseAllowanceMs` when the tail is not known) ends after the segment\'s final cursor.',
    'End the segment with a `wait` long enough for the release to finish.'),
  rule('narration_wait_not_quiet', 'error', 'semantic', null, null,
    'At the end of a `wait` with `"untilNarrationEnds": true`, something that began before the wait goes on: a note still sounds (also one that the sustain pedal holds), a ramp or sweep still runs, a controller still moves, or a must-complete action or a `program_change` still settles.',
    'Let it end before the wait ends: start what the message names earlier, make it shorter, or make the wait longer.'),
  // Check 13: durations.
  rule('duration_out_of_limits', 'error', 'semantic', 13, 5,
    'A duration is outside its limit: a wait, ramp, sweep, note, segment or the whole run.',
    'Bring the duration into the range `allowed` states.'),
  // Check 14: audio and capture conditions the file and the run configuration decide.
  rule('run_configuration_unsupported', 'error', 'semantic', 14, null,
    'The run\'s sample rate is not one of the host\'s sample rates, or its block size is outside the host\'s range.',
    'Run at a sample rate and block size the host supports; `allowed` states them.',
    true),
  rule('plugin_has_no_event_input', 'error', 'semantic', 14, null,
    'The file plays notes, but the plugin has no event input.',
    'Remove the notes and patterns: this plugin cannot receive them.',
    true),
  rule('plugin_has_no_audio_output', 'error', 'semantic', 14, null,
    'The plugin has no audio output, so its sound cannot be recorded.',
    'No change to the file helps: demonstrate a plugin that has an audio output.',
    true),
  // Check 15: narration links and identifiers.
  rule('unknown_narration_segment', 'error', 'semantic', 15, null,
    'A segment\'s `narrationSegmentId` names no narration entry.',
    'Set `narrationSegmentId` to the `id` of the segment\'s narration entry, or add that entry.'),
  rule('unknown_demo_segment', 'error', 'semantic', 15, null,
    'A narration entry\'s `demoSegmentId`, or a shot\'s `segmentId`, names no segment.',
    'Use the `id` of an existing segment.'),
  rule('narration_link_mismatch', 'error', 'semantic', 15, null,
    'A segment and its narration entry do not name each other.',
    'Link each segment to exactly one narration entry, and that entry\'s `demoSegmentId` back to the segment.'),
  rule('duplicate_id', 'error', 'semantic', 15, null,
    'Two segments, or two narration entries, have the same ID, ignoring case; or two members of one `entry.panels` name the same element.',
    'Give each segment and each narration entry its own ID.'),
  rule('unsafe_key', 'error', 'semantic', 15, null,
    'A segment, narration or marker ID is a Windows reserved device name, such as `con`, `nul` or `com1`.',
    'Choose another ID.'),
  // Check 16 and constraint 2: references and features.
  rule('unknown_reference', 'error', 'semantic', 16, null,
    'A `{ "catalog": ... }` reference names no entry of the catalog.',
    'Reference an existing catalog ID, or cite the manual with a `{ "manual": ... }` anchor instead.'),
  rule('unknown_feature', 'error', 'semantic', null, 2,
    'A segment\'s `featureIds` names no feature of the catalog.',
    'Use a feature ID from the catalog; `allowed` lists the nearest ones.'),
  rule('provenance_out_of_bounds', 'error', 'semantic', null, null,
    'The `provenance` object is too large: too many members in one object, nested too deep, or too many bytes.',
    'Shorten `provenance`: it records where the file came from and holds a few short strings.'),
  // Warnings.
  rule('plugin_version_differs', 'warning', 'semantic', 2, null,
    '`pluginVersion` differs from the plugin build\'s version, with the same first component and not newer.',
    'Set `pluginVersion` to the build\'s version once the actions are checked against that build.',
    true),
  rule('run_differs_from_target', 'warning', 'semantic', 13, null,
    'The run\'s duration differs from `targetDurationMs` by more than `runDiffersFromTargetPercent` percent.',
    'Change the waits or `targetDurationMs` so the two agree.'),
  rule('too_many_simultaneous_changes', 'warning', 'quality', null, 8,
    'More than `simultaneousParametersMax` distinct parameters and controllers change (an instant set, or a ramp or sweep running) within one `simultaneousWindowMs` window.',
    'Spread the changes out with `wait` actions so a listener can follow each one.'),
  rule('feature_not_demonstrated', 'warning', 'quality', null, null,
    'A segment names a feature in `featureIds`, but none of its actions changes one of the feature\'s related parameters while a note sounds within `audibleWindowMs`.',
    'Change one of the feature\'s related parameters while a note sounds, or drop the feature from `featureIds`.'),
  rule('change_not_heard', 'warning', 'quality', null, null,
    'A parameter change (an instant set, or a ramp\'s span) has no note sounding within `audibleWindowMs` before or after it.',
    'Play a note around the change so it can be heard.'),
  rule('narration_overruns_segment', 'warning', 'quality', null, null,
    'A narration entry\'s `estimatedDurationMs` exceeds the time from its segment\'s start to the next segment\'s start (for the last segment, its duration).',
    'Shorten the narration text, or lengthen the segment.'),
  rule('narration_wait_too_short', 'warning', 'quality', null, null,
    'A narration entry\'s `estimatedDurationMs` exceeds the time from its segment\'s start to the end of the segment\'s first `wait` with `"untilNarrationEnds": true`.',
    'Make that wait longer, or shorten the narration text.'),
  rule('narration_wait_missing', 'warning', 'quality', null, null,
    'The `demoType` is `feature_deep_dive` or `sound_design_tutorial`, whose segments talk first and then let the viewer listen, but no segment has a `wait` with `"untilNarrationEnds": true` after which a note starts.',
    'Order a segment as talk, then listen: the voice explains, a `wait` with `"untilNarrationEnds": true` lasts until it has ended, then the notes play alone, and their release ends before the next segment starts.'),
  rule('controller_not_returned', 'warning', 'semantic', null, null,
    'After its last movement in the segment a controller is not at its default, the `default` that `midiControllers` of the catalog gives. A pedal that is down is `pedal_not_released` instead.',
    'Move the controller back to its default before the segment ends; `allowed` states the value.'),
  // Review items.
  rule('needs_review', 'review', 'semantic', 16, null,
    'A narration entry carries `needsReview`.',
    'Check the sentence against the manual; remove `needsReview` once it is confirmed.'),
  rule('unreferenced_narration', 'review', 'semantic', 16, null,
    'A narration entry has no `references`.',
    'Add a `{ "catalog": ... }` or `{ "manual": ... }` reference that supports the sentence.'),
]);

const BY_ID: ReadonlyMap<string, RuleDef> = new Map(RULES.map((r) => [r.id, r]));

/** The registry row of `id`; a RangeError for an ID outside the registry (`action_failed` is one, DS9). */
export function ruleOf(id: RuleId): RuleDef {
  const row = BY_ID.get(id);
  if (row === undefined) throw new RangeError(`rule ${id} is not in the registry`);
  return row;
}
