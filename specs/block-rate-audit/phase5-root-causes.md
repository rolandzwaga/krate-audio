# Phase 5: open tasks grouped by root cause — 2026-12-07

Phase 5 gained twelve follow-up tasks (T5.48 to T5.59) while running: every task that met a cause outside its record stopped, and
each stop was ruled on its own, which turned each leftover into a follow-up task. Grouped by cause instead,
four causes account for most of the follow-ups. This regroup (user ruling, 2026-12-07) gives each cause one
shared home, so the remaining tasks fix causes rather than the rows they show up in.

## The four causes

| # | Cause | Where it showed | Shared home | What changes |
|---|---|---|---|---|
| C1 | A buffer sized for one rate / block size is used after re-preparing at another (memory corruption on re-prepare) | T5.7 -> Iterum / Ruinae Reconfigure crashes (T5.52); T5.21 -> Seraphis_ProcessorLifecycle heap corruption (was T5.58); Iterum Reconfigure "Unknown exception" under load (run-3 verifier) | shared-design 2.23 | T5.58 merges into T5.52: one ASan investigation of every re-prepare path (all nine plugins' Reconfigure and lifecycle cases), one rule, one regression case per class |
| C2 | A per-sample filter or read whose response depends on the rate (impulse-invariant one-pole, RBJ section, linear fractional read, fold-back the 44.1 kHz render relies on) | T5.11 noise colours (committed), T5.23 fourth notch, T5.45 phaser (parked), T5.51 loop filter + fold-back, T5.59 waveguide read, T5.19 residual noise (option B, not taken) | shared-design 2.24 | New T5.60 lands one fitter (match a section's magnitude to the 44.1 kHz response up to a corner) and `StreamingResampler`; T5.23, T5.51, T5.59 use them instead of their own fits |
| C3 | Single-precision state, phase or coefficients drifting at high rates (more, smaller steps per second) | T5.25 envelope coefficients, T5.26 orbit radius (committed), T5.27 smoother, T5.38 Duffing phase, T5.44 allpass limit cycle | shared-design 2.13 (extended) | New T5.61 sweeps dsp/ for the same patterns (lazy-wrapped float phases, float poles near 1, float RBJ at fc/fs < 1e-3) and fixes or lists every hit, so they stop arriving one task at a time |
| C4 | A re-activated Seraphis / Vorago voice renders differently from a fresh one (BR-213) | T5.2 and T5.25 rows that had to be accepted as `# BR-213` exceptions | shared-design 2.20 | T6.1 moves into phase 5 as T5.62 and runs before T5.2 and T5.25, so their rows do not appear; the BR-213 exception ruling applies only if a row is still red after T5.62 |

## Every open task by cause

| Task | Subject | Cause | Change from the regroup |
|---|---|---|---|
| T5.52 | Memory safety on re-prepare (pitch shifter, Seraphis, every plugin) | C1 | Widened; absorbs T5.58 |
| T5.21 | WaveguideString burst scratch | C1 (exposes it) | Waits for T5.52 (was T5.58) |
| T5.60 | Rate-matching fitter + StreamingResampler | C2 | New; done in run 4, second-order sections ruled for T5.51 / T5.59 |
| T5.23 | Profundum taper, notches | C2 | Waits for T5.60; the fourth notch uses the fitter |
| T5.51 | ShimmerDelay loop | C2 | Waits for T5.60; no longer creates the resampler |
| T5.59 | WaveguideString read damping | C2 | Waits for T5.60; the matched loss uses the fitter |
| T5.56 | Innexus harmonic-path peak | C2 (suspected) | First step localises; uses 2.24 if it is a filter |
| T5.63 | RingSaturation Track / Harmonic tracker | sample-quantised crossing times, tracked silence residue | New (run 4, 2026-12-07): crossing times to a fraction of a sample, sub-threshold input ignored |
| T5.57 | Disrumpo ring path | plugin wiring + T5.63 | Waits for T5.63 (run 4); then the 48 kHz offset in BandProcessor |
| T5.65 | MassDynamics sidechain 4x at 88.2 / 96 kHz | C2 (aliasing of a 2x sidechain on a 44.1 kHz-like input) | New (run 5, 2026-12-07); T5.23 waits for it |
| T5.64 | Disrumpo Chua_Circuit / Step_Scanner trims | follow-up of T5.48 (drive-gate fade) | New (run 5, 2026-12-07); waits for T5.48 |
| T5.66 | RingSaturation band-limited Square / Saw carrier | C2 (naive-carrier aliasing at the 44.1 kHz reference) | New (run 6, 2026-12-08); waits for T5.57 |
| T5.61 | Float-precision sweep | C3 | New |
| T5.25, T5.27, T5.38, T5.44 | Envelope, smoother, Duffing, allpass precision | C3 | Unchanged rulings; T5.61 excludes their sites. T5.27 (run 4): stagnation snap replaces the ulp term |
| T5.62 (was T6.1) | Seraphis / Vorago reset equals fresh | C4 | Moved from phase 6 |
| T5.2, T5.25 | SpectralDelay, envelopes | C4 (rows) | Wait for T5.62 |
| T5.3, T5.4, T5.5, T5.6, T5.18 | Spectral stage sizes, reverb damping | 2.16 / 2.18 (planned) | Unchanged |
| T5.19, T5.33, T5.49, T5.50, T5.53 | Innexus residual, analysis, waveguide level, pitch path | 2.18 (planned) | Unchanged |
| T5.42, T5.43, T5.48 | Per-stage attribution, drive gate | localisation / plugin | Unchanged |
| T5.45, T5.53 | Done, parked | — | Merge in the relaunch |

## Accepted exception rows so far

`# BR-213` (T5.2: 1 row; T5.25: 3 rows) should not be needed once T5.62 runs first. `# BR-183` (dist-granular,
T5.45: statistics match, single-render probe) and `# BR-187` (Frozen_Cathedral 48k peak, until T5.56) stay
as ruled. After each run the exception rows per label are counted (`grep -c "# BR-213"` etc. over the
baselines) and reported with the run's results, so a rising count is visible.
