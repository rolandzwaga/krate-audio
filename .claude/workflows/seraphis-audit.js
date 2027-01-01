export const meta = {
  name: 'seraphis-audit',
  description: 'Economical audit of the Seraphis spectral-organism synthesizer (plugin and the KrateDSP behind it) in two stages with a stop between them and a hard ceiling of 150 agents: (1) hunt: 13 bug hunters, 4 literature reviewers, 2 probe authors and 1 interpreter; (2) verify: one Opus skeptic per critical / high finding, Sonnet batches for medium, a screen for low, one critic round, then the task plan. A script, not agents, writes the report and the briefs.',
  whenToUse: 'When you want a correctness and sound-quality audit of plugins/seraphis that ends in specs/seraphis-audit/report.md, fix-plan.md and one brief per task. Areas that a permanent check guards are left out. Runs on Linux (the cloud container). The steps around the two stages are in the header of the script. args: { stage: "hunt", only?: ["cloud"] } (only = rerun hunters that failed), then, after the user saw the counts, { stage: "verify", singles, batches, low } as printed by node tools/audit-report.js merge --plugin seraphis, plus used?: N when more than the 20 planned hunt agents ran.',
  phases: [
    { title: 'Hunt', detail: '13 bug hunters: 9 Opus (signal path, modulation, threading), 4 Sonnet (parameters, editor, recorded compromises, tests)' },
    { title: 'Literature', detail: '4 topics against published DSP literature', model: 'opus' },
    { title: 'Measure', detail: 'accuracy probe (Opus), audibility probe (Sonnet), interpreter (Opus), one after another' },
    { title: 'Verify', detail: 'critical / high: one Opus skeptic each, a second only after a refutal; medium: Sonnet, batches of 5; low: one Sonnet screen' },
    { title: 'Critique', detail: 'one critic, at most 3 follow-up hunters, one round', model: 'opus' },
    { title: 'Plan', detail: 'task list (Opus) and one-page summary (Sonnet)' },
  ],
}

// ---------------------------------------------------------------------------
// How a run goes (the main loop does the steps without agents)
//   0. Network: the sources in TOPICS must be reachable (allowed hosts of the cloud environment). When an agent lists a
//      paper as blocked, ask the user to allow its host, then rerun that topic with only: [...].
//   1. Build seraphis_tests and run the suite once:
//        cmake --build build/linux-release --target seraphis_tests
//        node tools/run-gate.js --scope all --bin build/linux-release/bin/Release --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]' seraphis_tests   # gate-all-ok: audit baseline
//      A red case is a finding: write it to specs/seraphis-audit/work/hunt/suite.json.
//   2. This workflow with { stage: 'hunt' }. Not beside another audit that builds: there is one build tree.
//   3. Read the titles and write the duplicates to specs/seraphis-audit/work/duplicates.json (format: header of the
//      report script), then  node tools/audit-report.js merge --plugin seraphis ; commit and push specs/seraphis-audit ;
//      STOP and show the user the counts and the size of the next stage.
//   4. On the user's go: this workflow with the args that merge printed.
//   5. node tools/audit-report.js render --date <today> --plugin seraphis ; node tools/audit-fix-tasks.js
//      specs/seraphis-audit/tasks --complete ; commit and push.
//
// The machinery is that of innexus-audit.js: the agent count does not grow with low findings, batches share the
// reading, and the ceiling is enforced.
// ---------------------------------------------------------------------------
const CEILING = 150
const A = args && typeof args === 'object' ? args : {}
const DIR = 'specs/seraphis-audit'
const WORK = `${DIR}/work`
const TOOL = 'node tools/audit-report.js --plugin seraphis'

// ---------------------------------------------------------------------------
// Prompts
// ---------------------------------------------------------------------------
const BASE = `You are one agent of an audit of Seraphis (plugins/seraphis), a VST3/AU synthesizer for slowly evolving harmonic clouds. Work from the repository root. Today's code is the only truth: comments, specs and docs can be stale.

ORIENTATION (names, not promises; check in the code):
- The plugin is thin; its sound is in dsp/include/krate/dsp/ : systems/seraphis_engine.h (voices, allocation, output stage), systems/seraphis_voice.h, systems/seraphis_macro_matrix.h.
- One voice, in chunks of 64 samples: spectral_morph_engine.h + entropy_processor.h give target partials (10 factory spectra, 4 slots) -> harmonic_cloud.h (64 partials) -> envelope (multi_stage_envelope.h or growth_envelope.h) -> continuous_body.h (modal, waveguide or comb engine per material) -> atmosphere_engine.h (grains, blur, freeze) -> orbit position and width.
- Global, Processor::renderSlice in plugins/seraphis/src/processor/processor.cpp, in this fixed order: voice sum -> effects/aether_reverb.h -> master gain -> spectral-delay send -> stereo wander -> tape saturation and true-peak limiter. Five macros (Dream, Bloom, Dissolve, Gravity, Entropy) act on top of the deep parameters.

OUT OF SCOPE, a permanent check guards it: allocation in process(), the state and preset save / load paths, block-size and sample-rate invariance (rows in plugins/seraphis/tests/block_rate_baseline.txt are known), two editor windows, zoom and cached view pointers, compiler warnings, fast-math and portability. Also out of scope: the presentation API (never published), documentation drift, duplicated code, style.
INTENDED, not a defect: no MPE or note expression yet (a later phase); life modulators and the reverb keep moving without notes; growth envelopes and grains of many seconds; randomness that is bounded, slow and the same for the same seed; grains beyond the pool are skipped; the spectral delay is a 100 % wet send; the limiter is always last; the average CPU load is measured by the plugin's own tests. The header comments explain many deliberate choices: read the comment before you call the line wrong, but check its claim.

ECONOMY: every token is paid for. Several headers have 2,000 to 5,000 lines, half of them comments: list the functions with Grep first and read only the ones you need; never read a file twice; no side quests; no narration. Do not start other agents. No tool call may take longer than 270 seconds: start a longer command detached with its output in a log and wait in shorter calls. Write files with the Write tool (a hook blocks heredocs).`

const SEVERITY = `SEVERITY: critical = crash, unsafe or wrong audio, stuck notes or data loss in normal use; high = an audible or host-visible defect in common use; medium = an edge-case defect or a trap; low = minor.`

const findingFile = name => `OUTPUT. Write ${WORK}/hunt/${name}.json:
{ "findings": [ { "title", "severity": "critical|high|medium|low", "file": "one repo-relative path", "line": "123 or 123-130", "problem", "consequence", "evidence": "the code line(s) quoted, or the measured number", "suggested_fix": "file, function and the change", "failing_test": "TEST_CASE name, file, what it asserts", "sources": ["only for a literature claim"] } ], "covered": ["files you really read"], "not_checked": ["what your brief asks for and you did not check"] }
Every finding cites code you read, a number you have or a source you opened. One real defect beats ten maybes; report none if there are none. Critical and high findings need a concrete suggested_fix and failing_test, because the fix is made from them by an agent that sees nothing else. Keep low findings to one short sentence per field and leave their failing_test empty.
${SEVERITY}
Then run  ${TOOL} check ${WORK}/hunt/${name}.json  and correct the file until it prints OK. Return the counts only.`

const HUNTERS = [
  {
    key: 'cloud', model: 'opus',
    brief: `HARMONIC CLOUD. Files: dsp headers harmonic_cloud.h and the kernel it uses (harmonic_oscillator_bank_simd.h / .cpp).
Ask: does loudness stay steady when Richness, Tilt, Inharmonicity, Gravity or Mutation move, and across the keyboard? Partials at and above Nyquist, and a partial that crosses the fade region through drift. Amplitude drift of the oscillators over many minutes. Is the fundamental in tune when drift, gravity, inharmonicity and mutation are at 0, and how far does the perceived pitch move when they are not? Envelope offsets per partial: partials that never start or never end, retrigger while sounding, release during attack. Partials that switch on or off in one sample. Pan law: does the level change with Stereo Spread? Partial mask and pan overrides after a spectral target arrives.`,
  },
  {
    key: 'morph-entropy', model: 'opus',
    brief: `SPECTRAL MORPH AND ENTROPY. Files: dsp headers spectral_state.h, spectral_morph_engine.h, entropy_processor.h; their use in seraphis_voice.h and the slot handling in processor.cpp (refreshSpectralSlotFromFactory, pushSpectralStatesIfPending, consumeSpectralSlotHandoff).
Ask: are the ten factory spectra what their names say, with sensible levels against each other? Does a morph pass through a thin, hollow or louder middle (interpolation of level and ratio, partials that exist in one state only)? Travel: does it reach every state, stall, run backwards or jump at the ends; state count 1; tempo sync and waypoint interval against the display. Bloom ordering of partials. Entropy from 0 to 1: does each stage start audibly, is 0 really neutral, does the sound return after Entropy goes back to 0? Do voices started at different times share or split the journey as intended? A slot edited or loaded while notes ring.`,
  },
  {
    key: 'life-modulators', model: 'opus',
    brief: `LIFE MODULATORS AND ENVELOPES. Files: dsp headers breathing_modulator.h, tidal_modulator.h, orbit_modulator.h, brownian_drift.h, spline_trajectory.h, growth_envelope.h, multi_stage_envelope.h; every place in seraphis_voice.h, continuous_body.h, atmosphere_engine.h and aether_reverb.h that reads one.
Ask: what range and centre does each deliver, and is that what its reader assumes (bipolar against unipolar, rarely reaching its ends, a lasting offset)? Do rates and smoothness mean what the display says? Is each advanced exactly once per step on every path, also for idle, stolen and silent voices? Do all voices move together where they should differ, or does a new note always start at the same point? Growth mode: note-off during growth, retrigger, very short and very long durations, a key released before anything is audible. Standard envelope: stage times, sustain, release from any stage, steps at a stage border.`,
  },
  {
    key: 'body', model: 'opus',
    brief: `CONTINUOUS BODY. Files: dsp header continuous_body.h and the functions it calls in modal_resonator_bank.h, waveguide_string.h and timevar_comb_bank.h; its parameters in parameters/body_params.h.
The Membrum and Innexus audits reviewed the modal bank and the string. First run  grep -n "modal_resonator_bank\\|waveguide_string" specs/membrum-audit/fix-plan.md specs/innexus-audit/fix-plan.md | cut -c1-250  and report such a defect only when Seraphis hits it, with the old id in the title.
Ask: for the materials Seraphis offers: does the body follow the played note as Key Tracking says; is the level similar between materials and over the keyboard (input gain control, excitation compensation, drive)? Changing material, resonance or damping while a note rings: clicks, lost ring, doubled level. Mix 0 and Resonator Bypass: is the dry cloud untouched and in time with the wet part? The diffusion cloud: size, decay and damping against their display, feedback near 1, metallic flutter. Retuning per chunk while the cloud drifts. What is left in the body when a voice is stolen or reused? Recovery after an overflow.`,
  },
  {
    key: 'atmosphere', model: 'opus',
    brief: `GRANULAR ATMOSPHERE. Files: dsp headers atmosphere_engine.h, grain_scheduler.h, grain_envelope.h, rolling_capture_buffer.h, grain_span_simd.h, and the blur and freeze parts it uses from spectral_freeze_oscillator.h and stft.h; parameters/atmosphere_params.h.
Ask: does level stay comparable when Density, Grain Length, Jitter or the grain envelope change (overlap compensation)? Grains that read ahead of or behind the recorded range: a young note with little recorded, pitch up with long grains, reverse grains, buffer wrap. Silence or a hole at the start of a note, and how long until the layer is heard? Does a grain still play the previous note's sound after a steal? Interpolation noise and aliasing of pitched-up grains. Blur: level, smear of time, buzz at the frame rate. Freeze: captured at the right moment, seamless hold, release, with no sound recorded yet, and the staggered capture over several voices. Pan spread and decorrelation: mono compatibility.`,
  },
  {
    key: 'aether', model: 'opus',
    brief: `AETHER SPACE ENGINE. Files: dsp headers aether_reverb.h, diffusion_network.h, and the parts of pitch_shift_processor.h and stft.h it uses; parameters/aether_params.h; applyAetherTargets in processor.cpp.
Ask: does energy grow anywhere: shimmer and bloom sends with long decay, freeze with shimmer, breathing size, rotating matrix, damping at 0? Is Decay honoured with every other control at its extremes? Shimmer: what reaches the loop besides the wanted octave and fifth (low end building up, aliasing, latency of the shifter against the tail)? Bloom resonators: started, retuned and ended with the right notes, also after steal and polyphony change; partial list for a silent voice. Size and dimensionality moving: pitch wobble, zipper, clicks. Freeze on and off. Mix law: dry level at mix 0.5, pre-delay, width, mono sum. The recovery path: can ordinary loud playing trigger it, and is that heard?`,
  },
  {
    key: 'voices-engine', model: 'opus',
    brief: `VOICES, ENGINE, LEVELS. Files: dsp headers seraphis_engine.h, seraphis_voice.h, the functions of voice_allocator.h they call, tape_saturator.h and true_peak_limiter.h as the output stage; onEvent in processor.cpp.
Ask: note-on and note-off by pitch and id, the same pitch twice, velocity 0, all notes off, sustain longer than the voice count: stuck, lost or doubled notes? Steal: which voice goes, is its end click-free, what state does the new note inherit? Is a voice freed when it is silent and not before (long growth, atmosphere and body tails)? Polyphony change with notes held. Level: sum gain against polyphony, one note against a full chord, default and maximum level, how often the saturator and the limiter shape ordinary playing, and whether the limiter pumps on a drone. Pitch: note to frequency, tuning, pitch bend from the host. Velocity: what does it change? The longest single slice: which FFT, freeze capture and grain work of 8 to 16 voices can fall into the same 64 samples?`,
  },
  {
    key: 'process-effects', model: 'opus',
    brief: `PROCESS PATH AND EFFECTS. Files: plugins/seraphis/src/processor/processor.cpp from process() to updateEffectsBypassState (onParam, snapToParameters, onEvent, render, onCell, nextCut, renderSlice, deliverBloomEvents, runSendStage, runWanderStage), the push functions (pushGlobalParams, pushEffectsParams, pushVoiceParams, pushMacroSurfaces, pushAetherParamsIfDirty), getTailSamples; dsp headers spectral_delay.h and midside_processor.h as used here.
Ask: is every parameter point and note applied once, in order, at the right time; does a parameter set in the same block as a note reach that note? A dirty flag cleared without a push, a push that undoes another (deep value against macro), something pushed only after the next change. The send: level, timing against the displayed time and tempo, feedback, a skipped stage that comes back with an old tail, change of tempo or sync while it rings. Wander: level and mono sum, centre at depth 0. Spectral freeze while the reverb decays. Saturation at 0. setActive, sample-rate change and preset load while sounding. Tail length reported to the host against the real tail, also in freeze.`,
  },
  {
    key: 'threading', model: 'opus',
    brief: `THREADING, limited to what the existing checks cannot see. They cover operator new inside process(), a static scan for allocation and locks, and the state and preset paths. They do NOT cover malloc-family and FFT allocations at run time, data shared between threads, or object lifetime.
Files: every atomic, pointer and plain member that two threads touch in plugins/seraphis/src/processor/processor.h and processor.cpp (stageSlotEdit, pickStagingBuffer, consumeSpectralSlotHandoff, applyEditMessage, repushPartialOverrides, requestPushAllSurfaces, publishCloudFrame, connect / disconnect), ui/edit_message.h, controller/controller.cpp (cloud frame, edit sending, slot mirror).
List each item shared by the message thread and the audio thread, with its writer, its reader and its ordering. Report only the wrong ones. Ask: the staging ring when edits arrive faster than blocks, two writers (an edit message and setState) at once, a buffer reused while it is read, several edits of different slots of which one is lost, edits while processing is stopped, override tables that are half written, an edit that arrives between setState and the next block, the editor gate when a window closes during playback, the DataExchange queue after disconnect, memory orders that are too weak on ARM.`,
  },
  {
    key: 'macros-parameters', model: 'sonnet',
    brief: `PARAMETERS AND MACROS. Files: plugins/seraphis/src/plugin_ids.h, parameters/ (all packs, component_state.h, dropdown_mappings.h), engine/seraphis_engine_config.h, the routing and push functions of processor.cpp, the registration in controller/controller.cpp; dsp header seraphis_macro_matrix.h; tools/seraphis_preset_defs.h.
Build one table with a small script or grep: ID, registered, routed in the processor, field, place of use in the DSP, default (controller, processor, state), range (display against DSP), macro rows that target it with their curve and amount. Report each row that disagrees: registered but never used; used with another range, curve or default than displayed; normalized read as plain or the reverse; list entry counts against enum ranges; off-by-one in step rounding; display text with another value or unit than the DSP applies. Macros: does every row move in the direction its macro promises, do two macros fight over one target, is a target clamped so early that the upper half of the macro does nothing, does a macro at neutral leave the deep value exactly alone? Then find parameters that do nothing or almost nothing, or act only in a context the editor does not show. Confirm each in the DSP code. Do not put the table into your output.`,
  },
  {
    key: 'editor-wiring', model: 'sonnet',
    brief: `EDITOR WIRING. Files: plugins/seraphis/resources/editor.uidesc; plugins/seraphis/src/controller/controller.cpp; plugins/seraphis/src/ui/{cloud_view.cpp,cloud_view.h,edit_sub_controller.cpp,edit_sub_controller.h,drawer_container.cpp,macro_ring_knob.h}.
Ask: control-tags against plugin_ids.h; menu and segment entries against the parameter's steps, in the same order; parameters with no control and controls with no parameter; a control on the wrong drawer page; controls that stay live although they cannot act (rate under sync, grain controls at level 0, body controls in bypass); edits without beginEdit / endEdit. Cloud view: partials drawn at the wrong pitch, level or pan, masked partials, which voice is shown, what it shows when nothing sounds. Edit mode: dragging, masking and panning a partial, Blend and Tilt: does the sound change as the view says, are all voices and later notes included, does the edit survive a slot change, a save and a preset load, and can the user get back to the factory spectrum? Session controls after the editor is closed and opened. Every finding must name the interaction a fix has to keep.`,
  },
  {
    key: 'compromises', model: 'sonnet',
    brief: `RECORDED COMPROMISES. While Seraphis was built, each phase recorded deviations, unmet criteria and restated thresholds. Start with  grep -niE "deviat|not met|fail|waiv|provisional|breach|partial" specs/seraphis-phase*/compliance.md | grep -viE "pass \\|" | grep -v " PASS" | cut -c1-300 , then  grep -noiE ".{80}restated.{120}" specs/seraphis-phase*/compliance.md , then the sections "Remaining gates for the human loop" in those files and the exit criteria in specs/Seraphis-roadmap.md. Skip notes about test methods, comments and task bookkeeping. For each remaining item find out from today's code and tests whether it is settled, and if not, whether a user can hear it or is harmed by it. Report only those that are open and audible or harmful, with the phase and criterion id in the title, and say what was promised and what is there now. A threshold that was restated to what the code could do counts when the original value was the audible promise. Known and not to be reported as such: the 42 factory presets were never listened to (Phase 12, SC-029); the measuring agents cover their sound. List the ids you judged settled, in one line, as the first entry of not_checked.`,
  },
  {
    key: 'weak-tests', model: 'sonnet',
    brief: `WEAK OR MISSING TESTS. Files: plugins/seraphis/tests/ and, in dsp/tests/unit/, the tests of harmonic_cloud, spectral_morph_engine, entropy_processor, continuous_body, atmosphere_engine, aether_reverb, seraphis_voice, seraphis_engine and seraphis_macro.
Find tests that cannot fail or prove nothing: no assertion, only "finite and not silent", margins wider than the effect, a recomputation of the code under test, thresholds copied from the measured result, hidden cases that hide a real red. Start with a search for such patterns and open only the hits. Then name the riskiest behaviour with no real test: pitch and level of a played note through the whole plugin, level against polyphony, steal and retrigger, sound after an edit in the cloud view, macro direction, reverb decay against its setting, freeze over minutes. Severity: high only when the test hides or would have caught a defect users can hear. For each gap give the file to extend, the TEST_CASE name and the assertion.`,
  },
]

const TOPICS = [
  {
    key: 'lit-cloud', title: 'Harmonic cloud and spectral morphing',
    brief: `Code: dsp headers harmonic_cloud.h, spectral_state.h, spectral_morph_engine.h, entropy_processor.h.
Compare: the inharmonicity law and its range against real stiff strings and bells; the recurrence oscillator and its amplitude when the frequency moves; level normalisation of a sum of many partials (peak against power, phases); equal-power panning per partial; slow random detuning and the beating it causes; interpolation between spectra: level in dB or linear, frequency on a log scale, how partials of two spectra are matched, and what listeners hear halfway (Caetano and Rodet; Kazazis and others; McGill thesis 2010); the vowel and bell spectra against published formant and partial tables.`,
    sources: `Stiff string: https://ccrma.stanford.edu/~jos/pasp/Stiff_String.html
Sinusoid generators: https://ccrma.stanford.edu/~jos/pasp/Digital_Sinusoid_Generators.html
Additive synthesis: https://ccrma.stanford.edu/~jos/sasp/Additive_Synthesis.html
Caetano and Rodet, morphing by feature interpolation: https://hal.science/hal-00604386/file/caetano_morph_ICASSP2011_biblio.pdf
Kazazis and others, DAFx-16: https://www.mcgill.ca/mpcl/files/mpcl/kazazis_2016_dafx.pdf
Interpolation strategies for morphing (McGill thesis, 2010): https://mcgill.scholaris.ca/server/api/core/bitstreams/2886e261-e560-4460-82d6-e315fe0cd469/content`,
  },
  {
    key: 'lit-body', title: 'Resonant body: modal and waveguide resonance, materials',
    brief: `Code: dsp header continuous_body.h (ratio tables, damping per material, mode gains, engine choice, diffusion cloud), and what it calls in modal_resonator_bank.h and waveguide_string.h.
The Membrum audit already researched modal physics, damping and strings: first run  grep -niE "damping law|loss factor|mode density|dispersion" specs/membrum-audit/report.md | cut -c1-250 | head -40  and reuse its sources instead of searching again.
Compare: the frequency-dependent damping law and its two parameters for glass, metal, ice and strings against the values that make listeners name the material (Aramaki and others 2011); mode ratios of plates, bells and chambers; mode density of a plate against a room; decay time against frequency and key; a resonator driven by a continuous sound instead of a strike: gain at resonance, and the level compensation used for it; coupling of the body to the played pitch.`,
    sources: `Aramaki and others, controlling the perceived material: https://hal.science/hal-00465085/document
Conan and others, rolling sounds (excitation by a continuous source): https://hal.science/hal-00877743/document
Modal expansion: https://ccrma.stanford.edu/~jos/pasp/Modal_Expansion.html
Extended Karplus-Strong: https://ccrma.stanford.edu/~jos/pasp/Extended_Karplus_Strong_Algorithm.html`,
  },
  {
    key: 'lit-atmosphere', title: 'Granular synthesis and spectral blur',
    brief: `Code: dsp headers atmosphere_engine.h, grain_scheduler.h, grain_envelope.h, grain_span_simd.h, spectral_freeze_oscillator.h.
Compare: expected level of overlapping grains against density and length, for correlated and uncorrelated grains, and the compensation used; the spectrum of the grain envelopes and the sidebands that regular triggering adds; when jittered triggering turns from a pitch into a texture; interpolation of transposed grains: treble loss and images for the interpolator used, and aliasing when transposing up; spectral blur by changing phases: window, overlap, level and the modulation it leaves; a frozen spectrum: how phases must advance so that it neither buzzes nor beats at the frame rate.`,
    sources: `Keller and Rolfe, the corner effect (grain envelopes and their spectra): https://ccrma.stanford.edu/~dkeller/pdf/KellerRolfe98.pdf
Keller and Truax, ecologically based granular synthesis: https://ccrma.stanford.edu/~dkeller/pdf/KellerTruax98.pdf
Bitton and others, neural granular synthesis (background on grains and overlap): https://arxiv.org/pdf/2008.01393
Delay-line interpolation: https://ccrma.stanford.edu/~jos/pasp/Delay_Line_Interpolation.html
Overlap-add: https://ccrma.stanford.edu/~jos/sasp/Overlap_Add_Decomposition.html
Phase vocoder: https://ccrma.stanford.edu/~jos/sasp/Phase_Vocoder.html`,
  },
  {
    key: 'lit-aether', title: 'Aether space engine: feedback delay network, shimmer, diffusion, freeze',
    brief: `Code: dsp headers aether_reverb.h (its header comments hold long derivations: check the ones that set a gain or a corner), diffusion_network.h.
Compare: losslessness of the matrix and of the rotation between matrices, also while it moves; delay lengths: mode density and common factors, also at small sizes; gain and damping per line for a wanted decay (Jot), with moving lengths and with allpass or diffusion inside the loop; echo density and its build-up; what a pitch shifter inside the loop does to stability and decay; diffusion through spectral phase changes; coloration of the tail; what a true freeze needs.`,
    sources: `Schlecht and Habets, lossless feedback delay networks: https://arxiv.org/pdf/1606.07729
Schlecht and Habets, scattering in feedback delay networks: https://arxiv.org/pdf/1912.08888
Schlecht and Habets, modal decomposition (audible mode density): https://arxiv.org/pdf/1901.08865
Schlecht, allpass feedback delay networks: https://arxiv.org/pdf/2007.07337
Dal Santo and others, less coloured feedback delay networks: https://arxiv.org/pdf/2402.11216
Dahl and Jot, absorbent allpass filters, DAFx-00: https://ccrma.stanford.edu/~lukedahl/pdfs/Dahl,Jot-AbsorbentAllPassReverbs-Dafx2000.pdf
Decay, damping, matrix and mode density: https://ccrma.stanford.edu/~jos/pasp/Achieving_Desired_Reverberation_Times.html , https://ccrma.stanford.edu/~jos/pasp/Delay_Line_Damping_Filter_Design.html , https://ccrma.stanford.edu/~jos/pasp/Choice_Lossless_Feedback_Matrix.html and https://ccrma.stanford.edu/~jos/pasp/Mode_Density_Requirement.html`,
  },
]

const PROBE_RULES = `HOW. The build tree is build/linux-release (4 cores, already configured and built). Write one test file plugins/seraphis/tests/audit/<name>.cpp with cases tagged [.][audit-probe], add it to the seraphis_tests source list in plugins/seraphis/tests/CMakeLists.txt, and build:  cmake --build build/linux-release --target seraphis_tests . Run:  node tools/run-gate.js --bin build/linux-release/bin/Release --out <your scratch dir> --filter '[audit-probe]~[performance]~[perf]~[benchmark]~[!benchmark]' seraphis_tests  (the default scope: it reaches your new file, and a hook refuses a whole-suite run here; check that the number of cases run is yours). This instrument is slow in two ways: a voice costs much CPU and sounds need many seconds to develop. Cut the work into cases that run side by side, use one or two voices where the question allows it, and keep the whole probe run under about 15 minutes.
Build the harness on plugins/seraphis/tests/seraphis_test_fixture.h (the real Processor with parameter changes and events) and preset_test_support.h (factory presets, their time line, distance between renders); helpers are in tests/test_helpers/ (spectral_analysis.h, reverb_metrics.h, artifact_detection.h, signal_metrics.h, audio_features.h, octave_band_energy.h, k_weighting.h). Render through the Processor; use a DSP class alone only where the plugin cannot isolate the quantity, and say so. Fixed seeds only. Measure levels, frequencies and counts, never time or CPU. Print only summary and suspicious lines; write every row to a CSV.
Check the harness first: one case whose answer is known must come out right before you trust the rest. A surprising number is your bug until you showed otherwise.
AFTERWARDS: keep the source as ${DIR}/probes/<name>.cpp.txt and the results beside it (<name>-results.txt and the CSVs); then remove plugins/seraphis/tests/audit/ and restore plugins/seraphis/tests/CMakeLists.txt with git checkout, so that git status --porcelain plugins/ is empty. Never change plugin or DSP code, never commit.
<name>-results.txt: the definitions, then one line per measurement: name | set-up | metric = value | bar | ok, suspicious or bad. For suspicious and bad lines add the function you suspect.`

const ACCURACY_PROBE = `YOUR TASK: the ACCURACY PROBE (<name> = audit_accuracy). Measure whether the sound is what the settings and the theory say. 48 kHz; everything that is not the subject at its neutral value. In all sections suspicious = half of the "bad" bar.

A. CLOUD AND MORPH. Notes 24, 36, 48, 60, 72, 84, 96, 108: pitch of the fundamental, K-weighted level, aliased energy, with drift, mutation, gravity and inharmonicity at 0. Level and spectral centroid over Richness, Tilt, Stereo Spread, Inharmonicity, each at five values. Each of the ten factory spectra: level, centroid, partial ratios against the table. Morph between five contrasting pairs at 0, 0.25, 0.5, 0.75, 1: level and centroid on the way. Entropy 0, 0.25, 0.5, 0.75, 1 and back to 0. Travel with tempo sync: real journey time against the set note value.
   bad = pitch off by more than 3 cents, level spread over the keyboard above 9 dB, a control that is not about loudness moving the level by more than 6 dB, a dip or bump above 4 dB in a morph, journey time off by more than 2 %.
B. BODY. Each material Seraphis offers at notes 36, 60, 84, mix 1: level against the dry cloud, frequencies of the strongest modes against the code's table, decay time after the input stops against Resonance and Damping, key tracking at 0 and 1. Mix 0 and bypass against the cloud alone. Material changed on a ringing note: clicks and level jump.
   bad = level between materials or notes more than 10 dB apart, mix 0 further than -60 dB from the dry cloud, a click above 4 times the median frame jump.
C. ATMOSPHERE alone on a steady cloud note: level over Density and Grain Length (five values each), time from note-on until the layer is within 6 dB of its final level, transposition error for -12, +7, +12 semitones, sidebands at the grain and frame rate, Blur at 0, 0.5, 1, Freeze held 30 s: level drift and modulation.
   bad = level change above 6 dB over Density or Length, transposition off by more than 5 cents, freeze drifting more than 2 dB.
D. AETHER with a noise burst, wet only: decay time per octave band from 125 Hz to 8 kHz for Decay 1, 4, 15 s and Size 0.1, 0.5, 1, Damping 0, 0.5, 1, against the set value; with Shimmer, Bloom and Spectral Diffusion each at 1; freeze for 60 s: level change; level at mix 0, 0.5, 1; loss when summed to mono; pitch wobble at maximum modulation.
   bad = decay off by more than 25 %, any growth after the input stops, freeze drifting more than 1 dB, mono loss above 6 dB.
E. VOICES AND OUTPUT. One note, a triad, 8 and 16 notes at velocity 0.3, 0.7, 1: level, peak, share of samples changed by the limiter by more than 1 dB. The send's echo time and level against the setting. Wander at full depth: level and mono sum. Tail length against getTailSamples for short and long decay. Steal and retrigger: clicks.
   bad = limiter active above 5 % of the time on a triad at default settings, echo time off by more than 2 %, real tail longer than reported.`

const AUDIBILITY_PROBE = `YOUR TASK: the AUDIBILITY PROBE (<name> = audit_audibility). Put numbers on three questions. ${DIR}/probes/audit_accuracy.cpp.txt, if it exists, holds a working harness: reuse it. The plugin's tests already show that every preset sounds, stays finite and differs from the others, and that every parameter reaches the DSP; do not repeat that. They do not show whether a listener notices.

FEATURES per render: K-weighted level, spectral centroid, 24 log bands in dB, level and centroid movement over time, attack time, tail length, channel correlation. bandDist = RMS difference of two band vectors in dB, taken over windows of 1 s. Measure first how much two seeds of one patch differ, and call a change audible only above that.

A. PRESETS. Nobody has listened to the 42 factory presets (SERAPHIS_RESOURCES_DIR/presets), so measure what a listener would notice first. Each preset with one note and a triad, for the length its time line asks for (at most 20 s, then 4 s of release). Flag: level more than 6 dB from the bank's median; longer than 3 s until within 20 dB of its final level, outside the presets meant to swell; limiting above 5 % of the time; more than half of the energy below 60 Hz or above 6 kHz; strong narrow resonances (one band 15 dB above its neighbours for more than 2 s); mono loss above 6 dB; no movement at all (centroid and level change under 5 % over 10 s), which breaks the instrument's promise that nothing is static. INERT: for each section a preset moves from its default (cloud, morph slots and travel, entropy, body, atmosphere, each Aether send, delay, wander, each macro) render once more with that section at its default; no audible change means the setting is wasted: say why.
B. MACROS. Each of the five macros at 0, 0.25, 0.5, 0.75, 1 on the default patch and on three contrasting presets: which features move, in which direction, where the travel is dead or jumps, and whether the level stays within 6 dB. Compare with what the macro's rows in seraphis_macro_matrix.h intend.
C. PARAMETERS. Every registered parameter except Bypass, in the context where it should matter (section mixed in, right mode, sync on or off, enough seconds for slow ones), at 0, 0.25, 0.5, 0.75 and 1, or every step of a list, one voice: the largest change of each feature. bad = no audible change anywhere; suspicious = audible only in one quarter of its travel, or a jump above 12 dB between two steps. Name the parameters you could not give a context, and those that act only on the next note.`

// ---------------------------------------------------------------------------
// Schemas: receipts only. The data itself is in the work files.
// ---------------------------------------------------------------------------
const object = (properties, required = Object.keys(properties)) => ({ type: 'object', additionalProperties: false, required, properties })
const listOf = items => ({ type: 'array', items })
const TEXT = { type: 'string' }
const COUNT = { type: 'integer' }
const SEVERITY_ENUM = { type: 'string', enum: ['critical', 'high', 'medium', 'low'] }
const HUNT_RECEIPT = object({ file: TEXT, critical: COUNT, high: COUNT, medium: COUNT, low: COUNT })
const PROBE_RECEIPT = object({
  ran: { type: 'boolean' },
  tree_clean: { type: 'boolean', description: 'git status --porcelain plugins/ printed nothing after the clean-up' },
  files: listOf(TEXT),
  summary: { type: 'string', description: 'at most five sentences' },
})
const VERDICT_RECEIPT = object({
  verdicts: listOf(object({ id: TEXT, verdict: { type: 'string', enum: ['confirmed', 'plausible', 'refuted'] }, severity: SEVERITY_ENUM })),
})
const PROMOTION_RECEIPT = object({ promotions: listOf(object({ id: TEXT, severity: { type: 'string', enum: ['critical', 'high', 'medium'] } })) })
const CRITIC_RECEIPT = object({ gaps: { ...listOf(object({ area: TEXT, files: TEXT, risk: TEXT, brief: { type: 'string', description: 'the follow-up hunter sees only this: files, functions, what to ask' } })), maxItems: 3 } })
const FOLLOWUP_RECEIPT = object({ findings: listOf(object({ id: TEXT, severity: SEVERITY_ENUM })) })
const DONE_RECEIPT = object({ done: { type: 'boolean' }, summary: { type: 'string', description: 'one sentence' } })

// ---------------------------------------------------------------------------
// The ceiling. Every agent of the audit goes through run(); `reserve` keeps room for the steps that must still come.
// ---------------------------------------------------------------------------
const HUNT_AGENTS = HUNTERS.length + TOPICS.length + 3
let used = A.used ?? (A.stage === 'verify' ? HUNT_AGENTS : 0)
const skipped = []
const failed = []
async function run(prompt, { reserve = 0, ...opts }) {
  if (used + 1 > CEILING - reserve) {
    skipped.push(opts.label)
    log(`CEILING: ${opts.label} not started (${used} of ${CEILING} agents used, ${reserve} reserved)`)
    return null
  }
  used++
  // Agents run side by side and share one scratchpad: two of them once overwrote each other's probe source there.
  const scratch = `SCRATCH FILES: use only a subfolder of your scratchpad named ${opts.label.replace(/[^A-Za-z0-9-]+/g, '-')} ; other agents write next to you.`
  const result = await agent(`${BASE}\n${scratch}\n\n${prompt}`, opts)
  if (!result) {
    failed.push(opts.label)
    log(`FAILED: ${opts.label}`)
  }
  return result
}

// ---------------------------------------------------------------------------
// Stage 1: hunt
// ---------------------------------------------------------------------------
async function hunt() {
  const wanted = key => !A.only || A.only.includes(key)

  const hunters = HUNTERS.filter(h => wanted(h.key)).map(h => () =>
    run(`YOU ARE A BUG HUNTER. Read-only, except for your output file. Your area (other hunters own the rest; do not report outside it):\n${h.brief}\n\n${findingFile(h.key)}`, {
      label: `hunt:${h.key}`, phase: 'Hunt', model: h.model, schema: HUNT_RECEIPT,
    }))

  const literature = TOPICS.filter(t => wanted(t.key)).map(t => () =>
    run(`YOU COMPARE CODE WITH PUBLISHED LITERATURE. Read-only, except for your output file. Topic: ${t.title}.\n${t.brief}\nFirst write down what the code really does, then compare it with the published method. These sources were downloaded from this container before; start with them:\n${t.sources}\nDownload with curl -sL into a temporary directory outside the repository and use pdftotext; a scan has no text, so open only the pages you need with the Read tool (pages). If you need another paper, load WebSearch with ToolSearch. When a site is blocked, do not try to get around it: put the paper and its host in not_checked, and the user will be asked. Papers, theses and textbooks count; blogs and forums do not. Report a deviation only if it should be audible or measurable in Seraphis, and say how large the effect is. A documented, deliberate simplification is not a finding. Every finding lists its sources with author, title, year and equation or section, and says so if you could read only an abstract or a second-hand account.\n\n${findingFile(t.key)}`, {
      label: `literature:${t.key}`, phase: 'Literature', model: 'opus', schema: HUNT_RECEIPT,
    }))

  // One build tree, so the probe authors work one after another.
  const probe = (key, model, task) => (wanted(key)
    ? run(`${task}\n\n${PROBE_RULES}`, { label: `measure:${key}`, phase: 'Measure', model, schema: PROBE_RECEIPT })
    : null)
  const measure = async () => {
    const accuracy = await probe('accuracy-probe', 'opus', ACCURACY_PROBE)
    const audibility = await probe('audibility-probe', 'sonnet', AUDIBILITY_PROBE)
    const interpreted = wanted('measured')
      ? await run(`YOU TURN MEASUREMENTS INTO FINDINGS. Read ${DIR}/probes/audit_accuracy-results.txt and audit_audibility-results.txt (one may be missing: then say so in not_checked) and open a CSV only for a number you need. For each suspicious or bad group of results find the cause in the code; results with one cause are one finding. Check first that the probe itself is right (its source is the .cpp.txt beside the results). Report a defect, not a number: no finding when the cause is the test signal, a documented limit or a choice of the preset's author. Group near-identical presets and inert preset settings into a few findings with the preset names.\n\n${findingFile('measured')}`, {
        label: 'measure:interpret', phase: 'Measure', model: 'opus', schema: HUNT_RECEIPT,
      })
      : null
    return { accuracy, audibility, interpreted }
  }

  const [measured, ...receipts] = await parallel([measure, ...hunters, ...literature])
  return {
    stage: 'hunt', used, failed, receipts: receipts.filter(Boolean), measured,
    next: `Write ${WORK}/duplicates.json, run  ${TOOL} merge , commit and push ${DIR}, then STOP and show the user the counts before the verify stage.`,
  }
}

// ---------------------------------------------------------------------------
// Stage 2: verify, critique, plan
// ---------------------------------------------------------------------------
const VERDICT_RULES = `For each finding answer three questions from the source, not from the finding's text: CORRECT: does the code really do this on the path that is used? CONTEXT: is it guarded elsewhere, unreachable, or a documented decision (code comments, specs/seraphis-phase*/spec.md)? IMPACT: does the consequence follow, and how large is it (dB, cents, samples, which settings)? If it cites literature, check that the source supports the claim. If it cites a measurement, check the probe source and the number in ${DIR}/probes/.
verdict: confirmed = you traced it yourself; plausible = the mechanism is there but the consequence depends on something you could not settle; refuted = wrong, guarded, intended or without effect. severity: the one you would give it.
${SEVERITY}
reasoning: two to five sentences with file:line.`
const verdictFile = (name, round) => `Write ${WORK}/verdicts/${name}.json: { "round": ${round}, "verdicts": [ { "id", "verdict": "confirmed|plausible|refuted", "severity": "critical|high|medium|low", "reasoning" } ] }, run  ${TOOL} check ${WORK}/verdicts/${name}.json  until it prints OK, and return id, verdict and severity.`

async function verifySingle(id, reserve) {
  const vote = round => run(`YOU ARE A SKEPTIC. Try to refute one finding of this audit. Print it with  ${TOOL} show ${id} .${round === 2 ? ' Another skeptic refuted it; judge it on your own and do not open the other verdict.' : ''}\n${VERDICT_RULES}\n\n${verdictFile(`${id}-${round}`, round)}`, {
    label: `verify:${id}${round === 2 ? ':second' : ''}`, phase: 'Verify', model: 'opus', schema: VERDICT_RECEIPT, reserve,
  })
  const first = await vote(1)
  return first && first.verdicts.some(v => v.verdict === 'refuted') ? [first, await vote(2)] : [first]
}

const verifyBatch = (ids, reserve) =>
  run(`YOU ARE A SKEPTIC. Try to refute each of these findings; they are close to each other in the code, so read it once. Print them with  ${TOOL} show ${ids.join(' ')} .\n${VERDICT_RULES}\n\n${verdictFile(`batch-${ids[0]}`, 1)}`, {
    label: `verify:${ids[0]}+${ids.length - 1}`, phase: 'Verify', model: 'sonnet', schema: VERDICT_RECEIPT, reserve,
  })

const chunks = (list, size) => (list.length ? [list.slice(0, size), ...chunks(list.slice(size), size)] : [])
const isSerious = f => f.severity === 'critical' || f.severity === 'high'
/// The severity rules for findings that appear during this stage (promoted or from a follow-up hunter).
const verifyBySeverity = (found, reserve) => parallel([
  ...found.filter(isSerious).map(f => () => verifySingle(f.id, reserve)),
  ...chunks(found.filter(f => f.severity === 'medium').map(f => f.id), 5).map(ids => () => verifyBatch(ids, reserve)),
])

async function screenLow(reserve) {
  const screened = await run(`YOU SCREEN THE LOW FINDINGS, which nobody verifies. Print them with  ${TOOL} digest --severity low  and look for findings whose title suggests a worse defect than "low": a crash, a race, wrong pitch or level, a dead feature. Open those few with  ${TOOL} show <id>  and, where needed, the code. Raise only what is clearly under-rated.\n${SEVERITY}\nWrite ${WORK}/promotions.json: { "promotions": [ { "id", "severity": "critical|high|medium", "reason" } ] } (an empty list is a fine answer), run  ${TOOL} check ${WORK}/promotions.json  until it prints OK, and return id and severity.`, {
    label: 'verify:screen-low', phase: 'Verify', model: 'sonnet', schema: PROMOTION_RECEIPT, reserve,
  })
  return screened ? verifyBySeverity(screened.promotions, reserve) : null
}

async function verify() {
  const { singles, batches, low } = A
  // Still to come after the first round: critic 1, follow-up hunters 3, planner 1, summary 1. After the critique: 2.
  const FIRST = 6, LAST = 2
  log(`${singles.length} critical / high, ${batches.length} medium batches, ${low} low; ${used} agents used before this stage, ceiling ${CEILING}`)

  await parallel([
    ...(low ? [() => screenLow(FIRST)] : []),
    ...singles.map(id => () => verifySingle(id, FIRST)),
    ...batches.map(ids => () => verifyBatch(ids, FIRST)),
  ])

  const critic = await run(`YOU ARE THE COMPLETENESS CRITIC. Read-only, except for your output file. Print  ${TOOL} coverage  (the files each hunter read or left out) and  ${TOOL} digest  (one line per finding), and list the sources with  git ls-files plugins/seraphis/src  and  grep -hoE "krate/dsp/[a-z_/0-9]+\\.h" -r plugins/seraphis/src dsp/include/krate/dsp/systems/seraphis_*.h dsp/include/krate/dsp/systems/{continuous_body,atmosphere_engine,spectral_morph_engine}.h dsp/include/krate/dsp/effects/aether_reverb.h | sort -u . One question: which file, path or risk inside the audit's scope did nobody look at, although a defect there would be audible or harmful? Glance at the code to confirm that the gap is worth a hunter. Name at most three gaps, most important first, each by file; none is a good answer.\nWrite ${WORK}/critic.json: { "gaps": [ { "area", "files", "risk", "brief" } ] }, run  ${TOOL} check ${WORK}/critic.json  until it prints OK, and return the same gaps.`, {
    label: 'critique:critic', phase: 'Critique', model: 'opus', schema: CRITIC_RECEIPT, reserve: LAST,
  })
  const gaps = critic ? critic.gaps.slice(0, 3) : []
  await pipeline(
    gaps,
    (gap, _, i) => run(`YOU ARE A BUG HUNTER filling a gap that the audit's critic found. Read-only, except for your output file. Area: ${gap.area}. Files: ${gap.files}. Risk: ${gap.risk}\n${gap.brief}\nAlready reported (do not repeat):  ${TOOL} digest | grep <file name> .\n\n${findingFile(`followup-${i + 1}`)}\nException to "counts only": return the id and severity of each finding, as the check command prints them.`, {
      label: `critique:followup-${i + 1}`, phase: 'Critique', model: 'opus', schema: FOLLOWUP_RECEIPT, reserve: LAST,
    }),
    receipt => (receipt ? verifyBySeverity(receipt.findings, LAST) : null),
  )

  const [plan, summary] = await parallel([
    () => run(`YOU PLAN THE FIXES. Read-only, except for your output file. Print every open finding with  ${TOOL} digest --surviving  and open details with  ${TOOL} show <id...>  only where the title is not enough to place it. A script writes the briefs from the findings and your list, so return structure, not prose.
Write ${WORK}/plan.json:
{ "phases": [ { "n", "name", "goal": "one sentence" } ],
  "tasks": [ { "task_id": "T<phase>.<n>", "phase", "title", "finding_ids", "prerequisites": ["task ids whose code this task needs"], "flags", "model": "opus|sonnet", "exclusive", "ruling": "none|before|after_verification|after_result", "ruling_question": "" , "ruling_default": "the option the plan assumes", "estimate_min", "touches": [ { "file", "symbols": ["Class::function"] } ], "creates": ["new test files"], "fix_notes": "one to four sentences: what the findings share, the order of the edits, what must not change" } ] }
RULES
- Every open finding is in exactly one task. One task = one root cause in one code region; findings with one cause, or in one function, share a task. Put low findings together by file; a low finding in a function that another task edits goes into that task.
- Phases in this order, leaving out empty ones: critical and high defects; medium defects; corrections of the sound against the literature or a measurement (cloud and morph, body, atmosphere, Aether, effects); dead parameters and then preset data; low findings; tests.
- Tasks run at the same time in separate worktrees when they share no function, so be exact in touches: qualified function names; "*" = the whole file; "+" = only adds lines. Paths are repo-relative. A new test file goes in creates, its source-list line in touches as "+".
- flags, only where they apply: CROSS-PLUGIN IMPACT (dsp/include or plugins/shared; the cloud, body, atmosphere and Aether are shared with Vorago), STATE-COMPAT, PRESET-IMPACT (factory presets sound different), LITERATURE, UI, THREADING, MACOS. The script adds VERIFY-FIRST.
- model: opus for DSP, threading, state, shared code and critical or high findings; sonnet for mechanical tasks and test gaps.
- exclusive: true only for a task that regenerates presets, changes build configuration or moves code across a file.
- ruling: "before" when the user has to choose between real options (a change of sound, of a preset, of a feature), otherwise "none".
Run  ${TOOL} check ${WORK}/plan.json  until it prints OK.`, {
      label: 'plan:tasks', phase: 'Plan', model: 'opus', schema: DONE_RECEIPT,
    }),
    () => run(`YOU WRITE THE ONE-PAGE SUMMARY of the audit report for the plugin's owner. Print  ${TOOL} digest --surviving  and the details of the critical and high findings with  ${TOOL} show <id...> . Write ${WORK}/summary.md, at most 450 words, no heading: first two sentences on the state of the plugin as the findings show it; then the main defects, grouped by what the user hears or sees, each with its finding ids and, when it is not CONFIRMED, its status; then one short paragraph on what was not looked at (${TOOL} coverage; findings with status UNVERIFIED). Plain words, no praise, nothing that is not in the findings.`, {
      label: 'plan:summary', phase: 'Plan', model: 'sonnet', schema: DONE_RECEIPT,
    }),
  ])

  if (skipped.length) log(`CEILING: ${skipped.length} agents were not started; their findings stay UNVERIFIED in the report: ${skipped.join(', ')}`)
  return {
    stage: 'verify', used, skipped, failed, gaps: gaps.map(g => g.area), plan, summary,
    next: `Run  ${TOOL} render --date <today>  and  node tools/audit-fix-tasks.js ${DIR}/tasks --complete , then commit and push ${DIR}.`,
  }
}

if (A.stage === 'verify' && !(Array.isArray(A.singles) && Array.isArray(A.batches) && Number.isInteger(A.low))) {
  throw new Error(`the verify stage needs the args that  ${TOOL} merge  prints`)
}
if (A.stage !== 'hunt' && A.stage !== 'verify') throw new Error('args.stage must be "hunt" or "verify"')
return A.stage === 'hunt' ? hunt() : verify()
