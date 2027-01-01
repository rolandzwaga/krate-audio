export const meta = {
  name: 'vorago-audit',
  description: 'Economical audit of the Vorago dark-ambient drone instrument (plugin and its own KrateDSP components; the parts it shares with Seraphis belong to the Seraphis audit) in two stages with a stop between them and a hard ceiling of 150 agents: (1) hunt: 14 bug hunters, 4 literature reviewers, 2 probe authors and 1 interpreter; (2) verify: one Opus skeptic per critical / high finding, Sonnet batches for medium, a screen for low, one critic round, then the task plan. A script, not agents, writes the report and the briefs.',
  whenToUse: 'When you want a correctness and sound-quality audit of plugins/vorago that ends in specs/vorago-audit/report.md, fix-plan.md and one brief per task. Areas that a permanent check guards, and the effects ruled engine-limited in Phase 13d, are left out. Runs on Linux (the cloud container). The steps around the two stages are in the header of the script. args: { stage: "hunt", only?: ["noise"] } (only = rerun hunters that failed), then, after the user saw the counts, { stage: "verify", singles, batches, low } as printed by node tools/audit-report.js merge --plugin vorago, plus used?: N when more than the 21 planned hunt agents ran.',
  phases: [
    { title: 'Hunt', detail: '14 bug hunters: 10 Opus (signal path, slow processes, voices, process path and threads), 4 Sonnet (parameters, editor, recorded compromises, tests)' },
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
//   1. Build vorago_tests and run the suite once:
//        cmake --build build/linux-release --target vorago_tests
//        node tools/run-gate.js --scope all --bin build/linux-release/bin/Release --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]' vorago_tests   # gate-all-ok: audit baseline
//      A red case is a finding: write it to specs/vorago-audit/work/hunt/suite.json.
//   2. This workflow with { stage: 'hunt' }. Not beside another audit that builds: there is one build tree. After the
//      Seraphis audit if both are planned, because the shared components belong to that one.
//   3. Read the titles and write the duplicates to specs/vorago-audit/work/duplicates.json (format: header of the
//      report script), then  node tools/audit-report.js merge --plugin vorago ; commit and push specs/vorago-audit ;
//      STOP and show the user the counts and the size of the next stage.
//   4. On the user's go: this workflow with the args that merge printed.
//   5. node tools/audit-report.js render --date <today> --plugin vorago ; node tools/audit-fix-tasks.js
//      specs/vorago-audit/tasks --complete ; commit and push.
//
// The machinery is that of innexus-audit.js: the agent count does not grow with low findings, batches share the
// reading, and the ceiling is enforced.
// ---------------------------------------------------------------------------
const CEILING = 150
const A = args && typeof args === 'object' ? args : {}
const DIR = 'specs/vorago-audit'
const WORK = `${DIR}/work`
const TOOL = 'node tools/audit-report.js --plugin vorago'

// ---------------------------------------------------------------------------
// Prompts
// ---------------------------------------------------------------------------
const BASE = `You are one agent of an audit of Vorago (plugins/vorago), a VST3/AU instrument for dark-ambient drones: one or two notes held for minutes. Work from the repository root. Today's code is the only truth: comments, specs and docs can be stale.

ORIENTATION (names, not promises; check in the code):
- The plugin is thin; its sound is in dsp/include/krate/dsp/ : systems/vorago_engine.h, systems/vorago_voice.h, systems/vorago_macro_matrix.h (12 macros).
- One voice (1 to 6 of them), in chunks of 64 samples, VoragoVoice::renderOneChunk: slow processes (ecosystem_engine.h, slow_event_scheduler.h, breathing and tidal modulators) publish wake and lever values -> bloom_engine.h adds child partials to the target of harmonic_cloud.h -> cloud + noise_organism.h -> the envelope, the only gate -> resonance_drift_network.h -> feedback_ecology.h -> two continuous_body.h blended.
- Global, VoragoEngine::processStereoBlock: voice sum -> ghost grains (atmosphere_engine.h, one instance, added back) -> subharmonic_engine.h -> spectral_smear.h. Then Processor::renderSlice: effects/cavern_verb.h (owns an aether_reverb.h) -> master gain -> tape saturation and true-peak limiter.

OUT OF SCOPE, belongs to the Seraphis audit: defects inside the shared components harmonic_cloud.h, continuous_body.h, atmosphere_engine.h, aether_reverb.h, the life modulators, the envelopes, the saturator and the limiter. In scope: how Vorago sets and uses them, and what only Vorago switches on (dark body materials, event-triggered and reverse grains, the damper hook of the reverb).
OUT OF SCOPE, a permanent check guards it: allocation in process(), the state and preset save / load paths, block-size and sample-rate invariance (rows in plugins/vorago/tests/block_rate_baseline.txt are known), two editor windows, zoom and cached view pointers, compiler warnings, fast-math and portability. Also out of scope: the presentation API (never published), documentation drift, duplicated code, style.
KNOWN AND RULED by the user as engine-limited, never report these as too weak: the route from ecosystem partials to bloom, the high end of Ecosystem Sync (901) and Self Affinity (902), the Movement and Gravity macros, and the not quite monotone travel of Movement. A plain coding error in them is still a finding.
INTENDED, not a defect: no MPE or note expression; movement over minutes, attacks of many seconds; slow processes that run without notes; randomness that is bounded, slow and the same for the same seed; both bodies always rendered; Seed and Polyphony left out of pushAllSurfaces; ghost triggers added on top of the grain density; the limiter always last; the average CPU load is measured by the plugin's own tests. The header comments explain many deliberate choices: read the comment before you call the line wrong, but check its claim.

ECONOMY: every token is paid for. Several headers have 1,500 to 3,000 lines, half of them comments: list the functions with Grep first and read only the ones you need; never read a file twice; no side quests; no narration. Do not start other agents. No tool call may take longer than 270 seconds: start a longer command detached with its output in a log and wait in shorter calls. Write files with the Write tool (a hook blocks heredocs).`

const SEVERITY = `SEVERITY: critical = crash, unsafe or wrong audio, stuck notes or data loss in normal use; high = an audible or host-visible defect in common use; medium = an edge-case defect or a trap; low = minor.`

const findingFile = name => `OUTPUT. Write ${WORK}/hunt/${name}.json:
{ "findings": [ { "title", "severity": "critical|high|medium|low", "file": "one repo-relative path", "line": "123 or 123-130", "problem", "consequence", "evidence": "the code line(s) quoted, or the measured number", "suggested_fix": "file, function and the change", "failing_test": "TEST_CASE name, file, what it asserts", "sources": ["only for a literature claim"] } ], "covered": ["files you really read"], "not_checked": ["what your brief asks for and you did not check"] }
Every finding cites code you read, a number you have or a source you opened. One real defect beats ten maybes; report none if there are none. Critical and high findings need a concrete suggested_fix and failing_test, because the fix is made from them by an agent that sees nothing else. Keep low findings to one short sentence per field and leave their failing_test empty.
${SEVERITY}
Then run  ${TOOL} check ${WORK}/hunt/${name}.json  and correct the file until it prints OK. Return the counts only.`

const HUNTERS = [
  {
    key: 'noise', model: 'opus',
    brief: `NOISE ORGANISM. Files: dsp headers noise_organism.h, stochastic_filter.h, noise_generator.h as used here, and what it calls in resonator_bank.h and timevar_comb_bank.h; the noise part of vorago_voice.h (makeup gain, decorrelation, gate); parameters/noise_params.h.
Ask: does each of the four models (Direct, Filtered Wind, Granular Dust, Metallic Hiss) and each noise type sound as named, at a level comparable to the others? Loudness while resonators, combs and the wandering filter move: bursts when a narrow peak meets low noise, near silence when it leaves. Comb fundamental, spread and feedback against their display, loop gain near 1, tuning. Changing model or type while a slot sounds: clicks, lost state. Wake and sleep of slots: does a slot wake when told, fade, and start clean? Are the four slots and the voices independent, or do they move together? DC and rumble below 20 Hz. The makeup gain of 30 dB: where does it clip or dominate? The two all-pass branches that turn mono into stereo: mono sum, comb effect.`,
  },
  {
    key: 'resonance', model: 'opus',
    brief: `RESONANCE DRIFT NETWORK. Files: dsp headers resonance_drift_network.h and the functions it calls in resonator_bank.h; its use in vorago_voice.h (levers, wake, gravity); parameters/resonance_params.h.
Ask: is the output level steady while twelve peaks wander in frequency, Q and gain, also when two peaks meet or one meets a strong partial? Peak gain against Q; coefficient changes at low frequency and high Q (jumps, energy left in the state). Do the anchor modes attach the peaks to what they name (note, partials, free), and do they follow a new note or a steal? Gravity: what does it pull, and is 0 neutral? Mix 0 and mix 1: level, phase cancellation against the dry path. Wander rate against its display; walks that stick at a bound. Peaks near the top or bottom of the range and above Nyquist. Stereo position: level change and mono sum. Sleeping peaks that still ring or wake with old energy.`,
  },
  {
    key: 'feedback-ecology', model: 'opus',
    brief: `FEEDBACK ECOLOGY. Files: dsp header feedback_ecology.h (loops, coupling, governor, the boundedness ladder) and its use in vorago_voice.h (loop wake, gain and coupling levers, wet makeup); parameters/ecology_params.h.
Ask: with every control and macro at its worst, can the coupled loops grow, hold a constant howl, or lock into one tone? Does the governor pump, hunt or hold the level down after a peak? Do loops die when they should live (silent after a minute) or live when the voice should end? Loop gain and filter modes: what does each of the six mode menus change, and can the user hear it? Delay motion by crossfade: double level in the fade, comb effect, doppler clicks. Wake after sleep: does it start from silence as designed, click or burst? Mix: dry level, and loop level against the drone. Coupling between left and right, and mono sum. What does the chain keep after a steal, silence or a change of sample rate?`,
  },
  {
    key: 'bloom-cloud', model: 'opus',
    brief: `HARMONIC BLOOM AND THE CLOUD HANDOFF. Files: dsp header bloom_engine.h; updateSpectrumTarget and every cloud call in vorago_voice.h; parameters/bloom_params.h and cloud_params.h; of harmonic_cloud.h only setSpectralTarget, the target setters and the note functions.
Ask: does a child partial start, hold and end without a step, at the pitch the rule intends, at a level that can be heard? Table full, children refused, parents that fall silent or move under gravity and drift, children above Nyquist or on top of a parent (beating, doubling). Spawn rate against its display, and the time until the first bloom of a note. What does the target table contain when bloom depth is 0: is that exactly the plain cloud? Interplay with Richness, Mutation, Tilt and Spectral Gravity: which values reach the cloud and which are overwritten by the target? New note, retrigger and steal: children of the old pitch. Values pushed each chunk that restart a smoother or wake partials again.`,
  },
  {
    key: 'ecosystem-events', model: 'opus',
    brief: `ECOSYSTEM, SLOW EVENTS AND THE LEVERS. Files: dsp headers ecosystem_engine.h, slow_event_scheduler.h; publishIdentity, the wake combination and all lever spans in vorago_voice.h; parameters/ecosystem_params.h, events_params.h, life_params.h.
Ask: does the colony stay alive and varied for hours, or does it die, freeze, or end with one kind owning all energy; which seeds or parameter values lead there? Is energy really conserved over long times? Does each agent value reach the section it is meant for, in the right range and direction (index or kind mixed up, a lever clamped for good, a value published but never read)? Event scheduler: real intervals against the rate scale and the display, first event after note-on, two schedulers that fire together, events lost in a long block or doubled, behaviour when the rate changes while waiting. Several voices: same colony or different, and what a stolen voice inherits. Depth 0: is the sound then untouched by the colony? Breathing and tide: depth and irregularity against what the reader does with them.`,
  },
  {
    key: 'sub-smear', model: 'opus',
    brief: `SUBHARMONICS AND SPECTRAL SMEAR. Files: dsp headers subharmonic_engine.h, sub_oscillator.h, spectral_smear.h; their use in vorago_engine.h; parameters/sub_params.h, smear_params.h.
Subharmonics, ask: which note does it follow with several voices, and what happens when that voice ends, is stolen or changes (jump, glide, phase step, silence)? Octave, second octave and fifth below: exact pitch, also for the lowest notes, where part of it falls under 20 Hz; level against the setting and against the drone; Tracking at 0 and 1; does it end when the drone ends, or does it pump with slow beats? Saturation and filter: what remains of the fifth, DC, level jump. Phase against the cloud's own low partials: cancellation. Mono low end.
Smear, ask: at 0 exactly the input, only later? Level, loudness and spectrum against Amount, Decoherence and Tilt; buzz or flutter at the frame rate; stereo image; attack of a new note, and sound that stays too long after it; the dry parts and the ghost in time with it. Latency told to the host against the real one.`,
  },
  {
    key: 'cavern', model: 'opus',
    brief: `CAVERN SPACE. Files: dsp header cavern_verb.h; of aether_reverb.h only what it calls (setters, setDamperOffsetsOctaves, process, tail and latency); parameters/space_params.h; pushCavernParams and applyCavernTargets in processor.cpp.
Ask: early reflections: times, gains, signs and absorption plausible and free of a metallic comb; Early Size and Early Send against their display; what happens while Early Size moves? Is Decay honoured with dark settings, large size, moving dampers and breathing? Moving dampers: range and rate, level steps, growth when a damper opens. Darkness, Fog and Density: direction, neutral point, do they act on top of each other until nothing is left above 200 Hz? Freeze: true hold, on and off without a step, the early stage and dampers while frozen, macros that move decay in freeze. Mix law, width, mono sum. Macro targets against the direct setters: which wins, and does the last push always arrive? Tail told to the host against the real tail.`,
  },
  {
    key: 'voice-body', model: 'opus',
    brief: `VOICE CHAIN, ENVELOPE AND BODIES. Files: dsp header vorago_voice.h (renderOneChunk, prepare, reset, noteOn, noteOff, silence, the attack shape, level detector and retirement, the fade tail); how it uses continuous_body.h with the dark materials (StoneChamber to GlassSphere) and the blend; parameters/envelope_params.h, body_params.h.
Ask: the envelope gates only the excitation: how does the voice end when resonances, loops and bodies ring on; is it freed too early (cut tail) or never? Attack shape, stage times and growth mode against their display; note-off during attack; retrigger while the tail rings; velocity. Silence fade: length and direction. Two bodies: level and phase at blend 0, 0.5 and 1 (notch or bump in the middle), a material changed while it rings, both on the same material. Dark materials: plausible decay, mode frequencies and level for low notes. Body Mix 0. Order of reset, seed and prepare: does a fresh voice equal a reset one? Values read one chunk late at note-on.`,
  },
  {
    key: 'engine-ghosts', model: 'opus',
    brief: `ENGINE, LEVELS AND GHOSTS. Files: dsp header vorago_engine.h (allocation, polyphony, control steps, the ghost tap, output stage, latency), the functions of voice_allocator.h it calls, and in atmosphere_engine.h only the ghost extension (triggered and reverse grains, capture from the voice sum); parameters/ghost_params.h, global_params.h; tools for the note path: dispatchEvent and processor/sustain_latch.h.
Ask: note-on and note-off by pitch, the same pitch twice, velocity 0, sustain pedal with retrigger and steal, more keys than voices: stuck, lost or doubled notes? Which voice is stolen in a slow drone, and is that end inaudible? Polyphony changed while notes ring. Level: one note against six, default and maximum settings, how often the limiter and saturator shape ordinary playing, pumping caused by sub and rumble. Ghosts: what do they record, and how old is the sound they replay, also after a new chord; level of the tap with its makeup; a burst of triggered grains at once; reverse probability; silence at the start; grains of the old preset after a load. Does everything become silent after all notes ended? The longest single slice: which FFT, grain and colony work can fall into the same 64 samples?`,
  },
  {
    key: 'process-threads', model: 'opus',
    brief: `PROCESS PATH AND THREADS. Files: plugins/vorago/src/processor/processor.cpp and processor.h (991 and 408 lines: read them whole), processor/ecosystem_frame.h and ecosystem_frame_builder.h, processor/sustain_latch.h; controller/controller.cpp where it receives frames and state.
Ask: is every parameter point and note applied once, in order, at the right time; does a value set in the same block as a note reach it? The route trackers of the five push functions: a flag cleared without a push, a push that undoes another (deep value against macro base), a value that arrives only after the next change, a race between setState and a parameter in the same block. Channel pressure added to the Pressure macro; pedal and pressure after a state load or reset. setActive, a new sample rate and a preset load while sounding: clicks, old sound, seed and polyphony. getTailSamples with freeze and long decay.
Threads, limited to what the allocation checks and the state-path checks cannot see: list each item that the message thread and the audio thread share, with writer, reader and ordering, and report only the wrong ones; the DataExchange queue across connect, disconnect and a closed window; FFT or malloc-family allocation that process() can reach.`,
  },
  {
    key: 'macros-parameters', model: 'sonnet',
    brief: `PARAMETERS AND MACROS. Files: plugins/vorago/src/plugin_ids.h, parameters/ (all packs, param_mapping.h, param_routes.h, component_state.h), engine/vorago_engine_config.h, the push functions of processor.cpp, the registration in controller/controller.cpp; dsp header vorago_macro_matrix.h; tools/vorago_preset_defs.h.
Route counts, unique routes and the state layout are checked at compile time; do not repeat that. Build one table with a small script or grep: ID, route, setter reached, default (controller, processor, state, DSP), range and taper (display against DSP), macro rows that target it with curve and amount. Report each row that disagrees: another range, curve, unit or default than displayed; normalized read as plain or the reverse; list entry counts and order against the enums; off-by-one in step rounding. Macros: does every row move in the direction its macro promises, do two macros fight over one target, is a target clamped so early that the upper half of a macro does nothing, does a macro at its default leave the deep value exactly alone? Then find parameters that do nothing or almost nothing, or act only in a context the editor does not show. Confirm each in the DSP code. Do not put the table into your output.`,
  },
  {
    key: 'editor-wiring', model: 'sonnet',
    brief: `EDITOR WIRING. Files: plugins/vorago/resources/editor.uidesc; plugins/vorago/src/controller/controller.cpp; plugins/vorago/src/ui/{ecosystem_view.cpp,ecosystem_view.h,panel_sub_controller.cpp,panel_sub_controller.h}.
Ask: control-tags against plugin_ids.h (each parameter bound once is already tested; the right parameter under the right label is not); menu entries against the parameter's steps, in the same order; a control on the wrong page or in the wrong noise-slot column; controls that stay live although they cannot act (comb knobs of a slot whose model has no comb, filter menus at ecology mix 0, growth time in the other envelope mode, damper rate at depth 0); missing units or values that cannot be read; edits without beginEdit / endEdit. Ecosystem view: does it show what its frame holds (kind, energy, position, wrap at the edge), what does it show with no note, after the note ends, with several voices, and after the editor is closed and opened; does it redraw when nothing changed? Page strip after reopening. Every finding must name the interaction a fix has to keep.`,
  },
  {
    key: 'compromises', model: 'sonnet',
    brief: `RECORDED COMPROMISES. While Vorago was built, each phase recorded deviations, unmet criteria and rulings. Start with  grep -nE "❌|☑|⏳|\\| (fail|partial) \\|" specs/vorago-phase*/compliance.md | cut -c1-300 , then  grep -niE "deviat|waiv|provisional|breach|not met" specs/vorago-phase*/compliance.md | grep -viE "pass \\|" | grep -v " PASS" | cut -c1-300 , then the open items and exit criteria in specs/Vorago-roadmap.md. Skip the rulings listed as known above, notes about test methods, comments and task bookkeeping. For each remaining item find out from today's code and tests whether it is settled, and if not, whether a user can hear it or is harmed by it. Report only those that are open and audible or harmful, with the phase and criterion id in the title, and say what was promised and what is there now. A threshold that was restated to what the code could do counts when the original value was the audible promise. List the ids you judged settled, in one line, as the first entry of not_checked.`,
  },
  {
    key: 'weak-tests', model: 'sonnet',
    brief: `WEAK OR MISSING TESTS. Files: plugins/vorago/tests/ and, in dsp/tests/unit/, the tests of noise_organism, resonance_drift_network, feedback_ecology, bloom_engine, ecosystem_engine, subharmonic_engine, spectral_smear, cavern_verb, slow_event_scheduler, vorago_voice, vorago_engine and vorago_macro.
Find tests that cannot fail or prove nothing: no assertion, only "finite and bounded", margins wider than the effect, a recomputation of the code under test, fingerprints or thresholds harvested from the measured result, hidden or nightly cases that hide a real red. Start with a search for such patterns and open only the hits. Then name the riskiest behaviour with no real test: pitch of a played note through the whole plugin, sub pitch with several voices, level against polyphony, steal and retrigger, end of a voice with ringing loops, ghosts after a chord change, freeze over minutes, direction of each macro. Severity: high only when the test hides or would have caught a defect users can hear. For each gap give the file to extend, the TEST_CASE name and the assertion.`,
  },
]

const TOPICS = [
  {
    key: 'lit-noise-resonance', title: 'Living noise and drifting resonances',
    brief: `Code: dsp headers noise_organism.h, stochastic_filter.h, noise_generator.h, resonance_drift_network.h, resonator_bank.h.
Compare: the slopes of the coloured noises; wind as a sum of moving narrow bands (Verron and Drettakis) and dust as sparse impulses against the two models here; how listeners judge filtered noise (Kim and Smith); noise through a resonator: output level against bandwidth and centre frequency, and the normalisation used (constant peak gain, constant power); comb filters on noise: gain against feedback; filter structures whose coefficients move all the time: which keep their energy and which jump or grow; random walks as control: spread, correlation time, and behaviour at the bounds.`,
    sources: `Verron and Drettakis, procedural audio for wind, fire and rain: https://hal.science/hal-00759818v1/document
Kim and Smith, sound textures from filtered noise, DAFx-16: https://ccrma.stanford.edu/~hskim08/files/pdf/DAFx16_soundtexture.pdf
Two-pole resonator and constant peak gain: https://ccrma.stanford.edu/~jos/filters/Two_Pole.html and https://ccrma.stanford.edu/~jos/filters/Constant_Peak_Gain_Resonator.html
Feedback comb filters: https://ccrma.stanford.edu/~jos/pasp/Feedback_Comb_Filters.html
Smith, digital state-variable filters (also with moving coefficients): https://ccrma.stanford.edu/~jos/svf/svf.pdf`,
  },
  {
    key: 'lit-feedback-ecosystem', title: 'Coupled feedback loops and agent systems',
    brief: `Code: dsp headers feedback_ecology.h (gain bound, coupling matrix, governor, saturation in the loop, moving delays), ecosystem_engine.h (only the exchange rules and the published values).
Compare: the stability condition of coupled delay loops against the bound used here, with filters and resonators whose peak gain exceeds 1 inside the loop; what a saturating function in the loop guarantees and what it does not (limit cycles, one tone winning); an RMS governor as a slow control loop: time constants that make it pump or hunt; synchronisation of coupled delayed oscillators, and whether the coupling range here leads to one locked tone or to lasting variation; delay changes by crossfade against gliding; conserved-energy agent models: known end states (all energy in one agent, steady state without change) and what prevents them.`,
    sources: `Schlecht and Habets, lossless feedback delay networks (coupling and stability): https://arxiv.org/pdf/1606.07729
Smith, stability of nonlinear feedback loops: https://ccrma.stanford.edu/~jos/pasp/Stability_Nonlinear_Feedback_Loops.html
Complex dynamics and synchronisation of delayed-feedback oscillators: https://arxiv.org/pdf/0908.0936
Time-varying delay: https://ccrma.stanford.edu/~jos/pasp/Time_Varying_Delay_Effects.html`,
  },
  {
    key: 'lit-sub-bloom', title: 'Subharmonics, low-end perception and growing partials',
    brief: `Code: dsp headers subharmonic_engine.h, sub_oscillator.h, bloom_engine.h; the low-end rows (Weight, Mass, Darkness) of vorago_macro_matrix.h.
Compare: octave and fifth dividers: waveform, band limiting, phase; which pitch listeners hear when a tone at half or a third of the frequency is added (residue pitch; does the note seem to drop an octave, and from which level?); a fifth below against a chord; audibility of energy under 40 Hz and what saturation adds on small speakers; phase cancellation between a divided tone and real low partials; how energy moves to new partials in gongs and plates: order, speed, dependence on level, and frequency relations, against the rules by which children are chosen and faded here.`,
    sources: `Cartwright, González and Piro, pitch of complex tones and the missing fundamental: https://arxiv.org/pdf/nlin/0210065
Poirot and others, a controllable model of mode coupling for synthesis: https://hal.science/hal-04355480/file/poirotEURASIP_preprint.pdf
Thomas, Vergez and Touzé, nonlinear phenomena in musical acoustics (gongs and cymbals; 17 MB, read only the plate part): https://hal.science/hal-04963751v1/file/Handbook_chapterMusAc_HAL.pdf`,
  },
  {
    key: 'lit-smear-cavern', title: 'Spectral smear and cavern space',
    brief: `Code: dsp headers spectral_smear.h, cavern_verb.h (early stage, absorption, moving dampers; the late network itself is the Seraphis audit's topic).
Compare: a leaky memory per frequency bin: level and loudness of a steady tone, of noise and of an attack; the makeup gain after random phases (coherent against incoherent sum of overlapping frames); the modulation that hop size and window leave; early reflections of a large stone space: first arrival, density, level against distance, colour; air absorption and wall absorption over frequency, hence how dark a tail of many seconds must be; the strong low resonances measured in underground chambers against this engine, which has none of its own or not; a damping filter that moves inside a recirculating loop: effect on decay and energy; decays that are not exponential.`,
    sources: `Measured resonances of an underground stone chamber (Hal Saflieni Hypogeum): https://arxiv.org/pdf/2010.13697
Fagerström and others, non-exponential reverberation with dark velvet noise: https://arxiv.org/pdf/2403.20090
Badeau, stochastic reverberation models: https://hal.science/hal-01958485/file/Badeau-JASA-2019.pdf
Early reflections, air absorption and damping filters: https://ccrma.stanford.edu/~jos/pasp/Early_Reflections.html , https://ccrma.stanford.edu/~jos/pasp/Air_Absorption.html and https://ccrma.stanford.edu/~jos/pasp/Delay_Line_Damping_Filter_Design.html
Overlap-add and phase vocoder: https://ccrma.stanford.edu/~jos/sasp/Overlap_Add_Decomposition.html and https://ccrma.stanford.edu/~jos/sasp/Phase_Vocoder.html`,
  },
]

const PROBE_RULES = `HOW. The build tree is build/linux-release (4 cores, already configured and built). Write one test file plugins/vorago/tests/audit/<name>.cpp with cases tagged [.][audit-probe], add it to the vorago_tests source list in plugins/vorago/tests/CMakeLists.txt, and build:  cmake --build build/linux-release --target vorago_tests . Run:  node tools/run-gate.js --bin build/linux-release/bin/Release --out <your scratch dir> --filter '[audit-probe]~[performance]~[perf]~[benchmark]~[!benchmark]' vorago_tests  (the default scope: it reaches your new file, and a hook refuses a whole-suite run here; check that the number of cases run is yours). This instrument is slow in two ways: a voice costs much CPU and sounds need many seconds to develop. Cut the work into cases that run side by side, use one voice and short envelope stages where the question allows it, and keep the whole probe run under about 15 minutes. Never run the cases tagged [vorago-sweep]: they take hours.
Build the harness on plugins/vorago/tests/vorago_test_fixture.h (the real Processor with parameter changes and events) and preset_test_support.h (factory presets, renderPreset, time line, the descriptor and its distance, its seeds); helpers are in tests/test_helpers/ (spectral_analysis.h, reverb_metrics.h, artifact_detection.h, signal_metrics.h, audio_features.h, octave_band_energy.h, k_weighting.h). Render through the Processor; use a DSP class alone only where the plugin cannot isolate the quantity, and say so. Fixed seeds only. Measure levels, frequencies and counts, never time or CPU. Print only summary and suspicious lines; write every row to a CSV.
Check the harness first: one case whose answer is known must come out right before you trust the rest. A surprising number is your bug until you showed otherwise.
AFTERWARDS: keep the source as ${DIR}/probes/<name>.cpp.txt and the results beside it (<name>-results.txt and the CSVs); then remove plugins/vorago/tests/audit/ and restore plugins/vorago/tests/CMakeLists.txt with git checkout, so that git status --porcelain plugins/ is empty. Never change plugin or DSP code, never commit.
<name>-results.txt: the definitions, then one line per measurement: name | set-up | metric = value | bar | ok, suspicious or bad. For suspicious and bad lines add the function you suspect.`

const ACCURACY_PROBE = `YOUR TASK: the ACCURACY PROBE (<name> = audit_accuracy). Measure whether the sound is what the settings and the theory say. 48 kHz; everything that is not the subject at its neutral value. In all sections suspicious = half of the "bad" bar.

A. NOTE. Notes 24, 31, 36, 43, 48, 60, 72, 84 with noise, resonance, ecology, sub, ghost, smear and cavern out: pitch of the fundamental, K-weighted level. The same with everything at default.
   bad = pitch off by more than 3 cents without drift, level spread over the keyboard above 9 dB.
B. NOISE. Each model with each noise type it uses, one slot awake: slope in dB per octave, level, energy below 20 Hz, largest level swing over 60 s in windows of 1 s. Comb fundamental against the measured peaks.
   bad = models more than 10 dB apart, slope off by more than 1 dB per octave, swings above 12 dB, comb off by more than 1 %.
C. RESONANCE AND ECOLOGY. Steady cloud note, mix at 0, 0.5, 1, four seeds, 120 s: level in windows of 1 s, strongest single band against its neighbours. Ecology with loop gain at maximum and the Density, Pressure and Life macros at 1: level trend over 180 s, and decay after note-off.
   bad = swing above 9 dB at mix 0.5, any steady growth, a single tone 20 dB above the rest for more than 10 s, no decay after note-off.
D. SUB. Notes 24, 36, 48, 60: frequency and level of each of the three tones against the settings; chord of three notes, then its lowest note released, then stolen: frequency track; level after all notes ended; cancellation: level below 120 Hz with the sub on against the power sum of sub and drone alone.
   bad = frequency off by more than 2 cents, level off by more than 3 dB, loss by cancellation above 4 dB, a jump without glide.
E. SMEAR AND CAVERN. Smear at 0, 0.25, 0.5, 1 and Decoherence 0, 1 on a tone, on noise and on an attack: level, modulation at the frame rate, measured latency against the latency told to the host. Cavern with a noise burst, wet only: decay time per octave band from 63 Hz to 4 kHz for three Decay values and Darkness 0, 0.5, 1, against the set value; first reflections: times and levels; freeze for 60 s: level change; mono sum.
   bad = level change above 4 dB through Smear, latency wrong by any sample, decay in the 250 and 500 Hz bands off by more than 25 %, growth after the input stops, freeze drifting more than 1 dB, mono loss above 6 dB.
F. VOICES AND OUTPUT. One note, two and six at velocity 0.3, 0.7, 1 on the default patch: level, peak, share of samples changed by the limiter by more than 1 dB. Body blend 0, 0.25, 0.5, 0.75, 1 for five material pairs: level. Steal, retrigger, material change: clicks. Time from note-off until silence, against getTailSamples. Ghosts: level against the drone, and age of the replayed sound after a change of chord.
   bad = limiter active above 5 % of the time on two notes at default, blend dip or bump above 4 dB, a click above 4 times the median frame jump, real tail longer than reported.`

const AUDIBILITY_PROBE = `YOUR TASK: the AUDIBILITY PROBE (<name> = audit_audibility). Put numbers on three questions. ${DIR}/probes/audit_accuracy.cpp.txt, if it exists, holds a working harness: reuse it. Phases 13b to 14 measured that each preset's showcase feature is heard, that presets differ from each other and stay bounded; do not repeat that, and do not report the ruled effects again. They did not show what a player meets in the first half minute, which other settings are wasted, or how single parameters behave along their travel.

FEATURES per render: K-weighted level, spectral centroid, 24 log bands in dB, level and centroid movement over time, attack time, tail length, channel correlation, and the descriptor distance of preset_test_support.h. bandDist = RMS difference of two band vectors in dB, taken over windows of 2 s. Measure first how much two seeds of one patch differ, and call a change audible only above that.

A. PRESETS. Each of the 42 factory presets with one low note and with a fifth, 30 s, then 8 s of release: time until -40 dBFS and until within 10 dB of its level at 30 s; level against the bank's median; limiting above 5 % of the time; share of energy below 40 Hz (lost on most speakers) and what is left above 150 Hz; one band 15 dB above its neighbours for more than 5 s; mono loss above 6 dB. Flag: nothing audible after 8 s; level more than 6 dB from the median; less than -30 dB left above 150 Hz. WASTED: for each section a preset moves from its default, other than its showcase features (see its def in tools/vorago_preset_defs.h), render once more with that section at its default; no audible change means the setting does nothing: say why.
B. MACROS. Each of the twelve macros at 0, 0.25, 0.5, 0.75, 1 on the default patch and on two contrasting presets, 30 s: which features move, in which direction, where the travel is dead or jumps, and whether the level stays within 6 dB. Compare with what the macro's rows in vorago_macro_matrix.h intend. Two macros at 1 together for the pairs Darkness + Fog, Weight + Mass, Density + Pressure: what is left of the sound?
C. PARAMETERS. Every registered parameter except Sustain Pedal, in the context where it should matter (section mixed in, slot awake, right model or mode, enough seconds for slow ones), at 0, 0.25, 0.5, 0.75 and 1, or every step of a list, one voice: the largest change of each feature. bad = no audible change anywhere; suspicious = audible only in one quarter of its travel, or a jump above 12 dB between two steps. Name the parameters you could not give a context, and those that act only on the next note.`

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
    run(`YOU COMPARE CODE WITH PUBLISHED LITERATURE. Read-only, except for your output file. Topic: ${t.title}.\n${t.brief}\nFirst write down what the code really does, then compare it with the published method. These sources were downloaded from this container before; start with them:\n${t.sources}\nDownload with curl -sL into a temporary directory outside the repository and use pdftotext; a scan has no text, so open only the pages you need with the Read tool (pages). If you need another paper, load WebSearch with ToolSearch. When a site is blocked, do not try to get around it: put the paper and its host in not_checked, and the user will be asked. Papers, theses and textbooks count; blogs and forums do not. Report a deviation only if it should be audible or measurable in Vorago, and say how large the effect is. A documented, deliberate simplification is not a finding. Every finding lists its sources with author, title, year and equation or section, and says so if you could read only an abstract or a second-hand account.\n\n${findingFile(t.key)}`, {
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
const VERDICT_RULES = `For each finding answer three questions from the source, not from the finding's text: CORRECT: does the code really do this on the path that is used? CONTEXT: is it guarded elsewhere, unreachable, or a documented decision (code comments, specs/vorago-phase*/spec.md)? IMPACT: does the consequence follow, and how large is it (dB, cents, samples, which settings)? If it cites literature, check that the source supports the claim. If it cites a measurement, check the probe source and the number in ${DIR}/probes/.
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

  const critic = await run(`YOU ARE THE COMPLETENESS CRITIC. Read-only, except for your output file. Print  ${TOOL} coverage  (the files each hunter read or left out) and  ${TOOL} digest  (one line per finding), and list the sources with  git ls-files plugins/vorago/src  and  grep -hoE "krate/dsp/[a-z_/0-9]+\\.h" -r plugins/vorago/src dsp/include/krate/dsp/systems/vorago_*.h dsp/include/krate/dsp/systems/{noise_organism,resonance_drift_network,feedback_ecology,bloom_engine,ecosystem_engine,subharmonic_engine}.h dsp/include/krate/dsp/effects/cavern_verb.h | sort -u . One question: which file, path or risk inside the audit's scope did nobody look at, although a defect there would be audible or harmful? Glance at the code to confirm that the gap is worth a hunter. Name at most three gaps, most important first, each by file; none is a good answer.\nWrite ${WORK}/critic.json: { "gaps": [ { "area", "files", "risk", "brief" } ] }, run  ${TOOL} check ${WORK}/critic.json  until it prints OK, and return the same gaps.`, {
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
- Phases in this order, leaving out empty ones: critical and high defects; medium defects; corrections of the sound against the literature or a measurement (noise and resonance, loops, sub and bloom, smear, cavern, levels); dead parameters and then preset data; low findings; tests.
- Tasks run at the same time in separate worktrees when they share no function, so be exact in touches: qualified function names; "*" = the whole file; "+" = only adds lines. Paths are repo-relative. A new test file goes in creates, its source-list line in touches as "+".
- flags, only where they apply: CROSS-PLUGIN IMPACT (dsp/include or plugins/shared; the cloud, body, atmosphere, Aether and the life modulators are shared with Seraphis), STATE-COMPAT, PRESET-IMPACT (factory presets sound different), LITERATURE, UI, THREADING, MACOS. The script adds VERIFY-FIRST.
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
