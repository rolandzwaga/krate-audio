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
