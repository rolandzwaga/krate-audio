# State-path audit: release-notes draft

Draft for review. Nothing here is in a CHANGELOG or `version.json` yet. Every line comes from a commit message in
`git log main..fix/state-paths` and cites it. Lines marked **check** need a decision or a fact verified before they
go into a CHANGELOG.

Vorago's Phase 5 task (T9.6) is not committed yet, so Vorago's section lists only what is on the branch today.

## All plugins (shared preset code)

- A failed preset save no longer leaves an empty file or wipes the preset being overwritten. The save and overwrite
  dialogs stay open and show the error. (b7726255)
- Presets saved from the browser are limited to 16 MB. A preset over the limit is refused on save (no file written)
  and on load. A failed load now shows "Load failed: ..." in the browser instead of failing silently. (64d69ad7)
- The preset browser saves exactly what the plugin itself would save for the project, and loads a preset through the
  same path as a project load: the host sees one change instead of a flood of parameter edits.
  (a1dc9d4f, then per plugin below)

## Iterum

- Fixed: saving a preset from the browser wrote a 0-byte preset in hosts that don't expose the plugin's processor
  to its editor (confirmed in Plugin Buddy). (4a55c7af, b7726255)
- Fixed: loading a preset from the browser no longer sends every parameter to the host as an edit. (4a55c7af)
- Changed: an older preset or project that lacks newer settings loads those settings at their defaults, instead of
  keeping whatever the instance had before. (3ab09551)

## Disrumpo

- Fixed: every preset saved from Disrumpo's preset browser, in every release since the preset system (up to and
  including 1.2.0), was saved without its sound: the file held no state and failed to load. Presets saved that way
  cannot be recovered; new saves work. (8287b851)
- Fixed: loading a preset from the browser no longer sends every parameter to the host as an edit. (8287b851)
- Fixed: saving and reloading a project or preset no longer nudges about 20 settings (sweep, LFO and modulation
  rates and times) by a tiny amount each time. (9ab188b2)
- Fixed: a crossover the current band count doesn't use keeps its saved frequency (a 3-band preset's unused
  crossover came back as 7071 Hz instead of 6000 Hz). (bbcd3875)
- Fixed: Bias, Folds and Bit Depth from presets made with older Disrumpo versions (state v6-v8) held for one load,
  then fell back to defaults after the next save and reload. (012f806b)
- Fixed: for very old presets without a sweep section, the editor and the audio now agree on the Sweep Width
  default (1.5 octaves). (8841f90a)
- Factory presets are rewritten in the new format; they sound the same (39 have an output gain one float step
  different, inaudible). (0a89149e, 012f806b)
- **check:** projects and presets saved by this build are state version 14 (factory presets in 1.2.0 were version
  10). Confirm how an earlier Disrumpo handles a newer version before stating compatibility. (012f806b)

## Ruinae

- Fixed: saving a preset from the browser failed in hosts that don't expose the plugin's processor to its editor,
  leaving an empty file. (0fb9b901, b7726255)
- Fixed: loading a preset from the browser no longer sends every parameter to the host as an edit. (0fb9b901)
- Fixed: the editor now shows what the audio uses for an older state that ends early: Modulation Type Phaser (when
  the state has no modulation-type setting) and Velocity > Amp 0. Such a preset loaded from the browser is no longer
  reported as failed. (92238ef3)
- Minor: the arp's Free Rate, Gate Length, Swing and Slide Time shown after a load now match the stored values
  exactly. (8f4c024b)

## Gradus

- Fixed: saving a preset from the browser failed in hosts that don't expose the plugin's processor to its editor,
  leaving an empty file. (43728b7b, b7726255)
- Fixed: loading a preset from the browser no longer sends every parameter to the host as an edit. (43728b7b)
- Changed: the Markov preset is no longer automatable. Host automation and preset loads no longer rewrite the 49
  matrix cells; only picking a preset in the Markov editor does. The dropdown shows Custom when the cells no longer
  match the selected preset. (ddd33365)
- Changed: Range Mode's default is now Clamp, which is what Gradus actually ran (the control showed Wrap).
  (19582324)
- Changed: an older preset that lacks newer sections loads those sections at their defaults, also over an instance
  that had a pattern. (19582324)
- Factory presets are rewritten in the current format (state version 3); their content is unchanged. (1bc448c3)

## Innexus

- Fixed: saving a preset from the browser failed in hosts that don't expose the plugin's processor to its editor,
  leaving an empty file. (f81f7e9a, b7726255)
- Fixed: loading a preset from the browser no longer sends every parameter to the host as an edit. (f81f7e9a)
- **Sound change:** 39 factory presets now play their intended resonance decay, modulation rates and evolution
  speeds. These were mis-scaled before: for example, 0.15 Hz played at 7.13 Hz, and a 0.08 s decay played 0.33 s.
  The full old -> new list is in 7af0c081. Strings/Bowed_Cello, the screenshot preset, is one of them. (7af0c081)
- Changed: Innexus saves its state as version 3, and a saved project reloads exactly. Older projects and presets
  load as before. Where an older state lacks newer settings, they load at their defaults instead of keeping the
  instance's previous values. (214bdf7f)
- Limit: analyses longer than about 40 minutes of audio can be saved with the project but not as a preset (16 MB
  preset limit). (64d69ad7)
- **check:** as for Disrumpo, confirm how an earlier Innexus handles a version-3 state. (214bdf7f)

## Membrum

- Fixed: kit and pad presets are saved by the audio side, so they hold exactly what plays. A kit saved before audio
  processing had started stored wrong Body Trim values on every pad. (b23488cd)
- Fixed: loading a kit or pad preset from the browser goes through the same path as a project load; the host sees one
  change. (b23488cd)
- Factory kits are stored exactly as the plugin plays them; no audible change. (8ef4b5ea)

## Seraphis

- Fixed: saving a preset from the browser failed in hosts that don't expose the plugin's processor to its editor,
  leaving an empty file. (f3a60f4a, b7726255)
- Fixed: a preset with edited morph slots, loaded from the browser while audio was running, could reset all four slots
  to their factory states. It now loads like a project. (f3a60f4a, 07f5b8e1)
- Fixed: a preset whose spectral data is damaged now plays the factory state its slot selects, matching the dropdown
  (it used to keep playing the previous slot's sound). (dc42f1b5)
- Changed: an older preset or project that lacks newer settings loads those settings at their defaults, instead of
  keeping whatever the instance had before. (dc42f1b5)
- Minor: a state with an invalid version (0 or negative) is now refused from the browser as well as from a project.
  (f3a60f4a)
- **check (open question):** a preset from before Phase 11 has no partials block, so loading it keeps the
  instance's partial edits on the new sound. Not settled; parked for your ruling. (dc42f1b5)

## Vorago

- Fixed: saving a preset from the browser failed in hosts that don't expose the plugin's processor to its editor,
  leaving an empty file. (ea5b8871, b7726255)
- Fixed: loading a preset from the browser no longer sends every parameter to the host as an edit. (ea5b8871)
- **check:** T9.6 (one reader) is still in progress on lane B; add its lines when it lands.

## Profundum

- Fixed: saving a preset from the browser failed in hosts that don't expose the plugin's processor to its editor,
  leaving an empty file. (5db3c510, b7726255)
- Changed: loading a preset from the browser goes through the same path as a project load; the host sees one change.
  (5db3c510)
