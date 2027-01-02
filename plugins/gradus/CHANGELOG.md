# Changelog

All notable changes to Gradus will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

- **A knob for the accent velocity** — The Modifier lane has an Accent knob beside Swing and Jitter: how much harder its Accent steps play. Until now only automation could change that.
- **The sustain pedal holds the arp** — In Live, keys you release while the pedal (CC 64) is down keep playing until it goes up. Keys you still hold then play on. In Sequencer mode the pedal does nothing.
- **Pitch bend, mod wheel and aftertouch reach the instrument behind Gradus** — They stopped at Gradus, so a synth played through it could not be bent or swelled. They now go out with the notes, on channel 1, at the moment you play them. The audition does not react to them.

### Fixed

- **A Slide step ends the note it slides from** — The note before a Slide step never got its note-off, so it hung in the instrument behind Gradus and in the audition until the host stopped all notes. It now ends right after the new note starts (with strum, after the last note of the new chord), so a mono synth still glides, or right before it when the same pitch is played again. This also holds for chords, ratchets, strum and humanize.
- **Ratchet hits keep the velocity of every chord note** — With a chord on the CHORD lane, every hit after the first played all notes but the lowest at velocity 1.
- **Note Range mode Skip silences a step whose note is out of range** — The note played anyway, and with a ratchet an older note or the lowest MIDI note sounded.
- **Note Range mode Wrap folds by octaves** — It folded by the width of the range, so most folded notes were wrong notes. With a range narrower than an octave that does not contain the note, the nearest note inside the range plays. The presets Bass Register Lock and Fifth Cascade change their pitches.
- **Note Range modes Clamp and Wrap stay in the scale** — With a scale set, a note outside the range now goes to the nearest scale note inside it, not to the range limit itself.
- **Lane Swing loses no step** — At lane speed 1x the smallest swing played the even steps of the lane twice and never the odd ones. A lane can only change on an arp step, so the swing is now rounded to whole arp steps: on a slower lane the steps alternate between long and short, at 1x and above the knob has no effect. Presets that set lane swing play every step of their lanes now.
- **A flat speed curve at high depth leaves the lane in step** — The lane fell one step behind for good, so lanes of other lengths played wrong values from then on.
- **Lane Jitter keeps the first step of the lane** — A shortened cycle dropped its first steps; it now ends early instead.
- **A loop plays its first step once** — In a host that does not split its audio buffer at the loop end, the first step of a loop sounded twice: on the beat from the running pattern, then again up to a buffer late. It could also sound twice, one sample apart, in a host that does split it there, at tempos where the loop is no whole number of samples. The pattern now restarts once, at the loop start.
- **A tempo drop no longer restarts the pattern** — When the host's tempo fell inside an audio block, as in a ritardando, the arpeggiator took it for a loop and went back to step 1, off the grid.
- **A released key plays no more ratchet hits** — With the host playing, the hits left over from a ratcheted step sounded with the old note before the first step of the next key you pressed.
- **A silent step stays silent after a rate change** — When a faster rate or tempo cut a ratcheted step short, its last hits played inside the step after it.
- **Echoes no longer strike or cut a note that is still sounding** — An echo on a pitch the arp was playing struck that note again at the echo's velocity, and its note-off cut the next arp note short. The arp note now wins: an echo that falls on a pitch the arp is holding is left out, and an arp note ends an echo that still sounds on its pitch. Of two echoes on one pitch the later one takes over, at the same moment the louder one. With one held key and a delay on the grid, most echoes fall on the arp's own notes and are left out; a Pitch shift or an off-grid time keeps them apart.
- **Markov mode keeps the character of its matrix on any chord** — A degree you do not hold was played as the nearest held key, so Jazz and Classical on a triad in the default scale played the top key 85 % of the time, and Uniform was far from equal. The chain now runs on silently until it reaches a note you hold, so the held notes keep their proportions.
- **Markov mode plays every held note** — Of notes with the same scale degree, such as an octave doubling, only the lowest sounded, and the eighth and later keys in Chromatic and the eighth degree of the diminished scales never did.
- **Quantize sends a key to the nearest scale note** — In ten of the scales, Natural Minor, Dorian, the pentatonics and Blues among them, the key one semitone below the root landed eleven semitones lower: B in C minor played the C almost an octave below. It now plays the scale note next to it (B flat).
- **Gravity mode plays every held note** — It repeated the lowest key for ever. It now moves to the nearest held note that has not played yet, until all have played, and starts again from there. The presets Key-Locked Wander, Fading Canon, Full Kitchen Sink and Cascading Harp use it and play more notes.
- **The echoes of the MIDI Delay presets have their intended length** — Dotted Echo, Fading Canon, Fifth Cascade, Scatter Delay and Octave Rain stored a wrong gate scale, so their echoes shrank with every repeat, down to clicks of a few milliseconds. Their unused delay steps start at 100 % gate scale when you turn them on.
- **The CHORD lane plays the chord you set** — A pinned step plays only its pin note, not a chord on it. Drop-2 and Spread move the right voice of an inverted 9th chord. Strum runs from low to high, or from high to low, with Drop-2, Spread and Random too; it jumped up and down. In Source Sequencer the lane also plays when Mode was left on Chord.
- **A chord strikes each note once** — Chord notes that Note Range or the top of the keyboard put on one pitch were all sent, up to four times in a step. The pitch now plays once, at the highest velocity among them, and an inversion or a voicing leaves a note that would pass the highest MIDI note in its octave.
- **Every note of a strummed chord sounds at fast rates** — A strum longer than the step lost the last notes of the chord, but still sent their note-offs. A strum now takes at most three quarters of its step or ratchet hit; a strum that fits keeps its time.
- **Humanize moves a ratchet as a whole** — Only the first hit was late, so the burst stumbled, and at fast rates the first hit came after the second or was cut short.
- **Humanize keeps the notes in order at fast rates** — A note could be up to 20 ms late whatever the step length, and so sound after the next one. It is now late by half a step at most.
- **Gate above 100 % overlaps chords as it overlaps single notes** — A chord always ended at the next step, so the upper half of the Gate knob and of the GATE lane did nothing for chords. Its notes now keep their full gate; a note that the next chord strikes again ends there. Presets with chords and a gate above 100 % sound more legato.
- **Stopping the plug-in in the middle of a late chord change leaves no note hanging** — With Humanize, the notes of the step before end a little late. When the host deactivated Gradus in that moment, their note-offs were lost.
- **No note-off for a note that never started** — Releasing the keys during a strum, or before a humanized note began, also ended notes that had not sounded yet, which could cut the same note played by hand on that channel. A loop of the host did the same, and with Source Sequencer so did stopping it.
- **A loop or a stop of the host leaves no strummed ratchet hanging** — A chord note that sounded from one ratchet hit while it waited for the next one could miss its note-off when the host looped, or stopped with Source Sequencer.
- **The lanes and the ring light the step that sounds** — The playhead was one step ahead for as long as a step sounded, so whoever corrected a wrong note at the lit cell changed the next one.
- **Switching Latch to Off ends the latched chord** — The arp played the latched notes for ever; they ended only when you pressed and released each key again. Keys you still hold play on.
- **Notes latched in Live no longer transpose the Sequencer** — After a switch of Source to Sequencer, the pattern played transposed, and at the velocity of the latched key, although no key was held.
- **After Latch goes from Add to Hold, the next chord replaces the latched one** — It was added to everything Add had collected.
- **A note held from two sources lasts until both let go** — With two keyboards, or a keyboard and a clip, on one pitch, the first release took the note out of the pattern, or stopped the arp, while the other key was still down.
- **With Quantize In on, releasing a key outside the scale stops the arpeggio** — The note played for ever, because the release looked for the key's own pitch and not for the scale note it had been moved to. Two keys that land on one scale note hold it until both are up.
- **Source Sequencer: a key held before Play transposes the pattern from its first step** — Pressing Play forgot the key, so the pattern played at its written pitches until you pressed the key again.
- **Source Sequencer: no note hangs when the host re-activates the plug-in during playback** — For example after a change of the buffer size: the note that sounded at that moment never got its note-off.
- **Turning Swing while the host plays loses or doubles no step** — A note could be missing or come twice, and the pattern then ran one step off the bar until the next restart. A new Swing now starts with the next pair of steps.
- **Automating the tempo no longer doubles or drops a step** — Now and then a step came twice or not at all, and the pattern then ran one step off.
- **A new Note Value, Tempo Sync or Rate acts at once while the host is stopped** — It waited for the end of the running step, so after a long note value the arp seemed dead for up to 11 seconds. Rate automation also moves the running step, not only the next one.
- **Retrigger Beat restarts the pattern at a bar line that passes while no key is held** — A chord that came in just after the downbeat started in the middle of the pattern, with every lane in the middle too, and stayed out of line until the next bar.
- **Retrigger Beat follows the bars of the host after a time signature change** — It counted bars of the present length from the start of the song, so after a change of meter the pattern could restart in the middle of every bar.
- **Retrigger Beat with Swing plays the first step on every bar line** — At many tempos the first step of about one bar in eleven was missing or came one step late, mostly after a start in the middle of the song, and with triplets after any start.
- **Source Sequencer: a bar plays the same notes wherever you start the song** — The pattern counted its steps from the moment you pressed Play, so the same bar sounded different after a start, a loop or a jump to another place. With Tempo Sync on and Retrigger Off, the song position now decides the step. A start between two grid lines is silent until the next one; it played one step at once and the next one right after it.
- **Long echo chains keep all their repeats** — The MIDI Delay stored every repeat of a note at once in a buffer of 256, and when it was full the echoes due next were lost: a four-note chord at 1/16 with 8 repeats kept one of them. A note now takes one place until its last repeat, and the buffer holds 1024.
- **Synced echoes follow a tempo change** — The echoes still to come kept the tempo of the note they came from, so they ran against the arp after a change or during a ramp. The tail Gradus reports to the host could also end before the last echo then.
- **Echoes with a gate scale above 100 % no longer hang** — The gate grew with every repeat without a limit, so at 200 % the later echoes sounded for minutes. It now stops at twice the length of the note.
- **The tail Gradus reports to the host fits the echoes that sound** — It counted repeats that the velocity decay had silenced, so a render could end with seconds of silence.
- **Automated Speed Curve Depth is heard** — The depth knobs of the eight lanes worked only when they were turned in the editor. Automation, MIDI learn and host controls moved the value but not the pattern.
- **Strum or Humanize with ratchets and Tie or Slide steps leaves no note hanging** — The NoteOff of one ratchet hit made Gradus forget a later hit of the same note, and after a Tie or Slide step nothing ended it, not even releasing the keys.
- **Note Range Wrap keeps a strum in pitch order** — A chord note folded into the range by octaves was strummed at its old place, so the strum jumped up and down.
- **The audition no longer clicks at note starts** — A note that was struck again while it still sounded, as with one key at the default gate, started from silence in one sample, and a new note of a chord or strum pulled the level of the sounding ones down at once.
- **The audition no longer clicks when you switch it off during a note** — The note now ends with its normal short release.
- **An audition note sounds the same each time it starts** — Its wave went on from where the last note had stopped, so the same pattern gave a slightly different sound at another sample rate.
- **The end of an audition note is not cut off** — Gradus told the host that a buffer was silent although the end of a note was in it, and a host that uses this left the whole buffer out.
- **Dense patterns leave no note hanging in a host with little room for events** — The AUv2 build gets room for 128 events per buffer. Chords with ratchets and echoes can need more in a large buffer, and the note-offs beyond the limit were lost. They now go out at the start of the next buffer.
- **The AUv3 version sends its MIDI output** — A host showed no MIDI output for the AUv3 version and got no note from it, so it could not play another instrument.
- **Lowering Octave Range while the arp plays takes effect on the next note** — The arp stayed in an octave that no longer existed, up to three octaves too high, or too low in Down. With one key in Up/Down or Down/Up it stayed there for good.
- **The Speed Curve controls no longer cover the pin row of the Pitch lane** — They lay over the pins of the first steps, up to seven with the curve on, so those steps could not be pinned in the editor. The controls have a row of their own now, above the pins.
- **The Euclidean ring shows the rhythm that plays** — With Euclidean on, the dots in the middle of the ring showed another rhythm for nearly every setting, and ignored a Rotation as large as the number of steps or larger.
- **Scrolled-out steps of the Delay lane stay out of view** — With more than ten steps, turning a knob or an automated delay parameter brought the knobs of the steps at the left back over the row names, where they took the clicks and changed a step that was not on the screen.
- **Copy and Paste on the Delay lane carry every row** — Only Feedback and the length came back; Active, Sync, Time, Decay, Pitch and Gate silently kept what you had changed since. Between the Delay lane and another lane, the Feedback row is pasted as before.
- **Dragging in the piano roll paints the step you start on** — A drag from step 1 to step 6 set steps 2 to 6 and left step 1 as it was, so the sequence missed its first note.
- **Ratchet hits with a long gate sound until the next hit** — With a gate above 100 %, and with Humanize from about 95 %, the end of one hit cut the next one, so every hit after the first was a short blip. A hit now ends where the next one starts, and the last hit of the step keeps its full gate.
- **Source Sequencer: with a count-in, beat 0 plays the first step** — When the host started before beat 0, the pattern counted from there, so the whole song could play other notes than without the count-in. It now runs backwards from beat 0, with the speed and swing of each lane and the conditions, and First plays at beat 0.
- **A Speed Curve keeps the loop length of its lane** — A curve also slowed the whole lane down, a sine at full depth to about a third, so the lane drifted away from the others. It now only moves the steps inside the loop, and the lane keeps the average speed you set, at the slowest and fastest lane speeds too. With Swing on the same lane the average is approximate. Patterns and presets with a curve play differently.
- **Walk and Markov move through the octaves step by step** — With Octaves above 1 every step jumped to another octave, so Walk sounded like Random and repeated notes became octave leaps. Walk now goes from one held note to the next through all the octaves. Markov changes the octave only where it passes from degree vii to I or back; past the last octave it goes on in the first. The factory presets with Walk or Markov and more than one octave play other notes: Random Walk Drift, Chaos Matrix, Jazz Improv and Meditative Loops.
- **Octave Mode works in Random, Walk, Gravity and Markov** — Interleaved played the same notes as Sequential. It now plays each picked note in every octave before the next pick. The factory preset Cosmic Entropy (Random, Interleaved) plays other notes.
- **7th and 9th chords have all their notes in Blues, Whole Tone and the Diminished scales** — They only doubled the root or the third an octave higher, so a 7th in Blues and Whole Tone was the triad again. In C Whole Tone a 9th now plays C E G# A# D. No factory preset changes.
- **An echo is as long as the note it repeats** — Every echo of the MIDI Delay lasted 80 % of the delay time, so a staccato note of 12 ms came back as notes of 400 ms. At 100 % gate scale it now has the length of its note, so the Gate knob, the GATE lane, ratchets, ties and slides shape the echoes too, and releasing the keys early shortens them. Patterns and presets that use the MIDI Delay change: Dotted Echo, Fading Canon, Fifth Cascade, Scatter Delay and Octave Rain among them. The tail Gradus reports to the host holds the echoes of the longest note.
- **The Markov presets Jazz and Classical move like melodies** — Their tables are the progressions of chord roots, so on a scale they leapt as much as Ambient, the preset for wide jumps. They now move mostly to the neighbouring degrees and keep the cadences (ii to V, V to I) as their strongest leaps. Saved projects and presets carry their own table and play as before; one with the old Jazz or Classical table now shows Custom in the matrix editor.
- **The manual says which way Rotation turns a Euclidean pattern** — It moves the hits earlier. The manual now also lists the settings of the tresillo, the cinquillo, the bossa nova and the West African bell.
- **Humanize drifts like a player** — Every note was late by a random time of its own, so single late notes stood out of a rigid pattern. Neighbouring notes now drift together, later and back to the grid, with a smaller random part on top. The range stays 20 ms at 100 %, no note is early, and the velocity and gate variation are as before. Patterns and presets with Humanize play with other timings.
- **The Speed Curve shapes Sine, Triangle, Saw Up and Saw Down are what their names say** — The Sine was flat where a sine is steepest, and the straight lines of the others were S-curves. Choose the shape again to get the new one: curves in saved projects and presets stay as they are.
- **Spice varies the pattern before you press Dice** — Until then it only pulled every step to full velocity, full gate and one hit, so it flattened the lanes. It now starts with a fixed random pattern, the same every time, and Dice rolls a new one as before. Loading a project or preset puts the fixed pattern back: the roll is not saved. The twelve factory presets with Spice play differently: Acid Bubbles, Spice Evolver, Chaos Garden, Random Walk Drift, Probability Machine, Cosmic Entropy, Polyrhythmic Cathedral, Chaos Matrix, Metamorphosis, Kitchen Sink, Evolving Haze and Full Kitchen Sink. From 50 % up Spice also takes the trigger conditions of its pattern, so some steps rest.
- **The MIDI Delay lane and the Sequencer Note lane have a Speed Curve** — Their Speed Curve Depth did nothing, because neither lane had a curve. The Delay lane now has the same Speed Curve controls as the other lanes; on the piano-roll page a switch, a shape menu and the curve join the Curve knob. Both are saved with the project, and older projects play as before.
- **A synced echo lands on the step it belongs to** — About one echo in four came a sample before or after it. A sample before a played note of the same pitch, it was a click of its own, ended at once by that note.
- **Slide Time works in the audition** — The parameter did nothing. A note of a Slide step now starts at the pitch of the note before it, in a chord at the nearest one, and glides to its own in Slide Time. The default is 60 ms, so patterns with Slide steps sound different in the audition; 0 ms turns the glide off. The MIDI output stays as it was.
- **Arp Operating Mode and Arp MIDI Out are no longer shown in the host** — Gradus always runs the arp and always sends its notes, so neither had an effect. Saved projects load as before.
- **Eight factory presets sound as they were written** — The file generator left three things out. Breathing Pulse, Accelerando Rush, Polymetric Drift, Meditative Loops and Octave Rain had flat speed curves and now have their sine, triangle and saw shapes. Jazz Improv and Meditative Loops played the uniform Markov table and now use Jazz and Minimal. Bass Register Lock was in E Mixolydian and is in E Phrygian, Evolving Haze was in D Lydian and is in D Mixolydian. Projects that already use one of them keep their saved settings.
- **MIDI Delay steps you turn on in a factory preset play at full length** — In 55 presets the unused delay steps held a gate scale of 0.47x instead of 1.0x. Nothing changes until you turn such a step on.
- **19 factory presets play the pitches they were written for** — Their pitch lanes held semitones, but with a scale a pitch step counts scale degrees, so an octave jump moved 1.5 to 2.4 octaves and a walk through the scale became a series of leaps. They now hold degrees: all five Acid presets, 5x11 Hypnosis, Prime Cascade, Spice Evolver, Chaos Garden, Random Walk Drift, Probability Machine, Cosmic Entropy, Build and Drop, Polyrhythmic Cathedral, Chaos Matrix, Metamorphosis, Kitchen Sink, Evolving Haze and Bass Register Lock. They sound different. Projects that already use one of them keep their saved settings.
- **The octave jumps of Acid Stab are on its accented steps** — They sat on the ghost steps, under 9 ms long and barely heard.
- **Chaos Matrix plays its whole pitch lane** — Six of the eleven pitch steps always fell on a Euclidean rest. The lane now has ten steps and shifts against the eleven Euclidean steps.
- **Six factory presets play what their names promise** — They sound different; projects that already use one of them keep their saved settings. Falling Legato repeated one key of a 4-note chord and now runs down the whole chord, with its accents and two held notes per bar. Euclidean Chord Maze and Guitar Strum Groove play their chord progressions: they were in Chord mode, which plays the held keys without the chord lane. Build and Drop plays several keys of a chord before Fill, not only one. Tresillo plays six different notes of a 4-note chord instead of three, and its three hits are strong in every bar. Fading Canon has its echoes back: they came when the same note was played again and were cut off; they now follow at dotted 1/16 notes, between the played notes.
- **The last knob movement before the host stops the plugin is kept** — A gate, swing, volume or rate value that arrived in the last 12 ms before the host deactivated Gradus, or while no audio ran, was lost at the next start: the editor showed the new value, the arpeggiator and the saved project had the old one.
- **Transpose shows steps** — Its value read "st" for semitones, but with a scale it moves scale degrees: +7 in a major scale is an octave.
- **Swing shows its ratio** — The value now reads, for example, "33% (2.0:1)", the length of the long step to the short one. 33 % is the triplet feel and 50 % the dotted one. A percentage typed in the host now sets that swing; before, every number above 1 set the maximum.
- **Two instances make their own random choices** — Two Gradus tracks with 50 % Probability played and rested on the same steps, and Random, Humanize, Length Jitter and the first Dice were alike too. Each new instance now has its own, saved with the project: a project plays the same each time you start it and after you reopen it. Projects from before sound as they did, and a preset from the browser leaves the instance its own choices. A duplicated track makes the same choices as its original.
- **All Sound Off and All Notes Off stop the arpeggiator** — A panic from the keyboard or the host (CC 120 or 123) did not reach Gradus: a latched arp and the waiting echoes played on. Both now end every note, the held and latched keys and the echoes. A Sequencer pattern goes on with the transport.
- **The Markov matrix no longer covers the piano roll** — With Mode on Markov and Source on Sequencer it stayed there, greyed out, over the first columns. It is hidden now and comes back with Source Live.
- **Delete in a Speed Curve removes the point you dragged** — After a drag past a neighbour the selection jumped to that neighbour, and Delete erased it instead.
- **Retrigger leaves no long note behind** — When a bar line (Retrigger Beat) or a new key (Retrigger Note) restarted the pattern just before a Tie or Slide step, the note held for that step sounded on for several steps. It now ends at the next step.
- **The CONDITION lane counts its loops right at every lane speed** — At any speed but 1x, or with Length Jitter on that lane, First and the ratios such as 1:2 counted wrong: at 0.5x, First was over after a single step.

## [1.12.2] - 2026-12-28

### Fixed

- **A speed curve you drew is still there when you close and reopen the editor** — The editor showed the curve of the last loaded preset or project again, and the next change you made to it replaced the one you had drawn.
- **The Speed Curve controls no longer crash with two editor windows open** — The first window's switch, depth knobs and preset menu used something the second one had already freed. Both windows now show the same curve.
- **With two editor windows open, the preset browser and the save dialog open in the window you clicked** *(shared editor)* — They always opened in the window that was opened last, and once either window was closed they no longer worked in the other one.
- **With two editor windows open, both follow the arpeggiator** — The lanes, the ring, the playheads and the pin row of the first window stood still from the moment the second one opened.
- **Closing one of two editor windows no longer freezes the other** — Whichever window was closed, the lanes and the ring of the one that stayed open no longer moved.
- **A lane you pick, copy or paste is the one in the window you clicked** — A click on a lane tab or on the ring switched the controls of the window that was opened last, and Copy and Paste read and drew that window's lanes. What you copied can now be pasted in every window, also in one you open later.
- **Copy and Paste of a lane work now** *(shared lanes)* — A right click on the header of a lane opened no menu, in any lane, so nothing could be copied from one lane to another. The Delay lane has the menu too.
- **The editor opens with the right controls greyed out when Source is Sequencer** — The controls that the sequencer does not use looked and worked as if they had an effect until you changed Source, and a greyed out control became usable again when its value changed.
- **The depth knob of a speed curve is a real control of its parameter** — Turning it had no effect and did not reach the host, so the host could neither record nor undo it, and it did not follow automation or a loaded preset while the editor was open.
- **The header of the Delay lane shows the lane's speed** — It kept the speed that the lane had when the editor opened.
- **Closing the editor in the middle of a drag ends the edit** *(shared editor)* — The host was never told that the change was over. This also holds for the lanes, the ring and the Markov matrix.

## [1.12.1] - 2026-12-19

### Fixed

- **The Audio Unit opens on macOS** *(macOS installer)* — The Audio Unit installed by the macOS installer could not be opened: auval reported "OpenAComponent: result: 4" and hosts such as Logic Pro could not load it (user report). The installer shipped the plugin binaries without their execute permission, and the Audio Unit's code signature no longer matched its contents. The installer now ships the plugin exactly as built, and every release opens the installed Audio Unit with auval before it is published. The VST3 was not affected.

## [1.12.0] - 2026-12-14

### Added

- **Set every step of the COND, CHORD or INV lane at once with Shift** *(shared lanes)* — Hold Shift when you pick a value in a step's menu, or when you click the step to open it, and the value goes to every step of the lane's length, where each step needed its own menu before (user request). A greyed last line in the step menu names the gesture.

### Fixed

- **Dropdown lists opened away from their control on Linux when the editor was zoomed** *(shared editor)* — At any zoom above 100 % every list, the sequencer lanes' step menus included, opened at the zoom factor times its position, pushed back only by the window edge: at 150 %, the list of a step in the COND lane opened at the right edge of the window (reported from Bitwig). The GUI library placed its Linux menus in window pixels where the editor's unzoomed coordinates were expected. Lists now open at their control at every zoom level. Windows and macOS were not affected.

## [1.11.2] - 2026-12-12

### Changed

- **Strum and humanize keep their spread in milliseconds** and fall on exact sample positions instead of being clamped into the buffer; negative humanize is clamped at the step. The Strum presets (Guitar Strum Groove, Full Kitchen Sink, Cascading Harp) sound slightly different.
- **The audition voice plays notes at their sample offsets** — a note on and off within one buffer is no longer silent, and the audition volume changes smoothly instead of stepping per buffer.

### Fixed

- **Arp output events and echoes land on the same samples at every buffer size** — keys and arpeggiator parameters take effect at the sample the host placed them, free-rate steps follow an exact grid, Retrigger Beat finds the bar line at every tempo and sample rate, and dense ratchets no longer lose notes. After a transport restart the host sync is re-applied in the same buffer.
- **Echoes land on their exact musical time at every sample rate**; a delayed echo is no longer a sample early.
- **Echoes and input notes are handled in time order** so a due echo no longer lands before the note that triggered it.
- **No crash when the host deactivates the main output**, and a host with no valid tempo no longer produces wrong arp timing.
- **Deactivating and reactivating stops a held arpeggio** and the arp starts like a freshly loaded one.
- **The plugin reports its tail to the host**, so offline bounces no longer cut the echoes.

## [1.11.1] - 2026-12-01

### Fixed

- **Saving a preset from the preset browser left an empty file** *(shared preset browser)* — In hosts that do not let the editor reach the audio side of the plugin (Plugin Buddy, for one), the save wrote a 0-byte preset. The preset is now written by the audio side itself, so it holds exactly what the project would save, in every host.
- **Loading a preset from the browser sent every parameter to the host as an edit** *(shared preset browser)* — A browser load now goes through the same path as opening a project: the host sees one change instead of a flood of edits.
- **A failed save could wipe the preset being overwritten, and a failed load was silent** *(shared preset browser)* — A failed save no longer leaves an empty file or destroys the existing preset; the save dialog stays open and shows the error. A failed load now shows "Load failed: ..." in the browser.
- **Range Mode showed Wrap while Gradus ran Clamp** — The default is now Clamp on both sides, which is what Gradus already played.

### Changed

- **The Markov preset is no longer automatable** — Host automation and preset loads no longer rewrite the 49 matrix cells; only picking a preset in the Markov editor does. Editing a cell in the Markov editor switches the dropdown to Custom; host automation of a cell no longer changes the dropdown.
- **An older preset without newer settings now loads those settings at their defaults** — Before, the missing settings kept whatever the instance had, so the same preset could sound different depending on what was loaded before it. The editor and the audio now read a saved state the same way and always agree. This also applies over an instance that had a pattern.
- **Factory presets are rewritten in the current format** — Their content is unchanged.
- **Presets are limited to 16 MB** *(shared preset browser)* — A preset over the limit is refused on save (no file is written) and on load, with the reason shown in the browser. Projects are not limited.

## [1.11.0] - 2026-11-29

### Added

- **Editor zoom** — A **Zoom** menu, the first control of the top row, sets the editor to 100, 125, 150, 175 or 200 %. Gradus remembers the size on this computer, so every new Gradus opens at it; it is not saved with the project or presets. On high-resolution displays it scales on top of the system's own display scaling.

### Fixed

- **The audition captions were drawn over their controls** — In the footer, "Vol", "Wave" and "Decay" sat on top of the volume knob, the waveform menu and the decay knob, so the knob arcs cut through the text. Each caption now sits to the left of its control, and the knobs and menu keep their size.
- **The sequencer lane dropdowns had no effect on Linux** *(shared editor)* — Probability, Steps, Speed, Chord and Inversion opened, but a pick was lost and the old value stayed, as did a Copy / Paste pick in a lane's right-click menu. On Linux the menu returns before you pick, and the lanes read the value too early. They now take the pick when the menu reports it, on every system.
- **The Speed dropdown showed 1.25x as "1.2x" and 1.75x as "1.8x"** *(shared editor)* — The values were right; only their labels were rounded. The dropdown and the lane header now show 1.25x and 1.75x, and the header readout is wide enough that its arrow no longer covers the "x".

## [1.10.9] - 2026-11-25

### Fixed

- **Reopening the editor on Linux crashed the host, opened it black or drew it without text** *(shared editor)* — The GUI library closes its display connection when the last editor closes but left its drawing state for that connection behind; a later editor could inherit it, and the host aborted or the editor drew without its labels (seen in Carla and Ardour). That state is now cleared before the connection closes. The editor also stayed black after a reopen until its window was moved, because display events already received were not handled until new ones arrived; they are now handled while the editor is open.

## [1.10.8] - 2026-11-24

### Fixed

- **Opening the editor crashed Carla on Linux** *(shared editor)* — Carla hands a plugin its event loop only through the editor window, which left the GUI library without one, so opening the editor crashed the host. The editor now takes the event loop from its own window, keeps it working while several instances have their editors open, and lets go of it when the last editor closes. Hosts that worked before are unaffected.

## [1.10.7] - 2026-11-23

### Changed

- **Swing now plays long step first, and keeps swinging with the host playing** *(shared arp engine)* — Free-running, each swung pair played its short step first while the gates and ratchets were sized for the long one. With the host transport running, Gradus re-locked to the host every block, which undid the swing and could fire two notes a few milliseconds apart. Each step now lasts its own swung length, the long step comes first in both cases, and gates and ratchets fit the step they belong to. Every swung preset and project swings the other way round from before.

### Fixed

- **A gate above 100 % on a single held key played staccato** *(shared arp engine)* — When the same pitch was struck again while its previous note was still held, that older note's note-off cut the new note at the old gate length, so a legato gate (101-200 %) turned into 50 % notes. A re-struck pitch now ends the old note first and the new note keeps its full gate.
- **The first note after a pause could come late** *(shared arp engine)* — After all keys were released, the step counter stopped where it was, so the first note of the next phrase waited out the rest of that old step: up to 2 seconds at slow free rates. The first step now fires in the block the key is pressed.
- **The arp drifted off tempo when not following the host** *(shared arp engine)* — Step lengths derived from the tempo were cut down to a whole sample instead of rounded, so with the transport stopped or a free-running arp each step could be one sample short and the pattern drifted against the tempo. Step lengths now round to the nearest sample and swung pairs add up exactly.
- **Editing a Modifier lane step saved the wrong value** *(shared UI)* — A step clicked, pasted or transformed in the Modifier lane was saved as 17 times its flag value (the lane and the parameter used different scales). The sound was the same, but the saved value differed from the factory presets. The lane now saves the flags themselves.
- **Speed-curve depth was 0 after reopening a project** — After a project reload the arpeggiator played every lane's speed curve at depth 0 until a speed-curve control was touched. The saved depths now apply as soon as the project loads.
- **The Ratchet and Condition lanes swapped their speed-curve depths** — Each lane's depth knob drove the other lane. Each now drives its own. In older projects a curve drawn on the Ratchet tab may now show on the Condition tab, the lane it always played on.
- **A preset loaded from the browser and one restored by the host could play differently** — Loading from the preset browser did not run the same code as a host restore, so ratchet shuffle, lane speeds and a few clamped values could differ between the two. Both now load identically. The factory presets now store the ratchet shuffle they play (50, 66.67 or 75 %).
- **Resetting a lane speed to its default set it to 0.25x** — The eight lane-speed controls reported 0.25x to the host as their default, so a host "reset to default" (or double-click reset) slowed the lane to a quarter. Their default is now 1x, the speed a new instance starts at.

## [1.10.6] - 2026-11-20

### Added

- **Signal-flow diagram** — Gradus's page on krateaudio.com now links a diagram of the MIDI flow, from note input through the arpeggiator and MIDI Delay to the MIDI output and the audition voice.

### Fixed

- **Retrigger Beat restarted the pattern on every block** — Gradus never passed the host's playback position to the arpeggiator, so it found a bar line at the start of every audio block and restarted the pattern there. Retrigger Beat now restarts the pattern on the host's bar lines.
- **MIDI Delay echoed each note with the next step's delay settings** — The DELAY lane's step was read once per audio block, after the arpeggiator had already moved past the notes it played. Every note in the block was echoed with the next step's settings. Each echo now uses the delay step of the note it echoes.

## [1.10.5] - 2026-11-20

### Fixed

- **No factory preset loaded, and neither did projects saved with Gradus 1.0-1.5** — Since 1.8.0, Gradus accepted only the two newest versions of its saved-state format. Every factory preset, and every project saved with Gradus 1.0-1.5, uses the oldest version, so picking a factory preset did nothing. Gradus now loads all three versions again; settings that an older file does not contain keep their defaults.

## [1.10.4] - 2026-11-10

### Fixed

- **The audition monitor depended on the host's denormal setting** — Every other Krate plugin switches off the processor's slow handling of tiny "denormal" numbers while it processes; Gradus left it to the host. Gradus now switches it off itself too, and restores the host's setting afterwards. The audition monitor's sound does not change.
- **A possible crash when a host shut Gradus down with its window still open** — If a host shut down the plugin's controller before closing the editor window, the update banner kept checking for updates, twice a second, through memory that had already been freed, which could crash the host. The update check now stays alive until the window is gone.
- **A possible crash when opening the preset browser after a host shut Gradus down with its window still open** — In the same situation, clicking Presets read the preset list through memory that had already been freed, which could crash the host. The preset list now stays alive until the window is gone.
- **On macOS, a note-on with a broken velocity slipped past the check** — A host can send a note-on whose velocity is not a real number (NaN or infinite). Gradus is meant to treat that as a note-off, but on macOS the check that catches it could be optimised away, letting it through as a note-on with a meaningless velocity. It is now treated as a note-off on every platform.
- **A step could fire twice, one sample apart, or a sample late** — At the start of every buffer the arpeggiator lines its step clock up with the host's beat position. It rounded the position within the step down, and the number, which is usually a whole sample, often came out a hair below it, so the clock could restart one sample behind just after a step had fired and fire the same step again one sample later (a doubled note, which also cut a ratchet short), or fire a step one sample late, depending on the buffer size. It now rounds to the nearest sample, so every step fires once, on its beat. Steps that fall between two samples (a 1/16 at 120 BPM lasts 5512.5 samples) now land on the sample before the half instead of the one after.

### Changed

- **Built with VST3 SDK 3.8.1.**

## [1.10.3] - 2026-11-02

### Fixed

- **The AUv3 version ran only on Apple Silicon** — In the macOS installer, the AUv3 app (`Gradus AUv3.app`) and the extension inside it were built for Apple Silicon only, while the VST3 and AU beside them were universal, so on an Intel Mac the AUv3 version did not load. Both are now universal (Apple Silicon and Intel), like the rest of the package.
- **The update check never worked on Linux** — The check could not fetch over https, so the update banner never appeared on Linux. It now fetches through the system's libcurl (`libcurl.so.4`, or `libcurl-gnutls.so.4`), loaded when the check runs; on a system without libcurl the check stays silent, as before.

## [1.10.2] - 2026-10-28

### Fixed

- **Euclidean mode at 32 steps went silent when rotated** *(shared DSP)* — The step mask was built with a
  shift by the full 32-bit width, which gave an empty mask, so a 32-step Euclidean pattern with any Rotation
  (and a full 32 of 32) played no notes. It now plays every hit.
- **Reset to default jumped three menus to their first option** — Arp Note Value, MIDI Delay
  Lane Speed and Seq Note Lane Speed opened on the right value in a fresh instance, but a
  host's "reset to default" (for example a double-click) put them on their first option
  instead (Note Value 1/64T, Lane Speed 0.25x). They now reset to the value they open with.
- **The plugin bundle reported version 0.8.0** — The bundle's `moduleinfo.json` (and, on macOS, the version Finder shows for the bundle) carried the shared build's version 0.8.0 instead of the plugin's own. It now matches the version shown in the editor. Hosts never used this value for anything audible; it matters for tools that list installed plugins.

## [1.10.1] - 2026-10-26

### Added

- **Update check** — When the editor opens, Gradus checks online for a newer version, at
  most once a day, and shows a banner across the top of the window when one exists. A
  Check for Updates button in the bottom bar checks right away.

### Changed

- **Preset descriptions in the browser** — The preset browser has a line under the preset
  list that shows the selected preset's description, for presets that carry one.
- **Version label** — The version at the right of the bottom bar is drawn by the same
  label every Krate plugin uses, and reads "v1.10.1" instead of "Gradus v1.10.1".

## [1.10.0] - 2026-07-24

An adversarially-verified audit of the whole MIDI signal flow — host input, the
arpeggiator engine, the MIDI Delay echo tail and the MIDI output — plus a
polyphonic rewrite of the audition monitor. Many entries are fixes in the shared
KrateDSP arpeggiator engine; they are listed here because they change how Gradus
behaves, and are marked *(shared DSP)*.

### Added

- **The audition monitor is polyphonic** — The built-in monitor was a single voice, so it could only ever sound one note. Anything with more than one note down at a time — a chord lane, overlapping gates above 100 %, a ratchet, or the MIDI Delay's echo tail sounding under the note that spawned it — was misrepresented: you heard whichever note struck last, and the rest were silent. It is now an eight-voice pool with proper voice stealing, so the monitor sounds what the MIDI output actually says. The clearest case is staggered releases: with Up mode at a 150 % gate, note N's release arrives while note N+1 is still down, and the old monitor went silent for 113 of 320 blocks that had notes sounding throughout. Voices are summed with headroom scaled to the number sounding, so a chord cannot clip; a single note is exactly as loud as before. (The MIDI Gradus sends to the host was never affected by this — only what you heard from Gradus itself.)

### Fixed

- **The ring's step highlight stopped animating** — The moving highlight on the concentric rings only advanced when some *unrelated* parameter happened to repaint the ring, such as switching lane tabs. The processor was reporting the playhead position every block and the ring was storing it correctly; the view was simply never told to redraw. Introduced when per-region redraw batching replaced an earlier blanket repaint.
- **Held notes were silenced when the host changed the buffer size or sample rate** — Any note sounding at that moment had its pending note-off discarded, so it hung in the host until something else released it. Hosts do this on device changes, on switching between realtime and offline rendering, and when starting a bounce.
- **Sequencer mode: Stop then Play left echo notes hanging** — Pressing Play restarts the sequencer pattern, which correctly discards the MIDI Delay's pending echoes — but any echo whose note-on had already reached the host lost its note-off with it. Those note-offs are now emitted before the reset.
- **Echo note-offs were dropped when the delay ran out of slots** — The MIDI Delay tracks up to 256 in-flight echoes and steals the oldest when it needs room. If that oldest echo had sounded but not yet been released, its note-off went with it and the note hung forever. The delay now refuses the incoming echo rather than an outstanding release obligation.
- **A note-on with velocity 0 was treated as a note-on** — MIDI has always allowed velocity 0 as a note-off, and many controllers and hosts send it that way. Gradus added it to the held-note buffer instead, so the note was never released and the arp kept playing it — a stuck note that only a panic cleared.
- **Notes were cut short mid-step in Chord and Ratchet modes at gates above 100 %** *(shared DSP)* — Those modes replace the previous step's notes outright, but the previous step's scheduled release was not cancelled, so it fired part-way through the step that had just re-struck the same pitch. Measured on a sustained triad at 180 % gate: the first step sounded its full length and every step after it was clipped by 20 %, with an audible gap before the next strike.
- **Phantom note-offs when a single block emitted more events than it could carry** *(shared DSP)* — Each block has a fixed event budget. Once it filled, the engine stopped writing note-ons but carried on recording them as sounding and scheduling their releases, so it emitted note-offs for notes the host never heard start. A 20-note chord at 1/64 produced 2708 of them. Reachable with a large chord at a fast rate, especially with ratchets or a big echo tail.
- **Strummed chord notes could be emitted outside the block they belong to** *(shared DSP)* — The Strum control staggers a chord's notes in time, but that stagger was added after the safety clamp rather than before it. At 48 kHz a 50 ms strum in a 64-sample block placed note-ons roughly 2400 samples past the end of the block, which is not a position a host is required to accept — while their releases still fired on time.
- **Negative Humanize could kill a note the instant it was struck** *(shared DSP)* — Humanize shifts a step earlier or later, but in Chord and Ratchet modes the *release* of the previous step kept the un-shifted position. Shifted early, the new note-on sorted before the old release, so for a pitch held across two steps the host saw note-on then note-off and silenced the note immediately. Measured 48 such inversions in a single 400-block run at 75 % Humanize.
- **Positive Humanize cut notes short, and past a point orphaned them entirely** *(shared DSP)* — The gate length was counted from the step's un-shifted position, so a note shifted later lost exactly its shift from its own gate. Once the shift exceeded the gate, its release was scheduled *before* its note-on: an orphan note-off, and a note with nothing to release it. Measured 39 occurrences at 1/32 with a 1 % gate and full Humanize.
- **With Retrigger = Beat, the first step of each bar played the previous bar's continuation** *(shared DSP)* — A gate near 100 % puts the previous step's release exactly on the bar line, and the release was handled ahead of the bar reset even though the documented priority puts the bar first. The pattern reset then slipped a full step, so the bar opened on the wrong note — pitch 55 instead of 48 in the new regression test.
- **Ratchet decay could emit notes at velocity 0** *(shared DSP)* — A high Ratchet Decay drove later subdivisions to zero velocity, which many hosts read as a note-off, while the audition monitor treated them as sounding-but-silent voices. Ratchet subdivisions now floor at velocity 1, matching every other emission path.
- **Editing a lane's speed curve could corrupt the curve the audio thread was reading** *(shared DSP)* — A new curve was published into a single shared buffer, and the copy is not atomic, so a publish landing mid-read handed the audio thread a mixture of the old and new curves. Confirmed directly with ThreadSanitizer. The handoff now rotates through three buffers so the reader and writer never touch the same one.
- **Eight input velocities came out one step low** — Converting the host's note velocity into MIDI's 1-127 range truncated instead of rounding, so 72 arrived as 71, 104 as 103, and six others likewise. The conversion is also now defined if a host sends a velocity outside the normalized range the VST3 specification requires.

## [1.9.1] - 2026-07-21

Remediation of a full-codebase audit of Gradus. Several entries are fixes in the
shared KrateDSP arpeggiator engine; they are listed here because they change how
Gradus behaves, and are marked *(shared DSP)*.

### Fixed

- **The chord you were holding when you pressed Play did nothing** — Source = Live free-runs off held notes and keeps clocking while the transport is stopped, so notes are already sounding and a chord is already held when Play is pressed. The rising transport edge reset the engine unconditionally, which clears the held notes and the sounding-note list *without emitting any note-off*: every note sounding at that instant was orphaned in the host, and the arp then fell silent until the keys were physically re-pressed. The regression fixtures had recorded five full seconds of that silence as expected output. The reset is now gated to Source = Sequencer, which is the mode that wants it (Stop/Play restarts the pattern there as before).
- **Editing the Modifier, Condition or Ratchet ring changed a different lane** — The ring display numbers its lanes in a different order from the parameter tables, and the two disagree at exactly those three positions. Ring edits were resolved through the parameter-table order, so dragging Modifier wrote Ratchet's step parameters, Condition wrote Modifier's, and Ratchet — which is a continuous drag lane — pushed smoothly-varying values into the discrete Condition lane. The ring's initial step counts were seeded in the wrong order too, so hit-testing used one lane's length for another until the first length edit corrected it.
- **MIDI Delay lane Speed, Swing, Jitter and Curve Depth did nothing** — All four were stored, saved, restored and mirrored back into the UI, so the whole surrounding chain implied they worked. They were simply never applied to the engine, and the delay lane always clocked at the base rate.
- **Notes left sounding when the host deactivated the plugin** — Gradus emits its arp and echo notes to a MIDI *output* bus, which the host cannot recall on its behalf, and deactivation released nothing. Outstanding note-offs are now recorded on deactivate and emitted by the first block after the plugin is reactivated.
- **Echo note-offs lost when a block's event output filled up** *(shared DSP)* — The MIDI delay writes into a fixed output slot budget shared with the arp's own events. Once that filled, a due echo's note-off was skipped and then discarded outright on the following block, leaving its note-on unbalanced in the host forever.
- **MIDI output events could step backwards in time within a block** *(shared DSP)* — Pass-through arp events, emergency note-offs and due echoes were appended in emission order rather than time order, so an echo due early in a block could follow an arp note occurring late in it. Hosts are entitled to a monotonic event stream.
- **Notes cut short during a big sustained chord** *(shared DSP)* — The engine's scheduled-note-off ring held 32 entries, but a full 32-note chord sustained at the maximum 200 % gate overlaps itself across two steps and needs 64. Measured on such a chord the ring overflowed 307 times in a single run, and each overflow fired the oldest note's note-off early — truncating that note and emitting the event out of time order.
- **Out-of-bounds write while tracking sounding notes** *(shared DSP)* — The single-note path stored into the sounding-note array *before* checking it against the array's bound. A chord can leave that array full, and a gate above 100 % keeps those notes sounding into the next step, so the following single note wrote one element past the end.
- **Unsynchronised read of the per-lane speed-curve depth** *(shared DSP)* — Depth is set from the editor while the audio thread reads it every block, but it was a plain float while its two sibling curve fields were already synchronised. The audible worst case was a single block using the previous depth; it is now atomic like the others, and the audio thread takes one snapshot per block instead of two reads that could disagree.
- **Sequencer pattern steps 17-32 defaulted to a pitch of 0 instead of C4** — The engine filled all 32 steps while the lane was still 16 long, and the lane clamps writes to its current length, so the upper half never received the default. Masked in normal use because the processor rewrites every step each block.
- **Plugin reported audio on a silent buffer** — Switching audition off part-way through a note left the audition voice permanently flagged active, so Gradus kept telling the host the output was non-silent while writing nothing but zeros.
- **A host reporting tempo 0 while playing produced degenerate note timing** — The fallback to 120 BPM was applied only while the transport was stopped, which is the case that needs it least.
- **The editor accepted preset and session data the processor rejects** — The processor refuses state versions outside v2/v3, but the controller read the version, discarded it and parsed the payload regardless. An out-of-range stream left the processor on its defaults while the editor showed the loaded values.
- **Speed curves with more than 64 points corrupted the saved state** — The writer emitted every point while the reader consumed at most 64, so the surplus was left in the stream and every field after it — the remaining lanes' curves, the whole MIDI Delay lane block and the sequencer pattern — was read from the wrong offset. The curve editor adds points without a limit, so this was reachable by drawing a detailed curve. Both sides now honour the same 64-point bound.

### Removed

- **Dead arp-skip message handler in the editor** — The controller listened for a message the processor never sends.

## [1.9.0] - 2026-06-29

### Added

- **Note name shown in the piano roll on hover.** Hovering a cell in the Sequencer piano roll renders the note name (e.g. `D#4`) centered in that cell — on placed notes (dark text on the gold block) and on the empty "ghost" cell under the cursor (light text), so you can see the note you're about to place. Drawn directly in the view, scientific pitch notation (C4 = middle C = MIDI 60).

### Fixed

- **Sequencer mode now follows the host transport.** In Source = Sequencer the processor hard-coded the engine's "playing" flag to true on every block, so the sequencer kept clocking and emitting notes after the host pressed Stop (and could leave a stuck note). Sequencer playback is now gated on the host transport (Stop halts emission and releases sounding notes); Live mode still free-runs off held notes as before.

## [1.8.1] - 2026-06-11

### Fixed

- **Crash when closing the plugin editor window in a host (macOS/Ableton Live).** `Controller::willClose` removed the speed-curve container view — which owns the toggle, preset menu, and depth knobs as child views — *before* `dynamic_cast`ing those child pointers to unregister their control listeners. Removing the container destroyed the children, so the subsequent `dynamic_cast` dereferenced freed memory, crashing in `__dynamic_cast` (`EXC_BAD_ACCESS` / pointer-authentication failure) during window teardown. Listeners are now unregistered while the controls are still alive, before the container is removed.

### Changed

- **Added a headless editor open/close lifecycle test** (`[lifecycle]` tag) that drives the full `attached()`/`willClose()` teardown path, plus a nightly Valgrind/memcheck CI job so editor-teardown use-after-free regressions are caught automatically.

## [1.8.0] - 2026-05-24

### Added

- **Piano-Roll Sequencer mode** — A new Source dropdown (Live / Sequencer) selects whether Gradus plays held MIDI notes through its existing pattern lanes (Live, unchanged) or plays a programmable 32-step pitch pattern through the same downstream pipeline (Sequencer). When Source = Sequencer, held MIDI input transposes the pattern by `(heldNote - 60)` semitones — last-played note wins; releasing falls back to next-most-recent; no held notes = no transposition. All lane processors (Velocity, Gate, Pitch, Modifier, Ratchet, Condition, Chord, Inversion, MIDI Delay) apply identically in both modes.
- **PianoRollView UI** — VSTGUI custom view renders the Sequencer Note lane as a 48-row × N-column grid (C2 to B5, length 1–32). Left-click places a note (locks pitch to the clicked row); right-click sets a rest; click-and-drag paints the start-pitch across columns. The playhead cursor is driven by a hidden output parameter from the audio thread. The piano roll is shown only when Source = Sequencer (via `UIViewSwitchContainer`).
- **Sequencer Note lane (lane 10)** — A 10th lane inside `ArpeggiatorCore` carries the programmable pattern: 32 step pitches (0–127), 32 rest flags, length (1–32), and per-lane Speed/Swing/Jitter/SpeedCurveDepth modulators. The lane is **conditionally inert** in Live mode (no advance, no emission), so Live-mode MIDI output is byte-identical to v1.7.x.
- **71 new automatable parameters** (IDs 3741–3811) — Source mode, length, 32 pitches, 32 rest flags, 4 modulators, playhead. Sequencer-mode controls that are inapplicable in the other mode (ArpMode, Octave, Markov, Euclidean, Pin Note, Range Mapping, ScaleQuantizeInput, LatchMode) are visually disabled (greyed) and audio-thread inert when Source = Sequencer.
- **State version 3** — Preset format extended with a Sequencer Note lane appendix. v2 presets load cleanly into v3 (all rest flags default to 1, all pitches default to 60, Source defaults to Live), and their Live-mode MIDI output is verified byte-identical to v1.7.x via regression fixtures.

### Fixed

- **Lane-bounds audit (`ArpeggiatorCore`)** — Replaced hardcoded lane-count literals with the `kNumLanes` symbol everywhere. Fixes a pre-existing bug at `consumePendingCurveTables` (was iterating `< 8`, silently skipping lane 8's MIDI Delay curve table consume).

### Changed

- **`kNumLanes` bumped 9 → 10** — All per-lane storage arrays sized accordingly; retrigger reset loops iterate `< kNumLanes`. Pluginval level 5 passes with zero failures and zero warnings.

## [1.7.1] - 2026-05-22

### Fixed

- **AU and AUv3 builds failed to load on macOS hosts (e.g. Ableton Live 12).** `kSupportedNumChannels` in `audiounitconfig.h` was `0022`, which the AUv3 wrapper parsed as two configs `(0in,0out) + (2in,2out)` rather than the intended single `(0in,2out)` instrument config. The `(2,2)` entry declared stereo audio input that Gradus's processor rejects in `setBusArrangements()`, so AU init returned `kAudioUnitErr_FormatNotSupported (-10875)` and hosts surfaced "plugin couldn't be used". Corrected to `02` (one config: 0 in, 2 out), matching the SDK's `note_expression_synth_auv3` pattern. Note that even after this fix Ableton Live cannot route MIDI output from an `aumu` AU plugin — that is a Live limitation; use the VST3 build to route Gradus's arpeggiated MIDI to another instrument in Live.

### Changed

- **`audiounitconfig.h` is now generated from `audiounitconfig.h.in`** by CMake `configure_file`, with `kAUcomponentVersion` derived from `version.json`. The generated `.h` is gitignored; edit the `.in` template only.

## [1.7.0] - 2026-04-07

### Added

- **MIDI Delay lane** — New 9th lane that generates delayed echo copies of arp output notes as MIDI events. Each of the 32 steps has 7 independent parameters: Active (on/off toggle), Sync (free/synced), Delay Time (10-2000ms or note value 1/64T-4/1D), Feedback (0-16 repeats), Velocity Decay (0-100%), Pitch Shift (-24 to +24 semitones per repeat), and Gate Scaling (10-200% per repeat). Delay processing sits at the end of the signal path after all other lane transforms.
- **Multi-knob grid editor** — The DELAY tab shows a scrollable grid of ArcKnob and ToggleButton controls (7 rows x N steps). Horizontal scrolling activates when step count exceeds 10, with mouse wheel support and a draggable scrollbar. Step number bar at the bottom with playhead-highlighted current step.
- **Per-step active toggle** — Each step column has an ACTIVE power button at the top. When off, the 6 parameter controls below are hidden for a cleaner UI. When on, all controls appear and echoes are generated for that step.
- **Tempo-synced delay** — Time knob snaps to 30 discrete note values (1/64T through 4/1D) when Sync is on, with note value labels in the value popup. Free mode shows milliseconds.
- **Pitch cascade echoes** — Pitch Shift parameter transposes each successive echo by N semitones, enabling stacked intervals (fifths, octaves, etc.) that audio delay cannot produce.
- **MidiNoteDelay DSP processor** — Real-time safe echo scheduler with 256-entry fixed-size pending buffer, emergency NoteOff on overflow, iterative velocity/gate decay (no std::pow on audio thread), and sample-accurate timing across process block boundaries.
- **Delay lane integrated into ArpeggiatorCore** — The delay lane is the 9th lane inside the arpeggiator engine, advancing with the same polymetric speed/swing/jitter infrastructure as the other 8 lanes. Resets correctly on retrigger.

### Changed

- **Lane tab bar expanded to 9 tabs** — New "DELAY" tab with warm gold accent color (#D4A856).
- **Audition sound defaults to OFF** — Previously defaulted to on, causing the built-in synth to play even when routed to an external instrument.
- **Chord/inversion playhead parameter defaults** — Fixed from 1.0 to 0.0 to prevent the playhead indicator from being stuck out of range on initial load.
- **Detail strip invalidates lane view on tab switch** — Ensures playhead state renders immediately when switching to a lane that received updates while hidden.

## [1.6.0] - 2026-04-05

### Added

- **Pin grid editor UI** — Completes the v1.5 Step Pinning feature. A new inline 32-cell pin toggle row appears above the pitch bars on the Pitch lane tab, column-aligned 1:1 with the pitch step bars (the row shrinks to match the lane's active length from 1 to 32 steps). Click a cell to toggle pin state for that step without dropping into host automation. Cell alignment matches the pitch lane's bar-area left margin (`kStepContentLeftMargin` = 40px) so each pin cell sits directly above its corresponding pitch bar regardless of the chosen lane length.
- **Pin row host sync** — Preset loads, DAW automation, and undo/redo all mirror back into the pin row widget without echo loops. Host-side updates use `setDirty(true)` rather than `invalid()` for thread-safe display refresh when automation arrives on a non-UI thread.
- **Markov Chain arp mode** — New 12th arp pattern mode that picks the next held note by sampling a 7×7 transition probability matrix keyed by scale degree (I/ii/iii/IV/V/vi/vii°). Held notes are mapped to degrees using the active scale type and root note; in Chromatic mode it falls back to held-note-index indexing. When the sampled degree isn't held, the nearest held degree wins. Row-stochasticity is enforced on the fly so user-edited cells don't need manual balancing.
- **5 hardcoded Markov preset matrices** — **Uniform** (flat baseline, equivalent to Random), **Jazz** (ii→V→I voice leading with circle-of-fifths turnarounds), **Minimal** (strong self-loops + ±1 step motion for meditative patterns), **Ambient** (favors wide jumps 3-5 degrees away for spacious non-stepwise motion), and **Classical** (I–IV–V–I circle-of-fifths bias). Plus a **Custom** sentinel that activates automatically whenever any matrix cell is hand-edited.
- **Editable 7×7 matrix editor** — Custom overlay view anchored in the top-left corner of the ring display, directly below the Pattern dropdown that activates Markov mode. Click-drag cells vertically like mini sliders (top = 1.0, bottom = 0.0); brightness encodes each cell's probability. Row and column labels show Roman numerals for scale degrees. Visible only when Markov mode is the active arp pattern.
- **Collapsible Markov editor** — The matrix editor can be minimized to a compact 32×32 trigger button (with a mini 3×3 dot-grid icon) via the "–" button in its top-right corner. Click the trigger button to re-expand. The expand/collapse state is session-only and lets you hide the editor when you want full visibility of the ring display while Markov mode keeps playing.

- **Per-lane speed curve** — Each lane's speed multiplier can now vary over one loop cycle via a free-form Bezier curve. A toggle button, depth knob (0-100%), and shape preset dropdown (Flat, Sine, Triangle, Saw Up/Down, Square, Exponential) appear in the pin-row area when enabled. The curve editor overlays the lane's step bars: double-click to add points, click to select, Delete/Backspace to remove, drag handles for curvature. The center+offset model means the existing speed multiplier acts as center, and the curve offsets around it scaled by depth — creating accelerando/ritardando effects within each loop cycle.
- **Dynamic version label** — The UI now renders the plugin version from `version.h` instead of a hardcoded "v1.0.0" string.

### Changed

- **Arp mode display names use single source of truth** — Deleted 5 redundant display formatters in `formatArpParam` that duplicated strings already registered with their `StringListParameter`. Adding or renaming any arp-mode entry now requires updating exactly one location (the `createDropdownParameter` call). This also fixes a latent class of bug where display scaling formulas fell out of sync with dropdown entry counts — a regression test now guards against it.
- **Playhead indicator visibility** — All 8 lane editors now use a white-lighten overlay (instead of accent-color alpha) for the current-step playhead, ensuring visibility at all bar heights and colors.

### Fixed

- **Arp mode dropdown duplicate entry** — Extending the arp mode list to 12 entries exposed a duplicate "Diverge" label caused by a stale `value * 10.0 + 0.5` scaling formula in a hand-written display formatter. Root-caused via the refactor above.
- **Missing playhead indicator on VEL/GATE lanes** — The velocity and gate lane editors were missing the playback step overlay because they relied on a base-class `isPlaying_` flag that was never set. Now all lanes use a consistent overlay that only requires a valid step index.

## [1.5.0] - 2026-04-05

### Added

- **Concentric ring display** — Replaced horizontal lane stack with a circular step sequencer where steps are arranged radially across 4 concentric rings combining all 8 lanes; per-step colored playhead highlights race around at independent lane speeds, visually communicating polymetric relationships
- **Detail strip with lane tabs** — 8 color-coded tabs (VEL, GATE, PITCH, MOD, COND, RATCH, CHORD, INV) alongside the ring display, each opening a familiar linear step editor for precision editing; bidirectional selection syncs ring and tab
- **Direct ring editing** — Drag radially on velocity, gate, pitch, and ratchet rings to adjust values; click to cycle chord, inversion, modifier, and condition values
- **Euclidean center visualizer** — Bjorklund-algorithm dot ring in the center of the circular display showing the current Euclidean rhythm pattern (hits, steps, rotation)
- **Hover indicators** — Per-lane colored highlight on ring segments when hovering; vertical resize cursor on bar-type lanes in both ring and linear editors
- **Ring playhead trails** — Fading trail behind each lane's playhead highlight, using existing trail alpha levels for visual continuity
- **Ratchet velocity decay** — New "Rtch Dcy" parameter (0-100%) applies exponential velocity falloff across ratchet subdivisions, giving ratcheted notes a natural bouncing-ball feel instead of flat-velocity bursts
- **Strum mode for chords** — New "Strum" (0-100ms) and "Direction" (Up/Down/Random/Alternate) parameters spread chord note-on events in time, producing a guitar-strum effect for generated chords
- **Per-lane swing** — 8 new swing parameters (0-75%), one per lane, shown contextually in the detail strip for the selected lane; each lane's swing independently skews its advance timing, creating polymetric groove interactions on top of the existing per-lane speed multipliers
- **Velocity curve** — New curve shaping (Linear / Exponential / Logarithmic / S-Curve) with an amount knob (0-100%), applied after the velocity lane; shapes the dynamic feel of the whole pattern without redrawing every step. Shown contextually on the Velocity lane.
- **Transpose** — New global transpose knob (-24 to +24 semitones) in control row 1; when a non-chromatic scale is active the transpose snaps through the scale so the result always stays in key.
- **Per-lane length jitter** — 8 new jitter parameters (0-4 steps), one per lane, shown contextually in the detail strip alongside per-lane swing. Each lane independently re-rolls a random offset when it wraps, extending or shortening its effective cycle length — creating evolving non-repeating patterns that differ per lane.
- **Gravity arp mode** — New 11th arp pattern mode. Instead of traversing held notes in pitch order, Gravity picks the held note closest in pitch to the last played note, creating smooth stepwise motion through chords. Especially musical for voice-leading and legato-style arpeggios.
- **Note Range Mapping** — New global Range Low / Range High knobs (MIDI note floor/ceiling) and a Range Mode dropdown (Wrap / Clamp / Skip). When the arp + octave + pitch processing would push a note outside the range, it's folded back (Wrap), clamped to the limits (Clamp), or dropped entirely (Skip). Added to control row 1 next to the Scale controls — this is a true global effect on all output.
- **Step Pinning** — Per-step pin flags (32 automation parameters) plus a global Pin Note value. When a step is pinned, it outputs the fixed Pin Note instead of the arp-pattern note, bypassing pitch offset, transpose, scale quantization, and range mapping. Creates pedal tones, drone notes, and anchor points within moving patterns. The Pin Note knob lives contextually on the Pitch lane tab; per-step pin flags are editable via host automation (a dedicated pin-grid UI is planned for a later release).

### Changed

- **Window size** — Increased from 900x860 to 1100x816 to accommodate the ring display and detail strip side-by-side
- **UI architecture** — Lane views are now constructed in `didOpen()` and routed to the DetailStrip container; RingDataBridge reads lane data via the existing IArpLane interface without modifying shared code

## [1.0.0] - 2026-03-31

### Added

- **Standalone step arpeggiator** — Extracted from Ruinae's arpeggiator section as an independent VST3 instrument plugin with MIDI output, compatible with any DAW that supports VST3 instruments
- **8 independent polymetric lanes** — Velocity, Gate, Pitch, Chord, Inversion, Ratchet, Modifier, and Condition lanes, each with independent step counts (1-32) for non-repeating pattern evolution
- **Per-lane speed multipliers** — Each lane runs at its own clock rate (0.25x, 0.5x, 0.75x, 1x, 1.25x, 1.5x, 1.75x, 2x, 3x, 4x) using fractional accumulators, adding a second dimension of polyrhythmic complexity on top of independent lane lengths
- **10 arpeggiator modes** — Up, Down, Up/Down, Down/Up, Converge, Diverge, Random, Walk, As Played, and Chord
- **Euclidean rhythm generation** — Mathematically distributed rhythmic patterns with configurable hits (0-32), steps (2-32), and rotation offset (0-31)
- **Conditional triggers** — 18 per-step conditions including probability (10%-90%), ratio patterns (1:2, 2:3, 3:4, etc.), first note, and fill/not-fill triggers for live performance
- **Per-step ratcheting** — 1-4 sub-divisions per step with independent ratchet swing (50-75%) for rapid-fire note bursts
- **Per-step modifiers** — Active, Tie, Slide, and Accent flags per step with configurable accent velocity boost (0-127) and slide portamento time (0-500 ms)
- **Chord generation** — Per-step chord types (None, Dyad, Triad, 7th, 9th) with inversions (Root, 1st, 2nd, 3rd) and voicing modes (Close, Drop 2, Spread, Random)
- **Scale quantization** — 16 scale types (Major, Natural Minor, Harmonic Minor, Melodic Minor, Dorian, Mixolydian, Phrygian, Lydian, Chromatic, Locrian, Major Pentatonic, Minor Pentatonic, Blues, Whole Tone, Diminished W-H, Diminished H-W) with selectable root note (C through B); optional input note quantization
- **Spice & Dice** — Blend random pattern variations (0-100%) on top of the base pattern; re-roll with the Dice button for fresh generative results
- **Humanize** — Subtle timing variations (0-100%) for a more natural, less mechanical feel
- **Built-in audition synth** — Monophonic PolyBLEP oscillator (Sine, Sawtooth, Square) with linear ADSR envelope (adjustable decay 10-2000 ms) and volume control; session-only settings not saved in presets
- **Tempo sync and free rate** — Lock to host tempo with 30 note values (1/64T through 4/1D), or run at a free rate from 0.5-50 Hz; arp clocks independently of DAW transport
- **Latch modes** — Off, Hold, and Add modes for hands-free pattern playback
- **Retrigger modes** — Off, Note, and Beat retrigger for controlling pattern restart behavior
- **Fill mode** — Latching toggle for live performance; activates fill-conditional steps for build-ups and transitions
- **Copy/paste between lanes** — Copy step data from any lane and paste into another for quick pattern duplication and variation
- **Lane transforms** — Invert, shift left, shift right, and randomize operations per lane
- **MIDI output** — Arpeggiated notes output as standard VST3 MIDI events for driving any instrument in the DAW
- **Preset browser** — Browse and save presets with category filtering
- **40 factory presets** across 8 categories — Classic, Acid, Euclidean, Polymetric, Generative, Performance, Chords, and Advanced; all presets use the full parameter space with creative velocity contours, gate variation, pitch intervals, modifiers, ratchets, conditions, chords, scale quantization, and lane speeds
- **Preset sharing with Ruinae** — Arp parameter IDs (3000-3387) are identical between Gradus and Ruinae, enabling cross-plugin preset exchange
- **Full parameter automation** — All parameters are automatable by the host
- **Cross-platform** — VST3 (Windows, macOS, Linux) + Audio Unit v2/v3 (macOS)
- **Pluginval validated** — Passes strictness level 5 on all platforms
