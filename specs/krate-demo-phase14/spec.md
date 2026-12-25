# Feature Specification: Krate Demo Phase 14: Narration Import and Timeline Fitting

**Spec slug:** `krate-demo-phase14`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 14 (lines 1525-1582: purpose :1529-1533, components :1535-1563,
measurable outcomes :1565-1578, "Does NOT" :1580, "Needs from the user" :1582), in Part D (:1520-1523). Decisions log S1
(the application replays a file it did not write, :51-54), S2 (the voice is supplied as audio files, :55-57), S4
(validation is the only gate, :60-61), Q6 (superseded by S2, :73). Component table "Narration generator" (:264), goals
10 and 11 (:134-135), technology row "Narration" (:438), research rows R24 and R25 (:483-484; R23 does not apply, :482).
Dependency graph: Phase 14 needs 4 and 7 (:2007). Plan Coverage Matrix rows §12, §12.2 and §12.3 (:2240-2243). Removed
by ruling and not built here: the TTS adapter, any TTS provider, and generating a voiceover (:2103-2104).
**Plan sections read in full** (`specs/ai_vst_demo_production_system_plan.md`): §10 and §10.1 (:589-662), §12 to §12.3
(:694-744), §14 (:789-817), §15 (:821-838), §16 (:842-889), §19.4 and §19.5 (:956-976), §20 Voiceover (:1016-1019),
Milestone 5 (:1072-1080).
**Depends on:**
- Phase 4: the `voice-audio`, `narration-track` and `subtitles` kinds, their paths and inputs
  (`apps/krate-demo/src/project/kinds.ts:93-113`), the staleness rules, and `ProjectManager.forget`, which Phase 14
  calls for removed narration IDs (`specs/krate-demo-phase4/spec.md` FR-098 :779).
- Phase 6: the sidecar, the snapshot's authoring view and the change report.
- Phase 7: the narration entries, the timeline chapter, the `holdable` marker rule
  (`apps/krate-demo/src/validator/timeline.ts:208-215`) and `compile`.
- Phase 8: the authoring pack, whose spec leaves the pronunciation list to this phase
  (`specs/krate-demo-phase8/spec.md:95`, :961).
- Phase 10, not a roadmap edge but touched: "voice first" changes what `run` records (DS5 to DS7). Phases 11, 12 and 13
  are not needed.

**Probe results read:** `specs/krate-demo/probes/results.md` P1-15 (:456 onward, FFmpeg as the recorder) and P1-17 (the
audio / video offset). No probe covers voice files.
**Checked while writing and revising this spec** (FFmpeg and ffprobe `9.1-full_build-www.gyan.dev`, development machine,
2026-12-25), on generated 44.1 kHz tones:

- A 1.25 s tone as WAV, FLAC, MP3 and M4A, decoded with `-ar 48000 -c:a pcm_f32le -f f32le pipe:1`, gave 60000 samples
  (exactly 1.25 s) in all four cases.
- With the options of FR-011, a text file, a playlist and an `ffconcat` list, each named `.wav`, end with exit status 183.
  Without the forced input format, the `ffconcat` list is accepted and returns the audio of the other local file it names.
- With the same options, a 5 s file cut in half behaves differently per format. FLAC and M4A end with exit status 183
  (without `-xerror` the FLAC exits 0 with partial audio). MP3 exits 0 without a message: 2.48 s decoded, 5.00 s declared.
  WAV ends with exit status 183, unless the cut falls exactly between two of the packets FFmpeg reads; then it exits 0
  and the declared length is the shortened one.
- A variable-bitrate MP3 without a length header declares 5.36 s for 5.04 s of audio: ffprobe can only estimate it.

**Status:** DRAFT. Specification only, no implementation. Krate Demo is a Windows application (user ruling 2026-12-15).
**Date:** 2026-12-25. Verified against `feat/krate-demo` at `7de2bdfed`.

---

## Overview

The narration text is already in `demo.json`. This phase hands that text to whoever records the voice, takes the
recorded files back, measures them, and makes the demonstration long enough for the speech. It never generates speech and
never changes its speed.

It delivers six things:

1. **`krate-demo narration-script`**: the text, estimate, hints, notes and expected file name per narration segment, as
   plain text and as JSON.
2. **`krate-demo import-voice`**: converts, measures and records one audio file per narration segment.
3. **Voice-first recording**: when the voice files exist, `run` lengthens waits and holds the demonstration at safe
   points for as long as the real speech needs.
4. **Fitting after the recording**: replaced narration is fitted by freezing the picture at safe points. A segment that
   cannot fit is marked, either for re-recording or as one whose text or demonstration has to change.
5. **A readiness check**: which narration is missing, stale or does not fit. `status` prints it, and Phase 15's `export`
   refuses on it.
6. **A per-plugin pronunciation list** in the sidecar, the authoring pack and the narration script.

## Scope and non-goals

In scope: the components of roadmap :1535-1563.

Out of scope:

- **Generating speech**, voice selection, language or speech rate: S2; the last three are choices of whoever records,
  and the application neither makes nor stores them (roadmap :1546-1547).
- **Mixing, ducking, loudness, subtitles, the video, `preview` and `export`**: Phase 15 (:1580, :1594-1600). This phase
  supplies the rules those two commands apply (DS9).
- **Editing the voice**: no trimming, gain, denoising or fades.
- **The end-to-end regeneration path** (`export` after a narration change starts no host): Phase 16 (:1647).
- **A demo-file schema change.** `demo.json` stays at `schemaVersion` 1 (DS11).
- **Any change to a plugin, the demo host, the host protocol or C++ code.**

## Terms

- **Voice asset**: `voice/<narrationSegmentId>.wav` in the project, with its record `voice/<narrationSegmentId>.json`.
- **Source file**: the audio file the user supplies. The application only reads it.
- **Hold point**: a moment in a segment where time can be added without cutting into anything that runs: the end of a
  `wait` (live holds only), a capture marker, or the segment's end. DS6 says when each counts.
- **Live hold**: time added while recording. The plugin keeps running, so its picture stays alive.
- **Freeze hold**: time added after recording. The last frame stands still and the plugin audio is silent.

---

## Clarifications

### Session 2026-12-25

Recommended answers, applied under the user's blanket approval of 2026-12-25 (not answered one by one).

- Q: Is voice first the default whenever a segment's voice file exists (open question 1)? -> A: Yes, voice first per segment, as proposed (DS5). [FR-019, FR-020, FR-047, SC-008, SC-018]
- Q: What is the bound on speech rate changes (open question 2)? -> A: Zero; the speech rate is never changed (DS4). [FR-030, FR-043, SC-009, SC-013]
- Q: Which input formats are accepted (open question 3)? -> A: WAV, FLAC, MP3 and M4A, with one or two channels (DS2). [FR-008, FR-009, FR-011, SC-004, SC-006]
- Q1: Can the user turn voice first off? -> A: No switch; a segment with a current voice file is recorded with live holds (the limit cases of Q2 apart). If the lane C14 ruling goes against voice first, one constant changes the default for everyone. [FR-047, SC-008, SC-018]
- Q2: What does `run` record for a segment whose speech is longer than the holds can cover? -> A: The file's own timing with no holds, a warning, and the run goes on. The whole missing time shows as a freeze in a preview, and a shorter replacement voice may need a new recording. No refusal (`precondition_failed(narration_does_not_fit)` is superseded). [FR-022, FR-025, FR-032, SC-008, SC-009]
- Q3: Which limits apply to added time? -> A: 300 ms pause after each narration, 10 s longest live hold, 3 s longest freeze, each per hold point. Lane C14's numbers may lead to a later user ruling. [FR-045, SC-009, SC-016, SC-018]
- Q4: What does the video show in a gap between two segments, and may speech run on through it? -> A: The previous segment's last frame with silent plugin audio. Speech may use the whole gap, the freeze limit does not count it, and `fit` returns each gap as its own item. [FR-027, FR-048, SC-009]
- Q5: Does the final narration timeline leave room for Phase 15's opening title and section cards? -> A: No, it covers the demonstration only. Phase 15 shifts picture, narration, subtitles and chapters together by the length of its opening title; section titles are drawn over the picture or inside gaps. [FR-049, SC-015]
- Q6: Does silence at the start or end of a voice file count as speech time? -> A: Yes, the whole file counts. A silent end over 500 ms gives a warning, as a silent start does. Nothing is cut or guessed. [FR-012, FR-013, SC-003]
- Q7: What happens to a timed highlight when a live hold falls while it is showing? -> A: `compile` lengthens its duration by the holds that fall inside it, so it keeps its place relative to the later actions; the one exception to "nothing else changes" in DS7. [FR-021, FR-050, SC-007]
- Q8: What does `import-voice` do with a file already imported for an earlier text? -> A: It skips that file by name, imports the rest and exits 0; `--confirm-text <narrationSegmentId>` accepts it. [FR-007, FR-010, SC-005]

---

## Decisions this spec makes (DS)

The clarification session of 2026-12-25 (above) settled the open points.

- **DS1, what the two commands look like.**
  - `krate-demo narration-script <projectDir> --out <dir>` writes `narration-script.txt` and `narration-script.json`.
  - `krate-demo import-voice <projectDir> --from <dir> [--confirm-text <narrationSegmentId>]...` reads
    `<dir>/<narrationSegmentId>.<ext>`.
  - Both folders lie outside the project. The user's recordings are therefore never overwritten by their converted
    copies, and `voice/` holds only what the importer wrote. The user can keep the script and the recordings in one
    folder.
  - Both need a current, valid validation report, because the roadmap exports "the narration of a validated file"
    (:1536). After a text edit the user runs `validate` first.

- **DS2, accepted inputs.** `.wav`, `.flac`, `.mp3` and `.m4a`, with one or two channels, at any sample rate FFmpeg
  decodes. The roadmap leaves "further input formats" to the plan stage (:1540); this list is the ruled one, since each
  was decoded to the exact length in the check above. The list is closed and is one constant.

- **DS3, the working format.** WAV, 32-bit float, 48 kHz, with the source's one or two channels.
  - 48 kHz is the final audio rate (Q7, roadmap :75-76) and the default recording rate
    (`src/validator/host-profile.ts:33`).
  - Float means a resampled peak above full scale is not clipped. `readWav` already reads this format
    (`src/capture/wav.ts:1-5`).
  - FFmpeg decodes and resamples; the application writes the WAV and takes the measurements itself. FFmpeg is already a
    requirement for recording and is found by the same `locateTools` (`src/capture/ffmpeg-recorder.ts:62`).

- **DS4, no speech rate change.** The bound is zero (ruled): a voice asset is played at its recorded speed. The roadmap
  proposes this default (:1556-1557). There is no option to change it.

- **DS5, voice first is the default, decided per segment.** When `run` starts, a segment whose voice asset is current is
  timed by its measured duration. Any other segment uses the file's own timeline, exactly as Phase 10 replays it today.
  So does a segment whose speech no live hold can fit (DS8).
  - There is no switch. The default is one constant, which changes only by the user's ruling on lane C14 (FR-047).
  - Per segment rather than per run: a segment depends only on its own narration, so two finished recordings out of three
    already help.
  - An estimate never adds a hold. The author wrote the segment's timing to that estimate, and the validator already
    warns when it does not fit (`narration_overruns_segment`, `src/validator/quality.ts:78-93`).
  - Lane C14 measures both approaches on the Profundum reference file (roadmap :1575-1576), and the user rules on the
    result (DS12).

- **DS6, one rule for the added time.** The same arithmetic serves live and freeze holds.
  - A segment's narration starts at the segment's start (`authoring/FORMAT.md:778`).
  - *Needed* = the voice asset's duration, plus `narrationGapMs` = 300 ms, except after the last segment.
  - *Room* = the content's length plus the gap the file leaves before the next segment. For the last segment it is the
    content's length alone.
  - *Deficit* = needed − room, when positive, rounded up to a whole millisecond. Existing gaps are thus used first.
  - *Hold points for a live hold* are:
    - the end of each `wait` at which no note of an earlier action sounds (its release included), no ramp or sweep of an
      earlier action runs, and no earlier must-complete action is settling. This is how "waits, pauses and demonstration
      duration are adjusted" (roadmap :1557-1558, plan §12.3): the wait gets longer. An action that starts right after
      the wait does not count against it, because it moves with the hold;
    - each marker the validator calls `holdable`;
    - the segment's end.
  - *Hold points for a freeze hold* are the holdable markers and the segment's end only, the places the roadmap names for
    refitting without a new recording (:1558-1559).
  - Hold points at the same moment count once: as the segment's end if it is one of them, else as the first marker, else
    as the wait.
  - The deficit is split equally over the hold points in whole milliseconds. The remainder is handed out one millisecond
    per hold point, starting at the segment's end and going backwards. No hold is therefore more than 1 ms longer than
    another.
  - Each hold point takes at most `liveHoldMaxMs` = 10000 ms live and `freezeHoldMaxMs` = 3000 ms as a freeze. A frozen
    picture is worse than a live one, so its bound is lower. The deficit fits when it is at most the number of hold
    points times that bound.
  - Every later segment starts later by the sum of the added time. Nothing inside a later segment changes.

  The segment's end is always a safe hold point: a valid file's segment ends after every note, release and transition
  (`segment_not_ended`, Phase 7).

- **DS7, a live hold inserts time at its hold point.** Everything after that point moves by the hold: the later actions,
  and the later events of a `play_events` or `play_pattern` that began before it. A timed highlight that is showing at
  the hold point gets longer by the hold (FR-050). Nothing else changes. `demo.json`'s
  bytes, the validation result and every action path stay as they are. Only `compile` applies holds, so the rule that the
  engine replays only what `compile` issued stays intact (`src/engine/compile.ts:52`, :235).

- **DS8, a segment that cannot fit.** A valid file is always recorded: validation is the only gate, and "a file that
  passes validation can be replayed" (S4). Narration never refuses a run.
  - *While recording*, live holds are impossible for a segment in three cases:
    - its deficit exceeds the live bound of DS6;
    - its content plus its holds exceeds 120000 ms;
    - its holds would take the whole timeline past 600000 ms. This is judged in file order, over every segment that has a
      current voice asset, selected or not, so `--segment` and a full run decide alike.

    Such a segment is recorded with the file's own timing (DS5). The run warns by name and goes on.
  - *After recording*, each segment with a current voice asset has one of three results:
    - **fits**: its freeze holds are within the bound;
    - **needs re-recording**: they are not, but live holds would fit. `run --segment <id>` fixes it;
    - **does not fit**: live holds would not fit either. Recording again cannot help. The fix is in the file: a shorter
      text, or a longer demonstration. The message gives the missing time.
  - The result is computed from the current files each time and is not stored, so it cannot go stale.

- **DS9, preview and export.** This phase supplies one function, `readiness`.
  - A preview is allowed when every segment has a current recording. A missing, stale or unusable voice asset never blocks
    it.
  - An export is refused, by name, for each segment without a current recording, each missing, stale or unusable voice
    asset, and each segment that needs re-recording or does not fit.
  - The roadmap names the missing and stale voice files (:1562-1563). The last two are added because exporting them would
    need squeezed speech or an over-long freeze.
  - Phase 15's commands call this function and add no narration rule of their own.

- **DS10, where the results live.** No new artifact kind; the project keeps its twelve.
  - `voice/<id>.json` holds the voice asset's record. It is a project file with its own schema that is not an artifact
    kind, as `run-configuration.json` is. It names the WAV's SHA-256, and a pair that does not match is refused.
  - The fit is not stored. It is a pure function of the demo file, the execution logs and the voice assets, so Phase 15
    computes it and freezes it into `render/assembly.json`.
  - The applied live holds and the segment's hold points are stored in its execution log, because they are facts about
    that recording. They come from the loaded plugin's real release tail. A later `krate-demo validate` has no plugin
    facts and assumes 2000 ms (`src/validator/timeline.ts:23-31`), so its report can call another marker holdable. The
    fit therefore never reads the validation report, and a stale or missing report changes no fit.

- **DS11, the format documents.** No demo-file member changes, so `schemaVersion` stays 1. `FORMAT.md`'s chapter
  "Capture markers and narration" (:766-783) gains the hold rule in the author's terms: where the program may add time
  (the end of a quiet `wait`, a holdable marker, the segment's end), the bounds, and that quiet waits and markers inside
  a long narration spread the pauses. Its sentence that only a holdable marker may be held longer (:774-775) is replaced.

- **DS12, how the approach is selected.** Lane C14 records the reference file both ways with the same voice files, and
  the user rules on the numbers.
  - Two of the numbers cannot go against voice first, by construction: segments marked for re-recording, and freeze time.
    Where live holds fit, a voice-first recording needs neither. The final length is also the same for both, since both
    add the same deficit.
  - Voice first can lose on robustness: its takes are longer and contain idle picture. The lane therefore also records,
    per approach, the takes made, the retries and the failed takes with their category, the segments that do not fit, and
    the time spent recording.
  - Proposed reading: voice first stays the default unless its project has more failed takes than the other one, counting
    only the first full recording of each project.

  What to expect: the reference file's estimates are short. Its texts have 27, 19 and 31 words for estimates of 5000,
  4500 and 6000 ms (`tests/fixtures/demo-files/profundum-reference/demo.json`), which is more than 250 words per
  minute. At an assumed 150 words per minute the speech would last about 10.8, 7.6 and 12.4 s, in rooms of 5.5, 5.0 and
  7.6 s. The deficits would then be about 5600, 2900 and 4800 ms. Under the validator's 2000 ms release allowance the
  first two segments have one live hold point, their end, because a note still sounds when their other wait ends. The third
  has four: the ends of three quiet waits, and its end. Each segment has one freeze hold point. Live holds would fit all
  three segments, and freeze holds only the second. The lane measures the real values.

- **DS13, old audio is not accepted for a new text by accident.** Someone who changes one text and imports the whole
  folder again would otherwise make the old recording count as the new one. The importer skips a source file whose bytes
  are the ones the current record names, when that record was made for a different text. The asset stays `stale`, the file
  is named, and the rest of the folder is imported. `--confirm-text <id>` accepts it when the change does not affect the
  speech, such as a corrected typing error. The roadmap does not ask for this option; it was ruled in (Q8).

- **DS14, the pronunciation list.** A `pronunciation` array in the sidecar, with entries `{term, sayAs}`. The limits are
  the ones the hints already have: 64 and 128 characters (`src/validator/limits.ts:13`). The member is optional in every
  schema it passes through, so no version changes and every existing sidecar, snapshot and pack still reads. Phase 6
  extended the project manifest the same way (`specs/krate-demo-phase6/spec.md` Q5 :989).

---

## Functional Requirements

### Narration script

- **FR-001.** `narration-script <projectDir> --out <dir>` replaces the stub (`src/cli/stubs.ts:4-6`). Both arguments are
  required; anything else is a usage error, exit 2. Source: roadmap :1536-1538, DS1.
- **FR-002.** It refuses with exit 1 and writes nothing when the validation report is missing, not current, or not valid,
  naming `krate-demo validate` as the fix. It refuses an `--out` inside the project directory. A missing `--out`
  directory is created. Source: roadmap :1536, DS1.
- **FR-003.** Per narration entry, in the demo file's segment order, both forms give: the narration ID, the demo
  segment's ID and title, the text, the estimated duration, the pronunciation hints, the delivery notes, and the expected
  file name `<narrationSegmentId>.wav`. Both list the accepted extensions once. The hints and the notes are optional in
  the demo file. An entry without them has `"pronunciationHints": {}` and `"deliveryNotes": null` in the JSON form, and
  "Pronunciation hints: none" and "Delivery notes: none" in the text form. Source: roadmap :1537-1538.
- **FR-004.** Both forms carry the plugin's pronunciation list from the project's snapshot. With no list, the JSON holds
  an empty array and the text form leaves the section out. Source: roadmap :1548-1550.
- **FR-005.** The JSON form follows `urn:krate-demo:narration-script:v1`. The text form is UTF-8 with LF line ends and
  carries no date and no absolute path, so the same project always gives the same bytes. The texts, hints and notes are
  copied unchanged. Source: roadmap :1566-1567.
- **FR-006.** Each file is written atomically and replaces a file of that name from an earlier export. A failed write
  leaves no partial file. Source: DS1.

### Voice import

- **FR-007.** `import-voice <projectDir> --from <dir>` replaces the stub. It refuses with exit 6 while a live or
  unreadable run lock exists (`readLockState`, `src/engine/jobs.ts:160`), as `validate` does. It needs the valid report
  of FR-002 and refuses a `--from` folder inside the project. A `--confirm-text` value that is no narration ID is a usage
  error, exit 2. Source: roadmap :1539, DS1.
- **FR-008.** Files are matched by name. A file with an accepted extension whose stem is a narration ID of the current
  demo file is imported. The stem's letter case must match exactly. Source: roadmap :1539-1540.
- **FR-009.** Every refusal is found before anything is written, and all refusals are printed together, each naming the
  file and one reason:
  | Reason | When |
  |---|---|
  | `unknown_narration_segment` | an accepted extension, and the stem is no narration ID (or differs in case) |
  | `unsupported_format` | the stem is a narration ID, and the extension is not in DS2's list (except the two script files' names) |
  | `ambiguous_voice_file` | two files for one narration ID |
  | `unreadable_audio` | FFmpeg or ffprobe ends with a non-zero exit status, writes anything to standard error, or runs into its timeout; there is no audio stream; or the decoded audio is more than 100 ms shorter than the length the file declares |
  | `unsupported_channels` | ffprobe reports more than two channels |
  | `voice_empty` | no samples, a non-finite sample, or no sample above −60 dBFS |
  | `voice_too_long` | longer than the longest segment, 120000 ms (`segmentDurationMsMax`) |

  With a refusal the command exits 1 and the project is unchanged. Any other file in the folder is ignored and listed.
  Source: roadmap :1574, DS2.
- **FR-010.** A folder may hold only some of the narration. The command imports those files, names the narration segments
  still without a current voice asset, and exits 0. A file recorded for an earlier text (DS13) is skipped and named with
  the reason `voice_recorded_for_old_text`; it does not stop the others, and the exit status stays 0, also when it is
  the only matching file. `--confirm-text <narrationSegmentId>`, which may be repeated, accepts that file: it is
  imported for the current text. A folder with no matching file is a refusal. Source: roadmap :1561, DS13, Q8.
- **FR-011.** Two child processes read each source file, both found by `locateTools`. Both run without a shell, with the
  file's path as one separate argument, and with a 120 s timeout.
  - **ffprobe first**: `-v error -protocol_whitelist file,pipe -f <format> -select_streams a:0 -show_entries
    stream=codec_name,channels:format=format_name,duration -of json <file>`. It gives the channel count, the container,
    the codec and the declared length. A file with more than two channels is refused before it is decoded.
  - **FFmpeg second**: `-nostdin -v error -xerror -protocol_whitelist file,pipe -f <format> -i <file> -map 0:a:0
    -ar 48000 -c:a pcm_f32le -f f32le pipe:1`. Once more than 120000 ms of audio has arrived the process is ended and the
    file is `voice_too_long`.
  - `<format>` comes from the extension: `wav`, `flac`, `mp3`, and `mov` for `.m4a`. Without it FFmpeg chooses the format
    from the content, and a list file named `.wav` could bring in another local file.
  - The whitelist keeps a crafted file from opening a network address.

  Both calls sit behind one replaceable function. A missing FFmpeg or ffprobe gives `locateTools`' message and exit 1.
  The options are documented at https://ffmpeg.org/ffmpeg.html, https://ffmpeg.org/ffprobe.html and
  https://ffmpeg.org/ffmpeg-protocols.html (`protocol_whitelist`); their behaviour was checked with version 9.1 (see the
  top of this document). Source: DS3, roadmap "no outbound network call".
- **FR-012.** The importer measures, over the converted samples of every channel: the duration (frames / 48000), the peak
  in dBFS, and the leading and trailing silence, meaning the time before the first and after the last sample above −60
  dBFS. FFmpeg's `silencedetect` has the same default threshold (`ffmpeg -h filter=silencedetect`: `noise` 0.001).
  The speech time of an asset is its whole duration, silence at either end included. Nothing is trimmed, cut or
  estimated from the silence. Source: roadmap :1541, Q6.
- **FR-013.** A peak at or above 0 dBFS gives the warning `voice_at_full_scale`, leading silence over 500 ms gives
  `voice_starts_late`, and trailing silence over 500 ms gives `voice_ends_with_silence`. None of them blocks. The command prints each imported file's duration beside the estimate of its
  narration entry. Source: roadmap :1541 (the measurements would otherwise reach no one).
- **FR-014.** Per file it writes `voice/<id>.wav` and `voice/<id>.json` (`urn:krate-demo:voice-asset:v1`) and records the
  `voice-audio` artifact. The record holds: the narration ID; the WAV's SHA-256, frame count, channels and measured
  duration; the leading and trailing silence and the peak; the source's file name (no path), SHA-256, container and
  codec (FR-011); the SHA-256 of the narration text (UTF-8); the FFmpeg and Krate Demo versions. Source: roadmap
  :1541-1543.
- **FR-015.** Everything is converted first. Then each asset is put in place by rename, the WAV before its record, and
  then recorded in the manifest. If a step fails the command stops, exits 1, and names the assets already replaced and
  those not. A WAV and record that do not match count as unusable (FR-018). The WAVs need a binary writer (temporary file,
  then rename): `writeFileAtomic` of `src/project/manifest.ts` accepts only UTF-8 text. Source: plan §12.2 (:734).
- **FR-016.** A source file with the same bytes, imported for the same text, whose asset is still current, is reported
  `unchanged` and not rewritten. Source: roadmap :1570.
- **FR-017.** After importing, the command removes the manifest entry of every `voice-audio` key that is no longer a
  narration ID, through `ProjectManager.forget`, and names it. The files stay on disk. Source: Phase 4 FR-098.
- **FR-018.** Each narration segment has one voice state: `current`; `missing` (no artifact entry or no file); `stale`
  (the text changed since the import); or `unusable`, with a reason (the WAV was changed by hand, or its record is
  missing, invalid, of another version, or names another WAV). Only a `current` asset is used for timing or placed on the
  track. Source: roadmap :1561-1562, Phase 4 FR-043 to FR-048.

### Voice first: holds during the recording

- **FR-019.** `run` asks the narration importer for the voice timings once per run, after it has taken the lock, and uses
  that answer for the whole run. A dry run also asks once, takes no lock and writes nothing. Source: roadmap :1555-1556,
  DS5.
- **FR-020.** After stage 2 and before `compile`, live holds are planned by DS6 for every segment with a `current` voice
  asset (FR-047). The hold points come from the segment as stage 2 resolves it with the loaded plugin's facts. A segment without a
  `current` voice asset is compiled exactly as before this phase. Source: DS5, DS6.
- **FR-021.** `compile` accepts holds as an option: per segment ID, a list of `{actionIndex, holdMs}`. `actionIndex` counts
  the segment's actions and names a `wait` or a marker; `null` means the segment's end. `compile` inserts the time as DS7
  says and lengthens the content by the sum. It refuses a hold at an action that is no live hold point, an unknown
  segment or index, a repeated index, and a value that is not a positive whole number of milliseconds. The one change
  besides moving and lengthening is that of FR-050. Source: DS7.
- **FR-022.** A segment that DS8 finds impossible to hold is compiled with the file's own timing. The run records the
  warning `narration_does_not_fit` for it, with its needed time, its room and the limit it ran into, prints it before the
  first take, and goes on. The warning changes neither the run's outcome nor its exit status. Source: DS8, S4.
- **FR-023.** The execution log gains the optional member `narrationTiming`:
  - `narrationSegmentId`, `voiceState`, and with a `current` asset `voiceSha256` and `voiceDurationMs`;
  - `source`: `voice` or `file`, and for `file` the reason: `no_current_voice`, `live_bound`, `segment_limit`,
    `timeline_limit` or `voice_first_off` (FR-047);
  - `holdPoints`: the segment's live hold points as stage 2 resolved them, in time order, each `{actionIndex, marker}`.
    `marker` is the marker's ID, and `null` for a wait or the segment's end;
  - `holds`: the applied `{actionIndex, holdMs}`.

  The engine always writes it. A log without it means "file, no holds", so every Phase 10 log still reads. It is part of
  the deterministic view. Source: DS10.
- **FR-024.** `run --dry-run` shows, from stage 1's facts, per segment: whether the voice or the file sets the timing, and
  why; the voice state; each hold; and the resulting duration. It prints the warnings of FR-022 and exits 0. It says that
  the loaded plugin's facts can still move a hold. Source: roadmap :1555.
- **FR-025.** `run --resume` keeps the present checks (`src/engine/run.ts:455-481`) and adds one: a finished segment is
  recorded again when its result (DS8) is "needs re-recording". A take that fits, by its live holds or with freeze
  holds, is kept, whether the replaced voice became shorter or slightly longer. So is a take that does not fit, because
  recording it again cannot help. A segment whose execution log cannot be read is recorded again, as in Phase 10, and
  does not stop the check of the others. Source: DS5, roadmap :1558-1560, :1570.
- **FR-026.** The engine reaches narration only through the `NarrationImporter` interface, as a member of `EngineDeps`
  (`src/engine/index.ts:53`). Its production default is a third lazy `import()` in `src/engine/defaults.ts`, beside those
  of the host and the capture controller. That is the only value import from `src/narration/` in `src/engine/`; every
  other one is a type. Source: roadmap :1577-1578.

### Fitting after the recording

- **FR-027.** `fit` computes the final narration timeline from the current demo file, the recorded execution logs and the
  voice assets. It writes nothing and does not read the validation report. Per segment it returns: its start on the final
  timeline; its recorded content length; its freeze holds, each with its position in the recording; the narration's
  start, end and source; the voice state; and its result (DS8). Each gap of FR-048 is returned as its own item. Source: roadmap
  :1551-1560, DS6, Q4.
- **FR-028.** The content length and the marker positions come from the segment's execution log (`content` and `markers`
  of its capture record, `src/capture/types.ts:147-180`), so live holds and delayed markers are included. The freeze hold
  points are the markers listed in the log's `narrationTiming.holdPoints`, plus the segment's end. A marker is matched by
  the segment's ID and its own ID, never by a path that holds a segment index, because inserting a segment changes such a
  path and leaves the log current. A log without `narrationTiming` has one freeze hold point, the segment's end. Source:
  roadmap :1558-1559, DS10.
- **FR-029.** The first segment keeps the file's start time. Each next segment starts at the previous start, plus its
  content, its freeze holds and the file's gap after it. Source: DS6.
- **FR-030.** Narration always starts at its segment's start on the final timeline and plays at its recorded speed, whole
  and unchanged. Source: roadmap :1556-1557, DS4, `FORMAT.md:778`.
- **FR-031.** A segment without a `current` voice asset gets no freeze hold. Its narration has the source `estimate`, the
  file's estimated duration and no audio, so that a preview can still place subtitles. An estimate that is longer than its
  room ends at the next narration's start. Source: roadmap :1562, DS5.
- **FR-032.** A segment whose deficit exceeds the freeze bound gets the result `needs_rerecording` when the live rule of
  DS8 would fit it, and `does_not_fit` otherwise. The live rule uses the file's own content length and the log's
  `holdPoints`. For a log without them every `wait` end and marker counts; the next recording writes the real ones. In both
  cases the whole deficit is returned as holds, so a preview shows the whole missing time as a freeze. The timeline is
  then free of overlaps even for a preview, and an export is refused (FR-036). This includes a take recorded with the
  file's timing (FR-022): a shorter replacement voice can still exceed the freeze bound, and the result is then
  `needs_rerecording`. Source: roadmap :1559-1560, DS8.
- **FR-033.** `fit` refuses, naming the segments, when a segment has no current execution log. Source: Phase 4 FR-046.
- **FR-034.** `buildNarrationTrack` writes `media/narration.wav`: 48 kHz, 32-bit float, stereo, as long as the final
  timeline, silent except for each voice asset at its narration start; a mono asset goes to both channels. No gain, fade
  or limiting is applied. It is written as a stream to a temporary file and renamed, then recorded as `narration-track`.
  Phase 15 calls it again whenever the track is stale. Source: roadmap :593, :904, plan §12.2.
- **FR-035.** When every segment has a current recording and every voice asset is `current`, `import-voice` ends by
  building the track and printing the fit: per segment the start, the holds and the result (DS8). Otherwise it says
  what is missing and names the next command. Importing the same folder again after a new recording repeats this step.
  Source: roadmap :1558-1560.

### Readiness and status

- **FR-036.** `readiness` returns every narration segment with its voice state and its result: `fits`,
  `needs_rerecording`, `does_not_fit`, `no_voice` (no `current` voice asset) or `not_recorded` (no current execution log,
  whatever the voice state is).
  It adds `previewAllowed`, with the names of the segments that lack a recording when it is false, and `exportRefusals`, a
  list of lines that each name one segment and one reason as DS9 defines. A segment with two reasons has two lines.
  Source: roadmap :1561-1563.
- **FR-037.** `status` keeps its present lines, which already name a missing and a stale voice file
  (`src/cli/format-status.ts`). It adds one line per `unusable` voice asset with its reason, and one per segment whose
  result is one of these:
  - `needs_rerecording`: the missing time and the command `krate-demo run <projectDir> --host <exe> --segment <id>`;
  - `does_not_fit`: the missing time and "shorten the text or lengthen the demonstration".

  It still writes nothing. When `demo.json` exists but cannot be read or fails its schema, the fit lines are left out and
  one line says so. A project without a `demo.json` gets no narration line: there is nothing to check yet, and a recorded
  file that is gone already has its `missing demo-file` line. Source: roadmap :1561-1562, DS8.

### Pronunciation list

- **FR-038.** The sidecar schema gains the optional `pronunciation` array: `{term, sayAs}`, `term` 1 to 64 characters,
  `sayAs` 1 to 128, at most 256 entries, no two terms equal ignoring case. A duplicate term is refused by name. Reordering
  the array leaves the sidecar's content hash unchanged, as for its other lists. `contentHash`
  (`src/metadata/sidecar.ts:38-48`) sorts a fixed set of arrays, so it has to learn this one; a sidecar without the list
  keeps its present hash. Source: roadmap :1548-1549, DS14.
- **FR-039.** `metadata` copies the list into the snapshot's authoring view (`src/metadata/types.ts:82`), sorted by term
  in the ordinal order the sidecar reader uses (`byKey`, `src/metadata/sidecar.ts:26`). The change report gains one line
  per added, removed or changed term. The list stays outside the `replay-map` part, so changing it never makes a
  recording stale. Source: DS14, Phase 6 DS9.
- **FR-040.** `catalog.json` in the authoring pack carries the list, and `AUTHORING.md` documents it in the catalog table
  and tells the author to copy matching entries into a narration entry's `pronunciationHints`. Source: roadmap
  :1549-1550.
- **FR-041.** `plugins/profundum/demo/metadata.json` gains Profundum's list. The implementer drafts it from the names the
  sidecar and the manual use; the user corrects it in lane U14. Source: roadmap :1548-1549.

### Interface, contracts and guards

- **FR-042.** `NarrationImporter` (`src/narration/index.ts:1-7`) is defined with its operations: write the script, import
  voice files, give the voice timings and live holds for a run, give one segment's result (DS8), fit, build the track,
  and report readiness. Its results are plain data. Source: roadmap :898, :1577.
- **FR-043.** The plan's seven adapter aspects are met as S2 leaves them, and the interface's doc comment says so: text
  input is the script; output format is DS2's list; result duration and metadata are FR-012 and FR-014; the pronunciation
  dictionary is FR-038; no member anywhere names a voice, a language, an accent or a speech rate. Source: roadmap
  :1544-1548.
- **FR-044.** The two new schemas live in `contracts/narration/` with fixtures and a contract test. Its glob is added to
  `package.json` (`test:contracts`), the contract step of `.github/workflows/demo-ci.yml`, and
  `tools/hooks/guard-ci-gates.js:125-129`. Every reader checks `schemaVersion` before any other member. Source: roadmap
  "Every contract is a versioned schema".
- **FR-045.** `FORMAT.md` is changed as DS11 says. DS6's three values are constants of `src/narration/`, and a test
  compares the numbers `FORMAT.md` states with them. The values are `narrationGapMs` = 300, `liveHoldMaxMs` = 10000
  and `freezeHoldMaxMs` = 3000; the two maxima apply per hold point. They change only by a user ruling, for which lane
  C14's numbers may give cause. They do not join `LIMITS`: they judge no demo file, and `LIMITS` is
  copied into every validation report. Source: DS11, Q3.
- **FR-046.** No dependency is added to `package.json`, and `tools/lint-demo-no-ai.js` and
  `tools/lint-demo-plugin-names.js` stay green with no new allowance. Source: roadmap :1577-1578.

### Rulings of 2026-12-25

- **FR-047.** Voice first has no switch: no command takes an option that turns live holds on or off, and nothing in the
  project or the demo file does. The default is one constant in `src/narration/`, on as shipped. It changes only if the
  user's ruling on lane C14 goes against voice first, and then for every project. With it off, `run` plans live holds
  only for a segment with a `current` voice asset whose deficit, against the file's own content length, exceeds the
  freeze bound at stage 2's hold points, so that `run --segment` still fixes `needs_rerecording`. Every other segment
  with a `current` voice asset has the source `file` with the reason `voice_first_off`. Source: DS5, DS8, Q1.
- **FR-048.** A gap is the time the file leaves between the end of a segment's content and the start of the next segment.
  On the final timeline it follows the segment's content and freeze holds with the length the file gives it. Its picture
  is the previous segment's last frame and its plugin audio is silent. Speech may use the whole gap: it counts into the
  room of DS6. A gap is not a freeze hold and does not count toward `freezeHoldMaxMs`. Source: Q4.
- **FR-049.** The final narration timeline and `media/narration.wav` cover the demonstration only. `fit` and
  `buildNarrationTrack` take no length for an opening title or a section card. The interface's doc comment states the
  rule for Phase 15: it shifts the picture, narration, subtitles and chapters together by the length of its opening
  title, and draws section titles over the picture or inside gaps. Source: Q5.
- **FR-050.** `compile` lengthens the `durationMs` of a timed `highlight` by every live hold whose point lies after the
  highlight's start and no later than its end, so it keeps its place relative to the later actions. A result above
  600000 ms, the largest the presentation protocol accepts, is set to 600000. Source: DS7, Q7.

---

## Success Criteria

Vitest cases run by `npm test`, contract cases by `npm run test:contracts`, both in `apps/krate-demo` and in CI job
`orchestrator-windows`. They use temporary directories, generated audio, a fake decoder and the existing fake host and
capture. The fake decoder replays results recorded from the real tools: exit status, standard error, ffprobe's JSON and
the audio bytes. No case needs FFmpeg, a plugin or a window, except SC-006, which is opt-in.

- **SC-001 (script). vitest.** Two demo files are exported: the Profundum reference file, whose entries have no hints and
  no notes, and a fixture whose entries carry several hints and a delivery note of several lines.
  - For each, the text form equals a committed expected file byte for byte, and the JSON form passes its schema. The
    expected files live in `tests/fixtures/narration/`, which `.gitattributes` pins to LF.
  - All 3 narration entries of the reference file appear with the seven items of FR-003, and its hints and notes are
    written as absent in the way FR-003 states.
  - Every hint and the whole note of the fixture appear unchanged in both forms.
  - Two exports give identical bytes. A write failure injected into the second file leaves no partial and no temporary
    file. [FR-001, FR-003 to FR-006]
- **SC-002 (script refusals). vitest.** No report, a stale report, a report with errors, and an `--out` inside the
  project each exit 1 and write 0 files; a missing `--out` exits 2. [FR-001, FR-002]
- **SC-003 (import record). vitest.** Three generated sources of known length, silence and peak are imported:
  - each stored duration, and the frame count of each written WAV divided by 48000, is within 10 ms of the generated
    source's known length;
  - each measured silence is within 1 ms and each peak within 0.1 dB of the generated value;
  - the source hash and text hash equal hashes the test computes, and the container and codec are those ffprobe reported;
  - a source at full scale, one with 600 ms of leading silence and one with 600 ms of trailing silence each give their
    warning, and all are imported; the stored duration of the last includes its silence;
  - each printed line holds the measured duration and the estimate;
  - each `voice-audio` artifact is `current`. [FR-008, FR-012 to FR-014]
- **SC-004 (import refusals). vitest.**
  - One case per reason of FR-009's table: exit 1, the message holds the file name and the reason, and the project
    directory is byte-identical before and after. A folder with two bad files names both.
  - `unreadable_audio` has one case for each of these results: exit 183 with partial audio; exit 0 with text on standard
    error and partial audio; exit 0 with no message and 2.48 s of audio for a declared 5.00 s; a timeout.
  - The arguments given to the replaceable process function are asserted for each accepted extension. ffprobe and FFmpeg
    both get `-protocol_whitelist file,pipe` and the `-f` of that extension before the input, FFmpeg also `-nostdin`,
    `-v error` and `-xerror`, then `-map 0:a:0` and `-ar 48000` after it. The file's path is one separate argument, and
    no shell is used. Removing any of them turns this case red.
  - A three-channel file is refused with 0 FFmpeg calls.
  - An import while a run lock is live exits 6; an unknown `--confirm-text` value exits 2. [FR-007, FR-009, FR-011]
- **SC-005 (import behaviour). vitest.** A partial folder imports what it has and names the rest. An unchanged file is not
  rewritten (same modification time). In a folder where two texts changed and only the first was recorded again, the first
  is imported, the second is skipped by name and stays `stale`, and the exit status is 0; with `--confirm-text` for the
  second it becomes `current`. A removed narration ID is forgotten while its files remain. A failure injected between the
  WAV and its record leaves that asset `unusable` and the others correct. [FR-010, FR-015 to FR-018]
- **SC-006 (real FFmpeg). `npm run test:narration`, opt-in, agent-runnable, not in the gate or CI.** Generated 44.1 kHz
  and 48 kHz tones as WAV, FLAC, MP3 and M4A:
  - every stored duration is within 10 ms of the generated length;
  - a text file named `.wav`, a FLAC, an MP3 and an M4A cut in half, and a three-channel WAV are refused with the names of
    FR-009;
  - an `ffconcat` list named `.wav` that points to a valid WAV beside it is refused. Without the forced format it would be
    accepted, so this case fails when that protection is lost;
  - a playlist file that names a listener on the loopback address leaves that listener with 0 connections. This is a
    smoke test only: FFmpeg 9.1 refuses such a file with or without the whitelist. SC-004 checks that the whitelist is
    passed.

  The case fails, and does not skip, when FFmpeg is absent. [FR-009, FR-011, FR-012]
- **SC-007 (live holds). vitest.** A segment whose only hold points are a marker in the middle and its end, with a deficit
  of 2001 ms, compiles to holds of 1000 ms at the marker and 1001 ms at the end:
  - every item after the marker is exactly 48000 samples later at 48 kHz, and every item before it is unchanged;
  - the content is 2001 ms longer, and all action paths and the demo file's hash are unchanged;
  - with no voice asset, the compiled result deep-equals the one without this phase's option;
  - each refusal of FR-021 is thrown.

  Directed cases for the hold points of DS6:
  - a quiet `wait` followed by a note: the wait's end is a hold point, and the note moves by the hold;
  - a `wait` that ends while a note of an earlier action still sounds, a ramp still runs or a preset load settles is no
    hold point;
  - a `wait` that ends in a silent gap of a longer `play_events`: the later events of that action move too;
  - a `wait`, a marker and the segment's end at one moment count once.

  Timed highlights: a hold inside a highlight, and one at the moment it ends, each lengthen its `durationMs` by the hold;
  a hold at or before its start, or after its end, leaves `durationMs` unchanged; two holds inside add both; a result
  above 600000 ms is 600000. [FR-020, FR-021, FR-050]
- **SC-008 (voice-first run). vitest, fake host.**
  - A run with voice assets for two of three segments logs `narrationTiming` with source `voice` for those two and `file`
    with `no_current_voice` for the third. The fake host receives the shifted schedule. After it, `fit` needs 0 freeze
    holds.
  - The voice-first constant is on; `run` with an option that would switch it is a usage error, exit 2. With the value
    off given to the planning function, a segment whose deficit fits freeze holds logs `file` with `voice_first_off` and
    no holds, and one whose deficit does not is held live.
  - A deficit beyond the live bound: every segment is recorded, that one with the file's own schedule, and the run exits 0
    with one `narration_does_not_fit` warning that names it. Its log says `file` with `live_bound`.
  - A fake host whose `tailSamples` makes the middle marker unsafe, with a deficit that fits two hold points but not one:
    the same outcome, and `holdPoints` lacks that marker. The host is shut down and the lock removed as after any run.
  - A segment whose holds would pass 120000 ms gives `segment_limit`. A file whose holds would pass 600000 ms gives
    `timeline_limit` for the segments DS8 names, and the same segments with `--segment`.
  - The dry run shows source, reason, voice state, holds and duration per segment, prints the same warning, exits 0,
    starts no host, takes no lock and writes 0 files.
  - `--resume` after a voice file was replaced: a shorter one and one that needs 1200 ms more both keep the take; one that
    needs 5000 ms more, at one freeze hold point and with live holds that still fit, records that segment again and keeps
    the others; one that does not fit
    keeps the take.
  - A Phase 10 log without `narrationTiming` still reads, and two logs that differ only in that member differ in the
    deterministic view.
  - After a take recorded with the file's timing because of `live_bound`, a shorter replacement voice that live holds
    fit and freeze holds do not gives `needs_rerecording`, and `--resume` records that segment again. [FR-019, FR-020,
    FR-022 to FR-025, FR-032, FR-047]
- **SC-009 (fit). vitest.** Over at least 200 seeded random timelines (segments, gaps, hold points, durations, some
  segments without a current voice):
  - no narration ends later than the next one starts, and after a segment with a `current` voice asset at least 300 ms
    separate them;
  - every `current` narration's length on the timeline equals its asset's length exactly;
  - each freeze hold is at a holdable marker or a segment end and is at most 3000 ms, unless the result is not `fits`;
  - a segment's result is `fits` exactly when its deficit is at most the number of freeze hold points times 3000 ms;
  - a segment without a `current` voice asset has source `estimate`, no holds and no audio;
  - with no deficit anywhere, the result equals the file's own start times.

  Directed cases:
  - With 3 freeze hold points, deficits of 8998, 8999 and 9000 ms fit with no hold over 3000 ms; 9001 ms does not, and
    its holds still sum to 9001 ms.
  - A file gap of 5000 ms before the next segment is returned as its own gap item of 5000 ms. Speech that ends inside it
    gives 0 holds. A deficit beyond it of exactly 3000 ms at one freeze hold point fits, so the gap does not count toward
    the freeze limit.
  - Stage 2 and a later `krate-demo validate` disagree about one marker: the fit before and after that `validate` is
    identical and follows stage 2. The same holds with the report deleted.
  - Inserting a segment before a recorded one leaves that segment's hold points and holds unchanged.
  - A log without `narrationTiming` gives one freeze hold point, the end.
  - `fit` refuses when one segment has no current execution log, and names it. [FR-027 to FR-033, FR-048]
- **SC-010 (replacing one voice file). vitest.** On a recorded three-segment project, segment 2's voice is replaced by one
  that needs 1200 ms more:
  - only segment 2's holds change, and segment 3 starts exactly 1200 ms later;
  - the content and holds of segments 1 and 3 are unchanged;
  - the SHA-256 of every recording, plugin-audio file and execution log is unchanged, and all stay `current`;
  - `import-voice` itself built the track and printed each segment's start, holds and result. In a project that lacks one
    recording it builds no track and names the missing segment and the next command. [FR-016, FR-029, FR-035]
- **SC-011 (changing one text). vitest.** After editing one narration text, `status` shows that segment's voice asset
  `stale`. No other voice asset and no recording changes state. The items that go stale besides it are exactly the
  validation report and those downstream of the narration (Phase 4 FR-048, case 1). Then, at one freeze and one live hold
  point:
  - a new voice with a deficit of 5000 ms gives that segment, and only it, the line for `needs_rerecording`, with the run
    command. After that run its result is `fits`;
  - a new voice with a deficit of 11000 ms gives it the line for `does_not_fit`, without a run command;
  - an `unusable` voice asset has its own line with the reason, and an unreadable `demo.json` leaves the fit lines out
    with one line that says so. [FR-018, FR-032, FR-037]
- **SC-012 (readiness). vitest.**
  - For a fully recorded project with one missing, one stale and one unusable voice asset, one segment that needs
    re-recording and one that does not fit, `exportRefusals` holds exactly 5 lines, each with the segment's name and
    reason; `previewAllowed` is true; and `fit` returns a full timeline.
  - With every voice asset `current` and one segment not recorded, `exportRefusals` holds 1 line that names it,
    `previewAllowed` is false and names it, and `fit` refuses naming the same segment. A segment whose log went stale
    after an action edit gives the same result.
  - A project with everything current has 0 refusals. [FR-031 to FR-033, FR-036]
- **SC-013 (track). vitest.** The built track's length equals the final timeline's within one sample. Each asset's samples
  appear at its start position with a maximum difference of 0, and every other sample is 0. A mono asset is equal in both
  channels. The artifact is recorded and `current`. [FR-034]
- **SC-014 (pronunciation). vitest and contract cases.**
  - An unsorted list in the sidecar appears in the snapshot, `catalog.json` and both script forms with the same entries,
    in FR-039's order.
  - Reordering the list leaves the sidecar's content hash unchanged, and a sidecar without it keeps the hash it had before
    this phase. A changed entry changes the hash.
  - A duplicate term, a term of 65 characters, a `sayAs` of 129 and a list of 257 entries are each refused.
  - The change report has one line each for an added, a removed and a changed term.
  - A snapshot without the member still reads.
  - Changing the list leaves every `execution-log` artifact `current`.
  - `AUTHORING.md`'s field table covers the new members.
  - Profundum's sidecar reads without a finding, its list has at least one entry, and every `term` occurs elsewhere in the
    sidecar or in `plugins/profundum/MANUAL.md`. [FR-004, FR-038 to FR-041]
- **SC-015 (only coupling). vitest.** The engine runs a full fake replay with a fixture `NarrationImporter` whose holds
  the test sets, and applies exactly those. A test consumer that uses only the interface's types reads the fit and the
  readiness; it stands in for Phase 15's compositor, which does not exist yet and repeats this check against the same
  fixture. An import scan over `src/engine/`, static and dynamic imports alike, finds exactly one value import from
  `src/narration/`: the lazy one in `defaults.ts`. The fit's final timeline covers the
  demonstration only, its inputs hold no title or card length, and the interface's doc comment states the Phase 15 rule
  of FR-049. [FR-026, FR-042, FR-043, FR-049]
- **SC-016 (guards).** The three constants of FR-045 are 300, 10000 and 3000, and the three numbers `FORMAT.md` states
  equal them.
  `npm run typecheck`, `npm run lint`, `npm run check:no-ai`, `npm run check:plugin-names` and the
  contract-glob test pass with 0 warnings, and `package.json`'s dependencies are unchanged. A wrong `schemaVersion` in
  each new file is refused by name. [FR-044 to FR-046]
- **SC-017 (reference demonstration). Lane C14.** On the Profundum reference file with the user's voice files:
  - after the voice-first run and its fit, every segment's result is `fits` and no narrations overlap;
  - each stored duration is within 10 ms of its source's length. The script measures that length itself: it decodes the
    source to 16-bit PCM at the source's own sample rate and divides the sample count by that rate;
  - replacing one voice file changes only that segment's fit, and 0 recording hashes change;
  - each segment recorded with live holds has a content length within 1 ms of the planned one;
  - Profundum's list in the exported pack has the hash that lane U14 recorded;
  - `system-listing.mjs` finds the system plug-in and preset folders unchanged. [FR-014, FR-019 to FR-030, FR-041]
- **SC-018 (the two approaches). Lane C14, then the user's ruling.**
  - `comparison.json` holds, per approach and segment: the narration length, the room, the holds and their kind, the
    result, the total freeze time, the takes made, and each retry or failed take with its category; and per approach the
    final length and the time spent recording.
  - The user's ruling on the default is recorded in this spec with the numbers it rests on.
  - The shipped default (the constant of FR-047) equals that ruling. The row stays open until all three hold.
  - If the user also changes one of the three limits of FR-045 on these numbers, that ruling is recorded here too, and
    the constants and `FORMAT.md` follow it. [FR-045, FR-047, roadmap :1575-1576, DS12]
  - **The user's ruling, 2026-12-26: "keep voice first as the default".** The numbers it rests on, from lane C14 at
    `d339c381` (`evidence/records/lane-c14/comparison.json`): voice first recorded for 103.8 s and no segment again;
    estimates first recorded for 166.7 s, because 2 of the 3 segments had to be recorded again (85.6 s, then 81.1 s).
    Neither had a failed take, and both final videos last 27.27 s. The constant stays `VOICE_FIRST = true`. The user
    changed none of the three limits; they stay at 300 ms, 10 s and 3 s.
- **SC-019 (CI). PENDING-CI.** `demo-ci.yml` job `orchestrator-windows` is green on the roadmap's pull request, including
  the new contract glob. [FR-044, FR-046]

---

## Lanes that need the user or the main loop

Each lane is a script under `specs/krate-demo-phase14/evidence/` with an entry in `evidence/lanes.md`, in Phase 10's
form. No agent runs any of them. Records go to `evidence/records/<lane>/`.

The order is B14, U14, the commit of the corrected list, B14 again, C14. Lane U14 needs the binaries of B14, because the
narration script needs a validated project, and the project's snapshot is read from the running plugin. U14 changes
`plugins/profundum/demo/metadata.json`, and a B14 record is valid only for the commit it was made at, so B14 runs a second
time. That build is incremental.

| Lane | Who | What the user does first | What runs | Record |
|---|---|---|---|---|
| B14 | main loop | Nothing; system installs are off in the phase tree | Builds `krate_demo_host`, `KrateDemoFixture` and `Profundum` in `build/krate-demo-probes`, as Phase 10's lane B10 | `lane-b14/build.log`, `result.json` |
| U14 | main loop, then the user | Nothing; the main loop has run `u14-prepare.mjs`, which creates the reference project in a temporary folder (`init`, `metadata`, `validate`) and writes the narration script and the pronunciation list to one folder | The user reads Profundum's list and corrects it, records the three narration segments from any source and puts the files in one folder. `u14-record.mjs` then writes the record | `lane-u14/record.json`: the corrected list's hash and the source files' names, lengths and hashes |
| C14 | main loop, on the user's prepared desktop | Unlocks the desktop and turns notifications off, as for lane C10. The corrected list is committed, and B14 has passed at that commit | See below | `lane-c14/`: `comparison.json`, the fits, the execution logs, the voice records, `result.json` |
| Ruling | user | Lane C14 has passed | The user reads `comparison.json` and rules on the default (DS12) | The ruling in this spec (SC-018) |
| CI | user | Opens the roadmap's pull request | `demo-ci.yml` (SC-019) | the log lines in `compliance.md` |

Lane C14, in two temporary projects of the Profundum reference file. It first checks that the voice files and the
committed list have the hashes of U14's record, and refuses with exit 2 otherwise.

1. System listing before. In both projects: `init`, `metadata`, `validate`; `export-pack` must carry the pronunciation
   list.
2. Project A, estimates first: `run` with no voice files, then `import-voice`; the fit is saved. Each marked segment is
   recorded again with `run --segment`, and the fit is saved again.
3. Project B, voice first: `import-voice`, then `run`, then `import-voice` again for the fit.
4. In project B, one source is replaced by a copy with 1000 ms of silence added by the script, and imported.
5. The comparison is written, then the system listing after.

No voice file, recording or other media file enters the repository; the records hold hashes, lengths and timings only.
Phase 16 reuses the user's voice files, so the user keeps the folder.

Not needed: pluginval, `tools/gen-screenshots.js`, a CPU lane and clang-tidy (no C++ changes).

---

## Contracts

| Name | Version | Change | Writer | Reader | Version checked in |
|---|---|---|---|---|---|
| `urn:krate-demo:narration-script:v1` | 1 | new, `contracts/narration/` | `narration-script` | whoever records the voice; the tests | the contract test (the application never reads it back) |
| `urn:krate-demo:voice-asset:v1` | 1 | new, `contracts/narration/` | `import-voice` | the voice timings, `fit`, `readiness`, `status` | its reader, before any other member |
| `urn:krate-demo:execution-log:v1` | 1 | optional `narrationTiming`; new warning name `narration_does_not_fit` | engine | resume, `fit`, Phase 15 | `readExecutionLog` (unchanged) |
| `urn:krate-demo:run-record:v1` | 1 | new warning name `narration_does_not_fit` | engine | crash recovery, the CLI | `readRunRecord` (unchanged) |
| `urn:krate-demo:plugin-sidecar:v1` | 1 | optional `pronunciation` | a person | `metadata` | `readSidecar` (unchanged) |
| Plugin metadata snapshot and its authoring view | 1 | optional `pronunciation` | `metadata` | validator, pack, `narration-script` | the snapshot reader (unchanged) |
| `urn:krate-demo:catalog:v1` | 1 | optional `pronunciation` | `export-pack` | the file's author | the contract test |
| Demo file | 1 | none; `FORMAT.md` text only (DS11) | the author | validator | unchanged |

The warning name is added to a closed list in place in both schemas. An older build would refuse such a log or record by
schema; only one build of the application exists, and Phase 6 set the precedent (DS14).

---

## Safety

- **The real setup.** No test loads a plugin. The lanes load Profundum from the build tree by its path, through the
  project's module path, with the editor's settings redirected as in Phase 10. Nothing is written to a system plug-in
  folder, ProgramData or the user's settings, and lane C14 checks this with the system listing.
- **The user's recordings** are opened for reading only. The application writes inside the project and in the script's
  `--out` folder, nowhere else.
- **Untrusted audio** is decoded by FFmpeg in its own process, limited to local files and to the one format its extension
  names, so a file cannot pull in another file or a network address (FR-011). A file name is never put into a shell
  command, and only a stem that equals a validated narration ID becomes part of a path.
- **The replay gate stays.** Holds are applied only inside `compile`, only at safe points, and only to a validated file.
  They change timing, never an action, a value or a note's length.
- **Stopping.** The engine's cleanup is unchanged: the schedule is cleared and the notes are released before the loop
  stops. A hold adds no sounding note, since its points have none.
- **No AI and no network.** No speech service, model or MCP dependency (FR-046).
- **Privacy.** Records name a voice file without its folder. No voice file is committed.

## Edge cases

| Case | Outcome |
|---|---|
| Demo file invalid, or edited since `validate` | `narration-script` and `import-voice` refuse, exit 1, naming `validate` |
| Unknown parameter, preset, pattern or element; a ramp on a non-automatable parameter | Refused by the validator, before this phase is reached |
| File name matches no narration ID, or differs in letter case | `unknown_narration_segment`, nothing imported |
| Missing voice file | Named by `import-voice` and `status`; the segment uses the file's timing; an export is refused |
| Voice file longer than its segment | Voice first: live holds. After recording: freeze holds, or marked for re-recording |
| Voice file much shorter than its segment | Nothing changes; the demonstration goes on after the speech |
| Voice file with a long silent end | The silence counts as speech time; `voice_ends_with_silence` names it, and the user can trim the file |
| Live hold while a timed highlight shows | The highlight gets longer by the hold (FR-050) |
| Voice longer than any allowed hold | `run` records the segment with the file's timing and warns; the result is `does_not_fit`; a preview renders, an export is refused |
| Source file cut short | Refused as `unreadable_audio`. Exception: a WAV cut exactly between two of FFmpeg's packets cannot be told from a shorter recording; `import-voice` prints every imported duration beside its estimate, so the user can see it |
| MP3 with a variable bitrate and no length header | May be refused as `unreadable_audio`, because its declared length is only an estimate. The message gives both lengths and suggests WAV or FLAC |
| Old recording put back in the folder after a newer one was imported | Imported: the check of DS13 covers the recording the current record names, not its predecessors |
| Someone replaces `voice/<id>.wav` by hand | `unusable` (the manifest already reports `modified`); import it instead |
| `voice/<id>.json` missing, invalid or of another version | `unusable`, named with the reason. The check of DS13 has nothing to compare with, so the next import of that ID is accepted |
| Marker in the file but not holdable | Never a hold point; the segment's end still is |
| Loaded plugin's real tail changes which waits and markers are safe | The holds are planned from stage 2's facts, and the log keeps them for every later fit (DS10) |
| `validate` run again after the recording, or the report stale or missing | No fit changes (FR-027) |
| Segment inserted before a recorded one | The recorded segment keeps its take and its hold points (FR-028); the new one is not recorded |
| Voice file replaced while `run` is active | `import-voice` refuses, exit 6; the run keeps the timings it read at its start |
| Segment recorded with holds, then its voice becomes shorter | The recording stays, also with `--resume`; it is longer than needed, and nothing is marked |
| Plugin crash or hang, editor closed, recorder not running, notes left on after an abort | Phase 10's handling, unchanged; a retried segment uses the same holds |
| Run lock left by a dead process | `import-voice` ignores a stale lock, as `validate` does |
| FFmpeg not found | `import-voice` exits 1 with the install hint; the other commands of this phase work without it |
| Disk full during the import | The command stops and names what was replaced; no half-written WAV has a final name |

---

## Existing repo pieces

| File | Lines | What it is | Reuse or change |
|---|---|---|---|
| `apps/krate-demo/src/narration/index.ts` | 1-7 | `NarrationImporter`, a marker | Change: the interface (FR-042) |
| `apps/krate-demo/src/cli/stubs.ts` | 4-6 | The four stub commands | Change: two leave the list |
| `apps/krate-demo/src/cli/usage.ts`, `run.ts`, `help.ts` | help 15-16 | Arguments, dispatch, help | Change |
| `apps/krate-demo/src/cli/validation-inputs.ts` | 47-60, 91 | Current-input checks | Reuse |
| `apps/krate-demo/src/cli/status.ts`, `format-status.ts` | whole | Status text | Change (FR-037) |
| `apps/krate-demo/src/project/kinds.ts` | 93-128 | The voice, track, subtitle and assembly rows | Reuse unchanged |
| `apps/krate-demo/src/project/forget.ts`, `record.ts`, `keys.ts` | forget 17, record 420 | Manifest operations, safe keys | Reuse |
| `apps/krate-demo/src/project/manifest.ts` | 289 | `writeFileAtomic`; it decodes its bytes as UTF-8, so it writes text only | Reuse for the script files and the voice record; WAVs need a binary writer (FR-015, FR-034) |
| `apps/krate-demo/src/engine/jobs.ts` | 160 | `readLockState` | Reuse |
| `apps/krate-demo/src/engine/index.ts`, `defaults.ts` | index 41-60; defaults 9-19 | Dry-run outline, `EngineDeps`; the lazy production seams | Change (FR-024, FR-026) |
| `apps/krate-demo/src/engine/compile.ts` | 26, 186-225, 235 | The compiler | Change: the holds option (FR-021) |
| `apps/krate-demo/src/engine/run.ts` | 106, 169-182, 304, 455-481 | Outline, dry run, stage 2, selection | Change |
| `apps/krate-demo/src/engine/categories.ts` | 36-38 | Warning names | Change: one name |
| `apps/krate-demo/src/engine/segment.ts` | 601, 690-701 | Content end and markers of a take | Change only to write `narrationTiming`; the longer content comes from `compile` |
| `apps/krate-demo/src/validator/timeline.ts` | 46-57, 206-215 | Resolved segment, `holdable` | Reuse; add one exported function that gives a resolved segment's hold points (DS6). The report does not change |
| `apps/krate-demo/src/validator/limits.ts` | 11-13 | `LIMITS` | Reuse unchanged |
| `apps/krate-demo/src/capture/ffmpeg-recorder.ts` | 62 | `locateTools` | Reuse |
| `apps/krate-demo/src/capture/wav.ts` | 67 | `readWav`, 32-bit float WAV | Reuse |
| `apps/krate-demo/src/metadata/{types,sidecar,generate,diff}.ts` | types 82, 140; sidecar 38; generate 262; diff 11 | Sidecar to snapshot | Change (FR-038, FR-039) |
| `apps/krate-demo/src/authoring/catalog.ts` | 14-63 | `catalog.json` | Change (FR-040) |
| `apps/krate-demo/authoring/FORMAT.md`, `AUTHORING.md` | FORMAT 766-783; AUTHORING 170 onward | The author's documents | Change (FR-040, FR-045) |
| `apps/krate-demo/contracts/{execution,plugin-metadata,catalog}/` | | Existing schemas | Change: optional members, one enum value |
| `apps/krate-demo/tests/unit/{interfaces,cli,metadata-cli}.test.ts` | cli 16-17; metadata-cli 24-25 | They pin the narration stub | Change: these rows move to the new behaviour |
| `apps/krate-demo/tests/fixtures/demo-files/profundum-reference/` | | Three segments with no gaps and one marker, at a segment end | Reuse unchanged |
| `plugins/profundum/demo/metadata.json` | | Profundum's sidecar | Change: the list (data only, no plugin build) |
| `package.json`, `.github/workflows/demo-ci.yml`, `tools/hooks/guard-ci-gates.js` | 13; 110; 125-129 | Contract test globs | Change (FR-044) |
| `.gitattributes` | the Krate Demo rows | LF pins for files compared byte for byte; the checkout uses `core.autocrlf=true` | Change: `apps/krate-demo/tests/fixtures/narration/** text eol=lf` |

## New components

| Location | Purpose |
|---|---|
| `apps/krate-demo/src/narration/script.ts` | The two script forms |
| `apps/krate-demo/src/narration/import.ts`, `decode.ts` | Matching, conversion, measuring and storing; the ffprobe and FFmpeg calls behind a replaceable function |
| `apps/krate-demo/src/narration/voice-asset.ts` | The voice record's writer and reader, and the voice state |
| `apps/krate-demo/src/narration/holds.ts` | DS6's arithmetic and DS8's limits, pure; used for live and freeze holds |
| `apps/krate-demo/src/narration/fit.ts`, `track.ts`, `readiness.ts` | The final timeline, `media/narration.wav`, the readiness check |
| `apps/krate-demo/src/cli/narration-script.ts`, `import-voice.ts` | The two commands |
| `apps/krate-demo/contracts/narration/` | Two schemas, fixtures and the contract test |
| `apps/krate-demo/tests/unit/narration-*.test.ts` | The vitest cases |
| `apps/krate-demo/tests/fixtures/narration/` | The two expected script files, the demo file with hints and notes, and the recorded ffprobe and FFmpeg results |
| `apps/krate-demo/tests/narration-real/`, `vitest.narration.config.ts` | The opt-in FFmpeg cases (SC-006), as `vitest.capture.config.ts` does for capture |
| `specs/krate-demo-phase14/evidence/` | `lanes.md`, the lane scripts and `records/` |

---

## Review notes

Reasons behind the decisions above.

- **The hold bounds (10 s live, 3 s frozen) and the 300 ms pause are judgements, not measurements.** They decide when a
  segment is marked, and when `run` falls back to the file's timing. Lane C14 gives the first real numbers.
- **Narration that cannot fit no longer refuses a run.** An earlier draft ended `run` with exit 6. That contradicted S4
  and left no way to record the segment at all. It is now recorded with the file's timing and reported as `does_not_fit`.
- **Waits are lengthened only where they end in silence.** Lengthening a wait while a note sounds or releases, or a ramp
  runs, would change what the demonstration plays. In the reference file this leaves the first two segments with their end
  only, so most of their extra time is idle picture after the last action. A quiet wait in the middle of such a segment
  would spread it; `FORMAT.md` tells the author so (DS11).
- **Equal split over the hold points.** The alternative is to put everything at the segment's end. That is simpler to
  watch in one case, but a marker the author placed inside a long narration would then never be used.
- **A freeze can be visible.** Holdable means that no note, ramp or settling action runs. A plugin that animates by itself,
  or sounds without notes, still jumps at a freeze hold. Live holds do not have this problem, which is the main reason for
  voice first.
- **"Replacing one voice file refits that segment only"** (roadmap :1570) is read as: only that segment's holds change.
  Later segments keep their content and shift as a whole.
- **"Changing one narration text marks that segment's voice file stale and nothing else"** (:1571) is read as Phase 4
  already defines it: no other voice file and no recording. The validation report and everything downstream of the
  narration do go stale.
- **Rejected in part: "inserting a segment must not make `--resume` record the recorded ones again".** Their fit and hold
  points do stay the same (FR-028, SC-009). But Phase 10's `--resume` keeps a segment only when its log names the current
  hash of `demo.json` (`src/engine/run.ts:473-481`, Phase 10 FR-055), so after any edit of the file, a narration text
  included, it records every segment again. This phase does not change that rule. After an edit the way to keep the
  recordings is `import-voice`, and `run --segment` for a marked or new segment.
- **The 100 ms rule for a declared length** can refuse a valid MP3 whose length is only estimated. The other choice is to
  import half a recording without a word, which FFmpeg does not report for MP3. The refusal is visible and easy to work
  around.
- **The compositor half of the "runs unchanged against a fixture importer" outcome** (:1577) can only be shown against
  the interface here, because Phase 15 builds the compositor. Phase 15's spec has to repeat it.
- **A longer idle picture during a take** might trip one of the capture checks. None of them is written against idle
  time, and lane C14 counts the failed takes of both approaches on the real editor (DS12).
- **The changed pack.** Phase 8's authoring trial is not repeated: the list is optional, and no rule for the author
  becomes stricter.
