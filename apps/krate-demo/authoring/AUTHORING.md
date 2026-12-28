# Planning a demonstration for Krate Demo

This guide is for you, the author of a demo file (`demo.json`). Krate Demo replays the file on the real plugin,
records the plugin's editor and its sound, and adds the narration you write. It does exactly what the file says and
nothing else, apart from the pauses it may add so that a longer narration fits (see Capture markers and narration in
`FORMAT.md`), and it refuses a file that names anything the plugin does not have. Your work is the plan: which features
to show, with which notes and which changes, in which order, and what to say over each step, grounded in the plugin's
manual and its catalog.

The authoring pack holds this guide; `FORMAT.md`, the file format (every member, every action, how time works, every
rule the checker applies, the limits and the report); `demo-file.schema.json`, the same format as a JSON Schema;
`catalog.json`, every name a file for this plugin may use; and `examples/`, complete files the checker accepts for this
plugin. After an update of the plugin it can also hold `changes.json`, what changed since an earlier version. The manual
comes separately, from the person who asked you for the file. Where this guide illustrates something, it uses the
fictional plugin of `FORMAT.md`, `example_synth`.

## What you are given

Everything you plan from comes from three places: `catalog.json` in the pack, the manual, and the request of the
person who asked you for the file.

- Plugin identity and version: `catalog.json`, its `plugin` (ID, name, vendor, version), `snapshot` and
  `pluginBuild`.
- Parsed manual sections: your own reading of the manual you are given. Its heading ids are the anchors a manual
  reference cites.
- Extracted features and concepts: your own reading of the manual you are given. The catalog's `features` name the
  features a segment may declare.
- Parameter metadata: `catalog.json`, its `parameters`.
- Page/section metadata: `catalog.json`, its `pages`, and each parameter's `page` and `section`.
- Available presets: `catalog.json`, its `presets`.
- Available execution actions and capabilities: `catalog.json`, its `actions`, `elements`, `midiEventTypes`,
  `midiControllers`, `midiPrograms`, `patterns` and `limits`.
- Target video type and approximate duration: the request.
- Optional editorial preferences (audience, tone, depth, musical style): the request.

Nothing else is given. When the request leaves something open, choose plainly and say nothing about the plugin that
neither the manual nor the catalog supports (see Grounding).

## What you produce

You produce one file, `demo.json`, in the format `FORMAT.md` describes. It holds two linked parts and an optional
third:

- Execution plan: the `segments`, the machine-readable actions and their timing. Each segment is one step of the
  demonstration, with its place in the video (`startTimeMs`), an optional prepared state (`entry`) and its actions in
  the order they run.
- Narration script: the `narration`, the human-readable voiceover. There is exactly one entry per segment, linked both
  ways: the segment's `narrationSegmentId` names the entry, and the entry's `demoSegmentId` names the segment.
- Shot / visual plan (optional): the `shots`, a description of what should be visible during a segment.

How to hand the file back is in "The validation round trip".

## Demonstrating, not explaining

Explaining a feature is not the same as demonstrating it: a listener believes what they hear. Take a stable sub
oscillator as the example. A demonstration of it does this, in this order:

1. Play a suitable low note.
2. Establish a baseline sound.
3. Change the relevant synthesis parameter(s).
4. Let the listener hear the difference.
5. Explain what remained stable and why it matters.
6. Optionally compare before and after.

In a demo file, steps 1 to 4 are the actions of one segment: a `midi` action plays the note, a `wait` lets the
baseline sound, a `set_parameter` or `sweep_parameter` makes the change while the note still sounds (or before the
same note plays again), and another `wait` leaves time to hear it. Step 5 is the segment's narration entry. Step 6 is
the same note played again after the parameter is set back. For `example_synth`, the filter: hold a low note with
`filter.cutoff` low, then raise `filter.cutoff` while the same note sounds; the narration says what changed (the
brightness) and what stayed (the pitch).

Choose musical material that makes the feature audible; never demonstrate a feature with an unsuitable note or
sequence. A low note for a low register, a held note for a slow change, a chord for something that shapes several
voices. The catalog's `demonstrationHints`, `scenarioHints` and `patterns` hold material the plugin's maker suggests.

The checker warns about two ways a demonstration goes unheard: `feature_not_demonstrated` (a segment names a feature
in `featureIds`, but none of its actions changes one of the feature's related parameters while a note sounds) and
`change_not_heard` (a parameter change has no note sounding around it). Treat both as mistakes in the plan. A file
without them can still explain instead of demonstrate: the checker cannot judge whether a change is worth hearing.

## The eleven constraints

A demo file keeps these eleven constraints. The checker enforces seven of them: a file that breaks one has an error
and is never replayed. It warns about one. Three are yours alone: the checker cannot judge them, but its report helps.

1. Use only declared parameter IDs and action types. **The validator enforces this:** `unknown_parameter`,
   `action_not_supported`.
2. Avoid unsupported controls or features. **The validator enforces this:** `parameter_read_only`,
   `unknown_element`, `unknown_feature`.
3. Respect parameter ranges and discrete values. **The validator enforces this:** `value_out_of_range`,
   `not_a_step_value`.
4. Avoid contradictory parameter instructions. **The validator enforces this:** `contradictory_parameter`.
5. Provide sensible action durations and waits. **The validator enforces this:** `duration_out_of_limits`.
6. Ensure MIDI note-offs are sent. **The validator enforces this:** `missing_note_off`.
7. Avoid leaving sustained notes active. **The validator enforces this:** `note_past_segment_end`,
   `pedal_not_released`.
8. Avoid excessive simultaneous changes that make cause and effect unclear. **The validator warns:**
   `too_many_simultaneous_changes`.
9. Generate narration that matches the actual sequence. **Your responsibility.** The report's `outline` gives every
   action its resolved time (`atMs`, and `endMs` for one that lasts): check that each narration entry describes what
   its segment does, in that order.
10. Cite or internally reference documentation evidence for factual claims. **Your responsibility.** Give each
    narration entry its `references` (see Grounding); the report lists every entry without one as a review item,
    `unreferenced_narration`.
11. Flag uncertain claims for human review. **Your responsibility.** Mark the entry with `needsReview` and a reason;
    the report lists it as a review item, `needs_review`, for a person to check against the manual.

The checker applies more rules than these; the Rules table of `FORMAT.md` lists every one with how to fix it.

## Grounding

Every statement of your narration is one of four kinds of claim:

- Facts explicitly stated in the manual. Say them, and cite the manual.
- Facts supplied by plugin metadata. In the pack, that is `catalog.json`: names, ranges, steps, displayed values and
  related parameters. Say them, and cite the catalog ID.
- Reasonable demonstration suggestions. Your choice of notes, values and order; present it as a choice ("listen to a
  low note"), never as a fact about the plugin.
- Claims that are not supported by either source. Leave them out; if the demonstration needs one, flag it.

The rules:

- Never invent parameter behaviour, signal-flow details, technical specifications or product claims. A displayed value
  in the catalog is what the plugin shows, not a description of how it works.
- Put the source of each narration entry in its `references` (and of each segment in its `documentationReferences`):
  `{ "catalog": "<id>" }` for an ID of any catalog list, or `{ "manual": "<anchor>" }` for a manual heading anchor,
  written as the catalog's `documentationSectionIds` give them (for `example_synth`, `filter-cutoff`). The checker
  looks up every catalog ID but cannot look up a manual anchor: copy it exactly.
- Set `needsReview` with a `reason` on every narration entry whose claim you are not sure of. The file stays valid;
  the report lists the entry for a person to check against the manual.

## Demo types

A demo file declares its type in `demoType`. Each type has a section below that says whom it is for, which segments it has
and in which order. The next paragraphs hold for all of them.

**How long.** The length of a demonstration is the time its subject needs for its audience. Leave out every sentence and
every sound that does not help the subject. There is no length to fill and none to stay under. A length in the request is
a wish. When the request gives none, plan the segments first and write their sum into `targetDurationMs`. The only maximums
are the technical ones in the catalog's `limits`.

**Talk, then listen.** In this order the voice first says what the thing does. A `wait` with `"untilNarrationEnds": true`
lasts until the voice has ended. Then the plugin plays alone, and its release ends. Only then does the next segment start,
and the next voice with it. The wait ends no earlier than 300 ms after the recorded narration of its segment, because the
program makes it longer when the recording needs it (see Capture markers and narration in `FORMAT.md`). Let it end no
earlier than the narration's `estimatedDurationMs` after the segment's start, and let nothing that began before it still
sound or move when it ends. An individual feature deep dive and a sound-design tutorial are built this way. The other
types may use it but need not.

**A change that a viewer can see.** Some types need such changes, each of another parameter. During the change, the page
with the parameter's control is on screen from at least 0.1 seconds before the change starts until at least 0.6 seconds
after it has ended, all in one segment. In that time nothing covers the control (no open popup, no expanded panel that lies
over it), the same parameter has no other change, no preset loads, and no parameter that is not automatable is set. The
change leaves the parameter clearly different from the value it had: a continuous one by at least 0.10, where 0 to 1 is the
whole range, a stepped one by at least one step. After a preset load, a preset in the segment's `entry` included, or after a
set of a parameter that is not automatable, the value of every other parameter is unknown: set the parameter once before
you show its change. To show a page or a control, use a `select_page` or a `presentation` action. When the catalog's
`elements` is empty, neither is possible: then only change the parameters.

### Short feature walkthrough

Declare it with `demoType: "short_feature_walkthrough"`. This is the short form of a full feature walkthrough. It
shows a few of the plugin's features, one after the other, each demonstrated, not explained. This type needs a page or
control shown, at least two different parameters changed, and at least two changes that a viewer can see.

1. An opening segment that sets the scene: the sound the walkthrough starts from (the default, or a preset), played
   once, with no change. Its narration says what the video shows.
2. One segment per feature: a baseline, then the change (see "Demonstrating, not explaining"). Name the feature in the
   segment's `featureIds`.
3. A closing segment: the opening sound again, or a short phrase that sums up, under a narration entry that closes.

For `example_synth`: an opening chord on the default sound (`pattern.chord_stab`); a filter segment (`feature.filter`) that
shows the Filter page, holds a low note with `filter.cutoff` low and then opens it; an oscillator segment
(`feature.oscillator`) that shows the Main page and plays one note on the sine wave and the same note on the saw wave
(`osc.wave`); and a closing segment that plays the opening chord again. The pack's `examples/` hold a complete walkthrough
for the plugin you are writing for.

### Product overview

Declare it with `demoType: "product_overview"`. It introduces the plugin to a viewer who does not know it yet and wants to
find out whether it is something for them. Begin each segment's ID with the name of its step, as in `highlight_bass`.

1. `opening`: what the plugin is for, said over its default sound.
2. `highlight`: three to five characteristic sounds or features, one segment each. Say what the viewer hears, without
   parameter detail.
3. `closing`: what the plugin is for once more, in one sentence, over a sound the viewer knows by now.

An outline for `example_synth`:

- `opening`: the default sound with `pattern.chord_stab`, while the voice says what the plugin is for.
- `highlight_bass`: the preset `preset.bass.round` with `pattern.low_pulse`.
- `highlight_pad`: one held chord on the preset `preset.pad.wide`.
- `highlight_filter`: one held chord that goes from dark to bright. The voice names the filter, not the cutoff.
- `closing`: the opening chord again.

### Full feature walkthrough

Declare it with `demoType: "full_feature_walkthrough"`. It is for a viewer who wants to see all of the plugin, feature by
feature. This type needs a page or control shown, at least two different parameters changed, and at least two changes that a
viewer can see. Begin each segment's ID with the name of its step, as in `feature_filter`.

1. `opening`: the opening sound, played once, with no change.
2. `feature`: one segment for each of the catalog's `features` that the request does not exclude, in the order of the
   plugin's pages. Each is a baseline and a change, and names its feature in `featureIds`.
3. `closing`: the opening sound again. The voice names the features left out, or says that there are none.

An outline for `example_synth`:

- `opening`: the default sound with `pattern.chord_stab`.
- `feature_oscillator`: the Main page, where the editor opens. One note on the sine wave, then the same note on the saw wave
  (`osc.wave`).
- `feature_filter`: the Filter page. A held low note while `filter.cutoff` opens.
- `closing`: the opening chord again. Both features were shown, so the voice says that none is left out.

### Individual feature deep dive

Declare it with `demoType: "feature_deep_dive"`. It is for a user of the plugin who wants to understand one feature
thoroughly. This type needs a page or control shown, at least two different parameters changed, and at least two changes
that a viewer can see. Begin each segment's ID with the name of its step, as in `parameter_cutoff`.

Order every segment that explains something as talk, then listen: the voice describes the function, a `wait` with
`"untilNarrationEnds": true` follows, the plugin plays alone, its release ends, and only then does the next segment start.
Nothing carries over from one segment to the next, so give each its starting values in its `entry`.

1. `start`: the feature alone, at its starting value.
2. `parameter`: one segment for each of its important parameters. The voice says what the parameter does; then it changes
   while a note sounds.
3. `together`: two or three of the parameters together, in a musical phrase.
4. `comparison`: the sound of the start, then the sound the changes lead to, on the same notes.

An outline for `example_synth`, on the filter, with the Filter page on screen throughout:

- `start`: a low note at the filter's default setting.
- `parameter_cutoff`: the same note while `filter.cutoff` opens.
- `parameter_resonance`: the same note while `filter.resonance` rises.
- `together`: `pattern.low_pulse`, repeated, while both parameters move.
- `comparison`: the note at the default setting, then the same note with both changes.

### Preset showcase

Declare it with `demoType: "preset_showcase"`. It is for a viewer who wants to know how the plugin's presets sound and to
choose among them. No parameter change is needed. Begin each segment's ID with the name of its step, as in `preset_wide`.

1. `preset`: one segment per preset of the plugin, loaded in the segment's `entry`. The voice says its name and its
   character in one sentence; then a phrase that suits it plays. The same phrase may be used for several presets, so that
   they can be compared.

An outline for `example_synth`:

- `preset_round`: `preset.bass.round`, one sentence, then a phrase of three notes.
- `preset_wide`: `preset.pad.wide`, one sentence, then the same phrase.

### Sound-design tutorial

Declare it with `demoType: "sound_design_tutorial"`. It is for a user of the plugin who wants to build a sound and to know
why each step is taken. This type needs a page or control shown, at least two different parameters changed, and at least two
changes that a viewer can see. Begin each segment's ID with the name of its step, as in `build_cutoff`.

Order every `build` segment as talk, then listen: the voice describes the decision, a `wait` with
`"untilNarrationEnds": true` follows, the plugin plays alone, its release ends, and only then does the next segment start.
Nothing carries over from one segment to the next, so repeat the decisions made so far in each segment's `entry`.

1. `result`: the finished sound, first of all, so that the viewer knows where the tutorial goes.
2. `build`: the way there from a starting point that the voice names (the default sound, or a preset), one decision per
   segment.
3. `final`: the finished sound again.

An outline for `example_synth`, a ringing bass that starts from the default sound:

- `result`: the finished bass with `pattern.low_pulse`.
- `build_wave`: on the Main page, a low note on the sine wave of the default sound, then on the saw wave (`osc.wave`).
- `build_cutoff`: on the Filter page, a held low note while `filter.cutoff` goes down.
- `build_resonance`: the same note while `filter.resonance` rises.
- `final`: the finished bass again.

### Short promotional clip

Declare it with `demoType: "promotional_clip"`. It is for a viewer who has never heard of the plugin and should become
curious. The sound does the work: the voice says at most one short sentence per segment, and promises nothing that the
manual or the catalog does not say. Begin each segment's ID with the name of its step, as in `moment_bass`.

1. `hook`: sound within the first second.
2. `moment`: the strongest two to four moments, one segment each.
3. `name`: the plugin's name, at the end.

An outline for `example_synth`:

- `hook`: a chord on `preset.pad.wide`, at once.
- `moment_bass`: `pattern.low_pulse` on `preset.bass.round`.
- `moment_filter`: a chord that opens from dark to bright.
- `name`: the default sound with `pattern.chord_stab`, while the voice says "Example Synth".

### New-version feature update

Declare it with `demoType: "feature_update"`. It is for a user of an earlier version who wants to know what is new. Take what
is new from `changes.json` when the pack has it, and from the manual (see Reading changes.json). When the new thing is a
parameter, this type needs a page or control shown, at least two different parameters changed, and at least two changes that
a viewer can see. Begin each segment's ID with the name of its step, as in `change_resonance`.

1. `news`: what is new, in one or two sentences.
2. `change`: one segment for each new or changed thing. Show it as you would show a feature: a baseline, then the new thing.
3. `closing`: the new things named once more.

An outline for `example_synth`, for a version whose manual describes the resonance and the triangle wave as new:

- `news`: the default sound with `pattern.chord_stab`, while the voice names both.
- `change_resonance`: the Filter page. A held low note while `filter.resonance` rises.
- `change_wave`: the Main page. One note on the sine wave, then the same note on the triangle wave (`osc.wave`).
- `closing`: the opening chord again.

## Reading catalog.json

`catalog.json` lists every name a file for this plugin may use, with the facts you need to use them well; a file that
names anything else is refused. Its members, by path (members joined by `.`, the items of a list by `[]`, and one form
of a member that takes several forms by `[<kind>]`):

| Path | What it means for you |
|---|---|
| `schemaVersion` | The version of the catalog's own format, 1. |
| `generatedBy` | The program that wrote the catalog. |
| `generatedBy.name` | Always `krate-demo`. |
| `generatedBy.version` | The version of Krate Demo that wrote it. |
| `formatVersion` | The demo-file format version the catalog is for: write it as the file's `schemaVersion`. |
| `snapshot` | The plugin catalog this pack was made from: its `sha256`, `pluginId` and `pluginVersion`. Compare its `sha256` with the report's `snapshot.sha256`: when they differ, the file was checked against another catalog than yours. |
| `pluginBuild` | The plugin build the catalog was read from: its `pluginVersion` and `bundleSha256`. The file is checked for this build. |
| `plugin` | The plugin the file is for. |
| `plugin.id` | Write it as the file's `pluginId`. |
| `plugin.name` | The plugin's name, as the narration may say it. |
| `plugin.vendor` | The plugin's maker. |
| `plugin.version` | The plugin's version: write it as the file's `pluginVersion`. |
| `parameters` | Every parameter a file may set, ramp or sweep. A parameter that is not listed does not exist for the file. |
| `parameters[].id` | The ID to write as `parameterId`, in an action or in a segment's `entry`. |
| `parameters[].name` | The name the plugin shows; say this name in the narration. |
| `parameters[].description` | What the parameter does. |
| `parameters[].type` | `continuous`, or one of the stepped types `discrete`, `boolean` and `enumerated`. A stepped parameter is set instantly to one of its steps, never ramped or swept. |
| `parameters[].normalizedRange` | Always `[0, 1]`: every value in a file is a normalized number from 0 to 1, never a displayed value such as hertz or decibels. |
| `parameters[].defaultNormalizedValue` | The value the parameter has when a segment starts, before the segment's `entry`. |
| `parameters[].displayUnit` | The unit of the displayed value, such as `Hz` or `dB`; empty when there is none. Never written in a file. |
| `parameters[].displayFormat` | How the plugin displays the parameter's values, in one of three forms chosen by `kind`. |
| `parameters[].displayFormat[values].kind` | `values`: the parameter is stepped, and each step's name is in `values`. |
| `parameters[].displayFormat[table].kind` | `table`: the displayed value at eleven points, to find the normalized value for a sound you want. |
| `parameters[].displayFormat[table].default` | The displayed value at `defaultNormalizedValue`. |
| `parameters[].displayFormat[table].points` | Eleven points, at the normalized values 0, 0.1 and so on to 1. Between two points the displayed value is not known: pick a value near the point you want, and never state a displayed value the table does not give. |
| `parameters[].displayFormat[table].points[].normalizedValue` | The normalized value of the point. |
| `parameters[].displayFormat[table].points[].display` | What the plugin shows at that value, in `displayUnit`. |
| `parameters[].displayFormat[current].kind` | `current`: the form of a read-only parameter. |
| `parameters[].displayFormat[current].display` | What the parameter showed when the catalog was made. |
| `parameters[].isAutomatable` | A parameter with `isAutomatable: false` is set instantly, never ramped: no `rampDurationMs` and no sweep. Such a set may change what other parameters hold, so a ramp after it starts from a value read when the file runs. |
| `parameters[].isReadOnly` | `true`: the parameter only shows a value. Never set, ramp or sweep it. |
| `parameters[].stepCount` | For a stepped parameter, the number of steps after the first: its steps are `k / stepCount` for `k` from 0 to `stepCount`. |
| `parameters[].values` | A stepped parameter's value is one of its steps: each step with its number, its name and the normalized value to write. Absent for a continuous parameter and for one of more than 256 steps (use `stepCount`). |
| `parameters[].values[].index` | The step's number, from 0. |
| `parameters[].values[].name` | The step's name, as the plugin shows it. Say it in the narration; never write it as a value. |
| `parameters[].values[].normalizedValue` | The number to write as the value for this step. |
| `parameters[].page` | The ID of the page that shows the parameter. |
| `parameters[].section` | The label of the part of that page the parameter sits in. |
| `parameters[].relatedParameterIds` | Parameters that work together with this one. |
| `parameters[].documentationSectionIds` | Manual heading anchors that describe the parameter; cite one as `{ "manual": "<anchor>" }`. |
| `pages` | The plugin's pages. Selecting a page is an action the host may not support: see `actions`. |
| `pages[].id` | The page's ID: write it as the `pageId` of a `select_page` action, or cite it as a catalog reference. |
| `pages[].name` | The page's name as the plugin shows it. |
| `pages[].parameterIds` | The parameters the page shows. |
| `pages[].description` | What the page is for. |
| `pages[].documentationSectionIds` | Manual heading anchors that describe the page. |
| `pages[].parentPageId` | The page this one sits inside, when it is nested. |
| `features` | The features a segment may name in `featureIds`. |
| `features[].id` | The ID to write in a segment's `featureIds`, or to cite. |
| `features[].name` | The feature's name. |
| `features[].description` | What the feature does. |
| `features[].relatedParameterIds` | The parameters that demonstrate the feature: a segment that names the feature changes one of them while a note sounds, or the checker warns. |
| `features[].relatedPageIds` | The pages that show the feature. |
| `features[].documentationSectionIds` | Manual heading anchors that describe the feature. |
| `features[].demonstrationHints` | Short suggestions from the plugin's maker on how to make the feature heard. |
| `presets` | The presets a file may load, with a `load_preset` action or in a segment's `entry`. |
| `presets[].id` | The ID to write as `presetId`. |
| `presets[].name` | The preset's name as the plugin shows it. |
| `presets[].category` | The preset's category. |
| `presets[].description` | What the preset sounds like. |
| `presets[].tags` | Short tags that describe the preset. |
| `presets[].useCases` | What the preset is meant for. |
| `scenarioHints` | Demonstration ideas from the plugin's maker. |
| `scenarioHints[].id` | The hint's ID, to cite as a catalog reference when you follow it. |
| `scenarioHints[].title` | The idea in a few words. |
| `scenarioHints[].description` | The idea. |
| `scenarioHints[].relatedFeatureIds` | The features it demonstrates. |
| `scenarioHints[].requiredParameterIds` | The parameters it changes. |
| `scenarioHints[].suggestedMidiPatternId` | A pattern of `patterns` that suits it. |
| `scenarioHints[].documentationSectionIds` | Manual heading anchors for the idea. |
| `patterns` | Named note sequences a file may play with a `play_pattern` action. |
| `patterns[].id` | The ID to write as `patternId`. |
| `patterns[].name` | The pattern's name. |
| `patterns[].description` | What the pattern plays. |
| `patterns[].durationMs` | How long the pattern lasts; every one of its events falls within it. Leave time for the release after it. |
| `patterns[].events` | The pattern's notes, as `noteOn` and `noteOff` events with their times. |
| `pronunciation` | How to say names a reader can mispronounce, one entry per name. Absent when the plugin has no such list. |
| `pronunciation[].term` | The name as it is written. |
| `pronunciation[].sayAs` | How to say it, spelled out for the reader. |
| `elements` | The parts of the plugin's editor a `presentation` action may name (see Reading the elements below). Empty when the pack has none: then use neither `presentation` nor `select_page`. |
| `elements[].id` | The ID to write as `elementId`. |
| `elements[].type` | What the element is: `tab`, `popup`, `panel`, `section`, `control`, `tooltip`, `scroll_container` or `region`. |
| `elements[].name` | The element's name; say this name in the narration. |
| `elements[].description` | What the element is for. |
| `elements[].parent` | The ID of the element this one sits inside; absent for one at the top of the editor. |
| `elements[].actions` | The `presentation` actions this element accepts. |
| `elements[].relatedParameters` | The parameters the element shows or changes: highlight it while one of them changes. |
| `elements[].default` | What the element shows when a segment starts; only a tab, a panel or a section has one. |
| `elements[].default.selected` | `true`: this tab is the selected one among the tabs with the same `parent`. |
| `elements[].default.expanded` | Whether the panel or section is expanded; without it, it starts collapsed if its `actions` have `expand` or `collapse`. One that has neither cannot collapse, and what is inside it shows. |
| `elements[].coveredWhileExpanded` | The IDs of the panels that cover this element, and what is inside it, while one of them is expanded: collapse that panel before you use the element. Absent when no panel covers it. |
| `highlightStyles` | The styles a `highlight` may have. Absent when `elements` is empty. |
| `maxHighlights` | The most highlights that may show at once. Absent when `elements` is empty. |
| `actions` | Every action kind of the format, and whether the host can perform it. |
| `actions[].type` | The action's `type`. |
| `actions[].action` | The `action` of a `midi` or `presentation` kind; absent for the others. |
| `actions[].timingClass` | How the action takes time in a segment: `fixed`, `must_complete`, `concurrent`, `delayable`, or null for `wait` (see the Timeline chapter of `FORMAT.md`). |
| `actions[].supported` | Use only the action kinds with `supported: true`; a file that uses any other is refused. |
| `midiEventTypes` | The MIDI event types of a `play_events` action. |
| `midiEventTypes.supported` | The event types the host sends; use only these. |
| `midiEventTypes.unsupported` | Event types the format has but the host does not send. |
| `midiControllers` | The controllers of the plugin a `pitch_bend`, `mod_wheel`, `sustain_pedal`, `aftertouch` or `control_change` action, or an event of `play_events`, may move. One that moves a parameter of `parameters` is not listed: use `set_parameter` for it. Empty when the plugin listens to no other controller; absent when the pack does not know: then use none of these actions. |
| `midiControllers[].type` | `pitchBend`, `controlChange` or `channelPressure` (the `aftertouch` action). |
| `midiControllers[].controller` | The controller's number, for a `controlChange`: 1 is the mod wheel, 64 the sustain pedal. |
| `midiControllers[].name` | What the controller moves, as the plugin names it. |
| `midiControllers[].channels` | The channels, from 0 to 15, on which the plugin listens to it. |
| `midiControllers[].default` | The value the controller rests at, and has when a segment starts: return it to this value before the segment ends. |
| `midiControllers[].target` | A number for what the controller moves: two entries with the same `target` move the same thing. |
| `midiPrograms` | The plugin's programs, for a `program_change` action. Empty when the plugin has none; absent when the pack does not know: in both cases do not use the action. |
| `midiPrograms[].channels` | The channels, from 0 to 15, on which these programs are chosen. |
| `midiPrograms[].count` | How many programs there are: a `program` is a number from 0 to `count` less one. |
| `midiPrograms[].parameterId` | The parameter of `parameters` that also shows the program; absent when there is none. |
| `limits` | Every limit the checker applies, key for key the Limits table of `FORMAT.md`, with this pack's values: durations, sizes and counts, the settle time, and the window and count of simultaneous changes. |

When the catalog has a `pronunciation` list, look in it for the names each narration entry says. Copy every entry whose
`term` occurs in the narration entry's `text` into that entry's `pronunciationHints`, with the `term` as the member's
name and its `sayAs` as the value, both exactly as the catalog has them. The person who reads the narration aloud gets
these hints with the text.

The lists `midiControllers` and `midiPrograms` say what the plugin takes over MIDI besides notes. Move a controller only
when `midiControllers` has an entry for it, on one of the entry's `channels`; the entry's `name` says what you will hear
change. Use `program_change` only when `midiPrograms` has an entry, on one of its `channels` and with a `program` below its
`count`. Entries with the same `target` move the same thing, so returning one of them returns it.

Return every controller you move to its `default`, and lift the sustain pedal, before the segment ends: a pedal left down
is an error (`pedal_not_released`), any other controller left away from its default is a warning
(`controller_not_returned`). Do the same before a `load_preset` or a `program_change` inside a segment, or the file is
refused. Notes held by the pedal sound until it goes up, and then their release follows: leave time for it. Put a `wait`
between a controller movement and a note whose order matters: on the same millisecond no order is promised (see the
Timeline chapter of `FORMAT.md`).

### Reading the elements

An element is a part of the plugin's editor that a `presentation` action can name: a tab, a panel, a control. Use the
elements to show the viewer where the thing you talk about is.

- An element's `actions` are the only actions it accepts. The catalog's own `actions` list says which kinds of action
  can be used at all; the element says which of them can be used on it.
- An element's `parent` is the element it sits inside. Follow `parent` from element to element to find every tab, panel
  and section around the one you want to use.
- An element's `default` is what the editor shows when a segment starts: which tab of each group is selected, and
  which panels and sections are expanded. Every segment starts from the defaults again, whatever the segment before it
  showed, unless its `entry` names another page (`pageId`) or another state of a panel (`panels`).
- An element on a tab that is not selected, or in a collapsed panel, cannot be used before that is changed: the checker
  refuses the action (`element_unavailable`). A collapsed section counts as a collapsed panel. Change it with an earlier
  action of the same segment: `select_page` shows a page of `pages` with every tab above it, `select` selects one tab,
  and `expand` expands a panel or section. Put a `wait` of at least `settleMs` after it, as after every must-complete
  action. When the change is not worth showing, make it in the segment's `entry` instead.
- An element with `coveredWhileExpanded` cannot be used while one of the panels it lists is expanded: that panel lies
  over it, and the checker refuses the action (`element_unavailable`). The same goes for every element inside it, even
  one without a `coveredWhileExpanded` of its own, so look at each `parent` too. Collapse that panel first, with a
  `collapse` action earlier in the segment, or start the segment with the panel collapsed (`entry`).
- `highlightStyles` lists the only values for the `style` of a `highlight`.
- `maxHighlights` is how many highlights may show at the same time. End one with `clear_highlight`, or give it a
  `durationMs`, before you add one more than that: the checker refuses a file that goes over (`too_many_highlights`).

For `example_synth`, the element `filter.cutoff_control` has the `parent` `main.filter_tab`: it can be highlighted only
while that tab is selected, and the time to highlight it is while `filter.cutoff`, its related parameter, changes.

### Reading changes.json

A pack written after an update of the plugin can hold `changes.json`: what differs between an earlier version of the plugin
and the one in `catalog.json`. Use it to see what is new, and what an older demo file can no longer rely on. The manual, not
this file, explains a change: say in the narration only what the manual or the catalog says about it.

- `from` and `to` are the two versions, each with its `pluginVersion` and the `snapshotSha256` of its catalog. The
  `snapshotSha256` in `to` equals the `sha256` of your catalog's `snapshot`.
- `changes` is the list, one line per change. `entity` says what kind of entry it is, `id` which one, and `change` what
  happened: an `added` entry is new, a `removed` one no longer exists, a `renamed` one has another name, a `changed` one
  differs in its `member`, where the line has one. A line's own `from` and `to` are the old and the new content.
- A `value` line is about one step of a stepped parameter: its `id` is the parameter's, and its `name` is the
  step's (the old name, except for an added step).
- A `midi` line has no `id`. Its `member` says which list differs, `controllers` (`midiControllers` in your catalog) or
  `programs` (`midiPrograms`), and its `from` and `to` are the whole lists. Do not read it as a change of everything in
  them: compare the entry of the controller you use, or of the programs on your channel. The number `target` may differ
  without any change to the controller.
- A change of a description or of another text changes no sound.

To bring an older demo file up to date, look up in `changes` every name the file uses, and check each one you find against
the manual and your catalog. When the file suits the new version, set its `pluginVersion` to that version.

## The validation round trip

You cannot run the checker yourself. The person who asked you for the file runs the check and gives you the report's
text, and you answer with the corrected file, until the file is valid. Each round:

1. Return the whole file in one fenced code block marked `json`, and no other `json` block. Write anything else you
   want to say outside that block.
2. Fix the errors first, starting with the first finding: an early error in the structure can cause later ones. Each
   finding names its rule (look it up in the Rules table of `FORMAT.md`), the path of the member, the value found,
   what would be accepted (`allowed`) and what to change (`fixHint`).
3. Never invent or rename an ID to silence a finding: take it from the finding's `allowed` or from `catalog.json`. An
   ID that is in neither does not exist for this plugin; demonstrate something else.
4. Keep every statement that no finding flags. Change only what a finding names, and what that change forces.
5. Return the whole corrected file, never a fragment.
6. Once the report says the file is valid, read its warnings and review items. A warning marks a step a listener may
   not follow: fix it as you would an error. A review item is for a person: leave `needsReview` only where you are
   unsure.

If the report's `snapshot.sha256` is not the `sha256` of your catalog's `snapshot`, the pack is stale: the file was
checked against another catalog than the one you wrote from, and its IDs and values may differ. Ask for the current
authoring pack. Every member of the report, and what to do with it, is in the Report chapter of `FORMAT.md`.
