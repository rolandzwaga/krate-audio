# Changelog

All notable changes to Membrum will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [1.1.6] - 2026-12-29

### Fixed

- **The installers hold Membrum's own 20 kits again** *(all platforms)* — The 1.1.5 installers and the Linux archive held the 54 factory presets of Innexus instead. The Windows and macOS installers also remove the wrong presets that 1.1.5 installed; on Linux, delete them by hand from the folder you copied them to.

## [1.1.5] - 2026-12-28

### Fixed

- **With two editor windows open, the kit browser and the pad browser open in the window you clicked** *(shared editor)* — They always opened in the window that was opened last, and once either window was closed they no longer worked in the other one.
- **With two editor windows open, both follow the sound and the settings** — The pad grid, the meters, the voice and CPU readouts, the preset names, the envelopes, the morph section and the controls that dim with the exciter, the body and the noise layer followed in the window that was opened last only.
- **Closing one of two editor windows no longer freezes the other one** — The meters, the pad grid, the envelopes and the dimmed controls stood still in the window that stayed open.
- **Expand opens the large filter envelope in the window you click** — With two editor windows open it always opened in the window that was opened first.
- **A host that changes parameters from a background thread no longer touches the editor from there** — After you closed one of two editor windows, or while the editor was opening, such a change was drawn at once, outside the editor's own thread. It now waits for the next refresh of the editor.
- **An editor window that you open shows the readouts at once** — The line that says a preset could not be loaded was missing in a window that opened while it was shown.
- **Closing the editor in the middle of a drag ends the edit** *(shared editor)* — The host was never told that the change was over.
- **Loading two kits in quick succession no longer clicks** — When the second kit arrived within about 6 ms of the first and had a different master volume, that volume was applied in one jump to the last of the old kit's fade-out.

## [1.1.4] - 2026-12-19

### Fixed

- **The Audio Unit opens on macOS** *(macOS installer)* — The Audio Unit installed by the macOS installer could not be opened: auval reported "OpenAComponent: result: 4" and hosts such as Logic Pro could not load it (user report). The installer shipped the plugin binaries without their execute permission, and the Audio Unit's code signature no longer matched its contents. The installer now ships the plugin exactly as built, and every release opens the installed Audio Unit with auval before it is published. The VST3 was not affected.

## [1.1.3] - 2026-12-14

### Fixed

- **Dropdown lists opened away from their control on Linux when the editor was zoomed** *(shared editor)* — At any zoom above 100 % a list opened at the zoom factor times its position, pushed back only by the window edge: at 150 %, a dropdown in the middle of the editor opened its list at the right edge. The GUI library placed its Linux menus in window pixels where the editor's unzoomed coordinates were expected. Lists now open at their control at every zoom level. Windows and macOS were not affected.

## [1.1.2] - 2026-12-12

### Changed

- **Snare Buzz keeps its level at 88.2 to 192 kHz** — at 44.1 kHz it is about 0.4 dB lower (48 kHz is unchanged).
- **Seven pads of the Unnatural kits are trimmed** so they stay under the bus limiter at 44.1 and 48 kHz.
- **The bus limiter look-ahead is 1 ms at every sample rate.**
- **The String body's strike noise has the same spectrum at every sample rate**, and the String body and the kits that use it are about 0.6 dB quieter at every sample rate, because the level calibration now reads the String burst's true peak (T9.60). World Metal's pad 22 is 0.5 dB lower so its loudest hits stay under the bus limiter.

### Fixed

- **Voice stealing, choke, cross-pad coupling, snare-wire noise, the kit-load fade and voice retirement no longer depend on the host's buffer size** — the Quietest steal choice follows a per-sample level, a voice that finished rings out consistently, and the Experimental FX Kit no longer leaves a faint residue.
- **Parameter automation takes effect at the sample the host places it**, stepped parameters switch exactly, and values pending at a state load are kept.
- **No crash when the host deactivates the main output**, and unsorted event lists from the host are handled in order.
- **String-body drums keep their loop level at every sample rate** — Friction and Clap exciters keep their level, and low-pitched string bodies (below 47 Hz) are fully excited at 192 kHz.
- **No heap corruption when the sample rate or buffer size changes.**
- **String-body drums keep their high-frequency decay at 88.2 to 192 kHz** — the upper partials rang up to 16 % shorter at 192 kHz than at 44.1 kHz, which made the String body sound slightly darker there (44.1 and 48 kHz are unchanged).
- **Noise Burst pads keep their level and brightness at 88.2 to 192 kHz** — the burst and the noise layer play the same sound at 176.4 and 192 kHz as at 96 kHz, and the drum bodies keep the top of their spectrum (7.6 to 16 kHz) at every sample rate as at 48 kHz (the Hi Bongo with a Noise Burst read 4 to 7 % darker above 96 kHz before; 48 kHz is unchanged).
- **The click layer sounds the same at every sample rate** — each hit plays the same click at 44.1 and 88.2 to 192 kHz as at 48 kHz, so the Friction, Noise Burst and coupled kick and tom pads keep their level and tone at high sample rates.
- **A Friction pad hits as hard on its ninth note as on its first** — a voice that had just played a held Friction note struck the next one 20 to 26 dB too quietly.
- **A held Friction note sustains at a steady level from hit to hit** — the held bow's level follows the pad's expected strike instead of one random draw of the click noise: the hit-to-hit spread drops from about 10 dB to about 2.5 dB, and the mean held level over 48 hits moves only +0.27 dB.
- **Snare-wire noise starts the same after the host deactivates and reactivates** — the wire noise no longer carries its running pattern over, so the first snare hits sound as on a freshly loaded kit.

## [1.1.1] - 2026-12-01

### Fixed

- **A kit saved before audio started stored wrong Body Trim values** *(shared preset browser)* — Kit and pad presets are now written by the audio side, so they hold exactly what plays, on every pad.
- **Loading a kit or pad preset sent every parameter to the host as an edit** *(shared preset browser)* — A browser load now goes through the same path as opening a project: the host sees one change.
- **A failed save could wipe the preset being overwritten, and a failed load was silent** *(shared preset browser)* — A failed save no longer leaves an empty file or destroys the existing preset; the save dialog stays open and shows the error. A failed load now shows "Load failed: ..." in the browser.

### Changed

- **Factory kits are stored exactly as Membrum plays them** — No audible change.
- **Presets are limited to 16 MB** *(shared preset browser)* — A preset over the limit is refused on save (no file is written) and on load, with the reason shown in the browser. Projects are not limited.

## [1.1.0] - 2026-11-29

### Added

- **Editor zoom** — Buttons at the top of the selected-pad column, left of the Advanced button, set the editor to 100, 125, 150, 175 or 200 %. Membrum remembers the size on this computer, so every new Membrum opens at it; it is not saved with the project or kits. On high-resolution displays it scales on top of the system's own display scaling.

## [1.0.0] - 2026-11-29

### Added

- **Four new per-pad controls: Body Trim, Kettle, Noise Cloud and Head Coupling** — Body Trim sets a pad's body level in dB after the strike normalisation. Kettle (Body Physics) gives a membrane the longer, kettle-loaded ring of a timpani. Noise Cloud gives hats and cymbals a dense, sample-rate-independent shimmer with no partial above 19 kHz. Head Coupling couples the two heads of a drum. Projects and kits saved with earlier versions load with each pad's Body Trim set to reproduce its old level, and Kettle, Noise Cloud and Head Coupling off. The saved-state format is now version 7 (it was 5); older states load, newer states are refused by older Membrum versions.

### Changed

- **Automation of a pad control now stays on the pad it was recorded on** — The editor's pad controls (Material, Size, Decay, Exciter, Body, the tone shaper, the layers, routing and the rest) edited "the selected pad" through a shared set of parameters, and the host recorded automation on those shared parameters. On playback the lane changed whichever pad was selected at that moment, so a Decay ride drawn on the snare rewrote the kick once you clicked the kick. Turning a pad control now records the change on that pad's own parameter ("Pad 02 Decay", and so on), and the shared selected-pad parameters and Selected Pad are no longer automatable and are hidden from the host's parameter list. Host automation lanes recorded on the shared selected-pad parameters in earlier versions no longer play; re-record them, or draw them on the pad's own parameter. No parameter changed its ID or type.
- **A short MIDI note plays the full drum hit** — A note-off used to close the drum's amplitude envelope and damp its body, so a short note (a step sequencer's default length, a quick finger drum) cut most hits to a fraction of their decay: the default kick rang 0.1 s instead of 1 s. A note-off now releases only a bowed (Friction) pad's bow; every other pad rings its full decay whatever the note length, as a drum does. Releasing a pad in the editor behaves the same way.
- **Tails ring out to their natural end** — A voice used to stop at a fixed level (about -75 dBFS) however loud the pad was, which cut quiet pads' tails short, and a held Mode Inject or bow tail could be cut while it still sounded. A voice now stops once it is 60 dB below its own loudest point, and never while a Mode Inject or bow tail still sounds. Tails are longer, most audibly on quiet pads; voices also stay active longer.
- **All 20 factory kits were re-voiced** — Fixes to the engine (gain staging, strike normalisation, coupling, velocity response) had moved most factory pads away from how they sounded; every kit was retuned towards its earlier level, decay and brightness. Near-duplicate pads were separated (Tabla, Latin Perc, Hand Drums, the Experimental FX Kit hats), pedal hats now differ from closed hats, the 808, 909 and Trap kicks settle at different pitches, and no factory pad drives the output limiter at full velocity. Some pads could not be brought back fully, among them the quietest Feedback pads of Modular West Coast, Chaos Engine and Drone and Sustain.
- **The default kit has a voice for each drum** — Every pad of the default kit used one of a few shared settings, so the hats, cymbals, toms and percussion sounded alike. Each General MIDI pad now has its own settings: open and closed hats differ, the ride and crash differ, and the toms are tuned apart.
- **Harder hits are brighter and louder on every exciter** — The contact noise, noise wash, noise layer, click, clap bursts, pitch-envelope depth, String bow and Friction pressure now follow how hard the pad is struck, so a velocity-127 hit is brighter than a soft one on every factory pad.
- **A held Friction note bows the body** — A held note on a Friction pad now drives a stick-slip bow against the body until note-off; Mode Inject holds its level until note-off as well.
- **Sample rate no longer changes the sound** — Pads now sound the same at 44.1, 48 and 96 kHz: pitch, decay, level, spectrum and the held bow's timing no longer depend on the host's rate.
- **Tone-shaper resonance shapes the timbre, not the level** — Turning up the tone shaper's resonance no longer makes a pad louder; one make-up gain after the filter keeps the level. Its 5 Hz DC blocker is gone, so no pad gets a sub-audio tail.
- **Membrum now reports 1 ms of latency** — The output limiter looks 1 ms ahead, so loud hits no longer reach its ceiling sample by sample. Hosts compensate it (44, 48 or 96 samples at 44.1, 48 or 96 kHz); the aux outputs are delayed to stay aligned with the main output.
- **Per-pad Decay always changes the ring, and Body Damping edits are exact** — The body-damping controls had a hidden "default" value, so writing back the displayed value could change a pad's decay (the default kick 1.27 s -> 0.25 s) and a small nudge could jump it. Every value now means one damping, and Decay scales the ring of every modal pad by at least 2x across its range. Material Morph now also moves the damping.

### Fixed

- **The editor did not follow automation of the selected pad** — Automation, a generic editor or a host undo that changed the selected pad's own parameter changed the sound, but the editor's knob, menu and envelope display kept showing the old value. They now follow it.
- **Projects and kits saved with Membrum 0.9.x or 0.10.x load again** — A DAW project or a kit preset saved with 0.9.0 or 0.9.1 (rejected since 0.10.0) or with 0.10.1 or 0.10.2 (rejected since 0.11.0) was refused and opened as the default kit with no message, and saving the project then overwrote the old kit. Those states and kit presets now load, every stored value in place: the controls those versions did not have yet start where they reproduce the old sound (pitch-envelope knee off, pan centre, noise-layer gain 1, wire coupling 0), a 0.9.x kit's pitch-envelope curve (Exp / Lin) and filter-envelope times are converted so they keep the shape and the milliseconds they had, and FM Ratio, Feedback Amount and Friction Pressure, which 0.9.x and 0.10.x stored but never applied, load at the values those versions played (ratio 1.4, 0, 0). The engine has changed since (gain staging, mode injection, coupling), so such a kit may still sound different. Per-pad automation lanes recorded with 0.9.x or 0.10.x cannot be carried over: those versions numbered pad p's control o as 1000 + 64p + o, and since 0.12.0 it is 1000 + 128p + o, so an old lane now drives a different control or nothing, and the plugin cannot remap a host's lanes; re-record them. The Choke Group parameter changed from a range to a list parameter in 0.12.0 with the same normalized values, so its automation still plays.
- **The macro knobs and Coupling Amount edited pad 1 whatever pad was selected** — Tightness, Brightness, Body Size, Punch, Complexity and the Advanced view's Coupling Amount knob were bound to pad 1's own parameters, so with the snare (or any other pad) selected they rewrote the kick and kept showing the kick's values. They now edit and show the selected pad, like the knobs beside them.
- **Snare Buzz, Tom Resonance and Coupling Amount did little or nothing** — They now make unstruck pads ring in sympathy with the one that was hit.
- **Mode Stretch at 1.0 still stretched some bodies** — At its neutral 1.0 it left Plate, Shell, Bell and NoiseBody partials up to 59 cents sharp; 1.0 is now exact, and below 1.0 it compresses Membrane partials as labelled.
- **Per-pad edits did not reach a ringing voice** — Seven per-pad controls changed only the next hit; they now change a sounding drum, and Level changes are smoothed.
- **Block size and buffer position changed the sound** — Note timing, pitch glides and the auto-release depended on the host's buffer size; notes now start on their exact sample and sound the same at every buffer size.
- **Feedback pads could clip or never stop** — The Feedback exciter's loop stays below the clip rail and below unity gain, and its voice retires.
- **Raising the pitch envelope's Time could drop a pad to 20 Hz** — It no longer does, and the editor shows when Size does not set a pad's pitch.
- **Loading a kit could carry over the previous kit's ringing** — Kit switches fade the old kit out; a hi-hat choke works on a fresh instance without loading a state first.
- **Morph End set on the XY morph pad was lost** — Dragging the pad changed what you heard, but the parameter stayed put, so the value was missing from saved kits and automation. The pad now sets the parameter, and its cursor follows pad selection, automation and preset loads.
- **The editor's readouts and indicators were wrong** — Filter-envelope times, Size and the pitch-envelope controls now read in the units and laws the engine uses (a Decay of 0.5 shows 250 ms, not 1.00 s; Size shows the body's fundamental). The pad grid shows each pad's category, choke group and output bus. Controls dim only where the engine ignores them. Meters no longer miss peaks between screen updates, and fall smoothly.
- **The Max Polyphony slider and the inline kit and pad browsers misbehaved** — Dragging the slider changed nothing (Membrum stayed at 8 voices); it now sets the polyphony and follows automation and loads. The browsers step through presets in order, and a project load no longer shows a stale kit or pad name.
- **Switching between Simple and Advanced view could crash the host** — The toggle button used itself after the view swap had deleted it.
- **A pad's tail could jump between outputs, and pan and coupling were slightly off** — Pan and output bus are now fixed for the life of a note, centre pan is exactly unity, and a panned pad no longer excites coupling more weakly. At sample rates outside 22-192 kHz Membrum played out of tune; it now runs at the host's rate. The top of the cutoff knob bypassed only the lowpass, so a highpass no longer jumps 9.6 dB there.
- **Mode Inject could clip at full amount** — It is now scaled to the body's level (peak -8.6 dBFS at amount 1 instead of 0 dBFS with clipped samples). Pads that use it, mostly on Tabla and the Experimental FX Kit, are quieter, with shorter tails.
- **Reopening the editor on Linux crashed the host, opened it black or drew it without text** *(shared editor)* — The GUI library closes its display connection when the last editor closes but left its drawing state for that connection behind; a later editor could inherit it, and the host aborted or the editor drew without its labels (seen in Carla and Ardour). That state is now cleared before the connection closes. The editor also stayed black after a reopen until its window was moved, because display events already received were not handled until new ones arrived; they are now handled while the editor is open.
- **Opening the editor crashed Carla on Linux** *(shared editor)* — Carla hands a plugin its event loop only through the editor window, which left the GUI library without one, so opening the editor crashed the host. The editor now takes the event loop from its own window, keeps it working while several instances have their editors open, and lets go of it when the last editor closes. Hosts that worked before are unaffected.

## [0.12.5] - 2026-11-23

### Fixed

- **A kit loaded from the browser did not fully replace the previous kit** — Loading a kit from the kit browser ran a separate copy of the kit loader in the editor instead of the one a project reload uses. It skipped the voice and coupling flush, so drums still ringing from the previous kit could carry over as a tonal beep or a ring that did not stop. It also left each pad's noise-layer level and the "default" body damping as they were, and did not update the macros. A browser load now runs the same code as a project reload.
- **A pad preset changed the pad's on/off state and pan, and skipped its noise layer** — Loading a pad preset onto a pad overwrote the pad's enabled state and pan, which a pad preset is meant to leave alone, and did not apply the preset's noise-layer level. Pad presets now load through the sound engine's own pad-preset code: enabled and pan are kept and the noise layer is applied.

## [0.12.4] - 2026-11-11

### Changed

- **Built with VST3 SDK 3.8.1.**

## [0.12.3] - 2026-11-02

### Fixed

- **The AUv3 version ran only on Apple Silicon** — In the macOS installer, the AUv3 app (`Membrum AUv3.app`) and the extension inside it were built for Apple Silicon only, while the VST3 and AU beside them were universal, so on an Intel Mac the AUv3 version did not load. Both are now universal (Apple Silicon and Intel), like the rest of the package.
- **The update check never worked on Linux** — The check could not fetch over https, so the update banner never appeared on Linux. It now fetches through the system's libcurl (`libcurl.so.4`, or `libcurl-gnutls.so.4`), loaded when the check runs; on a system without libcurl the check stays silent, as before.
- **The plugin bundle reported version 0.8.0** — The bundle's `moduleinfo.json` (and, on macOS, the version Finder shows for the bundle) carried the shared build's version 0.8.0 instead of the plugin's own. It now matches the version shown in the editor. Hosts never used this value for anything audible; it matters for tools that list installed plugins.

## [0.12.2] - 2026-10-26

### Added

- **Update check** — When the editor opens, Membrum checks online for a newer version, at
  most once a day, and shows a banner across the top of the window when one exists. A
  Check for Updates button under the meters checks right away.
- **Version in the editor** — The plugin version is shown next to the Check for Updates
  button.

### Changed

- **Preset descriptions in the browser** — The kit and pad preset browsers have a line
  under the preset list that shows the selected preset's description, for presets that
  carry one.

## [0.12.1] - 2026-10-09

### Fixed

- **Meters stayed empty on macOS in some hosts** — In the AU version, and in VST3 hosts
  that leave the processor-to-editor data transfer to the plugin, the editor never
  received a meter block: the transfer blocks were requested at a size macOS's aligned
  allocator rejects, so every block came back empty and every update was dropped
  without a message. The block size is now rounded up to the required alignment. Hosts
  that provide their own transfer handler, and Windows and Linux, were never affected;
  the sound was never affected anywhere.

## [0.12.0] - 2026-07-22

### Added

- **Clap exciter (`ExciterType::Clap`) and a matching `Clap` drum template.**
  The Hand Clap pad used the generic Perc voicing (Mallet into a Plate body),
  which read as a struck metal triangle — a single strike into a pitched
  ~403 Hz modal ring. A clap is a multi-impulse broadband noise event, so the
  new exciter fires a one-shot train of four bandpassed white-noise bursts at
  0/10/21/33 ms (aperiodic flam), with velocity driving both amplitude and the
  1200–2200 Hz bandpass centre. The paired template scatters/stretches a
  NoiseBody hard enough to kill the modal pitch and adds a ~200 ms lowpassed
  room tail. Rendered at velocity 0.9 the pad moves from centroid 687 Hz to
  2455 Hz, with the 100–500 Hz band dropping from 0.99 to 0.08. The seven
  factory kits with a clap pad were re-voiced onto it (Acoustic Studio, Rock
  Big Room, 808, 909, LinnDrum CR-78, Trap Modern, Experimental FX); Modular
  West Coast's rim hybrid and World Metal's wood clapper are deliberate designs
  and were left alone.
- **Wire coupling (`wireCoupling`).** A per-pad control (0–1, default `0`) that
  modulates the parallel noise-layer ("wire buzz") amplitude by the body's
  modal-energy envelope, so the buzz tracks the head's vibration instead of
  running an independent fixed ADSR. Physically grounded — real snare wires are
  driven by head motion (Bilbao 2012, *Time domain simulation and sound
  synthesis for the snare drum*). At `0` the buzz keeps its own envelope
  (bit-exact legacy behaviour); at `1` it fully follows the modal energy, so it
  dies with the head, chokes on note-off, and re-excites on flams/rolls. The
  running-energy-peak normalisation makes the tracking velocity- and
  gain-staging-independent (the onset is never attenuated), and non-modal bodies
  (String) bypass it. Reuses the same gain-invariant `getModalEnergy()` follower
  as tension modulation — block-rate, zero per-sample cost when off. The default
  kit and the Acoustic Studio / Rock Big Room / Vintage Wood factory snares ship
  at `0.45`; electronic (808/909) and other snares stay at `0` (their machine-
  like fixed buzz is intentional).
- **Mode injection now decays instead of ringing forever.** Any `modeInject`
  above `0` used to ring as an undamped flat plateau (~-20 dBFS) that outlasted
  the drum body and hard-cut at voice retire — this was the "synth bass note"
  under the Orchestral timpani. The injected series now runs a one-pole T60
  envelope, re-armed on trigger and tied by `noteOn()` to the pad's decay
  (`0.3 + 4.7·decay²` s), so it dies with the drum. `setDecaySeconds()` clamps
  to [0.05, 20] s and defaults to 1.5 s so the series stays finite even for
  callers that never wire it; `amount == 0` remains an exact bypass. **Pads in
  any kit that ship `modeInject > 0` will sound different** — they previously
  carried the plateau.
- **Mallet contact time scales with body size.** `MalletExciter` had a hardcoded
  effective mass giving a ~9.5 ms Hertzian contact — right for timpani, hopeless
  for small metals, whose ~8 ms pulse has a spectral null near 244 Hz.
  Bodies at size ≥ 0.5 keep the legacy mass exactly (toms, timpani, gran cassa
  and the tension-glide calibration are untouched); below 0.5 the mass shrinks
  cubically, bringing crotales/triangle/bell-tree contacts down to ~1.8 ms.

### Fixed

- **Denormal flushing never reached the audio thread.** FTZ/DAZ were enabled in
  `setupProcessing()`, but the MXCSR control register is per-thread state: hosts
  call `setupProcessing()` on the main thread while `process()` runs on a
  dedicated audio thread (some rotate plugins across a render thread pool). The
  flags were set on a thread that runs no DSP, leaving modal/waveguide resonator
  tails and the coupling delay exposed to denormal traps costing hundreds of
  cycles per operation. Denormal control is now a scoped RAII guard at the top
  of `process()`, which also restores the host's floating-point environment on
  exit instead of leaving FTZ/DAZ set on a shared render thread.
- **Rare crash on AVX-512 machines.** The modal-bank SIMD kernel used aligned
  Highway loads/stores against 32-byte-aligned state, but the required alignment
  is the runtime-dispatched vector width — 64 bytes on AVX-512 — so an array
  landing at 32-mod-64 faulted. Switched to unaligned loads (no measurable cost
  on post-2011 x86); a lint now rejects aligned Highway loads/stores repo-wide.
- **macOS Apple Silicon build failure.** Membrum's denormal-guard include sat
  inside an x86-only conditional while `process()` named the guard type
  unconditionally, so the arm64 slice failed to compile. The header is portable
  and degrades to a zero-cost no-op off x86, so the guard was removed.
- **Offline render/fitter results were measured against an incomplete voice.**
  The `membrum-fit` harness carried a private, partial copy of the
  PadConfig→DrumVoice apply path that silently dropped the noise layer, click
  layer, damping overrides, air loading, mode injection, wire coupling,
  FM/feedback/friction, secondary shell, tension modulation and the whole
  material-morph block, and denormalised several fields differently from
  production. Both consumers now call one shared helper, so a new `PadConfig`
  field reaches both or neither.

### Changed

- **Toms have weight again.** Factory and default toms sounded thin and
  toy-like: no downward pitch glide or percussive onset (the voice swelled like
  a filtered sine), an inharmonic 100–500 Hz mid cluster ringing nearly as long
  as the fundamental, and a peak-normaliser that made the floor tom the quietest
  drum in the row. Toms now glide down onto their natural size-derived
  fundamental, add frequency-dependent damping (`b3`) to dissolve the mid
  cluster while the low fundamental keeps a long ring, carry a brighter/shorter
  felt-mallet click, and grade level up with size. The four Acoustic factory
  kits (Acoustic Studio, Jazz Brushes, Rock Big Room, Vintage Wood) were
  regenerated to match; the Orchestral timpani row is a deliberate tuned design
  and was left alone. Floor-tom render A/B: 100–500 Hz band 0.317 → 0.162,
  20–100 Hz 0.683 → 0.838, centroid 160 → 128 Hz.
- **Orchestral kit re-voiced from a render-measured audit.** It failed on every
  axis. The timpani row loses its undamped injection plateau and moves to a real
  edge strike with correct air loading (its mode series was 37–74 cents flat);
  the gran cassa blooms for ~2.6 s instead of 0.46 s; suspended cymbals, the
  ride and the roll get real wash instead of a bare ping; the gong moves from
  Bell to Plate (it measured *zero* energy 2–8 kHz); the triangle keeps its
  6.7 kHz shimmer; crotales and the bell tree are fixed (the bell tree's decay
  skew had the wrong sign, boosting the hum and cutting the partials); and the
  snare gets the same wire-buzz treatment as its siblings. The layout is also
  GM-remapped — a sixth timpani tuning, triangle/crotales/tubular-bell moved to
  their GM slots, a splash voice added, castanets on the GM clap slot — so GM
  tom fills run clean.
- **Crash cymbals now sound like crashes.** A ground-up redesign of the
  NoiseBody cymbal voicing (default `Cymbal` template + every factory-kit
  crash/china/splash), driven by the cymbal-acoustics literature (Rossing &
  Fletcher; Ducceschi & Bilbao wave-turbulence; Poirot 2024 mode coupling;
  Stowell; Sound on Sound). Six fixes:
  - **No harmonic drone.** Removed the `modeInject` integer-harmonic series
    from crashes — a crash has no definite pitch.
  - **Delayed-HF "bloom".** A new opt-in cutoff-envelope on the wash layer
    sweeps dark → bright → darker so brightness *builds* over the first tens of
    ms after the strike (the energy cascade), instead of being brightest at
    `t=0`. Velocity-scaled (soft tap = bell-like, hard hit = broadband). Gated
    on NonlinearCoupling > 0 and the NoiseBody body, so hats/toms/snare are
    bit-identical.
  - **Delayed nonlinear brightening.** NonlinearCoupling's envelope follower now
    uses a slow, velocity-dependent attack (30–120 ms) so the waveshaper drive
    rises after the hit rather than spiking at the onset edge.
  - **Frequency-dependent decay.** Explicit `b1`/`b3` damping — the lowest modes
    ring for seconds (the wash) while the top octave dies in ~0.4 s
    (dark-through-tail).
  - **Long wash.** The internal noise "sizzle" decay now tracks the modal
    lowest-mode T60 for long-decay bodies (bit-identical for short-decay
    hats/toms).
  - **Denser cloud.** NoiseBody runs 64 modes (was 32); the plate Chladni table
    extends to 96 entries (first 48 unchanged, so PlateBody is untouched). The
    FeedbackExciter slow path is capped at 32 modes to stay within CPU budget.

- **State/preset blob format bumped to version 5** (per-pad `wireCoupling`
  slot). Pre-release, strict version check with no migration: state and presets
  saved by older builds are rejected on load. All 20 factory kit presets are
  regenerated in the new format.

## [0.11.0] - 2026-07-01

### Added

- **Per-pad noise-layer gain (`noiseLayerGain`).** A per-pad multiplier on the
  parallel noise layer's standalone gain (default `1.0`). Bodies whose identity
  IS the wire buzz (snares) push it above 1 so the wire can reach near-body
  level — the `noiseLayerMix` knob plus the global -18 dBFS accent ceiling alone
  cap the layer as a quiet accent, which left snares sounding like a hollow
  woodblock. Other pads are unaffected (hi-hats keep their bright-noise
  attenuation, toms/kick are unchanged).

### Fixed

- **Snares sounded wrong — first a thin hi-hat, then a hollow woodblock.** A
  multi-stage investigation traced it to four compounding causes: the membrane
  body was excited by a `NoiseBurst` (which under-drove the low modes), the
  strike-normalisation probe under-scaled the body (raised-cosine proxy vs. the
  real excitation), the noise-layer gain didn't track cutoff, and the wire buzz
  was capped far below the body. The snare is now a **short body "tat" + a
  bright broadband wire buzz** that carries the tail: Impulse strike, Size 0.4
  (~199 Hz), fast head decay (`decay ~0.13` + `b1 ~30 s⁻¹`), bright wires
  (~5 kHz, white/violet, tail past the body) lifted to snare level via
  `noiseLayerGain`. Applied to the default kit and the Acoustic Studio, Rock Big
  Room, and Vintage Wood factory kits. The electronic (808/909/LinnDrum/trap/
  modular), experimental (feedback-shell/FM-plate), orchestral, and jazz-brush
  snares are intentional designs and were left as-is.
- **Strike normalisation now probes with the real excitation.** The modal body's
  output gain is calibrated against the actual exciter (+ click) at a canonical
  hard strike instead of a clean raised-cosine, so every modal drum lands on its
  `-6 dBFS` strike-peak budget instead of several dB under it.

### Changed

- **Noise-layer standalone gain tracks cutoff.** Holds the parallel noise layer
  at its calibrated ~-18 dBFS accent level across preset cutoffs (a bright
  preset no longer ships several dB hot).
- **State/preset blob format bumped to version 4** (per-pad `noiseLayerGain`
  slot). Pre-release, strict version check with no migration: state and presets
  saved by older builds are rejected on load. All 20 factory kit presets are
  regenerated in the new format.

## [0.10.2] - 2026-05-22

### Fixed

- **AU and AUv3 builds failed to load on macOS hosts.** `kSupportedNumChannels` in `audiounitconfig.h` was `00220032`, which the AUv3 wrapper parsed as four configs `(0,0)+(2,2)+(0,0)+(3,2)` — the `(2,2)` entry declared stereo audio input the processor does not provide, causing AU init to fail with `kAudioUnitErr_FormatNotSupported (-10875)`. Corrected to `02` (main bus is stereo, no audio inputs). Aux output buses (15 stereo aux outs added via `BusTypes::kAux`) are exposed as separate AU output elements at runtime; they are not encodable in the single-digit-pair `kSupportedNumChannels` format and never were. `au-info.plist` also had a spurious `0 in / 32 out` channel-info entry which has been removed.

### Changed

- **`audiounitconfig.h` is now generated from `audiounitconfig.h.in`** by CMake `configure_file`, with `kAUcomponentVersion` derived from `version.json`. The generated `.h` is gitignored; edit the `.in` template only.

## [0.10.1] - 2026-05-22

### Changed

- **Snare presets redesigned across all 12 kits.** The previous snares
  sounded thin and hi-hat-like across every kit because the stick click
  was too quiet (mix ~0.55), the modal body decay was too short
  (~0.35-0.40 s), there was no drive, no tension pitch modulation, the
  noise wires were dark, and no filter-envelope sweep gave perceived
  attack punch. New per-kit recipes push `clickLayerMix` to 0.55-0.97
  (depending on kit), `noiseLayerMix` to 0.62-0.98, raise modal body
  weight via `couplingStrength` + `secondaryEnabled` (wood-shell modes
  around 250-500 Hz) on acoustic kits, add a positive filter-envelope
  sweep (`tsFilterEnvAmount` 0.55-0.78, cubic-decoded ~114 ms decay),
  introduce `tensionModAmt` 0.18-0.40 for the natural snare crack
  pitch blip on attack, and use kit-character-specific pitch envelopes
  (deep housing thump on acoustic kits, aggressive boop glide on 808
  and 909, no glide on orchestral). 808 and 909 specifically use a
  dual-layer architecture: primary tonal "boop" body + metallic
  secondary modal bank for the shimmer character + a noise tail
  extending past the body decay.

### Fixed

- **Orchestral kit timpani / bass drum / toms distortion.** Pad 0
  (timpani kick), Pad 2 (concert bass drum), and pads 5/7/9/11/14
  (timpani toms) audibly clipped on hard hits and the distortion did
  not respond to large `level` / `airLoading` / `tensionModAmt`
  reductions. Bisecting the signal sources via a direct render of pad
  0 bypassing the preset showed the cause: the secondary modal bank
  output is summed directly into the primary body output without
  attenuation (drum_voice.h:731). With a large low-damping membrane on
  both banks (the orchestral pads' physics-modelling recipe), the sum
  doubles the body amplitude and saturates the post-chain softClip
  continuously -- the rms-equal `1/sqrt(N)` gain applied per bank in
  Phase 11 is enough to bound each bank individually but not their
  additive sum. Disabling `secondaryEnabled` on these pads dropped
  rms from 0.6695 to 0.1960 and the count of samples pinned at the
  softClip ceiling from 7588 to 96 (the brief attack transient).
  Musically this is also more correct: the timpani is a kettle drum
  with a single head, and a concert bass drum is a single-head
  instrument, so neither has a real shell-coupling ring to model.
- A permanent diagnose test
  (`plugins/membrum/tests/unit/diagnose/test_orchestral_distortion.cpp`)
  now guards against the same regression resurfacing on any pad that
  configures large-body Membrane + secondary bank + low damping.

## [0.10.0] - 2026-05-18

### Added

- **Three-point pitch envelope (Phase 10).** Optional middle breakpoint
  (`knee`) turns the per-pad pitch envelope into Start -> Mid -> End,
  with each segment shaped by a continuous power-curve amount
  ([-1, +1], 0 = linear). Four new params plumbed end-to-end: knee
  toggle, mid pitch, mid time fraction, segment-2 curve. The Advanced
  template gains a "Knee" menu next to the pitch-envelope display; both
  Curve and Curve2 are now edited inline via drag-the-segment handles
  on the display (the legacy Exp/Lin dropdown is retired). New
  Membrum-local `PitchSegmentEnvelope` (1- or 2-segment power-curve
  LUTs in Hz space) replaces the previous `MultiStageEnvelope` use for
  pitch.

- **Hold-pad audition.** Mouse-down on a pad in the grid now fires
  noteOn; mouse-up fires the matching noteOff. Lets the user sustain a
  pad's voice for as long as the button is held, essential for hearing
  morph / pitch-envelope trajectories that span hundreds of ms.
  Previously the audition fired noteOn only and the voice rang to
  natural decay, often clipping the audible trajectory.

- **Body-gated UI for pitch envelope and Material Morph.** Both
  sections affect audio only on Membrane bodies (see `drum_voice.h`:
  pitch envelope retargets f0 only for Membrane; Material Morph's
  body-mapper refresh is Membrane-only). The pitch-envelope section
  (display + Knee menu + label) now dims and disables on
  Plate / Shell / String / Bell / NoiseBody, and the Material Morph
  power toggle is hidden on those bodies so it cannot enable an inert
  section. The underlying `kMorphEnabledId` value is preserved across
  body switches.

### Changed

- **State codec bumped to v2.** `PadSnapshot::sound` widened 52 -> 56
  slots to carry the new Phase-10 pitch-envelope fields. Legacy v1
  blobs are rejected per the existing pre-release policy; all 20
  factory kit presets were regenerated with the legacy "Exp" (0.0)
  remapped to 0.15 (~= curveAmount -0.7, matches the old log shape)
  and "Lin" (1.0) remapped to 0.5 (= linear) so audible decay is
  preserved.

- **`kToneShaperPitchEnvCurveId` promoted to a continuous
  RangeParameter.** Previously a 2-step StringList (Exp / Lin); now a
  bipolar curve amount whose 0.5 normalized value is linear. Editor
  drag-the-segment handles drive it directly.

- **Filter envelope Attack/Decay/Release encoding is now cubic.** The
  shared `ADSRDisplay` drag handlers encode times as
  `norm = cbrt(ms / max)`, but Membrum's processor and the
  controller's display refresh previously decoded linearly
  (`ms = norm * max`). The mismatch caused a visible "reset" on every
  pad reselect (drag to 100 ms -> display redrew at 292.5 ms after the
  sync) and audio that didn't match the display. All three sites
  (`processor.cpp`, `voice_pool.cpp`, `updateFilterEnvDisplay`) now
  decode cubically (`ms = norm^3 * max`). **Compat caveat:** filter
  envelopes saved in presets created against 0.9.x will sound faster
  (a preset that stored `norm=0.5` for Attack used to play 250 ms; now
  plays 62.5 ms). Re-bake or migrate presets as needed.

### Fixed

- **Material XY morph audibility (Phase 11).** The modal resonator
  bank's per-sample tanh soft-clip at +/-0.707 was pinning the 8-mode
  sum at its ceiling during the ring-out and silently masked any
  modulation of per-mode damping coefficients -- Material, decay,
  b1/b3, decaySkew. Non-feedback voices now use a 1/sqrt(N)
  energy-equal summation gain and disable the per-sample clip
  entirely; per-mode poles are strictly |R|<1 by construction so the
  bank is BIBO-safe (Bilbao NSS, Smith PASP), and the downstream
  `Krate::DSP::softClip` in DrumVoice's post-chain still bounds the
  audio bus output to [-1, 1]. FeedbackExciter keeps the legacy
  -3 dBFS clip as a documented passivity-loss safety net. Default
  `ModalResonatorBank` behaviour is unchanged so Innexus'
  `physical_model_mixer` stays bit-identical.

## [0.9.1] - 2026-04-27

### Fixed

- **macOS installer dropped factory presets one directory too high** --
  the pkgbuild step in `.github/workflows/release.yml` staged presets
  at `/Library/Application Support/Krate Audio/Membrum/{Acoustic,...}/`
  for every plugin, but Membrum's `PresetManager` uses
  `pluginName = "Membrum/Kits"` so it scans
  `/Library/Application Support/Krate Audio/Membrum/Kits/`. The kit
  browser came up empty on macOS because the presets were one level
  shallow. The Windows installer was unaffected (the Inno Setup
  script hard-codes the `Kits` subdirectory) and Linux was unaffected
  (the README has the user copy presets manually to the correct
  path). Fix: optional `"preset_subdir"` field in `version.json`
  appended to the macOS staging destination; Membrum sets it to
  `"Kits"`. Plugins without the field keep the original flat path --
  Ruinae / Innexus / Gradus / Iterum / Disrumpo behaviour is
  unchanged.

## [0.9.0] - 2026-04-26

### Added

- **Master output gain** (right column, top of the Selected-Pad column).
  RangeParameter `[-24..+12] dB`, default **-6 dB**, applied to the main
  stereo bus only (aux buses are pre-master). Out-of-the-box hits now
  peak at -10 dBFS for kicks / -9 dBFS for toms instead of the old
  -4..-3 dBFS, leaving 6 dB of headroom for layering and bus
  processing. State persists in the kit blob (`v13`+).
- **Per-knob value displays in the Master and Coupling sections** --
  `CParamDisplay` cells under each knob render formatted strings
  (`-6.0 dB`, `37 %`, `1.00 ms`) using a new
  `formatLinearDb(min, max)` formatter and explicit `formatPercent` /
  `formatLinearMs` cases for the four coupling globals + master gain.
  Coupling section grew 92 -> 106 px to fit the readouts; Meter and
  Matrix sections shifted down by 14 px.
- **Coupling-knob registration with proper ranges + units** --
  Global / Snare / Tom Resonance now register as `[0, 100] %` with
  precision 0; Coupling Delay registers as `[0.5, 2.0] ms` with
  precision 2; Master Gain registers with precision 1. ArcKnob popups
  and the new `CParamDisplay` readouts both pick up the formatted
  strings via `getParamStringByValue`.
- **Output-level measurement test (`[.measure]` tag)** --
  `test_output_level_measure.cpp` renders 2 s of every default-kit
  pad-type at vel=1.0 and vel=0.5 and prints peak / RMS dBFS per pad.
  Excluded from the default test run; useful as a baseline for
  level-balancing work.

### Changed

- **State blob bumped to v14**. v13 added a `float64` master-gain slot
  at the end (after macros). v14 drops the Tier 2 coupling-matrix
  override block (`uint16` count + `[uint8 src, uint8 dst, float32
  coeff]` entries) since the Matrix UI was removed -- nothing
  produces overrides anymore. Legacy v6..v13 readers parse-and-discard
  the override bytes so older blobs still load. Net blob delta vs
  v0.8.0: `+8` (master gain) `-2` (override count) = `+6` bytes.

### Removed

- **32x32 Coupling Matrix UI and the Tier 2 override layer** -- the
  per-cell painting tool was effectively unused (no factory preset
  populated it, the cells were too small to paint by hand, and the
  audible payoff per cell was tiny because each coefficient capped at
  0.05). Stripped:
  - `editor.uidesc`: the Matrix fieldset, the 32x32
    `CouplingMatrixView`, and the Solo / Reset buttons.
  - Source files: `src/ui/coupling_matrix_view.{h,cpp}` and
    `src/dsp/matrix_activity_publisher.h` deleted entirely.
  - Controller: the `uiCouplingMatrix_` mirror, the
    `sendCouplingMatrixEdit` / `requestCouplingMatrixSnapshot` IMessage
    bridge, the `CouplingMatrixSnapshot` reception path, and the three
    custom-view registrations (`CouplingMatrixView`, `MatrixSoloButton`,
    `MatrixResetButton`).
  - Processor: the `MatrixActivityPublisher` member + per-block
    publish loop, and the `CouplingMatrixEdit` /
    `CouplingMatrixSnapshotRequest` `notify()` handlers.
  - `CouplingMatrix` class: the `setOverride` / `clearOverride` /
    `clearAllOverrides` API, the `hasOverride_` / `overrideGain_`
    storage, the `getOverrideCount` / `forEachOverride` /
    `hasOverrideAt` / `getOverrideGain` accessors, and the `Solo`
    state (`setSoloPath` / `clearSolo` / `hasSolo` / `soloSrc` /
    `soloDst` + the lock-free `std::atomic<int>` pair). The class is
    now a pure single-tier resolver: globals + categories + per-pad
    amounts -> `effectiveGain[][]`.
  - State codec: `KitSnapshot::overrides` field and the
    `TierTwoOverride` struct.
  - Tests: `test_matrix_activity_publisher.cpp` and
    `test_coupling_matrix_view.cpp` deleted; the override-related
    `TEST_CASE`s in `test_coupling_matrix.cpp`,
    `test_coupling_state.cpp`, `test_state_codec.cpp`, and
    `test_kit_switch_infinite_ring.cpp` removed; size assertions in
    `test_state_v6_migration.cpp` / `test_ui_mode_session_scope.cpp`
    updated for the 2-byte savings.

  The Tier 1 coupling section (Global / Snare Buzz / Tom Resonance /
  Coupling Delay) is unchanged -- those were always doing the useful
  work via pad-category dispatch (kick->snare, tom->tom).

## [0.8.0] - 2026-04-26

### Fixed

- **MacroMapper preset-load destruction (the "808 toms all sound the
  same pitch" bug)** -- Every `applyTightness/Brightness/BodySize/
  Punch/Complexity` was overwriting the per-pad `cfg.field` with
  `defaults_.byOffset[X] + delta` on each invocation, and the per-pad
  cache was initialised to a -1.0 sentinel that forced the FIRST apply
  to fire. When a kit preset arrived via the host's parameter-dispatch
  path, every pad's macros (typically at neutral 0.5) triggered the
  first-apply, which clobbered `cfg.size`, `cfg.material`, `cfg.decay`,
  etc. with `defaults + 0`, collapsing the per-pad preset values to
  their registered defaults. For the 808 kit's six toms (sizes
  0.85..0.40), this turned every tom into mode 0 = 158 Hz exactly
  (= 500·0.1^0.5). MacroMapper now applies *incremental* deltas
  `(linDelta(newM) - linDelta(oldM))` onto `cfg.field` directly, so
  neutral macros produce zero adjustment and a freshly loaded preset
  is left untouched. `Processor::setState` no longer calls
  `reapplyAll` (which would drift bytes on every save-load cycle with
  the new contract); it instead syncs the cache to the loaded macro
  values via the new `MacroMapper::syncCacheFromCfg` so subsequent
  knob movements see the correct previous state.
- **Tone Shaper / Pitch Envelope / Unnatural Zone / Material Morph
  not propagating into voices on note-on** -- `applyPadConfigToSlot`
  in `VoicePool` was missing the per-pad propagation block for these
  fields entirely. The processor's `applyPadConfigToVoice` helper
  carried the correct logic but was never invoked. Voices played
  with whatever Tone Shaper state happened to be set when the plugin
  booted, so per-pad pitch envelopes (the iconic 808 boom-thud
  glide), per-pad filter envelopes, mode stretch, decay skew, mode
  inject, nonlinear coupling, and material morph all silently
  dropped on every kit-preset load. Fix: the missing block is now
  in `applyPadConfigToSlot` and runs on every voice allocation.
- **Dangling pointer crash on rapid Simple/Advanced view toggles** --
  Cached views inside the editor controller could be deleted by the
  framework while still referenced; the controller now subscribes
  via `IViewListener` and nulls the cached pointers on
  `viewWillDelete`.
- **Factory preset categories aligned to the four hardcoded slots** --
  Subdirectories and XML metadata now match the only categories the
  preset browser exposes (Acoustic, Electronic, Percussive,
  Unnatural). The earlier "Experimental" subdir wouldn't load.

### Added

- **Per-pad Enabled toggle (Phase 8F)** -- New `kPadEnabled` global
  proxy + per-pad parameter (offset 59). Disabled pads silently
  short-circuit `VoicePool::noteOn`: no allocator events, no choke
  iteration, no audition. The pad-grid view shows a bottom-right
  power glyph; clicking it toggles enable. State blob version bumped
  to v12 to carry the new slot. Legacy v6..v11 kits load with all
  pads enabled by default.
- **Three factory kits regenerated end-to-end** -- Acoustic Studio,
  808 Electronic, Experimental FX. Each uses the full Phase 7+
  feature set (parallel noise + click layers, per-mode damping law,
  air-loading, head/shell coupling, tension modulation) for
  per-pad character. Uncrafted slots are explicitly disabled via
  the new Phase 8F toggle so each kit reads as "12-13 sounds wired"
  rather than "32 pads with 19 default beeps".
- **Membrum-fit "disable un-generated pads" mode** -- The offline
  fitter now writes `enabled = 0` for any pad it didn't fit, so a
  partial-coverage source (e.g. 6 sample WAVs) produces a kit
  where the un-fitted slots are silenced rather than left as the
  generic default voice.

### Changed

- **Editor right-column reorganised into fieldsets** -- Kit Browser,
  Pad Browser, Voices, Coupling, Meter, Matrix each in its own
  fieldset starting at y = 28 to match the left-column layout.
- **Character fieldset split** -- Material / Size / Decay /
  StrikePos / Level (Character) and Material Morph (Material Morph)
  are now separate fieldsets in Advanced view. Material Morph has
  its own power toggle; disabled controls dim out.
- **Controller-side KitSnapshot bridge unified** -- The three
  formerly-divergent kit-blob translation paths
  (`setComponentState`, `kitPresetLoadProvider`,
  `kitPresetStateProvider`) collapse to a single
  `controller_state_codec` module. Eliminates ~250 lines of
  duplicated code and four missing-global writes that previously
  silently dropped Phase 7+ params on the controller side.

## [0.7.0] - 2026-04-23

### Added

- **Parallel noise + click layers (Phase 7)** -- Every voice now renders an
  always-on filtered noise path and an attack "click" transient (2-5 ms
  raised-cosine filtered-noise burst) alongside the modal body. Research-
  backed realism ingredients (Cook SNT, Serra/Smith SMS, Chromaphone /
  Microtonic): the modal body alone sounds "glass tap"; the noise + click
  layers restore the stochastic residual that real drum recordings always
  carry.
- **Per-mode damping law (Phase 8A)** -- `bodyDampingB1` + `bodyDampingB3`
  are now first-class per-pad params driving `R_k = b1 + b3·f²` on every
  mode independently (Chaigne & Askenfelt 1993; Aramaki / KM 2011). The
  primary material-perception axis: the same body can be dialled from
  metallic ring (low b3) to woody thump (high b3) without touching its
  fundamental. Legacy `decay` / `material` still work as convenience
  derivations when the B1/B3 sentinels are untouched.
- **Mode count bump (Phase 8B)** -- Membrane 16 -> 48 modes, Plate 16 ->
  48, Shell 12 -> 32 (Chromaphone's "High" density band). Bell stays at
  16 (source data limit). Extended Bessel table covers m = 0..14; series
  evaluation bumped from 12 to 20 terms for high-order stability.
- **Air-loading correction (Phase 8C)** -- Structured low-mode frequency
  depression tabulated from Rossing's timpani data (5 % at k = 0, tapering
  to near-zero by k ~ 12). Closes the "whistly / detuned-bar" failure
  mode on Membrane bodies and lets the lowest modes drop into realistic
  kick / tom sub-bass territory. Per-pad `airLoading` knob blends between
  pure Bessel and full Rossing curve. Separate `modeScatter` knob wires
  the bank's existing sinusoidal dither for a small "natural imperfection"
  layer on top.
- **Head <-> shell coupling with secondary modal bank (Phase 8D)** --
  `DrumVoice` now carries a second `ModalResonatorBank` (24 modes, shell
  ratios) that runs in parallel and exchanges energy with the head via a
  scalar coupling coefficient at block rate. Matches Chromaphone 3's
  bidirectional-coupling idiom; closes the "no body weight" gap on kicks
  and toms. Stability-clamped to a 0.25 effective maximum so the two-bank
  feedback loop's eigenvalue stays below 1 across all decay combinations.
  Four new per-pad params: `couplingStrength`, `secondaryEnabled`,
  `secondarySize`, `secondaryMaterial`. Default off so Phase 1 bit-identity
  holds at neutral settings.
- **Nonlinear tension modulation (Phase 8E)** -- Energy-dependent pitch
  glide reproducing the tom-tom "kerthump" character (JASA 2021 Kirby &
  Sandler; Avanzini & Rocchesso 2012). One-pole energy follower (20 ms
  time constant) drives a block-rate frequency scale on the modal bank's
  state-preserving `updateModes()`. Depth is scaled by velocity² at
  noteOn -- soft hits sound the same, hard hits bend up to ~2 semitones
  down during the note. Per-pad `tensionModAmt` knob; orthogonal to the
  existing scripted pitch-envelope (`tsPitchEnvStart/End/Time`) so 808-
  style transient sweeps remain independent.
- **9 new per-pad parameters** -- Global proxy IDs 300..308 (Body
  Damping B1, Body Damping B3, Air Loading, Mode Scatter, Coupling
  Strength, Secondary Enabled, Secondary Size, Secondary Material,
  Tension Mod Amount). Each is surfaced as an ArcKnob in the selected-pad
  extended panel. Total VST3 parameter count 1652 -> 1949.
- **State version 7 -> 11** -- PadSnapshot sound array extended 42 -> 51
  slots. Back-compat loader migrates v6/v7/v8/v9/v10 blobs by filling the
  new slots with PadConfig defaults. Pad-preset version bumped alongside
  the kit blob.
- **`tools/membrum-fit` offline sample-to-preset fitter** -- A
  stand-alone CLI (`membrum_fit.exe per-pad | kit`) that takes drum WAVs
  (or an SFZ / kit JSON) and produces Membrum `.vstpreset` files via
  modal-decomposition (Matrix Pencil / ESPRIT), per-body mapper inversion
  (Membrane / Plate / Shell / Bell / String / NoiseBody), Tone Shaper
  and Unnatural Zone fitting, and BOBYQA / CRS loss refinement (MSS +
  MFCC + log-envelope). A `--body-override MIDI=body` flag bypasses the
  body classifier for mis-classified samples. With `--max-evals > 300`
  the refinement extends from the original 6D core-param subset to the
  full 14D Phase 8 set so fitted kits carry the new DSP character rather
  than only the legacy decay / material axis.

### Changed

- **Global `selfCoupling` proxy (v6 artefact) replaced** with the
  per-pad `secondaryEnabled` + `couplingStrength` pair. The old
  single-knob design could not express the per-pad-per-body physics the
  Phase 8D two-bank architecture requires.
- **Air-loading applied globally to voice pitch envelope output** so
  scripted pitch sweeps (`tsPitchEnvStart/End/Time`) land on
  air-loaded fundamentals rather than pure-Bessel ones -- otherwise the
  scripted sweep starts at a different frequency than the steady-state
  body.

### Fixed

- **Amp envelope decoupled from voice lifetime (Phase 8A.5)** -- Voices
  now track amplitude envelope independently of their "alive" flag, so
  a freshly retriggered voice doesn't cut off a still-ringing tail from
  the previous note.
- **Phase 8B Bessel table series stability** -- Series term count raised
  12 -> 20 so the amplitude evaluation remains accurate across the
  higher-order Bessel zeros the 48-mode membrane now uses.

## [0.6.0] - 2026-04-13

### Added

- **Custom VSTGUI editor** -- Full replacement for the host-generic editor,
  featuring a 4x8 pad grid, selected-pad parameter panel, kit column with
  preset browsers, voice-management UI, output-routing UI, and a Tier 2
  coupling matrix editor. Editor size is session-scoped (not persisted to
  state). Cross-platform (Windows, macOS, Linux) via VSTGUI only.
- **5 per-pad macros** -- Tightness, Brightness, Body Size, Punch, and
  Complexity. Each macro maps to a curated set of underlying DSP parameters
  via the MacroMapper, allowing single-knob sound shaping per pad while
  leaving all underlying parameters independently automatable.
- **Acoustic / Extended UI mode** -- Session-scoped UI mode toggle that
  filters the selected-pad panel to show either the Acoustic (natural
  drum) parameter subset or the full Extended parameter set. Does not
  affect DSP or automation; all parameters remain reachable via host
  automation regardless of mode. Mode is not persisted to plugin state.
- **4x8 pad grid** -- Visual pad layout mapping MIDI notes 36-67 to a
  4-row, 8-column grid. Per-pad glow reflects voice activity via a
  lock-free PadGlowPublisher (audio -> UI), with level and category
  color coding.
- **Kit and per-pad preset browsers** -- Integrated browsers in the
  custom editor for loading kit presets (all 32 pads) and individual
  pad presets (single pad, preserves other pads). Kit preset files
  now round-trip the UI mode alongside DSP state.
- **Tier 2 coupling matrix editor** -- Per-pair coupling override UI
  (32x32 matrix) layered on top of the Tier 1 Snare Buzz / Tom
  Resonance knobs from Phase 5. Activity indicators driven by a
  lock-free MatrixActivityPublisher.
- **Pitch envelope promotion** -- Pitch envelope (start/end/time/curve)
  is now a primary selected-pad control in the Acoustic UI mode,
  surfaced alongside Material / Size / Decay rather than being buried
  in the Tone Shaper subsection.
- **State version 6** -- Membrum binary state bumped to v6 with
  migration paths from v1-v5. UI mode and editor size are explicitly
  NOT persisted to state (session-scoped only).

## [0.3.0] - 2026-04-12

### Added

- **Multi-voice polyphony** -- 16 pre-allocated DrumVoice instances in a
  fixed-size VoicePool, with a user-configurable `maxPolyphony` parameter
  (range 4-16, stepped, default 8). Unused slots are idle (zero CPU).
- **3 voice-stealing policies** -- Oldest (default, allocator-driven),
  Quietest (processor-layer amplitude scan), and Priority (highest-pitch
  stolen first, protects kick/snare). All deterministic with slot-index
  tiebreaker.
- **Click-free fast-release** -- 5 ms exponential decay envelope
  (k = exp(-ln(1e6)/(0.005*sr)), floor 1e-6f) applied by VoicePool on
  scratch buffer. Stolen/choked voices crossfade naturally with incoming
  voice. Peak click artifact <= -30 dBFS across all policies and sample
  rates (22050-192000 Hz).
- **8 choke groups** -- ChokeGroupTable with 32-entry fixed lookup
  (MIDI 36-67). Group-wide fast-release on note-on (SoundFont 2.04
  Exclusive Class semantics). Cross-group isolation verified.
- **State version 3** -- 302-byte binary state with v1->v3 and v2->v3
  migration paths. Corruption clamping on load (maxPoly [4,16],
  policy [0,2], choke [0,8]).
- **3 new parameters** -- Max Polyphony (kMaxPolyphonyId=250),
  Voice Stealing (kVoiceStealingId=251), Choke Group
  (kChokeGroupId=252). Visible in host-generic editor.
- **CPU budget verified** -- 8-voice worst-case 5.952% (budget 12%),
  16-voice stress 0 xruns over 10s. Zero heap allocations on audio
  thread across 10-second fuzz with steals, chokes, and param changes.
- **Phase 2 regression** -- maxPolyphony=1 output is byte-identical
  to Phase 2 single-voice reference (maxDiff=0.0).

## [0.2.0] - 2026-04-11

### Added

- **6 exciter types** -- Impulse (Phase 1 carry-over), Mallet, Noise Burst,
  Friction (transient mode), FM Impulse (1:1.4 ratio default), and Feedback
  with energy limiter. Each exciter implements a velocity-controlled spectral
  response so soft hits are darker than hard hits.
- **6 body models** -- Membrane (16-mode Bessel, Phase 1 carry-over), Plate
  (16 modes), Shell (12 modes), String (waveguide), Bell (16 Chladni modes),
  and Noise Body (hybrid up to 40 modes plus broadband layer).
- **Swap-in architecture** -- ExciterBank and BodyBank pre-allocate every
  exciter/body variant up front. Voice switches selectors via tagged-union
  dispatch with no audio-thread allocation, no virtual calls, and no
  per-sample branching in the hot path. Silent switches take effect
  immediately; sounding switches defer to the next note-on.
- **Tone Shaper** -- Per-voice signal-shaping chain consisting of Drive
  (alias-safe waveshaper) → Wavefolder → DC blocker → State-Variable
  Filter (LP/HP/BP) with a dedicated 4-stage filter envelope, plus an
  absolute-Hz pitch envelope (start, end, time, exp/lin curve) for
  808-style transient pitch sweeps. Bypass identity is bit-exact within
  -120 dBFS of the dry path.
- **Unnatural Zone** -- Mode Stretch (0.5-2.0), Decay Skew (-1..+1), Mode
  Inject (with phase randomization), Nonlinear Coupling (with energy
  limiter), and Material Morph (2-point envelope, 10-2000 ms). All
  parameters are bypass-identity at their defaults.
- **29 new parameters** -- Exciter Type and Body Model selectors, plus
  Tone Shaper, Unnatural Zone, and Material Morph parameters. All
  follow the `k{Section}{Parameter}Id` naming convention.
- **State version 2** -- Phase 2 state layout with backward-compatible
  loader: a Phase-1 (version=1) state blob loads cleanly with all new
  parameters at their defaults (Impulse + Membrane + bypass).
- **144-combination CPU validation** -- Automated `[.perf]` benchmark
  iterating every (exciter × body × tone_shaper × unnatural) combination
  at 44.1 kHz to verify the 1.25% single-voice CPU budget. The
  Feedback + Noise Body + Tone Shaper + Unnatural cell carries a
  documented Phase 9 waiver up to the 2.0% hard ceiling; all other 143
  cells are gated at 1.25%.
- **Pluginval strictness 5** -- Membrum.vst3 passes pluginval at the
  highest strictness level on Windows.
- **auval (macOS CI)** -- `auval -v aumu Mbrm KrAt` is wired in the
  GitHub Actions macOS job; AU bus configuration (0 in / 2 out) is
  unchanged from Phase 1.

## [0.1.0] - 2026-04-08

### Added

- **Plugin scaffold** -- CMake target, entry point, processor/controller skeletons, AU configuration, Windows resources, CI integration
- **Single drum voice** -- ImpactExciter + ModalResonatorBank (16 Bessel membrane modes) + ADSREnvelope signal path
- **5 parameters** -- Material (woody/metallic), Size (small/large), Decay (short/long), Strike Position (center/edge), Level (volume)
- **MIDI note 36 trigger** -- Single voice responds to C1 note-on/off with velocity-sensitive excitation
- **Velocity response** -- Soft hits produce dark/muted tones, hard hits produce bright/punchy tones with wider bandwidth excitation
- **State save/load** -- Binary state format with version field for forward compatibility
- **Host-generic editor** -- No custom UI; parameters visible in DAW's built-in parameter editor
- **Cross-platform** -- VST3 (Windows, macOS, Linux) + Audio Unit (macOS)
