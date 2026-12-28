# Changelog

All notable changes to Innexus will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [1.1.6] - 2026-12-28

### Fixed

- **With two editor windows open, the preset browser and the save dialog open in the window you clicked** *(shared editor)* — They always opened in the window that was opened last, and once either window was closed they no longer worked in the other one.
- **With two editor windows open, both follow the sound** — The partials, the pitch and confidence, the memory slots, the evolution position, the modulator lights, the envelope and the sample name moved in one of the windows only, and once either window was closed they stood still in the other one too.
- **With two editor windows open, both show the controls that fit the settings** — The Impact and Bow knobs, the Modal and Waveguide knobs, Latency Mode and the Feedback section followed Exciter Type, Resonance Type and Input Source in one of the windows only.
- **Expand opens the large envelope in the window you click** — With two editor windows open it always opened in the window that was opened first, and once either window was closed it no longer worked in the other one.
- **You can still drop a sample on the editor after you closed another window of it** — Closing one of two editor windows took the file drop away from the window that was opened last.
- **The large envelope shows where the note is** — The dot that runs along the curve was drawn in the small envelope only.
- **One click on a modulator's Sync is one step for the host** — One click was sent to the host as two edits, so a host could list it twice in its undo history.
- **The displays stay empty when the host stops** — In hosts that do not pass the display data on, the last picture came back and went away again, several times a second, for as long as the host stood still.
- **Closing the editor in the middle of a drag ends the edit** *(shared editor)* — The host was never told that the change was over.

## [1.1.5] - 2026-12-19

### Fixed

- **The Audio Unit opens on macOS** *(macOS installer)* — The Audio Unit installed by the macOS installer could not be opened: auval reported "OpenAComponent: result: 4" and hosts such as Logic Pro could not load it (user report). The installer shipped the plugin binaries without their execute permission, and the Audio Unit's code signature no longer matched its contents. The installer now ships the plugin exactly as built, and every release opens the installed Audio Unit with auval before it is published. The VST3 was not affected.

## [1.1.4] - 2026-12-14

### Fixed

- **Dropdown lists opened away from their control on Linux when the editor was zoomed** *(shared editor)* — At any zoom above 100 % a list opened at the zoom factor times its position, pushed back only by the window edge: at 150 %, a dropdown in the middle of the editor opened its list at the right edge. The GUI library placed its Linux menus in window pixels where the editor's unzoomed coordinates were expected. Lists now open at their control at every zoom level. Windows and macOS were not affected.

## [1.1.3] - 2026-12-14

### Fixed

- **Loading a project or preset while audio runs no longer changes the memory slots, the evolution and blend state, Bow Oversampling or the noise layer in the middle of an audio buffer** — the load wrote them while the audio thread was reading them, which can glitch playback. They now change together at the start of the next buffer.
- **Importing a harmonic snapshot into a memory slot while audio runs is applied the same way**, at the start of the next buffer.
- **A project saved while a memory slot is being captured stores the whole slot** — the save read the slots while the audio thread was writing them, so it could store a half-written one.

## [1.1.2] - 2026-12-12

### Changed

- **Bow exciter with ADSR Amount above 0 runs its envelope at the displayed speed** — it ran twice as fast; presets using Bow with an ADSR now have tails about twice as long (up to 1.1 dB level change).
- **Freeze, source and anti-click transitions crossfade two signals** instead of fading from one held sample, which removes a 40 Hz DC thump on retrigger and steal (affects about 26 presets, most audible on Noise_Burst and freeze-morph patches).
- **Body Size and Body Material act on the body resonator.** Presets whose Size or Material is not the default now sound different; projects saved before this version load with the old body shape and the 54 factory presets were regenerated.
- **Master gain is smoothed per sample and the live sidechain feedback path changes slightly** at 44.1 kHz.

### Fixed

- **Physical-model voices are tuned correctly at every sample rate** — they were +147 cents sharp at 48 kHz, +1347 cents at 96 kHz and +2547 cents at 192 kHz. Bow and modal excitation keep their level, and modal decays hold their time at every rate.
- **Live sidechain analysis tracks the same pitch range at every rate** — the lowest detectable pitch rose from 86 Hz to 188 Hz at 96 kHz and 375 Hz at 192 kHz; the noise gate decides once per analysis hop instead of once per buffer.
- **Noisy partials play the same level and release at every sample rate** — the bandwidth noise ran at the host rate, so the sidechain release and the level at the end of a note differed by up to 2 dB and 19 ms from 44.1 kHz.
- **Analysis feedback plays as loud above 44.1 kHz as at 44.1 kHz** — with the sidechain fed back into the analysis it played 3 to 4 dB quieter at 88.2 kHz and above.
- **The live sidechain is analysed at 44.1 kHz at every host rate** — at 48, 96 and 192 kHz it was analysed at 48 kHz, so frames, onsets and the harmonic physics ran on a different hop than at 44.1 kHz.
- **Notes and trigger parameters start at the exact sample the host places them**, and automation no longer depends on the host's buffer size; a live sidechain frame loads at the sample where its analysis completes.
- **A sample analysed at another rate than the host plays its noise layer at the right frequencies without gaps**, also a 48 kHz file at a 44.1 kHz host (such projects change).
- **Modulators, the evolution engine and smoothers continue through silence** exactly as at any other buffer size, and the evolution random walk keeps its step size across rates.
- **The first note after activation plays the loaded levels** and a re-activated instance starts like a fresh one.
- **Loading a project or preset while audio runs no longer re-builds analysis state under the audio thread.**
- **The plugin reports its tail to the host**, so offline bounces no longer cut the ring-out.
- **No heap corruption when the sample rate or buffer size changes.**
- **Every exciter drives the modal bank at the same strength at every sample rate** — Impact, Bow and the other exciters hit the physical-model resonators harder or softer the further the host rate was from 44.1 kHz; 44.1 kHz is unchanged.
- **Bow Oversampling from a saved project reaches the bow exciter** — the saved Bow Oversampling setting is now applied to the bow exciters when a project or preset loads.
- **Partials that change frequency keep their level at every sample rate** — a partial that re-rolled its amplitude when its frequency moved did so at a rate-dependent instant, up to 6.3 dB quieter than at 44.1 kHz; it now follows the 44.1 kHz instant and the sidechain's noisy partials match 44.1 kHz.

## [1.1.1] - 2026-12-01

### Fixed

- **Saving a preset from the preset browser left an empty file** *(shared preset browser)* — In hosts that do not let the editor reach the audio side of the plugin (Plugin Buddy, for one), the save wrote a 0-byte preset. The preset is now written by the audio side itself, so it holds exactly what the project would save, in every host.
- **Loading a preset from the browser sent every parameter to the host as an edit** *(shared preset browser)* — A browser load now goes through the same path as opening a project: the host sees one change instead of a flood of edits.
- **A failed save could wipe the preset being overwritten, and a failed load was silent** *(shared preset browser)* — A failed save no longer leaves an empty file or destroys the existing preset; the save dialog stays open and shows the error. A failed load now shows "Load failed: ..." in the browser.
- **39 factory presets played with mis-scaled settings** — Their resonance decay, modulation rates and evolution speeds now play as designed; for example, a 0.15 Hz rate played at 7.13 Hz, and a 0.08 s decay rang for 0.33 s. Strings/Bowed_Cello is one of them.
- **Changing Latency Mode, recalling a memory slot or finishing a sample analysis could cause dropouts** — Each of these allocated memory on the audio thread, which can glitch playback. The analysis for both latency modes is now prepared up front, so switching is instant and sounds exactly as before; the editor's ADSR display after a recall or an analysis updates from the message thread, up to 50 ms later.
- **A saved project did not always reload exactly** — Residual brightness could come back a tiny amount off after a save and reload. It now comes back exactly.

### Changed

- **New state format** — Projects and presets saved with this version use state version 3. Older projects and presets load as before. Innexus 1.1.0 and earlier refuse version 3, so do not open a project saved with 1.1.1 in an older Innexus.
- **An older preset or project without newer settings now loads those settings at their defaults** — Before, the missing settings kept whatever the instance had, so the same preset could sound different depending on what was loaded before it. The editor and the audio now read a saved state the same way and always agree.
- **Presets are limited to 16 MB** *(shared preset browser)* — A preset over the limit is refused on save (no file is written) and on load, with the reason shown in the browser. Projects are not limited. An analysis longer than about 40 minutes of audio can still be saved with the project, but not as a preset.

## [1.1.0] - 2026-11-29

### Added

- **Editor zoom** — A **Zoom** menu in the header, after the title, sets the editor to 100, 125, 150, 175 or 200 %. Innexus remembers the size on this computer, so every new Innexus opens at it; it is not saved with the project or presets. On high-resolution displays it scales on top of the system's own display scaling.

## [1.0.9] - 2026-11-25

### Fixed

- **Reopening the editor on Linux crashed the host, opened it black or drew it without text** *(shared editor)* — The GUI library closes its display connection when the last editor closes but left its drawing state for that connection behind; a later editor could inherit it, and the host aborted or the editor drew without its labels (seen in Carla and Ardour). That state is now cleared before the connection closes. The editor also stayed black after a reopen until its window was moved, because display events already received were not handled until new ones arrived; they are now handled while the editor is open.
- **Clicking outside the expanded envelope editor did nothing, or reached the controls behind it** *(shared editor)* — A click on the dimmed backdrop around the expanded ADSR editor was meant to close it, but never did, and a click that missed the panel's own controls went through to the editor underneath. A backdrop click now closes the expanded editor, and no click passes through it. Its Close button matches the other action buttons.

## [1.0.8] - 2026-11-24

### Fixed

- **Opening the editor crashed Carla on Linux** *(shared editor)* — Carla hands a plugin its event loop only through the editor window, which left the GUI library without one, so opening the editor crashed the host. The editor now takes the event loop from its own window, keeps it working while several instances have their editors open, and lets go of it when the last editor closes. Hosts that worked before are unaffected.

## [1.0.7] - 2026-11-23

### Fixed

- **A preset loaded from the preset browser now loads all of it** — The preset browser read presets with a second, incomplete reader that never reached the sound engine directly: the envelope (ADSR) settings, voice mode, modulator tempo sync, the physical-model, impact, waveguide, bow, body and sympathetic settings, the stored memory slots and their envelopes were left as they were. A browser load now takes the same path as a project reload, so the whole preset is restored, including its stored sample, which is loaded again from its saved location.
- **The modulator Sync switches and note values showed the wrong setting after a project reload** — Reopening a project restored Mod 1 and Mod 2 Sync and Note Value in the sound, but the controls showed their defaults. They now show the restored values.

## [1.0.6] - 2026-11-11

### Fixed

- **A possible crash when a host shut Innexus down with its window still open** — If a host shut down the plugin's controller before closing the editor window, the update banner kept checking for updates, twice a second, through memory that had already been freed, which could crash the host. The update check now stays alive until the window is gone. The Sync switch on the two modulator panels also no longer touches freed memory when the panels are taken down without an open window (as in automated tests).
- **A possible crash when opening the preset browser after a host shut Innexus down with its window still open** — In the same situation, clicking Presets read the preset list through memory that had already been freed, which could crash the host. The preset list now stays alive until the window is gone.
- **The modulators used far more CPU than they should** — With a modulator on, every voice recomputed the pan position of all its partials on every sample, even when no modulator targeted Pan, and evolution rebuilt about 8 KB of scratch data per sample. Two modulators took about 7 % of one CPU core; they now take under 1 %. The sound is identical.
- **Modulator 1 set to Pan did nothing while modulator 2 was on** — Whenever modulator 2 was switched on, whatever it targeted, it replaced the pan positions of every partial with its own, so modulator 1's pan movement was lost. The two modulators' pan movements now add up, as their amplitude and frequency modulations already combined. Patches that use modulator 1 on Pan with modulator 2 on (among the factory presets, Ethereal Soprano) now move in the stereo field as set.
- **Live sidechain analysis could go deaf after one broken sample** — A single NaN or infinite sample on the sidechain input stuck the analysis's DC filter, so live analysis heard nothing from then on until the plugin was reset. Such a sample is now treated as silence, and analysis carries on from the next block.

### Changed

- **Built with VST3 SDK 3.8.1.**

## [1.0.5] - 2026-11-02

### Fixed

- **The AUv3 version ran only on Apple Silicon** — In the macOS installer, the AUv3 app (`Innexus AUv3.app`) and the extension inside it were built for Apple Silicon only, while the VST3 and AU beside them were universal, so on an Intel Mac the AUv3 version did not load. Both are now universal (Apple Silicon and Intel), like the rest of the package.
- **The update check never worked on Linux** — The check could not fetch over https, so the update banner never appeared on Linux. It now fetches through the system's libcurl (`libcurl.so.4`, or `libcurl-gnutls.so.4`), loaded when the check runs; on a system without libcurl the check stays silent, as before.

## [1.0.4] - 2026-10-29

### Added

- **Update check** — When the editor opens, Innexus checks online for a newer version, at most once a day, and shows a banner across the top of the window when one exists. Before, the banner was in place but the check never ran. A Check for Updates button under the preset buttons checks right away.

### Changed

- **Version label** — The version at the bottom of the editor is drawn by the same label every Krate plugin uses, and reads "v1.0.3" instead of "Innexus v1.0.3 | Krate Audio".

### Fixed

- **The plugin bundle reported version 0.8.0** — The bundle's `moduleinfo.json` (and, on macOS, the version Finder shows for the bundle) carried the shared build's version 0.8.0 instead of the plugin's own. It now matches the version shown in the editor. Hosts never used this value for anything audible; it matters for tools that list installed plugins.

## [1.0.3] - 2026-10-09

### Fixed

- **The partial display and envelope readout stayed empty on macOS in some hosts** — In the AU version, and in VST3 hosts that leave the processor-to-editor data transfer to the plugin, the editor never received a display frame: the transfer blocks were requested at a size macOS's aligned allocator rejects, so every block came back empty and every frame was dropped without a message. The block size is now rounded up to the required alignment. Hosts that provide their own transfer handler, and Windows and Linux, were never affected; the sound was never affected anywhere.

## [1.0.2] - 2026-07-18

Outcome of a full audit of the Innexus analysis and resynthesis path (work items
WI-1..WI-24 and quality items QS-1..QS-16), plus fixes from external review of PR #262.

### Fixed

- **Bass and low fundamentals were lost during analysis** — The multi-resolution analysis computed a 4096-point long-window spectrum alongside the 1024-point short one, but only the short spectrum ever reached partial tracking. Its 86 Hz bin spacing cannot resolve a low fundamental, so material below that lost its lowest partials entirely — precisely the case the long window exists to cover. Low frequencies now come from the long window and everything above from the short one, following the Serra & Smith SMS multi-resolution scheme (WI-1)
- **A monophonic bass note could be re-pitched to a completely wrong frequency** — The offline analyzer ran a second, sieve-free pass whenever "noisiness" exceeded a threshold, intended to catch a stable lock onto a subharmonic of a chord. But noisiness also rises whenever the analysis window cannot resolve the harmonic spacing, i.e. exactly the low-F0 case, where it says nothing about whether F0 is correct. A 41 Hz tone was detected perfectly (median F0 41.00 Hz, inter-quartile ratio 0.000) and then overridden anyway: every one of its 86 frames was rewritten with a constant 708 Hz. The noisiness trigger is now gated off below the dual-window resolution threshold; polyphony detection above it is unaffected (WI-24)
- **Offline pitch detection did not reach its documented 40 Hz floor** — YIN searches lags to N/2, so a 2048-sample window bottoms out at 43 Hz. The offline analyzer's own comment worked out that 40 Hz needs N ≥ 2205 and then set 2048 anyway, while the live pipeline already used 4096. Both paths now share one window size, and one F0 floor (WI-15)
- **Oscillator state could diverge when detuned** — The Gordon-Smith modified coupled form is stable only for |ε| < 2, but detune was applied as a post-hoc multiplier with no clamp on the product. A high partial detuned upward crossed the bound and the oscillator ran away; the output clamp then hid the divergence while internal state kept growing. The *effective* ε is now clamped at both scalar sites and in the SIMD path, and anti-aliasing rolloff is computed from the detuned frequency (WI-5)
- **Bandwidth-enhanced partials lost energy as bandwidth rose** — The Fitz-Haken/Loris crossfade `√(1-bw) + noise·√(2·bw)` preserves energy only when the noise source has mean-square 0.5. The filtered source's actual power was ~13 dB low. It is now measured once in `prepare()` and scaled (WI-8)
- **Stiff strings lost their upper partials** — The harmonic sieve tested every peak against a rigid `n·f0` template. Real strings stretch as `f_n = n·f0·√(1 + B·n²)` (Fletcher 1964). At f0 = 220 Hz, B = 1e-3 the sieve kept only 6 of 14 partials — everything from n=7 up was rejected as inharmonic and discarded. The template now estimates stiffness from the assigned partials and iteratively re-assigns against the stretched series, converging to B = 1.003e-3 and 14/14 partials. Near-harmonic sources are bit-identical to the previous behaviour (WI-13)
- **Crash on dense spectra** — The frame-to-frame matcher indexed a fixed 128×128 cost matrix with a peak count bounded only by the bin count (up to 2048 at a 4096-point FFT), writing far past the end of the array. A 60-harmonic tone through a real analysis window reproduces it as a hard crash. The peak list is now pruned to the matcher's capacity, keeping the strongest peaks (WI-23)
- **A fundamental just above the short-window floor was rejected as inharmonic** — Measured with real spectra at 1024/44.1k, 90 Hz lost its fundamental. The dual-window crossover moved to 4 short bins (~172 Hz) and the two peak scans now partition the spectrum rather than overlapping, so the low band is estimated by the window that can resolve it (WI-12)
- **Envelope detection depended on input gain** — Sustain/release analysis worked on absolute magnitudes while only the attack search was normalised, so the same file at 0.1×, 1× and 10× gave attacks of 34.8 vs 58 ms. The contour is now normalised up front, making every downstream threshold relative (WI-2)
- **The modulator target selector had no effect** — `HarmonicModulator` applied its output to amplitude, frequency *and* pan regardless of the configured target (WI-10)
- **The waveguide resonator model was unreachable** — Resonance type is a 2-option parameter but was denormalized as `round(norm * 2.0f)`, yielding 0/1/2 and clamping to a nonexistent third option (WI-7)
- **Preset/session state did not round-trip** — The controller never read the two Sympathetic Resonance floats the processor writes, so every field after them — including the instance-ID trailer — was decoded from the wrong stream offset (WI-4)
- **Use-after-free on editor teardown** — ADSR playback state reached the controller as raw pointers to processor-owned atomics and was dereferenced from the UI thread; also invalid whenever a host runs the controller out-of-process. The values now travel as copied scalars on the existing display block (WI-9)
- **A voice could hang forever in release** — Automating ADSR amount to 0 mid-release stranded the voice, because the release path only advanced while the envelope was flagged active (QS-14)
- **Mono output could defeat the safety limiter** — The mono bus limited left and right separately and then summed them, letting two sub-1.0 samples reach ~2.0. It now sums first and limits once (QS-16)
- **Non-finite samples could escape the limiter** — Inf/NaN now map to 0 via an exponent bit test, which stays reliable under `-ffast-math` where `std::isnan` does not (WI-17)
- **Denormal flushing never reached the audio thread** — FTZ/DAZ were enabled in `setupProcessing()`, but MXCSR is per-thread state: hosts call `setupProcessing()` on the main thread while `process()` runs on a dedicated audio thread (some rotate plugins across a render thread pool). The flags were set on a thread that runs no DSP, leaving long exponential tails — ADSR release, residual overlap-add, sympathetic resonance — exposed to denormal traps costing hundreds of cycles per operation. Denormal control is now a scoped RAII guard at the top of `process()`, which also restores the host's floating-point environment on exit rather than leaving FTZ/DAZ set on a shared render thread

### Performance

- **Pan and detune tables no longer rebuild at audio rate** — Both setters are documented as per-frame but are driven from per-sample smoothers, rebuilding a 96-entry table per voice per sample (cos+sin for pan, `std::pow` for detune, plus an anti-aliasing recompute). They now cache and restore. Measured over 200k samples with 64 partials: **1464 ns/sample → 58 ns/sample, a 25× reduction**, roughly 6.5% of a core reclaimed per voice at 44.1 kHz (WI-20)
- **Evolution/blend frames rebuild per analysis hop, not per audio block** — residual `loadFrame()` ran 5130 times per 5120 samples; now 20, **a 256× reduction**, with no change to the interpolated output (WI-6)
- **No more reallocation on the audio thread** — `ResidualSynthesizer::prepare()` ran on every sample load, reallocating FFT and overlap buffers under the real-time constraint. It now prepares only when the buffer geometry actually differs (WI-3)
- **Bounded fade-out tail scan** — the fade-out loop scanned all 96 partial slots per sample per voice, including slots silent since reset; it now stops at the high-water mark (WI-22)

### Changed

- **Partial crossfades pair partials by identity** — Frame crossfades now match partials by harmonic index (falling back to nearest frequency within 3%) rather than by array position, so a partial fades against itself instead of against whatever happened to occupy the same slot (QS-1)
- **Oscillator bank hardens its own bandwidth input** — Per-partial bandwidth is normalised to a finite `[0, 1]` at ingestion rather than relying on a downstream gate to neutralise non-finite values; `std::clamp` passes NaN through unchanged, since both of its comparisons are false for NaN (QS-8, extended after review of PR #262)
- **Dual-window peak merge is frequency-ascending** — the long-window (low band) peaks are appended before the short-window ones, so the merged list is ordered by frequency. No behavioural change: every downstream stage is order-independent (PR #262 review)
- **Higher-precision phase accumulation** — modulator and evolution phase accumulators are now `double`, narrowing once at the point of use (QS-12)
- **Numerically conditioned envelope slope fit** — the rolling least-squares slope accumulated sums over the absolute frame index without re-centring, so past roughly frame 40000 its denominator was a difference of two large nearly-equal floats. It now uses the exact closed form over the window, removing four running sums and a circular buffer. No behavioural difference was reproducible; recorded as conditioning, not a bug fix (WI-19). The reverse Welford update is also clamped against a slightly negative variance from rounding (QS-11)
- **Documentation corrections where code and comments had drifted** — multi-pitch cancellation is a flat 85% subtraction, not Klapuri spectral-smoothness interpolation; the subharmonic validator's *scoring* is Hermes-style but its *search* covers only four candidate ratios; `kBaseDecayTimeSec` is a 1/e time constant, not a decay time (QS-3, QS-4, QS-7)

### Known issues

- Multi-pitch **detection** separates polyphonic from monophonic material reliably, but the **frequencies** it reports are not trustworthy — a consequence of the flat-85% cancellation noted above. Analysis of chordal material is documented in `docs/polyphonic-f0-design-notes-2026-07.md` as input to a future spec

## [1.0.1] - 2026-04-08

### Fixed

- **Output noise from soft limiter** — The unconditional tanh limiter was adding ~10 dB of intermodulation noise between harmonics at normal signal levels (SNR dropped from 47 to 37 dB). Replaced with a knee-based soft clipper that is transparent below 0.85 and only engages near clipping. Clean harmonic input now produces 47+ dB SNR
- **Click artifacts during parameter sweeps** — The adaptive normalization gain changed abruptly each frame, causing correlated amplitude steps across all partials. Added one-pole smoothing on the normalization gain factor to eliminate audible clicks during modulator depth and other parameter sweeps
- **Bass pitch detection (41 Hz) failing** — YIN window size of 2048 gave max lag W=1024, which is shorter than the period of 41 Hz (1075 samples). Increased high-precision YIN window to 4096 (W=2048). Also fixed subharmonic validator using short FFT spectrum (43 Hz/bin) for low-frequency validation where it can't resolve the fundamental, and prevented the auto-mode multi-pitch detector from overriding confident time-domain estimates when the short spectrum lacks resolution

## [1.0.0] - 2026-03-25

### Added

- **Physical Modelling Layer** — Complete 6-phase physical modelling synthesis pipeline, transforming Innexus from a pure additive resynthesizer into a hybrid instrument with physically-inspired sound shaping
- **Modal Resonator Bank** (Phase 1, Spec 127) — Parallel bank of up to 96 tuned coupled-form resonators driven by analyzed partial frequencies; Chaigne-Lambourg frequency-dependent damping; Gordon-Smith topology for amplitude stability; controls for Decay, Brightness, Stretch (inharmonicity), and Scatter
- **Impact Exciter** (Phase 2, Spec 128) — Mallet/pluck excitation model with Hardness, Mass, Brightness, and Position controls; velocity-sensitive triggering; mallet choke envelope on retrigger for realistic damping behavior
- **Waveguide String Resonance** (Phase 3, Spec 129) — Digital waveguide with fractional delay, 4-stage dispersion allpass cascade, frequency-dependent loss filter, and soft clipper; crossfade between Modal and Waveguide resonator types with energy-aware gain matching
- **Bow Model Exciter** (Phase 4, Spec 130) — Continuous bow-string friction model with Pressure, Speed, and Position controls; optional 2x oversampling; ADSR-aware bow force scaling; bowed-mode coupling for modal resonator
- **Body Resonance** (Phase 5, Spec 131) — Hybrid modal bank (8 biquads for low frequencies) + Hadamard FDN (4 delay lines for high frequencies) body coloring; 3 physically-informed presets (Small/violin, Medium/guitar, Large/cello) with continuous Size interpolation; Wood-to-Metal material crossfade; radiation HPF
- **Sympathetic Resonance** (Phase 6, Spec 132) — Global pool of 64 driven second-order resonators tuned to the union of all active voices' low-order partials; SIMD-accelerated via Google Highway; frequency-dependent Q; anti-mud HPF; voice merge/orphan lifecycle with -96 dB reclaim threshold
- **Physical Model Mix** — Continuous 0-100% crossfade between additive (harmonic + residual) and physical model output; at 0% the signal path is bit-exact with pre-physical-modelling behavior
- **Parameter display formatting** — All knobs now show human-readable values with proper units (dB, ms, Hz, %, Small/Medium/Large, Wood/Metal) instead of raw 0.0-1.0 normalized values

### Fixed

- **Sympathetic resonance gain staging** — Resonators were amplifying signal by ~5000x due to uncompensated digital resonator peak gain; fixed with exact peak magnitude normalization per resonator and coupling range reduced to [-46, -26] dB per Lehtonen et al. (2007) piano sympathetic model research
- **Modal resonator transient response** — Leaky-integrator (1-R) normalization was attenuating excitation by ~84 dB, making the physical model completely inaudible; removed normalization since the coupled-form oscillator's amplitude is naturally bounded by the decay radius
- **ADSR envelope not resetting on note-on** — Stale envelope output from previous notes (or from being unprocessed while ADSR Amount was 0) caused the attack to start mid-way instead of from zero; now resets for non-retrigger notes
- **Unused `isMonoMode` function** removed (C4505 warning)
- **MSVC C4324 alignment warning** suppressed on `ModalResonatorBank` (intentional SIMD alignment)

## [0.10.0] - 2026-03-20

### Added

- **MPE polyphonic expression** — Full MIDI Polyphonic Expression support with per-note pitch bend, slide (brightness), pressure (volume), and pan; works with MPE controllers like Roli Seaboard, Linnstrument, and Osmose
- **Voice Mode parameter** (ID 730) — Mono / 4 Voices / 8 Voices; backward compatible (existing presets default to Mono); UI dropdown in the oscillator section
- **Polyphonic voice pool** — Up to 8 simultaneous voices with `VoiceAllocator` integration (Oldest allocation, Hard stealing); 1/sqrt(N) gain compensation prevents clipping when stacking voices
- **NoteExpression controller declaration** — Hosts discover 4 expression types (Tuning, Volume, Pan, Brightness) via `INoteExpressionController`; physical UI mapping via `INoteExpressionPhysicalUIMapping` (X→Tuning, Y→Brightness, Pressure→Volume)
- **Per-voice expression rendering** — Tuning offsets applied to pitch calculation (±120 semitones), volume as per-voice gain multiplier (0–4x), constant-power pan law, brightness controls harmonic/residual balance per voice
- **SIMD-accelerated oscillator bank** — Google Highway vectorized MCF oscillator processing across partials (4-wide SSE / 8-wide AVX2); amplitude smoothing, MCF advance, and stereo pan accumulation in SIMD; ~35% throughput improvement on the hot path

### Changed

- **Per-voice state extracted to `InnexusVoice` struct** — All voice-specific state (oscillator bank, residual synth, ADSR, frame tracking, release envelope, anti-click crossfade, confidence-gated freeze, spectral decay) moved from flat Processor members into a dedicated struct for clean polyphonic management
- **MIDI dispatcher extended** — `midi_event_dispatcher.h` now supports `noteId`-aware callbacks and `kNoteExpressionValueEvent` dispatch via C++20 concepts; backward compatible with existing handlers
- **Global frame broadcast** — Frame computation pipeline (morph, blend, filter, evolution, modulators, physics) computes once per block, then `broadcastFrameToVoices()` distributes to all active voices at their individual pitches

### Fixed

- **Data exchange pipeline tests** — Tests were processing fewer blocks than the 30Hz throttle interval required; increased block count from 5 to 15 to reliably trigger display data delivery
- **Display not working in some DAWs** — Harmonic display, confidence indicator, evolution position, and modulator activity views now work in DAWs that don't implement `IConnectionPoint::connect()` (e.g. Ableton, Reason) via SharedDisplayBridge fallback with automatic detection

## [0.9.9] - 2026-03-19

### Added

- **Polyphonic analysis pipeline** — Innexus can now analyze and resynthesize polyphonic content (chords, multi-note passages); detects up to 8 simultaneous fundamental frequencies using harmonic salience summation with iterative spectral envelope cancellation (Klapuri-style)
- **Hungarian algorithm partial matching** — Replaced greedy nearest-neighbor peak-to-track matching with globally optimal Hungarian algorithm assignment; dramatically improves tracking through crossing partials, vibrato, and pitch bends
- **Linear prediction for frequency continuation** — 4-frame frequency history per partial with linear/quadratic extrapolation; predicts next frequency for more robust tracking through modulation and complex signals
- **Multi-source harmonic sieve** — Assigns spectral peaks to detected F0 sources using frequency error weighted by amplitude consistency with each source's spectral envelope; unmatched peaks tracked as inharmonic partials
- **Adaptive mono/poly mode switching** — Three analysis modes: Mono (YIN only), Poly (always multi-pitch), Auto (switches based on YIN confidence ≤ 0.6); 4-frame amplitude crossfade on mode transitions
- **Per-partial bandwidth estimation** — Estimates tonal-vs-noisy character from spectral peak curvature; narrow peaks → low bandwidth (tonal), wide peaks → high bandwidth (noisy)
- **Bandwidth-enhanced synthesis (Loris model)** — Per-partial amplitude modulation: `am = sqrt(1-bw) + noise*sqrt(2*bw)`; replaces global noisiness with per-partial noisiness in both mono and stereo output paths
- **Source-aware resynthesis** — `loadPolyphonicFrame()` and `setSourcePitch()` enable independent pitch control per detected voice; e.g., shift one chord note while keeping others stable
- **kAnalysisModeId parameter** (ID 502) — StringListParameter: Mono / Poly / Auto (default Auto)
- **Multi-voice polyphonic F0 display** — ConfidenceIndicatorView now shows all detected voices (up to 8) with individual confidence bars, note names, and amplitude-scaled text brightness; includes a mode badge (MONO/POLY/AUTO>M/AUTO>P) with color-coded background; falls back to original single-voice layout when in mono mode; fieldset renamed from "F0 Confidence" to "Pitch Detection"

### Changed

- **Partial struct extended** — Added `sourceId` (which F0 a partial belongs to) and `bandwidth` (per-partial noisiness 0–1) fields; backward compatible with existing consumers
- **HarmonicModelBuilder smooths bandwidth** — One-pole filter on per-partial bandwidth for frame-to-frame stability

## [0.9.8] - 2026-03-18

### Fixed

- **Visualizer blank in most hosts** — Display data was being sent every `process()` call (600+/sec at small buffer sizes) into a 2-slot queue, causing overflow in hosts using the IMessage fallback path (all hosts except Cubase); throttled sends to ~30Hz matching the UI timer cadence and increased queue depth from 2 to 8 blocks

## [0.9.7] - 2026-03-18

### Changed

- **Display data pipeline migrated to VST3 DataExchange API** — Replaced raw `IMessage`-based display data transfer from `process()` with the SDK's `DataExchangeHandler`/`DataExchangeReceiverHandler` pattern; fixes harmonic display not updating in hosts like Reason that don't reliably deliver `IMessage` from the audio thread; eliminates `allocateMessage()` calls on the real-time audio thread; automatically falls back to IMessage transport for hosts that don't support the native `IDataExchangeHandler` API

### Fixed

- **Harmonic display not clearing after audio stops** — Added controller-side staleness detection: after ~90ms with no new display frames, the cached display data is zeroed and all visualization views are cleared; prevents stale partial data from being shown indefinitely when the host stops calling `process()`
- **Timbral Blend hard switch at midpoint** — `lerpHarmonicFrame` now interpolates frequency, inharmonic deviation, and stability continuously across the full morph range instead of hard-switching at `t=0.5`; eliminates the audible discontinuity when sweeping the Timbral Blend knob past the halfway point; phase continuity is maintained by the oscillator bank's MCF recurrence

## [0.9.6] - 2026-03-13

### Added

- **Modulator tempo sync** — Dual-mode Rate controls for Mod1/Mod2: free-running Hz and tempo-synced note values (21 entries from 1/64T to 4/1D); synced mode is the default (1/8 note); processor reads host tempo and converts note values to Hz via `bpm / (60 * beats)`
- **Sync toggle button** — Visible ToggleButton ("sync") below each Rate knob for switching between free and synced modes; uses `CControl::registerControlListener()` sub-listener pattern to observe value changes alongside VST3Editor's main listener
- **4 new parameters** — `kMod1RateSyncId` (617), `kMod1NoteValueId` (618), `kMod2RateSyncId` (627), `kMod2NoteValueId` (628); RateSync is bool (default synced), NoteValue is StringListParameter with 21 entries (default index 10 = 1/8)
- **State persistence** — New parameters saved/loaded with backward-compatible fallback (old presets default to synced mode, 1/8 note)

### Fixed

- **ADSR display drag feedback loop** — Prevented parameter setter re-entry during drag operations that caused value oscillation

## [0.9.5] - 2026-03-10

### Added

- **Configurable partial count** — User-facing option list (48 / 64 / 80 / 96) controlling how many partials the resynthesis engine processes; higher counts capture more spectral content for low-pitched sources at the cost of CPU; arrays always sized to 96 (new ceiling), parameter controls the runtime cap
- **kPartialCountId parameter** (ID 250) — StringListParameter with 4 discrete steps; normalized mapping: 0→48, 1/3→64, 2/3→80, 1→96; default 48

### Changed

- **kMaxPartials bumped from 48 to 96** — All fixed-size partial arrays (HarmonicFrame, HarmonicOscillatorBank, PartialTracker, HarmonicSnapshot, display data, modulator ranges) now accommodate up to 96 partials
- **Harmonic display adaptive bar count** — Display renders bars based on active partial count rather than fixed 48
- **Modulator range extended** — Harmonic modulator partial range end updated from 48 to 96
- **State version flattened** — Pre-release cleanup: collapsed v1–v10 versioned state format into a single flat v1 format; removed all backward-compatibility branches from setState/getState/setComponentState/preset loading; preset generator updated to match
- **Factory presets regenerated** — All 35 factory presets regenerated with new flat v1 format and 96-partial arrays

## [0.9.4] - 2026-03-09

### Added

- **ADSR envelope detection** — Auto-detects attack, decay, sustain, and release envelope from loaded samples using O(1) rolling least-squares steady-state detection; populates 9 user-editable parameters (Attack, Decay, Sustain, Release, Amount, TimeScale, Attack/Decay/Release Curve)
- **ADSRDisplay visualization** — Custom VSTGUI view showing the detected/edited ADSR envelope shape with real-time playback dot tracking the current envelope stage and output level at ~30 fps
- **Sustain frame looping** — Frame playback loops within the detected steady-state region while ADSR is in Sustain stage, enabling indefinite sustain when holding a key; on note-off, linear playback resumes through release frames
- **Per-slot ADSR storage** — All 9 ADSR parameters stored per memory slot with geometric mean interpolation for time parameters during evolution/morph and linear interpolation for level/curve parameters
- **ADSR Amount auto-enable** — Detection automatically sets Amount to 1.0 so the detected envelope is applied immediately; Amount=0.0 provides bit-exact bypass
- **State version 9** — Persists 9 global ADSR parameters and 9 per-slot ADSR values (72 floats) with backward compatibility for v1–v8 presets

### Fixed

- **ADSR release replaces old release envelope** — When ADSR Amount > 0, the old FR-049 exponential release is skipped; ADSR release handles the full fade-out, preventing premature note cutoff and click artifacts at note end
- **ADSRDisplay updates on all sources** — Display now updates correctly on sample load (DetectedADSR message), memory slot recall (RecalledADSR message), and manual knob changes (setParamNormalized override)

## [0.9.3] - 2026-03-07

### Added

- **Preset browser** — Browse and load factory presets via shared `PresetBrowserView` overlay with tabbed categories and search; buttons placed side-by-side in new Presets fieldset container next to Detune
- **Preset save dialog** — Save user presets via shared `SavePresetDialogView` with name input and category selection
- **35 factory presets** — Organized by input signal type across 7 categories: Voice (5), Strings (5), Keys (5), Brass and Winds (5), Drums and Perc (5), Pads and Drones (5), Found Sound (5)
- **Preset generator tool** — `tools/innexus_preset_generator.cpp` generates `.vstpreset` files matching the v8 state format; `generate_innexus_presets` CMake target
- **Full v8 state loading** — `loadComponentStateWithNotify()` parses the complete binary state format (v1–v8), skipping sample path/residual frames/memory slots, and applies all parameters via `beginEdit/performEdit/endEdit` for proper host notification

## [0.9.2] - 2026-03-07

### Fixed

- **Entropy volume drop** — Opening the Entropy knob caused immediate volume loss on steady-state harmonics (~27% at 0.3, ~46% at 0.5); entropy decay was applied to all partial amplitude every frame, even partials actively reinforced by input; now only decays the excess agent amplitude above input, preserving reinforced partials while still decaying ghost partials that lose input backing

## [0.9.1] - 2026-03-07

### Added

- **Drag-and-drop sample loading** — Drag `.wav`, `.aiff`, or `.aif` files directly onto the plugin window to load them; uses VSTGUI's cross-platform `IDropTarget` mechanism with a transparent full-window overlay that passes through all mouse events
- **Drop feedback overlay** — Visual feedback during drag: cyan border + "Drop to load sample" for supported files, red border + "Unsupported format" for invalid files; overlay is invisible when not dragging

## [0.9.0] - 2026-03-06

### Added

- **Analysis Feedback Loop** — Self-evolving timbral system that feeds the synth's output back into its own analysis pipeline, creating emergent harmonic behavior
- **Feedback Amount parameter** (ID 710) — Controls the mix ratio of synth output into the analysis input (0.0–1.0, default 0.0); at 0.0 the signal flow is bit-identical to pre-feedback behavior (SC-001); at higher values, harmonics self-reinforce creating resonant attractor states
- **Feedback Decay parameter** (ID 711) — Per-block exponential entropy leak in the feedback buffer (0.0–1.0, default 0.2); formula `exp(-decay * blockSize / sampleRate)` provides time-consistent decay independent of block size and sample rate
- **Soft limiter** — Per-sample `tanh(fb * amount * 2.0) * 0.5` bounds feedback signal to [-0.5, +0.5] before mixing with sidechain input
- **5-layer safety stack** — Soft limiter (new) + energy budget normalization (existing) + hard output clamp at 2.0f (existing) + confidence gate auto-freeze (existing) + feedback decay (new); guarantees bounded output under all parameter combinations
- **Freeze interaction** — Feedback path automatically bypassed when freeze is engaged (FR-015); feedback buffer cleared to zeros on freeze disengage to prevent stale audio contamination (FR-016)
- **Sample mode bypass** — Feedback is gated to sidechain mode only; in sample mode, FeedbackAmount has no effect (FR-014)
- **State version 8** — Persists both feedback parameters with backward compatibility for v1–v7 presets (defaults to FeedbackAmount=0.0, FeedbackDecay=0.2 on older state load)

### Performance

- Feedback=0.0: bit-identical output, no regression (SC-001)
- Feedback=1.0 with silent input: converges, no interval exceeds t=0 RMS by >3dB over 10s (SC-002)
- Decay=1.0: reaches -60dBFS silence within 10 seconds; decay=0.5: within 60 seconds (SC-003)
- Output never exceeds kOutputClamp (2.0f) under any parameter combination (SC-004)
- Freeze bypass verified within same process() call (SC-005)
- Feedback buffer zeroed on freeze disengage (SC-006)
- Sample mode: bit-identical regardless of FeedbackAmount (SC-007)
- CPU overhead: <1% additional over baseline (SC-008)

## [0.8.0] - 2026-03-06

### Added

- **Harmonic Physics** — Physics-based harmonic processing system making the harmonic model behave like a physical vibrating body rather than independent sine waves
- **Warmth** (FR-001–FR-005) — Soft saturation via `tanh(drive * amp) / tanh(drive)` that compresses dominant partials and relatively boosts quiet ones; drive scales exponentially with parameter; output RMS guaranteed ≤ input RMS via energy normalization; bit-exact bypass at 0.0
- **Harmonic Coupling** (FR-006–FR-011) — Nearest-neighbor energy sharing between harmonics creating spectral viscosity; sum-of-squares energy conservation within 0.001%; safe boundary handling; only amplitudes modified (frequencies/phases untouched); bit-exact bypass at 0.0
- **Harmonic Dynamics Agent System** (FR-012–FR-019) — Per-partial stateful processing with `AgentState` (amplitude, velocity, persistence, energyShare arrays); stability controls inertia weighted by persistence; entropy controls natural decay rate; persistence grows for stable partials and decays for dramatic changes; energy budget normalization prevents runaway; first-frame initialization avoids ramp-from-zero artifacts; bit-exact bypass at stability=0, entropy=0
- **HarmonicPhysics class** — Unified header-only class (`plugins/innexus/src/dsp/harmonic_physics.h`) with processing chain: Coupling → Warmth → Dynamics; called before every `oscillatorBank_.loadFrame()` site (7 call sites)
- **4 new parameters** (IDs 700–703) — Warmth, Coupling, Stability, Entropy; all range [0.0, 1.0], default 0.0, 5ms one-pole smoothing
- **State version 7** — Persists all 4 harmonic physics parameters with backward compatibility for v1–v6 presets (defaults to 0.0 on older state load)

### Performance

- Combined CPU overhead: 0.011% of one core at 48kHz/512-hop with 48 partials (SC-006, budget: <0.5%)
- Bypass bit-exact at all param=0.0 (SC-001)
- Energy conservation within 0.001% for coupling (SC-002)
- Peak-to-average ratio reduction ≥50% for warmth (SC-003)
- Stability inertia <5% change on sudden input shift (SC-004)
- Entropy decay to <1% within 10 frames (SC-005)
- Pluginval passes at strictness level 5 (SC-008)

## [0.7.0] - 2026-03-06

### Added

- **M7: Plugin UI** — Full VSTGUI interface with custom views, display data pipeline, and modulator sub-controllers
- **HarmonicDisplayView** — Real-time harmonic spectrum visualization showing per-partial amplitudes as vertical bars
- **ConfidenceIndicatorView** — F0 confidence meter with color-coded thresholds (green/yellow/red)
- **MemorySlotStatusView** — 8-slot grid showing occupied/empty/selected state for harmonic memory
- **EvolutionPositionView** — Visual indicator of evolution engine's current interpolation position across memory slots
- **ModulatorActivityView** — Per-modulator activity display showing LFO phase and depth
- **ModulatorSubController** — VSTGUI sub-controller enabling per-modulator template instantiation with tag remapping
- **DisplayData pipeline** (FR-048, FR-049) — Timer-driven IMessage updates from processor to controller at ~30 Hz for real-time UI feedback
- **Sample Load button** — Custom CView-based file selector (WAV/AIFF) following cross-platform OutlineButton pattern; replaces broken CTextButton approach
- **Sample filename display** — Shows loaded sample name in the UI, persisted across editor open/close

### Fixed

- **Sample Load button crash** — CTextButton with unregistered control-tag (998) caused heap corruption via VSTGUI's ParameterChangeListener system; replaced with tag-free custom CView
- **Residual synthesizer output level** — Residual noise was ~600,000x louder than harmonic oscillator, drowning out pitched content; two issues fixed:
  - Spectral envelope (band energies) were raw FFT magnitudes used as amplitude multipliers; now normalized to unit RMS for shape-only control
  - `totalEnergy` was at FFT-domain scale; now divided by `fftSize` to convert to time-domain amplitude via Parseval's theorem
- **Residual analyzer harmonic subtraction** — L2-normalized partial amplitudes scaled by `globalAmplitude` (RMS) for better time-domain amplitude matching during harmonic subtraction

### Added (Tests)

- **E2E sample load tests** — 5 end-to-end tests verifying the full WAV file -> SampleAnalyzer -> Processor -> pitched audio pipeline:
  - SampleAnalyzer extracts f0 from sine WAV
  - Resynthesized output matches MIDI note pitch
  - Different MIDI notes produce different pitches (tuning verification)
  - Multi-harmonic WAV preserves harmonic structure
  - Output is tonal, not noise (spectral peak dominance)
- Goertzel frequency detection and minimal WAV file writer test helpers

## [0.6.0] - 2026-03-06

### Added

- **M6: Creative Extensions** — Five new creative features building on the M1–M5 harmonic analysis/synthesis foundation
- **Cross-Synthesis Timbral Blend** (FR-001–FR-005) — Continuous 0.0–1.0 blend between a pure harmonic series (1/n rolloff, L2-normalized) and the analyzed source model; enables carrier-modulator performance with real-time source switching and click-free crossfade
- **Stereo Partial Spread** (FR-006–FR-013) — Per-partial stereo distribution with odd partials panning left, even partials right; constant-power pan law; fundamental at 25% reduced spread; residual center-panned; mono output bus support
- **Detune Spread** (FR-030–FR-032) — Per-partial frequency offset scaling with harmonic number for chorus-like richness; odd partials detune positive, even negative; fundamental excluded (<1 cent deviation)
- **Evolution Engine** (FR-014–FR-023) — Autonomous timbral drift through occupied memory slot waypoints with Cycle, PingPong, and Random Walk modes; global phase (not per-note); manual morph offset coexistence clamped to [0,1]; smoothed speed/depth
- **Harmonic Modulators** (FR-024–FR-029, FR-033) — Two independent LFO-driven per-partial modulators with 5 waveforms (Sine, Triangle, Square, Saw, Random S&H); targets amplitude (multiplicative unipolar), frequency (additive cents), or pan (offset bipolar); configurable partial range; overlapping ranges multiply amplitude / add frequency and pan; free-running phase initialized at prepare(), never reset on MIDI
- **Multi-Source Blending** (FR-034–FR-042) — Normalized weighted sum across up to 8 memory slots plus 1 live source; empty slots contribute zero; all-zero weights produce silence; blend overrides both normal recall/freeze and evolution when enabled
- **`processStereo()` API** (KrateDSP Layer 2) — New stereo output method on `HarmonicOscillatorBank` alongside existing mono `process()`; adds `setStereoSpread()`, `setDetuneSpread()`, `applyPanOffsets()`, `applyExternalFrequencyMultipliers()`
- **EvolutionEngine** (plugin-local DSP) — `plugins/innexus/src/dsp/evolution_engine.h`; uses `lerpHarmonicFrame`/`lerpResidualFrame` for interpolation; Xorshift32 RNG for Random Walk
- **HarmonicModulator** (plugin-local DSP) — `plugins/innexus/src/dsp/harmonic_modulator.h`; formula-based LFO (no wavetable, no heap); Xorshift32 for S&H
- **HarmonicBlender** (plugin-local DSP) — `plugins/innexus/src/dsp/harmonic_blender.h`; weight normalization per R-006
- **31 new parameters** (IDs 600–649) — Timbral Blend, Stereo Spread, Detune Spread, Evolution (enable/speed/depth/mode), Mod 1 & 2 (enable/waveform/rate/depth/range/target), Blend (enable/8 slot weights/live weight)
- **State version 6** — Persists all 31 M6 parameters with backward compatibility for v1–v5 presets (M6 params initialize to spec defaults on older state load)
- **Pipeline order** (FR-049) — Blend/cross-synthesis → Evolution → Harmonic Filter → Modulators → Oscillator bank

### Performance

- Stereo spread=0: bit-identical L/R output (SC-010)
- Stereo spread=1.0: inter-channel decorrelation >0.8 (SC-002)
- Timbral blend=1.0: correlation with source >0.95 (SC-001)
- Evolution: spectral centroid std deviation 214 Hz over 10s (SC-003, threshold >100 Hz)
- Modulator depth: within ±5% of configured value at 2 Hz (SC-004)
- Detune spread: fundamental pitch deviation <1 cent (SC-005)
- Blended centroid: within ±10% of arithmetic mean of sources (SC-006)
- Parameter sweeps: no discontinuities above -80 dBFS (SC-007)
- CPU overhead: <1% additional for all M6 features combined (SC-008)
- State round-trip: 1e-6 tolerance (SC-009)
- Single-source blend identical to direct recall (SC-011)

## [0.5.0] - 2026-03-05

### Added

- **M5: Harmonic Memory** — Snapshot capture & recall system with 8 memory slots for storing and recalling harmonic timbres via MIDI
- **HarmonicSnapshot** (KrateDSP Layer 2) — Core data structure storing L2-normalized amplitudes, relative frequencies, inharmonic deviations, phases, residual band energies, and metadata (f0, spectral centroid, brightness, global amplitude)
- **Memory Slot parameter** — 8-slot selector (Slot 1–8) for targeting capture and recall operations
- **Memory Capture trigger** — One-shot toggle captures current harmonic state into the selected slot with automatic source detection: post-morph blend (freeze+morph>0), frozen frame (freeze active), live sidechain analysis, sample analysis frame, or empty snapshot (no source)
- **Memory Recall trigger** — One-shot toggle recalls the selected slot's snapshot into the oscillator bank with crossfade to frozen state; automatically engages freeze; click-free transition (SC-001: <-60 dB)
- **Recall-to-freeze integration** — Recalled snapshots are loaded as the frozen frame, enabling immediate morph blending between recalled timbre and live analysis (FR-013, FR-014)
- **State version 5** — Binary persistence of all 8 memory slots with per-slot occupied flags and full snapshot data; backward compatible with v1–v4 presets
- **JSON export/import** — Human-readable snapshot serialization with full validation (field presence, range checks, array lengths); import via IMessage controller→processor pipeline (FR-025, FR-026)
- **Edge case robustness** — Recall from empty slot (no-op), capture with no analysis (stores empty snapshot), rapid capture/recall cycling, slot switching during playback

### Performance

- Recall crossfade: max step <-60 dB relative to RMS (SC-001)
- Capture/recall latency: <1 process block (SC-003)
- JSON round-trip: lossless to float precision (SC-006)
- Memory overhead: <64 KB for 8 slots (SC-005)

## [0.4.0] - 2026-03-05

### Added

- **M4: Musical Control Layer** — Four new expressive parameters for real-time harmonic manipulation (Freeze, Morph, Harmonic Filter, Responsiveness)
- **Harmonic Freeze** — Manual toggle captures current HarmonicFrame and ResidualFrame as a frozen timbral snapshot; oscillator bank plays from frozen state until disengaged; ≤10ms linear crossfade on disengage with no audible click (SC-001: <-60 dB); manual freeze overrides auto-freeze (FR-007); frozen state preserved across analysis source switches (FR-008)
- **Morph Position** — Continuous 0.0–1.0 blend between frozen (State A) and live (State B) harmonic states; per-partial amplitude interpolation, relative frequency interpolation, residual band energy interpolation; handles unequal partial counts by fading missing partials to zero (FR-015); 7ms one-pole smoother for click-free automation (FR-017); no effect without freeze engaged (FR-016)
- **Harmonic Filter Type** — Five timbral sculpting presets applied as per-partial amplitude masks after morph, before oscillator bank: All-Pass (identity), Odd Only, Even Only, Low Harmonics (clamp(8/n,0,1) rolloff), High Harmonics (fundamental attenuated ≥18 dB); does not affect residual (FR-027)
- **Responsiveness** — 0.0–1.0 control forwarded to LiveAnalysisPipeline's HarmonicModelBuilder dual-timescale blend; default 0.5 produces identical behavior to M1/M3 default (SC-008); takes effect within one process block (FR-031); no effect in sample mode (FR-032)
- **HarmonicFrameUtils** (KrateDSP Layer 2) — Four inline DSP utilities: `lerpHarmonicFrame`, `lerpResidualFrame`, `computeHarmonicMask`, `applyHarmonicMask`; real-time safe, header-only, handles unequal partial counts
- **State version 4** — Persists all four M4 parameters (freeze, morph position, filter type, responsiveness) with backward compatibility for v1/v2/v3 presets
- **Edge case robustness** — Freeze with no analysis loaded, morph with zero partials, rapid filter toggling during sustained notes, freeze during confidence-gate recovery, morph with very different F0 values (100 Hz vs 1000 Hz)

### Performance

- M4 processing overhead: negligible (<0.1% CPU at 44.1 kHz, SC-007)
- Morph sweep: max frame-to-frame delta 2.07e-06 dB (SC-003)
- Odd/Even filter attenuation: ∞ dB (exact zero mask, exceeds SC-005/SC-006 -60 dB requirement)

## [0.3.1] - 2026-03-05

### Added

- **Update checker backend** — Async version checking against hosted endpoint with 24h cooldown and state persistence (UI integration pending)

## [0.3.0] - 2026-03-04

### Added

- **M3: Live Sidechain Mode** — Real-time continuous analysis from sidechain audio input, enabling performers to route live audio and play MIDI keys that inherit the live source's timbral character
- **Sidechain audio input bus** — Stereo auxiliary input (kAux), automatically downmixed to mono for analysis
- **Input Source parameter** — Switch between Sample and Sidechain modes with 20ms click-free crossfade
- **Latency Mode parameter** — Low Latency (11.6ms, short STFT only) or High Precision (dual-window STFT, detects fundamentals down to 40 Hz)
- **LiveAnalysisPipeline** — Real-time orchestration of PreProcessing, YIN, STFT, PartialTracker, HarmonicModelBuilder, and SpectralCoringEstimator with zero audio-thread allocations
- **SpectralCoringEstimator** (KrateDSP Layer 2) — Lightweight residual estimation by zeroing harmonic bins and measuring inter-harmonic energy, adding zero additional analysis latency
- **Confidence-gated freeze in sidechain mode** — Reuses existing freeze mechanism; activates within 2 STFT hops of silence, recovers with crossfade when signal returns
- **Residual synthesis in sidechain mode** — Existing controls (Harmonic Level, Residual Level, Brightness, Transient Emphasis) work identically in both sample and sidechain modes
- **State version 3** — Persists Input Source and Latency Mode parameters with backward compatibility for v1/v2 presets
- **Early-out optimizations** — Silent sidechain skip (~95% CPU reduction when idle), residual skip when Residual Level is zero (~10% reduction)

### Performance

- Analysis pipeline: < 5% single-core CPU at 44.1 kHz (SC-003)
- Analysis + synthesis: < 8% single-core CPU at 44.1 kHz (SC-004)
- Analysis latency: 11.6ms hop + < 1ms processing overhead (SC-001)
- Source crossfade: < -60 dB discontinuity (SC-005)

## [0.2.0] - 2026-03-04

### Added

- **M1: Core Playable Instrument** — Complete analysis-synthesis pipeline for harmonic resynthesis of audio samples, playable via MIDI
- **Pre-processing pipeline** — DC offset removal (IIR estimator with first-sample init), 4th-order Butterworth HPF at 30 Hz, noise gate (-60 dB default), transient suppression (10:1 ratio)
- **YIN pitch detector** — FFT-accelerated autocorrelation (O(N log N)), CMNDF with parabolic interpolation, confidence gating (0.3 threshold), 2% frequency hysteresis, hold-previous on low confidence
- **Dual-window STFT analysis** — Long window (4096/hop 2048) for frequency resolution, short window (1024/hop 512) for temporal resolution, both BlackmanHarris
- **Partial tracker** — Spectral peak detection with parabolic interpolation, harmonic sieve (sqrt(n) tolerance), frame-to-frame matching by frequency proximity, birth/death with 4-frame grace period, 48-partial hard cap ranked by energy * stability
- **Harmonic model builder** — L2 amplitude normalization, dual-timescale blending (5ms fast / 100ms slow), 5-frame median filter for impulse rejection, spectral centroid/brightness/noisiness descriptors, global amplitude tracking (10ms smoother)
- **48-oscillator harmonic oscillator bank** — Gordon-Smith MCF (Modified Coupled Form), SoA layout with 32-byte alignment, anti-aliasing soft rolloff near Nyquist, phase-continuous frequency updates, 3ms crossfade on pitch jumps > 1 semitone, per-partial amplitude smoothing (~2ms), configurable inharmonicity (0-100%)
- **Sample loading** — WAV/AIFF support via dr_wav, stereo-to-mono downmix, background analysis thread with atomic pointer swap (lock-free, zero audio-thread allocations)
- **MIDI integration** — Note-on/off with monophonic last-note-priority, velocity scaling (global, not per-partial), pitch bend (+/-12 semitones), exponential release envelope with 20ms anti-click minimum, confidence-gated freeze with 7ms recovery crossfade
- **State persistence** — Versioned binary state saves/restores all parameters and sample file path, triggers re-analysis on session reload
- **Plugin parameters** — Release Time (20-5000ms, exponential mapping), Inharmonicity Amount (0-100%)

### Performance

- Oscillator bank: 0.28% CPU at 44.1 kHz stereo, 48 partials (target: < 0.5%)
- Full plugin: < 5% CPU at 44.1 kHz stereo
- Analysis: ~250ms for 10s mono file (target: < 10s)
- YIN pitch error: 0.0% gross error rate (target: < 2%)

## [0.1.0] - 2026-03-03

### Added

- Initial plugin skeleton — VST3 entry point, processor, controller
