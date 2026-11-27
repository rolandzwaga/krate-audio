# phase1_default.bin re-baselines

`phase1_default.bin` is the audio golden of `approval/test_phase1_regression.cpp`: the default
`PadConfig` on pad 0 (note 36, velocity 0.8), rendered through `Membrum::VoicePool` at 44.1 kHz in
64-sample blocks for 500 ms, left channel. It is compared by render fingerprint
(`tests/test_helpers/render_fingerprint.h`) at the shared tolerances.

A re-baseline is a reviewed decision. Regenerate only with
`membrum_tests.exe "Generate Phase 1 golden reference"`, and append one line below: date, task id,
and why the rendered audio moved.

- 2026-11-25, T2.1 (MB-041, MB-142): rendered through the voice pool instead of the unused per-sample
  `DrumVoice::process()` renderer. Against the previous golden the fingerprint moved by 8.5 % (worst
  metric) and 0.017 (worst checkpoint).
- 2026-11-26, T2.14 (MB-046, MB-230): the noise layer's level is calibrated per colour, cutoff and
  resonance (band-energy table) instead of the white-noise sqrt(fcRef / fc) law, so the default
  pad's noise layer (Pink, cutoff 0.5, resonance 0.2) plays at a slightly different level. Against
  the previous golden: total variation 25.5671 -> 25.5326 (worst metric 0.14 %), worst checkpoint
  6.5e-5.
- 2026-11-26, T2.23 (MB-025): every noise source of a hit is seeded from (pad, that pad's hit count)
  instead of the voice slot, so the default Impulse pad's strike jitter (hardness, contact time) and
  its click and noise draw another realisation, and the strike normalisation is the mean over 8 fixed
  probe seeds. Against the previous golden the fingerprint moved by 3.5 % (worst metric) and 0.0056
  (worst checkpoint 3: 0.0765 against 0.0709).
- 2026-11-27, T4.16 (MB-201): the Membrane's Material stiffness follows the stiff-membrane law
  sqrt(1 + Bm (r^2 - 1)) on the mode's own Bessel ratio inside the mapper instead of the bank's
  stiff-string warp on the sorted mode index (the default pad's bank stretch goes from
  material * 0.3 to 0), so its upper modes sit lower. Against the previous golden the fingerprint
  moved by 1.2 % (worst metric) and 0.0057 (worst checkpoint 6: -0.1082 against -0.1025).
- 2026-11-27, T4.28 (MB-276): the default patch renders at 44.1 kHz, where the modal bank's opt-in
  rate-invariant excitation (each mode rings at the 48 kHz mode's frequency and amplitude; for these
  lightly damped modes the input gain x cos(pi f/fs) / cos(pi f/48 kHz)) and, on the Hertz contact
  noise, sqrt(fs / 48 kHz) and the shaper's direct-term trim now apply; all are neutral at 48 kHz by a
  branch. Regenerated on top of T4.16's golden (lane B merge of audit/membrum 03161e7f): against it the
  fingerprint moved by 0.019 % (worst metric) and 9.4e-5 (worst checkpoint).
- 2026-11-27, T4.39 (user ruling Q1 (A)): at this golden's 44.1 kHz the strike normalisation plays the
  gains and the level factor measured at 48 kHz (the bank's rate law applied), the voice's control grid
  is 29 samples (32 at 48 kHz, the same time at every rate), and the noise layer and the tone shaper
  run at twice the rate and decimate. Against the previous golden
  the fingerprint moved by 1.9 % (worst metric) and 5.1e-4 (worst checkpoint 1: 0.013441 against
  0.013956).
