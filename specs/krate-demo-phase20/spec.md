# Feature Specification: Krate Demo Phase 20: Effect Plugins and the Audio Input Source

**Spec slug:** `krate-demo-phase20`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 20 (:1822-1848), cited below as "R". Decisions log: Q14 (:94-95, the two effects are in,
"with a file-based audio input"), Q15 (a non-automatable writable parameter is set at once, never ramped), Q7 (48 kHz delivery), Q12
(ddagrab), S1 (no AI inside), S4 (validation is the only gate), R-OPT (the Presentation API is an optional Windows build). Reuse inventory
:512 (Disrumpo's panels) and :513 (scroll containers).
**Plan sections read** (`specs/ai_vst_demo_production_system_plan.md`): §2 goal 13 (:46), §7.4, §7.6 (:482-490), §8, §10 (:589-664), §11
(:666-692); addendum §5.2 (:1515-1531, asynchronous completion), §5.3 (UI thread), §7, §12 (:1811-1826), §13 (:1828-1851), §14.2 (:1867-1877,
expand and collapse :1871), §14.6 (:1908-1921), §15 Phase E (:1975-1982), §16 (:1984-1999).
**Depends on:**
- The roadmap names 5 (demo host), 17 (shared helper, conformance probe, lint, guide; "P17") and 18 (onboarding pattern, `coveredElements`; "P18").
- In practice also Phase 19 (`specs/krate-demo-phase19/spec.md`, "P19"): rebuilt views, conditions (`shownWhile`), scroll containers, several
  popups, parameter families, output parameters, the shared test session. Both effects need most of it. P19 is planned, not built.
- Through them: Phase 6 (metadata, "P6"), 7 (validator, "P7"), 8 (pack), 9 (capture, "P9"), 10 (engine, "P10"), 12 (presentation actions),
  14 (reading a voice file with FFmpeg, "P14"), 22, 23 and 25 (each changes the demo file or the documents first).

**External tools:** the roadmap names none for this phase. No library is added. FFmpeg and ffprobe are used as P14 already uses them
(`apps/krate-demo/src/narration/decode.ts`): the same options, with the target sample rate as a parameter. Options documented at
https://ffmpeg.org/ffmpeg.html ("-ar"), https://ffmpeg.org/ffprobe.html and https://ffmpeg.org/ffmpeg-protocols.html (`protocol_whitelist`), as that file
records; the measured version is FFmpeg 9.1. The plan stage reads the pages again before it adds an option.
**Status:** DRAFT. Specification only, no implementation. Krate Demo is a Windows application (user ruling 2026-12-15).
**Date:** 2026-12-27. Verified against `feat/krate-demo` at `740fb33d2`. Paths without a root are under `apps/krate-demo/`.

---

## Overview

Seven of the nine Krate plugins make a sound when a note is played. The other two are effects: **Iterum**, a delay, and **Disrumpo**, a
multi-band distortion. They change a sound that comes in, and are silent without one. Today the demo host gives every audio input silence
(`host/src/process_loop.cpp:1713-1721`; Phase 5 FR-024), so neither can be demonstrated.

This phase adds an audio input: the user imports a sound file into the project, and the demo file says when it plays, from where in the file
and how loud. The demo host plays it into the plugin on the same sample clock as notes and parameter changes. Then both effects get what the
instruments have: the Presentation API, a metadata sidecar, an authoring pack and a smoke demo file.

**What exists afterwards**
1. A new command, `import-input`, and a new demo-file action, `play_input`.
2. The metadata says whether a plugin is an instrument or an effect, and the catalog says whether it needs an input and which inputs the
   project has.
3. The conformance probe is green in the tests of both effects. With them, every Krate plugin has the Presentation API, which is the addendum's
   Phase E deliverable. This needs Vorago, and Vorago needed the user's yes, given on 2026-12-27 (DS1).
4. `expand` and `collapse` work on a panel that moves over time, and report `completed` only when it has arrived.
5. A recorded smoke demo of each effect.

## Scope and non-goals

**In scope:** the five components of R :1829-1839 and what they need in the helper, the probe, the metadata, the validator, the engine and the demo host.

**The application contains no AI:** no model call, no speech service, no MCP server. Nothing here adds one.

**Not in this phase:**
- Live audio input from a device (R :1848). The demo host still opens no audio device.
- A built-in library of sounds. The roadmap says "a file from the project". The user, or a lane script, supplies the file.
- An input for the sidechain of Innexus and Ruinae (P19 exception E14; DS4). It stays a named later item on the roadmap, and the user picks its phase (FR-045).
- Editor sizes that differ between the segments of one project. A possible later addition (FR-017).
- Looping, pitch or tempo changes, mixing of two sources, and automation of the input's level. A file is played as it is.
- An authoring trial with an LLM, a final MP4 and voice files. The roadmap asks for packs and smoke demo files (R :1839).
- Any new plugin parameter, state byte, preset, `editor.uidesc` change or `process()` change. No DSP changes (R :1846).
- A Presentation API contract version other than 1.0. One rule of it, PD20, is changed (DS11, FR-045).
- New demo formats (Phase 22), visual emphasis (Phase 23), MIDI controllers (Phase 25).
- Bugs of the published editors that this work finds. They are written down in `compliance.md`, and the user decides.

## Clarifications

### Session 2026-12-27

The answers are the main loop's recommended answers, taken under the user's blanket approval of 2026-12-25 ("assume I use all your recommended answers"). They are not specific
rulings of the user, and the user can still overrule each one. The exceptions are the user's own rulings of 2026-12-27: Q1 (Vorago), the last-but-one question (one editor size
per project), and the three points below.

- **Settle time.** Disrumpo's four band panels get up to 800 ms to open or close; a panel may have its own time, everything else keeps 300 ms ("Yes, 800 ms for those four"). [FR-056]
- **A highlight on a partly covered control** is hidden and comes back when the panel closes ("Hide it, then bring it back"). [DS10, FR-027]
- **The cover check** may skip exactly twelve named elements ("Yes, skip those twelve"). [FR-040, SC-018]

- Q: Is Vorago in or out, and what closes this phase if its presentation interface is not approved? -> A (**user ruling of 2026-12-27**, `specs/krate-demo-phase19/evidence/vorago-ruling.md`): Vorago's
  ON build (never installed or published) gets the interface in Phase 19, so the lint baseline becomes empty here. Nothing in this phase depends on the Vorago code. When the answer is no, SC-016 and the Phase E deliverable are recorded
  as NOT MET until the user rules on the roadmap's outcome; no outcome is changed without that ruling. [FR-032, FR-051, FR-052, SC-016, SC-029]
- Q: May a parameter that hosts can see back a tab or a panel, set on the controller without a host edit, when it cannot be automated, is not saved and is not used by the processor? -> A: Yes. PD20 is loosened; Disrumpo's band panels, band tabs
  and modulation panel become `expand`, `collapse` and `select`, and these parameters leave the catalog (`notOffered`). [FR-013, FR-029, FR-034, FR-035, FR-038, FR-045, SC-013, SC-014, SC-032]
- Q: What happens to a running `play_input` when a longer voice file adds time to the segment? -> B: Time may be added at a wait or marker during a play, and the play gets longer by the same time when the file has enough audio left; otherwise
  that point is not offered. [FR-054, FR-007, FR-009, FR-023, SC-034]
- Q: In which part of the take must sound be found for a `play_input`? -> B: From the start of the play to the end of its tail (the plugin's tail or `releaseAllowanceMs`), cut at the next play or the segment's end. A late echo counts, and a
  dead input is still found. [FR-024, SC-012]
- Q: How does the author play a file to its very end, or repeat a short loop? -> B: `durationMs` is optional; without it the play runs to the file's last frame, with no fade out. No repeat: a short loop is imported at the needed length. [FR-005,
  FR-006, FR-009, FR-019, SC-002, SC-008]
- Q: What does the application tell the author about the sound inside an input, and does it change its level at import? -> B: The import also measures the peak and the silent stretches. The catalog lists both, the import warns about a file at full
  scale, and the validator refuses a play that lies wholly in silence. The samples stay as they are. [FR-001, FR-003, FR-006, FR-014, FR-055, SC-006, SC-008, SC-011]
- Q: May the segments of one project be recorded at different editor sizes? -> A (**user ruling of 2026-12-27**, "Yes, for now"): No. One `videoSize` per project and the same entry state in every segment. Capture stays unchanged in this. Per-segment sizes are recorded as a possible later
  addition (see "Scope and non-goals"). [FR-017, SC-008, SC-023]
- Q: Does this phase also feed the sidechain inputs of Innexus and Ruinae (Phase 19's exception E14)? -> C: No, only a main input bus is fed. The roadmap gets a dated line that keeps these sidechain inputs as a named later item for which the user
  picks the phase. [FR-019, FR-020, FR-045, SC-004, SC-029]

## Terms

- **ON, OFF, ON tree, OFF tree, helper, probe, guide, conditional element, rebuilt view, flush:** as in P19 "Terms".
- **Input source, or input:** a sound file that `import-input` has read, checked and stored in the project.
- **Main input bus:** an audio input bus of type `kMain`. A sidechain has the type `kAux`
  (`extern/vst3sdk/pluginterfaces/vst/ivstcomponent.h:82-85`, :102).
- **Timed panel:** a panel that takes time to reach its new size. Disrumpo's take 250 ms (`plugins/disrumpo/src/controller/controller.cpp:1165-1174`).
- **View switch:** a parameter that only changes what the editor shows. The processor does not use it and it is not saved.
- **Smoke demo file:** the hand-written demonstration of one plugin that this phase records.
- **<P>:** each of the two effects in turn. **Phase base:** the last commit before the build stage of this phase.

## Decisions of this spec

- **DS1. This phase is built after Phase 19.** The roadmap's edge list names 5, 17 and 18, but both editors need what P19's shared slice brings: Iterum's
  ten mode panels and Disrumpo's 26 type panels are rebuilt views. Phases 25, 22 and 23 come before P19 (P19 FR-061). The first task checks what they changed (FR-053).
  - The roadmap's outcome is an empty lint baseline (R :1842). It can only be reached when Vorago has left the baseline, and that needs the user's own yes
    (P19 FR-059). The user said yes on 2026-12-27: Vorago's ON build, never installed or published, gets the interface in Phase 19. Nothing
    in this phase depends on the Vorago code (FR-052). While the baseline is `["vorago"]`, SC-016 and the Phase E deliverable are NOT MET, and `compliance.md` says so, until the user rules on the roadmap's outcome. No outcome is changed
    without that ruling.
- **DS2. The input is an action, `play_input`, not a field of the segment.** The roadmap leaves the choice open. An action can start after a
  sentence of the narration, can be stopped and started again with another part of the file, moves with the actions around it when the narration
  makes a segment longer (`src/engine/apply-holds.ts`), and counts as sound exactly like a note. A segment field could do none of this.
- **DS3. The file is imported first, by a command of its own, as voice files are.** `validate` and `run` then deal with a checked WAV in a known format, and
  start no conversion. The demo file names the input by its ID and never by a path, like presets and patterns.
  - The import converts to the sample rate of the project's run configuration, so the host never resamples. Changing the rate later asks for
    a new import, by name (`audio_input_unusable`).
- **DS4. Only the main input bus is fed.** Innexus and Ruinae have a sidechain, which is optional and not active by default (`plugins/innexus/src/processor/processor.cpp:93-98`,
  `plugins/ruinae/src/processor/processor.cpp:109-113`). Neither smoke demo of P19 needs it. E14 stays deferred, with the reason that no demonstration asks
  for it; the roadmap keeps it as a named later item for which the user picks the phase (FR-045), and the action can get a member for it later without changing old files.
- **DS5. "Kind" and "needs an input" are two facts.** The kind comes from the buses, as the roadmap asks: `effect` when the plugin has a main audio
  input bus, else `instrument`. The buses cannot say whether notes make a sound: the test fixture (`fixture-plugin/src/fixture_processor.cpp:56-58`) and
  Disrumpo (`plugins/disrumpo/src/processor/processor.cpp:81-86`) both have a stereo input, a stereo output and an event input, but only the fixture sounds
  when a note is played. Disrumpo uses its event input for MIDI controllers only. So the sidecar states `needsAudioInput`, and only for an effect.
- **DS6. `schemaVersion` of the demo file does not change.** The new action type is an addition, as in Phases 14, 22 and 25: an old file means what it meant, and an
  older build refuses a file with the new action because the schema is closed. It is allowed in versions 1 and 2 (Phase 23 introduces 2).
- **DS7. The host reads the whole input into memory before the run.** The audio thread then only copies samples: no file access, no allocation, no
  lock.
- **DS8. The input starts and ends without a click only where a click would be made.** A 5 ms linear fade in when the play starts inside the
  file, a 5 ms fade out when it ends before the file does. A play of the whole file is untouched, so a drum hit at its start keeps its attack.
- **DS9. A timed panel is served by waiting, not by hurrying.** The helper starts the plugin's own animation and answers `pending`. It reports `completed`
  when the live view has its final rectangle. The plugin's animation is not switched off or shortened: the recording should show it. What Disrumpo's panels do was measured; see
  "The two plugins".
- **DS10. A panel that covers part of an element counts as covering it.** Disrumpo's detail panels lie over the band strips and over each other and cut
  many elements in ways that leave no single rectangle. P17 refuses that with `panel_shape_not_served` and leaves the case to this phase (guide
  §9). The validator cannot know shapes, so a valid file could fail at run time. From now on such an element counts as covered: it
  is not shown, a highlight on it stays set and is not drawn until the panel has closed, and the panel may move. Validator and plugin then follow one rule.
- **DS11. Disrumpo's view switches become tabs and panels, and are not parameters of the catalog.** Whether a band's detail panel is open is a parameter that hosts can see
  but not automate (`plugins/disrumpo/src/controller/parameter_registration.cpp:771-773`). The processor takes no action on it
  (`processor_params.cpp:804-809`) and the state does not hold it. P19 allows a page switch to be a tab when it is hidden, not automatable, unsaved and unused by the
  processor. Disrumpo's meet all but "hidden". The reason behind the rule is that the API must not become a second way to change sound, and these
  cannot change sound. So the rule drops "hidden" for switches that meet the other three (FR-045). To have one path only, such a parameter is then not
  offered for `set_parameter` (FR-013). This changes a rule of the contract and touches the roadmap's "Presentation state is never a parameter" (:2185). Decided yes (Clarifications, second question).
- **DS12. Iterum's Mode stays a control.** It is an audio parameter, and the contract names it as the example of what must never be a tab
  (`specs/krate-demo/contracts/presentation-api.md:565-573`). A demonstration changes it with `set_parameter`, and the ten panels are conditional elements.
- **DS13. A panel that resizes the editor may only move between segments.** Disrumpo's modulation panel makes the window 230 units higher
  (`plugins/disrumpo/src/controller/visibility_controllers.h:268`, :318-336). A recording has one fixed size: capture compares the window with `videoSize` at the start
  (`src/capture/controller.ts:440-444`) and measures it again at the end. So the panel can be part of a segment's entry state, the same in all segments, and nothing
  inside a segment may move it (FR-017).
- **DS14. Nothing is installed, no voice file is needed, and `process()` is not touched.** As in P19 DS10. The CPU lane is not needed.

## The two plugins

What was read, and what follows. Exact counts and the element tables are made in the plan stage, from the running plugin.

| | Iterum | Disrumpo |
|---|---|---|
| Version | 1.2.3 (origin already has the tag `iterum/v1.2.4`; the base check looks at it) | 1.2.3 |
| Buses | stereo in, stereo out, no event input (`processor.cpp:67-69`) | stereo in, stereo out, event input for MIDI controllers (`processor.cpp:81-86`) |
| Editor (design units) | 940 x 608 | 1000 x 600 after opening (`controller.cpp:1181-1192`); 1000 x 830 with the modulation panel |
| Preset files | 101 | 120 |
| Tabs | none: Mode is an audio parameter | Main / Shape in each of 4 bands |
| Rebuilt views | 1 container with 10 mode panels (`editor.uidesc:706`) | 4 tab containers (`editor.uidesc:556-589`), 8 containers of 26 type panels |
| Panels | none | 4 band detail panels, animated with a 250 ms curve, overlapping; the modulation panel, at once, which resizes the editor |
| Scroll container | none | 1, the 32-route matrix, inside the modulation panel (`editor.uidesc:774`) |
| Popups | preset browser | preset browser |
| Tail | infinite (`processor.h:99`) | reported by the plugin, changes with its settings (`processor.cpp:1105`) |

- **Iterum.** Besides Mode, its editor hides groups by the digital era, the multi-tap pattern and the freeze pattern (`controller.cpp:880-955`). `TapPatternEditor` edits
  more than 16 parameters in one view, the case of P19 FR-006.
- **Disrumpo, bands.** A band strip shows only while Band Count reaches it. The detail panel of a hidden band does not open: the controller returns without moving
  (`animated_expand_controller.cpp`, `update`, "Guard against expanding a hidden band's detail panel"). When Band Count changes, a panel appears or disappears at once.
- **Disrumpo, panel places.** Each panel is 690 x 290 in a 960 wide area, at 240 units per band, moved left to fit
  (`animated_expand_controller.cpp`, `positionContainerForBand`). So the panels of bands 3 and 4 lie on the same place, and all four overlap. The panel of the higher band is on top.
- **Disrumpo, how a detail panel moves.** Measured on 2026-12-27 on the real controller and editor, bands 1 and 2, with the message loop running:
  - Right after opening, all four panels are visible at full height, although `editor.uidesc:593` says `visible="false"`. The first deferred update hides them and starts to shrink them, unseen, to height 0.
    The helper delivers that update when it learns of the editor (`presentation_provider.cpp:800`).
  - After that update every expand, also the first, grows from height 0 to 290, and every collapse shrinks to 0 and then hides the view. Each took 250 to 320 ms.
  - A reversal does not go on from where the panel is. VSTGUI first sets the end position of the cancelled move (`extern/vst3sdk/vstgui4/vstgui/lib/animation/animations.cpp:67-79`), then the new move runs in full.
    So for a moment the view stands at the end position of a move that was cancelled.
  - When Windows asks for reduced motion, each move ends inside the call, and a collapsed panel is hidden at its full height. If animation is switched on after that, the next expand is still
    instant, because the height is 290 already.
- **Disrumpo, knobs that follow the selected node.** A band has four nodes, A to D. The knobs show the node that `Selected Node` names, through `Displayed …`
  parameters that hosts see (`parameter_registration.cpp:829-867`). A `NodeSelectionController` copies in both directions, and changing a `Displayed` parameter makes the plugin
  send host edits of the real one (`visibility_controllers.cpp:360-431`). They are a second way to the same value.
- **Disrumpo, displays.** The spectrum gets its data by data exchange, with an in-process fallback that works in the demo host. `Sweep Mod Freq` comes as an output
  parameter (`parameter_registration.cpp:359`), which P19 FR-033 passes on.

---

## Functional requirements

### A. The project gets an input file

- **FR-001. The command.** `krate-demo import-input <projectDir> <file> --id <input ID> --description <text>` MUST read one sound file, convert it and store it in the project.
  It measures and warns as FR-055 says. [R :1830-1833; DS3]
  - The ID has the form of the other catalog IDs and starts with `input.`, for example `input.drum_loop`. The description has 1 to 200 characters and
    is what the author reads in the catalog.
  - The result is `inputs/<name>.wav` (32-bit float, one or two channels, the run configuration's sample rate, 48 kHz when the project has none) and
    `inputs/<name>.json`, where `<name>` is the ID without `input.`.
  - An existing ID is replaced only with `--replace`. A project holds at most 16 inputs.
- **FR-002. What is refused.** Each refusal has a name, and nothing is written: a file that is missing or cannot be read, a format that FFmpeg
  cannot decode or that is cut off, more than two channels, a length above 120 s, a sample that is not finite, a file with nothing above -60 dBFS, an invalid ID,
  an ID in use, a project with a run in progress. The reading and the checks are those of the voice import (`decodeVoice` and `measureVoice`), used from one shared place and not
  copied. The voice import behaves as before. [R :1833 "rules for the file's existence and format"]
- **FR-003. The record.** `inputs/<name>.json` follows a new schema, version 1: the ID, the description, the source's file name and SHA-256, its container and codec,
  the stored file's SHA-256, sample rate, channels, frames, length in milliseconds, peak and silent stretches (FR-055), and the FFmpeg version. It holds no path of the user's machine.
- **FR-004. The project.** The stored file is an artifact of the project, of the new kind `audio-input`, keyed by the input's name.
  - A recording depends on the inputs that its segment plays, and on no other. A replaced input makes exactly those segments stale, in `status` and in
    `run --resume`.
  - The execution log names each input that was played, with its SHA-256.
  - A project without inputs has the same manifest, status and execution log as today.
- **FR-055. Silent stretches and full scale.** The import MUST measure the stored file (after conversion) and write to the record its peak and its silent stretches, as ranges of frames. A frame is silent when no channel is louder than -60 dBFS
  (the limit of FR-002). A silent stretch is a run of silent frames of at least 50 ms, or a run of any length that ends on the file's last frame. The import warns, and still stores the file, when a sample of the stored file is at or above full
  scale (0 dBFS). No step changes a level: the stored samples are the converted samples, with no normalising, limiting or trimming.

### B. The demo file and the validator

- **FR-005. The action.** The demo-file schema MUST accept this closed object as an action: [R :1831-1833; DS2, DS6]

  | Member | Required | Meaning |
  |---|---|---|
  | `type` | yes | `play_input` |
  | `inputId` | yes | an ID of the catalog's `audioInputs` |
  | `durationMs` | no | how long it plays, 100 to 120000; without it the play runs to the file's last frame, with no fade out |
  | `sourceStartMs` | no, 0 | where in the file it starts |
  | `levelDb` | no, 0 | the level, -60 to 0 dB relative to the file |

  It starts at the segment's cursor and does not move the cursor, like `play_note`. Its timing class is fixed. There is no member that repeats the file: the closed schema refuses one, and a short loop is imported at the needed
  length. A play without `durationMs` ends exactly on the file's last frame, also when the file's length is no whole number of milliseconds; its end, for every rule, is its start plus its frames.
- **FR-006. New rules.** Each is an error with a location, the allowed values and a fix hint, and has an accepting and a refusing fixture under
  `tests/fixtures/demo-files/rules/`: [R :1833; plan §11]

  | Rule | Reported when |
  |---|---|
  | `plugin_has_no_audio_input` | the plugin's kind is `instrument`, or the snapshot does not state a kind; the hint for the second case says to run `krate-demo metadata` again |
  | `unknown_audio_input` | `inputId` names no input of the project; the nearest IDs are listed |
  | `audio_input_unusable` | the stored file is missing, has changed since the import, or has another sample rate than the run configuration; the hint gives the import command |
  | `audio_input_past_end` | `sourceStartMs` plus `durationMs` is longer than the file, counted in frames as the engine counts them; without `durationMs`, `sourceStartMs` is at or after the file's end |
  | `audio_input_silent` | every frame that the play takes from the file lies in one silent stretch of the input's record (FR-055). `levelDb` is not considered. The finding names the stretch |
  | `audio_input_overlap` | two plays overlap in one segment. The plugin has one input, and nothing is mixed |

  A file that passes these rules MUST NOT be refused by the host for its inputs (S4). So the two sides have the same limits: 16 inputs (FR-001, FR-018), the ranges, the levels and
  the conversion from milliseconds to frames.
- **FR-007. Rules that change.**
  - `segment_not_ended`: the end of a play, plus the plugin's tail or `releaseAllowanceMs`, MUST lie before the segment's end, as for a note.
  - `duration_out_of_limits` covers a written `durationMs`; a `levelDb` or `sourceStartMs` out of range is a `schema_violation`.
  - `change_not_heard` and `feature_not_demonstrated` (`src/validator/quality.ts:15-19`): a playing input counts as sound. For a plugin that needs an
    input, notes do not count, so a change with only notes around it gets the warning.
  - Every other rule treats a play as it treats a note, including during a `load_preset`. The one exception is where time may be added while recording (FR-054).
- **FR-008. Without the new action nothing changes.** For every demo file, catalog and snapshot that exists before this phase the report, the compiled plan and the
  deterministic view of the execution log MUST be what they are today, apart from the changed rule texts.
- **FR-056. A panel may have its own settle time.** The sidecar MAY give a panel a settle time of 301 to 5000 ms (member `panelSettleTimes`), and the catalog shows it on the panel's element as `settleMs`. [user ruling of 2026-12-27]
  - It counts for an action that moves the panel: `expand`, `collapse`, `open`, `close` and `reset_presentation_state`, there with the longest time of the panels it moves. The rule `settle_too_short`, the hold points, the
    engine's limit and the timeout given to the plugin use it.
  - Without the member every result is as today (300 ms). Disrumpo's four band panels get 800 ms. No other panel gets one in this phase.
  - `FORMAT.md` and `AUTHORING.md` explain it.
- **FR-009. The documents move with the schema,** in the same step: [cross-cutting "the format specification and the schema move together"]
  - `FORMAT.md`: a section "play_input" with a complete example, the field reference (`durationMs` optional, no repeat), the timeline chapter (a play is non-blocking and fixed; where time may be added during it, FR-054), the rule table, the limits table, and
    "sound" instead of "note" where FR-007 changes a rule. The section "presentation" explains, with the invented plugin of that text, the selector form of `shownWhile` (set the selector, then
    the parameter that it chooses) and the resize mark (the same entry state in every segment, no action that moves the panel, and a `videoSize` of the project that fits the larger window);
  - `AUTHORING.md`: how to plan a demonstration of an effect. Let the input play before the change, long enough to hear the
    difference; leave time for the tail; take input IDs from the catalog only; do not place a play inside a listed silent stretch; leave audio in the file after a play when its narration may be longer than planned. The examples of an effect use an invented input ID, and the text says so. "Reading catalog.json" explains `kind`,
    `needsAudioInput` and `audioInputs`, what it means when one is missing (FR-014) and what to do when the list is empty; "Reading the elements" explains the selector and the resize mark;
  - `GUIDE.md`: the step for `import-input`, before the pack is exported, and what a good input is (a loop is imported at the length it is needed, since nothing is repeated).
  - Every example in them and every committed example still validates.

- **FR-054. Time added during a play.** A wait or a marker inside a running play MUST be a hold point when the other conditions of a hold point are met (no note sounding, no transition running, no must-complete action settling) and the
  file has audio left for the added time. The play then gets longer by exactly the added time, taking the next frames of the file, and everything after the point moves by the same time.
  - "Audio left" is the frames of the file after the play's end. The times added at all points inside one play together never exceed it. A point whose added time does not fit is not offered: it gets no time, neither live nor as a frozen
    picture, and the time is planned on the other points. A play is never shortened, repeated or filled with silence.
  - A play without `durationMs` ends on the file's last frame, so no point inside it is offered.
  - The tail after a play is treated as the release of a note: no point in it is offered.
  - The extended play keeps the fade rules of DS8, judged on its new end. The narration plan, `voice validate`, `compile` and `run` use the same rule, and `validate`'s marker list says `holdable` by it. [DS2]

### C. Metadata and the catalog

- **FR-010. The host says what each bus is.** Each entry of `audioInputs` and `audioOutputs` in the reply of `plugin.load` gains the optional member `type`, `main` or `aux`, read from
  `BusInfo::busType`. Today the reply has a name and a channel count only (`host/src/plugin_session.cpp:444-455`).
- **FR-011. The kind.** Every snapshot and authoring view generated from this phase on MUST state `kind`, `instrument` or `effect`, by the rule of DS5. The generator reads it from the host's reply, and refuses to write
  a snapshot when the reply has no bus type. The member is optional in the schema, so older snapshots stay valid. A snapshot without it says nothing about the kind (FR-006, FR-014). [R :1834]
- **FR-012. The need.** The sidecar gains the optional member `needsAudioInput`. `true` means: without an audio input the plugin makes no sound, and
  notes alone make none. The generator refuses it on a plugin of kind `instrument`. It MUST be `true` in the sidecars of both effects. [R :1833; DS5]
- **FR-013. Parameters that are not offered.** The sidecar gains the optional member `notOffered`: a list of parameters, each with its VST ID, a reason and, for a view switch, the
  elements that serve it. This changes P6 FR-025, which asks that every visible parameter is mapped. [DS11]
  - The reasons are `view_switch` (served by a tab or a panel), `mirror` (shows the value of another parameter that is mapped) and `needs_device` (works only with a
    real device, such as MIDI Learn).
  - The generator refuses an entry that is automatable, read-only, hidden, also mapped, or missing in the plugin, and a view switch whose
    element does not exist. The report of `metadata` lists the entries. They are in no catalog, so a demo file that names one gets `unknown_parameter`.
- **FR-014. The catalog.** It states `kind` and `needsAudioInput` as the snapshot has them. For an effect it lists `audioInputs`: the ID, description, length, channel count, peak in dBFS and silent stretches of each input of the
  project. The stretches are in milliseconds, rounded inward (start up, end down), so that a play inside a listed stretch is refused. The completeness check compares them with the project's records. No path is in the catalog. [R :1833]
  - The schema's descriptions and `AUTHORING.md` say what a missing member means. No `kind`: the snapshot is older than this phase, and `play_input` is refused until it is made again. No
    `needsAudioInput`: the plugin sounds from notes.
  - When the plugin needs an input and the project has none, `export-pack` writes the pack with an empty `audioInputs` list and prints a warning that names the import command. The author can still
    write a demonstration that shows pages.
- **FR-015. Conditions that follow a selected node.** An entry of `shownWhile` (P19 FR-026) names one parameter. Disrumpo's type panels follow the type of the
  *selected* node: they depend on `Selected Node` and on one of four type parameters. So an entry may, instead of `parameterId`, name a **selector**: one parameter, and for each of its value names the parameter that
  counts then. The condition is known when the selector's value and the value of the parameter it chooses are known. All rules of P19 FR-026 to
  FR-029 and FR-058 hold for both. The validator's finding names the parameter that has to be set. Without a selector every result is as before.
- **FR-016. Older snapshots.** The committed snapshots of the seven instruments and of the fixture do not have to be made again. Where a lane or CI makes one again, the only new member is `kind`. The tests that compare
  a new snapshot with the committed one do so by strict equality today (`tests/host-real/metadata-seraphis.test.ts:106-112`, :157), so they would go red.
  - One shared comparison function MUST replace the copies in all `metadata-*.test.ts` files. It ignores `kind` only when the committed snapshot has none. A different `kind`, or any second difference, is still refused.
- **FR-017. Panels that resize the editor.** The sidecar gains the optional member `resizesEditor`, a list of panel elements. The catalog marks them. The validator MUST report the
  new error `panel_resizes_editor` in two cases:
  - an action inside a segment would change the expanded state of such a panel. This is judged on the state that the presentation walk follows (`src/validator/presentation-walk.ts`) and not on the action's name. So it covers `expand`,
    `collapse`, their synonyms `open` and `close`, `reset_presentation_state`, and any later action that moves a panel. An action that leaves the panel as it is, is accepted;
  - the panel is expanded in the entry state of some segments and not of all.

  A project has one `videoSize` and every segment the same entry state for such a panel. Capture's handling of the window size does not change. Sizes per segment are a possible later addition, not part of this phase.

  The hint says to give every segment the same entry state, and that the project's `videoSize` has to fit the larger window. The plugin side is not limited: the API can
  move the panel at any time. [DS13]

### D. The demo host and the engine

- **FR-018. Loading.** `process.configure` gains the optional parameter `audioInputs`: at most 16 entries, the limit of a project (FR-001), each with a name and the absolute path of a WAV. The host MUST read each one completely into memory
  outside the audio thread and refuse, by name and before any processing: a missing file, another format than 32-bit float, another sample rate than
  the one configured, more than two channels, more than 120 s, a sample that is not finite. The reply lists the names with their frame counts. Without the
  parameter request and reply are as today. The largest case, 16 files of 120 s with two channels at 48 kHz, needs about 740 MB. [R :1830; DS7]
- **FR-019. Playing.** `schedule.upload` gains the entry kind `audioInput`: the sample at which it starts, the name of the input, the first frame, the
  number of frames and the gain. The sample `n` of the play MUST reach the plugin at exactly the scheduled sample plus `n`, whatever the block size, also
  when the start or the end lies inside a block. [R :1830-1831 "on the sample clock"]
  - The host refuses an entry with an unknown name, a range outside the file, a gain above 1, an overlap with another play, and any play for a plugin
    without a main input bus.
  - A file with one channel goes to all channels of the bus. A file with two channels goes to a one-channel bus as the mean of both. The fades are those of DS8.
- **FR-020. The bus.** The host MUST activate audio input 0 when it is a main bus, as it does for the main output today (`plugin_session.cpp:321-339`). A sidechain stays inactive. Every
  auxiliary input, and the main input while nothing plays, gets zeros with the silence flags set, as today. In a block with input samples the flags are cleared.
- **FR-021. The audio thread** allocates nothing, locks nothing and opens no file for the input.
- **FR-022. Stopping.** `transport.panic` and `process.stop` end a running play with the 5 ms fade. `schedule.clear` drops plays that have not
  started. After that the input is silent. No play goes on into the next segment.
  - After a stop the host processes only the tail blocks (`process_loop.cpp:80-89`), and that is none for a plugin without a tail. When a play is running at the stop, the host MUST process at least as many
    blocks as the fade needs. Without a running play a stop is as today.
  - The host has no abort method. The engine aborts with `schedule.clear` and then `transport.panic` (`src/engine/cleanup.ts:76-84`), and this order MUST stay.
- **FR-023. The engine** compiles `play_input` into such an entry, in the same pieces, with the same holds and the same clock as notes. It passes the host only the inputs that the
  segment uses. A play without `durationMs` gets the frames to the file's end, and a play with added time (FR-054) gets the longer range. The execution log records for each action the start sample, the range as played, the level and the input's hash. [plan §10]
- **FR-024. The sound check of a take.** For each play, the part of the take from the start of the play to the end of its tail (the plugin's tail, or `releaseAllowanceMs` as for a note), cut at the next play's start or the segment's end,
  MUST hold at least one 50 ms window above the audio floor, else the take is `audio_invalid`, which names that span. So a late echo counts, and a play that the plugin does not receive or pass on is still found. Only one window is asked for, not every window of the span. For a
  plugin that needs an input, notes ask for no sound (today every note does: `src/engine/pieces.ts`, `audibleIntervals`). For other plugins the check of the notes stays as it is.
- **FR-025. Before it runs.** `run` MUST check the hash of each input that it will use and refuse with `input_not_current` before a host is started.

### E. The helper and the probe

- **FR-026. Timed panels.** The helper MUST serve a panel that moves over time. The adapter says that a move has started, and the live view says when it has ended.
  [R :1836-1838; addendum §5.2; guide §9]
  - `expand` and `collapse` answer `pending`, and the operation becomes `completed` only when the live view has the final rectangle: for `expand` the size that the
    adapter names, for `collapse` a hidden view. This is also true when the plugin's own flag changes earlier.
  - Before the move starts, highlights, tooltip and menu on elements that the move hides or covers go, as today. While the panel moves, no element inside it or under it can be
    highlighted. A request for one waits for the end of the move, within its own `timeoutMs`, as in P19 FR-018.
  - A move that is already done gives `completed` at once. So does a plugin that does not animate, for example because Windows asks for reduced motion
    (`plugins/disrumpo/src/controller/controller.cpp:1222-1228`).
  - The opposite request during a move ends the first operation as `cancelled` with the reason `superseded`, and the second one completes at its own end position. The first is never reported as `completed`, although the live
    view can stand at its end position for a moment (measured above).
  - A person's click on the panel's button during a move has the same effect on the operation. The state events report the panel's new position once, at the end of the move.
  - The operation fails with `operation_timeout` after its `timeoutMs`; the panel is left where the plugin moves it. Closing the editor ends it with `editor_closed`.
  - A move that cannot be shown, as on a band of Disrumpo that is not shown, gives `action_execution_failed` with the reason `element_not_shown`. A refused move changes nothing: the adapter is asked first, before it sets anything. Otherwise
    the parameter would stay on, and the panel would open by itself when the band shows later.
- **FR-027. Partly covered elements.** An element of which an open panel covers a part, so that no single rectangle is left, counts as covered: it is not shown, and `highlight`, `show_tooltip` and `open` answer
  `element_not_shown`. A highlight that is on it when the panel opens stays set and is not drawn; it is drawn again when the panel has closed, as for a wholly covered element today. A tooltip on it goes, and a menu closes.
  `FORMAT.md` tells the author to clear a highlight before a panel covers its element. The panel's move is not refused for it. The reason `panel_shape_not_served` is no longer given. The cases of P17 that
  expect it are changed to the new answer; this is the one place where existing assertions change. [DS10]
- **FR-028. Resizing.** A panel may change the size of the editor. After the move the helper's overlays and the rectangles of all elements MUST fit the new size, at every editor zoom.
- **FR-029. The probe.** `checkPresentationConformance` MUST check a timed panel: `pending` while the live view is not at its end position, `completed` only after it, and a cancel, a timeout, a reversal and a closed editor during a
  move. The list of declared page switches (P19 FR-024) MUST accept a visible parameter when it is not automatable and the state bytes do not change with it, and refuse it otherwise. A hook lets the plugin's test switch the
  animation on, so that the result does not depend on a Windows setting (FR-035). A timed panel of which the probe never sees a position between the two ends is a finding.
- **FR-030. The others keep their results.** All of this is tested first with made-up tables in `shared_tests`. Profundum, Seraphis, the five instruments of P19 and the fixture link the same helper and probe, and
  MUST keep their results: their presentation cases pass with no changed assertion, and their schema listings stay byte-equal.

### F. Both effects implement the contract

- **FR-031.** Iterum and Disrumpo MUST implement contract v1.0 through the helper: an element table, the element texts and an editor adapter, inside `#if KRATE_PRESENTATION_API`, under
  `src/controller/` or `src/ui/`, in a namespace of their own. The processor, the parameters, the state and the presets have no presentation code. With the option OFF nothing new
  is compiled or linked. P19 FR-003 to FR-007 (every operable view is an element or has a reason, identifiers, the committed listing `presentation-schema.r1.txt`, `relatedParameters`, no
  host edit) hold for both. [R :1836; R-OPT]
- **FR-032.** Both call `Krate::TestSupport::checkPresentationConformance` in the registered tests `Iterum_PresentationConformance` (`plugin_tests`) and `Disrumpo_PresentationConformance`
  (`disrumpo_tests`), and leave `tools/lint-plugin-presentation-baseline.json` in the same step. They use the shared test session of P19 FR-009 with temporary preset folders; both have the seam
  `presetManagerForTest` (`plugins/iterum/src/controller/controller.h:139`, `plugins/disrumpo/src/controller/controller.h:184`). No test, script or source of this phase depends on the code of Vorago. [R :1842]
- **FR-033. Iterum.** Mode is one `control`. The elements of each of the ten mode panels are conditional on Mode, and the hidden groups inside a panel on their own parameter as well. The preset browser is a popup. There is no
  tab, panel or scroll container. [DS12]
- **FR-034. Disrumpo, tabs.** `Main` and `Shape` of each band are tabs of a group per band. The elements of a band show only while Band Count reaches that band.
- **FR-035. Disrumpo, panels.** The four band detail panels are `panel` elements with `expand` and `collapse`, moved by the plugin's own `AnimatedExpandController`, which is not changed. The modulation panel is a
  `panel` too, with `resizesEditor` in the sidecar. The API moves them by setting the parameter on the controller, without an edit message to the host. [R :1836-1838; DS11, DS13]
  - The controller reads the Windows setting for reduced motion when the editor opens (`controller.cpp:1222-1229`) and has no way for a test to choose. It MUST get a test seam inside `#if KRATE_PRESENTATION_API` that calls the existing
    `setAnimationsEnabled` on the four controllers of the open editor. Only tests call it. No test reads or changes the Windows setting.
- **FR-036. Disrumpo, scrolling.** The route matrix is a `scroll_container` inside the modulation panel. Its 32 routes can be reached with `scroll_to`. [R :513]
- **FR-037. Disrumpo, controls of the selected node.** A knob that shows the selected node's value names the parameters of all four nodes in `relatedParameters`, and its description says that it shows the
  selected one. The type controls in a band's detail panel are elements, inside one region per type that carries the condition of FR-015. The `Shape` tab holds the same controls
  again: its type area is one region element, and its single controls are in the short list with that reason. Otherwise the schema would hold about a thousand elements that say the same twice.
- **FR-038. Disrumpo, parameters.** The sidecar lists under `notOffered`: `Band N Expanded`, `Band N Tab View` and `Mod Panel Visible` as view switches, all `Displayed …` parameters as mirrors, and the two
  MIDI Learn parameters as `needs_device`. A demonstration sets the real node parameters. `Selected Node` can be automated and stays a normal parameter. `Spectrum Mode` stays one too: it chooses the curve, not a page.

### G. Sidecars, packs and smoke demo files

- **FR-039.** Each `plugins/<p>/demo/metadata.json` MUST cover every parameter that is not hidden and not in `notOffered`, every factory preset with a description and at least one use case, every page (Disrumpo's tabs), and at least one feature per
  section of `MANUAL.md` that describes controls. Disrumpo's node parameters and per-band parameters are families (P19 FR-054), with nodes and bands as instances. Every condition, every covered element and every
  source follow P19 FR-038 and FR-039, with `evidence/records/sidecar-review-<p>.md`. [R :1839]
- **FR-040. Covered elements.** For each of Disrumpo's four detail panels `coveredElements` MUST name every element that the open panel touches: in the band strips and in the detail panels below it. A panel of a lower band covers nothing of a higher one.
  Left out are exactly **twelve** elements, by name: the four detail panels themselves, which P18 FR-010 refuses in this list, and the four strip regions and four header regions, which offer none of
  `highlight`, `show_tooltip` and `open`, so that no file can point at them. A listed region would wrongly cover controls inside it that stay free. [user ruling of 2026-12-27]
- **FR-041. The scenario hints** state what an author cannot see in the lists. At least:
  - both: the plugin is silent without an input; let the input play before and during a change; how long the tail needs;
  - Iterum: set Mode first; the ten modes show different controls; high feedback rings long after the input has ended;
  - Disrumpo: which bands show at which Band Count; set `Selected Node` and the node's type before pointing at a type's controls; one detail panel at a time is best, because they
    cover each other; how the modulation panel is shown (the entry state of every segment, and a project with a larger `videoSize`); setting
    `Spectrum Mode`, which cannot be automated, makes all known values unknown (P19 FR-029).
- **FR-042. Snapshots.** Both are committed unedited under `tests/fixtures/demo-files/<p>/` with a `README.md` as in P19 FR-042, and `tests/host-real/metadata-<p>.test.ts` makes them again through the real host.
- **FR-043. Packs.** `authoring/examples/<p>/` has one example for each action kind that the plugin's catalog supports, `play_input` included, and one `walkthrough.json`. Each validates with 0 errors, 0 warnings and 0 review items. `export-pack` checks them
  against a committed facts file for the invented input `input.example_loop` (ID, length, channels, rate), which is not part of the pack. The plan measures the size of both packs. When
  Disrumpo's is too large for a chat, texts become shorter, and nothing is left out. [R :1839]
- **FR-044. The smoke demo files.** Each `walkthrough.json` has one or two segments, 15 to 45 s in total, narration texts and no voice files. The input plays in every segment, one visible control
  changes while it plays, one preset is loaded and one element is highlighted. In addition:
  - Iterum: Mode is changed with `set_parameter`, and a control of the new mode is highlighted;
  - Disrumpo: a band detail panel is expanded, a control inside it is highlighted and changed, and the panel is collapsed again;
  - Disrumpo has a second, short file for lane R20 only, `evidence/mod-panel-take.json`: one segment with the modulation panel in the entry state, a route highlighted and an input playing, in a project with
    `videoSize` 1000 x 830. It proves the recipe that FR-017 and FR-041 give to authors.

### H. Rules, documents and CI

- **FR-045. Documents.** In the step that changes the behaviour:
  - `presentation-api.md`, PD20 (changed, Clarifications, second question): a switch that a host can see may back a tab or a panel when it is not automatable, not saved and not used by the processor. It is set on the controller without a host edit, and is then not offered as a parameter. A parameter that changes sound, such as
    Iterum's Mode, never may. The rows of the checklist that Disrumpo proves name its tests;
  - the guide: the rows "Timed panels" and "A panel that leaves no single rectangle" of §9 go; a section on timed panels, on panels that resize the editor and on partly covered elements comes;
  - the leaf `CLAUDE.md` of both plugins: a short presentation section, as in `plugins/seraphis/CLAUDE.md`;
  - the roadmap, a dated line that keeps the sidechain inputs of Innexus and Ruinae (P19 exception E14) as a named later item, and says that the user picks its phase;
  - the roadmap, in both places and with the date: the row of the edge table becomes `| 20 | 5, 17, 18, 19 |` (:2044), and in the layer diagram Phase 20 moves from layer 9 to a new layer 10 with `[5, 17, 18, 19]` (:2020), because phases
    of one layer do not depend on each other.
- **FR-046. Nothing else moved.** For both plugins: no parameter, no state byte and no preset changes; `process()` is untouched; the editor looks the same with no highlight active; the OFF
  build is what it was. Iterum's `approval_tests` MUST pass with unchanged reference files. [R :1846; P11's set]
  - For each plugin the three proofs of R-OPT (R :2203-2209) MUST be given: it builds and passes its whole test suite with the option OFF; its OFF bundle has no presentation code (FR-047); its ON and OFF builds render the same audio.
- **FR-047.** `tools/check-presentation-absent.js` finds nothing in the OFF bundle of each plugin and finds the interface in its ON bundle.
- **FR-048. No plugin is named** in the host, the engine, the validator or the helper: `tools/lint-demo-plugin-names.js` stays green.
- **FR-049. Exceptions.** `evidence/exceptions.md` lists every need of the two plugins that the shared parts did not serve, in the form of P19 FR-046, written before the change it names. The rows known today are below.
- **FR-050. CI.** The job `native-plugins-windows` of `demo-ci.yml` (P19 FR-050) gains a leg for each effect, built like the others; Iterum's leg also runs `approval_tests`. The snapshots, examples and the new contract tests run in
  `orchestrator-windows`. The profile wrapper seeds nine plugins.
- **FR-051. Phase E.** `compliance.md` MUST state, with one line of evidence per plugin, that the Presentation API is consistent across the Krate Audio plugins (addendum §15 Phase E): one contract version, one helper, one probe, one lint with the final
  baseline. It also states that `expand` and `collapse` (§14.2) are proved on a panel that animates in a product plugin, and what E14 leaves open. While Vorago is on the lint baseline the statement MUST say that Phase E stays open, that the
  deliverable is NOT MET, and that it waits for the user's ruling on Vorago. It may say "delivered" for eight of nine only when the user has ruled so, with the date of the ruling. [R :1843-1844]
- **FR-052.** The plan states the order of the shared work and the two plugin slices. Each plugin slice can be closed alone, and neither depends on the other. Everything shared comes first. Nothing in the plan depends on the code of Vorago, so that a "no" on Vorago changes only what FR-051 and SC-016 record.
- **FR-053. First task.** `evidence/base-check.md` records what Phases 25, 22, 23 and 19 changed in the files and contracts that this spec names, and which Iterum version is the base. Code is found by name and not by the line numbers here. A finding that contradicts an
  FR goes to the user before code is written.

---

## Exceptions known now

| ID | Plugin | What differs | Resolution |
|---|---|---|---|
| X1 | both | Silent without an audio input | contract: input source (sections A, B, D) |
| X2 | Disrumpo | Panels that move over time | contract: helper (FR-026) |
| X3 | Disrumpo | Panels cover parts of elements and each other | contract: helper (FR-027); data: `coveredElements` (FR-040) |
| X4 | Disrumpo | View switches and mirrors are visible parameters | contract rule PD20 (FR-045); data: `notOffered` (FR-013) |
| X5 | Disrumpo | Type controls follow the type of the selected node | contract: selector in `shownWhile` (FR-015) |
| X6 | Disrumpo | A panel resizes the editor | data: `resizesEditor`, and a rule (FR-017) |
| X7 | Iterum, Disrumpo | A view edits more than 16 parameters | accepted, as P19 E11 |
| X8 | Disrumpo | MIDI Learn needs a device | accepted: `notOffered` |
| X9 | Innexus, Ruinae | The sidechain is not fed (P19 E14) | deferred: no demonstration asks for it (DS4); a named later item on the roadmap, phase picked by the user (FR-045) |

---

## Success criteria

Test names are proposals. Catch2 cases run in the ON tree through `node tools/run-gate.js` in the seeded profile. Everything is measured on Windows.

- **SC-001 Two runs null.** The renders of two runs with the same input file and schedule null to at most **-80 dB** on every channel: [R :1841; FR-019, FR-023]
  - (a) `krate_demo_host_tests`, with the test double, at block sizes 32, 256 and 4096 (all pairs, so the block size does not matter either), measured with `host/tests/null_depth.h`;
  - (b) lane M20, for Iterum and for Disrumpo, with the schedule of the smoke demo file, twice, each in a host process of its own;
  - (c) the control in both: the second run with the input one sample later, and one without the input, MUST NOT reach -80 dB.
- **SC-002 Sample accuracy.** `krate_demo_host_tests`: a double that copies its input to its output. The output nulls to at most -120 dB with the file's samples placed at the scheduled sample, times the gain, for starts and ends at the first, a middle and the last sample of a block; one-channel files; a two-channel file
  into a one-channel bus; the fades of DS8 and their absence for a whole file, also a play without `durationMs` of a file whose length is no whole number of milliseconds, whose last frame arrives unfaded. [FR-005, FR-019, FR-020]
- **SC-003 Audio thread.** The allocation detector counts 0 on the audio thread over at least 1000 blocks with an input playing. `host-source-rules.test.mjs` passes, with every new file of this path in its list and a planted lock found. [FR-021]
- **SC-004 Host refusals and stopping.** One case for each refusal of FR-018 and FR-019, with no processing started; 16 inputs are accepted and 17 refused. During a play, a panic, a stop, and `schedule.clear` followed by `transport.panic`: the plugin gets the fade, and
  after 5 ms the input is exactly zero and stays so. The stop is tested at block sizes 32 and 4096 with a tail of 0. A plugin with only a sidechain has no input bus activated, and the setup calls of an instrument are those of the
  phase base. [FR-018, FR-019, FR-020, FR-022]
- **SC-005 Contracts.** `npm run test:contracts`, whose list of folders gains `contracts/audio-input/`; the output shows the cases of that folder. The input record, the action, the sidecar, authoring view, snapshot, catalog, `plugin.load`, `process.configure` and `schedule.upload` accept the new members and refuse each malformed form. Every file committed before this phase still
  validates. `host-protocol.lock.json` and the presentation lock file are unchanged. `panelSettleTimes` of 300 and 5001 is refused, of 301 and 5000 accepted. [FR-003, FR-005, FR-010 to FR-019, FR-056]
- **SC-006 Import.** [FR-001, FR-002, FR-003]
  - (a) vitest in `npm test`, in the gate and in CI, with a replaced process function and recorded FFmpeg results: one case for each refusal of FR-002, with the project folder byte-identical before and after; `--replace`; the 17th input refused;
    a record without a path; the arguments given to FFmpeg, with the target rate and the protocol list; the peak and the silent stretches of made-up samples (runs of 49 and 50 ms, a short run at the file's end, one channel loud);
    the full-scale warning at 0 dBFS and none just below, with the file stored in both; the stored samples equal the decoded samples, also for a file at -40 dBFS peak and one at full scale. The voice import's own tests pass unchanged. [FR-055]
  - (b) `npm run test:narration`, opt-in, run by an agent, not in the gate or in CI, as P14 SC-006: with real FFmpeg on generated files, a 44.1 kHz one-channel WAV, a 48 kHz two-channel WAV and a FLAC file are stored at the configured rate with the
    right length (within 1 ms), and a cut-off file is refused. Without FFmpeg the cases fail; they do not skip.
- **SC-007 Staleness.** vitest: with two inputs and two segments, a replaced input makes exactly the segment that plays it stale, in `status` and `run --resume`; an input that no segment plays makes none stale; a file changed by hand is refused before a host starts. [FR-004, FR-025]
- **SC-008 Rules.** Each new rule has an accepting and a refusing fixture, and the refusing one yields exactly that finding. A table of cases for FR-007: a change with an input, with a note, with neither, for a plugin that needs an input and for one that does not.
  - `audio_input_silent`: a play inside a stretch is refused, a play that reaches one frame beyond it is accepted, and `levelDb` changes neither. A play without `durationMs` is accepted and ends on the last frame; with `sourceStartMs` at the
    file's end it is `audio_input_past_end`; an action with a repeat member is a `schema_violation`. [FR-005, FR-006, FR-055]
  - A segment that plays 16 different inputs is valid, and the plan compiled from it is accepted by the host schema of `process.configure`. A play that ends on the last frame of its file is valid, one frame more is refused.
  - `panel_resizes_editor`: refused for `expand`, `collapse`, `open`, `close` and `reset_presentation_state` when each would move the panel; accepted for a reset while the panel is collapsed, and for the same entry state in all segments. [FR-006, FR-007, FR-017, FR-018]
  - `settle_too_short`: with a panel of 800 ms, a wait of 799 ms after `expand` is refused and one of 800 ms accepted. [FR-056]
- **SC-009 Unchanged outputs.** A script on the model of P19's `unchanged-outputs.mjs` runs the phase base and the working tree on the reference files of the seven instruments and the fixture: report, catalog, compiled plan and deterministic view are byte-identical after the listed rule texts are replaced. [FR-008, FR-015]
- **SC-010 Documents.** vitest: every example in `FORMAT.md` validates, one of them has `play_input`, the field and rule tables equal schema and registry, and `GUIDE.md` names the command. `AUTHORING.md` names each new catalog member (`kind`, `needsAudioInput`, `audioInputs`, `settleMs`, the selector and the resize mark), and the "presentation" section of
  `FORMAT.md` names the last three; the test takes the names from the catalog schema. A pack is exported for each of the nine plugins (fixture snapshots, no host). [FR-009, FR-043, FR-056]
- **SC-011 Metadata.** vitest: the kind for a main bus, a sidechain only and no input; a reply without a type is refused; each refusal of FR-012, FR-013 and FR-015; the catalog's inputs equal the project's records; `export-pack` without an input, for a plugin that needs one, writes an empty list and warns with the command; the catalog's inputs carry the peak and the silent stretches of the records, rounded inward; the catalog of a snapshot without `kind` has no `kind`. A table of cases for the selector: selector unknown,
  chosen parameter unknown, both known and true, both known and false, after a preset with recorded values. A settle time on an element that is no panel is refused, and the catalog carries `settleMs` for a panel that has one. [FR-010 to FR-015, FR-056]
- **SC-012 Engine.** vitest, scripted host and fake clock: the upload for a play in the first piece, after a must-complete action and after a hold; only the used inputs are configured; the log entry; the sound check with an audible, a silent and a notes-only take, with sound only in the tail after a short play (accepted), with sound only after the next play has started or only outside every span (refused), and with two plays of which
  the second is silent (refused). An abort during a play sends `schedule.clear` and then `transport.panic`, and nothing of that play is in the next segment's upload. With a panel of 800 ms, completion at 600 ms is accepted and at 801 ms is `completed_late`. [FR-022, FR-023, FR-024, FR-056]
- **SC-013 Timed panels, shared.** `shared_tests`, tag `[presentation][helper]`, made-up panel that takes 250 ms: each bullet of FR-026 has a case. The status is `pending` on every poll before the live rectangle equals the target, and `completed` on the first drain after it. FR-027 and FR-028 have cases, the second at 100 and 200 % zoom.
  - The probe finds planted defects. Each of these gives the finding that belongs to it, and no other: a panel that reports `completed` while its live view is between the ends; one that never reports `completed`; one that never shows a position between the
    ends; one whose reversed operation is not `cancelled` with `superseded`; a declared page switch that can be automated; one whose value changes the state bytes. [FR-026 to FR-029]
- **SC-014 Disrumpo's panels.** `Disrumpo_PresentationBandPanels` in `disrumpo_tests`, for each of the four panels, with the message loop running. The host receives 0 edits and the state bytes are equal before and after. [R :1845; FR-026, FR-035]
  - **Start.** After opening, the API reports all four panels as collapsed. The test switches the animation on with the seam of FR-035 and makes one expand and one collapse that it does not judge, so that the panel starts at height 0 also on a machine
    that asks for reduced motion.
  - **Moves.** `expand` reports `completed` only when the live view is 690 x 290 at its place, read from the view in the same call; `collapse` only when the view is hidden. In each direction at least one poll finds the status `pending` while the live height is
    strictly between 0 and 290. The case fails when no such height was seen, so an adapter that does not wait cannot pass.
  - **Reversal,** in both directions, started by a height that was seen between the ends and not by a time: the first operation is `cancelled` with `superseded`, the second is `completed` at its own end. A click on the panel's button at such a height does the same.
  - **Hidden band.** The answer is `element_not_shown` and `Band N Expanded` is unchanged. After Band Count is raised to show the band, its panel is still hidden and is reported as collapsed.
  - **Reduced motion.** With the animation switched off by the seam, each move is `completed` at once with its final rectangle.
- **SC-015 Conformance.** `Iterum_PresentationConformance` and `Disrumpo_PresentationConformance`: 0 findings. The second lists the timed-panel and `scroll.in_view` checks as run, with the animation switched on by its hook. [R :1842; FR-029, FR-031, FR-032]
- **SC-016 Baseline.** `node tools/lint-plugin-presentation.js` and its `--self-test` exit 0 with the baseline `[]`. With `["vorago"]` this criterion is NOT MET and is recorded so in `compliance.md`, until the user rules on the roadmap's outcome. [R :1842; FR-032, FR-051]
- **SC-017 Schema and editor.** `<P>_PresentationSchemaMatchesEditor` and `<P>_PresentationTexts`, as P19 SC-003 and SC-010: the schema equals the listing, and every row is bound in at least one state of tabs, conditions and panels. [FR-031, FR-033 to FR-037]
- **SC-018 Conditions and covers are true and complete.** `<P>_PresentationConditions`, as P19 SC-007, over all ten modes of Iterum and over band count, selected node and all 26 types of Disrumpo: 0 differences.
  - Covers, for each of Disrumpo's four panels N, with Band Count 4. An element counts as touched when its rectangle in the live editor, not cut by any cover, meets the rectangle of panel N. The set is the union over these states: panel N open alone; panel N
    open together with each panel of a lower band M, with each of the 26 types on M's selected node; each of them with both tabs of the band strips. The union equals the list of `coveredElements`, in both directions, without the twelve elements of FR-040. The test derives the set it leaves out, prints it,
    and requires exactly these twelve names; a thirteenth is a failure.
  - For M higher than N the test finds no element of panel M that panel N covers. [FR-015, FR-037 to FR-040]
- **SC-019 Scrolling.** `Disrumpo_PresentationScrollTo`: with the modulation panel open, each of the first, a middle and the last route is in view after `completed`. [FR-036]
- **SC-020 Sidecars.** vitest, no host: the numbers of parameters, families, pages, presets and `notOffered` entries that the plan states; no preset without a description or use case; the example set equals the supported action kinds plus the walkthrough; every item of FR-044 is in the compiled walkthrough. [FR-038, FR-039, FR-042, FR-043, FR-044]
- **SC-021 Nothing else moved.** In both trees: `<P>_PresetStatePaths`, `<P>_ProcessAllocatesNothing` and the lifecycle, roster and zoom cases are green; `approval_tests` is green and `git diff` of its reference files is empty.
  - In the OFF tree the whole of `plugin_tests`, `approval_tests` and `disrumpo_tests` passes with the per-push filter.
  - The same audio ON and OFF: `Iterum_BlockRate_ReferenceFingerprint` and `Disrumpo_BlockRate_ReferenceFingerprint` are run by name in each tree, and `node tools/compare-block-rate-fingerprints.js <OFF file> <ON file>` exits 0 for each plugin.

  The diff from the phase base is empty for each plugin's `resources/`, `src/processor/`, parameter registration, `src/plugin_ids.h`, `version.json` and `CHANGELOG.md`, and for `dsp/`; the OFF sources of both plugins and `plugins/shared` equal the phase base. [R :1846; FR-046]
- **SC-022 Metadata lane.** Lane M20, for each plugin: `metadata-<p>.test.ts` passes against the committed snapshot; each factory preset, with the lane's input playing for 2 s, gives at least one 50 ms window above the audio floor within the input's span; a preset that does not is named in the exceptions list and in its description; SC-001 (b) and (c) pass. If a preset or the null
  test misses, the lane exits 1 and the main loop asks the user. No bar is lowered. [FR-024, FR-042]
- **SC-023 Smoke recordings.** Lane R20, for each plugin: `validate` reports 0 errors, 0 warnings and 0 review items, `run` exits 0, and every segment has a recording that the capture checks accept, with sound. Every line of `judgement.md` says yes: each highlight is on the right control, no old highlight is left, the editor is whole. For Disrumpo one frame shows the
  panel while it moves (from the expand or the collapse), one shows it open with the highlight inside, and two frames show different spectrum curves. The second Disrumpo file is recorded in a project of its own at 1000 x 830: `run` exits 0, the capture
  checks accept it, and a frame shows the modulation panel with the highlighted route. [R :1839; FR-017, FR-044]
- **SC-024 Bundles.** Lane B20: `check-presentation-absent.js` exits 1 on each ON bundle and 0 on each OFF bundle; `tools/pluginval.exe --strictness-level 5` exits 0 on all four; the listings of the system VST3 folders and of `ProgramData\Krate Audio` are the same before and after. [FR-046, FR-047]
- **SC-025 Pictures.** Lane S20: `tools/gen-screenshots.js` OFF, ON, OFF as in P19 SC-021. ON equals OFF in every image, tolerance 0; `plugins/<p>/images/` is untouched. [FR-046]
- **SC-026 Memory safety.** Lane A20: the presentation and lifecycle cases of both plugins, of `shared_tests` and the input cases of `krate_demo_host_tests` under AddressSanitizer: 0 reports. They include closing the editor in the middle of a panel's move, 200 times. [FR-018, FR-022, FR-026]
- **SC-027 Warnings and lints.** Zero compiler warnings (`tools/check-build-warnings.js`) for the host, its tests, the shared tests and both plugins' tests in both trees, and for the test programs of SC-031 in the ON tree; clang-tidy clean on the changed files; `tsc` and ESLint clean. These exit 0 and no baseline grows: `lint-presentation-api-guard.js`, `lint-plugin-editor-baseline.js`,
  `lint-plugin-state-paths.js`, `lint-audio-thread-allocations.js`, `lint-process-allocation-probe.js`, `lint-block-rate-probe.js`, `lint-option-menu-popup.js`, `lint-odr.js`, `lint-demo-no-ai.js`, `lint-demo-plugin-names.js`, `lint-serial-test-runs.js`. [FR-046, FR-048]
- **SC-028 No coordinates.** `tests/unit/no-coordinates.test.ts` passes with no new exception. [plan §7.4]
- **SC-029 Evidence.** `check-phase20.mjs` (`node --test` for its own rules): no exception is open and each deferred one has a reason; each sidecar statement has a source line that exists; the hints name what FR-041 asks for, by catalog ID; the texts of FR-045 are there, with both roadmap places (the edge row and the layer) and the date; the roadmap has the dated line of FR-045 for the sidechain inputs; no file that this phase adds or changes includes or imports code of `plugins/vorago/`; `compliance.md` has the Phase E statement with nine rows, and says "NOT MET" for SC-016 and for the Phase E deliverable when the lint
  baseline is not empty and no dated ruling of the user is named; `base-check.md` has a row for each of Phases 25, 22, 23 and 19; no committed file holds a path of a user folder. The guide's own test finds every hook and file that the guide names. [FR-041, FR-045, FR-049, FR-051, FR-052, FR-053]
- **SC-030 CI.** On the roadmap's pull request: the two new legs of `native-plugins-windows` and the jobs `native-windows` and `orchestrator-windows` are green, each leg within 60 minutes; `ci.yml` job `build-windows` finds no presentation code in the nine published bundles. Status until then: PENDING-CI. [FR-047, FR-050]
- **SC-031 The other plugins are unchanged.** In the ON tree, through `tools/run-gate.js`: the `[presentation]` cases of `profundum_tests`, `seraphis_tests`, `gradus_tests`, `innexus_tests`, `membrum_tests`, `ruinae_tests`, `krate_demo_fixture_tests` and, when it has the API,
  `vorago_tests` are green. No assertion in them is changed, and every committed `presentation-schema.r1.txt` is byte-equal to the phase base. The cases that FR-027 changes are in `shared_tests` only. This runs when the shared work is done, and once more after a later change to the helper or
  the probe. [FR-027, FR-030]
- **SC-032 The modulation panel.** `Disrumpo_PresentationModPanel` in `disrumpo_tests`, at 100 and 200 % zoom, on a frame that a host resizes (`StubPlugFrame`, `tests/test_helpers/editor_zoom_probe.h:65`; without one `VST3Editor::requestResize` refuses,
  `extern/vst3sdk/vstgui4/vstgui/plugin-bindings/vst3editor.cpp:628-637`): `expand` is `completed` with a design size of 1000 x 830, `collapse` with 1000 x 600. After each move a highlight on a header control, and with the panel open one on a route, lie on the rectangles of their views. The host receives 0 edits, and the state bytes
  are equal. [FR-028, FR-035]
- **SC-033 Older snapshots.** vitest for the comparison function of FR-016: a `kind` that only the new snapshot has is accepted; a different `kind`, a missing `kind` in the new one, and any second difference are refused. `npm run test:host -- tests/host-real/metadata-fixture.test.ts` is green, and
  the committed fixture snapshots are unchanged. The metadata tests of the seven instruments run in CI: PENDING-CI, under SC-030. [FR-011, FR-016]

- **SC-034 Time added during a play.** vitest, no host, with a table of cases: a wait and a marker inside a play are hold points when the file has audio left; with none left, and in a play without `durationMs`, they are not offered; a point in a play's tail is not offered; two points in one play together never get more than the audio left,
  and a time that does not fit goes to other points; after the hold the play is longer by exactly that time in the compiled upload, starts at the same sample and file frame, later items have moved by the same time, and no overlap or range outside the file arises. A scripted engine run logs the longer range. [FR-054, FR-007, FR-023]

---

## Lanes that need the user or the main loop

No agent runs a lane, and none is in a gate. The main loop runs the scripts one at a time, alone on the machine, one plugin at a time. Exit 0 is a pass, 1 a failed check or an open judgement, 2 a failed precondition
with nothing started. `evidence/lanes.md` has an entry for each. `records/` means `specs/krate-demo-phase20/evidence/records/`.

| Lane | Who | What the user does first | What is run | Record |
|---|---|---|---|---|
| B20, bundles and pluginval | main loop | Nothing. The script checks first that both install switches are OFF in both trees | A capped build of each bundle ON and OFF and of `krate_demo_host`, the warning and bundle checks, pluginval at strictness 5 by path in a redirected profile, the listings before and after | `records/lane-b20-<p>/` (SC-024) |
| M20, metadata, presets and null test | main loop | Nothing. No window opens and nothing plays on a sound device | The snapshot, each preset with the lane's input, the smoke schedule twice and its two controls | `evidence/projects/<p>/records/lane-m20/` (SC-001, SC-022) |
| R20, smoke recordings | main loop on the user's desktop | **Unlocks the desktop, turns notifications off, leaves mouse and keyboard alone** for three short recordings. For Disrumpo the Windows setting "Animation effects" must be on; the user turns it on and back by hand. No voice files | `init`, `metadata`, `import-input`, `validate`, `run` for each plugin; then the main loop judges the frames | `records/lane-r20-<p>/`: hashes, logs, frames, `judgement.md` (SC-023) |
| S20, screenshots | main loop | Nothing. The images go to a scratch folder | A capped build of the two test programs in both trees, then `tools/gen-screenshots.js` OFF, ON, OFF | `records/lane-s20/` (SC-025) |
| A20, AddressSanitizer | main loop | Nothing | A capped build in `build-asan`, install switches OFF, then the cases of SC-026 | `records/lane-a20/` |
| CI | **user** | Opens the one pull request of the roadmap | `demo-ci.yml`, `ci.yml` | Log lines in `compliance.md` (SC-030) |

- **Order.** Phase 19 closed; the check of FR-053; the shared work; then for each plugin: code, B20, M20, sidecar corrections, R20. At the end A20, S20 and CI. A finding of M20 changes the sidecar, so its snapshot step runs again before R20.
- **The input of the lanes** is made by a script: about 12 s with drum hits and a sustained chord, so that both an echo and a distortion can be heard. It is written into the project in `F:/tmp/krate-demo-phase20/<p>/` and not into the repository.
- **One heavy job at a time:** builds with `-m:2`, gates with `--share 4`, clang-tidy with `-Jobs 4`.
- **The user need not unload a plugin** (DS14). If a build that installs becomes necessary, the main loop says which plugin and waits.
- **Not needed:** an authoring trial, voice files, the CPU lane.
- **Reduced motion.** Before the first Disrumpo recording lane R20 reads the Windows setting that the plugin reads (`SPI_GETCLIENTAREAANIMATION`). When animations are off, no panel would move, so the lane exits 2 and says which setting to change. The lane
  never changes it.
- **Media.** No recording and no sound file enters the repository, and no record names a folder of the user.

## Contracts

| Schema | Version | Change here | Writer | Reader | Where the version is checked |
|---|---|---|---|---|---|
| Input record, `contracts/audio-input/audio-input.schema.json` | **1, new** | FR-003 | `import-input` | validator, `export-pack`, engine, `status` | its reader, before the schema |
| Demo file | stays 1 and 2 | the action `play_input`. **`FORMAT.md` changes with it** (FR-009) | the author, outside | validator | `src/validator/gate.ts` |
| Sidecar | 1 | optional `needsAudioInput`, `notOffered`, `resizesEditor`, and the selector in `shownWhile` | by hand | generator | `src/metadata/sidecar.ts` |
| Snapshot and authoring view | 1 | optional `kind`, and the sidecar's new members | `krate-demo metadata` | validator, pack, engine | `src/metadata/snapshot.ts` |
| Catalog | 1 | optional `kind`, `needsAudioInput`, `audioInputs`, the selector, the mark of FR-017 | `export-pack` | the author, the completeness check | the catalog's schema check |
| Project manifest | 1 | the kind `audio-input` | project manager | the same | `src/project/manifest.ts` |
| Execution log | 1 | optional input data of an action (FR-023) | engine | `--resume`, `status` | `src/engine/execution-log.ts` |
| Host protocol | 1 | optional bus `type` in `plugin.load`, optional `audioInputs` in `process.configure`, the entry kind `audioInput` in `schedule.upload`. No new method, so `host-protocol.lock.json` stays equal | application and host | host and application | `host.ready`; an older host refuses the new members by name |
| Presentation API wire | 1.0 | none on the wire. The rule PD20 changes in the text (FR-045) | each plugin | host, probe | `negotiate_presentation_version` |
| Two new presentation schemas | `schemaRevision` 1 | new | each plugin through the helper | host, snapshot | the comparison with the live plugin (Phase 12) |
| `tools/lint-plugin-presentation-baseline.json` | none, a list | two names fewer | by hand, only shorter | the lint | the lint refuses unknown shapes |

The versions stay because new optional members in closed schemas do not change what an old file means (P18 DS4).

## Safety

- **Where plugins are loaded from.** Tests build controller and processor in process. Lanes and CI load bundles from a build tree by an absolute path. Never from a system VST3 folder.
- **Installing.** No build of this phase installs anything. Lanes B20, S20 and A20 read both install switches first and refuse otherwise.
- **Settings.** Every presentation case redirects the settings folder (`tests/test_helpers/scoped_settings_dir.h`), gives the plugin temporary preset folders and seeds the update state. The remembered zoom is only ever the seeded one.
- **Windows settings.** No test and no lane changes a setting of Windows, in particular not the one for animations (`SPI_SETCLIENTAREAANIMATION`). Tests choose the animation through the seam of FR-035.
- **Files written.** `import-input` writes only below `inputs/` of the project and into its manifest, through a temporary file and a rename. The source file is opened for reading only. The host only reads the input. Tests write to a temporary folder, lanes to `F:/tmp/krate-demo-phase20/`.
- **Untrusted sound files.** They are read by FFmpeg with the protocols limited to `file` and `pipe`, a time limit and a size limit, as voice files are. The host accepts one simple format and checks every size before it allocates.
- **Sound.** The host opens no audio device, for input or for output. The level of a play is at most that of the file.
- **Stopping.** The host ends notes and the input (panic) before it stops the process, and the application ends a host that does not answer, as in Phase 5.
- **Never:** simulated mouse or keyboard input, a shown window in a gate, a native dialog, a write to ProgramData, a system plug-in folder or the user's settings, a plugin bundle built by an agent.
- **Coordinates.** The places of panels stay inside the plugin and its tests. **Network and AI:** the application opens no connection and calls no model or speech service.

## Edge cases

| Case | Behaviour |
|---|---|
| `play_input` for an instrument | `plugin_has_no_audio_input` |
| `play_input` with a snapshot from before this phase | The same rule; the hint says to run `metadata` again |
| Demo file names a path, or an ID that was not imported | A path is a `schema_violation`; an unknown ID is `unknown_audio_input` with the nearest names |
| The stored input was deleted or changed, or the run's sample rate was changed | `audio_input_unusable`; `run` refuses with `input_not_current` |
| The play is longer than the rest of the file | `audio_input_past_end`. Nothing is looped or filled with silence. Without `durationMs` the play ends on the last frame |
| Two plays touch: one ends on the sample where the next starts | Allowed. They do not overlap |
| The chosen part of the file lies wholly in a silent stretch | `audio_input_silent` |
| The chosen part is not wholly silent, and still nothing above the floor comes out up to the end of the tail | The take fails with `audio_invalid`, which names the span (FR-024) |
| A file at full scale is imported | Stored unchanged, with a warning (FR-055) |
| A narration is longer than planned while an input plays | Time is added inside the play when the file has audio left, else at other points (FR-054) |
| The pack of an effect is exported before an input is imported | An empty `audioInputs` list and a warning with the import command (FR-014) |
| One segment plays more different inputs than the host takes | Cannot happen: a project holds at most 16, and the host takes 16 |
| `process.stop` during a play, for a plugin without a tail | The host processes the blocks that the fade needs (FR-022) |
| An effect with a segment without input | Valid, for example to show a page. Each parameter change in it gets `change_not_heard` |
| Disrumpo with notes only | Valid, with the same warnings. The notes make no sound, and the take is not failed for it |
| Iterum still echoes when the segment ends | The infinite tail counts as `releaseAllowanceMs`, as today; the hint tells the author to wait longer or lower the feedback |
| Abort, crash or hang while an input plays | Abort: the fade, then silence (FR-022). Crash and hang: contained by the host process (Phase 5); a retry starts the play anew |
| `expand` on a panel that is moving, or already open | FR-026: superseded, or `completed` at once |
| `expand` on the detail panel of a band that is not shown | The validator refuses it through the band's condition; the plugin answers `element_not_shown` and changes nothing (FR-026) |
| A preset with fewer bands is loaded while a detail panel is open | The panel disappears at once with its band; a highlight in it ends with an event. When the band comes back, so does its open panel, as the plugin does today (D-170) |
| A highlighted control is partly covered by an opening panel | The highlight stays set and is not drawn; it is drawn again when the panel has closed. The validator knows the cover from `coveredElements` (FR-027, FR-040) |
| The editor closes during a panel's move | `editor_closed`; no pointer to a view is left |
| The modulation panel is moved inside a segment, by an action on it or by a reset | `panel_resizes_editor`. When `videoSize` does not fit the entry state, capture refuses with `size_mismatch` as today |
| `set_parameter` on `Band 1 Expanded` or a `Displayed` parameter | `unknown_parameter`: it is not in the catalog |
| Setting `Selected Node` makes the plugin send edits of its `Displayed` parameters | Logged as the plugin's own edits, as today. They change no sound |
| Ramp on a parameter that cannot be automated; unknown parameter, preset, pattern or element | Refused as today (Phase 7) |
| Recorder not running; voice file missing or of the wrong length | Phase 9 refuses the first. The second cannot occur: this phase uses no voice files |
| An older host, plugin build or contract version | The host refuses the new members by name; a plugin without the API answers `kNoInterface`; another contract version is refused at negotiation |

## Existing repo pieces

Line numbers are those of `740fb33d2`. Phases 25, 22, 23 and 19 move them (FR-053).

| File | Reuse or change |
|---|---|
| `host/src/process_loop.cpp:1713-1721` | Change: the input's samples go where the zeros are written today |
| `host/src/process_loop.cpp:595-635` (`allocate`), :1494-1564 (schedule entries) | Change: the loaded inputs belong to the run's resources; a new entry kind beside parameter, note and slate |
| `host/src/plugin_session.cpp:321-339`, :444-455 | Change: activate the main input; bus type in the reply |
| `host/src/schedule.*`, `process_config.*`, `host_methods.cpp` | Change: read and check the new members |
| `host/tests/null_depth.h`, `alloc_test.cpp`, `host-source-rules.test.mjs`, `test_double_plugin.cpp:826` | Reuse: null measure, allocation detector, source rules; the double can have an audio input already |
| `contracts/host-protocol/{plugin-load,process-configure,schedule-upload}.schema.json` | Change (FR-010, FR-018, FR-019) |
| `src/narration/decode.ts` (`decodeVoice`, `probeArgs`, `decodeArgs`), `src/narration/import.ts:44` (`measureVoice`), `src/narration/wav-writer.ts` | Reuse for the import; the sample rate becomes a parameter. Behaviour for voice files unchanged |
| `src/project/kinds.ts:5-8`, :49 | Change: the kind `audio-input` and the dependency of the three replay kinds |
| `contracts/demo-file/demo-file.schema.json`, `src/validator/{rules,limits,quality,semantic-host,timeline,tables,types}.ts` | Change (FR-005 to FR-007); `plugin_has_no_event_input` (`rules.ts`) is the model of the new input rule |
| `src/validator/host-profile.ts:35-39` (`PluginFacts`) | Reuse: the plugin's tail |
| `src/engine/{compile,pieces,segment,execution-log,run}.ts` | Change (FR-023 to FR-025); `audibleIntervals` in `pieces.ts` |
| `src/metadata/{join,sidecar,generate,views}.ts`, `src/authoring/{catalog,complete,build-pack,export,examples}.ts`, `src/validator/{presentation-state,presentation-walk}.ts` | Change (FR-011 to FR-017, FR-043) |
| `authoring/{FORMAT,AUTHORING}.md`, `GUIDE.md` | Change (FR-009) |
| `package.json:13` (`test:contracts`), `.github/workflows/demo-ci.yml:106-114` (the step "contract tests" repeats the list) | Change: both lists gain `contracts/audio-input/*.test.mjs`, and the step's texts name it. Neither finds a new folder by itself |
| `tests/narration-real/`, `vitest.narration.config.ts` | Reuse: the opt-in suite with real FFmpeg (SC-006 b) |
| `tests/host-real/metadata-{fixture,profundum,seraphis}.test.ts` and the five of P19 | Change where a file compares snapshots: the shared function (FR-016). `metadata-seraphis.test.ts:106-112` is its model |
| `src/engine/cleanup.ts:76-84` (`fireClearAndPanic`) | Reuse, unchanged: the order of an abort |
| `plugins/shared/src/presentation/helper/presentation_editor.cpp:61-75` (`panelIsAt`), :253-278 (`movePanelTo`), `presentation_provider.cpp:102-105`, :1180-1200, `presentation_editor_adapter.h` | Change: moves that take time, partly covered elements. `panelIsAt` already judges by the live view |
| `plugins/shared/tests/test_presentation_helper.cpp` and its sister files, `tests/test_helpers/presentation_conformance_*` | Change (FR-027, FR-029, FR-030) |
| `plugins/disrumpo/src/controller/animated_expand_controller.{h,cpp}` | Reuse, unchanged. It moves the view with VSTGUI's `ViewSizeAnimation` (`extern/vst3sdk/vstgui4/vstgui/lib/animation/animations.h:38`), driven by a 60 Hz timer (`animator.cpp`), and hides it when a collapse has ended |
| `plugins/disrumpo/src/controller/visibility_controllers.h` (`ModPanelToggleController`, `NodeSelectionController`) | Reuse, unchanged |
| `plugins/{iterum,disrumpo}/src/controller/controller.{h,cpp}`, `CMakeLists.txt`, `tests/CMakeLists.txt` | Change only inside `#if KRATE_PRESENTATION_API` or its CMake twin; Disrumpo's gets the animation seam there (FR-035) |
| `plugins/disrumpo/tests/test_support/headless_editor.h` | It sets no plug frame, so an editor in it cannot resize. The presentation cases use the shared session with `StubPlugFrame`, as Seraphis's do (`presentation_session.cpp:120`) |
| `plugins/seraphis/src/controller/presentation_*`, `src/ui/presentation_adapter.*`, and the five of P19 | Models |
| P19's evidence scripts, `tests/test_helpers/presentation_test_session.h` | Models and reuse, once they exist |
| `tools/lint-plugin-presentation-baseline.json`, `.github/workflows/demo-ci.yml` | Change (FR-032, FR-050) |
| `tools/gen-screenshots.js`, `check-presentation-absent.js`, `check-build-warnings.js`, `compare-block-rate-fingerprints.js` | Reuse, unchanged |

## New components

Names are proposals; the plan may change them.

| File | Purpose |
|---|---|
| `contracts/audio-input/` with fixtures and a contract test | The input record (FR-003) |
| `src/input/` and `src/cli/import-input.ts` | Import, record, state of an input (FR-001 to FR-004) |
| `host/src/input_source.{h,cpp}`, `host/tests/input_test.cpp` | Reading a WAV into memory and playing it on the sample clock (FR-018 to FR-022) |
| `plugins/<p>/src/controller/presentation_schema.*`, `presentation_parameter_texts.h`, `plugins/<p>/src/ui/presentation_adapter.*` | Table, texts and adapter |
| `plugins/<p>/tests/unit/presentation/`, `plugins/<p>/tests/data/presentation-schema.r1.txt` | Conformance and own cases; the listing |
| `plugins/<p>/demo/metadata.json` | The sidecar |
| The snapshot comparison below `tests/helpers/`, with its unit test | FR-016, SC-033 |
| `authoring/examples/<p>/`, the facts file of the invented input, `tests/fixtures/demo-files/<p>/`, `tests/host-real/metadata-<p>.test.ts` | Examples, snapshot and its test |
| `specs/krate-demo-phase20/evidence/` | `base-check.md`, `lanes.md`, the scripts of B20, M20, R20, S20 and A20, `test-profile.mjs`, `unchanged-outputs.mjs`, `check-phase20.mjs` and their tests, `exceptions.md`, `mod-panel-take.json`, the reviews, `projects/<p>/` |

## Pending confirmation

None. The user's yes for Vorago's ON build was given on 2026-12-27 (`specs/krate-demo-phase19/evidence/vorago-ruling.md`).

## Review notes

For the challenge step and the user. Each point is decided above; these are the places where a decision could be wrong.

1. **The input must be imported by hand before the pack can list it** (DS3, FR-014). A built-in drum loop would let a new user start at once, but the roadmap asks for a file from the project.
2. **No looping** (scope, FR-005). A short loop has to be imported at the needed length. A loop member could be added later without changing old files.
3. **`needsAudioInput` is written by hand** (DS5). The roadmap wants the kind read from the buses, and it is. The buses cannot tell Disrumpo from the fixture, and lane M20 does not prove that notes are silent; the plan can add that check cheaply.
4. **DS11 loosens PD20 a second time.** P19 allows hidden switches, this phase visible ones. The line that stays is the one that matters: a parameter that changes sound is never moved by the API.
5. **FR-027 takes back an answer that P17 gives on purpose.** It hides a highlight that is still partly visible, until the panel has closed. The gain is that validator and plugin agree.
6. **FR-015 adds a second form of condition.** Without it, no file could point at a control of a distortion type with the validator's knowledge, and those 26 types are what Disrumpo is about.
7. **SC-001 (b) depends on both plugins being repeatable.** Iterum has modes with noise and random grains. If the smoke schedule does not null, the lane stops and the user decides; the bar stays at -80 dB.
8. **DS13 forbids the modulation panel inside a segment.** A demonstration that wants to show it opening cannot. Recording at the larger size from the start would need the window's size to be independent of the editor, which capture does not offer.
9. **E14 stays open** (DS4), although P19 pointed to this phase. The roadmap keeps it as a named item (FR-045).
10. **Rejected in part: "the first `expand` after opening is instant".** The review took this from the full size in `editor.uidesc` and from a comment in the screenshot test. The measurement (see "The two plugins") says otherwise: the editor's first deferred update has set the
    height to 0, and the first expand moves like every later one. An instant first expand comes from reduced motion, or from an expand before that update, which the helper prevents. The smoke recording can therefore show the expand. The point behind the
    issue is accepted: SC-014 fails when it sees no position between the ends, and it does not trust the first move.
11. **Details that the answers left open and this spec set.** A silent frame is at most -60 dBFS in every channel; a silent stretch is at least 50 ms, or ends the file (FR-055). Full scale is 0 dBFS. In FR-054 the added times inside one play share the audio left, and the tail of a play takes no added time.
12. **The silence rule does not catch every quiet play.** The rule looks at the file's peaks and ignores `levelDb`, while the take's check looks at 50 ms windows of the output. A very quiet play, or one at a low `levelDb`, can pass validation and fail the take.
