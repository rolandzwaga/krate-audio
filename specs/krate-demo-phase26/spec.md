# Feature Specification: Krate Demo Phase 26: Automated Quality Checks

**Spec slug:** `krate-demo-phase26`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 26 (:1980-2000). Decisions log: S1 (no AI inside), S2 (the voice is imported), S3 (the
application judges no claim), S4 (validation is the only gate, no approval records), Q7 (export format), Q9 (never publishes), Q12 (the real
window, recorded with FFmpeg). Research question R22 (:480). Coverage rows :2122 and :2265 (plan §9.3). Cross-cutting constraints from :2146.
**Plan sections read** (`specs/ai_vst_demo_production_system_plan.md`): §5.3, §9.3, §11, §13 to §16, §18, §19.3, §19.4, §20, §21 Milestone 7.
**Depends on:**
- Phase 16 (`specs/krate-demo-phase16/spec.md`, "P16"): the finished Profundum project and the acceptance chain. Through it: Phase 4 (manifest,
  staleness), Phase 7 (validator, "P7"), Phase 9 (capture), Phase 10 (engine, execution log, "P10"), Phase 12 (presentation), Phase 14 (narration),
  Phase 15 (assembly, "P15").
- Phase 22 (`specs/krate-demo-phase22/spec.md`, "P22") for part E only. It is planned, not built. See DS1.
- Phase 18 ("P18") for one lane only: the finished Seraphis project.

**Probe results read** (`specs/krate-demo/probes/results.md`): P1-08 (two runs null at 300 dB or more, :221), P1-15 (FFmpeg capture, :456), P1-17
(sound and picture, :566). No probe covers audible difference; the measurements below were made for this spec.

**Checked while writing** (2026-12-27)

| Tool | What was confirmed | Where |
|---|---|---|
| FFmpeg 9.1, the latest stable release (2026-11-20) and the installed build | `blackdetect` (`d`, `pic_th`, `pix_th`), `freezedetect` (`n` default 0.001 = -60 dB, `d` default 2 s; it logs and sets frame metadata), `silencedetect` (`n`, `d`; it logs), `loudnorm` with `print_format=json` and `stats_file`, `metadata` (`mode=print`, `file`) | https://ffmpeg.org/download.html; `ffmpeg -h filter=<name>` for each; reference https://ffmpeg.org/ffmpeg-filters.html, sections `loudnorm`, `silencedetect`, `blackdetect`, `freezedetect` |

No other outside tool or library is used. No package is added.

**Status:** DRAFT. Specification only, no implementation. Krate Demo is a Windows application (user ruling 2026-12-15).
**Date:** 2026-12-27. Verified against `feat/krate-demo` at `3d7a4f94e`. Paths without a root are under `apps/krate-demo/`.

---

## Overview

A demonstration video can be complete and still fail as a demonstration. The parameter moves, but nobody can hear it. The voice is late. A popup covers
the plugin at the end. Today only the user's review finds that. This phase adds one command that measures the finished project and writes a report:

1. `krate-demo check <projectDir>` measures the sound, the picture, the voice and the captions, and for each demonstrated feature how much the recording
   differs before and after its changes. It lists the review flags and the narration without a reference for the reviewer.
2. `krate-demo check <projectDir> --against <otherProjectDir>` also compares two runs of the same demonstration, or the same demonstration on
   two versions of a plugin.
3. A publishing preset can require a clean report. `export --preset` then refuses until there is one.

The command reads files. It starts no plugin, no host and no recorder, and it changes no recording, no voice file and no video.

## Clarifications

### Session 2026-12-27

These are the main loop's recommended answers, taken under the user's blanket approval of 2026-12-25 ("assume I use all your recommended answers"). They are **not** specific rulings of
the user, and the user can overrule each one. The bars (1.0 dB and twice the own variation, 5 s of silence, 10 s of still picture, 3 LU, 500 ms) and the severities stay proposals for the
user's review.

**User ruling of 2026-12-27 ("Keep it strict"):** a demonstration of only long, steady notes, whose sound has no place that can be measured, never gets a clean report. FR-050 stays as it is. The fix is a note
with a clear start.

- Q1. Does every required check that could not be done keep a report from being clean? -> Only when the demo file can repair it. A check that the plugin's own data cannot support is listed as `not_done` and is not required. [FR-008, FR-050, SC-011, SC-025]
- Q2. Which verdict does a change of 1.0 dB or more, but less than twice the own variation, get? -> `not_measured` with the new reason `own_variation_too_large`: the warning `feature_not_measured`, with the numbers. `no_difference` is kept for changes below 1.0 dB in both measures. The outcome follows Q1. [FR-023, FR-028, FR-029, FR-030, FR-050, SC-002, SC-003]
- Q3. May the third window of a held note reach outside the unchanged stretch, and what if the stretch is too short? -> It lies inside the baseline passage. When the full distance does not fit, the longest distance that fits is used and the variation is scaled up to the full distance; `too_short` only when two separate windows of 500 ms do not fit. [FR-025, FR-027, SC-003]
- Q4. Do warnings block, and is the comparison of two runs required? -> Neither. Warnings are listed and do not block; repeatability is optional, and `runs_differ` is a warning. [FR-033, FR-039, SC-009, SC-011, SC-025]
- Q5. Which of the five shipped presets set `requireCleanReport`? -> None. The gate exists and is one line of data per preset. [FR-038, FR-043, SC-011]
- Q6. When is part E built? -> Phase 22 is built first, then this phase in one build stage with both halves. The roadmap's table of edges gets "26 needs 22". [FR-051, SC-026]
- Q7. Is a popup or tooltip left open an error? -> Yes, a popup or tooltip still open at the end of a segment is an error; a highlight is a warning. [FR-019, SC-004]
- Q8. From what does the regression report compute the tone change, and what about an earlier report with other bars? -> The quality report stores for every segment the plugin level and the third-octave levels of its recording, and the regression report computes the tone measure from the two sets. An earlier report with another schema version or other bars is not compared: `not_done`, with the reason. [FR-006, FR-034, FR-035, FR-045, SC-010]
- Build order, given with the answers: Phases 25, 22, 23, 19 and 20 are planned and are built before this phase. Code is found by name, not by line, and the first task checks what those phases changed. [FR-049, FR-052, SC-026]

## Scope and non-goals

**In scope:** every component of roadmap :1986-1994.

**The application contains no AI:** no model call, no speech service, no MCP server. Every check is arithmetic over files of the project.

**Not in this phase:**
- Replacing the user's review of the video (roadmap :2000). A clean report says nothing about whether the video is good or its claims are true.
- Judging a claim, or comparing the narration with the manual (S3).
- An approval step or a stored acceptance (S4). The report is a measurement. Nobody signs it, and it holds no "accepted" member.
- Publishing or uploading (Q9).
- Repairing anything. The report names the place and the fix; the author or the user makes it.
- Checking the files in `publish/<id>/` again. P22 checks each when it makes it. This report is about the recordings and the default export.
- Shots, templates and waveform strips (Phase 23), new MIDI kinds (Phase 25), a graphical editor (Phase 24), audio input (Phase 20). FR-049 says what
  happens when one of them is in the tree.
- A change to the demo file, so `demo-file.schema.json`, `FORMAT.md` and `AUTHORING.md` stay as they are.
- A change to any plugin, the host, the fixture plugin or their tests. No C++ file changes.

## Terms

- **Finished project:** a project whose `final-video` and everything it is made of are `current`.
- **Change:** one `set_parameter` or `sweep_parameter` action of a segment, as the validator resolves it (`ResolvedTransition`,
  `src/validator/timeline.ts:34`): immediate, ramp or sweep.
- **Change group:** changes of one segment that overlap, or of which one starts less than 500 ms after the other ends (`simultaneousWindowMs`,
  `src/validator/limits.ts:12`). They are measured together, because the ear cannot separate them.
- **Demonstrated feature:** an entry of a segment's `featureIds`, with its `relatedParameterIds` from the snapshot, as in P7's
  `feature_not_demonstrated` (`src/validator/quality.ts:61`).
- **Baseline passage:** the recording from the end of the previous change group, or from the start of the content, up to the start of this one.
- **Changed passage:** from the end of the group to the start of the next one, or to the end of the content. For a sweep: the sweep itself.
- **Moves by:** the distance of the new value from the value before, for an immediate change and a ramp; the distance between `from` and `to` for a sweep.
- **Matched notes:** two notes with the same number and velocity, one in each passage.
- **Required check:** every check of parts B and C, except one that the plugin's own data cannot support (FR-050). The comparisons of part D are not required, because they need a second project or an earlier
  plugin version.
- **Outcome:** **clean** when every required check is `done` and none gave an error. **Not clean** when there is at least one error. **Incomplete** when there is
  no error, but at least one required check is `not_done`. See DS7.
- **Reference project:** the finished Profundum project of P16.

## What was measured for this spec

On the reference project (`lane-a16`, 2026-12-27, FFmpeg 9.1). **Tone** is the mean difference in dB over the third-octave bands that lie within 40 dB of
the loudest one. **Course** is the mean difference in dB of the 50 ms level windows. The scripts were temporary.

| Passages compared | Tone | Course |
|---|---|---|
| Nothing changed, same bar twice (three segments) | 0.12, 0.12, 0.14 | 0.10, 0.10, 0.05 |
| Nothing changed, only the first 4 or 6 notes of that bar | 0.53, 0.41 | 0.33, 0.10 |
| Nothing changed, **other notes** | 1.37, 2.59 | 0.34 |
| `anchor.level` 0.8 → 0, and 0 → 0.8 | 1.28, 1.26 | 1.25, 1.27 |
| `fold.amount` 0 → 0.8 | 7.13 | 2.63 |
| `macro.morph_position` 0 → 1, 1 → 0 | 22.65, 22.63 | 3.88 (1 → 0) |
| A value put back to where it was | 0.01, 0.03 | 0.01, 0.03 |

- **Other notes differ more than a real change does.** So a difference only counts between matched notes (DS4).
- **The cards are black for the default settings.** `blackdetect` with `pix_th=0.1` calls both cards black, because their background is `#141414`. With 0.05 it
  finds nothing in this video, and it still finds a really black picture at 0.03.
- **A still picture is normal.** `freezedetect` with its defaults finds five still intervals, up to 4 s long with the closing card, in a video the user
  accepted. So stillness alone is no fault (DS5).
- **A visible change is easy to see in the finished video.** Pixels whose luma differs by more than 8 within 500 ms: 19,936 to 86,706 after each of the six
  parameter changes, 0 at four quiet places. At two other places 599 and 6,379 pixels differed, for a reason not looked into.
- **The voice can be found in the mixed sound.** The best match of each voice file's first 3 s lies at 0.00 ms (correlation 0.93 to 0.98). The plugin's
  sound matches at 0.00 to -0.06 ms (0.19 to 0.41, under the voice).
- **How clear a match is,** measured again for the review with stretches of 3 s, one starting at each second. "Ratio" is the best correlation divided by the best
  one that lies more than one frame away. Voice: 0.92 to 0.94, ratio 3.2 to 6.8. Plugin, the clearest stretch of each of the four segments: 0.23 to 0.36 with
  ratio 2.27 to 3.40, all within 0.04 ms. An almost silent stretch matched 68 ms away from its place, with 0.01 and ratio 1.24. A repeating bass tone outside the
  voice matched with 1.00, but with ratio 1.00: a high correlation alone does not give a place.
- **All six changes stand out,** measured again with the method of FR-025 to FR-028 (matched notes; own variation inside the baseline passage):

  | Change | Tone | Course | Own tone | Own course |
  |---|---|---|---|---|
  | the_anchor, `fold.amount` 0 → 0.8 | 8.04 | 2.73 | 0.48 | 0.60 |
  | the_anchor, `anchor.level` 0.8 → 0 | 1.09 | 1.39 | 0.24 | 0.25 |
  | the_anchor, `anchor.level` 0 → 0.8 | 1.09 | 1.30 | 0.19 | 0.39 |
  | bass_morph, `macro.morph_position` 0 → 1 (ramp) | 22.73 | 4.34 | 0.12 | 0.30 |
  | bass_morph, `macro.morph_position` 1 → 0 | 22.73 | 4.12 | 0.05 | 0.03 |
  | bass_morph, `macro.morph_position` 0 → 1 | 22.62 | 4.09 | 0.70 | 0.67 |

  With the sound after `anchor.level` 0.8 → 0 replaced by the matched notes before it, both `anchor.level` changes measure 0.00 and 0.01 in tone, 0.00 and 0.26 in
  course.
- Loudness -14.05 LUFS, true peak -1.46 dBTP, no dropped and no doubled frame in four recordings.
- **All four segments end with a highlight on.** The user accepted the video (`specs/krate-demo-phase16/evidence/records/lane-u16-profundum/record.json`).

## Decisions this spec makes

- **DS1. One build after Phase 22.** A publishing preset exists only with P22. So Phase 22 is built first, and then this phase in one build stage with all parts, A to F (FR-051).
- **DS2. A command, not a step of `export`.** The first export must stay possible without a report, or no report could ever be made.
- **DS3. Before and after come from the recording that exists.** A second recording without the change would be a cleaner comparison. It would need the
  plugin again, and the roadmap asks for baseline against changed passage "of the recording" (:1988).
- **DS4. Like is compared with like.** Only matched notes, or one held note before and after the change. Where neither exists the report says "not measured"
  with the reason. It never says "heard" without a measurement.
- **DS5. A frozen picture is judged by what should have moved.** An error only where the demonstration changed something visible and the picture did not
  change. A long still picture alone is a warning.
- **DS6. A leftover highlight is a warning, a leftover popup or tooltip an error.** The reference project must pass (roadmap :1998), and each of its segments ends
  with a highlight. A popup covers the plugin, and one `close` action repairs it.
- **DS7. Clean means: everything required was checked, and no error was found.** A required check that was not done blocks like an error, with an outcome of its own
  (`incomplete`), because a gate that lets it pass would say more than was measured. So a feature whose difference could not be measured blocks too. A check is required when the demo file can repair it; one that the plugin's own data cannot support is listed and does not block (FR-050). Warnings, review flags
  and unreferenced narration are listed and block nothing: only the author can answer them, and an answer inside the application would be an approval record (S4).
  Repeatability and the comparison with an earlier version do not block, because they need something that a single project does not have.
- **DS8. Another run that differs is a warning.** The finished video is not wrong because a second run sounds different.
- **DS9. The report holds its measurements.** So a later version can be compared with it after the old recordings have been replaced: a rerun moves the new
  recording over the old one and deletes the old one (`src/engine/segment.ts:1239-1283`). One earlier report is kept, by P22's rule for the previous snapshot
  (P22 FR-028): it is replaced only when the plugin **version** changes, not for another build of the same version.
- **DS10. A regression report judges nothing.** Two versions of a plugin may sound different on purpose. It lists what became worse first.
- **DS11. The bars are constants of the application,** in one table, printed in the report. They are no setting: a project that could lower its own bar would
  make "clean" meaningless.
- **DS12. Some errors are a second line of defence.** Earlier phases already refuse a clipped take, a take with too many dropped frames, a video over the peak limit and a
  video that fails its own check. `check` tests them again, because the report states them and must not repeat what another command believed. No command of this application
  produces a finished project with such a fault. FR-011 names them, and says how the tests make them.

---

## Functional requirements

### Part A: the command and the report

- **FR-001.** `krate-demo check <projectDir> [--against <otherProjectDir>]` MUST exist, with its usage line, its line in `--help` and a section in `GUIDE.md`.
  [roadmap :1987]
- **FR-002.** It MUST write `quality/quality-report.json` and print the same report as text. Exit codes, as those of `export`
  (`src/cli/assembly-inputs.ts:67`): 0 clean; 1 the outcome is `not_clean` or `incomplete`, or the project is refused; 2 wrong command line or unusable configuration file; 4 a tool or a
  write failed; 5 stopped; 6 another command holds the project. The last line tells the meanings of 1 apart:
  `clean: ...`, `not clean: <n> errors ...`, `incomplete: <n> required checks not done ...` or `not checked: ...`. [roadmap :1987, :1994]
- **FR-003.** It MUST refuse a project that is not finished, naming each reason and the command that repairs it, as `export` does. That covers a missing,
  modified or stale video, recording, log, narration track, caption file or validation report, a log whose outcome is not `completed`, and changed render settings (`staleArtifacts`,
  `src/assembly/configuration.ts:79`). It then writes nothing. [roadmap :1987 "a finished project"]
- **FR-004.** It MUST take the project lock like `export`, and release it at every end. It MUST NOT start the host, load a plugin, start a recorder, open a
  window or play a sound. FFmpeg and ffprobe are the only programs it starts, one at a time, only on files of the two projects. [Safety]
- **FR-005.** Both reports MUST be recorded artifacts, of the kinds `quality-report` and `regression-report`. The inputs of the first are the validation report, the narration track, the
  captions, the assembly, the final video, and all execution logs, plugin recordings and screen recordings. The input of the second is the quality report; the earlier report it was compared
  with is named in it by SHA-256 (FR-035). When an input changes, `status` MUST call the report stale. A project without a report MUST print the same `status` text as before this phase.
  `quality/quality-report.previous.json` is not an artifact, like P22's previous snapshot: `status` does not list it. [cross-cutting "Provenance", roadmap :2171]
- **FR-006.** The report MUST name: its schema version; the application version; the SHA-256 of the demo file; plugin ID, plugin version and `bundleSha256`; the FFmpeg version; the
  bars used; the outcome `clean`, `not_clean` or `incomplete`; the findings; the review items; the measurements of parts B and C; for every segment the plugin level and the third-octave levels (left, right, their sum and their difference, the bands of FR-026) of its plugin recording; and each check with `done` or `not_done`, the reason, and whether it is
  required. [DS7, DS9, DS11]
- **FR-007.** A finding MUST have the form of the validator's findings (`src/validator/findings.ts`): rule ID, severity, place, measured value, allowed value, fix, message. The
  place is a JSON pointer into `demo.json` where one exists, with the segment's ID and the time in the finished video. The rule IDs are those of the
  tables below and collide with none of `src/validator/rules.ts`. The text form is close to P7's report, so that it can be pasted to an LLM the same way. [R22]
- **FR-008.** A check that could not be done MUST appear as `not_done` with its reason, in the file and in the text. It MUST never count as passed in silence: a required one makes the outcome
  `incomplete`, or leaves it `not_clean` when there is an error. A check that has nothing to judge, such as captions without a voice, is `done` with the count 0. The only single items a `done` check
  may leave out are the three that FR-016 names; the report lists each with its reason. A `not_done` check that is not required (FR-050) is listed in the same way and does not change the outcome. [DS7]
- **FR-009.** Two checks of the same files MUST give the same findings, and measurements that agree within 0.01 dB and one frame. The report MUST hold no
  absolute path and no user name. [cross-cutting]
- **FR-010.** The report is written whole or not at all (`writeFileAtomic`). A stop, a failed tool or a failed write leaves the earlier report as it was.
- **FR-050.** A check that could not be done MUST be required, and so keep the report from being `clean`, only when the demo file can repair it. A check that the plugin's own data cannot support
  MUST be listed as `not_done` with its reason and as not required.
  - **Not required:** (a) of FR-016 when the snapshot has no presentation schema. It is an entry of its own in the list of checks, so (b) is judged by itself. The two comparisons of part D are not required either (FR-033, FR-034).
  - **Required:** the audible difference of a named feature with `not_measured`, for every reason of FR-029 (the author can change the notes or the change, or drop the feature ID); the place of a voice or of a
    segment's sound (FR-020; the narration and the notes are the demo file's); a feature or element that the snapshot lacks; a shot that replaces the picture (FR-049). [DS7]

### Part B: sound, picture, voice and captions

| Rule | Severity | When | FR |
|---|---|---|---|
| `video_broken` | error | streams, format, length, chapters, full decode or number of frames are not those of the assembly | FR-011 |
| `sound_clipped` | error | the finished sound's true peak is above the project's limit, or a plugin recording reaches full scale | FR-012 |
| `voice_clipped` | warning | a voice file has three or more neighbouring samples at full scale | FR-012 |
| `loudness_off` | error / warning | more than 3 LU / more than 1 LU away from the project's target | FR-013 |
| `segment_silent` | error | a segment has notes, but its plugin sound is not heard in the finished video | FR-014 |
| `long_silence` | warning | more than 5 s without any sound inside the demonstration | FR-014 |
| `picture_black` | error | a black picture of 100 ms or more | FR-015 |
| `picture_frozen` | error | a visible change is not to be seen in the finished video | FR-016 |
| `picture_still` | warning | the picture stands still for more than 10 s inside the demonstration | FR-017 |
| `frames_dropped` | error / warning | above the recorder's bar / at least one frame dropped or doubled | FR-018 |
| `popup_left_open` | error | a popup or a tooltip is on at the end of a segment | FR-019 |
| `highlight_left_on` | warning | a highlight is on at the end of a segment | FR-019 |
| `sound_out_of_place` | error | voice or plugin sound lies more than one frame away from its planned place | FR-020 |
| `caption_mismatch` | error | a caption without voice, voice without a caption, or captions beside the narration's interval | FR-021 |

A rule with more than one cause names the cause in the finding:

| Rule | Causes |
|---|---|
| `video_broken` | streams or format; chapters; decode or number of frames |
| `sound_clipped` | the video's true peak; a plugin recording at full scale |
| `loudness_off` | above 3 LU (error); above 1 LU (warning) |
| `segment_silent` | not heard in the video; under the voice throughout and not heard in the recording |
| `picture_frozen` | a parameter change; a sweep that returns; a presentation action |
| `frames_dropped` | above the bar (error); at least one frame (warning) |
| `popup_left_open` | popup; tooltip |
| `sound_out_of_place` | voice; plugin |
| `caption_mismatch` | (a) to (e) of FR-021 |
| `feature_not_measured` (part C) | no change; changes that could not be measured |
| `runs_differ` (part D) | the sound; the log; the videos' frames or chapters |

- **FR-011.** The finished video MUST be checked against its assembly with P15's `checkVideo` (`src/assembly/check.ts:105`). This is a second line of defence (DS12): `export` records no video that
  fails it, and FR-003 refuses a file whose hash has changed. The same holds for `sound_clipped` (`verifyNotClipped`, `src/capture/verify.ts:614`; `peak_over_limit`, `src/assembly/audio.ts:234`)
  and for `frames_dropped` as an error (`src/capture/verify.ts:566`). The fixtures of these rows change the file and record its hash again in the test itself. Each such fixture says so.
- **FR-012.** The true peak MUST be measured as P15 measures it (`src/assembly/audio.ts`, `loudnorm` behind `aresample=192000`), on the decoded sound of the finished video. The limit
  is `truePeakDbtp` of the project. Plugin recordings are read directly; full scale is a magnitude of 1 or more, as in the capture check. Voice files are read as the project holds them, 32-bit float at 48 kHz
  (`src/narration/decode.ts:108-109`). There full scale is 32766/32768 or more in three neighbouring samples of one channel, because a clipped 16-bit file decodes to 32767/32768. A clipped
  source at another sample rate can escape this, since resampling rounds its flat tops; `GUIDE.md` says so. [roadmap :1987 "clipping"]
- **FR-013.** The integrated loudness comes from the same measurement; the target is `targetLufs` of the project. [roadmap :1987 "loudness"]
- **FR-014.** "Heard" MUST mean: at least one 50 ms window above -60 dBFS, the floor of the capture check (`src/capture/configuration.ts:39`), in the segment's piece of the finished
  video, during its notes and outside the voice, or, when the voice covers all of them, in the plugin's recording. A segment without notes and without voice is no fault. Cards are not
  part of the demonstration. [roadmap :1987 "silence"]
- **FR-015.** Black MUST mean that at least 98 % of the picture is darker than 5 % of the scale. The background of the cards and of the frame (`BACKGROUND`,
  `src/assembly/constants.ts`) MUST NOT count as black. [roadmap :1989]
- **FR-016.** The expected visible changes MUST be these:
  - (a) each parameter change whose element shows from the reference frame to the end of the change, and that moves by at least 0.10 normalized, or by one step for a stepped parameter (the bar
    of P16, `specs/krate-demo-phase16/spec.md:276`). Which element belongs to a parameter comes from `relatedParameters` of the presentation schema, and what shows from the validator's own walk
    (`followView`, `src/validator/presentation-walk.ts`). Without a presentation schema (a) is `not_done`.
  - (b) each presentation action that changes something that shows. The execution log does not say this: it holds only status and state after the action (`ActionPresentation`,
    `src/engine/execution-log.ts:78-84`), and an action that asks for what already is succeeds without a change (`specs/krate-demo/contracts/presentation-api.md:385-391`). So it MUST be derived from
    a state that is followed: selected tabs and expansions (`followView`), highlights, the popup and the tooltip (FR-019). It starts from the segment's entry state, which the engine resets and verifies
    before each take (`src/engine/presentation.ts:238-248`). Counted are: `select_page` and `select` when another tab becomes selected; `expand`, `collapse`, `open`, `close`, `show_tooltip` and
    `hide_tooltip` when the state turns over; `highlight` on an element without one or with another style; `clear_highlight` and `clear_all_highlights` when one is on; a reset when anything
    differs from the default.

  **What is compared.** The **reference** is the last frame of the same segment that lies more than one frame period before the start of the change; the period is the longer one of the recording and
  the video. Picture and sound are aligned only to ±1 frame, so a change can already show in a frame stamped just before its time (`measureUiChanges`, `src/capture/verify.ts:336-342`, correction of 2026-12-19;
  P16 SC-015). A later frame MUST differ from the reference by more than 8 luma steps in at least 64 pixels, inside the plugin's picture:
  - for an immediate change or an action: any frame after the reference, up to 500 ms after its end;
  - for a ramp, and for a sweep that comes to rest at least the bar of (a) away from the value before it: a frame within 500 ms after its end;
  - for a sweep that comes to rest closer than that, as one with an even number of half cycles does (`restsAt`, `src/validator/timeline.ts:209`): any frame from its start to 500 ms after its end.

  Times of parameter changes come from their samples, those of actions from `issueSample` and `completionSample` of the log.

  **Left out and listed** (FR-008): `scroll_to`, because the followed state holds no scroll position; an action on a highlight whose `durationMs` ended less than the settle time (300 ms) before, because
  it may still show; a change so early that its segment has no reference frame. [roadmap :1989 "frozen"; DS5]
- **FR-017.** The time a piece is held for the voice (`held`, `src/assembly/timeline.ts`) counts as still time.
- **FR-018.** Dropped and doubled frames come from each recording's capture record inside its log (`recorder.dropFrames`, `dupFrames`, `frames`). The bar is the recorder's own ratio,
  0.1 % (`src/capture/configuration.ts:14`). [roadmap :1989 "dropped frames"]
- **FR-019.** What is on at the end of a segment MUST be followed from its presentation actions, by the rules the contract sets for the plugin (`specs/krate-demo/contracts/presentation-api.md:345-348`, :367-383):
  - **Highlights** end with their `durationMs` (`highlightsAt`, `src/validator/presentation-state.ts:153`), with `clear_highlight`, `clear_all_highlights` and `reset_presentation_state`, and when a tab or page change
    hides their element, as in `apply` of the validator's walk (`src/validator/presentation-walk.ts:112-115`).
  - **Popups and tooltips,** which that walk does not follow, are followed in the new code. Only an element of the type `popup` or `tooltip` counts: `open` on a panel expands it. At most one popup
    and one tooltip are on. They end with `close` or `hide_tooltip`, with `reset_presentation_state`, when another popup opens or another tooltip is shown, and when a tab or page change hides them.

  The end is the end of the segment's content. A failed action needs no rule: it fails the take (`src/engine/segment.ts:1045`), so no finished project has one. `actions` of the validator do not change: no
  demo file becomes invalid by this. A popup or a tooltip that is on at the end is the error `popup_left_open`; a highlight that is on is the warning `highlight_left_on`. [roadmap :1989-1990; DS6]
- **FR-020.** The place of each voice file and of each segment's plugin sound MUST be measured in the finished sound: the shift, within ±100 ms, at which it matches best. It MUST be at
  most one frame. The measure is the normalised correlation of the mono signals over stretches of 3 s, one starting at each second, each inside one part between two holds. A shorter part is one stretch, if
  it lasts at least 1 s. A stretch gives a **clear place** when its best correlation is at least 0.15 and at least 1.5 times the best one that lies more than one frame away from it. The clear stretch with the
  highest such ratio decides. When no stretch is clear, the check is `not_done` for that voice or segment.
  The two numbers are provisional, taken from "What was measured". The plan stage confirms them on the recordings of the reference project and of P10, each also with its sound shifted by two frames in a test
  mix: every clear place found MUST be the true one. It may raise a number, or lower one that calls a true place unclear, only with that evidence in the plan. It MUST NOT change one to make a project
  pass. [roadmap :1990 "narration alignment"]
- **FR-021.** For each narration segment, with its interval as the narration fit places it (`voiceIntervals`, `src/assembly/mix.ts:49`), each of these is a `caption_mismatch`:
  - (a) its voice starts outside its demo segment;
  - (b) the start of its first caption or the end of its last one lies more than one frame from the start or end of the interval (the bar of P15 SC-017);
  - (c) the first **sound** of the voice lies more than 500 ms from the start of its first caption. A voice file may begin with silence, and `import-voice` warns above 500 ms;
  - (d) a caption lies where the voice is silent throughout;
  - (e) more than 500 ms of voice sound lie outside its captions.

  Voice sound means above -50 dBFS in 10 ms windows. [roadmap :1990 "caption alignment"]
- **FR-022.** The report MUST list, apart from the findings and with the text of the narration: every review flag and every narration segment without a reference, exactly the review
  items of the project's validation report (`needs_review`, `unreferenced_narration`, `src/validator/rules.ts:240-243`). It MUST say that the application does not judge them. They never change the outcome. [roadmap
  :1990-1992; S3]

### Part C: the difference that is heard

| Rule | Severity | When |
|---|---|---|
| `feature_not_audible` | error | a segment names a feature, changes of its parameters were measured, and none makes a measurable difference |
| `change_not_audible` | warning | any other measured change group without a measurable difference |
| `feature_not_measured` | warning, and the outcome `incomplete` | a segment names a feature, and it changes none of its parameters or none of the changes could be measured |

- **FR-023.** For every change group of every segment the report MUST hold the parameters, their values before and after, the times, the two passages, the tone and the course
  difference, the passage's own variation, and the verdict `measurable`, `no_difference` or `not_measured` with its reason. For every entry of every segment's `featureIds` it MUST hold the segment, the
  feature ID, the feature's change groups in that segment, and one verdict: `measurable` when one of them is; else `no_difference` when one was measured; else `not_measured` with the reasons of the
  groups, or with `no_change` when there is none. A feature with `not_measured` makes the check of the audible difference `not_done`, and that check is required (FR-050). Another change group with `not_measured` is listed and
  does not. [roadmap :1988-1989; DS7]
- **FR-024.** The measurement MUST use the segment's own plugin recording (`media/segments/<id>/plugin-audio.wav`), before mixing, lowering and coding, so that the voice never counts as a
  difference. Times come from the samples in the execution log, held time included. [roadmap :1996-1997]
- **FR-025.** The passages MUST be compared on matched notes: each note of the changed passage with an unused note of the baseline passage of the same number and velocity, from the start of
  each note for the same length, up to the next note of either. Without matched notes, a note that sounds through the whole change is compared with itself: the last window of the baseline passage with the
  first window of the changed passage, both of the same length, at most 2 s. That length is the longest for which the note sounds in both windows and for which the window before the change and the third window of
  FR-027 fit, without overlap, inside the baseline passage. At least 500 ms of compared sound is needed, and two separate windows of 500 ms inside the baseline passage; else the reason is `too_short`. [DS4]
- **FR-026.** Tone is the mean absolute difference in dB of third-octave bands from 25 Hz to 16 kHz that lie within 40 dB of the loudest band of either passage, taken for left, right,
  their sum and their difference, the largest of the four. A band below that range in one passage counts as 40 dB under the loudest one, so an empty band gives a finite number. Course is the mean absolute
  difference in dB of 50 ms level windows in step, for matched notes only.
- **FR-027.** The **own variation** MUST be measured with the same measures where nothing changed:
  - for matched notes: between notes that match inside the baseline passage. Where none do, it is recorded as unknown;
  - for a held note: between the window before the change and a third window of the same length, as far before it as the changed window lies after it (the **full distance**, from start to start). The third
    window MUST lie inside the baseline passage: it never reaches over an earlier change or the start of the note. When the full distance does not fit, the longest distance that fits is used, and the measured variation is
    multiplied by the full distance divided by the used one. So both comparisons stand for the same time, and a steady fade gives the same number twice, whatever its speed. The reason is `too_short` when two
    separate windows of 500 ms do not fit (FR-025), never only because the full distance does not. This variation is never unknown.
- **FR-028.** A change is `measurable` when tone or course is at least 1.0 dB and at least twice the own variation of that measure. A change that is not `measurable`, but whose tone or course is at least 1.0 dB, is
  `not_measured` with `own_variation_too_large`; a named feature with that verdict gives the warning `feature_not_measured` with tone, course and both own variations. `no_difference` MUST be given only when
  tone and course are both below 1.0 dB. Where the own variation of matched notes is unknown, the 1.0 dB bar stands
  alone and the report says so.
- **FR-029.** Reasons for `not_measured` MUST be a closed list: `no_sound_before`, `no_sound_after`, `other_notes` (no note of the same number and velocity, and no held note), `too_short`, `own_variation_too_large` (FR-028), `state_replaced`
  (a preset was loaded or a value that cannot be automated was set inside the two passages, `clears`, `src/validator/timeline.ts:55`), and `no_change` (for a feature only). `not_a_parameter_change` joins the
  list only with a phase that FR-049 names; nothing in this phase gives it.
- **FR-030.** The text of a finding MUST name the segment, the parameters, what was measured and what to do: a larger change, or the same notes before and after it. It MUST say "no
  measurable difference in the recording", never that a listener cannot hear it. For `own_variation_too_large` it MUST NOT say that there is no difference: it says that the difference cannot be told from the sound's own
  movement, with the numbers. [R22]

### Part D: two runs, two versions

- **FR-031.** `--against` MUST choose the comparison by the two projects. **Repeat:** same demo file, snapshot, run configuration and plugin bundle, by hash. **Regression:** same plugin ID,
  another bundle. Anything else is refused with exit 1 and the reason. The other project is only read: no lock, no file and no manifest entry is written there. A live lock in it is a
  refusal, exit 6. [roadmap :1992-1993]
- **FR-032. Repeat.** For each segment the report MUST hold whether the two logs are equal apart from their run-variable members (`compareDeterministicViews`,
  `src/engine/execution-log.ts:359`; at a difference its pointer), and the null depth of the two plugin recordings, aligned at `contentStartSample`, per channel. The worst channel counts. The bar is -80 dB,
  measured where the reference is above -60 dBFS (roadmap :996, :1842; `specs/krate-demo-phase10/evidence/null.mjs:55-56`). For the two videos: number of frames and chapters are equal. No
  digest over samples is compared.
- **FR-033.** A segment that misses the bar, or a log that differs, is the warning `runs_differ`. Without `--against` repeatability is `not_done`, with the sentence how to do it. It is not a required check
  (DS7). `runs_differ` stays a warning: by itself it changes neither the outcome nor the exit code. The repeat comparison is a member of the quality report. [roadmap :1992; DS8]
- **FR-034. Regression.** The result MUST be written to `quality/regression-report.json` and printed. The earlier side is the first of these that exists:
  1. the project named with `--against`: its own current quality report, or a refusal that says to run `check` there;
  2. `quality/quality-report.previous.json`, when its plugin version is not the project's.

  When `check` writes a report and the one in the project belongs to another plugin **version**, that one is first kept as `quality-report.previous.json` and replaces what was there. For another build of the same
  version an existing previous report stays as it is (DS9). Example: 1.0 is checked, then a first and a second build of 1.1. Both reports of 1.1 are compared with 1.0. The previous and the new report are
  written in one step, as `metadata` writes its two files (`src/cli/metadata.ts:66`).

  An earlier side whose report has another schema version or other bars than this application writes MUST NOT be compared, whichever of the two it is: the comparison is `not_done` with that reason, not required,
  no regression report is written, and nothing is refused.

  So a project that was checked, replayed on a new version and checked again gets its regression report without an option. When neither side exists, the quality report lists the comparison as `not_done`, not
  required, with the reason and the way to get one: run `check` before the plugin is updated, or name a kept copy of the old project with `--against`. [roadmap :1993; DS9]
- **FR-035.** The regression report MUST match segments by ID and hold: the SHA-256 of both quality reports; both plugin versions and bundles; segments that exist on one side only, or whose part of the demo
  file differs; per segment the change in length, in plugin level and in tone (the tone by the measure of FR-026, computed from the two sets of third-octave levels that the two quality reports hold, FR-006, so no earlier recording is needed); per change both measurements; the findings that are new and those that are gone; and the change in loudness, true peak and
  length of the video. Entries that became worse come first: a new error, a new warning, a change that was `measurable` and is not any more.
- **FR-036.** It has no outcome and changes neither the exit code nor the outcome or the findings of the quality report. `check` ends as FR-002 says for the project itself. [DS10]
- **FR-037.** What changed in the plugin's catalog stays the job of `krate-demo catalog-diff` (P22). The regression report names that command and repeats nothing of it.

### Part E: the publishing gate

- **FR-038.** `publishing-preset.schema.json` MUST get the optional member `requireCleanReport`, a boolean, `false` when it is absent. Its version stays 1, because every existing preset
  stays valid and means the same. [roadmap :1994]
- **FR-039.** `krate-demo export <projectDir> --preset <id>` with such a preset MUST refuse with exit 1, before FFmpeg starts and before anything is written, unless the project's quality report
  is `current`, has the outcome `clean` and has a schema version and a set of bars that this application writes. `incomplete` is refused like `not_clean`. The message names which of these failed, the errors by
  rule and segment, the required checks that were not done with their reasons, and the command `krate-demo check <projectDir>`. [roadmap :1994; DS7]
- **FR-040.** The refusal happens under the lock, after the refusals of `export` itself, so a project that is not finished gets the message about that.
- **FR-041.** There MUST be no option, setting or environment variable that skips the gate. The user can use another preset, or repair the project. [S4]
- **FR-042.** The default export, `preview` and a preset without the member MUST behave as before, byte for byte in what they write.
- **FR-043.** None of the five shipped presets sets `requireCleanReport`: each keeps the member absent. Switching it on is one line of data in that preset's file.
- **FR-044.** The list of presets that `export` prints for an unknown ID MUST say which ones require a clean report.

### Part F: contracts, guide and compatibility

- **FR-045.** `contracts/quality/quality-report.schema.json` and `contracts/quality/regression-report.schema.json` MUST exist, closed, version 1, with valid and invalid fixtures in the
  contract tests. The version is read before anything else, and another version is refused by name, except on the earlier side of the regression comparison, where it is `not_done` (FR-034).
- **FR-046.** The bars of parts B to D MUST be one table in one file. `GUIDE.md` lists rules and bars, and a test compares both.
- **FR-047.** `GUIDE.md` MUST get a section "Check the finished video": what the command does, how to read the report, what "clean", "not clean" and "incomplete" say and do not say, how to compare two runs
  (copy the project, run the copy), how to compare two versions, and what a publishing preset may ask for. It says in plain words that `check` has to be run **before** the plugin is updated, because the old recordings
  are gone afterwards. "The ten steps" stay ten.
- **FR-048.** No file under `src/`, `publishing/` or `contracts/` may name a product plugin for this. Everything plugin-specific comes from the project's data. No runtime dependency is added.
- **FR-049.** Phases 25, 23 and 20 are planned to be built before this one. If their code is in the tree when this phase is built, these hold. The plan states for each phase whether it is in the tree, names a test for each rule that then applies, and writes "does not
  apply" with the evidence for the others:
  - Phase 23: frames are compared inside the picture as the assembly places it at that moment. Where a shot replaces the picture, the check is `not_done`.
  - Phase 25 (pedals, wheels, automation) and Phase 20 (audio input): a change this spec does not know is `not_measured` with `not_a_parameter_change`; a segment without notes whose sound comes from an
    input is measured on the repeated input file in place of matched notes, if the log gives its times, otherwise `other_notes`.

  A phase built after this one keeps the checks true for what it adds.
- **FR-051.** The phase MUST be built after Phase 22, in one build stage with parts A to F. Without P22's code in the tree the build does not start. The roadmap's table of edges MUST name Phase 22 among the phases that Phase 26 needs.
- **FR-052.** The first task of the plan MUST check what Phases 25, 22, 23, 19 and 20 changed in what this spec names, and record the result. Code is found by name; the line numbers in this spec are those of `3d7a4f94e` and are not relied on.

---

## Success criteria

The commands are run in `apps/krate-demo`. "Gate" is `npm test` (vitest) and `npm run test:contracts`. "Real FFmpeg" is `npm run test:assembly`, on generated media in a temporary folder. It is not part of the
gate; agents may run it.

### Gate

- **SC-001 Every cause has a fixture that fails it.** One table-driven vitest case for every cause and severity of the rules in parts B, C and FR-033, as the table of causes lists them (a rule that is not in it
  has one): a project that has exactly this fault gives exactly this finding, and its twin without the fault gives none. For every numeric bar one more case lies just inside it and gives no finding. For
  `picture_frozen` these cases are added, none with a finding: an immediate change that shows one frame early; a sweep of two half cycles that is drawn. The same sweep with a frozen picture gives the finding. A test compares the
  causes of the table in the source with the fixtures: 0 without one. [FR-007, FR-011 to FR-021, FR-023, FR-033; roadmap :1996]
- **SC-002 A change without effect is reported.** Generated recordings with 4 matched notes before and after the change: identical sound, sound with the variation of 0.5 dB, a tone 1.5 dB
  louder in all bands, one that only gets wider, one that only gets another course. Verdicts: no difference, no difference, measurable, measurable, measurable. With `featureIds` the first two give
  `feature_not_audible`, without them `change_not_audible`. The report holds each named feature with its change groups and its verdict. A segment that names a feature and changes none of its parameters
  gives `feature_not_measured` with `no_change` and the outcome `incomplete`. Matched notes that differ by 1.5 dB while the notes inside the baseline passage differ by 1.0 dB give `not_measured` with
  `own_variation_too_large`; with `featureIds` this is `feature_not_measured` with tone, course and both own variations, the outcome `incomplete`, and a text that does not say "no measurable difference". [FR-023 to FR-030; roadmap :1988, :1997]
- **SC-003 Never a false "heard".** 6 of 6 cases are `not_measured` with the reason named here: other notes, `other_notes`; the same notes with another velocity, `other_notes`; no sound before,
  `no_sound_before`; no sound after, `no_sound_after`; 400 ms of sound, `too_short`; a preset load in between, `state_replaced`.
  A held note that fades by itself, evenly by 6 dB over 4 s, 1.5 dB per second:

  | Change on the fading note | Expected |
  |---|---|
  | at 2.0 s, without effect | windows of 1 s; tone 1.5 dB and own variation 1.5 dB, each within 0.1 dB; `not_measured`, `own_variation_too_large` |
  | at 2.0 s, all bands 6 dB louder from then on | tone 4.5 dB and own variation 1.5 dB, each within 0.1 dB; `measurable` |
  | at 0.8 s, without effect | two separate windows of 500 ms do not fit before the change: `not_measured`, `too_short` |
  | a ramp without effect from 2.0 s to 3.0 s | windows of 1 s; the full distance of 2 s does not fit, 1 s is used and the variation is doubled; tone 3.0 dB and own variation 3.0 dB, each within 0.1 dB; `not_measured`, `own_variation_too_large` |

  A held note that does not move by itself, with a change without effect, gives `no_difference`.

  [FR-025, FR-027 to FR-029]
- **SC-004 Leftovers.** 14 action lists, each with exactly this result:

  | Actions | Result |
  |---|---|
  | highlight without `durationMs` | `highlight_left_on` |
  | highlight whose `durationMs` has ended; one that is cleared; one hidden by a tab change | none (3 lists) |
  | popup opened; tooltip shown | `popup_left_open` (2 lists) |
  | popup opened and closed; tooltip shown and hidden | none (2 lists) |
  | popup A, popup B, `close` B; tooltip A, tooltip B, `hide_tooltip` B | none (2 lists) |
  | popup A, popup B | one `popup_left_open`, for B |
  | popup opened, then another tab selected | none |
  | `open` on a panel | none |
  | highlight, popup and tooltip on, then `reset_presentation_state` | none |

  [FR-019]
- **SC-005 Review items.** The report's list equals the validation report's, item by item, for a file with 2 flags and 1 unreferenced narration segment; the outcome stays `clean`. [FR-022]
- **SC-006 Refusals.** For each cause that FR-003 lists, a log with a failed action (outcome `failed`) among them, and for a held lock: the exit code of FR-002, the repairing command in the text, and an unchanged
  project folder (file list and hashes before and after). [FR-002 to FR-004, FR-019]
- **SC-007 Nothing else is started or written.** With the fake tools, every started program is FFmpeg or ffprobe and every written path lies in `quality/`, in the command's own work folder, or is the
  manifest or the lock. A stop during a tool, a failed tool and a failed write leave the earlier report byte for byte. [FR-004, FR-010]
- **SC-008 Status.** Without a report, `status` prints the same bytes as at the phase base for the committed fixture projects. With both: `current`. After a change to each input of the quality report it is stale. After
  a new quality report with other content the regression report is stale, and an edited one is called modified. The previous report is not listed. [FR-005]
- **SC-009 Two runs.** Two generated projects, with these results. The depth is `20*log10(rms(a - b) / rms(a))` of the worst channel, relative to the segment (`specs/krate-demo-phase10/evidence/null.mjs:24-25`):
  - equal: no finding;
  - one segment with noise 90 dB below its own RMS level: no finding;
  - one segment with noise 70 dB below its own RMS level: `runs_differ` with a depth of -70 dB within 1 dB;
  - one log with a changed value: `runs_differ` with the pointer;
  - another demo file on the same bundle: exit 1.

  In the `runs_differ` cases of an otherwise clean project the outcome stays `clean` and `check` ends with 0. The other project's folder is unchanged. [FR-031 to FR-033]
- **SC-010 Two versions.** A project of version 1.0 is checked, gets recordings of version 1.1 in which one demonstrated change has no effect, and is checked again. The earlier report is kept, the regression report names this change
  first, holds the SHA-256 of both reports, and names the command `catalog-diff`; `check` ends with 1. Then it gets recordings of another build of 1.1 and is checked a third time: the previous report is still that of 1.0, byte for
  byte, and the regression report compares with 1.0. With `--against` a copy of the old project, the content is the same as in the second step. A project of 1.1 that was never checked before gives no regression report, and its quality report lists the
  comparison as `not_done` with the two ways to get one; its outcome does not change by that. Each quality report holds for every segment the plugin level and the four sets of third-octave levels, and the tone change of each segment in the regression report equals the measure of
  FR-026 on those sets, also when the old recordings are gone. An earlier report with a changed bar, and one of another schema version, each give no regression report and the comparison as `not_done`, not required, with that
  reason, both as the previous report and with `--against`. [FR-006, FR-034 to FR-037, FR-045]
- **SC-011 The gate.** With a test preset that has `requireCleanReport`, six cases each give exit 1, 0 started tools, an unchanged folder and a message that names the cause: no report; a stale one; one with an error; one that is
  `incomplete`, with the check named; one of another schema version; one with a changed bar. A clean report with warnings, in which only repeatability and the regression comparison are `not_done`, exports, and so does one in which (a) of FR-016 is `not_done` for a plugin without a presentation schema. The same preset
  without the member exports in all six cases. An unfinished project gets `export`'s own message and not the gate's. The list for an unknown preset ID marks the test preset, and only it, as asking for a clean report.
  Parsing knows no option that skips the gate. None of the five shipped presets has the member. [FR-038 to FR-041, FR-043, FR-044, FR-050]
- **SC-012 Unchanged outputs.** The files that the default export and `preview` write for the committed fixture project equal those of the phase base, as P22's SC-019 compares them; P22's five presets are still valid. [FR-042]
- **SC-013 Contracts and guide.** Both schemas accept their valid and refuse their invalid fixtures. Rules and bars in `GUIDE.md` equal the source. The report holds no absolute path. [FR-006, FR-009, FR-045 to FR-047]
- **SC-014 No AI, no plugin names.** `npm run check:no-ai` and `npm run check:plugin-names` pass; `package.json` has the same runtime dependencies as before. [FR-048]
- **SC-025 What was not done is said.** Three projects: one whose snapshot has no presentation schema; one whose plugin sound is a tone that repeats, so that two places match equally well; one with a named feature that could not be measured. Each
  names the check as `not_done` with its reason in the JSON file and in the text. The first lists (a) of FR-016 as not required, stays `clean` when nothing else is missing and ends with 0. The other two list the check as
  required, have the outcome `incomplete` and end with 1. Every report made without `--against` names repeatability as `not_done`, and stays `clean` when nothing else that is required is missing. A clear match shifted by two
  frames gives `sound_out_of_place`, not `not_done`. [FR-002, FR-006, FR-008, FR-020, FR-023, FR-033, FR-050]

### Real FFmpeg

- **SC-015 Faults in a real file.** On a small generated project, exported once, one file at a time gets a fault and the test records its hash again (no command does that, FR-011): 200 ms of black, a picture that freezes over a visible
  change, a picture that freezes over a sweep of two half cycles, 11 s without motion, the voice shifted by 50 ms, 6 s of silence, the level lowered by 2 LU and by 4 LU, a peak above the limit, a cut-off file. Each gives its finding, with
  the time within 100 ms. The untouched export gives no error; it holds the same sweep, drawn, and one change that shows one frame early. [FR-011 to FR-017, FR-020]
- **SC-016 The cards are not black.** The same project with its cards and its frame gives no `picture_black`. [FR-015]
- **SC-017 The same twice.** Two checks of the same project agree as FR-009 says. [FR-009]

### Lanes

- **SC-018 The Profundum reference project passes.** Lane R26: exit 0, outcome `clean`, no check `not_done` but repeatability and the regression comparison. 6 of 6 change groups are `measurable`, 0 `no_difference`, 0 `not_measured`:
  `the_anchor` with `fold.amount` once and `anchor.level` twice, `bass_morph` with `macro.morph_position` three times. Both named features, `feature.the_anchor` and `feature.bass_morph`, are `measurable`. Tone, course and own
  variation of each group are in `records/lane-r26/result.json`. [roadmap :1998]
- **SC-019 A fault in the real recording is found.** Lane R26: in a copy, the sound after the first change of `anchor.level` in `the_anchor` is replaced by the sound of the matched notes before it. The lane script writes the new
  SHA-256 of the WAV into `artifacts` of that segment's log, because `export` takes it from there (`readRecording`, `src/cli/assembly-inputs.ts:235`), and records both files again, as `replaceRecording` in
  `tests/helpers/assembly-project.ts:252-266` does. Then it runs `export` and `check`. Pass: the verdict of this change in `quality-report.json` is `no_difference`; the second change of `anchor.level` is too, because it now goes from the same
  sound to the same sound; so `feature_not_audible` names `the_anchor`, `feature.the_anchor` and `anchor.level`, the outcome is `not_clean`, and `check` ends with 1. The other four groups keep their verdict. [roadmap :1997]
- **SC-020 Two real runs.** Lane D26: two runs of the reference demonstration on one build; `--against` gives no `runs_differ`; the null depth of each segment is recorded. [FR-032]
- **SC-021 Two real builds.** Lane D26: `check` on the first new run with `--against` R26's checked copy of the reference project gives a regression report that names both bundles, which differ, and holds every segment. [FR-031, FR-034, FR-035]
- **SC-022 Seraphis.** Lane S26, once P18's lane A18 has passed: `check` on the Seraphis project ends with exit 0 and the outcome `clean`. The record holds the verdict of every change group and the number of `not_measured` groups with their
  reasons, for the user; a `not_measured` group outside a named feature does not fail the lane. The planted fault of SC-019 is repeated for the change that the lane's data file names, and gives `no_difference`. Until A18 has passed this row is
  pending, not failed. [roadmap :1998-1999]
- **SC-023 The report agrees with the user.** Lane U26: the user reads the report beside the video and answers four questions. Each is worded so that "yes" is the good answer; four times yes passes. [R22]

### CI

- **SC-024.** The job `orchestrator-windows` of `.github/workflows/demo-ci.yml` runs SC-001 to SC-014 and SC-025 in its steps "vitest", "contract tests", "no-ai check" and "plugin-names check" on the roadmap's one pull request into `main`.
- **SC-026 The build order is kept.** `compliance.md` holds: the result of the first task's check of Phases 25, 22, 23, 19 and 20; for each rule of FR-049 the named test or "does not apply" with the evidence; the commit of P22's code that the
  build started from; and the line of the roadmap's table of edges that names Phase 22 for Phase 26. [FR-049, FR-051, FR-052]

---

## Lanes that need the user or the main loop

No agent runs one, and none is in a gate. Scripts, the register `lanes.md` and the records lie in `specs/krate-demo-phase26/evidence/`. Folders are typed, never written into a file. No video,
recording or voice file enters the repository. Exit codes as in P16: 0 passed, 1 a check failed, 2 a precondition is missing and nothing was started.

| Lane | What the user does first | What is run | Record | SC |
|---|---|---|---|---|
| R26, reference check | names the folder of the kept Profundum project | main loop: `lane-r26.mjs <data file> <project>`. The data file is `reference-profundum.json`: plugin ID, the expected change groups with their verdicts, and the group for the planted fault. The script copies the project into a temporary folder, runs `export` if needed and `check`, and keeps this checked copy for D26. The planted fault gets a copy of its own. The kept project is only read | `records/lane-r26/` (both reports, result) | 018, 019 |
| B26, build | nothing; the tree has both install switches off | main loop: Profundum and the host in the phase tree, `-m:2`, only when no usable build is there. Usable means: built from this tree, and with another `bundleSha256` than the reference project's (`c01d123c...`, `specs/krate-demo-phase16/evidence/records/lane-a16-profundum/result.json`). When a new build has the reference's hash too, the lane ends with 2 and says so | `records/lane-b26/` | needed by D26 |
| D26, two runs | leaves the desktop alone | main loop on the user's desktop, after R26 and B26. The script ends with 2 before it starts anything when the build's bundle has the hash of the reference project's, or when R26's checked copy is missing. It makes **one** prepared copy of the reference project and runs `metadata` and `validate` with the new build in it, because `run` refuses another bundle (`plugin_build_changed`, `src/engine/run.ts:400`). Then it copies the prepared project, so that both runs have the same demo file, snapshot, run configuration and bundle. In each: `run`, `export`. The imported voices come with the copy and stay current, because they depend on the narration's text only (`src/project/kinds.ts`, `voice-audio`). Then `check --against` the second run (SC-020) and `check --against` R26's checked copy (SC-021) | `records/lane-d26/` (reports, both logs) | 020, 021 |
| S26, Seraphis | P18's lanes A18 and U18 have passed; names the kept project | main loop: `lane-r26.mjs <data file> <project>` with `reference-seraphis.json`, written when that project exists. It names the change for the planted fault and sets no verdict for the other groups | `records/lane-s26/` | 022 |
| U26, review | watches the reference video and reads its report | the user answers: Is every finding true? Is the video free of any clear fault that the report should have found? Can you tell what to do from each finding? Is it clear what the report does not judge? | `records/lane-u26/record.json` | 023 |
| CI | opens the roadmap's one pull request into `main` | `orchestrator-windows`, `native-windows` | the run's link in `compliance.md` | 024 |

**Order:** R26, B26, D26, U26; S26 when P18 is done. D26 may share a desktop session with a lane of another phase.
**Not needed:** pluginval, `tools/gen-screenshots.js`, clang-tidy, the CPU lane and an authoring trial. No plugin, no C++ file and no authoring text changes.

## Contracts

| Schema | Version | Written by | Read by | Version checked |
|---|---|---|---|---|
| `contracts/quality/quality-report.schema.json` | 1, new | `check` | `check` (earlier side, other project), `export --preset`, the lane scripts | where it is read, before any other member |
| `contracts/quality/regression-report.schema.json` | 1, new | `check` | the user, the lane scripts | in the lane scripts |
| `contracts/project/project.schema.json` | unchanged number; two more values in the list of kinds | project manager | project manager | as today. An older application refuses a manifest with a new kind |
| `contracts/assembly/publishing-preset.schema.json` (P22) | stays 1; optional `requireCleanReport` | the repository | `export`, `status` | as P22 |

Not changed: the demo file (so no change to `FORMAT.md`), the validation report, the execution log, the capture record, the assembly, the render configuration, the host protocol and the presentation contracts.

## Safety

- **Plugins:** `check` loads none. In D26 the plugin is loaded from the build tree by explicit path through `run`, as in every phase, never from a system VST3 folder.
- **An unvalidated file is never replayed.** `check` replays nothing. D26 uses `run` with its own gate.
- **Written places:** `quality/` and the command's work folder inside the project, the manifest and the lock. The other project is read only. Tests and R26 work on copies in a temporary folder.
- **Settings:** no settings folder is read or written, so none is redirected. D26 uses the redirection that `run` already makes for its host.
- **Processes:** each FFmpeg process is started without a shell, with local files only, and is ended at a stop, an error or 60 s without progress (`src/assembly/ffmpeg.ts:22`). No host runs, so no note can stay on.
- **No network,** no input injection, no screen coordinate. The place of the plugin in the picture comes from the assembly and is never written to the report.
- **Tests never touch** a system plugin folder, ProgramData, the user's settings, the desktop or a kept project. A test that needs a real recording is a lane.

## Edge cases

| Case | Behaviour |
|---|---|
| Demo file invalid, or changed since the run | refused, FR-003. The report is never made from files that do not belong together |
| Unknown parameter, preset, pattern or element; ramp on a parameter that cannot be automated | cannot reach a finished project; the validator refuses the file (P7). A feature or element that the snapshot lacks is `not_done` |
| Voice file missing or replaced after the export | stale narration track: refused, with `import-voice` or `export` as the repair |
| Log, capture record or report of another schema version | refused, with the version and the command that makes a new one |
| Plugin crash, hang, or a recorder that did not run | that segment has no current recording: refused, with `run --segment <id>` |
| Note left on by an aborted run | an aborted take is never promoted, so it is never checked |
| Editor closed during a run | as above, the take failed |
| Segment without notes, without voice, or without a change | no finding of part B. A named feature without a change has the verdict `not_measured` with `no_change`: `feature_not_measured`, outcome `incomplete` (FR-023). P7 warned about it already, but the report takes over only its review items |
| One long note under a slow ramp | compared before the start and after the end of the ramp, and with a third window as far before (FR-027). Too little sound after it: `no_sound_after`. Less than the full distance before it: the variation is scaled (FR-027). No room for two separate windows of 500 ms: `too_short` |
| A held note that fades while a change makes it louder | the two work against each other, and the change can end as `no_difference` (below 1.0 dB) or as `own_variation_too_large`. The finding's fix, the same notes before and after the change, avoids it |
| Sweep that ends where it started | judged on the frames during the sweep, FR-016 |
| Popup or highlight hidden by a page change, second popup over a first | closed by the plugin, FR-019: no finding |
| Plugin without the Presentation API | (a) of FR-016 is `not_done` and not required (FR-050): the outcome can be `clean`, and a preset that asks for a clean report accepts it |
| The same version built again and checked | no new previous report. Without one the regression comparison is `not_done`, FR-034 |
| Many changes in 500 ms | one group; the finding names all parameters |
| A value that is set and put back | two groups, both measured |
| Plugin with free-running modulation | its own variation is larger, and the bar rises with it; 1.0 dB or more under that bar is `own_variation_too_large` (FR-028) |
| Mono recording | left and right are the same; the difference signal is silent and not used |
| Recordings with different sample rates in a repeat | the run configuration differs: refused, FR-031 |
| A repeat whose recordings have different lengths | compared over the common content; the difference in length is reported with `runs_differ` |
| Quality folder deleted by hand | `status` says missing; `check` makes it again |
| Disk full | exit 4, the earlier report stays |
| Preset requires a clean report and the default export was never made | refused, FR-039: `export`, then `check`, then `export --preset` |

## Existing repo pieces

| File | Use |
|---|---|
| `package.json:13`, `.github/workflows/demo-ci.yml:110-113` | change: the contract folder `contracts/quality/` in both lists |
| `src/project/kinds.ts:5-8`, :49-142 | change: two kinds, `quality-report` and `regression-report`, not keyed |
| `src/project/status.ts:107-117` | reuse: a kind without a key is listed only when it is recorded (:110) |
| `contracts/project/project.schema.json:20-22` | change: the list of kinds |
| `src/cli/usage.ts`, `run.ts`, `help.ts` | change: one command |
| `src/cli/assembly-inputs.ts:98-218` | reuse: lock, early refusal, second load, stop signals, exit codes. Its `command` type knows `preview` and `export` |
| `src/cli/export.ts:31-45` | reuse the refusals; change only in part E, on P22's preset path |
| `src/assembly/check.ts:105` | reuse for FR-011 |
| `src/assembly/audio.ts:28-86` | reuse the loudness measurement and `readLoudness`; the plan decides how it is exported |
| `src/assembly/ffmpeg.ts:22-179` | reuse `runTool`, `requireSuccess`, the 60 s limit |
| `src/assembly/schemas.ts`, `timeline.ts`, `mix.ts:49` | reuse: read the assembly; pieces, placement, voice intervals |
| `src/capture/wav.ts:19-206` | reuse `readWav` and the 50 ms windows |
| `src/capture/verify.ts:336` | not reused: `measureUiChanges` works on the facts of a running take. Its method is the model for FR-016, with its correction of the reference frame (:340-342) |
| `src/capture/configuration.ts:14-39` | reuse the bars for dropped frames, window and floor |
| `src/validator/timeline.ts:34-57`, `quality.ts:21-79`, `limits.ts:12` | reuse the resolved segments and the meaning of a feature; unchanged |
| `src/validator/presentation-walk.ts`, `presentation-state.ts:140-153` | reuse `followView`, `visibleIn`, `highlightsAt`. Popups, tooltips and highlights hidden by a tab are followed in the new code, because `followView` returns only tabs and expansions |
| `src/validator/findings.ts`, `report.ts`, `render-text.ts` | reuse the form of a finding and the text layout |
| `src/engine/execution-log.ts:219`, :359 | reuse `readExecutionLog`, `compareDeterministicViews` |
| `specs/krate-demo-phase10/evidence/null.mjs:55-56` | model for the null depth and its bars |
| `tests/helpers/workflow-chain.ts`, `assembly-project.ts:145`, `fake-ffmpeg.ts`, `cli.ts`, `listing.ts` | reuse in the gate tests |
| `tests/assembly-real/project.ts`, `media.ts`, `tones.ts` | reuse for SC-015 to SC-017; `vitest.assembly.config.ts:8` collects this folder |
| `specs/krate-demo-phase16/evidence/lane-common.mjs`, `acceptance-profundum.json` | reuse in the lane scripts, unchanged |
| P22: `src/assembly/publishing.ts`, `src/cli/export-preset.ts`, `publishing/*.json` | not built yet; change in part E |

## New components

| File | Purpose |
|---|---|
| `src/quality/bars.ts` | rules with severity, and every bar; one table |
| `src/quality/difference.ts` | passages, matched notes, tone, course, own variation, verdict; pure |
| `src/quality/sound.ts`, `picture.ts`, `alignment.ts`, `leftovers.ts` | the checks of part B; `leftovers.ts` also follows the state for FR-016 (b) |
| `src/quality/compare.ts` | repeat and regression; pure over two reports, logs and recordings |
| `src/quality/report.ts` | builds, writes and reads the two reports and their text |
| `src/quality/gate.ts` | the question "is there a current, clean report?" for part E |
| `src/cli/check.ts` | the command |
| `contracts/quality/` | two schemas, fixtures, contract test |
| `tests/unit/quality-*.test.ts`, `tests/assembly-real/quality.test.ts` | SC-001 to SC-017, SC-025 |
| `specs/krate-demo-phase26/evidence/` | `lanes.md`, `lane-r26.mjs`, `reference-profundum.json`, later `reference-seraphis.json`, `lane-d26.mjs`, `lane-u26.mjs`, their tests, `records/` |

The plan stage may merge or rename modules. The command, the rule IDs, the contracts and the file names in a project are fixed here.

## Proposals for the user's review

The roadmap calls the list of checks "a proposal for that phase's spec stage" (:2348-2349). The answers in "Clarifications" are encoded in this spec. These stay proposals that the user can change: the list of checks and their
severities, and the bars that are a choice and not taken from an earlier phase: 1.0 dB and twice the own variation for a measurable difference, 5 s of silence, 10 s of still picture, 3 LU for an error in loudness, and 500 ms for the
first sound inside a voice file, which may begin with silence. For captions, P15's bar of one frame holds for their start and end against the narration's interval.

## Review notes

- **The 1.0 dB bar is close to a real change.** The smallest change of the reference project (`anchor.level`) measured 1.09 dB in tone and 1.30 dB in course with the method of FR-025 to FR-028; the largest
  own variation was 0.70 dB. The plan stage repeats the measurement with the final code on the reference recordings and on P10's before any bar is fixed in a test. A bar is not lowered to make a project pass.
- **All measurements come from one plugin with short, dry bass notes.** Seraphis has slow, long and moving sounds. Its lane may show many `not_measured` or a high own variation. That is a result for the user, not a reason to change a verdict.
- **The measures do not hear everything.** A faster vibrato or a slightly longer echo can stay under both. The report then says "no measurable difference in the recording", which is true, and the user decides.
- **The roadmap's table of edges** (:2049) gets Phase 22 (FR-051). It should also name Phase 18 for the Seraphis row.
- **A sound that begins to move by itself at the very moment of the change** looks like a change. FR-027 excludes an even movement, not one that starts just then or gets faster. The own variation in the report lets the reader see it.
- **Review of 2026-12-27.** All issues were accepted, none rejected. No threshold was lowered. Where the solution differs from the proposal, or the review led to more:
  - Checks that were not done: the third outcome `incomplete` was taken. Repeatability and the regression comparison are the two exceptions, because roadmap :1992-1993 describes both as comparisons with something outside the project.
  - `feature_not_measured` stays a warning in the list of findings, but it now blocks through the outcome. The audible difference of a demonstrated feature is a required component (roadmap :1988).
  - The place of the plugin's sound: "a stretch outside the voice first" was dropped. The measurement showed that the repeating bass tone there has no clear place (ratio 1.00), while stretches under the voice do. The clearest stretch decides.
  - The regression report is a second artifact kind. The previous report is not one, as in P22; its hash is in the regression report.
  - FR-026 got a floor for empty bands, because without one the measurement of `macro.morph_position` depends on the noise of a band that is silent in one passage.
  - D26 needs no voice files from the user, because the copied project holds them.
