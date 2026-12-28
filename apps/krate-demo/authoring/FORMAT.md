# Krate Demo demo file format, schemaVersion 1

A demo file (`demo.json`) tells Krate Demo what to do on a plugin and when: set these parameters, play these notes,
load this preset, mark this moment, say this sentence. Krate Demo checks the file against this format and against the
plugin's catalog before anything runs, and a file with any error is never replayed. This document is the whole format:
the members a file may hold, what each action does, how time works inside a segment, every rule the checker applies
and how to fix it, the limits, and the report the checker writes.

Write the file from the plugin's manual and the `catalog.json` of the authoring pack. Every parameter, preset, page,
feature, scenario hint and pattern ID comes from that catalog: never invent one. Parameter values are normalized
numbers from 0 to 1, never display values such as hertz or decibels; the catalog gives each parameter's type, its
default and, for a stepped parameter, the normalized value of every step.

The examples are written for a fictional plugin, `example_synth` version `1.2.0.0`. Its catalog has the continuous,
automatable parameters `filter.cutoff` (default 0.5), `filter.resonance` (0.2), `amp.level` (0.8) and `env.attack`
(0.1); the enumerated `osc.wave` with the steps `0` (Sine), `0.3333333333333333` (Triangle), `0.6666666666666666` (Saw)
and `1` (Square); the discrete `osc.octave` with 301 steps `k / 300`; the enumerated, not automatable `voice.mode`
(`0` Poly, `1` Mono); the read-only `meter.level`; the presets `preset.bass.round` and `preset.pad.wide`; the pages
`page.main` and `page.filter`; the features `feature.filter` (related parameters `filter.cutoff` and
`filter.resonance`) and `feature.oscillator` (`osc.wave` and `osc.octave`); the scenario hint `hint.filter_sweep`;
and the patterns `pattern.chord_stab` (a three-note chord from 0 to 800 ms) and `pattern.low_pulse` (two notes, the
last released at 900 ms). On every channel it listens to pitch bend (default 8192) and, with the default 0, to the
modulation wheel (controller 1), the sustain pedal (controller 64) and channel pressure. Controller 74 moves
`filter.cutoff`. Every channel has 8 programs.

Its editor has the elements below. `page.main` and `main.filter_tab` are selected and `env.envelope_panel` is collapsed
when a segment starts. The one highlight style is `demo_focus`, and at most 2 highlights may show at once.

- `page.main` and `page.filter`: the tabs of the two pages.
- On the main page: the popup `osc.wave_popup`; the panel `env.envelope_panel` with `env.attack_control` in it; and the
  scroll container `main.voice_scroll` with the region `main.voice_region` in it.
- On the filter page: the tab `main.filter_tab`, on it `filter.cutoff_control`, and that control's tooltip,
  `filter.cutoff_control.tooltip`.

Every block introduced as an example is a complete file that the checker accepts with no error against that catalog.

## Encoding

Save the file as UTF-8 JSON holding one JSON object. A leading UTF-8 byte order mark is accepted and ignored. UTF-16
(what some editors and shells write by default) is refused as `not_json`, and so is any byte sequence that is not
valid UTF-8 or does not parse as JSON. Line ends may be LF or CRLF. The file is at most `fileBytesMax` bytes (see
Limits). Every member name and every enumerated value is written exactly as this document writes it: an alternative
spelling is refused, never rewritten (`noncanonical_name`).

## A complete demo file

A file has a title, a target duration, one or more segments and exactly one narration entry per segment. Each segment
has its place in the video (`startTimeMs`), may start from a prepared state (`entry`), and holds its actions in the
order they run; only `wait` moves time forward inside a segment (see Timeline). This file has two segments with a gap
of 500 ms between them, a shot description, a narration entry marked for review and the optional provenance record.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "The filter and the oscillator",
  "targetDurationMs": 10000,
  "demoType": "short_feature_walkthrough",
  "segments": [
    {
      "id": "filter",
      "title": "The filter",
      "purpose": "Open the filter while a low note plays.",
      "documentationReferences": [{ "catalog": "feature.filter" }, { "manual": "filter" }],
      "startTimeMs": 0,
      "featureIds": ["feature.filter"],
      "entry": { "presetId": "preset.bass.round", "parameters": [{ "parameterId": "filter.resonance", "value": 0.6 }] },
      "actions": [
        { "type": "set_parameter", "parameterId": "filter.cutoff", "value": 0.2 },
        { "type": "midi", "action": "play_note", "note": 48, "velocity": 100, "durationMs": 3000 },
        { "type": "wait", "durationMs": 500 },
        { "type": "set_parameter", "parameterId": "filter.cutoff", "value": 0.8, "rampDurationMs": 2000 },
        { "type": "wait", "durationMs": 4600 },
        { "type": "capture_marker", "marker": "filter_open" },
        { "type": "wait", "durationMs": 400 }
      ],
      "narrationSegmentId": "filter_voice"
    },
    {
      "id": "oscillator",
      "title": "The oscillator",
      "purpose": "Change the waveform and the octave under a chord.",
      "documentationReferences": [{ "catalog": "feature.oscillator" }],
      "startTimeMs": 6000,
      "featureIds": ["feature.oscillator"],
      "actions": [
        { "type": "load_preset", "presetId": "preset.pad.wide" },
        { "type": "wait", "durationMs": 300 },
        { "type": "set_parameter", "parameterId": "osc.wave", "value": 0.6666666666666666 },
        { "type": "midi", "action": "play_chord", "notes": [48, 55, 60], "velocity": 90, "durationMs": 1500 },
        { "type": "wait", "durationMs": 1000 },
        { "type": "set_parameter", "parameterId": "osc.octave", "value": 0.6 },
        { "type": "wait", "durationMs": 3000 }
      ],
      "narrationSegmentId": "oscillator_voice"
    }
  ],
  "narration": [
    {
      "id": "filter_voice",
      "demoSegmentId": "filter",
      "text": "The cutoff opens the filter, from a dark tone to a bright one.",
      "estimatedDurationMs": 4500,
      "pronunciationHints": { "cutoff": "cut-off" },
      "deliveryNotes": "Calm and unhurried.",
      "references": [{ "catalog": "filter.cutoff" }]
    },
    {
      "id": "oscillator_voice",
      "demoSegmentId": "oscillator",
      "text": "The saw wave sounds brighter, and a higher octave setting raises the pitch.",
      "estimatedDurationMs": 4000,
      "references": [{ "catalog": "osc.wave" }, { "manual": "oscillator" }],
      "needsReview": { "reason": "Confirm the octave wording against the manual." }
    }
  ],
  "shots": [{ "segmentId": "filter", "description": "The filter section in view while the cutoff opens." }],
  "provenance": {
    "manualUrl": "https://example.com/example-synth/manual.html",
    "model": "the model that wrote this file",
    "request": "A ten-second tour of the filter and the oscillator."
  }
}
```

## Field reference

Every member a demo file may hold, one row per property path. A path joins members with `.`; `[]` stands for any item
of an array; `[<type>]` is the item form an action's `type` selects (`segments[].actions[set_parameter].value`);
`[<type>:<form>]` is the form a `midi` or `presentation` action's `action` selects
(`segments[].actions[midi:play_note].note`, `segments[].actions[presentation:element].elementId`, where `element` is
every presentation action that names an element and `elementless` the two that name none); `.*` is any value of a map.
Every object is closed: a member not listed here is an error. **Required** is `yes` when the member must be present
in its object (or in its action form), `no` when it may be left out. **Names from** says where a valid name comes from:
a list of the plugin's `catalog.json`, or the demo ID grammar (lowercase letters and digits, starting with a letter,
words joined by single `_` or `-`, at most 48 characters, never a Windows device name such as `con`, `aux` or `nul`).
The catalog's `elements` and `highlightStyles` are those of the plugin's presentation schema.

| Path | Type | Required | Allowed | Names from |
|---|---|---|---|---|
| `schemaVersion` | integer | yes | `1` | - |
| `pluginId` | string | yes | the plugin's ID: lowercase letters, digits and single underscores, at most 48 characters | `catalog.json` `plugin.id` |
| `pluginVersion` | string | yes | dotted integers, 1 to 4 components (`1.2.0.0`); same first component as the plugin build and not newer than it | `catalog.json` `plugin.version` |
| `title` | string | yes | 1 to 128 characters | - |
| `targetDurationMs` | integer | yes | 1000 to 7680000; the run should stay within 25 % of it | - |
| `demoType` | string | no | one of the types listed under Demo types | - |
| `segments` | array of segment objects | yes | 1 to 64 items, listed in start order | - |
| `segments[].id` | string | yes | a demo ID, unique among the segments ignoring case | the demo ID grammar |
| `segments[].title` | string | yes | 1 to 128 characters | - |
| `segments[].purpose` | string | yes | 1 to 512 characters | - |
| `segments[].documentationReferences` | array of reference objects | yes | at most 16 items; may be empty | - |
| `segments[].documentationReferences[].catalog` | string | no | a catalog ID that names an entry; a reference holds exactly one of `catalog` and `manual` | `catalog.json`: any list (`parameters`, `presets`, `pages`, `features`, `scenarioHints`, `patterns`) |
| `segments[].documentationReferences[].manual` | string | no | a manual heading anchor: lowercase letters and digits joined by `-`, `_` or `.`, at most 128 characters; never looked up | the manual's heading anchors |
| `segments[].startTimeMs` | integer | yes | 0 or more; at or after the previous segment's start plus its duration (a gap is allowed) | - |
| `segments[].featureIds` | array of strings | no | catalog IDs, each listed once | `catalog.json` `features` |
| `segments[].entry` | object | no | the state applied off camera, after the reset to defaults, before the segment's first action | - |
| `segments[].entry.presetId` | string | no | a catalog ID; loaded first | `catalog.json` `presets` |
| `segments[].entry.parameters` | array of objects | no | applied in listed order, after `presetId` | - |
| `segments[].entry.parameters[].parameterId` | string | yes | a parameter that is not read-only | `catalog.json` `parameters` |
| `segments[].entry.parameters[].value` | number | yes | 0 to 1 (normalized); on a stepped parameter, one step's value within 0.000001 | - |
| `segments[].entry.pageId` | string | no | a page of the catalog that has a tab; absent means the default tabs | `catalog.json` `pages` |
| `segments[].entry.panels` | array of objects | no | 1 to 64 items; a panel not listed starts as the catalog says | - |
| `segments[].entry.panels[].elementId` | string | yes | a panel or section on the start page, each listed once; it must allow `expand` (for `true`) or `collapse` (for `false`) | `catalog.json` `elements` |
| `segments[].entry.panels[].expanded` | boolean | yes | `true` or `false` | - |
| `segments[].actions` | array of action objects | yes | 1 to 512 items, run in file order; `type` selects the form | - |
| `segments[].actions[set_parameter].type` | string | yes | `set_parameter` | - |
| `segments[].actions[set_parameter].parameterId` | string | yes | a parameter that is not read-only | `catalog.json` `parameters` |
| `segments[].actions[set_parameter].value` | number | yes | 0 to 1 (normalized); on a stepped parameter, one step's value within 0.000001 | - |
| `segments[].actions[set_parameter].rampDurationMs` | integer | no | 10 to 60000; absent means an instant set; only on a continuous, automatable parameter | - |
| `segments[].actions[sweep_parameter].type` | string | yes | `sweep_parameter` | - |
| `segments[].actions[sweep_parameter].parameterId` | string | yes | a continuous, automatable parameter | `catalog.json` `parameters` |
| `segments[].actions[sweep_parameter].from` | number | yes | 0 to 1 (normalized) | - |
| `segments[].actions[sweep_parameter].to` | number | yes | 0 to 1 (normalized) | - |
| `segments[].actions[sweep_parameter].durationMs` | integer | yes | 100 to 60000 | - |
| `segments[].actions[sweep_parameter].halfCycles` | integer | yes | 1 to 64; odd ends at `to`, even ends at `from` | - |
| `segments[].actions[wait].type` | string | yes | `wait` | - |
| `segments[].actions[wait].durationMs` | integer | yes | 1 to 60000; the only action that moves the cursor | - |
| `segments[].actions[wait].untilNarrationEnds` | boolean | no | `true`; absent means a wait of exactly `durationMs` | - |
| `segments[].actions[midi:play_note].type` | string | yes | `midi` | - |
| `segments[].actions[midi:play_note].action` | string | yes | `play_note` | - |
| `segments[].actions[midi:play_note].note` | integer | yes | 0 to 127 | - |
| `segments[].actions[midi:play_note].velocity` | integer | yes | 1 to 127 | - |
| `segments[].actions[midi:play_note].durationMs` | integer | yes | 10 to 60000 | - |
| `segments[].actions[midi:play_note].channel` | integer | no | 0 to 15; absent means 0 | - |
| `segments[].actions[midi:play_chord].type` | string | yes | `midi` | - |
| `segments[].actions[midi:play_chord].action` | string | yes | `play_chord` | - |
| `segments[].actions[midi:play_chord].notes` | array of integers | yes | 1 to 16 distinct notes, each 0 to 127 | - |
| `segments[].actions[midi:play_chord].velocity` | integer | yes | 1 to 127 | - |
| `segments[].actions[midi:play_chord].durationMs` | integer | yes | 10 to 60000 | - |
| `segments[].actions[midi:play_chord].channel` | integer | no | 0 to 15; absent means 0 | - |
| `segments[].actions[midi:play_events].type` | string | yes | `midi` | - |
| `segments[].actions[midi:play_events].action` | string | yes | `play_events` | - |
| `segments[].actions[midi:play_events].events` | array of event objects | yes | 1 to 4096 events in time order; every `noteOn` has a later `noteOff` of the same channel and note | - |
| `segments[].actions[midi:play_events].events[].timeMs` | integer | yes | 0 or more, milliseconds after the action's cursor time; never decreasing | - |
| `segments[].actions[midi:play_events].events[].type` | string | yes | `noteOn`, `noteOff`, `controlChange` or `pitchBend` | - |
| `segments[].actions[midi:play_events].events[].channel` | integer | no | 0 to 15; absent means 0 | - |
| `segments[].actions[midi:play_events].events[].note` | integer | no | 0 to 127; needed by `noteOn` and `noteOff` | - |
| `segments[].actions[midi:play_events].events[].velocity` | integer | no | 1 to 127 on `noteOn`, 0 to 127 on `noteOff` | - |
| `segments[].actions[midi:play_events].events[].controller` | integer | no | 0 to 127; needed by `controlChange`; as in `control_change` | `catalog.json` `midiControllers` |
| `segments[].actions[midi:play_events].events[].value` | integer | no | needed by `controlChange` (0 to 127) and `pitchBend` (0 to 16383; 8192 is the centre) | - |
| `segments[].actions[midi:play_pattern].type` | string | yes | `midi` | - |
| `segments[].actions[midi:play_pattern].action` | string | yes | `play_pattern` | - |
| `segments[].actions[midi:play_pattern].patternId` | string | yes | a pattern of the catalog | `catalog.json` `patterns` |
| `segments[].actions[midi:pitch_bend].type` | string | yes | `midi` | - |
| `segments[].actions[midi:pitch_bend].action` | string | yes | `pitch_bend` | `catalog.json` `midiControllers` |
| `segments[].actions[midi:pitch_bend].value` | integer | yes | 0 to 16383; 8192 is the centre | - |
| `segments[].actions[midi:pitch_bend].rampDurationMs` | integer | no | 10 to 60000; absent means set at once | - |
| `segments[].actions[midi:pitch_bend].channel` | integer | no | 0 to 15; absent means 0; the plugin must listen to the controller there | - |
| `segments[].actions[midi:mod_wheel].type` | string | yes | `midi` | - |
| `segments[].actions[midi:mod_wheel].action` | string | yes | `mod_wheel` | `catalog.json` `midiControllers` |
| `segments[].actions[midi:mod_wheel].value` | integer | yes | 0 to 127 | - |
| `segments[].actions[midi:mod_wheel].rampDurationMs` | integer | no | 10 to 60000; absent means set at once | - |
| `segments[].actions[midi:mod_wheel].channel` | integer | no | 0 to 15; absent means 0; the plugin must listen to the controller there | - |
| `segments[].actions[midi:sustain_pedal].type` | string | yes | `midi` | - |
| `segments[].actions[midi:sustain_pedal].action` | string | yes | `sustain_pedal` | `catalog.json` `midiControllers` |
| `segments[].actions[midi:sustain_pedal].down` | boolean | yes | `true` presses the pedal, `false` lifts it | - |
| `segments[].actions[midi:sustain_pedal].channel` | integer | no | 0 to 15; absent means 0; the plugin must listen to the controller there | - |
| `segments[].actions[midi:aftertouch].type` | string | yes | `midi` | - |
| `segments[].actions[midi:aftertouch].action` | string | yes | `aftertouch` | `catalog.json` `midiControllers` |
| `segments[].actions[midi:aftertouch].value` | integer | yes | 0 to 127, the pressure on the whole channel | - |
| `segments[].actions[midi:aftertouch].rampDurationMs` | integer | no | 10 to 60000; absent means set at once | - |
| `segments[].actions[midi:aftertouch].channel` | integer | no | 0 to 15; absent means 0; the plugin must listen to the controller there | - |
| `segments[].actions[midi:control_change].type` | string | yes | `midi` | - |
| `segments[].actions[midi:control_change].action` | string | yes | `control_change` | `catalog.json` `midiControllers` |
| `segments[].actions[midi:control_change].controller` | integer | yes | 0 to 127; not one that moves a parameter of the catalog | `catalog.json` `midiControllers` |
| `segments[].actions[midi:control_change].value` | integer | yes | 0 to 127 | - |
| `segments[].actions[midi:control_change].rampDurationMs` | integer | no | 10 to 60000; absent means set at once | - |
| `segments[].actions[midi:control_change].channel` | integer | no | 0 to 15; absent means 0; the plugin must listen to the controller there | - |
| `segments[].actions[midi:program_change].type` | string | yes | `midi` | - |
| `segments[].actions[midi:program_change].action` | string | yes | `program_change` | `catalog.json` `midiPrograms` |
| `segments[].actions[midi:program_change].program` | integer | yes | 0 to the number of programs of the channel minus 1 | `catalog.json` `midiPrograms` |
| `segments[].actions[midi:program_change].channel` | integer | no | 0 to 15; absent means 0; the plugin must have programs there | - |
| `segments[].actions[load_preset].type` | string | yes | `load_preset` | - |
| `segments[].actions[load_preset].presetId` | string | yes | a preset of the catalog | `catalog.json` `presets` |
| `segments[].actions[select_page].type` | string | yes | `select_page` | - |
| `segments[].actions[select_page].pageId` | string | yes | a page of the catalog that has a tab | `catalog.json` `pages` |
| `segments[].actions[presentation:element].type` | string | yes | `presentation` | - |
| `segments[].actions[presentation:element].action` | string | yes | `select`, `open`, `close`, `expand`, `collapse`, `highlight`, `clear_highlight`, `show_tooltip`, `hide_tooltip` or `scroll_to`; the element must allow it | - |
| `segments[].actions[presentation:element].elementId` | string | yes | an element of the catalog that shows at that point | `catalog.json` `elements` |
| `segments[].actions[presentation:element].arguments` | object | no | only on `highlight` | - |
| `segments[].actions[presentation:element].arguments.style` | string | no | one of the highlight styles of the catalog | `catalog.json` `highlightStyles` |
| `segments[].actions[presentation:element].arguments.durationMs` | integer | no | 1 to 600000 | - |
| `segments[].actions[presentation:elementless].type` | string | yes | `presentation` | - |
| `segments[].actions[presentation:elementless].action` | string | yes | `clear_all_highlights` or `reset_presentation_state` | - |
| `segments[].actions[capture_marker].type` | string | yes | `capture_marker` | - |
| `segments[].actions[capture_marker].marker` | string | yes | a demo ID, unique within its segment; at most 64 markers per segment | the demo ID grammar |
| `segments[].narrationSegmentId` | string | yes | the `id` of the narration entry whose `demoSegmentId` is this segment | the demo ID grammar |
| `narration` | array of narration objects | yes | 1 to 64 items, exactly one per segment | - |
| `narration[].id` | string | yes | a demo ID, unique among the narration entries ignoring case | the demo ID grammar |
| `narration[].demoSegmentId` | string | yes | the `id` of the segment this entry is spoken over | the demo ID grammar |
| `narration[].text` | string | yes | 1 to 2000 characters | - |
| `narration[].estimatedDurationMs` | integer | yes | 1 or more; should fit before the next segment's start | - |
| `narration[].pronunciationHints` | object (term to spoken form) | no | at most 32 entries; each term 1 to 64 characters | - |
| `narration[].pronunciationHints.*` | string | no | the spoken form, 1 to 128 characters | - |
| `narration[].deliveryNotes` | string | no | at most 512 characters | - |
| `narration[].references` | array of reference objects | no | at most 16 items | - |
| `narration[].references[].catalog` | string | no | a catalog ID that names an entry; a reference holds exactly one of `catalog` and `manual` | `catalog.json`: any list (`parameters`, `presets`, `pages`, `features`, `scenarioHints`, `patterns`) |
| `narration[].references[].manual` | string | no | a manual heading anchor: lowercase letters and digits joined by `-`, `_` or `.`, at most 128 characters; never looked up | the manual's heading anchors |
| `narration[].needsReview` | object | no | marks the entry for a person to check; the file stays valid | - |
| `narration[].needsReview.reason` | string | yes | 1 to 512 characters | - |
| `shots` | array of shot objects | no | shown under their segment in the report, never executed | - |
| `shots[].segmentId` | string | yes | the `id` of a segment | the demo ID grammar |
| `shots[].description` | string | yes | at least 1 character | - |
| `provenance` | object | no | at most 16 KiB; carried, never interpreted | - |
| `provenance.manualUrl` | string | no | any string | - |
| `provenance.manualSha256` | string | no | 64 lowercase hexadecimal digits | - |
| `provenance.model` | string | no | any string | - |
| `provenance.request` | string | no | any string | - |

### Demo types

`demoType` says what kind of demonstration the file is. It may be left out.

| Type | What it is for |
|---|---|
| `short_feature_walkthrough` | Shows one or a few features of the plugin in a small tour. |
| `product_overview` | Introduces the plugin to a viewer who does not know it: what it is for and its characteristic sounds. |
| `full_feature_walkthrough` | Shows the features of the plugin one after the other, for a viewer who wants to see all of it. |
| `feature_deep_dive` | Explains one feature thoroughly: its important parameters one by one, then together. |
| `preset_showcase` | Plays presets of the plugin one after the other, so that a viewer can compare them. |
| `sound_design_tutorial` | Builds one sound from a starting point, one decision at a time. |
| `promotional_clip` | Makes a viewer curious with the plugin's strongest moments and few words. |
| `feature_update` | Shows what is new or changed in a new version of the plugin. |

No type has a shortest or a longest length: the subject and the audience decide it. In a `feature_deep_dive` and a
`sound_design_tutorial` the voice explains first and the viewer then listens (`untilNarrationEnds` under wait); the
checker warns when no segment does that (`narration_wait_missing`).

## Actions

Every action is an object with a `type`; a `midi` or a `presentation` action also has an `action`. A segment's actions
run in file order, each at the segment's cursor, and only `wait` moves the cursor. Each action type has a timing
class (fixed, must complete, concurrent or delayable), given in the Timeline chapter. Each section below shows one
action in a complete file; the field reference gives every member and its range.

### set_parameter

Sets a parameter to a normalized value: at once when `rampDurationMs` is absent, or as a straight ramp over
`rampDurationMs` from the value the parameter has at that moment. A ramp works only on a continuous, automatable
parameter. An instant set works on any parameter that is not read-only; on a stepped parameter (discrete, enumerated
or boolean) the value must be one of its step values, written as the normalized number. Several `set_parameter`
actions with no `wait` between them change on the same sample. A ramp does not hold the cursor: follow it with a
`wait` so the segment lasts until it ends. In this example the segment's `entry` sets the resonance off camera, the
cutoff is set instantly so the ramp's start is known, and the ramp runs while the note sounds.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "Open the filter",
  "targetDurationMs": 5000,
  "segments": [
    {
      "id": "cutoff",
      "title": "Cutoff",
      "purpose": "Open the filter while a note plays.",
      "documentationReferences": [{ "catalog": "filter.cutoff" }],
      "startTimeMs": 0,
      "entry": { "parameters": [{ "parameterId": "filter.resonance", "value": 0.6 }] },
      "actions": [
        { "type": "set_parameter", "parameterId": "filter.cutoff", "value": 0.2 },
        { "type": "midi", "action": "play_note", "note": 48, "velocity": 100, "durationMs": 3000 },
        { "type": "wait", "durationMs": 500 },
        { "type": "set_parameter", "parameterId": "filter.cutoff", "value": 0.8, "rampDurationMs": 2000 },
        { "type": "wait", "durationMs": 4500 }
      ],
      "narrationSegmentId": "cutoff_voice"
    }
  ],
  "narration": [
    {
      "id": "cutoff_voice",
      "demoSegmentId": "cutoff",
      "text": "Turning up the cutoff brightens the note.",
      "estimatedDurationMs": 3000,
      "references": [{ "catalog": "filter.cutoff" }]
    }
  ]
}
```

### sweep_parameter

Moves a continuous, automatable parameter back and forth between `from` and `to` in `halfCycles` straight legs of
`durationMs / halfCycles` each, starting at `from`. An odd `halfCycles` ends at `to`, an even one at `from`, and the
parameter rests there afterwards. Like a ramp, a sweep does not hold the cursor.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "Sweep the cutoff",
  "targetDurationMs": 6000,
  "segments": [
    {
      "id": "sweep",
      "title": "Cutoff sweep",
      "purpose": "Sweep the cutoff up and down twice under a held chord.",
      "documentationReferences": [{ "catalog": "hint.filter_sweep" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "midi", "action": "play_chord", "notes": [48, 55, 60], "velocity": 90, "durationMs": 4000 },
        { "type": "sweep_parameter", "parameterId": "filter.cutoff", "from": 0.2, "to": 0.8, "durationMs": 4000, "halfCycles": 4 },
        { "type": "wait", "durationMs": 6000 }
      ],
      "narrationSegmentId": "sweep_voice"
    }
  ],
  "narration": [
    {
      "id": "sweep_voice",
      "demoSegmentId": "sweep",
      "text": "A sweep of the cutoff makes the chord open and close.",
      "estimatedDurationMs": 4000,
      "references": [{ "catalog": "filter.cutoff" }]
    }
  ]
}
```

### wait

Moves the segment's cursor forward by `durationMs`. It is the only action that does: every other action starts at the
cursor and lets the next action start at once. A segment lasts until the cursor after its last action, so every
segment ends with a `wait` long enough for its ramps, its notes and their releases (see Sounding under Timeline).

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "Two notes in turn",
  "targetDurationMs": 4500,
  "segments": [
    {
      "id": "two_notes",
      "title": "Two notes",
      "purpose": "Play one note, then another a moment later.",
      "documentationReferences": [{ "manual": "playing-notes" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "midi", "action": "play_note", "note": 60, "velocity": 100, "durationMs": 1000 },
        { "type": "wait", "durationMs": 1500 },
        { "type": "midi", "action": "play_note", "note": 64, "velocity": 100, "durationMs": 1000 },
        { "type": "wait", "durationMs": 3000 }
      ],
      "narrationSegmentId": "two_notes_voice"
    }
  ],
  "narration": [
    {
      "id": "two_notes_voice",
      "demoSegmentId": "two_notes",
      "text": "Each note rings out before the next one.",
      "estimatedDurationMs": 3000,
      "references": [{ "manual": "playing-notes" }]
    }
  ]
}
```

With `"untilNarrationEnds": true` this wait lasts `durationMs`, and longer when that is needed to end 300 ms after the
recorded narration of its segment. Use it to talk first and listen then: the voice explains, and the notes after the wait
play alone. `true` is the only value; leave the member out of every other wait.

The checker does not know the recorded narration and uses `durationMs`. So let the first such wait of a segment end no
earlier than the narration's `estimatedDurationMs` after the segment's start (`narration_wait_too_short`), and let
everything that began before such a wait end before it does (`narration_wait_not_quiet`). Capture markers and narration,
under Timeline, says where the time is added.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "Talk, then listen",
  "targetDurationMs": 10000,
  "segments": [
    {
      "id": "cutoff",
      "title": "The cutoff",
      "purpose": "Explain the cutoff, then let its opening be heard alone.",
      "documentationReferences": [{ "catalog": "filter.cutoff" }],
      "startTimeMs": 0,
      "entry": { "parameters": [{ "parameterId": "filter.cutoff", "value": 0.2 }] },
      "actions": [
        { "type": "wait", "durationMs": 4500, "untilNarrationEnds": true },
        { "type": "midi", "action": "play_note", "note": 48, "velocity": 100, "durationMs": 3000 },
        { "type": "set_parameter", "parameterId": "filter.cutoff", "value": 0.8, "rampDurationMs": 2500 },
        { "type": "wait", "durationMs": 5500 }
      ],
      "narrationSegmentId": "cutoff_voice"
    }
  ],
  "narration": [
    {
      "id": "cutoff_voice",
      "demoSegmentId": "cutoff",
      "text": "The cutoff decides how bright the sound is. Listen to it open.",
      "estimatedDurationMs": 4000,
      "references": [{ "catalog": "filter.cutoff" }]
    }
  ]
}
```

### midi play_note

Plays one note on `channel` (0 when absent): a note-on at the cursor and its note-off `durationMs` later.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "One note",
  "targetDurationMs": 4000,
  "segments": [
    {
      "id": "one_note",
      "title": "One note",
      "purpose": "Let one note ring.",
      "documentationReferences": [{ "manual": "playing-notes" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "midi", "action": "play_note", "note": 57, "velocity": 110, "durationMs": 2000, "channel": 0 },
        { "type": "wait", "durationMs": 4000 }
      ],
      "narrationSegmentId": "one_note_voice"
    }
  ],
  "narration": [
    {
      "id": "one_note_voice",
      "demoSegmentId": "one_note",
      "text": "This is the plain sound of the instrument.",
      "estimatedDurationMs": 3000,
      "references": [{ "manual": "playing-notes" }]
    }
  ]
}
```

### midi play_chord

Plays 1 to 16 distinct notes together, all with the same `velocity`, on one `channel`, released together `durationMs`
later.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "One chord",
  "targetDurationMs": 3500,
  "segments": [
    {
      "id": "chord",
      "title": "A chord",
      "purpose": "Play a minor chord.",
      "documentationReferences": [{ "manual": "playing-notes" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "midi", "action": "play_chord", "notes": [57, 60, 64], "velocity": 100, "durationMs": 1500 },
        { "type": "wait", "durationMs": 3500 }
      ],
      "narrationSegmentId": "chord_voice"
    }
  ],
  "narration": [
    {
      "id": "chord_voice",
      "demoSegmentId": "chord",
      "text": "Three notes together make a chord.",
      "estimatedDurationMs": 2500,
      "references": [{ "manual": "playing-notes" }]
    }
  ]
}
```

### midi play_events

Plays a list of events, each at `timeMs` after the cursor. The times never decrease, every `noteOn` has a later
`noteOff` of the same channel and note in the same list, and a note is not started again while it is held. A
`controlChange` (with `controller` and `value`) or a `pitchBend` (with `value`) between the notes sets that controller at
once, by the same rules as `control_change` and `pitch_bend`.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "A short phrase",
  "targetDurationMs": 3600,
  "segments": [
    {
      "id": "phrase",
      "title": "A phrase",
      "purpose": "Play three rising notes.",
      "documentationReferences": [{ "manual": "playing-notes" }],
      "startTimeMs": 0,
      "actions": [
        {
          "type": "midi",
          "action": "play_events",
          "events": [
            { "timeMs": 0, "type": "noteOn", "note": 60, "velocity": 100 },
            { "timeMs": 400, "type": "noteOff", "note": 60 },
            { "timeMs": 500, "type": "noteOn", "note": 64, "velocity": 100 },
            { "timeMs": 900, "type": "noteOff", "note": 64 },
            { "timeMs": 1000, "type": "noteOn", "note": 67, "velocity": 100 },
            { "timeMs": 1600, "type": "noteOff", "note": 67, "velocity": 64 }
          ]
        },
        { "type": "wait", "durationMs": 3600 }
      ],
      "narrationSegmentId": "phrase_voice"
    }
  ],
  "narration": [
    {
      "id": "phrase_voice",
      "demoSegmentId": "phrase",
      "text": "A short rising phrase.",
      "estimatedDurationMs": 2000,
      "references": [{ "manual": "playing-notes" }]
    }
  ]
}
```

### midi play_pattern

Plays a pattern of the catalog: its note events, each at its time after the cursor. The catalog gives each pattern's
length and events, so the segment can be planned around them.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "A chord stab",
  "targetDurationMs": 3000,
  "segments": [
    {
      "id": "stab",
      "title": "Chord stab",
      "purpose": "Play the chord stab pattern.",
      "documentationReferences": [{ "catalog": "pattern.chord_stab" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "midi", "action": "play_pattern", "patternId": "pattern.chord_stab" },
        { "type": "wait", "durationMs": 3000 }
      ],
      "narrationSegmentId": "stab_voice"
    }
  ],
  "narration": [
    {
      "id": "stab_voice",
      "demoSegmentId": "stab",
      "text": "A short chord shows the attack.",
      "estimatedDurationMs": 2000,
      "references": [{ "catalog": "pattern.chord_stab" }]
    }
  ]
}
```

### midi pitch_bend

Moves the pitch bend of `channel` (0 when absent) to `value`: at once when `rampDurationMs` is absent, or evenly over
`rampDurationMs` from the value it has at that moment. 8192 is the centre, 0 the lowest and 16383 the highest bend; how
far that bends the pitch is the plugin's own setting. Bring the bend back to the centre before the segment ends.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "A pitch bend",
  "targetDurationMs": 4500,
  "segments": [
    {
      "id": "bend",
      "title": "Bend up and back",
      "purpose": "Bend a held note up and back to the centre.",
      "documentationReferences": [{ "manual": "pitch-bend" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "midi", "action": "play_note", "note": 57, "velocity": 100, "durationMs": 2500 },
        { "type": "wait", "durationMs": 500 },
        { "type": "midi", "action": "pitch_bend", "value": 12288, "rampDurationMs": 500 },
        { "type": "wait", "durationMs": 1000 },
        { "type": "midi", "action": "pitch_bend", "value": 8192, "rampDurationMs": 500 },
        { "type": "wait", "durationMs": 3000 }
      ],
      "narrationSegmentId": "bend_voice"
    }
  ],
  "narration": [
    {
      "id": "bend_voice",
      "demoSegmentId": "bend",
      "text": "The pitch bend lifts the note and lets it fall back.",
      "estimatedDurationMs": 3000,
      "references": [{ "manual": "pitch-bend" }]
    }
  ]
}
```

### midi mod_wheel

Moves the modulation wheel, controller 1, to `value`, at once or over `rampDurationMs`. Bring it back to the `default`
that the catalog gives for it, 0 on most plugins.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "The modulation wheel",
  "targetDurationMs": 5000,
  "segments": [
    {
      "id": "wheel",
      "title": "Wheel up and back",
      "purpose": "Push the modulation wheel up under a held note.",
      "documentationReferences": [{ "manual": "modulation-wheel" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "midi", "action": "play_note", "note": 57, "velocity": 100, "durationMs": 3000 },
        { "type": "wait", "durationMs": 500 },
        { "type": "midi", "action": "mod_wheel", "value": 90, "rampDurationMs": 1000 },
        { "type": "wait", "durationMs": 2000 },
        { "type": "midi", "action": "mod_wheel", "value": 0, "rampDurationMs": 500 },
        { "type": "wait", "durationMs": 2500 }
      ],
      "narrationSegmentId": "wheel_voice"
    }
  ],
  "narration": [
    {
      "id": "wheel_voice",
      "demoSegmentId": "wheel",
      "text": "Push the modulation wheel up and the note starts to move.",
      "estimatedDurationMs": 3500,
      "references": [{ "manual": "modulation-wheel" }]
    }
  ]
}
```

### midi sustain_pedal

Presses the sustain pedal (`"down": true`) or lifts it (`"down": false`). It is controller 64 with the value 127 or 0. A
note whose note-off comes while the pedal is down sounds until the pedal is lifted, and then for its release. The pedal
must be lifted before the segment ends (`pedal_not_released`).

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "The sustain pedal",
  "targetDurationMs": 4700,
  "segments": [
    {
      "id": "pedal",
      "title": "Hold a chord with the pedal",
      "purpose": "Let a short chord ring until the pedal is lifted.",
      "documentationReferences": [{ "manual": "sustain-pedal" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "midi", "action": "sustain_pedal", "down": true },
        { "type": "wait", "durationMs": 200 },
        { "type": "midi", "action": "play_chord", "notes": [57, 60, 64], "velocity": 100, "durationMs": 400 },
        { "type": "wait", "durationMs": 2000 },
        { "type": "midi", "action": "sustain_pedal", "down": false },
        { "type": "wait", "durationMs": 2500 }
      ],
      "narrationSegmentId": "pedal_voice"
    }
  ],
  "narration": [
    {
      "id": "pedal_voice",
      "demoSegmentId": "pedal",
      "text": "The keys are up, but the pedal lets the chord ring on.",
      "estimatedDurationMs": 3500,
      "references": [{ "manual": "sustain-pedal" }]
    }
  ]
}
```

### midi aftertouch

Moves the channel pressure, the pressure on the whole channel, to `value`, at once or over `rampDurationMs`. There is no
pressure of a single key. Bring it back to its default before the segment ends.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "Aftertouch",
  "targetDurationMs": 5000,
  "segments": [
    {
      "id": "pressure",
      "title": "Press and let go",
      "purpose": "Press into a held note and let go again.",
      "documentationReferences": [{ "manual": "aftertouch" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "midi", "action": "play_note", "note": 57, "velocity": 100, "durationMs": 3000 },
        { "type": "wait", "durationMs": 1000 },
        { "type": "midi", "action": "aftertouch", "value": 100, "rampDurationMs": 500 },
        { "type": "wait", "durationMs": 1000 },
        { "type": "midi", "action": "aftertouch", "value": 0, "rampDurationMs": 500 },
        { "type": "wait", "durationMs": 3000 }
      ],
      "narrationSegmentId": "pressure_voice"
    }
  ],
  "narration": [
    {
      "id": "pressure_voice",
      "demoSegmentId": "pressure",
      "text": "Press harder on the held key and the sound opens up.",
      "estimatedDurationMs": 3500,
      "references": [{ "manual": "aftertouch" }]
    }
  ]
}
```

### midi control_change

Moves any other controller by its number, at once or over `rampDurationMs`. The catalog lists what the plugin listens to
in `midiControllers`. A controller that moves a parameter of the catalog is not listed there and is refused
(`midi_control_unavailable`): change that parameter with `set_parameter` or `sweep_parameter`. A `control_change` of 1 or
64 is the same as `mod_wheel` or `sustain_pedal`. This example moves controller 1 in two steps, without a ramp.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "A controller in steps",
  "targetDurationMs": 4000,
  "segments": [
    {
      "id": "steps",
      "title": "Controller 1 in steps",
      "purpose": "Step controller 1 up under a held note and put it back.",
      "documentationReferences": [{ "manual": "midi-controllers" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "midi", "action": "play_note", "note": 57, "velocity": 100, "durationMs": 2000 },
        { "type": "wait", "durationMs": 500 },
        { "type": "midi", "action": "control_change", "controller": 1, "value": 64 },
        { "type": "wait", "durationMs": 500 },
        { "type": "midi", "action": "control_change", "controller": 1, "value": 127 },
        { "type": "wait", "durationMs": 500 },
        { "type": "midi", "action": "control_change", "controller": 1, "value": 0 },
        { "type": "wait", "durationMs": 2500 }
      ],
      "narrationSegmentId": "steps_voice"
    }
  ],
  "narration": [
    {
      "id": "steps_voice",
      "demoSegmentId": "steps",
      "text": "A controller can also move in steps.",
      "estimatedDurationMs": 2500,
      "references": [{ "manual": "midi-controllers" }]
    }
  ]
}
```

### midi program_change

Selects a program of the plugin on `channel`; the first one is 0. It works only when the catalog lists `midiPrograms` for
that channel. A program can change every value, as a preset can: keep at least `settleMs` between it and every change
before and after it, and have every controller at its default. It is not returned at the segment's end; the next
segment starts from the plugin's default state.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "Another program",
  "targetDurationMs": 4600,
  "segments": [
    {
      "id": "program",
      "title": "Change the program",
      "purpose": "Play the same note before and after a program change.",
      "documentationReferences": [{ "manual": "programs" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "midi", "action": "play_note", "note": 57, "velocity": 100, "durationMs": 800 },
        { "type": "wait", "durationMs": 1500 },
        { "type": "midi", "action": "program_change", "program": 3 },
        { "type": "wait", "durationMs": 300 },
        { "type": "midi", "action": "play_note", "note": 57, "velocity": 100, "durationMs": 800 },
        { "type": "wait", "durationMs": 2800 }
      ],
      "narrationSegmentId": "program_voice"
    }
  ],
  "narration": [
    {
      "id": "program_voice",
      "demoSegmentId": "program",
      "text": "The same note with another program sounds quite different.",
      "estimatedDurationMs": 3500,
      "references": [{ "manual": "programs" }]
    }
  ]
}
```

### load_preset

Loads a preset of the catalog. It must complete before the next fixed-time or must-complete action: put a `wait` of
at least `settleMs` after it. A preset load forgets every known start value (see Known start values under Timeline).
When it happens, no ramp or sweep may still run and every controller must be at its default (see Controllers).

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "A wide pad",
  "targetDurationMs": 4300,
  "segments": [
    {
      "id": "pad",
      "title": "Wide pad",
      "purpose": "Load the wide pad preset and play a chord.",
      "documentationReferences": [{ "catalog": "preset.pad.wide" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "load_preset", "presetId": "preset.pad.wide" },
        { "type": "wait", "durationMs": 300 },
        { "type": "midi", "action": "play_chord", "notes": [48, 55, 60], "velocity": 90, "durationMs": 2000 },
        { "type": "wait", "durationMs": 4000 }
      ],
      "narrationSegmentId": "pad_voice"
    }
  ],
  "narration": [
    {
      "id": "pad_voice",
      "demoSegmentId": "pad",
      "text": "The wide pad preset spreads the chord out.",
      "estimatedDurationMs": 3000,
      "references": [{ "catalog": "preset.pad.wide" }]
    }
  ]
}
```

### select_page

Shows a page of the catalog. A page is shown by its tab, the element with the same ID; a page without such a tab cannot
be selected (`action_not_supported`). `select_page` also selects every tab above the page's own tab, so it works
from any page. That is the difference from the `presentation` action `select`, which selects one tab and needs the
page that holds it to show already. It must complete: put a `wait` of at least `settleMs` after it. To start a segment
on a page without showing the change, use `entry.pageId` instead.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "The filter page",
  "targetDurationMs": 2500,
  "segments": [
    {
      "id": "filter_page",
      "title": "Filter page",
      "purpose": "Go to the filter page and point at the cutoff control.",
      "documentationReferences": [{ "catalog": "page.filter" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "select_page", "pageId": "page.filter" },
        { "type": "wait", "durationMs": 300 },
        { "type": "presentation", "action": "highlight", "elementId": "filter.cutoff_control" },
        { "type": "wait", "durationMs": 2200 }
      ],
      "narrationSegmentId": "filter_page_voice"
    }
  ],
  "narration": [
    {
      "id": "filter_page_voice",
      "demoSegmentId": "filter_page",
      "text": "The filter page holds the cutoff control.",
      "estimatedDurationMs": 2000,
      "references": [{ "catalog": "page.filter" }]
    }
  ]
}
```

### presentation

Changes what the plugin's editor shows. It never changes the sound. Ten actions name an element (the element form, with
`elementId`): `select`, `open`, `close`, `expand`, `collapse`, `highlight`, `clear_highlight`, `show_tooltip`,
`hide_tooltip` and `scroll_to`. Two name none (the element-less form): `clear_all_highlights` and
`reset_presentation_state`. The elements, and the actions each one allows, are the catalog's `elements`:
`elementId` must name one of them (`unknown_element`), the action must be one that element allows
(`unsupported_action`), and only `highlight` takes `arguments` (`invalid_action_arguments`). When the catalog lists no
element, every `presentation` action is refused as `presentation_unavailable` (see its illustration under Report
illustrations), so leave them out.

**The element must show.** The checker follows the editor from the segment's start through its actions, and refuses an
action on an element that does not show at that point (`element_unavailable`): one on a tab that is not selected, or
one in a collapsed panel or section. Select the tab or expand the panel first, or start the segment that way with its
`entry`. A tab itself can be selected as soon as the element that holds it shows and no open panel covers the tab.

An open panel can cover other elements. An element with `coveredWhileExpanded` in the catalog cannot be used while one
of the panels it lists is open, and neither can anything inside that element. Collapse the panel first. A panel that is
expanded on a tab that is not selected covers nothing.

**Counting highlights.** At most `maxHighlights` of the catalog may show at once (`too_many_highlights`). A highlight
counts from its start until a `clear_highlight` of its element, a `clear_all_highlights`, a
`reset_presentation_state` or a change of tab that hides it. One with a `durationMs` counts until `settleMs` after
its end, because it is drawn a little after its cursor time. A second highlight of the same element replaces the first.
Expanding or collapsing a panel ends no highlight: one that an open panel covers still counts. `clear_highlight` is
refused for it until the panel is collapsed, but `clear_all_highlights` ends it at any time.

`highlight`, `clear_highlight` and `clear_all_highlights` run alongside the next actions; every other presentation
action must complete, with a `wait` of at least `settleMs` after it.

#### select

Selects a tab, and with it whatever the tab shows. The element that holds the tab must show. When it may not, use
`select_page`.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "The filter tab",
  "targetDurationMs": 2500,
  "segments": [
    {
      "id": "filter_tab",
      "title": "Filter tab",
      "purpose": "Select the tab of the filter page.",
      "documentationReferences": [{ "catalog": "page.filter" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "presentation", "action": "select", "elementId": "page.filter" },
        { "type": "wait", "durationMs": 300 },
        { "type": "presentation", "action": "highlight", "elementId": "filter.cutoff_control" },
        { "type": "wait", "durationMs": 2200 }
      ],
      "narrationSegmentId": "filter_tab_voice"
    }
  ],
  "narration": [
    {
      "id": "filter_tab_voice",
      "demoSegmentId": "filter_tab",
      "text": "This tab shows the filter.",
      "estimatedDurationMs": 2000,
      "references": [{ "catalog": "page.filter" }]
    }
  ]
}
```

#### open

Opens a popup, such as a menu or a list. On a panel it does what `expand` does.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "The wave list",
  "targetDurationMs": 2500,
  "segments": [
    {
      "id": "wave_list",
      "title": "Wave list",
      "purpose": "Open the list of waveforms.",
      "documentationReferences": [{ "catalog": "osc.wave" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "presentation", "action": "open", "elementId": "osc.wave_popup" },
        { "type": "wait", "durationMs": 2500 }
      ],
      "narrationSegmentId": "wave_list_voice"
    }
  ],
  "narration": [
    {
      "id": "wave_list_voice",
      "demoSegmentId": "wave_list",
      "text": "The wave list holds the four waveforms.",
      "estimatedDurationMs": 2000,
      "references": [{ "catalog": "osc.wave" }]
    }
  ]
}
```

#### close

Closes a popup. On a panel it does what `collapse` does. Popups are also closed before each segment starts.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "Choosing a wave",
  "targetDurationMs": 4800,
  "segments": [
    {
      "id": "choose_wave",
      "title": "Choose a wave",
      "purpose": "Open the list of waveforms, close it and play the square wave.",
      "documentationReferences": [{ "catalog": "osc.wave" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "presentation", "action": "open", "elementId": "osc.wave_popup" },
        { "type": "wait", "durationMs": 1500 },
        { "type": "presentation", "action": "close", "elementId": "osc.wave_popup" },
        { "type": "wait", "durationMs": 300 },
        { "type": "set_parameter", "parameterId": "osc.wave", "value": 1 },
        { "type": "midi", "action": "play_note", "note": 48, "velocity": 100, "durationMs": 1000 },
        { "type": "wait", "durationMs": 3000 }
      ],
      "narrationSegmentId": "choose_wave_voice"
    }
  ],
  "narration": [
    {
      "id": "choose_wave_voice",
      "demoSegmentId": "choose_wave",
      "text": "Pick a wave from the list. This is the square.",
      "estimatedDurationMs": 2000,
      "references": [{ "catalog": "osc.wave" }]
    }
  ]
}
```

#### expand

Expands a panel or section, so the elements in it show.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "The envelope panel",
  "targetDurationMs": 2500,
  "segments": [
    {
      "id": "envelope",
      "title": "Envelope",
      "purpose": "Expand the envelope panel and point at the attack control.",
      "documentationReferences": [{ "catalog": "env.attack" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "presentation", "action": "expand", "elementId": "env.envelope_panel" },
        { "type": "wait", "durationMs": 300 },
        { "type": "presentation", "action": "highlight", "elementId": "env.attack_control" },
        { "type": "wait", "durationMs": 2200 }
      ],
      "narrationSegmentId": "envelope_voice"
    }
  ],
  "narration": [
    {
      "id": "envelope_voice",
      "demoSegmentId": "envelope",
      "text": "The envelope panel holds the attack control.",
      "estimatedDurationMs": 2000,
      "references": [{ "catalog": "env.attack" }]
    }
  ]
}
```

#### collapse

Collapses a panel or section. The elements in it do not show until it is expanded again. This segment starts with the
panel already expanded, through its `entry`:

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "Closing the envelope panel",
  "targetDurationMs": 2500,
  "segments": [
    {
      "id": "envelope_away",
      "title": "Envelope away",
      "purpose": "Show the open envelope panel, then collapse it.",
      "documentationReferences": [{ "catalog": "env.attack" }],
      "startTimeMs": 0,
      "entry": { "panels": [{ "elementId": "env.envelope_panel", "expanded": true }] },
      "actions": [
        { "type": "wait", "durationMs": 1500 },
        { "type": "presentation", "action": "collapse", "elementId": "env.envelope_panel" },
        { "type": "wait", "durationMs": 1000 }
      ],
      "narrationSegmentId": "envelope_away_voice"
    }
  ],
  "narration": [
    {
      "id": "envelope_away_voice",
      "demoSegmentId": "envelope_away",
      "text": "Collapse the envelope panel when you are done.",
      "estimatedDurationMs": 2000,
      "references": [{ "catalog": "env.attack" }]
    }
  ]
}
```

#### highlight

Highlights an element, in a `style` of the catalog's `highlightStyles` when one is given. With a `durationMs` it ends
by itself; without one it stays until it is cleared. A highlight that is showing where the program adds time for the
narration lasts longer by that time (see Capture markers and narration). Highlight a control while its parameter
changes:

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "The cutoff control",
  "targetDurationMs": 4000,
  "segments": [
    {
      "id": "cutoff_control",
      "title": "Cutoff control",
      "purpose": "Highlight the cutoff control while the cutoff rises.",
      "documentationReferences": [{ "catalog": "filter.cutoff" }],
      "startTimeMs": 0,
      "entry": { "pageId": "page.filter" },
      "actions": [
        { "type": "presentation", "action": "highlight", "elementId": "filter.cutoff_control", "arguments": { "style": "demo_focus", "durationMs": 2000 } },
        { "type": "midi", "action": "play_note", "note": 48, "velocity": 100, "durationMs": 2000 },
        { "type": "set_parameter", "parameterId": "filter.cutoff", "value": 0.9, "rampDurationMs": 1500 },
        { "type": "wait", "durationMs": 4000 }
      ],
      "narrationSegmentId": "cutoff_control_voice"
    }
  ],
  "narration": [
    {
      "id": "cutoff_control_voice",
      "demoSegmentId": "cutoff_control",
      "text": "Raise the cutoff and the sound gets brighter.",
      "estimatedDurationMs": 2000,
      "references": [{ "catalog": "filter.cutoff" }]
    }
  ]
}
```

#### clear_highlight

Ends the highlight of one element. The others stay.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "One highlight at a time",
  "targetDurationMs": 2500,
  "segments": [
    {
      "id": "one_by_one",
      "title": "One by one",
      "purpose": "Point at the wave list, then at the voice settings.",
      "documentationReferences": [{ "catalog": "osc.wave" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "presentation", "action": "highlight", "elementId": "osc.wave_popup" },
        { "type": "wait", "durationMs": 1200 },
        { "type": "presentation", "action": "clear_highlight", "elementId": "osc.wave_popup" },
        { "type": "presentation", "action": "highlight", "elementId": "main.voice_scroll" },
        { "type": "wait", "durationMs": 1300 }
      ],
      "narrationSegmentId": "one_by_one_voice"
    }
  ],
  "narration": [
    {
      "id": "one_by_one_voice",
      "demoSegmentId": "one_by_one",
      "text": "First the wave, then the voice settings.",
      "estimatedDurationMs": 2000,
      "references": [{ "catalog": "osc.wave" }]
    }
  ]
}
```

#### show_tooltip

Shows an element's tooltip. The tooltip is an element of its own.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "The cutoff help",
  "targetDurationMs": 2500,
  "segments": [
    {
      "id": "cutoff_help",
      "title": "Cutoff help",
      "purpose": "Show the help text of the cutoff control.",
      "documentationReferences": [{ "catalog": "filter.cutoff" }],
      "startTimeMs": 0,
      "entry": { "pageId": "page.filter" },
      "actions": [
        { "type": "presentation", "action": "show_tooltip", "elementId": "filter.cutoff_control.tooltip" },
        { "type": "wait", "durationMs": 2500 }
      ],
      "narrationSegmentId": "cutoff_help_voice"
    }
  ],
  "narration": [
    {
      "id": "cutoff_help_voice",
      "demoSegmentId": "cutoff_help",
      "text": "The tooltip says what the cutoff does.",
      "estimatedDurationMs": 2000,
      "references": [{ "catalog": "filter.cutoff" }]
    }
  ]
}
```

#### hide_tooltip

Hides a tooltip that `show_tooltip` showed.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "The cutoff help, briefly",
  "targetDurationMs": 2500,
  "segments": [
    {
      "id": "cutoff_help_brief",
      "title": "Cutoff help, briefly",
      "purpose": "Show the help text of the cutoff control and hide it again.",
      "documentationReferences": [{ "catalog": "filter.cutoff" }],
      "startTimeMs": 0,
      "entry": { "pageId": "page.filter" },
      "actions": [
        { "type": "presentation", "action": "show_tooltip", "elementId": "filter.cutoff_control.tooltip" },
        { "type": "wait", "durationMs": 1500 },
        { "type": "presentation", "action": "hide_tooltip", "elementId": "filter.cutoff_control.tooltip" },
        { "type": "wait", "durationMs": 1000 }
      ],
      "narrationSegmentId": "cutoff_help_brief_voice"
    }
  ],
  "narration": [
    {
      "id": "cutoff_help_brief_voice",
      "demoSegmentId": "cutoff_help_brief",
      "text": "Hold the pointer over a control to read its help.",
      "estimatedDurationMs": 2000,
      "references": [{ "catalog": "filter.cutoff" }]
    }
  ]
}
```

#### scroll_to

Scrolls to an element inside a scroll container. Scroll to such an element before you highlight it, and `wait` at least
`settleMs` between the two: a highlight that nobody can see fails the take when it is recorded. The checker cannot see
how far a container is scrolled, so it does not find this mistake for you.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "The voice settings",
  "targetDurationMs": 2500,
  "segments": [
    {
      "id": "voice_settings",
      "title": "Voice settings",
      "purpose": "Scroll to the voice settings and point at them.",
      "documentationReferences": [{ "catalog": "voice.mode" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "presentation", "action": "scroll_to", "elementId": "main.voice_region" },
        { "type": "wait", "durationMs": 300 },
        { "type": "presentation", "action": "highlight", "elementId": "main.voice_region" },
        { "type": "wait", "durationMs": 2200 }
      ],
      "narrationSegmentId": "voice_settings_voice"
    }
  ],
  "narration": [
    {
      "id": "voice_settings_voice",
      "demoSegmentId": "voice_settings",
      "text": "Further down are the voice settings.",
      "estimatedDurationMs": 2000,
      "references": [{ "catalog": "voice.mode" }]
    }
  ]
}
```

#### clear_all_highlights

Ends every highlight at once. A plugin that shows no highlights does not take it (`unsupported_action`).

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "Two controls",
  "targetDurationMs": 2500,
  "segments": [
    {
      "id": "two_controls",
      "title": "Two controls",
      "purpose": "Point at two parts of the main page, then remove both highlights.",
      "documentationReferences": [{ "catalog": "osc.wave" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "presentation", "action": "highlight", "elementId": "osc.wave_popup" },
        { "type": "presentation", "action": "highlight", "elementId": "main.voice_scroll" },
        { "type": "wait", "durationMs": 1500 },
        { "type": "presentation", "action": "clear_all_highlights" },
        { "type": "wait", "durationMs": 1000 }
      ],
      "narrationSegmentId": "two_controls_voice"
    }
  ],
  "narration": [
    {
      "id": "two_controls_voice",
      "demoSegmentId": "two_controls",
      "text": "The wave and the voice settings share the main page.",
      "estimatedDurationMs": 2000,
      "references": [{ "catalog": "osc.wave" }]
    }
  ]
}
```

#### reset_presentation_state

Brings the editor back to how a segment without an `entry` starts: the default tabs and panels, and no popup, tooltip
or highlight. It also undoes `entry.pageId` and `entry.panels`. No parameter changes.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "Back to the start",
  "targetDurationMs": 2500,
  "segments": [
    {
      "id": "back",
      "title": "Back to the start",
      "purpose": "Show the filter page, then bring the editor back to its start.",
      "documentationReferences": [{ "catalog": "page.main" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "select_page", "pageId": "page.filter" },
        { "type": "wait", "durationMs": 1500 },
        { "type": "presentation", "action": "reset_presentation_state" },
        { "type": "wait", "durationMs": 1000 }
      ],
      "narrationSegmentId": "back_voice"
    }
  ],
  "narration": [
    {
      "id": "back_voice",
      "demoSegmentId": "back",
      "text": "From the filter page, back to the main page.",
      "estimatedDurationMs": 2000,
      "references": [{ "catalog": "page.main" }]
    }
  ]
}
```

### capture_marker

Names a point in the segment for the video edit. It changes no sound. The report says whether each marker is safe to
hold (`holdable`): here the first marker falls while the note sounds and the second after its release.

<!-- example -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "Markers",
  "targetDurationMs": 3500,
  "segments": [
    {
      "id": "marked",
      "title": "Marked note",
      "purpose": "Mark the note's start and the moment after its release.",
      "documentationReferences": [{ "manual": "playing-notes" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "midi", "action": "play_note", "note": 60, "velocity": 100, "durationMs": 1000 },
        { "type": "capture_marker", "marker": "note_start" },
        { "type": "wait", "durationMs": 3100 },
        { "type": "capture_marker", "marker": "after_release" },
        { "type": "wait", "durationMs": 400 }
      ],
      "narrationSegmentId": "marked_voice"
    }
  ],
  "narration": [
    {
      "id": "marked_voice",
      "demoSegmentId": "marked",
      "text": "One note, from its start to its end.",
      "estimatedDurationMs": 2500,
      "references": [{ "manual": "playing-notes" }]
    }
  ]
}
```

## Timeline

A demo file is a list of segments, each placed on the video by its `startTimeMs` and each with its own clock. Inside a
segment, actions carry no time of their own: an action happens at the segment's cursor when it is reached, and only
`wait` moves the cursor. Every action type has one timing class:

| Class | Actions |
|---|---|
| fixed | `set_parameter`, `sweep_parameter`, `midi:play_note`, `midi:play_chord`, `midi:play_events`, `midi:play_pattern`, `midi:pitch_bend`, `midi:mod_wheel`, `midi:sustain_pedal`, `midi:aftertouch`, `midi:control_change`, `midi:program_change` |
| must_complete | `load_preset`, `select_page`, `presentation:select`, `presentation:open`, `presentation:close`, `presentation:expand`, `presentation:collapse`, `presentation:show_tooltip`, `presentation:hide_tooltip`, `presentation:scroll_to`, `presentation:reset_presentation_state` |
| concurrent | `presentation:highlight`, `presentation:clear_highlight`, `presentation:clear_all_highlights` |
| delayable | `capture_marker` |
| none | `wait` |

- **fixed**: placed on its exact sample by the host's schedule; it moves only with time added for the narration (see
  Capture markers and narration).
- **must_complete**: must finish before the next fixed-time or must-complete action, which therefore comes at least
  `settleMs` later (see Waits and settling). At run time, one that has not finished by then is a failed action, also
  when no action follows it.
- **concurrent**: runs alongside the next actions and needs no settle time. It starts at its cursor time or, when a
  must-complete action before it has not finished, as soon as that one has. It is a failed action when it has not
  finished within `settleMs` of its start.
- **delayable**: takes effect at the later of its cursor time and the completion of the must-complete action before
  it. It changes no sound, so a delay is harmless.
- **none**: `wait` only moves the cursor.

Three more things follow at run time. A `reset_presentation_state` waits until every concurrent action before it has
finished; it still has only `settleMs` from its cursor time. An action at the very end of a segment is waited for, so
the recording may run up to `settleMs` and a little more past the segment's end; no `wait` is needed for that. And the
plugin's answer is not enough for a must-complete presentation action or a `select_page`: it has completed when the
editor then also shows its result.

- `select`: the tab is selected. `select_page`: the page's tab and every tab above it are selected.
- `open` and `close`: the popup is open, or closed. On a panel: as `expand` and `collapse`.
- `expand` and `collapse`: the panel or section is expanded, or collapsed.
- `show_tooltip` and `hide_tooltip`: the tooltip shows, or no longer shows.
- `scroll_to`: the element shows.
- `reset_presentation_state`: the default tabs and panels show, and no highlight, popup or tooltip.

A concurrent action has completed when the plugin says so. A highlight that a later action removes has still completed.

**Same time.** Actions with no `wait` between them share one cursor time, and the parameter and MIDI actions among
them start on the same sample. Among the parameter actions (`set_parameter`, `sweep_parameter` and an entry's parameters) file order holds on that sample, and
among the note events of the MIDI actions file order holds too. A parameter change and a note at the same cursor time
are simultaneous: the plugin receives both in one block, and no order between them is promised. When a note must sound
with the new value, put a `wait` between the change and the note. A controller movement and a note event on the same
millisecond are simultaneous too: no order between them is promised, whatever their order in the file. When the order
matters, put a `wait` between the movement and the note, or give the events of a `play_events` different times. The
checker accepts the same millisecond and judges the pedal by the worst case: a note-off at the moment the pedal goes
down counts as held, and a pedal lifted and pressed at one time counts as never lifted, in either file order.

**Sounding.** A note sounds from its note-on until its note-off plus its release. The release is the plugin's tail
when the checker knows it, else `releaseAllowanceMs`, and the report then lists `release_tail` under
`conditionsNotChecked`. This one definition decides whether a change is heard (`change_not_heard`,
`feature_not_demonstrated`), whether a marker is safe to hold, and whether a segment has ended: every release must end
at or before the segment's final cursor (`segment_not_ended`), whatever gap follows before the next segment.
A note whose note-off comes while the sustain pedal is down sounds until the pedal goes up, plus the release. The pedal
holds the notes of every channel on which the plugin listens to it, whichever channel moved it; when several pedals
hold a note, the last one to go up counts. With a pedal that never goes up, the note sounds until the segment's end,
and only `pedal_not_released` is reported. When the pedal's last movements share one time and the last of them in the file lifts
it, the pedal is up after it, so `pedal_not_released` is not reported. It still counts as never lifted (see Same time),
so the note sounds until the later of two times: the segment's end, or the release after the lift (after the note-off,
when that comes later). `segment_not_ended` is reported when that is after the segment's end. The rules
`note_past_segment_end` and `note_retriggered` still use the note-off itself.

**Known start values.** A ramp starts from the value its parameter has at that moment. The checker knows that value
when the segment's entry or an earlier action of the segment gave it: after an instant set the parameter rests at its
`value`, after a ramp at its target, after a sweep at `to` for an odd `halfCycles` and at `from` for an even one, and a
parameter nothing has touched rests at its catalog default. Four things forget every known start value: an entry
`presetId`, a `load_preset` action, a `program_change`, and an instant set of a parameter the catalog marks not
automatable (such a parameter may change what the other parameters show and write). A ramp after one of them, of a
parameter not set since, is accepted, and its start is read from the plugin at run time: it starts from whatever value
the preset, the program or the plugin left. When a ramp needs a defined start, set the parameter instantly first, then
ramp it. A ramp or sweep of any parameter still running when one of the four happens is refused
(`transition_crosses_state_change`). The start of a controller's ramp is always known (see Controllers).

**Entry state.** Every segment starts from the plugin's default state, recreated before the segment: nothing carries
over from the segment before it. A segment's optional `entry` is applied after that reset, off camera and before the
segment's first action: first its `presetId`, then its `parameters` in listed order. Use `entry` to start a segment
from a preset or from set values without showing the change. Entry values are not recorded and do not count as
changes for `too_many_simultaneous_changes`. The editor is prepared too: `entry.pageId` names the page it shows, with
every tab above it, and then `entry.panels` says which panels and sections are expanded. What they leave out starts as
the catalog marks it: a tab with `default.selected` is selected, and a panel or section is expanded only with
`default.expanded`. A panel or section that allows neither `expand` nor `collapse` cannot collapse: what is inside it
shows. Every member of `entry.panels` must be on the page the segment starts with, the default page or
the one of `entry.pageId` (`element_unavailable`), and may be named once (`duplicate_id`). Expand a panel on another
page with an action, after the page shows.

### Timestamps relative to segment start

Each segment has its own cursor in whole milliseconds, starting at 0 at the segment's start. Times are never video
times: the segment's place in the video is its `startTimeMs`. Segments are listed in start order
(`segments_out_of_order`), and each starts at or after the end of the one before it (`segments_overlap`); a gap
between segments is allowed. A segment lasts until the cursor after its last action, at least `segmentDurationMsMin`
and at most `segmentDurationMsMax`. The run lasts until the last segment's `startTimeMs` plus its duration, at most
`runDurationMsMax`, and should stay within `runDiffersFromTargetPercent` percent of `targetDurationMs`
(`run_differs_from_target`). Milliseconds become samples once, rounded to the nearest sample at the run's sample rate.
The report's outline prints the time of every action, so check it against what you meant. When the program adds time
for a longer narration, a segment lasts longer than this and the later segments start later; the checks and limits
here use the file's own times (see Capture markers and narration).

### Sequential order with non-blocking effects

Actions run in file order, each at the cursor. Ramps, sweeps, notes, chords, event lists, patterns and concurrent
presentation actions do not block: they run on while the next actions start. A `play_note` of 2000 ms followed by a
`set_parameter` therefore changes the parameter at the note's start, not after it; put a `wait` between them to change
it later. Every effect ends inside its segment: a ramp or sweep (`transition_past_segment_end`), every note-off
(`note_past_segment_end`) and every release (`segment_not_ended`).

### Ramp overlap

Two ramps or sweeps of one parameter must not overlap, and a parameter must not be set while its own ramp or sweep
runs (`contradictory_parameter`). A transition may start on the millisecond the previous one of the same parameter
ends. Transitions of different parameters may overlap, but when more than `simultaneousParametersMax` distinct
parameters change (an instant set, or a ramp or sweep running) within one `simultaneousWindowMs` window, the listener
cannot follow them and the checker warns (`too_many_simultaneous_changes`).

Two ramps of one controller must not overlap either, and a controller must not be moved while its own ramp runs
(`contradictory_parameter`). Each controller that moves within the window counts like a parameter towards
`simultaneousParametersMax`. "One controller" means one target here (see Controllers).

No ramp or sweep, of a parameter or of a controller, may still run at a `load_preset`, at a `program_change` or at an
instant set of a parameter that is not automatable (`transition_crosses_state_change`).

### MIDI scheduling

Notes are placed on exact samples: a note-on at the cursor (plus its `timeMs` in `play_events` and in a pattern), its
note-off `durationMs` later or at its own `noteOff` event. The channel is 0 when absent. In one `play_events` list the
times never decrease (`midi_events_out_of_order`), every `noteOn` needs a later `noteOff` of the same channel and note
(`missing_note_off`), every `noteOff` needs an earlier held `noteOn` (`unmatched_note_off`), and a note is not started
again while it is held (`note_retriggered`); a new note during an earlier note's release is allowed. Note events at
one cursor time keep their file order on that sample.

The controller actions, the `controlChange` and `pitchBend` events and `program_change` are placed on exact samples
too. A controller takes its value at once, or with `rampDurationMs` moves there in whole MIDI numbers, as a real wheel
does. `mod_wheel` is controller 1, and `sustain_pedal` is controller 64 with 127 for down and 0 for up. Every rule
judges the controller, not the name of the action, so a `control_change` or a `controlChange` event of 64 is a pedal
movement as well, and the pedal is down from 64 upward. The plugin must listen to the controller on that channel, or
have programs there (`midi_control_unavailable`). At the segment's end the pedal must be up (`pedal_not_released`), and
every other controller should be back at its default (`controller_not_returned`).

### Controllers

A target is what a controller moves in the plugin. Several channels can move the same target, and so can two
controllers: entries of the catalog's `midiControllers` with the same `target` number do. The rules work per target. When
one entry lists the channels 0 and 1, a wheel pushed on channel 0 and returned on channel 1 is returned.

Every segment starts with all controllers at their defaults, the `default` that `midiControllers` gives, and with the
pedal up; nothing carries over from the segment before it. A movement starts from the last value the segment gave its
target, or from the default when there is none.

A preset may reset the controllers, and so may a program. Therefore every controller must be at its default and the
pedal up at a `load_preset` and at a `program_change` (`transition_crosses_state_change`). A return at the same time as a
`load_preset` is in time when it comes before it in the file. An instant set of a parameter that is not automatable does
not ask for this.

At the end of a run the host returns every controller to its default, also when the run stops early. That is a safety
net for the plugin, not a part of the demonstration: return the controllers in the file.

### Waits and settling

Durations in the file are requested automation and note durations, measured on the host's sample clock. The plugin's
own smoothing, its release tail and the editor's display lag are not part of them, so the sound or the picture can
change a little after the requested end; to have a change heard or seen settled, follow it with a `wait`.

A must-complete action needs time to finish: the first later fixed-time or must-complete action of the same segment
comes at least `settleMs` after it (`settle_too_short`). The rule compares cursor times. A `wait` is not an action for
it (it only moves the cursor), and a `capture_marker` or a concurrent action is exempt. So `load_preset`, `wait` of
300, `play_note` is accepted; `load_preset`, `wait` of 299, `play_note` is refused; and `load_preset` followed at once
by a `highlight` is accepted. The checker also accepts a `reset_presentation_state` right after a `highlight`, but the
reset then waits for the highlight to finish, so put a `wait` between the two.

A `program_change` needs `settleMs` on both sides (`settle_too_short`). After it, the next fixed-time or must-complete
action and the next controller movement come at least `settleMs` later. Before it, the last instant set, the last end of a
ramp or sweep and the last controller movement came at least `settleMs` earlier. The time of the movement counts, not that
of its action, so an event of a `play_events` that began earlier is judged too. A note before it needs no such distance
and may still sound across it.

### Failed actions

The checker checks everything it can before the run, but an action can still fail when the demo is replayed: a preset
has not finished loading within `settleMs`, or a `presentation` or `select_page` action is refused by the plugin,
completes too late, or completes without the editor showing its result. Then:

- the segment stops at the failed action, and its later actions do not run;
- every note is released, every controller returns to its default and the editor's presentation state is reset;
- the segment's recordings are not used;
- the later segments still run, because each starts from its own entry state;
- the run ends as failed, and its result names each failed action by its JSON Pointer path with the rule
  `action_failed`, in the same form as a checker finding.

A segment can also fail before its first action, when its entry state cannot be reached:

- the plugin's default state is not recreated, or the plugin refuses the entry's `presetId` or one of its `parameters`;
- the editor's presentation schema or its present state cannot be read, or the schema is not the one the file was
  checked against;
- the highlights are not cleared, or the popups are not closed;
- the page of `entry.pageId` or a member of `entry.panels` is not reached;
- the last check before the recording finds the editor in another state than the entry asks for.

A segment whose entry state cannot be reached runs no action and has no recording, and the later segments still run. The run ends as failed, and
its result names the segment, or the refused entry member, by its JSON Pointer path with the rule
`entry_state_failed`, which also happens only at run time and is not in the rules table either.

`action_failed` happens only at run time: the checker never reports it, so it is not in the rules table.

A failure of the editor, under either rule, also carries an error code of the plugin's presentation interface, which
says what went wrong. When the plugin refused the request, it is the plugin's own code. When the plugin did not refuse
but the result did not come as it must, the code is `action_execution_failed`, with one of four reasons:

- `completed_late`: it was not finished in time. Give it more room: a longer `wait` before the action, or fewer
  changes at the same moment.
- `issued_late`: it could not start in time, because what comes before it took too long. Put a `wait` before it.
- `state_disagrees`: the plugin said it was done, but the editor does not show the result.
- `transport_failed`: the plugin gave no readable answer.

After the last two, replay the file once more; when it fails again at the same place, leave the action out.

### Capture markers and narration

A `capture_marker` names a point in its segment for the video edit. Its `marker` follows the demo ID grammar and is
unique within the segment (`duplicate_marker`), at most `markersPerSegmentMax` per segment. A marker is delayable and
changes no sound. The report marks each marker `holdable` when, at its time, no note sounds (see Sounding), no ramp or
sweep of a parameter or a controller runs and no must-complete action or `program_change` is settling. A controller that
rests away from its default does not matter.

The program may add time to a segment whose recorded narration is longer than its room. It adds the time at the end of
a `wait` where no earlier note sounds, no earlier ramp or sweep runs and no earlier must-complete action or
`program_change` is settling, at a holdable marker, and at the segment's end. It keeps a pause of 300 ms after each narration. While recording it
adds at most 10000 ms at each of these points; afterwards it can only freeze the picture, at a holdable marker, at the
end of a segment's first `wait` with `"untilNarrationEnds": true`, or at the segment's end, for at most 3000 ms each.
Quiet waits and holdable markers inside a segment with a long narration spread the added time; without them it all falls
at the segment's end. Holdability is computed, never declared.

In a segment that has a `wait` with `"untilNarrationEnds": true`, the first such wait decides. The program adds the time
that this wait still needs to end that same pause after the recorded narration, also in the last segment. The time is
added at that wait's end or at a point before it, never after it, so what follows the wait comes after the voice. A later
such wait adds no time, but at the end of each such wait nothing earlier may still sound, run or settle
(`narration_wait_not_quiet`). Without a recorded narration it is a wait like any other.

Everything after such a point moves later by the added time, including the later events of a `play_events` or
`play_pattern` that began before it. A timed highlight that is showing at that point lasts longer by the same time.
Later segments start later. The order of the actions, and the distances between actions on the same side of a point,
do not change.

Every segment has exactly one narration entry: the segment's `narrationSegmentId` names the entry and the entry's
`demoSegmentId` names the segment (`unknown_narration_segment`, `unknown_demo_segment`, `narration_link_mismatch`).
The narration is spoken from its segment's start; markers do not move it. Its `estimatedDurationMs` should fit before
the next segment's start, or, for the last segment, within its duration (`narration_overruns_segment`), and before
the end of the segment's first `wait` with `"untilNarrationEnds": true` (`narration_wait_too_short`). Give every
entry at least one reference that supports its sentence (`unreferenced_narration`), and mark a sentence you are not
sure of with `needsReview` and the reason (`needs_review`); both are review items for a person, never errors. A
`{ "catalog": ... }` reference must name an entry of the catalog (`unknown_reference`); a `{ "manual": ... }` anchor
is checked for its form only.

## Rules

Every finding names one rule. An error makes the file invalid: it is not replayed until it is fixed. A warning and a
review item never block. The checker runs in this order: the bytes (size, encoding, JSON), the `schemaVersion`, the
schema, then the rules on every element the schema accepted, then the quality warnings; a schema error at an element
hides that element's later rules only, so one mistake does not hide the file's other problems. Names in backticks such
as `settleMs` are limits from the Limits table.

The audio and capture conditions the checker covers are only the conditions the file and the run configuration decide:
the run's sample rate and block size, and, when the plugin's facts are known, whether the plugin has an event input
for the notes and an audio output to record. Without the plugin's facts the two plugin rules are not checked, and the
report lists them under `conditionsNotChecked`. Whether the recording started, captured the right window, holds audio,
completed, can be read and lasts a plausible time cannot be known from the file: those conditions are checked when the
demo is recorded.

| Rule | Severity | Triggered when | How to fix |
|---|---|---|---|
| `file_too_large` | error | The file is larger than `fileBytesMax` bytes. Nothing else is checked. | Make the file smaller: fewer segments or actions, or shorter narration text. |
| `not_json` | error | The bytes are not one JSON value in UTF-8: they do not decode as UTF-8 (UTF-16 is refused) or do not parse. | Save the file as UTF-8 JSON (a leading byte order mark is ignored) and fix the syntax error the message names. |
| `schema_version_unsupported` | error | `schemaVersion` is present but is not 1, the only version read. Nothing else is checked. | Write `"schemaVersion": 1` and follow the version 1 format. |
| `schema_violation` | error | A member is missing, not allowed, of the wrong type, or outside a count, length or value bound of the format. | Change the member at the path to match the field reference: the required members, the type and the bound the message names. |
| `noncanonical_name` | error | A known alternative spelling is used, such as `"type": "parameter"`, `"args"` or a segment `description`. It is refused, never rewritten. | Use the canonical name the finding gives, such as `"type": "set_parameter"`, `"arguments"` or `purpose`. |
| `plugin_mismatch` | error | `pluginId` is not the plugin ID of the catalog. | Set `pluginId` to the plugin ID the authoring pack's catalog names. |
| `plugin_version_incompatible` | error | `pluginVersion` has another first component than the plugin build's version, or is newer than it (compared as dotted integers). | Write the demo for the plugin build the finding names: set `pluginVersion` to its version and use its catalog. |
| `unknown_parameter` | error | A `parameterId` (in an action or a segment's `entry`) names no parameter of the catalog. | Use a parameter ID from the catalog; `allowed` lists the nearest ones. |
| `parameter_read_only` | error | A set, ramp or sweep targets a parameter the catalog marks read-only. | Remove the action: a read-only parameter only shows a value. Change a writable parameter instead. |
| `ramp_not_automatable` | error | A `set_parameter` with `rampDurationMs`, or a `sweep_parameter`, targets a parameter the catalog marks not automatable. | Set the parameter instantly (leave out `rampDurationMs`) instead of ramping or sweeping it. |
| `value_out_of_range` | error | A `value`, `from` or `to` is outside the normalized range 0 to 1. | Write the normalized value, a number from 0 to 1. |
| `not_a_step_value` | error | The value of a discrete, enumerated or boolean parameter is not within 1e-6 of one of its steps. | Use one of the step values `allowed` lists, written as the normalized number (a step's name is not accepted). |
| `ramp_on_stepped_parameter` | error | A ramp or sweep targets a discrete, enumerated or boolean parameter. | Set the parameter instantly to one of its step values: ramps and sweeps apply to continuous parameters only. |
| `unknown_preset` | error | A `presetId` (in a segment's `entry` or a `load_preset` action) names no preset of the catalog. | Use a preset ID from the catalog; `allowed` lists the nearest ones. |
| `unknown_page` | error | A `pageId` (in a segment's `entry` or a `select_page` action) names no page of the catalog. | Use a page ID from the catalog; `allowed` lists the nearest ones. |
| `action_not_supported` | error | A `pageId` (in a segment's `entry` or a `select_page` action) names a page that no tab of the plugin's presentation schema shows. | Use a page `allowed` lists, or remove the `pageId` or the action: this page cannot be selected. |
| `midi_control_unavailable` | error | The plugin does not listen to this controller on this channel, or has no programs there; the controller moves a parameter of the catalog; or the catalog does not say what the plugin listens to, because it has no `midiControllers`. | Use a controller and a channel that `midiControllers` of the catalog lists without a `parameterId`, or for a `program_change` a channel of `midiPrograms`. Change a parameter of the catalog with `set_parameter`. When the catalog has neither list, run `krate-demo metadata` again. |
| `presentation_unavailable` | error | A `presentation` or `select_page` action, or a segment's `entry.pageId` or `entry.panels`, is used, but no presentation schema of API version 1 for this plugin is available to check it against: the catalog lists no `elements`. | The snapshot has no presentation schema: it was made before Krate Demo stored one, or the plugin build has no Presentation API. Run `krate-demo metadata` again with a build that has it, or remove the presentation actions. |
| `unknown_element` | error | An `elementId` (in a presentation action or a member of a segment's `entry.panels`) names no element of the plugin's presentation schema. | Use an element ID from the presentation schema; `allowed` lists the nearest ones. |
| `unsupported_action` | error | The presentation action is not one of the actions its element allows; a member of `entry.panels` needs an element that allows `expand` or `collapse`; or `clear_all_highlights` is used with a plugin that shows no highlights. | Use an action the element allows (`allowed` lists them), or target another element. |
| `invalid_action_arguments` | error | A presentation action carries `arguments` it does not take: only `highlight` takes them, a `style` from the schema's highlight styles and a `durationMs` from 1 to 600000. | Remove `arguments`, or give `highlight` a `style` from the schema's highlight styles and a `durationMs` in range. |
| `element_unavailable` | error | The element does not show at that point of the segment: a tab above it is not selected, a panel around it is collapsed, or an open panel covers it (`coveredWhileExpanded` of the catalog). | Select the tab, expand the panel or collapse the covering panel that `allowed` names in an earlier action, or start the segment that way (`entry.pageId`, `entry.panels`). |
| `too_many_highlights` | error | A `highlight` starts while as many other elements are highlighted as the plugin allows (`maxHighlights` of the catalog). A highlight with a `durationMs` counts until `settleMs` after its end. | Remove a highlight that `allowed` names first (`clear_highlight`, `clear_all_highlights`), or give it a `durationMs` that ends earlier. |
| `midi_value_out_of_range` | error | A MIDI number is missing or outside its range: note 0 to 127, velocity 1 to 127 (0 to 127 on a note-off), channel 0 to 15, controller 0 to 127, the value of a controller 0 to 127, of a pitch bend 0 to 16383, program 0 to the plugin's number of programs minus 1. | Bring the number into the range `allowed` states. |
| `midi_events_out_of_order` | error | The `timeMs` values of one `play_events` list, or of a pattern, decrease. | Order the events by `timeMs`, never decreasing. |
| `unmatched_note_off` | error | A `noteOff` has no earlier held `noteOn` of the same channel and note in the same action. | Remove the note-off, or add the matching note-on before it in the same action. |
| `note_retriggered` | error | A `noteOn` comes for a channel and note that is still held (between its note-on and its note-off). | Send the note-off before the next note-on of the same note, or play another note. |
| `unknown_pattern` | error | A `play_pattern` action's `patternId` names no pattern of the catalog. | Use a pattern ID from the catalog; `allowed` lists the nearest ones. |
| `missing_note_off` | error | A `noteOn` of `play_events` or of a pattern has no later `noteOff` of the same channel and note in the same action. | Add the matching `noteOff` to the same action. |
| `note_past_segment_end` | error | A note-off falls after the segment's end, the cursor after its last action. | End the note earlier, or lengthen the segment with a `wait` after it. |
| `pedal_not_released` | error | The sustain pedal is still down (controller 64 at 64 or more) after its last movement in the segment. | Lift the pedal before the segment ends: a `sustain_pedal` with `"down": false`. |
| `segments_out_of_order` | error | The segments are not listed in increasing `startTimeMs`. | List the segments in the order of their `startTimeMs`. |
| `segments_overlap` | error | A segment starts before the previous segment ends (its `startTimeMs` plus its duration). | Move the later `startTimeMs` to or after the end of the previous segment, or shorten the previous segment. |
| `contradictory_parameter` | error | Two ramps or sweeps of one parameter overlap, or the parameter is set while its ramp or sweep runs. The same holds for the ramps and values of one controller. | Let the running transition end first (add a `wait`), or drop one of the two instructions. |
| `transition_past_segment_end` | error | A ramp or sweep of a parameter, or a movement of a controller, ends after the segment's end. | Shorten the transition, or add a `wait` so the segment lasts until it ends. |
| `transition_crosses_state_change` | error | A ramp or sweep of any parameter, or a ramp of a controller, is still running at a `load_preset`, a `program_change` or an instant set of a non-automatable parameter; or a controller is not at its default, or the pedal is down, at a `load_preset` or a `program_change`. | Add a `wait` so the transition ends before the preset load or the set. |
| `settle_too_short` | error | After a must-complete action or a `program_change`, the next fixed-time or must-complete action of the segment comes less than `settleMs` later; or a parameter change or a movement of a controller comes less than `settleMs` before or after a `program_change`. | Put a `wait` of at least `settleMs` after the must-complete action. |
| `duplicate_marker` | error | Two `capture_marker` actions of one segment have the same `marker`. | Give each marker of a segment its own ID. |
| `segment_not_ended` | error | A note's release (its note-off plus the plugin's tail, or `releaseAllowanceMs` when the tail is not known) ends after the segment's final cursor. | End the segment with a `wait` long enough for the release to finish. |
| `narration_wait_not_quiet` | error | At the end of a `wait` with `"untilNarrationEnds": true`, something that began before the wait goes on: a note still sounds (also one that the sustain pedal holds), a ramp or sweep still runs, a controller still moves, or a must-complete action or a `program_change` still settles. | Let it end before the wait ends: start what the message names earlier, make it shorter, or make the wait longer. |
| `duration_out_of_limits` | error | A duration is outside its limit: a wait, ramp, sweep, note, segment or the whole run. | Bring the duration into the range `allowed` states. |
| `run_configuration_unsupported` | error | The run's sample rate is not one of the host's sample rates, or its block size is outside the host's range. | Run at a sample rate and block size the host supports; `allowed` states them. |
| `plugin_has_no_event_input` | error | The file plays notes, but the plugin has no event input. | Remove the notes and patterns: this plugin cannot receive them. |
| `plugin_has_no_audio_output` | error | The plugin has no audio output, so its sound cannot be recorded. | No change to the file helps: demonstrate a plugin that has an audio output. |
| `unknown_narration_segment` | error | A segment's `narrationSegmentId` names no narration entry. | Set `narrationSegmentId` to the `id` of the segment's narration entry, or add that entry. |
| `unknown_demo_segment` | error | A narration entry's `demoSegmentId`, or a shot's `segmentId`, names no segment. | Use the `id` of an existing segment. |
| `narration_link_mismatch` | error | A segment and its narration entry do not name each other. | Link each segment to exactly one narration entry, and that entry's `demoSegmentId` back to the segment. |
| `duplicate_id` | error | Two segments, or two narration entries, have the same ID, ignoring case; or two members of one `entry.panels` name the same element. | Give each segment and each narration entry its own ID. |
| `unsafe_key` | error | A segment, narration or marker ID is a Windows reserved device name, such as `con`, `nul` or `com1`. | Choose another ID. |
| `unknown_reference` | error | A `{ "catalog": ... }` reference names no entry of the catalog. | Reference an existing catalog ID, or cite the manual with a `{ "manual": ... }` anchor instead. |
| `unknown_feature` | error | A segment's `featureIds` names no feature of the catalog. | Use a feature ID from the catalog; `allowed` lists the nearest ones. |
| `provenance_out_of_bounds` | error | The `provenance` object is too large: too many members in one object, nested too deep, or too many bytes. | Shorten `provenance`: it records where the file came from and holds a few short strings. |
| `plugin_version_differs` | warning | `pluginVersion` differs from the plugin build's version, with the same first component and not newer. | Set `pluginVersion` to the build's version once the actions are checked against that build. |
| `run_differs_from_target` | warning | The run's duration differs from `targetDurationMs` by more than `runDiffersFromTargetPercent` percent. | Change the waits or `targetDurationMs` so the two agree. |
| `too_many_simultaneous_changes` | warning | More than `simultaneousParametersMax` distinct parameters and controllers change (an instant set, or a ramp or sweep running) within one `simultaneousWindowMs` window. | Spread the changes out with `wait` actions so a listener can follow each one. |
| `feature_not_demonstrated` | warning | A segment names a feature in `featureIds`, but none of its actions changes one of the feature's related parameters while a note sounds within `audibleWindowMs`. | Change one of the feature's related parameters while a note sounds, or drop the feature from `featureIds`. |
| `change_not_heard` | warning | A parameter change (an instant set, or a ramp's span) has no note sounding within `audibleWindowMs` before or after it. | Play a note around the change so it can be heard. |
| `narration_overruns_segment` | warning | A narration entry's `estimatedDurationMs` exceeds the time from its segment's start to the next segment's start (for the last segment, its duration). | Shorten the narration text, or lengthen the segment. |
| `narration_wait_too_short` | warning | A narration entry's `estimatedDurationMs` exceeds the time from its segment's start to the end of the segment's first `wait` with `"untilNarrationEnds": true`. | Make that wait longer, or shorten the narration text. |
| `narration_wait_missing` | warning | The `demoType` is `feature_deep_dive` or `sound_design_tutorial`, whose segments talk first and then let the viewer listen, but no segment has a `wait` with `"untilNarrationEnds": true` after which a note starts. | Order a segment as talk, then listen: the voice explains, a `wait` with `"untilNarrationEnds": true` lasts until it has ended, then the notes play alone, and their release ends before the next segment starts. |
| `controller_not_returned` | warning | After its last movement in the segment a controller is not at its default, the `default` that `midiControllers` of the catalog gives. A pedal that is down is `pedal_not_released` instead. | Move the controller back to its default before the segment ends; `allowed` states the value. |
| `needs_review` | review | A narration entry carries `needsReview`. | Check the sentence against the manual; remove `needsReview` once it is confirmed. |
| `unreferenced_narration` | review | A narration entry has no `references`. | Add a `{ "catalog": ... }` or `{ "manual": ... }` reference that supports the sentence. |

## Limits

Every limit is a whole number, and every report repeats this table under `limits`. Count and length limits are part of
the schema (`schema_violation`), duration limits are `duration_out_of_limits`, and the file size is `file_too_large`.

| Limit | Value | Meaning |
|---|---|---|
| `fileBytesMax` | 1048576 | The largest file read, in bytes. |
| `segmentsMin` | 1 | The fewest segments in a file. |
| `segmentsMax` | 64 | The most segments in a file, and so the most narration entries. |
| `actionsPerSegmentMax` | 512 | The most actions in one segment. |
| `targetDurationMsMin` | 1000 | The smallest `targetDurationMs`. |
| `targetDurationMsMax` | 7680000 | The largest `targetDurationMs`. |
| `segmentDurationMsMin` | 1000 | The shortest segment, from its start to the cursor after its last action, in milliseconds. |
| `segmentDurationMsMax` | 120000 | The longest segment, in milliseconds. |
| `runDurationMsMax` | 7680000 | The longest run: the last segment's `startTimeMs` plus its duration, in milliseconds. |
| `waitMsMin` | 1 | The shortest `wait`, in milliseconds. |
| `waitMsMax` | 60000 | The longest `wait`, in milliseconds. |
| `rampDurationMsMin` | 10 | The shortest ramp (`rampDurationMs`); leave the member out for an instant set, 0 is refused. |
| `rampDurationMsMax` | 60000 | The longest ramp, in milliseconds. |
| `sweepDurationMsMin` | 100 | The shortest sweep (`durationMs`), in milliseconds. |
| `sweepDurationMsMax` | 60000 | The longest sweep, in milliseconds. |
| `sweepHalfCyclesMin` | 1 | The fewest legs of a sweep (`halfCycles`). |
| `sweepHalfCyclesMax` | 64 | The most legs of a sweep. |
| `noteDurationMsMin` | 10 | The shortest note or chord (`durationMs`), in milliseconds. |
| `noteDurationMsMax` | 60000 | The longest note or chord, in milliseconds. |
| `chordNotesMin` | 1 | The fewest notes in a chord. |
| `chordNotesMax` | 16 | The most notes in a chord. |
| `playEventsMax` | 4096 | The most events in one `play_events` list. |
| `settleMs` | 300 | The least time, in milliseconds, from a must-complete action to the next fixed-time or must-complete action, and between a `program_change` and the changes before and after it. |
| `simultaneousParametersMax` | 4 | The most distinct parameters and controllers that may change within one `simultaneousWindowMs` window before the checker warns. |
| `simultaneousWindowMs` | 500 | The window, in milliseconds, in which simultaneous changes are counted. |
| `audibleWindowMs` | 1000 | How close, in milliseconds before or after, a sounding note must be for a change to count as heard. |
| `releaseAllowanceMs` | 2000 | The release, in milliseconds, assumed after every note-off when the plugin's tail is not known. |
| `runDiffersFromTargetPercent` | 25 | How far, in percent, the run may differ from `targetDurationMs` before the checker warns. |
| `titleMax` | 128 | The longest `title` of the file or of a segment, in characters. |
| `purposeMax` | 512 | The longest segment `purpose`, in characters. |
| `narrationTextMin` | 1 | The shortest narration `text`, in characters: it is never empty. |
| `narrationTextMax` | 2000 | The longest narration `text`, in characters. |
| `pronunciationHintsMax` | 32 | The most entries in one `pronunciationHints`. |
| `pronunciationKeyMax` | 64 | The longest term in `pronunciationHints`, in characters. |
| `pronunciationValueMax` | 128 | The longest spoken form in `pronunciationHints`, in characters. |
| `deliveryNotesMax` | 512 | The longest `deliveryNotes`, in characters. |
| `referencesMax` | 16 | The most entries in one `references` or `documentationReferences` list. |
| `needsReviewReasonMax` | 512 | The longest `needsReview.reason`, in characters. |
| `markersPerSegmentMax` | 64 | The most `capture_marker` actions in one segment. |
| `reportFindingsMax` | 200 | The most findings a report lists; the rest are counted in `omittedFindings`. |

## Report

The checker writes its report as JSON and prints the same report as text. Fix the errors first, starting with the
first finding (an early structural error can cause later ones), check the file again, and repeat until `valid` is
true; then read the warnings and the review items. The report's members, and what to do with each:

- `valid`: true when no finding is an error. Only a valid file is replayed.
- `demoFile`: the `sha256` and the `bytes` of the file as checked. A report is about those exact bytes: after any
  edit, check the file again.
- `snapshot`: the catalog the file was checked against (`sha256`, `pluginId`, `pluginVersion`). If it is not the
  catalog you wrote from, get the current authoring pack.
- `pluginBuild`: the plugin build the file is judged for (`pluginVersion`, `bundleSha256`).
- `presentationSchema`: the presentation schema the elements were checked against (`pluginId`, `schemaRevision`,
  `schemaGeneration`). Absent when there was none: then every action and entry member that needs the editor is refused
  as `presentation_unavailable`.
- `limits`: the Limits table.
- `runConfiguration`: the sample rate, block size and channels the timeline was judged at.
- `outline`: every segment with its `id`, `title`, `purpose`, `startTimeMs` and `durationMs`; every action with its
  `path`, `type`, `action` where it has one, its time `atMs` and, for a ramp, a sweep, a note, a chord, an event list or
  a pattern, its end `endMs`; every marker with its `atMs` and `holdable`; and the descriptions of the segment's
  `shots`. Read it to confirm that each action happens when you meant it to.
- `findings`: at most `reportFindingsMax`, ordered by the checker's order (see Rules), then by path, then by rule. In
  each finding, `ruleId` names the rule (look it up in the Rules table); `severity` is `error` or `warning`; `path` is a
  JSON Pointer to the member (`/segments/0/actions/3/value` is the `value` of the fourth action of the first segment,
  and `""` is the whole file); `value` is the value found, absent when the member is missing; `allowed` is what would be
  accepted: a range `min` to `max`, a list of `values`, a list of `steps` with their names and normalized values, or a
  `description` (a list of more than 32 keeps the 8 nearest and counts the rest in `more`); `fixHint` says what to
  change, and
  `message` says what was found.
- `omittedFindings`: how many findings did not fit in the list; fix the listed ones and check again.
- `reviewItems`: items for a person, never errors: `needs_review` (your flag and its reason) and
  `unreferenced_narration`, each naming its narration entry.
- `conditionsNotChecked`: what this check could not judge. `release_tail`: releases were judged with
  `releaseAllowanceMs`, not the plugin's own tail; `plugin_has_no_event_input` and `plugin_has_no_audio_output`: the
  plugin's facts were not known. The file is checked again before it is replayed, with the loaded plugin's facts and
  its real tail, so a segment whose last `wait` only just covers `releaseAllowanceMs` can still fail
  (`segment_not_ended`) then: leave some room.

The report of the `unknown_parameter` illustration (see Report illustrations), first as JSON, then as text:

<!-- report-example: unknown_parameter -->
```json
{
  "conditionsNotChecked": [
    "plugin_has_no_audio_output",
    "plugin_has_no_event_input",
    "release_tail"
  ],
  "demoFile": {
    "bytes": 890,
    "sha256": "bf80008e4553a1ed11de4745f8a9d74098b78bcdafd0af5da6936f3856b1f695"
  },
  "findings": [
    {
      "allowed": {
        "values": [
          "filter.cutoff",
          "filter.resonance",
          "meter.level",
          "voice.mode",
          "amp.level",
          "env.attack",
          "osc.octave",
          "osc.wave"
        ]
      },
      "fixHint": "Use a parameter ID from the catalog; `allowed` lists the nearest ones.",
      "message": "\"filter.cutof\" is not a parameter of example_synth.",
      "path": "/segments/0/actions/1/parameterId",
      "ruleId": "unknown_parameter",
      "severity": "error",
      "value": "filter.cutof"
    }
  ],
  "limits": {
    "actionsPerSegmentMax": 512,
    "audibleWindowMs": 1000,
    "chordNotesMax": 16,
    "chordNotesMin": 1,
    "deliveryNotesMax": 512,
    "fileBytesMax": 1048576,
    "markersPerSegmentMax": 64,
    "narrationTextMax": 2000,
    "narrationTextMin": 1,
    "needsReviewReasonMax": 512,
    "noteDurationMsMax": 60000,
    "noteDurationMsMin": 10,
    "playEventsMax": 4096,
    "pronunciationHintsMax": 32,
    "pronunciationKeyMax": 64,
    "pronunciationValueMax": 128,
    "purposeMax": 512,
    "rampDurationMsMax": 60000,
    "rampDurationMsMin": 10,
    "referencesMax": 16,
    "releaseAllowanceMs": 2000,
    "reportFindingsMax": 200,
    "runDiffersFromTargetPercent": 25,
    "runDurationMsMax": 7680000,
    "segmentDurationMsMax": 120000,
    "segmentDurationMsMin": 1000,
    "segmentsMax": 64,
    "segmentsMin": 1,
    "settleMs": 300,
    "simultaneousParametersMax": 4,
    "simultaneousWindowMs": 500,
    "sweepDurationMsMax": 60000,
    "sweepDurationMsMin": 100,
    "sweepHalfCyclesMax": 64,
    "sweepHalfCyclesMin": 1,
    "targetDurationMsMax": 7680000,
    "targetDurationMsMin": 1000,
    "titleMax": 128,
    "waitMsMax": 60000,
    "waitMsMin": 1
  },
  "omittedFindings": 0,
  "outline": [
    {
      "actions": [
        {
          "action": "play_note",
          "atMs": 0,
          "endMs": 2000,
          "path": "/segments/0/actions/0",
          "type": "midi"
        },
        {
          "atMs": 0,
          "path": "/segments/0/actions/1",
          "type": "set_parameter"
        },
        {
          "atMs": 0,
          "path": "/segments/0/actions/2",
          "type": "wait"
        }
      ],
      "durationMs": 4000,
      "id": "cutoff",
      "markers": [],
      "purpose": "Brighten a note.",
      "shots": [],
      "startTimeMs": 0,
      "title": "Cutoff"
    }
  ],
  "pluginBuild": {
    "bundleSha256": "5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e",
    "pluginVersion": "1.2.0.0"
  },
  "reviewItems": [],
  "runConfiguration": {
    "blockSize": 256,
    "channels": "stereo",
    "sampleRate": 48000
  },
  "schemaVersion": 1,
  "snapshot": {
    "pluginId": "example_synth",
    "pluginVersion": "1.2.0.0",
    "sha256": "f88356cc48cdb6f7c76993ad64d9129afa50114809ef97b9c58876da8e4bc46c"
  },
  "valid": false
}
```

```text
krate-demo validation report: INVALID (1 errors, 0 warnings, 0 review items)
demo.json sha256 bf80008e4553a1ed11de4745f8a9d74098b78bcdafd0af5da6936f3856b1f695 (890 bytes)
snapshot sha256 f88356cc48cdb6f7c76993ad64d9129afa50114809ef97b9c58876da8e4bc46c: plugin example_synth 1.2.0.0; plugin build 1.2.0.0, bundle sha256 5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e
run configuration 48000 Hz, block 256, stereo

ERROR unknown_parameter at /segments/0/actions/1/parameterId
  value: "filter.cutof"
  allowed: filter.cutoff, filter.resonance, meter.level, voice.mode, amp.level, env.attack, osc.octave, osc.wave
  fix: Use a parameter ID from the catalog; `allowed` lists the nearest ones.
  "filter.cutof" is not a parameter of example_synth.

Not checked: plugin_has_no_audio_output, plugin_has_no_event_input, release_tail

Outline
segment cutoff "Cutoff": starts 0 ms, lasts 4000 ms
  purpose: Brighten a note.
  0 ms to 2000 ms  midi play_note  /segments/0/actions/0
  0 ms  set_parameter  /segments/0/actions/1
  0 ms  wait  /segments/0/actions/2
```

## Report illustrations

Each block below is a complete file that the checker refuses with exactly the error its rule names. They show what a
rule catches; they are not examples to copy.

<!-- illustration: unknown_parameter -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "A misspelled parameter",
  "targetDurationMs": 4000,
  "segments": [
    {
      "id": "cutoff",
      "title": "Cutoff",
      "purpose": "Brighten a note.",
      "documentationReferences": [{ "catalog": "filter.cutoff" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "midi", "action": "play_note", "note": 48, "velocity": 100, "durationMs": 2000 },
        { "type": "set_parameter", "parameterId": "filter.cutof", "value": 0.7 },
        { "type": "wait", "durationMs": 4000 }
      ],
      "narrationSegmentId": "cutoff_voice"
    }
  ],
  "narration": [
    {
      "id": "cutoff_voice",
      "demoSegmentId": "cutoff",
      "text": "The cutoff brightens the note.",
      "estimatedDurationMs": 3000,
      "references": [{ "catalog": "filter.cutoff" }]
    }
  ]
}
```

A stepped parameter takes only its step values, written as normalized numbers:

<!-- illustration: not_a_step_value -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "A value between two steps",
  "targetDurationMs": 4000,
  "segments": [
    {
      "id": "wave",
      "title": "Waveform",
      "purpose": "Change the waveform.",
      "documentationReferences": [{ "catalog": "osc.wave" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "set_parameter", "parameterId": "osc.wave", "value": 0.5 },
        { "type": "midi", "action": "play_note", "note": 48, "velocity": 100, "durationMs": 2000 },
        { "type": "wait", "durationMs": 4000 }
      ],
      "narrationSegmentId": "wave_voice"
    }
  ],
  "narration": [
    {
      "id": "wave_voice",
      "demoSegmentId": "wave",
      "text": "The waveform changes the tone.",
      "estimatedDurationMs": 3000,
      "references": [{ "catalog": "osc.wave" }]
    }
  ]
}
```

A preset load needs `settleMs` before the next note:

<!-- illustration: settle_too_short -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "A note too soon after a preset load",
  "targetDurationMs": 3100,
  "segments": [
    {
      "id": "pad",
      "title": "Wide pad",
      "purpose": "Load a preset and play a note.",
      "documentationReferences": [{ "catalog": "preset.pad.wide" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "load_preset", "presetId": "preset.pad.wide" },
        { "type": "wait", "durationMs": 100 },
        { "type": "midi", "action": "play_note", "note": 48, "velocity": 100, "durationMs": 1000 },
        { "type": "wait", "durationMs": 3000 }
      ],
      "narrationSegmentId": "pad_voice"
    }
  ],
  "narration": [
    {
      "id": "pad_voice",
      "demoSegmentId": "pad",
      "text": "The wide pad preset.",
      "estimatedDurationMs": 2000,
      "references": [{ "catalog": "preset.pad.wide" }]
    }
  ]
}
```

A segment ends only after the last release (`releaseAllowanceMs` after the note-off when the tail is not known):

<!-- illustration: segment_not_ended -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "A segment cut during a release",
  "targetDurationMs": 1500,
  "segments": [
    {
      "id": "short",
      "title": "Short note",
      "purpose": "Play one short note.",
      "documentationReferences": [{ "manual": "playing-notes" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "midi", "action": "play_note", "note": 60, "velocity": 100, "durationMs": 1000 },
        { "type": "wait", "durationMs": 1500 }
      ],
      "narrationSegmentId": "short_voice"
    }
  ],
  "narration": [
    {
      "id": "short_voice",
      "demoSegmentId": "short",
      "text": "One short note.",
      "estimatedDurationMs": 1000,
      "references": [{ "manual": "playing-notes" }]
    }
  ]
}
```

A page is named by its ID in the catalog, and this one is misspelled:

<!-- illustration: unknown_page -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "A page selection",
  "targetDurationMs": 3300,
  "segments": [
    {
      "id": "filter_page",
      "title": "Filter page",
      "purpose": "Show the filter page and play a note.",
      "documentationReferences": [{ "catalog": "page.filter" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "select_page", "pageId": "page.filtre" },
        { "type": "wait", "durationMs": 300 },
        { "type": "midi", "action": "play_note", "note": 48, "velocity": 100, "durationMs": 1000 },
        { "type": "wait", "durationMs": 3000 }
      ],
      "narrationSegmentId": "filter_page_voice"
    }
  ],
  "narration": [
    {
      "id": "filter_page_voice",
      "demoSegmentId": "filter_page",
      "text": "The filter page.",
      "estimatedDurationMs": 2000,
      "references": [{ "catalog": "page.filter" }]
    }
  ]
}
```

Without the plugin's presentation schema, no presentation action can be checked:

<!-- illustration: presentation_unavailable -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "A highlight without a presentation schema",
  "targetDurationMs": 3000,
  "segments": [
    {
      "id": "highlight",
      "title": "Highlight",
      "purpose": "Highlight the cutoff control while a note plays.",
      "documentationReferences": [{ "catalog": "filter.cutoff" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "midi", "action": "play_note", "note": 48, "velocity": 100, "durationMs": 1000 },
        { "type": "presentation", "action": "highlight", "elementId": "filter.cutoff_control" },
        { "type": "wait", "durationMs": 3000 }
      ],
      "narrationSegmentId": "highlight_voice"
    }
  ],
  "narration": [
    {
      "id": "highlight_voice",
      "demoSegmentId": "highlight",
      "text": "This is the cutoff control.",
      "estimatedDurationMs": 2000,
      "references": [{ "catalog": "filter.cutoff" }]
    }
  ]
}
```

A parameter is not set while its own ramp runs:

<!-- illustration: contradictory_parameter -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "A set during a ramp",
  "targetDurationMs": 5000,
  "segments": [
    {
      "id": "cutoff",
      "title": "Cutoff",
      "purpose": "Open the filter while a note plays.",
      "documentationReferences": [{ "catalog": "filter.cutoff" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "midi", "action": "play_note", "note": 48, "velocity": 100, "durationMs": 3000 },
        { "type": "set_parameter", "parameterId": "filter.cutoff", "value": 0.8, "rampDurationMs": 2000 },
        { "type": "wait", "durationMs": 1000 },
        { "type": "set_parameter", "parameterId": "filter.cutoff", "value": 0.2 },
        { "type": "wait", "durationMs": 4000 }
      ],
      "narrationSegmentId": "cutoff_voice"
    }
  ],
  "narration": [
    {
      "id": "cutoff_voice",
      "demoSegmentId": "cutoff",
      "text": "The cutoff opens the filter.",
      "estimatedDurationMs": 3000,
      "references": [{ "catalog": "filter.cutoff" }]
    }
  ]
}
```

An open panel can cover an element beside it, and only the catalog says so. Suppose the catalog's element
`osc.wave_popup` has `coveredWhileExpanded` with `env.envelope_panel`. Then this file is refused, because the panel is
still open when the highlight starts. The finding, as the checker prints it, follows the file:

<!-- context-illustration: element_unavailable -->
```json
{
  "schemaVersion": 1,
  "pluginId": "example_synth",
  "pluginVersion": "1.2.0.0",
  "title": "A highlight under an open panel",
  "targetDurationMs": 3000,
  "segments": [
    {
      "id": "waveform",
      "title": "Waveform",
      "purpose": "Open the envelope panel, then point at the waveform list.",
      "documentationReferences": [{ "catalog": "osc.wave" }],
      "startTimeMs": 0,
      "actions": [
        { "type": "presentation", "action": "expand", "elementId": "env.envelope_panel" },
        { "type": "wait", "durationMs": 500 },
        { "type": "presentation", "action": "highlight", "elementId": "osc.wave_popup" },
        { "type": "wait", "durationMs": 2500 }
      ],
      "narrationSegmentId": "waveform_voice"
    }
  ],
  "narration": [
    {
      "id": "waveform_voice",
      "demoSegmentId": "waveform",
      "text": "This is the waveform list.",
      "estimatedDurationMs": 2000,
      "references": [{ "catalog": "osc.wave" }]
    }
  ]
}
```

```text
ERROR element_unavailable at /segments/0/actions/2/elementId
  value: "osc.wave_popup"
  allowed: env.envelope_panel
  fix: Select the tab, expand the panel or collapse the covering panel that `allowed` names in an earlier action, or start the segment that way (`entry.pageId`, `entry.panels`).
  osc.wave_popup does not show at this point: the open panel env.envelope_panel covers it
```
