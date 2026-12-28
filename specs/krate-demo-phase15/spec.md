# Feature Specification: Krate Demo Phase 15: Video Assembly

**Spec slug:** `krate-demo-phase15`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 15 (lines 1584-1620: purpose :1588-1590, components :1592-1606,
measurable outcomes :1608-1615, "Does NOT" :1617-1618, "Needs from the user" :1620), in Part D (:1520). Decisions log S1
(no AI, :51-54), S2 (the application adds subtitles and titles and exports an MP4, :55-57), S4 (validation is the only
gate, :60-61), Q7 (one fixed format: 1920 × 1080, 60 fps, MP4 with H.264 and AAC at 48 kHz, :75-76), Q9 (the tool never
publishes, :80-82). Technology row "Audio / video processing" (:437), research row R17 (:474), Coverage Matrix rows §14
(:2247) and §19.4 (:2255), review note on canvas composition (:2320).
**Plan sections read in full** (`specs/ai_vst_demo_production_system_plan.md`): §12 to §12.3 (:694-744), §13 (:748-785),
§14 (:789-817), §15 (:821-838), §16 (:842-889), §19.4 and §19.5 (:956-976), §20 Audio/video capture (:1003-1007),
Milestones 5 to 7 (:1072-1096).
**Depends on:**
- Phase 4: the `narration-track`, `subtitles`, `assembly-config` and `final-video` kinds, their paths and inputs
  (`apps/krate-demo/src/project/kinds.ts:100-141`), and the staleness rules.
- Phase 9: the recording of each segment, its content range, and the measured latency
  (`apps/krate-demo/src/capture/types.ts:147-185`).
- Phase 10: the project lock, the exit codes and `readExecutionLog`.
- Phase 14: `NarrationImporter`, with `fit`, `buildNarrationTrack` and `readiness`
  (`apps/krate-demo/src/narration/index.ts:132-142`), and the four rules it leaves to this phase
  (`specs/krate-demo-phase14/spec.md` FR-034, FR-036, FR-048, FR-049).

Phases 11, 12 and 13 are not needed: a presentation action is already in the recorded picture.

**Probe results read:** `specs/krate-demo/probes/results.md` P1-15 (:456, FFmpeg as the recorder), P1-17 (:566, the audio /
video offset) and P3-09 (:950).
**Checked while writing this spec** (FFmpeg and ffprobe `9.1-full_build-www.gyan.dev`, development machine, 2026-12-25,
generated media only; 9.1 is the latest stable release on https://ffmpeg.org/download.html):

- **One render pass is enough.** Trimming, a held frame, scaling, padding, joining and drawing text in one filter graph
  gave exactly the planned 270 frames; video and audio were both 4.500000 s long. A 30-frame hold kept one frame value,
  and the next piece went on at the right source frame. The graph was read from a file with `-/filter_complex`
  (option loading: https://ffmpeg.org/ffmpeg-all.html).
- **The recording's colours need a conversion.** The recorder's MKV is BT.601, limited range, and carries no colour tag.
  Converted to BT.709 with `scale` and tagged with `setparams`, five test colours came back within 2 of 255 code values.
  Tagging alone shifted them by up to 24.
- **Loudness.** Measuring with `loudnorm`, one static gain and `alimiter` at 192 kHz, corrected at most twice, reached -14
  LUFS within 0.07 LU on a tone, bass bursts and noise. The true peak was -1.44 dBTP before AAC encoding and -1.23 after,
  with the limiter at -1.5. AAC moved the loudness by less than 0.3 LU. The limiter ran with
  `level=0:latency=1`; an impulse then stayed on its sample through both the limiter and an encode and decode. With the
  defaults of 9.1 it does not: `level` (auto level) raised a peak limited to 0.5 back to 1.0, and without `latency` the
  impulse came 239 samples late (https://ffmpeg.org/ffmpeg-filters.html#alimiter).
- **Chapters** written through an `ffmetadata` file came back in ffprobe at exact times, with `=`, `;`, `#`, `\` and `é` in
  the titles intact.
- **Literal text**, drawn by the `ass` filter (libass). With `\{`, `\}` and a U+2060 after each `\`, the texts `{\an8}`,
  `\N` and `<b>` were drawn as typed.
- **Text sizes.** The `ass` filter with Segoe UI at the sizes and line limits of DS14, drawn at 1920 × 1080 and 960 × 540
  from one file: 2 lines of 64 `W` drew x 110 to 1809 and y 17 to 75 inside the 90 px title band, and 2 lines of 64
  full-width CJK characters, taken from another Windows font, x 49 to 1870. The half-size picture had the same layout
  within 1 px.
- **Render time, measured alone** on 960 × 600 recordings: the 1080p60 output took 20 s for 63 s of video and 86 s for
  243 s. The preview size took 5 s, 20 s, and 56 s for 579 s of video in 48 segments.

**Status:** DRAFT. Specification only, no implementation. Krate Demo is a Windows application (user ruling 2026-12-15).
**Date:** 2026-12-25. Verified against `feat/krate-demo` at `c414cc3b4`.

---

## Overview

The project now holds one recording per segment, the user's voice files and the timeline that fits them together. This
phase turns them into the finished video. Nothing is generated: every picture frame is a recorded frame of the plugin or
plain text on a plain background.

It delivers five things:

1. **`krate-demo export`**: the final MP4, with an opening title, section titles, subtitles, chapter markers and a closing
   card.
2. **`krate-demo preview`**: a small, fast version of the same video that also works while voice files are missing.
3. **`render/assembly.json`**: every decision about the video as data. The renderer reads this file and nothing else.
4. **The mix**: voice and plugin audio at configured levels, the plugin audio lowered under speech from the known
   timeline, and a final loudness and peak limit.
5. **`media/subtitles.srt`** from the narration text.

## Clarifications

### Session 2026-12-25

The answers below are the recommended answers, applied under the user's blanket approval of 2026-12-25. The user did not
answer the questions one by one.

Phase 12 is being planned and built at the same time and changes the engine, the validator, the demo-file contract and the
CLI of `apps/krate-demo`. Code is therefore cited by symbol name beside the line, and this phase plans no change to those
areas beyond what it needs.

- Q: Where are section titles drawn? -> A: In bands of their own (DS7). A title band and a subtitle band are always kept
  free and no text covers the plugin. This replaces the wording of Phase 14's Q5 (titles over the picture or inside gaps),
  and the interface's doc comment that repeats it is corrected. [FR-066, FR-067, SC-010, SC-014, SC-021]
- Q: How do subtitles reach the viewer of the final MP4? -> A: Drawn into the picture by default, with a setting in
  `render-configuration.json` that leaves them out of the picture. `media/subtitles.srt` is written either way.
  [FR-039, FR-058, FR-059, FR-062, FR-068, SC-008, SC-028]
- Q: May the plugin audio stay lowered in a pause under 1000 ms between two narrations? -> A: Yes, the 1000 ms are a
  constant. [FR-045, SC-012]
- Q: Are -14 LUFS, a highest true peak of -1 dBTP and 12 dB of lowering under speech the right defaults? -> A: Yes, all
  three. [FR-044, FR-069, SC-012, SC-020, SC-029]
- Q: One gain per audio part or per voice file, and is the plugin part measured before or after lowering? -> A: One gain for
  the voice part and one for the plugin part, the plugin measured before lowering. [FR-046, SC-013]
- Q: Which encoder and quality does `export` use? -> A: Software encoding (libx264, and libx265 for `hevc`) at a fixed
  constant quality, CRF 18, with AAC at 256 kbit/s, both constants recorded in the assembly. The plan confirms the CRF
  against the speed bar of SC-023. [FR-020, FR-052, FR-070, SC-023, SC-030]
- Q: What does the closing card say when nothing is configured? -> A: The plugin's name and its vendor, both from the
  metadata snapshot. [FR-032, SC-029]
- Q: What happens when the recorded `render/assembly.json` has another `schemaVersion` or cannot be read? -> A: `export`
  computes it again and overwrites it; `status` reports `assembly-config` and `final-video` as `stale` with the
  reason. Only the renderer refuses a file of another version. [FR-021, FR-062, FR-071, SC-031]

---

## Scope and non-goals

In scope: the components of roadmap :1592-1606.

Out of scope:

- **Drawn highlights, zooms, callouts, branded templates, overlays, side-by-side views, thumbnails and other aspect
  ratios**: Phases 22 and 23 (:1617-1618).
- **The end-to-end regeneration path and the acceptance demonstration**: Phase 16. This phase supplies the commands.
- **Changing the voice or the timeline**: Phase 14 owns both. Speech is never cut, shortened or played faster.
- **Recording.** Neither command starts the host or a recorder.
- **Publishing or uploading** (Q9).
- **A demo-file schema change.** `title` and `segments[].title` already exist (`apps/krate-demo/authoring/FORMAT.md:134`,
  `:139`). `demo.json` stays at `schemaVersion` 1, and `FORMAT.md` does not change.
- **Any change to a plugin, the demo host, the host protocol or C++ code.**

## Terms

- **Demonstration timeline**: Phase 14's `NarrationFit`. It starts at 0. The first segment starts at its `startTimeMs`, which
  may be above 0 (`apps/krate-demo/authoring/FORMAT.md:144`, `apps/krate-demo/src/narration/fit.ts:109`).
- **Lead-in**: the time from 0 to the first segment's start. The fit has no item for it.
- **Video timeline**: the demonstration timeline shifted by the opening title's length, plus the closing card.
- **Piece**: a stretch of the output picture with one source: a card, a run of recorded frames, or one held frame.
- **Stem**: one of the two audio parts, voice or plugin.
- **Cue**: one subtitle on screen.
- **LUFS / LU**: programme loudness and its unit, as FFmpeg's `loudnorm` reports them. **dBTP**: true peak level.

---

## Decisions this spec makes (DS)

- **DS1, one tool (R17).** FFmpeg does all decoding, measuring, limiting, drawing and encoding. It is already required for
  recording and importing. No editing or rendering library is added: the checks above cover every operation this phase
  needs, and `package.json` keeps `ajv` as its only dependency. TypeScript computes the timeline, the gain curve and the
  mix itself, so the gate can test them without FFmpeg.

- **DS2, `assembly.json` is a pure function of the project.** It holds the pieces, texts, cues, chapters, stem positions,
  gain curve, targets, output format, the effective settings and the hash of every file it names. It holds no date,
  absolute path, tool version or measured value. The same project therefore gives the same bytes. Gains found by measuring
  are printed, not stored in it.

- **DS3, two commands.** `krate-demo preview <projectDir>` and `krate-demo export <projectDir>`, without options. Both need
  a current, valid validation report, as `import-voice` does (`apps/krate-demo/src/cli/narration-inputs.ts:90`).

- **DS4, a preview is not an artifact.** The twelve kinds are fixed, and a preview often has no usable narration track to
  record. Its files are `render/preview.mp4`, `render/preview-assembly.json` and `render/preview-narration.wav`. The
  manifest does not list them.

- **DS5, settings live in `render-configuration.json`** at the project root, following `run-configuration.json`
  (`apps/krate-demo/src/engine/run-configuration.ts:20`): optional, versioned, not an artifact kind. A missing file means
  the defaults of DS10. Every effective setting, defaults and the closing card's lines included, is written into the
  assembly, so the assembly alone explains the video. The manifest's input rules do not know this file, so `status`
  compares the effective settings with the recorded assembly itself (FR-062).

- **DS6, the output format is configurable; the application ships one preset.** `render-configuration.json` has an optional
  `output` member with a size, a frame rate and a codec, each from a closed list (FR-059). Without it, `export` uses Q7's
  format, the one preset shipped. This meets "configurable resolution, frame rate and codec" (:1598) and gives Phase 9's
  second canvas size, 2560 × 1440 (`specs/krate-demo-phase9/spec.md:62-64`), its place. The renderer reads the format from
  the assembly. The preview's format is fixed. Named presets per destination and other aspect ratios stay in Phase 22.

- **DS7, the canvas.** The export's size, one plain dark colour, in three bands: a title band of 1/12 of the height, a
  picture area of 10/12, and a subtitle band of 1/12. At 1920 × 1080 that is 90, 900 and 90 px. No text ever covers the
  plugin. Both bands are kept free in every video, whatever the settings leave out of them.
  - The scale is the largest multiple of 1/2 that fits the picture area. A recording too large for scale 1 is reduced by
    the exact factor that fits.
  - Profundum at 960 × 600 gives 1.5, so 1440 × 900. Recorded at a content scale of 1.5 it fits at scale 1 and is sharper.
  - The preview is the export's canvas made smaller: every position, length and font size is the export's times 540 / the
    export's height, with picture sizes and positions rounded to even pixels. The scale rule is not applied again.
    The preview's picture uses only rows 46 to 493 of 540, the even rows between the bands. [R1] If it would be higher than
    448 px, it is made smaller by one common factor and centred: Profundum at 960 × 600 is 716 × 448 at (122, 46). [R1]

- **DS8, titles and joins.** Segments follow each other with hard cuts. A crossfade would need extra picture time or
  overlapping audio. The section title appears in the title band and serves as the transition the roadmap names. It
  fades in over its first 200 ms and out over its last 200 ms, both constants. The two cards have their own time and no fade.

- **DS9, subtitles are drawn into the picture by default and always written as an SRT file.** Drawn text shows in every
  player. The SRT file is the `subtitles` artifact, and the user can upload it separately. A platform that shows the SRT
  file would show drawn subtitles twice, so the `drawSubtitles` setting leaves them out of the picture.

- **DS10, default values.** All of them are settings except the ramp times and the pause length, which are constants.

  | Setting | Default |
  |---|---|
  | Opening title / closing card / section title | 3000 / 4000 / 4000 ms |
  | Closing card lines | the plugin's name, then its vendor, from the metadata snapshot |
  | Subtitles drawn into the picture (`drawSubtitles`) | yes |
  | Voice level / plugin level, relative to the target | 0 dB / 0 dB |
  | Lowering of the plugin audio under speech | 12 dB |
  | Loudness target / highest true peak | -14 LUFS / -1 dBTP |
  | Output size, frame rate, codec | 1920 × 1080, 60 fps, `h264` (Q7) |
  | Ramp down before speech / ramp up after it (constants) | 200 / 500 ms |
  | Speech pauses that stay lowered (constant) | shorter than 1000 ms |

  The pause length narrows "plays at its full level in narration gaps" (:1612-1613), by the user's decision (Clarifications).
  The encoder settings are constants too (FR-070).

- **DS11, how the levels are set.** Each stem gets one gain for the whole video, which brings it to the target loudness plus
  its configured level. One gain per stem keeps the differences between segments and between voice files. The plugin stem
  is measured before it is lowered under speech, so the amount of speech does not change its gain. The mix then gets one
  more gain and a limiter.

- **DS12, the audio is finished before the picture is rendered.** It is mixed, limited, encoded and measured first, which
  takes seconds. The picture is then rendered once, and the finished audio stream is copied into the file.

- **DS13, loudness and clipping are treated differently.** A video whose peak is over the limit is never exported. A
  loudness that misses the target is a warning, because some material cannot reach it without audible limiting.

- **DS14, how text is drawn.** FFmpeg's `ass` filter (libass, https://ffmpeg.org/ffmpeg-filters.html#ass) draws all of it
  from one ASS file that the renderer writes from the assembly. The font is Segoe UI, which Windows includes
  (https://learn.microsoft.com/en-us/typography/font-list/segoe-ui). Font, sizes and finished lines are members of the
  assembly. Sizes are for a canvas 1080 px high and scale with its height. In libass the font size is the line height, and
  one em of Segoe UI is 0.75 of it.

  | Role | Font size | Longest line | Lines | Width at one em per character |
  |---|---|---|---|---|
  | Opening title | 96 | 24 characters | 6 | 1728 px |
  | Section title | 38 | 64 characters | 2 | 1824 px |
  | One closing card line | 56 | 40 characters | 2 | 1680 px |
  | Subtitle | 40 | 42 characters | 2 | 1260 px |

  The application has no glyph widths, so it counts one em per character. `W`, among the widest Latin letters, is 0.93 em,
  and full-width characters are 1 em. Every allowed length fits: 128 characters are at most 6 × 24 and 2 × 64, and 80 are
  2 × 40.

---

## Functional Requirements

### Commands

- **FR-001** `krate-demo preview <projectDir>` and `krate-demo export <projectDir>` MUST replace the two stubs. The stub
  list, its exit code 3 and the help text's "not implemented yet" lines go. [:1598, :1606]
- **FR-002** Both MUST refuse with exit 1, and name `krate-demo validate`, unless `demo.json` and its snapshot are current
  and the validation report is current and valid. [S4; plan §16]
- **FR-003** Both MUST use the project lock as `import-voice` does: a live or unreadable lock is exit 6 with the lock line, a
  stale lock is recovered, and the command removes only its own lock. [Phase 10 FR-053]
- **FR-004** `export` MUST ask the importer's `readiness`. If `exportRefusals` is not empty it MUST print each one, write
  nothing and exit 1. It adds no narration rule of its own. [Phase 14 FR-036]
- **FR-005** `preview` MUST run whenever `previewAllowed` is true and print the outstanding export refusals after the video's
  path. Otherwise it MUST name the segments without a recording, write nothing and exit 1. [Phase 14 FR-036]
- **FR-063** Before anything is written, both MUST require the manifest state `current` for the `execution-log`, the
  `screen-recording` and the `plugin-audio` of every segment. Otherwise they MUST name each segment, artifact and state and
  exit 1. `readiness` looks at the log only (`apps/krate-demo/src/narration/fit.ts:150`), so it does not see a recording that
  was changed or deleted. `export` MUST also refuse with exit 1, name the segment and the `run` command, and write nothing,
  when the manifest still holds an execution log of a segment that `demo.json` no longer has. [R3] `preview` is not refused
  for this. [R3] [cross-cutting: provenance]
- **FR-006** Neither command MAY start the host, a plugin or the recorder, or change `demo.json`, a recording, an execution
  log or a voice file. [plan §15, last paragraphs]
- **FR-007** If FFmpeg or ffprobe is missing, both MUST exit 1 with the install hint of `locateTools`
  (`apps/krate-demo/src/capture/ffmpeg-recorder.ts:62`), before writing anything. [:1620]
- **FR-008** Exit codes MUST follow Phase 10 FR-062: 0 done, 1 refused, 2 usage or a bad configuration file, 4 the render or
  its check failed, 5 stopped by the user, 6 lock held. A failed write is exit 4 for every file the two commands write, the
  track, the subtitles and the assembly included. [R5]
- **FR-009** Both MUST print progress while rendering, and at the end the path, duration, loudness, true peak, applied gains
  and FFmpeg version.

### Export steps

- **FR-010** `export` MUST bring the narration track up to date with `buildNarrationTrack`, which first forgets the recorded
  voices of narrations `demo.json` no longer has (their files stay in `voice/`, as with `import-voice`), write and record
  `media/subtitles.srt`, write and record `render/assembly.json`, render, check the result, and only then put
  `render/final-demo.mp4` in place and record it. [plan §16]
- **FR-011** `export` MUST compute the assembly on every call. If its bytes equal the recorded ones and the final video is
  current, it MUST print "up to date" and render nothing. [:1615]
- **FR-062** `krate-demo status` MUST compare the effective settings of now (the configuration file, the defaults, and the
  snapshot's plugin name and vendor) with those in the recorded assembly. If they differ, it MUST report `assembly-config`
  and `final-video` as `stale`, and `subtitles` too if the opening title's length differs, each with the name of the
  changed setting, and count them so. A recorded assembly of another version or one that cannot be read is handled by
  FR-071. If the configuration cannot be read, one line MUST say that this was not checked, as
  the narration's line does (`apps/krate-demo/src/cli/format-status.ts:14-16`). The comparison MUST be an operation of
  `src/assembly/`, so that Phase 16's stale check (:1651) can use it. [cross-cutting: provenance, :2140]
- **FR-012** Rendering MUST happen in a work folder inside the project. If rendering fails, is stopped, or its check fails,
  the previous final video MUST stay byte for byte as it was and the work folder MUST be removed. A work folder left by a
  dead process MUST be removed at the next start. [plan §18]
- **FR-013** The renderer MUST refuse a file whose hash differs from the one in the assembly, before rendering. The hashes
  MUST be checked again before the video is recorded. [plan §16]

### Preview

- **FR-014** `preview` MUST use the same timeline, texts, cues, chapters, mix rules and renderer as `export`. Only the size
  (960 × 540), the frame rate (30 fps), the codec (`h264`), the encoder settings and the narration source differ. Its
  placement MUST be the export's, made smaller as DS7 says. [:1606]
- **FR-015** For a segment whose voice is missing, stale or unusable, `preview` MUST show the subtitles over the estimated
  interval of the fit, without speech, and MUST NOT lower the plugin audio there. [Phase 14 FR-036]
- **FR-016** Holds longer than Phase 14's freeze limit MUST be shown at their full length in a preview. [Phase 14 Q2]
- **FR-017** `preview` MUST NOT write to the manifest or change any artifact. [DS4]
- **FR-018** `NarrationImporter` MUST offer an operation that writes the narration track to a given path without recording
  it. `buildNarrationTrack` and it MUST share one implementation. [DS4]

### Assembly configuration

- **FR-019** The compositor MUST be driven only by the assembly file: the renderer takes the project folder and the assembly,
  and reads no demo file, execution log, manifest or configuration file. [:1593]
- **FR-020** `urn:krate-demo:assembly:v1` MUST hold:
  - the output format: size, frame rate, video codec, quality (the CRF), audio codec, audio rate and audio bit rate;
  - the total duration in frames, and the colour of the background;
  - the pieces in order, each with its output frames, source file, source frames and placement;
  - the font and, per text, its role, size, position, finished lines, times and fades; the cues and the chapters;
  - the effective settings of DS5;
  - the stems with their positions, the gain curve, the levels and the loudness targets;
  - the project-relative path and SHA-256 of every file it names. [:1593-1600]
- **FR-021** The schema MUST be closed and `schemaVersion` checked before anything else is read. A file of another version
  MUST be refused by the renderer with both versions named. `export` and `status` follow FR-071 for the recorded
  assembly. [cross-cutting: versioned contracts]
- **FR-022** The same project and configuration MUST give byte-equal assembly files, with no value from DS2's exclusion list.
  [:1615]
- **FR-023** Placement in the assembly covers the whole recorded picture only. No member MAY name a control, a parameter or a
  position inside the plugin's editor. [semantic, never positional] Changed by Phase 23 FR-033 and FR-068: during an
  active shot the assembly may hold computed places inside the picture.

### Timeline and picture

- **FR-024** The picture, the voice, the plugin audio, the cues and the chapters MUST be shifted by one common amount: the
  opening title's length. [Phase 14 FR-049]
- **FR-025** Every boundary MUST be rounded to a frame from its absolute time, never by adding up rounded lengths, so that no
  drift builds up over the segments. [:1609]
- **FR-026** A segment's first source frame MUST be the frame nearest to the content's first sample on the recording's
  video timeline: `startSample × 1000 / sampleRate + latency.preRollOffsetMs`
  (`apps/krate-demo/src/capture/verify.ts:252-255`). Recorded time before and after the content, with its slates, MUST NOT
  appear. [:1605]
- **FR-027** A freeze hold MUST show the frame at its place in the content for its length, and the content MUST go on from
  there. The gap between two segments MUST show the previous segment's last frame. [Phase 14 FR-048]
- **FR-064** The lead-in MUST show the first segment's first content frame, held. Its plugin audio is silent, it belongs to
  the first segment's chapter, and the section title still appears at the segment's start.
- **FR-028** Before they call `readiness`, both commands MUST read the `schemaVersion` of each segment's execution log and
  of the capture record inside it. Another version MUST be refused with exit 1, the segment's ID and both versions. A log
  that cannot be read, or a record without a content range or a latency, MUST be refused with exit 1 and the segment's ID.
  Without this step `readiness` fails first, with a schema error that names no segment
  (`apps/krate-demo/src/engine/execution-log.ts:97-100`). [Phase 9]
- **FR-029** The picture MUST be placed by DS7's rule, centred, with one factor for both axes and even pixel sizes. The rule
  MUST depend only on the recording's size and the export's size. [:1603-1604] Changed by Phase 23 FR-034, FR-044 and
  FR-048: during a zoom the same place shows a part of the recording, and a strip and a comparison have their own places.
- **FR-030** The output MUST be converted to BT.709, limited range, and tagged so. [Q7; the colour check above]

### Titles, section titles and closing card

- **FR-031** The opening title MUST show the demo file's `title`, and each section title MUST show its segment's `title`.
  [:1601-1602]
- **FR-032** The closing card MUST show 1 to 4 configured lines of 1 to 80 characters each. When none are configured it
  MUST show two lines: the plugin's name, then its vendor, both from the metadata snapshot. [:1602]
- **FR-033** A section title MUST appear at its segment's start and stay for its configured length, or until the segment's
  end if that comes first. It MUST NOT lengthen the video. [DS8]
- **FR-034** Titles of any length the schema allows (128 characters) and closing lines of 80 characters MUST stay inside
  their band or card. The application MUST break the lines itself by DS14's limits, at word boundaries. It MUST split a
  word that is longer than a line. If breaking at words needs more lines than the role has, it MUST fill each line to its
  limit instead. The filter MUST NOT wrap any line itself.
- **FR-065** All drawn text MUST use DS14's filter, font and sizes, read from the assembly.
- **FR-035** All text MUST be drawn literally. No text may act as a style command, a filter option, a path or a shell
  argument. Titles, closing lines, the plugin's name and its vendor MUST first be cleaned as FR-036 cleans the narration. [R4]
  The assembly's schema MUST refuse a drawn line or a chapter title with a control character or a line break. [R4]
  [untrusted input]

### Subtitles

- **FR-036** Cues MUST be made only from the validated narration text. Runs of white space become one space, and control
  characters are removed. No other character changes, and no word is lost or reordered. [:1596-1597]
- **FR-037** A cue MUST have at most 2 lines of at most 42 characters. Breaks prefer a sentence end, then a word boundary.
- **FR-038** The first cue of a narration MUST start and the last MUST end with its interval in the fit. Inside, time MUST be
  shared in proportion to the characters, with no gap or overlap. [:1610]
- **FR-039** The SRT file and the drawn subtitles MUST come from the same cues. The SRT file MUST be UTF-8 without a byte
  order mark, and its times are on the video timeline. It MUST be written whether or not the subtitles are drawn (FR-068).
  [DS9]

### Chapters

- **FR-040** The MP4 MUST carry one chapter for the opening title, named after the demo file's `title`, one per segment,
  named after its `title`, and one for the closing card. They MUST cover the whole video without gaps; a gap between two
  segments belongs to the earlier one, and the lead-in to the first segment (FR-064). The closing card's chapter is named
  after its first line. [R4] If a title is empty after cleaning, nothing is drawn and the chapter is named after the segment's
  ID, or after `pluginId` for a card. [R4] [:1598, :1614]
- **FR-041** If the opening title or the closing card has length 0, its card and its chapter MUST be left out.

### Mix

- **FR-042** The plugin audio of a segment MUST be its recorded content range, placed at the segment's start and split at the
  same holds as the picture. It MUST be silent in freeze holds, gaps, the lead-in and both cards. [Phase 14 FR-048]
- **FR-043** The voice MUST be the narration track, shifted by FR-024 and otherwise unchanged in time. [:1609]
- **FR-044** The lowering of the plugin audio MUST be computed from the narration intervals of the fit whose source is a
  voice file, never from the audio. It MUST reach its full amount at the start of the speech and keep it to the end, with
  DS10's ramps outside the interval. [:1600]
- **FR-045** In a pause of 1000 ms or more between two narrations, the plugin audio MUST return to its full level. Shorter
  pauses stay lowered. The 1000 ms are a constant, not a setting: they leave the two ramps (700 ms) room to reach the full level. [:1595,
  narrowed as DS10 says; plan §14]
- **FR-046** Each stem and the mix MUST get their gains by DS11. The whole voice stem MUST get one gain, never one per voice
  file, and the whole plugin stem one gain. The plugin stem MUST be measured for its gain before the lowering of FR-044 is
  applied. A silent stem gets no gain. No stem is raised by more than
  24 dB; reaching that limit is a warning. The limiter MUST run without automatic level and with its delay compensated
  (`level=0:latency=1`), so that it neither raises the level nor moves the audio.
- **FR-047** The joins of the plugin audio (segment start and end, both sides of a hold) MUST have a fade of 5 ms, so that a
  cut makes no click. The voice gets no fade.
- **FR-048** Plugin audio at another rate than 48 kHz MUST be resampled by FFmpeg, and mono MUST go to both channels. A
  recording of another rate or channel count than its neighbour MUST be mixed all the same. [Q7]
- **FR-049** The encoded audio MUST be decoded and measured. If its true peak is above the limit, the limiter MUST be lowered
  by the excess and the audio encoded again, at most 3 times after the first encode (4 encodes in all). If it is still above,
  the command MUST fail with exit 4 and leave the previous video as it was. [:1612]
- **FR-050** If the measured loudness is more than 1 LU from the target, the command MUST print a warning with both numbers
  and finish. [DS13]

### Rendering and checking

- **FR-051** `export` MUST write an MP4 in the configured size, constant frame rate and codec, in yuv420p, with AAC stereo
  at 48 kHz, that starts playing before it is fully loaded. Without an `output` setting it MUST be 1920 × 1080, 60 fps and
  H.264. [Q7, :1598]
- **FR-052** The renderer MUST obey the format members of the assembly, not constants of its own, for size, frame rate,
  codec, quality and audio bit rate. The codec list of version 1 is `h264` and `hevc`. [:1598]
- **FR-053** Before a video is put in place it MUST be checked: streams, codecs, size, frame rate, frame count equal to the
  assembly's, both stream durations within one frame of it, the chapters, and a full decode without an error. A failed check
  is exit 4 with the measured and expected values. [:1611]
- **FR-054** FFmpeg MUST run without a shell, with input limited to local files, and with untrusted text only in files the
  application wrote. [safety]
- **FR-055** Ctrl-C MUST stop FFmpeg, clean up and end with exit 5. A render without progress for 60 s MUST be stopped and
  end with exit 4 and FFmpeg's last output lines.

### Interface, configuration, contracts and guards

- **FR-056** `VideoCompositor` in `src/assembly/index.ts` MUST become a real interface that builds the assembly and
  renders it. It MUST know the narration part only through the types of `src/narration/index.ts`. [plan §4]
- **FR-057** The compositor MUST run unchanged with Phase 14's fixture importer in place of the real one. [Phase 14 outcome
  :1577, left to this phase by `specs/krate-demo-phase14/spec.md`, review notes]
- **FR-058** `render-configuration.json` MUST follow `urn:krate-demo:render-configuration:v1`: closed, version checked first,
  every member but `schemaVersion` optional. A bad file is exit 2 with the member's pointer, before anything is written.
  [:1594, :1602, :1612]
- **FR-059** Its limits: cards 0 to 10000 ms; section titles 0 or 1000 to 10000 ms; levels -24 to +12 dB; lowering 0 to 40
  dB; target -30 to -9 LUFS; true peak -9 to -0.5 dBTP. `output` holds a size of 1280 × 720, 1920 × 1080 or 2560 × 1440, a
  frame rate of 30 or 60, and the codec `h264` or `hevc`; each may be left out and then has its default. `drawSubtitles`
  is a boolean. There is no member for the encoder, the quality, the audio bit rate or the pause length.
- **FR-060** Both schemas, their fixtures and one contract test MUST live in `contracts/assembly/`. The new glob MUST be
  added to `package.json`, `.github/workflows/demo-ci.yml` and `tools/hooks/guard-ci-gates.js:125-129`.
- **FR-061** The phase MUST add no npm dependency, no plugin name in the application, no AI and no network access. [S1]

### Rulings of 2026-12-25

- **FR-066** The title band and the subtitle band of DS7 MUST be kept free in every video and preview, also when a section
  title has length 0 or the subtitles are not drawn. No text MAY cover any part of the recorded picture: a section title is
  drawn only in the title band and a subtitle only in the subtitle band. This replaces Phase 14's Q5 wording "over the
  picture or inside gaps". [Clarifications Q1] Changed by Phase 23 FR-041: a callout, and no other text, may cover a part
  of the picture for the time of its shot.
- **FR-067** The doc comment of `NarrationImporter` (`apps/krate-demo/src/narration/index.ts:128-130`) MUST say that Phase 15
  draws section titles in a title band of their own, and no longer "over the picture or inside gaps". The sentence pinned by
  `apps/krate-demo/tests/unit/engine-narration-seam.test.ts:279` MUST change with it. [Clarifications Q1]
- **FR-068** Subtitles MUST be drawn into the picture by default. With `"drawSubtitles": false` in
  `render-configuration.json`, `export` and `preview` MUST draw no subtitle. The cues, the SRT file, the lowering, the
  canvas and every other text stay as they are. The effective value MUST be in the assembly. [Clarifications Q2]
- **FR-069** Without a configured value, the loudness target MUST be -14 LUFS, the highest true peak -1 dBTP and the
  lowering of the plugin audio under speech 12 dB. [Clarifications Q4]
- **FR-070** `export` MUST encode the video in software, with libx264 for `h264` and libx265 for `hevc`, at constant
  quality CRF 18, and the audio as AAC at 256 kbit/s. It MUST NOT use a hardware encoder. Both values are constants, not
  settings, and MUST be recorded in the assembly. The plan MUST confirm CRF 18 against the speed bar of SC-023; if it cannot
  meet the bar, the plan stops for a new ruling and neither value is changed without one. [Clarifications Q6]
- **FR-071** If the recorded `render/assembly.json` has another `schemaVersion` or cannot be read, `export` MUST compute
  the assembly again, overwrite the file and render, without refusing. `status` MUST report `assembly-config` and
  `final-video` as `stale` with the reason (both versions for another version), and change no file. Only the renderer
  refuses a file of another version (FR-021). [Clarifications Q8]

---

## Success Criteria

The gate below is `npx vitest run` in `apps/krate-demo`, with a fake tool runner and generated audio. The **opt-in lane**
is the new `npm run test:assembly`: real FFmpeg on generated recordings in a temporary folder, Phase 14's `test:narration`
being the model. It is agent-runnable and is not in the gate or CI: the implementer runs it red, then green, and the
compliance stage runs it again. It needs no user, desktop, plugin or timing.

Its synthetic recordings carry their frame number and known colours and have slates before and after the content. Each
segment's `preRollOffsetMs` is different, lies between -250 and -100 ms and is not a whole number of frames; real takes
had -112.9 to -211.8 ms (`specs/krate-demo-phase9/evidence/records/lane-c9/takes/`). The content's `startSample` and the
frames that show a slate agree with it by the formula of `apps/krate-demo/src/capture/verify.ts:242-255`.

**Slate check** (SC-016, SC-024): `findSlate` in mode `locate`, on each decoded frame cropped to the picture's rectangle
in the assembly. On the whole canvas it could miss a slate, since it searches only sizes from half the frame up
(`apps/krate-demo/src/capture/slate.ts:256-257`). Its positive control: in a copy of the assembly the first segment's
source frames start at the pre-roll slate, and the same check on that render finds at least 1 slate.

### Commands and assembly (gate)

- **SC-001 Commands.** `assembly-cli.test.ts`: each of these ends with the stated exit code and message, and with zero
  changed files in the project: no validation report (1), invalid report (1), live lock (6), FFmpeg missing (1), bad
  configuration (2), extra argument (2). A stale lock is recovered and the command ends with 0; an unreadable lock is exit
  6. No word of the help text says "not implemented", and no test pins a stub: not `cli.test.ts`, `interfaces.test.ts` or
  `metadata-cli.test.ts`. A successful run prints every item of FR-009. [FR-001, FR-002, FR-003, FR-007 to FR-009, FR-058]
- **SC-002 Readiness.** With one missing, one stale and one non-fitting narration, `export` prints exactly the lines of
  `exportRefusals`, exits 1 and changes 0 files. `preview` on the same project exits 0 and prints the same lines. With one
  recording missing, `preview` exits 1 and names that segment. With every log current, one MKV changed by a byte and another
  segment's WAV deleted, both commands exit 1, name both segments, artifacts and states, and change 0 files. With a segment
  removed from `demo.json` whose execution log is still recorded, `export` exits 1, names the segment and the `run` command,
  and changes 0 files, and `preview` exits 0. [R3] Once `run` has forgotten that log, `export` exits 0 although the
  removed segment's voice was still recorded. [FR-010] [FR-004, FR-005, FR-063]
- **SC-003 Same project, same bytes.** Two assemblies of one project, built in two processes from two copies of the project
  in different folders, are byte-equal. The file contains no absolute path and no date. Changing one title, one setting or
  one recording changes the bytes. [FR-020, FR-022]
- **SC-004 Steps and up to date.** After `export`, the track, the subtitles, the assembly and the video are all `current`,
  and the call log shows them written in FR-010's order. The second `export` in a row makes 0 render calls to the tool
  runner and leaves the video's hash unchanged. After a changed closing-card line there is exactly 1 render, and the
  hashes of all recordings, logs and voice files are unchanged. `status` before that second render reports the assembly
  and the video as `stale` and the subtitles as `current`. It reports all three as `stale` after a changed opening title
  length, and the assembly and the video after a changed vendor in the snapshot. A configuration file that only repeats
  the defaults changes no state. [FR-006, FR-010, FR-011, FR-062]
- **SC-005 Only the assembly.** The renderer produces the same FFmpeg inputs when `demo.json`, the logs, the manifest and the
  configuration file are deleted before it runs. In every recorded tool call, no shell is used, the inputs are limited to
  local files, and no argument contains a title, a narration text or a closing line. [FR-019, FR-054]
- **SC-006 Failures leave the old video.** For a render that exits non-zero, a failed check, a changed input, a stall and
  a stop, the previous video's hash is unchanged and no work folder remains. The exit codes are 4, 4, 1, 4 and 5. A full
  disk is covered by a write that fails. A failed write of the track, of the SRT file, of the assembly, of a file in the work
  folder and of the final rename is exit 4 each, the previous video's hash is unchanged and no work folder remains. [R5]
  A work folder planted as a dead process leaves it is gone after the next command.
  The stall limit runs on an injected clock: no stop at 59.9 s without progress, a stop at 60 s, and no real waiting. Run
  through both commands, an execution log or a capture record of version 2 is refused with exit 1, the segment's ID and
  both versions; one without a content range or a latency with exit 1 and the segment's ID. [FR-012, FR-013, FR-028,
  FR-055]
- **SC-007 Preview changes nothing.** `project.json` and every recorded artifact have the same hash before and after a
  preview, and `status` reports the same states. On one project with all voices current, the preview's assembly differs
  from the export's only in the format members, the frame numbers that follow from the frame rate, the placement, the text
  sizes and the track's path. Every length, position and text size of the preview is the export's times 540 / the export's
  height, within 1 pixel, except the picture of a recording that would be higher than 448 px, which has the size and place
  of DS7. [R1] A segment 5000 ms short of its narration shows a freeze of 5000 ms. [FR-014, FR-016 to FR-018]
- **SC-008 Contracts.** `node --test contracts/assembly/*.test.mjs`: every valid fixture passes, every invalid one fails
  with the named pointer, an unknown member and `schemaVersion` 2 are refused, and every limit of FR-059 is tested at and
  beyond its edge, and every listed `output` value passes while 1280 × 1024, 50 fps and `av1` fail.
  `contract-globs.test.ts` finds the new folder. [FR-021, FR-023, FR-058 to FR-060]

### Timeline, text and mix as data (gate)

- **SC-009 Timeline.** For 200 seeded random fits with gaps, holds, up to 64 segments and a first segment that starts at 0 to
  5000 ms, and for one fixed case with an opening title of 0 ms and a first segment at 2000 ms:
  - the pieces cover the video without a gap or overlap, and their sum equals the total;
  - every segment, hold, narration and chapter boundary is within half a frame of its exact time, also in the last segment;
  - the lead-in is one held piece of the first content frame, with silent plugin audio, inside the first segment's chapter;
  - every shift equals the opening title's length. [FR-024, FR-025, FR-027, FR-040, FR-041, FR-064]
- **SC-010 Canvas.** For the editor sizes 960 × 600, 1100 × 760, 1280 × 800, 940 × 608, 800 × 1035 and 1000 × 830, for
  1440 × 900 and for 3840 × 2160, the scale is that of DS7: 1.5, 1, 1, 1, 0.87 (rounded), 1, 1 and 0.42 (rounded). Width
  and height factors differ by less than one pixel, both sizes are even, and the picture stays in its area. With the
  output at 2560 × 1440, 960 × 600 gives 2 and 1100 × 760 gives 1.5; at 1280 × 720, 960 × 600 gives 1. In every case,
  also with section titles of length 0 and with `drawSubtitles` false, the picture's rectangle overlaps neither band.
  In the preview's canvas, for every size and output above, the picture's rectangle has even sizes and offsets and overlaps
  neither band. [R2] [FR-029, FR-066]
- **SC-011 Cues.** For 200 seeded random texts and for a 2000-character text, one with a 300-character word and one with
  no spaces: joining the cues gives the input text with its white space collapsed, no line is over 42 characters, no cue
  is over 2 lines, the first start and last end equal the interval, and the cues touch without overlapping. For 200 random
  titles of up to 128 characters and closing lines of up to 80, no text exceeds DS14's lines or line lengths, and no
  character is lost. In a preview without a voice file, the cues span the fit's estimated interval. [FR-015, FR-034,
  FR-036 to FR-038]
- **SC-012 Gain curve.** For the reference timeline and 200 random ones, the curve is computed without any audio:
  - it is at -12 dB from the first to the last sample of every voice interval;
  - it is at 0 dB from 500 ms after a voice until 200 ms before the next one, for every pause of at least 1000 ms;
  - it stays at -12 dB in shorter pauses, tested at 300 and 999 ms, and at 0 dB in a segment with only an estimate, where the
    voice stem is all 0. [FR-015, FR-044, FR-045]
- **SC-013 Mix.** Constant and impulse stems give, sample for sample within 1e-6:
  - plugin samples from the content range only, at the segment's start, with 0 in holds, gaps, the lead-in and cards;
  - voice samples at their place, unchanged but for one gain;
  - 5 ms fades at every plugin join, and at none of the voice's;
  - a mono recording in both channels;
  - two voice files whose levels differ by 6 dB still differ by 6 dB: one gain for the voice stem and one for the plugin
    stem;
  - the plugin audio handed to the loudness measurement is sample-equal with a lowering of 0 dB and of 40 dB, so the plugin
    gain is measured before lowering. [FR-042, FR-043, FR-046, FR-047; the mono half of FR-048]
- **SC-027 Peak and silence.** With scripted `loudnorm` results:
  - over the limit once, then under it: exactly 2 encodes, the second limiter value lower by the excess, exit 0;
  - always over it: exactly 4 encodes, exit 4, no picture render, the previous video's hash unchanged and no work folder;
  - a silent plugin stem, a preview without any voice, and both stems silent: every gain is finite, the silent stem gets
    none, and the exit code is 0; with both silent no loudness warning is printed. [FR-046, FR-049]
- **SC-014 Coupling.** The compositor builds the same assembly from the real importer and from the fixture importer returning
  the same fit. A source scan finds only type imports from `src/narration/index.ts` in `src/assembly/`.
  `engine-narration-seam.test.ts` pins the corrected sentence of the `NarrationImporter` doc comment, and the words
  "over the picture or inside gaps" are gone from it. [FR-056, FR-057, FR-067]
- **SC-015 Guards.** `npm run typecheck`, `npm run lint`, `npm run check:no-ai` and `npm run check:plugin-names` exit 0
  without a warning, and `package.json`'s dependencies are unchanged. [FR-061]

### Real FFmpeg (opt-in lane)

- **SC-016 Frames.** On a synthetic project of 3 segments with a lead-in of 500 ms, one gap and two holds, the frame
  number read from every decoded output frame equals the assembly's in at least 99 % of the frames and is never off by
  more than 1. The slate check finds 0 slates, and its positive control at least 1. Removing the latency correction makes
  the case fail. [FR-026, FR-027, FR-064]
- **SC-017 Synchronisation.** A click at the first sample of each voice file is found in the decoded MP4 within 16.7 ms of
  its planned time. The first drawn and the last drawn frame of each narration's subtitles are within one frame of its
  interval. The SRT times read by ffprobe equal the cues to 1 ms. In a second project the three recordings are 44.1 kHz
  stereo, 48 kHz mono and 96 kHz stereo, each with a click at a known content sample and a 1000 Hz tone: every click is
  within 16.7 ms of its planned time, every tone is 1000 Hz ± 1 Hz, and both channels carry it. [FR-024, FR-038, FR-039,
  FR-042, FR-043, FR-048]
- **SC-018 Export file.** ffprobe reports H.264, yuv420p, 1920 × 1080, 60/1 fps, bt709, AAC, 48000 Hz and 2 channels. The
  frame count is the assembly's, both durations are within 16.7 ms of it, and a full decode prints no error. The `moov`
  atom comes before `mdat`. The same project with 1280 × 720, 30 fps and `hevc` in `render-configuration.json` gives those
  values instead. A preview reports H.264, 960 × 540 and 30/1 fps. [FR-014, FR-030, FR-051 to FR-053, FR-058]
- **SC-019 Colour.** Red, green, blue, cyan and grey areas of the recording come back within 4 of 255 code values in the
  decoded output. [FR-030]
- **SC-020 Levels.** With tones as stems, the decoded MP4 is within 1 LU of the target with a true peak at or under -1 dBTP.
  The plugin tone's level under speech is 12 dB ± 0.5 dB below its level in the pauses. With a target of -20 LUFS the result
  is within 1 LU of that. Material that needs more than 24 dB prints the warning. An impulse that the
  limiter lowers stays on its sample in the limited audio before encoding, and that audio's sample peak is not above the
  limiter's value. [FR-044 to FR-046, FR-049, FR-050]
- **SC-021 Texts and chapters.** Chapter times are within 1 ms and titles are equal to the input, with `=`, `;`, `#`, `\`,
  `é` and `{\an8}` in them. In the gate, a title, a section title, a closing line and a narration with `\n`, `\r\n`, U+2028
  and `\nDialogue: 0,...` in them give exactly one `Dialogue` line per text, one `[CHAPTER]` per chapter and one SRT block
  per cue. [R4] A segment title of control characters only gives no text and the segment's ID as chapter title. [R4] In
  decoded frames a pixel equals the background if it is within 8 of 255 code values of it, and differs if it is further
  away. [R6] In the decoded frames:
  - Cards: every frame inside the opening title's and the closing card's time shows text and no recorded picture; the first
    frame after the opening title and the last before the closing card show the recorded picture.
  - Section titles: the title band differs from the background in every frame between the two fades, and equals it from
    one frame before the title's time and from one frame after it. A 4000 ms title on a 2000 ms segment ends with the
    segment, and the video's frame count is the same as without section titles.
  - Subtitles: the band differs from the background in every frame of a narration's cues, and equals it one frame before
    the first cue and one frame after the last. At each boundary between two cues it changes within one frame of the
    planned time.
  - A 128-character title of the letter W, as opening and as section title, has no drawn pixel outside its card or band, and
    its full text is in the drawn-text file.
  - Bands: in every frame that shows the recorded picture, the pixels inside the picture's rectangle show no drawn section
    title or subtitle. [FR-031 to FR-035, FR-040, FR-065, FR-066]
- **SC-022 Two renders.** Two renders of one assembly have equal ffprobe facts, frame counts and chapters. Their loudness
  differs by at most 0.1 LU, and each pair of frames has a PSNR of at least 45 dB. No file hash is compared. [:1615]

- **SC-028 Subtitles off (opt-in lane).** The project of SC-021 with `"drawSubtitles": false`: the subtitle band equals the
  background in every frame between the two cards, in the export and in the preview. The SRT file is byte-equal to the one
  of the default render, the section titles and the picture's rectangle are unchanged, and the assembly records
  `drawSubtitles` false. In the gate, `status` after that change reports `assembly-config` and `final-video` as
  `stale` and `subtitles` as `current`. In decoded frames a pixel equals the background if it is within 8 of 255 code values
  of it, and differs if it is further away. [R6] [FR-039, FR-062, FR-066, FR-068]

### Rulings (gate)

- **SC-029 Defaults.** Without a configuration file the assembly holds a target of -14 LUFS, a true peak of -1 dBTP, a
  lowering of 12 dB, `drawSubtitles` true, and two closing lines equal to the snapshot's plugin name and vendor, in that
  order. [FR-032, FR-068, FR-069]
- **SC-030 Encoder.** The recorded render call of an `export` names libx264 with CRF 18 and AAC at 256 kbit/s; with the
  codec `hevc` it names libx265 with CRF 18. No call names a hardware encoder. The assembly holds 18 and the audio bit
  rate 256000. A configuration file with a member for the quality or the bit rate is exit 2. [FR-020, FR-052, FR-058,
  FR-070]
- **SC-031 Old or broken assembly.** With the recorded `render/assembly.json` replaced by one of `schemaVersion` 2, and
  again by text that is not JSON: `status` reports `assembly-config` and `final-video` as `stale` with the reason
  and changes 0 files; `export` exits 0, overwrites the file and renders exactly once. The renderer given the version 2
  file refuses it and names both versions. [FR-021, FR-062, FR-071]

### Lanes and CI

- **SC-023 Speed (lane T15).** Measured alone on the development machine for a generated video of at least 60 s in Q7's
  format, a preview takes at most 25 % of the video's length and an export at most 100 %. It is not part of
  `npm run test:assembly`, because Vitest runs test files in parallel (https://vitest.dev/config/fileparallelism). Its own
  script renders one preview, then one export (at CRF 18 and AAC 256 kbit/s, FR-070), refuses to start on a busy machine as lane C14 does
  (`specs/krate-demo-phase14/evidence/lane-c14.mjs:315-316`), and records both times and ratios. [:1606, FR-070]

- **SC-024 The real demonstration (lane A15).** From real Profundum recordings and the user's voice files, `preview` and
  `export` exit 0. The final video passes FR-053's check with no warning, is within 1 LU of the target, and the
  slate check finds 0 slates, with its positive control at least 1. No recording, log or voice hash changes after the lane's
  first step. Every voice is within 16.7 ms of its timeline position, measured by cross-correlation:
  - each imported voice file is compared with the decoded MP4 audio, both as mono at 48 kHz, over lags of ±500 ms around its
    planned start; the lag of the highest normalised correlation is the error, and both numbers are recorded;
  - a highest correlation under 0.5 is a failed check, not a skipped one.

  Record: `specs/krate-demo-phase15/evidence/records/lane-a15/result.json`.
- **SC-025 The user has watched it (lane U15).** The user plays the preview and the final video and answers yes or no to
  each of six points, all of which must be yes: speech is understandable throughout; the plugin is clearly audible in the
  pauses; subtitles are readable and match the speech; titles are complete; no click or jump is heard or seen at a join;
  colours match the plugin. Record: `records/lane-u15/record.json`. A changed default is a ruling in this spec first.
- **SC-026 CI.** On the roadmap's pull request, `demo-ci.yml`, job `orchestrator-windows`, is green, and its contract test
  step lists `contracts/assembly`. PENDING-CI until the user opens that pull request.

---

## Lanes that need the user or the main loop

Scripts go to `specs/krate-demo-phase15/evidence/` with an entry in `evidence/lanes.md`, in Phase 10's form. No agent runs
any of them. `npm run test:assembly` (SC-016 to SC-022) is not a lane; agents run it.

| Lane | Who | What the user does first | What runs | Record |
|---|---|---|---|---|
| T15 | main loop | Nothing | `lane-t15-speed.mjs` (SC-023), alone on the machine; the only timing lane | `records/lane-t15/result.json`: both times and ratios |
| A15 | main loop | Phase 14's lanes U14 and C14 are done, and the voice files are still in their folder | Copies lane C14's voice-first project from `F:/tmp/krate-demo-phase14/lane-c14/` to a temporary folder. Restores the original voices there with `import-voice <copy> --from <folder>`, the folder being the one in `F:/tmp/krate-demo-phase14/u14-voice-folder.json`, and checks that the source hash in every `voice/<id>.json` equals lane U14's record; exit 2 if the folder or a hash does not match. Takes the hashes of SC-024, then runs `preview`, `export` twice, and the checks of SC-024 | `records/lane-a15/`: `assembly.json`, `result.json`, logs |
| U15 | user | Lane A15 has passed; the script prints the two video paths | The user watches both with sound. A script asks nothing: the user gives the six answers to the main loop, which writes them down | `records/lane-u15/record.json` |
| CI | user | Opens the roadmap's pull request | `demo-ci.yml` (SC-026) | the log lines in `compliance.md` |

The restoring step is needed because lane C14 ends by replacing the second segment's voice with a copy that is 1000 ms longer
(`specs/krate-demo-phase14/evidence/lane-c14.mjs:549-567`).

If lane C14's projects are gone, or a ruling after C14 changed how `run` records, the recordings have to be made again first.
That is a recording on the real desktop: the main loop runs it with the phase tree's binaries (`build/krate-demo-probes`,
system installs off) after the user has unlocked the desktop and turned notifications off, as for lane C14.

Records hold hashes, lengths and measured values. No video, recording or voice file enters the repository.

Not needed: a plugin bundle build, pluginval, `tools/gen-screenshots.js`, clang-tidy and the CPU lane, since no C++
changes; an authoring trial, since the demo-file format does not change.

---

## Contracts

| Name | Version | Change | Writer | Reader | Version checked in |
|---|---|---|---|---|---|
| `urn:krate-demo:assembly:v1` | 1 | new, `contracts/assembly/` | `preview`, `export` | the renderer; the up-to-date check | the assembly reader, before any other member; only the renderer refuses (FR-071) |
| `urn:krate-demo:render-configuration:v1` | 1 | new, `contracts/assembly/` | the user | `preview`, `export` | its reader, before any other member |
| `urn:krate-demo:capture-record:v1`, `urn:krate-demo:execution-log:v1` | 1 | none | engine | the assembly builder | `readExecutionLog` (`apps/krate-demo/src/engine/execution-log.ts:148`), FR-028 |
| Project manifest | 1 | none; `subtitles`, `assembly-config` and `final-video` are recorded for the first time. The effective settings are in the assembly, not in the manifest (FR-062) | project manager | `status` | unchanged |
| Demo file | 1 | none, and no `FORMAT.md` change | the author | validator | unchanged |

`media/subtitles.srt` is a plain SRT file and has no version.

---

## Safety

- **No plugin is loaded**, so no plugin folder, editor setting or host process is involved in either command, in the gate or
  in the opt-in lane. Lane A15 uses finished recordings. If they must be made again, Phase 10's rules apply: the plugin comes
  from the build tree by its path, with its settings redirected.
- **Files are written only inside the project**: `media/narration.wav`, `media/subtitles.srt`, `render/` and the manifest.
  Every one is written beside its target and renamed. Tests write only to temporary folders. No test touches a system
  plug-in folder, ProgramData or the user's settings.
- **The user's recordings and voice files are only read**, and lane A15 works on a copy.
- **Untrusted text** (titles, narration, closing lines) reaches FFmpeg only through files the application writes, escaped for
  their format. It is never part of a filter graph, a path or a command line (FR-054).
- **Untrusted paths.** The renderer accepts only project-relative paths that stay inside the project after links are
  resolved.
- **Stopping.** The only child processes are FFmpeg and ffprobe, and both are stopped on Ctrl-C, on a stall and on an error.
  If the application itself is killed, an orphaned FFmpeg can only finish a file in the work folder, which never becomes the
  final video.
- **No AI, no network, no publishing** (S1, Q9). The FFmpeg inputs are limited to local files.

---

## Edge cases

| Case | Behaviour |
|---|---|
| Demo file invalid, changed after validation, or its report stale | Exit 1, names `validate` (FR-002) |
| Unknown parameter, preset, pattern or element; ramp on a parameter that cannot be automated | Found by `validate`; neither command starts |
| Voice missing, stale or unusable | `export` refuses by name; `preview` uses subtitles without speech |
| Narration that does not fit | `export` refuses; `preview` shows the whole missing time as a freeze |
| Segment without a current recording, or with a changed or deleted recording or WAV | Both refuse and name it (FR-005, FR-063) |
| First segment starts after 0 | Its first content frame is held until it starts, without plugin audio (FR-064) |
| Failed take, plugin crash or hang, editor closed, recorder not running, notes left on after an abort | Such a take is never recorded as current (Phase 10), so it cannot reach the video |
| Recording, log or voice replaced while rendering | The second hash check stops the command (FR-013) |
| Configuration or capture record of another version | Refused, with both versions named |
| Recorded assembly of another version, or unreadable | `status` reports `assembly-config` and `final-video` as `stale` with the reason; `export` overwrites it; only the renderer refuses the file (FR-071) |
| `drawSubtitles` false | No drawn subtitle, the band stays empty, the SRT file is written (FR-066, FR-068) |
| `assembly.json` edited by hand | `export` computes it again and overwrites it; settings belong in `render-configuration.json` |
| Configuration file changed after an export | `status` reports the affected artifacts as stale (FR-062); `export` renders again |
| Segments of different size, sample rate or channel count | Each is scaled and resampled on its own (FR-029, FR-048) |
| Hold at the very start or end of a segment; hold shorter than one frame | One held piece; a hold that rounds to 0 frames has no piece, and the total still follows the absolute times |
| Segment shorter than its section title | The title ends with the segment |
| Silent plugin audio in the whole video, or no voice in a preview | That stem gets no gain; if both are silent, loudness is not judged |
| Title or narration with style commands, quotes, line breaks or `-->` | Drawn literally; line breaks become spaces, so a text cannot end an SRT cue early |
| Characters the font does not have | Windows supplies another font's glyph; without one a box is drawn. Not detected. A line made only of characters wider than one em could pass the edge of the canvas |
| Video open in a player during `export` | The rename is retried, then fails with exit 4 and names the file; the old video stays |
| Disk full | Exit 4 with FFmpeg's message; the work folder is removed |
| Run lock left by a dead process | Recovered, as `import-voice` does |

---

## Existing repo pieces

Paths without a prefix are under `apps/krate-demo/`.

| File | Lines | What it is | Reuse or change |
|---|---|---|---|
| `src/assembly/index.ts` | whole | `VideoCompositor`, a marker | Change: the interface (FR-056) |
| `src/cli/stubs.ts` | 4 | The last two stubs | Remove, with exit code 3 |
| `src/cli/{usage,run,help}.ts` | help 17-18 | Arguments, dispatch, help | Change |
| `src/cli/narration-inputs.ts` | 90 | `loadNarrationProject` | Reuse |
| `src/cli/import-voice.ts` | 43-56, 139-141, 192 | The lock pattern | Reuse the pattern |
| `src/engine/jobs.ts` | 160, 184-185, 196, 249 | The lock functions | Reuse; `lockHeldLine` gets two command names |
| `src/engine/execution-log.ts` | 148 | `readExecutionLog` | Reuse |
| `src/engine/run-configuration.ts` | 20-63 | A versioned project-root configuration file | Pattern for `render-configuration.json` |
| `src/project/kinds.ts` | 100-141 | The track, subtitle, assembly and video rows | Reuse unchanged |
| `src/project/{record,manifest}.ts` | record 420; manifest 265, 290 | `record`, `renameWithRetry`, `writeFileAtomic` | Reuse |
| `src/narration/index.ts` | 48-68, 128-142 | `NarrationFit`, `Readiness`, `NarrationImporter` | Change: one operation (FR-018); the doc comment at 128-131 says section titles are drawn "over the picture or inside gaps" and gets DS7's title band (FR-067) |
| `src/narration/fit.ts` | 109, 150 | `layOut` starts at the first `startTimeMs`; "recorded" looks at the log only | Unchanged; FR-063, FR-064 |
| `src/cli/status.ts`, `src/cli/format-status.ts` | 42-59; 14-58 | `status` and its text | Change (FR-062) |
| `src/narration/track.ts` | 35-64 | `trackParts`, `buildNarrationTrack` | Change: shared by the new operation |
| `src/narration/wav-writer.ts` | 10-65 | Float WAV header, binary atomic writer | Reuse |
| `src/capture/types.ts` | 143-185 | `CaptureRecord` with content, latency and markers | Reuse |
| `src/capture/ffmpeg-recorder.ts` | 62 | `locateTools` | Reuse |
| `src/capture/progress.ts` | 54 | `createProgressParser` | Reuse |
| `src/capture/seams.ts` | 14-24 | `ToolRunner`, `RecorderLauncher`; neither takes a working folder | Reuse `ToolRunner`; the render gets its own launcher |
| `src/capture/wav.ts` | 67 | `readWav`, 32-bit float WAV | Reuse |
| `src/capture/slate.ts` | 350 | `findSlate` | Reuse in tests |
| `src/metadata/types.ts` | 86, 102-109 | The snapshot's plugin name and vendor | Reuse |
| `tests/helpers/fixture-importer.ts`, `tests/unit/engine-narration-seam.test.ts` | seam 120-140, 265-283 | The fixture importer; the stand-in for this phase's compositor; the pinned doc comment | Reuse; the seam test gets the new member and the corrected sentence (279) |
| `tests/unit/{interfaces,cli,metadata-cli}.test.ts` | interfaces 38, 45; cli 17-18, 47-59, 102; metadata-cli 24, 127-134 | They pin the marker and the stubs | Change |
| `package.json`, `vitest.narration.config.ts` | scripts | Contract globs; model of an opt-in config | Change; pattern |
| `../../.github/workflows/demo-ci.yml`, `../../tools/hooks/guard-ci-gates.js` | hook 125-129 | Contract test globs | Change (FR-060) |
| `../../.gitattributes` | 46-56 | LF rules for files compared byte for byte | Change: the new fixture folder |

## New components

| Location | Purpose |
|---|---|
| `src/assembly/build.ts` | Fit, logs, titles and settings to the assembly; pure apart from reading its inputs |
| `src/assembly/cues.ts`, `text.ts` | Cues, line breaking, the SRT file and the drawn-text file |
| `src/assembly/mix.ts` | The gain curve and the sample-exact mix |
| `src/assembly/configuration.ts` | `render-configuration.json`, its defaults, and the comparison `status` uses (FR-062) |
| `src/assembly/render.ts`, `ffmpeg.ts` | The filter graph, loudness steps, encoding and checks; the only file of this part that starts a process is `ffmpeg.ts` |
| `src/cli/preview.ts`, `export.ts` | The two commands |
| `contracts/assembly/` | Two schemas, fixtures and the contract test |
| `tests/unit/assembly-*.test.ts` | The gate's cases |
| `tests/assembly-real/`, `vitest.assembly.config.ts` | The opt-in FFmpeg cases and their generated recordings |
| `specs/krate-demo-phase15/evidence/` | `lanes.md`, the lane scripts (the speed script included) and `records/` |

---

## Review notes

- **Subtitles inside a narration are only estimates.** Without speech recognition, which S1 rules out, the application knows
  when a voice file starts and ends, not when each word falls. "Within a stated tolerance of its audio" (:1610) is therefore
  one frame for the start and end of each narration. The cues between them follow the text's length.
- **The voice file's own silence counts as speech.** Phase 14 never trims it (Q6), so the plugin audio stays lowered through
  it. `import-voice` already warns above 500 ms.
- **Plugin level equal to voice level** sounds loud on paper, but 12 dB of lowering applies whenever someone speaks. In the
  pauses the demonstration is as loud as the speech was.
- **Deviation: pauses under 1000 ms stay lowered.** This narrows the outcome at roadmap :1612-1613 and plan §14 ("preserve
  clear audible examples when narration pauses"). It is a constant, not a setting, decided in the session of 2026-12-25.
- **Deviation: section titles have their own band.** Phase 14's Q5 and FR-049 say they are drawn "over the picture or inside
  gaps". The title band replaces both (FR-066, decided in the session of 2026-12-25): it costs no extra time either, covers no part of the plugin, and also works for a
  segment without a gap before it. The common shift, the other half of FR-049, is kept. The interface's doc comment and the
  test that pins its sentence change with it.
- **Output format.** Q7 fixes one format for the first video, and it stays the default and the only preset. The `output`
  setting exists because :1598 asks for a configurable size, frame rate and codec. All listed sizes are 16:9.
- **The lead-in is shown, not cut.** Phase 14's fit and narration track include it, so cutting it would make the picture and
  the track disagree about time 0. An author who does not want it lets the first segment start at 0.
- **`status` compares settings, not a file hash**, so a configuration file that only repeats the defaults changes nothing.
- **Lowering and gain never use the audio's content for timing.** Measuring only sets three constant gains.
- **Copying the finished audio into the video (DS12) was not tried in the checks above**, which encoded both in one pass.
  SC-017 and SC-018 would show a shift.
- **SC-027 to SC-031 and FR-062 to FR-071 stand outside the number order**, so that no other number changes.
- **99 % in SC-016** allows for a boundary that rounds the other way between the recording's time stamps and the output's.
  The second bar, never more than one frame, is the roadmap's.
- **After a failed `export`, `status` shows the old video as stale**, because the new assembly has already been recorded.
  That is correct: the old video no longer matches the project.
- **Phase 16 owns the outcome "`export` refuses a project whose report does not match".** The refusal itself comes from
  `loadNarrationProject` and works from this phase on.
- **No `--force`.** To render an unchanged project again, delete the video.
- **[R1], plan §12.1:** DS7 and SC-007. A 450 px picture from row 45 cannot be drawn in 4:2:0 video without touching a band.
- **[R2], plan §12.1:** SC-010 also checks the picture's rectangle in the preview's canvas.
- **[R3], plan §12.1:** FR-063 and SC-002. `export` refuses while a removed segment still has a recorded execution log.
- **[R4], plan §12.1:** FR-035, FR-040 and SC-021. Every drawn text and chapter title is cleaned, and an empty one has a rule.
- **[R5], plan §12.1:** FR-008 and SC-006. A failed write is exit 4 for every file the two commands write.
- **[R6], plan §12.1:** SC-021 and SC-028. The video is lossy, so "equals the background" has a limit of 8 of 255 code values.

