# Changelog

All notable changes to Ruinae will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Fixed

- **Opening the editor no longer fills the muted steps of a Euclidean trance gate** — With Euclidean on, opening the SEQ page, or loading a preset or project with it open, set steps you had muted (or that Regen had set to rests) back to full level and changed the project, so the gate stopped gating. The steps now change only when you turn a Euclidean control.
- **The host records and can undo the steps that the trance gate's Euclidean controls and Regen change** *(shared editor)* — They reached the host without the start and end of an edit.
- **The Tape delay no longer builds up to an endless drone at its default Feedback** — Each of its three heads fed the full amount back, so with all heads on the repeats grew from 33 % upwards. Feedback is now the gain of all heads together: the repeats die away below 100 %, as in the other delay types, and above it the delay still self-oscillates. Older projects and presets that use Tape load a Feedback value up to three times as high (more with raised head levels, at most 120 %), so that their tails stay as they were.
- **The Lo Shelf and Hi Shelf filters do what their Gain says, at the set cutoff** — A Hi Shelf cut of 8 dB dug a hole of 40 dB above the cutoff, a cut of 24 dB took only 0.4 dB off at the cutoff, and both shelves drifted away from the cutoff as the gain grew. Both now reach half their gain at the cutoff and run smoothly from one level to the other. This changes the sound of patches that use them with a gain.
- **The Peak filter cuts as wide as it boosts** — A boost was far wider than a cut of the same Gain and Resonance. Patches that use Peak with a gain get a narrower boost or a wider cut.
- **The resonant waveforms of the Phase Distortion oscillator (ResSaw, ResTri, ResTrap) sound for the whole period** — The resonance stopped after its first 1.75 cycles and the rest of every period was silent. At full Distortion it reached 19 % of the period. Patches that use them get brighter and louder, by up to 16 dB for that oscillator.
- **The Chorus is stereo at its default setting** — With 2 voices and a Stereo Spread of 180 degrees (also with 3 voices at 120 and 240, and 4 voices at 90, 180 and 270) the left and right voices were the same ones in another order, so the Chorus was mono. 180 degrees now puts the right voices halfway between the left ones, for every voice count. With one voice nothing changes.
- **The Chorus no longer gets quieter with more Voices** — The wet signal lost 3 to 6 dB with 2 to 4 voices. Patches that use them get that much more chorus.
- **The Phaser sweeps around its Center Freq** — Its notches sat near the top of the spectrum instead (a Center Freq of 1 kHz put one at 21 kHz), so for most settings it only made the sound up to 6 dB louder. Patches that use the Phaser now phase audibly and get quieter, twelve factory presets among them.
- **The Sync oscillator's Reverse mode no longer adds harsh, inharmonic tones** — Every turn and every wave edge was smoothed the wrong way round, so notes from the middle of the keyboard up carried loud aliasing. Patches that use Reverse sound cleaner.
- **The Square and Pulse waves of the Sync oscillator are as clean as its Sawtooth** — Only one of the two edges of each wave was smoothed, in all sync modes.
- **Phase sets where each note of OSC A and OSC B starts** — The knob did nothing: a note started wherever the oscillator happened to be, so bass and pluck attacks differed from note to note. Every new note of the PolyBLEP, Wavetable, Phase Distortion, Sync and Additive types now starts at the set phase, in every patch. A note that takes over a voice that still sounds does not jump. The value reads in degrees.
- **The Additive oscillator starts at full level** — A note on an unused voice faded in over its first 17 ms, and one on a used voice began with the end of the note before.
- **The Particle oscillator's Burst spawn mode sounds** — It was silent, because nothing ever started a burst. All particles now start together with each new note and again once per Lifetime for as long as the note sounds. Patches that use Burst gain that layer, the factory presets Swarm Sub, Granular Fog and Particle Storm among them.
- **A Trance Gate slowed down by modulation keeps its rate and its steps while you turn or automate a control** — Every change of any parameter made the gate jump ahead, and during an automation it ran at its unmodulated rate.
- **The harmonizer's Phase Vocoder mode plays the interval you set** — Voices shifted down often sounded at a wrong pitch or hardly at all (A4 an octave down came out at 237 Hz instead of 220 Hz), and voices shifted up by a fifth or more lost up to 8 dB to a rough warble. Every interval is now in tune, clean and at full level. Patches that use this mode sound clearer.
- **Formant Preserve keeps the level of Phase Vocoder voices** — Switching it on made them 4 to 9 dB quieter.
- **The harmonizer's Pitch Sync mode is in tune at an octave and above** — Notes from about C4 to E4 came out up to more than a semitone off with intervals from +11 semitones up. Every other shifted note was up to 6 cents off and is now exact.
- **Freeze in the Spectral delay holds the sound you froze** *(shared spectral delay)* — It turned every note and chord into a buzz at multiples of 86 Hz (FFT Size 1024 at 44.1 kHz), and a held A4 came out 37 cents flat. The frozen sound now keeps its pitches and its level. It also does when you change the FFT Size, or load a preset or project, with Freeze on.
- **Spectral Morph plays OSC B at the OSC B end of the pad** — With the oscillators at different pitches it gave a rough buzz there, with most of the energy away from OSC B's notes. Positions between the two are clean now as well, and the clicks that a Shift adds are much quieter; its metallic sound stays. A shifted sound is up to about 4 dB quieter than before (about 3 dB at +12 semitones). A single pure tone could always drop out at certain notes under a Shift; those notes are now other ones. Patches that use Spectral Morph with differently tuned oscillators change their sound, older ones included.
- **Ratchet hits of the arpeggiator keep the velocity of every chord note** — With a chord on the Chord lane, every hit after the first played all notes but the lowest at velocity 1.
- **A released key plays no more ratchet hits of the arpeggiator** — With the host playing, the hits left over from a ratcheted step sounded with the old note before the first step of the next key you pressed.
- **A silent arpeggiator step stays silent after a rate change** — When a faster rate or tempo cut a ratcheted step short, its last hits played inside the step after it.
- **The arpeggiator's scale quantize sends a key to the nearest scale note** — In ten of the scales, Natural Minor, Dorian, the pentatonics and Blues among them, the key one semitone below the root landed eleven semitones lower: B in C minor played the C almost an octave below. It now plays the scale note next to it (B flat).
- **The arpeggiator's Chord lane plays each note of a chord once** — Chord notes that ended on one pitch at the top of the keyboard were all sent, each starting a voice. An inversion or a voicing now leaves a note that would pass the highest MIDI note in its octave.
- **Drop-2 and Spread move the right voice of an inverted 9th chord** — On the arpeggiator's Chord lane, Drop-2 took the top or a middle voice down, and the chord got the wrong bass note.
- **The arpeggiator's Humanize keeps the notes in order and moves a ratchet as a whole** — Only the first hit of a ratchet was late, so the burst stumbled. At fast rates a late note could sound after the next one. It is now late by half a step, or half a ratchet hit, at most.
- **An arpeggiator gate above 100 % overlaps chords as it overlaps single notes** — A chord always ended at the next step. Its notes now keep their full gate; a note that the next chord strikes again ends there.
- **The arpeggiator lanes light the step that sounds** — The playhead was one step ahead for as long as a step sounded.
- **The arpeggiator keeps its place when the host's tempo falls** — A tempo drop inside an audio buffer was taken for a loop: the pattern restarted in mid-bar, and during a slowdown at every buffer.
- **Switching the arpeggiator's Latch to Off ends the latched chord** — The latched notes played for ever; they ended only when you pressed and released each key again. Keys you still hold play on. After Latch goes from Add to Hold, the next chord replaces the latched one.
- **With the arpeggiator's scale quantize on, releasing a key outside the scale stops the arpeggio** — The note played for ever, because the release looked for the key's own pitch and not for the scale note it had been moved to. Two keys that land on one scale note hold it until both are up.
- **An arpeggiator note held from two sources lasts until both let go** — The first release took the note out of the pattern while the other key was still down.
- **Turning or modulating the arpeggiator's Swing while the host plays loses or doubles no step** — A note could be missing or come twice, and the pattern then ran one step off the bar. A new swing now starts with the next pair of steps.
- **A new note value or rate of the arpeggiator acts at once when it runs without the host's position** — It waited for the end of the running step, for seconds after a long note value. A modulated free rate now also moves the running step, not only the next one.
- **Humanize with ratchets and Tie or Slide steps leaves no arpeggiator note hanging** — The NoteOff of one ratchet hit made the arpeggiator forget a later hit of the same note, and after a Tie or Slide step nothing ended it, not even releasing the keys.
- **Removing a modulation route from the arpeggiator brings it back to its own settings** — After a route to its Rate, Gate Length, Octave Range, Swing or Spice was removed or sent elsewhere, the running arpeggio kept the last modulated value until you moved another control.
- **The arpeggiator's Retrigger Beat with Swing plays the first step on every bar line** — At many tempos the first step of about one bar in eleven was missing or came one step late, mostly after a start in the middle of the song, and with triplets after any start.
- **Modulating the arpeggiator's Rate in Tempo Sync, or automating the tempo, no longer doubles or drops a step** — Now and then a step came twice or not at all, and the pattern then ran one step off.
- **The arpeggiator's Retrigger Beat restarts the pattern at every bar line of the host** — A bar line that passed while no key was held was missed, and after a time signature change the restarts could fall in the middle of the bars.
- **The AUv3 version sends the arpeggiator's MIDI output** — A host showed no MIDI output for the AUv3 version and got no note from it, also with MIDI Out on.
- **Lowering or modulating the arpeggiator's octave range takes effect on the next note** — The arpeggiator stayed in an octave that no longer existed, up to three octaves too high, or too low in Down. With one key in Up/Down or Down/Up it stayed there for good.
- **Ratchet hits of the arpeggiator with a long gate sound until the next hit** — With a gate above 100 %, and with Humanize from about 95 %, the end of one hit cut the next one, so every hit after the first was a short blip. A hit now ends where the next one starts, and the last hit of the step keeps its full gate.
- **The arpeggiator's Walk mode moves through the octaves step by step** — With Octaves above 1 every step jumped to another octave, so Walk sounded like Random. It now goes from one held note to the next through all the octaves. Patches that use Walk with more than one octave play other notes, the factory presets Chaos Garden and Arp Chaos Matrix among them.
- **The arpeggiator's Octave Mode works in Random and Walk** — Interleaved played the same notes as Sequential. It now plays each picked note in every octave before the next pick.
- **The arpeggiator's 7th and 9th chords have all their notes in Blues, Whole Tone and the Diminished scales** — They only doubled the root or the third an octave higher, so a 7th in Blues and Whole Tone was the triad again. In C Whole Tone a 9th now plays C E G# A# D. No factory preset changes.
- **A note starts with its own voice modulation** — With a voice route such as Velocity to Distortion Drive, the first 1.5 ms of a note used the value of the last note that voice played, so a soft note after a hard one began with a crack up to 38 dB too loud. With Smooth up on a voice route, a new note also glided from that old value for the whole smoothing time. A note that retriggers a sounding voice still glides.
- **The pitch wheel works during an arpeggiator Slide in Poly mode** — It did nothing while the note slid, and the whole bend came as one jump when the slide ended.
- **Turning up the Distortion Mix from 0, or switching to Spectral Morph, during a note no longer plays old sound** — The Spectral distortion and the Spectral Morph kept what they held when they last ran, however long ago, and played it first as a loud burst of 20 to 60 ms.
- **Repeating or replacing a note of a held chord keeps the Trance Gate pattern together** — When the new note took the voice of the chord's first note, its gate started over beside the others, at a free rate or with the host stopped.
- **MPE expression sent with a note reaches it when the note steals a voice** — With Voice Steal on Hard, the tuning, volume and brightness that arrived with the note or up to 2 ms later went to the note being cut off, and the new one played untuned.
- **The arpeggiator's Humanize drifts like a player** — Every note was late by a random time of its own, so single late notes stood out of a rigid pattern. Neighbouring notes now drift together, later and back to the grid, with a smaller random part on top. The range stays 20 ms at 100 %, no note is early, and the velocity and gate variation are as before. Patches with Humanize play with other timings.
- **The arpeggiator's Spice varies the pattern before you press Dice** — Until then it only pulled every step to full velocity, full gate and one hit, so it flattened the lanes. It now starts with a fixed random pattern, the same every time, and Dice rolls a new one as before. Loading a project or preset puts the fixed pattern back: the roll is not saved. Patches with Spice play differently, the factory presets Vox Oracle, Chaos Garden, Stab Machine and Arp Chaos Matrix among them. From 50 % up Spice also takes the trigger conditions of its pattern, so some steps rest.
- **Changing Polyphony no longer moves notes that sound** — With Stereo Spread up, turning or automating Polyphony during a chord or a tail threw the sounding voices to other places in the stereo image with a click. They now stay where they are, and the next note of each voice takes the new place.
- **A hot Tape delay saturates instead of crackling** — Every time the repeats passed full scale, with Feedback above 100 % or a loud input, their level dropped by a quarter from one sample to the next. They now bend smoothly from 75 % of full scale on and never pass it. Loud repeats at a Feedback of about 100 % settle up to 1 dB lower than before; quieter ones are unchanged.
- **Changing the delay type no longer clicks** — While a sound played, the second echo of the new type began with a click when it was Digital or Ping Pong, and a type chosen within 30 ms of the switch before it ended that switch with a click.
- **A new delay type takes over after 5 s at most** — With a long synced time at a slow tempo the old one played on for up to 36 s.
- **A harmonizer voice that comes back no longer plays old sound** — Raising a voice from -60 dB in Phase Vocoder mode began with up to 80 ms of sound from before it was muted, however long ago that was, and a click. A voice removed with Num Voices and added again did the same in every pitch mode, more quietly. Nor does a voice added while the harmonizer sounds click any more: with a Delay of its own it began with a loud one in Simple, Granular and Pitch Sync mode.
- **Humanize with Slide steps leaves no arpeggiator note hanging** — A humanized Slide note can start up to 20 ms late. When you released the keys or stopped the host in that moment, the note before it sounded on, also on the MIDI output.
- **Retrigger leaves no long arpeggiator note behind** — When a bar line (Retrigger Beat) or a new key (Retrigger Note) restarted the pattern just before a Tie or Slide step, the note held for that step sounded on for several steps. It now ends at the next step.
- **The arpeggiator's Condition lane counts its loops right at every lane speed** — At any speed but 1x, First and the ratios such as 1:2 counted wrong: at 0.5x, First was over after a single step. Patterns that use them with another lane speed play other steps now.
- **Fast arpeggiator Slide steps leave no note hanging with large audio buffers** — When two Slide steps fell into one buffer, the second did not glide and the note of the first sounded on, also on the MIDI output and after you released the keys.
- **Synced Sample & Hold and Random step on the beat** — With Sync on, their steps fell at a fixed but arbitrary distance from the beat, another one each time playback started. They now follow the song position, also after a jump or a loop.
- **Sample & Hold and Random keep the tempo at long and very short note values** — 4/1 at 90 BPM stepped every 10 s instead of every 10.67 s, and 1/64 triplets above 125 BPM were too slow, as were all note values at tempos above 300 BPM.
- **Sample & Hold and Random modulate from the start** — They gave 0 until their first step: for 10 s at 0.1 Hz. Every later step is the one it was.
- **Lowering the Rungler's Bits in Loop Mode no longer stops it** — In about one pattern out of eight, going from 8 to 4 bits left a constant output until you switched Loop Mode off.
- **The Density of the Granular delay and of the Granular distortion acts at once** — A new value waited for the next grain: after a change from 1 to 100 grains per second the delay stayed silent for up to a second.
- **The arpeggiator's Swing shows its ratio** — The value now reads, for example, "33% (2.0:1)", the length of the long step to the short one. 33 % is the triplet feel and 50 % the dotted one.

## [1.3.2] - 2026-12-28

### Fixed

- **With two editor windows open, the preset browser and the save dialog open, the arpeggiator's included, in the window you clicked** *(shared editor)* — They always opened in the window that was opened last, and once either window was closed they no longer worked in the other one.
- **With two editor windows open, both follow the sound and the controls** — The envelopes, the arpeggiator lanes, the modulation grid and the groups that appear with a setting moved only in the window that was opened last. Closing that one left the other standing still.
- **Expand opens the large envelope in the window you click** — With two editor windows open it always opened in the window that was opened first, and closing that window could crash the plugin.
- **The settings button opens the drawer of its own window** — With two editor windows open it moved the drawer of the window that was opened last. A new window starts with its drawer closed.
- **The trance gate's pattern buttons and pattern menu change the pattern through the window you click** — With two editor windows open the buttons acted on the window that was opened last, and the menu of the other window did nothing.
- **A route you remove or select in the modulation matrix is the one in the window you clicked** — With two editor windows open, removing a route in one of them could be lost, because the routes of the other one were sent. The tabs and the heatmap also switched the grid of the window that was opened last.
- **Closing the editor in the middle of a drag in the modulation matrix ends the edit** — The host was never told that the change was over.
- **Closing one of two editor windows no longer switches off the marks for skipped arpeggiator steps in the other.**
- **Copy and Paste of a lane work now** *(shared lanes)* — A right click on the header of an arpeggiator lane opened no menu, so nothing could be copied from one lane to another. What you copy can be pasted in every editor window, until the last one is closed.
- **The rows of unused harmonizer voices are greyed out when the FX page opens** — They looked active until you changed the number of voices.
- **The arpeggiator lanes show the Euclidean pattern when the SEQ page opens** — With Euclidean on, the pattern was missing in the lanes until you changed one of its settings.
- **Opening the waveform or LFO shape picker in one Ruinae no longer closes the picker of another Ruinae in the project** *(shared editor)*
- **Closing the editor in the middle of any other drag ends the edit too** *(shared editor)* — With a knob, an envelope, the morph pad, the trance gate or an arpeggiator lane, the host was never told that the change was over either.

## [1.3.1] - 2026-12-19

### Fixed

- **The Audio Unit opens on macOS** *(macOS installer)* — The Audio Unit installed by the macOS installer could not be opened: auval reported "OpenAComponent: result: 4" and hosts such as Logic Pro could not load it (user report). The installer shipped the plugin binaries without their execute permission, and the Audio Unit's code signature no longer matched its contents. The installer now ships the plugin exactly as built, and every release opens the installed Audio Unit with auval before it is published. The VST3 was not affected.

## [1.3.0] - 2026-12-14

### Added

- **Set every step of the arpeggiator's Condition, Chord or Inversion lane at once with Shift** *(shared lanes)* — Hold Shift when you pick a value in a step's menu, or when you click the step to open it, and the value goes to every step of the lane's length, where each step needed its own menu before (a Gradus user's request). A greyed last line in the step menu names the gesture.

### Fixed

- **Dropdown lists opened away from their control on Linux when the editor was zoomed** *(shared editor)* — At any zoom above 100 % every list, the arpeggiator lanes' step menus and the mod matrix menus included, opened at the zoom factor times its position, pushed back only by the window edge: at 150 %, a dropdown in the middle of the editor opened its list at the right edge. The GUI library placed its Linux menus in window pixels where the editor's unzoomed coordinates were expected. Lists now open at their control at every zoom level. Windows and macOS were not affected.

## [1.2.2] - 2026-12-12

### Changed

- **The Digital delay's 80s and Lo-Fi eras alias the same way at every sample rate as at 44.1 kHz** — above 44.1 kHz the era stage now runs at 44.1 kHz, so its fold-back lands where it does at 44.1 kHz; echo times are unchanged and 44.1 kHz sounds exactly as before.
- **Master gain, stereo width, spread, oscillator levels and mix position are smoothed per sample** — automating them no longer clicks or steps once per buffer. Continuous parameters take effect on a fixed 11.6 ms grid, switches and triggers at their exact sample; static presets sound the same. Arp_Self_Modulator is about 1 dB louder because Arp Pitch modulation now updates at every arp note.
- **Portamento in constant-time mode and the self-oscillating filter glide take their displayed time at every sample rate** — long glides at 44.1 kHz change by up to 7 %.
- **Spectral distortion voices keep the 44.1 kHz latency in milliseconds at every rate**, so they sound as at 44.1 kHz (the Spectral distortion tail is about 11 % longer).
- **The Ladder and Self-Oscillating filters are cleaner at 44.1 kHz and sound the same at every sample rate.** At 44.1 and 48 kHz the ladder added a parasitic tone near 22 kHz when its cutoff opened high; it is gone, so presets that sweep the Ladder filter open are up to 3.7 dB quieter in the audible band (Fill_Cascade, Arp_Self_Modulator, Supersaw, Modulation_Maze). The Self-Oscillating filter rings louder (Self_Osc_Ping, Ping_Garden up to +3 dB), stays in tune up to 7 kHz, and keeps oscillating through fast filter-envelope sweeps at 44.1 kHz as it already did at 96 and 192 kHz.

### Fixed

- **Notes, pitch bend, aftertouch and note expression start at the exact sample the host places them** instead of at the start of the audio buffer.
- **Arpeggiator steps, strum, humanize, Retrigger Beat bar lines and the Arp Pitch modulation source land on the same samples at every buffer size** — no lost steps in dense patterns, and free-running arp steps follow an exact grid. A strum or humanize offset that falls past the end of a buffer now crosses into the next one.
- **Voice modulation, the harmonizer pitch, the plate reverb, the trance gate and delay-type switching no longer depend on the buffer size.** A voice reused after it finished starts the same way at any buffer size.
- **Filter cutoff sweeps no longer click** at high resonance with the comb filter under automation.
- **Noise colours, the additive and spectral-freeze oscillators, reverb damping, Chaos and pitch-follower modulation and the Rungler behave as at 44.1 kHz at high sample rates** — the spectral-freeze oscillator played +827 cents sharp at 192 kHz.
- **No heap corruption when the sample rate or buffer size changes** in modes that use the phase-vocoder pitch shifter.
- **After the host deactivates and reactivates, the arpeggiator and random generators start like a freshly loaded plugin.**
- **The Digital delay's echoes land at the 44.1 kHz echo time at every sample rate, and its loop level matches** — at 48 and 96 kHz the Digital loop peaked differently and a modulated delay crossfaded at other moments than at 44.1 kHz; 44.1 kHz is unchanged.
- **The Hall reverb decays per band and correlates the same at every sample rate as at 44.1 kHz** — each frequency band now decays and decorrelates as at 44.1 kHz instead of drifting with the host rate.
- **Ping-Pong echoes keep the 44.1 kHz brightness at every sample rate** *(shared DSP)* — the interpolation of a fractional-time echo read now has the same frequency response in Hz at every rate as at 44.1 kHz, so the echoes keep their tone.

## [1.2.1] - 2026-12-01

### Fixed

- **Saving a preset from the preset browser left an empty file** *(shared preset browser)* — In hosts that do not let the editor reach the audio side of the plugin (Plugin Buddy, for one), the save wrote a 0-byte preset. The preset is now written by the audio side itself, so it holds exactly what the project would save, in every host.
- **Loading a preset from the browser sent every parameter to the host as an edit** *(shared preset browser)* — A browser load now goes through the same path as opening a project: the host sees one change instead of a flood of edits.
- **A failed save could wipe the preset being overwritten, and a failed load was silent** *(shared preset browser)* — A failed save no longer leaves an empty file or destroys the existing preset; the save dialog stays open and shows the error. A failed load now shows "Load failed: ..." in the browser.
- **The editor showed different values from what an old preset played** — For an older state that ends early, the editor now shows what the audio uses: Modulation Type Phaser when the state has no modulation type, and Velocity > Amp 0. Such a preset loaded from the browser is no longer reported as failed.
- **Arp values shown after a load were off by a hair** — Free Rate, Gate Length, Swing and Slide Time now show exactly the stored values.

### Changed

- **Presets are limited to 16 MB** *(shared preset browser)* — A preset over the limit is refused on save (no file is written) and on load, with the reason shown in the browser. Projects are not limited.

## [1.2.0] - 2026-11-29

### Added

- **Editor zoom** — Buttons in the top bar, right of **Save**, set the editor to 100, 125, 150, 175 or 200 %. Ruinae remembers the size on this computer, so every new Ruinae opens at it; it is not saved with the project or presets. On high-resolution displays it scales on top of the system's own display scaling.

### Fixed

- **The oscillator and LFO shape pickers could open past the bottom of a zoomed editor** *(shared editor)* — The pickers chose where to open by the size of the zoomed window instead of the editor area, so at 200 % a picker near the bottom edge opened below its control and ran off the editor. They now fit the picker inside the editor at every zoom step.
- **The oscillator and LFO shape pickers opened beside their control instead of under it** *(shared editor)* — Each picker opened from the corner of its panel rather than from its own button, so the OSC A and OSC B pickers opened 16 px to the left, over the button, and the LFO shape pickers 76 px to the left. They now open directly under (or above) the button you clicked.
- **The arpeggiator lane dropdowns had no effect on Linux** *(shared editor)* — In the SEQ tab, the Condition, Steps, Speed, Chord and Inversion dropdowns opened, but a pick was lost and the old value stayed, as did a Copy / Paste pick in a lane's right-click menu. On Linux the menu returns before you pick, and the lanes read the value too early. They now take the pick when the menu reports it, on every system.
- **The arpeggiator Speed dropdown showed 1.25x as "1.2x" and 1.75x as "1.8x"** *(shared editor)* — The values were right; only their labels were rounded. The dropdown and the lane header now show 1.25x and 1.75x, and the header readout is wide enough that its arrow no longer covers the "x".

## [1.1.2] - 2026-11-25

### Fixed

- **Reopening the editor on Linux crashed the host, opened it black or drew it without text** *(shared editor)* — The GUI library closes its display connection when the last editor closes but left its drawing state for that connection behind; a later editor could inherit it, and the host aborted or the editor drew without its labels (seen in Carla and Ardour). That state is now cleared before the connection closes. The editor also stayed black after a reopen until its window was moved, because display events already received were not handled until new ones arrived; they are now handled while the editor is open.
- **Clicking outside the expanded envelope editor did nothing, or reached the controls behind it** *(shared editor)* — A click on the dimmed backdrop around the expanded ADSR editor was meant to close it, but never did, and a click that missed the panel's own controls went through to the editor underneath. A backdrop click now closes the expanded editor, and no click passes through it. Its Close button matches the other action buttons.
- **Mixer Tilt set on the XY morph pad was lost** — Dragging the morph pad changed the Mixer Tilt you heard, but the parameter itself stayed where it was, so the tilt was missing from saved presets and host automation (a drag to 0.35 saved 0.0). The pad now sets the parameter.

## [1.1.1] - 2026-11-24

### Fixed

- **Opening the editor crashed Carla on Linux** *(shared editor)* — Carla hands a plugin its event loop only through the editor window, which left the GUI library without one, so opening the editor crashed the host. The editor now takes the event loop from its own window, keeps it working while several instances have their editors open, and lets go of it when the last editor closes. Hosts that worked before are unaffected.

## [1.1.0] - 2026-11-23

### Added

- **Four new spread curves for the Spectral delay** — Delay Spread Curve now also offers Exponential (the lows and mids return together, then the highs trail out), Steps (eight bands, each a separate echo, like a multitap arpeggiating the spectrum), Scatter (third-octave bands in a fixed shuffled order, the same on every echo) and Random (the bands keep gliding to new delays, so no two echoes are alike).
- **Two new spread directions for the Spectral delay** — Delay Spread Dir now also offers Edges In (the lows and highs return first and the echo closes in on the mids) and Cross (the echo sweeps up on the left and down on the right at the same time).

### Changed

- **The Spectral delay's Spread now sweeps through the sound** *(shared DSP)* — Spread was laid out evenly in Hz, so everything below about 2 kHz, most of a synth patch, shared the first tenth of the spread time: Low > High came back as one plain echo with a faint treble trail, and High > Low and Center Out as one plain later echo. Spread is now laid out by octave, from 20 Hz to 20 kHz, so each echo audibly sweeps from low to high, high to low, or out from the middle. Logarithmic now really differs from Linear: it gives the low octaves most of the spread. Every patch that uses the Spectral delay with Spread sounds different; saved directions and curves are kept.

### Fixed

- **The Spectral delay's echo got 1 to 6 dB quieter with Spread** *(shared DSP)* — Each sound covers several neighbouring frequency bands; with Spread they left the delay at different moments, their phases stopped lining up and the sound partly cancelled itself, by an amount that jumped around with the exact Spread setting. The bands of one sound now leave together, and the echo keeps its level with Spread on.

## [1.0.0] - 2026-11-23

The first stable release. A full audit of Ruinae and the shared DSP it uses found about 215 problems; every one is fixed, or measured and documented, and regression tests now guard voices, oscillators, filters, effects, the arpeggiator, the mod matrix, presets and saved state.

### Added

- **Velocity > Amp** — A new knob (VEL, in the AMP envelope) sets how far note velocity scales the level. See "Note velocity never changed the level" below.
- **Voice LFO Rate and Shape** — The voice LFO had no rate or shape control. It now has both, defaulting to 1 Hz sine, so the presets that use it sound as before.

### Changed

- **Swing plays the long step first, also with the host playing** — Free-running swing played each pair short step first while gates and ratchets were sized for the long one, and with the host transport running Ruinae re-locked to the host every block, which undid the swing. Each step now lasts its own swung length, long first, and gates and ratchets fit their step. Swung presets and projects swing the other way round.
- **A free-rate arpeggio keeps running with the transport stopped** — Tempo-synced rates still follow the transport.
- **Voice routes to Filter Resonance use the global route's 10 Q scale** — Projects saved before this version keep their sound.

### Removed

- **The Gain Compensation switch** — It did nothing. Its parameter stays hidden, so saved projects still load.

### Fixed

- **A possible crash after switching editor tabs** — Switching the modulation source, the distortion view or the effects tab left the editor holding controls that no longer existed; editing afterwards could crash the host.
- **A damaged preset could hang the audio thread** — An extreme oscillator Phase Mod value in a preset or project took the audio thread into a near-endless loop. Every oscillator value now loads within its range.
- **Stuck notes from the arpeggiator and voice-mode changes** — Turning the arpeggiator off, changing its mode or resetting it with keys held, a slide step on a chord, and switching between Poly and Mono could leave notes sounding. Each path now ends every note it started, and arp resets send note-offs for notes already sent to the MIDI output.
- **Delay and reverb went silent after an engine reset** — After the host restarted processing (a sample-rate change, a bypass, a transport reset), the delay and the reverb stayed silent until their switches were toggled.
- **Switching between Plate and Hall glitched** — The reverb crossfade restarted every block and could fade an instance into itself. It now runs once and reverses cleanly when switched back mid-fade.
- **Pitch bend and tuning** — Mono mode ignored pitch bend and the tuning reference; pitch-bend smoothing depended on the buffer size; pitch bend, channel aftertouch and the mod wheel did not arrive through the host's MIDI mapping; mono Portamento Time was overwritten by the arpeggiator's Slide Time.
- **Oscillators** — OSC Phase Mod and Freq Mod acted on one sample per block; the SpectralFreeze oscillator played out of tune and went silent after a reset; the Formant oscillator went out of tune towards C8; the Additive oscillator's partials sat on whole FFT bins (now fractional, floor -70 dBc).
- **Controls that did nothing** — The Dice button, Mixer Spectral Shift, per-voice Morph Position in SpectralMorph mode, Formant Vowel (Morph is now an offset from the chosen vowel; old projects keep their sound), the free-run trance-gate Rate (stuck at 4 Hz), the Spectral Tilt destination, and the global LFO above about 20 Hz (it now reaches the 50 Hz the knob shows).
- **Filters** — The self-oscillating filter stopped ringing under cutoff modulation; a filter type switch jumped (it now crossfades); SVF drive stepped; the Comb filter at full resonance was 22 dB louder than the other types (its level is now compensated).
- **Delays** — Echoes came 6144 samples late through a hidden wet-path latency; the Spectral delay's Feedback did almost nothing after the first repeat and its output stepped at every analysis frame; changing its FFT Size could glitch; a Delay Time beyond what a type can hold is now visibly limited; the Spectral delay's stereo spread is the same on every render.
- **Harmonizer** — It collapsed the mix to mono and its limiter acted on the dry signal; it now keeps the stereo dry signal, limits the harmony only, and ramps its transitions.
- **Distortion** — Several types were silent or 24 dB quieter at Drive 0 (the low end of the drive range is now neutral; the rest of the law is unchanged); the Spectral distortion's Mix blended a dry signal that was out of time with the wet; the ChaosWaveshaper's Lorenz mode looped instead of staying chaotic.
- **Modulation** — Global route edits could leave the seven slot parameters out of step; voice-matrix destinations used two different numberings; a route whose source or destination changed briefly applied its old amount (a burst on preset switch); Master Volume and global filter modulation stepped; Arp Rate modulation fell off the tempo grid; voice-route Curve, Smooth and scales did not behave as shown.
- **Voices** — Note-off and steal bookkeeping could address the wrong note; Steal Mode and mono retrigger did not do what their names say; the mono voice was off centre; a SpectralMorph voice could replay the previous note.
- **Arpeggiator** — Retrigger Beat did nothing without host musical time; a single held key with a gate above 100 % played staccato; the first note after a pause could wait out the old step; step lengths were truncated by a sample and drifted against the tempo; keys took effect at the block start rather than their sample; skip highlights were sent from the audio thread; only two of the eight lanes showed a playhead; a pasted Modifier lane step stored the wrong value.
- **The output depended on the host buffer size** — The delays, the Hall reverb and the modulation grid rendered differently at different buffer sizes, so a bounce could differ from playback. Every section now renders the same at 32, 100, 441 and 2048 samples.
- **Preset loads caused dropouts at small buffers** — Loading a preset cleared every delay buffer in one block (2.5-3.3 ms of work); the clear is now spread over blocks (0.1 ms per block). Envelope curve tables are no longer rebuilt on every parameter update (252 to 17 µs with curved envelopes).
- **A browser preset load and a host restore could differ** — Loading from the preset browser skipped the voice routes and the engine and arp resets. Both now run the same code.
- **Host and editor** — Ruinae now reports its tail, silence and bus layout to hosts as the VST3 contract asks; editor-only switches no longer appear as automatable parameters; closing the editor could touch freed controls; 38 overlapping and 26 out-of-bounds controls in the editor are fixed; missing arp controls and hidden preset categories are back; the macOS AU reports the plugin's real version.
- **Release 0 clicked at note-off** — With the amp envelope's Release at 0, a note stopped within about 5 samples, which clicks. It now fades out over 2 ms, and the tail Ruinae reports to the host includes those 2 ms, so a host that stops processing at the end of the tail does not cut the fade. Factory presets are unaffected: their releases are all 50 ms or longer.
- **The Chaos, S&H and Random rate knobs showed and defaulted to the wrong rates** — The three knobs used the LFO's 0.01–50 Hz scale, while the sources run at 0.05–20x (Chaos) and 0.1–50 Hz (S&H, Random), so the displayed value and the default did not match what played. Each knob now uses its source's own range, and the defaults are the rates the processor starts at. Saved projects and presets keep their rates. Host automation recorded on these three knobs now maps to different rates, so re-check any automation lanes on them.
- **The modulation heatmap lit random cells and hid some routes** — The heatmap kept a grid smaller than the Global tab's 14 sources by 15 destinations, so its bottom rows showed cells that were not routed (a different pattern each time), and routes from Tran or ArpP, or to AGat, AOct, ASwg or ASpc, never appeared. Every source and destination now has its own cell.
- **The Digital delay's feedback above 100 % grew without limit** — Nothing inside the Digital delay's feedback loop held it back, so above 100 % the repeats grew louder inside the delay line on every pass and only the output limiter hid it. The loop now saturates above 100 %, so self-oscillation stays bounded. Below 100 % the Digital delay stays clean.
- **The Digital delay's limiter let one channel duck the other** — One limiter ran over the left channel and then the right, so a loud left channel turned the right channel down too. Each channel now has its own limiter.
- **The Tape delay's two channels ran through one shared transport** — The left and right channels shared one set of wow and flutter oscillators, oversampler and roll-off filter, so the wow and flutter ran twice as fast as set and the right channel started from the left channel's filter state. Both channels now share one tape transport and keep their own filters, so identical input gives identical output.
- **The Tape delay hissed with Wear and Age at 0** — With Wear and Age both at 0 the Tape delay still added hiss at about -88 dBFS with no input, so Ruinae never went silent while the Tape delay was on. At Wear 0 and Age 0 it is now silent; any Wear or Age above 0 hisses exactly as before.
- **The Tape delay mixed only part of a very large block** — In host blocks longer than 4096 samples, everything after the first 4096 samples stayed 100 % wet whatever the delay's Mix. Every sample is now mixed.
- **The mod matrix's curve menu named the wrong curves** — The menu listed Linear, Exponential, Logarithmic and S-Curve, but the third entry played an S-curve and the fourth a four-step staircase. The entries now read Linear, Exponential, S-Curve and Stepped; saved routes keep their sound and now show their real curve name.
- **The Stepped mod curve overshot its amount by a third** — With the source at full scale (a macro at 100 %, a square LFO), a Stepped route gave 4/3 of its amount. Its top step is now exactly the amount, so routes that hit full scale with this curve move less than before.
- **LFO 1, LFO 2 and Chaos Depth did nothing** — The Depth knobs shrank the drawn waveform, but every route from these sources still modulated at full depth. Depth now scales what the source sends to every route, and all three default to 100 %. Projects and presets saved before this version load at 100 %, the depth they always played at, so they sound the same.
- **Note velocity never changed the level** — Every note played at full level whatever its velocity, so the Velocity Curve, the arp Velocity lane, Accent and Humanize velocity were inaudible. A new **Velocity > Amp** knob (VEL, in the AMP envelope) sets how far velocity scales the level; it defaults to 100 %, and the factory presets now respond to velocity. Projects saved before this version load it at 0 %, the level they were made with.
- **The Spectral delay's repeats drifted off the tempo grid** — To make its first echo land on time, the Spectral delay's FFT latency was taken off its delay time, but its repeats are spaced by that shortened time, so every repeat came about 32 ms early at 1/4 note and 120 BPM (48 kHz), more with each repeat. The Spectral delay now runs at the set delay time: its repeats land on the tempo grid again (within one FFT hop), and its first echo arrives a fixed FFT size later than the other delay types (about 21 ms at 48 kHz with the default 1024-point FFT), like a short pre-delay. Spectral-delay presets with feedback get their repeats back on the beat.
- **A damaged preset or project loaded halfway** — When a preset file or project chunk ended early, inside its sound settings, Ruinae loaded the part it could read on top of the previous sound and reported success, so the patch became a mix of the two and the next save kept that mix. Such a file now fails to load and the current sound stays as it was; your host may report that the preset could not be loaded. Every complete preset and project loads as before.
- **A damaged preset or project could load out-of-range or NaN values** — Ruinae stored whatever a preset or project held, so a damaged file could load a menu index past the end of its menu or a NaN level, and the knobs showed values they cannot be set to. Every value now loads clamped to its knob's range, and a NaN or infinite value loads as that knob's default. Four factory presets stored a mod-matrix Smooth above the knob's 100 ms maximum (Frozen Spectral, Particle Storm, Dreamscape, Nebula Rise): loaded in a host they now smooth at 100 ms, as they already did from the preset browser. Twelve other factory presets were re-saved with values the sound engine already limited, so they sound the same.
- **A project saved by an older Ruinae picked up settings from the preset loaded before it** — Older versions of Ruinae saved fewer sections (sections such as the voice routes, the modulation sources, the harmonizer and the arpeggiator were added to the saved state over time), and loading such a project or preset kept whatever the previous sound had in the sections it did not contain. Those sections now load their defaults, in the sound and on the knobs alike. Projects and presets saved by this version contain every section and load as before.
- **Sixteen presets hit the output ceiling** — Lydian Aurora, Stab Machine, Chaos Garden, Reich Drift, Anvil Ring, Swarm Sub, Vocal Bass, Supersaw, Vox Machina, Cathedral Organ, Choir, Harmony Gate, Phase Pulse, Swing Vox, Vowel Sequencer and Vowel Cloud played at full scale or spent up to 9 % of the time above 0.85, so the limiter clipped them (Vox Machina's clipping also showed as a DC offset). Their Master Gain is lowered so each peaks below 0.99 and spends under 1 % of its samples above 0.85. They play quieter.
- **Chorus / Flanger / Phaser switches now sound the same at every buffer size** — After a modulation type switch, the new effect warms up for 25 ms before its 30 ms fade in, and the fade began at the start of the next buffer rather than the moment the warm-up ended, so the first quarter second after a switch differed slightly from one buffer size to another. The fade now starts at the exact sample the warm-up ends, whatever the buffer size.
- **The Comb filter clicked during fast cutoff sweeps at high resonance** — The Cutoff knob, its automation and global modulation reach the filter once per buffer, and the Comb filter jumped to each new pitch at once, by up to 11 samples of delay per step at the low end of the range. At high Resonance each jump clicked. A change of the Cutoff now glides the comb's pitch to its new value over 2 ms. A Cutoff that does not move sounds exactly as before, and the filter envelope, key tracking and voice routes still move the comb pitch sample by sample.
- **The Hall reverb's Size and Damping hardly changed its tail** — The Hall decayed in 0.4 to 2.2 seconds whatever its Size asked for (0.5 to 10 seconds), and Damping barely darkened the tail. Size now sets the Hall's decay time from 0.5 up to 10 seconds, and Damping darkens the tail, down to a twentieth of the decay time at the top of the spectrum at 100 %. Projects saved before this version and the factory presets that use the Hall load the Size and Damping that give their old tail, so they sound the same; the knobs show the new values.

## [0.12.5] - 2026-11-10

### Fixed

- **LFO Sample & Hold and Smooth Random repeated too soon, and LFO 1 and 2 moved in lockstep** — The random generator overflowed and cycled after about 79,000 values instead of running its full sequence, and both LFOs started from the same seed, so two random LFOs at the same rate produced the same values. The generator now runs its full sequence and LFO 2 has its own seed. Patches using these waveforms play a different random pattern than before.
- **An LFO with Symmetry away from the centre could glitch at the end of its cycle** — In the last moment of a cycle the LFO could read one value past the end of its waveform table. It now stays inside the table.
- **Granular distortion could skip or double-process a grain** — When a grain ended, a neighbouring grain could be skipped or processed twice in that sample. Every grain now plays through in order.
- **The Tape Saturator distortion's Hysteresis model clipped hard, aliased and changed with the sample rate** — Its magnetic model overshot at every step and only a hard limit at the Saturation level held it, so it made a clipped, square-ish wave with audible aliasing, went silent or turned to noise at Saturation 1, sounded different at each sample rate, and its NR4 and NR8 solvers produced near-noise. It is now a stable tape model that sounds the same at every sample rate: a soft saturation with magnetic memory whose peak follows Saturation, with a softer, cleaner character. The two factory presets that use it were re-levelled to keep their loudness: Stutter Bass matches its old level, and Degauss Drift, raised to the top of its Master Gain range, is about 2 dB quieter than before.
- **Silence after loud material could cost extra CPU in some hosts** — Release tails and the effects' feedback tails fade through the tiny "denormal" number range, which the processor computes slowly unless the host has switched that off. Ruinae now switches it off itself while it processes, and restores the host's setting afterwards.
- **A possible crash when a host shut Ruinae down with its window still open** — If a host shut down the plugin's controller before closing the editor window, the update banner kept checking for updates, twice a second, through memory that had already been freed, which could crash the host. The update check now stays alive until the window is gone.
- **A possible crash when opening a preset browser after a host shut Ruinae down with its window still open** — In the same situation, clicking Presets (in the header or the arpeggiator section) read the preset list through memory that had already been freed, which could crash the host. The preset list now stays alive until the window is gone.
- **The Transient modulation source missed most attacks and fired on held notes** *(shared DSP)* — The transient detector fired when the level jumped past a fixed point quickly, so it missed quiet attacks and most smooth ones, and at high Sensitivity fired on every cycle of a held low note. Without a sidechain it listened to Ruinae's own output, where a chord struck over the previous one's release barely raises the level, so it fired on the first chord of a phrase and almost never after. It now fires on every new note when no sidechain is connected, rising to the note's velocity (a legato note, which does not restart the envelopes, does not fire it). With a sidechain connected it listens to the sidechain and fires when its level rises against its own recent level, by 21 dB at Sensitivity 0, 12 dB at 50 % and 3 dB at 100 %, at any level above -60 dBFS. The 13 factory presets that route it now follow every new note; on a chord struck every 0.5 s their level changes by 0.3 dB at most.
- **The Spectral delay took 25 seconds or more to follow a change** *(shared DSP)* — The Spectral delay smooths every change over 50 ms, but its smoothing moved only once per analysis frame, so changing its Time, Feedback, Spread, Tilt, Diffusion or Width while playing glided for about 25 seconds at the default 1024-point FFT size and 50 seconds at 2048 (13 to 100 seconds across FFT sizes 512 to 4096), and with Sync on a tempo change drifted onto the new note length just as slowly. Every change now settles in 50 ms. The factory presets sound the same, because they load with these settings already in place.
- **The delay never switched away from Digital** — Choosing another delay type starts a short warm-up before the crossfade to it, and Ruinae restarted that warm-up every time it refreshed its settings, which it does on every audio block, so the switch never finished and every patch played through the Digital delay whatever its Delay Type said. Tape, PingPong, Granular and Spectral now play when chosen, including in the 82 factory presets that use them (31 Tape, 21 PingPong, 18 Granular, 12 Spectral). All three of the Tape delay's heads feed their echoes back, so in 23 of the Tape presets the echoes would have built up without end, or taken longer than 4 seconds to fade by 20 dB; their Feedback is lowered to the highest setting that dies away (for Dub Chamber, whose dotted-quarter echoes land after the notes stop, and Echo Bass, whose echo level pumps with an LFO, the highest that still fades steadily, by at least 6 dB over 4 seconds): Dub Chamber 0.80 to 0.21, Tape Shuffle 0.45 to 0.22, Chaos Machine 0.45 to 0.25, Echo Bass 0.42 to 0.28, Chaos Wind 0.42 to 0.29, Attractor Storm 0.40 to 0.25, Lorenz Choir 0.40 to 0.23, Comb Runner 0.38 to 0.28, Tape Groove 0.36 to 0.22, FM Grunge 0.35 to 0.23, Degauss Drift 0.35 to 0.25, Euclid Pluck 0.34 to 0.26, Dreamscape 0.32 to 0.28, Vowel Cloud 0.30 to 0.22, Warm Analog 0.30 to 0.23, Foldbeast 0.30 to 0.25, Sidechain Wash 0.30 to 0.25, Reese 0.30 to 0.26, Spectral Slide 0.30 to 0.27, Arp Tilt Cascade 0.28 to 0.20, Gate Strings 0.28 to 0.27, Tape Drive 0.28 to 0.27 and Velvet Strings 0.25 to 0.23. With a chord struck every 0.5 s over a held note, the level while the notes play changes by about 0.2 dB in a typical preset of each type (median: Tape 0.19 dB, PingPong 0.08 dB, Granular 0.19 dB, Spectral 0.23 dB). The four that moved by more than 1.5 dB were re-levelled with Master Gain to their previous loudness while the notes play: Echo Bass -2.8 dB, Chaos Machine -2.0 dB, Arp Tilt Cascade -1.8 dB and Vowel Ghost +1.6 dB. Arp Tilt Cascade still peaks at full scale, held by the soft limiter, as it did before. Particle Storm is 2.5 dB quieter and was left as it is, because its peaks already reach -0.05 dBFS and raising it would push them into the limiter.
- **Spectral Morph and Particle patches changed level with the host's buffer size** *(shared DSP)* — On a C minor chord struck every 0.5 s, Modulation Maze played 12 dB quieter in a host using 64-sample buffers than at 512 (-18.5 against -6.6 dBFS RMS) and 16 dB quieter at 32, and other factory presets were up to 34 dB quieter at 64 (Granular Fog). There were two causes. The Spectral Morph mixer played sound only in the buffers in which it completed an analysis frame (one buffer in eight at 64 samples, and one step in sixteen at every buffer size in Mono voice mode, which renders in 32-sample steps) and placed the next frame at the wrong point. The Particle oscillator started an extra particle at the start of every buffer, so the smaller the buffer, the denser the swarm. The Spectral Morph mixer now plays every sample, always 1024 samples (23 ms at 44.1 kHz) behind the oscillators (it was 512 at 512-sample buffers), and the swarm follows Density alone. Modulation Maze now plays at -7.2 dBFS at 64-sample buffers and -7.0 at 512. At 512-sample buffers, Arp Chaos Matrix, a Mono patch whose mixer had been near silent at every buffer size, came out 10.1 dB louder, Particle Cloud 4.0 dB quieter and Choppy Texture 2.3 dB quieter; their Master Gain restores their previous loudness. Particle Storm came out 5.9 dB quieter; matching its old level would put its peaks at full scale, so its Master Gain was raised only until its loudest peak reaches -1 dBFS, which leaves it 4.5 dB below its old level. Grain Scatter is 1.3 dB quieter, Particle Beam 0.7 dB, Granular Fog 0.6 dB and Modulation Maze, Ping Garden and Fission Cloud 0.4 dB, and every other factory preset is within 0.3 dB of its old level at 512-sample buffers.
- **Spectral distortion, noise, triangle, Sample & Hold and Pitch Follower patches changed level with the host's buffer size** *(shared DSP)* — On the same struck chord, Glitch Step played 5.1 dB quieter at 64-sample buffers than at 512 (-25.6 against -20.6 dBFS RMS), Half Time Crush 3.4 dB, Gut String 3.2 dB and Degauss Drift 2.6 dB, and 23 other factory presets differed by 0.5 to 1.8 dB. There were five causes. The Spectral distortion had the Spectral Morph mixer's fault: it played sound only in the buffers in which it completed an analysis frame (one buffer in four at 64 samples, one Mono step in eight) and placed the next frame at the wrong point. Ruinae refreshes every setting on every buffer, and choosing the noise colour the oscillator already had restarted its colouring filter, which drained the low end of pink, brown and blue noise, and choosing Triangle again restarted the triangle wave from zero, which made a low triangle up to 8 dB quieter at 64-sample buffers. The Sample & Hold's Slew and the Pitch Follower's tracking moved one sample's worth per buffer, so they ran 64 times slower than set at 64-sample buffers and 512 times slower at 512, and routes from them barely moved. The Spectral distortion now plays every sample, always 512 samples (12 ms at 44.1 kHz) behind its input, the noise and the triangle continue through a refresh, and Slew and tracking take the time they are set to at every buffer size. Glitch Step now plays at -20.4 dBFS at 64-sample buffers and -20.5 at 512, Half Time Crush -18.6 and -18.7, Gut String -22.6 and -23.0 and Degauss Drift -12.4 and -12.5. At 512-sample buffers, Tidal Lock came out 10.0 dB louder (its drone's resonator now follows the played pitch), Spectral Ghost 1.8 dB louder and Ping Garden 1.7 dB quieter; their Master Gain restores their previous loudness. Quantum Field's Sample & Hold now sweeps its spectral tilt fully, which drove it 7.6 dB harder into the output limiter; its Master Gain keeps the limiter's distortion where it was, which leaves it 3.5 dB quieter than before. Bitrot, a Mono patch whose spectral bitcrush played broken frames, came out 8.7 dB quieter and much cleaner: its bitcrush now runs at 4.75 bits instead of 6.25, which gives back the grit it had (-21 dB of distortion against the uncrushed sound, as before), and its Master Gain is at its 2.0 maximum, which leaves it 2.7 dB below its old level. Tidal Breath, a noise pad whose peaks already sat close to the quietest the bank allows, is 2 dB louder through its Master Gain. Particle Cloud is 1.1 dB louder, Rosin Halo 0.9 dB, Benjolin Drift 0.7 dB and Degauss Drift and Rusted Circuit 0.6 dB, Chaos Machine is 0.7 dB quieter, and every other factory preset is within 0.5 dB of its old level at 512-sample buffers (Formant Sea within 0.7 dB; its Spectral delay varies by 0.3 to 0.4 dB from one run to the next).
- **The Additive oscillator clipped above one partial** — It added its partials at full strength each and cut the sum off at a fixed ceiling, so any patch with more than a few partials played as a clipped, near-square wave: Arctic Frost's 128 bright partials spent 96 % of the time on the ceiling, the loudest pad in the bank at -2.3 dBFS RMS. The partials are now scaled so that their sum keeps the loudness of a single partial at any count and tilt and never reaches the ceiling, and they start at spread-out phases so their peaks do not line up; a one-partial patch sounds as before. The 25 factory presets that use it now sound as voiced instead of clipped, and their Master Gain sets them to the typical loudness of the other presets in their category on a struck chord, or as close as their peaks allow under -1 dBFS on a struck or a held chord: Arctic Frost now plays at -20.5 dBFS (it was -2.3), Solar Flare -17.6 (-0.7), Glass Shimmer -15.5 (-2.2), Dreamscape -14.4 (-3.9), Quantum Field -22.5 (-10.2), Fill Cascade -17.2 (-4.9), Euclidean Bells -15.8 (-5.7), Ratchet Bell -17.2 (-6.4), Arp Morph Sequence -15.7 (-5.0), Inharmonic Bells -13.8 (-5.3), Living Harmonics -13.8 (-6.1), Spectral Chop -15.8 (-7.7), Arp Tilt Cascade -15.1 (-8.4), Spectral Ghost -16.8 (-9.2), Metal Resonance -15.5 (-9.1), Aurora Bell -14.6 (-9.7), 3x5x7 Evolving -16.5 (-10.5), Additive Sub -12.6 (-10.3), Rosin Halo -15.5 (-12.7), Velocity Canvas -15.7 (-12.1), Dorian Cascade -15.9 (-13.2), Regal Fanfare -14.6 (-13.1), Vapor Arp -16.0 (-15.1) and Gate Strings -16.0 (-16.4). Digital Decay, whose 1.2-second attack barely opens on a struck chord, is set on a held chord instead: -15.7 dBFS there, its peak at -1 dBFS.
- **Modulation stepped once per audio buffer, so large buffers clicked** — The modulation matrix, and the per-voice routes, were worked out once per buffer and held for the whole of it, so a route moved in steps as long as the buffer: 46 ms at 2048 samples. A route to the morph, a filter, the tilt, the trance gate rate or the master volume then jumped at every buffer, which clicked on note-ons in Granular Fog at 2048-sample buffers (sample-to-sample jumps up to 0.80, against 0.16 at 64). Modulation now advances every 64 samples inside each buffer, on the same grid whatever the buffer size, so a 2048-sample buffer plays what 64-sample buffers play; Granular Fog now jumps by at most 0.16 at every buffer size. The Effect Mix destination and the arpeggiator destinations still update once per buffer (the delay mix glides between updates). CPU use is within 2.5 % of before (paired, pinned measurement on six presets: -1.1 % at 64-sample buffers, +1.5 % at 512, +2.3 % at 2048). At 512-sample buffers, Velocity Canvas came out 2.4 dB louder and Tidal Lock 2.0 dB quieter; their Master Gain restores their level. Self Osc Ping is 0.9 dB quieter, and every other factory preset is within 0.6 dB of its level at 512-sample buffers.
- **Notes started and stopped at the start of the audio buffer** — Every note-on and note-off, from the host and from the arpeggiator, took effect at the first sample of the buffer it arrived in, whatever its position inside it, so a note could start or stop up to 46 ms early at 2048-sample buffers (11.6 ms at 512) and arpeggiator steps landed on the buffer grid instead of their beat. Notes now start and stop at their own sample: Ruinae renders the buffer in segments split at each note, so a 2048-sample buffer plays what 64-sample buffers play. Pitch bend and per-note expression move with the notes, so an expression sent with a note-on still reaches it. The arpeggiator still picks up the notes you play at the start of the buffer, where it builds its pattern. CPU use is within 3 % of before (paired, pinned measurement on six presets: +0.9 % at 64-sample buffers, +2.7 % at 512, +2.0 % at 2048). On a C minor chord struck every 0.5 s, the factory presets whose level differed between 64- and 512-sample buffers by more than 0.5 dB went from 15 to 11, and between 2048 and 512 from 28 to 20; at 512-sample buffers every factory preset is within 0.9 dB of its previous level (Euclid Pluck 0.9 dB louder).

- **Arpeggiator and trance gate steps could land a sample late, depending on the buffer size** *(shared DSP)* — At the start of every buffer the arpeggiator and the trance gate line their step clock up with the host's beat position. They rounded the position within the step down, and the number, which is usually a whole sample, often came out a hair below it, so the clock started one sample behind and a step fired one sample late, at some buffer sizes and not others (a 1/8 step at 120 BPM missed at a fifth of the 64-sample buffers). It now rounds to the nearest sample, so every step lands on its beat whatever the buffer size. The bar position the arpeggiator's Retrigger: Beat mode reads had the same fault and is fixed the same way.

### Changed

- **Built with VST3 SDK 3.8.1.**

- **Random, Sample & Hold and Rungler start the same way every time** — These modulation sources now restart their random sequence when the plugin is prepared or reset (playback start, a sample-rate or block-size change). Before, each restart continued the sequence where the last one left off, so the same project could sound slightly different depending on how often the host had prepared the plugin. Patches that modulate from these sources play a different (but now repeatable) random sequence: 16 of the factory presets, for example Arp Chaos Matrix, Fission Cloud, Particle Storm and Benjolin Drift.

## [0.12.4] - 2026-11-02

### Fixed

- **The AUv3 version ran only on Apple Silicon** — In the macOS installer, the AUv3 app (`Ruinae AUv3.app`) and the extension inside it were built for Apple Silicon only, while the VST3 and AU beside them were universal, so on an Intel Mac the AUv3 version did not load. Both are now universal (Apple Silicon and Intel), like the rest of the package.
- **The update check never worked on Linux** — The check could not fetch over https, so the update banner never appeared on Linux. It now fetches through the system's libcurl (`libcurl.so.4`, or `libcurl-gnutls.so.4`), loaded when the check runs; on a system without libcurl the check stays silent, as before.

## [0.12.3] - 2026-10-28

Fixes found while tuning Iterum's Granular, Spectral and Shimmer modes. Ruinae's Granular and Spectral delay types
and its harmonizer run the same KrateDSP engines, so those fixes are listed here too and marked *(shared DSP)*.

### Fixed

- **Arpeggiator Euclidean mode at 32 steps went silent when rotated** *(shared DSP)* — The step mask was built with a shift by the full 32-bit width, which gave an empty mask, so a 32-step Euclidean pattern with any Rotation (and a full 32 of 32) played no notes. It now plays every hit.
- **Spectral delay was up to 6 dB too quiet** *(shared DSP)* — Each frequency band is delayed in whole analysis frames, and delay times between two frames were reached by blending the two frames, which partly cancels: at 250 ms a tone came back 4.7 to 5.8 dB low and short notes 5 dB low. The delayed bands now come from the nearer frame, shifted the rest of the way in phase, so the echo comes back at full level at any delay time. Patches using the Spectral delay type get a louder echo.

- **Reset to default jumped 28 menus to their first option** — Polyphony, both oscillators' Waveform and Sync Waveform, Ring Freq Mode, Phaser Stages, Num Voices, Voice Allocation, the eight Mod Scale menus and every Note Value (Gate, LFO 1 and 2, Chaos, Delay, Phaser, Flanger, Chorus, S&H, Rnd, Arp) opened on the right value in a fresh instance, but a host's "reset to default" (for example a double-click) put them on their first option instead (Polyphony 1, Mod Scale x0.25). They now reset to the value they open with.

- **Granular delay played almost nothing at Pitch 0** *(shared DSP)* — Every grain held a single sample of the buffer instead of playing it, so at Pitch 0 the wet signal was a faint low thump (a 1 kHz tone came back with 10 zero crossings a second instead of 2000). Pitch was also wrong above 0, and reverse grains held a sample too. Grains now play the delayed audio at the set pitch, forwards or backwards, live and while frozen.
- **Granular delay level grew with Density and lost 3 dB in the centre** *(shared DSP)* — Overlapping grains were scaled by 1/√n, which lets grains reading the same audio grow louder as Density rises, and centred grains used a mono pan law on stereo audio. Grains are now normalised by their summed envelopes, so an unpitched, unsprayed delay passes at unity at any Density, and centre keeps both channels at full level. Dense pitched or sprayed grain clouds come out quieter than before.
- **Harmonizer voices were up to 1.6 dB too quiet in PitchSync mode** *(shared DSP)* — The pitch shifter splices between two read positions and started each new one at an arbitrary offset, so on a held note the two partly cancelled during every crossfade (1.2 to 1.4 dB at +12 and +24 st). Notes below 173 Hz fared worse because the pitch detector could not see them, and above +12 st the outgoing read position ran out of range before its fade ended and played unshifted. Each splice now starts where the audio best matches, and pitch is detected down to 50 Hz, so voices come back at full level from -12 to +24 st (within 0.3 dB, 55 to 880 Hz). Low notes now get grains long enough to hold two periods, which adds up to 20 ms of latency to PitchSync voices below 100 Hz. The other harmonizer modes are unchanged.
- **Harmonizer clicked in PitchSync mode when the input jumped up in pitch** *(shared DSP)* — The pitch shifter sizes its grain to the detected pitch, and when the grain shrank in the middle of a splice the read position jumped to the new limit. The read now runs on until it is back under the grain, so a line that leaps from a low to a high note no longer clicks.
- **The plugin bundle reported version 0.8.0** — The bundle's `moduleinfo.json` (and, on macOS, the version Finder shows for the bundle) carried the shared build's version 0.8.0 instead of the plugin's own. It now matches the version shown in the editor. Hosts never used this value for anything audible; it matters for tools that list installed plugins.

## [0.12.2] - 2026-07-24

Fixes in the shared KrateDSP arpeggiator engine, found by an adversarially-verified
audit of the MIDI signal flow in Gradus. Ruinae drives the same engine, so they are
listed here too and marked *(shared DSP)*. No Ruinae-specific code changed.

### Fixed

- **Notes cut short mid-step in Chord and Ratchet modes at gates above 100 %** *(shared DSP)* — Those modes replace the previous step's notes outright, but the previous step's scheduled release was not cancelled, so it fired part-way through the step that had just re-struck the same pitch. Measured on a sustained triad at 180 % gate: the first step sounded its full length and every step after it was clipped by 20 %, with an audible gap before the next strike.
- **Phantom note-offs when a single block emitted more events than it could carry** *(shared DSP)* — Each block has a fixed event budget. Once it filled, the engine stopped writing note-ons but carried on recording them as sounding and scheduling their releases, so it emitted note-offs for notes that never started. A 20-note chord at 1/64 produced 2708 of them. Reachable with a large chord at a fast rate, especially with ratchets.
- **Strummed chord notes could be emitted outside the block they belong to** *(shared DSP)* — The Strum control staggers a chord's notes in time, but that stagger was added after the safety clamp rather than before it. At 48 kHz a 50 ms strum in a 64-sample block placed note-ons roughly 2400 samples past the end of the block, while their releases still fired on time.
- **Negative Humanize could kill a note the instant it was struck** *(shared DSP)* — Humanize shifts a step earlier or later, but in Chord and Ratchet modes the *release* of the previous step kept the un-shifted position. Shifted early, the new note-on came before the old release, so for a pitch held across two steps the note was silenced immediately. Measured 48 such inversions in a single 400-block run at 75 % Humanize.
- **Positive Humanize cut notes short, and past a point orphaned them entirely** *(shared DSP)* — The gate length was counted from the step's un-shifted position, so a note shifted later lost exactly its shift from its own gate. Once the shift exceeded the gate, its release was scheduled *before* its note-on: an orphan note-off, and a note with nothing to release it. Measured 39 occurrences at 1/32 with a 1 % gate and full Humanize.
- **With Retrigger = Beat, the first step of each bar played the previous bar's continuation** *(shared DSP)* — A gate near 100 % puts the previous step's release exactly on the bar line, and the release was handled ahead of the bar reset even though the documented priority puts the bar first. The pattern reset then slipped a full step, so the bar opened on the wrong note — pitch 55 instead of 48 in the new regression test.
- **Ratchet decay could emit notes at velocity 0** *(shared DSP)* — A high Ratchet Decay drove later subdivisions to zero velocity, which many hosts read as a note-off. Ratchet subdivisions now floor at velocity 1, matching every other emission path.

### Changed

- **Eleven arpeggiated factory presets sound slightly different** — *Arp Chaos Matrix*, *Chaos Garden*, *Chaos Step*, *Dorian Cascade*, *Lydian Aurora*, *Noise Tick*, *Ratchet Fury*, *Reich Drift*, *Spectral Ratchet*, *Stab Machine* and *Vox Oracle* all use gates above 100 % or Humanize, so the two fixes above change what they emit. Note timing and pitch are unchanged; what changes is where the note-offs land — the notes now sustain for the length the gate asks for instead of being clipped early. Their reference captures were regenerated accordingly.

## [0.12.1] - 2026-07-21

Fixes in the shared KrateDSP arpeggiator engine, found while auditing Gradus.
Ruinae drives the same engine, so they are listed here too and marked
*(shared DSP)*. No Ruinae-specific code changed.

### Fixed

- **Arpeggiated notes cut short, and arp events emitted out of time order, during a big sustained chord** *(shared DSP)* — The engine's scheduled-note-off ring held 32 entries, but a full 32-note chord sustained at the maximum 200 % gate overlaps itself across two steps and needs 64. Measured on such a chord the ring overflowed 307 times in a single run; each overflow fired the oldest note's note-off early — truncating that note — and emitted it at the start of the block, after notes that had already been placed later in it. That produced 28 events stepping backwards in time. Ruinae passes the arpeggiator's output straight to the host without re-sorting, so those were reaching the host as-is.
- **Out-of-bounds write while tracking sounding notes** *(shared DSP)* — The single-note path stored into the sounding-note array *before* checking it against the array's bound. A chord can leave that array full, and a gate above 100 % keeps those notes sounding into the next step, so the following single note wrote one element past the end.

## [0.12.0] - 2026-07-20

Two strands of work: a rebuild of the factory preset bank, and the remediation of
a full-codebase audit of Ruinae. Several entries below are fixes in shared KrateDSP
components that Ruinae uses; they are listed here because they change how Ruinae
sounds or behaves, and are marked *(shared DSP)*.

### Added

- **Factory bank rebuilt — 168 presets across 15 categories** — Every one of the
  original 148 presets was rewritten. The bank had drifted toward a house sound:
  most presets leaned on the same saw-into-ladder voice with reverb, so they were
  hard to tell apart and large parts of the synth were never demonstrated by
  anything. Each preset now has a stated identity and between them they exercise
  every oscillator engine, every filter type, every distortion and delay type, the
  harmonizer, the mod matrix, the chaos and rungler sources, and the arpeggiator's
  lane system
- **Twenty arpeggiated presets in the Rhythmic category** — Rhythmic previously
  contained exactly one preset that used the arpeggiator. It now has twenty-one,
  taking the category to 40. These are deliberately not more of what the dedicated
  Arp categories already do: those run the arp on its own to demonstrate a lane or
  a mode, whereas each of these pairs it with a second rhythmic element — a trance
  gate, a transient duck, a Euclidean gate, a ratchet lane or a tempo-synced
  effect — whose cycle length does not divide the arp's, so the two grids drift
  against one another. *Polymeter Pulse* is the clearest case: lane lengths of 5,
  7, 3 and 4 produce a 420-step cycle from entirely static data

### Fixed

- **Spectral-freeze presets playing one fixed pitch regardless of the note
  played** — The oscillator adapter had no frequency handling for the spectral
  freeze engine, and the frozen spectrum itself was a hard-coded 440 Hz sine, so
  every note in every spectral-freeze preset sounded concert A. Affected nine
  presets including *Frozen Time* and *Nebula Rise*. The played note is now
  expressed as a pitch shift away from the frozen reference, and the shift range
  was widened so notes at the top of the keyboard are reachable *(shared DSP)*
- **The self-oscillating filter never actually self-oscillating** — Ruinae mapped
  its Q range of 0.1–30 linearly onto the filter's normalized resonance, but the
  filter only begins to oscillate above 0.9 normalized, which required a Q above
  27 out of a maximum of 30. Every preset built around this filter was therefore
  silent — all three measured a peak of exactly zero. Oscillation now begins
  around Q 10, and the three affected presets produce sound without any change to
  their stored data
- **Filter resonance stored as a normalized fraction instead of a Q value** — 116
  of 150 factory resonance values had been authored as if the field ran 0–1, but
  it is a raw Q in the range 0.1–30. Values intended as moderate resonance were
  landing at or near the bottom of the range, which is why so much of the bank
  sounded flat and characterless. All affected presets were remapped onto a
  musical Q range; two bandpass presets that grew quieter under the remap (higher
  Q narrows their band rather than adding a boost) were re-balanced individually
- **Filter resonance defaulting to the bottom of its range** — A new instance, and
  a host's "reset to default" on the resonance control, both landed on Q 0.1 — no
  resonance at all. The default is now Q 0.707 (Butterworth) in the processor, the
  preset format and the registered parameter alike. Saved projects are unaffected
  because they carry explicit values
- **Crash after closing the editor, switching tabs, or switching mod source** — The controller cached raw pointers to nine frame-owned views (the LFO 1/2 waveform, chaos, rungler, sample & hold and random visualisers, plus the three sidechain indicator labels). Three separate teardown paths destroyed those views without clearing the pointers: editor close, a MainTab switch away from MOD, and any change of the Mod Source dropdown. Because a dangling pointer is non-null, it passed every `if (ptr)` guard at the places they were read, so the next preset load or automation sync walked freed memory. All three paths now clear them
- **Unison notes sounding thinner than the voice count** — In the shared voice allocator, a unison group that had to steal voices could be handed the same voice slot more than once: several note-ons targeted one physical voice, so a four-voice unison could sound as few as one. Reachable by raising the unison count while notes are held. Each voice is now claimed as it is committed *(shared DSP)*
- **Reverb type switch double-reverberating and jumping ~3 dB** — Two faults in the same crossfade. The incoming reverb already processed the whole block, but when the crossfade finished mid-block the remainder was run through it a second time, producing a doubly-reverberated tail. Separately, both reverbs were fed the user's dry/wet mix, so each emitted its own copy of the dry signal; the equal-power crossfade gains sum to √2 at the midpoint, which is correct for two decorrelated tails but swelled the shared dry part by about 3 dB every time the type changed. Both reverbs now run 100 % wet with the mix applied outside them, matching how the delay slot already worked
- **Flanger and chorus reverting to defaults after loading a preset** — Both were driven only by live control changes. Loading a preset resets the DSP, and nothing pushed the stored values back down, so a recalled preset ran the flanger and chorus at their reset defaults until a control was touched. They are now re-applied from saved state every block, like every other effect
- **A reused voice playing the previous note's pitch** — Portamento state was cleared by neither voice reset nor note-on. If a glide was interrupted partway and the voice was later reused for an unrelated note, the first block resumed the old glide and overwrote the new note's frequency. Legato glides are unaffected
- **OSC A and OSC B Level doing nothing in SpectralMorph mode** — The level scaling only ran in the crossfade mixer, so in SpectralMorph mode the raw oscillators were fed straight to the spectral morph. Both the Level knobs and the OscALevel/OscBLevel modulation destinations were inert. Levels now apply to the morph inputs; note that in this mode OscLevel modulation is block-rate, since the morph is block-based
- **Modulation not returning to its base value when a route is removed** — Effect Mix and all six AllVoice destinations (voice cutoff, morph, trance gate rate, spectral tilt, resonance, filter envelope amount) only wrote to the engine when the modulation offset was non-zero — which is exactly when the base value needed restoring. Removing a route, bypassing it, or turning its depth to zero left the last modulated value stuck until the underlying parameter was touched. The global filter and master gain never had this problem, and all seven now behave the same way
- **Sidechain status parameter colliding with an arpeggiator parameter** — The hidden sidechain-active parameter used ID 3400, inside the arp routing range and sharing its ID with an arp parameter. VST3 requires unique parameter IDs, and changes to 3400 were being dispatched to the arp handler. It has moved to 3500, outside that range. The parameter is hidden and not persisted, so no preset migration is needed
- **Ring modulator chirping after a reset** — Reset zeroed the carrier frequency smoothers instead of snapping them, so the carrier swept up from near 0 Hz over the following 5 ms *(shared DSP)*
- **LFO fade-in running for the wrong duration after a sample rate change** — The fade-in increment was not recomputed when the LFO was re-prepared, so at double the sample rate the fade completed in half the intended time *(shared DSP)*
- **Harmonizer voice jumping to full level when unmuted** — Of the three pitch-shift paths, only PhaseVocoder kept a muted voice's smoothers running. In the other two the level smoother froze, so unmuting arrived at full gain in a single block instead of over its 5 ms ramp *(shared DSP)*
- **Click when enabling or disabling the delay or reverb** — Both were instant on/off switches, so an audible wet tail was cut in a single sample, and re-enabling replayed whatever was left in the buffers. Both now fade their wet signal over about 20 ms and clear their buffers only once the fade completes, so the tail is heard out and the next enable starts clean
- **Active voice count reading zero in mono mode** — Mono bypasses the voice allocator, so anything reading the engine's active-voice count saw zero for the whole of a mono performance *(shared DSP)*
- **Parameter count sentinel smaller than the real parameter IDs** — `kNumParameters` was 3401 while parameters ran up to 3445, breaking its documented "one past the highest ID" contract

### Changed

- **No more memory allocation on the audio thread** — Restoring a preset's modulation routes allocated on the audio path on every preset load, and the arpeggiator's skip messages allocated on their first send per lane. Route restore now happens on the message thread alongside the rest of the preset, the skip-message fields are created up front, and three one-time handshake messages to the editor moved out of the audio callback into activation
- **Lower CPU cost for the phaser, formant filter, ring modulator and SVF filter** — The phaser derived the same allpass coefficient once per stage (up to 24 `tan` calls per sample in stereo) and recomputed its sweep bounds every sample though they only depend on settled parameters. The formant filter — the most expensive per-voice filter — recomputed all five biquads on every sample regardless of whether anything had changed. The ring modulator recomputed the sine carrier's phasor constant per sample, defeating the point of the phasor. The SVF ran a `tan` for its second stage even in single-stage mode, where that stage is never used. All four are output-identical
- **Phaser and flanger feedback saturation** — Both now use the same fast hyperbolic-tangent approximation the chorus already used. This is a genuine, very small change to the sound of the feedback path (worst-case error about 0.0018 across the usable range), not a bit-identical optimisation
- **Mono voice rendering** — The mono path rendered one sample at a time, re-running all of the voice's per-block setup for every single sample. It now renders in 32-sample chunks. Portamento is still advanced per sample, but the pitch is applied at chunk boundaries — about 0.7 ms at 44.1 kHz — rather than per sample
- **Arpeggiator note timing documented as block-quantised** — Note events are dispatched at block boundaries rather than at their exact sample offset. This is unchanged behaviour, now stated in the code rather than left implicit
- **Internal: arpeggiator preset regression coverage widened** — The golden-MIDI
  regression test selected presets by an "Arp" category-name prefix, which meant an
  arpeggiated preset filed under any other category was not covered at all — one
  had in fact been shipping that way. It now selects on the preset's actual
  arpeggiator state, so an arp preset is covered whichever category it ships in.
  Coverage went from 25 presets to 46
- **Internal: parameter modules consolidated** — The OSC A and OSC B parameter modules (about 1670 lines, identical apart from the bank letter) and the chorus and flanger modules were each collapsed to a single implementation with thin per-bank bindings, and the OSC dropdown labels now come from one canonical table instead of three hand-synced copies. `applyParamsToEngine`, an ~810-line function, is split into fourteen per-section helpers. No behaviour or preset-format change: the saved byte streams are pinned by tests

### Removed

- **Unused arpeggiator parameter IDs 3399–3401** (velocity curve type, velocity curve amount, transpose) — Declared but never registered, processed, saved or loaded by Ruinae; the backing values were never read. Gradus keeps its own definitions at the same numbers, and the arp save format the two plugins share does not include them
- **Dead debug scaffolding** — Compiled-out phaser, trance gate and effects-chain trace helpers, including a mutable global shared between two source files

## [0.11.2] - 2026-05-25

### Fixed

- **Delay effect dry signal arriving late** — When the delay slot was enabled, the latency-compensation delay was applied to the per-type delay processor's already-mixed dry+wet output, dragging the dry portion back by ~6144 samples (~140 ms at 44.1 kHz). At low mix values (e.g. 20 %) the synth attack audibly lagged the MIDI note. Fixed by forcing each delay processor to 100 % wet internally, capturing the dry input before delay processing, and performing `(1-mix)·dry + mix·compDelayedWet` outside the delay block. Dry is now immediate; wet stays comp-aligned across delay types so cross-fades and type switches remain smooth. Includes a smoothed external mix to avoid zipper noise.

## [0.11.1] - 2026-04-08

### Fixed

- **Oscillator mix leaking NaN/Inf on ARM (Apple Silicon)** — At mix position 0.0 or 1.0, the crossfade formula `oscA * 0.0 + oscB * 1.0` could leak NaN/Inf values from the Chaos oscillator through FMA contraction on ARM. Added explicit branches at mix extremes to bypass the multiply entirely

## [0.11.0] - 2026-03-31

### Added

- **Per-lane speed multipliers** — Each arpeggiator lane (velocity, gate, pitch, modifier, ratchet, condition, chord, inversion) can run at its own clock rate from 0.25x to 4x, adding a second dimension of polyrhythmic complexity on top of independent lane lengths. Uses fractional accumulators for sample-accurate timing. Click the speed label in any lane header to select from 10 discrete values.
- **8 new arp parameters** (IDs 3380-3387) — One speed multiplier per lane, registered as discrete RangeParameters with 10 steps. Fully automatable and preset-compatible with Gradus.

## [0.10.0] - 2026-03-20

### Added

- **MPE (MIDI Polyphonic Expression) support** — Per-note expression routing via VST3 NoteExpression events. Each voice tracks its own noteId, enabling independent per-note tuning (±120 semitones), volume (0–4x gain), and brightness (±48 semitone filter cutoff offset). The shared MIDI dispatcher's C++20 concept detection automatically routes MPE events when the noteId-aware callbacks are present
- **Per-note pitch via NoteExpression tuning** — Expression tuning offsets applied multiplicatively to oscillator frequencies, stacking with per-oscillator tuning and modulation
- **Per-note volume via NoteExpression volume** — Expression volume multiplied into the VCA stage alongside the amplitude envelope
- **Per-note brightness via NoteExpression brightness** — Expression brightness mapped to ±48 semitone filter cutoff offset, adding spectral control per voice
- **Global pitch bend callback** — `onPitchBend` routes through the existing NoteProcessor for global pitch bend, combinable with per-note expression tuning
- **noteId-aware voice allocation** — Engine stamps noteId on allocated voices and uses noteId-first lookup for note-off, ensuring accurate MPE voice targeting

### Fixed

- **Arpeggiator note value dropdown count mismatch** — Tests hardcoded 21 entries (stepCount=20) but the DSP layer's `kNoteValueDropdownCount` was updated to 30. Fixed tests and added missing note value labels (2/1, 3/1, 4/1 variants) to `formatArpParam`

## [0.9.13] - 2026-03-17

### Fixed

- **Envelope timing completely wrong** — Amp and mod envelope decay/attack/release times were drastically shorter than specified (e.g., 10s decayed in ~1s). Root cause: curve amounts were never applied to amp and mod envelopes, leaving them on the one-pole exponential path instead of the phase-based table path. Added float curve setter overloads in engine and wired them in the processor
- **Bezier curves ignored by envelopes** — Bezier control points were stored in parameters but never forwarded to the DSP engine. Added Bezier curve setters for all three envelopes (amp, filter, mod) and conditional application in the processor when Bezier mode is enabled
- **ADSR playback dot doesn't follow curve** — The playback indicator dot moved in a straight line instead of tracing the drawn curve path. Added inverse curve table lookup to compute the correct phase from the output level, so the dot now follows Bezier and power curves accurately

### Changed

- **ADSR mode toggle labels** — In the expanded overlay (>500px width), the Bezier/Simple toggle button now shows full "Bezier"/"Simple" labels instead of abbreviated "B"/"S"

## [0.9.12] - 2026-03-13

### Added

- **Mod source visualisers** — UI-thread visualisers for Rungler (XY Lissajous plot, CV staircase, shift register bits), Sample & Hold (scrolling time-series with trigger markers and slew smoothing), and Random (scrolling output with smoothness morphing) mod sources. Also added shared LFO waveform and Chaos mod display components
- **Sidechain input bus** — Auxiliary stereo sidechain input for audio-dependent mod sources (EnvFollower, PitchFollower, Transient). Falls back to analyzing the synth's own output when no sidechain is connected
- **Sidechain status indicators** — CTextLabel indicators on EnvFollower, PitchFollower, and Transient mod source views showing connection state (green "SIDECHAIN ACTIVE" / amber "NO SIDECHAIN — analyzing synth output")
- **ADSR expanded overlay** — New overlay component for expanded ADSR envelope editing

## [0.9.11] - 2026-03-12

### Added

- **Chorus effect** — New stereo chorus DSP processor (Layer 2) with LFO-modulated delay lines, configurable depth and rate, and true dry/wet crossfade. Parameters: Rate (0.1–5 Hz), Depth, Mix, Voices (1–4), Stereo Spread
- **Chorus UI controls** — New CHORUS fieldset on the FX tab with enable toggle, knobs, and voice selector
- **Chorus preset support** — Chorus parameters included in state save/load with backward-compatible defaults for older presets

### Fixed

- **Harmonizer + reverb clipping artifacts** — Combined signal from harmonizer voices exceeded ±1.0, causing hard compression through the output limiter. Fixed with three changes: harmonizer wet bus now scales by 1/√N (N = active voices), new threshold-based soft limiter (`softLimit`) preserves signals below 0.85 and only saturates peaks, and inter-stage soft limiting between harmonizer and reverb prevents overdriving the reverb feedback network. Click count reduced ~60%, max sample step reduced ~25%

## [0.9.10] - 2026-03-12

### Added

- **Flanger effect** — New stereo flanger DSP processor (Layer 2) with modulated short delay line, LFO-driven comb-filter sweep, and tanh-clipped feedback for resonance control. Parameters: Rate (0.05–5 Hz), Depth, Feedback (±1.0), Mix (true dry/wet crossfade), Stereo Spread (0–360°), Waveform (Sine/Triangle), Tempo Sync with note value selection
- **Modulation type selector** — The phaser enable toggle is replaced by a three-way selector (None / Phaser / Flanger) in the modulation slot. Switching between effects uses a 30ms linear-ramp crossfade for click-free transitions. Only one modulation effect is active at a time
- **Flanger UI controls** — Modulation fieldset shows context-appropriate controls: flanger knobs and dropdowns when Flanger is selected, phaser controls when Phaser is selected, or a "No modulation" label when None is selected
- **Backward-compatible preset migration** — Old presets with `phaserEnabled` are automatically migrated: enabled → Phaser, disabled → None. All flanger parameters default gracefully when absent from older state streams

### Changed

- **Modulation fieldset renamed** — "PHASER" fieldset is now "MODULATION" to reflect the expanded modulation slot

## [0.9.9] - 2026-03-11

### Fixed

- **Dattorro plate reverb bandwidth filter** — Filter coefficient derivation was inverted, producing a 3.8 Hz lowpass instead of the near-transparent filter specified in the Dattorro paper. The reverb now has proper frequency response and much richer sound
- **Plate reverb decay range** — Recalibrated roomSize-to-decay mapping from [0.75, 0.9995] to [0.50, 0.90] to give musically useful RT60 range (~2-12 seconds) with the corrected bandwidth filter. Previously roomSize=100% produced a 42-minute tail
- **Plate reverb output gain** — Reduced from 3.0 to 0.6 to compensate for correct bandwidth filter energy levels
- **Tank modulation interpolation** — Upgraded DD1 modulated allpass reads from linear to cubic Hermite interpolation, reducing HF loss in the recirculating tank
- **LFO amplitude drift on rate changes** — Gordon-Smith phasor now renormalized to the unit circle when modulation rate changes, preventing amplitude drift
- **Input diffusion stale buffers** — Diffusion allpasses are now always processed (even at diffusion=0) to prevent stale audio bursts when re-enabling diffusion
- **DD2 integer delay read** — Fixed unnecessary linear interpolation on integer-length delays
- **Output tap bounds checking** — Tap positions are now clamped against section lengths in prepare() to prevent buffer overruns at unusual sample rates
- **Per-sample damping overhead** — Damping filter coefficient now cached to avoid redundant exp() calls when cutoff hasn't changed

## [0.9.8] - 2026-03-08

### Added

- **Arpeggiator Chord Lane** — New per-step chord type lane (None/Dyad/Triad/7th/9th) that generates chords by stacking diatonic scale degrees using the arp's scale harmonizer. Transforms the arpeggiator from a single-note sequencer into a harmonic sequencer
- **Arpeggiator Inversion Lane** — Per-step chord inversion control (Root/1st/2nd/3rd) for voice-leading variety across the pattern
- **Global Voicing Mode** — Close, Drop-2, Spread, and Random voicing options that control how chord notes are distributed across registers
- **5 new "Arp Chords" factory presets** — Diatonic Triads, Minor 7th Pulse, Chord Cascade, Spread Ninths, Stab Machine

### Fixed

- **Condition lane popup menu positioning** — COptionMenu popups on condition, chord, and inversion lanes now appear at the clicked step instead of at an incorrect offset

## [0.9.7] - 2026-03-08

### Added

- **Arpeggiator Pitch as global modulation source** — Arp pitch (last played arp note) is now available as a modulation source in the global mod matrix, enabling pitch-following effects like filter tracking or delay time modulation

### Changed

- **Enriched factory presets** — Deeper modulation routing across factory presets for more expressive out-of-the-box sound design

### Fixed

- **Voice mod routes disappearing on click** — Clicking any control in a voice modulation row caused all voice routes to vanish. Root cause: VST3's synchronous `sendMessage→notify` chain caused re-entrant `VoiceModRouteState` responses to overwrite the grid during callback execution
- **Voice mod route delete button not working** — The remove button appeared to do nothing because the processor's synchronous response overwrote the grid mid-loop, undoing the shift-up operation
- **Voice route interactions corrupting global mod parameters** — Voice route detail controls (curve, smooth, scale, bypass, amount) were incorrectly calling `beginEdit`/`performEdit`/`endEdit` on global mod matrix parameter IDs. Voice routes now communicate exclusively via IMessage

## [0.9.6] - 2026-03-07

### Fixed

- **ADSR envelope edits not persisting when switching tabs** — Dragging envelope control points only called `performEdit` (sending values to the host/processor) but did not call `setParamNormalized` to update the controller's internal parameter state. Switching between envelope tabs and back would show stale pre-edit values. Now both calls are made, matching the pattern used by all other custom editors.

## [0.9.5] - 2026-03-05

### Added

- **In-plugin update checker** — Automatically checks for new versions on editor open (24h cooldown) and shows a non-intrusive banner with download link when an update is available
- **"Check for Updates" button** — Manual version check in the settings panel
- **Version label** — Dynamic version display in the top bar
- Version dismiss functionality for update notifications
- **Category dropdown in quick-save preset dialog** — Preset save dialog now includes a category selector

### Changed

- **Removed dynamic voice-count gain compensation** — Eliminated phantom volume boost caused by gain scaling adjusting mid-note when voices overlapped

### Fixed

- **Harmonizer silent after preset load** — Use-after-free crash on preset switch fixed by nulling dangling view pointers
- **Global LFO retrigger not firing on note-on** — LFO phase was not resetting when retrigger was enabled
- **Near-silent chaos presets** — Chaos oscillator presets producing barely audible output due to incorrect gain staging
- **VSTGUI crash during rapid preset switching** — Multiple use-after-free and null-pointer issues in view lifecycle during bulk parameter loads
- **Preset loading race conditions** — RTTransferT lock-free transfer prevents data races on voice routes during preset switches
- **Spectral distortion drive scaling and output buffer clobbering** — Drive parameter had incorrect range mapping; output buffer was being overwritten
- **Inactive spectral distortion controls not dimmed** — Curve dropdown and bits controls now gray out based on spectral mode selection
- **Bass presets missing from preset browser** — Category filtering excluded bass subcategory
- **Euclidean Bells preset** — Opened filter and initialized all partials to full amplitude

## [0.9.4] - 2026-03-02

### Added

- **ARP Save Preset button** — "Save" button on the arpeggiator tab opens the ARP preset browser with the save dialog shown, defaulting to "Arp Classic" subcategory
- **Shared OutlineBrowserButton** — Unified outline button component for preset browser and save dialog, replacing duplicated CTextButton/DialogButton classes

### Changed

- **Distinct FX tab section colors** — Each effect section (Phaser, Delay, Harmonizer, Reverb) now has its own accent color
- **MOD tab layout** — Redistributed controls and fixed mod source dropdown display
- **Preset browser filtering** — ARP presets hidden from synth preset browser via tab label filtering

### Fixed

- **CI AUv3 verify step** — No longer fails when only a subset of plugins changed

## [0.9.3] - 2026-03-02

### Added

- **30 new synth presets** across 6 categories: Basses (5), Leads (5), Pads (5), Rhythmic (5), Textures (5), Experimental (5)
- **Crash-proof preset loading** — RTTransferT lock-free triple-buffer safely transfers preset state to the audio thread, preventing data races on voiceRoutes during preset switches

### Fixed

- **Chaos oscillator producing inaudible DC output** — Lorenz, Rossler, and Chua attractors were evolving at sub-audio rates (0.3-10 Hz instead of 440 Hz) due to incorrect baseDt calibration. Recalibrated all three attractors and adjusted gain compensation. The Chaos Wind preset and all chaos-type oscillator presets now produce proper audible audio.

## [0.9.2] - 2026-03-01

### Added

- **Ring Modulator distortion type** — New per-voice distortion with internal sine oscillator, waveform selection (Sine, Triangle, Square, Saw), fixed/ratio frequency modes, depth control, and stereo spread
- **Ring Modulator DSP processor** (KrateDSP Layer 2) with DC offset removal

### Changed

- **UI layout: taller Row 1 and Row 2** — Added 25px height to each of the first two rows on the Sound tab for better visual spacing
- **Knob label positioning** — Labels beneath ArcKnobs in oscillator, filter, and distortion sub-panels now render below the knob rather than overlapping it
- **Sub-panel heights increased** — Oscillator type-specific panels (32→48px), filter/distortion sub-panels (88→113px) to use the added room

## [0.9.1] - 2026-02-28

### Added

- **Arpeggiator Scale Mode** — Optional musical scale constraint for the arpeggiator
  - 16 scale types: Chromatic, Major, Natural Minor, Harmonic Minor, Melodic Minor, Dorian, Phrygian, Lydian, Mixolydian, Locrian, Major Pentatonic, Minor Pentatonic, Blues, Whole Tone, Diminished (W-H), Diminished (H-W)
  - 12 root notes (C through B)
  - Pitch lane interprets step values as scale degree offsets when a non-Chromatic scale is active (e.g., +2 in C Major = E, not D)
  - Correct octave wrapping for all scale sizes (5-12 notes)
  - Scale Quantize Input toggle: snaps incoming MIDI notes to the nearest scale note before entering the arp pool
  - Root Note and Scale Quantize Input controls dim when Chromatic is selected
  - Pitch lane popup suffix changes from "st" to "deg" in scale mode
  - Chromatic mode (default) is identical to pre-feature behavior

- **Harmonizer scale extension** — Harmonizer dropdown now exposes all 16 scale types (was 9)

### Changed

- VST3 post-build copy destination changed from `C:/Program Files/Common Files/VST3` to `%LOCALAPPDATA%/Programs/Common/VST3` (no admin required)

## [0.9.0] - 2026-02-27

### Added

- **Preset Browser**
  - Overlay-based preset browser with category and subcategory filtering
  - Case-insensitive name search
  - Persistent preset browser button in the top bar across all tabs

- **Factory Presets** (14 presets across 6 categories)
  - Arp Acid: Acid_Line_303, Acid_Stab
  - Arp Classic: Basic_Up_1-16, Down_1-8, UpDown_1-8T
  - Arp Euclidean: Bossa_E(516), Samba_E(716), Tresillo_E(38)
  - Arp Generative: Chaos_Garden, Spice_Evolver
  - Arp Performance: Fill_Cascade, Probability_Waves
  - Arp Polymetric: 3x5x7_Evolving, 4x5_Shifting

### Fixed

- **Stuck notes with arp slide modifier**: Poly-legato glide changed voice pitch without updating the voice allocator's note tracking, so the subsequent noteOff for the new pitch couldn't find the voice. The allocator note is now updated after glide.

## [0.8.0] - 2026-02-25

### Added

- **Arpeggiator UI** — Full arpeggiator interface in the SEQ tab
  - Specialized lane views for Velocity, Gate, Pitch, Modifier, Ratchet, and Condition
  - `ArpConditionLane` with right-click reset and tooltip descriptions for all 18 condition types
  - `ArpModifierLane` with color-coded step display (Active, Rest, Tie, Slide, Accent)
  - `ArpLaneContainer` managing multiple independent-length lanes
  - Dropdown callbacks for arp mode, note value, latch, and retrigger

### Fixed

- Arp lane rendering bugs: consistent clamping, collapse guard, lane color consistency

## [0.7.0] - 2026-02-23

### Added

- **Arpeggiator Engine** — Full-featured polyphonic arpeggiator
  - 10 modes: Up, Down, UpDown, DownUp, Converge, Diverge, Random, Walk, AsPlayed, Chord
  - 6 independent lanes (each 1-32 steps): Velocity, Gate, Pitch, Modifier, Ratchet, Condition
  - Per-step modifiers: Active, Rest, Tie, Slide, Accent
  - 18 conditional trigger types: probability (10%-90%), cycle-based (every Nth), First, Fill
  - Euclidean timing with configurable hits, steps, and rotation
  - Ratcheting (1-4 subdivisions per step) with swing
  - Spice/Dice randomization and Humanize for timing/velocity variation
  - Swing (0-75%), latch (Off/Hold/Add), 1-4 octave range
  - Tempo sync with 21 note values (1/32T to 4/1) or free rate (0.5-50 Hz)
  - Modulation destinations: Arp Rate, Gate Length, Octave Range, Swing, Spice

### Fixed

- Reverb volume drop when switching parameters (switched to equal-power crossfade)

## [0.6.0] - 2026-02-20

### Added

- **4-Tab UI Layout** — Restructured interface into SOUND, MOD, FX, and SEQ tabs
- **UI resize** from 925x880 to 1200x720 for better screen utilization
- **Oscillator type-specific parameter panels** — Dynamic sub-panels swap when oscillator type changes (10 panel variants per oscillator via UIViewSwitchContainer)
- **Value popup on ArcKnob** — Shows current value on hover
- **Hand cursor on ADSR control points** — Visual feedback for draggable envelope handles

### Changed

- Global Filter merged into the MASTER section (persistent across all tabs)
- Gain compensation now scales with active voice count rather than the polyphony setting

### Fixed

- Settings drawer toggle broken by harmonizer tag range overlap

## [0.5.0] - 2026-02-19

### Added

- **Harmonizer** effect in the FX chain
  - Chromatic and Scalic harmony modes
  - 12 keys and 9 scales (Major, Minor, Harmonic Minor, Dorian, Mixolydian, etc.)
  - Up to 4 simultaneous harmony voices with per-voice interval, level, pan, delay, and detune
  - 4 pitch shift algorithms: Simple, Granular, Phase Vocoder, Pitch Sync
  - Formant preservation toggle
  - Independent dry/wet level controls

- **Trance Gate UI improvements**
  - Right-click to clear individual steps
  - Dropdown-based preset selector (replaced button row)

## [0.4.0] - 2026-02-16

### Added

- **Extended Modulation Sources**
  - Pitch Follower — follows MIDI note pitch as a mod source
  - Transient — transient detection mod source
  - Sample & Hold — sampled random CV source
  - Env Follower — audio-reactive envelope follower

- **Macros** — 4 user-assignable macro knobs (Macro 1-4), host-automatable

- **Rungler** — Buchla-style shift register random CV generator
  - Dual oscillator cross-modulation
  - Configurable shift register length (4-16 bits)
  - Chaos/Loop mode toggle
  - CV smoothing filter

- **Settings Drawer** — Slide-in panel for voice and tuning configuration
  - Pitch bend range (0-24 semitones)
  - Velocity curve (Linear, Soft, Hard, Fixed)
  - Tuning reference (400-480 Hz)
  - Voice allocation and steal mode
  - Gain compensation toggle

- **Mono Mode** with note priority (Last, High, Low) and legato toggle

- **Global Filter** (post-voice-mix, pre-effects) — LP, HP, BP, Notch with cutoff and resonance

- **Trance Gate tempo sync** with note value selector

## [0.3.0] - 2026-02-14

### Added

- **Phaser** effect — 2-12 allpass stages, tempo sync, stereo spread, 4 LFO waveforms
- **Chaos Mod Source** — Lorenz/Rossler attractor as modulation source with rate and depth
- **Master Section** — Master gain, stereo width, voice spread, soft limiter toggle
- **LFO enhancements** — Shape selector (6 shapes), tempo sync, phase offset, retrigger, unipolar/bipolar, fade-in, symmetry, quantize steps

### Fixed

- Chaos mod source evolving ~500x too slowly (was advancing 1 tick per block instead of per sample)
- Filter cutoff modulation scaling producing inaudible results
- Phaser feedback parameter labeled as "Resonance" (renamed to "Feedback")

## [0.2.0] - 2026-02-13

### Added

- **Modulation Matrix** — 8-slot global matrix with source, destination, bipolar amount, curve (Linear/Exp/Log/S-Curve), smoothing, scaling, and bypass per slot
- **Mod Matrix Grid UI** — Visual 8x4 grid with heatmap display and per-slot detail panel
- **Per-voice distortion** — 6 types: Clean, Chaos Waveshaper, Spectral Distortion, Granular Distortion, Wavefolder (Triangle/Sine/Lockhart), Tape Saturator (Simple/Hysteresis)
- **Per-voice filter** — 13 filter types with type-specific controls: SVF variants (LP/HP/BP/Notch/Allpass/Peak/Low Shelf/High Shelf), Ladder (4 slopes), Formant, Comb, Envelope Filter, Self-Oscillating
- **Reverb** — Dattorro plate algorithm with size, damping, width, pre-delay, diffusion, freeze, and modulation
- **ADSR envelope editor** — Draggable control points with per-segment curve amounts and Bezier mode
- **XY Morph Pad** — 2D control for oscillator crossfade/spectral morph position
- **Oscillator type selector** — Per-oscillator type switching with dynamic sub-panel visibility
- **Named color palette** — Extracted from hard-coded values for consistent theming
- **Spectral tilt** as both per-voice and global modulation destination
- **AllVoice Resonance and Envelope Amount** modulation destinations

### Fixed

- SVF filter crackle on note retrigger
- Formant filter being almost inaudible (added Q-based gain compensation)
- Mod amount slider UX and heatmap sync bugs
- Spectral tilt gain clamping and morph pad tag assignment
- State restoration bug causing parameter values to reset

## [0.1.0] - 2026-02-09

### Added

- **Initial plugin skeleton** — VST3 entry point, processor, controller, and VSTGUI editor
- **Synth engine** — Polyphonic engine with up to 16 pre-allocated voices and configurable voice allocation (Round Robin, Oldest, Lowest Velocity, Highest Note)
- **10 oscillator types** (per voice, dual oscillators A + B):
  - PolyBLEP (Sine, Saw, Square, Pulse, Triangle)
  - Wavetable (mipmapped single-cycle)
  - Phase Distortion (8 waveforms)
  - Oscillator Sync (Hard, Reverse, Phase Advance)
  - Additive (1-128 partials, spectral tilt, inharmonicity)
  - Chaos Attractor (Lorenz, Rossler, Chua, Duffing, Van der Pol)
  - Particle (granular cloud, 1-64 density, scatter, drift)
  - Formant (A-E-I-O-U vowel morphing)
  - Spectral Freeze (FFT-based, pitch/tilt/formant shift)
  - Noise (White, Pink, Brown, Blue, Violet, Grey)
- **Dual oscillator mixer** — Crossfade and Spectral Morph modes
- **3 ADSR envelopes** per voice — Amplitude, Filter, Modulation (each with per-segment curve control)
- **Trance Gate** — Step sequencer (2-32 steps), euclidean mode, rate/depth/attack/release
- **Portamento** — 0-5000 ms with Always and Legato Only modes
- **Step Pattern Editor** — Custom VSTGUI control for trance gate step editing
- **ArcKnob** — Custom VSTGUI knob control
- **FieldsetContainer** — Custom VSTGUI grouping control
- **Gain compensation** — Square-root-of-N voice scaling with soft sigmoid limiter
- **NaN/Inf safety flush** on output
