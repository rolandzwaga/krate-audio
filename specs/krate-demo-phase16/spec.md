# Feature Specification: Krate Demo Phase 16: End-to-End Workflow and First-Prototype Acceptance

**Spec slug:** `krate-demo-phase16`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 16 (:1628-1692), the thirteen goals (:121-137), the repository layout
(:526-598), the cross-cutting constraints (:2123 on), the dependency graph (:1977) and the Coverage Matrix (:2204 on).
**Binding decisions** (`specs/Krate-demo-roadmap.md` "Decisions", :46-101): S1 (no AI inside), S2 (voice files are
imported), S3 (the LLM reads the manual, outside), S4 (validation is the only gate), Q7 (one output format), Q8 (one demo
type), Q9 (the tool never publishes), Q12 (the real on-screen editor window, recorded in real time), Q15 (no ramp on a parameter
that is not automatable). They override the source plan wherever the two differ.
**Plan sections read in full** (`specs/ai_vst_demo_production_system_plan.md`): §1 to §3 (:12-60), §9.3 to §9.5
(:545-587), §14 to §16 (:789-889), §18 (:899-924), §19.4 and §19.5 (:956-976), Milestone 5 (:1072-1080), §23 (:1124-1138),
§24 (:1142-1150).
**Depends on:** Phase 8 (the pack and the trial rules), Phase 10 (`run`), Phase 12 (presentation actions, and the pack that
lists the plugin's elements), Phase 14 (narration), Phase 15 (preview and export). Phase 13 is not needed and is not built.
**Status:** DRAFT. Specification only, no implementation. Krate Demo is a Windows application (user ruling 2026-12-15).
Nothing is planned, built, tested, hosted or captured on macOS, Linux or in WSL for it.
**Date:** 2026-12-25. Verified against `feat/krate-demo` at `17e9a0e72`.

---

## Overview

This phase closes Milestone 5: a complete short demonstration, from the manual to the final MP4. Every command it needs
exists already. `validate` prints the outline, `run` records, `narration-script` and `import-voice` bring in the voice, and
`preview` and `export` make the videos. What is missing is the proof that they work as one chain, the guide that tells a
user how to walk it, and the first real demonstration written by an LLM.

It delivers five things:

1. **A gate test of the whole chain**, from `init` to `export`, through the command line and with fake tools, with the
   regeneration paths and the validation gate in it.
2. **`apps/krate-demo/GUIDE.md`**, the short user guide for the ten steps, the steps outside the application included.
3. **The acceptance demonstration**: an authoring trial with the pack of Phase 12, so that the file uses presentation
   actions, parameter changes and MIDI.
4. **The acceptance script**, which takes that file to the final video on the real plugin and checks steps 1 to 9 of plan
   §19.5. Step 10 is the user's review. The plugin is data to it, so that Phase 18 can run it for a second plugin.
5. **The acceptance record**: the ten steps, the thirteen goals and the summary sentence of plan §24, each with evidence.

## Clarifications

### Session 2026-12-25

Every answer below is the recommended option, applied under the user's blanket approval of 2026-12-25 ("Assume I use all
your recommend Answers"). None of them is a specific user ruling on its question.

- Q1 (what can you do about a valid file you do not like): A. Content feedback to the same chat after the bar round, stored
  as that round's `message.txt`; the reply is a polish round. The user confirms the outline and the narration before V16.
  After a "no" in U16 only the changed narration texts need new voice files. The bar is still measured without help and the
  file stays LLM-written. [FR-013, FR-015, FR-028, FR-029, FR-030, SC-010, SC-013, SC-021, SC-022]
- Q2 (who the guide is for): A. A person with this repository. It gets a "Build once" section (`npm ci`,
  `KRATE_PRESENTATION_API=ON`, both install switches OFF, the host and plugin builds, where the bundle, the host and the
  sidecar are). Windows only. [FR-031, SC-009]
- Q3 (what the user types): B. `apps/krate-demo/krate-demo.cmd` starts `src/cli/main.ts`, from any folder, with arguments
  and exit code unchanged; its folder can be put on PATH; no global install. [FR-032, SC-009, SC-020]
- Q4 (how large a change can be seen): A. At least 0.10 of the normalised range for a continuous parameter, any other step
  for a stepped one. The request says "a clearly visible change"; the trial script reports a smaller one as missing.
  [FR-012, FR-014, SC-010, SC-015]
- Q5 (is `trial.mjs` tied to Profundum): A. It reads the acceptance script's data file, copies the manual itself instead of
  importing `supplyManual`, and holds no plugin name. Phase 18 runs it unchanged. [FR-018, FR-033, SC-010]
- Q6 (what happens to the finished project): A. `lane-u16.mjs --keep <folder>` copies the whole finished project to a folder
  the user names outside the repository and `F:/tmp`, and checks the hashes. The record says that a copy was made, never
  where. [FR-034, SC-023]

### Session 2026-12-26

- The user's own ruling: a `demo.json` that the LLM saved to disk is its output and counts as the round's file ("the
  demo.json that you read IS the file that the claude session created, so it doesn't make sense to have it output that
  file again"). [FR-013, SC-010]
- The user's own ruling: the first file written for the trial is not used, because its session had read a conversation
  about the project and told the writer that it was a trial. One clean run in a folder outside the repository, with only
  the pack, the manual and the request, takes its place. [FR-013]

## Scope and non-goals

**In scope:** the five items above, the launcher `krate-demo.cmd` (FR-032), and corrections to existing commands where the
chain shows a defect.

**The application contains no AI:** no model call, no speech service, no MCP server. Treat any design that adds one as a
defect. The LLM of the trial runs in the user's own tool.

**Not in this phase:**

- Onboarding a second plugin (Phase 18), a further output format, publishing anything anywhere (roadmap :1686).
- The conformance suite and the shared presentation SDK (Phase 17); Seraphis's Presentation API (Phase 13).
- Further demo types (`demoType` has one value, `apps/krate-demo/contracts/demo-file/demo-file.schema.json:15`).
- An approval step, an approval record or an approval command. S4 removed the second approval of Q9.
- Reading the manual, writing a plan or narration, or generating speech in the application (S1 to S3).
- A graphical interface, a wizard or a command that chains the others. The workflow is the existing subcommands.
- A new artifact kind, demo-file member, catalog member or host method.

## Terms

- **The acceptance file:** the `demo.json` of the trial's last round, byte for byte.
- **A complete round:** a round of the trial whose file has 0 errors and every item of FR-014.
- **The bar round:** the first complete round.
- **The acceptance project:** the demo project the acceptance script makes from it.
- **A replay artifact:** an entry of kind `execution-log`, `screen-recording` or `plugin-audio`
  (`apps/krate-demo/src/project/kinds.ts:72-92`).
- **The phase tree:** `build/krate-demo-probes`. It is built with `KRATE_PRESENTATION_API=ON` and both install switches
  OFF (`CMakeCache.txt:779`, `:988`, `:991`).

## Decisions this spec makes (DS)

- **DS1: no new subcommand, schema or artifact kind.** The commands of the ten steps are all in `runCli`
  (`apps/krate-demo/src/cli/run.ts:60-91`). Three changes to the application are planned: the help text (FR-006), the
  repair command in the refusal lines for recordings and voices, which name none today (FR-007), and the launcher
  `krate-demo.cmd` (FR-032). The second one also changes `src/cli/preview.ts`, whose own refusal for a segment without a
  recording names no command either, and its pinned case in `assembly-preview.test.ts`. [R5] Any other change needs a failing
  test first and is a defect fix.
- **DS2: the workflow includes `metadata`.** The roadmap's table names `init` and `export-pack` for step 1. In between,
  `metadata` makes the snapshot that the pack and the validator read (`apps/krate-demo/src/cli/help.ts:10-12`). The guide
  and both scripts name it under step 1. It is not an eleventh step.
- **DS3: the guide is not part of the pack.** `GUIDE.md` is for the person who runs the application. The pack stays as
  Phase 8 defined it: `AUTHORING.md` and `FORMAT.md` are for the LLM.
- **DS4: voice before recording, with both orders documented.** The plan puts recording (step 7) before voiceover (step 8).
  Phase 14 ships voice first (`VOICE_FIRST = true`, `apps/krate-demo/src/narration/constants.ts:11`), and its default waits for
  the user's ruling on lane C14. The guide keeps the plan's numbering and says that step 8 can come first, and what that
  gains. The acceptance script takes the order from that constant, so the ruling needs no change here.
- **DS5: the trial asks for what the acceptance needs.** Phase 8's request had six fields and its file used no presentation
  action. The request of this phase keeps these fields and adds fixed lines (FR-012). They name no parameter, page or
  element, so the LLM still chooses everything.
- **DS6: Phase 8's trial script stays as it is, and its counting rule gets one exception.** Its attempt names, its
  preconditions (lanes U6, P8 and U8) and its record belong to Phase 8. This phase has its own small script. It imports
  `countTrial` and `extractJsonBlock` (`specs/krate-demo-phase8/evidence/lane-common.mjs:73`, `:166`), and `runRound`
  (`lane-t8-trial.mjs:203`). It does not import `supplyManual`, which has one plugin fixed in it (FR-033). In Phase 8
  the first round with 0 errors decides, and every later round
  is a polish round. Here the first **complete** round decides, because a valid file without a presentation action is not
  what the roadmap asks for. FR-013 says how the imported functions are used under that rule.
- **DS7: parameter changes on screen are judged by eye.** The capture check `ui_updates` looks only at presentation actions:
  the engine hands it one entry per presentation action that changed something visible
  (`apps/krate-demo/src/engine/segment.ts:1130-1141`). It says nothing about a knob that follows a `set_parameter`. Step 4 of
  §19.5 therefore needs frame pairs that the main loop looks at, as lane C12 did with its frames.
- **DS8: refused sources, rebuilt results.** `export` refuses when something it cannot make itself is missing, changed or
  stale: the demo file, the metadata, the report, the recordings, the voices. The narration track, the subtitles, the
  assembly and the video are its own results and it makes them again (`apps/krate-demo/src/cli/export.ts:35-80`). This is how
  the spec reads "an artifact the export depends on is stale" (roadmap :1649-1651).
- **DS9: regeneration is shown on a copy.** The changes that demonstrate it are made in a copy of the finished project, so
  that the reviewed video stays the unedited LLM file with the user's own voice.

## Functional Requirements

### The workflow

- **FR-001** The ten steps of plan §15 MUST be completable, in the plan's order, with the existing subcommands and the
  outside steps of the roadmap's table: no manual edit of a file the application writes, and no step that is not in the
  guide. [roadmap :1639-1652; plan §15]
- **FR-002** `validate` MUST print the outline (title, purpose and duration of each segment), every review flag, and every
  finding up to the report's limit of 200 (`reportFindingsMax`, `apps/krate-demo/src/validator/limits.ts:14`), with the
  number of findings left out. Each finding has its path, value, allowed values and fix. Standard output is
  exactly the report's text, so that it can be pasted back as it is. This exists
  (`apps/krate-demo/src/validator/render-text.ts:23-68`, `report.ts:40-61`); the phase proves it as steps 5 and 6 of the
  chain. [roadmap table, steps 5 and 6]
- **FR-003** Replacing a voice file, or changing a narration text, followed by the commands the application itself names,
  MUST NOT start the host, the plugin or the recorder, and MUST NOT change a replay artifact. When every segment still has
  the result `fits`, it MUST lead to a new export. A longer voice can need more time than the recording can be frozen for
  (at most 3000 ms per hold point, `apps/krate-demo/src/narration/constants.ts:9`, `fit.ts:92-96`). `export` MUST then refuse
  and name the repair: for `needs_rerecording` a new recording of that one segment with `run --segment <id>`; for
  `does_not_fit` a shorter text or a longer demonstration. [roadmap :1669; Phase 14 FR-032]
- **FR-004** Changing the actions of one segment MUST make exactly that segment's three replay artifacts stale. After
  `run --segment <id>` and `export` the video is current, and the replay artifacts of every other segment have their old
  hashes. [roadmap :1669-1670]
- **FR-005** A project whose demo file has an error MUST NOT be run or exported: `run` exits 1 before any host or recorder
  starts, and `export` exits 1 before it writes anything. After the correction and a new `validate` both work.
  [S4; roadmap :1674-1675]
- **FR-006** `krate-demo --help` MUST name the workflow step of each subcommand that belongs to one, and the guide's file
  name. Today only `init` names a step (`apps/krate-demo/src/cli/help.ts:10`). The text about the outside steps (:22-24) stays.
  [plan §15: a simple user-facing workflow]

### `export` as the last gate

- **FR-007** `export` MUST refuse, exit 1, name what is wrong and which command repairs it, and write nothing, in each of
  these states:
  1. the demo file, the metadata snapshot or the validation report is not recorded, missing, modified or stale;
  2. the plugin build record is missing, modified or replaced by another build's;
  3. the report has errors, or names another demo-file hash than the file has;
  4. an execution log, screen recording or plugin audio is not recorded, missing, modified or stale; or the execution log
     is unreadable, of another contract version, or without a usable capture record;
  5. a voice file is not recorded, missing, modified or stale, or its voice record is missing, invalid or names another WAV;
     or its segment is `needs_rerecording` or `does_not_fit`;
  6. a segment that the file no longer has is still recorded.

  The refusals exist (`apps/krate-demo/src/cli/narration-inputs.ts:26-105`, `assembly-inputs.ts:233-298`,
  `apps/krate-demo/src/narration/readiness.ts:9-24`, `voice-asset.ts:69-120`), and so do the commands for points 1 to 3 and 6.
  **For points 4 and 5 the lines name no command today, and this phase adds it:**
  - `recordingProblems` ends each line with `krate-demo run "<projectDir>" --host <exe> --segment <id>`, in the form
    `removedSegmentLines` already has (`assembly-inputs.ts:291-298`);
  - `refusalsOf` ends the lines for a missing recording and for `needs_rerecording` with the same command, and those for a
    missing, stale or unusable voice with `krate-demo import-voice "<projectDir>" --from <dir>`; for a stale voice it also
    names `--confirm-text <id>`;
  - `does_not_fit` keeps "shorten the text or lengthen the demonstration": no command repairs it until the file has changed.

  Each line keeps one segment and one reason (Phase 14 FR-036), and `preview` prints the same lines.
  [roadmap :1649-1651; S4]
- **FR-008** The project format MUST have no approval record and the command line no approval or publish command.
  [S4, Q9; roadmap :1651, :1675]

### The user guide

- **FR-009** `apps/krate-demo/GUIDE.md` MUST describe the whole workflow in the plan's ten steps, in order. Each step has four
  labelled parts, none of them empty: **Who** (the user, the LLM or the application), **Command** (the exact command, or
  "none"), **What you see**, and **If it is refused**. [roadmap :1652-1654]
- **FR-010** The guide MUST describe the outside steps so that a first-time user needs no other document:
  - which files of the pack to give to the LLM, and that the manual is given whole with it;
  - what to ask for: a request text to copy, with the fields to fill in;
  - how to save the answer: the one `json` block, as `demo.json`, without editing;
  - how to paste a report back: the whole report, unchanged, with the sentence that asks for the whole corrected file, and
    that a report lists at most 200 findings and the next round shows the rest;
  - how to read the outline and the review flags, and that an edit by hand is allowed and needs a new `validate`;
  - how to record the voice files from the narration script, and how they are named.

  [roadmap :1652-1654]
- **FR-011** The guide MUST also cover: what must be installed (Node.js, FFmpeg or `KRATE_DEMO_FFMPEG`); the two
  configuration files with an example each (`run-configuration.json`, which `run` needs, and the optional
  `render-configuration.json`); preparing the desktop for a recording; stopping a run; the two regeneration paths,
  with what to do when a changed narration no longer fits (FR-003); and what the application never does (no AI, no speech,
  no publishing). It MUST be written for any plugin and name none. It MUST say that a plugin is loaded by its path.
  The section "Configuration files" MUST also contain `seeds` and "network" (SC-009): without a seed with `sessionStartKeys` the
  editor makes an update check on the network. [R10]
  [roadmap :1652; cross-cutting: no plugin-specific knowledge]

### The acceptance demonstration

- **FR-012** The trial MUST use the pack that `export-pack` writes for the plugin of the phase tree, whose catalog holds the
  plugin's elements. The request MUST be Phase 8's template
  (`specs/krate-demo-phase8/evidence/lane-common.mjs:191-203`) followed by fixed lines that ask for:
  - at least one page or control shown through a presentation or `select_page` action;
  - at least two different parameters changed;
  - for at least two of the parameters that change, one change that a viewer can see: the page with the parameter's
    control shown from at least 0.1 seconds before the change until at least 0.6 seconds after it, in the same segment, with
    no popup open, no other change of the same parameter, no preset load and no set of a parameter that is not automatable in
    that time; and the parameter left with a clearly visible change from the value it had, which is unknown after a preset
    load or such a set (the request uses the words "a clearly visible change"); [R7]
  - a MIDI phrase;
  - `demoType`, with the video type of the request;
  - `provenance` with the manual's URL and SHA-256, both given in the request, and the model's name.

  The request and the fixed text of point 3 (FR-014) name every condition the script checks, without a plugin name. [R7]
  Phase 8's rule that no field names a catalog entry stays in force. [roadmap :1646-1648; plan §19.5 (1) to (5)]
- **FR-013** The trial MUST follow Phase 8's rules with one exception. The LLM gets the pack, the whole manual and the
  request; every reply is stored whole and never edited; only the round's `message.txt` goes back; there are at most five
  paste-backs. **The exception, which replaces Phase 8 FR-052, FR-057 and FR-058 for this trial: the bar is met at the first
  complete round, not at the first round with 0 errors, and that round must be round 6 or earlier.**
  - The count still comes from `countTrial`. It gets, for each round, the report's errors, or for a valid file the number of
    items of FR-014 that are missing. Its first round with 0 is then the bar round.
  - A valid but incomplete round is a counted round, never a polish round. Polish rounds are those after the bar round.
  - `runRound` marks every round after the first valid one as polish, and writes no `message.txt` for a round with 0 errors
    (`lane-t8-trial.mjs:168-186`). The script therefore sets the `polish` value in `round.json` and `trial.json` by the rule
    above, adds the list of missing items to `round.json`, and writes the message of an incomplete round itself. It prints
    its own line about what to do next, not `runRound`'s.
  - The last round MUST be complete too, because its file is the acceptance file.
  - **A file the LLM saved itself.** An LLM with file access may save `demo.json` instead of printing it. The user's
    ruling, 2026-12-26: that file is the LLM's output, so it is not asked for again. `round <reply file> --file <demo.json>`
    then stores the whole reply as `reply.txt` and the bytes of the saved file as the round's `demo.json`, and `round.json`
    says `savedFile: true`. The option is refused when the reply holds a `json` block. `--check` accepts a reply without a
    block only with that marker. A reply without a block and without a saved file is refused as before.
  - The bar and its five paste-backs are measured without help: no content feedback (FR-028) goes to the LLM before the
    bar round, and the paste-backs after it are not counted in the five.

  [`specs/krate-demo-phase8/spec.md:494-603`; roadmap :1646]
- **FR-014** The acceptance file MUST be valid and MUST have all of these. The script checks them on every valid round, from
  the file and the snapshot alone:
  1. at least one `presentation` or `select_page` action;
  2. `set_parameter` or `sweep_parameter` on at least two different parameters;
  3. for at least two of these parameters, a change that can be seen:
     - an element with this parameter in its `relatedParameters`, the control, is visible at the change. The control is visible
       from 100 ms before the change until 600 ms after its end, all inside the segment. The frame before the change (SC-015)
       needs the 100 ms. The frame after it is the first one at least 500 ms after the end; it can be up to two frames late, so
       the control stays 100 ms longer. [R1] Visible means what the validator's own walk says (`followView`,
       `apps/krate-demo/src/validator/presentation-walk.ts:50`; `visibleIn`, `presentation-state.ts:104`). That a page is on
       screen before the change follows from `settle_too_short`, which keeps 300 ms after a page or panel action
       (`timeline.ts:337-347`);
     - No popup that the file opened is open in that time. The walk does not follow popups. [R2]
     - In that time no other action changes the parameter, and no other action makes its value unknown: no preset load, and no
       set of a parameter that is not automatable. [R3]
     - the parameter rests at a value that differs visibly from the one it had before: for a continuous parameter by at
       least 0.10 of the normalised range (0 to 1), for a stepped parameter by any other step. A smaller change is reported
       as missing. The value before is the last one the file gives, or the catalog's default. After a preset it is unknown,
       and the change does not count;
  4. at least one MIDI action;
  5. `demoType`, which the schema leaves optional (`apps/krate-demo/contracts/demo-file/demo-file.schema.json:8`, `:15`).
     `targetDurationMs` is required by the schema. The record prints both next to the request's fields;
  6. a `provenance` whose `manualSha256` equals the hash of the manual supplied, and a non-empty `model`.

  A valid file that lacks one of these gets one more kind of message: the fixed sentence "The file is valid, but the request
  asks for more. Missing: <items>. Return the whole corrected file." The items come from a fixed list with one text per point
  above. The texts name no parameter, page or element. The round counts, and all of this MUST be reached by round 6.
  [plan §19.5 (1) to (5); roadmap :1646-1648 and workflow table, step 3]
- **FR-015** The trial MUST be recorded in a new folder `specs/krate-demo/trials/<YYYY-MM-DD>-<plugin>-phase16-<n>/` with
  Phase 8's record layout, plus the missing items in each `round.json`, the feedback marker of FR-028 and the confirmation
  of FR-029. The script's own `--check` accepts as `message.txt`
  either Phase 8's message or, for a valid but incomplete round, exactly the sentence of FR-014 with the items that the
  check finds again itself, or, for a round at or after the bar round that `round.json` marks as feedback, the user's stored
  feedback text. The record names the model, how the pack and manual were supplied, and every lesson with its
  resolution, and `--check` fails when one of these is empty. `--check` also fails when the record has no confirmation (FR-029),
  or one for another `demo.json` than the last round's. [R11] The trial record's version is 1, `schemaVersion` first in
  `trial.json`; another or a missing version is refused by every reader with both versions named. [R13] No trial folder
  that existed before this trial may be changed. [roadmap :1647-1648]
- **FR-016** If a trial misses the bar, the format specification or the catalog is at fault. It is corrected, the pack is
  written again and a new attempt starts. The bar and the acceptance file are never adjusted by hand.
  [Phase 8 FR-053, `specs/krate-demo-phase8/spec.md:540`]

### The acceptance script

- **FR-017** One script MUST take the acceptance file to the final video with the commands of the application, started as child
  processes with `node src/cli/main.ts ...`, which is what `krate-demo.cmd` starts (FR-032), and check steps 1 to 9 of plan §19.5. It MUST run every command of the
  roadmap's workflow table, `preview` included, which runs before `export`. It MUST name each check after its step and count
  a check that could not be made as failed. The verdict comes in two parts, as in lane C12
  (`specs/krate-demo-phase12/evidence/lane-c12.mjs:31-40`):
  - **The run** makes every check but the look at the frames. It writes the frame pairs and an empty `judgement.md`. If all
    its checks pass, it records step 4 as `pending-judgement` and still exits 1.
  - **`--judge`** starts nothing. It reads `judgement.md` and exits 0 only when every check of the run passed and every
    question about the frames has the answer yes.

  Step 10 is no check of this script. It is closed by the record of lane U16, which `check-acceptance.mjs` reads (FR-027).
  [FR-001; roadmap :1639-1652, :1656-1668]
- **FR-018** Everything that depends on the plugin MUST come from a data file, which the acceptance script and the trial
  script (FR-033) both read: the plugin's name as used in the trial folder's name, plugin bundle, host, sidecar, demo file,
  trial record, run configuration, manual file, manual URL, the edit used for the one-segment check, and the new text used for the narration
  check. The demo file, the trial record and both edits are filled in after T16; the trial script needs none of them. [R4]
  The script MUST contain no plugin name, no parameter ID and no element ID. The folder with the voice files is not in
  the data file, because its path may be in no file of the repository: it is a required argument, `--voices <folder>`.
  - The rules both scripts share are in `evidence/trial-rules.mjs`. The manual file of Profundum is
    `evidence/projects/profundum/manual.html`, in the repository. The tests use `evidence/planted-project.mjs` and
    `apps/krate-demo/tests/helpers/workflow-chain.ts`. [R5]
  - The record folders carry the plugin's name: `evidence/records/lane-b16-<plugin>/`, `lane-v16-<plugin>/record.json`,
    `lane-a16-<plugin>/`, `lane-u16-<plugin>/record.json`. Every lane script takes the data file:
    `acceptance.mjs <data file> --judge`, `lane-u16.mjs <data file>`, `lane-u16.mjs <data file> --keep <folder>`,
    `lane-b16-build.mjs <data file>`. A lane for one plugin changes no record of another. [R8]
  - Both scripts copy the run configuration into the project after `init` and before `metadata`. They exit 2, with nothing
    started, when the application's reader refuses it or when it has no seed with `sessionStartKeys`: without one the editor
    makes an update check on the network. [R10]

  [roadmap Phase 18: the acceptance script is used for Seraphis and again for Profundum]
- **FR-019** The script MUST be repeatable on a later build without a new trial. All its inputs are the data file, the files
  it names, all in the repository or the build tree, V16's record of the data file's plugin
  (`evidence/records/lane-v16-<plugin>/record.json`), and the folder given with `--voices`. A lane for one plugin changes no
  record of another. [R8] It MUST need nothing
  that an earlier lane left in `F:/tmp`. Before it starts anything it MUST compare the files in the folder with the names and
  SHA-256 values in V16's record, and exit 2 when one is missing or differs. It writes `<voices>` in place of the path in
  every record and log. [roadmap Phase 18: "still passes on the same build"; goal 13]
- **FR-020** The evidence for each step MUST be:

  | Step of §19.5 | Evidence |
  |---|---|
  | 1 Ingest the manual | The trial record, and `provenance` of the finished project's manifest: manual hash and model |
  | 2 Load the plugin in the host | Every execution log names the build and host the data file points to, by hash. Step 2's evidence includes that every host session of every run held each seed, unchanged [R10] |
  | 3 Set two parameters | In the logs, at least two different parameters whose change has status `ok` and is confirmed (`after.confirmed`, `apps/krate-demo/src/engine/execution-log.ts:99`) |
  | 4 The UI shows it without the mouse | For two parameters that meet FR-014 point 3, one frame before and one after the change, looked at by the main loop (`--judge`). No code path that could synthesise input (the host source rules) |
  | 5 Deterministic MIDI phrase | What the host and the recording say, for every segment with a MIDI action: each MIDI action has status `ok`; every upload that carries one has a result from the host, neither `refused` nor `not_sent` (`execution-log.ts:45-47`), whose `accepted` is at least the number of that upload's note events; and the capture check `audio` passed with audible intervals, so sound was measured while the notes play (`apps/krate-demo/src/capture/verify.ts:473-507`). The log's demo-file hash is the acceptance file's |
  | 6 Record UI and sound | Every segment's capture record is `completed` and every one of its checks passed |
  | 7 Narration script | `narration-script` wrote one entry per narration segment, with the texts of the file |
  | 8 Voiceover | `import-voice` imported one of the user's files per narration segment |
  | 9 Assemble a short video | `preview` exits 0 and writes its video, then `export` exits 0 and its video passes Phase 15's file check |
  | 10 Understandable and correct | The user's review (FR-025), and the checks of Phases 9 and 15 above. Closed by `check-acceptance.mjs`, not by this script |

  The log's `midi` member is no evidence for step 5: the engine computes it from the compiled file
  (`apps/krate-demo/src/engine/segment.ts:1614-1618`), so comparing it with the file compares the compiler with itself. It is
  used only to count the note events of an upload. [roadmap :1656-1668]
- **FR-021** The script MUST check that the finished project holds all twelve artifact kinds
  (`apps/krate-demo/src/project/kinds.ts:5-8`), that each is `current` and has a hash, and that each has the inputs its rule
  asks for. It MUST store the trace of the final video, with the manual and the model from `provenance`
  (`apps/krate-demo/src/project/trace.ts:89-95`). [roadmap :1671-1673]
- **FR-022** The script MUST show the gate end to end. Before the first recording it plants one unknown parameter ID in the
  file: `validate`, `run` and `export` refuse. It restores the original bytes: `validate` and `run` pass. In the copy of the
  finished project it does the same for `export`. [roadmap :1674-1675]
- **FR-023** The script MUST show the regeneration paths in a copy of the finished project: a replaced voice file; a changed
  narration text; one changed value in one segment. For the first two it MUST show that no run record, host session or
  recording was added or changed. For the third it MUST show that only that segment's replay artifacts changed.
  - The replacement voice is made by the script: the user's own file with 1000 ms of silence added at its end, as lane C14
    does (`specs/krate-demo-phase14/evidence/lane-c14.mjs:554-565`). It takes the segment with the most freeze time left.
  - The changed text comes from the data file and is imported with `--confirm-text`, so the voice keeps its length.
  - After each of the two the script checks that every segment is `fits` before it runs `export`. Another result fails the
    check, and the message says that the change, not the application, is too long.

  [roadmap :1669-1670]
- **FR-024** Before anything else the script MUST run the "no AI inside" check with its self-test, on the application and on
  this phase's scripts (`tools/lint-demo-no-ai.js --root`, :31-33). A hit stops the acceptance. [roadmap :1684; S1]
- **FR-025** The user MUST watch the final video and answer fixed yes/no questions (lane U16). The answers are recorded as
  given. Any "no" keeps step 10 open. [roadmap :1666-1668]

### Content feedback and the user's confirmation

- **FR-028** After the bar round, `trial.mjs` MUST accept a free text from the user about what the file shows or says. It
  stores the text, unchanged, as the latest round's `message.txt`, marks that round as feedback in `round.json`, and the user
  sends it to the same chat. The reply is a polish round, stored and checked like every round: an invalid or incomplete
  reply gets the report or the sentence of FR-014 as usual, and the last round must be complete. Feedback given before the
  bar round, or while the latest round is not complete, is refused with exit 2 and nothing written. Feedback is also
  accepted after `finish`: it takes back the finished state and the confirmation of FR-029, and both are made again. No
  script and no person edits the acceptance file: it stays LLM-written. [Q1]
- **FR-029** Before V16 starts, the user MUST confirm the outline and the narration texts of the last round. `trial.mjs`
  prints both and records the confirmation with the SHA-256 of that round's `demo.json`. The V16 script exits 2, writing
  nothing, when there is no confirmation or it names another file. [Q1]
- **FR-030** After a "no" in U16 that is about what the file shows or says, the way back is content feedback to the same
  chat (FR-028), a new confirmation, V16, A16 and U16. V16 MUST ask for a new voice file only for a narration entry whose
  id or text differs from V16's earlier record. Every other entry keeps its file, which V16 checks against the recorded
  SHA-256. [Q1]

### Build once, the launcher and keeping the result

- **FR-031** The guide is for a person who has this repository. It MUST have a "Build once" section, for Windows only, with:
  `npm ci` in `apps/krate-demo`; the configure command with `KRATE_PRESENTATION_API=ON` and both install switches
  (`VSTWORK_COPY_TO_VST3_FOLDER`, `VSTWORK_INSTALL_PRESETS`) OFF; the build command for `krate_demo_host` and for the
  plugin; and where the plugin bundle, the host and the sidecar are afterwards. It names them with placeholders, not with a
  plugin name. [Q2]
- **FR-032** `apps/krate-demo/krate-demo.cmd` MUST start `src/cli/main.ts`. It works from any folder when it is called by
  its path, passes every argument and the exit code through unchanged, keeps the caller's working folder, so that a
  relative project path means what the user typed, and needs no global install: no `bin` entry, no `npm link`. The guide
  says how to call it by its path and that its folder can be put on PATH, after which the `krate-demo ...` lines of the help,
  the refusals and the guide work as they are printed. [Q3]
- **FR-033** `trial.mjs` MUST take every plugin-dependent value from the data file of FR-018. It copies the manual the data
  file names into the trial record itself, byte for byte, records its SHA-256, and exits 2 when the file is missing. It
  MUST contain no plugin name, so that Phase 18 runs it unchanged with another data file. [Q5]
- **FR-034** `lane-u16.mjs <data file> --keep <folder>` [R8] MUST copy the whole finished project of A16 to the folder the user
  names, and check that every file of the copy has the SHA-256 of its source. It exits 2, copying nothing, for a folder inside the
  repository or inside `F:/tmp`, or one that is not empty, and exits 1 when a file is missing or differs. Lane U16's record,
  `evidence/records/lane-u16-<plugin>/record.json` [R8], says whether a checked copy was made. The folder's path is in no
  record, log or file of the repository. [Q6]

### The acceptance record

- **FR-026** `specs/krate-demo-phase16/evidence/acceptance.md` MUST list, each with a link to its evidence: the ten steps of
  §19.5; the thirteen goals of plan §2 as the rulings leave them; and the clauses of the summary sentence of plan §24, with
  the first clause marked as happening outside the application. Goals 1, 2, 4 and 5 rest on the trial record, all others on
  the application. [roadmap :1676-1683]
- **FR-027** A script MUST check this record: every row is there, every cited file exists, every cited JSON record says it
  passed. The cited records belong together: V16's and A16's demo-file hash is the hash of the trial's last `demo.json`, and
  U16's video hash is the hash of the video in A16's record. [R12] A row without evidence stays open. It is never filled from
  memory. [`CLAUDE.md` "Completion Honesty"]

## Success Criteria

"Gate" means `npm test` in `apps/krate-demo` (Vitest) unless another command is named. It runs in CI as job
`orchestrator-windows`, step "vitest" (`.github/workflows/demo-ci.yml:89`). No gate case starts a real host, plugin,
recorder or FFmpeg. File names of new tests are proposals for the plan.

### The chain (gate)

- **SC-001 (init to export)** Vitest `workflow-chain.test.ts`: one project in a temporary folder goes through `init`,
  `metadata`, `export-pack`, `validate`, `narration-script`, `import-voice`, `run`, `preview`, `export` and `status`, each
  through its command function with a fake host, recorder and FFmpeg. Bars:
  - every exit code is 0, and `status` shows all twelve kinds and every line `current`;
  - nothing is written outside the project. TEMP, TMP, APPDATA, LOCALAPPDATA and ProgramData point to subfolders of the
    temporary folder, in the commands' `env` and in the process. After the chain the three settings folders are empty, and a
    listing of `apps/krate-demo` without `node_modules` (names, sizes, modification times) is the same as before;
  - the same file passes with `run` before `import-voice`.

  [FR-001, DS4]
- **SC-002 (outline and report)** In the same test, the output of `validate` holds every segment's title, purpose and
  duration, every review item and every finding of a file that has each of them, compared with the values in the file.
  Standard output is exactly `renderReportText(report)`. For an invalid file each finding shows its path, value, allowed
  values and fix. A file with more than 200 findings lists 200 and prints the number left out. [FR-002]
- **SC-003 (narration only)** Vitest, on the finished project of SC-001, all process starts counted. In every row there are 0
  host starts and 0 recorder starts, and the hash of every replay artifact is the same as before:
  - a longer voice file whose missing time the recording's hold points can take (`fits`), `import-voice`, `export`: exit 0
    and a new video;
  - a changed narration text, `validate`, `import-voice --confirm-text <id>`, `export`: exit 0, a new video, and the
    subtitles hold the new text;
  - a voice file that gives `needs_rerecording`: `export` exits 1, names `run` with `--segment <id>` and writes nothing;
  - a voice file that gives `does_not_fit`: `export` exits 1, says to shorten the text or lengthen the demonstration, and
    writes nothing.

  [FR-003]
- **SC-004 (one segment)** Vitest, on the finished project: one action value of one segment changes. After `validate`,
  `status` reports exactly 3 stale replay artifacts, all of that segment. `export` refuses. After `run --segment <id>` exactly
  one segment was replayed, `export` exits 0, and every other segment's replay hashes are unchanged. [FR-004]
- **SC-005 (planted error)** Vitest: an unknown parameter ID is planted in the project of SC-001, once before the first run
  and once after the export. `validate`, `run` and `export` each exit 1 and name the ID or the command `validate`; 0 host,
  recorder and FFmpeg starts; `export` changes no file. With the original bytes back and `validate` run, `run` and `export`
  exit 0. [FR-005]
- **SC-006 (every refusal of `export`)** Vitest, one table with one row per state of FR-007 (at least 30 rows: each artifact
  of points 1 to 5 in each state that applies to it, and point 6). Per row: exit 1; the message names the artifact, what
  is wrong with it and the subcommand that repairs it, and for points 4 to 6 the segment as well; the listing of the project
  folder is unchanged; 0 FFmpeg renders. The one row without a command is `does_not_fit`, whose message says what to change
  in the file. A row that an existing test holds with all these bars is cited in the table, not
  written twice. The existing cases that pin the lines of points 4 and 5 without a command are changed first and seen to
  fail: `assembly-readiness.test.ts:69-70`, `:92`, `assembly-inputs.test.ts:456-481`, `engine-narration-seam.test.ts:167`,
  `assembly-preview.test.ts:282` (the line of `src/cli/preview.ts`) [R5].
  [FR-007]
- **SC-007 (no approval)** Vitest: no property name in `contracts/project/project.schema.json` and no subcommand or option in
  the parser contains "approv" or "publish", and a manifest with an added `approval` member is refused. [FR-008]
- **SC-008 (help)** The help cases of `cli.test.ts` hold the new text: every subcommand of the roadmap's table with its step
  number, and `GUIDE.md`. [FR-006]

### The guide (gate)

- **SC-009** Vitest `guide-doc.test.ts` reads `GUIDE.md`. Bars:
  - ten step headings, in the plan's order, each with the four labels of FR-009 and text after every label;
  - every `krate-demo` command line in a code block is accepted by `parseCommand`
    (`apps/krate-demo/src/cli/usage.ts:95`), and each subcommand of the roadmap's table and `metadata` occurs;
  - the request text equals the trial's template, and the paste-back sentence equals the trial's sentence;
  - both example configuration files are accepted by the application's own readers;
  - each row below: the guide has the section, and the section contains every text of the row. The plan may reword a heading
    or a text, but may not drop a row;
  - no plugin name, by the rule of `tools/lint-demo-plugin-names.js:31-37`: folders under `plugins/` except `shared`, in any
    letter case.

  | Section | Must contain | From |
  |---|---|---|
  | Build once | `npm ci`, `KRATE_PRESENTATION_API=ON`, `VSTWORK_COPY_TO_VST3_FOLDER=OFF`, `VSTWORK_INSTALL_PRESETS=OFF`, `krate_demo_host`, `.vst3`, `krate_demo_host.exe`, "sidecar", `demo/metadata.json`, "Windows" | FR-031 |
  | Start the application | `krate-demo.cmd`, "PATH" | FR-032 |
  | Give the pack and the manual to the LLM | `AUTHORING.md`, `FORMAT.md`, `catalog.json`, `demo-file.schema.json`, `examples/`, "the whole manual" | FR-010 |
  | What to ask for | the request text | FR-010 |
  | Save the answer | `json`, `demo.json`, "without editing" | FR-010 |
  | Paste a report back | the paste-back sentence, "the whole report", "200" | FR-010 |
  | Read the outline and the review flags | "outline", `REVIEW`, "by hand", `krate-demo validate` | FR-010 |
  | Record the voice files | `narration-script.txt`, the file name `<narration id>.wav`, `.flac`, `.mp3`, `.m4a` | FR-010 |
  | What you need | Node.js, FFmpeg, `KRATE_DEMO_FFMPEG` | FR-011 |
  | Configuration files | `run-configuration.json`, `render-configuration.json`, an example of each, `seeds`, "network" [R10] | FR-011 |
  | Which plugin is loaded | `--module`, "path" | FR-011 |
  | Prepare the desktop | "unlock", "notifications", "mouse" | FR-011 |
  | Stop a run | `Ctrl+C`, `abort` | FR-011 |
  | Change only the narration | `import-voice`, `--confirm-text`, `export`, `needs_rerecording`, `does_not_fit` | FR-003, FR-011 |
  | Change one segment | `--segment`, `export` | FR-004, FR-011 |
  | What the application never does | "AI", "speech", "publish" | FR-011 |

  [FR-009 to FR-011, FR-031, FR-032]

### Scripts (`node --test`, run by the build agent; in no gate)

- **SC-010 (trial script)** `node --test "specs/krate-demo-phase16/evidence/*.test.mjs"`, on planted records in a temporary
  folder: [FR-012 to FR-015, FR-018, FR-033]
  - the request keeps to the template and holds the words "a clearly visible change";
  - a change of a continuous parameter from 0.50 to 0.59 is reported as missing and from 0.50 to 0.60 is not; a stepped
    parameter moved by one step is not;
  - the trial runs from a planted data file: the manual it names is copied byte for byte and its hash recorded, a missing
    manual gives exit 2, a second data file with other values is followed without a change of the script, and the script
    holds no plugin name, by the same rule as SC-009;
  - each missing item of FR-014 is found and gives the fixed sentence with that item. Point 3 has four planted files: the
    control's page is never shown; it is left less than 500 ms after the change; the value does not change; and one
    parameter is right but not two. Point 3 has six more planted files, each reported as missing: a change at time 0; a change
    while a popup is open; a second `set_parameter` of the same parameter 200 ms after the change; a `load_preset` 200 ms after
    it; a page that is left exactly 500 ms after it; a change after a `load_preset` with no set of the parameter in
    between. [R6] Points 5 and 6 have a missing `demoType`, a wrong manual hash and an empty model;
  - the count: complete in round 6 passes and in round 7 fails; valid in round 1, 2 or 3 and complete only in round 7
    fails; valid in round 3 and complete in round 5 passes with 4 paste-backs, and rounds 4 and 5 are not polish rounds; a last round that
    is not complete fails;
  - `--check` accepts the fixed sentence as `message.txt` of a valid but incomplete round, and refuses it for other items
    than the missing ones;
  - an edited reply is found;
  - `start` with an existing record folder exits 2 and changes nothing in it;
  - `--check` fails on an empty model, an empty field about how the pack was supplied, a manual supply other than `whole`,
    and a lesson without a resolution;
  - a `trial.json` without `schemaVersion`, and one of another version than 1, is refused by every reader with both versions
    named. [R13]
- **SC-011 (acceptance script)** The same command. No plugin, host or FFmpeg is started. [FR-017 to FR-023]
  - Each check of FR-020 to FR-023 fails on a planted project that breaks exactly that check. For step 5 these are a
    refused upload, one that was not sent, one with fewer accepted entries than note events, and a failed `audio` check.
  - Each check of FR-020 to FR-023 that rests on files is run on a planted project whose files break it: collecting and
    judging together. Only facts from child processes are given as data. Where one planted fault breaks two checks by their
    definition, the case names both. Beside it, `runApp`, `runChild` and `hostProcesses` have cases of their own. [R14]
  - The seeds: a run configuration without seeds is refused with exit 2 and nothing started, and a finished project without
    the file fails the check of step 2. [R10]
  - The frame pair: a change just after a frame's timestamp takes the frame before that one; a gap in the timestamps;
    timestamps that do not start at 0; a gap that swallows the frame before or after is a problem, never a guess. [R9]
  - Two data files in turn: V16's record for plugin B leaves plugin A's record and A's preconditions as they were. The
    records of plugin B change nothing in plugin A's record folders, and `--judge` reads the record of the plugin its data
    file names. [R8]
  - The verdict: a run whose checks all pass is `pending-judgement` and exits 1; `--judge` then exits 0 with every answer
    yes, and 1 with a "no", a missing answer or a failed check of the run.
  - The inputs: with an empty work folder and no trial project left, the script finds every input from the data file, the
    stored files and `--voices`. A voice folder with a missing or changed file, or no `--voices`, is refused with exit 2,
    and the folder's path is in no file the script writes.
  - The script holds no plugin name, by the same rule as SC-009. A data file of another version is refused with both
    versions named.
- **SC-012 (record check)** The same command: a missing row, a missing file and a record that did not pass are each reported.
  So is each mismatch between the records, one case each: V16's demo-file hash is not the hash of the trial's last
  `demo.json`; A16's is not; U16's video hash is not the hash of the video in A16's record. [R12] [FR-027]

- **SC-021 (feedback and confirmation)** The same command, on planted records: [FR-013, FR-015, FR-028, FR-029]
  - feedback after the bar round becomes that round's `message.txt` byte for byte, the next round is a polish round, the
    number of paste-backs to the bar does not change, and `--check` accepts the record;
  - feedback before the bar round, or after an incomplete or invalid latest round, exits 2 and changes nothing;
  - feedback after `finish` removes the finished state and the confirmation;
  - `--check` refuses an unmarked `message.txt` with a free text, and a feedback marker before the bar round;
  - `--check` fails on a finished record without a confirmation, and on one whose confirmation names another `demo.json` than
    the last round's; [R11]
  - the V16 script exits 2 without a confirmation and with one for another `demo.json`, and writes nothing.
- **SC-022 (only changed voices)** The same command: with an earlier V16 record and a new acceptance file that changes one
  narration text, V16 asks for exactly that entry. It accepts the unchanged files by their recorded hashes and refuses one
  that differs. V16's record for plugin B leaves plugin A's record and A's preconditions as they were: V16 for plugin B asks
  for all of B's entries. [R8] [FR-030]
- **SC-023 (keep)** The same command, on a planted project: `lane-u16.mjs <data file> --keep <folder>` [R8] with an
  empty folder copies every file, the hashes match, and the record says a copy was made. A folder inside the repository, inside `F:/tmp` or not empty exits 2 with
  nothing copied. A copy changed before the hash check exits 1 and records no copy. The folder's path is in no file the
  script writes and in none of its output. [FR-034]

### The launcher (gate)

- **SC-020** Vitest `launcher.test.ts` starts `krate-demo.cmd` by its path from a temporary folder whose path has a space:
  `--help` exits 0 with the output of `src/cli/main.ts --help`; a relative project path with a space is used relative to that
  folder and arrives as one argument; a failing command and a usage error return the same exit code and output as
  `main.ts` run directly. `apps/krate-demo/package.json` has no `bin` entry. [FR-032]

### Lanes

- **SC-013 (trial, lane T16)** The user's LLM writes the acceptance file. The script's `--check` exits 0: the record is
  complete, the bar round is round 6 or earlier (at most 5 paste-backs, counted as FR-013 says), and the last round has 0
  errors and every item of FR-014. It prints the number of paste-backs. The record holds the user's confirmation of the last
  round (FR-029): `--check` also fails when the record has no confirmation, or one for another `demo.json` than the last
  round's. [R11] Record:
  `specs/krate-demo/trials/<date>-profundum-phase16-<n>/`. [FR-012 to FR-016, FR-028, FR-029]
- **SC-014 (acceptance, lane A16)** On Profundum, with the user's voice files, every check of the run passes, and after the
  frames were looked at `node specs/krate-demo-phase16/evidence/acceptance.mjs <data file> --judge` [R8] exits 0. That covers
  steps 1 to 9.
  Bars, beside those of FR-020 to FR-023:
  - every command of the roadmap's workflow table ran in the finished project, and `preview` exited 0 and wrote its video
    before `export` started;
  - both system listings (plug-in folders, preset folders, settings) are identical before and after;
  - no `krate_demo_host.exe` is left running;
  - the final video is at least as long as the file's content, and Phase 15's file check passes;
  - no narration segment is `does_not_fit`. A segment marked `needs_rerecording` is recorded once more with
    `run --segment`, and must then fit.

  Record: `specs/krate-demo-phase16/evidence/records/lane-a16-<plugin>/` [R8]. [FR-001, FR-017 to FR-024]
- **SC-015 (frames, lane A16)** For at least two different parameters the main loop looks at the pair of frames and answers
  two questions with yes: "Does the control for this parameter show another value in the second frame?" and "Is the
  editor free of any other window?" The recorder never draws the mouse pointer
  (`apps/krate-demo/src/capture/ffmpeg-recorder.ts:161`). The pairs are a frame before the change and the first frame at least
  500 ms after its end. The frame before the change is the last one before the change minus one frame period, because picture
  and sound are aligned only to one frame. Frame times are the recording's timestamps. [R9] The parameters are chosen by
  FR-014 point 3, which T16 has already checked, so a file that cannot meet this never reaches A16. The script applies the rule again to the current snapshot before the first recording and
  stops if fewer than two parameters are left. The answers are in `judgement.md`, and `--judge` reads them.
  [FR-014, FR-017, FR-020 step 4, DS7]
- **SC-016 (review, lane U16)** The user answers these questions with yes, after watching the whole final video:
  1. Would someone who does not know the plugin understand what is shown?
  2. Is everything that is said about the plugin correct?
  3. Do picture and sound show what the voice is talking about at that moment?
  4. Is the plugin's own interface clearly visible, and its sound clearly audible?
  5. Are the voice and the subtitles easy to follow?
  6. Do you accept this as the first prototype's demonstration?

  Record: `specs/krate-demo-phase16/evidence/records/lane-u16-<plugin>/record.json` [R8], with the hash of the video. [FR-025]
- **SC-017 (acceptance record)** `node specs/krate-demo-phase16/evidence/check-acceptance.mjs` exits 0 on the finished
  `acceptance.md`: 10 of 10 steps, 13 of 13 goals, and every clause of the §24 sentence. The main loop runs it, after U16.
  [FR-026, FR-027]
- **SC-018 (no AI)** `node tools/lint-demo-no-ai.js --self-test` and
  `node tools/lint-demo-no-ai.js --root specs/krate-demo-phase16/evidence` exit 0, in A16 on the commit it runs at. The
  dependency maps of `apps/krate-demo/package.json` are the same as at the phase base. [FR-024]
- **SC-019 (CI)** On the roadmap's pull request, `demo-ci.yml` job `orchestrator-windows` is green, with "vitest", "no-ai
  check" and "plugin-names check" among its steps (:89, :172-206). [cross-cutting]

## Lanes that need the user or the main loop

No agent runs a lane, and none is in a gate. The main loop runs the scripts, one at a time and alone, never asks anything
of the user through stdin, and commits. The rules shared by the earlier phases hold: exit 2 is a failed precondition with
nothing started or written, exit 1 a failed check or a judgement that is still open, exit 0 a pass.

**What has to be done first.** Phase 14's lanes U14 and C14 and the ruling on them, then Phase 15's A15 and U15. A ruling
there can change how `run` records or how the video sounds, which would make this phase's recordings worthless. T16 and V16
do not depend on them and can come earlier.

| Lane | Who | What the user does first | What is run | Record |
|---|---|---|---|---|
| B16 | main loop | Nothing. Installs are OFF in the phase tree, checked first | `lane-b16-build.mjs <data file>` [R8]: one capped build of `Profundum` and `krate_demo_host` in `build/krate-demo-probes`; the warning check on its log | `evidence/records/lane-b16-<plugin>/` [R8] (paths, sizes, SHA-256) |
| T16 | user | Chooses an LLM. After `start`: fills the request's fields, gives the pack, the manual and the request to a fresh chat, saves each reply whole, and sends only `message.txt` back. May give content feedback after the bar round, and confirms the outline and narration before V16 | The trial script: `start`, `round <reply>`, `feedback <text file>`, `finish`, `confirm`, `--check` | `specs/krate-demo/trials/<date>-profundum-phase16-<n>/` (SC-013) |
| V16 | user | Reads the narration script of the acceptance file. Records one voice file per narration segment (after a U16 "no": only for changed texts, FR-030) into a folder outside the repository, every project and `F:/tmp`, and keeps it | A script that writes the narration script, and one that checks and hashes the files; both take the data file [R8] | `evidence/records/lane-v16-<plugin>/record.json` [R8]: names, lengths, hashes. Never the folder |
| A16 | main loop, on the user's desktop | Unlocks the desktop, turns notifications off and leaves mouse and keyboard alone. FFmpeg is installed | `acceptance.mjs <data file> --voices <folder>`; then the main loop answers the frame questions in `judgement.md` and runs `acceptance.mjs <data file> --judge` [R8] | `evidence/records/lane-a16-<plugin>/` [R8] (SC-014, SC-015, SC-018) |
| U16 | user | Watches the final video to the end, with sound. Names a folder to keep the project in | `lane-u16.mjs <data file>`, which prints the path and hash of the video of A16 and the six questions; then `lane-u16.mjs <data file> --keep <folder>` [R8] | `evidence/records/lane-u16-<plugin>/record.json` [R8] (SC-016) |
| CI | user | Opens the one pull request of the roadmap | `demo-ci.yml` | The run's log lines, quoted in `compliance.md` (SC-019) |

`evidence/` is `specs/krate-demo-phase16/evidence/`.

**Order:** B16, T16, V16, B16 again if its inputs changed, A16, U16, then SC-017, then CI. B16's record stays valid as long
as nothing under `plugins/`, `dsp/`, `cmake/`, `extern/`, `apps/krate-demo/host/` or `CMakeLists.txt` has changed since.

**Restarts.** A new trial attempt means new voice files. A code fix after A16 repeats A16 and then U16, not the trial or the
voices. The one exception to "new voice files" is content feedback in the same chat
(FR-030). A "no" in U16 goes to the user as a question: is it the file (content feedback to the same chat, FR-028), the
voice (V16 again) or the application (a defect)?

**Media.** No video, recording or voice file enters the repository. The project and the videos stay in
`F:/tmp/krate-demo-phase16/`, which must not be cleaned between V16 and the end of U16, its `--keep` copy included (FR-034).

**Not needed:** pluginval, `tools/gen-screenshots.js`, clang-tidy and the CPU lane. No plugin source, C++ file or
`process()` changes.

## Contracts

| Contract | Version | Change | Writer | Reader and version check |
|---|---|---|---|---|
| Demo file, metadata, catalog, report, execution log, capture record, voice record, assembly, project manifest, run and render configuration | 1 each | None | as before | as before |
| Acceptance data file (evidence, not application) | 1 | New: the plugin-dependent values of FR-018, `schemaVersion` first | main loop, by hand | The trial script and the acceptance script, each of which refuses another version before it starts anything |
| Lane records of B16, V16, A16, U16 | 1 | New, `schemaVersion` first; U16 says whether a checked copy was made | the lane scripts; U16: the main loop, from the user's answers | The next lane's script, and `check-acceptance.mjs`, which reads the lane records of B16 and V16 too [R13] |
| Trial record | 1 [R13] | Phase 8's layout with `schemaVersion` first in `trial.json` [R13]; one more fixed message (FR-014); the missing items in `round.json`; the polish marker counts from the bar round (FR-013); a feedback marker (FR-028) and the confirmation (FR-029) | the trial script and the user | This phase's own `--check`, not Phase 8's. Another or a missing version is refused by every reader with both versions named [R13] |

The demo-file schema does not change, so `FORMAT.md` does not either. If a trial lesson changes one of them, both change in
one step and every example is validated again.

## Safety

- **Plugins load from the phase tree, by explicit path.** Never from a system VST3 folder. No lane installs anything, and
  B16 checks both install switches before it builds.
- **Nothing of the user's setup is touched.** No test and no lane writes to a system plug-in folder, ProgramData or the
  user's settings. The host's settings folder is a new temporary one for each session, seeded from the run configuration
  (Phase 10 FR-064, `specs/krate-demo-phase10/spec.md:924-940`), so the remembered zoom and the update state are the
  session's own. A16 compares system listings before and after.
- **Where files are written.** Tests: a temporary folder. Lanes: `F:/tmp/krate-demo-phase16/`, the record folders and the new
  trial folder. The user's voice folder is only listed and read. Its path reaches A16 as the argument `--voices` and is in no
  record, log or data file (FR-018, FR-019). The one other place written is the folder given with `--keep`, whose path is
  in no record or log either (FR-034).
- **An unvalidated file is never replayed.** The planted file of FR-022 reaches only commands that must refuse it.
- **Stopping.** A run ends as Phase 10 defines it: schedule cleared, notes released, recorder and host stopped. A16 has a time
  limit for every command, ends the process tree it started when one is exceeded, and then checks that no host is left.
- **No input is generated** and none is read. The desktop is left alone during A16.
- **No network.** The only LLM is in the user's own tool, and no script sends anything to it.
- **No publishing.** The final video is a local file.

## Edge cases

| Case | Behaviour |
|---|---|
| The LLM's file names an unknown parameter, preset, pattern, page or element | `validate` reports it; the report goes back; counted as a round |
| A ramp on a parameter that is not automatable | `validate` refuses it (Q15); counted as a round |
| The file is valid but lacks an item of FR-014 | The fixed sentence with the missing items; counted as a round, not as a polish round |
| The file is valid in round 2 and complete only in round 7 | The trial misses the bar (FR-013, FR-016) |
| A round after the bar round is invalid or incomplete | The trial is not finished: the last round must be complete |
| The LLM returns no `json` block or several | Phase 8's format reminder; not a round |
| `manualSha256` differs from the manual supplied | Named as missing item; step 1 stays open until it is right |
| `demo.json` is edited after `validate` | `run` validates it itself; `import-voice`, `preview` and `export` name `krate-demo validate` |
| The plugin is rebuilt between the trial and A16 | The project of A16 is made new from the current bundle. If the new catalog lacks a name the file uses, `validate` says so and the lane fails |
| The plugin's version changed since the trial | The validator's finding names both versions; Phase 18's rerun needs a new trial or a reviewed edit of `pluginVersion`, recorded as such |
| Catalog, demo-file or record of another contract version | Refused where it is read, both versions named |
| The plugin crashes or hangs, or the editor closes, during A16 | Phase 10's failure handling and one retry; then the run exits 4 and the lane fails with the run record kept |
| Notes still sounding after a stopped run | Released in cleanup; the log's cleanup steps are checked in A16 |
| The recorder is not installed or stops | A16 refuses before the start without FFmpeg; a failed take is a failed run |
| A voice file is missing, has the wrong name or is unreadable | V16 finds it before A16 |
| The user's voice is longer than the segment allows | Voice first holds the recording; a segment that still does not fit fails SC-014, and the user records it shorter or a new round asks the LLM for less text |
| Fewer than two changed parameters have their control on screen | The trial finds it in the same round (FR-014 point 3), before the user records any voice |
| The new catalog of a later build no longer links a control to its parameter | A16 stops before the first recording (SC-015) |
| A changed voice or text no longer fits the recording | `export` refuses and names the repair (FR-003). In FR-023 the change is chosen so that it fits |
| The voice folder was moved, or a file in it changed | A16 exits 2 before it starts anything (FR-019) |
| A notification covers the editor in a frame | The second question of SC-015 is "no"; A16 runs again |
| The one-segment edit gives the value the file already has | The script refuses the data file: the edit must change the segment |
| `F:/tmp` was cleaned after A16 | A16 runs again from the data file, the stored demo file and `--voices` (FR-019), then U16. Nothing it needs was in `F:/tmp` |
| The user does not like a valid, complete file | Content feedback to the same chat (FR-028); no hand edit of the acceptance file |
| A change smaller than 0.10 of a continuous parameter's range | Reported as missing by the trial (FR-014 point 3) |
| `--keep` names a folder inside the repository or `F:/tmp`, or one that is not empty | Exit 2, nothing copied (FR-034) |

## Existing repo pieces

| File | Lines read | Reuse or change |
|---|---|---|
| `apps/krate-demo/src/cli/run.ts` | 1-91 | Reuse: the dispatcher; every command of the ten steps |
| `apps/krate-demo/src/cli/help.ts` | 5-28 | **Change** (FR-006) |
| `apps/krate-demo/src/cli/usage.ts` | 16-50, 95-193 | Reuse: `parseCommand`, for the guide's test |
| `apps/krate-demo/src/cli/metadata.ts` | 32-35, 127 | Reuse: `MetadataDeps`, the seam for the fake host |
| `apps/krate-demo/src/cli/run-command.ts` | 100-122 | Reuse: `RunCommandDeps.engine`, the seam for the fake host and recorder |
| `apps/krate-demo/src/cli/narration-inputs.ts` | 26-105 | Reuse: the refusals for the file, the snapshot and the report |
| `apps/krate-demo/src/cli/export.ts`, `preview.ts` | 31-86; 23-48 | Reuse: the export steps; both print the refusal lines. **Change** (FR-007): `preview.ts` names the `run` command in its own refusal for a segment without a recording (:28) [R5] |
| `apps/krate-demo/src/cli/assembly-inputs.ts` | 122-298 | **Change** (FR-007): `recordingProblems` names the `run` command. Reuse: `removedSegmentLines` as the model |
| `apps/krate-demo/src/narration/readiness.ts` | 1-38 | **Change** (FR-007): `refusalsOf` names the command |
| `apps/krate-demo/src/narration/fit.ts`, `voice-asset.ts` | 68-171; 61-120 | Reuse: the fit results and the voice states |
| `apps/krate-demo/src/validator/render-text.ts`, `report.ts` | 1-68; 30-65 | Reuse: the outline of step 5, the limit of 200 findings |
| `apps/krate-demo/src/validator/presentation-walk.ts`, `presentation-state.ts`, `timeline.ts` | 1-163; 1-125; 34-80, 185-216, 337-347 | Reuse by the trial and acceptance scripts: which control is on screen when a parameter changes (FR-014 point 3) |
| `apps/krate-demo/src/project/kinds.ts`, `trace.ts`, `staleness.ts` | 5-142; 89-95; 122-166 | Reuse: the twelve kinds and their inputs, the trace, the states |
| `apps/krate-demo/src/engine/execution-log.ts` | 29-105 | Reuse: the log's parameter, action, upload and build members, through its reader |
| `apps/krate-demo/src/engine/segment.ts` | 841-880, 1587-1623 | Read: an upload's result comes from the host, the log's `midi` member does not |
| `apps/krate-demo/src/capture/verify.ts` | 467-507 | Reuse: the `audio` check as evidence for step 5 |
| `apps/krate-demo/src/engine/run-configuration.ts` | 62-123 | Reuse: the reader, for A16 and the guide's example |
| `apps/krate-demo/src/narration/constants.ts` | 5-11 | Reuse: `VOICE_FIRST` |
| `apps/krate-demo/host/tests/host-source-rules.test.mjs` | 87-89, 352-369 | Reuse: no input-synthesis call in the host (step 4) |
| `apps/krate-demo/tests/helpers/` | exports of `engine-project`, `fake-engine-host`, `fake-ffmpeg`, `fake-audio-tool`, `scripted-capture`, `narration-project`, `assembly-project`, `cli`, `listing` | Reuse for SC-001 to SC-006. **Change:** `scripted-capture.ts` and `assembly-project.ts` [R5] |
| `apps/krate-demo/tests/unit/regenerate.test.ts`, `narration-refit.test.ts`, `assembly-readiness.test.ts`, `assembly-export.test.ts`, `run-gate-cli.test.ts` | case lists | Reuse: they hold parts of SC-003 to SC-006. None goes from `init` to `export` |
| `apps/krate-demo/tests/unit/cli.test.ts` | 69-104 | **Change:** the pinned help text |
| `apps/krate-demo/tests/unit/assembly-readiness.test.ts`, `assembly-inputs.test.ts`, `engine-narration-seam.test.ts`, `assembly-preview.test.ts` | 60-94; 440-482; 155-168; 271-284 | **Change:** the pinned refusal lines without a command (SC-006); the last file is added by [R5] |
| `tools/lint-demo-plugin-names.js` | 21-109 | Reuse: its rule for plugin names, `shared` excluded |
| `apps/krate-demo/tests/fixtures/demo-files/profundum-reference/run-configuration.json` | whole | Reuse: the model for A16's run configuration, with the update-state seed |
| `specs/krate-demo-phase8/evidence/lane-common.mjs`, `lane-t8-trial.mjs` | 57-268; 1-660 | Reuse by import, with the counting of FR-013; not changed (DS6), except that `2aae47aa1` lets `lane-t8-trial.mjs` take a demo file an LLM saved itself |
| `specs/krate-demo-phase12/evidence/lane-c12.mjs` | 1-110, 436-449 | Model: frames, `judgement.md`, `--judge`, the verdict `pending-judgement` |
| `specs/krate-demo-phase14/evidence/lane-common.mjs`, `lane-c14.mjs` | 1-130; 1-420, 545-600 | Reuse: listings, install check, hashes. Model: voice folder rules, commands as child processes, the voice with added silence |
| `specs/krate-demo-phase15/evidence/lane-common.mjs` | 1-60 | Reuse: record reading, loading application modules, the list of checks |
| `tools/lint-demo-no-ai.js` | 1-70 | Reuse with `--root`; not changed |
| `.github/workflows/demo-ci.yml` | 1-212 | Not changed: "vitest" picks up new cases by its glob |

## New components

| File | Purpose |
|---|---|
| `apps/krate-demo/GUIDE.md` | The user guide (FR-009 to FR-011, FR-031) |
| `apps/krate-demo/krate-demo.cmd` | The launcher (FR-032) |
| `apps/krate-demo/tests/unit/launcher.test.ts` | SC-020 |
| `apps/krate-demo/tests/unit/workflow-chain.test.ts` | SC-001 to SC-005, on one helper that builds the project through the commands |
| `apps/krate-demo/tests/helpers/workflow-chain.ts` | The helper of `workflow-chain.test.ts` [R5] |
| `apps/krate-demo/tests/unit/export-refusals.test.ts` | SC-006, SC-007 |
| `apps/krate-demo/tests/unit/guide-doc.test.ts` | SC-009 |
| `specs/krate-demo-phase16/evidence/lane-common.mjs` | This phase's paths, phase base and record helpers |
| `specs/krate-demo-phase16/evidence/lane-b16-build.mjs` | Lane B16: `<data file>`; record `records/lane-b16-<plugin>/` [R8] |
| `specs/krate-demo-phase16/evidence/trial.mjs` | Lane T16: manual copy, request, rounds, the check of FR-014, the count of FR-013, feedback, confirmation, record, `--check` |
| `specs/krate-demo-phase16/evidence/trial-rules.mjs` | The rules the trial and the acceptance script share: the request, the fixed texts, a change that can be seen, the count [R5] |
| `specs/krate-demo-phase16/evidence/trial-record.mjs` | Reading, settling and checking the trial record; `trial.mjs` re-exports it [tasks] |
| `specs/krate-demo-phase16/evidence/planted-trial.mjs` | Test code: builds a trial record round by round [tasks] |
| `specs/krate-demo-phase16/evidence/v16-voice.mjs` | Lane V16: the confirmation check, the script to record from (only changed texts on a repeat), and the check of the files; record `records/lane-v16-<plugin>/record.json` [R8] |
| `specs/krate-demo-phase16/evidence/acceptance.mjs` | The acceptance script (FR-017 to FR-024): the run with `<data file> --voices <folder>`, and `<data file> --judge`; record `records/lane-a16-<plugin>/` [R8] |
| `specs/krate-demo-phase16/evidence/acceptance-checks.mjs` | The planned checks, collecting the facts and judging them; `acceptance.mjs` re-exports it [tasks] |
| `specs/krate-demo-phase16/evidence/acceptance-frames.mjs` | The frame pairs, `judgement.md` and the verdict; `acceptance.mjs` re-exports it [tasks] |
| `specs/krate-demo-phase16/evidence/planted-project.mjs` | Test code: a finished project for SC-011 [R5] |
| `specs/krate-demo-phase16/evidence/acceptance-profundum.json`, `projects/profundum/run-configuration.json` | The data of Profundum |
| `specs/krate-demo-phase16/evidence/projects/profundum/manual.html` | The manual page of Profundum, generated once and committed [R5] |
| `specs/krate-demo-phase16/evidence/lane-u16.mjs` | Lane U16: the video's path and hash, the questions, `<data file> --keep <folder>`; record `records/lane-u16-<plugin>/record.json` [R8] |
| `specs/krate-demo-phase16/evidence/acceptance.md`, `check-acceptance.mjs` | The acceptance record and its check |
| `specs/krate-demo-phase16/evidence/*.test.mjs` | SC-010 to SC-012, SC-021 to SC-023 |
| `specs/krate-demo-phase16/evidence/lanes.md` | The lane register |

## Review notes

- **The user's voice files of Phase 14 are not enough.** That phase expected them to be used again here
  (`specs/krate-demo-phase14/spec.md:721`). They speak the hand-written reference file, and the acceptance file is written by
  an LLM, with its own narration. Lane V16 therefore asks for new recordings.
- **Phase 8's file cannot be the acceptance file.** It has parameter changes and MIDI but no presentation action, and its
  `provenance` has no manual hash (`specs/krate-demo/trials/2026-12-18-profundum-phase8-1/rounds/1/demo.json`).
- **`AUTHORING.md` does not mention `provenance`**; only `FORMAT.md` does (:234-238), as an optional member. The request asks
  for it, so the authoring guide does not change.
- **Review of 2026-12-25, how the issues were resolved.** All were accepted. No threshold was lowered.
  - The trial's count: the first complete round decides, as an explicit exception to Phase 8 FR-052, FR-057 and FR-058
    (DS6, FR-013).
  - The controls of the changed parameters are checked in the trial, not first in A16 (FR-012, FR-014 point 3). While
    adding this, a second cause of the same late failure was closed: a change that ends at the value it started from, such
    as a sweep there and back, shows no difference between the two frames.
  - The refusals of `export`: the first of the two proposed ways was taken. The lines for recordings and voices get their
    command, instead of a weaker bar (DS1, FR-007).
  - Step 5: the proposal to compare `accepted` with the number sent was taken in a form the log can answer. `accepted`
    counts the entries of the whole upload, parameter points included (`apps/krate-demo/src/host/adapter.ts:490-508`), and
    the log does not hold the number of those points. The bar is therefore "at least the number of note events". The host
    validates an upload as a whole and refuses all of it or none (`apps/krate-demo/host/src/process_loop.cpp:1215-1239`).
    That `transitionCount` equals the transitions sent is enforced by the engine itself
    (`apps/krate-demo/src/engine/segment.ts:874-877`), so a completed log implies it.
  - A narration change that no longer fits the recording is a refusal with a named repair, as Phase 14 FR-032 rules
    (FR-003). The host is still not started.
- **Refinements of the plan** (`plan.md` §12.1), written into the rows by task T002. No threshold was lowered. A file marked
  `[tasks]` comes from the corrections in `tasks.md`.
  - [R1] FR-014 point 3: the control stays on screen from 100 ms before the change until 600 ms after its end, instead of 500 ms.
  - [R2] FR-014 point 3: no popup is open in that time.
  - [R3] FR-014 point 3: no other action changes the parameter or makes its value unknown in that time.
  - [R4] FR-018: both edits are filled in after T16 too.
  - [R5] FR-018, DS1, SC-006, "Existing repo pieces", "New components": the added files, and `preview.ts` with its test.
  - [R6] SC-010: six more planted files for point 3.
  - [R7] FR-012: the request names every condition of a change that can be seen.
  - [R8] FR-018, FR-019, FR-034, SC-011, SC-014, SC-016, SC-022, SC-023, the lanes table, "New components": record folders per
    plugin, and the data file as an argument of every lane script.
  - [R9] SC-015, SC-011: the frame before the change is chosen one frame period earlier, by the recording's timestamps.
  - [R10] FR-011, FR-018, FR-020, SC-009, SC-011: the run configuration with its seeds is copied into the project and checked.
  - [R11] FR-015, SC-013, SC-021: `--check` needs the user's confirmation of the last round.
  - [R12] FR-027, SC-012: the cited records belong together, by hash.
  - [R13] FR-015, SC-010, Contracts: the trial record has version 1.
  - [R14] SC-011: the checks that rest on files run on planted projects.
- **Not run while writing this spec:** no test, build, lint, recording or export. Statements about code come from reading it
  at the commit above.
- **Outside tools.** This phase names no new tool or library. FFmpeg 9.1 and its documentation are cited in Phase 15's spec
  (https://ffmpeg.org/download.html); the plan stage confirms the version again.

## Open questions

None. The roadmap defers no decision of Phase 16 to this spec. Two rulings of earlier phases are still to come (voice first
and its limits after lane C14, and the video defaults after lane U15). This phase follows both without a change of its own.
