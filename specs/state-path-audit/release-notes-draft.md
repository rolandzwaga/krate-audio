# State-path audit: release-notes draft

Every line comes from a commit message in `git log main..fix/state-paths` and cites it. The CHANGELOG entries and
version bumps were written from this draft (fff9a1eb, 903a8ca4, c4345215). Lines marked **check** need a fact
verified before release.

The last three sections are not release notes: the overnight decisions you confirmed on 2026-12-01, the follow-ups
done that day, and what still waits for you (nothing).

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
- Fixed: switching Latency Mode no longer allocates memory on the audio thread (a possible dropout). Both pitch
  detectors and the long analysis window are now prepared up front. The analysis is unchanged: a render with three
  Latency Mode switches is byte-identical before and after. Cost: about 469 KB more memory per instance in Low
  Latency mode (about 46 KB in High Precision). (f157adfd)
- Fixed: Memory Recall on an occupied slot, and a finished sample analysis, no longer build a message to the editor
  on the audio thread. The editor's ADSR knobs now follow up to 50 ms later. (f157adfd)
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
- Changed: the editor and the audio read a saved state with one shared reader (b64dfa7e). A field that a cut-short
  state lacks, or that holds an invalid value, now loads its default on both sides, instead of keeping the
  instance's previous value. A state refused as a whole (no version, a future version) still changes nothing. The 43
  factory presets are byte-identical. (0a99aac7, your ruling of 2026-12-01)

## Profundum

- Fixed: saving a preset from the browser failed in hosts that don't expose the plugin's processor to its editor,
  leaving an empty file. (5db3c510, b7726255)
- Changed: loading a preset from the browser goes through the same path as a project load; the host sees one change.
  (5db3c510)
- Changed: the editor and the audio read a saved state with one shared reader. A field that a cut-short state lacks,
  or that holds an invalid value (including a rejected morph endpoint or a short name block), now loads its default
  on both sides, instead of keeping the instance's previous value. A state refused as a whole still changes nothing.
  The 73 factory presets are byte-identical. (5f86cb86, your ruling of 2026-12-01)

## Audio-thread allocation guard (all plugins; developer-facing)

Two checks, wired into CI and the commit gate (00b17ab8):

- A runtime probe in every plugin's tests proves that `process()` allocates nothing. It drives the real processor
  through block sizes, transport changes, notes, MIDI controllers, every parameter at its extremes and every
  factory preset, at 44.1 and 96 kHz. A lint fails a plugin that does not run it. Eight plugins passed on the first
  run; Innexus failed and is fixed (above). Limit: the probe counts operator new only. (f157adfd)
- A static lint follows the code `process()` can reach and flags what the probe cannot see: malloc-family calls,
  messages built on the audio thread, and `prepare()` calls that allocate. It also flags allocation, locks, throw
  and I/O. A line known to be fine carries an `rt-alloc-ok: <reason>` marker; five such lines in shared DSP code
  grow only within capacity reserved in `prepare()`. (63162eee, cb32b9cb)
- Its baseline lists 11 entries still open, which lane B is settling:
  - 6 in shared DSP code (Spectral Delay and AmpChannel `prepare()` calls), probably not on the audio path;
  - 4 in Disrumpo (buffers prepared on a clock-factor change);
  - 1 in Innexus (a `prepare()` that runs only if the analyzer emits a different FFT size).

## Decided overnight by the orchestrator, confirmed by you on 2026-12-01

Each was taken while you slept, under the overnight rule (park questions, keep working). You confirmed all seven,
with no reversal.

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
     - Seraphis: red timing cases with no branch defect. Edit gesture passed all 6 full-suite runs on this branch
       and on the pre-change build; the other reds fail on main too. You called them flaky machine results.
   - After your rulings, on the merged branch (9673dece, lane B at 894309c2):
     - pluginval Profundum and Vorago: exit 0;
     - tidy `-Base main`: Vorago 0, Profundum 0 after one fix (6600b836);
     - merge gate GREEN (profundum 128, vorago 109, membrum 65 cases).
   - No CPU run for Profundum or anything else on this branch: you ruled that preset-loading changes don't touch
     `process()`.

## Follow-ups done on 2026-12-01 (you picked them)

- Profundum and Vorago load defaults for a missing or invalid field (5f86cb86, 0a99aac7; above).
- Seraphis: a state without the partials block clears the partial edits (e13a4699; above).
- `tools/affected-tests.js`: a root-CMake line that only touches a tool executable's link or include lines is no
  longer build-wide (b3ca8db7).
- `tools/run-cpu-tests.js --no-long` leaves out the `[long]` renders (b3ca8db7). It now uses a timing reach: state,
  preset, controller and editor work never triggers a timing run, and each changed file is printed with
  `timing: yes/no (reason)` (c61c787a; two false positives lane B found fixed in dde0d1e7).
- `tools/hooks/guard-test-scope.js` no longer reads a CMake source-list edit as "nothing a compiler sees"
  (445d20d8).
- The preset generators have a clang-tidy target, `generators` (part of `all`); its 358 warnings are fixed and the
  generators still write the committed presets byte for byte (cd0c34e8).
- The slowest Membrum and Vorago gate shards are split into smaller cases (894309c2).
- CLAUDE.md describes the timing reach, `--no-long` and the generators target (6bfcd69f).

The 41-minute Vorago CPU suite follow-up is dropped. The Seraphis timing follow-ups became the redesign below.

## Seraphis timing tests (developer-facing)

The noisy Seraphis timing cases now measure paired, interleaved medians instead of differences of best-of minima;
no bound, ceiling, baseline or workload changed (2a93ffdd). Five runs each, old vs new, on one quiet machine:

- Edit gesture in flight: spread 686 µs (1 false red) -> 52 µs, against a 107 µs bound.
- Cloud frame producer: spread 410 µs (3 false reds) -> 13 µs, against a 10.7 µs bound.
- Partial re-push: spread 268 µs -> 15 µs, resolving a real ~94 µs cost against a 286 µs bound.
- Effects table ranking: one false red on a row whose candidates do identical work -> none.
- An injected slowdown just above each bound goes red in each of these four.

Open findings:

- Parameter push, arm 1 (~100 ns, gate 111.55 ns) cannot resolve a ~15 ns regression run to run on this machine:
  the CPU clock moves it about 20 ns between processes, whatever the estimator.
- The cloud-frame bound (10.7 µs, 0.2 % of a block) is about the floor whole-process timing resolves here.
- Parameter push, arm 2: my runs read about 58 µs against its 53.3 µs ceiling, but lane B's pin-era A/B reads about
  40 µs on every build (pin, pre-change and tip); the 58 µs was load.

Full polyphony: lane B's pin-era A/B showed the reds were the machine, not the code (the August code itself reads
18-30 % slower today). The case now gates the chain's time divided by a frozen synthetic DSP calibrator measured
in the same run, against the ratio the August code reads today, times the unchanged 1.15 (64eeb45e). Run to run
the ratio moves 2.4-2.9 % where the absolute time moved 10-13 %. The August code and today's code both pass; a
16 % slowdown goes red. The absolute figure is still printed against the 25 % ceiling (today: over), and the
reference must be re-measured after a compiler change.

## Waiting for you

Nothing.
