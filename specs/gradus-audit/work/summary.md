Gradus does not yet deliver a reliable note stream: Slide steps leave notes hanging, and echoes, chords, ratchets, swing, ranges and several note modes play other notes or levels than set. One finding is critical and eleven are high, all confirmed, and a number of factory presets do not play what they were built to play.

**Stuck and stray notes.** Every Slide step to another pitch leaves a note on for good (GRA-001). Notes also hang in Sequencer mode after re-activation (GRA-019, F4 / GMF-001 incomplete), a pending release is lost by deactivation (GRA-028, F4 / GMF-001), and refused note-offs are lost (GRA-F202). Old ratchet hits play when the next key is pressed (GRA-022). A loop wrap inside a block doubles the downbeat (GRA-013).

**Echoes.** An echo on a sounding pitch restrikes it and cuts the next note (GRA-002). Echoes get dropped (GRA-003), hold for minutes (GRA-004) or drift after tempo changes (GRA-023).

**Wrong pitches and levels.** Ratcheted chords fall to velocity 1 (GRA-006). Range Skip does not skip (GRA-007), and Wrap gives wrong pitch classes (GRA-011). Quantize In drops one key eleven semitones in ten scales (GRA-010). Gravity repeats one note (GRA-014). Markov presets lose their character (GRA-009, GRA-046), and an Octave Range above 1 makes Walk and Markov jump octaves (GRA-033). One key on two channels ends at the first release (GRA-F301).

**Timing.** Lane Swing at 1x skips steps (GRA-008). Speed curves slow the lane (GRA-031), and moving Swing displaces the pattern (GRA-056). Ratchet humanize is uneven (GRA-039, GMF-009 sibling). Retrigger Beat misses or misplaces bar lines (GRA-048, GRA-054). Gate above 100 % does nothing on chords (GRA-040, PLAUSIBLE).

**Factory presets.** Echoes shrink to clicks (GRA-015), speed curves are flat (GRA-017), Markov matrices are missing (GRA-018), pitch lanes use the wrong unit (GRA-F101), and others have wrong scales, ties or dead lanes (GRA-038, GRA-045, GRA-050).

**On screen and in the audition.** Playheads show the next step (GRA-053), the Euclidean ring shows another rhythm (GRA-012), Delay lane and piano-roll editing misbehave (GRA-025, GRA-026, GRA-027), two Speed Curve Depth problems remain (GRA-043, GRA-044, F14 incomplete), and the audition clicks (GRA-042). The AUv3 build sends no MIDI (GRA-F201).

**Not looked at.** No finding was reproduced in a running editor, no AU build or real host was run, and several ring, lane-editor and step-menu files were not read or only partly read. Speed-curve table baking, Spice and Dice at run time, and thread safety under a sanitizer were not tested. The low findings with status UNVERIFIED have not been checked, including GRA-058 to GRA-061, GRA-063 to GRA-073, GRA-075 to GRA-081, GRA-F102 to GRA-F105 and GRA-F304.
