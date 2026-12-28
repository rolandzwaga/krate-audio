# Feature Specification: Krate Demo Phase 23: Visual Emphasis

**Spec slug:** `krate-demo-phase23`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 23 (:1902-1929), cited below as "R". Decisions log: S1 (no AI inside), S2 (the voice is
imported), S4 (validation is the only gate), Q7 (1920 × 1080, 60 fps, H.264, AAC 48 kHz), Q12 (ddagrab; popups, tooltips and highlights
are drawn inside the plugin frame), D7.
**Plan sections read** (`specs/ai_vst_demo_production_system_plan.md`): §14 (:789-817, later enhancements), §21 Milestone 7 (:1091).
**Depends on:**
- Phase 10 (`specs/krate-demo-phase10/spec.md`, "P10"): the engine and `run --resume`, whose rule changes (FR-067).
- Phase 12 (`specs/krate-demo-phase12/spec.md`, "P12"): presentation actions in a run, the followed view, the initial-state steps.
- Phase 15 (`specs/krate-demo-phase15/spec.md`, "P15"): assembly, preview and export.
- Phase 16 (`specs/krate-demo-phase16/spec.md`, "P16"): the acceptance chain and the video that the user watched.
- Written for a tree that also has the code of Phase 22 (`specs/krate-demo-phase22/spec.md`, "P22": other canvas shapes, publishing
  presets). P22 was built on 2026-12-27 (`678dbb17a`), after this text was written: the first case of FR-066 does not apply, and the upright and square
  parts belong to this phase.

**Probe results read** (`specs/krate-demo/probes/results.md`): P1-15 (ddagrab, :456), P1-17 (sound and picture, :566), P3-09 (:950: a
popup, an in-frame tooltip and the highlight drawn by the plugin are in the recording). No probe covers finding an element in a
recording, zoom or overlays.

**Checked while writing** (2026-12-27, FFmpeg `9.1-full_build-www.gyan.dev`, generated media only; documentation
https://ffmpeg.org/ffmpeg-filters.html, section numbers as on that date)

| Filter | What was confirmed |
|---|---|
| `perspective` (11.196) | `eval=frame` with the output frame count `on` gives a zoom that changes on every frame. A 24-frame move from the whole 960 × 600 picture to a quarter of it, shown at 1440 × 900: both edges of a test box within 0.65 px of the computed place in all 240 frames. `on` is 1 on the first frame. About 3.6 s for 10 s of video at 60 fps, against 0.24 s for scaling alone |
| `zoompan` (11.299) | The same move was up to 2.5 px off and jittered, because the position is rounded to whole pixels. About 0.65 s for 10 s |
| `showfreqs` (20.24), `showwaves` (20.29) | Both give 60 fps video from a sound. With 1 s of tone after 1 s of silence, `showfreqs` (window 4096) drew from frame 58 to 121 and `showwaves` from 62 to 123; exact would be 60 to 119 |
| `ass` (11.5) | A drawn box and a drawn line (`\p1`) land on the requested pixels exactly |

**Status:** DRAFT, clarified (see "Clarifications"). Specification only, no implementation. Krate Demo is a Windows application (user ruling 2026-12-15).
**Date:** 2026-12-27. Verified against `feat/krate-demo` at `db78c0ae6`. Paths without a root are under `apps/krate-demo/`.

---

## Clarifications

### Session 2026-12-27

These are the main loop's recommended answers, taken under the user's blanket approval of 2026-12-25 ("assume I use all your recommended
answers"). They are recorded as that, not as specific rulings, and the user can still overrule each one. Sizes, colours, times and limits
stay proposals for the user's review. The highlight look itself is chosen by the user in lane S23.

**Confirmed by the user on 2026-12-27, so specific rulings:** Q1 ("Yes, on the picture"), Q4 ("The sound of that instant") and Q5 ("Allow it, with a warning").

- Q1 (OQ-3): May a callout label lie on top of the plugin's picture in the finished video? -> A: Yes, for callouts only. A label never covers the element it names, but may cover other controls during the shot; P15 FR-066 and P22 FR-058 are amended. [FR-041, FR-042, FR-068, SC-012, SC-024]
- Q2 (OQ-2): Does the chosen highlight look replace the present `demo_focus` frame, or is it a new style that a demo file must ask for? -> A: It replaces `demo_focus`. Every existing demo file gets the stronger look when it is recorded again; a second look the user likes can stay under its own name. [FR-002, SC-001, SC-018, SC-029]
- Q3 (OQ-4): Is the plugin's own highlight enough? -> A: Yes. The two roadmap lines that name a highlight drawn by the compositor are amended; changing a highlight needs a new recording. [FR-068, FR-069, SC-002, SC-009]
- Q4: What does the strip show at each moment? -> A: The instant, like an oscilloscope (about the last 50 ms). The strip is empty as soon as the sound stops. [FR-046, FR-070, SC-013, SC-024]
- Q5: How far may a zoom enlarge the recorded pixels? -> C: The view may be as narrow as 40 percent of the recording, with a warning above 2.5 times enlargement that advises recording at a larger editor zoom, and a section in `GUIDE.md` on how to set that. [FR-034, FR-061, FR-071, SC-011, SC-016]
- Q6: Does a shot without `toMarker` cover the frozen picture after the segment's content? -> A: Yes, all of it, up to the first frame of the next segment or the end of the last segment. The view does not change while the voice still speaks over the frozen picture. [FR-072, SC-026, SC-035]
- Q7: What does `preview` do when an area shot names an element that has not been measured? -> B: The preview is made without that effect and prints the line that `export` would refuse with, as it does today for a missing voice file. Only `export` refuses. [FR-031, FR-060, SC-009]
- Q8 (OQ-5): Must one outside LLM write a valid version 2 file before the phase counts as done? -> A: Yes, one trial (SC-033, lane T23), with at most five paste-backs. [FR-012, FR-021, SC-033]
- OQ-1: How does the application learn where an element is in the recorded picture? -> A: The application measures the element in the recording (dark and light fill after the content of the take). No coordinate leaves the plugin. [FR-008, FR-025, FR-026, FR-027, FR-033, SC-005, SC-006, SC-037]

## Overview

After the video of Phase 16 the user asked for a highlight on the control that is being changed, although the video already draws a thin cyan
frame around it. So that frame is too weak. This phase makes emphasis visible: stronger, animated highlights drawn by the plugin,
and five effects added when the video is put together. An author asks for them by naming an element of the plugin, never a place on
the screen. The existing `shots` member of the demo file, which was only a note until now, becomes the place to ask.

**What exists afterwards**
1. The plugin draws a clearly visible, animated highlight, in the look that the user chose. Every existing demo file gets it when it is
   recorded again.
2. A shot can zoom into an element, or cut to it.
3. A shot can put a label with a pointer line on an element.
4. A shot can show the waveform or the spectrum of the plugin's sound under the picture.
5. A shot can show "before" and "after" side by side.
6. A project can choose branded opening and closing cards.

## Scope and non-goals

**In scope:** every component of R :1908-1921.

**The application contains no AI:** no model call, no speech service, no MCP server.

**Not in this phase:**
- Becoming a condition of anything earlier (R :1928). A demo file without the new members is recorded and exported as before.
- Thumbnails, canvas shapes and publishing presets (Phase 22). A graphical editor for shots (Phase 24). A check that a highlight was left
  on the screen at the end of a segment (Phase 26).
- The Presentation API in further plugins. The highlight reaches every plugin that uses the shared helper; today Profundum and Seraphis.
- Highlights drawn by the application over the recording (DS2, FR-069). Two roadmap lines name them for this phase: "animated control
  highlights by the compositor" (R :2083) and P15's list of what it leaves out (:1631). This spec reads both as replaced by R :1914-1917, which
  makes the plugin's own highlight the only route (Q3). The plan amends the two lines.
- Comparing two different segments, two presets in two windows, or two videos.
- Moving objects followed inside a shot, freehand drawings, arrows without an element, effects with a place given by the author.
- Templates that a project defines itself. The shipped one is the only one, as with P22's presets.
- A new plugin parameter, a change of plugin state or of a plugin's `process()`.
- macOS and Linux.

## Terms

| Term | Meaning |
|---|---|
| Emphasis | Any of the six enhancements of R |
| Active shot | A shot with the new member `show`. A shot without it stays a note, as today |
| Area | The rectangle that an element shows, in pixels of the recorded picture |
| Area shot | An active shot that needs an area: `zoom`, `callout`, and `comparison` with an `elementId` |
| Measuring | Showing the element's area as a dark and then a light rectangle after the content of a take, and reading it from the recorded frames |
| Layout action | An action that can move or hide an element: `select_page`; the presentation actions `select`, `expand`, `collapse`, `scroll_to` and `reset_presentation_state`; and `open` and `close` on a panel, where they mean `expand` and `collapse` (`presentation-api.md`, the paragraph after the table of actions; `src/validator/presentation-state.ts:20`). `open` and `close` on a popup are not: a menu moves and hides no element |
| Reference rectangle | The place of an element taken from the plugin's live views by a hidden test case, never from the measuring. Lanes M23 and R23 judge the measuring against it |
| Enlargement | How many pixels of the video one recorded pixel covers in a view. At 1080p it is at most 3.75 for a 960 × 600 recording (1440 px for 40 % of 960 px) and at most 2.5 for one of 1440 × 900 |
| Picture | The place of the recording in the canvas (P15 DS7): 1440 × 900 for a 960 × 600 editor at 1080p |
| Design pixels | Pixels of a 1080-pixel-high canvas; other sizes are scaled as in P15 |

## Decisions this spec makes (DS)

- **DS1. The place of an element is measured in the recording (OQ-1).** The Presentation API must not expose a coordinate
  (`specs/krate-demo/contracts/presentation-api.md:729-733`), and R :1918-1921 forbids one in every protocol message. But the plugin can *show*
  where the element is, and the recorder sees it. The application already works this way with the sync slate
  (`src/capture/slate.ts`): it finds a known pattern in recorded frames.
  - The plugin gets two extra highlight styles that fill the element's area, one black and one white. After the content of a take, and before
    the closing slate, the engine shows them on each element that an active shot needs. The two pictures differ in that rectangle only.
  - It is right for every editor zoom, display scale and capture size, because it measures the very picture that is cut.
  - It costs about 0.3 s of recording for each element, which is never in the video.
  - Rejected: a side channel with coordinates (breaks the contract); image recognition (not reliable, and it needs a reference
    picture for each plugin); measuring inside the content (visible in the video).
- **DS2. The plugin draws highlights; the application draws labels.** The contract says that "the host draws nothing over the captured screen"
  (`presentation-api.md:533`), with good reasons: scale, popups above the highlight, the plugin's own look. A layer of the application is
  used for what the plugin cannot know: zoom, labels, sound pictures, comparisons and cards. This is the result of the investigation that R
  :1916-1917 asks for. It has two parts: labels on the plugin's picture (Q1), and no highlight drawn by the application
  (Q3), although R :2083 and :1631 name one.
- **DS3. The chosen look replaces the drawing of `demo_focus` (Q2).** `demo_focus` is the style of a highlight without a `style`, and all
  existing examples use it. The contract names styles and does not say how they look, so a new look is no contract change.
- **DS4. A highlight moves for at most 600 ms and then stands still.** A steady pulse would draw attention away from the control and would make every
  frame of a recording different.
- **DS5. The demo file gets `schemaVersion` 2.** R :1920 asks for a version step, unlike the additions of P12, P14 and P22, which stayed in
  version 1. A reason exists: `shots` were "never executed" (`authoring/FORMAT.md:231-233`), and that sentence stops being true. Version 1
  stays readable for ever and means what it meant.
- **DS6. A shot is tied to capture markers, not to times.** The engine and the narration can add time to a segment, and markers move with it (P14).
  A time in milliseconds would then point to the wrong moment.
- **DS7. The areas are an artifact of their own, `element-areas`.** The contract tests of the execution log and the capture record refuse
  positional names (`contracts/execution/execution-contract.test.mjs:167`, `contracts/capture/capture-record-contract.test.mjs:45`), and that
  rule stays. An own file also keeps existing projects unchanged.
- **DS8. No layout action inside an area shot.** Then one measurement holds for the whole shot, and the validator can check it
  without the plugin. A menu may open and close inside the shot, for example to show the choices of the control that is zoomed.
- **DS9. Changing a text or a time does not require a new recording.** Only an element that has not been measured does. `shots` therefore becomes a
  part of the demo file that the assembly depends on, not the recordings.
- **DS10. A waveform or spectrum gets its own strip.** The picture becomes smaller for the time of the shot. So no part of the plugin is covered.
- **DS11. A comparison is made within one segment.** Its left side is the held frame of an earlier marker, its right side the running
  picture. The sound is that of the running picture; two sounds at once would not help anyone.
- **DS12. The default export does not change.** Without an active shot and without a template, every byte of the assembly and of the project's
  recorded state stays as it is.

## Functional requirements

### A. Highlights drawn by the plugin

- **FR-001.** The shared helper (`plugins/shared/src/presentation/helper/`) MUST be able to draw these four looks. Sizes are in design
  units of the editor; the colour of the frame is today's cyan (`kOutlineColor`, `presentation_overlays.cpp:22`). [R :1909, :1911-1913]

  | Look | Drawing | Movement |
  |---|---|---|
  | A `spotlight` (recommended) | everything but the highlighted elements darkened by 55 %, a 3-unit frame around the element | the darkening comes in over 300 ms |
  | B `glow` | a 4-unit frame with a soft 12-unit halo outside it | the halo grows from 0 in 300 ms |
  | C `snap` | a 4-unit frame | starts 40 units larger on each side and closes on the element in 400 ms |
  | D `tint` | a 4-unit frame, the element covered with 20 % of the frame's colour | the tint starts at 45 % and falls to 20 % in 500 ms |

- **FR-002.** The user MUST be shown all four on real recordings and choose, before the final look is built in (lane S23). `demo_focus` then
  draws the chosen look. A look that the user wants to keep beside it stays as a style with the name above. A look that nobody chose
  MUST be removed from the code. A demo file that exists today is not edited: its highlights without a `style` get the chosen look when it
  is recorded again. [R :1913]
- **FR-003.** A highlight MUST reach its final state no later than 600 ms after it starts and then not change any more, until it is cleared, expires
  or its element moves. How far the movement has come MUST be computed from the helper's clock (`PresentationTestSeams::clock`,
  `presentation_test_seams.h:30`) each time the highlight is drawn. The helper's present 10 ms tick on the UI thread
  (`presentation_service.cpp:24`, `:129-130`) only asks for the redraw; the highlight gets no timer of its own. So a late tick
  never leaves a wrong state, and a test can set the clock and tick. [DS4]
- **FR-004.** Frame, halo and darkening MUST follow the element at every step of the editor zoom and every content scale, without a new request,
  as the frame does today (`presentation_editor.cpp:96`). [R :1925]
- **FR-005.** With several highlights of look A at once, the area outside is darkened once, and each highlighted element stays clear. An open
  menu, the tooltip and the preset browser stay above every highlight, as today (`presentation_editor.cpp:136`). The darkening is there only while at
  least one highlighted element of look A shows.
- **FR-006.** A highlight MUST take no mouse event and change no parameter and no state byte. After it is cleared and after a reset, also in the
  middle of its movement, no highlight view is left and the tick redraws nothing for it. The helper's tick itself goes on while the editor is open. After
  the editor closes there is no view and no tick.
- **FR-007.** The view state MUST hold the style of each highlight. Today only "none, persistent, timed" is stored
  (`presentation_view_state.h:25`) and the state always reports `demo_focus` (`presentation_view_state.cpp:102`). Another style on a highlighted
  element replaces the drawing (contract "Highlighting"); today the overlay stays as it is (`presentation_editor.cpp:322-342`), and
  the no-op rule compares only the persistence (`presentation_provider.cpp:243`).
- **FR-008.** The helper MUST declare and draw the two measuring styles `measure_dark` and `measure_light`: the element's whole
  shown rectangle, filled with opaque black or opaque white, without movement, frame, halo or darkening, and without smoothed edges,
  so that every recorded pixel is either filled or untouched. [DS1]
- **FR-009.** The conformance probe MUST judge every declared style, not only the default: the reported style, and that the rectangle lies
  on the element at each zoom step and content scale. A look that draws more than the element's rectangle reports the element's rectangle to the
  probe. Its bars (0.01 design units, 0.05 window pixels: `tests/test_helpers/presentation_conformance_highlight.h`) MUST NOT be loosened.
- **FR-010.** Profundum, Seraphis and the fixture plugin MUST declare and draw the measuring styles. The fixture plugin has its own provider and its own
  overlay: `fixture-plugin/src/fixture_provider.cpp:694-702` refuses every style but `demo_focus` and MUST accept these two, and
  `FixtureHighlightOverlay` (`fixture_overlays.h:41`, `.cpp:147`) draws only an outline and MUST get the two fills. It needs no new look. `schemaRevision`
  MUST be raised in each plugin whose schema changes, as the contract asks (`presentation-api.md:167-169`).
- **FR-011.** All of this MUST stay inside `#if KRATE_PRESENTATION_API`. The roadmap's three proofs MUST be given for Profundum and Seraphis
  (R-OPT, R :2203-2211): built with the option OFF, `profundum_tests`, `seraphis_tests` and `shared_tests` build without a warning and the cases that
  this change reaches pass; the OFF bundles contain no presentation code; and the ON and OFF builds render the same sound. Each plugin's
  `<Plugin>_ProcessAllocatesNothing` case and `tools/lint-audio-thread-allocations.js` MUST pass too (R :2181-2183).
- **FR-012.** `AUTHORING.md` MUST tell the author to highlight the control that is being changed, from just before the change until just
  after it, and to prefer one highlight at a time. `FORMAT.md` MUST describe in one sentence how `demo_focus` and each further style
  look. [R :1911]

### B. Shots become executable

- **FR-013.** The demo-file schema MUST accept `schemaVersion` 1 and 2. A file of version 1 is judged exactly as today; the new members in a
  version 1 file are `schema_violation`. Any other version is `schema_version_unsupported`, whose text then names both versions. Every reader that
  checks the version MUST accept both: the validator (`src/validator/gate.ts:59`, `:144`, the rule's texts in `rules.ts:56-57`) and `status`, which has
  a constant of its own and would refuse version 2 today (`src/cli/status.ts:29`, `:37-41`). [DS5]
- **FR-014.** In version 2 a shot has these members, and nothing else:

  | Member | Required | Meaning |
  |---|---|---|
  | `segmentId`, `description` | yes | as today |
  | `fromMarker` | no | the capture marker of this segment at which the shot starts; absent: the start of the segment |
  | `toMarker` | no | the marker at which it ends; absent: the end of the segment |
  | `show` | no | what is shown, one of the five kinds of FR-015. Absent: a note, never executed. `fromMarker` and `toMarker` are only allowed together with `show` |

- **FR-015.** `show` MUST be a closed object with the member `kind` and these others:

  | `kind` | Members | Parts |
  |---|---|---|
  | `zoom` | `elementId`; optional `transition`: `move` (default) or `cut` | D |
  | `callout` | `elementId`, `text` | E |
  | `waveform` | none | F |
  | `spectrum` | none | F |
  | `comparison` | `beforeMarker`; optional `elementId`, `beforeLabel`, `afterLabel` | G |

- **FR-016.** Time that the engine or the narration adds at a marker MUST belong to what comes after that marker. So a shot that starts there
  starts before the added time, and a shot that ends there ends before it.
- **FR-017.** The validator MUST report these errors for active shots. An unknown segment stays `unknown_demo_segment`. Checks of the element use
  the existing rules where they fit: `unknown_element`; `unsupported_action` when the element does not offer `highlight`;
  `presentation_unavailable` without a schema; `element_unavailable` when it does not show at the start of the shot by the followed view (`src/validator/presentation-walk.ts`).

  | New rule | Triggered when |
  |---|---|
  | `unknown_shot_marker` | `fromMarker`, `toMarker` or `beforeMarker` is not a marker of the segment |
  | `shot_time_invalid` | `toMarker` is not after `fromMarker`; `beforeMarker` is not before the start of the shot; or the shot is shorter than 2000 ms (`zoom` with `move`, `comparison`) or 1000 ms (all others) in the file's own times |
  | `shot_conflict` | two active shots of a segment overlap and FR-018 does not allow it |
  | `shot_layout_changes` | a layout action runs inside an area shot, its start not included. `close` on a panel is one; opening or closing a menu is not |
  | `shot_not_measurable` | the plugin's schema lacks a measuring style; the element is a popup or a tooltip; or a segment needs more than 16 areas |

- **FR-018.** At most one of `zoom`, `waveform`, `spectrum` and `comparison` MAY run at a time, and at most one `callout`. A `callout` MAY overlap
  `waveform` or `spectrum`. It MAY overlap a `zoom` only when it names the same element or one inside it by `parent`. It MUST NOT overlap a
  `comparison`.
- **FR-019.** `highlight` with a style whose name begins with `measure_` MUST be refused in a demo file (`invalid_action_arguments`). The
  catalog and the authoring pack MUST leave these styles out of `highlightStyles`. The snapshot keeps them, because it is the plugin's
  answer.
- **FR-020.** The validation report MUST show each active shot under its segment with its kind, element, start and end in words. The report's
  schema stays as it is: `shots` is a list of texts (`contracts/validation-report/validation-report.schema.json:161-170`).
- **FR-021.** `FORMAT.md` MUST change in the same commit as the schema: version 2, the shot members, one runnable example for each kind, the rules
  and their limits. `AUTHORING.md` MUST say when each kind helps, that emphasis is rare to be useful, and that a new file has `schemaVersion` 2.
  `formatVersion` of the catalog becomes 2. Two places change for that:
  - The catalog's schema allows only 1 (`contracts/catalog/catalog.schema.json:21`). It MUST accept 1 and 2, so that a catalog of an earlier pack or
    trial stays valid.
  - The exporter reads the number from `properties.schemaVersion.const` of the demo-file schema and throws without one (`src/authoring/build-pack.ts:43-51`).
    It MUST take the highest version that the schema accepts.
- **FR-022.** Every existing example and every accepted trial file MUST still validate, unchanged and in version 1. The authoring pack of each plugin with a
  presentation schema gets one more example, in version 2, that uses all five kinds.
- **FR-023.** The present test `tests/unit/no-coordinates.test.ts` MUST be extended. No second one is written. It already walks the
  demo-file, catalog, plugin-metadata, host-protocol and presentation schemas with the name list of the presentation contract
  (`presentation-api.md:731-733`) and pins 14 exceptions (`no-coordinates.test.ts:12-36`): the size of the editor window, and the `origin` of a
  plugin edit, which says who made it.
  - It MUST also start from `execution/execution-log.schema.json` and `capture/capture-record.schema.json`.
  - Its list MUST also hold `offset_x`, `offset_y`, `offsetX` and `offsetY`, which the tests of those two contracts refuse today.
  - Nine more exceptions exist in them and MUST be listed by pointer, each with its reason. They are sizes and no places:

    | Schema | Pointers | Reason |
    |---|---|---|
    | capture record | `width` and `height` of `$defs/size`, `$defs/readableMeasured` and `$defs/readableBar` | the size of the video and the bar for it |
    | capture record | `size` of `$defs/slate` | the size of the sync slate |
    | run configuration, which the execution log refers to | `width` and `height` of `capture.videoSize` | the size of the recording that the user asks for |

  - This phase MUST add no exception. `contracts/assembly/` is no starting point, because places are allowed there (FR-033). [R :1926]

### C. Where an element is in the recording

- **FR-024.** For each segment the engine MUST derive the needed areas from the active shots: pairs of an element and the last layout action before
  the shot's start (or the entry state). Two shots with the same pair need one area. No area shot: no measuring, and the take runs exactly as today.
- **FR-025.** Measuring MUST take place after the end of the content and before the settle time and the closing slate. `finish` already allows a
  later slate (`src/capture/controller.ts:319`, step 1 of `finish`, A-11), so the two window measurements and both slates still enclose
  every frame that is read. The closing slate comes at least the settle time after the last clearing. No note may sound because of it, and no
  parameter is written.
  - The take's check for frames of one single colour (`content_uniform`, `src/capture/verify.ts:443-446`) MUST leave out the frames of the
    measuring, because a filled element as large as the editor gives such frames. The engine passes the measuring's range of samples to
    `finish`. Every other frame between the slates is checked as today, and the capture record's schema does not change.
- **FR-026.** The engine MUST reset the presentation state, enter the segment's entry page and panels again, and perform the segment's layout
  actions in order. After each one that a needed area names, it MUST show for each element `measure_dark`, then `measure_light`, each for at least
  six frames of the recording, and clear it. Every step waits for the operation's end. Menus are not opened again, so none lies over an element.
- **FR-027.** The area is the bounding box of the pixels that are dark in the first picture (luma ≤ 40) and light in the second (luma ≥ 215),
  read from a frame in the middle of each stretch. It is accepted only when at least 98 % of the box is such pixels, and each side is at least
  8 px. A frame that does not fit is never guessed: the measurement fails.
- **FR-028.** A failed measurement MUST fail the take with the category `capture_failed` or, when the plugin refused the operation, `action_failed`. The
  finding names the shot and the element. The retry rules of the category apply. Nothing of a failed take is promoted.
- **FR-029.** The areas MUST be written to `execution/segments/<segment>/element-areas.json`, promoted together with the three replay artifacts
  and rolled back with them. The file names the hash and size of the recording it was read from. A take without needed areas leaves no such
  file and no manifest entry, also when an earlier take had one.
- **FR-030.** Measuring MUST cause no `presentation_changed_unexpectedly` warning, no expected visible change and no marker, and MUST be listed in the
  take's log with its times: one for the fixed part (reset, entry, layout actions) and one for each area (from the request for `measure_dark` to the end
  of the clearing).
- **FR-031.** `export` and, with P22, `export --preset` MUST refuse before any encoding when an area shot has no matching area for
  the current recording. The message names the segment and the element and gives the command
  `krate-demo run <projectDir> --host <krate_demo_host.exe> --segment <id>` (`src/cli/usage.ts:22-23`). Only the export refuses:
  `preview` MUST NOT refuse for this reason. It MUST be made without the effect of each such shot, with all other effects, and print the same
  line that `export` would refuse with, as it does today for a missing voice file. `status` MUST
  show the same. `run --resume` MUST record such a segment again, and only such a segment (FR-067). [DS9]
- **FR-032.** Changing `text`, a label, `transition`, a marker name in a shot, or adding a shot whose area is already there MUST leave all recordings
  current and make only the assembly and the video stale.
- **FR-067.** The resume rule of P10 FR-055 MUST change. Today `--resume` keeps a segment only when its log names the hash of the whole present
  `demo.json` (`src/engine/run.ts:538`, `:549-553`), so every edit of the file, also one of FR-032, records all segments again. From now on it keeps a
  segment when all of these hold, and records it otherwise:
  - its replay artifacts are `current` by their own inputs: the segment's entry and actions, the snapshot's replay map and the plugin build
    (`src/project/kinds.ts:46`);
  - its log names the hash of the present run configuration, as today;
  - no voice needs a new recording, as today (`run.ts:539`);
  - no needed area is missing (FR-031).

  The hash of the whole file is no longer compared. The log still records it.
- **FR-033.** No area and no other place MAY appear in the demo file, the catalog, the snapshot, a protocol message, the execution log, a finding or a console line.
  They are allowed in `element-areas.json` and the assembly only. P15 FR-023 changes accordingly: the assembly MAY contain
  places inside the recorded picture that the application computed; it still names no control and no parameter. The evidence of a lane may hold
  places too; it is no part of the application.

- **FR-069.** Highlights MUST be drawn by the plugin only. No `show` kind, template or command draws a highlight into the finished video. A
  changed highlight (element, style or time) is a change of the segment's actions, so it takes effect only with a new recording. The plan
  MUST amend the two roadmap lines that name a highlight drawn by the compositor (R :2083, :1631). [Q3]

### D. Zoom and crop

- **FR-034.** A `zoom` MUST show the element with a margin of 15 % of its longer side all around, widened to the proportions of the
  picture, moved so that it lies inside the recording, and never narrower than 40 % of the recording's width, also when that enlarges by more than 2.5 times (FR-071). The picture keeps its place and size
  in the canvas.
- **FR-035.** With `move` the view goes to the element in 400 ms from the start of the shot, and back in the 400 ms before its end. The movement is smooth at
  both ends. With `cut` it changes from one frame to the next; this is the "crop" of R :1909. Between two zooms that touch, the view moves (or cuts)
  directly from one to the other.
- **FR-036.** In every frame the drawn edges of the element MUST be within 2 px of the computed place, at rest and while moving, without
  jitter: the view never moves against its direction. (`zoompan` with its whole-pixel positions does not meet this; `perspective` does.) The computed
  place follows from the area, and a wrong pixel in the area is multiplied by the enlargement. So the area itself MUST be exact for
  edges that lie on whole recorded pixels (SC-006, SC-037). It can be: the recording is lossless with full colour resolution
  (`src/capture/ffmpeg-recorder.ts:144`). The assembly states the view in effect, whose edges may lie up to half a video pixel from the one of
  FR-034; the 2 px are measured against FR-034.
- **FR-037.** A held frame inside a zoom (time added for the voice) MUST show the same view as the frames around it, and a movement goes on over it.
- **FR-038.** When the computed view covers more than 90 % of the recording, the shot has no useful effect. The command MUST print a warning that
  names it, and show the whole picture.

- **FR-071.** When a view of an area shot (a `zoom`, or a `comparison` with an `elementId`) has an enlargement above 2.5 (proposal), the command
  MUST print a warning that names the shot and the enlargement and advises recording at a larger editor zoom (`zoomSeed` of the run
  configuration; `GUIDE.md`, FR-061). The view stays as FR-034 defines it: it is neither widened nor refused. The enlargement is that of
  the export's size, also when `preview` prints the warning. [Q5]

### E. Callouts

- **FR-039.** A `callout` MUST draw the text in a box with a line of 3 design pixels from the box to the edge of the element, for the length of the shot,
  except as FR-043 says, with a fade of 150 ms at both ends. The font is P15's; the size is 34 design pixels, white on a dark box.
- **FR-040.** The text has 1 to 60 characters. It is cleaned as P15 cleans titles, broken into at most two lines, and refused by
  the validator (`schema_violation` for the length). A text of 60 characters always fits: two lines of at most 32 characters, and a longer word is cut.
- **FR-041.** Box and line MUST lie inside the canvas, outside the title band and the subtitle band. A callout MUST NOT cover the element it names, in any case. The
  box is placed right, left, above or below the element, the first that fits, 24 design pixels away. It MAY cover other parts of the plugin's
  picture. That holds for the time of the shot. This changes P15 FR-066 and P22 FR-058, for callouts only (Q1, FR-068). A title or a subtitle still covers nothing.
  On an upright canvas box and line lie in that same area, between the two bands. [FR-048]
- **FR-042.** When no side fits, the box lies at the lower edge of the picture without a line, if it covers no part of the element there.
  Otherwise no box is drawn. In both cases the command prints a warning that names the shot.
- **FR-043.** During a zoom the callout MUST point to the element's place in the zoomed picture. While the view moves, or the picture
  changes size for a strip (FR-044), no callout is drawn.

### F. Waveform and spectrum

- **FR-044.** During a `waveform` or `spectrum` shot a strip of 140 design pixels MUST lie below the picture, 20 design pixels away, as wide as the
  picture. The picture is made smaller, whole and in its own proportions, so that both fit where the picture was; the half steps of P15 DS7 do not
  apply. It changes size in 400 ms at both ends. The strip lies at its final place for the whole shot. While the picture changes size, it shows only
  its rows that are at least 20 design pixels below the picture's lower edge: none in the first frames, then more, and all 140 when the picture has
  its reduced size. The same backwards at the end. On an upright canvas with at least 160 design pixels free below the subtitle band, the strip lies
  20 design pixels below that band, the picture keeps its size, and all rows show for the whole shot. On every other canvas, the square one included,
  the picture gets smaller inside the place that it has without the strip.
- **FR-045.** The strip MUST show the plugin's own sound of this segment, not the voice, and without the lowering under the voice. It is scaled
  once for the segment, so that its loudest moment uses 90 % of the height. For `waveform` the loudest moment is the largest absolute sample, for
  `spectrum` the highest column. A silent plugin sound shows an empty strip and is no error.
- **FR-046.** Strip and sound MUST match within 70 ms. A stretch of held picture shows what is heard at that time.
- **FR-070.** At each frame the strip MUST show the sound of that instant only, like an oscilloscope: the waveform of about the last 50 ms
  (proposal). It MUST NOT show a moving history, the whole shot's waveform or a sound that has not been heard yet. It is empty as soon as
  the sound stops, within the 70 ms of FR-046; this holds for `spectrum` too. [Q4]
- **FR-047.** `spectrum` has a logarithmic frequency axis from 20 Hz to 20 kHz. No axis labels.

### G. Before and after

- **FR-048.** A `comparison` MUST show two pictures of equal size: "before", the held frame of `beforeMarker`, and "after", the running
  recording. Before is left and after is right on every canvas. Both lie in the picture's area, 32 design pixels apart. On an upright canvas that area
  is as wide as the canvas and as high as the picture is without the shot.
- **FR-049.** With `elementId` both pictures show the element as FR-034 defines the view, each from its own area. Without it both
  show the whole recording.
- **FR-050.** Above each picture stands its label: `beforeLabel` and `afterLabel`, else "Before" and "After", 1 to 24 characters. A label
  covers no part of a picture.
- **FR-051.** With `elementId`, the element MUST show at `beforeMarker` too, else `element_unavailable`. Its area at that marker is one of the needed
  areas of FR-024. The change to and from the comparison is a cut.

### H. Branded cards

- **FR-052.** The application MUST ship one template, `krate-audio`: the logo (`docs/assets/logo-512.png`, copied into the template's folder), the
  colours of the background, the text and one accent line, and the length of the entrance. The opening card shows the logo above the title; the
  closing card shows it above the closing lines. The accent line grows in 400 ms.
- **FR-053.** A project chooses it with the optional member `"template": "krate-audio"` in `render-configuration.json`. Without it the cards stay
  as they are. Card lengths and closing lines keep their settings; a card of length 0 stays away. An unknown template is refused with
  the list of the shipped ones.
- **FR-054.** A template is data with a versioned schema. No source file under `src/` may name a plugin or a shipped template. The logo is a named, hashed input of
  the video, so a changed logo makes the video stale.
- **FR-055.** On an upright canvas the card uses the same parts, sized by the canvas's width. The thumbnail of P22 FR-061 shows no shot and no template.

### I. Rules for all parts

- **FR-056.** An assembly MUST describe every effect completely as data; the renderer decides nothing (P15 FR-019). The same project gives byte-equal
  assembly files (P15 FR-022).
- **FR-057.** Effects MUST NOT change the length of a video, a cue, a chapter, or a sample of its sound.
- **FR-058.** Without an active shot and without a template, the assembly, the subtitles and the manifest MUST be equal byte for byte to those of the
  code before this phase, for the default export, the preview and, with P22, every preset. The new inputs are recorded only when they are used. [DS12]
- **FR-059.** A shot at the very start or end of a segment MUST stay inside its segment. Section titles, subtitles and chapter marks stay where they are.
- **FR-072.** A shot without `toMarker` MUST cover all frozen picture that is added after the segment's content, the voice hold at the segment's
  end and the gap before the next segment: it ends at the first frame of the next segment, or at the end of the last segment. On that
  frozen picture the view MUST NOT change while the voice still speaks. So a closing movement (FR-035, FR-044) that would fall there
  starts no earlier than the end of the voice, takes the frames that remain up to 400 ms, and is a cut at the shot's end when none
  remain. [Q6]
- **FR-060.** The preview shows the same effects at its own size, except those of an area shot without a matching area (FR-031).
- **FR-061.** `GUIDE.md` MUST explain the shots, the template member, when a new recording is needed, and that Profundum or Seraphis must be
  rebuilt for the new highlight and the measuring styles. It MUST have a section on how to record at a larger editor zoom (`zoomSeed` of
  the run configuration) for a sharp zoom, and name the 2.5 times of FR-071.
- **FR-062.** The section "Highlighting" of the presentation contract gets two changes. The contract version stays, because the rules for style
  names and unknown styles stay.
  - A new paragraph: a plugin that wants area shots declares `measure_dark` and `measure_light`, what they draw, and that they are for the recorder.
  - The sentence "the host draws nothing over the captured screen" (`presentation-api.md:532-533`) is made exact: highlights are drawn only by the plugin,
    and nothing is drawn on the screen or into the recording. The finished video may carry labels and other emphasis as this phase describes.

  The implementer's guide MUST say the same about the two styles. Its list of what the helper does not serve names "a second highlight style"
  (`specs/krate-demo/contracts/presentation-implementers-guide.md:388-390`); that entry goes away.
- **FR-063.** The scripts of the lanes MUST have `node --test` cases with planted records, passing and failing ones.
- **FR-064.** No new dependency in `package.json` and no other outside tool than the FFmpeg that is already used.
- **FR-065.** Every changed C++ file MUST be free of compiler warnings, with the API on and off, and of clang-tidy findings. No `editor.uidesc` changes:
  highlights are views of the frame, not of the description.
- **FR-066.** If the code of P22 is not in the tree when this phase is built, everything holds for the 16:9 canvas, and the upright parts of FR-044,
  FR-048 and FR-055 with their criteria move to P22. The plan states which case applies.
- **FR-068.** These earlier rules change. The plan amends each row where it stands. For P15 and P22 the change holds
  only for the time of an active shot of the named kind; at all other times, and in every video without one, the old rule holds value for value.

  | Rule | Says today | From now on |
  |---|---|---|
  | P10 FR-055 | `--resume` compares the hash of the whole demo file | FR-067 |
  | P15 FR-023 | placement covers the whole recorded picture only | FR-033: computed places inside the picture are allowed |
  | P15 FR-029 (DS7) | the picture's place depends only on the sizes of the recording and the export | a zoom shows a part of the recording in the same place (FR-034); a strip and a comparison have their own places (FR-044, FR-048) |
  | P15 FR-066 (DS7), P22 FR-058 | no text covers the recorded picture | a callout may (FR-041) |
  | P22 FR-059 | a wide canvas keeps P15's layout | as for P15 FR-029 |
  | `presentation-api.md:532-533` | the host draws nothing over the captured screen | FR-062 |
  | R :2083, :1631 | highlights by the compositor | drawn by the plugin (Q3, FR-069) |

## Success criteria

Each criterion names its evidence. "Gate" is one of these. No criterion compares a digest of float samples.
- `npm test` (vitest, `tests/unit/`) and `npm run test:contracts` (`node --test`), in `apps/krate-demo`;
- `node --test "apps/krate-demo/contracts/presentation/*.test.mjs"`, which also holds the checks of the presentation contract's text;
- `node --test "specs/krate-demo-phase23/evidence/*.test.mjs"`: the lane scripts and this phase's source checks. They run in the build stage, not
  in CI, as in Phases 17 and 18;
- Catch2 through `node tools/run-gate.js --share 4`, in the tree with the API on, `build/krate-demo-probes`.

### In the gate: application

- **SC-001 Two versions.** All example and trial files of the repository validate with the same report as before the phase (0 differences).
  The same file with `schemaVersion` 2 is valid. Version 1 with a new member, and version 3, are refused by the rule of FR-013. `status` reads a project
  with a version 2 file and does not say "this build reads 1"; for version 3 it names both versions. [FR-013, FR-022]
- **SC-002 Schema of a shot.** `contracts/demo-file`: one valid fixture for each kind and one invalid fixture for each missing, extra or
  misplaced member, a `kind` that draws a highlight among the refused ones; every one is judged as expected. [FR-014, FR-015, FR-040, FR-050, FR-069]
- **SC-003 Rules.** Each new rule and each reused rule of FR-017 has an accepting and a refusing fixture under `tests/fixtures/demo-files/rules/`. The refusing one yields exactly
  that rule at the path of the shot. All pairs of kinds are tested for overlap; the allowed ones are exactly those of FR-018. For
  `shot_layout_changes` each layout action has a refusing fixture, among them `close` and `open` on a panel inside a zoom; `open` on a popup inside a
  zoom is accepted. For a file with all five kinds the report's text shows each shot under its segment with kind, element,
  start and end, and the report is valid by its unchanged schema. [FR-016 to FR-018, FR-020, FR-051]
- **SC-004 Measuring styles are hidden.** With a snapshot that declares both, `catalog.json` and the pack contain no name that begins with `measure_`, and a demo file
  that uses one is refused. [FR-019]
- **SC-005 No coordinate.** `no-coordinates.test.ts` finds exactly the 23 listed exceptions (the 14 of today and the nine of FR-023) and 0 other names,
  and each listed one still exists. The demo-file schema has 0 hits. Each name of the list, the four offset names included, is reported when it is
  planted. In a full run with area shots (fake host) no execution log, finding, event or console line contains the
  measured rectangle, and every host message is valid by its schema. [FR-023, FR-033]
- **SC-006 Finding an area.** On generated pairs of luma frames, 960 × 600, 1200 × 750 and 1920 × 1200, with noise of ± 4: for 20 rectangles, among
  them one at each edge, one of 8 px and one as large as the frame, the area is found exactly (0 px off on each side). A rounded corner over 2 %, a missing
  light picture, a second changed spot and a wrong size are refused, never answered with a number. [FR-027, FR-036]
- **SC-007 Measuring in a take** (scripted host). The operations are exactly those of FR-026 in that order; the first follows the content end, and
  the closing slate follows the last by at least the settle time. Three shots with two different pairs give two measurements. A segment
  without an area shot sends the same messages as before the phase. The log holds one time for the fixed part and one for each area. With an element as
  large as the editor, and so with frames of one colour, the take passes; the same take with one such frame in its content fails with
  `content_uniform`. [FR-024 to FR-026, FR-030]
- **SC-008 Failure and rollback.** A refused `highlight`, an unusable picture, an abort during the measuring, and a failing write of
  `element-areas.json`: each ends as FR-028 says, the previous artifacts are untouched, and after an abort the notes-off message has been sent and the presentation state reset. [FR-028, FR-029]
- **SC-009 Staleness and resume.** For each change of FR-032 `status` shows the recordings current and the video stale, and `run --resume` records 0
  segments although the file's hash is new. A shot with a new element makes `export` exit with
  1 and the message of FR-031 before FFmpeg is started, `status` names the same segment and element, and `run --resume` records exactly that segment. The command
  in the message is accepted by the command line's own parser when its placeholders are filled in. With the same unmeasured shot `preview`
  succeeds: it prints that same line, its assembly holds no effect for that shot and every effect of the others. A changed action (among them
  a changed highlight style), a changed run configuration,
  another plugin build and a log that cannot be read still make `--resume` record the segment. [FR-031, FR-032, FR-060, FR-067, FR-069]
- **SC-010 Unchanged output.** Before the first code change, the assemblies, subtitles and manifests of a named set of projects without
  shots are kept as text, with the hashes of generated sound files replaced. After the phase they are equal byte for byte. P22's own set is reused when it exists.
  [FR-058]
- **SC-011 View arithmetic.** For five editor sizes and elements in the middle, at each edge and as large as the editor: the view lies inside the
  recording, has the picture's proportions within 1 px, contains the element, and is at least 40 % wide. Two recordings of the same editor at zoom 100 % and 150 % (areas 1.5 times as
  large) give views that differ by at most 1 px after division by the zoom. For a view that covers 91 % of the recording the command prints the warning
  with the shot's name and the assembly shows the whole picture; at 89 % it zooms and prints nothing. A view with an enlargement of 2.6
  prints the warning of FR-071 with the shot's name, the enlargement and the advice, and the view is that of FR-034; at 2.4 nothing is
  printed. A view of 40 % of a 960 × 600 recording at 1080p (3.75 times) is not widened. [FR-034, FR-038, FR-071; R :1925]
- **SC-012 Callout places.** For the five sizes, both canvas shapes and 200 generated element places: the box is in the canvas, outside the
  bands, and or FR-042 applies with its warning. In every case, FR-042 included, box and line cover 0 pixels of the element, also for an
  element as large as the picture. [FR-039 to FR-043]
- **SC-013 Strips and panels.** For the same sizes and canvas shapes, picture and strip, or both pictures and labels, do not overlap each other or a band, and each
  picture keeps its proportions within 1 px. The strip's sound in the assembly is the segment's plugin sound alone: no voice file and no gain curve is
  among its inputs. The assembly's waveform strip has a window of 50 ms and no history. [FR-044, FR-045, FR-048, FR-050, FR-070]
- **SC-014 Same input, same assembly.** Two builds of a project with all six enhancements are byte-equal, and total frames, cues, chapters
  and sound plan equal those of the same project without shots. [FR-056, FR-057]
- **SC-015 Template.** The shipped template validates; an unknown name, another schema version and a missing logo are refused, naming the
  file. A changed logo makes `final-video` stale. `check:plugin-names` finds 0 names. That check knows no templates, so a test of its own reads the folder names
  under `branding/` and finds 0 of them as a string literal under `src/`, and exactly the one that it plants. [FR-052 to FR-054]
- **SC-016 Documents.** The existing document tests cover `FORMAT.md`, `AUTHORING.md` and `GUIDE.md`: every member, rule and limit of
  this phase is named, and every example in them validates. `GUIDE.md` has the section of FR-061, with `zoomSeed` and the 2.5 times. The exported catalog has `formatVersion` 2, equal to the highest version that the demo-file schema
  accepts; the catalog's contract test accepts 1 and 2 and refuses 3. The presentation contract's section "Highlighting" names both measuring styles
  and says who draws highlights, and the implementer's guide names both and no longer says that a second style is not served. [FR-012, FR-021, FR-061, FR-062]
- **SC-017 Checks.** `npm run typecheck`, `lint` and `check:no-ai` report 0 findings; `package.json` has no new dependency. Each lane script
  accepts a planted good record and refuses one planted bad record for each of its bars. [FR-063, FR-064]
- **SC-035 Shots at the edge of a segment.** For each kind one shot from the first frame of a segment and one to its last, with a neighbour segment on each side: in
  the assembly every effect starts and ends inside its segment, and section titles, cues and chapters are those of the project without shots. A shot without `toMarker` ends at the first frame of the next
  segment, or at the end of the last. [FR-059, FR-072]

### In the gate: plugins (Catch2)

- **SC-018 Highlight in the frame** (`profundum_tests`, `seraphis_tests`; `[presentation]` cases). In the editor rendered off screen, for three
  elements, the test sets the clock of `PresentationTestSeams` and runs one tick for each time.

  | Look | At 0 ms | At 150 ms | At 300 ms | At 600 ms |
  |---|---|---|---|---|
  | A | outside unchanged | outside darkened by more than 0 and less than 55 % | outside darkened by 55 % | as at 300 ms |
  | B | no halo | halo narrower than 12 units | halo 12 units wide, nothing changed beyond it | as at 300 ms |
  | C | frame 40 units larger on each side | nearer | nearer than at 150 ms | on the element |
  | D | tint 45 % | between 45 and 20 % | lower than at 150 ms | tint 20 % |

  - Darkening and tint are judged within 2 of 255 code values, places within 1 pixel.
  - Between 600 and 5000 ms not one pixel changes. After the clearing the frame equals the one before, within 2 code values.
  - In the final state at least 95 % of the pixels of the look's own frame, 3 units wide for A and 4 for B, C and D, differ from the picture without highlight by
    more than 60 code values.
  - **Before the choice of lane S23** the case runs for all four looks by name. **After it** the case runs for `demo_focus` and each look that was kept. Then
    the declared `highlightStyles` are exactly `demo_focus`, the kept looks and the two measuring styles, and a source check finds 0 string literals and
    enumerators with the name of another look under `plugins/shared/src/presentation/`.

  [FR-001 to FR-003, FR-006]
- **SC-019 Follows the zoom.** The conformance probe passes for every declared style at the five zoom steps and both content scales, with
  its present bars. Its negative cases include a second style that is reported wrongly and one that lies on the neighbour. [FR-004, FR-009]
- **SC-020 Measuring styles.** The light and the dark picture differ in the element's rectangle only: at least 98 % of its pixels cross both
  limits of FR-027, and outside it 0 pixels do. `profundum_tests` and `seraphis_tests` check it at the five zoom steps and the other content scales of the
  conformance probe (`presentation_conformance_highlight.h`, `kScaleSteps`). `krate_demo_fixture_tests` checks it at the fixture's one scale, because its
  editor has no zoom (`fixture_editor.h:3`). `schemaRevision` is one higher than at the start of the phase in each of the three. [FR-008, FR-010]
- **SC-021 Several, and above.** In every look that exists at that time: with two highlighted elements side by side, and with one inside the other, each element
  has its own frame by the 95 % bar of SC-018, leaving out pixels that both drawings cover. For look A, as long as it exists, both elements are also clear and every
  other sampled pixel is darkened once (within 2 code values). An open menu and a tooltip look the same with and without a highlight below them. A changed style
  is reported and drawn. [FR-005, FR-007]
- **SC-022 Clean end.** Resetting and clearing at 100 ms into the movement leave 0 highlight views in the frame, and ten further ticks ask for no redraw of
  the frame. Closing the editor at that moment leaves no view and no tick: the helper's tick count, read through `PresentationTestAccess`, no longer rises.
  The editor lifecycle cases pass. State bytes and all parameters are equal before and after. Lane A23 repeats these cases with AddressSanitizer. [FR-006]
- **SC-036 Clean C++.** All at the end of the build stage:
  - 0 compiler warnings (`tools/check-build-warnings.js`) in the log of a capped build in `build/krate-demo-probes`, made after the object folders of the
    changed targets were removed. For the build with the API off lane B23 does the same (SC-023).
  - 0 clang-tidy findings with more than 0 files analysed: `./tools/run-clang-tidy.ps1 -Target <shared|profundum|seraphis|krate-demo> -Base <phase base> -BuildDir
    build/windows-ninja -Jobs 4`, one target after the other.
  - `Profundum_ProcessAllocatesNothing` and `Seraphis_ProcessAllocatesNothing` pass. `lint-audio-thread-allocations.js` and `lint-presentation-api-guard.js` exit 0.
  - No `.uidesc` file is in the diff from the phase base.

  [FR-011, FR-065]

### With real FFmpeg (opt-in, `npm run test:assembly`, `tests/assembly-real/`)

The recordings are generated and have a coloured rectangle at a known place and a frame number in each frame. An agent may run this lane. It is in no
gate and not in CI, as in P15.

- **SC-024 One fixture for each enhancement of R :1924.** Decoded frames are measured with P15's bar of 8 of 255 code values.

  | Enhancement | Place | Time |
  |---|---|---|
  | Highlight | SC-018 and SC-019 (the plugin draws it) | SC-018 |
  | Zoom, crop | each edge of the rectangle within 2 px, in every frame of both movements and 10 frames at rest | first and last changed frame within 1 frame of the plan |
  | Callout | box and line end within 2 px; 0 changed pixels on the element | within 1 frame, fades included |
  | Waveform, spectrum | strip and picture within 2 px. A 1 kHz tone gives its highest column at 1 kHz ± 5 % of the width. The loudest moment fills 90 % ± 2 % of the strip's height. A voice over the tone, which also lowers the plugin's sound, leaves the strip unchanged within 8 code values. A silent plugin sound draws 0 columns and the command exits with 0 | a tone burst appears and ends within 70 ms; every frame more than 70 ms after it ends has 0 columns, in both kinds |
  | Comparison | both pictures and labels within 2 px; the left picture shows the frame number of the marker in every frame | within 1 frame |
  | Cards | logo and texts within 2 px | the line is complete after 400 ms ± 1 frame |

  [FR-034 to FR-052, FR-070]
- **SC-025 No jitter.** During a `move` the measured left and right edges never go back by more than 0.5 px. [FR-036]
- **SC-026 With added time.** A 2000 ms hold inside a zoom at rest, inside a zoom's movement, at the start of a callout and inside a comparison. On the last
  frame before the hold, on every held frame and on the first frame after it, each edge of the rectangle is within 2 px of the place computed for that
  frame of the video; a movement that runs over the hold keeps its planned place in each frame. The callout and the comparison appear and
  end within 1 frame of the moment that FR-016 gives. A second render has a zoom from the first and one to the last frame of a segment: no frame of the
  neighbour segments differs from the video without shots by more than 8 code values. A third render has a `zoom` with `move` and a
  `waveform`, both without `toMarker`, on a segment with a voice hold at its end and a gap: the effect stays up to the first frame of the
  next segment, and no frame of the frozen picture on which the voice speaks changes the view. With a voice that ends less than 400 ms
  before the boundary the closing movement is shortened, and with one that ends at it the change is a cut. [FR-016, FR-037, FR-059, FR-072]
- **SC-027 Sound and length.** The video with all effects has the same number of frames as the one without, and its decoded sound differs by less than -80 dBFS. [FR-057]
- **SC-028 Preview and shapes.** The table of SC-024 also holds for the preview, scaled, and for one upright and one square canvas (FR-066). [FR-055, FR-060]

### In lanes

- **SC-029 The user chooses the highlight** (lane S23). Four clips of a changing control and four still pictures from one real recording of Profundum, one for each
  look, plus today's frame for comparison. The user's choice is in the record. After the final build the user sees the
  chosen look again in the video of lane R23 and says that the changed control is easy to find: yes (the first question of SC-030, in
  `<records>/lane-r23/`). [FR-001, FR-002]
- **SC-037 The measuring works on a real recording** (lane M23). It passes before the second half of the build starts, because parts C, D, E and G depend on it. The
  script gives the measuring a list of elements itself, so neither shots nor the assembly need to exist. On the real recorder and Profundum, at editor zoom 100 %
  and 150 %, for at least five elements, among them one at the editor's edge, one small control and one section:
  - every area is accepted by FR-027;
  - at 100 % each area equals its reference rectangle exactly (the script picks elements whose edges lie on whole design units), and at 150 % it is 1.5 times as
    large, each side within 1 px;
  - the fixed part of the measuring takes at most 1000 ms with up to four layout actions, and each area at most 500 ms, by the times of FR-030;
  - the take passes all its other checks.

  [FR-008, FR-025 to FR-028, FR-030]
- **SC-030 Real recording with every effect** (lane R23). The new Profundum example is recorded at editor zoom 100 % and again at
  150 % (`zoomSeed` of the run configuration). In both videos the script checks each zoom at rest and each callout.
  - **Where the element must be:** the script computes it with the formula of FR-034 from the reference rectangle. It reads neither `element-areas.json` nor the assembly for that, so
    a wrong measurement cannot confirm itself. For an element near an edge of the editor this is not the centre of the picture.
  - **Where it is:** the script cuts the element out of the recorded frame at the reference rectangle, enlarges it, and searches the same frame of the
    video for it, up to 20 px and 3 % in size away. It counts as found at a normalised correlation of at least 0.95.
  - **Bar:** each edge is within 2 px. For an edge that does not lie on a whole recorded pixel, half a recorded pixel times the enlargement
    is added. That happens at 150 % only and makes at most 3.25 px.
  - **Callout:** the pixels that differ from a render of the same assembly without the callout are its box and its line. The end of the line lies on the edge of the
    expected place within the same bar.
  - **Counter-check:** a render from a copy of the assembly with the view moved by 10 recorded pixels is refused by the same check.
  - **The user** watches the first video and answers yes to: Is the control that is being changed easy to find? Does each zoom show what the voice talks about?
    Do the labels point to the right control? Is the text easy to read? Does nothing important lie under a label? Do the cards look right?

  [FR-002, FR-024 to FR-055; R :1925]
- **SC-031 Speed.** In lane P23, alone on the machine: a generated project of at least 60 s with a zoom over half of its length and one of each other kind exports
  in at most 100 % of its length and previews in at most 25 %, the bars of P15 SC-023. In lane R23: every take keeps the two time bars of SC-037 for the
  measuring. [FR-026, FR-030, FR-036]
- **SC-032 pluginval** at strictness 5 passes for the presentation bundles of Profundum and Seraphis (lane B23). [the repository's rule for plugin changes]
- **SC-023 Nothing changes in a published plugin** (lane B23, in a tree of its own with the API off). [FR-011]
  - `profundum_tests`, `seraphis_tests` and `shared_tests` build with 0 warnings, and the cases that the change reaches pass: `node tools/run-gate.js --base <phase
    base> --share 4 --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]~[.]'`. The log shows that both `ProcessAllocatesNothing` cases ran.
  - `node tools/check-presentation-absent.js` exits 0 on both OFF bundles, and 1 on both ON bundles, which shows that it can find something.
  - `Profundum_BlockRate_ReferenceFingerprint` and `Seraphis_BlockRate_ReferenceFingerprint` run by name in both trees, and
    `node tools/compare-block-rate-fingerprints.js <off.csv> <on.csv>` exits 0 for each plugin.
- **SC-038 No memory error** (lane A23). The `[presentation][lifecycle]` cases and the cases of SC-018 to SC-022 pass in `build-asan` for `profundum_tests`, `seraphis_tests` and
  `krate_demo_fixture_tests`, with 0 reports. [FR-006]
- **SC-033 An author can use it** (lane T23; an addition beyond the roadmap, Q8). The phase does not count as done without it. An outside LLM that has only the pack and the manual writes a valid version 2 file with a
  zoom, a callout and one of the other kinds, after at most five paste-backs. `trial.mjs --check` judges it: the file is version 2 and
  valid, it holds the three kinds, and the rounds are counted. It contains no coordinate: the schema has none. [FR-012, FR-021]

### In CI

- **SC-034.** On the roadmap's one pull request `demo-ci.yml` is green: `orchestrator-windows` runs SC-001 to SC-017 and SC-035, without the cases of the lane scripts;
  `native-windows` runs SC-018 to SC-022, without AddressSanitizer, its warning check and its presentation bundle check. Until then the row is PENDING-CI.

## Lanes that need the user or the main loop

No agent of the build stage runs any of them, and none is in a gate. Each is a script under `specs/krate-demo-phase23/evidence/` with an entry in
`evidence/lanes.md`. Scratch: `F:/tmp/krate-demo-phase23/`. `<records>` is `specs/krate-demo-phase23/evidence/records`. All in the order below.

| Lane | Who | What the user does first | What is run | Record |
|---|---|---|---|---|
| B23 first, build | main loop | Closes every host that has Profundum or Seraphis loaded | `lane-b23.mjs first`: builds host, fixture and both plugin bundles in the ON tree `build/krate-demo-probes`, then `metadata` | `<records>/lane-b23-first/` |
| S23, choice of the highlight | main loop on the user's desktop, then **user** | Unlocks the desktop, turns notifications off, leaves mouse and keyboard alone. Then watches five short clips and chooses | `lane-s23.mjs record`, then `choose` | `<records>/lane-s23/` (stills, answer; the clips stay in the scratch folder) |
| M23, first real measuring | main loop on the user's desktop, in the same session as S23 | Nothing more | `lane-m23.mjs` (SC-037): writes the reference rectangles through the hidden test case, records both zoom steps, compares | `<records>/lane-m23/result.json` |
| A23, memory check | main loop | Nothing | `lane-a23-asan.mjs` (SC-038): a capped build in `build-asan`, then the cases through `run-gate.js`. Pattern: `specs/krate-demo-phase17/evidence/lane-a17-asan.mjs` | `<records>/lane-a23/` |
| B23 final, build and proofs | main loop | As for B23 first | `lane-b23.mjs final`: the ON bundles again; in the OFF tree `F:/tmp/krate-demo-phase23/off-tree` both plugin bundles and the three test programs; then SC-023, SC-032, `metadata` and `export-pack`. The OFF tree is deleted at the end. Pattern: `lane-b17-build.mjs` and `off-tree.mjs` of Phase 17 | `<records>/lane-b23/` |
| R23, real recording | main loop on the user's desktop, then **user** | As in S23, and supplies one AI-generated voice file for each narration entry, in a folder outside the repository. Watches the video afterwards | `lane-r23.mjs run --voices <folder>`, then `judge` | `<records>/lane-r23/` (measurements, times, answers) |
| P23, speed | main loop | Leaves the machine alone | `lane-p23-speed.mjs`: a generated project, no recording | `<records>/lane-p23/result.json` |
| T23, one trial (Q8) | **user** | Opens a new chat of an LLM of their choice and gives it only the pack, `manual.html` and the request that the script prints. Saves each whole reply to a file | `node specs/krate-demo-phase23/evidence/trial.mjs start`; for each reply `… trial.mjs round <record> <reply file>`; at the end `… trial.mjs --check <record>` | `specs/krate-demo/trials/<date>-profundum-phase23-<n>/` |
| CI | **user** | Opens the roadmap's one pull request | `demo-ci.yml` | a line in `<records>/ci.md` |

- **Install switches.** `VSTWORK_COPY_TO_VST3_FOLDER` and `VSTWORK_INSTALL_PRESETS` MUST be OFF in every tree in which a lane builds: `build/krate-demo-probes`, the
  OFF tree and `build-asan`. The script reads them from the tree's `CMakeCache.txt` before it builds anything and stops with exit 2 when one is ON; it
  reads them again after the build. Both are ON by default, so the script passes them when it configures the OFF tree, together with `KRATE_PRESENTATION_API=OFF`.
  `build/windows-x64-release` has them ON, so no lane builds there.
- **T23** uses no script of P16 or P22. P16's accepts only names with `phase16` (`specs/krate-demo-phase16/evidence/trial.mjs:50`), and P22's does not
  exist yet. `trial.mjs` reuses `countTrial` and `extractJsonBlock` of `specs/krate-demo-phase8/evidence/lane-common.mjs` and `runRound` of `lane-t8-trial.mjs`, unchanged. Its request
  is the one of `GUIDE.md` with the wish for a zoom, a callout and one further kind filled in. A valid file that lacks one of them does not pass; the next message is a
  fixed sentence that names what is missing, and it counts as a paste-back.
- The build stage stops twice. **First stop:** the four looks, the measuring styles, `src/capture/area.ts` and `src/engine/measure.ts` are built; then B23 first, S23
  and M23. A failed M23 stops the phase there. **Second stop:** everything is built and the unchosen looks are gone; then A23, B23 final, R23, P23, T23 and CI.
- **No lane for `tools/gen-screenshots.js`:** no published editor changes. **No CPU lane:** no plugin's `process()` changes.
- **Restarts:** a changed look restarts S23. A changed measuring restarts M23 and R23, a changed zoom or callout place R23. Changed C++ after
  the second stop restarts A23 and B23 final.

## Contracts

| Contract | Version | Change | Writer | Reader and version check |
|---|---|---|---|---|
| `contracts/demo-file/demo-file.schema.json` | 1 → **2**; 1 stays readable | the members of FR-014 and FR-015. `FORMAT.md` changes with it: the title, `schemaVersion` (:141), the rows of `shots` (:231-233), the example shot (:117), markers (:1358), the rule table (:1401) | the author | the validator, before the schema (`src/validator/gate.ts:59`, `:144`), and `status` (`src/cli/status.ts:29`, `:37-41`); both accept 1 and 2 |
| `contracts/validation-report/` | 1, stays | five more rule IDs | the validator | as today |
| `contracts/catalog/catalog.schema.json` | 1, stays | `formatVersion` accepts 1 and 2 (only 1 today, :21); new catalogs hold 2, and those already exported stay valid | `export-pack` | the author; the contract test |
| `contracts/assembly/element-areas.schema.json` | 1, **new** (`urn:krate-demo:element-areas:v1`) | segment, hash and size of the recording, areas by element and layout action | the engine | `preview`, `export`, `status`: the version first, then the schema |
| `contracts/assembly/assembly.schema.json` | 1, stays | optional members for the view of a piece, a second picture, a strip, a callout and a card's parts | `preview`, `export` | `readAssembly`; an older build refuses them, the schema is closed |
| `contracts/assembly/render-configuration.schema.json` | 1, stays | optional `template` | the user | `readRenderConfiguration` |
| `contracts/assembly/card-template.schema.json` | 1, **new** (`urn:krate-demo:card-template:v1`) | the files in `branding/` | this repository | `preview`, `export`, `status` |
| `contracts/project/project.schema.json` | 1, stays | the kind `element-areas` and the demo-file part `shots` (:20, :47) | the project manager | as today; an older build refuses a manifest that has them |
| `contracts/execution/execution-log.schema.json` | 1, stays | the optional member `measuring` (FR-030) and the reason `element_not_measured` (FR-028) | the engine | `readExecutionLog`, as today |
| `contracts/execution/run-record.schema.json` | 1, stays | the reason `element_not_measured`; `element-areas` among the kinds that a run can forget | the engine | `readRunRecord`, as today |
| `contracts/execution/run-event.schema.json` | 1, stays | `element-areas` among the kinds that a run can forget | the engine | `parseRunEvent`, as today |
| `specs/krate-demo/contracts/presentation-api.md` | stays | the paragraph and the sentence of FR-062 | the plugins | the conformance probe |

The host protocol, the capture record and the run configuration do not change. The execution log gets the optional member
`measuring` (FR-030) and the reason `element_not_measured` (FR-028); it gets no place.

## Safety

- **Plugins.** The gate loads no plugin bundle but the fixture, from the build tree. The plugin cases use the editors compiled into the test programs. The
  lanes load the plugins by their full path from `build/krate-demo-probes/VST3/Release/`, never from a system VST3 folder. Both install switches are OFF in every
  tree that a lane builds in, the OFF tree included, and the script checks it first ("Install switches" above).
- **Settings.** Tests of the editor zoom redirect the settings (`tests/test_helpers/scoped_settings_dir.h`). R23 sets the zoom in the
  redirected settings of the host session, so the user's remembered zoom is neither read nor written.
- **Files.** The engine writes areas only inside the project; exports write where P15 and P22 say. A template ID must be in the shipped list before it becomes part of a path. Tests use a temporary folder of their own.
- **Processes and notes.** Measuring starts after the last note has ended. An abort during it takes the engine's present path: notes off, presentation reset,
  recorder and host stopped, no process left.
- **What a test must never touch:** a system plug-in folder, `C:/ProgramData/Krate Audio`, the user's settings, voice folder or kept projects, the network.
- **Privacy.** No record names the user's folders. Stills in the repository show the plugin's window only.
- **Meaning, not position.** Authors name elements and markers. No input is injected anywhere.

## Edge cases

| Case | Result |
|---|---|
| Demo file invalid, or changed after validation | `run` refuses, as today |
| Version 1 file with shots | The shots are notes; no measuring |
| Unknown element, parameter, preset or pattern; ramp on a parameter that cannot be automated | The existing errors |
| Snapshot of a plugin build without the measuring styles | `shot_not_measurable` for area shots; all others work |
| Plugin without the Presentation API | `presentation_unavailable` for area shots; `waveform`, `spectrum`, and `comparison` without an element work |
| Element partly under an open panel, or in no single rectangle | `element_unavailable`, or the plugin's reason `panel_shape_not_served`: the take fails and names the shot |
| Element that reaches the edge of the editor | The view is moved inside the recording |
| Element as large as the editor | It is measured: the check for frames of one colour leaves the measuring out (FR-025). Zoom: warning of FR-038. Callout: FR-042 |
| A panel is closed or opened inside a zoom, with `close`, `open`, `collapse` or `expand` | `shot_layout_changes` |
| A menu or the preset browser is open during an area shot | Allowed. The video shows it as it was recorded, inside the view. It is not opened for the measuring, so the area is that of the element |
| Layout that depends on a parameter's value | The area is that of the values at the end of the content. Documented in `FORMAT.md` |
| Editor recorded at another zoom step or display scale | Measured again with the recording, so the emphasis follows |
| Something else lies over the plugin's window while measuring | The box is not filled, so the take fails; never a wrong place |
| Plugin crash or hang, or the editor closed, while measuring | As in the content: the attempt fails, nothing is promoted, the host is stopped |
| Recorder ended before the measuring | The take fails as today (`recorder_exited`) |
| Abort with a highlight on the screen | Presentation reset, as today |
| A recording replaced by hand | Its hash differs from the one in `element-areas.json`: the export refuses; the preview leaves those effects out and prints the line |
| Preview with an area shot that was never measured | Made without that effect, with the line that `export` would refuse with (FR-031) |
| No place for a callout that leaves its element free | No box, and the warning of FR-042 |
| Voice file missing or of the wrong length | As today; a hold inside a shot follows FR-016 and FR-037 |
| Shot over the whole segment | Allowed; the movements lie inside it |
| Highlight cleared or expired during its movement | It disappears at once |
| More highlights than the plugin allows | The existing rule `too_many_highlights`; measuring needs one at a time, after a reset |
| Other version of `element-areas.json`, a template, the assembly or the catalog | Refused with both version numbers |
| Mono plugin sound | One strip, as for stereo |

## Existing repo pieces

| File | Reuse or change |
|---|---|
| `plugins/shared/src/presentation/helper/presentation_overlays.h:27`, `.cpp:22`, `:41-60` | The highlight view gets the looks, the movement and the measuring fills |
| `…/presentation_service.cpp:24`, `:129-130`; `presentation_test_seams.h:30` | The 10 ms tick and the clock: reused for the movement and its tests |
| `…/presentation_editor.cpp:62`, `:96`, `:322-342` | `overlayRect` reused; `refreshHighlight` and `setHighlight` take the style |
| `…/presentation_view_state.h:25`, `.cpp:102`; `presentation_provider.cpp:243`; `presentation_element_table.cpp:16`, `:443`, `:451` | The style is stored, reported, compared and declared |
| `tests/test_helpers/presentation_conformance_highlight.h` | All declared styles; bars unchanged |
| `plugins/{profundum,seraphis}/tests/unit/presentation/presentation_highlight_test.cpp` | The outline's pixels are checked against the new look |
| `fixture-plugin/src/fixture_provider.cpp:311`, `:557`, `:694-702`, `fixture_overlays.h:41`, `.cpp:147`, `host/tests/test_double_plugin.cpp` | The measuring styles: declared, accepted, drawn. `fixture_overlays.h` calls itself frozen; this phase changes only how its highlight view draws |
| `plugins/{profundum,seraphis}/tests/unit/presentation/presentation_oracle.h` (`renderFrame`) | Reused for the pixel cases, the model for the fixture's own, and the source of the reference rectangles |
| `tests/unit/no-coordinates.test.ts` | Extended (FR-023) |
| `contracts/demo-file/demo-file.schema.json:18`, `:299` | `shots` and `$defs/shot` |
| `src/validator/rules.ts:6-28`, `:56-57`, `gate.ts:59`, `:144`, `types.ts:52`, `presentation-walk.ts`, `presentation-state.ts:20`, `semantic-host.ts:99`, `render-text.ts:43`, `limits.ts` | Rules, version, followed view, layout actions, style check, report text, limits |
| `src/cli/status.ts:29`, `:37-41` | Its own check of the demo file's version |
| `src/authoring/build-pack.ts:43-51`, `catalog.ts:64-82`, `contracts/catalog/catalog.schema.json:21` | Format version; styles without the measuring ones |
| `src/engine/segment.ts` (`#finishTake` :1100, `#resetPresentation` :1166, `#promote` :1217), `run.ts:523-554` | The measuring before `finish`, the promotion of the areas, the rule of `--resume` |
| `src/capture/verify.ts:443-446`, `types.ts:49` (`TakeContent`) | The check for frames of one colour leaves the measuring out |
| `src/engine/presentation.ts` | `issueAction` and `runInitialSteps` reused for the measuring |
| `src/capture/slate.ts`, `controller.ts` | How frames are read and judged; the late closing slate |
| `src/project/kinds.ts:5-32`, `:108`, `parts.ts` | One kind, one part, conditional inputs |
| `src/assembly/timeline.ts:26-39`, `build.ts`, `graph.ts`, `text.ts`, `constants.ts`, `configuration.ts`, `render.ts` | Placement reused; pieces with a view; filter graph; callout text; template |
| `src/cli/export.ts`, `preview.ts`, `status.ts`, `assembly-inputs.ts` | Read the areas and the template |
| `tests/assembly-real/` | Recordings, frame reading and frame numbers reused |
| `docs/assets/logo-512.png` | Copied into the template; 512 × 512 with transparency |
| `specs/krate-demo-phase17/evidence/` (`lane-a17-asan.mjs`, `lane-b17-build.mjs`, `off-tree.mjs`, `test-profile.mjs`), `specs/krate-demo-phase8/evidence/` (`lane-common.mjs`, `lane-t8-trial.mjs`) | Patterns and helpers of the lanes; unchanged |

## New components

| File | Purpose |
|---|---|
| `src/validator/semantic-shots.ts` | The rules of FR-017 and FR-018, and the list of needed areas. Pure |
| `src/engine/measure.ts` | The measuring steps of FR-026 |
| `src/capture/area.ts` | Finds the area in two pictures (FR-027). Pure |
| `src/assembly/shots.ts` | From shots, markers and areas to views, callouts, strips and panels. Pure |
| `src/assembly/areas.ts` | Reads `element-areas.json` and matches it to the recording |
| `branding/krate-audio/` | `template.json` and the logo |
| `contracts/assembly/element-areas.schema.json`, `card-template.schema.json` | See Contracts |
| `authoring/examples/<plugin>/walkthrough-emphasis.json` | The version 2 example of Profundum and of Seraphis |
| `plugins/profundum/tests/unit/presentation/` (a hidden case, `[.]` and a tag that the plan names) | Writes the reference rectangles of named elements to a folder that an environment variable names. For M23 and R23 only |
| `fixture-plugin/tests/` (a helper) | Renders the fixture's editor off screen for SC-020; its tests compare no pixels today |
| `specs/krate-demo-phase23/evidence/` | `lane-b23.mjs`, `lane-s23.mjs`, `lane-m23.mjs`, `lane-a23-asan.mjs`, `lane-r23.mjs`, `lane-p23-speed.mjs`, `trial.mjs`, their tests, the source checks, `lanes.md`, records |

## Review notes

- **Proposals, not rulings:** all sizes, colours, times and limits of FR-001, FR-017, FR-034, FR-039, FR-044 and FR-052, and the look of the cards. They are
  data or constants and can change without a change of design. So are the 50 ms of FR-070 and the 2.5 times of FR-071.
- **The branded cards are off by default** (FR-053), because P22 keeps the default export unchanged. A project turns them on with one line.
- **Beyond the roadmap:** the trial of SC-033 (Q8), and the new resume rule of FR-067. Without the second, every new label would make `run --resume` record the whole
  demonstration again. P14's review notes describe that behaviour and left it as it was. The time bars of SC-037 are proposals as well.
- **Earlier rules that change** are listed in FR-068. The plan amends those rows.
- **SC-030 no longer has a bar of 3 px.** FR-036 asks for 2 px, and 3 px had no reason. The bar is 2 px where the element's edges lie on whole recorded pixels. The addition at
  150 % is the half pixel that no recording can show, enlarged by the zoom.
- **Numbers are not in order everywhere** (FR-067, SC-023, SC-035 to SC-038): a number stays with its row when the row moves, and new rows got the next free one.
- **Speed is the main risk.** `perspective` alone took about 36 % of the video's length for 1440 × 900 in one measurement on a machine that
  was not isolated. If SC-031 fails, the plan may use a plain crop while the view rests, provided SC-024 and SC-025 still hold.
- **The measuring is the main unknown,** because no probe has done it with a real plugin and recorder. The plan should try it with the fixture plugin
  first, and lane M23 tries it with Profundum before anything is built on it.
