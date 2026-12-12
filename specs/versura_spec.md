# Versura - Intelligent Drumloop Transformation VST --- Product and Technical Specification

**Document purpose:** Product/engineering specification for a separate
AI-assisted drumloop instrument/effect plugin. This document is intended
as input to another model that will produce a detailed software roadmap,
including neural-inference research and benchmarking.

**Status:** Product direction and major architectural choices are
agreed. Model selection, inference backend, detailed algorithms, UI
design, and implementation sequencing remain open for investigation.

------------------------------------------------------------------------

## 1. Product vision

Build a cross-platform VST plugin that accepts an ordinary,
already-mixed drumloop and turns it into a source-aware rhythmic
composition system.

The name of the plugin is Versura.

The user drops in a loop. The plugin analyses its timing and musical
structure, separates its drum components using neural networks, builds
an editable internal representation of the events, and generates
musically coherent variations, fills, breakdowns, transitions, and
longer arrangements.

This is not intended to be merely an automatic slicer or random loop
mangler. Its central purpose is to understand enough about the source
groove to transform it in musically useful ways while retaining the
character of the original recording.

The plugin should primarily transform and rearrange the source audio and
its separated stems. A bundled sample library may supplement the source
for additional events and fills. The architecture should remain
extensible towards more extensive resynthesis in a future version.

### Product principles

1.  **Source-aware:** Preserve and creatively reuse the user's original
    audio.
2.  **Musical rather than arbitrary:** Generate variations using
    rhythmic context, genre conventions, phrase structure, and event
    roles---not random slice permutations alone.
3.  **Neural separation first:** Use neural-network-based drum
    separation as the primary decomposition approach. Classical DSP may
    support analysis and cleanup but is not the preferred primary
    separator.
4.  **Hybrid audio generation:** Use original source audio and separated
    stems as the foundation, with optional library samples for
    supplementary events.
5.  **Two complementary workflows:** Provide both autonomous evolving
    playback and discrete user-directed variation/arrangement creation.
6.  **Cross-platform:** Windows, macOS, and Linux are first-class
    targets.
7.  **Offline and local:** Model inference and analysis should run
    locally. No cloud service should be required.
8.  **Deterministic and DAW-synchronised:** Playback and generated
    arrangements must behave predictably in a host.
9.  **Model-independent architecture:** The product must not be coupled
    to one neural model or inference runtime.
10. **Open source:** The plugin repository is MIT-licensed. Third-party
    code, weights, datasets, and assets retain their own licences and
    must be audited independently.

------------------------------------------------------------------------

## 2. Target user workflow

### 2.1 Basic workflow

1.  User loads or drags an audio drumloop into the plugin.
2.  Plugin analyses the loop:
    -   Tempo, beat, downbeat, meter and phrase boundaries.
    -   Transients and event onsets.
    -   Rhythmic subdivisions, swing and microtiming.
    -   Neural drum-stem separation.
    -   Event/instrument classification and confidence.
3.  Plugin presents the source waveform, detected events, estimated grid
    and source-style suggestion.
4.  User chooses a source genre (or accepts an automatic suggestion), a
    generation personality, a mode and creative intensity.
5.  Plugin generates variations and/or an evolving performance.
6.  User auditions, keeps, locks, replaces, edits and arranges the
    results.
7.  Plugin plays the selected result in sync with the DAW.

### 2.2 Source material

The primary input is an ordinary mixed drumloop, not pre-separated
stems. The loop may be stereo or mono and may contain: - Acoustic or
electronic drums. - Multiple overlapping drum instruments. - Layered
samples. - Compression, saturation, distortion and other processing. -
Reverb, delay and room/ambience. - Breakbeats and sampled recordings. -
Unusual or synthetic percussion.

The plugin must retain the original input as a fallback and source
asset. Separation must never result in the irreversible loss of audio
components that the model cannot confidently classify.

The initial product is focused on drumloops. Full-mix music input is a
possible future extension. If full-mix input is added, a separate
drum-isolation stage may be needed before the drum-specific separator.

------------------------------------------------------------------------

## 3. Product modes

Both modes are required.

### 3.1 Freeform / evolving mode

An autonomous mode that continuously produces rhythmic variation from
the source.

Expected behaviour: - Evolve the groove over time. - Introduce fills,
breaks, stutters, accents and rhythmic displacement. - Control how
frequently and how radically changes occur. - Maintain a recognisable
relationship to the source loop. - Allow the user to select a generation
personality and source genre. - Support deterministic playback from a
seed and settings. - Remain synchronised to host tempo and transport.

The mode should avoid uncontrolled randomness. Evolution should respect
bar and phrase boundaries, rhythmic roles and musical context. Provide
controls for variation intensity, density, complexity and change
frequency.

### 3.2 Variation / arrangement mode

Generate a collection of discrete variations, sections or arrangements
that the user can audition and curate.

Expected capabilities: - Generate individual bar, multi-bar and phrase
variations. - Generate fills, breakdowns, transitions, rebuilds and
alternate grooves. - Present multiple alternatives for auditioning. -
Keep/save selected variations. - Lock bars, phrases or sections so
regeneration does not alter them. - Regenerate only unlocked sections. -
Replace a selected bar or phrase without regenerating the entire
arrangement. - Arrange selected material into a longer structure. -
Preserve deterministic reproducibility using seeds and saved settings.

### 3.3 Arrangement generation

The system should be capable of turning a short source loop into a
longer arrangement. A representative 16-bar arrangement might be:

1.  Original groove / introduction.
2.  Groove development.
3.  Increased density or variation.
4.  Fill / transition.
5.  Breakdown.
6.  Sparse or fragmented section.
7.  Rebuild.
8.  Full groove with a new variation and ending fill.

This is an illustrative pattern, not a fixed arrangement template. The
arrangement engine should support configurable lengths and section
structures.

The user should be able to lock any chosen section and regenerate the
rest around it.

------------------------------------------------------------------------

## 4. Source genre and generation personality

These are separate concepts and must not be conflated.

### 4.1 Source genre

Source genre describes the musical style of the input and supplies the
rhythmic grammar used to interpret and transform it. The user must be
able to choose it manually. Automatic genre suggestion is desirable, but
the user can override it.

Initial genre profiles should include at least:

-   Deep House
-   Drum & Bass
-   Techno
-   Industrial Techno
-   Breakbeat
-   Broken Beat
-   IDM / Experimental Electronic

The architecture should make genre profiles extensible and parameterised
rather than hardcoding a small set of patterns.

Illustrative genre characteristics:

**Deep House** - Four-on-the-floor kick patterns. - Backbeat
snare/clap. - Offbeat open hats. - Shaker and closed-hat variations. -
Swing and subtle microtiming. - Controlled fills and transitions.

**Drum & Bass** - Breakbeat-derived rhythms. - Syncopated kick and snare
placement. - Ghost snares and grace events. - Fast hat activity and
rolling fills. - Half-time and double-time interpretations. -
Phrase-level break manipulation.

**Techno / Industrial Techno** - Repetitive mechanical pulse. - Strong
kick role. - Aggressive percussion and accents. - Irregular accents,
polyrhythmic elements and abrupt breaks. - Glitch, retrigger and
fragmentation possibilities.

**Broken Beat / IDM** - Irregular event placement. - Complex
subdivisions and displacement. - Micro-slicing and unpredictable but
structured transitions. - Polymetric or asymmetric patterns where
musically appropriate.

### 4.2 Generation personality

Generation personality describes how creatively the plugin transforms
the source, independently of its genre.

At minimum, provide a spectrum from conservative to experimental, with
clearly distinguishable personalities. Example personalities:

-   **Conservative:** Preserve the source groove and instrumentation;
    make subtle timing, accent and arrangement changes.
-   **Classic / genre-faithful:** Create variations consistent with the
    selected source genre.
-   **Creative:** More substantial rearrangements, syncopation, fills
    and phrase changes.
-   **Experimental:** Aggressive fragmentation, stutters, unusual
    subdivisions, reverse events, displacement and unexpected
    combinations.

Personality must influence actual transformation probabilities,
constraints and arrangement decisions. It must not be merely a cosmetic
preset name.

Examples of independent combinations: - Deep House + Experimental. -
Drum & Bass + Conservative. - Techno + Industrial / Experimental. -
IDM + Classic or Chaotic.

### 4.3 Genre inference

Automatic genre detection or suggestion is desirable, but should be
advisory. The user must retain control. The system should expose
uncertainty where appropriate rather than pretending to know the genre
with certainty.

------------------------------------------------------------------------

## 5. Audio decomposition and neural drum separation

Neural-network-based separation is a confirmed architectural preference
and a core subsystem.

### 5.1 Desired outputs

The target stem categories are:

1.  Kick
2.  Snare
3.  Hi-hats
4.  Toms
5.  Cymbals

Where supported, preserve an additional residual, ambience or
unclassified component. Do not discard material that does not fit the
five target classes.

The exact output taxonomy may be adjusted after model evaluation. The
system should support models with different output conventions and map
them into a stable internal representation.

### 5.2 Separation requirements

-   Accept stereo and mono input.
-   Preserve the original source audio.
-   Handle overlapping sounds and layered drum hits as well as possible.
-   Retain timing and transient sharpness.
-   Minimise bleed between stems.
-   Avoid destructive artefacts, phasing and missing energy.
-   Support a residual/unclassified signal or a mixture-consistency
    reconstruction strategy where technically feasible.
-   Report or internally retain confidence/quality information where
    available.
-   Permit a graceful fallback to the original source when separation
    quality is poor.

Perfect separation is not assumed to be possible. Shared frequency
content, overlapping hits, reverb, compression, distortion and mono
recordings create inherent ambiguity.

### 5.3 Separation and event transcription are complementary

The system must not rely on separated audio alone. It should combine:

-   Audio stems.
-   Transient/onset detection.
-   Instrument/event classification.
-   Timing and velocity/accent estimates.
-   A symbolic event representation.

This provides both source-preserving audio material and a structured
representation suitable for generation and editing.

The event representation should retain links to the original source
audio and, where possible, to the relevant separated stem.

### 5.4 Inference timing

Neural inference must run during loading/analysis or explicit
regeneration, not in the real-time audio callback.

Requirements: - Run analysis on a background worker. - Cache separated
stems and analysis results. - Avoid repeating separation when the user
changes a generation parameter. - Make cancellation and progress
reporting possible. - Avoid blocking the DAW audio thread. - Ensure all
playback in the audio callback is deterministic and real-time safe. - No
allocation, locks, file I/O, model execution or unbounded operations in
the audio callback.

### 5.5 Model-independent interface

Define a stable internal Source Separation Engine interface. Model
backends must be replaceable without rewriting the generation engine, UI
or renderer.

The interface should account for: - Input sample rate, channel count and
buffer format. - Model-specific sample-rate requirements and
resampling. - Output stem names and channel layouts. - Chunking, overlap
and reconstruction requirements. - Progress, cancellation and errors. -
Model version and provenance. - Resource requirements. -
Confidence/quality metadata, if provided. - Deterministic settings where
supported.

Do not assume every model produces the same stems or uses the same audio
conventions.

------------------------------------------------------------------------

## 6. Neural inference model research and benchmark programme

This is an explicit part of the project scope and must be included in
the software roadmap. Do not treat model selection as already settled.

### 6.1 Initial candidate shortlist

The first research/benchmark candidates are:

**A. Separate-and-Detect** - Research: "Separate-and-Detect: Unified
Drum Transcription and Stem Generation via Latent Diffusion" (2026). -
Five target drum stems: kick, snare, toms, hi-hats and cymbals. -
Combines source separation with onset/event detection. - Uses a latent
diffusion approach. - Research code and released model components have
been described as MIT-licensed; verify the exact current licence and
provenance of every code, checkpoint and dependency before
redistribution. - Potentially attractive because it combines two
important plugin capabilities. - Main concern: iterative diffusion
inference may be computationally expensive and the complete pipeline has
multiple model dependencies.

**B. LarsNet** - Research: Mezza et al., "Toward deep drum source
separation" (Pattern Recognition Letters, 2024). - Five dedicated U-Net
separators for kick, snare, toms, hi-hats and cymbals. - Trained using
StemGMD. - Reported faster-than-real-time inference in the research
context. - Published pretrained weights are CC BY-NC 4.0, so they must
not be assumed suitable for unrestricted redistribution in an MIT
project. - Retain as a research/quality/performance comparison.
Investigate whether separate permission or independently trained weights
are possible.

**C. BS-RoFormer** - General-purpose neural audio source-separation
architecture. - Worth benchmarking as an alternative. -
Architecture/code licence does not automatically establish the licence
of a particular checkpoint. - Verify checkpoint provenance, dataset
terms and redistribution rights.

**D. Mel-Band RoFormer** - General-purpose neural audio
source-separation architecture. - Worth benchmarking against
BS-RoFormer. - Verify the licence and provenance of the exact checkpoint
selected.

**E. Conventional U-Net baseline** - Include a conventional feed-forward
U-Net drum separator as a baseline. - It may be an existing suitably
licensed model or a small model trained for the benchmark. - Its purpose
is to provide a useful comparison against more complex architectures,
particularly for CPU inference.

This is a shortlist, not a final model selection. The roadmap should
permit adding or removing candidates based on licensing, availability,
quality and performance.

### 6.2 Licensing audit --- mandatory gate

The plugin repository is MIT-licensed, but third-party assets do not
become MIT-licensed merely by being included in the repository.

Audit each component independently:

-   Model architecture and implementation code.
-   Pretrained model weights/checkpoints.
-   VAE, vocoder and auxiliary model weights.
-   Training and evaluation datasets.
-   Preprocessing and inference dependencies.
-   Sample libraries and other audio assets.
-   Exported/converted model files.
-   Any code copied or adapted from research repositories.

Record: - Exact licence identifier and licence text. - Copyright and
attribution requirements. - Whether commercial use is permitted, even
though the plugin is currently free. - Redistribution rights for
binaries and weights. - Modification and derivative-work terms. -
Dataset restrictions and any restrictions that may affect trained
weights. - Required notices and source-code offers. - Model and
dependency provenance. - Any unresolved legal uncertainty.

Do not assume that a non-commercial licence is acceptable simply because
the plugin is currently free. The desired project distribution should
remain straightforward and compatible with the project's MIT licensing
intent. Prefer model assets with clear, permissive redistribution
rights. If a component cannot be redistributed, explicitly document the
limitation and consider an optional user-supplied model download only if
that is legally and operationally appropriate.

**Important distinction:** A model's source-code licence,
pretrained-weight licence, training-data licence and dependency licences
can differ. The complete inference pipeline must be audited.

### 6.3 Benchmark corpus

Build a representative corpus of approximately 30--50 loops for the
initial benchmark, expanding it as needed.

Cover: - Deep House. - Drum & Bass. - Techno. - Industrial Techno. -
Breakbeat and sampled breaks. - Broken Beat / IDM. - Acoustic/electronic
hybrid percussion. - Distorted, saturated and heavily compressed
drums. - Reverb-heavy and delay-heavy material. - Layered percussion and
dense hi-hat/cymbal patterns. - Stereo and mono material. - Different
tempos and loop lengths.

Where possible, include ground-truth multitrack stems so that separation
quality can be measured objectively. Clearly distinguish: - Ground-truth
test material with known source stems. - Real-world test material
without ground truth, assessed by listening and practical usefulness.

Ensure all benchmark audio can legally be used for development and
evaluation. Do not redistribute restricted material with the plugin.

### 6.4 Benchmark methodology

Run every candidate on the same input corpus and under controlled
conditions.

**Separation quality** - SDR/SI-SDR or other appropriate
source-separation metrics where ground truth exists. - Per-class scores
for kick, snare, toms, hi-hats and cymbals. - Bleed and leakage between
stems. - Transient preservation and onset smearing. - Missing or
duplicated events. - Artefacts, phasing and residual quality. - Stereo
image preservation. - Listening tests using both solo stems and
reconstructed mixes.

Do not use a single aggregate score as the sole selection criterion.
Kick/snare performance can hide poor hi-hat/cymbal separation.

**Event transcription** - Onset precision, recall and F-measure. -
Timing error in milliseconds. - Instrument classification accuracy. -
Velocity/accent estimation quality, if available. - Performance on dense
and overlapping events. - Distinguish beat detection from onset
detection: beats do not necessarily coincide with drum onsets.

**Runtime and resource performance** - Wall-clock inference time. -
Real-time factor (processing duration divided by audio duration). - Time
to analyse representative 4-, 8- and 16-bar loops. - Model load time. -
Peak RAM. - Model/checkpoint size and installed footprint. - CPU
utilisation and thread scaling. - GPU utilisation and memory, where
applicable. - Performance under repeated analyses. - Cancellation
responsiveness. - Stability under concurrent DAW playback.

**Practical usability** - Does the output make useful musical
transformations possible? - Are the separated stems cleaner or more
useful than the original mix for slicing and rearrangement? - Can the
original source be reconstructed or retained alongside the stems? - Does
the model behave acceptably on electronic/processed loops, not just
acoustic drum recordings?

### 6.5 Cross-platform benchmark matrix

Windows, macOS and Linux are mandatory targets.

The benchmark must not be run only on a high-end development machine.
Define representative hardware profiles, including ordinary
desktop/laptop CPUs and at least one lower-spec supported machine.

Test: - Windows x64. - macOS on Apple Silicon. - macOS on Intel if the
intended support matrix includes it. - Linux x64. - CPU-only execution
on every supported OS. - Optional GPU acceleration separately.

Do not make GPU availability a requirement for basic functionality. CPU
inference is the guaranteed baseline unless experiments demonstrate that
a model is impractical without acceleration.

### 6.6 Candidate selection criteria

The final model decision should balance: 1. Licence clarity and
redistribution rights. 2. Separation quality on electronic drumloops. 3.
Kick/snare quality. 4. Hi-hat/cymbal quality. 5. Transient preservation.
6. Inference time on ordinary CPUs. 7. Memory and binary footprint. 8.
Cross-platform deployment feasibility. 9. Integration complexity. 10.
Model stability, maintenance and provenance.

The roadmap should define explicit acceptance thresholds after an
initial baseline is measured. Do not invent thresholds before the
hardware and corpus are established.

### 6.7 Research deliverables

The inference research phase should produce: - Model and checkpoint
inventory. - Licence/provenance matrix. - Reproducible benchmark corpus
manifest. - Standalone benchmark runner. - Per-model quality and
performance results. - Listening-test results and example outputs. -
Cross-platform compatibility findings. - Deployment/runtime
recommendation. - Selected model or justified fallback. - Risks and
unresolved questions. - Recommendation on whether fine-tuning or
training a project-specific model is warranted.

------------------------------------------------------------------------

## 7. Inference runtime and deployment architecture

### 7.1 Runtime candidates

Investigate at least:

**PyTorch / LibTorch** - Useful for the initial prototype and direct use
of research implementations. - May reduce the effort needed to run
candidate research models. - Potentially large runtime and packaging
footprint. - Must remain outside the audio callback.

**ONNX Runtime** - Preferred long-term candidate for a common C/C++
inference interface if the selected model exports correctly. - Supports
CPU and multiple hardware execution providers. - Model export and
numerical equivalence must be tested rather than assumed. - Some model
operations, especially diffusion pipelines, may not export cleanly or
efficiently.

Do not commit to ONNX Runtime before testing model compatibility. The
roadmap should explicitly compare integration effort, runtime size,
performance and platform support.

### 7.2 Platform strategy

All three desktop operating systems are required:

-   Windows.
-   macOS.
-   Linux.

Initial deployment strategy should guarantee CPU inference across all
supported platforms. GPU acceleration is optional.

Investigate: - Windows CPU provider and optional DirectML/CUDA
possibilities. - macOS CPU execution and possible Core ML
acceleration. - Linux CPU execution and optional CUDA. - Binary and
model packaging per platform. - Runtime redistribution requirements. -
Code signing, notarisation and plugin validation implications. -
Architecture support (x64 and ARM64) according to the existing plugin
support matrix.

Do not create three divergent model implementations unless unavoidable.
Prefer one stable inference interface with platform-specific execution
providers underneath it.

### 7.3 Model packaging and updates

Define: - Whether models ship inside the plugin installer or as
separately installed assets. - Model versioning and compatibility. -
Model integrity checks. - Licence notices and attribution. - Cache
location and cache invalidation. - Upgrade and rollback behaviour. -
Optional model downloads, if used, without making cloud inference a
requirement. - Behaviour when model assets are missing or corrupted.

The plugin must be usable without network access after installation.

------------------------------------------------------------------------

## 8. Musical analysis subsystem

The analysis engine converts the source loop into musical and
audio-event information.

### 8.1 Timing and musical structure

Estimate: - Tempo and possible tempo alternatives. - Beat positions. -
Downbeat. - Meter/time signature where possible. - Bar boundaries. -
Phrase boundaries and repeated sections. - Subdivision grid. -
Swing/shuffle. - Timing deviations and microtiming.

Do not equate beat detection with transient detection. A beat can occur
without an onset, and drum onsets can occur between beats.

The user should be able to correct important analysis results manually,
particularly tempo, downbeat and loop/bar boundaries.

### 8.2 Transient and onset detection

Use a combination of suitable methods, potentially including: - Spectral
flux. - Energy changes. - Broadband transient detection. - Peak
detection. - Adaptive thresholds. - Neural onset detection where
available.

Detect events independently of the beat grid, then relate them to the
inferred musical grid. Preserve off-grid timing rather than forcing
every event onto a quantised position.

### 8.3 Event classification

Classify events into available drum roles: - Kick. - Snare/clap. -
Closed/open hi-hat where distinguishable. - Tom. - Cymbal/ride/crash. -
Other/unclassified percussion.

Classification may use stem membership, neural event detection,
transient features and context. Retain confidence rather than forcing
uncertain events into a category.

### 8.4 Event representation

Each event should support fields such as: - Stable event ID. - Onset
time in samples and/or seconds. - Position relative to beat, bar and
phrase. - Duration or playback region. - Instrument category and
confidence. - Velocity/accent estimate. - Source audio reference. -
Separated stem reference, if applicable. - Slice start/end and fades. -
Rhythmic importance. - Repetition frequency or pattern role. -
Relationships to surrounding events. - Original timing and any
transformed timing. - Provenance: original event, transformed event or
library-generated event.

The representation should preserve enough information to reconstruct and
edit variations without repeatedly analysing the audio.

------------------------------------------------------------------------

## 9. Rhythmic generation and transformation engine

The generation system should be musically contextual, reproducible and
extensible.

### 9.1 Initial transformations

Support: - Groove variations. - Accent and velocity changes. - Subtle
timing and microtiming changes. - Syncopation. - Ghost notes and
additional events where supported. - Fills. - Breakdowns and sparse
sections. - Slice rearrangement. - Rhythmic fragmentation. - Stutters
and retriggers. - Repetition and omission. - Reverse playback. -
Half-time and double-time interpretations. - Phrase-level evolution. -
Bar and phrase displacement. - Density changes. - Transition and rebuild
generation.

Transformations must respect the source genre, event roles, phrase
position and generation personality.

### 9.2 Avoid arbitrary randomisation

Do not build the generator around unconstrained random slice
permutation.

Use: - Genre-specific rhythmic grammars. - Event-role relationships. -
Musical importance and context. - Phrase-level structure. - Repetition
and variation patterns. - Constraints on density and rhythmic
continuity. - Model confidence to limit aggressive transformations when
classification is uncertain. - Seeded randomness for reproducibility.

The generator should understand, for example, that a kick, backbeat
snare and offbeat hi-hat have different structural roles in a Deep House
groove.

### 9.3 Genre grammar

Represent genre profiles as parameterised rules, distributions and
constraints. Avoid a design where each genre is a separate hardcoded
generator.

Genre profiles should govern: - Event-role probabilities. - Typical
subdivisions. - Syncopation. - Swing and microtiming. - Density. - Fill
placement and shape. - Phrase evolution. - Half-time/double-time
interpretation. - Permitted or favoured transformations.

### 9.4 Generation personality

Personality settings should modify the grammar and transformation
engine: - Transformation probability. - Maximum displacement. - Event
density changes. - Rhythmic complexity. - Fragmentation probability. -
Repetition and stability. - Fill complexity. - Degree of source
preservation.

The user should be able to control intensity independently of
personality.

### 9.5 Determinism

-   Use explicit generation seeds.
-   Same source, settings, model outputs and seed should produce the
    same result.
-   Save the settings and seed with generated variations.
-   Ensure host playback does not introduce uncontrolled variation.
-   Freeform evolution should be reproducible when its seed and state
    are restored.

------------------------------------------------------------------------

## 10. Hybrid audio model and rendering

The agreed audio-generation model is hybrid.

### 10.1 Primary source material

The plugin primarily uses: - Original mixed source audio. - Separated
drum stems. - Slices/events derived from the source.

The original mix remains available as a fallback and source-preserving
layer.

### 10.2 Supplementary sample library

A built-in sample library may add events that are difficult to derive
from the source, particularly: - Additional fills. - Transition
effects. - Accent hits. - Percussion layers. - Supporting one-shots.

Library events should complement the source rather than replace its
identity. The library must have clear redistribution licences and
appropriate attribution.

The renderer should distinguish source-derived events from
library-derived events.

### 10.3 Rendering capabilities

Investigate and support as appropriate: - Slice playback. - Stem
playback and mixing. - Start/end offsets. - Fades and anti-click
handling. - Reverse playback. - Retriggering and stutters. - Time
stretching. - Pitch shifting where musically useful. - Gain and velocity
scaling. - Pan and stereo handling. - Layering and event overlap. - Tail
and ambience preservation. - Seamless loop and phrase boundaries.

Time-stretch quality and algorithm choice require evaluation. Avoid
introducing artefacts simply to make every transformation possible.

### 10.4 Residual and reconstruction

Where a model provides residual output or mixture-consistency support,
investigate how to preserve ambience and material not represented by the
five stems.

Do not assume the five stems alone reconstruct the original loop.
Compare their sum with the source and document the reconstruction
strategy.

------------------------------------------------------------------------

## 11. DAW integration and real-time requirements

The plugin must behave as a reliable DAW instrument.

Requirements: - Host tempo synchronisation. - Host transport
synchronisation. - Bar/beat-aware playback. - Looping and arrangement
playback. - Predictable start/stop behaviour. - Handling of tempo
changes. - Handling of transport jumps and loop-region changes. -
Correct sample-accurate event scheduling where feasible. - Stable
behaviour at common sample rates and buffer sizes. - No neural inference
in the audio callback. - No file I/O, blocking locks, memory allocation
or unbounded work in the audio callback. - Safe communication between
UI, analysis worker and audio thread. - State save/restore, including
source reference strategy, generated arrangements, seeds and relevant
settings.

The roadmap must account for plugin formats and host support consistent
with the existing plugin suite. VST3 is the primary format implied by
the product brief; investigate whether other formats supported by the
existing codebase should also be included.

------------------------------------------------------------------------

## 12. User interface and interaction design

### 12.1 Main page

The main page should provide: - Source waveform. - Detected transients
and event markers. - Beat/bar/phrase grid. - Source genre selection and
auto-suggestion. - Generation personality. - Mode selection: Freeform or
Variation/Arrangement. - Variation intensity. - Rhythmic density. -
Complexity. - Change/evolution frequency. - Generate/regenerate
controls. - Variation list or arrangement timeline. - Audition and
playback controls.

### 12.2 Variation and arrangement editing

Provide: - Audition of generated variations. - Keep/save selected
variations. - Lock individual bars, phrases or sections. - Regenerate
unlocked material. - Replace selected bars or phrases. - Arrange
sections into a longer timeline. - Undo/redo for editing operations. -
Clear indication of source-derived and library-derived events where
useful.

### 12.3 Advanced analysis page

An advanced page may expose: - Separation results and stem audition. -
Event classification and confidence. - Onset positions and grid. -
Manual correction of tempo/downbeat. - Slice boundaries. - Stem gain and
residual handling. - Detailed rendering/transformation controls.

The default interface should remain approachable. Advanced details
should not overwhelm the main workflow.

------------------------------------------------------------------------

## 13. Performance, reliability and resource management

The roadmap should explicitly address: - Analysis latency. - Model load
time. - Peak memory. - Model and cache disk footprint. - CPU thread
scheduling. - Optional GPU acceleration. - Multiple plugin instances. -
Cancellation and failure recovery. - Host responsiveness during
analysis. - Cache reuse. - Background processing priorities. - Long
loops and unusually dense material. - Corrupt or unsupported input
files. - Sample-rate conversion and channel handling.

Analysis should be asynchronous, cancellable and observable through
progress feedback.

The plugin should avoid running duplicate inference for the same
source/model/configuration where cached results can be safely reused.

------------------------------------------------------------------------

## 14. Error handling and degraded operation

The plugin must handle: - Unsupported audio format or sample rate. -
Empty or extremely short input. - Tempo ambiguity. - Uncertain meter or
phrase boundaries. - Poor separation quality. - Missing model files. -
Incompatible model version. - Insufficient memory. - Inference runtime
unavailable. - Model inference failure. - Cancelled analysis. -
Unsupported hardware acceleration.

When separation fails, retain access to the original loop and provide a
useful non-separated fallback workflow if feasible. Do not make the
entire plugin unusable because a neural model failed.

------------------------------------------------------------------------

## 15. Open-source and asset governance

The main plugin repository is MIT-licensed.

Maintain a third-party notices and provenance inventory covering: - Code
dependencies. - Model implementations. - Model weights. -
Training/evaluation datasets. - Sample libraries. - Audio codecs and DSP
libraries. - Converted/exported models.

Do not silently relicense third-party material. Keep required notices
with distributed binaries and assets.

Prefer assets that permit clear redistribution and modification. The
roadmap should include licence review as a formal gate before shipping
any model or sample asset.

A future project-specific model trained on appropriately licensed data
may be preferable if it provides better electronic-drum performance and
cleaner redistribution rights.

------------------------------------------------------------------------

## 16. Research references and starting points

The following work is relevant to the research phase. Verify current
repository contents, checkpoint versions and licence files rather than
relying solely on paper descriptions.

1.  Mezza et al., **"Toward deep drum source separation"**, Pattern
    Recognition Letters, 2024. Introduces StemGMD and LarsNet.
    -   https://www.sciencedirect.com/science/article/pii/S0167865524001351
2.  Mezza et al., **"Benchmarking Music Demixing Models for Deep Drum
    Source Separation"**, IEEE IS2, 2024.
    -   Relevant comparison of general-purpose music demixing models for
        drum separation.
3.  **"The Drum Machine of Tao"**, Xiaowan Yi and Mathieu Barthet, NIME
    2025.
    -   https://nime.org/proceedings/2025/nime2025_79.pdf
    -   Particularly relevant system combining drumloop analysis,
        separation, onset detection, extracted samples and
        reconstruction.
4.  Hsu et al., **"Separate-and-Detect: Unified Drum Transcription and
    Stem Generation via Latent Diffusion"**, arXiv, 2026.
    -   https://arxiv.org/abs/2608.01093
    -   Code: https://github.com/ddman1101/Separate-and-Detect
    -   Demo: https://ddman1101.github.io/Separate-and-Detect-demo/
5.  **ONNX Runtime documentation**
    -   https://onnxruntime.ai/docs/
6.  **StemGMD dataset**
    -   Investigate its licence, contents and suitability for
        training/evaluation.
7.  **LARS JUCE plugin**
    -   Investigate as a practical reference for integrating
        drum-separation inference into a plugin workflow.
    -   https://github.com/

These references are starting points, not endorsements or final
implementation choices. The roadmap author should verify current source
repositories and exact URLs, licences, releases and checkpoint
availability.

------------------------------------------------------------------------

## 17. Confirmed decisions versus unresolved questions

### Confirmed product decisions

-   The product is a sample-based VST plugin for transforming drumloops.
-   Primary input is an ordinary mixed drumloop, not separated stems.
-   Neural networks are the preferred primary drum-separation
    technology.
-   Target stem categories are kick, snare, hi-hats, toms and cymbals,
    with residual/ambience preservation where possible.
-   Source audio and separated stems are the primary generation
    material.
-   A built-in sample library may provide supplementary events and
    fills.
-   Both freeform/evolving and discrete variation/arrangement modes are
    required.
-   The system should be able to generate longer arrangements from a
    short source loop.
-   Users can audition, keep, lock, replace and regenerate sections.
-   Source genre and generation personality are separate controls.
-   Both conservative and experimental creative behaviour are required.
-   Musical analysis includes tempo, beat, transient, event and phrase
    analysis.
-   Playback must be deterministic and DAW-synchronised.
-   Neural inference occurs outside the real-time audio callback.
-   Model selection must be based on actual quality and performance
    testing.
-   Windows, macOS and Linux are mandatory targets.
-   CPU inference is the baseline; GPU acceleration is optional.
-   The plugin repository is MIT-licensed.
-   Third-party model code, weights, datasets and assets retain their
    own licences and require separate audits.

### Unresolved technical decisions

-   Final separation model.
-   Whether Separate-and-Detect is fast enough for acceptable local
    analysis.
-   Whether LarsNet can be used under an acceptable licence or only as a
    research baseline.
-   Whether a suitable BS-RoFormer or Mel-Band RoFormer checkpoint has
    clean redistribution rights.
-   Whether a custom-trained or fine-tuned model is needed for
    electronic percussion.
-   LibTorch versus ONNX Runtime or another inference backend.
-   Whether ONNX export is feasible for the selected model.
-   Exact supported CPU architectures and minimum hardware.
-   Whether GPU acceleration is worth implementing.
-   Exact residual/reconstruction strategy.
-   Final event taxonomy and confidence model.
-   Exact time-stretching and rendering algorithms.
-   Final UI layout and detailed control set.
-   Exact plugin formats beyond the primary VST3 target.
-   Sample-library content and licensing.

------------------------------------------------------------------------

## 18. Instructions for the roadmap author

Use this specification to produce a **complete, dependency-aware
software development roadmap**, not merely a feature checklist.

The roadmap must include:

1.  A phased plan from technical validation through a releasable plugin.
2.  A dedicated neural-inference research and benchmark phase.
3.  Explicit licensing/provenance gates for models, checkpoints,
    datasets and dependencies.
4.  A standalone benchmark application before full VST integration.
5.  A cross-platform test matrix for Windows, macOS and Linux.
6.  Clear acceptance criteria for model quality, latency, memory and
    reliability.
7.  Architecture and interface decisions that keep the model backend
    replaceable.
8.  Separate milestones for analysis, event representation, generation,
    rendering, UI and DAW integration.
9.  Test strategy: unit, integration, audio regression, performance,
    host compatibility and listening tests.
10. Risks, dependencies, unknowns and fallback plans.
11. Deliverables for every phase.
12. A distinction between MVP, first release and later enhancements.
13. A recommendation on when to use a coding agent/model for
    implementation and what experiments require actual hardware.

Do not assume the most sophisticated neural model is automatically the
best choice. A smaller, fast, legally redistributable model that
performs reliably on electronic drumloops may be a better product choice
than a more impressive but impractical research model.

Do not treat the current candidate shortlist as a final decision. The
roadmap must make model selection an evidence-based milestone.

**End of specification.**
