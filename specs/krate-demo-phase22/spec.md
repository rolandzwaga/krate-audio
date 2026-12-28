# Feature Specification: Krate Demo Phase 22: Demo Formats and Publishing Presets

**Spec slug:** `krate-demo-phase22`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 22 (:1854-1898). Decisions log: S1 (no AI inside), S2 (the voice is imported), S3
(the LLM reads the manual outside the application), S4 (validation is the only gate), Q7 (:75), Q8 (:77), Q9 (:80). Cross-cutting
constraints :2146-2217. Coverage rows :2264 (plan §9.4) and :2276 (plan §14).
**Plan sections read** (`specs/ai_vst_demo_production_system_plan.md`): §1, §9.4, §14 (later enhancements), §21 Milestone 7.
**Depends on:**
- Phase 8 (`specs/krate-demo-phase8/spec.md`, "P8"): the authoring pack, its examples and the trial rules.
- Phase 16 (`specs/krate-demo-phase16/spec.md`, "P16"): the acceptance chain and its recordings.
- Through them: Phase 4 (manifest and staleness), Phase 6 (snapshot, change list), Phase 7 (validator), Phase 14 (narration, "P14"),
  Phase 15 (assembly and export, "P15").

**Probe results read** (`specs/krate-demo/probes/results.md`): P1-15 (FFmpeg and ddagrab capture, :456), P1-17 (sound and picture, :566).
No probe covers export presets, aspect ratios or thumbnails; P15's opt-in FFmpeg tests are the evidence this spec builds on.

**Checked while writing** (2026-12-26)

| Tool or service | What was confirmed | Where |
|---|---|---|
| FFmpeg 9.1, the latest stable release (2026-11-20) and the installed build | `loudnorm` (I -70 to -5, TP -9 to 0, `stats_file`), `ass` (`filename`), the `mjpeg` encoder, the `image2` muxer with `-update` | https://ffmpeg.org/download.html; `ffmpeg -h filter=loudnorm`, `filter=ass`, `encoder=mjpeg`, `muxer=image2`; reference https://ffmpeg.org/ffmpeg-filters.html |
| YouTube upload | MP4 with the index at the front and "No Edit Lists (or the video might not get processed correctly)", H.264, AAC at 48 kHz, 384 kbit/s recommended for stereo, 24 to 60 fps; 16:9 is standard, vertical and square are accepted | https://support.google.com/youtube/answer/1722171 |
| YouTube length | 15 minutes for an account that is not verified | https://support.google.com/youtube/answer/71673 |
| YouTube Shorts | square or vertical, at most three minutes | https://support.google.com/youtube/answer/15424877 |
| YouTube thumbnail | JPG or PNG; 16:9, at least 640 px wide (Shorts: 9:16, at least 640 px high); 3840 × 2160 is recommended | https://support.google.com/youtube/answer/72431 |
| Instagram Reels | MP4, "no edit lists, moov atom at the front of the file", H.264 or HEVC, closed GOP, 4:2:0, at most 25 Mbit/s, AAC at up to 48 kHz and 128 kbit/s, 23 to 60 fps, at most 1920 columns, 9:16 recommended, 3 s to 15 minutes, at most 300 MB | https://developers.facebook.com/docs/instagram-platform/instagram-graph-api/reference/ig-user/media |
| Edit lists in FFmpeg's MP4 files | With the arguments of today's export (`src/assembly/graph.ts:76-90`) the file has three `elst` boxes when the file has chapters, else two. `-use_editlist 0` alone removes them, but the sound is then 12 ms early at 60 fps and 45 ms early at 30 fps. With `negative_cts_offsets` as well, and the first 1024 samples cut from the sound before it is encoded (the encoder's own lead-in takes their place), there is no `elst` box and the offset is 0.00 ms at both rates | Measured 2026-12-27 with FFmpeg 9.1 on a generated flash and click; options: `ffmpeg -h muxer=mp4` |
| Loudness | No official YouTube target was found; secondary sources agree on about -14 LUFS. AES TD1008, as quoted by a secondary source: -18 LUFS for speech and assorted content, -16 LUFS for music | https://productionadvice.co.uk/td1008/ |

**Status:** DRAFT. Specification only, no implementation. Krate Demo is a Windows application (user ruling 2026-12-15).
**Date:** 2026-12-26, revised and clarified 2026-12-27. Verified against `feat/krate-demo` at `92f9248fb`. Paths without a root are under `apps/krate-demo/`.

---

## Overview

The application can replay one kind of demonstration, a short feature walkthrough, and export it as one 16:9 video. This phase adds
seven demo formats that an author (a person or an outside LLM) can follow, a way to let the synth play alone after the voice has
ended, a report of what changed between two versions of a plugin, and export presets for publishing destinations with other shapes.
The application writes no demonstration, reads no manual and uploads nothing.

**What exists afterwards**
1. Seven new values of `demoType`. None has a fixed length. Each has a template in `AUTHORING.md`, and a valid
   Profundum example in the pack.
2. A demo file can say "wait here until the narration has ended".
3. `krate-demo catalog-diff` compares two snapshots, names every existing demo file that uses something that changed, and names the
   segments. `export-pack` can put the change report into the pack.
4. `krate-demo export --preset <id>` renders the same recordings for a destination: 16:9, 9:16 or 1:1, with its own frame rate,
   loudness, maximum length and a thumbnail.

## Scope and non-goals

**In scope:** every component of roadmap :1862-1884.

**The application contains no AI:** no model call, no speech service, no MCP server. The LLM of a trial runs in the user's own tool.

**Not in this phase:**
- Uploading or publishing to any service, or reading a manual (roadmap :1896; S3, Q9).
- Zoom and pan, callouts, branded intro and outro, overlays, side-by-side comparison, an executable `shots` member (Phase 23).
- A graphical editor (Phase 24). New MIDI kinds (Phase 25).
- Quality checks of a finished video, a regression report over recordings, and a preset that requires a clean report (Phase 26).
- Example files of the new types for any plugin but Profundum. The type names and templates hold for every plugin.
- Presets defined by a project. The shipped list is the only one.
- Shortening a wait to the length of the voice. A recording may add time, never remove it (P14).
- An approval step (S4).

## Terms

- **Type:** the value of `demoType`. **New types:** the seven of the roadmap. **In-depth types:** `feature_deep_dive` and
  `sound_design_tutorial`.
- **Run duration:** the start of the last segment plus its duration, as `segmentFindings` computes it
  (`src/validator/semantic-segments.ts:99`). The finished video is longer: it adds the cards and the held time.
- **Narration wait:** a `wait` action with `untilNarrationEnds: true`.
- **Default export:** `krate-demo export <projectDir>` without `--preset`, as P15 built it.
- **Preset:** in parts D to F always a publishing preset. A preset of a plugin is called a **plugin preset**.
- **Upright canvas:** a canvas that is not wider than it is high (9:16 and 1:1).
- **Old / new snapshot:** two `plugin-metadata.json` files of the same plugin, the older build first.
- **Phase base:** the commit on which this phase's code starts, written into `evidence/records/start.md`.

## Clarifications

### Session 2026-12-27

These are the main loop's recommended answers, taken under the user's blanket approval of 2026-12-25 ("assume I use all your recommended
answers"). They are not specific rulings; the user can still overrule each one. Two points
are specific rulings of the user, of 2026-12-27:

- **No fixed lengths.** "I don't think we need fixed limits to the length. The only thing that dictates the length is the time needed to
  communicate the tutorial subject to the audience. Of course the aim is to be efficient, but we don't need hard limits." The duration
  ranges of the types and their rule `demo_type_duration` are gone. [FR-001 to FR-005, SC-001, SC-002]
- **The publishing presets** are confirmed with their sizes, bit rates, loudness and maximum lengths. These lengths are what a
  destination takes, not a limit on a demonstration. [FR-041]

- Q1: Does the demo file get a way to start an action when the recorded narration has ended? -> A: yes, the optional flag
  `untilNarrationEnds: true` on `wait`. [FR-010 to FR-018, SC-007 to SC-010, SC-026, SC-029]
- Q2: After a plugin update, where does an existing demo file that uses a changed entry fail? -> A: only `catalog-diff --demo` fails it
  (verdict `uses changes`, exit 1). `validate` and `run` still accept a formally valid file with the warning `plugin_version_differs`.
  [FR-024, FR-027, FR-029, SC-012, SC-034]
- Q3: May setting `pluginVersion` in the demo file to the new version clear the verdict `uses changes`? -> A: yes. After checking the file
  the author sets the new version and the file is `valid` against the same old snapshot. It is a fact in the file, not an approval record.
  [FR-024, FR-025, FR-033, SC-012]
- Q4: What does "marks the affected segments stale" mean in `krate-demo status`? -> A: every recording is stale after a new build, as
  today, and only `catalog-diff` names the affected segments. No change to `status`. [FR-035, SC-014, SC-034]
- Q5: Does the validator hold an in-depth file to the talk-then-listen order? -> B: a warning rule when a `feature_deep_dive` or
  `sound_design_tutorial` file has no segment with a narration wait followed by a note. The file can still be run. [FR-019, SC-033]
- Q6: Which old snapshot does `krate-demo metadata` keep? -> B: one previous-snapshot file, replaced only when the plugin version
  changes. A change between two builds of one version is only printed. [FR-028, SC-014, SC-035]
- Q7: What can the user do about a thumbnail they do not like? -> A: nothing inside the application. The user keeps their own picture
  outside `publish/`; the guide says so. No setting. [FR-049, FR-052, FR-064, SC-020, SC-022, SC-036]
- Q8: Who decides whether subtitles are drawn into the picture of a preset export? -> A: the project, with `drawSubtitles` in
  `render-configuration.json` for all presets, default on. No new member. [FR-053, SC-036]

## Decisions this spec makes (DS)

- **DS1. `short_feature_walkthrough` stays valid as an eighth value.** Every existing file, both Profundum walkthroughs included,
  declares it. The seven names of the roadmap are added to it. So no file that is valid today becomes invalid.
- **DS2. A type says what a demonstration is for, not how long it is.** User ruling of 2026-12-27 (Clarifications). The length follows
  from the time the subject needs. What stays is technical: the longest segment, the number of segments, and the length a publishing
  destination takes. The general maximum of 10 minutes was such a hard limit too, so it is raised to what 64 segments can hold.
  `run_differs_from_target` stays: it compares a file with the length its own author wrote down.
- **DS3. "Talk, then listen" needs a member in the file.** The roadmap leaves this decision to this spec (:1871-1873). Today the
  time after the voice is written from an estimate. When the recorded voice is longer than the estimate, P14 spreads the missing
  time over all hold points of the segment (`src/narration/holds.ts:21`), also over those after the note has started, so the voice
  talks over the sound it announced. A template alone cannot prevent this.
  - The smallest member that solves it is a flag on the existing `wait`. No new action type, no second narration entry in a segment,
    no new timeline model. The wait keeps its `durationMs`, so the planned timeline and the dry run without a voice stay as they are.
  - A wait is only made longer, never shorter. A voice shorter than planned leaves a longer pause before the sound.
  - The roadmap names this as open; it is decided in Clarifications, Q1.
- **DS4. `schemaVersion` of the demo file stays 1.** The additions are new enum values and one optional member. This is the rule of
  P12, P14 and Phase 18: an old file means what it meant before, and an older build refuses a new one, because the schema is closed.
- **DS5. "Fails the validation of every existing file that uses it" is the check of `catalog-diff`, not a new error in `validate`.**
  A changed default or a renamed value leaves a file formally valid against the new catalog, and `validate` rightly accepts it: it
  has one snapshot and cannot know a change. The check that has both snapshots reports such a file as failed, by name.
  - A file passes again when its `pluginVersion` names the new version. The existing rule `plugin_version_differs` already asks the
    author to set it "once the actions are checked against that build" (`src/validator/rules.ts:220-223`). Then only the validator
    decides. No record is kept, and `run` still asks only for a valid report (S4).
  - Prose is different. A changed description or tag alone does not fail a file; it is listed for a reader (FR-034).
  - This is a reading of a measurable outcome; it is decided in Clarifications, Q2 and Q3.
- **DS6. "Marks the affected segments stale" needs no new staleness rule.** Every recording depends on `plugin-build`
  (`src/project/kinds.ts:46`), so a new build already makes all of them stale, the affected ones included. `catalog-diff` says which
  segments a change affects; `status` says what is stale. A finer rule would trust recordings of an old build (Clarifications, Q4).
- **DS7. `metadata` keeps the snapshot it replaces.** It overwrites the file today (`src/cli/metadata.ts:184-187`), so an old snapshot
  exists only if the user thought of a copy. One previous snapshot is kept beside it, the last one of another plugin version
  (Clarifications, Q6).
- **DS8. A preset only holds what its destination decides:** size, frame rate, codec, audio bit rate, loudness, true peak and maximum
  length. Titles, card lengths, closing lines, subtitles and stem levels keep coming from `render-configuration.json`. For the members
  that both have, the preset wins, and the command prints which ones it replaced.
  - The audio bit rate is a member because the destinations differ: Reels names 128 kbit/s, YouTube recommends 384. The default export
    keeps its 256 kbit/s (P15, Clarifications).
- **DS9. The default export does not change.** Not one byte of its assembly, subtitle file or recorded state differs, so no existing
  project becomes stale through this phase. It also keeps its edit lists, which players handle.
- **DS10. The four files of a preset export are four artifacts, keyed by the preset:** `published-assembly`, `published-subtitles`,
  `published-thumbnail` and `published-video`. "Every artifact is in the manifest with its hash and inputs" (roadmap, cross-cutting), and
  only a recorded hash lets `status` see an edited or replaced thumbnail. They are made in one step from the same inputs, so they are
  recorded together, with the same inputs, and become stale together.
- **DS11. An upright canvas gets its own text layout.** P15's bands are a twelfth of the height, for a wide canvas
  (`src/assembly/timeline.ts:26-39`), and its texts are up to 1824 px wide (`specs/krate-demo-phase15/spec.md:225`), too wide for a
  canvas of 1080 px. The subtitle would also lie at the very bottom, where apps for vertical video draw their own controls. So title,
  picture and subtitle form one centred block. No text covers the plugin's picture, as in P15.
- **DS12. The thumbnail is a recorded frame with the title.** It is computed from the recordings and the demo's title, so it needs no
  member in the demo file and no position from the author. Branding belongs to Phase 23.
- **DS13. Vertical video is 1080 × 1920, not more.** The plugin windows are about 1000 to 1300 px wide; a larger canvas would only
  enlarge them.
- **DS14. A preset export has no edit list.** YouTube and Instagram both ask for that. It is a rule for every preset and no member of
  one, because no destination needs an edit list. Leaving it out carelessly moves the sound against the picture (measured, see the table
  above), so the requirement is stated on the result (FR-051).

## Functional requirements

### A. The formats

- **FR-001.** `demoType` MUST accept exactly these eight values:

  | `demoType` | Roadmap name |
  |---|---|
  | `short_feature_walkthrough` | (exists) |
  | `product_overview` | product overview / introduction |
  | `full_feature_walkthrough` | full feature walkthrough |
  | `feature_deep_dive` | individual feature deep dive |
  | `preset_showcase` | preset showcase |
  | `sound_design_tutorial` | sound-design tutorial |
  | `promotional_clip` | short promotional clip |
  | `feature_update` | new-version feature update |

  `demoType` stays optional. No type has a shortest or a longest length. [user ruling of 2026-12-27; roadmap, Phase 22]
- **FR-002.** The eight values MUST be written once in the code, as a list in `src/validator/`. Tests compare the schema enum,
  `AUTHORING.md`, `FORMAT.md` and `GUIDE.md` with it.
- **FR-003. No length rule.** No rule judges the run duration by the type. The general maximum MUST no longer limit a demonstration:
  `targetDurationMsMax` and `runDurationMsMax` (`src/validator/limits.ts:7-8`) go from 600 000 to 7 680 000 ms, which is
  `segmentsMax` x `segmentDurationMsMax` (64 x 120 s, 128 minutes), so segments that follow each other without a gap never reach it.
  Everything that states or uses the two numbers follows: `FORMAT.md`, the limits in `catalog.json`, the fixtures, and the longest
  timeline while recording (`src/narration/holds.ts:70`). The longest segment stays 120 s, the number of segments 64. The rules
  `duration_out_of_limits` and `run_differs_from_target` stay. [user ruling of 2026-12-27]
- **FR-004. The author decides the length.** The general part of `AUTHORING.md` MUST say: the length is the time the subject needs for
  its audience, every sentence and every sound that does not help the subject is left out, and there is no length to fill or to stay
  under. A length in the request is a wish. When the request gives none, the author plans the segments first and writes their sum into
  `targetDurationMs`. [user ruling of 2026-12-27]
- **FR-005.** `AUTHORING.md` MUST have one template section for each new type, in place of "Not yet templated"
  (`authoring/AUTHORING.md:152`). Each section states the `demoType` value, who it is for, the numbered order of its
  segments, and a worked outline for `example_synth`. No section names a real plugin.
  Each numbered step has a fixed step name, written in code form. The IDs of the outline's segments start with the name of their step
  (`parameter_cutoff`), and the section tells the author to do the same. The orders, with the step names, are:
  1. **product_overview:** `opening`, what the plugin is for, in its default sound; `highlight`, three to five characteristic sounds or
     features, one segment each, without parameter detail; `closing`.
  2. **full_feature_walkthrough:** `opening`, the opening sound; `feature`, one segment per feature of the catalog that the request does
     not exclude, in the order of the plugin's pages, each a baseline and a change; `closing`, which names the features left out.
  3. **feature_deep_dive:** `start`, the feature alone at its starting value; `parameter`, one segment for each of its important
     parameters, each talk, then listen; `together`, two or three parameters together in a musical phrase; `comparison` with the start.
  4. **preset_showcase:** `preset`, one segment per plugin preset: its name and character in one sentence, then a phrase that suits it. No
     parameter change is needed. The same phrase may be used for several plugin presets, so they can be compared.
  5. **sound_design_tutorial:** `result`, the finished sound first; `build`, the build-up from a named starting point, one decision per
     segment, each talk, then listen; `final`, the finished sound again.
  6. **promotional_clip:** `hook`, sound within the first second; `moment`, the strongest two to four moments, at most one short sentence
     per segment; `name`, the plugin's name at the end.
  7. **feature_update:** `news`, what is new, taken from `changes.json` when the pack has it and from the manual; `change`, one segment for
     each new or changed thing; `closing`. [roadmap :1863-1867, :1874-1877]

  The demands on parameter changes that the request text makes of every file today (at least two different parameters, two changes that a
  viewer can see, a page or control shown) move into the templates that need them: `short_feature_walkthrough`,
  `full_feature_walkthrough`, `feature_deep_dive`, `sound_design_tutorial`, and `feature_update` where the new thing is a parameter. What
  "a change that a viewer can see" means is explained once, in the general part. No other template asks for a parameter change.
- **FR-006.** The templates of the in-depth types MUST prescribe the talk-then-listen order (part B): the voice describes the function, a
  narration wait, the synth plays alone, its release ends, and only then the next segment's voice starts. The general part of
  `AUTHORING.md` MUST explain the order and say that the other types may use it but need not. [roadmap :1868-1871]
- **FR-007.** `authoring/examples/profundum/` MUST hold one example for each new type, named `type-<demoType>.json`. Each validates with
  0 errors, 0 warnings and 0 review items.
  - `full_feature_walkthrough`: every feature of the Profundum catalog (15 today) has its own segment, or its name is in the narration of
    the closing segment as left out. `preset_showcase`: at least four plugin presets.
  - `feature_deep_dive` and `sound_design_tutorial`: at least three segments with a narration wait after which a note starts.
  - `feature_deep_dive`: a run duration of at most 150 s. With cards (7 s by default) and held time, the finished video then stays under
    the 3 min of `youtube-shorts`, so lane L22's recordings can be exported for every preset but `square-post`.
  - `feature_update`: shows a change that `plugins/profundum/CHANGELOG.md` really lists, and claims nothing that the changelog or the
    manual does not say. [roadmap :1866, :1887]
- **FR-008.** The pack's example check (`src/authoring/examples.ts`) MUST accept the name class `type-<demoType>.json` beside the two it
  knows (:22, :24). It refuses a file whose `demoType` differs from its name, a name that holds no new type, and an in-depth example
  without a narration wait that is followed by a note. A plugin without some of these examples still gets a pack: the command prints
  one line that lists the types without an example. [roadmap :1866]
- **FR-009.** `GUIDE.md` MUST describe the eight types with one sentence each. Its step 3 no longer says that there is one
  type (:232). Its request text (from :394) MUST hold only what is true for every type:
  - fields to fill in: video type (fixed today, :398), approximate duration (may stay empty, FR-004), audience, tone, depth, musical style;
  - `demoType` with the video type, and `provenance` as today;
  - one sentence that the file must follow the section of `AUTHORING.md` for this type.

  The demands on pages, parameter changes and visible changes leave the request (FR-005), and the guide's explanation of a visible change
  says for which types it matters. Lane T22 uses exactly this text. `tests/unit/guide-doc.test.ts` compares the guide with T22's text
  instead of Phase 16's. Phase 16's own request (`specs/krate-demo-phase16/evidence/trial-rules.mjs`) stays as it is, because its trial
  records and Phase 18's trial depend on it. [roadmap :1889]

### B. Talk, then listen

- **FR-010.** The `wait` action MUST accept the optional member `untilNarrationEnds`, whose only value is `true`. Its meaning, written in
  `FORMAT.md`: this wait lasts `durationMs`, and longer when that is needed to end 300 ms after the recorded narration of its segment.
  [DS3; roadmap :1871-1873]
- **FR-011.** The validator's timeline and a compiled segment without a voice MUST treat a narration wait like any other wait of the same
  `durationMs`. [DS3]
- **FR-012.** The validator MUST have two new rules for it:
  - `narration_wait_not_quiet`, an **error**: at the end of a narration wait an earlier note still sounds (also one that a pedal holds), an
    earlier ramp or sweep still runs, an earlier controller still moves, or an earlier must-complete action or `program_change` still
    settles. [the last three points: Phase 25 FR-037 to FR-039, added 2026-12-27] It uses the test that decides today whether time may be added at a wait's
    end (`quietBefore`, `src/validator/timeline.ts:81`). The finding is at the wait, and its message names the path of the note, ramp, controller
    or action that still runs.
  - `narration_wait_too_short`, a **warning**: the narration entry's `estimatedDurationMs` is longer than the time from the segment's
    start to the wait's end. It has the severity of `narration_overruns_segment`, which judges the same estimate
    (`src/validator/rules.ts:236`). [DS3]

  The error is judged for every narration wait, the warning for the first of a segment only.
- **FR-013.** When a segment with a narration wait is recorded with a current voice file, the missing time MUST be added before that wait
  ends. Missing is the voice's length plus 300 ms (`NARRATION_GAP_MS`) minus the wait's planned end, never less than 0. It is split as
  P14 splits it (`splitHold`), but only over the hold points at or before the wait's end. The wait's own end is always one of them; a
  marker at the same moment does not take its place. The 300 ms count for the last segment too. The first narration wait of a segment
  decides; a later one adds nothing. When other actions follow the wait at the segment's last moment, the wait's end keeps its own hold
  point beside the segment's end, so that these actions move too. [DS3; P14 DS8]
- **FR-014.** The limits of P14 MUST stay: 10 000 ms per hold point while recording, the longest segment, the longest timeline. When one
  would be passed, the file's timing is used and the existing misfit line names the numbers. [P14 DS8]
- **FR-015.** After the recording, the picture may freeze at the end of a narration wait as at a holdable marker, for at most 3000 ms
  (`FREEZE_HOLD_MAX_MS`). For a segment with a narration wait, the missing time MUST be judged against the **recorded** end of that wait
  and spread only over freeze points at or before it.
  - The recorded end in content time is `sample * 1000 / capture.audio.sampleRate` of the action after the wait in the execution log
    (`ActionRecord`, `src/engine/execution-log.ts:92-97`). `sample` already counts from the content's start and holds the live holds
    (`src/engine/segment.ts:1589-1590`), so `content.startSample` is not subtracted, unlike for a marker in `fit.ts`.
  - A live action (a page, a plugin preset) also uses `sample`, the planned moment, and not `started.sample`, the moment it was issued: the
    wait ended at the planned moment.
  - The action is found by its index in the segment, not by its whole path, which holds the segment's index. When the wait is the last
    action, its end is the content's end.
  - When the points cannot take the time, the segment is `needs_rerecording` or `does_not_fit` by P14's rule. [P14 FR-028, FR-032]
- **FR-016.** Without a current voice file, the file's own timing MUST apply, as today. [P14]
- **FR-017.** A segment without a narration wait MUST be planned, held and laid out as before this phase, value for value. [DS4]
- **FR-018.** The holds of a narration wait MUST appear in the existing places: the dry run's hold lines, the execution log's
  `narrationTiming` and the assembly's held pieces. `import-voice` names a freeze there `at the narration wait`. The versions of these
  contracts do not change. [P14, P15]
- **FR-019.** The validator MUST have the **warning** rule `narration_wait_missing`: the `demoType` is `feature_deep_dive` or
  `sound_design_tutorial` and no segment has a narration wait after which, in the same segment, a note starts (the test of FR-008). One
  such segment is enough. The finding is at `/demoType`, and its message and fix hint describe the talk-then-listen order. It is judged
  only when every segment of the file resolved. It is never an error: the file can still be run. No other type has the rule. [Q5]

### C. A new version of the plugin

- **FR-020.** `krate-demo catalog-diff <old snapshot> <new snapshot> [--demo <demo.json>]...` MUST exist. It takes files, not a project. It
  only reads: it starts no host and no other program, takes no lock and writes no file. [roadmap :1874-1876]
- **FR-021.** It MUST print the change list on standard output: parameters, parameter values, plugin presets and presentation elements
  added, removed, renamed or changed, and the other lines the list has today (version, bundle, pages, features, hints, patterns,
  pronunciation, covered elements, and `midi`: what the plugin listens to, Phase 25). The list has one implementation, `src/metadata/diff.ts`, which `krate-demo metadata` uses too. No difference
  prints `no change`. [roadmap :1874-1875]
- **FR-022.** The change list MUST be extended:
  - **Values** of a list parameter, compared one by one. The same name with another normalized value is `changed`. The same position with
    another name, in lists of the same length, is `renamed`. Else a value is `added` or `removed`. Today one line compares the names only
    (`diff.ts:71-84`), so a moved value is not seen. The ID of a value's line is its parameter's ID; the line also holds the value's name,
    quoted (the old one, for an added value the new one), and both normalized values for `changed` or both names for `renamed`.
  - **Elements:** another label is `renamed`; every other difference is `changed` with the member's name. An element with another ID is
    one removed and one added; the report does not guess. Today an element gets one bare `changed` line (`diff.ts:184`).
  - **Plugin presets:** a removed and an added ID with the same file hash are one `renamed` line, when exactly one of each has it.
  - **Patterns:** the line says whether the events or only the texts changed. [roadmap :1874-1875]
- **FR-023.** With `--demo`, the command MUST validate each file against the new snapshot, with the validator that `krate-demo validate`
  uses and the plugin build stored in the snapshot. A `run-configuration.json` beside the file is used when there is one, with the
  rules of `validate`; else the defaults. It writes no validation report. [roadmap :1879]
- **FR-024.** For each demo file the command MUST print one verdict line with the file's path:
  - `invalid`: the validator has errors. The rule IDs and pointers follow.
  - `uses changes`: no error, but the file uses an entry that the change list calls removed, renamed or changed in something other than
    prose (FR-034), and its `pluginVersion` is not the new version. So a file that the author has checked and set to the new
    version is `valid` against the same old snapshot. The member is a fact in the file; no approval or check record is kept. [Q3]
  - `valid`: neither.

  A file **uses** a parameter, plugin preset, pattern or element when an action or the `entry` of a segment names it. A demo file holds a
  value only as a number, so it **uses a value** of a list parameter when the `value` of a `set_parameter` or of an `entry` parameter is
  within 0.000001 of the value's `normalizedValue` in the **old** snapshot. That is the validator's step tolerance (`not_a_step_value`,
  `src/validator/rules.ts:85`). Under `invalid` and `uses changes` each affected segment follows, with its ID, the pointer of the member that
  names the entry or holds the number, and the change line. [roadmap :1879-1880, :1893-1894; DS5]

  A file **uses a controller** when a `midi` action or an event of a `play_events` moves it, and a **program** when a `program_change` selects
  one. A `midi` line gives both lists as they were and as they are. Such an action is affected only when the entry for its own controller type,
  number and channel (for a program: its channel) is gone or has another name, default, `parameterId` or, for a program, count. The number
  `target` is a running number and is not compared. A line `added` (the old snapshot had no `midi` member) affects nothing. The pointer is the
  action's, or the event's. [Phase 25 FR-041; added 2026-12-27]
- **FR-025.** When both snapshots have the same plugin version, a file cannot confirm the new build. `uses changes` then stays until the
  file no longer uses the entry, and the line says so. [DS5]
- **FR-026.** A changed **default** also changes the sound of segments that never name the parameter, because every segment starts from the
  default state. The command MUST print this as one note for each changed default, and not count it for a file that does not name it.
- **FR-027.** Exit codes: 0 when every named demo file is `valid`, or none is named; 1 when a file is not, or an input is refused; 2 for a
  usage error. A refused snapshot is named with its reason: not JSON, another `schemaVersion` with both numbers, or the first schema
  problem (`readOldSnapshot`, `diff.ts:31`). Two snapshots of different plugins are refused. When the first has the higher version, a
  warning says so and they are compared as given.
- **FR-028.** `krate-demo metadata` MUST keep the snapshot it replaces as `metadata/plugin-metadata.previous.json`, byte for byte, when the
  new one has another plugin version. When both have the same version, an existing previous snapshot stays as it is, also when the
  bytes differ (another build); that change is only printed, in the change list. There is one such file, not one per version. It is not
  an artifact: `status` does not list it and nothing depends on it. The command prints its path when it wrote it. An old snapshot that
  cannot be read has no known version. It is not kept, and an existing previous snapshot stays. [DS7; Q6; roadmap :1874]
- **FR-029.** `krate-demo validate` and `run` MUST NOT compare snapshots or refuse a file because a plugin entry it uses has changed. A
  file that is formally valid against the project's snapshot stays accepted, with the existing warning `plugin_version_differs` when its
  `pluginVersion` differs. No new error rule exists for a changed entry. Only `catalog-diff --demo` fails such a file. [DS5; Q2]
- **FR-030.** `krate-demo export-pack <projectDir> --out <parentDir> [--changes-from <old snapshot>]` MUST, with the option, add
  `changes.json` to the pack: the change list between the old snapshot and the project's. Without the option the pack has no such file.
  An old snapshot that is refused, or is of another plugin, stops the command before it writes anything. [roadmap :1876]
- **FR-031.** `changes.json` MUST follow `contracts/catalog/change-report.schema.json`, version 1: `schemaVersion`, the plugin's ID, both
  versions, both snapshots' SHA-256, and the change lines in the printed order. It holds no path of the machine. `AUTHORING.md` tells an
  author how to read it, and that the manual, not this file, explains a change. [roadmap :1876-1877; S3]
- **FR-032.** `AUTHORING.md`, `FORMAT.md` and `demo-file.schema.json` MUST stay the same bytes in the pack of every plugin. [P8]
- **FR-033.** `GUIDE.md` MUST describe the regeneration after an update as numbered steps: run `metadata`; run `catalog-diff` with every
  existing demo file; write a new pack with `--changes-from`; give the author the pack, the old file and the output; validate; record.
  It says that every recording is stale after a new build, and that a file which still suits the new version is confirmed by setting
  its `pluginVersion`. [roadmap :1878-1880; plan §1]
- **FR-034.** **Prose** is: description, manual anchors, relations, page and section of a parameter; tags, description and use cases of a
  plugin preset; the texts of a pattern; the description of an element; and every page, feature, hint and pronunciation line, and every
  line of the relation of covered elements. Prose
  lines are in the change list and never change a verdict. Under a file that refers to such an entry they are listed as `to read`. [DS5]
- **FR-035.** `krate-demo status` MUST NOT change for a plugin update: after a new build every recording is stale, as today, with no reason
  that names a changed entry, and `status` does not read the previous snapshot. Only `catalog-diff` names the affected segments.
  [DS6; Q4]

### D. Publishing presets

- **FR-040.** The application MUST ship its presets as data files, `apps/krate-demo/publishing/<id>.json`, one per destination, valid
  against `contracts/assembly/publishing-preset.schema.json`, version 1. The file name is the ID. The members, all required, are
  `schemaVersion`, `id`, `destination` (a name to print), `output` with `size`, `frameRate` and `codec`, `aspectRatio`, `audioBitRate`,
  `targetLufs`, `truePeakDbtp`, `maxDurationMs`, and `source` (where the destination's limits were read, and when).
  `export` and `status` read them from a folder that their dependencies object can replace, as `AssemblyCommandDeps` does for `locate` and
  `fs` (`src/cli/assembly-inputs.ts:44-49`). Only tests reach this; no option, project file or environment variable does.
  [roadmap :1881-1882]
- **FR-041.** These MUST be shipped:

  | ID | Size | Shape | fps | Codec | Audio | Loudness / true peak | Longest video |
  |---|---|---|---|---|---|---|---|
  | `youtube` | 1920 × 1080 | 16:9 | 60 | H.264 | 384 kbit/s | -14 LUFS / -1 dBTP | 15 min |
  | `youtube-shorts` | 1080 × 1920 | 9:16 | 60 | H.264 | 384 kbit/s | -14 LUFS / -1 dBTP | 3 min |
  | `instagram-reels` | 1080 × 1920 | 9:16 | 30 | H.264 | 128 kbit/s | -14 LUFS / -1 dBTP | 15 min |
  | `square-post` | 1080 × 1080 | 1:1 | 30 | H.264 | 256 kbit/s | -14 LUFS / -1 dBTP | 60 s |
  | `web` | 1280 × 720 | 16:9 | 30 | H.264 | 256 kbit/s | -16 LUFS / -1 dBTP | 10 min |

  The first three lengths and audio bit rates are the destination's own. Choices of this spec are: the lengths 60 s and 10 min, the 256
  kbit/s of the last two (the default export's), and the loudness values, because no official target was found. Another number needs no
  code. [roadmap :1881-1884]
- **FR-042.** The schema MUST allow the sizes 1280 × 720, 1920 × 1080, 2560 × 1440, 1080 × 1920 and 1080 × 1080, and only the shape that
  belongs to the size. Frame rate, codec, loudness and true peak have the limits of `render-configuration.schema.json`. The audio bit rate is
  128 000, 256 000 or 384 000. The assembly schema MUST accept the two upright sizes in `settings.output.size` and these three values in
  `format.audioBitRate`, which is fixed at 256 000 today. `render-configuration.schema.json` keeps its three 16:9 sizes and gets no audio
  bit rate.
- **FR-043.** `krate-demo export <projectDir> [--preset <id>]` MUST render one video with the preset's values. One call renders one preset.
  An unknown ID is a usage error, exit 2, whose message lists the shipped IDs with their destinations. [roadmap :1891-1892]
- **FR-044.** All other settings MUST come from `render-configuration.json` or its defaults. For each member that the file sets and the
  preset sets too, the command prints one line that names the member and both values. [DS8]
- **FR-053.** Whether subtitles are drawn into the picture of a preset export MUST be decided by `drawSubtitles` of
  `render-configuration.json`, default `true`, the same for every preset. A publishing preset has no such member, and no new member is
  added anywhere. `subtitles.srt` is written either way. [Q8]
- **FR-045.** The preset export MUST use the same recordings, voice files, narration track, timeline, mix rules, picture quality and
  checks as the default export, with the same refusals and exit codes. It makes no recording. The sound of two presets differs only by
  the final gain, the limiting and the audio bit rate. [roadmap :1891]
- **FR-046.** Before rendering, the command MUST compare the length of the finished video, cards included, with `maxDurationMs`. A longer
  one is refused with exit 1; the message names both lengths and how much of it the cards take. Nothing is cut or sped up.
  [roadmap :1881]
- **FR-047.** The output MUST be `publish/<id>/` in the project: `video.mp4`, `subtitles.srt`, `thumbnail.jpg` and `assembly.json`. All four
  are first written elsewhere in the project and moved into place when the video and the thumbnail have passed their checks, so a failed
  or stopped export leaves the earlier four, and their entries in the manifest, as they were. [P15]
- **FR-048.** The four files MUST be recorded as the artifacts of DS10 with the preset ID as key, after all four are in place. Each has the
  same inputs: the parts `titles`, `timeline` and `narration`, every execution log, screen recording and plugin audio, and the narration
  track. `status` MUST:
  - list the recorded ones with the states it has for every artifact. So a file that was edited or replaced is `modified`, and a deleted one
    `missing`;
  - call all four stale when an input changed, or when the settings in effect now (preset and project, audio bit rate included) differ
    from those in the preset's `assembly.json`; the reason names the settings;
  - say so in one line, and still list the rest, when a preset file cannot be read and the settings cannot be compared;
  - not list a preset that was never exported. Today a keyed kind without an entry is listed as `not-recorded`
    (`src/project/status.ts:112-117`). [DS10; roadmap, cross-cutting "Provenance"]
- **FR-049.** When all four artifacts of the preset are current, their hashes included, and `assembly.json` and `subtitles.srt` hold the
  bytes that would be written, the command MUST print `up to date` and render nothing. Else it makes all four again. The default export
  neither reads nor changes `publish/`; a preset export changes neither `render/` nor `media/subtitles.srt`. The narration track is
  shared: the export that comes first builds it. [DS9, DS10]
- **FR-050.** `preview` MUST stay as it is: one 16:9 preview, without presets.
- **FR-051.** The MP4 of a preset export MUST have no edit list (`elst` box) and its index (`moov`) before the media data. Picture and sound
  MUST stay together as in the default export: a sound is within 16.7 ms of its planned time (P15 SC-017), at 30 and at 60 fps. At most the
  first 1024 samples of the finished sound, 21.4 ms, may be given up for it. The sound's track ends with the assembly's last sample, not
  with the encoder's last whole packet. The assembly says that there is no edit list, in an optional
  member of `format` that the default export does not write, because the renderer reads nothing but the assembly. The check after the
  render reads both facts from the file. [DS14]
- **FR-052.** `GUIDE.md` MUST describe publishing: `krate-demo export <projectDir> --preset <id>`; a table of the shipped presets with
  destination, size, shape, frame rate, loudness and longest video; the folder `publish/<id>/` and its four files, the thumbnail included;
  that a preset replaces settings of `render-configuration.json`; and what to do when a video is too long (shorter cards, a shorter
  file, or another preset). It also says that a thumbnail cannot be chosen: a user who wants their own picture keeps it outside
  `publish/`, because the next export of the preset overwrites a replaced `thumbnail.jpg`. [roadmap :1881-1884; Q7]

### E. Upright video

- **FR-055.** On an upright canvas, title band, picture and subtitle band MUST be one block, centred vertically. For a canvas 1080 px wide
  the title band is 240 px high and the subtitle band 160 px; they lie directly above and below the picture. The picture gets at most
  the full width and the height that is left (680 px on 1080 × 1080, 1520 px on 1080 × 1920). It is placed whole, with its own
  proportions, even sizes, and P15's rule for enlarging in half steps. Opening title and closing lines are centred on their cards.
  [DS11; roadmap :1883-1884]
- **FR-056.** The texts of an upright canvas MUST use these roles, for a width of 1080 px, with P15's font, colour and line breaking:

  | Role | Font size | Longest line | Lines |
  |---|---|---|---|
  | opening title | 72 | 18 characters | 8 |
  | section title | 48 | 27 characters | 5 |
  | closing line | 48 | 27 characters | 3 |
  | subtitle | 48 | 27 characters | 3 |

  P15 counts one em, 0.75 of the font size, for each character (`specs/krate-demo-phase15/spec.md:216-231`). Each line above is then at
  most 972 px wide. The longest title (128 characters) and the longest closing line (80) fit into their lines. [DS11]
- **FR-057.** Subtitle cues MUST be cut for the canvas they are drawn on. So `publish/<id>/subtitles.srt` may have other cues than
  `media/subtitles.srt`; the text and its first and last moment are the same.
- **FR-058.** No drawn text may cover any pixel of the plugin's picture, on any shipped size. [P15] Changed by Phase 23 FR-041:
  a callout, and no other text, may cover a part of the picture for the time of its shot.
- **FR-059.** A wide canvas MUST keep P15's layout, value for value. [DS9] Changed by Phase 23 FR-034, FR-044 and FR-048: during a
  zoom the same place shows a part of the recording, and a strip and a comparison have their own places.

### F. Thumbnail

- **FR-060.** A preset export MUST write a thumbnail, a JPEG with the size of the preset's video. It shows a recorded frame of the plugin,
  whole and with its own proportions, on the video's background, and the title of the demo above it. [roadmap :1883; DS12]
- **FR-061.** The frame MUST be the one in the middle of the recorded content of the longest segment, the first of several equally long.
  It comes from the recording, not from the finished video, so no subtitle or section title is in it.
- **FR-062.** The title MUST stand in the top quarter, in the larger of two sizes at which the whole title fits. On a wide canvas 1080 px
  high: 96 px with 24 characters to a line, or 64 px with 36. On an upright canvas 1080 px wide: 72 px with 18, or 48 px with 27. The
  picture lies in the other three quarters and is not covered. A title fits when it needs no more lines than the quarter holds with its
  lines broken at words. When it fits at neither size, the smaller one is used and lines are filled to their limit, as P15 does. A line is
  as high as its font size.
- **FR-063.** FFmpeg MUST make the thumbnail, with the same tool path, font and stop rules as the video. The thumbnail is checked after
  writing: it decodes, and it has the expected size.
- **FR-064.** Nothing in the application MUST choose another thumbnail: no member, option or project file selects its frame, and a
  `thumbnail.jpg` replaced by hand is not accepted as the artifact. It is `modified`, and the next export of the preset makes all four
  files again (FR-048, FR-049). [Q7] Changed by Phase 23 FR-053 and FR-055: `render-configuration.json` gets the optional
  member `template`, which selects no thumbnail, and the thumbnail shows no template.

### G. Rules for all parts

- **FR-070.** No name of a real plugin, or of its parameters or presets, may appear in `src/`, in `AUTHORING.md`, in `FORMAT.md` or in a
  publishing preset. The lints `check:plugin-names` and `check:no-ai` stay green without a new exception. [roadmap, cross-cutting]
- **FR-071.** `FORMAT.md` and the schema MUST change in the same commit: the `demoType` row and a table of the types, the `wait` section,
  "Capture markers and narration", and the rule table. [roadmap, cross-cutting]
- **FR-072.** No new runtime dependency and no outbound connection. [S1]
- **FR-073.** Phases 17, 18 and 25 change the same documents, rule list and examples. Tests of this phase MUST compare the documents with
  the tables in the code and not fix a total that another phase changes.

## Success criteria

### In the gate (vitest under `tests/unit/`, contract cases with `node --test`)

- **SC-001 Types.** The schema enum, the list in the code, `FORMAT.md`, `AUTHORING.md` and `GUIDE.md` hold the same eight types. A planted
  difference in each of them fails. The three documents name no shortest or longest length for a type. [FR-001, FR-002, FR-005, FR-009]
- **SC-002 No length limit.** For each of the eight types and for no type, a run of 1 s, of 601 s and of 7 680 000 ms (64 segments of
  120 s) has no finding about its length when `targetDurationMs` is the run. A run and a target of 7 680 001 ms have
  `duration_out_of_limits`. `LIMITS` holds `runDurationMsMax` = `targetDurationMsMax` = `segmentsMax` x `segmentDurationMsMax`, and
  `catalog.json` and the limits table of `FORMAT.md` hold the same numbers. A recorded voice that lengthens a run beyond 600 000 ms
  gets its time (`timeline_limit` no longer at 600 000 ms). `AUTHORING.md` says what FR-004 asks. [FR-003, FR-004]
- **SC-003 Existing files.** Before the first code change, a script of the phase base writes the list of findings (rule ID, path, severity)
  of each of these files to a committed fixture; the test compares today's findings with it. The one allowed difference is a file that
  passed the old maximum of 600 000 ms: it is named in the test, and FR-003 is the reason. [DS1, DS4]
  - every demo file in `authoring/examples/` and `tests/fixtures/`, each with the snapshot and context that its own test uses;
  - `rounds/1/demo.json` of `specs/krate-demo/trials/2026-12-18-profundum-phase8-1` and `2026-12-25-profundum-phase16-1`, each against the
    `plugin-metadata.json` of its own record. No test under `apps/krate-demo/` reads these two LLM-written files today.
- **SC-004 Examples.** The seven Profundum examples validate with 0 / 0 / 0 against the committed Profundum snapshot
  `tests/fixtures/demo-files/profundum/plugin-metadata-presentation.json`.
  The pack built from that snapshot has all seven. The test also checks: [FR-007; roadmap :1887]
  - `full_feature_walkthrough`: the features named in `featureIds` and those named in the closing narration are together the catalog's list,
    and none is in both;
  - `preset_showcase`: at least four different plugin presets; the in-depth types: at least three narration waits followed by a note;
    `feature_deep_dive`: a run of at most 150 000 ms;
  - `feature_update`: a fixture row names the version and the exact sentence of the changelog and the parameter or plugin preset that
    shows it. The sentence is found under that version in `plugins/profundum/CHANGELOG.md`, and the example uses that entry.

  What a test cannot judge is in SC-032.
- **SC-005 Example names.** The example check refuses a file whose type differs from its name, an unknown type and an in-depth example
  without a used narration wait, each naming the file. A plugin without type examples gets its pack and one line with the seven types.
  [FR-008]
- **SC-006 Templates.** The outline of each new type, written out for `example_synth` as a fixture, validates with 0 errors. The step names
  are read from the numbered steps of its section: each segment ID starts with one of them, the segments follow the order of the steps,
  and no step is missing. "Not yet templated" is gone. The plugin-name lint is green. [FR-005, FR-006, FR-070]
- **SC-007 Narration wait, plan.** The wait ends at 5000 ms and its end is the only hold point before the sound. Voices of 4000, 4700, 4701,
  9000 and 14 700 ms add 0, 0, 1, 4300 and 10 000 ms, and every action after the wait moves by exactly this time. At 14 701 ms the result
  is a misfit without a hold. With a second hold point before the wait, 4300 ms are split 2150 / 2150. [FR-011, FR-013, FR-014]
- **SC-008 The sound never starts under the voice.** Over 1000 random segments with a narration wait and a voice that fits, no action after
  the wait starts earlier than 300 ms after the voice's end. Over 1000 random segments without one, the plan equals the one that a kept
  copy of the old arithmetic gives. [FR-013, FR-016, FR-017]
- **SC-009 Narration wait, after recording.** From a recorded log without other freeze points before the wait: 3000 ms missing give one
  freeze of 3000 ms at the recorded end of the wait; 3001 ms give `needs_rerecording`. No freeze lies after the wait. The assembly has
  the held piece there, and the plugin's sound goes on no earlier than 300 ms after the voice. The logs have a content start other than
  sample 0, one has a live hold before the wait's end, and one has a live action after the wait that was issued 40 ms late: the freeze
  is at the planned moment in each. [FR-015, FR-018]
- **SC-010 Narration wait, rules.** A note, a note held by a pedal, a ramp, a moving controller, a settling action and a settling
  `program_change` that reach over the wait's end each give `narration_wait_not_quiet` at the wait, and the message holds the path of what
  still runs. An
  estimate 1 ms over the wait's end gives `narration_wait_too_short`; one equal to it gives nothing.
  [FR-010, FR-012]
- **SC-011 Change list.** Two snapshots with one planted change of each kind in FR-021 and FR-022 give exactly the expected lines, in order.
  Two equal snapshots give `no change`. A moved value, a relabelled element and a renamed plugin preset each give one line with the right
  word. [FR-021, FR-022]
- **SC-012 Changed entries.** The new snapshot has a higher version. [FR-022 to FR-027, FR-034; roadmap :1874-1880, :1893-1894]
  - **One parameter with another default.** Of five demo files, two name it. The report names the parameter and holds exactly one note for
    the changed default. Exactly these two files are `uses changes`, by name, with the right segments and pointers, and the exit code is 1.
    After one of them gets the new `pluginVersion`, it is `valid`. With equal versions it stays `uses changes`. A changed description
    alone fails no file.
  - **Every other kind.** One demo file for each row, with the segment's ID and the pointer checked:

    | Planted change | The file uses it in | Verdict | Pointer |
    |---|---|---|---|
    | a value renamed, same number | `set_parameter` | `uses changes` | `/segments/<i>/actions/<j>/value` |
    | a value moved; the old number is no step any more | `set_parameter` | `invalid`, `not_a_step_value` | the same |
    | two values with exchanged numbers | `entry` | `uses changes` | `/segments/<i>/entry/parameters/<k>/value` |
    | another value of the same parameter renamed | `set_parameter` | `valid` | none |
    | a plugin preset with another file hash | `load_preset` | `uses changes` | `/segments/<i>/actions/<j>/presetId` |
    | the same | `entry` | `uses changes` | `/segments/<i>/entry/presetId` |
    | a pattern with other events | `play_pattern` | `uses changes` | `/segments/<i>/actions/<j>/patternId` |
    | a pattern with other texts only | `play_pattern` | `valid`, listed as `to read` | the same |
    | an element with another label | `presentation` | `uses changes` | `/segments/<i>/actions/<j>/elementId` |
    | a controller with another default | `pitch_bend` | `uses changes` | `/segments/<i>/actions/<j>` |
    | the same | an event of `play_events` | `uses changes` | `/segments/<i>/actions/<j>/events/<k>` |
    | another controller's default, and every `target` number | `pitch_bend` | `valid` | none |
    | a covered relation changed | any | `valid` | none |
- **SC-013 Removed parameter.** With the parameter removed, both files are `invalid` with `unknown_parameter`, by name, exit 1. [FR-024]
- **SC-014 Stale after the update.** In a project with two recorded segments, of which one uses the parameter, `metadata` with the new
  build of a higher version makes the recordings of both stale in `status`; `metadata/plugin-metadata.previous.json` holds the old bytes; `catalog-diff` with
  the project's file names only the one segment as affected. A second `metadata` with the same build leaves the previous snapshot.
  [FR-028; DS6; roadmap :1893-1894]
- **SC-015 It only reads.** The folders of all inputs of `catalog-diff` are listed before and after: nothing is added, changed or removed,
  and no process is started. Snapshots that are not JSON, have version 2, have a broken shape or are of another plugin each give exit 1
  and their reason. [FR-020, FR-027]
- **SC-016 Pack with changes.** With `--changes-from` the pack has a `changes.json` that validates against its schema and holds the lines that
  `catalog-diff` prints. Without it, no such file. The three shared documents have the same bytes for two plugins. No path of the machine
  is in `changes.json`. [FR-030 to FR-032]
- **SC-017 Presets are valid.** Every file in `publishing/` validates, its name equals its `id`, its shape equals its size, and the five have
  the values of FR-041. Planted files with a wrong shape, an audio bit rate of 192 000, an unknown member and version 2 are refused.
  [FR-040 to FR-042]
- **SC-018 Layout.** For the editor sizes of P15 SC-010, on all five canvas sizes: the picture is whole, each side is at most one pixel from
  the size its proportions ask for, and no text rectangle, counted at one em per character and full line height, meets the picture or
  leaves the canvas. Tested with titles of 1 and 128 characters, closing lines of 80 and a narration of 2000. On each canvas the cues
  joined give the cleaned narration, no line is longer than the limit of that canvas (42 or 27 characters), and the first start and the
  last end of each narration are those of `media/subtitles.srt`. [FR-055 to FR-058]
- **SC-019 Default export and preview unchanged.** Before the first code change, the phase-base code exports and previews a named set of
  projects made by `buildAssemblyProject` (`tests/helpers/assembly-project.ts`). The texts of `assembly.json`, `preview-assembly.json` and
  `subtitles.srt` are committed under `tests/fixtures/assembly/default-export/`, with the commit they come from. Today's export and
  preview of the same projects give the same texts, byte for byte. [DS9, FR-050, FR-059]
  - The set: a narrow and a tall editor (800 × 1035), a two-line section title, a narration of several cues, and one
    `render-configuration.json` each with 1280 × 720 and with 2560 × 1440.
  - The hashes in `files` are digests of generated sound files. In both texts they are replaced by one fixed word before the comparison, so
    no digest over float samples is pinned; everything else counts.
  - The fixture is never written again by later code. A planted change of one wide placement and of one cue makes the case fail.
- **SC-020 Preset export flow** (with the fake FFmpeg of the unit tests). The presets of the test lie in its temporary folder (FR-040), so
  no tracked file is edited. [FR-040, FR-043 to FR-049, FR-051; DS10]
  - Two presets write only their own folder; recordings, voice files, logs and `render/` keep their hashes. A second call prints
    `up to date` and starts no render.
  - The manifest holds the four artifacts of each preset, with hash and inputs.
  - A changed preset value (size, loudness, audio bit rate, one at a time), a changed title and a new recording each make all four `stale`
    in `status` and lead to a new render.
  - An edited `thumbnail.jpg`, an edited `subtitles.srt` and an edited `video.mp4` are `modified` in `status`, a deleted thumbnail is
    `missing`; each leads to a new render, after which all four are `current`.
  - `status` never lists a preset that was not exported. A failed check and a stop leave the earlier four files and entries.
  - With `targetLufs` and `output.frameRate` in `render-configuration.json`, exactly two lines are printed, one for each member with both
    values. Without such a member there is none.
  - The `audio` members of the assemblies of two presets are equal. Of what shapes the sound, only the target loudness and true peak in
    `settings` and `format.audioBitRate` may differ; the encoder gets the preset's bit rate.
  - A preset that is no JSON, breaks the schema or has version 2 gives exit 1 with the file and the place, and writes nothing. The default
    export then still works, and `status` prints its line and the rest of the list.
  - An unknown ID gives exit 2 and the list.
- **SC-021 Length limit.** With a preset of the test's own, a video exactly as long as `maxDurationMs` is rendered; one frame more is
  refused before FFmpeg starts, with both lengths and the time of the cards. [FR-046]
- **SC-022 Guide.** `guide-doc.test.ts` finds the regeneration steps, the preset table with the values of `publishing/`, what FR-052 asks
  for, and every usage line as the code prints it. The request text is lane T22's, character for character. It has a field for the video
  type and names no action type, no page, no control and no parameter change, so it contradicts no template, `preset_showcase` included.
  Each template that FR-005 names for them holds these demands. [FR-005, FR-009, FR-033, FR-052]

- **SC-033 In-depth warning.** For `feature_deep_dive` and `sound_design_tutorial` each: a file with no narration wait, and one whose only
  narration waits are followed by no note, have exactly one `narration_wait_missing`, a warning at `/demoType`, and are still valid and
  run. With one narration wait followed by a note there is none. The other six types and a file without `demoType` never have it, and
  the outlines of SC-006 do not. [FR-019]
- **SC-034 Only `catalog-diff` judges a change.** In the project of SC-014 before the file's `pluginVersion` is changed, `validate` of the
  file that `catalog-diff` calls `uses changes` exits 0 with the warning `plugin_version_differs`, and `run` accepts it. `status` gives
  both segments the same state and reason, names no changed entry, and gives the same output when the previous snapshot is removed.
  [FR-029, FR-035]
- **SC-035 Previous snapshot.** `metadata` with a build of the same version and another bundle hash leaves an existing previous snapshot
  byte for byte, creates none where there was none, and prints the change. A build of another version replaces it with the snapshot
  that was current. [FR-028]
- **SC-036 Subtitles and thumbnail have no new setting.** With `drawSubtitles: false` in `render-configuration.json` the assemblies of two
  presets draw no subtitle and both write `subtitles.srt`; without the member both draw them. A planted preset file with
  `drawSubtitles` is refused. `render-configuration.schema.json` has the same bytes as at the phase base. [FR-053, FR-064]
  Changed by Phase 23 FR-053: the schema gets the optional member `template`, and without that member it has the stored bytes
  when both are written with `JSON.stringify`.

### Scripts and review (build stage, outside the gate and CI)

- **SC-031 Lane scripts.** The build agent runs `node --test "specs/krate-demo-phase22/evidence/*.test.mjs"` on planted records in a temporary
  folder. No plugin, host or FFmpeg is started. Each of these planted faults makes the check it belongs to fail, and the same record
  without the fault passes: [SC-027 to SC-029]
  - T22: a file whose `demoType` is not the requested one; a file that passes in round 7 (round 6 passes); an edited reply; an in-depth file
    with two narration waits followed by a note (three pass), and the fixed sentence for it in the next message; a `feature_update` record
    without the origin of its old snapshot, and one whose `changes.json` has equal versions;
  - E22: a recording whose hash changed; a wrong size, frame rate, loudness and audio bit rate; an edit list; a project whose finished
    video would be too long, which gives exit 2 before any export; a missing user answer and a "no";
  - L22: a first note 299 ms after the voice's end (300 ms passes); a segment whose wait is followed by no note; a missing user answer.
- **SC-032 Review of the update example.** `evidence/records/examples-review.md` lists every narration sentence of
  `type-feature_update.json` with the line of the changelog or the heading of the manual it rests on. The compliance reviewer reads both
  and finds no sentence without support. [FR-007]

### With real FFmpeg (opt-in, `npm run test:assembly`, `tests/assembly-real/`)

An agent may run it, alone, on generated recordings in a temporary folder. It is not in the gate.

In decoded frames a pixel counts as drawn when it is more than 8 of 255 code values from the background (P15 SC-021).

- **SC-023 Presets from one set of recordings.** `youtube`, `youtube-shorts`, `instagram-reels` and `web` are exported from one generated
  recording set. [FR-041, FR-043, FR-045, FR-051; roadmap :1891-1892]
  - `ffprobe` reads each preset's size, frame rate, codec and shape. The bit rate it reads for the sound is within 5 % of the preset's.
  - The loudness of each is within 1 LU of its target with a true peak at or under its limit (P15 SC-020's measure).
  - The durations of the picture and of the sound are within one frame of the assembly's: 16.7 ms at 60 fps, 33.4 ms at 30.
  - The file has no `elst` box, and `moov` comes before `mdat`. The default export of the same project still has its edit lists.
  - A click at the first sample of each voice file is within 16.7 ms of its planned time, counted from the first picture frame, at 30 and
    at 60 fps. In a positive control with `-use_editlist 0` as the only change, the same measure fails at 30 fps.
- **SC-024 Upright picture.** In decoded frames of `youtube-shorts` and `square-post`, each edge of the plugin's picture is within 2 px of the
  assembly's placement, and every drawn pixel outside the picture lies in the title band or the subtitle band. [FR-055, FR-058]
- **SC-025 Thumbnail.** For all five presets the file is a JPEG of the video's size and shows the frame of FR-061 (read from a frame number
  drawn into the generated recording). The picture's edges are within 2 px of its placement, and every drawn pixel outside it lies in the
  top quarter. With a title of 128 characters, the lines given to FFmpeg join to the whole title, and the box of each line holds drawn
  pixels. [FR-060 to FR-063]
- **SC-026 Voice, then sound.** A generated recording has a narration wait and a voice that needs 2000 ms more than the wait has. The voice is a
  tone of 440 Hz, the plugin's sound after the wait a tone of 3000 Hz, and the plugin's level is measured in the finished video behind a
  band filter around 3000 Hz. [FR-015]
  - From 10 ms after the wait's planned end to 300 ms after the voice it is at least 60 dB under its level after the wait.
  - From 10 ms after its planned start it is within 1 dB of the level that the assembly's gain curve gives for that moment.

### In lanes

- **SC-027 Trials.** For each of the seven new types one trial passes, after at most five paste-backs: a file with the requested `demoType`,
  the `provenance` the request asks for and 0 errors. For the two in-depth types the file also has at least three segments with a
  narration wait after which a note starts. The request is the one of `GUIDE.md` with its fields filled in. The record of
  `feature_update` has a `changes.json` with two different versions. Seven passing records exist. [FR-006, FR-009; roadmap :1889-1890]
- **SC-028 A real project under three presets.** The recordings of one real Profundum project are exported as `youtube` (16:9, 60 fps, -14
  LUFS), `instagram-reels` (9:16, 30 fps, -14 LUFS) and `web` (1280 × 720, 30 fps, -16 LUFS). Each of size, shape, frame rate, loudness and
  audio bit rate thus takes at least two values. The measures of SC-023 that need no generated click hold. The Reels file is at most
  300 MB and 25 Mbit/s. The hashes of all recordings are the same before and after. The user accepts the upright video and the
  thumbnails of `youtube` and `instagram-reels`. [roadmap :1891-1892]
- **SC-029 A real talk-then-listen recording.** `type-feature_deep_dive.json` for Profundum is recorded with voice files. In every segment with
  a narration wait, the first note after it starts at least 300 ms after the voice's end, measured from the execution log and the
  assembly. The user says whether the pace is right. [roadmap :1868-1871]

### In CI

- **SC-030.** The `demo-ci.yml` run of the roadmap's one pull request is green: `orchestrator-windows` runs SC-001 to SC-022 and SC-033 to SC-036 with the new
  contract cases (its globs already cover `contracts/assembly/` and `contracts/catalog/`), and `native-windows` is green without a change.
  PENDING-CI until then.

## Lanes that need the user or the main loop

No agent of the build stage runs any of them, and none is in a gate. Each is a script under `specs/krate-demo-phase22/evidence/` with an entry
in `evidence/lanes.md`. Scratch: `F:/tmp/krate-demo-phase22/`. `<records>` is `specs/krate-demo-phase22/evidence/records`.

| Lane | Who | What the user does first | What is run | Record |
|---|---|---|---|---|
| B22, build | main loop | Closes every host that has Profundum loaded | `lane-b22.mjs`: builds the Krate Demo host and the Profundum bundle in `build/krate-demo-probes` (both install switches OFF), then runs `metadata` and `export-pack`, with and without `--changes-from` | `<records>/lane-b22/` |
| T22, seven trials | user | Opens a new chat of an LLM of their choice for each type and gives it only the pack, `manual.html` and the request of `GUIDE.md`, fields filled in. Saves each whole reply to a file | `trial.mjs start <type>`; for each reply `trial.mjs round <record> <reply file>`; `trial.mjs --check <record>` | `specs/krate-demo/trials/<date>-profundum-phase22-<type>-<n>/` |
| E22, three presets | main loop, then user | Looks at the upright video and the two thumbnails and answers yes or no, with a reason for a no | `lane-e22.mjs run <kept project>`: computes the length of the finished video first and stops with exit 2 when it passes the shortest `maxDurationMs` of the three presets; copies the project to the scratch folder, exports the three presets there and measures; `lane-e22.mjs judge` | `<records>/lane-e22/` (measures and hashes, no video) |
| L22, talk then listen | main loop on the user's desktop, then user | Supplies one voice file for each narration entry, in a folder outside the repository. Unlocks the desktop, turns notifications off, leaves mouse and keyboard alone. Watches the video afterwards | `lane-l22.mjs prepare`, then `run --voices <folder>`, then `judge` | `<records>/lane-l22/` (logs, times, answers) |
| CI | user | Opens the roadmap's one pull request | `demo-ci.yml` | a line in `<records>/ci.md` |

**Rules of T22**
- The rules of P8 FR-050 to FR-055 apply: the manual whole, the reply unedited, no fact about the plugin in the request, a file that
  validates in round 6 at the latest. The script reuses P8's `runRound`, `countTrial` and `extractJsonBlock`
  (`specs/krate-demo-phase8/evidence/`). Its request is the text of `GUIDE.md` (FR-009) with the fields filled in; it adds nothing.
- A valid file does not pass when it has another `demoType` than requested or lacks the `provenance` that was asked for. For the two in-depth
  types it also does not pass with fewer than three segments that have a narration wait after which a note starts. The next message is a
  fixed sentence that names what is missing, and it counts as a paste-back, as in P16's trial.
- The request for `feature_update` comes with a pack that has `changes.json`. Its old snapshot is a real one of an earlier version if there is
  one, else the current one, changed by the script: a parameter and a plugin preset taken out, a lower plugin version and another bundle
  hash. `changes.json` then has the version line, the bundle line and the two `added` lines, as after a real update. (Every committed
  Profundum snapshot has version 1.1.3.1, so this is the likely case.) The record says which. In the second case
  the resulting file claims something untrue about the plugin; it is a test and is not recorded or published.
- A trial over the bar is a fault of the specification or the catalog. It is fixed there, and a new trial of this type runs with a new
  pack. The trials of other types stay valid unless their template or a rule they broke changed.
- The trials may be done on different days and in any order.

**Not needed:** pluginval (no plugin code changes), `tools/gen-screenshots.js`.

**Order:** code and gate; B22; T22; E22 and L22, one at a time; CI. E22 needs a kept project with recordings: P16's, which the user may have
kept in a folder of their own, or the one below `F:/tmp/krate-demo-phase16/profundum/`. If neither is usable, L22 runs first and E22 takes
its project: its run is at most 150 s (FR-007), which is inside the limits of all three presets.

**Restarts:** a changed template restarts T22 for that type. Changed hold arithmetic restarts L22. A changed upright layout or thumbnail
restarts the user's part of E22.

## Contracts

| Contract | Version | Change | Writer | Reader and version check |
|---|---|---|---|---|
| `contracts/demo-file/demo-file.schema.json` | 1, stays | seven values of `demoType` (:15); `untilNarrationEnds` on `wait` (:122). `FORMAT.md` changes with it: the `demoType` row (:146), a table of the types, `wait` (:336), "Capture markers and narration" (:1358), the rule table (:1401) | the author | the validator, before the schema |
| `contracts/validation-report/` | 1, stays | three more rule IDs | the validator | its readers, as today |
| `contracts/catalog/catalog.schema.json` | 1, stays | no new member; two numbers in `limits` (FR-003) | `export-pack` | the author; the contract test |
| `contracts/catalog/change-report.schema.json` | 1, **new** (`urn:krate-demo:change-report:v1`) | the file `changes.json` | `export-pack --changes-from` | the author; the exporter validates it before writing |
| `contracts/assembly/publishing-preset.schema.json` | 1, **new** (`urn:krate-demo:publishing-preset:v1`) | the files in `publishing/` | this repository | `export` and `status`: the version first, then the schema |
| `contracts/assembly/assembly.schema.json` | 1, stays | the two upright sizes in `settings.output.size`, which refers to the render configuration's list today (:232); three values of `format.audioBitRate`, one today (:62); an optional member of `format` for a file without an edit list | `export` | `readAssembly`, as today |
| `contracts/project/project.schema.json` | 1, stays | the four keyed kinds of DS10 (:20-22) | the project manager | as today; an older build refuses a manifest that has one |
| `contracts/plugin-metadata/plugin-metadata.schema.json` | 1, stays | none | `metadata` | `catalog-diff` and `export-pack` check the version of each file and print both numbers |

`render-configuration.schema.json`, the host protocol, the capture record, the execution log, the narration contracts and the Presentation
API do not change.

## Safety

- **Plugins.** No gate test and no FFmpeg test loads a plugin. Lanes B22 and L22 load Profundum by its full path from
  `build/krate-demo-probes/VST3/Release/`, never from a system VST3 folder. Both install switches of that tree are OFF.
- **Settings.** Every host start of a lane uses the settings redirection that `run` and `metadata` already have, so the user's editor zoom,
  plugin presets and update state are neither read nor written.
- **Files.** `catalog-diff` writes nothing. `export --preset` writes only below `publish/<id>/`, the project's work folder, the narration
  track and the manifest. The ID must be in the shipped list before it becomes part of a path. `export-pack` keeps its rules for the
  target folder. Tests write to a temporary folder of their own. E22 works on a copy, so the kept project is not touched.
- **Processes and notes.** FFmpeg runs under P15's time limits and stop rules. Recording keeps Phase 10's abort: notes off, host stopped, no
  process left. A narration wait adds only quiet time, so no note is held longer by it (FR-012).
- **What a test must never touch:** a system plug-in folder, `C:/ProgramData/Krate Audio`, the user's settings, the user's voice folder, a
  kept project, an earlier trial's record, the network.
- **Privacy.** No record names the user's folders. The scripts replace them in every line, as P16's do.
- **Meaning, not position.** No coordinate enters the demo file, the catalog, the snapshot or the change report, and no input is injected. The
  places of parts E and F are computed by the application and appear only in the assembly.

## Edge cases

| Case | What happens |
|---|---|
| A type the application does not know | The existing schema finding lists the allowed values |
| Segments out of order, or a segment that breaks the schema | Their own errors, as today |
| A promotional clip of ten minutes, or a tutorial of an hour | Valid; its length is the author's decision (DS2) |
| In-depth file whose only narration waits have no note after them | Valid, with the warning `narration_wait_missing` (FR-019) |
| Narration wait at the segment's end, nothing after it | Allowed; the voice and its 300 ms end inside the segment |
| Two narration waits in one segment | The first decides; the second is a normal wait |
| Voice much shorter than the wait | A longer pause before the sound |
| Voice needs more time than the holds allow | The misfit line with the numbers. The file's timing is recorded and `export` refuses the segment (P14) until the text, the file or the voice changes |
| Voice replaced after the recording | A freeze of at most 3000 ms at the wait, else `needs_rerecording` |
| Voice file missing, unreadable or for an older text | P14's states: the file's timing applies, `export` refuses |
| Unknown parameter, plugin preset, pattern or element; a ramp on a parameter that is not automatable | The existing errors, in `validate` and in `catalog-diff --demo` |
| Demo file of another plugin given to `catalog-diff` | `invalid`, with the existing rule for the plugin ID |
| Demo file missing or not JSON | Named with its reason, exit 1; the other files are still judged |
| Old snapshot without presentation elements, new one with | All elements are `added` |
| Snapshot of another contract version | Refused with both version numbers; nothing is compared |
| `metadata` fails half way | The snapshot stays as it was; the previous snapshot, when it is replaced, is written in the same step as the new one |
| `metadata` with another build of the same version | The previous snapshot stays; the change is only printed (FR-028) |
| An old demo file is run without `catalog-diff` | `validate` decides, with its existing warning `plugin_version_differs`. `catalog-diff` is no gate (S4) |
| Plugin crash or hang, editor closed during a run, recorder not running, notes left on after an abort | Unchanged, Phases 10 to 13. This phase adds no host call |
| Preset file broken or of another version | `export --preset` names the file and the place, exit 1, nothing is written; the default export is not affected; `status` says that the settings were not compared |
| A published file edited, replaced or deleted by hand | `modified` or `missing` in `status`; the next `export --preset` makes all four again |
| The process ends between two of the four moves into place | The hashes no longer match, or a file is missing, so `status` shows it and the next export makes all four again |
| `assembly.json` of a preset unreadable or of another version | `status` calls it `modified` and the other three stale with this reason; `export` renders again |
| Export stopped during a render | Exit code and cleanup of P15; the earlier four files stay |
| Another command holds the project | The existing lock line, exit 6 |
| Very tall editor on 1080 × 1080 | The picture gets smaller, at most 680 px high, and is never cut |
| Silent recording | P15's path for silence; no loudness is claimed |
| Title empty after cleaning | The thumbnail has only the picture |

## Existing repo pieces

| File | Use |
|---|---|
| `contracts/demo-file/demo-file.schema.json:15`, :122-130 | change: enum, `wait` |
| `src/validator/semantic-segments.ts:93-114` | reuse: the two rules on the run, with the new maximum |
| `src/validator/limits.ts:5-15` | change: two numbers (FR-003) |
| `src/validator/rules.ts` | change: three rows |
| `src/validator/timeline.ts:81-113` | reuse `quietBefore`; change `liveHoldPoints`: the end of a narration wait keeps its own place |
| `src/validator/quality.ts:78-95` | change: `narration_wait_too_short` beside `narration_overruns_segment` |
| `src/narration/holds.ts:16-82` | change: missing time and hold points up to the narration wait |
| `src/narration/fit.ts:47-100` | change: freeze point at the narration wait, judged on its recorded end; `SegmentLog` (:21) also has to read the log's `actions` |
| `src/engine/apply-holds.ts:29`, `src/engine/compile.ts:349-358` | reuse: a hold at a wait's end exists already |
| `src/metadata/diff.ts` | change: values, elements, renamed plugin presets, patterns |
| `src/cli/metadata.ts:177-187` | change: keep the previous snapshot |
| `src/cli/usage.ts:16-64`, `run.ts:60-91`, `help.ts:5-30` | change: one command, two options |
| `src/cli/validate.ts:20-33`, `validation-inputs.ts:112-150` | reuse the reading of the run configuration and the validation context |
| `src/authoring/build-pack.ts:67-122`, `catalog.ts:23-52`, `examples.ts:22-190` | change: `changes.json`, the name class |
| `src/assembly/constants.ts:34-40`, `text.ts:39-90`, `timeline.ts:26-39`, `cues.ts:16`, :40 | change: roles and places come from the layout of the canvas, not from one constant |
| `src/assembly/configuration.ts:54-79` | change: settings with a preset laid over them; reuse `changedSettings` |
| `src/assembly/build.ts:27`, `graph.ts:76-90`, `audio.ts:218-219`, `check.ts:105` | change: audio bit rate and "no edit list" in the format, their arguments, and the check of the boxes; the size and the frame rate come from the settings already |
| `src/assembly/render.ts:100-125` | reuse. It empties `render/.work` before it reads the assembly (:103-104), so the plan chooses another place for the four files of FR-047 |
| `src/cli/export.ts:31-81`, `assembly-inputs.ts:169-218` | change: the preset path; the default path stays |
| `src/cli/status.ts:62-93` | change: compare each `publish/<id>/assembly.json` too; it gets a dependencies object for the folder of the presets |
| `src/project/kinds.ts:5-140`, `status.ts:112-117` | change: four kinds, one key domain. `status.ts:113` takes every key that is not a demo segment for a narration segment, which is wrong for a preset |
| `authoring/AUTHORING.md:130-161`, `authoring/FORMAT.md`, `GUIDE.md:232`, :398 | change |
| `tests/unit/authoring-doc.test.ts:114-115`, :997, :1089, `schema-findings.test.ts:156`, `contracts/demo-file/fixtures/invalid/demo-type-unknown.json` | change: they state that six types have no template or value. Their purpose stays: every type is documented, and an unknown one is refused |
| `tests/unit/guide-doc.test.ts:45`, :143 | change: the request is Phase 22's; the video type is a field |
| `tests/helpers/assembly-project.ts:145` | reuse: the projects of SC-019 |
| `specs/krate-demo-phase8/evidence/lane-common.mjs`, `lane-t8-trial.mjs:205` | reuse in the trial script, unchanged. P16's `trial.mjs:50` fixes the name `phase16` and is not used. This phase changes no file of P16 |

## New components

| File | Purpose |
|---|---|
| `src/validator/demo-types.ts` | the eight types |
| `src/cli/catalog-diff.ts` | the command |
| `src/metadata/changed-uses.ts` | which segments of a demo file use which changed entries; pure |
| `src/assembly/layout.ts` | places and text roles for a wide and an upright canvas; pure |
| `src/assembly/publishing.ts` | reads the presets and lays one over the settings |
| `src/assembly/thumbnail.ts` | the thumbnail |
| `contracts/catalog/change-report.schema.json`, `contracts/assembly/publishing-preset.schema.json` | the two new contracts, with fixtures and cases in the existing contract tests |
| `tests/fixtures/assembly/default-export/`, one fixture of phase-base findings | written by phase-base code before the first change (SC-003, SC-019) |
| `publishing/*.json` | five presets |
| `authoring/examples/profundum/type-*.json` | seven examples |
| `specs/krate-demo-phase22/evidence/` | `lanes.md`, `lane-b22.mjs`, `trial.mjs`, `lane-e22.mjs`, `lane-l22.mjs`, their tests, `records/` |

The plan stage may merge or rename modules. Contracts, commands, rule IDs and the file names in a project are fixed here.

## Review notes

- **Proposal, not a ruling:** the bar of five paste-back rounds (roadmap "The bar of five paste-back rounds"). The values of FR-041 were
  confirmed by the user on 2026-12-27; they are data and can change without a change of code.
- **Seven trials are the largest demand on the user in this phase.** The roadmap asks for one per format (:1889), so none is dropped here.
- **Limits of destinations** were read on 2026-12-26 and can change. Instagram's help page could not be read; its values come from Meta's
  developer documentation.
- **Reading of the last outcome** (roadmap :1893-1894), DS5 and DS6: decided in Clarifications, Q2 to Q4.
- **Revision of 2026-12-27.** All review issues were applied. Three were solved differently from the suggestion, or changed more than it asked:
  - `instagram-reels` allows 15 min, the destination's own limit, instead of the 90 s this spec had chosen. A preset holds what its
    destination decides (DS8), and with 90 s and the default cards no
    `feature_deep_dive` could be exported for Reels, so lane E22 could not use L22's project.
  - SC-019's committed texts have the hashes of the generated sound files replaced, because this repository pins no digest over float
    samples.
  - The YouTube presets use 384 kbit/s, because the new member exists and YouTube's page recommends it.
