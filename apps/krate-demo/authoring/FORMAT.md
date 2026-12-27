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
last released at 900 ms).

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
| `targetDurationMs` | integer | yes | 1000 to 600000; the run should stay within 25 % of it | - |
| `demoType` | string | no | `short_feature_walkthrough` | - |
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
| `segments[].actions[midi:play_events].events[].type` | string | yes | `noteOn` or `noteOff` (`controlChange` and `pitchBend` are refused: the host does not support them) | - |
| `segments[].actions[midi:play_events].events[].channel` | integer | no | 0 to 15; absent means 0 | - |
| `segments[].actions[midi:play_events].events[].note` | integer | no | 0 to 127; needed by `noteOn` and `noteOff` | - |
| `segments[].actions[midi:play_events].events[].velocity` | integer | no | 1 to 127 on `noteOn`, 0 to 127 on `noteOff` | - |
| `segments[].actions[midi:play_events].events[].controller` | integer | no | `controlChange` only, which the host refuses | - |
| `segments[].actions[midi:play_events].events[].value` | integer | no | `controlChange` and `pitchBend` only, which the host refuses | - |
| `segments[].actions[midi:play_pattern].type` | string | yes | `midi` | - |
| `segments[].actions[midi:play_pattern].action` | string | yes | `play_pattern` | - |
| `segments[].actions[midi:play_pattern].patternId` | string | yes | a pattern of the catalog | `catalog.json` `patterns` |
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

Plays a list of note events, each at `timeMs` after the cursor. The times never decrease, every `noteOn` has a later
`noteOff` of the same channel and note in the same list, and a note is not started again while it is held. Only
`noteOn` and `noteOff` are sent.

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

### load_preset

Loads a preset of the catalog. It must complete before the next fixed-time or must-complete action: put a `wait` of
at least `settleMs` after it. A preset load forgets every known start value (see Known start values under Timeline),
and no ramp or sweep may still run when it happens.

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
| fixed | `set_parameter`, `sweep_parameter`, `midi:play_note`, `midi:play_chord`, `midi:play_events`, `midi:play_pattern` |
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
among the MIDI actions file order holds too. A parameter change and a note at the same cursor time are simultaneous:
the plugin receives both in one block, and no order between them is promised. When a note must sound with the new
value, put a `wait` between the change and the note.

**Sounding.** A note sounds from its note-on until its note-off plus its release. The release is the plugin's tail
when the checker knows it, else `releaseAllowanceMs`, and the report then lists `release_tail` under
`conditionsNotChecked`. This one definition decides whether a change is heard (`change_not_heard`,
`feature_not_demonstrated`), whether a marker is safe to hold, and whether a segment has ended: every release must end
at or before the segment's final cursor (`segment_not_ended`), whatever gap follows before the next segment.

**Known start values.** A ramp starts from the value its parameter has at that moment. The checker knows that value
when the segment's entry or an earlier action of the segment gave it: after an instant set the parameter rests at its
`value`, after a ramp at its target, after a sweep at `to` for an odd `halfCycles` and at `from` for an even one, and a
parameter nothing has touched rests at its catalog default. Three things forget every known start value: an entry
`presetId`, a `load_preset` action, and an instant set of a parameter the catalog marks not automatable (such a
parameter may change what the other parameters show and write). A ramp after one of them, of a parameter not set
since, is accepted, and its start is read from the plugin at run time: it starts from whatever value the preset or
the plugin left. When a ramp needs a defined start, set the parameter instantly first, then ramp it. A ramp or sweep of
any parameter still running when one of the three happens is refused (`transition_crosses_state_change`).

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
cannot follow them and the checker warns (`too_many_simultaneous_changes`). No ramp or sweep may still run at a
`load_preset` or at an instant set of a parameter that is not automatable (`transition_crosses_state_change`).

### MIDI scheduling

Notes are placed on exact samples: a note-on at the cursor (plus its `timeMs` in `play_events` and in a pattern), its
note-off `durationMs` later or at its own `noteOff` event. The channel is 0 when absent. Only `noteOn` and `noteOff` are
sent; `controlChange` and `pitchBend` are refused (`midi_type_not_supported`). In one `play_events` list the times
never decrease (`midi_events_out_of_order`), every `noteOn` needs a later `noteOff` of the same channel and note
(`missing_note_off`), every `noteOff` needs an earlier held `noteOn` (`unmatched_note_off`), and a note is not started
again while it is held (`note_retriggered`); a new note during an earlier note's release is allowed. MIDI actions at
one cursor time keep their file order on that sample.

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

### Failed actions

The checker checks everything it can before the run, but an action can still fail when the demo is replayed: a preset
has not finished loading within `settleMs`, or a `presentation` or `select_page` action is refused by the plugin,
completes too late, or completes without the editor showing its result. Then:

- the segment stops at the failed action, and its later actions do not run;
- every note is released and the editor's presentation state is reset;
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
changes no sound. The report marks each marker `holdable` when, at its time, no note sounds (note-off plus release), no
ramp or sweep runs and no must-complete action is settling.

The program may add time to a segment whose recorded narration is longer than its room. It adds the time at the end of
a `wait` where no earlier note sounds, no earlier ramp or sweep runs and no earlier must-complete action is settling,
at a holdable marker, and at the segment's end. It keeps a pause of 300 ms after each narration. While recording it
adds at most 10000 ms at each of these points; afterwards it can only freeze the picture, at a holdable marker or the
segment's end, for at most 3000 ms each. Quiet waits and holdable markers inside a segment with a long narration
spread the added time; without them it all falls at the segment's end. Holdability is computed, never declared.

Everything after such a point moves later by the added time, including the later events of a `play_events` or
`play_pattern` that began before it. A timed highlight that is showing at that point lasts longer by the same time.
Later segments start later. The order of the actions, and the distances between actions on the same side of a point,
do not change.

Every segment has exactly one narration entry: the segment's `narrationSegmentId` names the entry and the entry's
`demoSegmentId` names the segment (`unknown_narration_segment`, `unknown_demo_segment`, `narration_link_mismatch`).
The narration is spoken from its segment's start; markers do not move it. Its `estimatedDurationMs` should fit before
the next segment's start, or, for the last segment, within its duration (`narration_overruns_segment`). Give every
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
| `midi_type_not_supported` | error | An event of `play_events` or of a pattern is a `controlChange` or `pitchBend`; the host sends `noteOn` and `noteOff` only. | Use only `noteOn` and `noteOff` events; make the change with a parameter action instead. |
| `presentation_unavailable` | error | A `presentation` or `select_page` action, or a segment's `entry.pageId` or `entry.panels`, is used, but no presentation schema of API version 1 for this plugin is available to check it against: the catalog lists no `elements`. | The snapshot has no presentation schema: it was made before Krate Demo stored one, or the plugin build has no Presentation API. Run `krate-demo metadata` again with a build that has it, or remove the presentation actions. |
| `unknown_element` | error | An `elementId` (in a presentation action or a member of a segment's `entry.panels`) names no element of the plugin's presentation schema. | Use an element ID from the presentation schema; `allowed` lists the nearest ones. |
| `unsupported_action` | error | The presentation action is not one of the actions its element allows; a member of `entry.panels` needs an element that allows `expand` or `collapse`; or `clear_all_highlights` is used with a plugin that shows no highlights. | Use an action the element allows (`allowed` lists them), or target another element. |
| `invalid_action_arguments` | error | A presentation action carries `arguments` it does not take: only `highlight` takes them, a `style` from the schema's highlight styles and a `durationMs` from 1 to 600000. | Remove `arguments`, or give `highlight` a `style` from the schema's highlight styles and a `durationMs` in range. |
| `element_unavailable` | error | The element does not show at that point of the segment: a tab above it is not selected, a panel around it is collapsed, or an open panel covers it (`coveredWhileExpanded` of the catalog). | Select the tab, expand the panel or collapse the covering panel that `allowed` names in an earlier action, or start the segment that way (`entry.pageId`, `entry.panels`). |
| `too_many_highlights` | error | A `highlight` starts while as many other elements are highlighted as the plugin allows (`maxHighlights` of the catalog). A highlight with a `durationMs` counts until `settleMs` after its end. | Remove a highlight that `allowed` names first (`clear_highlight`, `clear_all_highlights`), or give it a `durationMs` that ends earlier. |
| `midi_value_out_of_range` | error | A MIDI number is outside its range: note 0 to 127, velocity 1 to 127 (0 to 127 on a note-off), channel 0 to 15. | Bring the number into the range `allowed` states. |
| `midi_events_out_of_order` | error | The `timeMs` values of one `play_events` list, or of a pattern, decrease. | Order the events by `timeMs`, never decreasing. |
| `unmatched_note_off` | error | A `noteOff` has no earlier held `noteOn` of the same channel and note in the same action. | Remove the note-off, or add the matching note-on before it in the same action. |
| `note_retriggered` | error | A `noteOn` comes for a channel and note that is still held (between its note-on and its note-off). | Send the note-off before the next note-on of the same note, or play another note. |
| `unknown_pattern` | error | A `play_pattern` action's `patternId` names no pattern of the catalog. | Use a pattern ID from the catalog; `allowed` lists the nearest ones. |
| `missing_note_off` | error | A `noteOn` of `play_events` or of a pattern has no later `noteOff` of the same channel and note in the same action. | Add the matching `noteOff` to the same action. |
| `note_past_segment_end` | error | A note-off falls after the segment's end, the cursor after its last action. | End the note earlier, or lengthen the segment with a `wait` after it. |
| `segments_out_of_order` | error | The segments are not listed in increasing `startTimeMs`. | List the segments in the order of their `startTimeMs`. |
| `segments_overlap` | error | A segment starts before the previous segment ends (its `startTimeMs` plus its duration). | Move the later `startTimeMs` to or after the end of the previous segment, or shorten the previous segment. |
| `contradictory_parameter` | error | Two ramps or sweeps of one parameter overlap, or the parameter is set while its ramp or sweep runs. | Let the running transition end first (add a `wait`), or drop one of the two instructions. |
| `transition_past_segment_end` | error | A ramp or sweep ends after the segment's end. | Shorten the transition, or add a `wait` so the segment lasts until it ends. |
| `transition_crosses_state_change` | error | A ramp or sweep of any parameter is still running at a `load_preset` or at an instant set of a non-automatable parameter. | Add a `wait` so the transition ends before the preset load or the set. |
| `settle_too_short` | error | After a must-complete action, the next fixed-time or must-complete action of the segment comes less than `settleMs` later. | Put a `wait` of at least `settleMs` after the must-complete action. |
| `duplicate_marker` | error | Two `capture_marker` actions of one segment have the same `marker`. | Give each marker of a segment its own ID. |
| `segment_not_ended` | error | A note's release (its note-off plus the plugin's tail, or `releaseAllowanceMs` when the tail is not known) ends after the segment's final cursor. | End the segment with a `wait` long enough for the release to finish. |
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
| `too_many_simultaneous_changes` | warning | More than `simultaneousParametersMax` distinct parameters change (an instant set, or a ramp or sweep running) within one `simultaneousWindowMs` window. | Spread the changes out with `wait` actions so a listener can follow each one. |
| `feature_not_demonstrated` | warning | A segment names a feature in `featureIds`, but none of its actions changes one of the feature's related parameters while a note sounds within `audibleWindowMs`. | Change one of the feature's related parameters while a note sounds, or drop the feature from `featureIds`. |
| `change_not_heard` | warning | A parameter change (an instant set, or a ramp's span) has no note sounding within `audibleWindowMs` before or after it. | Play a note around the change so it can be heard. |
| `narration_overruns_segment` | warning | A narration entry's `estimatedDurationMs` exceeds the time from its segment's start to the next segment's start (for the last segment, its duration). | Shorten the narration text, or lengthen the segment. |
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
| `targetDurationMsMax` | 600000 | The largest `targetDurationMs`. |
| `segmentDurationMsMin` | 1000 | The shortest segment, from its start to the cursor after its last action, in milliseconds. |
| `segmentDurationMsMax` | 120000 | The longest segment, in milliseconds. |
| `runDurationMsMax` | 600000 | The longest run: the last segment's `startTimeMs` plus its duration, in milliseconds. |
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
| `settleMs` | 300 | The least time, in milliseconds, from a must-complete action to the next fixed-time or must-complete action. |
| `simultaneousParametersMax` | 4 | The most distinct parameters that may change within one `simultaneousWindowMs` window before the checker warns. |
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
    "runDurationMsMax": 600000,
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
    "targetDurationMsMax": 600000,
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
    "sha256": "66437772bd8ca62ae9e523f651f52770c2f6b907d50d1d28e677892a871825a4"
  },
  "valid": false
}
```

```text
krate-demo validation report: INVALID (1 errors, 0 warnings, 0 review items)
demo.json sha256 bf80008e4553a1ed11de4745f8a9d74098b78bcdafd0af5da6936f3856b1f695 (890 bytes)
snapshot sha256 66437772bd8ca62ae9e523f651f52770c2f6b907d50d1d28e677892a871825a4: plugin example_synth 1.2.0.0; plugin build 1.2.0.0, bundle sha256 5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e5e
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
