# Changelog

All notable changes to Vorago will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Fixed

- **A note plays at its written pitch for every Inharmonicity** *(shared DSP)* — The control raised the whole note: about 13 cents at the default setting and up to 83 at the maximum. It now stretches only the overtones, so a patch with Inharmonicity above 0 sounds lower than before, in tune with other instruments.
- **The partials that the bloom adds sound at the interval they were given** *(shared DSP)* — Inharmonicity treated each of them as a high overtone, so they came out far too high.
- **Changing the Seed under a held note no longer restarts its partials with a click** *(shared DSP)* — The sounding partial cloud runs on, and the next note takes the new Seed.
- **Notes on the Glass, Strings, Metal Plate, Chamber and Ice bodies begin near the level they settle at** *(shared DSP)* — On the first note after the host restarts audio, and on a note that takes over a sounding voice, these bodies start from a stored input gain and then adjust it. That gain now fits the tuned cloud and is 2 to 7 times lower. With a 1 second attack and default settings, the second second of such a note was 5 to 9 dB louder than the held note; it is now within 4 dB of it. *Strung Abyss* swells in later: such a note is about 15 dB softer for its first 20 seconds and ends at the same level.

## [1.1.5] - 2026-12-28

### Fixed

- **With two editor windows open, the preset browser opens in the window you clicked** *(shared editor)* — It always opened in the window that was opened last, and once either window was closed it no longer opened in the other one.
- **With two editor windows open, the Gravity macro shows "inert" in both** — When Resonance Anchor changed, only the window that was opened last updated the knob's tooltip and its label. The other one kept the old text.
- **Closing one of two editor windows no longer freezes the Gravity display of the other** — Whichever window was closed, the one that stayed open no longer followed Resonance Anchor.
- **Closing the editor in the middle of a drag ends the edit** *(shared editor)* — The host was never told that the change was over.

## [1.1.4] - 2026-12-19

### Fixed

- **The Audio Unit opens on macOS** *(macOS installer)* — The Audio Unit installed by the macOS installer could not be opened: auval reported "OpenAComponent: result: 4" and hosts such as Logic Pro could not load it (user report). The installer shipped the plugin binaries without their execute permission, and the Audio Unit's code signature no longer matched its contents. The installer now ships the plugin exactly as built, and every release opens the installed Audio Unit with auval before it is published. The VST3 was not affected.

## [1.1.3] - 2026-12-14

### Fixed

- **Dropdown lists opened away from their control on Linux when the editor was zoomed** *(shared editor)* — At any zoom above 100 % a list opened at the zoom factor times its position, pushed back only by the window edge: at 150 %, a dropdown in the middle of the editor opened its list at the right edge. The GUI library placed its Linux menus in window pixels where the editor's unzoomed coordinates were expected. Lists now open at their control at every zoom level. Windows and macOS were not affected.

## [1.1.2] - 2026-12-12

### Changed

- **Spectral stages keep their FFT sizes and latency in milliseconds at every sample rate**, so they sound as at 44.1 kHz.
- **Channel pressure follows the engine's 64-sample tick at its own sample offset** instead of once per buffer; dense channel-pressure passages differ by up to 2 dB in one band.
- **The body's level follower no longer jumps with the note's phase**, so low notes on bodies like Ice Shelf hold a steady level from note to note and sound the same at every sample rate. Many presets come in fuller over their first seconds, up to about 8 dB on Chamber Drone; the settled level is unchanged.

### Fixed

- **Automation, pedal and controller values no longer depend on the host's buffer size** — parameters are delivered by class (stepped values at their exact sample, continuous values on the engine grid).
- **The tidal fog of the smear no longer jumps when the host buffer does not end on the control grid.**
- **At high sample rates, noise colours, resonance glides, noise-filter wander and the noise bus stereo width behave as at 44.1 kHz.**
- **Reconfiguring the plugin after automated playback renders like a freshly loaded instance.**
- **Glass, Metal Plate and Ice bodies settle on the exact note pitch at every sample rate.** Their modes could stop up to half a cent short, by an amount the sample rate decided; on Ice Shelf a mode beside the note's 41st partial rang up to 11 dB louder at 96 kHz than at 44.1 kHz.
- **The Radio Static noise keeps its brightness above 44.1 kHz** — its low-pass now keeps the response it has at 44.1 kHz at 88.2 to 192 kHz.
- **The first note after the sound has died away is voiced like a fresh instance** — the engine no longer keeps the previous voice assignment once everything is silent.

## [1.1.1] - 2026-12-01

### Fixed

- **Saving a preset from the preset browser left an empty file** *(shared preset browser)* — In hosts that do not let the editor reach the audio side of the plugin (Plugin Buddy, for one), the save wrote a 0-byte preset. The preset is now written by the audio side itself, so it holds exactly what the project would save, in every host.
- **Loading a preset from the browser sent every parameter to the host as an edit** *(shared preset browser)* — A browser load now goes through the same path as opening a project: the host sees one change instead of a flood of edits.
- **A failed save could wipe the preset being overwritten, and a failed load was silent** *(shared preset browser)* — A failed save no longer leaves an empty file or destroys the existing preset; the save dialog stays open and shows the error. A failed load now shows "Load failed: ..." in the browser.

### Changed

- **A preset or project that is cut short, or holds an invalid value, loads defaults for the affected settings** — Before, those settings kept whatever the instance had, so the same file could sound different depending on what was loaded before it. The editor and the audio now read a saved state the same way and always agree. A file Vorago cannot read at all (from a newer version, or empty) is still refused and changes nothing. The 43 factory presets are unchanged.
- **Presets are limited to 16 MB** *(shared preset browser)* — A preset over the limit is refused on save (no file is written) and on load, with the reason shown in the browser. Projects are not limited.

## [1.1.0] - 2026-11-29

### Added

- **Editor zoom** — A **Zoom** menu in the header, right after the preset button, sets the editor to 100, 125, 150, 175 or 200 %. Vorago remembers the size on this computer, so every new Vorago opens at it; it is not saved with the project or presets. On high-resolution displays it scales on top of the system's own display scaling. The Gain and Saturation sliders are a little narrower to make room.

## [1.0.7] - 2026-11-25

### Fixed

- **Reopening the editor on Linux crashed the host, opened it black or drew it without text** *(shared editor)* — The GUI library closes its display connection when the last editor closes but left its drawing state for that connection behind; a later editor could inherit it, and the host aborted or the editor drew without its labels (seen in Carla and Ardour). That state is now cleared before the connection closes. The editor also stayed black after a reopen until its window was moved, because display events already received were not handled until new ones arrived; they are now handled while the editor is open.

## [1.0.6] - 2026-11-24

### Fixed

- **Opening the editor crashed Carla on Linux** *(shared editor)* — Carla hands a plugin its event loop only through the editor window, which left the GUI library without one, so opening the editor crashed the host. The editor now takes the event loop from its own window, keeps it working while several instances have their editors open, and lets go of it when the last editor closes. Hosts that worked before are unaffected.

## [1.0.5] - 2026-11-23

### Fixed

- **Notes held by the latch or the sustain pedal kept sounding after a browser preset load** — Loading a preset from the preset browser only changed the controls; the sound engine's own load code never ran, so latched and sustained notes from the previous preset carried on into the new one. A browser load now runs the same code as a project reload: it releases those notes and resets sustain and channel pressure. Older presets and projects are also converted by one shared routine on both paths, so they load the same way from the browser and from the host.

## [1.0.4] - 2026-11-10

### Fixed

- **The Cavern reverb and the body's decay cloud ignored the fraction of their delay times** — Their diffusers' allpass interpolation worked out to a whole-sample delay. It is now a true fractional allpass. The textures change subtly and some presets come out quieter; of the presets measured, Chamber Drone by 3.4 dB, Cathedral Void by 1.2 dB and Glass Sphere by 0.7 dB.
- **Ice Shelf, Slow Bloom and Spore Drift lost some of their character to that fix** — Each is built around one feature, and with the corrected diffusers it came through less clearly. One setting per preset brings it back. Ice Shelf and Slow Bloom: Cloud Spectral Gravity +0.10 → +0.50, which stretches the drone's partials, so Ice Shelf's icy body rings through again and Slow Bloom's budding partials stand out from the drone again. Spore Drift: Noise Wake 75 % → 50 %, so the granular dust stands apart from the rest of the drone again and its spores' backward-drifting ghost grains come through. Levels move by under 0.5 dB at each preset's loudest moment; over the whole note Ice Shelf is about 1.6 dB louder and Spore Drift about 0.5 dB louder.
- **Five more presets lost a defining feature to that fix, or ran slightly too hot** — Wind Through Basalt: Ghost Peak Level 15 % → 5 %, so the wind and hiss lead again instead of the ghost layer. Fogbound: Space Mix 90 % → 100 %, so the fog swallows the drone fully again. Steam Vent: Ecology Mix 70 % → 90 % and Loop Gain 54 % → 90 %, so its high-passed, whistling feedback loops are heard over the hiss. Teeming: Ecosystem Depth 15 % → 20 % and Event Rate 0.20 x → 0.14 x, so the colony is heard waking slowly and feeding on the drone. Stone Gravity: on one of the four seeds it is checked at, its loudest 10 seconds sat 0.06 dB above the −6 dBFS ceiling; its Master Gain is now −0.5 dB. Each preset's loudest moment moves by under 0.7 dB; Teeming's peaks rise by about 2 dB.
- **Choir of Absence ran slightly too hot on some seeds** — On one of the four seeds it is checked at, its loudest 10 seconds sat 0.4 dB above the −6 dBFS loudness ceiling the factory presets keep to. Its Master Gain is now −5.1 dB, which brings every seed below the ceiling with a small margin. The output limiter already held its peaks, so what you hear is a less squeezed sound: about 3 dB quieter on average and about 1 dB quieter at its loudest.
- **The reverb's feedback mix was not the same on every platform** *(shared DSP)* — The Cavern reverb morphs between three mixing matrices, and part of that morph has no single natural path; which one it took was decided by tiny rounding differences in how each compiler builds the plug-in, so the Windows, macOS and Linux builds mixed their reverb lines differently (on Linux a dark Cavern setting let its low end die away about a quarter faster). The morph now follows one fixed path on every platform. The reverb texture changes subtly on all three; every factory preset stays within the loudness and stability checks the presets are held to.
- **A possible crash when a host shut Vorago down with its window still open** — If a host shut down the plugin's controller before closing the editor window, the update banner kept checking for updates, twice a second, through memory that had already been freed, which could crash the host. The update check now stays alive until the window is gone.
- **A possible crash when opening the preset browser after a host shut Vorago down with its window still open** — In the same situation, clicking Presets read the preset list through memory that had already been freed, which could crash the host. The preset list now stays alive until the window is gone.

- **Long preset descriptions were cut off in the preset browser** — The description under the preset list was a single line, so a long one ended mid-word at the edge. It now wraps onto up to three lines, ending with "…" if it is longer still, and hovering over it shows the whole text.

### Changed

- **Built with VST3 SDK 3.8.1.**

## [1.0.3] - 2026-11-02

### Fixed

- **The AUv3 version ran only on Apple Silicon** — In the macOS installer, the AUv3 app (`Vorago AUv3.app`) and the extension inside it were built for Apple Silicon only, while the VST3 and AU beside them were universal, so on an Intel Mac the AUv3 version did not load. Both are now universal (Apple Silicon and Intel), like the rest of the package.
- **The update check never worked on Linux** — The check could not fetch over https, so the update banner never appeared on Linux. It now fetches through the system's libcurl (`libcurl.so.4`, or `libcurl-gnutls.so.4`), loaded when the check runs; on a system without libcurl the check stays silent, as before.

## [1.0.2] - 2026-10-25

### Added

- **Preset descriptions in the browser** — The preset browser shows the selected preset's description on a line under the list, so you can read what a preset is built around before loading it. Every factory preset has one.

### Fixed

- **The plugin bundle reported version 0.8.0** — The bundle's `moduleinfo.json` (and, on macOS, the version Finder shows for the bundle) carried the shared build's version 0.8.0 instead of the plugin's own. It now matches the version shown in the editor. Hosts never used this value for anything audible; it matters for tools that list installed plugins.

## [1.0.1] - 2026-10-11

### Added

- **Update check** — The editor now checks for a newer version when it opens, at most once a day, and shows a banner with a download link when one is available. A Check for Updates button at the right of the header runs the check on demand. The same check Iterum, Disrumpo, Innexus and Ruinae already run; the sound is unchanged.
- **Version shown in the editor** — The plugin version is drawn at the right end of the header, so the installed build can be read off the window.
- **"- Init -" preset** — A factory preset that returns every parameter to its default. It lives in a new Init category that leads the preset browser, and its name sorts first in the All tab. The seven showcase categories and their 42 presets are unchanged.

## [1.0.0] - 2026-10-06

The first public release: the factory library. Every one of the 42 presets was
authored against a measurement — a long render of the preset as stored against
the same preset with its named feature switched off — so a preset that claims
a feature makes that feature audible, and every preset holds its level over a
seven-minute hold. The parameter surface and the editor are the 0.2.0 ones; what
changed is the library, two ecosystem rule knobs, the state format that carries
them, and the plugin telling the host how long its tail is.

Be patient with it. Vorago is slow by design: hold the note. In most presets
the first sound takes several seconds to surface and the drone keeps swelling
for about two and a half minutes (the default attack runs 155 seconds); Sudden
Chasm, Growth Ring and Slow Bloom are the faster ones. A note that starts in
near silence is the instrument working, not a fault.

### Added

- **42 factory presets in seven categories** — Drones, Abyss, Caverns, Organisms, Machines, Textures and Ghosts, at least three per category. Each preset leads with one feature of the engine (a section, a concept macro, a colony route, a body material, a noise model, a growth envelope or an attack span) and carries the others as secondaries. The presets are generated from the plugin's own parameter surface and installed with the plugin.
- **Ecosystem Sync and Self Affinity** — Two rule knobs on the Life page (IDs 901 and 902) that shape the colony itself: how strongly the agents fall into step with one another, and how much each agent keeps to its own kind. Both are saved with the project.
- **Tail length** — The plugin reports its tail to the host (the cavern's decay plus the release), so offline renders and freeze-tail bounces are not cut short.
- **Freeze as a gesture** — Freeze holds the cavern's current field for as long as it is on; play a note, let the drone bloom, engage Freeze and the space hangs while the voice keeps singing into it. Cathedral Void is built around it.

### Changed

- **State format v3** — 436 bytes: the 0.2.0 stream plus the two rule knobs. Projects saved with 0.2.0 and 0.1.0 load unchanged; the new knobs take their defaults.
- **Default ghost level is 0** — The ghost layer is silent unless a preset or the user raises it; presets that depend on it set it explicitly.
- **Engine levels retuned so every feature is audible** (Phases 13b and 13c, measured preset by preset): the ghost layer carries a 21 dB make-up, the feedback ecology a 30 dB wet make-up, the breathing and tidal life lanes a gain of 3 with a 0.8 tidal rate, the colony child gain is 1.5 and Fog now also decoheres the smear; the attack reshapes as a quartic rise so slow swells are heard growing; the ecosystem agent state exposes its sync rate and self affinity. Presets saved with 0.2.0 will sound louder in those layers.
- **Ghost density and event triggers add** — With Ghost Event Triggers on, the triggered grains add on top of the density scheduler instead of replacing it.

## [0.2.0] - 2026-09-26

The first release you can actually design sounds with. It covers two pieces of
work: the full parameter surface (Phase 12), which had no release of its own,
and the real interface (Phase 13) that replaces the placeholder editor. The
twelve macros now do what their names say, every engine setting worth turning
is exposed and saved, and the editor puts the macros around a live view of the
ecosystem that is making the sound.

### Added

- **Every engine parameter is exposed** — 108 registered parameters, 106 of them saved with the project, across cloud, noise, resonance, ecology, sub, smear, events, ecosystem, body, space, envelope, bloom, ghost and life. Time, frequency and rate controls use a log taper, so the useful range isn't squeezed into the first few degrees of the knob; levels, amounts and bipolar controls stay linear.
- **Seed** — A list of 16 curated seeds for the ecosystem. Changing it while a note sounds reseeds straight away, so you hear the habitat reorganise instead of waiting for the next note. Renders are still a pure function of the saved state and the notes played.
- **Output Saturation** — The amount of the engine's output-stage saturation is now a parameter in the header, instead of a fixed setting.
- **Sustain pedal and channel pressure** — CC64 holds notes until the pedal lifts. Channel pressure is added to the Pressure macro, so leaning on the keys pushes the drone without moving the knob. Neither is saved; they are performance controls.
- **The interface** — A fixed 1100 × 760 window built around the idea, not the engine: the twelve macros as large knobs either side of the ecosystem view, then seven pages (Cloud, Noise, Resonance, Body, Sub / Smear, Space, Life) for everything underneath. Every saved parameter has exactly one control.
- **The ecosystem view** — A live picture of the agents inside the sounding voice. Each agent glows with its energy, the links between agents fade in and out with how much they exchange, and the whole habitat dims as the voice releases. A small count shows how many voices are sounding.
- **Preset browser** — A button in the header opens the preset browser, with its own save dialog, reading the `Drones` category.
- **Gravity tells you when it does nothing** — Gravity only acts when the Resonance Anchor is set to Hybrid. In any other anchor mode the Gravity knob's label and tooltip say it is inert. The knob still moves and is still saved; it is just honest about it.

### Changed

- **The twelve macros are live** — Darkness, Age, Density, Movement, Gravity, Entropy, Pressure, Weight, Fog, Life, Depth and Mass now drive the engine. At their defaults the plugin sounds as 0.1.0 did.
- **State format version 2** — Projects and presets saved with 0.1.0 still load; the new parameters come up at their defaults.

### Known limitations

- No factory presets ship yet; the `Drones` category is still empty. The library is Phase 14.
- The window is fixed at 1100 × 760 and cannot be resized.
- The ecosystem view follows the newest note only. When several notes sound, the older voices keep playing but are not drawn.
- No per-note MPE; channel pressure is the only pressure input.

## [0.1.0] - 2026-09-24

First cut of the plugin. Vorago has existed since Phase 1 as a set of KrateDSP
components with unit tests and no way to play them; this release wraps the
finished engine in a VST3 you can load, hold a note on, and hear. The sound
design surface is deliberately not here yet — this is the scaffold the parameter
work (Phase 12), the interface (Phase 13) and the factory library (Phase 14) are
built on.

### Added

- **Vorago is a plugin** — A registered VST3 instrument (`Vorago.vst3`, AU `aumu`/`Vrgo`/`KrAt`, bundle `com.krateaudio.vorago`) with one event input and one stereo output. Holding a note runs the whole drone engine per voice, then the cavern reverb, then the engine's output stage, so the limiter is the last thing the audio meets and the cavern tail is inside the instrument rather than bolted on behind it.
- **Two global controls** — Master gain (smoothed, so moving it never zippers) and voice count (1-6, four by default). Both are saved with the project.
- **Twelve macros: Darkness, Age, Density, Movement, Gravity, Entropy, Pressure, Weight, Fog, Life, Depth, Mass** — Present, saved and restored, and shown in the placeholder editor, but **inert in this release**: moving them changes nothing you can hear. They ship now so that the parameter IDs, the defaults and the saved state are fixed before anything depends on them; Phase 12 wires them to the engine.
- **Presets scan the `Drones` category** — The preset browser is live and reads `Krate Audio/Vorago/Drones`. The category ships empty; the factory library is Phase 14. The name is permanent — later releases add categories beside it and never rename it, because a rename orphans every preset saved against it.
- **3072 samples of reported latency** — Constant at every sample rate: the engine's spectral smear (2048) plus the cavern's spectral diffusion (1024). The plugin reports its delay so the host can compensate.

### Known limitations

- The editor is a placeholder: one panel of stock controls, enough to prove the parameter wiring. The real interface is Phase 13.
- Only the two global parameters and the twelve macros are exposed. Every engine parameter is Phase 12.
- No output soft-limit switch; the engine's limiter is always on.
- No MPE, channel pressure or sustain pedal (CC64). Only note-on and note-off are read; these arrive in Phase 12.
- No factory presets ship.
