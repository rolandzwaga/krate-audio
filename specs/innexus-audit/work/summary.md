Innexus does not yet resynthesise its sources faithfully in either sample or sidechain mode, and ordinary playing, freezing and reloading a project can fail. The surviving findings are 6 critical, 49 high, 78 medium and 36 low; every critical and high one is CONFIRMED.

**Wrong or unstable sound.** Partials trade places and levels from hop to hop, giving false whistles and missing harmonics (INX-001, 005). Bass, low voices and chords lose harmonics or their low end lags (INX-008, 009, 010, 011). Pitch is read wrongly: octave or deep-sub errors, jumps, sharp poly playback, chord samples transposed by octaves, noise taken as pitch (INX-014 to 019, 032). Clean tones turn noisy or dull, consonants and hits vanish, and the residual level is wrong (INX-013, 033, 050 to 053). Decays, fades and level changes cut off, burst or drop (INX-012, 020, 035, 036, 054).

**Playing notes.** Releasing any key in mono silences the note; changing Voice Mode leaves notes stuck (INX-006, 007). Poly voices share one playhead (INX-055). Note changes and releases click or jump in level (INX-056, 057, 058). The pitch wheel does nothing in a VST3 host (INX-059). Detected envelopes give slow attacks, long releases and organ-like plucks (INX-060, 128).

**Physical model.** The waveguide string ignores the played key, bend and repeated plucks (INX-004, 042, 044). The modal path clips, clicks, stops dead and moves ringing modes to other harmonics (INX-045, 046, 047, F101).

**Controls and shaping.** Freeze can mute all notes; freeze, morph and recall fail on idle-voice-0 notes (INX-027, 028). Harmonic Filter, Blend, Evolution and amplitude modulation act wrongly (INX-024, 025, 026, 029, 030). The modulator note-value menu plays other values, and Master Gain reads 6 dB high (INX-002, 040).

**Projects, files, performance.** Reopening a project overwrites the saved ADSR (INX-003). Non-ASCII sample paths fail on Windows (INX-023). One live analysis hop averaged 3.4 ms on the audit machine, too long for 64 or 128 sample buffers (INX-037).

**Tests.** Existing tests would pass despite the mono release, pitch-bend and string-tuning faults (INX-062, 063, 064).

**Not looked at.** Measurements used synthetic signals, mostly at 44.1 kHz; no real recordings. The editor was not run, nothing was tried on Windows or in a real host, and factory presets were not rendered. The physical path in sidechain mode was not measured. One follow-up on the modal resonator ran no product code, only a model. No proposed fix was built into the product. Twenty low findings are UNVERIFIED, and one medium finding is only PLAUSIBLE (INX-096, a correct pitch moved up two octaves).
