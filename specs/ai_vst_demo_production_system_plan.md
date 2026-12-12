# AI-Driven VST Demonstration Production System
## Technical concept and implementation-planning brief

**Status:** Initial architecture proposal
**Purpose:** Give a coding model enough context to develop a detailed software roadmap, investigate implementation options, and plan an initial prototype.
**Initial target:** Krate Audio's Profundum instrument plugin
**Intended scope:** Reusable across Krate Audio plugins and, where practical, across Windows, macOS and Linux.

---

## 1. Executive summary

Build a system that takes a plugin's user manual and machine-readable plugin metadata, plans a product demonstration with an LLM, operates the real plugin through host automation and MIDI, records the actual plugin UI and audio, generates a separate narration script, and assembles the result into a finished demonstration video.

This is **not** a text-to-video system. The video should show the real plugin running, with real parameter changes and real audio. AI is used to understand the documentation and plan a compelling demonstration; deterministic software executes that plan.

The system should ultimately be reusable across the Krate Audio plugin portfolio. A plugin update should make it possible to regenerate accurate demonstrations from updated documentation and metadata.

### Core design principle

**The LLM must not operate the plugin by clicking knobs or guessing screen coordinates.**

Sound-related controls should be driven through the VST host's programmatic parameter/automation interface. The plugin's own UI should reflect those parameter changes through its normal parameter-to-controller/UI synchronisation path. This applies to custom-drawn controls as well as conventional widgets.

The LLM should work with semantic parameter IDs and high-level actions. It should not need to know VST parameter indices, GUI geometry, mouse coordinates, or the plugin's internal implementation.

A small amount of presentation-level control may still be needed for visual-only actions such as changing pages, opening a preset browser, resizing a window, or showing a tooltip. Prefer explicit host/plugin APIs or a dedicated host control interface over generic coordinate-based GUI automation.

---

## 2. Goals

1. Read an HTML manual (and potentially other documentation formats).
2. Extract plugin concepts, features, controls, parameter relationships, pages and terminology.
3. Combine documentation with authoritative machine-readable metadata supplied by the plugin.
4. Generate a coherent demonstration outline and detailed execution plan.
5. Generate a separate narration script aligned to the demonstration timeline.
6. Load the real VST instrument in a controlled host environment.
7. Set plugin parameters through host automation/programmatic control.
8. Send MIDI notes, chords and sequences to demonstrate sound.
9. Record the real plugin UI and audio output.
10. Generate or import narration audio from the narration script.
11. Synchronise narration, screen recording, plugin audio, captions and transitions.
12. Export a finished video and retain intermediate assets and structured plans.
13. Support repeatable production and regeneration for multiple plugins and plugin versions.

## 3. Non-goals for the initial version

- Generating fake plugin footage using a generative video model.
- Having an LLM freely operate the GUI through visual guesswork.
- Building a general-purpose DAW.
- Automatically inventing musical performances without constraints or review.
- Replacing the existing plugin manual.
- Guaranteeing fully hands-off, publication-ready output on the first attempt.
- Supporting every possible VST host or plugin format in the first prototype.

The first version should prove the complete workflow with one instrument plugin and a short demonstration.

---

## 4. High-level architecture

The system is divided into distinct components with explicit contracts.

```text
                  ┌──────────────────────────┐
                  │ Plugin manual / docs     │
                  │ HTML initially          │
                  └────────────┬─────────────┘
                               │
                               ▼
                  ┌──────────────────────────┐
                  │ Documentation ingester  │
                  │ Parse, chunk, extract    │
                  └────────────┬─────────────┘
                               │
                               │
┌─────────────────────┐        ▼
│ Plugin metadata     │  ┌──────────────────────────┐
│ Parameter catalog   ├─►│ Knowledge / demo context │
│ Pages, presets, etc.│  │ Grounded plugin facts    │
└─────────────────────┘  └────────────┬─────────────┘
                                      │
                                      ▼
                           ┌──────────────────────────┐
                           │ LLM demonstration planner│
                           │ Outline + actions + VO   │
                           └────────────┬─────────────┘
                                        │
                                        ▼
                           ┌──────────────────────────┐
                           │ Plan validator           │
                           │ IDs, ranges, capabilities│
                           │ timing, safety checks    │
                           └────────────┬─────────────┘
                                        │
                                        ▼
                           ┌──────────────────────────┐
                           │ Demo execution engine    │
                           └──────┬───────────┬───────┘
                                  │           │
                      ┌───────────▼───┐   ┌───▼────────────────┐
                      │ VST host      │   │ Presentation       │
                      │ Parameter API │   │ control adapter    │
                      │ MIDI          │   │ Pages/window/etc.  │
                      └───────┬───────┘   └────────────────────┘
                              │
                              ▼
                      ┌───────────────────┐
                      │ Real plugin UI    │
                      │ Real audio output │
                      └─────────┬─────────┘
                                │
                                ▼
                      ┌───────────────────┐
                      │ Capture / OBS     │
                      │ Video + audio     │
                      └─────────┬─────────┘
                                │
                ┌───────────────┴────────────────┐
                ▼                                ▼
      ┌────────────────────┐          ┌────────────────────┐
      │ Narration script   │          │ Narration TTS      │
      │ from planner       │          │ or external model  │
      └──────────┬─────────┘          └──────────┬─────────┘
                 │                               │
                 └────────────────┬──────────────┘
                                  ▼
                       ┌────────────────────────┐
                       │ Video assembly         │
                       │ Sync, captions, titles │
                       └────────────┬───────────┘
                                    ▼
                       ┌────────────────────────┐
                       │ Finished demo video    │
                       │ MP4 + project assets   │
                       └────────────────────────┘
```

### Architectural separation

Keep these responsibilities separate:

| Component | Responsibility |
|---|---|
| Documentation ingester | Read manuals and extract structured documentation |
| Plugin metadata provider | Supply authoritative parameter and UI/page information |
| LLM planner | Decide what to demonstrate and how to explain it |
| Plan validator | Reject invalid or unsupported instructions |
| Demo execution engine | Execute validated actions deterministically |
| VST host adapter | Load plugin, set parameters, send MIDI, manage state |
| Presentation adapter | Handle visual-only host/plugin presentation actions |
| Capture controller | Record plugin video and audio |
| Narration generator | Turn script into speech, or integrate external TTS |
| Video compositor | Synchronise and assemble assets |
| Project manager | Store plans, assets, logs, versions and exports |

---

## 5. Documentation ingestion and knowledge model

### 5.1 Initial input

Start with HTML manuals. The initial example is the Profundum manual:

https://krateaudio.com/profundum/manual.html

Do not hard-code Profundum-specific assumptions into the general pipeline.

The ingester should:
- Fetch or accept a local copy of the manual.
- Extract headings, paragraphs, lists, tables, links, images and relevant captions.
- Preserve section hierarchy and source locations/anchors.
- Identify feature descriptions and parameter descriptions.
- Identify terminology and concepts that are not direct controls.
- Preserve enough provenance to trace generated claims back to documentation.
- Produce structured intermediate data suitable for retrieval and LLM context.

A later version may support Markdown, PDF, plain text and documentation repositories.

### 5.2 Structured documentation entities

Potential entities:

```ts
interface DocumentationSection {
  id: string;
  title: string;
  parentId?: string;
  sourceUrl?: string;
  sourceAnchor?: string;
  content: string;
  childSectionIds: string[];
}

interface DocumentedFeature {
  id: string;
  name: string;
  description: string;
  sectionId: string;
  relatedParameterIds: string[];
  relatedFeatureIds: string[];
  demonstrationIdeas?: string[];
}

interface DocumentedConcept {
  id: string;
  name: string;
  explanation: string;
  sectionId: string;
  relatedFeatureIds: string[];
  relatedParameterIds: string[];
}
```

The exact schema should be designed during implementation planning. Avoid over-modelling before a first prototype.

### 5.3 Grounding and factual correctness

The planner must distinguish:
- Facts explicitly stated in the manual.
- Facts supplied by plugin metadata.
- Reasonable demonstration suggestions.
- Claims that are not supported by either source.

The system must not invent parameter behaviour, signal-flow details, technical specifications or product claims.

Generated narration should be traceable to source sections or metadata where possible. The validator should flag unsupported claims for review rather than silently accepting them.

---

## 6. Plugin metadata API

Because Krate Audio controls its plugin source code and shared framework, the preferred approach is to expose machine-readable metadata rather than ask an LLM to infer the plugin's structure from screenshots.

This should be a reusable metadata format or API shared by plugins.

### 6.1 Parameter metadata

Illustrative TypeScript shape:

```ts
interface DemoParameter {
  id: string;                  // Stable semantic ID
  name: string;
  description: string;
  page?: string;
  section?: string;

  normalizedRange: [number, number]; // Usually [0, 1]
  defaultNormalizedValue?: number;

  displayUnit?: string;
  displayFormat?: string;
  isAutomatable: boolean;
  isReadOnly?: boolean;

  relatedParameterIds?: string[];
  documentationSectionIds?: string[];
}
```

Important:
- Use stable semantic IDs in the demo protocol.
- Map semantic IDs to actual VST parameter IDs in the host/plugin adapter.
- Do not expose implementation-specific parameter indices to the LLM.
- Prefer normalized values in the execution protocol.
- Include display units and formatting information for narration/context, not to make the LLM calculate raw host values.
- Document discrete, boolean, enumerated and continuous parameter types explicitly.
- Identify read-only/output parameters so the planner does not try to set them.

For enumerated parameters, provide allowed values and their semantic names rather than treating them as arbitrary floating-point values.

### 6.2 Page and section metadata

```ts
interface DemoPage {
  id: string;
  name: string;
  description?: string;
  parameterIds: string[];
  documentationSectionIds?: string[];
}
```

This helps the planner group controls into meaningful walkthrough sections.

### 6.3 Feature metadata

Some important features are concepts or interactions rather than individual parameters. Represent these explicitly.

```ts
interface DemoFeature {
  id: string;
  name: string;
  description: string;
  relatedParameterIds: string[];
  relatedPageIds?: string[];
  documentationSectionIds?: string[];
  demonstrationHints?: string[];
}
```

### 6.4 Preset metadata

Where appropriate, expose a list of known presets and their intended demonstration use.

```ts
interface DemoPreset {
  id: string;
  name: string;
  description?: string;
  tags?: string[];
  useCases?: string[];
}
```

Preset loading should be a validated host/plugin action, not an instruction to click a preset browser entry.

### 6.5 Demo scenarios and capabilities

It may be useful for plugins to declare capabilities or suggested demonstrations, but the planner should remain able to create new demonstrations from the documented feature set.

```ts
interface DemoScenarioHint {
  id: string;
  title: string;
  description: string;
  relatedFeatureIds: string[];
  requiredParameterIds?: string[];
  suggestedMidiPatternId?: string;
}
```

Treat these as hints, not mandatory fixed scripts.

### 6.6 No screen-coordinate metadata

Do **not** add screen coordinates to the plugin metadata merely to support parameter demonstrations.

The expected control path is:

1. Demo execution engine requests a parameter change.
2. Host adapter applies it through the VST parameter/automation mechanism.
3. Plugin receives the change through its normal parameter system.
4. Plugin UI updates from plugin state/controller notifications.
5. Capture system records the real UI.

Custom-drawn controls are no different in principle: if they are correctly connected to the plugin's parameter model, they should reflect host-originated changes.

The plugin UI should not need to know that a demo is being recorded.

---

## 7. VST hosting and control

This is a central engineering decision and should be researched early.

### 7.1 Dedicated host versus existing DAW

Investigate two routes:

**Option A — Dedicated lightweight VST host**
- Purpose-built for repeatable demonstrations.
- Can expose a clean control API to the execution engine.
- Can manage plugin loading, MIDI, parameter changes, audio routing and window state.
- Avoids DAW complexity and unpredictable project state.
- Requires implementing or integrating VST hosting correctly.

**Option B — Existing host controlled externally**
- Reuse an existing VST host/DAW.
- Investigate automation APIs, scripting, MIDI input, plugin loading and reproducible project/session handling.
- May be faster for the first proof of concept.
- May introduce host-specific constraints and less deterministic operation.

The implementation roadmap should compare these options based on:
- VST3 support and licensing constraints.
- Cross-platform support.
- Parameter automation/control access.
- MIDI injection.
- Plugin state/preset loading.
- Audio routing and capture.
- Window management.
- Headless or unattended operation.
- Stability and maintainability.
- Ease of automated testing.

Do not assume a particular host has a sufficiently accessible control API without verifying it.

### 7.2 Parameter control

The execution engine should call a host adapter using semantic parameter IDs:

```ts
interface PluginControl {
  setParameter(
    semanticParameterId: string,
    normalizedValue: number,
    options?: {
      rampDurationMs?: number;
    }
  ): Promise<void>;

  getParameter(
    semanticParameterId: string
  ): Promise<number>;

  loadPreset(presetId: string): Promise<void>;

  resetToKnownState(): Promise<void>;
}
```

This is illustrative, not a mandated API.

The host adapter is responsible for translating semantic IDs into actual VST parameter IDs and using the correct host/plugin communication mechanism.

### 7.3 Automation and UI synchronisation

Verify the full round trip:
- Host-originated parameter change reaches the plugin.
- Plugin internal state updates.
- Custom GUI controls update.
- Displayed values update.
- Automation gestures and begin/end notifications are handled correctly where required by the chosen API.
- Parameter changes are applied on the correct thread according to the plugin format and host architecture.

Do not assume that changing an internal DSP variable directly is equivalent to host automation. Use the supported host/plugin parameter pathway.

### 7.4 Parameter smoothing and ramps

Actions should support transitions, not only instantaneous value changes.

For example:
- Set a parameter immediately.
- Ramp a parameter from current value to target over N milliseconds.
- Hold a value for a duration.
- Sweep a parameter back and forth.
- Change several parameters together.

The host/plugin may apply its own smoothing. The demo engine should distinguish requested automation duration from any plugin-internal smoothing or display lag.

### 7.5 MIDI control

The host adapter must support deterministic MIDI input for instruments.

Required initial actions:
- Note on.
- Note off.
- Chord.
- Sequence of timestamped events.
- Velocity.
- Channel where relevant.
- Note duration.
- Silence/wait.

Possible later actions:
- Pitch bend.
- Modulation wheel.
- Sustain pedal.
- Aftertouch.
- Program change, if supported.
- MIDI CC mappings, where relevant.

Example:

```ts
interface MidiEvent {
  timeMs: number;
  type: "noteOn" | "noteOff" | "controlChange" | "pitchBend";
  channel?: number;
  note?: number;
  velocity?: number;
  controller?: number;
  value?: number;
}
```

Use a deterministic MIDI timeline. Do not rely on manually playing a keyboard during an automated recording.

### 7.6 Audio output

The host should provide a reliable audio capture path. Determine whether the audio is captured:
- Directly from the host's audio output.
- Through a virtual audio device.
- Through OBS audio capture.
- Or through a dedicated audio render/capture path.

Prefer a deterministic capture route with known sample rate, channel layout and latency.

---

## 8. Presentation control

Parameter automation should handle almost all meaningful synth interaction. A separate presentation control interface is only for actions that are not sound parameters.

Examples:
- Select a plugin page/tab.
- Open or close a preset browser.
- Resize the plugin window.
- Open a settings panel.
- Show a tooltip or help overlay.
- Focus the plugin window.
- Set a known UI scale or theme.

Preferred order:
1. Explicit host API.
2. Dedicated control API exposed by the plugin or host.
3. Accessibility/UI automation where supported.
4. Coordinate-based GUI automation only as a last resort.

The LLM should issue semantic presentation actions such as `select_page("advanced")`, not mouse coordinates.

A plugin page selection action should not be confused with a VST parameter unless the page selection is genuinely represented as a parameter.

The system should be able to operate even if the only available presentation controls are a small set of host/window operations.

---

## 9. Demonstration planning with an LLM

### 9.1 Inputs to the planner

The planner receives:
- Plugin identity and version.
- Parsed manual sections.
- Extracted features and concepts.
- Parameter metadata.
- Page/section metadata.
- Available presets.
- Available execution actions and capabilities.
- Target video type and approximate duration.
- Optional editorial preferences (audience, tone, depth, musical style).

### 9.2 Output from the planner

Generate at least two linked artifacts:

1. **Execution plan** — machine-readable actions and timing.
2. **Narration script** — human-readable voiceover, with timing/segment references.

A third optional artifact is a **shot/visual plan** describing what should be visible during each segment.

### 9.3 Demonstration quality

The planner should understand that explaining a feature is not the same as demonstrating it.

For example, for a feature such as a stable sub oscillator:
- Play a suitable low note.
- Establish a baseline sound.
- Change the relevant synthesis parameter(s).
- Let the listener hear the difference.
- Explain what remained stable and why it matters.
- Optionally compare before and after.

The planner should select musical material that makes the feature audible. A feature should not be demonstrated with an unsuitable note or sequence.

### 9.4 Demo types

Plan for multiple video formats:
- Product overview / introduction.
- Full feature walkthrough.
- Individual feature deep dive.
- Preset showcase.
- Sound-design tutorial.
- Short promotional clip.
- New-version feature update.

The first prototype should produce one short feature walkthrough, not all formats.

### 9.5 Planner constraints

The LLM must:
- Use only declared parameter IDs and action types.
- Avoid unsupported controls or features.
- Respect parameter ranges and discrete values.
- Avoid contradictory parameter instructions.
- Provide sensible action durations and waits.
- Ensure MIDI note-offs are sent.
- Avoid leaving sustained notes active.
- Avoid excessive simultaneous changes that make cause and effect unclear.
- Generate narration that matches the actual sequence.
- Cite or internally reference documentation evidence for factual claims.
- Flag uncertain claims for human review.

---

## 10. Execution-plan format

The exact schema should be designed and versioned during implementation planning. The following is illustrative.

```ts
interface DemoPlan {
  schemaVersion: string;
  pluginId: string;
  pluginVersion?: string;
  title: string;
  targetDurationMs: number;
  segments: DemoSegment[];
}

interface DemoSegment {
  id: string;
  title: string;
  purpose: string;
  documentationReferences: string[];
  startTimeMs?: number;
  actions: DemoAction[];
  narrationSegmentId: string;
}

type DemoAction =
  | {
      type: "set_parameter";
      parameterId: string;
      value: number;
      rampDurationMs?: number;
    }
  | {
      type: "wait";
      durationMs: number;
    }
  | {
      type: "midi";
      events: MidiEvent[];
    }
  | {
      type: "load_preset";
      presetId: string;
    }
  | {
      type: "select_page";
      pageId: string;
    }
  | {
      type: "presentation";
      action: string;
      args?: Record<string, unknown>;
    }
  | {
      type: "capture_marker";
      marker: string;
    };
```

Prefer relative action timing within segments or an explicit global timeline, but choose one model and apply it consistently.

The execution engine, not the LLM, should own actual wall-clock scheduling and synchronisation.

### 10.1 Timeline semantics

Define precisely:
- Whether action timestamps are relative to segment start or video start.
- Whether actions execute sequentially or concurrently.
- How ramps overlap.
- How MIDI events are scheduled.
- How waits and settling time work.
- How failed actions affect the rest of the run.
- How capture markers map to narration and editing.

Do not let ambiguous timing semantics become an implementation detail.

---

## 11. Plan validation

Never execute raw LLM output directly.

Build a validator that checks:
- Schema version and structure.
- Plugin identity/version compatibility.
- Parameter IDs exist.
- Parameters are writable/automatable.
- Values are in range.
- Enumerated values are valid.
- Preset IDs exist.
- Page IDs exist.
- Action types are supported by the selected host adapter.
- MIDI events are valid.
- Notes are eventually released.
- Timelines are valid and not unintentionally contradictory.
- Durations are within configured limits.
- Required audio/capture conditions are met.
- Narration segment references exist.
- Claims in narration have documentation or metadata support, or are explicitly flagged for review.

Validation should produce actionable errors that can be fed back to the planner for correction.

The system should support a human approval step before execution, especially during early development.

---

## 12. Narration generation

The planner should create narration independently of the actual speech-generation system.

### 12.1 Narration script structure

Each narration segment should include:
- Stable segment ID.
- Text to be spoken.
- Related demo segment ID.
- Intended start/end or approximate duration.
- Pronunciation hints for unusual names/terms if needed.
- Optional delivery notes (pause, emphasis, tone).

Example:

```ts
interface NarrationSegment {
  id: string;
  demoSegmentId: string;
  text: string;
  estimatedDurationMs?: number;
  pronunciationHints?: Record<string, string>;
  deliveryNotes?: string;
}
```

### 12.2 Separate voice generation

The voiceover can be generated by a different model/service. The production system should not depend on one specific TTS provider.

Define an adapter interface for:
- Text input.
- Voice selection.
- Language/accent.
- Speech rate.
- Output format.
- Optional pronunciation dictionary.
- Result duration and metadata.

Store generated narration as separate audio assets.

### 12.3 Synchronisation

There are two sensible approaches:
- Plan approximate narration timing first, then fit TTS output into the timeline.
- Generate TTS first, measure actual durations, then adjust the final timeline.

The implementation should investigate both and select a robust approach.

Avoid speeding up or stretching speech excessively just to fit a predetermined timeline. Prefer adjusting waits, pauses and demonstration duration.

---

## 13. Video and audio capture

### 13.1 Capture requirements

Capture:
- Real plugin window.
- Real plugin UI updates.
- Real plugin audio.
- Optional host window only if useful.
- Optional system audio only when deliberately required.

The recording should exclude irrelevant desktop clutter and notifications.

### 13.2 OBS and alternatives

Investigate OBS Studio as the initial capture solution:
- Window capture.
- Audio capture.
- Scene/profile configuration.
- Programmatic start/stop.
- Recording status and error detection.
- Consistent resolution and frame rate.

Also evaluate direct capture or FFmpeg-based approaches where they offer advantages.

The system should record at a configurable resolution (for example 1920×1080 or 2560×1440) and frame rate.

### 13.3 Capture reliability

The recorder should verify:
- Recording actually started.
- Correct window/source is captured.
- Audio is present.
- Recording completed successfully.
- Output file exists and is readable.
- Capture duration is plausible.

If the host or plugin crashes, preserve logs and mark the run as failed rather than silently producing a broken output.

---

## 14. Video assembly and post-production

Use a deterministic compositor rather than asking a generative video model to fabricate plugin footage.

Investigate FFmpeg and/or a suitable editing/rendering library.

Initial assembly features:
- Combine screen recording and narration.
- Mix plugin audio and voiceover with configurable levels.
- Duck plugin audio under narration where appropriate.
- Preserve clear audible examples when narration pauses.
- Add opening title and closing card.
- Add section titles/transitions.
- Generate subtitles from the approved narration text.
- Add chapter markers where useful.
- Normalise or limit audio appropriately.
- Export MP4 with configurable resolution, frame rate and codec.

Later enhancements:
- Animated control highlights.
- Cropping/zooming into plugin sections.
- Callout labels.
- Branded intro/outro templates.
- Waveform or spectrum overlays.
- Side-by-side before/after comparisons.
- Automatically generated thumbnails.
- Multiple aspect ratios for web/social distribution.

Visual emphasis should be driven by semantic metadata or editor instructions, not by requiring the LLM to know absolute control coordinates. If a future feature needs to highlight a specific control, investigate a plugin-provided semantic overlay or a separate UI annotation layer. Do not make this a prerequisite for the first version.

---

## 15. User workflow

The eventual user-facing workflow should be simple:

1. Select a plugin.
2. Select or provide its manual.
3. Choose a demonstration type and approximate duration.
4. Generate a draft plan.
5. Review/edit the outline, execution plan and narration.
6. Validate the plan.
7. Run the demonstration.
8. Generate or import voiceover.
9. Preview the assembled video.
10. Regenerate individual sections or export the finished video.

The system should preserve intermediate artifacts so that changing narration does not require rerunning the plugin, and changing a single demonstration segment does not necessarily require regenerating everything.

A command-line interface is sufficient for the first prototype. A graphical project editor can come later.

---

## 16. Project structure and artifacts

A project should retain:
- Source manual or manual URL.
- Parsed documentation.
- Plugin metadata snapshot.
- Plugin version/build identity.
- LLM prompts and model identifiers.
- Generated plan.
- Validation report.
- Approved execution plan.
- Execution logs.
- Raw screen recording.
- Raw plugin audio, if captured separately.
- Narration text.
- Generated voiceover audio.
- Captions/subtitles.
- Video assembly configuration.
- Final rendered video.

Illustrative project layout:

```text
demo-project/
  project.json
  source/
    manual.html
  metadata/
    plugin-metadata.json
  documentation/
    parsed-manual.json
  planning/
    demo-plan.json
    narration.json
    validation-report.json
  execution/
    execution-log.json
  media/
    screen-recording.mkv
    plugin-audio.wav
    narration.wav
    subtitles.srt
  render/
    assembly.json
    final-demo.mp4
```

Use a manifest with hashes/version identifiers so that outputs can be traced to the exact manual, plugin build, metadata and plan used to create them.

---

## 17. Cross-platform strategy

Krate Audio plugins run on Windows, macOS and Linux. The system should aim for cross-platform operation, but the first prototype should target one platform to reduce risk.

Separate platform-specific concerns behind adapters:
- VST host implementation.
- Window management.
- GUI/presentation automation.
- Audio device/capture.
- OBS integration where platform differences exist.

Keep the following platform-independent:
- Documentation ingestion.
- Plugin metadata schema.
- LLM prompts/planning.
- Plan schema and validation.
- Timeline model.
- Narration representation.
- Video assembly configuration where possible.

Investigate whether one hosting implementation can cover all target platforms or whether platform-specific host adapters are required.

---

## 18. Reliability, observability and recovery

The production system must be deterministic enough to rerun a demonstration.

Implement:
- Structured logs for every action.
- Action start/end timestamps.
- Parameter values before and after changes where available.
- MIDI event logs.
- Host/plugin lifecycle logs.
- Capture start/stop status.
- Audio/video asset validation.
- Clear error categories.
- Retry rules for safe operations.
- Cleanup that releases all MIDI notes and stops capture.
- Known initial plugin state before each segment or run.

The execution engine should support:
- Dry-run validation.
- Execute one segment.
- Execute complete plan.
- Resume/retry where safe.
- Re-run a segment from a known state.
- Human pause/abort.

A failed segment should not leave hanging notes, uncontrolled audio or a plugin in an unknown state.

---

## 19. Testing strategy

### 19.1 Plugin control tests
- Load target plugin.
- Set every automatable parameter through the host adapter.
- Verify readback where possible.
- Verify UI reflects host-originated changes.
- Test custom-drawn controls.
- Test discrete and continuous parameters.
- Test parameter ramps.
- Test preset loading and state reset.

### 19.2 MIDI tests
- Note-on/note-off correctness.
- Chords.
- Timestamped sequences.
- Velocity.
- No stuck notes after abort/failure.
- Timing consistency.

### 19.3 Documentation/planner tests
- Correct extraction of headings and parameter descriptions.
- Planner uses valid parameter IDs.
- Planner does not invent controls.
- Narration claims are grounded.
- Demo actions actually demonstrate the stated feature.
- Output conforms to the plan schema.

### 19.4 Capture/render tests
- Correct plugin window captured.
- Audio is present and not clipped.
- Voiceover synchronisation.
- Captions align with narration.
- Export is playable and has expected duration.
- Repeated runs produce structurally valid outputs.

### 19.5 End-to-end acceptance test

For the first proof of concept:
1. Ingest the Profundum manual.
2. Load Profundum in the selected host.
3. Set at least two parameters programmatically.
4. Confirm the UI reflects those changes without mouse interaction.
5. Play a deterministic MIDI phrase.
6. Record the actual plugin UI and sound.
7. Generate a narration script for the same demonstration.
8. Generate or import voiceover.
9. Assemble a short video.
10. Verify the result is understandable and technically correct.

---

## 20. Key technical risks and decisions to research

The coding model should explicitly investigate these questions before committing to an implementation.

### VST hosting
- What is the best practical way to host the target VST3 instruments programmatically?
- Is a dedicated host justified, or should the first version use an existing host?
- What libraries/frameworks are viable, actively maintained and compatible with the project's licensing and platform requirements?
- How can the host reliably set parameters and send MIDI?
- Can the host expose a clean local control API to a TypeScript application?

### Parameter/UI synchronisation
- What exact VST3 mechanisms should be used for host-originated parameter changes?
- How should controller/UI notifications be handled?
- What thread constraints apply?
- How should parameter automation gestures and ramps be represented?
- How can UI synchronisation be tested for custom controls?

### Presentation control
- Which actions truly require GUI control?
- Can page selection, window sizing and preset loading be exposed through the host or plugin?
- Can generic coordinate-based GUI automation be avoided entirely in the first version?

### Audio/video capture
- Is OBS the best initial capture solution?
- How can audio capture be made deterministic across platforms?
- How should capture latency be measured and corrected?
- What is the most robust rendering/mixing pipeline?

### LLM planning
- Which model/context strategy best handles a complete manual plus structured metadata?
- Should manual content be retrieved section-by-section rather than supplied wholesale?
- How should claims be grounded and checked?
- How should planner output be repaired after schema/semantic validation errors?
- How can musical demonstrations be judged for audibility and usefulness?

### Voiceover
- Which TTS services or local models provide natural narration and reliable pronunciation?
- How can actual speech durations be incorporated into the final timeline?
- How should voiceover be regenerated without rerunning the plugin recording?

### Packaging and orchestration
- Should orchestration be a TypeScript application with a native hosting process?
- How should the TypeScript process communicate with the host (local HTTP, WebSocket, IPC, stdio, etc.)?
- How should jobs, cancellation, progress and crash recovery work?

---

## 21. Recommended implementation sequence

Do not begin by implementing every component. Prove the riskiest assumptions early.

### Milestone 1 — Host-control spike

Build the smallest possible host experiment:
- Load Profundum.
- Set a parameter programmatically.
- Confirm the actual custom UI updates.
- Send MIDI.
- Capture audio.
- Capture the plugin window.

**Exit criterion:** Demonstrate that host automation drives the real UI and sound without GUI interaction for parameter changes.

### Milestone 2 — Deterministic demo runner

- Define a small execution-plan schema.
- Implement parameter changes, ramps, waits and MIDI.
- Add action logging and cleanup.
- Run a hand-authored demonstration repeatedly.

**Exit criterion:** The same plan produces a repeatable, valid recording.

### Milestone 3 — Metadata and documentation ingestion

- Define initial plugin metadata.
- Extract the Profundum manual into structured sections.
- Associate manual concepts with parameter IDs and pages.
- Preserve source references.

**Exit criterion:** The system has sufficient grounded context to describe the plugin and identify demonstrable features.

### Milestone 4 — LLM planning

- Generate a demonstration outline.
- Generate machine-readable actions.
- Generate narration segments.
- Validate and repair the plan.
- Add human approval.

**Exit criterion:** An LLM can produce a valid, useful short demonstration plan without inventing controls or unsupported behaviour.

### Milestone 5 — Voiceover and video assembly

- Integrate one TTS provider behind an adapter.
- Synchronise narration and capture.
- Mix plugin audio and voiceover.
- Add titles and subtitles.
- Export a finished video.

**Exit criterion:** Produce a complete short demonstration from manual to final MP4.

### Milestone 6 — Generalisation

- Add another Krate plugin.
- Reuse the same metadata and host interfaces.
- Identify plugin-specific exceptions.
- Refine shared metadata and action contracts.

**Exit criterion:** A second plugin can be onboarded mostly through metadata and configuration, without rewriting the production pipeline.

### Milestone 7 — Production quality

- Add visual callouts and zooms.
- Add multiple video formats.
- Add project editing and partial regeneration.
- Add cross-platform host/capture adapters.
- Add automated quality checks and publishing presets.

---

## 22. Suggested initial technology direction

These are candidates to investigate, not fixed decisions.

| Area | Candidate direction |
|---|---|
| Main orchestration | TypeScript |
| Host/control process | Native component appropriate to the existing plugin technology stack |
| Communication | Local IPC or localhost API |
| Plugin format | VST3 initially |
| Documentation | HTML parser plus structured extraction |
| LLM | Provider-independent adapter |
| Execution plan | Versioned JSON schema |
| Validation | Runtime schema validation plus semantic checks |
| MIDI | Host MIDI input or deterministic MIDI event injection |
| Capture | OBS Studio initially |
| Audio/video processing | FFmpeg initially |
| Narration | Pluggable TTS adapter |
| Project format | JSON manifest plus media assets |

The existing Krate Audio plugin framework and codebase should be inspected before choosing languages, libraries or host technology. Reuse shared infrastructure where it makes sense, but avoid coupling the orchestration application unnecessarily to plugin implementation details.

---

## 23. Important product decisions

The implementation roadmap should make explicit decisions about:

1. Whether the first host is dedicated or an existing DAW/host.
2. Whether the host process is embedded in the main application or runs separately.
3. Which platform is the first development target.
4. Whether plugin metadata is generated from existing parameter declarations or maintained separately.
5. Whether the first version supports only VST3.
6. Whether voiceover is generated automatically or supplied manually during the prototype.
7. Whether the first output is one fixed-format video.
8. Whether the initial planner generates a complete video or only one short feature demonstration.
9. How much human review is required before execution and publication.

Avoid prematurely solving all future requirements. The first milestone should validate the core technical assumption: **programmatic host parameter control can drive the real plugin UI and sound while a recording system captures the result.**

---

## 24. Final direction

The recommended design is an **LLM-planned, deterministically executed demonstration pipeline**.

The LLM understands the manual, chooses meaningful features to demonstrate, creates a structured action plan and writes narration. A validator checks that plan. A deterministic engine then controls the real VST through host automation and MIDI. The plugin's own UI reflects the parameter state, and the system records the real interface and sound. A separate voice-generation stage produces narration, and a compositor assembles the final video.

Do not make the LLM responsible for low-level GUI interaction. Do not require screen coordinates for parameter controls. Keep the LLM's interface semantic and stable.

The first engineering priority is a small host-control proof of concept with Profundum. Once that works reliably, the rest of the system can be built around it.

# Addendum: Plugin Presentation API and Demo Host Integration

## 1. Purpose

The VST automation interface is not sufficient for fully automated plugin demonstrations.

VST automation provides access to audio-related functionality such as parameters, presets, MIDI, and plugin state. However, a demonstration system also needs to control elements of the plugin's graphical user interface, including:

- Selecting tabs and pages.
- Opening and closing popups and menus.
- Expanding and collapsing panels.
- Scrolling to particular controls or sections.
- Displaying tooltips and contextual explanations.
- Highlighting controls and UI regions during demonstrations.
- Querying the current presentation state.
- Discovering which presentation operations a plugin supports.

Attempting to perform these operations through mouse coordinates, image recognition, or simulated mouse clicks would make the system fragile and unnecessarily dependent on the plugin's GUI implementation.

The solution is a dedicated, versioned **Plugin Presentation API**, implemented by plugins and controlled by the demo host.

This API is separate from the VST parameter interface but forms part of the overall plugin-to-host integration contract.

The design must support all Krate Audio plugins and should remain independent of any particular GUI framework or AI orchestration protocol.

## 2. Architectural Overview

The system has three distinct control domains.

| Domain | Responsibilities | Interface |
|---|---|---|
| Audio control | Parameters, MIDI, presets, plugin state | VST interface |
| Presentation control | Tabs, popups, panels, highlights, UI state | Plugin Presentation API |
| Demonstration orchestration | Demo plans, timing, recording, narration, execution | Demo host API / MCP |

The demo host acts as the integration point between these domains.

The AI planner and MCP client must never need to interact directly with the plugin's internal GUI implementation.

### 2.1 Architecture

The architecture consists of:

1. AI demo planner / MCP client.
2. Demo host orchestration layer.
3. VST host implementation.
4. Plugin Presentation API adapter.
5. Plugin implementation.

The AI planner produces semantic presentation actions. The demo host validates and schedules those actions, then translates them into requests through the Plugin Presentation API.

The plugin executes presentation operations using its own GUI implementation and reports the resulting state.

The plugin remains authoritative for its UI state.

### 2.2 Separation of Responsibilities

The VST interface remains responsible for anything that changes the actual sound or musical behaviour of the plugin.

The Presentation API is responsible for controlling how the plugin is displayed.

For example:

1. The host requests that the oscillator page be selected through the Presentation API.
2. The host requests that the waveform popup be opened through the Presentation API.
3. The host changes the waveform parameter through VST automation.
4. The plugin updates its UI to reflect the new parameter value.
5. The host requests that the popup be closed.

The Presentation API must not become an alternative parameter automation mechanism.

Where a UI operation has an associated audio parameter, the parameter interface remains the source of truth for the audio value.

## 3. Plugin Presentation API Contract

Every plugin intended to work with the demo host must implement the shared Presentation API contract.

The contract consists of:

- A versioned interface.
- Presentation element discovery.
- Presentation state inspection.
- Presentation action execution.
- Capability discovery.
- State-change notifications.
- Error and lifecycle handling.

The contract must be defined independently of the plugin's GUI framework.

A plugin can use JUCE, a custom GUI implementation, or another framework without changing the externally visible API.

### 3.1 Stable Semantic Identifiers

All presentation elements must have stable semantic identifiers.

Identifiers describe the purpose of an element rather than its implementation.

Good examples:

- `main.oscillator_tab`
- `main.filter_tab`
- `main.envelopes_tab`
- `oscillator.waveform_popup`
- `oscillator.routing_panel`
- `filter.filter_type_popup`
- `filter.cutoff_control`
- `modulation.matrix_tab`

Avoid identifiers based on:

- GUI component class names.
- Internal widget hierarchy.
- Memory addresses.
- Screen coordinates.
- Component indexes.
- Temporary implementation details.

Identifiers should remain stable across GUI redesigns as long as the underlying feature retains the same meaning.

If an element is removed or its semantic meaning changes, the schema version or element metadata must communicate the change.

### 3.2 Presentation Element Types

The initial contract should support these element types:

| Type | Description |
|---|---|
| `tab` | Selectable tab or page |
| `popup` | Popup menu, selector, or dropdown |
| `panel` | Expandable or collapsible panel |
| `section` | Logical section of the UI |
| `control` | A visible control associated with a plugin parameter |
| `tooltip` | Contextual explanatory UI |
| `scroll_container` | A scrollable UI region |
| `region` | A semantic visual region that can be highlighted |

Additional element types can be introduced in later API versions.

Elements may have parent-child relationships. For example, a waveform popup belongs to the oscillator section.

The API should expose enough hierarchy to allow the host to understand relationships without exposing the complete internal GUI component tree.

### 3.3 Element Metadata

Each element should expose relevant metadata:

- Stable identifier.
- Element type.
- Human-readable label.
- Description.
- Parent element, if applicable.
- Supported actions.
- Current state, where meaningful.
- Related parameter identifiers, where applicable.
- Optional tags or semantic categories.

Example:

```json
{
  "id": "oscillator.waveform_popup",
  "type": "popup",
  "label": "Waveform",
  "description": "Selects the oscillator waveform",
  "parent": "main.oscillator_tab",
  "actions": ["open", "close"],
  "relatedParameters": [
    "oscillator.waveform"
  ]
}
```

The related parameter identifier is informational. Changing the actual waveform must still use the VST parameter interface.

## 4. API Operations

The Presentation API should expose a small set of generic operations rather than a separate hardcoded method for every possible UI element.

### 4.1 Discovery

`get_presentation_schema`

Returns the plugin's available presentation elements, their metadata, supported actions, and relationships.

The schema should include:

- API version.
- Plugin identifier.
- Schema revision.
- Element definitions.
- Supported action types.
- Relevant capability information.

The host should be able to cache the schema for the duration of a plugin session.

The plugin must provide a way to identify schema changes, such as a schema revision or equivalent version identifier.

### 4.2 State Inspection

`get_presentation_state`

Returns the current presentation state.

This should include relevant state such as:

- Selected tab.
- Open popups.
- Expanded panels.
- Visible sections.
- Scroll positions, where supported.
- Active highlights.
- Current presentation mode, if applicable.

Example:

```json
{
  "selectedTab": "main.oscillator_tab",
  "elements": {
    "oscillator.waveform_popup": {
      "open": false
    },
    "oscillator.routing_panel": {
      "expanded": true
    }
  }
}
```

The host should be able to request the complete presentation state or a subset of elements.

### 4.3 Action Execution

`perform_presentation_action`

Executes a supported action against a semantic element identifier.

The initial action vocabulary should include:

| Action | Description |
|---|---|
| `select` | Select a tab or page |
| `open` | Open a popup, menu, or panel |
| `close` | Close a popup, menu, or panel |
| `expand` | Expand a section or panel |
| `collapse` | Collapse a section or panel |
| `highlight` | Visually emphasize an element |
| `clear_highlight` | Remove a highlight |
| `show_tooltip` | Display contextual information |
| `hide_tooltip` | Hide contextual information |
| `scroll_to` | Scroll an element into view |

Not every element supports every action.

The schema must advertise the actions supported by each element.

Example:

```json
{
  "elementId": "main.filter_tab",
  "action": "select"
}
```

Example with action parameters:

```json
{
  "elementId": "filter.cutoff_control",
  "action": "highlight",
  "arguments": {
    "style": "demo_focus",
    "durationMs": 2500
  }
}
```

The API should return an operation identifier and an initial status. Completion may be asynchronous.

### 4.4 State Setting

`set_presentation_state`

Allows the host to request multiple supported presentation-state changes in one operation.

Example:

```json
{
  "changes": [
    {
      "elementId": "main.oscillator_tab",
      "property": "selected",
      "value": true
    },
    {
      "elementId": "oscillator.routing_panel",
      "property": "expanded",
      "value": true
    }
  ]
}
```

The plugin must validate all requested changes.

The API must define whether a multi-change request is atomic. If atomic execution is not supported, the response must report the result of each individual change.

This operation is intended for presentation state only. It must not be used to change audio parameters.

### 4.5 Capability Discovery

`get_presentation_capabilities`

Returns the features supported by the plugin.

Possible capabilities include:

- Semantic tab selection.
- Popup control.
- Panel expansion.
- Semantic highlighting.
- Tooltip control.
- Scroll-to-element.
- Presentation-state inspection.
- Presentation-state restoration.
- Asynchronous action completion.
- Presentation event notifications.

Capabilities should be explicit rather than inferred from the presence or absence of particular UI elements.

## 5. Presentation State and Synchronization

The plugin is the authoritative source of its actual presentation state.

The host may request state changes, but must not assume that those changes have succeeded until it receives confirmation or queries the resulting state.

For example, requesting that a popup open does not guarantee that it is open. The editor may not exist, the element may not be available in the current mode, or the request may fail.

### 5.1 State Notifications

The API should support notifications for relevant state changes.

Initial event vocabulary:

- `presentation_state_changed`
- `selected_tab_changed`
- `element_visibility_changed`
- `action_completed`
- `action_failed`
- `schema_changed`

Events should include:

- Event type.
- Element identifier, where applicable.
- Resulting state, where applicable.
- Operation identifier, where applicable.
- Error information, where applicable.

The host should be able to query the complete state at any time. Event delivery must not be the only way to discover state.

### 5.2 Action Completion

Presentation actions must support asynchronous completion.

A request should return an operation identifier and a status such as:

- `accepted`
- `pending`
- `completed`
- `failed`
- `cancelled`

The host should be able to query an operation's status.

Actions should support timeouts and cancellation where practical.

The plugin must not report successful completion until the requested state has actually been applied.

### 5.3 UI Thread Requirements

All presentation operations that mutate the GUI must execute on the plugin's UI thread.

The API must never require GUI work to execute on the audio processing thread.

The implementation must be safe when requests originate from the host, orchestration layer, or another non-UI thread.

No presentation operation may block audio processing.

## 6. Semantic Highlighting

Semantic highlighting is a particularly important capability for automated demonstration videos.

The plugin knows the position and appearance of its own controls. It should therefore implement highlighting internally instead of requiring the host to draw arbitrary overlays over the captured screen.

Example request:

```json
{
  "elementId": "filter.cutoff_control",
  "action": "highlight",
  "arguments": {
    "style": "demo_focus",
    "durationMs": 2500
  }
}
```

The plugin is responsible for rendering the highlight in a way that fits its visual design.

Benefits include:

- Correct positioning regardless of window size.
- Correct positioning under display scaling.
- Consistency across operating systems.
- Compatibility with GUI redesigns.
- Consistent styling with the plugin's existing visual language.
- No dependency on screen coordinates.

The initial contract should define:

- Named highlight styles.
- Optional duration.
- Persistent highlights.
- Highlight removal.
- Multiple simultaneous highlights, if supported.
- A `clear_all_highlights` operation.

The host must be able to clear all demonstration highlights to ensure that no temporary visual state leaks into subsequent scenes.

Highlighting is presentation-only and must not alter audio behaviour.

## 7. Relationship Between Presentation Elements and VST Parameters

Presentation elements may be associated with VST parameters.

This relationship is useful for the demo planner because it can understand which visible control corresponds to which audio parameter.

Example:

```json
{
  "id": "filter.cutoff_control",
  "type": "control",
  "label": "Cutoff",
  "relatedParameters": [
    "filter.cutoff"
  ],
  "actions": [
    "highlight",
    "scroll_to"
  ]
}
```

The actual parameter value must always be read and changed through the VST parameter interface.

The plugin's GUI must update normally when parameter values change through automation.

The Presentation API must not introduce a second parameter state or bypass the plugin's normal parameter-change handling.

The demo host should be able to combine presentation and parameter operations in a single demonstration step.

For example:

1. Select the filter tab.
2. Highlight the cutoff control.
3. Explain the cutoff parameter in narration.
4. Change the cutoff through VST automation.
5. Play a MIDI note or sequence.
6. Clear the highlight.

## 8. Plugin and Host Lifecycle

The contract must explicitly define behaviour around editor creation and destruction.

Presentation operations require an active editor unless a particular operation is explicitly documented as editor-independent.

The host must be able to determine:

- Whether an editor exists.
- Whether the editor is visible.
- Whether presentation operations are currently available.
- Whether a request is pending.
- Whether an element is currently available.

The plugin must return a clear error if an operation cannot be performed because the editor is unavailable.

The host must not assume that presentation state survives editor destruction unless the plugin explicitly supports presentation-state restoration.

### 8.1 Initial State

The demo host should establish a known presentation state before recording.

The initialisation process should:

1. Open the plugin editor.
2. Discover the presentation schema.
3. Query the current state.
4. Clear temporary highlights.
5. Close transient popups.
6. Select the required initial page.
7. Expand or collapse relevant panels.
8. Verify the resulting state.

The plugin should provide a reliable way to return to a predictable presentation state.

This may be implemented as a dedicated reset operation or as a documented set of state-setting operations.

### 8.2 Restoration

The host should be able to capture presentation state before a demonstration and restore it afterwards where supported.

This is particularly useful when the host is used for interactive plugin exploration in addition to video production.

## 9. Native Implementation and VST3 Integration

The Presentation API should be defined as a framework-independent C++ contract.

A shared SDK header should define:

- Interface identifiers.
- API version information.
- Element types.
- Action types.
- Capability flags.
- Request and response structures.
- Event structures.
- Error codes.
- Asynchronous operation semantics.

The implementation should be integrated with the VST3 plugin architecture.

A custom VST3 interface or another supported VST3 communication mechanism should be evaluated for exposing the contract between the host and the plugin's edit controller.

The implementation must take account of the distinction between the edit controller, component, and plugin view.

The precise transport and interface-discovery mechanism should be validated with a small proof of concept before being adopted across all plugins.

The public Presentation API contract must not depend on the chosen transport.

If necessary, the host may use a small adapter to translate the public contract into the underlying VST3 communication mechanism.

### 9.1 Separation From MCP

MCP is an external AI-facing interface. It should not be embedded into the VST plugin.

The architecture should remain:

- MCP server: exposes presentation operations to AI clients.
- Demo host: validates and translates requests.
- VST3 integration: communicates with the plugin.
- Plugin Presentation API: performs and reports presentation operations.

This keeps the plugin lightweight and avoids coupling the plugin SDK to MCP or any other orchestration protocol.

## 10. Demo Host API and MCP Integration

The demo host should expose the Presentation API through its own stable host-level operations.

Suggested MCP tools:

| Tool | Purpose |
|---|---|
| `get_presentation_schema` | Discover plugin presentation elements |
| `get_presentation_state` | Inspect current presentation state |
| `get_presentation_capabilities` | Discover supported operations |
| `perform_presentation_action` | Execute a semantic presentation action |
| `set_presentation_state` | Apply multiple presentation-state changes |
| `wait_for_presentation_operation` | Wait for asynchronous completion |
| `clear_all_highlights` | Remove temporary demonstration highlights |
| `reset_presentation_state` | Restore a predictable presentation state |

These tools should use the same semantic identifiers exposed by the plugin.

The MCP layer must not expose raw GUI component identifiers, screen coordinates, or framework-specific implementation details.

### 10.1 Demo Plan Integration

The structured demonstration plan should support presentation actions alongside parameter automation and MIDI events.

Example:

```json
{
  "id": "show_filter_cutoff",
  "description": "Demonstrate the filter cutoff control",
  "actions": [
    {
      "type": "presentation",
      "action": "select",
      "elementId": "main.filter_tab"
    },
    {
      "type": "presentation",
      "action": "highlight",
      "elementId": "filter.cutoff_control",
      "arguments": {
        "style": "demo_focus"
      }
    },
    {
      "type": "parameter",
      "parameterId": "filter.cutoff",
      "value": 0.75
    },
    {
      "type": "midi",
      "action": "play_note",
      "note": 36,
      "velocity": 100,
      "durationMs": 3000
    },
    {
      "type": "presentation",
      "action": "clear_highlight",
      "elementId": "filter.cutoff_control"
    }
  ]
}
```

The host must validate all referenced element identifiers and actions before execution.

The demo planner should use the discovered presentation schema rather than inventing identifiers.

Presentation actions should be scheduled on the same overall demonstration timeline as parameter changes, MIDI events, narration markers, and recording markers.

The host must distinguish between:

- Actions that must complete before the next action.
- Actions that can execute concurrently.
- Actions that have a fixed scheduled time.
- Actions that can be delayed until a visual transition completes.

For example, the host should wait for a tab selection to complete before recording a close-up of the newly selected page.

## 11. Error Handling and Reliability

The API must define explicit errors for at least:

- Unsupported API version.
- Unknown element identifier.
- Unsupported action.
- Invalid action arguments.
- Editor unavailable.
- Element unavailable.
- Action execution failure.
- Operation timeout.
- Operation cancelled.
- Schema revision mismatch.

Errors must include enough information for the host to decide whether to retry, skip the action, revise the demo plan, or abort the demonstration.

The host must not silently ignore failed presentation operations.

A failed action that affects the visual correctness of a scene should normally prevent that scene from being recorded.

## 12. Security and Robustness

The Presentation API is intended for local, controlled communication between the demo host and plugin.

Nevertheless, the implementation should:

- Validate all incoming identifiers and arguments.
- Reject unsupported actions.
- Bound string and collection sizes.
- Avoid arbitrary code execution or arbitrary method invocation.
- Avoid exposing internal pointers or memory addresses.
- Avoid blocking the audio thread.
- Avoid allowing presentation requests to modify unrelated plugin state.
- Handle editor destruction and plugin shutdown safely.

Only the defined semantic operations should be available to the host.

## 13. Plugin SDK and Documentation

The Presentation API should become part of the shared Krate Audio plugin SDK.

The SDK should include:

1. The public C++ interface definition.
2. Version and capability definitions.
3. Standard element and action types.
4. Request and response structures.
5. Event definitions.
6. Error codes.
7. A reference implementation or helper base class.
8. Documentation explaining implementation requirements.
9. A conformance test suite.
10. Example implementations.

Each plugin should maintain a presentation schema describing its available elements.

The schema may be generated dynamically from the plugin or assembled from structured metadata maintained alongside its GUI implementation.

The important requirement is that the schema reflects the actual capabilities of the running plugin.

The demo host should not need plugin-specific hardcoded UI knowledge.

## 14. Testing and Acceptance Criteria

The Presentation API is not complete until it can be tested independently of the video-generation system.

### 14.1 Interface Tests

- The host can discover the API version.
- The host can discover presentation capabilities.
- The host can retrieve the presentation schema.
- Every exposed element has a stable semantic identifier.
- Unsupported operations are reported correctly.
- Invalid identifiers are rejected.
- Schema revisions are detectable.

### 14.2 Behaviour Tests

- Selecting a tab updates the visible page.
- Opening and closing a popup works.
- Expanding and collapsing panels works.
- Scroll-to-element brings the requested element into view.
- Highlights appear on the correct controls.
- Highlights can be removed reliably.
- Presentation state queries return the actual UI state.
- State notifications reflect successful changes.
- Failed actions are reported accurately.

### 14.3 Lifecycle Tests

- Requests made before editor creation fail predictably.
- Requests made after editor creation work.
- Requests during editor destruction do not cause crashes.
- Editor recreation does not leave stale operation state.
- Unsupported presentation operations are handled gracefully.
- Plugin shutdown cancels or resolves pending operations safely.

### 14.4 Audio and Threading Tests

- Presentation operations never block the audio processing thread.
- Presentation operations are dispatched to the correct UI thread.
- Parameter automation continues to work while presentation operations are performed.
- Presentation actions do not inadvertently change audio parameters.
- Parameter changes continue to update the visible GUI correctly.

### 14.5 Demo Host Integration Tests

- The host can discover and cache a plugin's presentation schema.
- The host can execute presentation actions through its API.
- The host waits for required presentation actions to complete.
- The host can combine presentation actions with VST parameter automation.
- The host can combine presentation actions with MIDI playback.
- The host can restore a predictable initial presentation state.
- The host can clear all temporary highlights.
- Failed presentation actions are surfaced to the demo planner.
- Demo plans referencing nonexistent elements are rejected during validation.

### 14.6 Acceptance Criteria

The initial implementation is accepted when:

1. At least one Krate plugin implements the complete initial Presentation API.
2. The demo host can discover the plugin's presentation schema.
3. The demo host can select tabs and pages without mouse coordinates.
4. The demo host can open and close popups.
5. The demo host can expand and collapse panels.
6. The demo host can highlight semantic controls.
7. The demo host can query presentation state.
8. Presentation actions work alongside normal VST automation.
9. All presentation operations are safe with respect to audio and UI thread requirements.
10. The API has documented versioning, errors, lifecycle behaviour, and conformance tests.

## 15. Implementation Roadmap

### Phase A: Contract Design

- Define the public Presentation API.
- Define semantic identifiers and element metadata.
- Define the initial element types and action vocabulary.
- Define presentation state and event structures.
- Define asynchronous operation semantics.
- Define version negotiation and capability discovery.
- Define error codes and lifecycle behaviour.

**Deliverable:** Versioned Presentation API specification and C++ interface proposal.

### Phase B: VST3 Integration Proof of Concept

- Investigate the supported VST3 mechanisms for exposing the custom interface.
- Implement a minimal host/plugin communication proof of concept.
- Verify edit-controller and plugin-view lifecycle behaviour.
- Verify UI-thread dispatch.
- Verify asynchronous completion and error handling.
- Confirm that no presentation operation blocks audio processing.

**Deliverable:** Working VST3 host/plugin proof of concept.

### Phase C: Reference Plugin Implementation

Implement the API in one representative Krate plugin.

The implementation should cover:

- Tab selection.
- Popup control.
- Panel expansion.
- Presentation-state inspection.
- Semantic highlighting.
- State-change notifications.

**Deliverable:** Fully functional reference implementation.

### Phase D: Demo Host Integration

- Add presentation API discovery to the host.
- Implement the host-level presentation operations.
- Expose presentation tools through MCP.
- Add presentation actions to the structured demo plan.
- Add asynchronous operation tracking.
- Add presentation-state validation.
- Integrate presentation operations with recording and timeline execution.

**Deliverable:** Demo host can control plugin presentation without mouse coordinates.

### Phase E: SDK Rollout

- Extract common functionality into the shared plugin SDK.
- Add conformance tests.
- Document implementation requirements.
- Implement the contract in the remaining plugins intended for automated demonstrations.
- Add compatibility tests across supported operating systems.

**Deliverable:** Consistent Presentation API support across Krate Audio plugins.

## 16. Design Principles

The following principles are mandatory:

1. **Semantic, not positional:** The host controls named UI elements, never screen coordinates.
2. **Plugin-owned presentation:** The plugin implements and renders its own presentation changes.
3. **Separate audio and presentation state:** VST parameters remain the source of truth for audio behaviour.
4. **Discoverable capabilities:** The host discovers what a plugin supports rather than assuming it.
5. **Versioned contract:** The interface is explicitly versioned and supports compatibility checks.
6. **Asynchronous execution:** UI operations execute on the UI thread and never block audio processing.
7. **Observable state:** The host can query and verify the actual presentation state.
8. **Framework independence:** The contract is independent of the plugin's GUI framework.
9. **MCP independence:** MCP is a host-facing integration, not part of the plugin interface.
10. **Reusable beyond video:** The API should also support automated UI testing, documentation capture, plugin exploration, and other future tooling.

The Plugin Presentation API is a first-class part of the demo host architecture. It is not an optional workaround for a few awkward GUI controls.

### Proof of Concept Requirement

Before finalising the Presentation API implementation, a focused proof of concept is mandatory to validate the proposed integration with the VST3 architecture. In particular, it must establish how a custom plugin interface can be exposed by the edit controller and discovered and invoked by the host, how requests are communicated safely between the host and plugin, and how presentation operations are dispatched to the plugin's UI thread without blocking or interfering with audio processing. The proof of concept must also validate asynchronous operation completion, state reporting, and behaviour across editor creation, destruction, and recreation. This investigation should use a minimal plugin exposing a small representative set of operations, such as tab selection, popup control, and highlighting. The purpose is to identify any VST3-specific constraints or lifecycle complications before committing to the public C++ contract and rolling it out across the Krate Audio plugins. The public API should remain transport-independent so that findings from the proof of concept can inform the implementation without unnecessarily coupling the contract to a particular VST3 communication mechanism.
