export const meta = {
  name: 'gradus-audit',
  description: 'Economical audit of the Gradus step arpeggiator in two stages with a stop between them and a hard ceiling of 150 agents. It covers what the two audits of July 2026 missed: the timing, event and editor code rewritten since, the musical behaviour of every mode and lane, the literature, new measurements, and whether the July fixes still hold. (1) hunt: 8 bug hunters, 3 literature reviewers, 2 probe authors and 1 interpreter; (2) verify: one Opus skeptic per critical / high finding, Sonnet batches for medium, a screen for low, one critic round, then the task plan. A script, not agents, writes the report and the briefs.',
  whenToUse: 'When you want a correctness and musical-quality audit of plugins/gradus that ends in specs/gradus-audit/report.md, fix-plan.md and one brief per task. The July plans (specs/_analysis_/gradus-audit-plan.md, specs/gradus-midi-flow-audit-plan.md) stay as they are. Areas that a permanent check guards are left out. Runs on Linux (the cloud container). The steps around the two stages are in the header of the script. args: { stage: "hunt", only?: ["lanes"] } (only = rerun hunters that failed), then, after the user saw the counts, { stage: "verify", singles, batches, low } as printed by node tools/audit-report.js merge --plugin gradus, plus used?: N when more than the 14 planned hunt agents ran.',
  phases: [
    { title: 'Hunt', detail: '8 bug hunters: 5 Opus (modes, lanes, echoes, process path, sequencer), 3 Sonnet (parameters and presets, editor, July fixes)' },
    { title: 'Literature', detail: '3 topics against published work: rhythm and timing, generative melody, harmony', model: 'opus' },
    { title: 'Measure', detail: 'accuracy probe (Opus), audibility probe (Sonnet), interpreter (Opus), one after another' },
    { title: 'Verify', detail: 'critical / high: one Opus skeptic each, a second only after a refutal; medium: Sonnet, batches of 5; low: one Sonnet screen' },
    { title: 'Critique', detail: 'one critic, at most 3 follow-up hunters, one round', model: 'opus' },
    { title: 'Plan', detail: 'task list (Opus) and one-page summary (Sonnet)' },
  ],
}

// ---------------------------------------------------------------------------
// How a run goes (the main loop does the steps without agents)
//   0. The Ruinae audit is merged first (specs/ruinae-audit-2/work/findings.json): the arpeggiator engine is shared, and
//      the hunters leave out what that audit already reported. Network: the sources in TOPICS must be reachable (allowed
//      hosts of the cloud environment). When an agent lists a paper as blocked, ask the user to allow its host, then
//      rerun that topic with only: [...].
//   1. Full git history (the hunters diff against SINCE). Build gradus_tests and run the suite once:
//        cmake --build build/linux-release --target gradus_tests
//        node tools/run-gate.js --scope all --bin build/linux-release/bin/Release --filter '~[performance]~[perf]~[benchmark]~[!benchmark]~[long]' gradus_tests   # gate-all-ok: audit baseline
//      A red case is a finding: write it to specs/gradus-audit/work/hunt/suite.json.
//   2. This workflow with { stage: 'hunt' }.
//   3. Read the titles and write the duplicates to specs/gradus-audit/work/duplicates.json (format: header of the
//      report script), then  node tools/audit-report.js merge --plugin gradus ; commit and push specs/gradus-audit ;
//      STOP and show the user the counts and the size of the next stage.
//   4. On the user's go: this workflow with the args that merge printed.
//   5. node tools/audit-report.js render --date <today> --plugin gradus ; node tools/audit-fix-tasks.js
//      specs/gradus-audit/tasks --complete ; commit and push.
//
// The machinery is that of innexus-audit.js: the agent count does not grow with low findings, batches share the
// reading, and the ceiling is enforced.
// ---------------------------------------------------------------------------
/// The commit that merged the fixes of the second July audit.
const SINCE = '73fd6c48'
const CEILING = 150
const A = args && typeof args === 'object' ? args : {}
const DIR = 'specs/gradus-audit'
const WORK = `${DIR}/work`
const TOOL = 'node tools/audit-report.js --plugin gradus'

// ---------------------------------------------------------------------------
// Prompts
// ---------------------------------------------------------------------------
const BASE = `You are one agent of an audit of Gradus (plugins/gradus), a VST3/AU step arpeggiator: MIDI in, MIDI out, and a simple built-in audition synth so that the pattern can be heard. Its product is the note stream: which notes, when, how long, how loud. Work from the repository root. Today's code is the only truth: comments, specs and docs can be stale.

ORIENTATION (names, not promises; check in the code):
- Path: Processor::process (shared HostBlockSlicer, plugins/shared/src/processor/block_slicer.h) -> Processor::onNoteOn / onNoteOff / onParam -> applyParamsToEngine -> Processor::render -> ArpeggiatorCore::processBlock (dsp/include/krate/dsp/processors/arpeggiator_core.{h,cpp}) -> MidiNoteDelay::process (midi_note_delay.h, echoes) -> event output and the audition voices (plugins/gradus/src/dsp/audition_voice.h).
- Engine parts: held_note_buffer.h (held notes and NoteSelector: 12 modes, octaves), arp_lane.h, markov_matrices.h, core/{euclidean_pattern,chord_generator,scale_harmonizer,musical_step_clock,transport_sync,curve_table,note_value,random}.h. Ten lanes: velocity, gate, pitch, modifier, ratchet, condition, chord, inversion, MIDI delay, sequencer note; each with its own length, speed, swing, jitter and speed curve. ArpeggiatorCore::fireStep applies Euclid, condition, spice, modifier, pitch, transpose, range, chord, velocity, humanize, ratchet and strum.
- Source Live plays the held notes; Source Sequencer plays the sequencer-note lane and follows the host transport. Parameters and state: plugins/gradus/src/parameters/{arpeggiator_params,component_state,speed_curve_message}.h; IDs 3000 to 3372 are shared with Ruinae (plugins/shared/src/parameters/arp_params_common.h).

EARLIER AUDITS. July 2026: specs/_analysis_/gradus-audit-plan.md (F1 to F19) and specs/gradus-midi-flow-audit-plan.md (GMF-001 to GMF-017), both fixed by commit ${SINCE}. This audit covers what they missed. When something they reported is back or incomplete, put the old id in the title. The engine is shared with Ruinae, whose audit has looked at it too: before you report something in dsp/ or plugins/shared, run  node tools/audit-report.js digest --plugin ruinae | grep -iE "arp|lane|held|note-off|swing|ratchet"  and leave out what is there.

OUT OF SCOPE, a permanent check guards it: allocation in process(), the state and preset save / load paths, block-size and sample-rate invariance (rows in plugins/gradus/tests/block_rate_baseline.txt are known), two editor windows, zoom and cached view pointers, compiler warnings, fast-math and portability. Also out of scope: the presentation API (never published), documentation drift, duplicated code, style.
INTENDED, not a defect: Live runs while the transport is stopped; Sequencer does not; swing plays the long step first; negative humanize is clamped at the step; Dice overlays survive a re-activation (ruled); the audition parameters are not saved and its volume falls with 1/N voices; output is channel 0 with note id -1; the operating mode is always MIDI; lane order differs between the ring (modifier, condition, ratchet) and the parameters (ratchet, modifier, condition); the Markov preset is not automatable; mode clamps at 11 here and at 9 in Ruinae; the controls in source_mode_disable_list.h do nothing in Sequencer mode.

ECONOMY: every token is paid for. Use Grep and read the functions you need, not whole large files; never read a file twice; no side quests; no narration. Do not start other agents. No tool call may take longer than 270 seconds: start a longer command detached with its output in a log and wait in shorter calls. Write files with the Write tool (a hook blocks heredocs).`

const SEVERITY = `SEVERITY: critical = crash, stuck notes or data loss in normal use; high = wrong notes, wrong timing or a dead feature in common use; medium = an edge-case defect or a trap; low = minor.`

const findingFile = name => `OUTPUT. Write ${WORK}/hunt/${name}.json:
{ "findings": [ { "title", "severity": "critical|high|medium|low", "file": "one repo-relative path", "line": "123 or 123-130", "problem", "consequence", "evidence": "the code line(s) quoted, or the measured number", "suggested_fix": "file, function and the change", "failing_test": "TEST_CASE name, file, what it asserts", "sources": ["only for a literature claim"] } ], "covered": ["files you really read"], "not_checked": ["what your brief asks for and you did not check"] }
Every finding cites code you read, a number you have or a source you opened. One real defect beats ten maybes; report none if there are none. Critical and high findings need a concrete suggested_fix and failing_test, because the fix is made from them by an agent that sees nothing else. Keep low findings to one short sentence per field and leave their failing_test empty.
${SEVERITY}
Then run  ${TOOL} check ${WORK}/hunt/${name}.json  and correct the file until it prints OK. Return the counts only.`

/// For the hunters that review code rewritten since the July audits.
const CHANGED = files => `Much of this code was rewritten after the July audits. Start from  git diff ${SINCE} HEAD -- <file>  file by file, then read the functions as they are now. Files: ${files}
`

const HUNTERS = [
  {
    key: 'modes', model: 'opus',
    brief: `MODES AND NOTE SELECTION: does each mode play what its name and description promise? Files: dsp/include/krate/dsp/primitives/held_note_buffer.h; in arpeggiator_core.{h,cpp} noteOn, noteOff, latch, retrigger, octaves; markov_matrices.h; the descriptions in plugins/gradus/CHANGELOG.md.
Work out on paper the sequence of notes of all 12 modes for 1, 2, 3 and 7 held notes, octave range 1 and 3, both octave modes. Ask: a mode that stops moving or plays one note only (Gravity picks the held note nearest to the last one played: can that be the same note for ever?); notes of the chord that are never reached (Markov with two held notes on one scale degree, with notes outside the scale, with scales of 5, 6 or 8 degrees, with more than 7 notes in Chromatic); endpoints repeated or skipped; random modes with a bias; patterns that jump or restart when a key is added or released, when the octave range or mode changes, or when the held set shrinks below the position; latch Hold and Add: when does a new chord replace the old one, what happens with keys still down when latch goes off, notes that can never be cleared; retrigger Note and Beat; more than 32 keys; the same key twice. A sequence that is merely unusual is not a finding; one that contradicts its description is.`,
  },
  {
    key: 'lanes', model: 'opus',
    brief: `LANES AND THE STEP: how the lanes combine. Files: ArpeggiatorCore::fireStep, fireSubStep, the lane advance and overlay code in arpeggiator_core.{h,cpp}; arp_lane.h; curve_table.h; chord_generator.h; scale_harmonizer.h; euclidean_pattern.h. ${CHANGED('dsp/include/krate/dsp/processors/arpeggiator_core.{h,cpp}; dsp/include/krate/dsp/core/musical_step_clock.h (new).')}Ask: in which order are the stages applied, and does a later one undo an earlier one (range mapping, scale quantising, transpose, pitch lane, pinned notes, chord, inversion, voicing)? Does every lane advance exactly once per step on every path: rest, tie, slide, Euclidean gap, condition not met, silent step, ratchet, mode without notes? Lanes at speed 0.25 to 4 with swing, jitter and a curve: does the average speed stay what the display says, and do lanes of different length stay in phase over an hour? Conditions: ratios, First, Fill, loop counting when the condition lane has another length or speed. Ratchets with swing, decay, ties, short gates and strum. Chord notes that fall on one MIDI note at the range ends or after voicing (double note-on, one note-off). Tie and slide after a rest, across a chord, at gate 200 %. Spice and Dice: what they change and whether 0 % is neutral. Velocity: accent, curve, lane, humanize, in which order, clamped where? A fix here also reaches Ruinae: say so.`,
  },
  {
    key: 'echoes', model: 'opus',
    brief: `MIDI DELAY. ${CHANGED('dsp/include/krate/dsp/processors/midi_note_delay.h; Processor::delayStepConfig and the delay parts of render in plugins/gradus/src/processor/processor.cpp; transport_sync.h and note_value.h as the delay uses them.')}Ask: echo times after a tempo change, and for triplet and dotted values; gate scaling above 1 when an echo overlaps the next echo or the original on the same pitch: does one note-off end the wrong note, and is a note struck twice before it ends? An echo on a pitch that the arp plays now; pitch shift beyond 0 to 127; velocity decay towards zero; feedback 16 with dense chords and the 256 slots: what is dropped, and is that the least harmful choice? Each step's settings applied to the notes of that step, with ratchets, strum and ties. Echoes of notes that are cut short (mode change, panic, transport stop, source change, state load, bypass, delay lane switched off while echoes wait). getTailSamples against the real tail. Order of events at one sample: note-off before note-on for the same pitch.`,
  },
  {
    key: 'process', model: 'opus',
    brief: `PROCESS PATH, MESSAGES AND AUDITION. ${CHANGED('plugins/gradus/src/processor/{processor.cpp,processor.h}; plugins/gradus/src/dsp/audition_voice.h; plugins/gradus/src/parameters/speed_curve_message.h; plugins/shared/src/processor/{block_slicer,block_automation,block_event_cursor,host_transport,process_bus}.h as Gradus uses them.')}Ask: is every key and parameter point applied once, in order, at its sample, also when several share a sample? Does applyParamsToEngine, run per slice, reset a pattern, a lane position or a random sequence although nothing changed? Changes that should act at once and wait for the next step, or the reverse. Order of parameters after a state load and right after setActive: does the first note play with the loaded settings? Threads: the speed-curve tables arrive through notify on another thread; follow each shared field from writer to reader, also when a message arrives during setState or before prepare. Playhead and other output parameters. Notes held across bypass, a state load or an operating change. The audition: note stealing, a note-off for a stolen note, retrigger of the same pitch, volume and waveform changes, clicks, silence flags. MIDI that is not passed on (pitch bend, controllers, channel, note id, release velocity): a defect only if the plugin promises it.`,
  },
  {
    key: 'sequencer', model: 'opus',
    brief: `TIME AND THE SEQUENCER SOURCE. ${CHANGED('dsp/include/krate/dsp/core/{musical_step_clock,transport_sync,note_value}.h; the clock, sync and bar parts of arpeggiator_core.{h,cpp}; the source-mode parts of processor.cpp; specs/142-gradus-piano-roll-sequencer/spec.md for what was promised.')}Ask: the first step after play, in the middle of a bar, after a pause, after a locate; loop jumps: the step at the loop start neither lost nor doubled, lanes where they would be; tempo ramps; time signatures other than 4/4 with Retrigger Beat; hosts that send no position, no tempo or a position that runs backwards; free rate against tempo sync and switching between them while playing; swing and the grid after a locate to an odd step; very long and very short note values. Sequencer: does position in the song decide the step, or the time since play (bouncing a part must give the same notes)? Rest, tie, length and speed of the note lane, transpose by held keys as specified, held keys when the source changes, stop with notes sounding, Live settings that leak into Sequencer and the reverse. Drift over an hour at 130.7 BPM.`,
  },
  {
    key: 'parameters', model: 'sonnet',
    brief: `PARAMETERS, STATE VALUES AND PRESET DATA. Files: plugins/gradus/src/plugin_ids.h, parameters/ (all), plugins/shared/src/parameters/arp_params_common.h, processor.cpp (onParam, policyOf, applyParamsToEngine), controller/controller.cpp (initialize, getParamStringByValue, setComponentState), tools/{gradus_preset_generator.cpp,gradus_preset_format.h}.
Build one table with a small script or grep: ID, registered, handled, field, place of use in the engine, default (controller, processor, state, generator), range (display against engine). Report each row that disagrees: registered but never used; another range, curve or default than displayed; normalized read as plain or the reverse; list entry counts against enum ranges; off-by-one in step rounding; display text with another value or unit than the engine applies; a loaded value that the loader clamps to another range than the parameter. Then find parameters that do nothing or almost nothing: overwritten, cancelled later, or acting only in a context the editor does not show. Confirm each in the engine. Last, the 60 factory presets as data: a preset whose name or description promises something its settings cannot give (a lane of length 1, a feature switched on with a neutral amount, a mode that makes its lane useless). Do not put the table into your output.`,
  },
  {
    key: 'editor-wiring', model: 'sonnet',
    brief: `EDITOR WIRING. ${CHANGED('plugins/gradus/src/controller/ (all); plugins/gradus/src/ui/ (ring_*.h, piano_roll_view*.h, midi_delay_lane_editor.h, speed_curve_*.h, markov_matrix_editor*.h, pin_flag_strip*.h, lane_tab_bar.h, detail_strip.h, euclidean_center.h); plugins/shared/src/ui/arp_*.h; plugins/gradus/resources/editor.uidesc.')}Views per window and dangling pointers are guarded by probes; look at behaviour. Ask: control-tags against plugin_ids.h; menu entries against the parameter's steps, in the same order; parameters with no control and controls with no parameter; the two lane orders mixed up; controls shown, hidden or greyed out for the wrong lane, mode or source, also right after a state load and when the editor opens; a step edit that reaches another step or lane, or is saved at another value than shown; edits without beginEdit / endEdit; displays fed with the wrong field, scale or range (ring, bars, piano roll, playheads, speed curve, Euclidean centre, Markov cells); lanes longer than what is visible; copy, paste, shift, invert and randomise between lanes of different type and length; the speed curve: does what is drawn equal the table the engine reads, and is a preset curve sent after a load? Every finding must name the interaction a fix has to keep.`,
  },
  {
    key: 'july-fixes', model: 'sonnet',
    brief: `DO THE JULY FIXES STILL HOLD? The findings tables are near the top of specs/_analysis_/gradus-audit-plan.md (F1 to F19) and specs/gradus-midi-flow-audit-plan.md (GMF-001 to GMF-017); each row has a section with the cause, the fix and the test. The engine, the process path and the editor were rewritten afterwards, so spend your effort where a fix can have been lost: check every item in today's code when its function changed since (git diff --stat ${SINCE} HEAD); for the others a named regression test that still exists and still asserts the behaviour is enough. Do the same for the later fixes marked *(shared arp engine)* or about notes, echoes and steps in plugins/gradus/CHANGELOG.md, versions 1.10.4 to 1.12.2. For each item decide: holds; holds in one place but not in a sibling (Live but not Sequencer, ratchet but not chord, arp note but not echo); lost again; never done (the plan left some PLAUSIBLE ones to a test); or its test no longer proves anything. Report only the last four, with the old id in the title. List the ids that hold, in one line, as the first entry of not_checked.`,
  },
]

const TOPICS = [
  {
    key: 'lit-rhythm', title: 'Rhythm and timing',
    brief: `Code: dsp/include/krate/dsp/core/euclidean_pattern.h; swing, per-lane swing, jitter, ratchet swing and humanize in dsp/include/krate/dsp/processors/arpeggiator_core.{h,cpp}; speed-curve presets in plugins/gradus/src/ui/speed_curve_presets.h.
Compare: E(k, n) for all k and n up to 32 against the published definition and its table of named rhythms: equal up to rotation, and which rotation does the plugin start on (E(3,8), E(5,8) and E(5,12) are named in the code)? Evenness of the accumulator method; the direction and meaning of Rotation. Swing 0 to 75 % as a ratio of long to short: which value gives triplet swing 2:1, what does 75 % give, which ratios were measured in performances and how do they depend on tempo; does the display tell the player this ratio? Humanize: distribution, size in milliseconds and independence from note to note against measured microtiming, which is correlated from beat to beat and some milliseconds wide; does error accumulate or stay around the grid? Velocity variation with it. Polymetre: is the combined period the least common multiple of the lane lengths times their speeds?`,
    sources: `Demaine, Gomez-Martin, Meijer, Rappaport, Taslakian, Toussaint, Winograd, Wood, The distance geometry of music (Euclidean rhythms, their uniqueness, the table of named rhythms): https://arxiv.org/pdf/0705.4085
Ghezzi, a Euclidean algorithm for binary cycles with minimal variance: https://arxiv.org/pdf/1804.01207
Morrill, Euclidean rhythm without recursion: https://arxiv.org/pdf/2206.12421
Dittmar, Pfleiderer, Müller, ride cymbal swing ratios, ISMIR 2015 (ratio against tempo, cites Friberg and Sundström): https://archives.ismir.net/ismir2015/paper/000143.pdf
Datseris and others, Does it swing?: https://arxiv.org/pdf/1904.03442
Sogorski, Geisel, Priesemann, correlated microtiming deviations in jazz and rock: https://arxiv.org/pdf/1710.05608
Räsänen and others, the Rosanna shuffle: https://arxiv.org/pdf/2411.06892
Wright and Berdahl, expressive microtiming, ICMC 2006: https://ccrma.stanford.edu/~eberdahl/Papers/ICMC2006WrightBerdahl.pdf`,
  },
  {
    key: 'lit-generative', title: 'Generative melody',
    brief: `Code: NoteSelector::advanceMarkov, advanceRandom, advanceWalk and advanceGravity in dsp/include/krate/dsp/primitives/held_note_buffer.h; dsp/include/krate/dsp/processors/markov_matrices.h; random.h; probability conditions, Spice and Dice in arpeggiator_core.{h,cpp}.
Compute, do not guess: for each of the five preset matrices the row sums, the stationary distribution, mean return times and the expected length of repeats; the same after the code's mapping of degrees that are not held to the nearest held one, for a triad, a seventh chord and a full scale: does a preset keep the character its comment claims ("Jazz: ii, V, I", "Classical", "Ambient: wide jumps") or collapse to one note or to alternation? Compare the Jazz and Classical rows with published transition statistics of chord or melody corpora, and say that a chord statistic is not a melody statistic where the code mixes them. Are the chains irreducible and aperiodic, also after typical edits of the matrix (a zero row, an absorbing state)? Walk with reflecting against clamped ends: the time spent at the edges. Random: repeats, and the bias of the modulo and of the low bits of the generator. Gravity: does a nearest-neighbour rule without exclusion move at all? Probability conditions: real firing rate, independence between lanes that share a generator, same sequence at every start (wanted or not?).`,
    sources: `Dawin and Volchenkov, Markov chain analysis of musical dice games (stationary distribution, recurrence and first-passage times): https://arxiv.org/pdf/1004.4198
Liu, modeling music as Markov chains (transition matrices over scale degrees): https://ccrma.stanford.edu/~jacobliu/254report.pdf
Lee, thesis with trained chord transition matrices for several genres: https://ccrma.stanford.edu/~kglee/pubs/klee-thesis-final.pdf
Tymoczko and Newman, computational music analysis from first principles (chord transitions in chorales): https://arxiv.org/pdf/2407.21130
Pachet, Roy and others, Flow Machines (constrained Markov generation, repetition): https://arxiv.org/pdf/2006.09232
Herremans, Chuan, Chew, a functional taxonomy of music generation systems: https://arxiv.org/pdf/1812.04186`,
  },
  {
    key: 'lit-harmony', title: 'Harmony: scales, chords, inversions, voicing',
    brief: `Code: dsp/include/krate/dsp/core/scale_harmonizer.h (16 scales, quantising, diatonic steps, the reverse lookup), dsp/include/krate/dsp/core/chord_generator.h (chord types, inversions, voicings) and their use in ArpeggiatorCore::fireStep; the scale and chord names shown by the controller.
Compare: the interval table of every scale with its published definition and with the name on screen; quantising: nearest note and ties (always down, always up, or uneven?), notes of the chord that fall together; stacking of thirds as degrees +2, +4, +6, +8 in scales with 5, 6 or 8 degrees, where a "third" is another interval: what comes out, and does the name still fit? Chromatic mode: which seventh and ninth; a root outside the scale. Inversions counted for chords of 2 to 5 notes, a ninth chord whose ninth lies above the raised root (are the notes still in order, so that the next inversion moves the lowest one?). Drop 2 defined as the second voice from the top of a close chord: after an inversion, on a dyad and with a ninth is the right voice dropped? Spread against open voicing. The top and bottom of the MIDI range: clamped notes that become wrong notes or doubles instead of being folded by an octave or left out. Transpose and pitch lane in scale degrees or semitones, as displayed.`,
    sources: `Adegbija, JAZZNET (chords, arpeggios, scales, inversions and voicings as used in teaching, with definitions): https://arxiv.org/pdf/2302.08632
Chen and others, Chord jazzification, ISMIR 2020 (voicing types): https://archives.ismir.net/ismir2020/paper/000090.pdf
Lipyanskiy, Harmony and duality (music theory textbook, preprint: scales, seventh and ninth chords, drop 2): https://arxiv.org/pdf/2309.10719
Amiot, generators of a musical scale (diatonic, whole tone, octatonic sets): https://arxiv.org/pdf/0909.0039
Himpel, geometry of music perception (chords, inversions, register): https://arxiv.org/pdf/2207.11035`,
  },
]

const PROBE_RULES = `HOW. The build tree is build/linux-release (4 cores, already configured and built). Write one test file plugins/gradus/tests/audit/<name>.cpp with cases tagged [.][audit-probe], add it to the gradus_tests source list in plugins/gradus/tests/CMakeLists.txt, and build:  cmake --build build/linux-release --target gradus_tests . Run:  node tools/run-gate.js --bin build/linux-release/bin/Release --out <your scratch dir> --filter '[audit-probe]~[performance]~[perf]~[benchmark]~[!benchmark]' gradus_tests  (the default scope: it reaches your new file, and a hook refuses a whole-suite run here; check that the number of cases run is yours). Cut the work into cases that run side by side and keep the whole probe run under about 10 minutes.
Drive the real Processor and read its event output. Small harnesses to copy: plugins/gradus/tests/unit/processor/retrigger_beat_and_echo_step_test.cpp (notes, tempo, host position, parameters), live_mode_byte_identical_test.cpp (scheduled keys over many blocks), sequencer_transport_gating_test.cpp (Sequencer and transport); tests/test_helpers/{vst_event_list,vst_param_changes}.h; loading a preset: plugins/gradus/tests/unit/vst/factory_preset_load_test.cpp. Use ArpeggiatorCore, NoteSelector or a chord function alone only for statistics over very many steps, and say so. Output is events, so compute from note-on and note-off lists; use audio only in the audition section. Measure notes, samples, milliseconds and counts, never CPU. Print only summary and suspicious lines; write every row to a CSV.
Check the harness first: one case whose answer is known (Up, three notes, 1/16 at 120 BPM: a note every 6000 samples at 48 kHz) must come out right before you trust the rest. A surprising number is your bug until you showed otherwise.
AFTERWARDS: keep the source as ${DIR}/probes/<name>.cpp.txt and the results beside it (<name>-results.txt and the CSVs); then remove plugins/gradus/tests/audit/ and restore plugins/gradus/tests/CMakeLists.txt with git checkout, so that git status --porcelain plugins/ is empty. Never change plugin or DSP code, never commit.
<name>-results.txt: the definitions, then one line per measurement: name | set-up | metric = value | bar | ok, suspicious or bad. For suspicious and bad lines add the function you suspect.`

const ACCURACY_PROBE = `YOUR TASK: the ACCURACY PROBE (<name> = audit_accuracy). Measure whether the notes are what the settings and the theory say. 48 kHz, blocks of 512, 120 BPM unless stated. Block size and sample rate are covered elsewhere; do not vary them. Suspicious = half of the "bad" bar.

A. CLOCK. Every note value, tempo-synced with the transport running, at 60, 133.7 and 240 BPM, and free rate at 0.5, 4 and 50 Hz: error of each onset against the ideal grid over 10 minutes, and its trend. Swing 25, 50, 75 %: measured long to short ratio and pair length. A tempo change, a tempo ramp, a loop jump, a locate, play from the middle of a bar: steps lost, doubled or off the grid; Retrigger Beat in 4/4, 3/4 and 7/8.
   bad = an onset more than 1 sample off a constant grid, any trend, a lost or doubled step.
B. NOTE BALANCE. Live and Sequencer, 200 random parameter sets from a fixed seed with keys pressed and released at random, each followed by a clean stop: for every pitch, note-ons against note-offs, a note struck while it sounds, a note-off without a note, notes sounding 1 s after the end of the longest echo. Repeat with a mode, source, preset or latch change in the middle.
   bad = any stuck note, any unmatched event; list the smallest parameter set that shows it.
C. MODES. The note sequence of the 12 modes for 1, 2, 3, 5 and 8 held notes, octave range 1 and 3, both octave modes, 64 steps, against the sequence its description gives; for Random, Walk, Gravity and Markov (five presets; triad, seventh, scale; Major, Pentatonic, Chromatic) over 20000 steps: how often each held note comes, longest repeat, entropy per step, notes never played.
   bad = a deterministic mode that deviates, a held note that is never played, a mode that stays on one note.
D. LANES. One lane at a time with a pattern whose result is known: gate 10 to 200 % (length in samples), velocity with accent and curve, pitch in scale and in Chromatic, modifier (tie, slide, accent, rest), ratchet 1 to 4 with swing and decay, every condition over 48 loops, Euclid for all pairs up to 16 steps with rotation, chord and inversion and voicing for 16 scales at roots 24, 60 and 115, strum in each direction, humanize 100 % (distribution of time, velocity and gate), lane speeds 0.25 to 4 with swing and jitter (average rate). Probability conditions: rate over 10000 steps.
   bad = a length off by more than 2 samples, a wrong or doubled pitch, a condition at the wrong loop, an average lane rate off by more than 0.5 %, a probability off by more than 2 points.
E. ECHOES. Synced and free times, feedback 1, 4, 16, pitch shift, decay, gate scaling, on single notes, chords and ratchets: time, pitch, velocity and length of each echo; what is missing when the slots run out; the reported tail against the last event.
   bad = an echo more than 2 samples off, a wrong velocity or pitch, a tail that ends before the last event.
F. AUDITION. Each waveform at notes 24, 60, 96: pitch, level, aliases; note-on and note-off clicks; level with 1, 4 and 8 voices.
   bad = pitch off by more than 3 cents, a step at a note edge above -40 dBFS, a peak above 0 dBFS.`

const AUDIBILITY_PROBE = `YOUR TASK: the AUDIBILITY PROBE (<name> = audit_audibility). Put numbers on two questions. ${DIR}/probes/audit_accuracy.cpp.txt, if it exists, holds a working harness: reuse it. The tests already check that every factory preset loads and round-trips; do not repeat that.

FEATURES per render, from the event output: the list of (time, pitch, velocity, length); from it the number of notes, distinct pitches, pitch-class set, onset histogram over the bar, mean and spread of velocity and length, notes sounding together, pattern period. Two renders are equal when the lists are equal. Every preset and parameter starts from the same seed or state; measure first whether two equal renders are equal.

A. PRESETS. Each of the 60 factory presets (GRADUS_RESOURCES_DIR/presets) through Processor::setState at 120 BPM with the transport running, C3, E3, G3, B3 held for 16 bars and released. Report: no notes at all; one pitch only; a pattern that is over after one bar although lanes have other lengths; notes outside 0 to 127 folded or doubled; more than 16 notes together; stuck notes. INERT: for each section that a preset moves from its default (each lane, its speed, swing, jitter and curve, Euclid, conditions, spice, humanize, strum, range, transpose, scale, pins, Markov, MIDI delay) render once more with that section at its default: an equal list means it cannot be heard; say why. SAMENESS: pairs of presets with the same onsets and pitches, and presets equal to the default state. Compare the result with the preset's description where it makes a claim one can count.
B. PARAMETERS. Every registered parameter except Bypass, playheads and editor-only ones, in the context where it should matter (right mode, source, lane active, lane steps not all equal, tempo sync on or off), at 0, 0.25, 0.5, 0.75 and 1, or every step of a list, on a held chord for 8 bars: what changes in the list. bad = equal lists at all values; suspicious = only values below 1 % of a step or 2 velocity units change. Per-step parameters: steps 1, 8 and 32 of each lane are enough. The four audition parameters by level, spectrum and decay of the audio. Generate the list from the registered parameters and group the contexts by ID range, so that no parameter is forgotten; name the ones you could not give a context. Note which act only on the next step or the next note.`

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
    run(`YOU COMPARE CODE WITH PUBLISHED LITERATURE. Read-only, except for your output file. Topic: ${t.title}.\n${t.brief}\nFirst write down what the code really does, then compare it with the published method. These sources were downloaded from this container before; start with them:\n${t.sources}\nDownload with curl -sL into a temporary directory outside the repository and use pdftotext; a scan has no text, so open only the pages you need with the Read tool (pages). If you need another paper, load WebSearch with ToolSearch. When a site is blocked, do not try to get around it: put the paper and its host in not_checked, and the user will be asked. Papers, theses and textbooks count; blogs and forums do not. Report a deviation only if it should be audible or countable in the notes Gradus plays, and say how large the effect is. A documented, deliberate simplification is not a finding. Every finding lists its sources with author, title, year and equation or section, and says so if you could read only an abstract or a second-hand account.\n\n${findingFile(t.key)}`, {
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
const VERDICT_RULES = `For each finding answer three questions from the source, not from the finding's text: CORRECT: does the code really do this on the path that is used? CONTEXT: is it guarded elsewhere, unreachable, or a documented decision (code comments, plugins/gradus/CHANGELOG.md, specs/142-gradus-piano-roll-sequencer/spec.md, the ruling tables of specs/ruinae-audit/fix-plan.md and specs/block-rate-audit/fix-plan.md)? IMPACT: does the consequence follow, and how large is it (notes, samples, velocity, which settings)? If it cites literature, check that the source supports the claim. If it cites a measurement, check the probe source and the number in ${DIR}/probes/.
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

  const critic = await run(`YOU ARE THE COMPLETENESS CRITIC. Read-only, except for your output file. Print  ${TOOL} coverage  (the files each hunter read or left out) and  ${TOOL} digest  (one line per finding), and list the sources with  git ls-files plugins/gradus/src  and  grep -hoE "krate/dsp/[a-z_/0-9]+\\.h" -r plugins/gradus/src dsp/include/krate/dsp/processors/arpeggiator_core.h dsp/include/krate/dsp/processors/midi_note_delay.h | sort -u . One question: which file, path or risk inside the audit's scope did nobody look at, although a defect there would be audible or harmful? Glance at the code to confirm that the gap is worth a hunter. Name at most three gaps, most important first, each by file; none is a good answer.\nWrite ${WORK}/critic.json: { "gaps": [ { "area", "files", "risk", "brief" } ] }, run  ${TOOL} check ${WORK}/critic.json  until it prints OK, and return the same gaps.`, {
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
- Phases in this order, leaving out empty ones: critical and high defects; medium defects; corrections of the notes against the literature or a measurement (timing, modes, lanes, harmony, echoes); dead parameters and then preset data; low findings; tests.
- Tasks run at the same time in separate worktrees when they share no function, so be exact in touches: qualified function names; "*" = the whole file; "+" = only adds lines. Paths are repo-relative. A new test file goes in creates, its source-list line in touches as "+".
- flags, only where they apply: CROSS-PLUGIN IMPACT (dsp/include or plugins/shared; the arpeggiator engine is shared with Ruinae), STATE-COMPAT, PRESET-IMPACT (factory presets play different notes), LITERATURE, UI, THREADING, MACOS. The script adds VERIFY-FIRST.
- model: opus for DSP, threading, state, shared code and critical or high findings; sonnet for mechanical tasks and test gaps.
- exclusive: true only for a task that regenerates presets, changes build configuration or moves code across a file.
- ruling: "before" when the user has to choose between real options (a change of the notes a pattern plays, of a preset, of a feature), otherwise "none".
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
