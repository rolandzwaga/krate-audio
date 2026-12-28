# Feature Specification: Krate Demo Phase 24: Graphical Project Editor and Partial Regeneration

**Spec slug:** `krate-demo-phase24`
**Roadmap:** `specs/Krate-demo-roadmap.md` → Phase 24 (:1931-1954). Decisions log: S1 (no AI inside, :51), S2 (the voice is imported, :55), S3 (no
manual is read, :58), S4 (validation is the only gate, :60), Q9 (nothing is published, :80), Q12 (the real window is recorded, :87). Research
questions R25 (:484) and R28 (:488). Phase 16's workflow table. Cross-cutting constraints from :2148.
**Plan sections read** (`specs/ai_vst_demo_production_system_plan.md`): §12.3, §15 (:821), §16, §18, §21 Milestone 7 (:1091), §22, §23, §24.
**Depends on:** Phase 16 (`specs/krate-demo-phase16/spec.md`, "P16"), which is built. Through it: Phase 4 (manifest, staleness), 7 (validator), 9
(capture), 10 (engine, "P10"), 14 (narration), 15 (assembly, "P15").
**State of the later phases (2026-12-27):** Phase 17 is complete, with two items that wait for CI (roadmap :1711). Phase 18 has no status line in the
roadmap yet (:1754). Its code is in the tree this spec was checked against (commits `69311ba74` and `7ffd2ef21`); its compliance report says
INCOMPLETE: 17 items wait for lanes, 2 for CI, and one requirement is partial (`specs/krate-demo-phase18/compliance.md`). This phase needs nothing from Phase 18, but reuses files that
Phase 18 changed: `src/metadata/generate.ts`, `src/validator/presentation-state.ts`, `src/validator/rules.ts`, `src/engine/compile.ts`. Phases 19, 20, 22, 23, 25 and 26 are
planned and not built. **This phase is built last, after Phases 25, 22, 23, 19, 20 and 26.** See DS11 and FR-066. The line numbers in this spec are those
of the commit named under "Status"; the plan and the build find code by name.

**Probe results read** (`specs/krate-demo/probes/results.md`): P1-15 (:456). FFmpeg's `ddagrab` records a rectangle of the desktop, so a window
that lies over the plugin would be recorded. DS9 follows from that.

**Checked while writing** (2026-12-27)

| Tool | What was confirmed | Where |
|---|---|---|
| Tauri 2, a stack candidate | `@tauri-apps/cli` 2.13.1 is the latest; `apps/krate-manager` pins 2.12.6. A child process is started from Rust with `app.shell().sidecar(..).spawn()`; it gives output events and `child.write(..)`. Started from the page, this needs `shell:allow-spawn`. WebDriver tests work on Windows | https://registry.npmjs.org/@tauri-apps/cli/latest; https://v2.tauri.app/develop/sidecar/; https://v2.tauri.app/develop/tests/webdriver/ |
| WebView2, used by Tauri on Windows | the Evergreen runtime is part of Windows 11 and updates itself | https://learn.microsoft.com/en-us/microsoft-edge/webview2/concepts/distribution (updated 2026-10-02) |
| Electron, a stack candidate | 45.8.2 is the latest. Context isolation is the default since 12, the sandbox since 20, no Node.js in the page since 5. **The binary is downloaded at the first start in development mode**, unless `npx install-electron --no` was run before. Playwright's support for Electron is marked experimental | https://registry.npmjs.org/electron/latest; https://www.electronjs.org/docs/latest/tutorial/security; https://www.electronjs.org/docs/latest/tutorial/installation; https://playwright.dev/docs/api/class-electron |
| Node.js 24 (page of v24.24.0) | on Windows, `subprocess.kill()` with `SIGINT` or `SIGTERM` ends the process "forcefully and abruptly", so a parent cannot stop a command cleanly with a signal | https://nodejs.org/docs/latest-v24.x/api/child_process.html |
| Electron's and Tauri's own network code | Electron's `net` module sends HTTP(S) requests from the main process, `net.fetch` included; `autoUpdater` asks a server for updates. Tauri has the plugins HTTP Client, Websocket, Upload, Updater and Localhost. None of these is a name that the "no AI inside" check denies today | https://www.electronjs.org/docs/latest/api/net; https://www.electronjs.org/docs/latest/api/auto-updater; https://v2.tauri.app/plugin/ |
| jsdom 31.0.1 (the version of `apps/krate-manager`), run for this spec | markup put into a page with `innerHTML` creates its elements, but runs neither its script nor its `onerror`, also with `runScripts: 'dangerously'`. A Tab key event does not move the focus. So a test there can prove neither "no script runs" nor "is reached with Tab" (SC-012, SC-016) | run on 2026-12-27 |

**Status:** DRAFT. Specification only, no implementation. Krate Demo is a Windows application (user ruling 2026-12-15).
**Date:** 2026-12-27. Verified against `feat/krate-demo` at `9eaa0416a`. Paths without a root are under `apps/krate-demo/`.

---

## Overview

Krate Demo gets a window. Today a person takes a demo project from the plugin to the finished video with eleven commands, and edits
`demo.json` in a text editor. After this phase the same person can do all of it in a graphical editor: create a project, export the pack,
open the demo file that the LLM wrote, change it while the validator judges every change, run it, import the voice, watch the preview,
repeat only the parts that are out of date, and export the video.

The editor adds no rules. Every step is done by the same command code as today, so a project made in the editor and one made with commands are the
same. The command line stays.

## Clarifications

### Session 2026-12-27

The answers below are the main loop's recommended answers, taken under the user's blanket approval of 2026-12-25 ("assume I use all your recommended
answers"). They are not specific rulings; the user can still overrule each one. The 1000 ms bar (SC-007) and the 30 s bar (SC-010) stay proposals.

**Confirmed by the user on 2026-12-27, so a specific ruling:** Q6. Undo and redo, full keyboard use and "Re-record all" stay.

- Q1: When a segment is moved or removed in the outline form, does only the segment list change, or also what depends on it? → B: the dependent members change in the same edit, as one undo step: removing a segment also removes its narration entry and its shots; moving one sets `startTimeMs` again so that no segment overlaps. FR-024 and SC-008 get an exception for these two edits. [FR-022, FR-024, FR-031, FR-034, SC-005, SC-008, SC-025]
- Q2: Are catalog IDs typed by hand, or suggested from the snapshot? → B: each ID field suggests matching names from the snapshot while the user types and still accepts any text, with a test for the map from schema member to catalog list. [FR-033, SC-024]
- Q3: What happens to unsaved changes at closing, switching the project and "Open a demo file"? → A: the editor asks each time: save, discard or cancel. While a command runs, closing asks both questions, and a chosen save is written after the command has ended. [FR-032, FR-043, SC-023]
- Q4: May "Remove old recordings" record the first segment again although it is current? → A: yes, as FR-052 has it: no command changes; the price is one real desktop recording of an unchanged segment, and the editor says so before it starts. [FR-052, SC-005]
- Q5: Is the rest of the file's text kept when a form edit changes it? → A: kept: only the characters of the edited member change. [FR-024, FR-034, SC-008, SC-025]
- Q6: Which of the three additions stay (keyboard use with labels, undo and redo, "Re-record all")? → A: all three. [user ruling of 2026-12-27; FR-006, FR-031, FR-053, SC-005, SC-008, SC-016]
- Q7: Which actions need saved text? → A: the five of FR-029, and also `narration-script`, `import-voice` and "Re-import voice", in the page and in the receiving code. [FR-029, SC-003]
- Q8: How many projects can be open, and can two commands run at once? → A: one editor window, one open project, one command in total; starting the editor again reports that it is already open. [FR-008, FR-040, SC-011, SC-022]
- Note given with the answers: this phase is built last, after Phases 25, 22, 23, 19, 20 and 26; code is found by name, not by line; the first task checks what those phases changed, and new commands and options get their place in the editor. Windows only. [FR-001, FR-012, FR-066, SC-002, SC-026]

## Scope and non-goals

**In scope**

- A desktop window for Windows, started from this repository (part A).
- Every workflow step the application owns, done by the commands' own code (part B).
- Editing the demo file, with validation on every edit and the report ready to copy (part C).
- Running, stopping and recovering (part D).
- Status and repeat actions for each segment (part E).
- The "no AI inside" check, the plugin-name check, CI and the guide extended to the editor (part F).

**The phase does not** (roadmap :1954)

- replace the CLI. No command, option, exit code or printed line of today changes.
- write a demo file for the user. There is no "generate", no template, no empty demo file and no suggested content.

**Also not in scope**

- Any AI: no model call, speech service or MCP server (S1, S2). There is no "re-plan" action.
- Reading a manual (S3). Plan steps 2 to 4 stay with the user and their LLM. The editor only says what to do.
- Approvals (S4) and publishing (Q9).
- A picture of the plugin inside the editor, a timeline with waveforms, a voice recorder, a video player or a cutting tool.
- Closed lists for IDs while an action is edited. The editor suggests names and accepts any text (FR-033).
- An installer, a signed release or an update check. As the CLI, the editor runs from the repository.
- Undo across a closed window, two people editing one project, macOS and Linux.

**Owned by others:** publishing presets and the catalog difference (Phase 22), the meaning of shots (23), MIDI kinds (25), quality checks (26). The
editor shows them only as DS11 says.

## Terms

- **Editor:** the graphical application of this phase. The plugin's own window is always called the **plugin window**.
- **Command:** a subcommand of `krate-demo`, run by `runCli` (`src/cli/run.ts:60`).
- **Working text:** the demo file as it is in the editor now, saved or not.
- **Replay artifacts** of a segment: its execution log, screen recording and plugin audio (`src/project/kinds.ts:72-92`).
- **Demo segment / narration entry:** `segments[]` and `narration[]` of the demo file. An entry names the segment it belongs to.
- **Chain helper:** `tests/helpers/workflow-chain.ts`, which runs the real commands with a fake host, recorder and FFmpeg.

## Decisions this spec makes (DS)

- **DS1. The stack is chosen in the plan stage** (roadmap :1939). This spec fixes what the choice must satisfy (FR-001 to FR-006). The candidates are
  Tauri 2, which `apps/krate-manager` uses, and Electron. A local web server with a page in the browser is out: it needs an open port, and the
  "no AI inside" check forbids network modules (`tools/lint-demo-no-ai.js:76`, no exception exists).
- **DS2. The editor drives the commands and has no rules of its own.** This is the simplest way to "the same project state as the CLI". The
  editor reads state through the application's interfaces (`openProject`, `status`, `readiness`, `readLockState`) and changes a project only
  through commands. There are three exceptions, all files that the user writes by hand today: `demo.json`, `run-configuration.json` and
  `render-configuration.json`.
- **DS3. One process per command.** The project's lock holds the process ID of its owner, and a lock counts as abandoned only when that process is
  gone (`src/engine/jobs.ts:145-147`). If commands ran inside the editor's own process, a command that failed badly would block the project until
  the editor was closed. A long command would also freeze the window.
- **DS4. The editor stops a command by message, not by signal.** `run` can be stopped by a line on its input (`src/cli/run-command.ts:91-98`).
  `preview` and `export` stop only on `SIGINT` or `SIGBREAK` (`src/cli/assembly-inputs.ts:200-206`), and on Windows a parent cannot send these cleanly (see
  the Node.js row above). The commands already take their signal source as an argument (`CliIo.signals`, `src/cli/run.ts:29`). So the
  editor's command process supplies that source and turns the editor's message into the stop. No command changes.
  **A stop must not get lost when it comes early.** The commands register their handlers only after their first checks
  (`src/cli/assembly-inputs.ts:182-206`, `src/cli/run-command.ts:189-190`), and the engine ignores an abort while no run is active
  (`src/engine/index.ts:93-94`). So the command process remembers a stop message and delivers it when a handler is registered, in a later turn of the event
  loop, not inside the registration itself.
- **DS5. Two views of one text.** Forms cover what the roadmap names: outline, actions, narration. Everything else in the file (marker
  lists, references, shots, members of later versions) is edited in a text view of the same working text. So nothing in the file is out of
  reach and no form is needed for each member.
- **DS6. Validation while editing writes nothing.** `validateDemo` works in memory (`src/validator/gate.ts:177`). It is fast enough to follow every edit.
  Measured for this spec on the dev box, Node 24: the accepted Profundum file (53 kB, 4 segments) 5.6 ms median, 65 ms at the first call; a
  file of 0.92 MB with 64 segments 32 ms median, 92 ms at most. The report is recorded in the project only by the `validate` command.
  Its inputs are not loaded for each edit: the check that they are current hashes every file of the project, recordings and video included
  (`src/project/status.ts:46-61`). They are loaded when the states are read (FR-051).
- **DS7. The Run step and the repeat actions are different things.** The Run step offers everything `run` can do, including a new take of a
  segment that is current. The repeat actions of part E are offered only for what is out of date, as the roadmap says (:1945-1946).
- **DS8. Re-assembling is one action for the whole project.** The narration track, the subtitles, the assembly and the video exist once
  (`src/project/kinds.ts:100-140`). A segment shows that the video is out of date because of it (FR-050); the action is `export`.
- **DS9. The editor keeps out of the recording.** The host already keeps the plugin window above all ordinary windows
  (`host/src/editor_window.cpp:205-208`), so the editor cannot cover it, as long as the editor is itself an ordinary window. It must also not
  take the focus or open dialogs in that time.
- **DS10. Paths of this computer live in the editor's own settings.** The manifest holds the plugin's module but neither the host program nor the
  sidecar, and the CLI asks for both each time. The editor remembers them in a settings file in the user's profile, never in the project.
- **DS11. Later phases are found, not assumed.** This phase is built last, after Phases 25, 22, 23, 19, 20 and 26. The first task of the plan checks which of
  Phases 18, 19, 20, 22, 23, 25 and 26 are in the tree, what their compliance reports say and what they changed, and finds code by name, not by line (FR-066).
  The editor covers the commands and options that exist then. FR-012 makes a later addition fail a test
  until somebody decides how the editor shows it.
- **DS12. The editor is a package of its own**, `editor/`, with its own `package.json` and lockfile. The application's TypeScript settings must not
  contain the browser's types (`tests/unit/package.test.ts:52`), and its dependency list is pinned (:252-254).
- **DS13. Tests put their fakes in at the start of the command process, never by a switch.** `runCli` has no argument for a fake host, recorder or FFmpeg
  (`src/cli/run.ts:21-30`, `:60`), and the chain helper's fakes are arguments of the command functions inside the test's own process. So the command
  process is a module whose loop takes the function that runs a command, `(argv, io) => Promise<ExitCode>`. The shipped entry file gives it `runCli`. A second entry
  file below the tests gives it a function with fakes on a real clock. Which entry file is started is an argument of the receiving code's constructor. No
  message, option, setting or environment variable can select it.

## Functional Requirements

In brackets: the source of each requirement. **[addition of this spec]** marks what goes beyond the roadmap and the plan; the Review notes list these for the
user to accept or strike.

### A. The window

- **FR-001.** The editor MUST run on Windows 11 from this repository (it is a Windows application only), started by `krate-demo-editor.cmd` next to `krate-demo.cmd`, from any folder.
  Preparing it is part of the guide's "Build once" section. It installs nothing on the system and writes no registry entry: no uninstall entry, no start-up
  entry, no file type and no key under its own name. [roadmap :1939; P16 FR-031, FR-032]
- **FR-002.** The editor MUST open no port, load no remote page, script, font or picture, and make no network request of its own, at the first start
  too. What a stack has to download is downloaded in "Build once". The page has a content policy that allows its own files and the channel to
  its own process, and nothing else. Links to other pages and new windows are refused. Requests that the chosen stack makes by itself (update checks, spell-check
  lists, reports) are switched off by its window and launch options, as far as the stack has such options. [cross-cutting "No AI inside"]
- **FR-003.** The page MUST have no direct access to files or processes. It asks its own process through a fixed list of typed messages. That process
  checks each message and refuses an unknown one. No message carries a command line, and none names a program to start. [cross-cutting; DS2]
- **FR-004.** The editor MUST NOT read or write the screen, send input to another window, or know a screen coordinate. [cross-cutting "Semantic, never positional"]
- **FR-005.** The editor MUST contain no name of a plugin, parameter, preset or element. [cross-cutting "No plugin-specific knowledge"]
- **FR-006.** Every function MUST be reachable with the keyboard, and every control has a text label. State is never shown by colour alone.
  [addition of this spec, confirmed by the user on 2026-12-27]
- **FR-007.** Text from a demo file, a report or a command MUST be shown as text and never be interpreted as markup.
  [follows from FR-003: these texts come from outside the application]
- **FR-008.** There MUST be at most one editor at a time, with one window and one open project. Starting the editor again MUST report that it is already open;
  the second start opens no editor window, writes nothing (so the settings file has one writer) and opens no port (FR-002). Opening another project replaces
  the open one. While a `run` runs, the report of a second start follows FR-045. [Clarification Q8]

### B. The workflow

- **FR-010.** Every workflow step that the application owns MUST be reachable in the editor. The step names and their order are those of plan §15.
  [roadmap :1941-1944, :1949]

  | Plan step | In the editor | Command |
  |---|---|---|
  | 1 Select a plugin | choose the project folder and the plugin's module; read the plugin's data; export the pack to a folder | `init`, `metadata`, `export-pack` |
  | 2 to 4 | a text that says what the user does with the pack, the manual and their LLM; and "Open a demo file" (FR-020) | none |
  | 5, 6 Review, edit, validate | part C; "Validate" for the saved file at any time (FR-028) | `validate` |
  | 7 Run | the whole file, chosen segments, resume, or a trial without recording | `run`, with `--segment`, `--resume`, `--dry-run` |
  | 8 Voice | write the script to a folder; import a folder; accept a recording for a changed text | `narration-script`, `import-voice`, with `--confirm-text` |
  | 9 Preview | make the preview and open it | `preview` |
  | 10 Regenerate, export | part E; export and open the video | `run --segment`, `import-voice`, `export` |
  | any time | the state of the project | `status` |

- **FR-011.** Each command MUST be run through `runCli` with the arguments that a user would type, in a process of its own that ends with the command.
  Except for the three files of DS2 (`demo.json`, `run-configuration.json`, `render-configuration.json`), the editor writes no artifact, and it never writes a
  manifest entry, a report or a lock itself. The process is built as DS13 says. [DS2, DS3, DS13]
- **FR-012.** One table in the editor's code MUST hold every command name and every option of `src/cli/usage.ts`, each with its place in the editor or the
  reason why it has none. Only `presentation` has none: it is a test tool and belongs to no workflow step. A name or option missing from
  the table fails a test. [roadmap :1949; DS11]
- **FR-013.** The editor MUST show a command's output unchanged, whether it ended well, and what the exit code means. The text can be copied. [P16 FR-007]
- **FR-014.** The editor MUST open an existing project, also one made with the CLI, and a project made in the editor MUST work with the CLI. The editor
  puts nothing of its own into the project folder. [roadmap :1949]
- **FR-015.** `run-configuration.json` and `render-configuration.json` MUST be supplied in the editor: by choosing a file, which is copied, or by editing
  the text. The readers of the application judge them (`readRunConfiguration`, `src/engine/run-configuration.ts:63`; `readRenderConfiguration`,
  `src/assembly/configuration.ts:31`), and the editor shows their message. The editor proposes no content. When the run configuration is
  missing, the editor says so before the Run step. The render configuration is optional: when it is missing, the editor shows no error and says that the
  defaults apply (`src/assembly/configuration.ts:21`). [roadmap :1949; `GUIDE.md:93-126`]
- **FR-016.** The editor MUST remember the host program, the known projects and each project's sidecar in its settings file (DS10), and nothing else. A
  remembered path that no longer exists is shown as missing; no command is started with it. [DS10; the CLI asks for these paths at each call]
- **FR-017.** The preview and the final video MUST open in the program that Windows has registered for them, only when the user asks, and only
  `render/preview.mp4` or `render/final-demo.mp4` of the open project. [plan §15 step 9]

### C. The demo file

- **FR-020.** "Open a demo file" MUST copy a chosen file's bytes unchanged to `demo.json` of the project, and then run `validate` (FR-028). It asks first when
  `demo.json` exists. The chosen file is only read. This is the only way the editor brings a demo file into a project; without one, it shows FR-010's text for steps
  2 to 4. [roadmap :1942, :1954]
- **FR-021.** The review view MUST show what `validate` prints: for each segment its title, purpose and duration, then every review flag and every
  finding. [P16 FR-002]
- **FR-022.** Forms MUST allow editing:
  - **outline:** the title and the target duration of the demonstration; title, purpose and start time of each segment; their order; removing a
    segment. A segment has no duration of its own in the file: the validator's outline shows it (FR-021);
  - **actions:** every member of an action; adding, removing and moving an action;
  - **narration:** the text and the delivery notes of an entry.

  A form shows the members that the demo-file schema has for the chosen action type, so a type added to the schema needs no new form code. A new action
  starts with the type the user chose and no other value. Removing and moving a segment also change what FR-034 names. [roadmap :1942]
- **FR-023.** The text view MUST show the whole working text and allow any change to it, also one that is no longer JSON. While the text is no JSON or has no
  segment list, the forms say so and are locked; the text view stays open. [DS5]
- **FR-024.** A form edit MUST change only the member it is about. Every other member keeps its value, its name and its place in the order, members that
  the editor does not know included. The rest of the file's text is kept as it is: only the characters of the edited member change (with the separators
  that adding or removing it needs), so line breaks, spacing and number spelling elsewhere stay. The editor never changes `schemaVersion` or the
  references of a member that stays. The only edits that change more than one member are the two of FR-034. [DS5; DS11: members of later versions;
  Clarifications Q1, Q5]
- **FR-025.** After every edit the working text MUST be validated with `validateDemo` and the same inputs as the `validate` command: snapshot, plugin
  build, run configuration, presentation schema (`src/cli/validation-inputs.ts:112-151`, `readInputs`). These inputs are loaded, and checked to be current,
  whenever the states are read (FR-051), not on each edit. Nothing is written. A report is shown with the text it belongs to; a report for an older text is
  never shown as the current one. When the inputs are missing or not current, the editor shows the application's message instead of a report.
  [roadmap :1942; DS6]
- **FR-026.** A finding or review flag MUST lead to the member its path names, in the form or in the text view. [plan §15 steps 5 and 6: the report is what the
  user repairs the file with]
- **FR-027.** "Copy report" MUST put the text of `renderReportText` (`src/validator/render-text.ts:47`) for the working text on the clipboard: the
  same text as `validate` prints for a file with these bytes. So the user can paste it to the file's author. [roadmap :1942-1943]
- **FR-028.** The working text MUST be savable whether it is valid or not. Saving writes `demo.json` completely or not at all. A text without a change is not
  written. `validate` MUST run by itself after every save, after FR-020's copy, and after the editor has taken over an outside version (FR-030), so that the
  project's report belongs to the file on disk; `narration-script`, `import-voice`, `preview` and `export` refuse without such a report
  (`src/cli/narration-inputs.ts:26-47`). "Validate" is also an action of its own, available whenever the working text is saved and no command runs. When
  `validate` refuses, for example because the metadata is missing, its message is shown. [roadmap :1950]
- **FR-029.** Run, resume, preview, export and the trial without recording MUST be impossible in the two cases below; `narration-script`, `import-voice` and
  "Re-import voice" also in case (b). [roadmap :1950; cross-cutting "An unvalidated file is
  never replayed"]
  - **(a) The saved file has an error.** The editor's page locks the actions and says why, and the commands refuse by themselves (P16 FR-005, FR-007).
  - **(b) There are unsaved changes.** The page locks the actions, says why and offers to save. A command cannot know this, because it reads
    `demo.json` from the disk. So the editor's receiving code refuses the operation before it starts a command process. Case (b) locks these eight: run,
    resume, the trial, preview, export, `narration-script`, `import-voice` (with and without `--confirm-text`) and "Re-import voice"; the repeat actions of
    FR-052 and FR-053 that run one of them are locked with them. [Clarification Q7]
- **FR-030.** When `demo.json` changes outside the editor, for example because the LLM's corrected file was saved over it, the editor MUST notice it
  before the next save and at the latest when its window gets the focus. Without unsaved changes it reads the new file. With unsaved changes it
  asks which of the two to keep. It never overwrites a changed file without that answer. While a command runs, reading and asking wait until it has
  ended. [roadmap :1943: the report goes to the file's author, who sends a new file; DS2]
- **FR-031.** Undo and redo MUST cover all edits since the file was opened, in both views. An edit of
  FR-034 is one undo step. [addition of this spec, confirmed by the user on 2026-12-27]
- **FR-032.** When there are unsaved changes and the user closes the window, switches to another project or uses "Open a demo file", the editor MUST ask
  each time, inside the page: save, discard or cancel. Nothing is saved without that choice. "Save" saves as in FR-028 and then goes on; "discard" goes on
  without writing the working text; "cancel" changes nothing and keeps the working text. A save that fails or is refused (FR-040) leaves the editor open with
  the working text. While a command runs, closing asks both this question and that of FR-043; "cancel" or "no" leaves everything as it was, and a chosen save
  is written after the command has ended, before the editor closes. [Clarification Q3]
- **FR-033.** Each field of an action form that holds a catalog ID (parameter, preset, page, pattern, element) MUST suggest the matching names that the
  project's metadata snapshot has, while the user types, and MUST still accept any text. One map in the editor's code says which schema member takes its
  suggestions from which list of the snapshot; a test holds it against the demo-file schema. Without a current snapshot the fields suggest nothing and
  accept text. [Clarification Q2]
- **FR-034.** Removing a segment in the outline form MUST also remove its narration entry and its shots. Moving a segment MUST set `startTimeMs` again, so
  that the segments start in their new order and none overlaps another (the validator reports neither `segments_out_of_order` nor `segments_overlap`);
  the durations are those of the validator's outline. Each is one edit and one undo step. These two are the only exceptions to "one member" of FR-024;
  the rest of the text is kept. No file of the project is deleted. [Clarification Q1]

### D. Running and stopping

- **FR-040.** The editor MUST run one command at a time, in total (there is one open project, FR-008). While one runs, saving and the other commands are locked. When another process
  holds the project's lock, the command's own refusal is shown (exit 6). No command guards the editor's own writes, so the receiving code guards them: directly before
  it writes one of the three files of DS2 (a save, "Open a demo file", a configuration file) it reads the lock with `readLockState`. When the lock is `live` or
  `unreadable` it writes nothing, keeps the working text, and shows who holds the lock with the facts of `lockHeldLine` (`src/engine/jobs.ts:184`). Otherwise a save would end a run
  of the CLI with `demo_file_changed` (`src/engine/segment.ts:392-398`). [R28; P10]
- **FR-041.** While a command runs, the editor MUST show the progress lines that the command prints, as they come. [R28; plan §18]
- **FR-042.** `run` MUST offer pause, continue and stop, with the engine's own meaning of these: after a pause the interrupted segment is recorded again from its start
  (`GUIDE.md`, "Stop a run"). `preview` and `export` MUST offer stop. After a stop the project is as the command leaves it after the same stop on the
  command line, and the exit code is 5 where it is 5 there. A stop works from the moment the command was started (DS4). The editor never ends a command process by
  force while that process still answers. [plan §18 "Human pause/abort"; DS4]
- **FR-043.** Closing the editor while a command runs MUST ask first, inside the page. After "no" nothing has changed. After "yes" it stops the command (FR-042), or waits
  for it when it has no stop (`init`, `metadata`, `import-voice`, `export-pack`, `narration-script`, `validate`, `status`), and only then closes. With unsaved changes it also asks FR-032's question, and a chosen save is written after the command has ended. After a stopped run all notes are
  released, and no host, recorder or FFmpeg process is left. [plan §18]
- **FR-044.** When the editor's process disappears without closing, the running command MUST notice that its connection is gone and stop as in FR-042; a command
  without a stop runs to its end. When the command's process disappears, the editor shows it as failed and stays usable; the next command recovers the lock as today
  (`src/engine/jobs.ts:249`). [plan §18]
- **FR-045.** From the start of a `run` until its process has ended, the editor MUST NOT be a topmost window, take the focus, come to the front, or open a separate window,
  a dialog of the system or a notification. A question that the user causes in this time (closing, FR-043) appears inside the page; FR-030's question waits until the
  run has ended. Before the start the editor shows what `GUIDE.md` says under "Prepare the desktop" and says that the plugin window will lie above the editor. [DS9; Q12]

### E. Status and repeating parts

- **FR-050.** For each demo segment the editor MUST show the state of its three replay artifacts and of its narration entry's voice file, with the reason,
  and whether the voice fits the recording. The values are those of the `status` command: `StatusReport` (`src/project/index.ts:29`), `Readiness`
  (`src/narration/index.ts:61`) and the comparison of the render settings. For the project it shows the metadata, the report and the four
  project-level results in the same way. [roadmap :1945]
  - **The video is out of date because of this segment.** The editor MUST show this at a segment when `final-video` is recorded and not `current`, and one of the
    segment's four artifacts (three replay artifacts, one voice file) either is not `current` or was recorded after the video: its manifest entry's `recordedAt` is later than that
    of `final-video`. The time is used because the recorded inputs of the narration track and the video hold one fingerprint for all voice files together
    (`src/project/kinds.ts:104`, `src/project/manifest.ts:27-28`) and so do not say which one changed. What belongs to no single segment (titles, start times, render settings,
    a damaged video) is shown for the project only, with the reason `status` gives. [DS8]
  - **Recordings of segments that are no longer in the file.** Replay artifacts in the manifest whose segment ID `demo.json` does not have MUST be listed as such, with their
    IDs. A removed segment and a changed segment ID both lead to this.
- **FR-051.** The states MUST be read again after every command, after every save, and when the window gets the focus. While a command runs, the last one waits for
  its end. [follows from FR-050: a repeat action is offered only for what is out of date now]
- **FR-052.** These repeat actions MUST exist, each offered only in the case named. [roadmap :1945-1946; DS7, DS8]

  | Action | Offered when | What it runs |
  |---|---|---|
  | Re-record | a replay artifact of this segment is stale, missing, modified or not recorded, or its voice needs a longer recording (`needs_rerecording`) | `run --segment <id>` |
  | Re-import voice | the voice file of this segment's narration entry is stale, missing, modified, unusable or not recorded | `import-voice` for this entry |
  | Re-assemble | a project-level result is not current, every segment is ready for it, and there is no recording of a removed segment | `export` |
  | Remove old recordings | there is a recording of a removed segment, and "Re-record" is offered for no segment | `run --segment <first ID of the file>` |

  The last action follows the command's own advice: `preview`, `export` and `import-voice` name this repair, because only a `run` forgets such recordings
  (`src/cli/assembly-inputs.ts:296-302`, `src/engine/run.ts:495-520`). The editor shows that line, and, before the action starts, says that the first segment is recorded again by it, although it
  may be current: one real recording of the desktop. No command changes for this. When "Re-record" is offered
  for some segment, that action does the same, and the editor says so. No file is deleted.

  When nothing is out of date, no action is offered and the editor says that everything is current.
- **FR-053.** "Re-record all" MUST start one `run` with a `--segment` for each segment for which "Re-record" is offered, and for no other.
  [addition of this spec, confirmed by the user on 2026-12-27]
- **FR-054.** "Re-import voice" MUST take one audio file of any name. The editor copies it as `<narration ID>.<extension>` into a new empty folder outside the
  project, runs `import-voice` on this folder, and deletes the folder afterwards. The chosen file is only read. When the command skips the file
  because it was recorded for the earlier text, the editor shows this and offers to accept it (`--confirm-text <ID>`). [R25; `src/narration/import.ts:259`]
- **FR-055.** Repeating one segment MUST leave every file and every manifest entry of all other segments unchanged: `execution/segments/<other>/`,
  `media/segments/<other>/`, and `voice/<narration ID>.wav` and `.json` of every narration entry that belongs to another segment (voice files are named by
  narration ID, `src/project/kinds.ts:95-96`, not by segment ID). The narration track, the subtitles, the assembly and the video belong to no segment and
  change with the next `export` or `import-voice`. [roadmap :1951]
- **FR-056.** When a change makes every recording stale (a new plugin build, or other parameters, presets or patterns in the snapshot), the editor MUST say so
  before "Re-record all" is started, with the number of segments. [plan §18]

### F. Rules, checks and documents

- **FR-060.** `tools/lint-demo-no-ai.js` MUST cover the editor's package: its `package.json`, its lockfile, its scripts, its page files (`.html`, `.css` and any script
  extension the stack uses), and, if the stack brings native code, its sources and its dependency files. There is no exception for the editor. [roadmap :1952; S1]
  - **Denied** are the same modules, globals and packages as today; any remote address in a page file or in the content policy; and the network and update functions
    and packages of the chosen stack, listed in the plan with the page of their documentation. For Electron these are at least `net` and `autoUpdater` from `electron`; for Tauri the
    plugins for HTTP, websocket, upload, updater and localhost, in their npm and Rust packages, and the HTTP client packages of Rust. Today's rules find none of them: they know Node.js
    modules and bare global names (`tools/lint-demo-no-ai.js:68-69`).
  - **Not read** are the editor's generated folders, named once in the tool (for example `editor/dist` and `editor/src-tauri/target`), by any rule. Without this the check would read
    bundled framework code after a build: today only `node_modules` and five folders at the top of the application are skipped (:81), and the `mcp-server` rule reads every
    file of every kind (:486). Every other file of the editor is read.
  - The self-test has a planted hit for each new file kind and each denied stack function, one inside a generated folder that is not reported, and one beside it that is.
- **FR-061.** `tools/lint-demo-plugin-names.js` MUST read the editor's sources, without its generated folders (FR-060). [FR-005]
- **FR-062.** The editor's code MUST pass the strict TypeScript settings and the `strictTypeChecked` rules of the application without warnings, and have
  exact version pins. Native code, if any, builds without warnings. The test of the settings schema is part of `test:contracts`, of the contract step of
  `demo-ci.yml` and of the commit gate's list (`tools/hooks/guard-ci-gates.js:126-132`); all three are lists of folders, so a new folder has to be added to each.
  [cross-cutting "Zero warnings"; P4 FR-002; DS12]
- **FR-063.** `demo-ci.yml`, job `orchestrator-windows`, MUST install the editor's packages and run its type check, lint and tests, and build it as far as the stack allows
  without a display. The cases of the quiet group (see "Success Criteria") run in a step of their own. [cross-cutting "CI evidence"]
- **FR-064.** `GUIDE.md` MUST get a section "The graphical editor": how to prepare and start it, which part of the window belongs to which of the ten steps,
  how to stop a run, what happens when the window is closed, and where the settings file is. The command descriptions stay. The guide still names no
  plugin. [P16 FR-009]
- **FR-065.** No plugin source, no host source and no demo-file, manifest or report schema MUST change in this phase. `FORMAT.md` stays as it is. The
  application's own runtime dependencies stay as they are. [cross-cutting]
- **FR-066.** The first task of the plan MUST record, before anything is built: which of Phases 18, 19, 20, 22, 23, 25 and 26 are in the tree and what their
  compliance reports say; the commands, command options, demo-file members and action types that they added or changed; and for each new command and option
  its place in the editor or the reason why it has none (FR-012). The plan and the build find code by name, not by line. [DS11]

## Success Criteria

"Gate" means: vitest cases in the editor's package or in `tests/unit/`, run by the build agent and by `demo-ci.yml` job `orchestrator-windows`. No
gate test opens a window on the desktop, loads a plugin or starts FFmpeg. "Editor operations" are the messages the page sends (FR-003), sent to the real
receiving code.

**What is real in which test** (DS13):

| Where | Receiving code | Command process | Host, recorder, FFmpeg |
|---|---|---|---|
| SC-001, SC-003 to SC-005, SC-009 | real | none: the chain helper's runner is given in its place and works inside the test | the chain helper's fakes |
| SC-010, SC-011, the wait in SC-013 | real | a real child process with the test entry | fakes on a real clock. In SC-010 each is a real child process of its own that stands for the tool, so "no process is left" can fail |
| last case of SC-001 | real | a real child process with the **shipped** entry | not needed by these commands |

**Quiet group.** SC-007 and SC-010 judge elapsed time. They are in a vitest configuration of their own with one worker, run alone after all other cases, with
`[wallclock]` in their names and a test timeout of 120 s; the ordinary configuration does not collect them (it runs up to 10 workers with a limit of 30 s,
`vitest.config.ts:11-12`). CI judges the bar. The build stage also records the reading on the dev box, which must be at most 60 % of the bar.

### Gate

- **SC-001 (same project state).** On the chain helper, one project goes through all steps with commands and a second one with editor operations, with the
  same inputs. Bars: both end with the same twelve artifact kinds and keys, all `current`; the input records of every manifest entry are equal,
  except for run IDs, times and hashes of files that contain them; `demo.json`, both metadata files, the validation report, the voice files and the
  subtitles are byte-identical. Both projects have the same set of relative file paths after each run ID in a path is replaced by a placeholder, numbered in the order of
  the run IDs; this is done only below `execution/runs/`, where every run makes a folder with a new ID (`src/engine/jobs.ts:33-36`, `:290-300`). The `status` texts are equal
  except for the project path.
  **Crossover:** a project made with commands up to and including `run` is finished with editor operations, and one made with editor operations up to and including `run` is
  finished with commands; both meet the same bars. **Shipped entry:** `init`, `status` and `validate` run in a real child process with the shipped entry; output and exit code equal those of
  `runCli` with the same arguments. [FR-010, FR-011, FR-014]
- **SC-002 (every step is there).** A test reads the command names and options from `src/cli/usage.ts` and compares them with the editor's table: 0
  missing, 0 extra, and `presentation` the only one without a place. A planted new option makes it fail. For each other row one test operates the
  control in the page and finds the expected arguments: 11 command names today, 10 with a place. [FR-010, FR-012]
- **SC-003 (invalid or unsaved file).** Two cases on the finished project of SC-001. [FR-028, FR-029]
  - **Invalid:** an unknown parameter ID is entered in a form. Bars: saving succeeds and `demo.json` holds the edit; the editor shows the finding `unknown_parameter`;
    run, resume, trial, preview and export are locked with a reason; when the operations are sent anyway, past the page, the commands refuse with a non-zero exit code; 0 host,
    recorder and FFmpeg starts; every file under `execution/`, `media/`, `voice/` and `render/` is unchanged.
  - **Unsaved:** one valid edit is made and not saved. Bars: the eight actions of FR-029 (b), `narration-script`, `import-voice` and "Re-import voice" included, are locked with a reason; sent past the
    page, the receiving code refuses each of them with 0 commands started; after saving, and after the `validate` that follows, all eight are available.
- **SC-004 (one segment).** On a project with at least three segments, three cases: an action of one segment changes and "Re-record" runs; the narration text
  of one entry changes and "Re-import voice" runs; "Re-record" runs for a voice that needs a longer recording. After each, the SHA-256 of
  **every** file of the other segments (FR-055, voice files by narration ID) and their manifest entries are the same as before: 0 differences. In the second case there are 0 host starts. After
  "Re-assemble" everything is `current` and the other segments' files are still the same. [FR-052, FR-054, FR-055]
- **SC-005 (only what is stale).** A table with one row per state of FR-052 (each replay artifact and the voice in each of the states stale, missing,
  modified and not recorded, plus `needs_rerecording`, unusable voice, a removed segment, a changed segment ID and "all current") gives exactly the offered actions. For the
  removed segment "Re-assemble" is not offered and "Remove old recordings" is; for the changed ID "Re-record" of the new ID is offered and "Remove old recordings" is not. Before "Remove old recordings" starts its `run`, the
  editor has shown that the first segment is recorded again, and 0 command processes have started when the sentence appears.
  - **Out of date because of it:** on a finished project with three segments one segment is re-recorded. That segment and no other shows that the video is out of date
    because of it. The same after one voice is imported again. After `export` no segment shows it. After a change of the render settings only, no segment shows it and the project does.
  - **Way out:** a segment is removed from a finished project in the outline form (FR-034), and the file is valid. With editor operations only, the project gets to a current final video.
  - **All:** "Re-record all" with two of three segments out of date starts one `run` with exactly these two IDs. When the snapshot has a new plugin build, the message of FR-056 is
    shown before a `run` is started, and its number equals the number of segments.
  - A file changed from outside shows its new state after a command, after a save and when the window gets the focus. [FR-050 to FR-053, FR-056]
- **SC-006 (report).** The set is the demo files below `tests/fixtures/demo-files/`: every `accept.json`, `reject.json` and `flagged.json` in `rules/`, the three `demo.json`,
  `cap/over-200.json` and the two in `example/` that are demo files (`show-filter-cutoff.json`, `spanning-actions.json`): 122 files today. For each, the copied report equals the
  text that `validate` prints for the same bytes. The test project gets the snapshot, plugin build and run configuration that the fixture is judged with; for a rule
  fixture these are the ones of `contextFor` (`tests/helpers/demo-files.ts:180`). Some contexts fit into no project: `validate` never has plugin facts
  (`src/validator/gate.ts:84`), so `plugin_has_no_audio_output` and `plugin_has_no_event_input` belong to these. The test names every such rule in a list, and for them compares the copied
  text with `renderReportText` under the fixture's context; a rule on this list without need fails the test.
  Validating while editing writes no file in the project. A result that arrives after a newer edit is not shown. Every finding of these files
  leads to its member, or to the nearest existing one when the member is missing. [FR-021, FR-025 to FR-027]
- **SC-007 (speed of validation).** What is timed: from the moment the receiving code gets the edit message until it hands the finished report to the page, with the real
  validator and with any waiting time the editor adds itself. The file is the accepted one of `specs/krate-demo/trials/2026-12-25-profundum-phase16-1/` with that trial's
  snapshot. The bar is 1000 ms (a proposal) for each of 20 edits; the reading on the dev box must be at most 600 ms. Validation alone needs 6 ms today (DS6). Drawing in the
  real window is not measured. Quiet group. [FR-025]
- **SC-008 (nothing is lost).** For every valid fixture, and for one with members the editor does not know, each form edit changes exactly one place: the parsed
  file differs from the original in that member only, the order of all members is the same, and every character of the text outside that member (and
  the separators of an added or removed one) is unchanged; the fixtures include one written compactly and one with unusual spacing and number spelling.
  Removing and moving a segment are the exception (SC-025). An opened and closed file keeps its bytes. All action types
  of the schema have a form; a type planted in the schema gets one without a code change. A text that is no JSON can be typed, saved and
  repaired. Undo of 50 mixed edits gives the first text. [FR-022 to FR-024, FR-031]
- **SC-009 (change from outside).** Four cases: `demo.json` replaced or deleted, with and without unsaved changes. The editor reads the new file, or asks; in no case is
  the outside version overwritten without the answer. When the change comes during a `run`, reading and asking happen after its end. And "Open a demo file": the copy has the chosen
  file's bytes, the chosen file is untouched, an existing `demo.json` is replaced only after "yes", and nothing in the editor makes a demo file in a project without one.
  After each of these three (the file opened; the outside version read; the outside version chosen in the question) and without another operation, the recorded validation report names the SHA-256 of
  `demo.json`, and with a valid file `import-voice` is not refused. A project whose `demo.json` was changed while the editor was closed gets there with "Validate".
  [FR-020, FR-028, FR-030]
- **SC-010 (pausing, stopping, closing).** With the real command process, the test entry and fake tools as child processes. Quiet group. [FR-042 to FR-044]
  - **Pause:** pause and then continue during a `run`. Its `run-events.jsonl` has one `paused` and one `continued` event, the exit code is 0, and the project has the same
    artifact kinds and keys as after a run without a pause, all `current`.
  - **Stop:** during `run`, `preview` and `export` it gives exit 5, no lock, no work folder and an unchanged final video; the fake host got its "all notes off" and has ended.
  - **Early stop:** sent directly after the start, before the command has registered a handler, for each of the three commands: exit 5, no video is written, no lock and no process is left.
  - **Closing during a `run`:** the page asks; "no" leaves the run untouched, and it ends with exit 0; "yes" ends as after a stop, and then the editor closes. **Closing during `import-voice`:** after
    "yes" the editor closes only when the command has ended by itself, and the voice is recorded.
  - **Killed editor:** after the editor's process was killed during a `run`, everything under "Stop" holds within 30 s (a proposal). The test waits for the events (process gone, lock gone) and
    reports the time. The fakes answer at once, so the engine's own limits (15 s for the recorder, `src/capture/configuration.ts:36`; 30 s for a slow host call,
    `src/host/client.ts:47`) are not part of this time.
  - **Killed command:** after the command's process was killed, the next command recovers the lock and succeeds, with the editor still open.
- **SC-011 (one at a time).** While a command runs, a second one (of any kind: there is one command in total) and a save are refused by the receiving code, not only by the page. With a lock of another live
  process the six commands that respect the lock (`metadata`, `validate`, `run`, `import-voice`, `preview`, `export`) end with exit 6 and the message is shown. With such a lock, and with one that
  cannot be read, a save, "Open a demo file" and writing each configuration file are refused by the receiving code: the three files keep their bytes, the working text stays, and
  the lock's path, run and process ID are shown as far as they can be read. When the lock is gone, the same save succeeds. For one success and one failure the shown output equals the command's, line by line,
  and the exit code has its meaning beside it. [FR-013, FR-040, FR-041]
- **SC-012 (page and window safety).** [FR-002 to FR-004, FR-007, FR-017, FR-045]
  - **Text stays text:** for each place that shows text of a demo file, a report or a command, a text with HTML and script tags is shown. The place's text content equals the
    input exactly, and the page has the same number of elements as with a harmless text. (That no script runs would prove nothing in the simulated page, see the jsdom row above.)
  - **Messages:** unknown messages, messages with a wrong shape, and paths outside the open project where FR-017 forbids them are refused: one case each. No message has a
    member for a screen position or for the entry file of the command process (DS13), and the sources use no function that sends input or captures the screen.
  - **Settings of the window:** the content policy, the window settings and the launch options equal the pinned ones. They have no "always on top", no page access to files or processes, and
    every option that switches off a request of the stack itself, each listed in the plan with its documentation.
  - **Quiet during a run:** the window interface is replaced by a recording fake. Between the start of a `run` and the end of its process there are 0 calls to focus, show, raise,
    always-on-top, system dialog and notification functions, in four cases: a complete run, a failed run, a change of `demo.json` from outside during the run, and closing with "no".
  - **Before the run:** the text of "Prepare the desktop" and the sentence about the plugin window are shown before the command is started.
- **SC-013 (settings).** The settings file is written only to the redirected folder of the test. A file with another version, or one that cannot be read, is reported and
  set aside, and the editor starts without remembered paths. A remembered host program, sidecar or project that no longer exists is shown as missing, and 0 command
  processes are started with it: one case each. After a complete SC-001 run no path of the host program, the sidecar or the voice folder is in any file that
  the CLI's project does not have it in. [FR-016]
- **SC-014 (configuration files).** For each of the two files: not JSON, wrong version, one wrong member, and valid. The shown message is that of the
  application's reader. Missing `run-configuration.json`: the reader's message is shown before the Run step. Missing `render-configuration.json`: no error, and the text that the
  defaults apply. [FR-015]
- **SC-015 (no AI, no plugin names).** `node tools/lint-demo-no-ai.js --self-test`, `node tools/lint-demo-no-ai.js`, `node tools/lint-demo-plugin-names.js --self-test` and `node
  tools/lint-demo-plugin-names.js` exit 0. The count of files read rises by the editor's files. One planted hit per file kind of FR-060 is found: a model package in
  the editor's lockfile, a `fetch` in a page script, a remote address in the page file and one in the content policy; and one per denied function or package of the chosen stack (for
  Electron at least `net` and `autoUpdater`). A hit planted in a generated folder is not reported, the same one beside it is. The result of the check is the same before and after
  the editor was built. [FR-005, FR-060, FR-061]
- **SC-016 (keyboard and labels).** In the page test, for **every** control of every view, the edit forms, undo and redo, the repeat actions, pause, continue and stop
  included: it is an element that takes the focus by itself or has `tabindex="0"`; it is not taken out of the Tab order; it has an accessible name that is not empty; its keyboard event
  does what a click does. Every state has a word. The test finds the controls in the page, so a new one is checked without a change. That the real Tab key moves
  through the window is a question of lane E24, because the simulated page cannot show it. [FR-006]
- **SC-017 (guide and launcher).** `guide-doc.test.ts` finds the new section with its five subjects, and every command in it parses. A test starts the launcher by path from a
  folder with a space in its name, in a mode that prints the version and opens no window. [FR-001, FR-064]
- **SC-018 (nothing else changed).** `git diff --name-only <phase base>` has no path under `plugins/`, `dsp/`, `host/`, `fixture-plugin/`, `contracts/demo-file/`,
  `contracts/project/`, `contracts/validation-report/` or `specs/krate-demo/contracts/`, and not `authoring/FORMAT.md`. All existing vitest cases of the
  application pass unchanged, except for the guide's. [FR-065]
- **SC-021 (quality of the editor's package).** Run locally by the build agent. In `editor/` the type check and the lint with `--max-warnings 0` exit 0; every version in its
  `package.json` is an exact pin; native code, if any, builds with 0 warnings. The application's own `typecheck` and `lint` still exit 0. `contracts/editor/*.test.mjs` is in
  `test:contracts`, in the contract step of `demo-ci.yml` and in the commit gate, has at least one test, and is green; `node tools/lint-gate-mirrors-ci.js` exits 0. [FR-062, FR-063]

- **SC-022 (one editor).** With the window interface faked and the settings folder redirected: a second start while an editor runs reports that it is already
  open, with 0 further editor windows, the settings file's bytes unchanged and no port opened. After the first editor has ended, a start succeeds. Opening a
  second project leaves one open project. A second start during a `run` makes 0 of the calls that SC-012 "Quiet during a run" counts. [FR-008]
- **SC-023 (leaving with unsaved changes).** For each of closing the window, switching the project and "Open a demo file", with unsaved changes: the question
  appears with its three answers and nothing is written before an answer; "save" writes the working text and goes on; "discard" goes on without writing it;
  "cancel" changes nothing. Without unsaved changes the question does not appear. A save that is refused by a held lock leaves the editor open with the
  working text. Closing during a command with unsaved changes asks both questions; with "save" and "yes", 0 writes to `demo.json` happen before the command
  process has ended, one happens after it, and then the editor closes; with "cancel" or "no" the command goes on and nothing is written. [FR-032, FR-043]
- **SC-024 (ID suggestions).** A test reads the demo-file schema and finds every member of an action that holds a catalog ID: each is in the map of
  FR-033, the map has no other member, and a planted new ID member makes the test fail. In the page, for each member of the map, typing part of a name of
  the project's snapshot offers the matching names of the right list and no name of another list; a name that is in no list can be entered and is kept as
  typed. Without a current snapshot the field accepts text and offers nothing. [FR-033]
- **SC-025 (moving and removing a segment).** On a file with at least three segments, narration entries, shots and unusual spacing: removing one segment
  removes it, its narration entry and its shots, and nothing else; moving one (first to last, last to first, one place) gives the new order with 0 findings
  `segments_out_of_order` or `segments_overlap`, and only the order and `startTimeMs` values differ. The text of every member that was neither removed,
  moved nor given a new start time is unchanged. One undo gives the bytes from before the edit, and one redo those after it. [FR-024, FR-031, FR-034]
- **SC-026 (later phases).** The record of FR-066 exists in the phase's evidence before the first code task. It names each of the seven phases with its state
  and each command and option they added, with its place in the editor or the reason for none. SC-002 is green against the usage table of that tree.
  [FR-012, FR-066]

### Lanes and CI

- **SC-019 (the real thing, lane E24).** The user takes Profundum from an empty folder to the final video in the editor only. The checking script then finds:
  - all artifacts `current` by `krate-demo status`, and the validation report belongs to `demo.json`;
  - compared with the mark (see the lane), exactly one segment has other replay artifacts, and all other segments have 0 changed files and 0 changed manifest entries;
  - no host or FFmpeg process left;
  - **network,** from the start of the editor's process, which is a first start with an empty settings folder, to its end: 0 listening TCP ports in the editor's whole process tree,
    and 0 TCP connections and 0 UDP endpoints that are not loopback in the judged programs. The method is the one of Phase 5's sampler, which reads the system's tables by process ID
    (`specs/krate-demo-phase5/evidence/lane-common.mjs:112-129`), every 100 ms; a gap of more than 500 ms between two samples fails the check. **Judged** are the editor's own programs and its command
    processes; the plan names them. **Listed but not judged** are `krate_demo_host.exe` and FFmpeg, which belong to the commands and not to the editor, and, with Tauri, `msedgewebview2.exe`: it is a part of
    Windows that makes requests of its own in the same processes that show the page. For the page itself the content policy (SC-012) and the source check (SC-015) are the evidence;
  - **registry:** no new key against the list that `start` recorded: the uninstall and start-up keys of the user and of the computer, and the keys with the editor's name or identifier
    under `HKCU\Software` and `HKCU\Software\Classes`.

  The user answers yes to the questions of lane E24. [FR-001, FR-002, FR-006, FR-010, FR-045, FR-055]
- **SC-020 (CI).** On the roadmap's pull request, `demo-ci.yml` job `orchestrator-windows` is green, with the editor's steps, the quiet group, "contract tests", "no-ai self-test",
  "no-ai check" and "plugin-names check". It confirms in CI what SC-015 and SC-021 show locally. Until then it is PENDING-CI. [FR-062, FR-063]

## Lanes that need the user

No build-stage agent runs a lane, and none is in a gate. The scripts lie in `specs/krate-demo-phase24/evidence/`, with one entry each in `lanes.md` there. One
lane at a time, with nothing else running.

| Lane | SC | What the user does first | What is run | Record |
|---|---|---|---|---|
| **B24** build | input of E24 | nothing; both install switches of the tree are OFF, so nothing is installed | the build of `Profundum` and `krate_demo_host` in `build/krate-demo-probes`, with the rules of Phase 16's `lane-b16-build.mjs`. Not needed when that lane's record still fits the sources | `evidence/records/lane-b24/result.json` |
| **E24** the editor on the desktop | SC-019 | unlocks the desktop, turns notifications off, has the voice files of Phase 16 at hand | Three calls. `lane-e24.mjs start` makes an empty working folder, redirects the editor's settings and browser data there, records the registry list, starts the editor and samples its network connections until it ends. `lane-e24.mjs mark`, in a second terminal, at the step named below: it stores the manifest entries and the SHA-256 of every file under `execution/segments/`, `media/segments/` and `voice/`, and refuses when an artifact is not `current`. `lane-e24.mjs check`, after the editor was closed, examines the project against the mark, refuses without one, and asks for the answers | `evidence/records/lane-e24/result.json` with versions, checks, exit codes and answers |
| **CI24** | SC-020 | opens the roadmap's pull request | `demo-ci.yml` | the run's link in the compliance table |

**Steps of E24:** create a project; read the metadata; export a pack; open the accepted demo file of Phase 16's trial; choose the run configuration; plant an error, save it, copy
the report and undo; start a run, pause it and continue; stop it in the middle and start again, to the end; import the voice; make and watch the preview; export; **call
`lane-e24.mjs mark`**; change one action of one segment, with the keyboard only; re-record it; re-assemble; close the editor.

**Questions of E24** (yes or no): Was every step possible without a command line (the lane's own calls aside)? Could every view be reached and used with Tab, Enter, Space and the
arrow keys alone? Did the run go on after the pause? Did the stopped run end the sound and close the plugin window? Is the plugin window
free of other windows in the whole video? Is it always clear which segments are out of date, and what to do? Does the re-recorded segment show the change?

**Not needed:** pluginval, `tools/gen-screenshots.js`, the CPU lane, an authoring trial and new voice files. No plugin changes, and the demo file and the voice files of Phase
16 are used again.

## Contracts

| Contract | Version | Change | Writer | Reader and version check |
|---|---|---|---|---|
| `contracts/editor/editor-settings.schema.json` | 1, **new** (`urn:krate-demo:editor-settings:v1`) | host program; known projects, each with its sidecar | the editor | the editor at its start: the version first, then the schema |
| demo file, manifest, run configuration, render configuration, validation report, execution log, narration, assembly, host protocol, Presentation API | as they are | none | as today | as today. The editor adds no reader of its own |

The messages between the page and its process are no stored contract: both sides are built from one package and start together. They are defined once in code and checked
at run time (FR-003). If the plan's stack puts two languages on the two sides, their one definition is a schema, `contracts/editor/editor-messages.schema.json`, version 1,
and the first message carries the version.

`FORMAT.md` does not change, because the demo-file schema does not.

## Safety

- **Plugins.** A plugin is loaded only by the commands, from the path the project has. `init` refuses a system VST3 folder, as today. Gate tests load none. E24 loads Profundum from
  `build/krate-demo-probes/VST3/Release/`.
- **Settings.** The host redirects the plugin's settings for every session, as today, so the user's editor zoom, presets and update state are neither read nor written. The
  editor's own settings and the browser component's data go below one folder of the user's profile. One environment variable moves both; every test and lane E24 set it. It
moves folders only and selects no fake (DS13).
- **Files written.** The project folder (by commands, plus the three files of DS2), the folders the user chose for the pack and the script, the settings folder, and one temporary
  folder per voice import, which is deleted by its full name. Nothing is written next to a chosen file.
- **Processes and notes.** The editor stops a run only through the engine's own stop: notes off, recorder stopped, host ended. It ends no process by name and no process it did not
  start.
- **What a test must never touch:** a system plug-in folder, `C:/ProgramData/Krate Audio`, the user's settings, the user's voice folder, a kept project, an earlier record, the
  network, the desktop.
- **Privacy.** No record names the user's folders; the scripts replace them, as Phase 16's do.

## Edge cases

| Case | What happens |
|---|---|
| The demo file is invalid | It is shown, edited, saved. Run, preview and export are locked and refuse (FR-029) |
| It is no JSON, or larger than 1 MiB | The report has the validator's one finding. The forms are locked, the text view is open (FR-023) |
| It has a version this build does not know | As the validator says. The editor changes no version (FR-024) |
| It was judged with an older snapshot or plugin build | The states show it; the editor names `metadata` or `validate` as the next step |
| Unknown parameter, preset, pattern or element; ramp on a parameter that cannot be automated | The validator's finding, at the member (FR-026) |
| Two segments with one ID while editing | The finding of the validator. Until it is repaired, no repeat action is offered for this ID |
| A segment ID is changed or a segment removed | Its old recordings stay in the manifest and are listed as recordings of a removed segment. While they are there, `export` refuses, so "Re-assemble" is not offered; "Remove old recordings", or "Re-record" of any segment, repairs it (FR-050, FR-052). The new ID is not recorded. The editor deletes no file. With a changed ID, a narration entry that still names the old ID gives a finding, which is repaired in the text view; a segment removed in the outline form takes its narration entry and shots with it (FR-034) |
| The plugin crashes or hangs during a run | The engine handles it; the editor shows the report. The other segments stay as they were |
| Stop, or closing the window, with a note sounding | FR-042, FR-043: notes off, no process left |
| Stop directly after the start | It is remembered and delivered (DS4) |
| The editor crashes during a run | The command stops by itself (FR-044). Saved text is safe; unsaved changes are lost |
| The recorder is missing or cannot start | The command's message, which says how to install FFmpeg |
| The plugin window has another size than the run configuration says | `size_mismatch` from the engine; the editor leads to `run-configuration.json` |
| A voice file is missing, unreadable, too long or for an earlier text | The refusal or the skip of `import-voice` (FR-054) |
| A voice needs more time than the recording has | `needs_rerecording`: "Re-record" is offered. `does_not_fit`: the editor shows the command's advice and offers no recording |
| The catalog or a contract has another version | The reader's refusal, shown as it is |
| Two editors, or the editor and the CLI, on one project | Commands: the project's lock (exit 6). The editor's own writes: refused while the lock is held (FR-040). A run that starts between this look at the lock and the write ends with `demo_file_changed`, as today. Changes by the other one: FR-030 |
| `demo.json` is write-protected or the disk is full | The save fails with the system's message; the working text stays |
| The project folder disappears | An error that names it. The project stays in the list as missing |
| The remembered host program is older than the application | The commands' own version check refuses it |

## Existing repo pieces

| File | Use |
|---|---|
| `src/cli/run.ts:21`, `:60` | `CliIo` and `runCli`: reused as they are; the editor's command process supplies input, output and signals. They have no seam for fakes, hence DS13 |
| `src/cli/usage.ts:45`, `:95` | the command names and their options: read by FR-012's test |
| `src/cli/run-command.ts:26-42`, `:91`, `:322` | the seams for lines and signals, `pause` / `continue` / `abort`, the progress lines: reused |
| `src/cli/assembly-inputs.ts:200-212` | the stop of `preview` and `export`: reused through `CliIo.signals` |
| `src/cli/status.ts:62-101`, `src/cli/format-status.ts` | the comparison with the render settings and the narration's judgement: reused. They are private to the command today, so the plan exports them or moves them unchanged; the printed text stays |
| `src/cli/validation-inputs.ts` (`loadValidationInputs`, `recordValidation`) | the inputs of FR-025. `readInputs` (:112) is private and also reads `demo.json`, and fails without it; `runConfigurationOf` (`src/cli/validate.ts:26`) is private too. The plan splits the part that builds the context out of `readInputs` and exports both, without a change of behaviour. `requireCurrentInputs` (:48) hashes every file of the project, so it runs with FR-051 and not per edit. `recordValidation` is used only by the commands |
| `src/validator/gate.ts:177`, `src/validator/render-text.ts:47` | `validateDemo`, `renderReportText`: reused |
| `contracts/demo-file/demo-file.schema.json` | the source of the action forms (FR-022): read, not changed |
| `src/project/index.ts:65-75`, `src/project/kinds.ts:49` | `openProject`, `status`, the artifact rules: reused |
| `src/narration/index.ts:61`, `:143` | `Readiness`: reused |
| `src/engine/jobs.ts:161`, `:249` | the lock: `readLockState` and `lockHeldLine` are used by the editor before each write of its own (FR-040); taking and recovering it is left to the commands |
| `host/src/editor_window.cpp:205-208` | the plugin window is topmost: relied on, not changed |
| `krate-demo.cmd` | the model for the editor's launcher |
| `tests/helpers/workflow-chain.ts` | extended, so that its commands can be given to the receiving code as the runner (DS13). Its `run` needs vitest's fake clock (:177), so it cannot work in a child process |
| `tests/helpers/fake-host.ts`, `tests/unit/host-fake-spawn.test.ts` | a fake host as a real child process: the model for the fakes of SC-010 |
| `vitest.config.ts:11-12`, `vitest.host.config.ts` | the ordinary group stays as it is; the second file is the model of a group with a configuration of its own |
| `tests/unit/package.test.ts:52`, `:252` | stay as they are; the reason for DS12 |
| `eslint.config.mjs:8` | the editor's folder is left to the editor's own settings |
| `tools/lint-demo-no-ai.js:76-82`, `:465` | extended. Today it reads one `package.json`, two lockfiles and five script extensions; it finds no `.html` and no third lockfile, no network function of Electron or Tauri, and skips no generated folder of the editor |
| `tools/lint-demo-plugin-names.js:17` | extended by the editor's sources |
| `.github/workflows/demo-ci.yml:49-210` | steps added to `orchestrator-windows`. The path filter covers `apps/krate-demo/**` already (:13) |
| `GUIDE.md`, `tests/unit/guide-doc.test.ts` | one section and its cases |
| `apps/krate-manager/` | a model if the plan chooses Tauri: content policy (`src-tauri/tauri.conf.json:16`), page tests with jsdom. No code is shared |
| `specs/krate-demo-phase16/evidence/lane-b16-build.mjs`, `lane-common.mjs` | the model for B24 and E24 |
| `specs/krate-demo-phase5/evidence/lane-common.mjs:97-129` | the network sampler: reused in E24, extended from one process to the process tree |
| `package.json` (`test:contracts`), `tools/hooks/guard-ci-gates.js:126-132`, `tools/lint-gate-mirrors-ci.js` | the lists of contract folders: `contracts/editor/` is added; the last tool checks that the gate and CI agree |

## New components

| Component | Purpose |
|---|---|
| `editor/` (package, page, its own process) | the editor (parts A to E) |
| the command process, in `editor/` | a module that runs one command with the function it is given, passes output on, turns messages into pause, continue and stop, remembers an early stop, and stops when the editor is gone (DS3, DS4, DS13); and the shipped entry file, which gives it `runCli` |
| the working text, in `editor/` | both views, edits of one member, undo, saving, change from outside (part C) |
| the test entry file, below the tests | gives the command process fakes on a real clock (DS13); never started by shipped code |
| the quiet group's vitest configuration | SC-007 and SC-010 |
| the segment table, in `editor/` | states and offered actions from `StatusReport` and `Readiness` (part E) |
| `contracts/editor/` | the settings schema and its test |
| `krate-demo-editor.cmd` | the launcher |
| `specs/krate-demo-phase24/evidence/` | `lanes.md`, `lane-b24.mjs`, `lane-e24.mjs`, their tests, the records |

## Open questions

None. The one decision the roadmap leaves open, the stack, belongs to the plan stage (DS1).

## Review notes

- **For the plan, stack:** compare the two candidates on five points: who starts the Node.js process that runs the commands; what "Build once" needs (Rust and a compiler run, or a download
  of the browser binary); whether the first start is free of network requests; how much the "no AI inside" check must learn; whether the window can be tested without appearing on
  the desktop.
- **Beyond the roadmap; confirmed by the user on 2026-12-27 (Clarification Q6):** neither the roadmap (:1931-1954) nor plan §15 asks for these three. FR-006 (every function by keyboard, labels; SC-016),
  FR-031 (undo and redo; the undo bar of SC-008) and FR-053 ("Re-record all"; its bars in SC-005, and FR-056's message with it, which would then stand at "Re-record"). Each can be struck without a change
  to the others.
- **A cost that comes with "no command changes", accepted (Clarification Q4):** "Remove old recordings" (FR-052) records the first segment again although it may be current, because only a `run` forgets the recordings of removed
  segments. The commands give the same advice today.
- **Not measured:** the way from the key press to the edit message, and drawing the report (SC-007 names what is timed). The 30 s of SC-010 are a proposal of this spec, as is the 1000 ms of SC-007; the time is that of the
  editor's and the engine's own work, because the fakes answer at once.
- **WebView2** updates itself through Windows. That is the system's traffic, not the editor's. SC-019 therefore lists its connections and does not judge them; a listening port is
  judged in every process of the tree.
- **Issues resolved in another way than suggested:** (1) which segment made the video out of date is found by the time of recording, not by the recorded inputs, which have one
  fingerprint for all voice files (FR-050). (2) After a pause and a continue SC-010 compares kinds, keys and states, not bytes: two runs on a real clock never write the
  same bytes.
