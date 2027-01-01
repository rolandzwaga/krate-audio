export const meta = {
  name: 'innexus-audit',
  description: 'Economical audit of the Innexus harmonic analysis / resynthesis instrument in two stages with a stop between them and a hard ceiling of 150 agents: (1) hunt: 12 bug hunters, 4 literature reviewers, 2 probe authors and 1 interpreter; (2) verify: one Opus skeptic per critical / high finding, Sonnet batches for medium, a screen for low, one critic round, then the task plan. A script, not agents, writes the report and the briefs.',
  whenToUse: 'When you want a correctness and sound-quality audit of plugins/innexus that ends in specs/innexus-audit/report.md, fix-plan.md and one brief per task for innexus-fix. Areas that a permanent check guards are left out. Runs on Linux (the cloud container). The steps around the two stages are in the header of the script. args: { stage: "hunt", only?: ["threading"] } (only = rerun hunters that failed), then, after the user saw the counts, { stage: "verify", singles, batches, low } as printed by node tools/audit-report.js merge --plugin innexus, plus used?: N when more than the 19 planned hunt agents ran.',
  phases: [
    { title: 'Hunt', detail: '12 bug hunters: 8 Opus (signal path, threading), 4 Sonnet (parameters, editor, July regressions, tests)' },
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
//   1. Build innexus_tests and run the suite once:
//        cmake --build build/linux-release --target innexus_tests
//        node tools/run-gate.js --scope all --bin build/linux-release/bin/Release --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]' innexus_tests   # gate-all-ok: audit baseline
//      A red case is a finding: write it to specs/innexus-audit/work/hunt/suite.json.
//   2. This workflow with { stage: 'hunt' }.
//   3. Read the titles and write the duplicates to specs/innexus-audit/work/duplicates.json (format: header of the
//      report script), then  node tools/audit-report.js merge --plugin innexus ; commit and push specs/innexus-audit ; STOP and
//      show the user the counts and the size of the next stage.
//   4. On the user's go: this workflow with the args that merge printed.
//   5. node tools/audit-report.js render --date <today> --plugin innexus ; node tools/audit-fix-tasks.js
//      specs/innexus-audit/tasks --complete ; commit and push.
//
// Why it is built this way: the Membrum audit sent each of 272 findings to three Opus skeptics (816 agents) to refute
// 13. Here the agent count does not grow with low findings, batches share the reading, and the ceiling is enforced.
// ---------------------------------------------------------------------------
const CEILING = 150
const A = args && typeof args === 'object' ? args : {}
const DIR = 'specs/innexus-audit'
const WORK = `${DIR}/work`
const TOOL = 'node tools/audit-report.js --plugin innexus'

// ---------------------------------------------------------------------------
// Prompts
// ---------------------------------------------------------------------------
const BASE = `You are one agent of an audit of Innexus (plugins/innexus), a VST3/AU instrument that analyses audio into harmonic + residual frames and resynthesises them, with an optional physical-modelling path. Work from the repository root. Today's code is the only truth: comments, specs and docs can be stale.

ORIENTATION (names, not promises; check in the code):
- Sample mode: SampleAnalyzer (src/dsp/sample_analyzer.cpp) analyses a WAV on a background thread into a SampleAnalysis. Sidechain mode: LiveAnalysisPipeline (src/dsp/live_analysis_pipeline.cpp) analyses the aux input on the audio thread. Both use the analysis headers in dsp/include/krate/dsp/{processors,systems}/ and give one HarmonicFrame + ResidualFrame per hop.
- Processor::process uses the shared HostBlockSlicer, which calls Processor::render (src/processor/processor.cpp, one function of about 1,400 lines) per slice: recall / capture, freeze, filter, morph, evolution, then the sample loop with blend, modulators, harmonic physics, the voices and the master section. Notes are in processor_midi.cpp, parameters in processor_params.cpp, state in processor_state.cpp.

OUT OF SCOPE, a permanent check guards it: allocation in process(), the state and preset save / load paths, block-size and sample-rate invariance (rows in plugins/innexus/tests/block_rate_baseline.txt are known and ruled on), two editor windows, zoom and cached view pointers, compiler warnings, fast-math and portability. Also out of scope: documentation drift, duplicated code, style.
INTENDED, not a defect: the mono harmonic sieve runs only for a voiced F0 and is off for polyphonic material; pass 2 of the offline analysis sets per-partial bandwidth to 0; the oscillator bank keeps its phase across frames; a replaced analysis is freed only outside process(); kPartialCountId is a StringListParameter; harmonic physics is a creative model.

ECONOMY: every token is paid for. Use Grep and read the functions you need, not whole large files; never read a file twice; no side quests; no narration. Do not start other agents. No tool call may take longer than 270 seconds: start a longer command detached with its output in a log and wait in shorter calls. Write files with the Write tool (a hook blocks heredocs).`

const SEVERITY = `SEVERITY: critical = crash, unsafe or wrong audio, stuck notes or data loss in normal use; high = an audible or host-visible defect in common use; medium = an edge-case defect or a trap; low = minor.`

const findingFile = name => `OUTPUT. Write ${WORK}/hunt/${name}.json:
{ "findings": [ { "title", "severity": "critical|high|medium|low", "file": "one repo-relative path", "line": "123 or 123-130", "problem", "consequence", "evidence": "the code line(s) quoted, or the measured number", "suggested_fix": "file, function and the change", "failing_test": "TEST_CASE name, file, what it asserts", "sources": ["only for a literature claim"] } ], "covered": ["files you really read"], "not_checked": ["what your brief asks for and you did not check"] }
Every finding cites code you read, a number you have or a source you opened. One real defect beats ten maybes; report none if there are none. Critical and high findings need a concrete suggested_fix and failing_test, because the fix is made from them by an agent that sees nothing else. Keep low findings to one short sentence per field and leave their failing_test empty.
${SEVERITY}
Then run  ${TOOL} check ${WORK}/hunt/${name}.json  and correct the file until it prints OK. Return the counts only.`

const HUNTERS = [
  {
    key: 'analysis-pitch', model: 'opus',
    brief: `PRE-PROCESSING AND PITCH DETECTION. Files: plugins/innexus/src/dsp/pre_processing_pipeline.h, analysis_decimator.h, the pitch parts of sample_analyzer.cpp and live_analysis_pipeline.cpp; dsp headers yin_pitch_detector.h, multi_pitch_detector.h, subharmonic_validator.h.
Ask: do transient suppression and the noise gate remove attacks or chop decays that the instrument should reproduce? Is the YIN window long enough for the lowest F0 that each mode claims? Octave errors, a missing fundamental, a dominant second harmonic. Confidence and voicing thresholds: are they on the scale the detector delivers? When does the offline polyphony guard trigger wrongly (vibrato, glides, noisy attacks) or not at all? Silence, DC, clipped, very short and very long input. Do the offline and the live path treat the same signal alike?`,
  },
  {
    key: 'analysis-partials', model: 'opus',
    brief: `SPECTRAL PEAKS AND PARTIAL TRACKING, offline and live. Files: plugins/innexus/src/dsp/dual_stft_config.h, the STFT and tracking parts of sample_analyzer.cpp and live_analysis_pipeline.cpp; dsp headers partial_tracker.h, multi_source_sieve.h, harmonic_model_builder.h, and the parts of stft.h and spectral_buffer.h they use.
Ask: is the window gain compensated so that a full-scale sine reads amplitude 1, the same in both paths and for both windows? How are the long and the short window merged at their border: duplicates, gaps, level steps? Peak interpolation bias. Does the sieve reject low or inharmonic partials or keep spurious ones? Birth, death and matching across frames; capacity limits when many peaks arrive. Smoothing that smears attacks. Frames with few or no partials: division, stale values.`,
  },
  {
    key: 'resynthesis', model: 'opus',
    brief: `RESIDUAL MODEL AND OSCILLATOR BANK. Files: dsp headers residual_analyzer.h, residual_synthesizer.h, spectral_coring_estimator.h, harmonic_oscillator_bank.h, harmonic_frame_utils.h; their call sites in plugins/innexus/src/processor/processor.cpp (broadcastFrameToVoices, syncResidualGeometry) and processor_midi.cpp.
Ask: does a pure tone leave a residual that should not exist (window leakage, unsieved partials counted as noise)? Does residual energy survive analysis and synthesis at the same level? Is any partial turned into noise by a wrong bandwidth? Does the recurrence stay stable when detune, modulation, pitch bend, inharmonicity and note expression multiply on a high partial? Partials at and above Nyquist. Amplitude drift over minutes. Clicks at a frame change, a partial-count change and a voice start. Pan and detune tables that lag behind their parameter.`,
  },
  {
    key: 'frame-pipeline', model: 'opus',
    brief: `FRAME PIPELINE. Files: plugins/innexus/src/processor/processor.cpp (Processor::render from the recall trigger to the modulators, applyModulatorAmplitude, applyHarmonicPhysics, onCell) and src/dsp/{evolution_engine,harmonic_blender,harmonic_modulator,harmonic_physics,spectral_decay_envelope}.h; dsp header harmonic_snapshot.h.
Ask: which stage wins when several are on (recall and capture together, freeze with evolution, blend with evolution, morph without a frozen frame)? Does each feature change only what it says (modulator target Amplitude / Frequency / Pan)? What happens with empty memory slots, all blend weights 0, different partial counts in two frames? Are fields lost when a frame becomes a snapshot and comes back (bandwidth, residual, ADSR)? Triggers lost or fired twice. Clicks on freeze, morph, recall and filter changes. Is a frame rebuilt from a source that an earlier stage already changed?`,
  },
  {
    key: 'physical-path', model: 'opus',
    brief: `PHYSICAL MODELLING as Innexus wires it. Files: plugins/innexus/src/processor/innexus_voice.h, src/dsp/physical_model_mixer.h, initVoiceForNoteOn in processor_midi.cpp, the voice part of Processor::render; dsp headers modal_resonator_bank.h, waveguide_string.h, impact_exciter.h, bow_exciter.h, body_resonance.h, sympathetic_resonance.h (read the contracts and the functions Innexus calls).
The Membrum audit already reviewed most of these headers. First run  grep -n "^#### MB-" specs/membrum-audit/report.md | grep -i "modal\\|waveguide\\|sympathetic\\|bow\\|friction\\|impact\\|string"  and read the entries that concern a header Innexus uses: is that defect still in today's header, and does Innexus hit it? Put the MB id in the title. Do not re-research the physics.
Then ask: are modes, string, exciter and body configured from the right frame and the right pitch, also after pitch bend and a retrigger? Calls made in the wrong order, with the wrong unit, or missing (prepare, reset, silence)? Switching exciter or resonator while a voice rings. Resonators that never decay or blow up at parameter extremes. Level jumps when Physical Model Mix moves. Parameters that reach the DSP only at the next note.`,
  },
  {
    key: 'voices-levels', model: 'opus',
    brief: `VOICES, MIDI, LEVELS AND MASTER. Files: plugins/innexus/src/processor/processor_midi.cpp (all of it), innexus_voice.h, the voice envelopes and the master part of Processor::render; dsp headers voice_allocator.h, adsr_envelope.h, and the detected-ADSR path (src/dsp/envelope_detector.h).
Ask: note-off by noteId and by pitch, the same pitch twice, steal, retrigger and a voice-mode change with notes held: stuck, lost or doubled notes? Note expression and pitch bend reaching every stage of the voice, including the physical one? Is a voice freed when it is silent, and not before? Polyphony compensation: does the level jump when a voice starts or ends? Default levels, headroom, and how often the always-on soft limiter shapes ordinary playing. ADSR Amount between 0 and 1, and the interplay of ADSR and Release. Are ADSR values detected from a sample applied to the right notes and shown correctly?`,
  },
  {
    key: 'live-sidechain', model: 'opus',
    brief: `LIVE SIDECHAIN AND FEEDBACK. Files: plugins/innexus/src/dsp/live_analysis_pipeline.{h,cpp}, Processor::processSidechainSlice, nextCut, syncResidualGeometry and the confidence-gated freeze in processor.cpp, spectral_decay_envelope.h, and the bus set-up (initialize, setBusArrangements, plugins/innexus/resources/auv3 and au-info.plist for the bus counts).
Ask: bus absent, inactive, mono or null. Input that stops, starts, or stays just around the gate. Does the confidence gate freeze or release at the wrong moment? Does analysis feedback run away, or sound with no input? Switching Input Source or Latency Mode while notes ring. What state survives a switch or a transport stop that should not? The cost of one hop: is the work of an analysis frame done in one slice, and how large is that peak? Is the real latency what the documentation and the host are told?`,
  },
  {
    key: 'threading', model: 'opus',
    brief: `THREADING, limited to what the existing checks cannot see. They cover operator new inside process(), a static scan for allocation and locks, and the state and preset paths. They do NOT cover malloc-family and FFT allocations at run time, data shared between threads, or object lifetime.
Files: every atomic, pointer and plain member that two threads touch in plugins/innexus/src/processor/processor.h and its .cpp files, src/dsp/sample_analyzer.{h,cpp}, src/controller/controller.cpp (display data, notify), plugins/shared/src/display/shared_display_bridge.*.
List each item shared by the analysis thread, the message thread, the timer and the audio thread, with its writer, its reader and its ordering. Report only the wrong ones. Ask: the analysis hand-over (a second sample loaded while one is analysed, two replaced analyses before the next clean-up, destruction or setActive(false) during an analysis), the pending state load against a pending sample load, memory-slot publishing, torn reads of display data, the processor destroyed before the controller, memory orders that are too weak on ARM.`,
  },
  {
    key: 'parameters', model: 'sonnet',
    brief: `PARAMETERS. Files: plugins/innexus/src/plugin_ids.h, parameters/, state/component_state.h, processor/processor_params.cpp, processor.h, the registration in controller/controller.cpp, controller/controller_param_display.cpp.
Build one table with a small script or grep: ID, registered, handled in onParam, member, place of use in the DSP, default (controller, processor, state), range (display against DSP). Report each row that disagrees: registered but never used; used with another range, curve or default than displayed; normalized read as plain or the reverse; list entry counts against enum ranges; off-by-one in step rounding; display text that shows another value or unit than the DSP applies. Then find parameters that do nothing or almost nothing: overwritten, cancelled later, scaled to near zero, or acting only in a context the editor does not show. Confirm each in the DSP code, not only in the table. Do not put the table into your output.`,
  },
  {
    key: 'editor-wiring', model: 'sonnet',
    brief: `EDITOR WIRING. Files: plugins/innexus/resources/editor.uidesc, plugins/innexus/src/controller/ (controller.cpp, controller_view_sync.cpp, controller_adsr.cpp, modulator_sub_controller.*, sample_drop_target.h, views/).
Ask: control-tags against plugin_ids.h; menu and segment entries against the parameter's steps, in the same order; parameters with no control and controls with no parameter; containers shown or hidden for the wrong Exciter, Resonance or Input Source value, also right after a state load and when the editor opens; controls that stay live although they cannot act; edits without beginEdit / endEdit; displays (partials, confidence, memory slots, evolution, modulators, ADSR) fed with the wrong field, scale or voice; the sample load and drop paths (failed load, several files, unusual paths, the file name after a state load). Every finding must name the interaction a fix has to keep.`,
  },
  {
    key: 'july-regressions', model: 'sonnet',
    brief: `REGRESSIONS FROM THE JULY AUDIT. Read plugins/innexus/docs/audit-2026-07-implementation-plan.md item by item (WI-1 to WI-22 and the quick-sweep items). For each: open today's code where the item points (find it by function name, line numbers moved) and decide: fixed everywhere; fixed in one place but not in a sibling (offline but not live, modulator 1 but not 2); still present; or never decided (the "verify first" items). Report only the last three, with the item id in the title. An item that a permanent check now guards counts as fixed. List the ids of the fixed items, one line in total, as the first entry of not_checked.`,
  },
  {
    key: 'weak-tests', model: 'sonnet',
    brief: `WEAK OR MISSING TESTS. Files: plugins/innexus/tests/ and the dsp/tests/unit files of the analysis and resynthesis headers.
Find tests that cannot fail or prove nothing: no assertion, only "not silent", margins wider than the effect, a recomputation of the code under test, cases that read a WAV from an absolute path such as C:/test and pass when it is absent, hidden cases that hide a real red. Start with a search for such patterns and open only the hits. Then name the riskiest behaviour with no real test: analysis accuracy on signals with known content, offline against live on one signal, octave traps, resynthesis against its source, modulator target isolation, steal and retrigger clicks, feedback stability. Severity: high only when the test hides or would have caught a defect users can hear. For each gap give the file to extend, the TEST_CASE name and the assertion.`,
  },
]

const TOPICS = [
  {
    key: 'lit-pitch', title: 'Pitch detection: YIN, multi-pitch detection, the polyphony guard',
    brief: `Code: dsp headers yin_pitch_detector.h, multi_pitch_detector.h, subharmonic_validator.h; the guard in plugins/innexus/src/dsp/sample_analyzer.cpp; plugins/innexus/docs/polyphonic-f0-design-notes-2026-07.md for recorded decisions.
Compare: the difference function and its cumulative mean normalisation, threshold and dip choice, parabolic refinement (on which function), window length against the lowest F0 (de Cheveigné and Kawahara 2002); the multi-pitch salience and cancellation scheme against the method it follows (for example Klapuri); the use of the aperiodicity value as a confidence.`,
    sources: `YIN (full text): https://cagnazzo.wp.imt.fr/files/2013/05/2002_JASA_YIN.pdf
Comparison of F0 estimators: https://www.ee.columbia.edu/~dpwe/papers/deChevK01-ptrack.pdf
Klapuri 2006, summing harmonic amplitudes: https://archives.ismir.net/ismir2006/paper/000125.pdf`,
  },
  {
    key: 'lit-partials', title: 'Spectral peaks and partial tracking: windows, interpolation, harmonic sieve, inharmonicity',
    brief: `Code: plugins/innexus/src/dsp/dual_stft_config.h, dsp headers partial_tracker.h, multi_source_sieve.h, window_functions.h.
Compare: Blackman-Harris main-lobe width against the spacing of partials that each window must separate; the interpolation formula and the magnitude scale it works on (Smith and Serra; Abe and Smith); amplitude correction; peak continuation (McAulay and Quatieri 1986; Serra); the sieve's tolerance against real stiff-string inharmonicity f_n = n f0 sqrt(1 + B n^2) (Fletcher).`,
    sources: `Quadratic peak interpolation: https://ccrma.stanford.edu/~jos/sasp/Quadratic_Interpolation_Spectral_Peaks.html (the same book covers windows)
Abe and Smith, bias of the method: https://ccrma.stanford.edu/STANM/stanms/stanm116/stanm116.pdf
McAulay and Quatieri, overview by the authors: https://archive.ll.mit.edu/publications/journal/pdf/vol01_no2/1.2.3.speechprocessing.pdf
Stiff string: https://ccrma.stanford.edu/~jos/pasp/Stiff_String.html and https://ccrma.stanford.edu/~jos/pasp/Stiff_String_Synthesis_Models.html`,
  },
  {
    key: 'lit-residual', title: 'Residual and noise model, bandwidth-enhanced partials',
    brief: `Code: dsp headers residual_analyzer.h, residual_synthesizer.h, spectral_coring_estimator.h, and the bandwidth handling in partial_tracker.h and harmonic_oscillator_bank.h.
Compare: how the stochastic part is estimated and how its energy is measured and rebuilt (Serra and Smith 1990); noise scaling through window and overlap-add; the bandwidth-enhanced oscillator, its energy split and its noise modulation (Fitz and Haken, Loris).`,
    sources: `Serra and Smith 1990 (scan): https://repositori.upf.edu/bitstreams/de5b327a-f37b-43fd-a77e-c3ddfb920f8a/download
Serra's thesis (scan, 168 pages): https://ccrma.stanford.edu/files/papers/stanm58.pdf
Short form of it: https://ccrma.stanford.edu/~jos/sasp/Spectral_Modeling_Synthesis.html
Loris 1.8 source, the authors' own bandwidth formulas in src/Oscillator.C: https://sourceforge.net/projects/loris/files/latest/download
Fitz and Fulop on reassignment: https://arxiv.org/pdf/0903.3080`,
  },
  {
    key: 'lit-resynthesis', title: 'Resynthesis: oscillator bank, frame interpolation, morphing, freeze',
    brief: `Code: dsp headers harmonic_oscillator_bank.h, harmonic_frame_utils.h, harmonic_snapshot.h; plugins/innexus/src/dsp/harmonic_blender.h, spectral_decay_envelope.h.
Compare: the recurrence (Gordon and Smith 1985): stability bound, amplitude behaviour when the frequency changes, drift; amplitude and frequency interpolation between frames (McAulay and Quatieri); interpolation of partial amplitudes for morphing (linear or dB) and partial matching; the decay law by frequency used for a held spectrum.`,
    sources: `Magic-circle oscillator (Gordon and Smith) and alternatives: https://ccrma.stanford.edu/~jos/pasp/Digital_Sinusoid_Generators.html and https://ccrma.stanford.edu/~jos/pasp/Digital_Waveguide_Oscillator.html
McAulay and Quatieri, overview by the authors: https://archive.ll.mit.edu/publications/journal/pdf/vol01_no2/1.2.3.speechprocessing.pdf
Interpolation strategies for morphing (McGill thesis, 2010): https://mcgill.scholaris.ca/server/api/core/bitstreams/2886e261-e560-4460-82d6-e315fe0cd469/content
Morphing by feature interpolation: https://hal.science/hal-00604386/file/caetano_morph_ICASSP2011_biblio.pdf and https://www.mcgill.ca/mpcl/files/mpcl/kazazis_2016_dafx.pdf`,
  },
]

const PROBE_RULES = `HOW. The build tree is build/linux-release (4 cores, already configured and built). Write one test file plugins/innexus/tests/audit/<name>.cpp with cases tagged [.][audit-probe], add it to the innexus_tests source list in plugins/innexus/tests/CMakeLists.txt, and build:  cmake --build build/linux-release --target innexus_tests . Run:  node tools/run-gate.js --scope all --bin build/linux-release/bin/Release --out <your scratch dir> --filter '[audit-probe]' innexus_tests   # gate-all-ok: only the hidden probe cases  . Keep the whole probe run under about 10 minutes.
Model the harness on plugins/innexus/tests/integration/innexus_processor_tests.cpp (a hand-built SampleAnalysis handed over with Processor::testInjectAnalysis), sample_load_e2e_tests.cpp (the real analyser on a generated WAV), sidechain_integration_tests.cpp, and unit/processor/{sample_analyzer_tests,live_analysis_pipeline_tests}.cpp; the helpers are in tests/test_helpers/ (spectral_analysis.h, artifact_detection.h, signal_metrics.h, audio_features.h, test_signals.h). Synthesise every signal; seeded noise only; temporary WAVs outside the repository. Measure levels, frequencies and counts, never time or CPU. Print only summary and suspicious lines; write every row to a CSV.
Check the harness first: one case whose answer is known must come out right before you trust the rest. A surprising number is your bug until you showed otherwise.
AFTERWARDS: keep the source as ${DIR}/probes/<name>.cpp.txt and the results beside it (<name>-results.txt and the CSVs); then remove plugins/innexus/tests/audit/ and restore plugins/innexus/tests/CMakeLists.txt with git checkout, so that git status --porcelain plugins/ is empty. Never change plugin or DSP code, never commit.
<name>-results.txt: the definitions, then one line per measurement: name | set-up | metric = value | bar | ok, suspicious or bad. For suspicious and bad lines add the function you suspect.`

const ACCURACY_PROBE = `YOUR TASK: the ACCURACY PROBE (<name> = audit_accuracy). Put numbers on three questions.

SIGNALS (3 s, peak -6 dBFS): S1 harmonic tones, 32 harmonics at 1/n, F0 = 40, 55, 82.41, 110, 220, 440, 880, 1760, 3520 Hz; S2 a vowel-like tone at 146.83 Hz with resonances at 700, 1200, 2600 Hz; S3 a stiff string at 110 Hz, partial n at n F0 sqrt(1 + B n^2), B = 1e-4 and 1e-3, T60 2 s; S4 S1 at 220 Hz with white noise at 40, 20 and 10 dB SNR; S5 S1 at 220 Hz with +/-50 cents vibrato at 5 Hz, and a glide 220 to 440 Hz; S6 S1 at 220 Hz under a known ADSR; S7 traps: a missing fundamental, a second harmonic at +12 dB, one sine at 1 kHz; S8 a dyad and a triad; S9 silence, DC, white noise, one click.

A. ANALYSIS. Every signal through the offline SampleAnalyzer and through LiveAnalysisPipeline in both latency modes. Per signal and path, over the steady part: F0 error in cents, voiced share, partials missing and spurious, frequency error (cents) and amplitude error (dB) of partials 1 to 16, frame-to-frame jitter, bandwidth, and for S4 the residual energy against the true noise. For S6 the detected ADSR against the true one. Then offline against live on the same signal.
   bad = an octave error or more than 50 cents on a clean tone inside the documented range, a missing partial among the first 8, more than 3 dB or 10 cents on the first 8, voiced on S9, bandwidth above 0.2 on a clean tone. suspicious = half of that, or 3 dB / 10 cents between the two paths.
B. RESYNTHESIS. S1 (110, 220, 440, 1760 Hz), S2, S3, S4 (20 dB), S6: analyse, play through the real Processor at the source's pitch with default parameters and compare with the source: harmonics 1 to 16 in dB after level alignment, overall level, band distance over 24 log bands, harmonic-to-noise ratio, pitch in cents, envelope correlation. Repeat with Residual Level 0, with Partial Count 48 and 96, and an octave up and down.
   bad = band distance above 6 dB, a harmonic among the first 8 off by more than 6 dB, a harmonic-to-noise ratio 12 dB worse, pitch off by more than 10 cents. suspicious = half of that.
C. HARD DEFECTS, with an injected analysis of a 110 Hz tone, 48 kHz, block 512. Voice mode x exciter x resonator x Physical Model Mix (0, 0.5, 1): peak, DC, NaN count, clicks, tail length. Notes 24 to 108: pitch error, and energy at aliased frequencies for the high ones. Retrigger, steal and voice-mode change while notes ring: clicks. Exciter, resonator, input source, freeze, recall and partial-count changes on a held note: clicks. Modulator with each target: does it move only that quantity? Analysis Feedback at maximum after the input stops: does it die away? Sympathetic Amount at 1 with no note: silent?`

const AUDIBILITY_PROBE = `YOUR TASK: the AUDIBILITY PROBE (<name> = audit_audibility). Put numbers on two questions. ${DIR}/probes/audit_accuracy.cpp.txt, if it exists, holds a working harness: reuse it.

SOURCES, each as an injected analysis: R1 110 Hz, 48 harmonics at 1/n, low residual; R2 vowel-like at 146.83 Hz with slow movement; R3 an inharmonic decaying tone with a noisy onset.
FEATURES per render: peak, RMS, DC, NaN count, share of samples above the soft limiter's knee, tail length, spectral centroid, 24 log bands in dB, level modulation depth and rate, channel correlation. bandDist = RMS difference of two band vectors in dB.

A. PRESETS. Each of the 54 factory presets (INNEXUS_RESOURCES_DIR/presets) through Processor::setState on each source, note C3 held 3 s. Flag: silent, limiting above 1 % of samples, DC, NaN, a tail longer than 8 s. INERT: for each feature a preset switches on or moves from its default, render once more with that feature at its default; no change (bandDist under 0.5 dB and centroid under 1 %) means the setting cannot be heard: say why (an empty memory slot, mix 0, a disabled section). SAMENESS: pairs with bandDist under 3 dB and centroid, tail and modulation alike on all three sources; and presets that match the default state.
B. PARAMETERS. Every registered parameter except Bypass, in the context where it should matter (the right exciter, resonator, mix, enable switch, filled memory slots, or sidechain input), at 0, 0.25, 0.5, 0.75 and 1, or every step of a list, on R1 and R3: the largest change of level, centroid, tail, bandDist, modulation, correlation and pitch. bad = bit-identical on both sources; suspicious = under 1 dB, 5 %, 5 % and 5 cents everywhere, or a jump above 12 dB between two steps. Note which parameters act only on the next note.`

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
    run(`YOU COMPARE CODE WITH PUBLISHED LITERATURE. Read-only, except for your output file. Topic: ${t.title}.\n${t.brief}\nFirst write down what the code really does, then compare it with the published method. These sources were downloaded from this container before; start with them:\n${t.sources}\nDownload with curl -sL into a temporary directory outside the repository and use pdftotext; a scan has no text, so open only the pages you need with the Read tool (pages). If you need another paper, load WebSearch with ToolSearch. When a site is blocked, do not try to get around it: put the paper and its host in not_checked, and the user will be asked. Papers, theses and textbooks count; blogs and forums do not. Report a deviation only if it should be audible or measurable in Innexus, and say how large the effect is. A documented, deliberate simplification is not a finding. Every finding lists its sources with author, title, year and equation or section, and says so if you could read only an abstract or a second-hand account.\n\n${findingFile(t.key)}`, {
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
const VERDICT_RULES = `For each finding answer three questions from the source, not from the finding's text: CORRECT: does the code really do this on the path that is used? CONTEXT: is it guarded elsewhere, unreachable, or a documented decision (code comments, plugins/innexus/docs/, specs/)? IMPACT: does the consequence follow, and how large is it (dB, cents, samples, which settings)? If it cites literature, check that the source supports the claim. If it cites a measurement, check the probe source and the number in ${DIR}/probes/.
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

  const critic = await run(`YOU ARE THE COMPLETENESS CRITIC. Read-only, except for your output file. Print  ${TOOL} coverage  (the files each hunter read or left out) and  ${TOOL} digest  (one line per finding), and list the sources with  git ls-files plugins/innexus/src  and  grep -rhoE "krate/dsp/[a-z_/0-9]+\\.h" plugins/innexus/src | sort -u . One question: which file, path or risk inside the audit's scope did nobody look at, although a defect there would be audible or harmful? Glance at the code to confirm that the gap is worth a hunter. Name at most three gaps, most important first, each by file; none is a good answer.\nWrite ${WORK}/critic.json: { "gaps": [ { "area", "files", "risk", "brief" } ] }, run  ${TOOL} check ${WORK}/critic.json  until it prints OK, and return the same gaps.`, {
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
- Phases in this order, leaving out empty ones: critical and high defects; medium defects; analysis and resynthesis corrections (analysis before the synthesis that uses it); dead parameters and then preset data; low findings; tests.
- Tasks run at the same time in separate worktrees when they share no function, so be exact in touches: qualified function names; for the long Processor::render use render:<stage> with one of live-frame, recall, capture, early-return, slice-setup, freeze, filter, morph, live-freeze, evolution-setup, frame-loop, voice-loop, master, publish; "*" = the whole file; "+" = only adds lines. Paths are repo-relative. A new test file goes in creates, its source-list line in touches as "+".
- flags, only where they apply: CROSS-PLUGIN IMPACT (dsp/include or plugins/shared), STATE-COMPAT, PRESET-IMPACT (factory presets sound different), LITERATURE, UI, THREADING, MACOS. The script adds VERIFY-FIRST.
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
