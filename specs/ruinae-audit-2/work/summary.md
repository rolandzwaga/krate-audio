The surviving findings show one critical and many high and medium defects: notes that never stop, and several advertised controls and modes that are silent, mono, out of tune or without effect. Most are in the arpeggiator and the DSP.

**Stuck notes and arp timing**
- The arp keeps playing after keys are up: Scale Quantize Input with an out-of-scale key (RUI-001), Latch turned off (RUI-005).
- Notes hang with Slide steps or Retrigger before Tie/Slide (RUI-003, RUI-009, RUI-028).
- A falling host tempo restarts the arp at step 0 every block (RUI-008). Swing, rate changes, ratchets and conditions misplace or drop steps (RUI-004, RUI-027, RUI-029, RUI-030).

**Oscillators silent or wrong**
- Phase knob does nothing (RUI-022); Particle Burst is silent (RUI-023).
- Phase Distortion resonant waves are mostly silence (RUI-013); Sync Reverse is badly band-limited (RUI-014).
- Spectral Morph at OSC B does not play OSC B (RUI-020).

**Effects**
- Tape delay self-oscillates at default Feedback (RUI-006).
- Chorus is mono at defaults (RUI-016); Phaser sweeps the wrong end of the spectrum (RUI-021).
- Harmonizer is out of tune or loses energy (RUI-017, RUI-018).
- Spectral delay Freeze retunes the sound (RUI-019).
- Hall reverb has weak bass decay, sparse resonances, a draining Freeze and a dead Diffusion knob (RUI-052 to RUI-055).
- Granular delay drops notes, ends in DC, stays silent under Freeze or loses Pitch (RUI-F201, F202, F203, F205).

**Filters, distortion, clicks**
- SVF shelves are wrong (RUI-011); several filters are off pitch or off voicing (RUI-012, RUI-044, RUI-045).
- Distortions alias or act as volume controls (RUI-015, RUI-046, RUI-047).
- Clicks or old audio on mode, mix, delay-type and polyphony changes (RUI-033, RUI-034, RUI-039, RUI-040, RUI-F104).

**Controls, modulation, editor, presets**
- Opening the editor rewrites muted trance-gate steps with Euclidean on (RUI-002); without an editor those parameters do not reach the sound (RUI-031).
- Typed values in the host jump to minimum or maximum (RUI-F301).
- Dead or mislabelled controls include RUI-060, RUI-063, RUI-064, RUI-F302, RUI-F303.
- Synced and audio-following mod sources run off time or misread input (RUI-024, RUI-025, RUI-067 to RUI-070).
- Factory presets with modulation or gating that does nothing (RUI-061, RUI-062).

**Not looked at.** 27 low findings are UNVERIFIED (RUI-071 to RUI-086, RUI-F106, F107, F209 to F213, F306 to F309); RUI-051 is PLAUSIBLE. Several areas were only read; most measurements drove DSP classes or the engine, not the plugin in a host. Not covered, among others: CPU cost of parameter pushes, voice stealing under dense arp playing, Gradus's slide handling, factory arp presets against the arp defects, unchanged parts of the editor layout, value text in custom views and most November regression-test bodies.
