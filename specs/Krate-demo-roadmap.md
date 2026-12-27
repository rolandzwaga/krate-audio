# Krate Demo — Plugin Demonstration Replay and Production System Roadmap

*(Status: **DECISIONS ENCODED 2026-12-13**. Sources: `specs/ai_vst_demo_production_system_plan.md` (the "plan"; its
main part is cited as `plan §N`, its addendum "Plugin Presentation API and Demo Host Integration" as `add. §N`), a repo
survey of 2026-12-13 (the Reuse Inventory cites file and line), and the user's rulings of 2026-12-13 in the Decisions
log below. **The rulings override the plan where they differ.** The plan describes an application with an LLM planner
inside it; ruling S1 moves the LLM outside. Every plan item a ruling removes or moves is listed under "Removed or Moved
by Ruling" and in the Plan Coverage Matrix, so nothing is dropped silently. No probe has run yet. Every statement about
a tool or library outside this repo is a candidate until Phase 1, Phase 3 or the owning phase's plan stage measures it;
the measured answers go to `specs/krate-demo/probes/results.md` (the "probes") and override anything here that they
contradict. A `Q`- or `S`-id in the body points at its line in the Decisions log.)*

A phased plan for an application that **replays a demonstration file**. The file says in semantic terms what to do
with a plugin and when: set these parameters, play these notes, select this tab, highlight this control, say this
sentence. An LLM writes the file outside the application, from the plugin's manual and an authoring pack the
application exports. The application validates the file, replays it on the **real** plugin through host automation and
MIDI, records the actual plugin UI and audio, adds supplied voiceover, subtitles and titles, and exports a finished
demonstration video. **The application contains no AI**: no model call, no speech service, no MCP server (S1).

The initial target is Profundum; the system is to be reusable across the Krate Audio plugins. A plugin update must
make it possible to regenerate accurate demonstrations: the catalog is exported again, existing files are validated
again, and a file that still validates replays on the new build.

Platform: Windows only (user ruling 2026-12-15).

Presentation builds (user ruling 2026-12-15, R-OPT): the Presentation API is optional. A root CMake option
`KRATE_PRESENTATION_API` (default OFF, a configure error on any OS but Windows) compiles it in; with it OFF nothing
of it is compiled. A product plugin carries its presentation code only in controller and editor code inside
`#if KRATE_PRESENTATION_API` blocks; the processor, the DSP and anything `process()` reaches never sit inside one,
so a presentation build sounds exactly like the published plugin. Published plugins (every release, the main tree
`build/windows-x64-release`, every macOS and Linux build) are built with it OFF and carry no presentation code. A
presentation build lives in its own build tree, is loaded by the demo host by explicit path, is never installed and
keeps the plugin's real UID. Phase 3 adds the option and its two guards: a lint that keeps the macro out of
audio-path files, and a check that an OFF product bundle contains no presentation code.

The plan calls itself an initial architecture proposal, written to give a coding model enough context to develop a
detailed software roadmap, investigate implementation options and plan an initial prototype. This file is that
roadmap; the investigations are Phases 1 and 3 and the plan stage of every phase.

Six parts, 26 phases (numbered 1 to 27; number 21 is not used). Part A proves the risky assumptions (the plan's
Milestone 1 and the addendum's mandatory proof of concept). Parts B to D build the first prototype for one plugin,
with the input format first. Part E generalises to the other plugins. Part F is production quality. Each phase is sized to become one spec
(`specs/krate-demo-phase<N>/`) with its own tests and evaluation criteria, and each is buildable and testable on
Windows; CI evidence, which only the user can trigger, closes as PENDING-CI.

## Decisions

All rulings are the user's, 2026-12-13. Each line ends with the sections it changed. Phase 1 may still overturn Q1,
Q2, Q3, Q5, Q12 or Q15 with a measurement; its decision record says whether each held.

- 2026-12-13 **S1 (scope).** The application has no AI integration. It reads a configuration file that an LLM
  generated outside the application, and replays it in the host. What is needed is a good specification of the input
  format, so that an LLM can generate the file. [whole document: Positioning; Core Philosophy; Architecture Overview;
  Phases 4, 6, 7, 8, 10, 12, 14, 16, 18, 22, 24, 26; Removed or Moved by Ruling; Plan Coverage Matrix]
- 2026-12-13 **S2 (output).** The application produces a finished video. The narration text is part of the file; the
  voiceover is supplied as audio files; the application adds subtitles and titles and exports an MP4. No
  text-to-speech service. [Phases 7, 14, 15, 16]
- 2026-12-13 **S3 (manual).** The application does not read the plugin manual. The user gives the manual to the LLM,
  together with the format specification and the plugin catalog. [Phase 8; the documentation ingester is removed]
- 2026-12-13 **S4 (gate).** Validation only. A file that passes validation can be replayed; the person reading the
  file before running it is the review; no approval records are kept. [Phases 7, 10, 16]
- 2026-12-13 **Q1.** *Is the first host dedicated, or an existing DAW / host?* (plan §23 item 1) A dedicated small
  host built on the VST3 SDK hosting classes already in the repo. [D1; Phases 1, 5]
- 2026-12-13 **Q2.** *Is the host process embedded in the main application, or does it run separately, and how do they
  talk?* (plan §23 item 2) A separate program; the application starts it and talks to it over stdin and stdout. [D2;
  Phases 1, 5]
- 2026-12-13 **Q3.** *Which platform is the first development target?* (plan §23 item 3) Windows; Windows only by the user's ruling of 2026-12-15. [Phases 1, 5, 9]
- 2026-12-13 **Q4.** *Is plugin metadata generated from the existing parameter declarations, or maintained
  separately?* (plan §23 item 4) Both, joined: facts read from the running plugin, plus a hand-written file per
  plugin. [D8; Phase 6]
- 2026-12-13 **Q5.** *Does the first version support only VST3?* (plan §23 item 5) Yes, VST3 only. [Positioning; Phase
  1]
- 2026-12-13 **Q6.** *Is the voiceover generated automatically or supplied manually during the prototype?* (plan §23
  item 6) Answered "import plus one text-to-speech provider", then superseded by S2: supplied, import only. [Phase 14]
- 2026-12-13 **Q7.** *Is the first output one fixed-format video?* (plan §23 item 7) Yes, one format: 1920 × 1080, 60
  fps, MP4 with H.264 video and AAC audio at 48 kHz. [Phases 9, 15]
- 2026-12-13 **Q8.** *Does the initial planner generate a complete video, or only one short feature demonstration?*
  (plan §23 item 8) Answered "one short walkthrough". Under S1 there is no planner in the application; the answer now
  sizes the first reference demonstration: one short feature walkthrough. [Phases 8, 16, 22]
- 2026-12-13 **Q9.** *How much human review is required before execution and before publication?* (plan §23 item 9)
  Answered "two approvals", then superseded by S4: validation only. The tool never publishes anything itself. [Phases
  7, 16]
- 2026-12-13 **Q10.** *What is the system called and where does it live?* (repo survey) "Krate Demo", at
  `apps/krate-demo/`, spec slug `krate-demo-phase<N>`. [Repository Layout; Workflow Hand-off]
- 2026-12-13 **Q11.** *Profundum has no expandable panel and no scroll container: which plugin closes that part of the
  contract, and which is the second plugin?* (repo survey) Seraphis, for both. [Phases 13, 18]
- 2026-12-13 **Q12.** *How is the plugin recorded, and what counts as "the real plugin window"?* (repo survey) The
  real on-screen editor window, recorded in real time; popups, tooltips and highlights drawn inside the plugin frame.
  **Ruling 2026-12-14 (Phase 1, Q12):** overturned from OBS toward FFmpeg ddagrab, which records the option menu and
  the tooltip that OBS window capture misses; OBS Studio is not used (`specs/krate-demo-phase1/spec.md` Q12, FR-083).
  [D6, D7; Phases 1, 9]
- 2026-12-13 **Q13.** *What does the MCP server expose?* (repo survey) Withdrawn by the user. Under S1 there is no MCP
  server. [Phase 12]
- 2026-12-13 **Q14.** *Are the two effect plugins part of the rollout, with an audio input source?* (repo survey) Yes:
  Iterum and Disrumpo, with a file-based audio input. [Phase 20]
- 2026-12-13 **Q15.** *What may a demo file do with a parameter that is writable but not flagged automatable
  (Profundum 1001)?* (repo survey) An instant set at an action boundary, if Phase 1 shows the plugin and its UI
  follow; ramps on such a parameter are refused. [Phases 1, 6, 7]
- 2026-12-26 **Q15, addition (Phase 25, FR-057).** Q15 covers parameter actions only: a controller may be ramped
  whatever its target's flags are. This is a reading of Q15, taken under the user's blanket approval of 2026-12-25 and
  not a specific ruling; the user can still overrule it. [Phase 25]
- 2026-12-13 **Q16.** *Which LLM provider is implemented first behind the planner adapter?* (repo survey) Does not
  apply under S1: the application calls no model. Which LLM writes the files is the user's choice, outside the
  application. [none]

## Positioning

| Is | Is not |
|---|---|
| A player: it replays a demonstration file on the **real plugin running**, with real parameter changes and real audio (plan §1) | A text-to-video system. No generative video model fabricates plugin footage (plan §3, §14) |
| Deterministic software with one specified, validated input format (S1) | An application with AI inside: no LLM planner, no model call, no speech service, no MCP server (S1) |
| The executing half of the plan's design, "LLM-planned, deterministically executed" (plan §24): the LLM plans outside, the application executes | An LLM that operates the GUI by clicking knobs, guessing screen coordinates or visual guesswork (plan §1, §3) |
| A dedicated, controlled host environment for repeatable demonstrations (Q1) | A general-purpose DAW (plan §3) |
| Musical material written into the file as declared MIDI events and named patterns, validated before replay, read by the person who runs it | Automatic invention of musical performances without constraints or review (plan §3) |
| Independent of the manual: the LLM reads it, the application does not (S3) | A replacement for the plugin manual (plan §3) |
| A tool whose output a person reviews; it exports a video file and never publishes | A promise of fully hands-off, publication-ready output on the first attempt (plan §3) |
| VST3 and one host in the first prototype; Windows only (Q3, Q5) | Support for every VST host or plugin format in the first prototype (plan §3) |
| A semantic input format: parameter IDs, element IDs, high-level actions | Anything that exposes VST parameter indices, GUI geometry, mouse coordinates or plugin internals to the file's author (plan §1) |

**First prototype (Phases 1 to 16):** one instrument plugin (Profundum), one short feature walkthrough (Q8), Windows
(Q3), VST3 (Q5), a command-line interface (plan §15). The plan's sentence that scopes it: "The first version should
prove the complete workflow with one instrument plugin and a short demonstration" (plan §3).

**The thirteen goals (plan §2), as the rulings leave them, and the phases that deliver them:**

| # | Goal | Under the rulings | Phases |
|---|---|---|---|
| 1 | Read an HTML manual (and potentially other documentation formats) | Outside the application: the LLM reads the manual (S3) | none |
| 2 | Extract plugin concepts, features, controls, parameter relationships, pages and terminology | Outside the application (S3). The catalog carries the plugin's own pages, features and relations | 6 |
| 3 | Combine documentation with authoritative machine-readable metadata supplied by the plugin | The application supplies the metadata in the authoring pack; the LLM combines it with the manual | 6, 8 |
| 4 | Generate a coherent demonstration outline and detailed execution plan | Outside the application (S1). The application specifies the format and validates the result | 7, 8 |
| 5 | Generate a separate narration script aligned to the demonstration timeline | Outside the application. The narration is a section of the file, linked to the segments (S2) | 7 |
| 6 | Load the real VST instrument in a controlled host environment | Unchanged | 1, 5 |
| 7 | Set plugin parameters through host automation / programmatic control | Unchanged | 1, 5 |
| 8 | Send MIDI notes, chords and sequences to demonstrate sound | Unchanged | 1, 5 |
| 9 | Record the real plugin UI and audio output | Unchanged | 1, 9, 10 |
| 10 | Generate or import narration audio from the narration script | Import only (S2) | 14 |
| 11 | Synchronise narration, screen recording, plugin audio, captions and transitions | Unchanged | 14, 15 |
| 12 | Export a finished video and retain intermediate assets and structured plans | Unchanged | 4, 15, 16 |
| 13 | Support repeatable production and regeneration for multiple plugins and plugin versions | Unchanged | 4, 10, 16, 18 to 20, 22, 26 |

**What stays exactly as it is:**
- Each plugin's manual. Profundum's is `plugins/profundum/MANUAL.md` (697 lines), from which `tools/gen-site.js`
  generates the `manual.html` the plan names (https://krateaudio.com/profundum/manual.html). The application neither
  reads nor writes it (S3).
- Every plugin's parameters, parameter IDs, state format, presets, processor and sound. The Presentation API adds no
  parameter and no state byte. The parameter display path needs no demo awareness: "The plugin UI should not need to
  know that a demo is being recorded" (plan §6.6).
- Every editor's default look. A highlight or a tooltip appears only while the host asks for it.

## Core Philosophy

- **The LLM plans outside; deterministic software executes** (plan §1, §24; S1). The application's whole interface
  to the LLM is one file format, semantic and stable. The application never calls a model, and no model is ever
  responsible for low-level GUI interaction.
- **The format is the front door** (S1). The file's author, human or LLM, needs three things: the format
  specification, the plugin's catalog and the manual. If a valid, useful file cannot be written from those three, the
  specification or the catalog is at fault, and that is what gets fixed.
- **Never screen coordinates** (plan §1, §6.6, §8; add. §16 principle 1). Not in metadata, the file, the host API or
  the Presentation API. Attempting GUI work through mouse coordinates, image recognition or simulated clicks would make
  the system fragile and dependent on the GUI implementation (add. §1).
- **Never replay an unvalidated file** (plan §11: "Never execute raw LLM output directly"; S4). The file is LLM
  output. Every replay starts with validation of the exact bytes it will run, and there is no way around the
  validator.
- **Sound goes through the host's parameter mechanism, never around it** (plan §1, §7.3). Changing an internal DSP
  variable directly is not equivalent to host automation. The plugin's UI reflects the change through its normal
  parameter-to-controller synchronisation, custom-drawn controls included.
- **Three control domains, kept apart** (add. §2): audio control through the VST interface, presentation control
  through the Plugin Presentation API, demonstration orchestration through the demo host API, which the demo file
  drives. (The addendum's MCP is removed by S1.)
- **Explaining a feature is not demonstrating it** (plan §9.3). A demonstration plays suitable material, establishes a
  baseline, changes the relevant parameters, lets the listener hear the difference and says what changed and why it
  matters. Under S1 this is guidance to the file's author, carried in the authoring guide; its checkable part is a
  validator warning.
- **Grounded or flagged** (plan §5.3). Every claim is a manual fact, a metadata fact, a demonstration suggestion or
  unsupported; the last kind is flagged for review, never silently accepted. Under S1 and S3 this is the author's
  duty: the format gives each narration segment a place for source references and a review flag, and the validation
  report lists every flag for the person who runs the file. The application cannot check a claim against a manual it
  does not read.
- **Prove the riskiest assumptions first** (plan §21, §23). The first engineering priority is a small host-control
  proof of concept with Profundum, and once that works reliably the rest of the system is built around it (plan §24);
  the Presentation API gets its own mandatory proof of concept before the contract is frozen (add. "Proof of Concept
  Requirement"). S1 adds a third assumption, tested in Phase 8 before the engine is built: an LLM given the
  specification, the catalog and the manual writes a valid, useful file.
- **Do not over-build** (plan §5.2, §23). Avoid over-modelling before a first prototype; avoid prematurely solving all
  future requirements.
- **Nothing Profundum-specific in the general pipeline** (plan §5.1: "Do not hard-code Profundum-specific
  assumptions into the general pipeline"). A second plugin is onboarded through metadata and configuration, not by
  rewriting the pipeline (plan §21 Milestone 6). A check from Phase 4 on holds it.
- **No AI inside** (S1). No model SDK among the dependencies, no network call to a model or a speech service, no MCP
  server. A check in CI holds it.

**The Presentation API's ten mandatory design principles (add. §16), binding on Phases 2, 3, 11, 12, 13, 17, 19, 20:**

1. **Semantic, not positional:** the host controls named UI elements, never screen coordinates.
2. **Plugin-owned presentation:** the plugin implements and renders its own presentation changes.
3. **Separate audio and presentation state:** VST parameters remain the source of truth for audio behaviour.
4. **Discoverable capabilities:** the host discovers what a plugin supports rather than assuming it.
5. **Versioned contract:** the interface is explicitly versioned and supports compatibility checks.
6. **Asynchronous execution:** UI operations execute on the UI thread and never block audio processing.
7. **Observable state:** the host can query and verify the actual presentation state.
8. **Framework independence:** the contract is independent of the plugin's GUI framework.
9. **MCP independence:** MCP is a host-facing integration, not part of the plugin interface. (Under S1 no MCP server
   is built at all; what binds is that the plugin contract carries no orchestration protocol of any kind.)
10. **Reusable beyond video:** the API also supports automated UI testing, documentation capture, plugin exploration
    and other future tooling.

The Plugin Presentation API is a first-class part of the demo host architecture, not an optional workaround for a few
awkward GUI controls (add. §16).

## Architecture Overview

```
 OUTSIDE THE APPLICATION (the user and an LLM of the user's choice; nothing here is built by this roadmap)

   plugin manual ───────┐
   authoring pack ──────┼──► the LLM writes ──► demo.json ◄── validation report pasted back until the file is valid
   the user's request ──┘                           │
 ═══════════════════════════════════════════════════╪══════════════════════════════════════════════════════════════
 THE APPLICATION (no AI inside)                     ▼
   plugin metadata ─────────────► Validator: schema, IDs, ranges, capabilities, timing, safety
   (host dump + sidecar,                 │   validation report, worded so an LLM can act on it
    presentation elements)               ▼   only a valid file goes further
 ┌───────────────────────────── orchestrator (TypeScript on Node) ─────────────────────────────┐
 │  Demo execution engine: schedule compiler, modes, logs, cleanup    Authoring pack exporter   │
 │      │ HostAdapter              │ PresentationAdapter         │ CaptureController            │
 └──────┼──────────────────────────┼─────────────────────────────┼──────────────────────────────┘
        │ versioned JSON-RPC over stdio (Q2)                      │ recorder control (Q12)
        ▼                                                         ▼
 ┌────────────── demo host process (C++20, vendored VST3 SDK hosting classes) ─────┐   recorder ──► screen recording
 │ VST host implementation: module load, device-free real-time process loop,       │
 │   sample-clock schedule (parameter points, MIDI events), presets, state         │──► plugin-audio.wav
 │ window: real editor window, focus, size / scale, sync slate                     │
 │ Presentation transport adapter (the VST3 mechanism Phase 3 selects)             │
 └───────────────┬──────────────────────────────────────┬──────────────────────────┘
                 │ VST3: IComponent, IAudioProcessor,    │ Plugin Presentation API (contract v1)
                 ▼ IEditController, IPlugView            ▼
          the real plugin: processor (real sound)  +  controller and editor (real UI, plugin-owned presentation)

 narration text (in demo.json) + supplied voice files ──► narration import and timeline fitting ──► narration audio
 screen recording + plugin audio + narration + subtitles + titles ──► Video compositor (assembly.json) ──► final MP4
 Project manager: project.json manifest (hashes, versions); every intermediate artifact kept
```

**Terms.** *Demo file*: `demo.json`, the configuration file of S1, holding the actions and the narration text.
*Authoring pack*: what the application exports for the file's author, namely the format specification, the plugin's
catalog, the authoring guide and examples. *Catalog*: the plugin metadata in the form the author sees. *Author*: who
writes the demo file, an LLM or a person; the plan and the addendum call it the "planner", and where a reused sentence
below says "planner" it means the author. *Orchestrator*: the TypeScript application (CLI, validator, engine,
exporter). *Demo host process*: the native program that loads the plugin. *Demo host* (the addendum's word): the two
together, that is the addendum's "demo host orchestration layer" plus its "VST host implementation" (add. §2.1).
*Demo host API*: the stable host-level operations the orchestrator offers to the engine and the CLI.

**Components and their one responsibility each (plan §4), as the rulings leave them.** Keep them separate, each
behind an explicit contract.

| Component | Responsibility | Under the rulings | Built in |
|---|---|---|---|
| Documentation ingester | Read manuals and extract structured documentation | Removed (S3): the LLM reads the manual | none |
| Plugin metadata provider | Supply authoritative parameter and UI / page information | Unchanged | 6 |
| LLM planner | Decide what to demonstrate and how to explain it | Outside the application (S1); what it needs is exported in Phase 8 | none |
| Plan validator | Reject invalid or unsupported instructions | Unchanged, and the only gate (S4) | 7 |
| Demo execution engine | Execute validated actions deterministically | Unchanged | 10 |
| VST host adapter | Load plugin, set parameters, send MIDI, manage state | Unchanged | 1, 5 |
| Presentation adapter | Handle visual-only host / plugin presentation actions | Unchanged | 5 (host level), 11, 12 |
| Capture controller | Record plugin video and audio | Unchanged | 9 |
| Narration generator | Turn script into speech, or integrate external TTS | Import of supplied audio only (S2) | 14 |
| Video compositor | Synchronise and assemble assets | Unchanged | 15 |
| Project manager | Store plans, assets, logs, versions and exports | Unchanged | 4 |
| *Authoring pack exporter (new, S1)* | Give the file's author the format specification and the valid names | New | 8 |

**The three control domains (add. §2).** The demo host is the integration point between them. The file's author never
interacts with the plugin's internal GUI implementation.

| Domain | Responsibilities | Interface |
|---|---|---|
| Audio control | Parameters, MIDI, presets, plugin state | VST interface |
| Presentation control | Tabs, popups, panels, highlights, UI state | Plugin Presentation API |
| Demonstration orchestration | Demo plans, timing, recording, narration, execution | Demo host API, driven by the demo file (the addendum's "/ MCP" is removed by S1) |

The five architecture layers of add. §2.1 map onto this roadmap as: (1) AI demo planner / MCP client = the LLM outside
the application, whose only channel is the demo file; (2) demo host orchestration layer = the orchestrator's validator
and engine; (3) VST host implementation = the demo host process; (4) Plugin Presentation API adapter = the transport
adapter of Phase 3; (5) plugin implementation = Phases 11, 13, 19, 20. The author writes semantic presentation actions
into the file; the demo host validates and schedules them and translates them into Presentation API requests; the
plugin executes them with its own GUI implementation and reports the resulting state. **The plugin remains
authoritative for its UI state.**

**The parameter control path (plan §6.6), the only one allowed:**

1. The demo execution engine requests a parameter change.
2. The host adapter applies it through the VST parameter / automation mechanism.
3. The plugin receives the change through its normal parameter system.
4. The plugin UI updates from plugin state / controller notifications.
5. The capture system records the real UI.

Custom-drawn controls are no different in principle: if they are correctly connected to the plugin's parameter model,
they reflect host-originated changes.

**Separation of audio and presentation (add. §2.2, §7).** The VST interface stays responsible for anything that
changes the sound or the musical behaviour; the Presentation API controls how the plugin is displayed. The addendum's
example, in order: select the oscillator page (Presentation API); open the waveform popup (Presentation API); change
the waveform parameter (VST automation); the plugin updates its UI to the new value; close the popup (Presentation
API). The Presentation API must not become a second parameter automation mechanism, must not hold a second parameter
state, and must not bypass the plugin's normal parameter-change handling. Where a UI operation has an associated audio
parameter, the parameter interface stays the source of truth for the audio value. A related parameter on an element is
informational.

**Presentation control: what it is for, and the preference order (plan §8).** Parameter automation handles almost all
meaningful synth interaction. Presentation control is only for actions that are not sound parameters. The plan's
examples: select a plugin page or tab; open or close a preset browser; resize the plugin window; open a settings
panel; show a tooltip or help overlay; focus the plugin window; set a known UI scale or theme. The addendum adds
(add. §1): open and close popups and menus; expand and collapse panels; scroll to particular controls or sections;
display contextual explanations; highlight controls and UI regions; query the current presentation state; discover
which presentation operations a plugin supports. The order of preference for the mechanism:

1. Explicit host API (window focus, window size and scale, preset loading: Phase 5).
2. Dedicated control API exposed by the plugin or host (the Plugin Presentation API: Phases 2, 3, 11, 12).
3. Accessibility / UI automation where supported (a slot in the adapter; not implemented in this roadmap).
4. Coordinate-based GUI automation only as a last resort (not implemented; the adapter refuses it).

The file carries semantic presentation actions such as `select_page("advanced")`, never mouse coordinates. A page
selection is not a VST parameter unless it genuinely is one (in Profundum the page and tab strips are UI-only session
tags, see the Reuse Inventory). The system must operate even when the only presentation controls available are a
small set of host and window operations: a plugin without the Presentation API is still demonstrable through
parameters, MIDI and presets.

**Processes (Q1, Q2).** The orchestrator starts the demo host process as a child and talks to it over a versioned
JSON-RPC protocol on stdio. A plugin or host crash therefore kills only the child: the orchestrator keeps the logs and
marks the run failed (plan §13.3). No MCP server exists (S1). The addendum's rule that MCP is never embedded in a
plugin (add. §9.1) therefore holds by construction; what is kept from it is that the plugin stays lightweight and the
plugin SDK contains no orchestration protocol of any kind.

**Who owns time (plan §10).** The execution engine, not the file's author, owns wall-clock scheduling and
synchronisation. Proposed split: the engine compiles the validated file into a schedule in samples and uploads it; the
demo host process applies parameter points and MIDI events inside its `process()` loop on the sample clock, and runs
presentation actions and controller updates on its UI thread. Commands sent live over the protocol are for tests and
for manual exploration from the CLI, not for recorded runs.

**Audio route (plan §7.6).** The four candidate routes are: directly from the host's audio output; through a virtual
audio device; through OBS audio capture (not used, Q12); a dedicated audio render / capture path. Proposed: the last
one. The demo
host process writes the plugin's output to a WAV itself from a device-free process loop paced in real time, so the
sample rate, channel layout and latency are known by construction (latency zero). Phase 1 measures the alternatives.

**Capture (plan §13, Q12).** A recorder behind the `CaptureController` adapter records the real editor window in real
time with FFmpeg ddagrab (Desktop Duplication), by the Phase 1 ruling on Q12 (2026-12-14): OBS Studio is not used.
The controller owns programmatic start and stop, status and error detection, and a consistent resolution and frame
rate. A pre-roll sync slate the host shows at a known sample time measures the capture latency of every run.

**Platform (plan §17).** Windows only (Q3; user ruling 2026-12-15). The orchestrator, the demo host, the fixture
plugin, the probes and the capture run on Windows.

### Key design decisions fixed by the plan and the rulings (not open)

1. LLM-planned, deterministically executed (plan §24). The planning happens outside the application (S1); a file is
   never replayed without validation (plan §11; S4).
2. Sound-related controls are driven only through the host's programmatic parameter / automation interface; the UI
   follows through the normal parameter-to-controller path (plan §1, §7.3).
3. Semantic IDs in the demo file and the protocol; the host / plugin adapter maps them to VST parameter IDs; no
   parameter index is ever shown to the author (plan §6.1).
4. Normalized values in the file and the execution protocol; display units and formatting are for narration and
   context, not for the author to compute raw host values (plan §6.1).
5. No screen-coordinate metadata (plan §6.6).
6. Preset loading is a validated host / plugin action, not an instruction to click a preset browser entry (plan §6.4).
7. The Presentation API is a versioned, framework-independent, transport-independent C++ contract implemented by the
   plugins and controlled by the demo host; no orchestration protocol is part of the plugin (add. §3, §9, §9.1).
8. The plugin is authoritative for presentation state; the host never assumes a request succeeded until it has a
   confirmation or has queried the state (add. §5).
9. One timeline model, defined precisely, applied consistently; ambiguous timing semantics must not become an
   implementation detail (plan §10, §10.1).
10. Narration is created independently of any speech system: it is text in the file, and the voice is supplied audio
    (plan §12; S2).
11. A deterministic compositor assembles the video (plan §14).
12. Intermediate artifacts are kept, with a manifest of hashes and version identifiers that traces every output to the
    exact demo file, plugin build and metadata used to create it (plan §15, §16).
13. A focused VST3 proof of concept with a minimal plugin comes before the Presentation API contract is finalised and
    rolled out (add. "Proof of Concept Requirement").
14. The application has no AI integration (S1).

### Design decisions proposed by this roadmap (each confirmed or overturned by the named phase)

| # | Proposal | Why | Confirmed by |
|---|---|---|---|
| D1 | Dedicated host on the vendored VST3 SDK hosting classes (Q1, ruled) | The addendum's host must discover and invoke a custom plugin interface in-process; SDK 3.8.1 (MIT) and its hosting classes are already in the tree | Phase 1 |
| D2 | Separate native host process, JSON-RPC over stdio (Q2, ruled) | Crash isolation; no port | Phase 1 |
| D3 | Sample-clock schedule inside the host for parameters and MIDI | Repeatable timing independent of IPC jitter (plan §19.2 "timing consistency", Milestone 2 exit) | Phases 1, 5 |
| D4 | Device-free real-time process loop; the host writes the WAV | Known sample rate, channel layout and latency (plan §7.6) | Phases 1, 5 |
| D5 | Segment-relative action times; segments in sequence; a known entry state per segment | Makes "re-run a segment from a known state" and partial regeneration possible (plan §15, §18) | Phase 7 |
| D6 | Pre-roll sync slate to measure and correct capture latency | Plan §20 asks how capture latency is measured and corrected | Phase 9 |
| D7 | Popups, tooltips and highlights shown through the Presentation API are drawn inside the plugin frame (Q12, ruled) | A native menu or tooltip is its own OS window: a window capture can miss it, and a native menu runs a modal loop | Phase 3 |
| D8 | Metadata = authoritative facts dumped from the running plugin + a hand-maintained sidecar per plugin (Q4, ruled) | The plugin knows ranges, steps and value names; only a person knows the semantic names and intent | Phase 6 |
| D9 | The conformance suite is a test-helper probe every plugin's tests call, with a lint ratchet | The repo's own pattern (`checkPresetStatePaths`, `checkBlockRateInvariance`) | Phase 17 |
| D10 | The proof-of-concept plugin lives outside `plugins/` | Every product-plugin lint walks `plugins/` and would demand the full plugin baseline of a fixture | Phase 3 |
| D11 | One file, `demo.json`, holds the actions and the narration text as two linked sections | S1 speaks of one configuration file; the plan's two linked artifacts (plan §9.2) stay linked by segment ID | Phase 7 |
| D12 | The authoring pack is generated by the application from the running plugin and the sidecar, never written by hand | The valid names must be the ones the validator checks against, or the author is told to use names that fail | Phase 8 |

### Dedicated host versus existing host (plan §7.1): the comparison this roadmap starts from

The plan requires the roadmap to compare the two routes on ten criteria and forbids assuming an existing host has an
accessible control API without verifying it. The Option A column holds facts verified in this repo. The Option B
column says what must be verified, because nothing about any particular existing host has been verified yet. Phase 1
replaces this table with the measured one in `specs/krate-demo/decisions/hosting.md`.

| Criterion (plan §7.1) | Option A: dedicated lightweight host | Option B: existing host controlled externally |
|---|---|---|
| VST3 support and licensing | VST3 SDK 3.8.1 vendored, MIT (`extern/vst3sdk/LICENSE.txt`); hosting classes in `public.sdk/source/vst/hosting/` | Per host: verify VST3 support and the licence of the host and of its control interface |
| Platform support (Windows only) | The SDK's `editorhost` sample carries the Windows platform layer (`.../editorhost/source/platform/win32`) | Per host: verify Windows |
| Parameter automation / control access | Direct: the host owns `IParameterChanges` and the edit controller | Verify a scripting or remote API that sets any parameter by ID with sample or block accuracy |
| MIDI injection | Direct: the host owns the `IEventList` | Verify programmatic MIDI input with deterministic timing |
| Plugin state / preset loading | Direct: `PresetFile` (`public.sdk/source/vst/vstpresetfile.h:92`), `getState` / `setState` | Verify programmatic `.vstpreset` or state loading |
| Audio routing and capture | The host writes its own output (D4) | Verify a deterministic render or capture route |
| Window management | The host owns the window | Verify control of the plugin window's position, size and focus |
| Headless or unattended operation | Ours to design; measured in Phase 1 | Verify unattended start, project load and exit |
| Stability and maintainability | We own a small host; the SDK samples show the calls | Host updates can change behaviour; project state is not ours |
| Ease of automated testing | Runs in CI against a fixture plugin | Verify it can run in CI at all |
| *Addendum requirement:* invoke the Presentation API | In-process access to the edit controller and plug view | An external host does not hand out the plugin's interfaces; needs a second channel, which the addendum's layering does not have |

Option A's listed properties in the plan: purpose-built for repeatable demonstrations; can expose a clean control API
to the execution engine; can manage plugin loading, MIDI, parameter changes, audio routing and window state; avoids
DAW complexity and unpredictable project state; requires implementing or integrating VST hosting correctly. Option B's:
reuses an existing host / DAW; needs its automation APIs, scripting, MIDI input, plugin loading and reproducible
project / session handling investigated; may be faster for the first proof of concept; may introduce host-specific
constraints and less deterministic operation.

### Technology direction (plan §22: candidates, not fixed decisions)

| Area | Plan's candidate | This roadmap | Decided in |
|---|---|---|---|
| Main orchestration | TypeScript | TypeScript on Node, at `apps/krate-demo/` (Q10) | Phase 4 |
| Host / control process | Native component appropriate to the existing plugin stack | C++20 on the vendored VST3 SDK hosting classes (Q1) | Phases 1, 5 |
| Communication | Local IPC or localhost API | JSON-RPC over stdio (Q2) | Phases 1, 5 |
| Plugin format | VST3 initially | VST3 only (Q5) | Phase 1 |
| Documentation | HTML parser plus structured extraction | None: the application reads no manual (S3) | not built |
| LLM | Provider-independent adapter | None: the application calls no model (S1) | not built |
| Execution plan | Versioned JSON schema | The demo file: a versioned JSON Schema under `apps/krate-demo/contracts/`, plus a specification written for LLM authors | Phase 7 |
| Validation | Runtime schema validation plus semantic checks | Same | Phase 7 |
| MIDI | Host MIDI input or deterministic MIDI event injection | Deterministic event injection on the sample clock (D3) | Phase 5 |
| Capture | OBS Studio initially | FFmpeg ddagrab behind an adapter; OBS not used (Q12 overturned, Phase 1 ruling 2026-12-14) | Phases 1, 9 |
| Audio / video processing | FFmpeg initially | FFmpeg, behind the compositor's configuration | Phase 15 |
| Narration | Pluggable TTS adapter | Import of supplied audio files; no speech service (S2) | Phase 14 |
| Project format | JSON manifest plus media assets | `project.json` + the project layout below | Phase 4 |

The plan's instruction for this table is followed by the Reuse Inventory: the existing framework and codebase were
inspected before any choice; shared infrastructure is reused where it makes sense; the orchestrator is not coupled to
plugin implementation details (it reaches a plugin only through the host protocol, the metadata snapshot and the
Presentation API).

### The plan's research questions (plan §20) and where each is answered

"The coding model should explicitly investigate these questions before committing to an implementation." Each answer
is a numbered entry in the probes file or a decision in the owning phase's plan; none is taken from memory. The
answers that the rulings change say which ruling.

| # | Question | Answered in |
|---|---|---|
| | **VST hosting** | |
| R1 | What is the best practical way to host the target VST3 instruments programmatically? | Phase 1 |
| R2 | Is a dedicated host justified, or should the first version use an existing host? | Phase 1 (Q1 is ruled; the measurement confirms or overturns it) |
| R3 | What libraries / frameworks are viable, actively maintained and compatible with the project's licensing and platform requirements? | Phase 1 |
| R4 | How can the host reliably set parameters and send MIDI? | Phase 1 (measured), Phase 5 (built) |
| R5 | Can the host expose a clean local control API to a TypeScript application? | Phase 1 (IPC probe), Phase 5 |
| | **Parameter / UI synchronisation** | |
| R6 | What exact VST3 mechanisms should be used for host-originated parameter changes? | Phase 1 |
| R7 | How should controller / UI notifications be handled? | Phases 1, 5 |
| R8 | What thread constraints apply? | Phases 1, 3, 5 |
| R9 | How should parameter automation gestures and ramps be represented? | Phase 1 (gestures), Phases 5, 7 (ramps) |
| R10 | How can UI synchronisation be tested for custom controls? | Phase 1 (method), Phase 5 (test) |
| | **Presentation control** | |
| R11 | Which actions truly require GUI control? | Phase 2 (inventory per element type), Phase 11 |
| R12 | Can page selection, window sizing and preset loading be exposed through the host or plugin? | Phase 5 (window, presets: host), Phase 11 (pages: plugin) |
| R13 | Can generic coordinate-based GUI automation be avoided entirely in the first version? | Phase 12 (proved: no input-injection code exists) |
| | **Audio / video capture** | |
| R14 | Is OBS the best initial capture solution? | Phase 1: no. Q12 overturned toward FFmpeg ddagrab (ruling 2026-12-14); Phase 9 builds on ddagrab |
| R15 | How can audio capture be made deterministic? | Phases 1, 5 (D4) |
| R16 | How should capture latency be measured and corrected? | Phase 9 (D6) |
| R17 | What is the most robust rendering / mixing pipeline? | Phase 15 |
| | **LLM planning** | |
| R18 | Which model / context strategy best handles a complete manual plus structured metadata? | Outside the application (S1). Phase 8 records the pack's size in tokens and what its trial used, as guidance for the user |
| R19 | Should manual content be retrieved section by section rather than supplied wholesale? | Outside the application (S1, S3). The Phase 8 trial supplies the manual whole and records whether that sufficed |
| R20 | How should claims be grounded and checked? | By the author, under the authoring guide (Phase 8). The file carries references and review flags and the report lists them (Phase 7). The application checks no claim against the manual (S3) |
| R21 | How should planner output be repaired after schema / semantic validation errors? | Outside the application: the validation report is pasted back to the LLM. Phase 7 words the report for that; Phase 8 counts the rounds |
| R22 | How can musical demonstrations be judged for audibility and usefulness? | Phase 7 (static warnings), Phase 26 (measured on the recording), the user's review |
| | **Voiceover** | |
| R23 | Which TTS services or local models provide natural narration and reliable pronunciation? | Does not apply (S2): the voice is supplied |
| R24 | How can actual speech durations be incorporated into the final timeline? | Phase 14 |
| R25 | How should voiceover be regenerated without rerunning the plugin recording? | Phases 14, 16 |
| | **Packaging and orchestration** | |
| R26 | Should orchestration be a TypeScript application with a native hosting process? | Phase 1 (Q2), Phases 4, 5 |
| R27 | How should the TypeScript process communicate with the host (local HTTP, WebSocket, IPC, stdio, etc.)? | Phase 1 (Q2), Phase 5 |
| R28 | How should jobs, cancellation, progress and crash recovery work? | Phase 10 |

## Reuse Inventory (existing repo → Krate Demo)

Verified 2026-12-13. ✅ reused as it is, 🔶 changed, 🆕 new. The plan stage of each phase re-opens the files it cites.

| Piece | Where (verified) | What Krate Demo uses | Change |
|---|---|---|---|
| VST3 SDK, version 3.8.1, MIT | `extern/vst3sdk/` (`pluginterfaces/vst/vsttypes.h:27`, `LICENSE.txt`) | The plugin format and the host side of it | ✅ |
| SDK hosting classes | `extern/vst3sdk/public.sdk/source/vst/hosting/` (`module`, `plugprovider`, `hostclasses`, `parameterchanges`, `eventlist`, `processdata`, `connectionproxy`, `hostdataexchangehandler`, `pluginterfacesupport`) | The demo host process is built on them | ✅ |
| SDK `editorhost` sample and its platform layer | `extern/vst3sdk/public.sdk/samples/vst-hosting/editorhost/source/platform/win32`, `iplatform.h`, `iwindow.h`, `iapplication.h`; already built here (root `CMakeLists.txt:271`, `SMTG_ENABLE_VST3_HOSTING_EXAMPLES ON`) | Windowing and run loop for the real editor window on Windows | ✅ basis |
| SDK `audiohost`, `inspectorapp`, `validator` samples | `extern/vst3sdk/public.sdk/samples/vst-hosting/` (`audiohost/source/media/jack`: its audio backend is JACK) | Reference for process setup; the demo host needs no audio device (D4) | ✅ reference |
| Host-side interfaces | `extern/vst3sdk/pluginterfaces/vst/ivsteditcontroller.h` (`IComponentHandler` :217, `beginEdit` :224, `restartComponent` :240, `createView` :538, `ViewType::kEditor` :111); `pluginterfaces/gui/iplugview.h` (`IPlugView` :134, `IPlugFrame` :208); `pluginterfaces/gui/iplugviewcontentscalesupport.h:57`; `pluginterfaces/vst/ivstmessage.h` (`IMessage` :40, `IConnectionPoint` :73) | The host implements the handler and frame; `IMessage` / `IConnectionPoint` are one transport candidate for Phase 3 | ✅ |
| Preset files | `extern/vst3sdk/public.sdk/source/vst/vstpresetfile.h:92` (`PresetFile`) | `load_preset` loads a `.vstpreset` the way a host does | ✅ |
| VSTGUI in-frame option menu | `extern/vst3sdk/vstgui4/vstgui/lib/platform/iplatformframe.h:87` (`setupGenericOptionMenu`), implemented in `win32/win32frame.h:62` | Candidate route for popups that stay inside the plugin frame (D7) | ✅ candidate |
| Option menu rule | `tools/lint-option-menu-popup.js` (a popup's pick arrives in the completion callback; `popup()` blocks only for native menus) | The popup `open` / `close` design must respect it | ✅ |
| Shared editor base | `plugins/shared/src/ui/krate_vst3_editor.h:38` (`KrateVST3Editor`), editor zoom (`plugins/shared/src/ui/zoom_control_view.h`: five steps, 100 % to 200 %, remembered per computer, never a parameter) | The place the Presentation API attaches; the zoom is the "known UI scale" (plan §8) | 🔶 Phases 11, 17 |
| Shared presets | `plugins/shared/src/preset/` (`preset_manager.*`, `preset_state_transport.*`), `plugins/shared/src/ui/preset_browser_view.*` | The preset browser is a presentation element (`open` / `close`); preset *loading* stays a host action | ✅ |
| Profundum manual | `plugins/profundum/MANUAL.md` (697 lines; sections Introduction, Signal Flow, Interface Overview, Macros, Header Controls, The Main Page, The Advanced Page, Presets, Performance Notes, Cross-Platform, Tips & Tricks); `manual.html` is generated from it by `tools/gen-site.js` (pandoc + `docs/manual-template.html`) | Given by the user to the LLM that writes the demo file; the application does not read it (S3). A person reads it when writing the sidecar | ✅ not read by the application |
| Profundum parameters | `plugins/profundum/src/plugin_ids.h:133` onward (0 output gain; 4 to 7 hidden performance IDs; 100s macros; 200 core; 300 anchor; 400 / 410 / 420 note; 500 fold; 600 character; 700 dynamics; 800 field; 900 motion; 1000 to 1011 morph); `parameters/sound_param_row.h:54-63` (`SoundParamRow {id, leaf, leaf2, title, units, labels, labelCount, display}`); `parameters/morph_params.h:285` (parameter 1001 is a list parameter that is not automatable) | Seed for the semantic IDs and the metadata sidecar | ✅ read only |
| Profundum pages and tabs | `plugins/profundum/src/ui/panel_sub_controller.h:69-71` (`kSessionTagBase = 9000`, `kPageStripTag = 9100` MAIN / ADVANCED, `kTabStripTag = 9110` SECTIONS / MODULATION / SETTINGS): UI-only session tags, not parameters | Page and tab selection is a presentation action, never a parameter (plan §8) | 🔶 Phase 11 |
| Profundum editor | `plugins/profundum/resources/editor.uidesc`: fixed 960 × 600; sibling page containers; 129 tooltips; 13 `COptionMenu`; 46 `ArcKnob`; 19 `OffsetRingKnob`; 26 `CSegmentButton`; custom views `HarmonicBarView`, `SpreadCurveView`, `MorphIndicatorSlider`, `ADSRDisplay`; no scroll container; no expandable panel. Controller: `src/controller/controller.h:91-94` (bases), `openPresetBrowser()` :197 | The custom-drawn controls the round-trip tests must cover (plan §7.3, §19.1); the element inventory of Phase 11 | 🔶 Phase 11 |
| Profundum presets | `plugins/profundum/resources/presets/`: 73 `.vstpreset` files under Animated, Driven, Harmonic, Kicks, Plucked, Resonant, Sub | The preset catalog (plan §6.4) | ✅ |
| Seraphis drawer | `plugins/seraphis/src/ui/drawer_container.h` (a pull-up drawer with exactly two rects, collapsed and open) | A real expandable panel for `expand` / `collapse` (Q11) | 🔶 Phase 13 |
| Disrumpo panels | `plugins/disrumpo/src/controller/animated_expand_controller.h` (animated expand / collapse of band detail panels, transition up to 300 ms) | An asynchronous presentation operation in a product plugin | 🔶 Phase 20 |
| Scroll containers | `CScrollView` in editor resources: gradus 2, disrumpo 1, all others 0 (grep counts) | `scroll_to` on a product plugin | 🔶 Phases 19, 20 |
| Test helpers | `tests/test_helpers/`: `editor_lifecycle_harness.h` (open / close without a platform window), `editor_screenshot.h` (offscreen editor PNG; frame overlays such as popups are never in a shot), `vst_param_changes.h`, `vst_event_list.h`, `shared_editor_views_probe.h`, `editor_zoom_probe.h`, `scoped_settings_dir.h`, `audio_features.h`, `render_fingerprint.h` | Headless conformance tests; tolerance-based render comparison | ✅, 🆕 one probe (Phase 17) |
| Offline render CLI | `tools/krate-render` (root `CMakeLists.txt:1238`): instantiates the Membrum Processor directly, no host; its CMake comment names generalising through `VST3::Hosting::Module` as a follow-up | Reference only. It bypasses the host parameter path, so it is not the demo host | ✅ not changed |
| An app under `apps/` | `apps/krate-manager/` (TypeScript: eslint, tsc, vite, vitest; its own lane `.github/workflows/manager-ci.yml`, path-filtered); root `CMakeLists.txt` has no `apps/` entry | The pattern for `apps/krate-demo/` and `demo-ci.yml` | 🆕 |
| Gates | `tools/run-gate.js`, `tools/run-clang-tidy.ps1`, `tools/check-build-warnings.js`, `tools/lint-plugin-editor-baseline.js`, `tools/lint-plugin-state-paths.js`, `tools/lint-audio-thread-allocations.js`, `tools/gen-screenshots.js` | Every phase that touches C++ or a plugin | ✅, 🔶 tidy target list (Phase 5) |
| Phase workflow | `.claude/workflows/krate-manager-phase.js` (stages `roadmap`, `roadmap-encode`, `specify`, `plan`, `build`) | The script to clone as `krate-demo-phase.js` | 🆕 clone |

Name check (2026-12-13): no file under `plugins`, `dsp`, `tools`, `tests`, `apps/krate-manager/src` or `.github`
contains "Presentation", "DemoHost", "krate-demo" or "krate_demo". Each phase still runs the ODR search before it adds
a class (`dsp/CLAUDE.md`).

Not installed on the dev box (survey): FFmpeg, OBS Studio. `pandoc` is on PATH.

## Repository Layout (Q10)

```
apps/krate-demo/
  package.json  tsconfig.json  eslint.config.js      TypeScript orchestrator (pattern: apps/krate-manager)
  src/
    cli/            the krate-demo command (plan §15)
    project/        Project manager: layout, manifest, hashes, staleness (plan §16)
    metadata/       Plugin metadata provider: generator, sidecar join, authoring view (plan §6)
    validator/      Demo file validator: schema, semantic rules, the report (plan §11)
    authoring/      Authoring pack exporter (S1)
    engine/         Demo execution engine: schedule compiler, modes, logs, cleanup (plan §18)
    host/           HostAdapter: JSON-RPC client of the demo host process (plan §7.2)
    presentation/   PresentationAdapter: preference order, operation tracking (plan §8, add. §10)
    capture/        CaptureController + recorder implementations (plan §13)
    narration/      Narration import and timeline fitting (plan §12; S2)
    assembly/       Video compositor (plan §14)
  contracts/        versioned JSON Schemas: project, plugin-metadata, demo-file, validation-report, execution-log,
                    assembly, host-protocol, presentation (wire form)
  authoring/        the sources of the pack: FORMAT.md, AUTHORING.md, examples/
  patterns/         named MIDI patterns (plan §6.5 suggestedMidiPatternId)
  host/             demo host process: C++20, CMake target krate_demo_host, tests krate_demo_host_tests
  fixture-plugin/   minimal VST3 plugin for the proof of concept and the conformance suite (D10)
  probes/           Phase 1 spike code (kept as probes, never shipped)
  tests/            fixtures: demo files (valid ones, and one invalid file per rule), metadata, media samples
plugins/shared/src/presentation/
  presentation_contract.h      framework-independent C++ contract: std only (add. §9)
  vst3/                        transport adapter chosen in Phase 3
  (from Phase 17) helper base class, highlight overlay, in-frame tooltip / popup presenter
plugins/<plugin>/demo/
  metadata.json                hand-maintained sidecar: semantic IDs, pages, features, preset notes, scenario hints
tests/test_helpers/presentation_conformance_probe.h     the conformance suite (Phase 17)
tools/lint-plugin-presentation.js (+ baseline)          ratchet over the plugins that implement the contract (Phase 17)
specs/krate-demo/
  probes/results.md            numbered measured answers (Phases 1, 3, later probes)
  decisions/hosting.md         the plan §7.1 comparison with evidence (Phase 1)
  contracts/presentation-api.md, presentation-implementers-guide.md
  trials/                      the records of the authoring trials (Phases 8, 18, 22)
specs/krate-demo-phase<N>/     spec.md, plan.md, tasks.md, compliance.md per phase
.github/workflows/demo-ci.yml  path-filtered lane for apps/krate-demo/** (Windows)
.claude/workflows/krate-demo-phase.js   clone of krate-manager-phase.js (not written by this roadmap)
```

No `ingest/`, `planner/`, `prompts/` or `mcp/` directory exists: S1 and S3.

An authoring pack, as `krate-demo export-pack` writes it (Phase 8), is what the user hands to an LLM together with
the manual:

```
<plugin>-authoring-pack/
  FORMAT.md                    the format specification, written for an LLM author
  demo-file.schema.json        the same format as a JSON Schema
  catalog.json                 this plugin's valid names: parameters, values, presets, patterns, elements, limits
  AUTHORING.md                 how to plan a good demonstration, and how to read a validation report
  examples/                    complete, validated demo files for this plugin
```

A demo project (plan §16) lives wherever the user points the CLI, never inside the repo tree by default:

```
demo-project/
  demo.json                             the input, written outside the application
  voice/<narrationSegmentId>.wav        supplied voiceover, one file per narration segment
  project.json                          the manifest, written by the application
  metadata/plugin-metadata.json         the metadata snapshot the file was validated against
  validation/validation-report.json
  execution/execution-log.json
  media/screen-recording.mkv  plugin-audio.wav  narration.wav  subtitles.srt
  render/assembly.json  final-demo.mp4
```

Against the plan's illustrative layout: `source/manual.html` and `documentation/parsed-manual.json` are gone (S3);
`planning/demo-plan.json` and `planning/narration.json` are the one `demo.json` (D11); `voice/` is new (S2).

## Workflow Hand-off

This roadmap is the input of the phase workflow `.claude/workflows/krate-demo-phase.js`, cloned from
`.claude/workflows/krate-manager-phase.js`.

- `ROADMAP` = `specs/Krate-demo-roadmap.md`; spec slug = `krate-demo-phase<N>`, N an integer from 1 to 27 other
  than 21; artifacts in `specs/krate-demo-phase<N>/`; `APP_DIR` = `apps/krate-demo` (Q10).
- The `roadmap` and `roadmap-encode` stages are done: this file exists and carries the rulings, and "Open Questions"
  is empty. Per phase: `specify` → user grill → `plan` → user review → `build` → the lanes no agent runs → `verify`.
  `build` ends as `AWAITING_MAIN_LOOP_LANES` while such a lane is owed; `verify` runs compliance and the report
  again, without implementing anything.
- Probe results: `specs/krate-demo/probes/results.md`. A phase whose spec depends on a number Phase 1 or Phase 3
  measures reads it there and cites the entry.
- The report of `build` or `verify` inserts one `**Status: ...**` line directly under the `### Phase N:` heading,
  once no item fails and no lane is owed, and touches nothing else.
- Gate lanes the task stage names (see Cross-Cutting Constraints for the rules behind each):
  - *Orchestrator lane:* `eslint`, `tsc --noEmit`, `vitest run` in `apps/krate-demo`; `node --test` for contract
    fixtures; the "no AI inside" check.
  - *Native lane:* capped build of the phase's targets (`-m:2`), zero warnings (`tools/check-build-warnings.js` on
    the build log), `node tools/run-gate.js --share 4 --filter '<filter>' <exe>` on the cases the change reaches.
  - *Plugin lane* (a phase that edits a plugin): that plugin's tests through `run-gate.js`, and the editor-baseline,
    state-path, allocation, block-rate and option-menu lints. Pluginval and `tools/gen-screenshots.js` need the
    plugin's bundle, so they are in the next lane.
  - *Lanes no agent runs* (the main loop runs them, and asks the user first where an entry says so): a build that
    installs a plugin, pluginval at strictness 5, `tools/gen-screenshots.js` when the default look could have
    changed, an authoring trial (the user runs an LLM outside the
    application and returns the file), voice files, and any CI trigger. clang-tidy on the changed files runs in the
    native lane; the CPU lane and a real-window recording on the desktop are main-loop lanes run unattended (ruling
    2026-12-15). Each is a script under `specs/krate-demo-phase<N>/evidence/` with an entry in
    `evidence/lanes.md`; its compliance row stays `pending-lane` until its record exists.

## Part A — Prove the Risky Assumptions

The plan: "Do not begin by implementing every component. Prove the riskiest assumptions early" (plan §21). The first
milestone validates the core technical assumption: **programmatic host parameter control can drive the real plugin UI
and sound while a recording system captures the result** (plan §23). The addendum adds a second mandatory proof: how a
custom plugin interface is exposed, discovered and invoked in the VST3 architecture. Ruling S1 adds a third
assumption, that an LLM can write a valid demo file from a specification and a catalog. It has nothing to spike
before the format exists, so it is tested in Phase 8, as soon as the format does.

### Phase 1: Host-Control Spike and Decision Record

**Status: ✅ COMPLETE (PENDING-CI: 2 item(s)) (2026-12-15)** — see specs/krate-demo-phase1/compliance.md

**Spec:** `krate-demo-phase1`

The plan's Milestone 1: the smallest possible host experiment, plus the measured answers to the research questions
that must be settled before anything is built on them (plan §7.1, §7.3, §7.6, §13.2, §20, §23). Spike code is a probe:
it is kept under `apps/krate-demo/probes/`, never shipped, and Phase 5 rewrites it test-first.

Components:
- 🆕 `apps/krate-demo/probes/host-spike/`: a C++20 program on the vendored hosting classes and the `editorhost`
  platform layer that loads `Profundum.vst3` from the build tree (never the system install), opens the real editor in
  a real window and drives `process()`.
- 🆕 Parameter probe: one host-originated change delivered to the processor through the input parameter changes of
  `process()` and to the edit controller on the UI thread; the probe records which calls were needed, on which thread,
  and what the host's `IComponentHandler` receives (R6, R7, R8, R9).
- 🆕 MIDI probe: note on and note off through the event list.
- 🆕 Audio probe: the plugin's output written to a WAV by the host (D4), and the three other routes of plan §7.6
  (host audio output, virtual audio device, OBS audio capture) assessed with what each would need.
- 🆕 Window capture probe: the plugin window recorded with OBS Studio (window capture, scene / profile setup,
  programmatic start and stop, status and error reporting, resolution and frame rate) and with an FFmpeg-based
  capture; direct capture from the host noted as the third candidate (plan §13.2).
- 🆕 IPC probe: a Node child-process client talking to the spike over stdio, and the same over a localhost socket;
  round-trip latency and jitter measured (R5, R26, R27).
- 🆕 `specs/krate-demo/probes/results.md`: one numbered entry per measurement, with the command that produced it.
- 🆕 `specs/krate-demo/decisions/hosting.md`: the plan §7.1 table with evidence in every cell, at least one existing
  host examined for Option B, and, for each of the rulings Q1, Q2, Q3, Q5, Q12 and Q15, whether the measurements
  confirm it or overturn it.

Measurable outcomes (for SCs):
- Milestone 1, each item demonstrated and logged: Profundum loads; a parameter is set programmatically; the actual
  custom UI updates; MIDI is sent; audio is captured; the plugin window is captured.
- **Exit criterion (plan §21):** host automation drives the real UI and sound without GUI interaction for parameter
  changes. Evidence: the spike contains no input-injection call, and the before / after captures differ inside the
  changed control's rect.
- The six round-trip checks of plan §7.3, each recorded pass or fail with evidence: the host-originated change reaches
  the plugin; the plugin's internal state updates; custom GUI controls update; displayed values update; automation
  gestures and begin / end notifications are handled correctly where the API requires them; parameter changes are
  applied on the correct thread. Covered controls: one continuous knob, one list or segment control, one custom-drawn
  view (one of `HarmonicBarView`, `SpreadCurveView`, `MorphIndicatorSlider`, `ADSRDisplay`), one value read-out.
- No internal DSP variable is written by the spike (plan §7.3); the supported host / plugin parameter pathway is the
  only one used.
- The plan §7.1 comparison holds no claim about an existing host's control API without a cited verification.
- Measured numbers recorded: parameter-change to visible-UI delay; IPC round trip (median, p99); capture start delay
  and audio / video offset; dropped frames at the target frame rate; whether a run completes with nobody at the
  machine (headless or unattended operation).
- Recorded answers for R1 to R10, R14, R15, R26, R27, each citing its probe entry.
- Recorded: what happens when the host sets a writable parameter that is not automatable (Profundum 1001) (Q15);
  that a `.vstpreset` loads through `PresetFile`; a reset-to-known-state route; how the host fixes a known editor
  scale without changing the user's remembered zoom.

Does NOT: productise the host, define the demo file format, touch any plugin source, build any part of the Presentation
API, or build an orchestrator beyond the IPC probe.

Needs from the user: OBS Studio and FFmpeg installed on the dev box before the capture probes.

### Phase 2: Presentation API Contract v0

**Status: ✅ COMPLETE (PENDING-CI: 1 item(s)) (2026-12-15)** — see specs/krate-demo-phase2/compliance.md (Windows-only ruling 2026-12-15)

**Spec:** `krate-demo-phase2`

The addendum's Phase A. Deliverable: **a versioned Presentation API specification and a C++ interface proposal.** The
contract is defined independently of the plugin's GUI framework: a plugin could use JUCE, a custom GUI implementation
or another framework without changing the externally visible API (add. §3). The Krate plugins use VSTGUI. Every
plugin intended to work with the demo host must implement this shared contract (add. §3).

Components:
- 🆕 `specs/krate-demo/contracts/presentation-api.md`, the specification. It defines every part of the contract
  (add. §3): a versioned interface; presentation element discovery; presentation state inspection; presentation action
  execution; capability discovery; state-change notifications; error and lifecycle handling. In detail:
  - **Stable semantic identifiers** (add. §3.1). They describe the purpose of an element, not its implementation. Good
    examples to carry into the spec: `main.oscillator_tab`, `main.filter_tab`, `main.envelopes_tab`,
    `oscillator.waveform_popup`, `oscillator.routing_panel`, `filter.filter_type_popup`, `filter.cutoff_control`,
    `modulation.matrix_tab`. Never based on GUI component class names, the internal widget hierarchy, memory
    addresses, screen coordinates, component indexes or temporary implementation details. They stay stable across GUI
    redesigns while the feature keeps its meaning; when an element is removed or its meaning changes, the schema
    version or the element metadata communicates it.
  - **Element types** (add. §3.2): `tab` (selectable tab or page), `popup` (popup menu, selector or dropdown), `panel`
    (expandable or collapsible panel), `section` (logical section of the UI), `control` (a visible control associated
    with a plugin parameter), `tooltip` (contextual explanatory UI), `scroll_container` (a scrollable UI region),
    `region` (a semantic visual region that can be highlighted). Later API versions may add types. Elements may have
    parent-child relationships (a waveform popup belongs to the oscillator section); the API exposes enough hierarchy
    for the host to understand relationships without exposing the complete internal GUI component tree.
  - **Element metadata** (add. §3.3): stable identifier; element type; human-readable label; description; parent
    element if applicable; supported actions; current state where meaningful; related parameter identifiers where
    applicable; optional tags or semantic categories. The related parameter identifier is informational: changing the
    value still uses the VST parameter interface.
  - **Operations** (add. §4): a small set of generic operations, not a hard-coded method per UI element.
    - `get_presentation_schema`: returns elements, metadata, supported actions and relationships. The schema includes
      the API version, the plugin identifier, a schema revision, the element definitions, the supported action types
      and relevant capability information. The host may cache it for the plugin session; the plugin provides a way to
      identify schema changes (a schema revision or equivalent).
    - `get_presentation_state`: returns the selected tab, open popups, expanded panels, visible sections, scroll
      positions where supported, active highlights and the current presentation mode if applicable. The host can
      request the complete state or a subset of elements.
    - `perform_presentation_action`: executes one supported action on a semantic element identifier, with optional
      arguments. Initial vocabulary: `select` (a tab or page), `open` and `close` (a popup, menu or panel), `expand`
      and `collapse` (a section or panel), `highlight`, `clear_highlight`, `show_tooltip`, `hide_tooltip`, `scroll_to`
      (scroll an element into view). Not every element supports every action; the schema advertises the actions each
      element supports. The call returns an operation identifier and an initial status; completion may be
      asynchronous.
    - `set_presentation_state`: several presentation-state changes in one request (element, property, value). The
      plugin validates all requested changes. The contract states whether a multi-change request is atomic; if atomic
      execution is not supported, the response reports the result of each change. Presentation state only: it must
      not be used to change audio parameters.
    - `get_presentation_capabilities`: explicit capabilities, never inferred from which elements exist: semantic tab
      selection; popup control; panel expansion; semantic highlighting; tooltip control; scroll-to-element;
      presentation-state inspection; presentation-state restoration; asynchronous action completion; presentation
      event notifications.
  - **State authority** (add. §5): the plugin is the authoritative source of its actual presentation state. The host
    may request a state change, and must not assume it succeeded until it receives confirmation or queries the
    resulting state. The addendum's example: requesting that a popup open does not guarantee that it is open; the
    editor may not exist, the element may not be available in the current mode, or the request may fail.
  - **State notifications** (add. §5.1): `presentation_state_changed`, `selected_tab_changed`,
    `element_visibility_changed`, `action_completed`, `action_failed`, `schema_changed`. An event carries the event
    type and, where applicable, the element identifier, the resulting state, the operation identifier and error
    information. Events are never the only way to discover state: the host can query the complete state at any time.
  - **Action completion** (add. §5.2): statuses `accepted`, `pending`, `completed`, `failed`, `cancelled`; the host
    can query an operation's status; timeouts and cancellation are supported where practical; the plugin never
    reports completion before the requested state has actually been applied.
  - **UI-thread requirements** (add. §5.3): every operation that mutates the GUI executes on the plugin's UI thread;
    the API never requires GUI work on the audio thread; the implementation is safe when requests originate from the
    host, the orchestration layer or another non-UI thread; no presentation operation may block audio processing.
  - **Semantic highlighting** (add. §6), a particularly important capability for automated demonstration videos.
    The plugin knows the position and appearance of its controls, so it renders
    the highlight itself, in a way that fits its visual design; the host draws no overlay on the captured screen. The
    contract defines named highlight styles (the example: `demo_focus`), an optional duration (`durationMs`),
    persistent highlights, highlight removal, multiple simultaneous highlights if supported, and a
    `clear_all_highlights` operation so no temporary visual state leaks into later scenes. Highlighting is
    presentation only and never alters audio behaviour. The reasons to record: correct positioning at any window
    size and under display scaling; compatibility with GUI redesigns; styling consistent
    with the plugin's visual language; no dependency on screen coordinates.
  - **Relation to parameters** (add. §7): elements may name related parameters so the file's author knows which
    visible control belongs to which parameter. The value is always read and changed through the VST parameter
    interface; the GUI updates normally under automation. A demonstration step may combine both, in the addendum's
    order: select the filter tab; highlight the cutoff control; explain it in narration; change the cutoff through
    VST automation; play a MIDI note or sequence; clear the highlight.
  - **Lifecycle** (add. §8): operations need an active editor unless one is documented as editor-independent. The
    host can determine whether an editor exists, whether it is visible, whether presentation operations are currently
    available, whether a request is pending, and whether an element is currently available. An unavailable editor
    gives a clear error. Presentation state does not survive editor destruction unless the plugin supports
    presentation-state restoration. The plugin offers a reliable way back to a predictable state, as a dedicated
    reset operation or a documented set of state-setting operations (the spec picks one). The host can capture the
    state before a demonstration and restore it afterwards where supported, which matters when the host is also used
    for interactive plugin exploration (add. §8.2).
  - **Errors** (add. §11), explicit for at least: unsupported API version; unknown element identifier; unsupported
    action; invalid action arguments; editor unavailable; element unavailable; action execution failure; operation
    timeout; operation cancelled; schema revision mismatch. Each error carries enough for the host to decide whether
    to retry, skip the action, revise the demo plan or abort the demonstration. (Under S1 the host cannot revise
    the file: it reports the finding so the file's author can.)
  - **Security and robustness** (add. §12). The API is for local, controlled communication between the demo host and
    the plugin, and still: validates all incoming identifiers and arguments; rejects unsupported actions; bounds
    string and collection sizes (the spec names the bounds); allows no arbitrary code execution or arbitrary method
    invocation; exposes no internal pointers or memory addresses; never blocks the audio thread; lets no presentation
    request modify unrelated plugin state; handles editor destruction and plugin shutdown safely. Only the defined
    semantic operations are available to the host.
  - **Version negotiation and compatibility checks** (add. §15 Phase A; add. §16 principle 5).
- 🆕 `plugins/shared/src/presentation/presentation_contract.h`: the framework-independent C++ contract proposal
  (add. §9), including no VST3 and no VSTGUI header. It defines interface identifiers, API version information,
  element types, action types, capability flags, request and response structures, event structures, error codes and
  the asynchronous operation semantics. Marked "v0 proposal" until Phase 3 freezes it. It lives in `plugins/shared`;
  from Phase 3 on it is compiled only with `KRATE_PRESENTATION_API` ON (Windows only, R-OPT).
- 🆕 `apps/krate-demo/contracts/presentation/*.schema.json`: the JSON wire form of the same structures (what the host
  protocol carries, and what the catalog's element list is built from), with a `node --test` file beside it.
- 🆕 Contract-only cases in `shared_tests`: identifier grammar, size bounds, version negotiation, the operation status
  state machine.

Measurable outcomes (for SCs):
- Every JSON example in the addendum (the element of §3.3, the state of §4.2, both action requests of §4.3, the
  change list of §4.4, the control element of §7) validates against the wire schema; a variant of each with an
  unknown type, an oversize string or an unlisted action is rejected with the named error.
- The eight element types, ten actions, ten capabilities, six events, five statuses and ten error codes exist by name
  in both the C++ header and the wire schema; a test enumerates both and compares.
- The header compiles on its own with MSVC, and a test proves it
  includes nothing from `pluginterfaces/`, `public.sdk/` or `vstgui/`.
- The identifier grammar accepts the eight good examples and rejects an empty segment, an over-length identifier and
  a pointer-like or coordinate-like segment; the rules a machine cannot check (class names, widget hierarchy) are a
  review checklist in the specification.
- The specification states the atomicity of `set_presentation_state` and the reset route, and lists for Profundum
  which actions truly require GUI control (R11).
- The ODR search for every new type name is recorded.

Does NOT: choose the VST3 transport, touch a plugin, or implement any presentation behaviour.

### Phase 3: VST3 Integration Proof of Concept and Contract v1 Freeze

**Status: ✅ COMPLETE (PENDING-CI: 2 item(s)) (2026-12-17)** — see specs/krate-demo-phase3/compliance.md

**Spec:** `krate-demo-phase3`

The addendum's Phase B and its mandatory proof of concept. It must establish how a custom plugin interface can be
exposed by the edit controller and discovered and invoked by the host; how requests are communicated safely between
host and plugin; and how presentation operations are dispatched to the plugin's UI thread without blocking or
interfering with audio processing. It must also validate asynchronous operation completion, state reporting, and
behaviour across editor creation, destruction and recreation. It uses a minimal plugin exposing a small
representative set of operations: tab selection, popup control and highlighting. Its purpose is to find VST3-specific
constraints or lifecycle complications before the public C++ contract is committed and rolled out. The public API
stays transport-independent, so the findings inform the implementation without coupling the contract to one VST3
communication mechanism. Deliverable: **a working VST3 host / plugin proof of concept.**

Components:
- 🆕 `apps/krate-demo/fixture-plugin/`: a minimal VST3 plugin with a VSTGUI editor (two tabs, one popup, one
  highlightable control, one or two parameters), outside `plugins/` (D10).
- 🆕 The transport candidates, each tried against the same checks (add. §9: "a custom VST3 interface or another
  supported VST3 communication mechanism"): a custom interface on the edit controller found through
  `queryInterface`; messages through `IMessage` / `IConnectionPoint`; a custom interface on the plug view. The
  evaluation takes account of the distinction between the edit controller, the component and the plug view.
- 🆕 `plugins/shared/src/presentation/vst3/`: the plugin-side transport adapter for the chosen mechanism, and the
  host-side adapter in the spike host. If the transport needs it, the host uses a small adapter to translate the
  public contract into the VST3 mechanism (add. §9); the contract header gains no VST3 include.
- 🆕 Popup and capture probe: whether a native option menu opened from code blocks the UI thread until it closes;
  whether the in-frame menu (`setupGenericOptionMenu`, `iplatformframe.h:87`) avoids that on Windows; whether a window
  capture shows a popup, a tooltip and a highlight (D7).
- 🔶 `presentation_contract.h` and `presentation-api.md` revised with the findings and frozen as **contract v1**.
- 🆕 Probe entries for each finding, including every VST3-specific constraint.

Measurable outcomes (for SCs), the addendum's Phase B list:
- The supported VST3 mechanisms for exposing the custom interface are investigated; the chosen one and each rejected
  one are recorded with the reason.
- A minimal host / plugin communication proof of concept works: the host discovers the interface on the fixture,
  reads the API version, and gets a clean "not supported" from a plugin without it (unmodified Profundum).
- Edit-controller and plug-view lifecycle behaviour is verified: a request before editor creation fails with the
  editor-unavailable error; requests after creation work; requests during editor destruction cause no crash
  (AddressSanitizer build, RelWithDebInfo); recreation leaves no stale operation state; plugin shutdown cancels or
  resolves pending operations.
- UI-thread dispatch is verified: every GUI mutation in the fixture asserts the UI thread, including when the request
  entered the host on another thread.
- Asynchronous completion and error handling are verified: an operation the fixture delays reports `accepted` or
  `pending` first and `completed` only after the state is applied; the failure, timeout and cancellation paths each
  have a case; the state the plugin reports equals the state of the actual views.
- No presentation operation blocks audio processing: with 1,000 operations issued during a run, no `process()` call
  exceeds its baseline duration bar, and the fixture's processor shares no lock with the presentation code.
- The three representative operations work end to end from the host: tab selection, popup open and close, highlight
  and clear.
- The frozen contract v1 header still includes no VST3 or VSTGUI header.

Does NOT: implement the contract in Profundum, or build the shared helper base class.

## Part B — The Demo File and the Deterministic Core

The plan's Milestone 2, and the centre of ruling S1: the input format. Exit criteria of the part: **the same file
produces a repeatable, valid recording** (plan §21), and an LLM outside the application can write such a file from
the authoring pack (S1).

### Phase 4: Scaffold, Project Format, Manifest and CI

**Status: ✅ COMPLETE (PENDING-CI: 1 item(s)) (2026-12-17)** — see specs/krate-demo-phase4/compliance.md

**Spec:** `krate-demo-phase4`

The Project manager (plan §4, §16), the CLI shell (plan §15: "A command-line interface is sufficient for the first
prototype"), and the lane every later orchestrator phase is proven in.

Components:
- 🆕 `apps/krate-demo/` TypeScript package (eslint, `tsc`, vitest, as in `apps/krate-manager`), with one adapter
  interface per component the application keeps: `MetadataProvider`, `DemoFileValidator`, `ExecutionEngine`,
  `HostAdapter`, `PresentationAdapter`, `CaptureController`, `NarrationImporter`, `VideoCompositor`, `ProjectManager`,
  `AuthoringPackExporter`. The plan's documentation ingester and LLM planner get no interface (S1, S3).
- 🆕 The project layout and the manifest `project.json`. A project retains, each as a named artifact kind (plan §16,
  as the rulings leave it): the demo file as supplied (the plan's "generated plan", which also holds the narration
  text); the plugin metadata snapshot; the plugin version / build identity; the validation report (it records the
  hash of the file it passed, which stands for the plan's "approved execution plan": S4); the execution logs; the raw
  screen recording; the raw plugin audio; the supplied voiceover audio; the fitted narration track; the captions /
  subtitles; the video assembly configuration; the final rendered video. Two of the plan's kinds the application
  never sees, the source manual or manual URL and the LLM prompts and model identifiers; they are recorded only as
  the demo file declares them in its optional `provenance` block. One kind is gone: the parsed documentation (S3).
- 🆕 Hashes and version identifiers per artifact, plus the inputs each artifact was made from, so an output traces to
  the exact demo file, plugin build and metadata used to create it, and to the manual and the model when the file
  declares them.
- 🆕 Staleness model: an artifact is stale when an input hash changed. It encodes the plan §15 rule: changing
  narration does not require rerunning the plugin, and changing a single demonstration segment does not necessarily
  require regenerating everything.
- 🆕 The `krate-demo` command with one subcommand per workflow step the application owns, each a stub until its
  phase: `init` (select a plugin), `export-pack`, `validate`, `run`, `narration-script`, `import-voice`, `preview`,
  `export`, and `status`. The plan's steps 2 to 5 (provide the manual, choose a demonstration type and approximate
  duration, generate a draft plan, review / edit) happen outside the application (S1, S3).
- 🆕 `apps/krate-demo/contracts/` with a schema for the manifest, and runtime schema validation (the library is
  chosen in the plan stage).
- 🆕 A check that no orchestrator source file outside tests, fixtures and examples contains a plugin's name
  (plan §5.1: no Profundum-specific assumption is hard-coded into the general pipeline).
- 🆕 The "no AI inside" check (S1), run in the orchestrator lane and in CI: it fails when `package.json` gains a
  model, speech or MCP dependency, and when a source file opens a network connection other than the recorder's local
  control connection.
- 🆕 `.github/workflows/demo-ci.yml`, path-filtered to `apps/krate-demo/**`: lint, type check and unit tests on
  Windows.
- 🆕 Secrets policy: the only secret the application can need is a recorder control password; it comes from the
  environment, and a project file never stores one.

Measurable outcomes (for SCs):
- `krate-demo init` writes the layout; the manifest round-trips; each of the twelve artifact kinds can be recorded
  and an unknown kind is rejected.
- Changing one byte of any recorded artifact makes `status` name it; the staleness cases are a table of tests
  (narration text or a voice file changed: narration track, subtitles, assembly and final video stale, recording not
  stale; one segment's actions changed: that segment's recording stale, other segments' recordings not; metadata
  snapshot changed: the validation report stale).
- The plugin-name check passes on the tree and fails on a planted `profundum` literal in general code.
- The "no AI inside" check passes on the tree, fails on a planted dependency and fails on a planted outbound call.
- PENDING-CI: `demo-ci.yml` green on Windows.

Does NOT: talk to a host, validate a demo file, record or render anything.

### Phase 5: Demo Host v1 and the Host Control Protocol

**Status: ✅ COMPLETE (PENDING-CI: 3 item(s)) (2026-12-18)** — see specs/krate-demo-phase5/compliance.md

**Spec:** `krate-demo-phase5`

The VST host adapter (plan §4, §7.2 to §7.6): "Load plugin, set parameters, send MIDI, manage state". The spike is
rewritten test-first as the product host. Windows only (Q3).

Components:
- 🆕 `apps/krate-demo/host/` (C++20, target `krate_demo_host`): loads a plugin module from an explicit path, creates
  and connects component and controller, opens the real editor in a real window, runs the process loop.
- 🆕 `PluginControl` over the protocol (plan §7.2, illustrative there): `setParameter(semanticParameterId,
  normalizedValue, {rampDurationMs})`, `getParameter(semanticParameterId)`, `loadPreset(presetId)`,
  `resetToKnownState()`. The host adapter translates semantic IDs into actual VST parameter IDs and uses the correct
  host / plugin communication mechanism; nothing above the adapter sees a VST parameter ID.
- 🆕 Transitions (plan §7.4): set a parameter immediately; ramp from the current value to a target over N
  milliseconds; hold a value for a duration; sweep a parameter back and forth; change several parameters together.
  The host reports the requested automation duration separately from any plugin-internal smoothing or display lag.
- 🆕 The sample-clock schedule (D3): timestamped parameter points and MIDI events uploaded by the engine and applied
  inside `process()`; the same values mirrored to the edit controller on the UI thread.
- 🆕 Deterministic MIDI input (plan §7.5). Required initial actions: note on; note off; chord; sequence of
  timestamped events; velocity; channel where relevant; note duration; silence / wait. The event shape is the plan's
  `MidiEvent` (`timeMs`, `type` of `noteOn` / `noteOff` / `controlChange` / `pitchBend`, optional `channel`, `note`,
  `velocity`, `controller`, `value`). The host declares which types it supports; `controlChange` and `pitchBend` are
  declared unsupported until Phase 25. A deterministic MIDI timeline only: nothing relies on a person playing a
  keyboard during an automated recording.
- 🆕 Audio (plan §7.6, D4): a device-free process loop paced in real time at a configured sample rate, block size and
  channel layout; the plugin output written to a WAV.
- 🆕 `IComponentHandler` in the host: edits the plugin originates (`beginEdit`, `performEdit`, `endEdit`,
  `restartComponent`) are handled, logged and forwarded to the processor.
- 🆕 Host-level presentation operations, the first rung of the plan §8 order: focus the plugin window; set the window
  size and a known UI scale (the content scale interface, and the editor's own five zoom steps without disturbing the
  user's remembered zoom); report the editor size; "theme" reported as unsupported. Preset loading is here too, as a
  host action through `PresetFile`.
- 🆕 State: capture and re-apply a state blob, used for the known initial state and for segment entry states.
- 🆕 The host control protocol: versioned JSON-RPC over stdio (Q2) with requests, responses and notifications
  (lifecycle, action log, errors); a `list-parameters` request returning every parameter's ID, title, units, step
  count, default, flags and the value strings of discrete steps; the TypeScript `HostAdapter` client.
- 🆕 Host / plugin lifecycle logs; crash and hang detection (child exit, heartbeat); a panic path that releases all
  notes.
- 🆕 `krate_demo_host_tests` (against the fixture plugin, and integration cases against a built Profundum), run
  through `tools/run-gate.js`.
- 🔶 Root `CMakeLists.txt` gains `apps/krate-demo/host` and `apps/krate-demo/fixture-plugin` behind an option;
  `tools/run-clang-tidy.ps1` gains a `demo-host` target; `demo-ci.yml` gains the native build.

Measurable outcomes (for SCs), the plan's §19.1 and §19.2:
- Plugin control: the target plugin loads; every automatable parameter is set through the host adapter; readback is
  verified where possible; the UI reflects host-originated changes; custom-drawn controls are tested; discrete and
  continuous parameters are tested; parameter ramps are tested (points monotonic, end value exact, duration within
  one block); preset loading and state reset are tested (the state after reset equals the captured known state).
- MIDI: note-on / note-off correctness; chords (same sample position); timestamped sequences; velocity; no stuck
  notes after abort or failure; timing consistency (two runs deliver every event at identical sample positions).
- Two runs of one schedule produce WAVs that null to at most -80 dB (a tolerance; never a bit-exact digest of float
  samples).
- Controller calls happen only on the UI thread (asserted); the process loop never waits on the protocol.
- The WAV has the configured sample rate and channel layout; the loop's pacing error stays inside a stated bound.
- Killing the host mid-run leaves a failed-run record with its logs; the orchestrator survives.
- `list-parameters` on Profundum returns every parameter the controller exports, hidden ones flagged.
- Zero warnings; clang-tidy clean on the changed files.

Does NOT: speak the Presentation API (Phase 12), record video (Phase 9), or validate demo files (Phase 7).

### Phase 6: Plugin Metadata Catalog

**Status: ✅ COMPLETE (PENDING-CI: 1 item(s)) (2026-12-18)** — see specs/krate-demo-phase6/compliance.md

**Spec:** `krate-demo-phase6`

The Plugin metadata provider (plan §4, §6). Krate Audio controls its plugin source and shared framework, so the
system exposes machine-readable metadata instead of asking an LLM to infer the plugin's structure from screenshots.
It is a reusable format shared by the plugins. First item of Milestone 3: "Define initial plugin metadata." Under S1
the metadata has two readers: the validator, and the file's author through the authoring pack.

Components:
- 🆕 `contracts/plugin-metadata.schema.json`, covering the plan's five shapes:
  - `DemoParameter` (plan §6.1): `id` (stable semantic ID), `name`, `description`, `page`, `section`,
    `normalizedRange` (usually `[0, 1]`), `defaultNormalizedValue`, `displayUnit`, `displayFormat`, `isAutomatable`,
    `isReadOnly`, `relatedParameterIds`, `documentationSectionIds`. The parameter type is explicit: discrete, boolean,
    enumerated or continuous. An enumerated parameter lists its allowed values with their semantic names; it is never
    an arbitrary floating-point value. Read-only / output parameters are identified so the author does not try to
    set them.
  - `DemoPage` (plan §6.2): `id`, `name`, `description`, `parameterIds`, `documentationSectionIds`. It lets the
    author group controls into meaningful walkthrough sections.
  - `DemoFeature` (plan §6.3): `id`, `name`, `description`, `relatedParameterIds`, `relatedPageIds`,
    `documentationSectionIds`, `demonstrationHints`. For features that are concepts or interactions, not single
    parameters.
  - `DemoPreset` (plan §6.4): `id`, `name`, `description`, `tags`, `useCases` (the preset's intended demonstration
    use).
  - `DemoScenarioHint` (plan §6.5): `id`, `title`, `description`, `relatedFeatureIds`, `requiredParameterIds`,
    `suggestedMidiPatternId`. Hints, not mandatory fixed scripts: the author stays able to create new demonstrations
    from the documented feature set.
- 🆕 `documentationSectionIds` under S3: optional manual anchors written by the sidecar's author (for example the
  anchor of the manual section that describes a parameter), so the LLM can connect a catalog entry to the manual it
  is reading. Nothing in the application resolves them.
- 🆕 The generator (Q4, D8): joins the host's `list-parameters` dump (authoritative for the VST parameter ID, range
  and steps, default, units, flags and value names) with the sidecar `plugins/<plugin>/demo/metadata.json` (semantic
  IDs, descriptions, page and section, relations, features, preset notes, scenario hints) into
  `metadata/plugin-metadata.json`, stamped with the plugin version and build identity.
- 🆕 Two views: the adapter view (semantic ID ↔ VST parameter ID) and the authoring view, which contains no VST
  parameter ID, no index and no geometry.
- 🆕 The Profundum sidecar: every non-hidden parameter; the pages MAIN and ADVANCED and the tabs SECTIONS,
  MODULATION and SETTINGS as `DemoPage` entries; features taken from the manual's structure, written by a person;
  the 73 factory presets by category; scenario hints.
- 🆕 `apps/krate-demo/patterns/`: named MIDI patterns a hint or a demo file can reference.
- 🆕 A drift check: a test fails when the running plugin and its sidecar disagree (a parameter or preset added,
  removed or renamed).

Measurable outcomes (for SCs):
- Every non-hidden Profundum parameter has exactly one semantic ID; IDs are unique and match the ID grammar; the
  hidden IDs 4 to 7 are absent from the authoring view; parameter 1001 is marked not automatable (Q15).
- The authoring view validates against a schema that has no field for a VST parameter ID, an index, or a coordinate,
  and a test proves a document carrying one is rejected (plan §6.6: no screen-coordinate metadata).
- Every enumerated parameter lists its values by name, taken from the plugin's own value strings.
- Display unit and format are present for narration and context; no consumer has to compute a raw host value.
- The preset list equals the `.vstpreset` files in `plugins/profundum/resources/presets/` (73 today), each ID
  resolving to one file.
- A catalog with zero scenario hints is valid.
- Regenerating after a plugin change prints what changed; the snapshot carries the plugin version and bundle hash.
- No plugin source file changes in this phase.

Does NOT: read the manual (S3), export the authoring pack (Phase 8), or describe presentation elements (Phase 11).

### Phase 7: The Demo File Format — Schema, Timeline Semantics and the Validator

**Status: ✅ COMPLETE (PENDING-CI: 1 item(s)) (2026-12-18)** — see specs/krate-demo-phase7/compliance.md

**Spec:** `krate-demo-phase7`

Plan §10, §10.1, §11 and §12.1; the addendum's plan integration (add. §10.1); rulings S1, S2 and S4. The plan:
"Define a small execution-plan schema" (Milestone 2); "The exact schema should be designed and versioned during
implementation planning"; and "Never execute raw LLM output directly." This phase delivers what S1 asks for: a
specification of the input format good enough that an LLM can write the file.

Components:
- 🆕 `contracts/demo-file.schema.json`, version 1. One file, `demo.json` (D11):
  - Top level (the plan's `DemoPlan`): `schemaVersion`, `pluginId`, `pluginVersion`, `title`, `targetDurationMs`,
    `segments`, `narration`; optional `demoType`, `shots`, `provenance`.
  - `segments[]` (the plan's `DemoSegment`): `id`, `title`, `purpose`, `documentationReferences`, `startTimeMs`,
    `actions`, `narrationSegmentId`; optional `featureIds`.
  - `actions[]` (the plan's `DemoAction` types): `set_parameter` (`parameterId`, `value`, `rampDurationMs`); `wait`
    (`durationMs`); `midi` (`events`); `load_preset` (`presetId`); `select_page` (`pageId`); `presentation`
    (`action`, `elementId`, `arguments`; the main plan's `args` is the same field); `capture_marker` (`marker`).
  - The transition forms of plan §7.4 (hold, sweep, several parameters together) and the higher-level MIDI forms
    (the addendum's `play_note` with `note`, `velocity`, `durationMs`; chord; sequence; a named pattern), each
    normalised by the compiler to parameter points and timestamped `MidiEvent`s.
  - One vocabulary: the addendum's example writes `"type": "parameter"`, the main plan `set_parameter`. Version 1
    picks one canonical name per action and either normalises or rejects the other spelling, and documents which.
  - `narration[]` (plan §12.1): each narration segment has a stable segment ID, the text to be spoken, the related
    demo segment ID, an intended start / end or approximate duration, pronunciation hints for unusual names and
    terms, and optional delivery notes (pause, emphasis, tone). The plan's shape (`NarrationSegment`): `id`,
    `demoSegmentId`, `text`, `estimatedDurationMs`, `pronunciationHints`, `deliveryNotes`. Under S2 the hints and
    notes are for whoever records the voice; the application carries them and does not interpret them. Plus two
    optional fields for plan §5.3 and §9.5: `references` (the manual sections or catalog entries a statement rests
    on, which is the trace from a claim back to the documentation) and `needsReview` (the author's flag on an
    uncertain claim, with a reason).
  - `shots[]`, optional (plan §9.2, the shot / visual plan): what should be visible during each segment. Carried and
    shown in reports; version 1 does not execute it.
  - `provenance`, optional: the manual URL or hash the author worked from, the model that wrote the file, a note on
    the request. Recorded in the manifest; never interpreted.
- 🆕 `apps/krate-demo/authoring/FORMAT.md`, the format specification, written for an LLM author. It gives every
  field with its type, meaning, whether it is required, its allowed values, and where the valid names come from (the
  catalog); every action with a worked example; the timeline chapter; every rule the validator enforces, with its
  rule ID; and what a validation report looks like and how to act on it. It is complete on its own: nothing in it
  refers the reader to source code. A test keeps it in step with the schema: every schema property is documented,
  and every documented property exists.
- 🆕 The timeline chapter of `FORMAT.md`, which defines precisely (plan §10.1): whether action timestamps are
  relative to segment start or video start (proposed D5: segment start; the plan allows relative timing within
  segments or an explicit global timeline, and demands one model applied consistently); whether actions execute
  sequentially or concurrently; how ramps overlap; how MIDI events are scheduled; how waits and settling time work;
  how failed actions affect the rest of the run; how capture markers map to narration and editing. And the four
  timing classes of presentation actions (add. §10.1): actions that must complete before the next action; actions
  that can execute concurrently; actions with a fixed scheduled time; actions that can be delayed until a visual
  transition completes (the host waits for a tab selection to complete before recording a close-up of the newly
  selected page). Presentation actions sit on the same overall timeline as parameter changes, MIDI events, narration
  markers and recording markers.
- 🆕 The validator. It checks (plan §11): schema version and structure; plugin identity / version compatibility;
  parameter IDs exist; parameters are writable / automatable (Q15); values are in range; enumerated values are valid;
  preset IDs exist; page IDs exist; action types are supported by the selected host adapter; MIDI events are valid;
  notes are eventually released; timelines are valid and not unintentionally contradictory; durations are within
  configured limits; required audio / capture conditions are met; narration segment references exist; and the plan's
  last check, "claims in narration have documentation or metadata support, or are explicitly flagged for review", in
  the form S3 leaves possible: every `references` entry that names a catalog entry resolves, and the report lists
  every `needsReview` flag and every narration segment that carries no reference. And from the addendum: every
  referenced element identifier and action is validated against the discovered presentation schema before execution
  (rule defined here, fed with real schemas from Phase 12).
- 🆕 The machine-checkable planner constraints of plan §9.5 as validator rules: only declared parameter IDs and
  action types; no unsupported controls or features; ranges and discrete values respected; no contradictory parameter
  instructions; sensible action durations and waits; MIDI note-offs sent; no sustained notes left active; no excess
  of simultaneous changes that makes cause and effect unclear (a configured limit).
- 🆕 Demonstration-quality warnings (plan §9.3; plan §19.3 "demo actions actually demonstrate the stated feature"),
  static and never blocking: a segment that names a feature changes at least one of that feature's related
  parameters and sounds notes around the change; a parameter change with no note sounding near it is reported.
- 🆕 The validation report, worded so an LLM can act on it (plan §11: "actionable errors that can be fed back to the
  planner for correction"): each finding has a rule ID, the JSON path, the offending value, the allowed values or
  range, and a fix hint. A plain-text rendering can be pasted back to the model as it is. The report is the
  `validation-report.json` artifact and records the hash of the file it judged, the metadata snapshot and the plugin
  build.
- 🆕 The gate (S4): `run` validates the exact bytes it is about to replay and refuses a file with an error. There is
  no approval step and no approval record; the plan's "human approval step before execution" is removed by S4.
- 🆕 The schedule compiler: validated file → the host schedule in samples.

Measurable outcomes (for SCs):
- Each of the sixteen checks of plan §11 (the sixteenth in its S3 form) has an accepting and a rejecting fixture, and
  so has each §9.5 rule above.
- A hand-written Profundum demo file validates; each mutated copy is rejected with the expected rule ID.
- The engine's entry point takes a validation result bound to the file's hash; a test proves that a file edited
  after validation, or never validated, cannot be replayed.
- Each of the seven timeline points has a test that fails under the other reading.
- Every error in the fixture set carries path, value, allowed set and fix hint; the plain-text rendering of each
  fixture's report is pinned.
- A wrong `schemaVersion` and an incompatible plugin version are each rejected by name.
- Every action shape printed in the plan (§10) and in the addendum (§10.1) is either accepted in its canonical form
  or rejected with a message naming the canonical form.
- `FORMAT.md` and the schema agree (the test above), and every example in `FORMAT.md` validates.
- A file with `needsReview` flags validates, and its report lists each flag with its reason.

Does NOT: execute anything, export the pack (Phase 8), or judge whether a claim is true.

### Phase 8: Authoring Pack and the External-LLM Trial

**Status: ✅ COMPLETE (PENDING-CI: 1 item(s)) (2026-12-18)** — see specs/krate-demo-phase8/compliance.md

**Spec:** `krate-demo-phase8`

Ruling S1: "All we need is a good specification of the input format and then an LLM can generate this." The
specification cannot by itself name a plugin's valid parameters, values, presets and elements; the pack adds them.
This phase is what remains, on the application's side, of the plan's LLM planner (plan §9), of the second half of
Milestone 3 and of Milestone 4, and it tests the assumption S1 rests on before the engine is built.

Components:
- 🆕 `krate-demo export-pack <plugin>`, which writes the directory the user hands to an LLM (D12):
  - `FORMAT.md` and `demo-file.schema.json` (Phase 7);
  - `catalog.json`, the plugin's valid names: plugin identity and version; every parameter a file may set, with its
    semantic ID, name, description, page, section, type, normalized range, default, display unit and format,
    enumerated values by name, the automatable and read-only flags and its related parameters; the pages; the
    features with their related parameters and demonstration hints; the presets with tags and intended use; the
    scenario hints; the named MIDI patterns; the action types the host supports; the configured limits (durations,
    simultaneous changes); and, from Phase 12 on, the presentation elements with the actions each supports. No VST
    parameter ID, no index, no geometry;
  - `AUTHORING.md`, the authoring guide (next item);
  - `examples/`: at least one complete, validated demo file for the plugin, and one small file per action type.
- 🆕 `AUTHORING.md`, which carries the plan's guidance for whoever plans a demonstration, addressed to the author:
  - what the author is given (plan §9.1): plugin identity and version, parameter metadata, page / section metadata,
    available presets, and available execution actions and capabilities come from the pack; the manual comes from
    the user (S3), so parsed manual sections and extracted features and concepts are the author's own reading of it;
    the target video type, the approximate duration and optional editorial preferences (audience, tone, depth,
    musical style) come from the user's request;
  - what the author produces (plan §9.2): one file holding the execution plan (machine-readable actions and timing)
    and the narration script (human-readable voiceover with segment references), linked segment by segment, and
    optionally the shot / visual plan;
  - demonstration quality (plan §9.3): explaining a feature is not the same as demonstrating it. The plan's worked
    example, a stable sub oscillator: play a suitable low note; establish a baseline sound; change the relevant
    synthesis parameter(s); let the listener hear the difference; explain what remained stable and why it matters;
    optionally compare before and after. Select musical material that makes the feature audible; never demonstrate a
    feature with an unsuitable note or sequence;
  - the eleven planner constraints of plan §9.5, each marked "the validator enforces this" or "your responsibility":
    use only declared parameter IDs and action types; avoid unsupported controls or features; respect parameter
    ranges and discrete values; avoid contradictory parameter instructions; provide sensible action durations and
    waits; ensure MIDI note-offs are sent; avoid leaving sustained notes active; avoid excessive simultaneous changes
    that make cause and effect unclear; generate narration that matches the actual sequence; cite or internally
    reference documentation evidence for factual claims; flag uncertain claims for human review;
  - grounding (plan §5.3): distinguish facts explicitly stated in the manual, facts supplied by plugin metadata,
    reasonable demonstration suggestions, and claims supported by neither; never invent parameter behaviour,
    signal-flow details, technical specifications or product claims; put the source in `references` and set
    `needsReview` on anything uncertain;
  - demo types (plan §9.4): a structure template for the short feature walkthrough (Q8); the six other types are
    named as not yet templated (Phase 22);
  - how to read a validation report and return a corrected file.
- 🆕 The pack is generated from the running plugin and the sidecar and stamped with the plugin version and build. A
  file written against a stale pack is caught at validation (plugin version, unknown names).
- 🆕 The trial, which the user runs: an LLM of the user's choice, given only the pack and the Profundum manual, is
  asked for one short feature walkthrough. Recorded under `specs/krate-demo/trials/`: the model; how the pack and the
  manual were supplied; the pack's size in tokens (R18, R19); every rule the first attempt broke; the number of
  validate-and-paste-back rounds until the file validates (R21); and the user's judgement of the result. What the
  trial teaches goes back into `FORMAT.md`, `AUTHORING.md` and the validator's fix hints before the phase closes.

Measurable outcomes (for SCs):
- `export-pack profundum` writes every part; `catalog.json` validates against its schema, which has no field for a
  VST parameter ID, an index or a coordinate; every example validates against the same plugin build.
- Completeness: every name a valid Profundum file can use is in `catalog.json`. The check derives the list from the
  validator's own lookup tables, so the pack and the validator cannot drift apart.
- `AUTHORING.md` contains each of the eleven constraints and says who enforces it; a test compares its "the
  validator enforces this" list with the validator's rule IDs.
- Milestone 3 exit, as the rulings leave it: the pack and the manual give an author sufficient grounded context to
  describe the plugin and identify demonstrable features (the user's judgement after the trial, recorded as such).
- Milestone 4 exit, as the rulings leave it: an LLM produces a valid, useful short demonstration file without
  inventing controls or unsupported behaviour. Evidence: the trial's final file validates; the invented IDs of each
  round are counted and none survives validation; the user judges the file useful (recorded as a judgement).
- The trial's file validates within five paste-back rounds. More than five is treated as a defect of the
  specification or the catalog and fixed before the phase closes.
- The application made no model call at any point: the "no AI inside" check of Phase 4 is green.

Does NOT: call a model (the user runs the LLM), replay anything, or list presentation elements before Phase 12
supplies them.

Needs from the user: the trial, with an LLM of their choice, and their judgement of the file it produced.

### Phase 9: Capture Controller

**Status: ✅ COMPLETE (PENDING-CI: 1 item(s)) (2026-12-19)** — see specs/krate-demo-phase9/compliance.md

**Spec:** `krate-demo-phase9`

Plan §13 and §7.6. "Record plugin video and audio."

Components:
- 🆕 `CaptureController` and its first recorder implementation: FFmpeg ddagrab, by the Phase 1 ruling on Q12
  (2026-12-14, `specs/krate-demo-phase1/spec.md` Q12): OBS Studio is not used. It covers the plan §13.2 list as far as
  it applies to ddagrab: window capture; programmatic start / stop; recording status and error detection; consistent
  resolution and frame rate (OBS's scene / profile configuration does not apply). The audio is the host WAV (D4), not
  recorder audio. Resolution (for example 1920×1080 or 2560×1440) and frame rate are configuration.
- 🆕 Left open for Phase 9 by the Q12 ruling (Phase 1 lane L3c, P1-15): crop to the editor's client rectangle (2 of
  4036 frames dropped, inside the 0.1 % bar, but popups past the editor's edge are cut off) or the whole monitor (72
  frames dropped); and how the controller finds and keeps the window's screen rectangle (L3c finds it by title,
  outside the host protocol; a moved window breaks it).
- 🆕 What is captured (plan §13.1): the real plugin window; real plugin UI updates; real plugin audio (the host WAV,
  D4); optionally the host window, only if useful; optionally system audio, only when deliberately required. The
  recording excludes irrelevant desktop clutter and notifications.
- 🆕 Sync slate (D6): the host shows a pre-roll marker at a known sample time; the controller measures the capture
  latency of each run and writes it to the execution log for the compositor.
- 🆕 The recorder verifies (plan §13.3): recording actually started; the correct window / source is captured; audio is
  present; recording completed successfully; the output file exists and is readable; the capture duration is
  plausible.
- 🆕 Failure path: if the host or plugin crashes, logs are preserved and the run is marked failed, never a silently
  broken output.
- 🆕 Capture markers stored with both the video timestamp and the sample time.

Measurable outcomes (for SCs), the capture half of plan §19.4:
- The correct plugin window is captured (a known host-drawn slate is found in the first frames).
- Audio is present and not clipped (peak below full scale; level above the floor while notes sound).
- Each of the six verifications has a passing case and an injected-failure case that is caught.
- The file's resolution and frame rate equal the configuration; the dropped-frame ratio is under a stated bar.
- After latency correction the audio / video offset is at most one frame across repeated runs.
- A killed host leaves a failed-run record and preserved logs.
- Repeated runs produce structurally valid outputs.

Does NOT: assemble or narrate.

Needs from the user: a real desktop session for the recorder cases.

### Phase 10: Execution Engine, Observability and Recovery

**Status: ✅ COMPLETE (PENDING-CI: 1 item(s)) (2026-12-25)** — see specs/krate-demo-phase10/compliance.md

**Spec:** `krate-demo-phase10`

The Demo execution engine (plan §4, §18): "Execute validated actions deterministically." Closes Milestone 2:
implement parameter changes, ramps, waits and MIDI; add action logging and cleanup; run a hand-authored demonstration
repeatedly. Under S1 this is the replay the user asked for: the application reads the file and replays it in the
host.

Components:
- 🆕 Phase 9 carrier (Phase 9 plan §14 A-5, Q8): the engine names the paths it passes to the capture controller for
  each take's capture record and take log, and `execution-log.json` embeds the capture record by `$ref` to
  `urn:krate-demo:capture-record:v1`.
- 🆕 The engine: takes a validated demo file (the validation result bound to the file's hash, Phase 7), compiles the
  schedule, drives the host and the capture controller, and owns wall-clock scheduling and synchronisation. Every
  run starts with the gate of Phase 7 on the exact bytes it will replay (S4).
- 🆕 Implemented (plan §18): structured logs for every action; action start / end timestamps; parameter values
  before and after changes where available; MIDI event logs; host / plugin lifecycle logs; capture start / stop
  status; audio / video asset validation; clear error categories; retry rules for safe operations; cleanup that
  releases all MIDI notes and stops capture; a known initial plugin state before each segment or run.
- 🆕 Modes (plan §18): dry-run validation (the gate and the schedule compiler, no host started); execute one
  segment; execute the complete file (the plan's "complete plan"); resume / retry where safe; re-run a segment from
  a known state; human pause / abort.
- 🆕 The invariant: a failed segment leaves no hanging notes, no uncontrolled audio and no plugin in an unknown state.
- 🆕 Segment entry states: the state at the start of each segment is captured, so a segment can be run alone.
- 🆕 Failed actions follow the rule the timeline chapter of `FORMAT.md` states (Phase 7), and the run report names
  the failed action by its path in the file, in the same finding form as a validation report.
- 🆕 Jobs: progress events, cancellation, crash recovery (R28).
- 🆕 `execution/execution-log.json`, and a hand-written Profundum reference demo file (parameter sets, ramps, waits,
  MIDI) kept as a fixture.

Measurable outcomes (for SCs):
- **Milestone 2 exit:** the reference file replayed five times produces a valid recording each time; the plugin
  audio of any two runs nulls to at most -80 dB; the logs are equal apart from timestamps.
- Each mode has a case: a dry run starts no host; one segment; the complete file; resume after an injected failure;
  re-running segment N from its entry state gives the same audio (same tolerance) as that segment in the full run;
  pause and abort from the CLI take effect within a stated time and run the cleanup.
- Failure injection per error category (host crash, capture failure, action timeout, failed precondition): the
  outcome is the specified one each time; no note is left sounding; capture is stopped; the run is marked failed.
- Every action in the file has a start and an end record; every `set_parameter` has before and after values.
- A file that fails validation starts no host and no recorder; a file changed after its last validation is validated
  again before anything else happens.
- The plan's determinism sentence holds: the system is deterministic enough to rerun a demonstration.

Does NOT: run presentation actions (Phase 12), or produce narration or video output beyond the raw recording.

## Part C — Presentation Control End to End

The addendum's Phases C and D. "The VST automation interface is not sufficient for fully automated plugin
demonstrations" (add. §1): it reaches parameters, presets, MIDI and plugin state, not the tabs, popups, panels,
tooltips and highlights a demonstration also needs. The Presentation API is not complete until it can be tested
independently of the video-generation system (add. §14), so every test in this part runs without a recorder or a
compositor. The API is separate from the VST parameter interface and still forms part of the overall
plugin-to-host integration contract; its design must support all Krate Audio plugins and stay independent of any
particular GUI framework or AI orchestration protocol (add. §1).

### Phase 11: Presentation API Reference Implementation (Profundum)

**Status: ✅ COMPLETE (PENDING-CI: 1 item(s)) (2026-12-25)** — see specs/krate-demo-phase11/compliance.md

**Spec:** `krate-demo-phase11`

The addendum's Phase C: implement the API in one representative Krate plugin. The implementation should cover tab
selection, popup control, panel expansion, presentation-state inspection, semantic highlighting and state-change
notifications. Deliverable: **a fully functional reference implementation.** Profundum is the plan's initial target;
it has pages, tabs, popups, tooltips and many controls, and no expandable panel and no scroll container (Reuse
Inventory), so panel expansion is implemented in Phase 13 (Q11) and here `expand`, `collapse` and `scroll_to` are
reported as unsupported.

Components:
- 🔶 Profundum's controller and editor implement contract v1 through the Phase 3 transport, inside
  `#if KRATE_PRESENTATION_API` blocks only (R-OPT); its processor is unchanged:
  - the schema: `tab` elements for the pages (MAIN, ADVANCED) and the tabs (SECTIONS, MODULATION, SETTINGS);
    `section` elements for the manual's named areas; one `control` element per visible parameter control, its
    `relatedParameters` holding the semantic parameter ID of the Phase 6 sidecar; `popup` elements for the option
    menus and the preset browser; `tooltip` elements; `region` elements; parent-child relations; the supported
    actions per element; a schema revision;
  - state inspection (complete or a subset), `perform_presentation_action`, `set_presentation_state`, the capability
    report, the six events, operation tracking with the five statuses, a reset to a predictable state, and state
    capture / restore.
- 🆕 The highlight renderer: a plugin-owned overlay in VSTGUI (no native code), drawn in the editor's
  design coordinates so it is correct at every zoom step and content scale; the named style `demo_focus`; optional
  duration; persistent highlights; several at once; clear one; clear all.
- 🆕 Popups and tooltips shown through the API are drawn inside the plugin frame (D7, per the Phase 3 finding).
- 🔶 Page and tab selection runs the editor's own selection path (the code a user's click reaches). It simulates no
  input, and it sets no parameter: the page and tab strips are session tags (plan §8).
  Note (Phase 13): on Seraphis, `select` on a drawer page changes only the page and does not open the drawer; `expand`
  does that (DS7 of `specs/krate-demo-phase13/spec.md`).
- 🆕 The schema is built from the live editor (the views that carry parameter tags) plus a small structured table
  for the elements that are not controls. Either source is allowed by the addendum (generated dynamically, or
  assembled from structured metadata maintained alongside the GUI); the requirement is that the schema reflects the
  actual capabilities of the running plugin (add. §13).
- 🆕 Test cases in `profundum_tests`, written against a first version of the conformance probe.

Measurable outcomes (for SCs), the addendum's test lists:
- Interface tests (add. §14.1): the host can discover the API version; the host can discover presentation
  capabilities; the host can retrieve the presentation schema; every exposed element has a stable semantic
  identifier; unsupported operations are reported correctly; invalid identifiers are rejected; schema revisions are
  detectable.
- Behaviour tests (add. §14.2): selecting a tab updates the visible page; opening and closing a popup works;
  highlights appear on the correct controls; highlights can be removed reliably; presentation state queries return
  the actual UI state; state notifications reflect successful changes; failed actions are reported accurately.
  (Expanding and collapsing panels, and scroll-to-element, are covered in Phase 13 and on the fixture.)
- Lifecycle tests (add. §14.3): requests made before editor creation fail predictably; requests made after editor
  creation work; requests during editor destruction do not cause crashes; editor recreation does not leave stale
  operation state; unsupported presentation operations are handled gracefully; plugin shutdown cancels or resolves
  pending operations safely.
- Audio and threading tests (add. §14.4): presentation operations never block the audio processing thread;
  presentation operations are dispatched to the correct UI thread; parameter automation continues to work while
  presentation operations are performed; presentation actions do not inadvertently change audio parameters (every
  parameter value is equal before and after a sweep of all actions); parameter changes continue to update the
  visible GUI correctly.
- A highlight's rect equals its control's rect at each of the five zoom steps.
- Nothing else moved: no parameter added; component state bytes and all 73 preset files unchanged
  (`checkPresetStatePaths` green); `process()` untouched (allocation probe and lint green); the editor baseline lint
  green; `tools/gen-screenshots.js profundum` output unchanged with no highlight active; pluginval strictness 5 exits
  0; zero warnings; clang-tidy clean.

Does NOT: integrate with the host protocol (Phase 12), touch another plugin, or extract a shared helper
(Phase 17).

Needs from the user: Profundum unloaded from every host before the build that installs it.

### Phase 12: Demo Host Presentation Integration

**Status: ✅ COMPLETE (PENDING-CI: 2 item(s)) (2026-12-25)** — see specs/krate-demo-phase12/compliance.md

**Spec:** `krate-demo-phase12`

The addendum's Phase D: add presentation API discovery to the host; implement the host-level presentation
operations; expose presentation tools through MCP; add presentation actions to the structured demo plan; add
asynchronous operation tracking; add presentation-state validation; integrate presentation operations with recording
and timeline execution. Deliverable: **the demo host can control plugin presentation without mouse coordinates.**
Ruling S1 removes the third item: no MCP server is built. The operations the addendum would have surfaced through MCP
stay, as operations of the demo host API.

Components:
- 🔶 Demo host process: discovers the plugin's Presentation API; caches the schema for the plugin session, keyed by
  the schema revision, and drops it on `schema_changed`; offers the five API operations as stable host-level
  operations; tracks asynchronous operations (identifier, status, timeout, cancellation); forwards the plugin's
  events as protocol notifications.
- 🔶 `PresentationAdapter` in the orchestrator: the plan §8 preference order in code; rungs 3 and 4 are not
  implemented and are refused by name.
- 🆕 The eight host-level presentation operations of add. §10, as demo host API operations, using the same semantic
  identifiers the plugin exposes. The engine and the validator call them; each is also a CLI command
  (`krate-demo presentation <operation>`) for tests and manual exploration. None is an MCP tool (S1; Q13 withdrawn).

  | Operation | Purpose |
  |---|---|
  | `get_presentation_schema` | Discover plugin presentation elements |
  | `get_presentation_state` | Inspect current presentation state |
  | `get_presentation_capabilities` | Discover supported operations |
  | `perform_presentation_action` | Execute a semantic presentation action |
  | `set_presentation_state` | Apply multiple presentation-state changes |
  | `wait_for_presentation_operation` | Wait for asynchronous completion |
  | `clear_all_highlights` | Remove temporary demonstration highlights |
  | `reset_presentation_state` | Restore a predictable presentation state |

  The demo host API exposes no raw GUI component identifiers, no screen coordinates and no framework-specific
  details (the addendum says this of the MCP layer; it holds for the layer that replaces it).
- 🔶 What a demo file can ask for (proposed; the spec stage confirms): the file's `presentation` action reaches
  `perform_presentation_action`; `clear_all_highlights` and `reset_presentation_state` are available as
  presentation actions that name no element; the other five serve the validator, the engine and the CLI.
  `FORMAT.md` gains a worked example per presentation action and the chapter on the four timing classes in full.
- 🔶 Demo file and validator: presentation actions sit beside parameter automation and MIDI in the file (the
  addendum's `show_filter_cutoff` example becomes a fixture); every referenced element identifier and action is
  validated against the discovered schema before execution. The discovered schema is stored in the project's
  metadata snapshot with its revision; a run compares the revision with the live plugin's and validates again when
  they differ.
- 🔶 Authoring pack (Phase 8): `export-pack` adds the presentation elements to `catalog.json`, each with its
  identifier, type, name, description, parent, supported actions and related parameters, taken from the discovered
  schema. This is how the addendum's rule is kept under S1: the author uses the discovered schema instead of
  inventing identifiers. No geometry is exported. The pack's complete example gains presentation actions.
- 🔶 Engine: the four timing classes executed; presentation-state validation after each action that must complete
  (the host does not assume success, it confirms by event or by query); the initial-state procedure before recording
  (add. §8.1): open the plugin editor; discover the presentation schema; query the current state; clear temporary
  highlights; close transient popups; select the required initial page; expand or collapse relevant panels; verify
  the resulting state. State capture before a demonstration and restoration afterwards where supported (add. §8.2).
- 🔶 Failure rules (add. §11): the host never silently ignores a failed presentation operation; a failed action that
  affects the visual correctness of a scene normally prevents that scene from being recorded; the error is surfaced
  in the run report in the finding form of a validation report (the action's path in the file, the element, the
  action, the contract's error code, a fix hint), so the user can paste it back to the file's author.

Measurable outcomes (for SCs):
- Demo host integration tests (add. §14.5): the host can discover and cache a plugin's presentation schema; the host
  can execute presentation actions through its API; the host waits for required presentation actions to complete;
  the host can combine presentation actions with VST parameter automation; the host can combine presentation actions
  with MIDI playback; the host can restore a predictable initial presentation state; the host can clear all
  temporary highlights; failed presentation actions are surfaced to the demo planner (under S1: to the user, in the
  pasteable finding form above); demo plans referencing nonexistent elements are rejected during validation.
- The acceptance criteria (add. §14.6). The initial implementation is accepted when: (1) at least one Krate plugin
  implements the complete initial Presentation API; (2) the demo host can discover the plugin's presentation schema;
  (3) the demo host can select tabs and pages without mouse coordinates; (4) the demo host can open and close
  popups; (5) the demo host can expand and collapse panels; (6) the demo host can highlight semantic controls;
  (7) the demo host can query presentation state; (8) presentation actions work alongside normal VST automation;
  (9) all presentation operations are safe with respect to audio and UI thread requirements; (10) the API has
  documented versioning, errors, lifecycle behaviour and conformance tests. This phase closes 2, 3, 4, 6, 7, 8 and 9
  on Profundum and proves 5 against the fixture only; 5 on a Krate plugin and 1 close in Phase 13; 10 closes in
  Phase 17. The compliance table says so in these words; it does not mark 1, 5 or 10 done here.
- No coordinate route exists: a source check over the host and the orchestrator finds no input-injection call, and
  no protocol message, demo-file field or catalog field can hold a coordinate (R13).
- Each of the eight operations works from the CLI against the fixture and against Profundum; an unknown element
  returns the contract's error.
- No MCP server exists: the tree has no MCP dependency and no MCP source file, and the "no AI inside" check of
  Phase 4 is green.
- `export-pack profundum` lists every element of the discovered schema with its supported actions; the completeness
  check of Phase 8 covers element identifiers and actions; a file that uses an element the catalog does not list is
  rejected with the rule ID and the list of valid elements.
- Against a plugin without the Presentation API the capability report is empty, the catalog lists no element, and a
  parameter-and-MIDI file still runs, using host and window operations only (plan §8).
- The eight initial-state steps run before every recording and the verified state is in the execution log.

Does NOT: build an MCP server (S1), or extract the shared SDK (Phase 17).

Needs from the user: a real desktop session for the recorded cases.

### Phase 13: Panel Coverage on a Second Krate Plugin (Seraphis)

**Status: ✅ COMPLETE (PENDING-CI: 2 item(s)) (2026-12-26)** — see specs/krate-demo-phase13/compliance.md

**Spec:** `krate-demo-phase13`

Closes the two acceptance criteria Profundum cannot: add. §14.6 item 5 on a product plugin, and item 1 as far as the
plugins' real elements allow. Seraphis (Q11) has a pull-up drawer with exactly two rects, collapsed and open
(`plugins/seraphis/src/ui/drawer_container.h`). No later phase before Phase 17 depends on this one; it can run any
time after Phase 12.

Components:
- 🔶 Seraphis implements contract v1 with its tabs, popups, controls, tooltips and regions, and a `panel` element for
  the drawer with `expand` and `collapse`.
- 🆕 The same test groups as Phase 11, in `seraphis_tests`.

Measurable outcomes (for SCs):
- Expanding and collapsing panels works (add. §14.2), from the demo host, on a Krate plugin; the state query reports
  the drawer's real state; completion is reported only after the drawer has reached its rect.
- add. §14.6 item 5 closed on Seraphis; item 1 closed for every element type the two plugins have. `scroll_to` on a
  product plugin stays open until a plugin with a scroll container implements the contract (Gradus in Phase 19 or
  Disrumpo in Phase 20), and is proven on the fixture until then. The compliance table states this.
- The same "nothing else moved" set as Phase 11, for Seraphis.

Does NOT: write Seraphis metadata or produce a Seraphis demonstration (Phase 18).

Needs from the user: Seraphis unloaded before the build that installs it.

## Part D — Voice and Video

The plan's Milestone 5 and the first-prototype acceptance, as rulings S2 and S4 leave them: the voice is supplied,
the application fits it, assembles the video and exports it.

### Phase 14: Narration Import and Timeline Fitting

**Status: ✅ COMPLETE (PENDING-CI: 1 item(s)) (2026-12-26)** — see specs/krate-demo-phase14/compliance.md

**Spec:** `krate-demo-phase14`

Plan §12.2 and §12.3; ruling S2. The plan: the voiceover can be generated by a different model or service, and the
production system must not depend on one specific TTS provider. Under S2 it depends on none: the narration text is
in the demo file, and the voice arrives as audio files, however the user made them. Of Milestone 5's first two
items, "integrate one TTS provider behind an adapter" is removed by S2 and "synchronise narration and capture" is
built here.

Components:
- 🆕 `krate-demo narration-script`: writes the narration of a validated file for whoever records the voice, as
  plain text and as JSON. Per narration segment: its ID, the text, the estimated duration, the pronunciation hints,
  the delivery notes, and the file name the importer expects.
- 🆕 `NarrationImporter` and `krate-demo import-voice`: one audio file per narration segment,
  `voice/<narrationSegmentId>.wav` (further input formats are decided in the plan stage). Each file is converted to
  the project's working format, measured (duration, leading and trailing silence, peak level) and stored as a
  separate audio asset with its measured duration, its source hash and the hash of the narration text it was
  recorded for.
- 🆕 The plan's seven adapter aspects (plan §12.2), as S2 leaves them: text input is the narration script above;
  output format is the importer's accepted input formats; result duration and metadata are measured at import;
  voice selection, language / accent and speech rate are choices of whoever records the voice, which the application
  neither makes nor stores; the optional pronunciation dictionary is the next item.
- 🆕 A per-plugin pronunciation list in the sidecar (`plugins/<plugin>/demo/metadata.json`): unusual names and terms
  with how to say them. It is exported in the authoring pack, so the author can copy entries into a segment's
  pronunciation hints, and printed with the narration script.
- 🆕 Synchronisation (plan §12.3). There are two sensible approaches; both are investigated, a robust one is
  selected, and the result is recorded: plan approximate narration timing first (the file's estimated durations),
  record, then fit the supplied speech into the timeline; or supply the speech first, measure the actual durations,
  then adjust the final timeline before recording (R24). Proposed: voice first whenever the voice files exist when
  `run` starts, estimates otherwise. Speech is never sped up or stretched excessively to fit a predetermined timeline
  (a stated bound; proposed default: no rate change at all); waits, pauses and demonstration duration are adjusted
  instead.
- 🆕 Regeneration without re-recording (R25, plan §15): changed or replaced narration is refitted using the gaps
  between segments and the capture markers the timeline chapter defines as safe to hold; a segment whose new
  narration cannot fit is marked for re-recording, never squeezed.
- 🆕 Missing and stale voice files: `status` names every narration segment with no voice file, and every voice file
  recorded for a text that has changed since. `preview` renders such a segment with subtitles and no voice; `export`
  refuses and names the segments.

Measurable outcomes (for SCs):
- The narration script of the reference file contains every segment's text, hints, notes and expected file name;
  its plain-text form is pinned.
- The stored duration of every narration asset equals the file's length within 10 ms.
- After fitting, no narration overlaps the next segment's narration, and no speech rate change exceeds the bound.
- Replacing one voice file refits that segment only; the recording's hashes do not change.
- Changing one narration text marks that segment's voice file stale and nothing else; a segment whose narration no
  longer fits is marked for re-recording.
- An export with a missing or stale voice file is refused by name; a preview of the same project renders.
- An unsupported or unreadable audio file is rejected by name at import.
- The comparison of the two synchronisation approaches on the Profundum reference file is recorded, and the
  selected one is the default.
- The engine and the compositor run unchanged against a fixture importer (the `NarrationImporter` interface is the
  only coupling), and the "no AI inside" check is green: no speech dependency exists.

Does NOT: generate speech (S2), mix audio or render video (Phase 15).

Needs from the user: the voice recordings for the reference demonstration, from any source.

### Phase 15: Video Assembly

**Status: ✅ COMPLETE (PENDING-CI: 1 item(s)) (2026-12-26)** — see specs/krate-demo-phase15/compliance.md

**Spec:** `krate-demo-phase15`

Plan §14. A deterministic compositor; a generative video model never fabricates plugin footage. FFmpeg and / or a
suitable editing or rendering library are investigated (R17); FFmpeg is the first candidate. Milestone 5: mix plugin
audio and voiceover; add titles and subtitles; export a finished video.

Components:
- 🆕 The compositor, driven only by `render/assembly.json`. Initial assembly features (plan §14): combine the screen
  recording and the narration; mix plugin audio and voiceover with configurable levels; duck plugin audio under
  narration where appropriate; preserve clear audible examples when narration pauses; add an opening title and a
  closing card; add section titles / transitions; generate subtitles from the narration text of the validated demo
  file (the plan says "approved narration text"; S4); add chapter markers where useful; normalise or limit audio
  appropriately; export MP4 with configurable resolution, frame rate and codec. The first prototype ships one fixed
  format as one export preset (Q7).
- 🆕 Ducking computed from the known narration timeline, not detected from the audio.
- 🆕 Title texts come from the demo file: the opening title from `title`, the section titles from each segment's
  `title`. The closing card's text is project configuration.
- 🆕 Canvas composition (a roadmap addition from the survey: Profundum's editor is 960 × 600, not 16:9): the capture
  is placed on a background at an integer-friendly scale and is never stretched.
- 🆕 The capture-latency correction of Phase 9 applied here.
- 🆕 A fast preview render (workflow step 9 of plan §15).

Measurable outcomes (for SCs), the render half of plan §19.4:
- Voiceover synchronisation: each narration segment starts within one frame of its timeline position.
- Captions align with narration: each cue starts and ends within a stated tolerance of its audio.
- The export is playable and has the expected duration.
- Audio is not clipped; the loudness is at the configured target within a stated tolerance; plugin audio is ducked
  by the configured amount under narration and plays at its full level in narration gaps.
- Chapter markers, the opening title, the closing card and section titles are present at their timeline positions.
- The same project gives the same assembly configuration, and two renders are structurally equal.

Does NOT: add control highlights drawn by the compositor, zooms, callouts, branded templates, overlays, side-by-side
comparisons, thumbnails or other aspect ratios (Phases 22, 23). Changed by Phase 23 FR-069: the plugin alone draws a
highlight, and the compositor never does.

Needs from the user: FFmpeg installed.

### Phase 16: End-to-End Workflow and First-Prototype Acceptance

**Status: ✅ COMPLETE (PENDING-CI: 1 item(s)) (2026-12-26)** — see specs/krate-demo-phase16/compliance.md

**Spec:** `krate-demo-phase16`

Plan §15 and §19.5. **Milestone 5 exit: produce a complete short demonstration from manual to final MP4.** Under
the rulings the path is: the manual and the authoring pack go to an LLM outside the application; the LLM writes the
demo file; the application takes the file to the final MP4. The plan asks that the eventual user-facing workflow be
simple: the ten steps below.

Components:
- 🔶 The ten workflow steps of plan §15, in the plan's order, each with who does it under the rulings:

  | # | Plan step | Under the rulings | Command |
  |---|---|---|---|
  | 1 | Select a plugin | The application | `init`, `export-pack` |
  | 2 | Select or provide its manual | The user gives the manual to the LLM (S3) | none |
  | 3 | Choose a demonstration type and approximate duration | In the user's request to the LLM; the file records them as `demoType` and `targetDurationMs` | none |
  | 4 | Generate a draft plan | The LLM writes `demo.json` from the pack and the manual (S1) | none |
  | 5 | Review / edit the outline, execution plan and narration | The user reads and edits the file; `validate` prints the outline (segment titles, purposes, durations), every review flag and every finding | `validate` |
  | 6 | Validate the plan | The application; the report is pasted back to the LLM until the file is valid | `validate` |
  | 7 | Run the demonstration | The application | `run` |
  | 8 | Generate or import voiceover | Import only (S2) | `narration-script`, `import-voice` |
  | 9 | Preview the assembled video | The application | `preview` |
  | 10 | Regenerate individual sections or export the finished video | The application | `run --segment`, `import-voice`, `export` |

- 🔶 The CLI commands wired end to end, and the regeneration paths through the manifest's staleness: narration only;
  one segment only.
- 🆕 The acceptance demonstration is LLM-written: the Phase 8 trial repeated with the pack of Phase 12, so the file
  uses presentation actions as well as parameters and MIDI. The trial is recorded under `specs/krate-demo/trials/`.
- 🆕 `export` refuses a project whose validation report does not match the demo file's hash, or in which an
  artifact the export depends on is stale. There is no approval step before export: the second approval of Q9 is
  removed by S4, and the application never publishes.
- 🆕 An acceptance script, and a short user guide for the whole workflow, outside steps included: how to hand the
  pack and the manual to an LLM, what to ask for, and how to paste a validation report back.

Measurable outcomes (for SCs):
- The end-to-end acceptance test of plan §19.5, each step with its evidence, as the rulings leave it: (1) ingest
  the Profundum manual: under S3 the LLM is given the manual and the pack, and the evidence is the trial record and
  the file's `provenance`; (2) load Profundum in the selected host; (3) set at least two parameters
  programmatically; (4) confirm the UI reflects those changes without mouse interaction; (5) play a deterministic
  MIDI phrase; (6) record the actual plugin UI and sound; (7) generate a narration script for the same
  demonstration: the narration section of the same file, written by the LLM and exported by `narration-script`;
  (8) generate or import voiceover: imported (S2); (9) assemble a short video; (10) verify the result is
  understandable and technically correct (the user's review, recorded, plus the automated checks of Phases 9 and
  15).
- Changing a narration text or a voice file and exporting again starts no host; changing one segment re-records
  that segment only.
- The finished project holds all twelve artifact kinds of Phase 4, each with its hash and inputs, and the manual
  and model the file declares in `provenance`.
- A file with one planted error cannot be run or exported; after the correction it can (the gate of S4, shown end
  to end). The project format has no approval record.
- The thirteen goals of plan §2 are listed with the evidence for each, as the rulings leave them: goals 1, 2, 4 and
  5 are evidenced by the trial record, the others by the application.
- The plan's summary sentence is shown true on Profundum, with its first clause happening outside the application:
  the LLM understands the manual, chooses meaningful features, creates a structured action plan and writes
  narration; a validator checks the plan; a deterministic engine controls the real VST through host automation and
  MIDI; the plugin's own UI reflects the parameter state; the system records the real interface and sound; a
  separate voice stage supplies narration (S2: recorded outside, imported); a compositor assembles the final video
  (plan §24).
- The "no AI inside" check is green on the acceptance build.

Does NOT: onboard a second plugin, add a format, or publish anything anywhere.

Needs from the user: the acceptance file from an LLM of their choice, the voice files, a desktop session for the
recording, and the review of the final video.

## Part E — Generalisation

The plan's Milestone 6 and the addendum's Phase E. The Presentation API must support all Krate Audio plugins
(add. §1), and the system is to be reusable across the plugin portfolio (plan §1).

### Phase 17: Shared Presentation SDK, Conformance Suite and Documentation

**Status: ✅ COMPLETE (PENDING-CI: 2 item(s)) (2026-12-27)** — see specs/krate-demo-phase17/compliance.md

**Spec:** `krate-demo-phase17`

The addendum's §13 and the first three items of its Phase E: extract common functionality into the shared plugin
SDK; add conformance tests; document implementation requirements. Two product implementations exist by now
(Profundum, Seraphis), so what is common is known, not guessed.

Components:
- 🔶 `plugins/shared/src/presentation/` becomes the SDK. It includes (add. §13): (1) the public C++ interface
  definition; (2) version and capability definitions; (3) standard element and action types; (4) request and
  response structures; (5) event definitions; (6) error codes; (7) a reference implementation or helper base class;
  (8) documentation explaining implementation requirements; (9) a conformance test suite; (10) example
  implementations.
- 🆕 The helper base class, extracted from Phases 11 and 13: schema building from the live editor, operation
  tracking, UI-thread dispatch and lifecycle guards, the highlight overlay, the in-frame tooltip and popup
  presenter, reset and state capture / restore.
- 🆕 `tests/test_helpers/presentation_conformance_probe.h`
  (`Krate::TestSupport::checkPresentationConformance(hooks)`), the conformance suite: the interface, behaviour,
  lifecycle, and audio / threading groups of add. §14.1 to §14.4, run headless from each plugin's own tests.
- 🆕 `tools/lint-plugin-presentation.js` with `--self-test` and a baseline that only shrinks: it walks every
  `plugins/` directory and fails a plugin that neither calls the probe in a registered test nor is listed in the
  baseline. Added to CI and the commit gate.
- 🆕 `specs/krate-demo/contracts/presentation-implementers-guide.md`: versioning, errors, lifecycle behaviour, the
  identifier rules, how to maintain a plugin's schema, and what the conformance suite checks.
- 🆕 Example implementations: the fixture plugin (complete vocabulary) and Profundum.
- 🔶 Profundum and Seraphis move onto the helper; their plugin-specific code shrinks to declarations.
- 🆕 A check that the demo host and the orchestrator hold no plugin-specific hard-coded UI knowledge (no plugin
  name, no element identifier literal outside tests and fixtures).

Measurable outcomes (for SCs):
- The ten SDK contents each exist at a named path.
- Profundum and Seraphis pass the conformance probe through the helper; their presentation line counts before and
  after are reported.
- The fixture passes the probe for the complete vocabulary, `expand`, `collapse` and `scroll_to` included.
- The lint's self-test passes; with a plugin's probe call removed the lint fails; with a stale baseline entry it
  fails.
- add. §14.6 item 10 closes: the API has documented versioning, errors, lifecycle behaviour and conformance tests.
- Each plugin maintains a presentation schema that reflects the running plugin: the probe compares the schema with
  the live editor.

Does NOT: implement the contract in further plugins.

### Phase 18: Second Plugin Onboarding

**Status: ✅ COMPLETE (PENDING-CI: 2 item(s)) (2026-12-27)** — see specs/krate-demo-phase18/compliance.md

**Spec:** `krate-demo-phase18`

The plan's Milestone 6: add another Krate plugin; reuse the same metadata and host interfaces; identify
plugin-specific exceptions; refine shared metadata and action contracts. **Exit criterion: a second plugin can be
onboarded mostly through metadata and configuration, without rewriting the production pipeline.** The plugin is
Seraphis (Q11), which already carries the Presentation API from Phase 13.

Components:
- 🆕 `plugins/seraphis/demo/metadata.json` and the generated catalog snapshot.
- 🔶 The sidecar takes its semantic parameter IDs word for word from Appendix A of `specs/krate-demo-phase13/spec.md`. Its
  page IDs are the IDs of the tab elements, `page.cloud`, `page.morph`, `page.body`, `page.atmos`, `page.aether`,
  `page.fx` and `page.life_env`, because `select_page` finds a page only when the catalog page and the tab element have
  the same ID (Phase 12 DS7).
- 🆕 The Seraphis authoring pack, written by the unchanged `export-pack`.
- 🆕 One hand-written and one LLM-written short demonstration, run through the unchanged pipeline to a final MP4.
  The LLM-written one is an authoring trial like Phase 8's (the Seraphis pack and the Seraphis manual), recorded
  under `specs/krate-demo/trials/`.
- 🆕 The list of plugin-specific exceptions found, each with its resolution.
- 🔶 Refinements to the shared metadata and action contracts, as versioned schema changes with the Profundum
  fixtures migrated and `FORMAT.md` changed in the same step.

Measurable outcomes (for SCs):
- The Seraphis acceptance script (the ten steps of plan §19.5 with Seraphis, read as in Phase 16) passes.
- The pipeline's source diff between the end of Phase 16 and the end of this phase is listed file by file; every
  entry is a contract refinement or a named exception, none is a Seraphis special case in general code.
- The format specification is plugin-independent: `FORMAT.md`, `demo-file.schema.json` and `AUTHORING.md` are
  byte-identical in the Profundum pack and the Seraphis pack; only `catalog.json` and `examples/` differ.
- The Seraphis trial's file validates within five paste-back rounds; each rule the first attempt broke is recorded.
- The onboarding cost is reported: sidecar lines, configuration lines, code lines.
- The Profundum acceptance script still passes on the same build.

Does NOT: onboard the remaining plugins.

Needs from the user: the Seraphis authoring trial, the voice files, and the review of the Seraphis video.

### Phase 19: Rollout to the Remaining Instruments

**Spec:** `krate-demo-phase19`

The addendum's Phase E, continued: implement the contract in the remaining plugins intended for automated
demonstrations. All nine plugins are intended unless the user excludes one. This phase takes the instruments:
Vorago, Ruinae, Innexus, Membrum and Gradus.

Components:
- 🔶 Each of the five plugins implements contract v1 through the SDK helper, calls the conformance probe in a
  registered test, and leaves the lint's baseline.
- 🆕 `plugins/<plugin>/demo/metadata.json` for each, its authoring pack exported, and a smoke demo file per
  plugin.
- 🆕 `scroll_to` on a product plugin with a scroll container (Gradus has two `CScrollView` in its editor resources
  by grep count; the plan stage confirms).
- 🆕 Plugin-specific needs recorded as exceptions, each resolved by a contract refinement or deferred with a
  reason. Candidates the survey suggests, to be examined, not assumed: Innexus needs an analysis source (a sample
  file or a sidechain input); Membrum has kits and pads; Gradus's output is MIDI plus an audition voice.

Measurable outcomes (for SCs):
- The conformance probe is green in each of the five plugins' tests; the lint baseline holds only the two effects.
- Scroll-to-element brings the requested element into view (add. §14.2) on a product plugin.
- Each plugin's smoke demo file validates and runs to a valid recording.
- The "nothing else moved" set of Phase 11 holds for each plugin (no parameter, no state byte, `process()`
  untouched, editor baseline, pluginval, screenshots).

Does NOT: handle effects.

Needs from the user: each plugin unloaded before the build that installs it. The five plugins are file-disjoint, but
their builds run one at a time.

### Phase 20: Effect Plugins and the Audio Input Source

**Spec:** `krate-demo-phase20`

*A roadmap addition, ruled in by the user (Q14).* The plan describes instruments ("Load the real VST instrument",
"the target VST3 instruments"); two Krate plugins are effects (Iterum, a delay; Disrumpo, a multi-band distortion)
and make no sound without an input signal.

Components:
- 🔶 Demo host process: a deterministic audio input source, a file from the project played into the plugin's input
  bus on the sample clock.
- 🔶 Demo file schema, validator and `FORMAT.md`: an input action or segment field naming the source, its start
  and its level; rules for the file's existence and format. The catalog says whether the plugin needs an input.
- 🔶 Metadata: the plugin kind (instrument or effect), read from the bus arrangement the host sees.
- 🔶 Iterum and Disrumpo implement the contract through the SDK helper. Disrumpo's animated band-detail panels
  (transition up to 300 ms, `animated_expand_controller.h`) are real asynchronous operations: completion is reported
  after the animation.
- 🆕 Metadata sidecars, authoring packs and smoke demo files for both.

Measurable outcomes (for SCs):
- Two runs with the same input file and schedule null to at most -80 dB.
- The conformance probe is green in both plugins' tests; the lint baseline is empty.
- **The addendum's Phase E deliverable: consistent Presentation API support across Krate Audio plugins.**
- An `expand` on a Disrumpo panel reports `completed` only once the panel has its final rect.
- Iterum's golden-output approvals are unchanged (`approval_tests`), since no DSP changed.

Does NOT: add live audio input from a device.

## Part F — Production Quality

The plan's Milestone 7: add visual callouts and zooms; add multiple video formats; add project editing and partial
regeneration; add automated quality checks and publishing presets. The
phases of this part are independent of each other.

### Phase 22: Demo Formats and Publishing Presets

**Spec:** `krate-demo-phase22`

Plan §9.4 ("Plan for multiple video formats") and Milestone 7's "multiple video formats" and "publishing presets".
Under S1 a demo format is something the file's author follows, so the application's part is the template, the
example and the check.

Components:
- 🆕 The seven formats: product overview / introduction; full feature walkthrough; individual feature deep dive;
  preset showcase; sound-design tutorial; short promotional clip; new-version feature update. Each gets a
  `demoType` value in the schema, a structure template in `AUTHORING.md` (the plan's "planner guidance", addressed to
  the author) and an example file in the pack. **No type has a length limit (user ruling, 2026-12-27):** "I don't think we
  need fixed limits to the length. The only thing that dictates the length is the time needed to communicate the tutorial
  subject to the audience. Of course the aim is to be efficient, but we don't need hard limits." The author is told to be as
  brief as the subject allows; no rule judges the length, and the general maximum of 10 minutes for a file goes too. A
  publishing preset keeps the maximum length of its destination.
- 🆕 **Talk, then listen (user, 2026-12-26, after watching the Phase 16 video).** The pace of that video suits a quick
  overview. In the in-depth formats (feature deep dive, sound-design tutorial) the voice describes a function and then
  pauses, the synth plays alone, and only then the voice goes on, so that the resulting sound gets the emphasis. The
  templates of these formats follow this order. The spec decides whether the demo file needs a way to start an action
  when the narration has ended: today a segment has one narration entry, which starts with the segment, and the time
  after the voice can only be written from its estimated length.
- 🆕 The new-version feature update: `krate-demo catalog-diff <old snapshot> <new snapshot>` reports the parameters,
  values, presets and presentation elements added, removed, renamed or changed between two plugin versions, and
  `export-pack` can include the report, so the author is told what is new. The difference between the two manuals
  is the LLM's own reading (S3).
- 🆕 Regeneration after a plugin update (plan §1: "A plugin update should make it possible to regenerate accurate
  demonstrations"): the catalog is exported again, every existing demo file is validated against it, and the report
  says what changed and which files are still valid.
- 🆕 Publishing presets: resolution, frame rate, codec, loudness target, aspect ratio and maximum duration per
  destination.
- 🆕 From the plan §14 later enhancements: automatically generated thumbnails; multiple aspect ratios for web /
  social distribution.

Measurable outcomes (for SCs):
- Each of the seven formats has its template and an example file that validates for Profundum; a file of any type and any
  length that its segments can hold is accepted (user ruling, 2026-12-27).
- For each format an LLM, given the pack and the manual, produces a file that validates within five paste-back
  rounds (authoring trials, recorded under `specs/krate-demo/trials/`).
- One recording set exports under two publishing presets with the right resolution, frame rate, aspect ratio and
  loudness each.
- A plugin version bump with one changed parameter yields a change report naming it, marks the affected segments
  stale, and fails the validation of every existing file that uses it, by name.

Does NOT: upload or publish to any service, or read a manual (S3).

Needs from the user: the authoring trials.

### Phase 23: Visual Emphasis

**Spec:** `krate-demo-phase23`

Plan §14 later enhancements and Milestone 7's "visual callouts and zooms".

Components:
- 🆕 Animated control highlights; cropping / zooming into plugin sections; callout labels; branded intro / outro
  templates; waveform or spectrum overlays; side-by-side before / after comparisons.
- 🔶 **Emphasis on the control that is being changed (user, 2026-12-26, after watching the Phase 16 video).** That video
  already draws the thin cyan `demo_focus` frame around each control it changes, and the user still asked for a
  highlight. The spec treats the present frame as too weak and shows the user stronger styles to choose from.
- 🆕 The rule the plan sets: visual emphasis is driven by semantic metadata or editor instructions, never by the
  LLM knowing absolute control coordinates. Where a feature needs to highlight a specific control, the
  plugin-provided semantic overlay (the Presentation API's `highlight`) is the first route, and a separate UI
  annotation layer is investigated beside it.
- 🆕 If the compositor needs to know where a section is in the captured frame (zoom, crop, callout anchor), the
  spec decides how it learns that from the plugin by element identifier. The demo file asks for emphasis by element
  identifier (this phase makes the `shots` section executable, as a schema version step); no demo file, catalog
  or protocol message carries a coordinate either way.

Measurable outcomes (for SCs):
- Each of the six enhancements has a rendered fixture and a check of its position and timing.
- A zoom follows its element when the editor's zoom step changes (the emphasis is semantic, not positional).
- No coordinate appears in a demo file, a catalog or a protocol message (schema check).

Does NOT: become a prerequisite of anything earlier (plan §14: "Do not make this a prerequisite for the first
version").

### Phase 24: Graphical Project Editor and Partial Regeneration

**Spec:** `krate-demo-phase24`

Plan §15 ("A graphical project editor can come later") and Milestone 7's "project editing and partial
regeneration".

Components:
- 🆕 A graphical front end over the same project, validator and engine interfaces the CLI uses; the stack is chosen
  in the plan stage (the repo already has a desktop TypeScript app, `apps/krate-manager`).
- 🆕 The workflow steps of plan §15 that the application owns, in the editor: select a plugin and export its pack;
  open a demo file; review and edit the outline, the actions and the narration, with validation on every edit and
  the report ready to copy for the file's author; run; import voice; preview; regenerate individual sections;
  export. Steps 2 to 4 stay outside (S1, S3): the editor has no "generate" function and calls no model.
- 🆕 Per-segment status and actions: re-record, re-import voice, re-assemble, each doing only what the manifest
  marks stale. (The plan-era "re-plan" action is gone with the planner, S1.)

Measurable outcomes (for SCs):
- Every CLI workflow step is reachable in the editor and gives the same project state as the CLI.
- An edit that fails validation can be saved, and cannot be run or exported.
- Regenerating one section leaves every other section's artifacts byte-identical.
- The "no AI inside" check covers the editor's package and is green.

Does NOT: replace the CLI, or write a demo file for the user.

### Phase 25: Later MIDI Actions

**Status: ✅ COMPLETE (PENDING-CI: 1 item(s)) (2026-12-27)** — see specs/krate-demo-phase25/compliance.md

**Spec:** `krate-demo-phase25`

Plan §7.5 ("Possible later actions"). The plan's other later input, more documentation formats (plan §5.1:
Markdown, PDF, plain text, documentation repositories), needs nothing from the application under S3: the LLM reads
whatever the user gives it.

Components:
- 🔶 Host, demo file schema, validator, `FORMAT.md` and the pack's catalog: the later MIDI actions, which are pitch
  bend, modulation wheel, sustain pedal, aftertouch, program change if supported, and MIDI CC mappings where
  relevant.
- 🆕 Validator rules for them: a controller a segment moves is back at its default by the end of the segment or the
  rule reports it; a sustain pedal that is pressed is released.

Measurable outcomes (for SCs):
- Each later MIDI action reaches the plugin at its scheduled sample; the host declares it supported, and the
  catalog lists it among the action types.
- No controller is left at a non-default value after cleanup.
- Each new action has a worked example in `FORMAT.md` that validates, and an accepting and a rejecting fixture per
  new rule.

Does NOT: change the demo file's existing actions.

### Phase 26: Automated Quality Checks

**Spec:** `krate-demo-phase26`

Milestone 7's "automated quality checks", and research question R22.

Components:
- 🆕 A quality report over a finished project: audio (silence, clipping, loudness); the audible difference of each
  demonstrated feature, measured between the baseline and the changed passage of the recording; video (black or
  frozen frames, dropped frames, a highlight or popup left on screen at a segment end); narration and caption
  alignment; every review flag and every narration segment without a reference, listed for the reviewer (the
  application does not judge a claim: S3); repeatability across two runs.
- 🆕 A regression report when a project is regenerated for a new plugin version.
- 🆕 A gate: a publishing preset can require a clean report before export.

Measurable outcomes (for SCs):
- Each check has a fixture that fails it and is caught.
- A segment whose parameter change makes no measurable difference in the recording is reported.
- The Profundum reference project passes; so does the Seraphis one once Phase 18 has produced it.

Does NOT: replace the user's review of the video. The application never publishes (Q9, S4).

### Phase 27: Every Editor Window on Its Own

**Spec:** `krate-demo-phase27`

*A roadmap addition, ruled in by the user on 2026-12-27.* The user's words: "Yes, all seven, make this a separate phase 27, try to
find a generic solution to these kinds of bugs that can be shared across plugins and instances. This sounds like something that
calls for a well thought out generic strategy. Also, try to create linting rules that detect this type of bug, if possible."

The bug class: a host may open two editor windows of one plugin instance, and both share one controller. A controller that keeps
one pointer to "the" view, one listener or one timer drives the window that opened last, freezes the other one, or frees what the
other one still uses. Found on this branch in all nine plugins: the preset browser, and crashes in Disrumpo and Gradus (commits
`089fc1c0c`, `1dc43ed35`). Still open: frozen displays in Iterum, Disrumpo, Ruinae, Innexus, Gradus, Membrum and Vorago after one
of two windows closes.

**This phase changes the published plugins.** It is no part of the Krate Demo application, so the ruling "Windows only" does not
reach it: its code and its tests are plain portable C++ / VSTGUI for Windows, macOS and Linux, as every plugin change in this repo.

Components:
- 🆕 The strategy, decided in the spec before any plugin changes: what may live once per controller (parameters, state, data that
  arrives from the processor), what must live once per window (views, listeners, timers, popups, selection), and what may never be
  shared between plugin instances (a mutable static or global). It names one owner and one lifetime for each kind.
- 🔶 One shared solution in `plugins/shared/`, built on what is there: `PerEditorViews` (`plugins/shared/src/ui/per_editor_views.h`),
  which Seraphis and Profundum use throughout and Gradus and Disrumpo in part. A plugin declares its views; it writes no
  bookkeeping of its own.
- 🔶 The seven plugins move to it: Iterum, Disrumpo, Ruinae (about 60 cached views), Innexus, Gradus, Membrum and Vorago. Seraphis
  and Profundum are brought to the final form where it differs from theirs.
- 🆕 A shared test probe, called by every plugin's editor tests, that opens two windows on one controller, closes either one first,
  and checks that every live view of the remaining window still follows parameters, state and processor data. A second case covers
  two instances of one plugin.
- 🆕 Lint rules that find the bug class in source text, for all plugins and for a new plugin from its first push: for example a raw view
  pointer as a controller member outside the shared solution, a listener or timer that is replaced when a second window opens, a
  pointer cleared in `willClose` without a look at which editor closes, a mutable static in UI code. Each rule has a self-test
  with a planted defect. The spec says which parts of the class no lint can see, and the probe covers those.
- 🔶 The rules of the root `CLAUDE.md` ("per-window views") and of the `vst-guide` skill describe the final form.

Measurable outcomes (for SCs):
- The probe is green in all nine plugins, and red on the unfixed code of each of the seven.
- The lints run in CI and in the commit gate; their baseline is empty at the end of the phase.
- No crash, no use of freed memory (AddressSanitizer run over the editor tests) in any order of opening and closing two windows.
- The "nothing else moved" set holds for each plugin: no parameter, no state byte, no `process()`, no `editor.uidesc` change
  that the spec does not name, screenshots unchanged, pluginval at strictness 5.
- Each fix is listed under `[Unreleased]` in its plugin's changelog; no version changes.

Does NOT: add a feature, change the look of an editor, or change the Presentation API.

Order: after Phase 18 is closed (it changes `plugins/`), and before Phases 19 and 20, which add per-window code to the same plugins.

## Dependency Graph

Each phase with what it needs, in layers. A phase can start when everything in its brackets is done; phases in one
layer do not depend on each other.

```
 Layer 0    1  Host-control spike           2  Presentation contract v0      4  Scaffold, project, CI
 Layer 1    3  VST3 proof of concept [1, 2]                5  Demo host v1 [1, 4]
 Layer 2    6  Metadata catalog [4, 5]                     9  Capture controller [1, 4, 5]
 Layer 3    7  Demo file format, validator [4, 6]         11  Presentation reference, Profundum [3, 6]
 Layer 4    8  Authoring pack, LLM trial [6, 7]           10  Execution engine [5, 7, 9]
           14  Narration import [4, 7]                    25  Later MIDI actions [5, 7]
 Layer 5   12  Host presentation integration [3, 5, 7, 8, 10, 11]        15  Video assembly [9, 14]
 Layer 6   13  Panel coverage, Seraphis [11, 12]          16  End-to-end acceptance [8, 10, 12, 14, 15]
 Layer 7   17  Shared SDK, conformance [11, 13]           22  Formats, publishing presets [8, 16]
           23  Visual emphasis [12, 15, 16]               24  Graphical editor [16]
           26  Quality checks [16]
 Layer 8   18  Second plugin onboarding [16, 17]
           27  Every editor window on its own [17, 18]
 Layer 9   19  Remaining instruments [17, 18, 27]         20  Effects, audio input [5, 17, 18, 27]
```

Edges (the authoritative form):

| Phase | Needs |
|---|---|
| 1, 2, 4 | nothing |
| 3 | 1, 2 |
| 5 | 1, 4 |
| 6 | 4, 5 |
| 7 | 4, 6 |
| 8 | 6, 7 |
| 9 | 1, 4, 5 |
| 10 | 5, 7, 9 |
| 11 | 3, 6 (semantic parameter IDs for `relatedParameters`) |
| 12 | 3, 5, 7, 8, 10, 11 (8: the pack gains the presentation elements) |
| 13 | 11, 12 |
| 14 | 4, 7 |
| 15 | 9, 14 |
| 16 | 8, 10, 12, 14, 15 |
| 17 | 11, 13 |
| 18 | 16, 17 |
| 19 | 17, 18, 27 |
| 20 | 5, 17, 18, 27 |
| 22 | 8, 16 |
| 23 | 12, 15, 16 |
| 24 | 16 |
| 25 | 5, 7 |
| 26 | 16 |
| 27 | 17, 18 |

**Parallelism.** Three tracks run side by side until Phase 12: the host track (1 → 5 → 9 → 10), the contract track
(2 → 3 → 11) and the format track (4 → 6 → 7 → 8). They touch at the points the table names: Phase 6 needs the
host's parameter dump from Phase 5, and Phase 11 needs the semantic IDs from Phase 6. Phase 2 needs nothing and can
start with Phase 1. Phase 8 is placed before the engine on purpose: it tests ruling S1's assumption (an LLM can
write a valid file from the pack) while the format is still cheap to change. "Side by side" means the order is free
and the files are disjoint; heavy jobs (builds, gates, recordings) still run one at a time on the dev box.

**The plan's milestones and the addendum's phases, mapped:**

| Plan / addendum | Roadmap phases | Exit criterion or deliverable (closing phase) |
|---|---|---|
| Milestone 1, host-control spike | 1 | Host automation drives the real UI and sound without GUI interaction for parameter changes (1) |
| Milestone 2, deterministic demo runner | 4, 5, 7, 9, 10 | The same plan produces a repeatable, valid recording (10) |
| Milestone 3, metadata and documentation ingestion | 6, 8 | The system has sufficient grounded context to describe the plugin and identify demonstrable features. Ingestion is removed (S3); the context is the pack plus the manual, and the exit is judged in the Phase 8 trial (8) |
| Milestone 4, LLM planning | 8, outside the application | An LLM can produce a valid, useful short demonstration plan without inventing controls or unsupported behaviour. The LLM runs outside (S1); the Phase 8 trial shows the exit; "add human approval" is removed (S4) (8) |
| Milestone 5, voiceover and video assembly | 14, 15, 16 | Produce a complete short demonstration from manual to final MP4. The TTS provider is removed (S2) (16) |
| Milestone 6, generalisation | 18 (after 17) | A second plugin can be onboarded mostly through metadata and configuration, without rewriting the production pipeline (18) |
| Milestone 7, production quality | 22, 23, 24, 26 (and 25) | Each phase's own outcomes |
| Addendum Phase A, contract design | 2 | Versioned Presentation API specification and C++ interface proposal (2) |
| Addendum Phase B, VST3 integration proof of concept | 3 | Working VST3 host / plugin proof of concept (3) |
| Addendum Phase C, reference plugin implementation | 11, 13 | Fully functional reference implementation (11; panel expansion 13) |
| Addendum Phase D, demo host integration | 12 | Demo host can control plugin presentation without mouse coordinates (12). The MCP item is removed (S1) |
| Addendum Phase E, SDK rollout | 17, 19, 20 | Consistent Presentation API support across Krate Audio plugins (20) |

## Not in the First Prototype, and Not in This Roadmap

**Deferred to a later phase (the plan's own "later" items):**

| Item | Phase | Why not earlier |
|---|---|---|
| Pitch bend, modulation wheel, sustain pedal, aftertouch, program change, MIDI CC mappings (plan §7.5) | 25 | "Possible later actions" |
| The six other demo formats (plan §9.4) | 22 | "The first prototype should produce one short feature walkthrough, not all formats" |
| Animated control highlights by the compositor, cropping / zooming, callout labels, branded intro / outro templates, waveform or spectrum overlays, side-by-side comparisons (plan §14) | 23 | "Later enhancements"; not a prerequisite for the first version. Changed by Phase 23 FR-069: the plugin alone draws a highlight, and the compositor never does |
| Automatically generated thumbnails, multiple aspect ratios (plan §14) | 22 | "Later enhancements" |
| A graphical project editor (plan §15) | 24 | A CLI is sufficient for the first prototype |
| A second plugin and the rest of the portfolio (plan §21) | 18, 19, 20 | The first version proves the workflow with one instrument |
| New element types beyond the initial eight (add. §3.2) | a later contract version | "Additional element types can be introduced in later API versions" |

**Not in this roadmap at all:**

| Item | Reason |
|---|---|
| Any AI inside the application: a model call, a planner, a speech service, an MCP server | S1, S2. See "Removed or Moved by Ruling" |
| Reading a manual, in any format | S3 |
| Generative video of the plugin | Plan §3, §14: the video shows the real plugin |
| An LLM operating the GUI by sight | Plan §1, §3 |
| A general-purpose DAW | Plan §3 |
| Unconstrained automatic musical performances | Plan §3 |
| Replacing the manual | Plan §3 |
| Uploading or publishing to any service | Plan §3; Q9. The application exports a file |
| Other plugin formats (AU, CLAP, AAX) and other hosts | Plan §3; Q5. The SDK hosting classes are VST3 |
| Accessibility / UI automation and coordinate-based automation (rungs 3 and 4 of plan §8) | The preference order makes them the last resorts; a plugin without the Presentation API is demonstrated with parameters, MIDI and presets |
| Sound from an audio device while the host runs | Nothing in the plan needs it; the WAV and the preview render carry the sound (D4) |
| Third-party plugins | Metadata and presentation need the plugin's cooperation |
| Any platform other than Windows (plan §17) | User ruling 2026-12-15: Krate Demo is a Windows application |

## Removed or Moved by Ruling

Everything the plan or the addendum describes that rulings S1 to S4 take out of the application, and where the need
it served is met now. A row that says "outside" is done by the user and the LLM of their choice.

| Plan item | Source | Ruling | Now |
|---|---|---|---|
| Documentation ingester (the plan's diagram: parse, chunk, extract): start with HTML manuals, the initial example being the Profundum manual; fetch or accept a manual; extract headings, paragraphs, lists, tables, links, images and relevant captions; keep the section hierarchy, source locations / anchors and enough provenance to trace generated claims back to documentation; identify feature descriptions, parameter descriptions, and terminology and concepts that are not direct controls; produce structured intermediate data suitable for retrieval and LLM context | plan §4, §5.1; Milestone 3 | S3 | Removed. The LLM reads the manual, outside |
| Later documentation formats: Markdown, PDF, plain text, documentation repositories | plan §5.1 | S3 | Outside: the LLM reads whatever the user gives it |
| Structured documentation entities, which the plan calls potential: `DocumentationSection` (`id`, `title`, `parentId`, `sourceUrl`, `sourceAnchor`, `content`, `childSectionIds`); `DocumentedFeature` (`id`, `name`, `description`, `sectionId`, `relatedParameterIds`, `relatedFeatureIds`, `demonstrationIdeas`); `DocumentedConcept` (`id`, `name`, `explanation`, `sectionId`, `relatedFeatureIds`, `relatedParameterIds`) | plan §5.2 | S3 | Removed. The plugin's structure is in the catalog: `DemoPage`, `DemoFeature` and the relations between parameters (Phase 6) |
| Associate manual concepts with parameter IDs and pages; preserve source references | Milestone 3 | S3 | Optional manual anchors written by a person in the sidecar (`documentationSectionIds`, Phase 6); the LLM makes the association while it reads |
| Grounding: the four kinds of claim; flag what neither source supports | plan §5.3 | S1, S3 | The author's duty, stated in `AUTHORING.md` (Phase 8). The file carries `references` (the trace from a statement back to the documentation) and `needsReview`; the validation report lists every flag and every narration segment without a reference (Phase 7). The application does not judge whether a claim is true |
| LLM planner | plan §4, §9; Milestone 4 | S1 | Outside. The application exports what the LLM needs: the authoring pack (Phase 8) |
| The planner's inputs | plan §9.1 | S1 | `catalog.json` and `AUTHORING.md` in the pack; the manual and the editorial preferences come from the user |
| The planner's outputs: execution plan, narration script, optional shot / visual plan | plan §9.2 | S1 | The demo file format: one file, linked sections (Phase 7; D11) |
| Demonstration quality guidance | plan §9.3 | S1 | `AUTHORING.md` (Phase 8); static validator warnings (Phase 7); measured on the recording (Phase 26) |
| The eleven planner constraints | plan §9.5 | S1 | All eleven in `AUTHORING.md` (Phase 8). Eight are validator rules (Phase 7). Three are the author's alone: narration matches the actual sequence, cite evidence, flag uncertain claims |
| Provider-independent LLM adapter; the choice of provider | plan §22; Q16 | S1 | Removed |
| LLM prompts and model identifiers kept as an artifact | plan §16 | S1 | Recorded only when the file declares them in `provenance` (Phases 4, 7) |
| Model and context strategy; section-by-section retrieval | plan §20 (R18, R19) | S1, S3 | The user's choice. The Phase 8 trial records the pack's size and what worked |
| Repair of planner output after validation errors | plan §11; Milestone 4; R21 | S1 | Outside: the user pastes the validation report back to the LLM. The report is worded for that (Phase 7); the trial counts the rounds (Phase 8) |
| Human approval step before execution, "especially during early development"; "add human approval" | plan §11; Milestone 4; Q9 | S4 | Removed. Validation is the gate; the person reading the file is the review |
| The approved execution plan as an artifact | plan §16 | S4 | The validation report, bound to the hash of the file it passed (Phase 4) |
| The last validation check: narration claims have documentation or metadata support, or are flagged | plan §11 | S3 | Reduced form (Phase 7): references to catalog entries resolve; flags and unreferenced segments are listed |
| Test: correct extraction of headings and parameter descriptions | plan §19.3 | S3 | Removed with the ingester |
| Tests: planner output conforms to the schema; the planner uses valid parameter IDs; the planner does not invent controls | plan §19.3 | S1 | Measured at the validator in the authoring trials (Phases 8, 16, 18, 22): invented IDs are counted and none survives validation |
| Test: narration claims are grounded | plan §19.3 | S3 | The report lists flags and unreferenced segments (Phases 7, 26); the user reviews |
| Narration generator: a TTS adapter and one TTS provider; which services or local models | plan §4, §12.2; Milestone 5; R23; Q6 | S2 | Removed. The voice is supplied as audio files and imported (Phase 14) |
| "Generate" voiceover | plan §2 goal 10; §15 step 8; §19.5 step 8 | S2 | Import |
| The source manual or manual URL, and the parsed documentation, as artifacts | plan §16 | S3 | The first only as `provenance`; the second is gone |
| Workflow steps 2 to 5: provide the manual; choose type and duration; generate a draft plan; review / edit | plan §15 | S1, S3 | Outside; described in the user guide (Phase 16). The application supports step 5 with `validate` |
| Acceptance step 1: ingest the Profundum manual | plan §19.5 | S3 | The LLM is given the manual; the evidence is the trial record (Phase 16) |
| The MCP server and its eight tools; "expose presentation tools through MCP" | add. §10; add. §15 Phase D; Q13 | S1 | The eight operations are demo host API operations and CLI commands (Phase 12). No MCP server |
| The top layer "AI demo planner / MCP client" | add. §2.1 | S1 | The LLM outside the application; its only channel is the demo file |
| "Failed presentation actions are surfaced to the demo planner" | add. §14.5 | S1 | Surfaced to the user in the run report, in a form that can be pasted back to the author (Phase 12) |
| The second approval before a publishable export | Q9 as first answered | S4 | Removed. The application never publishes |

**Added because of the rulings (not in the plan):** the format specification `FORMAT.md` (Phase 7); the authoring
pack, its exporter and the external-LLM trial (Phase 8); the `references`, `needsReview` and `provenance` fields
(Phase 7); the narration script export and the voice import (Phase 14); the "no AI inside" check (Phase 4).

## Cross-Cutting Constraints (apply to every spec)

**From the plan, the addendum and the rulings**

- **Semantic, never positional.** No screen coordinate in metadata, a demo file, the catalog, the host protocol or
  the Presentation API. No input injection anywhere.
- **An unvalidated file is never replayed** (plan §11: raw LLM output is never executed; S4). Only a validation
  result bound to the file's hash reaches the engine.
- **No AI inside** (S1, S2). No model, speech or MCP dependency, and no outbound network call other than the
  recorder's local control connection. The check of Phase 4 runs in every orchestrator lane.
- **The format specification and the schema move together.** A change to `demo-file.schema.json` changes
  `FORMAT.md` in the same step, and every example still validates. The validator's lookup tables are the source of
  the catalog, so the names an author is given are the names the validator accepts.
- **One parameter path.** Sound changes go through the host's parameter mechanism; nothing writes a DSP variable;
  the Presentation API holds no second parameter state and changes no audio parameter.
- **Threads.** Every GUI mutation runs on the plugin's UI thread; no presentation operation runs on, waits for, or
  blocks the audio thread.
- **The plugin is authoritative for its UI state.** The host confirms by event or by query before it relies on a
  change.
- **No plugin-specific knowledge in the host or the orchestrator.** Everything plugin-specific is data: the metadata
  snapshot, the sidecar, the presentation schema.
- **Every contract is a versioned schema** (project manifest, metadata, demo file, validation report, execution
  log, assembly configuration, host protocol, presentation wire form), with a version check where it is read.
- **Provenance.** Every artifact is in the manifest with its hash and inputs. The source of a narration statement
  is the author's to give; the report lists the statements that have none.
- **Deterministic enough to rerun.** A run is defined by the demo file, the plugin build, the host configuration
  and the input files.
- **Outside facts are verified where they are used.** Each phase's plan stage confirms the current version and API
  of every external tool and library it names (documentation with URL and version), and a probe result overrides a
  claim in this roadmap.

**From this repository (`CLAUDE.md` and its leaf files)**

- **Audio-thread safety.** No plugin's `process()` changes for this project. Each plugin phase still runs the
  allocation probe and `tools/lint-audio-thread-allocations.js`; presentation code is never reachable from
  `process()`.
- **Processor and controller stay separate.** The Presentation API lives on the controller and the editor.
- **No parameter, no state byte.** Presentation state is never a parameter and never part of component state
  (`tools/lint-plugin-state-paths.js`, `checkPresetStatePaths`); no parameter type changes at an existing ID.
- **VSTGUI only in plugin code.** Plugin-side presentation code uses VSTGUI abstractions; no native window API, no
  native popup. A popup opened from code takes its pick in the completion callback (`tools/lint-option-menu-popup.js`).
  Anything sized from the frame uses `frameDesignRect`. A change to an `editor.uidesc` is applied with an XSLT
  transform.
- **Every editor keeps its baseline** (update check, version label, zoom): `tools/lint-plugin-editor-baseline.js`.
  After a change that can alter the default look, `node tools/gen-screenshots.js <plugin>`.
- **After any plugin source change:** pluginval at strictness 5. The user unloads the plugin before a build that
  installs it; the build is never started before they confirm.
- **Tests.** A failing test first; build before test; every multi-case run through `tools/run-gate.js` with a
  filter; only the tests the change reaches; timing-sensitive cases alone; a wall-clock bar needs the `[wallclock]`
  tag and a reading at or under 60 % of the bar; a multi-minute toolchain-independent render is `[long]`.
- **Never a bit-exact digest over float samples.** Renders and recordings are compared with tolerances (a null
  depth, `render_fingerprint.h`); stored bytes (state, JSON artifacts) may be pinned by digest.
- **A new C++ test executable** has exactly one TU including the allocation overrides if it checks allocations, and
  calls `Krate::DSP::pinSimdDispatchForTests()` in `main()` if it links KrateDSP.
- **Zero warnings; clang-tidy on the changed files.** A new native target is added to `tools/run-clang-tidy.ps1`.
- **Presentation code is a Windows-only build option (R-OPT).** Presentation code in `plugins/shared` or a plugin
  compiles only with `KRATE_PRESENTATION_API` ON: in a plugin, only controller and editor code inside
  `#if KRATE_PRESENTATION_API` blocks, never the processor, the DSP or anything `process()` reaches. It has no
  portability requirement and still uses VSTGUI's abstractions where VSTGUI offers them. The code outside the blocks
  is the product plugin's own and keeps the root `CLAUDE.md` rules. Every phase that adds presentation code to a
  product plugin proves three things: the plugin builds and passes its tests with the option OFF, the OFF bundle
  contains no presentation code (the Phase 3 check), and the ON and OFF builds render the same audio.
- **ODR.** Search the tree before adding any class or struct name.
- **Helper scripts are Node, not Python.**
- **CI evidence closes as PENDING-CI.** Only the user triggers CI, commits or pushes; the workflow does none of
  them.
- **One heavy job at a time** on the dev box, capped (build `-m:2`, gate `--share 4`, clang-tidy `-Jobs 4`).
- **Live runs need the user:** a recording on the desktop, an authoring trial with an LLM, voice files. Unit tests
  use fixtures.
- **Never touch the user's real setup in a test.** Plugins are loaded from the build tree by explicit path; the
  editor's remembered zoom and any settings location are redirected or restored; demo projects are written to a
  temporary directory.

## Open Questions

None. The user answered all sixteen questions on 2026-12-13 and then gave four scope rulings (S1 to S4); each is a
line in the Decisions log and is encoded in the body. Q1 to Q9 were the nine product decisions plan §23 says the
roadmap must make explicit, in the plan's order; Q10 to Q16 came from the repo survey. Phase 1 may still overturn
Q1, Q2, Q3, Q5, Q12 or Q15 with a measurement, and its decision record says whether each held. A question that a
phase's spec stage raises is asked in that phase's grill, not added here.

## Plan Coverage Matrix

Every section of the plan and of its addendum, and where this roadmap carries it. A phase's spec stage reads the
plan sections named in its row in full; the roadmap's wording is a carrier, the plan remains the source, and a
ruling overrides both. A row marked **by ruling** names a part of the plan the rulings removed or moved; the detail
is in "Removed or Moved by Ruling". An item of the plan that a reviewer cannot find through this table is a defect
in the roadmap.

### The plan (main part)

| Plan section | Carried by |
|---|---|
| §1 Executive summary; core design principle | Introduction; Positioning; Core Philosophy; "Key design decisions fixed by the plan and the rulings" |
| §2 Goals (thirteen) | Positioning (the goals table, with what each becomes under the rulings); Phase 16 closes the first-prototype subset |
| §3 Non-goals for the initial version (seven) | Positioning (Is / Is not); "Not in the First Prototype, and Not in This Roadmap" |
| §4 High-level architecture; architectural separation | Architecture Overview (diagram, component table, terms); Phases 4, 5, 6, 10. **By ruling** (S1, S3): the ingester is removed, the planner is outside |
| §5.1 Initial input | **By ruling** (S3): not built. The manual goes to the LLM (Phase 8 trial; Phase 16 user guide) |
| §5.2 Structured documentation entities | **By ruling** (S3): not built. The catalog's pages, features and relations (Phase 6) |
| §5.3 Grounding and factual correctness | Core Philosophy ("Grounded or flagged"); Phase 7 (`references`, `needsReview`, the report); Phase 8 (`AUTHORING.md`). **By ruling** (S1, S3): the author's duty |
| §6 Plugin metadata API (intro) | Phase 6; Repository Layout |
| §6.1 Parameter metadata | Phase 6 |
| §6.2 Page and section metadata | Phase 6 |
| §6.3 Feature metadata | Phase 6 |
| §6.4 Preset metadata | Phase 6; Reuse Inventory |
| §6.5 Demo scenarios and capabilities | Phase 6 |
| §6.6 No screen-coordinate metadata | "Key design decisions fixed by the plan and the rulings"; Phase 6; Phase 8 (the catalog's schema); Cross-Cutting Constraints |
| §7 VST hosting and control (intro) | Architecture Overview; Phases 1, 5 |
| §7.1 Dedicated host versus existing DAW | "Dedicated host versus existing host"; Phase 1; Q1 |
| §7.2 Parameter control | Phase 1 (measured); Phase 5 (built) |
| §7.3 Automation and UI synchronisation | Core Philosophy; Phase 1; Phase 5 |
| §7.4 Parameter smoothing and ramps | Phase 5 (execution); Phase 7 (representation and validation) |
| §7.5 MIDI control | Phase 5 (initial actions); Phase 25 (possible later actions) |
| §7.6 Audio output | Architecture Overview (audio route, the four routes); D4; Phases 1, 5 |
| §8 Presentation control | Architecture Overview (examples and the four-rung preference order); Phase 5 (host and window operations); Phases 2, 3, 11, 12 |
| §9.1 Inputs to the planner | Phase 8 (what the author is given: the pack, and `AUTHORING.md`). **By ruling** (S1): the planner is outside |
| §9.2 Output from the planner | Phase 7 (the demo file: actions, narration, optional shots; D11); Phase 8 |
| §9.3 Demonstration quality | Core Philosophy; Phase 8 (`AUTHORING.md`); Phase 7 (static warnings); Phase 26 (measured) |
| §9.4 Demo types | Phase 8 (the short feature walkthrough); Phase 22 (all seven) |
| §9.5 Planner constraints | Phase 7 (eight enforced by the validator); Phase 8 (all eleven in `AUTHORING.md`, each with who enforces it) |
| §10 Execution-plan format | Phase 7 |
| §10.1 Timeline semantics | Phase 7 (the timeline chapter of `FORMAT.md`); D5 |
| §11 Plan validation | Phase 7; Core Philosophy. **By ruling**: the approval step is removed (S4); the last check takes a reduced form (S3) |
| §12 Narration generation (intro) | "Key design decisions fixed by the plan and the rulings"; Phases 7, 14 |
| §12.1 Narration script structure | Phase 7 (the `narration` section) |
| §12.2 Separate voice generation | Phase 14. **By ruling** (S2): no speech adapter; supplied audio is imported |
| §12.3 Synchronisation | Phase 14 |
| §13.1 Capture requirements | Phase 9 |
| §13.2 OBS and alternatives | Phase 1 (probe; Q12 overturned toward FFmpeg ddagrab, OBS not used); Phase 9 (ddagrab); Q12 |
| §13.3 Capture reliability | Phase 9 |
| §14 Video assembly and post-production | Phase 15 (initial features); Phases 22, 23 (later enhancements) |
| §15 User workflow | Phase 16 (the ten steps: which the application does, which happen outside); Phase 4 (CLI scaffold); Phase 24 (graphical editor) |
| §16 Project structure and artifacts | Repository Layout; Phase 4 (twelve kinds kept, two through `provenance`, one removed) |
| §17 Platform | Architecture Overview (platform: Windows only); "Not in This Roadmap" (user ruling 2026-12-15) |
| §18 Reliability, observability and recovery | Phase 10 |
| §19.1 Plugin control tests | Phases 1, 5 |
| §19.2 MIDI tests | Phase 5 |
| §19.3 Documentation / planner tests | Phase 7 (static demonstration warnings); Phase 8 (the trial: schema conformance, valid IDs, no invented controls). **By ruling**: the extraction test is removed (S3); the grounding test takes a reduced form (Phases 7, 26) |
| §19.4 Capture / render tests | Phase 9 (capture half); Phase 15 (render half) |
| §19.5 End-to-end acceptance test | Phase 16; Phase 18 (repeated with the second plugin) |
| §20 Key technical risks and decisions to research | "The plan's research questions" (R1 to R28, each with its phase or its ruling) |
| §21 Recommended implementation sequence, Milestones 1 to 7 | Dependency Graph (milestone map); the phases it names |
| §22 Suggested initial technology direction | "Technology direction" |
| §23 Important product decisions | Decisions (Q1 to Q9); Core Philosophy ("do not over-build") |
| §24 Final direction | Core Philosophy; Positioning; Phase 1; Phase 16 |

### The addendum (Plugin Presentation API and Demo Host Integration)

| Addendum section | Carried by |
|---|---|
| §1 Purpose | Core Philosophy; Architecture Overview; Parts C and E |
| §2 Architectural overview | Core Philosophy (three control domains); Architecture Overview |
| §2.1 Architecture | Architecture Overview (the five-layer mapping). **By ruling** (S1): the top layer is outside the application |
| §2.2 Separation of responsibilities | Architecture Overview |
| §3 Plugin Presentation API contract | Phase 2 |
| §3.1 Stable semantic identifiers | Phase 2 |
| §3.2 Presentation element types | Phase 2; later types: "Not in the First Prototype" |
| §3.3 Element metadata | Phase 2 |
| §4 API operations: §4.1 discovery, §4.2 state inspection, §4.3 action execution, §4.4 state setting, §4.5 capability discovery | Phase 2 (specified); Phase 3 (a representative set proved); Phase 11 (implemented) |
| §5 Presentation state and synchronisation: §5.1 state notifications, §5.2 action completion, §5.3 UI thread requirements | Phase 2 (specified); Phase 3 (proved); Phase 11 (implemented); Phase 12 (host side) |
| §6 Semantic highlighting | Phase 2 (specified); Phase 3 (proved); Phase 11 (the highlight renderer) |
| §7 Relationship between presentation elements and VST parameters | Architecture Overview (the five-step parameter path); Phase 2; Phase 11 (`relatedParameters`); Phase 12 |
| §8 Plugin and host lifecycle | Phase 2 (specified); Phase 3 (proved); Phase 11 (lifecycle tests) |
| §8.1 Initial state | Phase 12 (the eight steps before every recording) |
| §8.2 Restoration | Phase 2; Phase 11 (capture / restore); Phase 12 |
| §9 Native implementation and VST3 integration | Phase 2 (C++ proposal); Phase 3 (proof of concept) |
| §9.1 Separation from MCP | Architecture Overview (Processes); "Key design decisions fixed by the plan and the rulings"; Phase 12. **By ruling** (S1): no MCP server exists at all |
| §10 Demo host API and MCP integration | Phase 12 (the eight operations, as host API operations and CLI commands). **By ruling** (S1): not surfaced through MCP |
| §10.1 Demo plan integration | Phase 7 (schema and timing classes); Phase 12 (validated and executed) |
| §11 Error handling and reliability | Phase 2 (error codes); Phase 12 (failure rules); Phase 10 |
| §12 Security and robustness | Phase 2 (rules); Phase 11 and Phase 17 (tested by the conformance probe) |
| §13 Plugin SDK and documentation | Phase 17; Phase 11 (schema source) |
| §14.1 Interface tests | Phase 11; Phase 17 (as the conformance probe) |
| §14.2 Behaviour tests | Phase 11; Phase 13 (panels); Phase 19 (scroll-to-element) |
| §14.3 Lifecycle tests | Phase 3; Phase 11 |
| §14.4 Audio and threading tests | Phase 3; Phase 11 |
| §14.5 Demo host integration tests | Phase 12 ("surfaced to the demo planner" read under S1) |
| §14.6 Acceptance criteria (ten) | Phase 12 (items 2, 3, 4, 6, 7, 8, 9); Phase 13 (items 1, 5); Phase 17 (item 10) |
| §15 Implementation roadmap, Phases A to E | Dependency Graph (milestone map): A = Phase 2, B = Phase 3, C = Phases 11 and 13, D = Phase 12, E = Phases 17, 19, 20. **By ruling** (S1): Phase D's MCP item is removed |
| §16 Design principles (ten) | Core Philosophy (verbatim list, binding on the named phases; principle 9 read under S1) |
| Proof of Concept Requirement | Phase 3; Core Philosophy |

## Review notes

Drafted 2026-12-13 from the plan and a repo survey of the same day, then rewritten the same day to the user's
sixteen answers and four scope rulings. Not yet challenged: the workflow's roadmap challenge stage has not run on
this file, and no probe has measured any claim in it.

Where this roadmap goes beyond the plan, so a reviewer can accept or strike each item:

- **Phase 8** (authoring pack and external-LLM trial) is not in the plan. It follows from S1: with the LLM outside,
  the application has to hand it the format and the valid names, and the assumption that this is enough needs a
  test.
- **`FORMAT.md`**, the optional file fields `references`, `needsReview`, `provenance`, `featureIds`, `demoType` and
  `shots`, and narration held in the same file as the actions (D11) are this roadmap's reading of S1 and S2.
- **The bar of five paste-back rounds** (Phases 8, 18, 22) is a proposal.
- **Phase 13** (panel coverage on Seraphis) exists because Profundum has no expandable panel; the addendum's
  acceptance criteria name panel expansion (Q11).
- **Phase 20** (effects and an audio input source) is not in the plan, which speaks of instruments; the user ruled
  it in (Q14).
- **Phase 26** (automated quality checks) expands one line of Milestone 7 into concrete checks; the list is a
  proposal for that phase's spec stage.
- **D1 to D12** are design proposals, each tied to the phase that confirms or overturns it.
- **Canvas composition** in Phase 15: Profundum's editor is 960 × 600 and the output is 16:9 (Q7), so the capture
  is placed on a background, never stretched.
- **The pre-roll sync slate** (D6) is one answer to the plan's question on capture latency; Phase 9 may find a
  better one.
- **The fixture plugin outside `plugins/`** (D10) follows from how this repo's lints walk `plugins/`.

Where this roadmap does less than the plan: only where a ruling says so, and every such item is a row of "Removed
or Moved by Ruling".

Known limits of this draft:

- Counts and facts in the Reuse Inventory were read on 2026-12-13; a phase's plan stage re-reads the files it
  depends on.
- Nothing here has been tried: host loading, UI synchronisation, capture, IPC, the custom-interface route and the
  in-frame popup route are all assumptions until Phases 1 and 3 report.
- The assumption S1 rests on, that an LLM writes a valid and useful demo file from the pack and the manual, is
  untested until Phase 8.
- The phase count is a sizing estimate. A phase whose spec stage finds it too large for one spec is split there,
  with the roadmap edited to match; none is merged to save effort.
