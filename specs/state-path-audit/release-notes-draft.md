# State-path audit: release-notes draft

Draft for review. Nothing here is in a CHANGELOG or `version.json` yet. Every line comes from a commit message in
`git log main..fix/state-paths` and cites it. Lines marked **check** need a decision or a fact verified before they
go into a CHANGELOG.

The last two sections are not release notes: decisions the orchestrator took overnight for you to confirm, and the
questions still waiting for you (from `F:\projects\state-paths-ledger.md`).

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
- Changed: loading a preset or project saved before the partial editor existed now clears the instance's per-partial
  pan and mute edits, in the sound and in the editor, instead of keeping them on the new sound. (e13a4699)

## Vorago

- Fixed: saving a preset from the browser failed in hosts that don't expose the plugin's processor to its editor,
  leaving an empty file. (ea5b8871, b7726255)
- Fixed: loading a preset from the browser no longer sends every parameter to the host as an edit. (ea5b8871)
- No other user-visible change: the editor and the audio now read a saved state with one shared reader. A state
  that is cut short or holds an invalid value keeps the instance's previous values on both sides, as Vorago's spec
  requires today (see "Waiting for you" below). The 43 factory presets are unchanged. (b64dfa7e)

## Profundum

- Fixed: saving a preset from the browser failed in hosts that don't expose the plugin's processor to its editor,
  leaving an empty file. (5db3c510, b7726255)
- Changed: loading a preset from the browser goes through the same path as a project load; the host sees one change.
  (5db3c510)

## Decided overnight by the orchestrator, for you to confirm

Each was taken while you slept, under the overnight rule (park questions, keep working). Each can be reversed.

1. **Iterum:**
   - `plugins/iterum/src/parameters/pattern_freeze_params.h` is deleted. Nothing included or compiled it (orphaned
     since b8fcd9de), and the one-reader check named its stream reader.
   - A field an older state lacks loads at its default in both the editor and the audio, instead of each keeping
     its current value (the Ruinae R-212 precedent). (3ab09551)
2. **Seraphis, damaged spectral payload:** a payload the stream lacks or that is rejected takes the factory state of
   the slot the stream selects. Before, it took the factory state of the processor's current slot, so the sound did
   not match the dropdown. (dc42f1b5)
3. **Gradus Markov, the reverse direction:** you ruled that host automation and preset loads never fan the Markov
   preset out to the cells. The orchestrator applied the same rule to the reverse direction: a cell edit flips the
   preset to Custom only when made in the Markov editor, and host automation of a cell edits nothing. The
   cell-direction test's red was not run on its own (said in the commit). (ddd33365)
4. **Disrumpo Sweep Width default:** one constant, 2/7 normalized (exactly 1.5 octaves), for the editor and the audio.
   Before: the editor used 2/7 and the audio 0.286. (8841f90a)
5. **Ruinae Velocity > Amp:** a state without the field loads 0. That is the reader's migration rule: velocity never
   reached the amp before, so old states keep their sound. (92238ef3)
6. **Membrum pad presets and the lint:**
   - The pad-preset reader (`readPadPresetBlob`) is exempt from the one-reader check: it reads a pad preset, not the
     component state. (796f2aac)
   - A preset-browser load that reaches such an exempt reader need not reach `readComponentState`. (05156171)
7. **Final checks deferred to the end of Phase 5:** run-cpu-tests, pluginval for all 9 plugins, the Innexus
   screenshots, the clang-cl fast-math proxy on disrumpo_tests and innexus_tests, and a final tidy `-Base main`.
   (831c5a43)
   - Done:
     - the fast-math proxy on both suites;
     - pluginval for 8 plugins (Iterum, Disrumpo, Ruinae, Gradus, Seraphis, Innexus, Membrum, Vorago);
     - the Innexus screenshots (04242515): only the Decay knob moved, 806 ms -> 1.50 s, as 7af0c081 predicted;
     - the final tidy `-Base main`: 0 after one fix (436c8c35).
   - CPU timing pass, `[long]` excluded (those run nightly), on the cases this branch reaches, one suite at a time:
     - Green: Iterum, Disrumpo, Ruinae, Innexus, Membrum, Vorago.
     - Seraphis: red cases, but **no branch defect**. The evidence:
       - The suite was red twice in a row on this branch. Edit gesture in flight: 226 and 230 µs against a 107 µs
         budget, plus Full polyphony and Cloud frame.
       - A/B against main, alternating: Full polyphony, Cloud frame and Parameter push are red on main too. Edit
         gesture was green on main (−1, −42 µs) and red on the branch.
       - Bisect over four builds, single case: every build swings widely, including the one before any Seraphis
         change (−157 to +187 µs). The branch and the last bisect point have identical Seraphis code and showed the
         same spread over 4 alternating pairs.
       - Full suite, the pre-change build against this branch, 3 runs each: Edit gesture green in all 6. The
         remaining reds land on both builds.
       - The early reds came right after the 41-minute Vorago run.
   - Still open: pluginval, tidy and the timing cases for Profundum (they wait on its ruling, below).

## Waiting for you

1. **Profundum and Vorago: a field missing from a short or invalid state.** Keep the previous value, or load the
   default?
   - Every other plugin now loads defaults. The Profundum and Vorago specs say keep the previous value (Profundum
     FR-044 / FR-045, SC-012, SC-013(c); Vorago C-7, FR-040 / FR-045, SC-010.4).
   - Vorago is committed as keep-previous (b64dfa7e). Switching to defaults later: seed the reader with defaults and
     rewrite about 1 h of tests.
   - Profundum's one-reader task (T9.7) is parked as a stash ("T9.7 Profundum one-reader WIP"; its 73 presets are
     byte-identical). Options:
     - (a) defaults in both editor and audio, and amend the spec: 1-2 h, recommended by lane B and the orchestrator;
     - (b) the reader starts from the current values: half a day, riskier;
     - (c) a hybrid.
2. **Seraphis, the partials block:** a preset from before Phase 11 has no partials block, so loading it keeps the
   instance's partial edits on the new sound. That is committed (dc42f1b5). Resetting to no overrides instead costs
   about 2-3 h: clear the partial positions in HarmonicCloud and the engine, in shared dsp/ code, plus a test.
3. **Follow-ups to offer:**
   - `tools/affected-tests.js`: treat a root-CMake line that only touches a tool target (its link or include lines)
     as not build-wide. Every merge gate in this run had to work around it.
   - `tools/*_preset_generator.cpp` are in no clang-tidy target.
   - `tools/hooks/guard-test-scope.js` read a CMake source-list edit as "changes nothing a compiler sees" and blocked
     a build.
   - Slow shards to split: Membrum's slowest takes about 240 s (median about 50 s); Vorago's
     Vorago_PresetSweep_ShortBounded about 203 s.
   - Seraphis Edit gesture in flight (`ui_perf_test.cpp:1828`): the test subtracts two best-of-trials timings, and
     its run-to-run spread (about −175 to +420 µs) is wider than its 107 µs budget. Measure it with more trials or a
     median of differences. Never loosen the budget.
   - Seraphis timing cases that fail on main or on the pre-change build: Full polyphony (1-2 % over), Cloud frame
     difference, the Parameter push regression check, `ui_perf_test.cpp:1666` and `param_perf_test.cpp:2830`.
   - The Vorago CPU suite takes 41 minutes (Vorago_PresetCpu and Vorago_ProcessorCpu).
   - `tools/run-cpu-tests.js` cannot leave out `[long]`: its filter includes them, and a build-wide change runs them
     all, one after another (63 minutes once). This pass used a scratchpad copy of its loop with `[long]`
     excluded. A switch to exclude them, or narrowing what counts as build-wide (the root-CMake follow-up above),
     would fix it.
