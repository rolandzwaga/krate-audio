export const meta = {
  name: 'ruinae-audit',
  description: 'Economical second audit of the Ruinae synthesizer in two stages with a stop between them and a hard ceiling of 150 agents. It covers what the audit of November 2026 missed: the literature, new measurements, the code changed since, and whether the old fixes still hold. (1) hunt: 9 bug hunters, 4 literature reviewers, 2 probe authors and 1 interpreter; (2) verify: one Opus skeptic per critical / high finding, Sonnet batches for medium, a screen for low, one critic round, then the task plan. A script, not agents, writes the report and the briefs.',
  whenToUse: 'When you want a correctness and sound-quality audit of plugins/ruinae that ends in specs/ruinae-audit-2/report.md, fix-plan.md and one brief per task. specs/ruinae-audit/ (November 2026) stays as it is. Areas that a permanent check guards are left out. Runs on Linux (the cloud container). The steps around the two stages are in the header of the script. args: { stage: "hunt", only?: ["changed-voice"] } (only = rerun hunters that failed), then, after the user saw the counts, { stage: "verify", singles, batches, low } as printed by node tools/audit-report.js merge --plugin ruinae, plus used?: N when more than the 16 planned hunt agents ran.',
  phases: [
    { title: 'Hunt', detail: '9 bug hunters: 5 Opus (code changed since November by signal path, modulation sources), 4 Sonnet (parameters and state, editor, November fixes)' },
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
//   1. Full git history (the hunters diff against SINCE). Build ruinae_tests and run the suite once:
//        cmake --build build/linux-release --target ruinae_tests
//        node tools/run-gate.js --scope all --bin build/linux-release/bin/Release --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]' ruinae_tests   # gate-all-ok: audit baseline
//      A red case is a finding: write it to specs/ruinae-audit-2/work/hunt/suite.json.
//   2. This workflow with { stage: 'hunt' }.
//   3. Read the titles and write the duplicates to specs/ruinae-audit-2/work/duplicates.json (format: header of the
//      report script), then  node tools/audit-report.js merge --plugin ruinae ; commit and push specs/ruinae-audit-2 ;
//      STOP and show the user the counts and the size of the next stage.
//   4. On the user's go: this workflow with the args that merge printed.
//   5. node tools/audit-report.js render --date <today> --plugin ruinae ; node tools/audit-fix-tasks.js
//      specs/ruinae-audit-2/tasks --complete ; commit and push.
//
// The machinery is that of innexus-audit.js: the agent count does not grow with low findings, batches share the
// reading, and the ceiling is enforced.
// ---------------------------------------------------------------------------
/// The commit that merged the November audit's fixes.
const SINCE = '536d8af3'
const CEILING = 150
const A = args && typeof args === 'object' ? args : {}
const DIR = 'specs/ruinae-audit-2'
const WORK = `${DIR}/work`
const TOOL = 'node tools/audit-report.js --plugin ruinae'

// ---------------------------------------------------------------------------
// Prompts
// ---------------------------------------------------------------------------
const BASE = `You are one agent of an audit of Ruinae (plugins/ruinae), a VST3/AU chaos / spectral hybrid synthesizer. Work from the repository root. Today's code is the only truth: comments, specs and docs can be stale.

ORIENTATION (names, not promises; check in the code):
- plugins/ruinae/src/engine/: ruinae_voice.h (Osc A and B with 10 types, mixer with crossfade or spectral morph, filter with 13 types, distortion with 7 types, DC blocker, trance gate, VCA; 3 envelopes, voice LFO, voice routes), ruinae_engine.h (16 voices, poly / mono, global modulation, pan, width, global filter, master, soft limiter), ruinae_effects_chain.h (phaser / flanger / chorus, then 5 delay types, harmonizer, plate or hall reverb).
- Processor::process uses the shared HostBlockSlicer (plugins/shared/src/processor/block_slicer.h). Notes and the arpeggiator are in processor_midi.cpp, parameters in processor_params.cpp, state in parameters/component_state.h. The arpeggiator core (dsp/include/krate/dsp/processors/arpeggiator_core.h) and its parameters (plugins/shared/src/parameters/arp_params_common.h) are shared with Gradus.

AN EARLIER AUDIT (specs/ruinae-audit/, November 2026) reported R-001 to R-220; the fixes are in commit ${SINCE}. This audit covers what it missed. Before you report something, search it there:  grep -n "<function or keyword>" specs/ruinae-audit/fix-plan.md | cut -c1-300 . If it was reported and fixed but is back or incomplete, put the R id in the title. What the user decided stands: the table "Rulings needed before the affected task starts" in that file (lines 13 to 46).

OUT OF SCOPE, a permanent check guards it: allocation in process(), the state and preset save / load paths, block-size and sample-rate invariance (rows in plugins/ruinae/tests/block_rate_baseline.txt are known), two editor windows, zoom and cached view pointers, compiler warnings, fast-math and portability. Also out of scope: the presentation API (never published), documentation drift, duplicated code, style.
INTENDED, not a defect: delay feedback up to 1.2 self-oscillates; resonant filters are not level-compensated except the comb; oscillators and distortions have different levels above drive 0; the tape delay has three heads; the first spectral-delay echo is one FFT frame late; chaos, formant and particle oscillators can pass 0 dBFS; a free-rate arp runs while the transport is stopped; the modal beating of reverb tails; states older than version 9 keep their old sound.

ECONOMY: every token is paid for. Use Grep and read the functions you need, not whole large files; never read a file twice; no side quests; no narration. Do not start other agents. No tool call may take longer than 270 seconds: start a longer command detached with its output in a log and wait in shorter calls. Write files with the Write tool (a hook blocks heredocs).`

const SEVERITY = `SEVERITY: critical = crash, unsafe or wrong audio, stuck notes or data loss in normal use; high = an audible or host-visible defect in common use; medium = an edge-case defect or a trap; low = minor.`

const findingFile = name => `OUTPUT. Write ${WORK}/hunt/${name}.json:
{ "findings": [ { "title", "severity": "critical|high|medium|low", "file": "one repo-relative path", "line": "123 or 123-130", "problem", "consequence", "evidence": "the code line(s) quoted, or the measured number", "suggested_fix": "file, function and the change", "failing_test": "TEST_CASE name, file, what it asserts", "sources": ["only for a literature claim"] } ], "covered": ["files you really read"], "not_checked": ["what your brief asks for and you did not check"] }
Every finding cites code you read, a number you have or a source you opened. One real defect beats ten maybes; report none if there are none. Critical and high findings need a concrete suggested_fix and failing_test, because the fix is made from them by an agent that sees nothing else. Keep low findings to one short sentence per field and leave their failing_test empty.
${SEVERITY}
Then run  ${TOOL} check ${WORK}/hunt/${name}.json  and correct the file until it prints OK. Return the counts only.`

/// For the two hunters that check the November fixes, by severity.
const NOVEMBER = severity => `List the items with  grep -nE "^\\| R-[0-9]+ \\|.*\\| (${severity}) \\|" specs/ruinae-audit/fix-plan.md ; each row names its task, and the task section ("### T1.3") gives the files, the fix and the test. Leave out items whose file is in another plugin. Spend your effort where a fix can have been lost: first run  git diff --stat ${SINCE} HEAD -- plugins/ruinae dsp/include plugins/shared  and check in today's code every item whose function changed since; for the others a named regression test that still exists and still asserts the behaviour is enough. For each item decide: holds; holds in one place but not in a sibling (oscillator A but not B, poly but not mono, plate but not hall); lost again; never done (the task was skipped or only half done; the close-out record at the end of the file says what was dropped); or its test no longer proves anything. Report only the last four, with the R id in the title. List the ids that hold, in one line, as the first entry of not_checked.
`

/// For the hunters that review the code changed since the November audit.
const CHANGED = files => `This code changed after the November audit and no audit has seen the changes. Start from  git diff ${SINCE} HEAD -- <file>  file by file, then read the functions around each change as they are now; unchanged code only where a change depends on it. Files: ${files}
`

const HUNTERS = [
  {
    key: 'changed-process', model: 'opus',
    brief: `PROCESS PATH. ${CHANGED('plugins/ruinae/src/processor/{processor.cpp,processor.h,processor_midi.cpp,processor_params.cpp,processor_messaging.cpp}; plugins/shared/src/processor/{block_slicer,block_automation,block_event_cursor,host_transport,process_bus}.h as Ruinae uses them.')}Ask: is every event and parameter point applied once, in order, at its own sample, also when several share a sample, when a note and a parameter meet, or when the last slice is short? Is an event lost when a buffer or a queue is full? Parameters applied per slice that restart a ramp, retrigger or rebuild a table. Arp events against engine slices: does the arp see the same notes and the same tempo as the engine? Transport start, stop, loop jump and tempo change in the middle of a block. Bypass, flush calls without audio, no output bus, zero samples. What the slicer does when the block exceeds the slice cap.`,
  },
  {
    key: 'changed-voice', model: 'opus',
    brief: `VOICE AND ENGINE. ${CHANGED('plugins/ruinae/src/engine/{ruinae_voice,ruinae_engine}.h; dsp headers smoother.h, control_clock.h, adsr_envelope.h, mono_handler.h, trance_gate.h, polyblep_oscillator.h, ladder_filter.h, self_oscillating_filter.h, svf.h, lfo.h, oscillator_adapters.h, selectable_oscillator.h, modulation_engine.h.')}Ask: does work that moved to a control clock still act on the right sample, and is a value read before it is computed on the first cell of a note? Is every smoother advanced exactly once per sample on every path, including an idle voice, a stolen voice and a skipped stage? State left from the previous note. Oscillator, filter or distortion type changes while a voice sounds. Mono legato, portamento and glide against pitch bend. Envelopes at zero or extreme times. Voice count, gain compensation and the limiter when voices start, end or are stolen. Modulation applied twice, or stale after a route is removed.`,
  },
  {
    key: 'changed-effects', model: 'opus',
    brief: `EFFECTS CHAIN. ${CHANGED('plugins/ruinae/src/engine/ruinae_effects_chain.h; dsp headers spectral_delay.h, fdn_reverb.h, reverb.h, ping_pong_delay.h, tape_delay.h, digital_delay.h, granular_delay.h, feedback_network.h, flexible_feedback_network.h, harmonizer_engine.h, pitch_shift_processor.{h,cpp}, reference_latency_pad.h, phaser.h, flanger.h, chorus.h, spectral_distortion.h, granular_distortion.h, dc_blocker.h.')}Ask: does every path through the chain have the latency that the chain compensates, for each delay type and pitch-shift mode, also during a type change and with an effect switched off? Is dry added to a wet signal that is late (comb filtering)? Crossfades that start twice, never end or cut a tail; stale tails when an effect is enabled again. Delay time, feedback and size at their extremes; tempo sync at very slow and very fast tempo. Feedback paths that grow without the limiter. Left and right treated differently by mistake. Levels that jump with a type change.`,
  },
  {
    key: 'changed-arp', model: 'opus',
    brief: `ARPEGGIATOR AS RUINAE USES IT. ${CHANGED('dsp/include/krate/dsp/processors/arpeggiator_core.h; plugins/ruinae/src/parameters/arpeggiator_params.h; plugins/shared/src/parameters/arp_params_common.h; the arp parts of processor_midi.cpp and processor_params.cpp.')}Ask: does every note-on get exactly one note-off on every path: mode change, arp off, latch, chord and inversion lanes, ratchets, ties and slides, gate above 100 %, tempo change, loop jump, transport stop, preset load, a full event buffer? Step times under swing, lane speeds and speed curves over minutes: does the grid drift? Does the arp-only preset load replace only the arp? Polyphony above 16 notes from chord, ratchet and long gates. Probability, accents and velocity layers: do they reach the engine? A fix here also reaches Gradus: say so when its behaviour changes.`,
  },
  {
    key: 'mod-sources', model: 'opus',
    brief: `GLOBAL MODULATION SOURCES, named in November as never examined. Files: dsp headers rungler.h, chaos_mod_source.h, sample_hold_source.h, random_source.h, pitch_follower_source.h, transient_detector.h, envelope_follower.h, modulation_engine.h; their use in plugins/ruinae/src/engine/ruinae_engine.h; parameters/{macro,rungler,chaos_mod,sample_hold,random,env_follower,pitch_follower,transient}_params.h.
Ask per source: what range does it deliver, and is that the range that the routes and the scales per destination assume (bipolar against unipolar, never reaching its ends, offset from zero)? Does its rate mean Hz or beats as the display says, at every sample rate? Does it start, stop or freeze at the wrong moment (unrouted, transport, retrigger on every arp note)? Followers and detectors: thresholds and times against a real synth signal, behaviour at silence, octave errors. Parameters of a source that are never wired (macro minimum, maximum and curve were suspected). Depth applied twice or not at all. Order: does a source read this block's audio or an old one, and can a loop run away?`,
  },
  {
    key: 'changed-parameters', model: 'sonnet',
    brief: `PARAMETERS AND STATE VALUES. ${CHANGED('plugins/ruinae/src/parameters/ (all packs, component_state.h, state_packs.h, state_load_helpers.h), processor_params.cpp, processor_state.cpp, controller/controller_param_display.cpp, the registration in controller/controller.cpp, tools/ruinae_preset_generator.cpp.')}Build one table with a small script or grep: ID, registered, handled in the processor, field, place of use in the DSP, default (controller, processor, state, generator), range (display against DSP). Report each row that disagrees: registered but never used; used with another range, curve or default than displayed; normalized read as plain or the reverse; list entry counts against enum ranges; off-by-one in step rounding; display text with another value or unit than the DSP applies; a loaded value that the loader clamps to another range than the parameter. Then find parameters that do nothing or almost nothing: overwritten, cancelled later, scaled to near zero, or acting only in a context the editor does not show. Confirm each in the DSP code. Do not put the table into your output.`,
  },
  {
    key: 'changed-editor', model: 'sonnet',
    brief: `EDITOR WIRING. ${CHANGED('plugins/ruinae/src/controller/ (controller.cpp, controller_view_sync.cpp, controller_verify_view.cpp, controller_mod_matrix.cpp, controller_presets.cpp, controller_arp.cpp, controller_adsr.cpp, editor_views.h, view_sync_rules.h), plugins/ruinae/resources/editor.uidesc.')}Views per window and dangling pointers are guarded by probes; look at behaviour. Ask: control-tags against plugin_ids.h; menu and segment entries against the parameter's steps, in the same order; parameters with no control and controls with no parameter; sections shown or hidden for the wrong oscillator, filter, distortion, delay or modulation-source value, also right after a state load and when the editor opens; controls that stay live although they cannot act (a rate knob under tempo sync); edits without beginEdit / endEdit; displays (envelopes, LFO shapes, morph pad, mod rings, heat map, arp lanes, playheads) fed with the wrong field, scale or range; the modulation matrix after a route is removed or reordered; preset browser and save dialog categories. Every finding must name the interaction a fix has to keep.`,
  },
  {
    key: 'november-serious', model: 'sonnet',
    brief: `DO THE NOVEMBER FIXES STILL HOLD: CRITICAL AND HIGH. ${NOVEMBER('critical|high')}`,
  },
  {
    key: 'november-medium', model: 'sonnet',
    brief: `DO THE NOVEMBER FIXES STILL HOLD: MEDIUM. ${NOVEMBER('medium')}Then two low ones with a measured history: R-218 (comb sweep clicks) and R-220 (Hall decay against its size map: is the gain per delay line still clamped to 1 for new patches?).`,
  },
]

const TOPICS = [
  {
    key: 'lit-oscillators', title: 'Oscillators and aliasing',
    brief: `Code: dsp headers polyblep_oscillator.h, minblep_table.h, sync_oscillator.h, phase_distortion_oscillator.h, wavetable_oscillator.h and wavetable_generator.h, additive_oscillator.h, formant_oscillator.h; for the aliasing of the distortions wavefolder.h, wavefolder_processor.h, ring_modulator.h and tape_saturator.h as plugins/ruinae/src/engine/ruinae_voice.h calls them (is anything oversampled?).
Compare: the PolyBLEP residual and how it is scaled and placed for saw, pulse with modulated width and triangle (is the triangle corrected with an integrated residual, does its level depend on pitch?); minBLEP table quality and the sub-sample position and step height at a sync reset, also for reverse and phase-advance sync (Stilson and Smith 1996; Nam, Välimäki, Abel and Smith 2009; Pekonen and others 2010; Brandt 2001); mip-map selection and interpolation of the wavetables; inharmonicity and detune laws of the additive oscillator; formant frequencies and bandwidths against the published vowel tables; antiderivative antialiasing where the code claims it, with its half-sample delay and its ill-conditioned case.`,
    sources: `Stilson and Smith, alias-free synthesis of classic waveforms: https://ccrma.stanford.edu/~stilti/papers/blit.pdf
Nam and others, alias-suppressed oscillators, DAFx-09: https://ccrma.stanford.edu/~juhan/pubs/jnam-dafx09.pdf
Pekonen and others, DAFx-10: https://ccrma.stanford.edu/~juhan/pubs/Pekonen2010DAFx.pdf
Antiderivative antialiasing, notebook by Chowdhury with the formulas of Parker and Bilbao (not peer-reviewed: cite the papers it names): https://ccrma.stanford.edu/~jatin/Notebooks/adaa.html
Formant filtering example: https://ccrma.stanford.edu/~jos/filters/Formant_Filtering_Example.html`,
  },
  {
    key: 'lit-filters', title: 'Filters: ladder, state-variable, comb, formant, self-oscillating; tape hysteresis',
    brief: `Code: dsp headers ladder_filter.h, svf.h, comb_filter.h, formant_filter.h, self_oscillating_filter.h, envelope_filter.h, tape_saturator.h (hysteresis model); the mapping from cutoff, resonance, drive and key tracking in plugins/ruinae/src/engine/ruinae_voice.h.
Compare: tuning and resonance compensation of the ladder, the unit delay in its feedback path and its error at high cutoff, where the thermal nonlinearity sits, the resonance at which it self-oscillates and at what pitch (Stilson and Smith 1996; Huovilainen 2004 through Yeh's thesis); the trapezoidal state-variable filter: coefficients, outputs of each mode, behaviour under fast modulation, the 24 dB cascade and its Q (a cascade of two equal Butterworth stages is not Butterworth); comb delay with its interpolation and loop-filter delay against the wanted pitch; formant tables and parallel or cascade gain; the Jiles-Atherton equations, their solver and its stability (Chowdhury 2019).`,
    sources: `Stilson and Smith, analysing the Moog VCF: https://ccrma.stanford.edu/~stilti/papers/moogvcf.pdf
Yeh's thesis (discussion of Huovilainen's model and of discretisation): https://ccrma.stanford.edu/~dtyeh/papers/DavidYehThesisdoublesided.pdf
Nonlinear Moog filter, stability: https://arxiv.org/pdf/2104.04376
Smith, digital state-variable filters: https://ccrma.stanford.edu/~jos/svf/svf.pdf
Lazzarini and Timoney, improving the Chamberlin filter: https://arxiv.org/pdf/2111.05592
Comb filters: https://ccrma.stanford.edu/~jos/pasp/Feedback_Comb_Filters.html
Chowdhury, tape model, DAFx-19: https://ccrma.stanford.edu/~jatin/420/tape/TapeModel_DAFx.pdf`,
  },
  {
    key: 'lit-reverb-modfx', title: 'Reverbs and modulation effects',
    brief: `Code: dsp headers reverb.h (Dattorro plate), fdn_reverb.h (hall), phaser.h, flanger.h, chorus.h; their set-up in plugins/ruinae/src/engine/ruinae_effects_chain.h.
Compare: the plate's topology, delay lengths, output taps with their signs, diffusion coefficients, decay diffusion 2, damping and excursion against Dattorro's figure and tables, scaled from 29761 Hz; what size, damping and freeze change that the paper keeps fixed; the hall's feedback matrix, delay lengths (mode density), the gain and damping per line for a wanted decay time at low and high frequency (Jot), where the DC blocker sits in the loop, and the effect of modulation on decay; phaser: allpass tuning, spacing and number of notches, feedback sign, sweep law; flanger and chorus: delay range, interpolation and its treble loss, resulting detune in cents, feedback polarity, stereo phase, mix law (Dattorro part 2).`,
    sources: `Dattorro, effect design part 1, reverberator: https://ccrma.stanford.edu/~dattorro/EffectDesignPart1.pdf
Dattorro, part 2, delay-line modulation and chorus: https://ccrma.stanford.edu/~dattorro/EffectDesignPart2.pdf
Feedback delay networks: https://ccrma.stanford.edu/~jos/pasp/FDN_Reverberation.html , https://ccrma.stanford.edu/~jos/pasp/Achieving_Desired_Reverberation_Times.html , https://ccrma.stanford.edu/~jos/pasp/Delay_Line_Damping_Filter_Design.html and https://ccrma.stanford.edu/~jos/pasp/Choice_Lossless_Feedback_Matrix.html
Schlecht and Habets, lossless feedback delay networks: https://arxiv.org/pdf/1606.07729
Attenuation filters for feedback delay networks, DAFx-25: https://arxiv.org/pdf/2511.20380
Flanging, phasing, chorus: https://ccrma.stanford.edu/~jos/pasp/Flanging.html , https://ccrma.stanford.edu/~jos/pasp/Flanger_Feedback_Control.html , https://ccrma.stanford.edu/~jos/pasp/Phasing_First_Order_Allpass_Filters.html and https://ccrma.stanford.edu/~jos/pasp/Chorus_Effect.html`,
  },
  {
    key: 'lit-spectral', title: 'Spectral and pitch processing',
    brief: `Code: dsp headers spectral_morph_filter.h, spectral_distortion.h, spectral_delay.h, spectral_freeze_oscillator.h, harmonizer_engine.h, pitch_shift_processor.{h,cpp}, formant_preserver.h, and the parts of stft.h they use.
Compare: window, hop and overlap-add for perfect reconstruction when the spectrum is changed (which processors use a synthesis window, and is the sum constant?); the phase vocoder: instantaneous frequency, phase propagation, peak picking and phase locking, moving peaks by a fraction of a bin, transient handling (Laroche and Dolson 1999; Průša and Holighaus 2022); the time-domain shift modes against their stated method; the spectral envelope by cepstrum or true envelope and the cepstral order against pitch (Röbel and Rodet 2005); how the phase of a frozen spectrum is advanced; magnitude and phase interpolation in the morph.`,
    sources: `Laroche and Dolson, new phase-vocoder techniques, WASPAA 1999: https://www.ee.columbia.edu/~dpwe/papers/LaroD99-pvoc.pdf
Průša and Holighaus, phase vocoder done right: https://arxiv.org/pdf/2202.07382
Röbel and Rodet, spectral envelope estimation and pitch shifting: https://hal.science/hal-01161334/document
Overlap-add: https://ccrma.stanford.edu/~jos/sasp/Overlap_Add_Decomposition.html
Phase vocoder: https://ccrma.stanford.edu/~jos/sasp/Phase_Vocoder.html`,
  },
]

const PROBE_RULES = `HOW. The build tree is build/linux-release (4 cores, already configured and built). Write one test file plugins/ruinae/tests/audit/<name>.cpp with cases tagged [.][audit-probe2], add it to the ruinae_tests source list in plugins/ruinae/tests/CMakeLists.txt, and build:  cmake --build build/linux-release --target ruinae_tests . Run:  node tools/run-gate.js --scope all --bin build/linux-release/bin/Release --out <your scratch dir> --filter '[audit-probe2]' ruinae_tests   # gate-all-ok: only the hidden probe cases  . Cut the work into cases that run side by side and keep the whole probe run under about 10 minutes.
Build the harness on plugins/ruinae/tests/audit_rig.h (the real Processor driven by scheduled events and parameter changes; pitch, alias and click metrics); the November probes in specs/ruinae-audit/probes/audit_probes.cpp.txt show its use. Helpers are in tests/test_helpers/ (spectral_analysis.h, reverb_metrics.h, artifact_detection.h, signal_metrics.h, audio_features.h, octave_band_energy.h). Render through the Processor; use a DSP class alone only where the plugin cannot isolate the quantity, and say so. Seeded noise only. Measure levels, frequencies and counts, never time or CPU. Print only summary and suspicious lines; write every row to a CSV.
Check the harness first: one case whose answer is known must come out right before you trust the rest. A surprising number is your bug until you showed otherwise.
AFTERWARDS: keep the source as ${DIR}/probes/<name>.cpp.txt and the results beside it (<name>-results.txt and the CSVs); then remove plugins/ruinae/tests/audit/ and restore plugins/ruinae/tests/CMakeLists.txt with git checkout, so that git status --porcelain plugins/ is empty. Never change plugin or DSP code, never commit.
<name>-results.txt: the definitions, then one line per measurement: name | set-up | metric = value | bar | ok, suspicious or bad. For suspicious and bad lines add the function you suspect.`

const ACCURACY_PROBE = `YOUR TASK: the ACCURACY PROBE (<name> = audit2_accuracy). The November probes measured clicks, tails, levels, sample accuracy and pitch at three notes; do not repeat them. Measure whether the sound is what the settings and the theory say. 48 kHz unless stated, effects and limiter off unless they are the subject. In all sections suspicious = half of the "bad" bar.

A. SOURCES. PolyBLEP (saw, square, pulse at 10 % and 50 % width, triangle), Wavetable, Phase Distortion, Sync (each mode, ratios 1.5, 2, 3.7), Additive and Formant at notes 24, 48, 72, 96, 108: pitch error, harmonic levels 1 to 16 against the ideal spectrum where one exists, alias level relative to the fundamental, level against pitch. The same for Wavefolder, Ring Modulator and Tape Saturator on a sine at notes 60, 84, 96 at drive 0.25 and 0.75.
   bad = pitch off by more than 3 cents, a harmonic below 10 kHz off by more than 2 dB, aliases above -50 dBc below note 84 or above -35 dBc above it.
B. FILTERS, each of the 13 types, white noise or a saw through the voice: measured cutoff or centre against the set frequency (100 Hz, 1 k, 5 k, 12 k), slope, resonance peak against Q or the setting, at 44.1, 48 and 96 kHz; pitch of the self-oscillating filter, the resonant ladder and the comb against the set frequency; key tracking at 100 % over four octaves; formant centres for the five vowels against the table in the code.
   bad = cutoff off by more than 10 % (5 % for a pitched filter: 30 cents), slope off by more than 3 dB per octave, resonance off by more than 3 dB.
C. REVERBS, plate and hall, noise burst, wet only: decay time (T60) per octave band from 125 Hz to 8 kHz at size 0.1, 0.3, 0.5, 0.7, 0.9 and damping 0, 0.5, 1, against the decay that the code's own formula targets and getTailSamples reports; build-up time and echo density; level of plate against hall; freeze: level change over 30 s; pitch wobble at maximum modulation; loss when summed to mono.
   bad = T60 off by more than 25 %, damping with less than 20 % effect at 8 kHz, freeze drifting more than 1 dB.
D. PHASER, FLANGER, CHORUS: LFO rate measured against displayed Hz and against tempo sync; number, spacing and depth of notches; delay range; detune in cents; level change against bypass at mix 0.5 and 1; stereo spread; treble loss at depth 0.
   bad = rate off by more than 2 %, level off by more than 3 dB, a control whose range covers less than half of what it displays.
E. SPECTRAL AND PITCH. Harmonizer, every pitch-shift mode, one voice at -12, -5, +4, +7, +12 semitones and +25 cents on a sine, a saw and a decaying chord: pitch error, level, sidebands or modulation added to a steady sine, onset smear, formant preservation on a vowel-like tone. At neutral settings (shift 0, morph fully A or fully B, spectral distortion with no drive, spectral delay with one echo): difference from the dry or delayed signal after alignment. SpectralFreeze oscillator: pitch, level and modulation over 10 s.
   bad = pitch off by more than 5 cents, level off by more than 3 dB, modulation above -30 dB on a steady sine, a neutral setting further than -40 dB from its input.`

const AUDIBILITY_PROBE = `YOUR TASK: the AUDIBILITY PROBE (<name> = audit2_audibility). Put numbers on two questions. ${DIR}/probes/audit2_accuracy.cpp.txt, if it exists, holds a working harness: reuse it. The tests already check that every factory preset sounds, releases, stays under 0 dBFS and round-trips; do not repeat that.

FEATURES per render: RMS, spectral centroid, 24 log bands in dB, level modulation depth and rate, onsets per second, tail length, channel correlation. bandDist = RMS difference of two band vectors in dB. Every preset and parameter is rendered from a fixed seed or state; measure first how much two equal renders differ and never count a difference below that.

A. PRESETS. Each of the 168 factory presets (RUINAE_RESOURCES_DIR/presets) through Processor::setState at 120 BPM with the transport running: C3 held 2 s and 1 s of release; arp categories get C3, E3, G3 held 4 s, and there the note events count too. INERT: for each section that a preset switches on or moves from its default (osc B, filter, distortion, trance gate, each envelope amount, LFO 1 and 2, every modulation route, each effect, the arp lanes as one section per lane) render once more with that section at its default; no change (bandDist under 0.5 dB, centroid under 1 %, same onsets and correlation) means it cannot be heard: say why (mix 0, a source that is off, an amount of 0, a route to a disabled section). SAMENESS: within a category, pairs with bandDist under 3 dB and centroid, tail and modulation alike (arp presets: the same note events as well); and presets that match the default state.
B. PARAMETERS. Every registered parameter except Bypass and the editor-only ones, in the context where it should matter (the right type selected, section enabled, a route with a running source, tempo sync on or off), at 0, 0.25, 0.5, 0.75 and 1, or every step of a list, on a held chord: the largest change of level, centroid, tail, bandDist, modulation, correlation, pitch and, for the arp, note events. bad = bit-identical; suspicious = under 1 dB, 5 %, 5 % and 5 cents everywhere, or a jump above 12 dB between two steps. Generate the list from the registered parameters and group the contexts by ID range, so that no parameter is forgotten; name the ones you could not give a context. Note which act only on the next note.`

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
    run(`YOU COMPARE CODE WITH PUBLISHED LITERATURE. Read-only, except for your output file. Topic: ${t.title}.\n${t.brief}\nFirst write down what the code really does, then compare it with the published method. These sources were downloaded from this container before; start with them:\n${t.sources}\nDownload with curl -sL into a temporary directory outside the repository and use pdftotext; a scan has no text, so open only the pages you need with the Read tool (pages). If you need another paper, load WebSearch with ToolSearch. When a site is blocked, do not try to get around it: put the paper and its host in not_checked, and the user will be asked. Papers, theses and textbooks count; blogs and forums do not. Report a deviation only if it should be audible or measurable in Ruinae, and say how large the effect is. A documented, deliberate simplification is not a finding. Every finding lists its sources with author, title, year and equation or section, and says so if you could read only an abstract or a second-hand account.\n\n${findingFile(t.key)}`, {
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
      ? await run(`YOU TURN MEASUREMENTS INTO FINDINGS. Read ${DIR}/probes/audit2_accuracy-results.txt and audit2_audibility-results.txt (one may be missing: then say so in not_checked) and open a CSV only for a number you need. For each suspicious or bad group of results find the cause in the code; results with one cause are one finding. Check first that the probe itself is right (its source is the .cpp.txt beside the results). Report a defect, not a number: no finding when the cause is the test signal, a documented limit or a choice of the preset's author. Group near-identical presets and inert preset settings into a few findings with the preset names.\n\n${findingFile('measured')}`, {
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
const VERDICT_RULES = `For each finding answer three questions from the source, not from the finding's text: CORRECT: does the code really do this on the path that is used? CONTEXT: is it guarded elsewhere, unreachable, or a documented decision (code comments, the rulings table of specs/ruinae-audit/fix-plan.md, specs/)? IMPACT: does the consequence follow, and how large is it (dB, cents, samples, which settings)? If it cites literature, check that the source supports the claim. If it cites a measurement, check the probe source and the number in ${DIR}/probes/.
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

  const critic = await run(`YOU ARE THE COMPLETENESS CRITIC. Read-only, except for your output file. Print  ${TOOL} coverage  (the files each hunter read or left out) and  ${TOOL} digest  (one line per finding), and list the sources with  git diff --stat ${SINCE} HEAD -- plugins/ruinae/src plugins/shared/src  and  grep -rhoE "krate/dsp/[a-z_/0-9]+\\.h" plugins/ruinae/src | sort -u . One question: which file, path or risk inside the audit's scope did nobody look at, although a defect there would be audible or harmful? Glance at the code to confirm that the gap is worth a hunter. Name at most three gaps, most important first, each by file; none is a good answer.\nWrite ${WORK}/critic.json: { "gaps": [ { "area", "files", "risk", "brief" } ] }, run  ${TOOL} check ${WORK}/critic.json  until it prints OK, and return the same gaps.`, {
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
- Phases in this order, leaving out empty ones: critical and high defects; medium defects; corrections of the sound against the literature or a measurement (sources, filters, distortion, effects); dead parameters and then preset data; low findings; tests.
- Tasks run at the same time in separate worktrees when they share no function, so be exact in touches: qualified function names; "*" = the whole file; "+" = only adds lines. Paths are repo-relative. A new test file goes in creates, its source-list line in touches as "+".
- flags, only where they apply: CROSS-PLUGIN IMPACT (dsp/include or plugins/shared; the arpeggiator is shared with Gradus), STATE-COMPAT, PRESET-IMPACT (factory presets sound different), LITERATURE, UI, THREADING, MACOS. The script adds VERIFY-FIRST.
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
