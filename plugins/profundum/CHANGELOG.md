# Changelog

All notable changes to Profundum will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [1.1.5] - 2026-12-28

### Fixed

- **The Compare buttons highlight the mode that is playing** — After the mode changed they kept the highlight on the button that was lit before.
- **Two editor windows of one Profundum both stay up to date** — Only the window opened last showed macro rings, envelope, Compare, endpoint names and the morph position as they changed; closing either window froze them in the other, and the preset browser always opened in the window opened last.
- **Each editor window keeps its own page and tab** — With two windows of one Profundum open, picking a page or a tab in one of them could also throw it to the tab or page picked last in the other. A window that opens later still starts on the page and tab picked last.
- **Closing the editor in the middle of a drag ends the edit** *(shared editor)* — The host was never told that the change was over, and the editor no longer asked the sound engine for its state until you loaded the plugin again.

## [1.1.4] - 2026-12-19

### Fixed

- **The Audio Unit opens on macOS** *(macOS installer)* — The Audio Unit installed by the macOS installer could not be opened: auval reported "OpenAComponent: result: 4" and hosts such as Logic Pro could not load it (user report). The installer shipped the plugin binaries without their execute permission, and the Audio Unit's code signature no longer matched its contents. The installer now ships the plugin exactly as built, and every release opens the installed Audio Unit with auval before it is published. The VST3 was not affected.

## [1.1.3] - 2026-12-14

### Fixed

- **Dropdown lists opened away from their control on Linux when the editor was zoomed** *(shared editor)* — At any zoom above 100 % a list opened at the zoom factor times its position, pushed back only by the window edge: at 150 %, a dropdown in the middle of the editor opened its list at the right edge. The GUI library placed its Linux menus in window pixels where the editor's unzoomed coordinates were expected. Lists now open at their control at every zoom level. Windows and macOS were not affected.

## [1.1.2] - 2026-12-12

### Changed

- **Portamento in constant-time mode takes its displayed time at every sample rate** — long glides at 44.1 kHz change by up to 7 %.
- **The limiter look-ahead is 1.45 ms at every sample rate**, so the reported latency is the same in milliseconds.

### Fixed

- **Automation, pedal and controller edits no longer depend on the host's buffer size** — stepped values take effect at their exact sample and continuous values on the engine grid; Edit Target changes keep every edit.
- **The reported tail is an exact number of samples** at every rate.
- **At 96 kHz and above the harmonic cap, the residual notches, the base-band alignment and the compressor sidechain behave as at 44.1 kHz**; the sidechain runs oversampled at 88.2 and 96 kHz.
- **Envelope times (Resonant / Poly Swell and similar) hold at 192 kHz.**
- **The Drop lands the same way at 176.4 and 192 kHz as at 44.1 kHz** — the phase lock could bend the drop the other way at those rates, which gave it more low end.
- **Excitation is as bright at 48 to 192 kHz as at 44.1 kHz** — it read up to 14 % darker at 192 kHz (Harmonic / Envelope Restart and most driven presets); 44.1 kHz is unchanged.
- **Harmonic Fold, Shape and Character (Crush most of all) sound the same at 48 to 192 kHz as at 44.1 kHz** — their oversampled paths now keep the 44.1 kHz timing in milliseconds, so Crush's hold points fall on the same part of the waveform and the Anchor lines up with the shaped signal as at 44.1 kHz. Harmonic / Envelope Restart read up to 21 % darker at 96 and 192 kHz; 44.1 kHz is unchanged.

## [1.1.1] - 2026-12-01

### Fixed

- **Saving a preset from the preset browser left an empty file** *(shared preset browser)* — In hosts that do not let the editor reach the audio side of the plugin (Plugin Buddy, for one), the save wrote a 0-byte preset. The preset is now written by the audio side itself, so it holds exactly what the project would save, in every host.
- **Loading a preset from the browser sent every parameter to the host as an edit** *(shared preset browser)* — A browser load now goes through the same path as opening a project: the host sees one change instead of a flood of edits.
- **A failed save could wipe the preset being overwritten, and a failed load was silent** *(shared preset browser)* — A failed save no longer leaves an empty file or destroys the existing preset; the save dialog stays open and shows the error. A failed load now shows "Load failed: ..." in the browser.

### Changed

- **A preset or project that is cut short, or holds an invalid value, loads defaults for the affected settings** — Before, those settings kept whatever the instance had, so the same file could sound different depending on what was loaded before it. The editor and the audio now read a saved state the same way and always agree. A file Profundum cannot read at all (from a newer version, or empty) is still refused and changes nothing. The factory presets are unchanged.
- **Presets are limited to 16 MB** *(shared preset browser)* — A preset over the limit is refused on save (no file is written) and on load, with the reason shown in the browser. Projects are not limited.

## [1.1.0] - 2026-11-29

### Changed

- **Editor zoom: five steps, remembered** — The zoom has a 175 % step (100, 125, 150, 175 and 200 %), in the header, in the Settings tab and in the right-click **UI Zoom** menu, which all stay in step. Profundum now remembers the zoom on this computer, so every new Profundum opens at it; it was kept only for the session. It is still not saved with the project or presets. The MAIN / ADVANCED switch is a little narrower so the header zoom stays on screen at 200 % on a 1920 × 1080 display.

## [1.0.4] - 2026-11-25

### Fixed

- **Reopening the editor on Linux crashed the host, opened it black or drew it without text** *(shared editor)* — The GUI library closes its display connection when the last editor closes but left its drawing state for that connection behind; a later editor could inherit it, and the host aborted or the editor drew without its labels (seen in Carla and Ardour). That state is now cleared before the connection closes. The editor also stayed black after a reopen until its window was moved, because display events already received were not handled until new ones arrived; they are now handled while the editor is open.

## [1.0.3] - 2026-11-24

### Fixed

- **Opening the editor crashed Carla on Linux** *(shared editor)* — Carla hands a plugin its event loop only through the editor window, which left the GUI library without one, so opening the editor crashed the host. The editor now takes the event loop from its own window, keeps it working while several instances have their editors open, and lets go of it when the last editor closes. Hosts that worked before are unaffected.

## [1.0.2] - 2026-11-10

### Fixed

- **Sample & Hold and Smooth Random morph cycles repeated too soon** — The random generator behind these two cycle shapes overflowed and cycled after about 79,000 values instead of running its full sequence. It now runs the full sequence, so these shapes play a different random pattern than before.
- **The stereo field's band split lost precision at low frequencies** — Its crossover filters now run in double precision, which removes a small level error at low split frequencies, largest at high sample rates.
- **A possible crash when a host shut Profundum down with its window still open** — If a host shut down the plugin's controller before closing the editor window, the update banner kept checking for updates, twice a second, through memory that had already been freed, which could crash the host. The update check now stays alive until the window is gone.
- **A possible crash when opening the preset browser after a host shut Profundum down with its window still open** — In the same situation, clicking Presets read the preset list through memory that had already been freed, which could crash the host. The preset list now stays alive until the window is gone.

- **Long preset descriptions were cut off in the preset browser** — The description under the preset list was a single line, so a long one ended mid-word at the edge. It now wraps onto up to three lines, ending with "…" if it is longer still, and hovering over it shows the whole text.

### Changed

- **Built with VST3 SDK 3.8.1.**

## [1.0.1] - 2026-11-02

### Fixed

- **The AUv3 version ran only on Apple Silicon** — In the macOS installer, the AUv3 app (`Profundum AUv3.app`) and the extension inside it were built for Apple Silicon only, while the VST3 and AU beside them were universal, so on an Intel Mac the AUv3 version did not load. Both are now universal (Apple Silicon and Intel), like the rest of the package.
- **The update check never worked on Linux** — The check could not fetch over https, so the update banner never appeared on Linux. It now fetches through the system's libcurl (`libcurl.so.4`, or `libcurl-gnutls.so.4`), loaded when the check runs; on a system without libcurl the check stays silent, as before.
- **The plugin bundle reported version 0.8.0** — The bundle's `moduleinfo.json` (and, on macOS, the version Finder shows for the bundle) carried the shared build's version 0.8.0 instead of the plugin's own. It now matches the version shown in the editor. Hosts never used this value for anything audible; it matters for tools that list installed plugins.

## [1.0.0] - 2026-10-25

First release. Profundum is a mass bass instrument: one controllable bass voice, built around Mass, the Anchor, Spectral
Shift and Bass Morph, that moves from pure sub to a distorted speaker-grabber without losing its low-frequency centre. It
ships with the full sound-design surface as host parameters, a Main and an Advanced editor page, a live harmonic
spectrum, and a library of 60 factory presets.

### Added

- **Profundum is a plugin** — A registered VST3 instrument (`Profundum.vst3`, AU `aumu`/`Prfd`/`KrAt`, bundle `com.krateaudio.profundum`). Every note runs the whole mass-bass engine, and the engine's true-peak limiter is the last stage inside it.
- **One event input, one stereo output** — No audio input and no sidechain bus. The AU declares exactly one channel configuration, 0 in / 2 out.
- **Four global controls** — Output gain (attenuation only, -60 dB to 0 dB with silence at the bottom, smoothed, applied after the limiter so it can never push past the ceiling), voice mode (Mono or Poly), polyphony (1-8, four by default) and output ceiling (-12 to 0 dBTP, -1 by default). All four are saved with the project.
- **Four live Personality macros: Weight, Dark/Bright, Tight/Loose, Clean/Violent** — Each one moves the sound from the first release; the centre position (0.5) is neutral and changes nothing. All four are saved with the project.
- **Host tempo** — When the host reports a tempo, the engine's tempo-synced motion follows it; otherwise it runs at 120 BPM.
- **64 samples of reported latency** — Constant at every sample rate: the output limiter's look-ahead. The plugin reports its delay so the host can compensate.
- **Test suite `profundum_tests`** — Bus layout, parameter denormalisation, state round trip (hostile streams included), MIDI event ordering and overflow, lifecycle, editor lifecycle, wrapper transparency, parameter audibility, zero allocation on the audio thread, and a timed CPU case run on its own.
- **The full parameter surface: 95 parameters** — Every engine lever is a host parameter, in 100-ID bands: Mass and Morph Position beside the macros (104, 105), Core 200-210, Anchor 300-306, Drop / note behaviour / amp envelope 400-499 (Drop 400-403, note behaviour 410-417, amp envelope 420-426), Fold / Shape 500-501, Character 600-602, Mass dynamics 700-701, Stereo field 800-809, Motion 900-914 and Morph control 1000-1011 (Anchor Morph Mode, Edit Target, Morph Ramp Time, and the nine Morph Modulation controls 1003-1011).
- **Two endpoints, A and B, with an Edit Target** — The 60 sound parameters each hold an A and a B value and Morph Position moves between them. Edit Target chooses which endpoint you see and edit; switching it never changes the sound. Host automation of a sound parameter writes the endpoint selected by Edit Target when it plays back.
- **Copy and Compare** — Copy A to B / B to A, and Compare (A, A-B, B) to audition either endpoint without moving Morph Position. Both have buttons in the editor's morph section; Compare is never saved.
- **MIDI controllers** — Mod wheel and channel pressure push Mass up at every Morph Position without changing the saved sound; pitch bend with an adjustable range (Pitch Bend Range); a sustain pedal that holds released notes until it lifts.
- **Larger saved state** — Projects now save both endpoints, the note behaviour, the morph controls, the random seed and the morph's in-flight position (510 bytes, format version 2). Projects saved by the first scaffold build still load: their globals and macros are kept and every new parameter takes its default.
- **Release-aware tail** — The reported tail follows the longest amp release of the two endpoints, as lengthened or shortened by Tight/Loose, so a host never cuts a release short.
- **The editor: a Main page and an Advanced page** — Main holds the controls that shape a bass in seconds: voice mode, Weight, Dark/Bright and Clean/Violent, Mass, Bass Morph, Depth, Body and Edge, the Anchor waveform and level, Drop, Glide, Fold, the Motion source, Morph Behaviour and Edit Target. Advanced holds the rest in three tabs: Sections, Modulation and Settings. The window is a fixed 960 x 600 and every control has a tooltip.
- **A live harmonic spectrum** — The bars show the harmonics of the note you are playing, as you play it, with the Anchor shown on its own. When you play chords it shows the most recent note while that note sounds, then falls back to the one before. The display never changes the sound. In a host that offers neither VST3 data exchange nor a run loop (a bare test harness, for example) the spectrum stays empty.
- **Bass Morph in the editor** — Compare buttons (A, A-B, B) audition either endpoint without moving Morph Position, and Copy A to B / B to A copies one endpoint over the other. Each endpoint can be given a name (up to 31 bytes of text: 31 plain letters, fewer accented or non-Latin ones), saved with the project, and shows three words describing its shape, colour and force, such as Round, Warm, Clean. When Anchor Morph Mode is Hold and you edit B, the Anchor controls dim and read "Held at A": they still edit B, but the Anchor you hear stays at A.
- **Macro highlight and rings** — Hovering over or moving a Personality macro highlights the controls it acts on. A ring around each of those knobs shows how far the macro pushes it; the knob itself stays where you set it.
- **Zoom** — 100, 125, 150 or 200 %, chosen in the header or in the Settings tab. The zoom is kept for the session and is not saved with the project.
- **Endpoint names are saved** — The saved state grows to 626 bytes (format version 3) to hold the two names and, after them, the Morph Modulation block (its nine controls); each endpoint holds Stiffness and Phase. Projects saved by earlier builds still load, with the endpoints named A and B and Morph Modulation at its defaults (Source Off).
- **Morph Modulation** — Bass Morph can now move by itself. One global source, shared by every voice and outside both endpoints, moves the morph to clamp(Morph Position + Amount × source, 0, 1); Morph Position itself, and what presets and projects save, stay as you set them. Five sources: Off (the default), Envelope (Attack, Decay, Sustain; it restarts from 0 on every note-on the instrument accepts, in Mono and in Poly, and with no release it rests at Sustain until the next note), Cycle (six shapes, free rate or synced to the host tempo, free-running so a new note never makes the morph jump), Velocity (the latest note-on's velocity, held through note-offs) and Mod Wheel. With Mod Wheel as the source and a non-zero Amount, the wheel moves the morph and stops pushing Mass; at Amount 0 it keeps pushing Mass, so the wheel is never dead, and channel pressure pushes Mass with every source. COMPARE A or B plays the pure endpoint without the modulation, while the sources keep running so A·B resumes the gesture. The movement passes through Morph Ramp Time. Source and Amount sit in the Main page's Bass Morph band, all nine controls in the Advanced page's Modulation tab, and a marker on the Main page's Morph Position slider shows the morph position you actually hear. Presets that show it off: Poly Swell, Poly Spread, Poly Ignition and Rectified Floor (Envelope), Tidal Fold (Cycle), Struck Fold (Velocity) and Long Tail (Mod Wheel).
- **Stiffness and Phase** — Two core controls on the Advanced page, stored per endpoint so Bass Morph travels between them. Stiffness bends the upper harmonics sharp of the harmonic series, as a stiff string or a metal bar does, for a metallic, bell-edged bass; the fundamental stays exact, so the Anchor stays locked to it, and higher notes are stiffer, as on a piano. Phase turns every harmonic above the fundamental by up to a quarter cycle: the clean spectrum stays the same, but the wave grows peakier (up to about 6 dB more crest factor), so Harmonic Fold and Character bite harder. A Phase change on a held note glides over at most 100 ms with no click. At 0, both leave the sound exactly as before. Two new factory presets show them off: Stiff Wire and Phase Bite.
- **Registered across the repository** — CI build and test lanes, release packaging and installers, nightly valgrind, clang-tidy, the CPU, shard and close-lane runners, the changelog and specs-index tools, and the root documentation all know about Profundum.
- **73 factory presets in seven categories** — Sub (12), Resonant (8), Harmonic (10), Driven (15), Plucked (8), Animated (9) and Kicks (11); five store POLY with 4 voices for chords. The Kicks are one-hit drums that decay to silence, each with a pitch drop onto the played note: two 808 booms (a tuned one and a deep, clean one), a punch kick, a club kick, a folded kick, a long sub boom, a tight techno kick, a rebound kick, a gabber kick, a hardstyle kick and a lo-fi kick. Each preset leads with one lever of the engine and was authored against a measurement: a render of the preset as stored against the same preset with that lever switched off, so a preset that claims a feature makes it audible. Every preset is checked for mono compatibility, for staying under the output ceiling at full Mass, and for a level within 4 dB of the library median. The presets are generated from the plugin's own parameter surface and installed with the plugin. Every preset is designed on both endpoints: A uses the whole instrument around its lead lever (all six Character algorithms, Harmonic Fold, every Anchor waveform, the three image modes, pitch drop), and Bass Morph travels to a second designed sound at B that sits within 3 dB of A's level, so sweeping Morph changes the sound, not the volume.
- **Preset browser** — A PRESETS button in the header opens the preset browser, with an All tab, one tab per category and its own save dialog. Loading a preset restores the whole saved sound, both endpoints, the endpoint names and the random seed included, also while a note is held. The selected preset's description is shown under the list.
- **User manual** — `MANUAL.md`, with an HTML page under `docs/`, covers the signal flow, every control by its on-screen name, the Anchor / Mass split, Bass Morph with Edit Target and Compare, the Personality macros, and the factory library by category with a one-line description of each preset.
- **Hover help on every control** — Each control's tooltip says how to use it: its range or options and what you will hear. The stereo-field controls also state, in plain words, that the sub stays centred and mono-safe.
- **Signal flow diagram** — The documentation site has a diagram of the whole instrument: the control layer, the per-voice chain with the Anchor on its own path, and the global chain to the output.
- **Version in the editor** — The plugin version is shown under the PROFUNDUM title in the header.
- **Update check** — When the editor opens, Profundum checks online for a newer version, at most once a day, and shows a banner across the top of the window when one exists. A Check for Updates button in the Settings tab checks right away.

### Known limitations

- Host sample rates outside 22050 Hz - 192 kHz are refused; the plugin stays silent at such a rate.
- Velocity is not read.
- In a Linux host that offers no run loop (so the SDK timer cannot run), a value the host changes without the controller seeing it shows on the parameter display only at the next Edit Target switch, state save / load or (de)activation. Hosts that provide the run loop refresh it as on the other systems. The sound and the saved state are always current.
