# Gradus — User Manual

## Introduction

Gradus is a standalone step arpeggiator and MIDI pattern generator. It takes held notes and transforms them into complex, evolving melodic and rhythmic patterns through nine independent polymetric lanes, each with its own step count, speed, and timing behavior.

Unlike a simple arpeggiator that cycles through held notes in order, Gradus gives you per-step control over velocity, gate length, pitch offset, chord voicing, ratcheting, articulation modifiers, conditional triggers, and MIDI echo delays — all running at independent speeds and lengths to create patterns that never quite repeat.

Gradus outputs standard MIDI events, so it can drive any instrument in your DAW. It also includes a lightweight built-in audition synth for previewing patterns without routing to an external instrument.

### Quick Start

1. Load Gradus as an instrument on a MIDI track
2. Route Gradus's MIDI output to your target instrument (or enable the built-in audition synth)
3. Hold some notes on your MIDI keyboard
4. Explore the factory presets to hear what's possible
5. Edit the step pattern in the lane editors to build your own patterns

---

## Interface Overview

![The Gradus editor](images/hero.png)

The interface is organized into three zones:

- **Control Rows** (top) — Global arp parameters: pattern mode, octave range, tempo sync, rate, gate length, swing, Euclidean settings, scale quantization, and generative controls
- **Ring Display** (left) — Circular step sequencer showing all 8 lanes as concentric rings with animated playhead highlights
- **Detail Strip** (right) — Lane tab selector and linear step editor for precision editing of the selected lane

---

## Control Row 1

![Control row 1](images/control-row-1.png)

The first control row holds the editor zoom and the core arp settings:

- **Zoom** — Editor size: 100, 125, 150, 175 or 200 %. Gradus remembers it on this computer, so the next Gradus you open uses the same size; it is not saved with the project. At 200 % the editor is 2200 × 1632 pixels, larger than a 1080p screen; the Zoom menu stays in the top-left corner, so you can always switch back.
- **Pattern** — Selects the arp mode (see [Arp Modes](#arp-modes) below)
- **Octaves** — Octave range (1-4). Higher values spread the held notes across more octaves.
- **Oct Mode** — How octaves are traversed: Sequential (the whole pattern in one octave, then in the next) or Interleaved (each note in every octave, then the next note). In Sequential, Random and Gravity change the octave on every step, Walk walks through the notes of all octaves, and Markov changes the octave only where it passes from degree vii to I or back.
- **Latch** — Off (notes only play while held), Hold (notes latch on key press, release all to stop), or Add (each new note adds to the held set)
- **Retrigger** — Off (pattern continues), Note (restart pattern on new note), or Beat (restart on beat boundaries)
- **Scale** — Scale quantization type (16 scales from Major to Diminished). Chromatic disables quantization.
- **Root** — Root note for scale quantization (C through B)
- **Voicing** — Chord voicing mode: Close, Drop 2, Spread, or Random
- **Quantize** — Toggle input note quantization to the selected scale

---

## Control Row 2

![Control row 2: timing, Euclidean and generative controls](images/control-row-2.png)

The second control row holds timing and generative controls:

### Timing
- **Sync** — Toggle between tempo-synced and free-running mode
- **Note Value** — When synced, selects the step rate from 30 note values (1/64T through 4/1D)
- **Rate** — When free-running, sets the step rate from 0.5 to 50 Hz
- **Gate** — Gate length as a percentage of the step duration (1-200%). Values over 100% create overlapping legato notes.
- **Swing** — Global swing amount (0-75%). Makes the first step of each pair longer and the second one shorter; the value shows their ratio. 33% is the triplet feel (2:1), 50% the dotted feel (3:1), 75% the most (7:1).

### Euclidean
- **Euclidean** — Toggle Euclidean rhythm generation on/off. It has no effect when **Source** is set to **Sequencer**: there the steps and rests of the piano-roll pattern set the rhythm.
- **Hits** — Number of active hits in the Euclidean pattern (0-32)
- **Steps** — Total steps in the Euclidean pattern (2-32)
- **Rotation** — Rotational offset of the Euclidean pattern (0-31). Each step of Rotation moves every hit one step earlier; a hit that passes the first step comes back at the end.

At Rotation 0 the pattern starts with a hit and has its longer gaps first, so some well-known rhythms need a Rotation to start where they are usually written:

| Rhythm | Hits | Steps | Rotation | Pattern |
|--------|------|-------|----------|---------|
| Tresillo | 3 | 8 | 0 | `x..x..x.` |
| Cinquillo | 5 | 8 | 2 | `x.xx.xx.` |
| Bossa nova | 5 | 16 | 4 | `x..x..x..x..x...` |
| West African bell | 7 | 12 | 4 | `x.xx.x.xx.x.` |

### Generative
- **Spice** — Blend amount for random pattern variations (0-100%)
- **Dice** — Roll a new random variation. Until you press it, Spice uses a fixed one, the same every time. Loading a preset or project puts the fixed one back: the roll is not saved
- **Humanize** — Subtle timing randomization (0-100%) for a more natural feel
- **Fill** — Toggle fill mode for live performance (activates fill-conditional steps)

---

## Arp Modes

Gradus offers 12 arpeggiator modes that determine the order in which held notes are played:

| Mode | Description |
|------|-------------|
| **Up** | Ascend through held notes from lowest to highest |
| **Down** | Descend from highest to lowest |
| **Up/Down** | Ascend then descend (inclusive — top and bottom notes play once) |
| **Down/Up** | Descend then ascend |
| **Converge** | Alternates between the lowest and highest remaining notes, working inward |
| **Diverge** | Starts from the middle and alternates outward |
| **Random** | Pick a random held note each step |
| **Walk** | Random walk: move up or down one note from the current position |
| **As Played** | Play notes in the order they were pressed |
| **Chord** | All held notes play simultaneously on each step |
| **Gravity** | Pick the closest held note that has not played yet, until all have played, then start again — creates smooth stepwise voice-leading |
| **Markov** | Probabilistic mode using a 7x7 transition matrix keyed by scale degree (see [Markov Chain Mode](#markov-chain-mode)) |

---

## Ring Display

![The ring display](images/ring-display.png)

The circular ring display provides a visual overview of all 9 lanes simultaneously. Steps are arranged radially around concentric rings:

- **Outer ring** — Velocity (copper) + Gate (sand)
- **Second ring** — Pitch (sage) + Modifier (rose)
- **Third ring** — Condition (steel) + Ratchet (lavender)
- **Fourth ring** — Chord (purple) + Inversion (blue)
- **Inner ring** — MIDI Delay (gold)

Each lane has its own animated playhead highlight that races around at the lane's independent speed, visually communicating the polymetric relationships between lanes.

### Direct Ring Editing

You can edit values directly on the ring:
- **Velocity, Gate, Pitch, Ratchet** — Drag radially to adjust the step value
- **Chord, Inversion, Modifier, Condition** — Click to cycle through values

### Euclidean Visualizer

When Euclidean mode is enabled, a dot pattern in the center of the ring shows the current Euclidean rhythm distribution.

---

## Detail Strip

![The detail strip on the Velocity lane](images/lane-velocity.png)

The detail strip on the right side provides precise linear editing for one lane at a time.

### Lane Tabs

![The detail strip on the Chord lane](images/lane-chord.png)

Nine color-coded tabs select the active lane:
- **VEL** (copper) — Velocity per step (0-100%)
- **GATE** (sand) — Gate length per step (0-100%)
- **PITCH** (sage) — Pitch offset per step (-12 to +12 semitones)
- **MOD** (rose) — Per-step modifiers (Active, Tie, Slide, Accent)
- **COND** (steel) — Conditional triggers per step
- **RATCH** (lavender) — Ratchet subdivisions per step (1-4)
- **CHORD** (purple) — Chord type per step (None, Dyad, Triad, 7th, 9th)
- **INV** (blue) — Chord inversion per step (Root, 1st, 2nd, 3rd)
- **DELAY** (gold) — MIDI echo delay parameters per step (see [MIDI Delay Lane](#midi-delay-lane))

### Lane Editor

Each lane editor shows a bar chart of step values. Click and drag to edit values. The lane header shows the lane name, step count (adjustable 1-32), and speed multiplier.

The COND, CHORD and INV lanes show each step's value as a label instead. Click a step to pick its value from a menu. Hold **Shift** when you click the value (or when you click the step) to set every step of the lane to it.

### Per-Lane Controls

![The detail strip on the Ratchet lane](images/lane-ratchet.png)

When a lane tab is selected, contextual controls appear:

- **Swing** — Per-lane swing amount (0-75%). On a lane that runs slower than 1x, its steps alternate between long and short. A lane can only change on an arp step, so the swing is rounded to whole arp steps, and at lane speed 1x and above it has no effect. Each lane can swing independently.
- **Jitter** — Per-lane length jitter (0-4 steps). The lane re-rolls a random length offset each time it wraps, creating evolving non-repeating patterns.

Additional contextual controls appear for specific lanes:

- **Velocity lane** — Curve type (Linear/Exponential/Logarithmic/S-Curve) + Curve amount (0-100%)
- **Pitch lane** — Transpose (-24 to +24), Pin Note (MIDI 0-127), Range Low/High, Range Mode (Wrap/Clamp/Skip), and the Pin Grid editor
- **Modifier lane** — Accent (0-127): how much velocity an Accent step adds
- **Ratchet lane** — Decay (0-100%) for velocity falloff across subdivisions, Shuffle for sub-step timing
- **Chord/Inversion lanes** — Strum time (0-100ms) and Strum direction (Up/Down/Random/Alternate)

### Lane Transforms

Right-click a lane (or use the lane header buttons) to access transform operations:
- **Copy / Paste** — Copy step data between lanes
- **Invert** — Flip all values
- **Shift Left / Right** — Rotate the pattern
- **Randomize** — Generate random values

### Per-Lane Speed

Each lane runs at its own clock rate, selectable from the lane header: 0.25x, 0.5x, 0.75x, 1x, 1.25x, 1.5x, 1.75x, 2x, 3x, or 4x. Combined with independent lane lengths, this creates complex polymetric and polyrhythmic patterns.

---

## Speed Curve

Each lane's speed can vary over the course of one loop cycle, creating accelerando (speeding up) and ritardando (slowing down) effects within a pattern.

### Enabling

Click the power icon toggle in the pin-row area (between the per-lane controls and the lane editor). When enabled, additional controls appear:

- **Depth** (knob, 0-100%) — How much the curve affects the speed. At 0% the curve has no effect; at 100% the full curve range is applied.
- **Preset** (dropdown) — Choose from 7 shape presets: Flat, Sine, Triangle, Saw Up, Saw Down, Square, Exponential.

Every lane has a speed curve, the MIDI Delay lane and the Sequencer Note lane included. The curve of the Sequencer Note lane is on the piano-roll page (Source = Sequencer): the power icon and the shape menu are next to the **Curve** knob, its depth, which starts at 0. While the curve is on, it lies between the header and the notes.

### Curve Editor

When the speed curve is enabled, a semi-transparent overlay appears on the lane editor showing the curve shape. The curve represents speed offset over one loop cycle:

- **X-axis** — Position in the loop (left = start, right = end)
- **Y-axis** — Speed offset (center line = no change, above = faster, below = slower)

### Editing the Curve

- **Double-click** empty space to add a new control point
- **Click** a point to select it (shown with a golden glow)
- **Drag** a point to reposition it (endpoints are locked to x=0 and x=1)
- **Drag** the diamond-shaped bezier handles to adjust curve shape
- **Delete** or **Backspace** removes the selected point (endpoints cannot be removed)
- **Shift+drag** for fine adjustment

### How It Works

The speed curve uses a center+offset model:
- The lane's existing speed multiplier (e.g., 1x) acts as the center
- The curve offsets the speed above and below the center, scaled by the depth knob
- The lane keeps its average speed: one loop takes as long as without the curve, which only moves the steps inside it (approximately, when the lane also has Swing)
- For example: at 100% depth, a curve that ramps from top to bottom runs through the first steps quickly and slows down until it stays longest on the last one

---

## Step Pinning

![The Pitch lane with the pin grid and note-range controls](images/lane-pitch.png)

Step Pinning lets you lock specific steps to a fixed MIDI note, creating pedal tones, drone notes, or anchor points within moving patterns.

### Pin Grid

On the Pitch lane tab, a row of toggle cells appears above the step bars. Click a cell to pin/unpin that step. Pinned steps output the global Pin Note value instead of the arp-generated note.

### Parameters

- **Pin Note** (Pitch lane contextual knob) — The MIDI note output by pinned steps (0-127, default C4)
- **Pin Flags** — Per-step toggles (32 parameters, automatable by the host)

Pinned steps bypass pitch offset, transpose, scale quantization, and range mapping.

---

## Note Range Mapping

Constrains all output notes to a MIDI note range:

- **Range Low** — Minimum MIDI note (floor)
- **Range High** — Maximum MIDI note (ceiling)
- **Range Mode** — What happens when a note falls outside the range:
  - **Wrap** — Fold the note back into range by octave transposition
  - **Clamp** — Force the note to the nearest range boundary
  - **Skip** — Drop the note entirely (silence on that step)

---

## MIDI Delay Lane

![The MIDI Delay lane](images/lane-midi-delay.png)

The MIDI Delay lane is a per-step echo post-processor that generates delayed copies of arp output notes as real MIDI events. Unlike audio delay effects, MIDI delays produce new note-on/off messages — meaning the echoes play through your instrument with full voice allocation, polyphony, and per-note processing.

The delay lane sits at the end of the signal path, after all other lane transforms (velocity, gate, pitch, chords, etc.) have been applied. It operates as the 9th lane in the polymetric engine, with its own independent step count, speed multiplier, swing, and jitter.

### Grid Editor

Selecting the **DELAY** tab opens a multi-knob grid editor instead of the bar-chart editor used by other lanes. Each step column contains 7 controls stacked vertically:

| Row | Control | Range | Description |
|-----|---------|-------|-------------|
| **Active** | Toggle button | On/Off | Enables or disables echo generation for this step. When off, the step's parameter controls are hidden for a cleaner view. |
| **Sync** | Toggle button | Free/Synced | Switches the delay time between millisecond values and tempo-synced note values. |
| **Time** | Arc knob | 10-2000 ms (free) or 1/64T-4/1D (synced) | The delay between the original note and the first echo. When synced, snaps to 30 discrete note values. |
| **Feedback** | Arc knob | 0-16 repeats | Number of echo repetitions. Each repeat applies the velocity decay, pitch shift, and gate scaling. |
| **Vel Decay** | Arc knob | 0-100% | Velocity reduction per echo repeat. 100% means each echo is silent; 0% means all echoes play at full velocity. |
| **Pitch** | Arc knob | -24 to +24 semitones | Pitch transposition applied cumulatively per echo. For example, +7 semitones produces echoes stacked in fifths. |
| **Gate** | Arc knob | 10-200% | Gate length scaling per echo repeat. At 100% every echo is as long as the note it repeats. Values below 100% progressively shorten echoes; values above 100% lengthen them, up to twice the length of the note. |

### Scrolling

When the lane step count exceeds 10, the grid scrolls horizontally. Use the mouse wheel over the grid area to scroll, or drag the scrollbar at the bottom. A step number bar runs along the bottom edge with the current playhead step highlighted.

### Per-Step Active Toggle

The active toggle at the top of each column controls whether echoes are generated for that step. Inactive steps pass notes through unchanged. When a step is toggled off, the 6 parameter controls below it are hidden, leaving just the muted toggle button for a cleaner layout.

### How Echo Processing Works

1. The arpeggiator generates an output note (with velocity, gate, pitch, and chord transforms already applied)
2. The delay lane checks the current step's active flag
3. If active, it schedules echo copies at intervals of the step's delay time
4. Each successive echo applies: velocity *= (1 - decay), pitch += pitch shift, gate *= gate scaling (at most 200% in all). The gate starts from the length of the original note, so the Gate knob, the GATE lane, ratchets, ties and slides shape the echoes too. A long note under a short delay time overlaps its echoes when Pitch moves them to other notes; on one pitch each echo ends where the next one starts
5. Echoes continue until the feedback count is exhausted or velocity drops below 1
6. The arp note has priority: an echo that falls on a pitch the arp is holding at that moment is left out

The echo scheduler is sample-accurate across process block boundaries. The echo buffer holds 1024 notes: each note that still has repeats to come takes one place, whatever their number, and each sounding echo another. If it fills, the notes with the quietest next repeat lose the rest of their echoes; a sounding echo is never cut.

### Tempo-Synced Delays

When Sync is enabled on a step, the Time knob snaps to 30 discrete note values (1/64T through 4/1D). The delay time is calculated from the host's current tempo, and echoes that are still to come follow a tempo change. This keeps echoes rhythmically locked to the beat regardless of tempo changes.

---

## Markov Chain Mode

When the arp mode is set to **Markov**, note selection is driven by a probabilistic transition matrix instead of a deterministic pattern.

### How It Works

The 7x7 matrix represents transition probabilities between scale degrees (I, ii, iii, IV, V, vi, vii). Each row determines the probability of moving to each degree FROM the current degree. Each held note has a scale degree, set by the active scale type and root note; a note outside the scale takes the degree of the nearest scale note. In Chromatic the held notes take the degrees in pitch order, starting again at I from the eighth note on.

Degrees you do not hold stay silent: the chain runs on through them until it reaches a degree you hold, so the held notes keep the proportions the matrix gives them. When several held notes share a degree, such as an octave doubling, one of them is picked at random. If the matrix never leads to a held degree, the nearest held one plays.

### Matrix Editor

When Markov mode is active and Source is Live, an overlay appears on the ring display:
- **7x7 grid** — Click-drag cells vertically to adjust probability (top = 1.0, bottom = 0.0). Brightness encodes probability.
- **Row/column labels** — Roman numerals (I, ii, iii, IV, V, vi, vii)
- **Preset dropdown** — Choose from 5 presets:
  - **Uniform** — Equal probability (equivalent to Random mode)
  - **Jazz** — Moves mostly to the neighbouring degrees; its strongest leaps are the chord roots of ii-V-I and its turnarounds (ii to V, V to I, vi to ii, vii to I)
  - **Minimal** — Strong self-loops + stepwise motion for meditative patterns
  - **Ambient** — Favors wide jumps (3-5 degrees) for spacious motion
  - **Classical** — Moves mostly to the neighbouring degrees; its strongest leaps are the chord roots of I-IV-V-I (I to IV or V, V to I)
- **Custom** — Activates automatically when any cell is hand-edited
- **Collapse button** ("–") — Minimizes the editor to a 32x32 trigger button

Rows are automatically normalized at sample time, so you don't need to manually balance probabilities.

A project keeps the matrix it was saved with. If a later version changes the table of a preset, an older project plays as before and the dropdown shows Custom; choose the preset again to get the new table.

---

## Sequencer Mode

The **Source** menu in the top bar chooses where the notes come from:

- **Live** — Gradus arpeggiates the notes you hold.
- **Sequencer** — Gradus plays a pattern that you draw in a piano roll, with one note or a rest on each step. You don't have to hold a key.

Both use the same lanes: velocity, gate, chords, ratchets, conditions and echoes work on the drawn notes as they do on held ones.

### Drawing the Pattern

With Source on Sequencer, the piano roll takes the place of the ring display. It has one column per step and one row per note, from C2 to B5; scroll up and down to reach all rows. C4 is middle C, MIDI note 60.

- **Click** a cell to put a note there. A step holds one note, so a click on another row moves it.
- **Click** a note again to turn the step into a rest.
- **Drag** to the side to draw the same note on every step you pass, the first one included.
- **Right-click** a column to make that step a rest.

A new pattern has 16 steps and contains only rests, so you hear nothing until you draw a note. For more than one note on a step, use the Chord lane.

The controls above the piano roll belong to the pattern itself: **Steps** (1-32), **Speed**, **Swing**, **Jitter** and **Curve**. They work like those of the other lanes; see [Per-Lane Controls](#per-lane-controls) and [Speed Curve](#speed-curve). The pattern can have another length or speed than the other lanes.

### Transposing with a Key

Hold a key to transpose the pattern while it plays. C4 (note 60) leaves it as drawn, D4 plays it two semitones higher, C3 an octave lower. With several keys down, the last one counts; release it and the one before it takes over. Without a key, the pattern plays as drawn.

The velocity of that key also becomes the velocity of the pattern, which the Velocity lane then scales. Without a key it is 100.

### Following the Song

In Sequencer mode, Gradus plays while the host plays and stops when it stops.

With **Sync** on and **Retrigger** off, the song position decides the step: a bar plays the same step of the pattern wherever you start the song, and a loop or a jump lands on the right step too. Beat 0 of the song is the first step. If you start between two steps, the first note comes on the next one. The exceptions are Jitter, which shifts the pattern by chance, and a Speed Curve, which is left out of this count: with them, a start in the middle of a pattern can play another step.

- **Retrigger: Note** starts the pattern again with every key you press.
- **Retrigger: Beat** starts it again at every bar line.

### What Works in Sequencer Mode

| Works | Has no effect |
|-------|---------------|
| All lanes, with their Steps, Speed, Swing, Jitter and Speed Curve | Pattern (the arp mode), Octaves and Oct Mode |
| Sync, Note Value, Rate, Gate, Swing and Retrigger | Latch and the sustain pedal |
| Spice, Dice, Humanize and Fill | The Euclidean controls |
| Transpose, Voicing, Scale and Root | Quantize |
| The MIDI Delay lane | Step Pinning, Note Range Mapping and the Markov matrix |

The controls without effect are greyed out, and the Markov matrix is hidden.

Scale and Root don't change the notes you draw. They decide how the Pitch lane, Transpose and the Chord lane move and build notes.

---

## Audition Synth

![The audition synth footer](images/audition.png)

Gradus includes a lightweight built-in synthesizer for previewing patterns without routing to an external instrument. The audition synth defaults to off and is session-only — its settings are not saved in presets.

- **Enable** — Toggle the audition synth on/off
- **Volume** — Output level (0-100%)
- **Waveform** — Sine, Sawtooth, or Square
- **Decay** — Envelope decay time (10-2000 ms)

On a Slide step the audition synth glides: each note starts at the pitch of the nearest note that sounded before the step and moves to its own pitch in the time of the host parameter **Arp Slide Time** (0-500 ms, default 60 ms; 0 = no glide). Slide Time changes the audition only. The MIDI output has no slide time: a Slide step overlaps the notes, and the glide is the instrument's own.

The audition synth plays up to 8 notes at once, so chords and echoes sound together, with a simple linear envelope. For richer sounds, route Gradus's MIDI output to your preferred instrument plugin.

---

## Preset Browser

Click the preset name in the header to open the preset browser. Presets are organized into 8 categories:

- **Classic** — Traditional arp patterns
- **Acid** — Acid-style sequences with slides and accents
- **Euclidean** — Mathematically distributed rhythmic patterns
- **Polymetric** — Complex polyrhythmic combinations using different lane lengths and speeds
- **Generative** — Evolving patterns using jitter, spice, and conditional triggers
- **Performance** — Patterns designed for live use with fill mode
- **Chords** — Chord-focused patterns with voicings and strums
- **Advanced** — Complex multi-lane configurations

### Saving Presets

Click the Save button to save the current settings as a user preset. Choose a name and category.

### Preset Sharing with Ruinae

Gradus shares arpeggiator parameter IDs (3000-3387) with Ruinae's arpeggiator section. Presets saved in one plugin can be loaded in the other for cross-plugin pattern exchange.

---

## Sustain Pedal

In Live, the sustain pedal (CC 64) holds the arp: keys you release while it is down keep playing until it goes up. Keys you still hold at that moment play on, and a chord that Latch holds stays latched. In Sequencer mode the pedal does nothing.

## MIDI Output

Gradus outputs arpeggiated notes as standard VST3 MIDI events. To use Gradus as a pattern source for another instrument:

1. Load Gradus on an instrument track
2. Create a MIDI routing from Gradus's output to your target instrument (method varies by DAW)
3. Hold notes on Gradus's input — the generated pattern drives your instrument

Note-On events include velocity from the velocity lane. Note-Off events are timed by the gate lane. Slide modifiers generate overlapping notes for portamento effects on instruments that support it. When the MIDI Delay lane is active, echo copies are output as additional MIDI events with their own velocity, pitch, and gate values.

Pitch bend, the mod wheel (CC 1) and channel aftertouch pass through to the instrument on channel 1, whatever channel they come in on. The built-in audition does not react to them. Other controllers do not pass.

All Sound Off and All Notes Off (CC 120 and 123), the panic of many keyboards and hosts, end every sounding note, the held and latched keys, and the waiting echoes. In Sequencer mode the pattern goes on with the transport.

---

## Tips and Techniques

### Creating Polymetric Patterns
Set different lane lengths (e.g., Velocity = 7 steps, Gate = 5 steps, Pitch = 3 steps). The different cycle lengths create a pattern that takes many bars to repeat — or never truly repeats if the lengths are coprime.

### Accelerando / Ritardando
Enable the Speed Curve on a lane and select the "Saw Down" preset with 100% depth. The lane will start fast and progressively slow down each cycle, creating a natural ritardando effect.

### Evolving Patterns with Jitter
Set per-lane jitter to 2-3 steps on several lanes. Each lane will subtly shift its effective length on every wrap, causing the pattern to continuously evolve without ever settling into a fixed loop.

### Anchoring with Pin Notes
Pin a few key steps on the Pitch lane to a root or fifth note. The unpinned steps follow the arp pattern while pinned steps provide a harmonic anchor — great for creating ostinato figures with moving voices.

### Probabilistic Melodies with Markov
Select the Jazz Markov preset and hold the notes of a scale. The arp moves mostly by step, with the leaps of common jazz progressions (ii-V-I) in between, creating melodies that feel composed rather than random. Edit individual cells to bias specific transitions.

### Bouncing Ball Ratchets
Set ratchet to 4 subdivisions on selected steps and increase the Decay parameter. The rapid-fire notes will fade out naturally, creating a bouncing-ball effect.

### Harmonic Echo Cascades
On the MIDI Delay lane, set Pitch to +7 semitones and Feedback to 3-4. Each echo stacks a fifth above the previous one, creating ascending harmonic cascades that audio delays cannot produce. Try +12 for octave cascades.

### Rhythmic Delay Patterns
Set different steps on the MIDI Delay lane to different synced time values (e.g., step 1 = 1/8, step 2 = 1/8D, step 3 = 1/4T). As the delay lane cycles through steps at its own speed, the echo rhythm constantly shifts, creating complex polyrhythmic textures.

### Fading Canon
With the arp at 1/8 notes, enable the MIDI Delay lane with Sync on, Time set to 1/16 dotted, Feedback at 4, and Vel Decay around 20%. The arp pattern plays as a self-chasing round: each echo enters a dotted 1/16 later and softer, and the first three fall between the played notes — a MIDI-generated canon effect. Avoid an echo time after which the same note is played again, such as 1/4 when every note returns after a beat: the arp note has priority, and most echoes are left out.

---

## System Requirements

- **Formats** — VST3 (Windows, macOS, Linux), Audio Unit v2/v3 (macOS)
- **Minimum** — Any DAW that supports VST3 instruments with MIDI output
- **Validated** — Passes pluginval strictness level 5 on all platforms
