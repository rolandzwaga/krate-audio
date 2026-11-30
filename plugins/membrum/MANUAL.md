# Membrum — User Manual

## Introduction

Membrum is a 32-pad drum machine that synthesises every hit from first principles — there are no samples. Each pad pairs one of seven excitation models (impulse, mallet, noise burst, friction, FM impulse, feedback, clap) with one of six body models (membrane, plate, shell, string, bell, noise body), giving 42 base voice fabrics that you then sculpt with parallel noise + click layers, per-mode damping, air loading, head/shell coupling, nonlinear tension modulation, and an Unnatural Zone of inharmonic distortions. Five per-pad macros (Tightness, Brightness, Body Size, Punch, Complexity) collapse all that into single-knob sound shaping when you don't want to dive into the underlying parameters.

The 32 pads are laid out as a 4×8 grid mapped to MIDI notes 36–67 with up to 16-voice polyphony, three voice-stealing policies, eight choke groups, sixteen output buses, and global cross-pad sympathetic resonance. 20 factory kits across Acoustic, Electronic, Percussive, and Unnatural subcategories ship out of the box.

### Quick Start

1. Load Membrum as an instrument on a MIDI track in your DAW.
2. Open the **Kit Browser** (right column) and pick one of the 20 factory kits — start with *Acoustic Studio Kit* or *808 Electronic Kit*.
3. Trigger pads with a MIDI keyboard (notes 36–67) or by clicking pads in the grid. The pad grid is laid out C1 = bottom-left, MIDI 36; row by row left-to-right; up to MIDI 67 at top-right.
4. Click any pad to **select** it — the selected-pad column shows its parameters.
5. Toggle **Acoustic / Extended** in the top-right of the selected-pad panel to switch between the focused natural-drum subset and the full extended parameter set.
6. Drag any of the five **macro** knobs to morph the sound holistically; underlying parameters update in real time.

---

## Signal Flow

Understanding the signal path makes parameter interactions predictable.

```
MIDI Input (notes 36-67, velocity)
        |
        v
  Pad Dispatch (early-exit if pad disabled)
        |
        v
  Choke Group Table (8 groups, fast-release on conflict)
        |
        v
  Voice Allocator (3 stealing policies, 5 ms exp fast-release)
        |
        v
  +------------ Per-Voice DSP (DrumVoice) -----------------+
  |                                                        |
  |  Exciter (Impulse / Mallet / Noise Burst / Friction /  |
  |           FM Impulse / Feedback / Clap)                |
  |           -- velocity-controlled spectrum              |
  |           (the Click Layer also drives it, at half     |
  |            amplitude)                                  |
  |                  |                                     |
  |                  v                                     |
  |  Body (Membrane / Plate / Shell / String /             |
  |        Bell / Noise Body)  -- modal resonator bank     |
  |   + Per-mode damping (Phase 8A)                        |
  |   + Air loading (Phase 8C)                             |
  |   + Head/shell coupling (Phase 8D): a second bank is   |
  |     fed by the body and added on top, no return path   |
  |   + Tension modulation (Phase 8E, energy follower)     |
  |                  |                                     |
  |                  v                                     |
  |  Sum: body (+ shell) + Noise Layer + Click Layer       |
  |       (the layers join HERE, before everything below)  |
  |                  |                                     |
  |                  v                                     |
  |  Mode Inject -> Nonlinear Coupling                     |
  |                  |                                     |
  |                  v                                     |
  |  Tone Shaper: Drive -> Wavefolder                      |
  |               -> SVF (LP/HP/BP) + Filter Envelope      |
  |   (it shapes the noise and the click as well)          |
  |                  |                                     |
  |                  v                                     |
  |  x Amp Envelope x Level -> hard clip at 1.0            |
  |                                                        |
  +-----------------------+--------------------------------+
                          |
                          v
         Pad Pan (equal-power, latched at note-on)
                          |
            +-------------+---------------------+
            |                                   |
            | every voice, always               | only pads on Output Bus 1-15:
            v                                   v a SEND, not a route
      Main Bus L/R                       Aux Bus 1-15 L/R
            |                                   |
            v                                   v
  Coupling receivers                      Aux delay (1 ms, the
  (pre-pan pad outputs -> matrix          limiter's look-ahead:
   [global + snare buzz + tom res         every output bus stays
    + per-pad amt] -> unstruck pads'      sample-aligned)
    resonators -> coupling delay                |
   -> energy limiter -> mix back)               |
            |                                   |
            v                                   |
  Main-bus true-peak limiter (-1 dBTP,          |
  1 ms look-ahead, reported latency)            |
            |                                   |
            v                                   |
      Master Gain (-24 .. +12 dB)               |
            |                                   |
            v                                   v
      Audio Output                        Audio Output
      (Main Stereo)               (Aux 1-15: post-pan, pre-coupling,
                                   pre-limiter, pre-master)
```

The pitch envelope, tension modulation, Material Morph and the snare-wire follower are refreshed on a fixed grid of voice time (32 samples at 48 kHz, scaled with the sample rate), independent of the host's block size; each grid point retunes the body's fundamental. The noise and click layers join the body **before** Mode Inject, Nonlinear Coupling and the whole Tone Shaper, so the filter and the drive shape them too.

The main bus ends in a **true-peak limiter at -1 dBTP**, placed after the voice sum and the coupling return and before the master gain. It looks ahead by 1 ms; Membrum reports that 1 ms to the host as plugin latency and delays the aux buses by the same amount, so every output bus stays sample-aligned. The limiter bounds the main sum before the master gain: a master gain above 0 dB lifts the output past -1 dBTP again.

**An aux bus is a send, not a route.** Every voice always reaches the main mix; a pad whose Output Bus is 1-15 is additionally written to that aux bus (see [Routing](#routing)).

A more detailed graphical version is available as the [Signal Flow Diagram](signal-flow.html).

---

## Interface Overview

![The Membrum editor](images/hero.png)

The window is divided into three columns, each scrollable on small displays:

- **Left — Pad Grid** — 4×8 pad grid (32 pads). Click to select; the grid glows per pad to reflect voice activity, level, and category color.
- **Centre — Selected Pad** — All parameters for the currently selected pad. The Acoustic/Extended toggle in the top-right switches between two layouts (see [Selected Pad Panel](#selected-pad-panel)).
- **Right — Kit, Voices, Coupling, Meter, Master** — Kit and per-pad preset browsers, voice management, cross-pad coupling, output meter, and master gain.

The top-right of the selected-pad column carries an **Acoustic / Extended** toggle that filters the displayed parameter set. The toggle is *session-scoped* — it does not persist with plugin state and does not affect DSP or automation. All parameters remain reachable via host automation regardless of which mode is active.

Left of that toggle, the **100% | 125% | 150% | 175% | 200%** buttons set the editor zoom. Membrum remembers the size on this computer, so every new Membrum opens at it; it is not saved with the project or kits. On high-resolution displays it scales on top of the system's own display scaling. At 200 % the editor is 2560 × 1600 pixels, larger than most screens; the zoom buttons stay within the first 900 × 450 pixels, so you can always get back to a smaller size.

---

## Pad Grid

![The pad grid](images/pad-grid.png)

The pad grid maps the bottom-left pad to MIDI note 36 (C1), row by row, left to right, up to MIDI 67 (top-right). On a hardware controller this matches the standard 4×8 drum-pad layout used by most pad controllers.

| Action | Result |
|--------|--------|
| **Click pad** | Select the pad — its parameters appear in the centre column |
| **MIDI note 36–67** | Trigger the corresponding pad with the incoming velocity |
| **Click bottom-right power glyph** | Toggle the pad's *enabled* state (Phase 8F) — disabled pads silently ignore note-on without touching parameters |

### Pad Glow

Each pad glows in real time to reflect:
- **Brightness** — the current voice envelope level (decays as the voice releases)
- **Color** — the pad's *category* (kick, snare, hi-hat, tom, cymbal, perc, fx) — used by the kit-browser preview and the coupling system to dispatch sympathetic resonance edges (kick → snare for *Snare Buzz*, tom → tom for *Tom Resonance*).

---

## Selected Pad Panel

The selected-pad column has two layouts driven by the **Acoustic / Extended** toggle. Both layouts manipulate the same underlying parameters; the Acoustic layout simply hides the deeper synthesis controls so a natural-drum workflow stays uncluttered.

### Acoustic Mode

![The selected-pad panel in Acoustic mode](images/selected-pad-acoustic.png)

| Fieldset | Controls |
|----------|----------|
| **Macros** | Tightness, Brightness, Body Size, Punch, Complexity |
| **Body** | Material, Size, Decay, Strike Position, Level |
| **Pitch Envelope** | XY editor for the Hz-domain envelope (start, end, time, curve) |
| **Routing** | Output Bus selector, Choke Group selector |
| **Source** | Exciter type, Body model |

This is the recommended starting point for most kit work — the five macros plus the five Body knobs cover ~80% of typical sound design moves.

### Extended Mode

![The selected-pad panel in Extended mode](images/selected-pad-extended.png)

The Extended layout exposes everything in Acoustic mode plus:

| Fieldset | Controls |
|----------|----------|
| **Character** | Mode Stretch, Mode Inject, Decay Skew, Nonlinear Coupling |
| **Material Morph** | XY morph pad (start ↔ end), Duration, Curve |
| **Source** | Exciter type + secondary params (FM ratio, Feedback amount, Burst duration, Friction pressure), Body model |
| **Physics** | Material, Size, Decay, Strike, Level, Coupling Amount |
| **Tone Shaper** | Drive, Wavefolder, Filter (LP/HP/BP) cutoff/resonance/env amount, Filter ADSR |
| **Parallel Layers** | Noise Layer mix/cutoff/resonance/color/decay; Click Layer mix/contact/brightness |
| **Pitch Envelope** | (same as Acoustic) |
| **Routing** | (same as Acoustic) |

Phase 8 extended physics (per-mode damping, air loading, head/shell coupling, tension modulation) are surfaced as additional knobs in the Physics fieldset; see [Phase 8 Modal Augmentations](#phase-8-modal-augmentations).

---

## Macros

![Macros](images/macros.png)

Five macro knobs per pad collapse multiple underlying DSP parameters into single sweeps. Each macro is an *offset* on the pad's stored values: the sound that plays is the stored value plus the macros' offsets, and a macro at 0.5 adds nothing. A freshly loaded preset is therefore left untouched by neutral macros, sweeping a macro and returning it to its start restores the sound exactly, and the macros never rewrite the underlying parameters or host automation of them.

| Macro | Underlying Parameters Touched |
|-------|------------------------------|
| **Tightness** | Material (above 0.5 toward Metal), Decay (shorter), Decay Skew (faster high-mode falloff) |
| **Brightness** | Filter Cutoff (higher), Mode Inject amount (higher) |
| **Body Size** | Size, Mode Stretch, Decay |
| **Punch** | On a pad whose Pitch Envelope Time is above 0: the envelope's Start (higher) and Time (shorter); on every pad the Noise Burst exciter's burst duration (shorter, audible only with the Noise Burst exciter). Punch never switches a pitch envelope on or off |
| **Complexity** | Coupling Amount, Nonlinear Coupling, Mode Inject |

The macro mapping is hand-curated per macro to walk through musically useful combinations rather than just lerping each underlying knob in isolation.

---

## Body Models

Each body model is a parallel modal resonator bank tuned to research-backed mode ratios. The exciter feeds energy into the bank; the bank's modes ring at frequencies determined by Size, Material, and Phase 8 corrections.

| Body | Modes | Mode Ratios | Typical Use |
|------|-------|-------------|-------------|
| **Membrane** | 48 | Bessel (circular drum head) | Kicks, snares, toms, hand drums |
| **Plate** | 48 | Vibrating-plate ratios | Side sticks, claves, cajón fronts |
| **Shell** | 32 | Free-free bar partial series (a glockenspiel-style bar; not a model of a drum's shell) | Side sticks, cajóns, secondary bank |
| **String** | — | Digital waveguide | Tubular bells, mbiras, drones |
| **Bell** | 16 | Church-bell partials after Hibberts (hum, prime, tierce, quint, nominal), extended by his Chladni fit; not a Chladni-pattern plate | Cowbells, agogos, crotales, singing bowls |
| **Noise Body** | 64 + broadband | Inharmonic, dense (the Noise Cloud menu picks a Sparse or a Dense cloud) | Hi-hats, crashes, rides |

**Bell note.** Bell's pitch reference is the nominal partial: Size, the pitch envelope's Hz values and Mode Inject's fundamental all name the nominal; the hum sounds two octaves below it and the prime, the perceived strike note, one octave below. On Bell, Strike Position is the strike height from the lip (0, the soundbow where a clapper strikes) to the shoulder (1): a partial struck on one of its nodal circles is barely excited (prime at 0.30, tierce and nominal at 0.54, quint at 0.19, superquint at 0.54 and 1.00, octave nominal at 0.28 and 0.98), while the hum and the partials above the octave nominal ring at every height.

### Body Parameters

![Body parameters (Physics)](images/body-physics.png)

| Control | Description |
|---------|-------------|
| **Material** | Sweeps the per-mode damping law from woody (high HF damping, fast decay of upper modes) to metallic (uniform damping, sustained ring) |
| **Size** | Exponential frequency scaling of the entire mode set (large = lower fundamental, small = higher). While the Pitch Envelope's Time is above 0 the envelope sets the pitch and Size sets only the decay and the strike (the knob dims and reads **Size (decay)**) |
| **Decay** | Global decay-time scaling that preserves Material character |
| **Strike Position** | Center strike (0) excites fundamental modes; edge strike (1) excites higher-order modes for complex timbres |
| **Level** | Per-pad output gain |
| **Trim** (Body Trim) | Gain on the body path after the strike ceiling, -30 to +30 dB, 0 dB at the centre |

---

## Exciters

![Exciter and body selection (Source)](images/exciter.png)

The exciter shapes the energy input to the body. All exciters carry a velocity-controlled spectral response: soft hits are darker, hard hits are brighter with wider-band excitation.

| Exciter | Secondary Parameter | Character |
|---------|--------------------|-----------|
| **Impulse** | — | Short, hard Hertz-contact pulse (about 3.8 ms at full velocity, 7 ms at velocity 0.1) — sharp, clean attack. Reference exciter for kicks and rim shots |
| **Mallet** | — (the body's Size sets the contact on bodies below Size 0.5) | Softer Hertz-contact pulse — longer, softer attack with more body tone. Toms, timpani |
| **Noise Burst** | Burst Duration | Filtered noise burst — the basis for snares, hi-hats, brushes |
| **Friction** | Pressure | Bowed/scraped excitation with controllable pressure — drones, brushes, singing bowls. A held note keeps bowing against the body until its MIDI note-off |
| **FM Impulse** | FM Ratio | Two-operator FM impulse — metallic, bell, digital cowbell |
| **Feedback** | Feedback Amount | Self-exciting loop regulated at one body mode — sustaining, resonant percussion; Feedback Amount sets how long the loop keeps the mode fed, and the sustain is always finite |
| **Clap** | — | Four broadband noise bursts at 0, 10, 21 and 33 ms with tapering levels, through a 2.2 kHz lowpass; velocity opens a second lowpass for the harder, sharper crack. The diffuse room tail comes from the Noise Layer |

A MIDI note-off does not damp a drum: it releases a held Friction bow (and lets Mode Inject start its decay), and every other hit plays out in full.

The exciter type is a **silent switch** when the pad is idle. If a voice is currently sounding, the type change is deferred to the next note-on so no audible click/discontinuity occurs.

### When edits take effect

A pad's sound is set when it is struck. Seven per-pad controls also act on a voice that is already ringing, so automating them shapes a sustained Friction pad or a long cymbal tail inside the same hit:

- **Level** (it glides to the new value over about 5 ms, so a jump cannot click)
- Tone Shaper **Filter Cutoff**, **Filter Resonance**, **Filter Env Amount**, **Drive** and **Fold**
- Noise Layer **Mix** (a noise layer whose Mix was 0 when the pad was struck stays silent until the next hit)

Every other per-pad control is latched at the strike and applies from the pad's next hit: the exciter and body and their parameters (Material, Size, Decay, Strike Position, the damping, air-loading and shell controls), the pitch envelope, the filter type, the filter envelope's ADSR, the other Noise Layer and Click Layer controls, the Unnatural Zone and Material Morph, the five macros, **Pan** and **Output Bus**.

---

## Phase 8 Modal Augmentations

Phase 8 introduced four orthogonal physics layers on top of the base modal resonator. They're exposed as per-pad knobs and stack independently of the Tone Shaper, Unnatural Zone, and Parallel Layers.

### Per-mode Damping (Phase 8A)

Two knobs (`b1`, `b3`) shape the Chaigne-Askenfelt (1993) damping law `R_k = b1 + b3·f²` per mode. They are *relative to the law the body derives from Decay, Material and Size*: both sit at the centre, shown as **Auto**, which plays the derived law exactly, so Decay and Material keep working as before. Moving `b1` scales the derived decay rate by a factor from x0.016 to x64; moving `b3` adds up to ±2.5 ms to the derived frequency-squared term (shown in µs). The same body can be dialled from metallic ring (low `b3`) to woody thump (high `b3`) without touching its fundamental.

### Air Loading + Mode Scatter (Phase 8C)

Air loading morphs the Membrane body's mode ratios from the pure Bessel ratios of an ideal drum head toward the ratios a real kettledrum shows with the air and the kettle under its head. At 1.0 the (m,1) family sits on Rossing's near-harmonic 1 : 1.5 : 2 : 2.44 : 2.9 series (Physics Today, 1992) and the higher modes on the values tabulated by Fletcher & Rossing (*The Physics of Musical Instruments*, Tables 18.1 and 18.2); every mode family stays in order. The fundamental is held where Size puts it, so the knob raises the overtones relative to it: the drum gets brighter and more definitely pitched, not deeper.

Mode scatter adds a small sinusoidal frequency dither to each mode as a deterministic detune of up to ±10 % per mode that leaves the lowest mode fixed: an inharmonicity colour, not a model of head imperfection. Useful on cymbals where pure harmonic ratios sound synthetic.

| Control | Description |
|---------|-------------|
| **Air Loading** | 0.0 = pure Bessel ratios; 1.0 = kettledrum ratios (fundamental held, overtones raised toward a pitched series) |
| **Mode Scatter** | 0.0 = pure ratios; 1.0 = maximum dither |

### Kettle, Heads and Noise Cloud

| Control | Description |
|---------|-------------|
| **Kettle** | Membrane only. Radiation damping keyed by mode order: the (0,n) modes damp fastest, while the (m,1) family rings longer (Fletcher & Rossing, §18.7). 0 leaves the damping law as it is |
| **Heads** (Head Coupling) | Membrane only. Adds the partners of the (0,1) and (1,1) modes that two heads coupled through the enclosed air produce (Fletcher & Rossing, §18.9): the struck head beats at the difference of each pair. 0 = a single head |
| **Cloud** (Noise Cloud) | Noise Body only. **Sparse** keeps the cloud every earlier state plays; **Dense** puts the cloud's base frequency at 250 Hz instead of 1500 Hz (at Size 0), so all 64 modes sit in band for hats and cymbals |

### Head ↔ Shell Coupling (Phase 8D)

DrumVoice carries a second 24-mode Modal Resonator Bank (the *shell*, free-free bar partials) that runs in parallel with the primary bank. The coupling is **feedforward**: the body's output drives the shell, and the shell's output is mixed in additively. There is no return path into the body, so the pair cannot self-oscillate.

| Control | Description |
|---------|-------------|
| **Coupling Strength** | 0 = primary only (the shell is not driven); 1 = the body drives the shell at full level. The knob maps over its whole 0-1 range |
| **Secondary Enabled** | Toggle to bypass the secondary bank entirely |
| **Secondary Size** | Pitch of the secondary (shell) bank relative to the head. At 0.5 a shell mode sits at about 2.3× the head fundamental (Rossing's measured snare shell/head ratio); each 0.5 step moves the shell an octave (0 = higher, smaller shell; 1 = lower, bigger shell) |
| **Secondary Material** | Material of the secondary bank, in the same direction as the head's Material: toward 1 the shell rings longer and brighter. Typically wood (~0.3) for acoustic kicks/toms or metallic (~0.85) for FM-bell hybrids |

### Tension Modulation (Phase 8E)

A strike stretches the head, and the extra tension rises with the head's vibrational energy, so a hit starts sharp and glides down to its rest pitch as the energy decays (Marogna, Avanzini & Bank, DAFx-10). Membrum reads the modal energy of the body on the control grid (32 samples at 48 kHz) and sets the pitch factor to √(1 + Amount × 0.19 × E), where E is the energy relative to a full-velocity hit on the same pad (the sustaining Feedback exciter uses a fixed energy scale instead). There is no separate velocity term: velocity enters through the energy (roughly velocity²), so soft hits barely bend and a full-velocity hit at Amount 1 starts about 1.5 semitones sharp on a Membrane. Plate and Noise Body glide the same way at a larger depth: a full-velocity hit at Amount 1 starts 3 semitones above its natural pitch and glides **down** to it, as large flat gongs do (Chaigne, Touzé & Thomas, 2005). A +3-semitone ceiling only guards against runaway energy. Real drums glide by similar or larger amounts: about 10 % ("nearly a whole tone") for a full blow on a bass drum (Rossing, Physics Today 1992), and a fundamental chirp spanning 100-200 Hz on a hard-hit 12" tom (Kirby & Sandler, DAFx-20). Membrane, Plate and Noise Body only; Shell, Bell and String do not glide.

| Control | Description |
|---------|-------------|
| **Tension Mod Amount** | 0 = no glide; 1 = about +1.5 semitones (Membrane) or +3 semitones (Plate, Noise Body) at the start of a full-velocity hit, less on softer hits |

Tension modulation is **orthogonal to the scripted Pitch Envelope** — Pitch Envelope drives the fundamental on a fixed time curve regardless of energy, while Tension Modulation tracks the actual modal energy.

---

## Parallel Layers (Phase 7)

![Parallel Layers](images/parallel-layers.png)

Two always-on layers run alongside the modal body and are summed with it before Mode Inject, Nonlinear Coupling and the Tone Shaper. Both are essential for realism — the modal body alone sounds *glass tap*; the noise + click layers restore the stochastic residual that real drum recordings carry.

### Noise Layer

A filtered-noise generator running parallel to the modal body. Useful for snare wires, hi-hat sizzle, cymbal hash, brush rasp.

| Control | Description |
|---------|-------------|
| **Mix** | 0 = silent; 1 = full level |
| **Cutoff** | SVF lowpass cutoff |
| **Resonance** | SVF Q |
| **Color** | Spectral tilt of the noise source (dark → bright) |
| **Decay** | Envelope decay time |

### Click Layer

A 2–5 ms raised-cosine filtered-noise burst that fires at note-on. The attack click that turns *body tone* into *drum hit*. It reaches the output at full amplitude and also drives the exciter's input at half amplitude.

| Control | Description |
|---------|-------------|
| **Mix** | 0 = no click; 1 = prominent click |
| **Contact (ms)** | Click duration (longer = softer, mallet-like attack) |
| **Brightness** | Spectral content of the click (dark thud → bright stick) |

---

## Tone Shaper

![Tone Shaper](images/tone-shaper.png)

A per-pad signal-shaping chain that processes the voice's body, noise and click sum before the amp envelope. All controls are bypass-identity at their defaults. Below 88.2 kHz Drive, Wavefolder and the filter run at twice the host rate (half-band oversampling) so the harmonics they add do not fold back.

```
body + noise + click -> Drive -> Wavefolder -> SVF Filter (with envelope) -> output
```

| Control | Description |
|---------|-------------|
| **Drive** | Reciprocal-square-root waveshaper, `x / sqrt(x² + 1)`: odd harmonics only, so it adds no DC; oversampled as above |
| **Wavefolder** | Sine fold for harmonic richness; particularly effective with the FM Impulse exciter |
| **Filter Type** | LP / HP / BP |
| **Filter Cutoff** | SVF cutoff frequency |
| **Filter Resonance** | SVF Q |
| **Filter Env Amount** | Envelope modulation depth applied to cutoff |
| **Filter Env A/D/S/R** | Dedicated 4-stage envelope for the filter |

### Pitch Envelope

![Pitch Envelope](images/pitch-envelope.png)

A separate absolute-Hz envelope (start, end, time, exp/lin curve) drives the body fundamental for 808-style transient pitch sweeps. The XY display lets you drag the start and end points directly. It runs on the control grid described under [Signal Flow](#signal-flow).

On a Membrane struck by Impulse, Mallet, Noise Burst, FM Impulse or Clap, a soft hit sweeps less: the distance from End scales with velocity² (a velocity of 0.5 sweeps a quarter of the way), because a soft strike raises the head's tension less. Friction, Feedback and every other body sweep the full distance at every velocity.

While Time is above 0 the envelope sets the pitch and Size does not: Size then sets only the decay and the strike. The editor shows this by dimming the Size knob and labelling it **Size (decay)**; the knob stays usable. Set Time to 0 to tune the drum with Size again.

| Control | Description |
|---------|-------------|
| **Start (Hz)** | Initial fundamental at note-on (default 160 Hz) |
| **End (Hz)** | Steady-state fundamental (default 50 Hz) |
| **Time (ms)** | Sweep duration; 0 turns the envelope off and Size sets the pitch |
| **Curve** | Exponential (snap) ↔ Linear (audible glide) |

---

## Unnatural Zone

![Unnatural Zone (Character)](images/unnatural-zone.png)

Per-pad inharmonic distortions of the modal body. All controls are bypass-identity at their defaults.

| Control | Description |
|---------|-------------|
| **Mode Stretch** | 0.5–2.0; 1.0 is physical. < 1.0 clusters (compresses) the overtones toward the fundamental, gong-like (Membrane body; the other bodies stay on their tables below 1.0); > 1.0 spreads them |
| **Decay Skew** | ±1.0; tilts per-mode decay: positive = high modes die faster than the fundamental (darker tail); negative = the fundamental dies first and the high modes sustain |
| **Mode Inject** | Phase-randomised injection bank — adds extra modal density on top of the main bank. It holds a steady level while the note is held and decays with the pad's Decay from the MIDI note-off |
| **Nonlinear Coupling** | Amplitude-dependent odd-harmonic brightening that builds over the first tens of milliseconds; changes timbre, not level. On dark bodies the effect above 4 kHz is small |

### Material Morph

![Material Morph](images/material-morph.png)

A 2-point envelope (10–2000 ms) that morphs the body's material parameter from a *start* state to an *end* state at note-on. Useful for evolving cymbals (dark stick attack → bright shimmer tail) and snare brush sweeps.

| Control | Description |
|---------|-------------|
| **Enabled** | Power toggle for the morph layer |
| **Start / End** | XY pad — the start point is at note-on, end is reached after `Duration` |
| **Duration** | 10–2000 ms |
| **Morph Curve** | Linear, Exponential |

---

## Routing

![Routing](images/routing.png)

Per-pad routing controls.

| Control | Description |
|---------|-------------|
| **Output Bus** | 0 = main stereo only; 1–15 = main stereo **plus** a send to that aux stereo bus. The pad always stays in the main mix; the aux copy is extra (see below) |
| **Choke Group** | 0 = no choke; 1–8 = group membership. Pads sharing a non-zero choke group cut each other on note-on (SoundFont 2.04 Exclusive Class semantics). 5 ms exponential fast-release prevents click |
| **Coupling Amount** | 0–1; per-pad participation in the global sympathetic resonance system. It scales both what the pad sends and what it receives, so a pad at 0 neither drives nor answers other pads |

### What an aux bus carries

An aux bus is a **send**, not a route (the main mix is never bypassed):

- The aux copy is taken **after the pad's pan and before** coupling, the main-bus limiter and the master gain. The pan is latched at the strike, as for the main mix.
- At the default master gain (-6 dB) the aux copy is 6 dB louder than that pad's contribution to the main mix. A hard-panned voice reaches +3 dB full scale on one aux channel (the equal-power pan law lifts the centre back to unity, a factor of √2), and hits that coincide on one aux bus are summed with no limiter.
- The aux bus carries the same 1 ms delay as the limiter's look-ahead, so it stays aligned with the main bus.
- The host must have the aux bus switched on; a bus the host leaves off receives nothing.

---

## Kit Browser & Pad Browser

![Kit Browser](images/kit-browser.png)

![Pad Browser](images/pad-browser.png)

The right column carries two preset browsers:

| Browser | Loads | Affects |
|---------|-------|---------|
| **Kit Browser** | A full 32-pad kit | All pads, all globals, choke groups, output buses, coupling, master gain, optional UI mode |
| **Pad Browser** | A single pad's sound | Only the *selected* pad's sound parameters. Routing (choke, output bus, coupling amount) and macros are preserved on the destination pad |

Both browsers organise presets into subcategory subdirectories. The Kit Browser shows the four hardcoded subcategories (Acoustic, Electronic, Percussive, Unnatural). The Pad Browser shows drum-type subcategories (Kick, Snare, Tom, Hat, Cymbal, Perc, Tonal, FX).

User presets save into the same directory tree alongside the factory presets.

---

## Voices

![Voices](images/voices.png)

Voice management section in the right column.

| Control | Range | Description |
|---------|-------|-------------|
| **Max Polyphony** | 4–16 | Number of active voice slots. Idle slots consume zero CPU |
| **Voice Stealing** | Oldest / Quietest / Priority | Which slot to steal when all are busy |

### Voice-Stealing Policies

| Policy | Selection Rule |
|--------|----------------|
| **Oldest** | The longest-running voice gets stolen. Cheapest (no per-block scan) and most musical for typical drum patterns |
| **Quietest** | The voice with the lowest current envelope level gets stolen. Best for sustained kits where you want long tails to decay rather than getting cut |
| **Priority** | The highest-pitched voice gets stolen first; protects kick/snare. Best for mixed-pitch kits where the low-end is musically critical |

When a voice is stolen, a 5 ms exponential fast-release envelope cross-fades the victim out so the click peak stays below -30 dBFS.

---

## Coupling

![Coupling](images/coupling.png)

Cross-pad sympathetic resonance — when one pad is hit, its output drives receiver resonators at the resting modes of the other, unstruck pads, according to a coupling matrix; each receiver rings at its own pad's pitch and decay, and answers most strongly where its modes line up with the struck drum's spectrum. Models physical phenomena like snare wires buzzing when the kick is hit, or toms ringing in sympathy with each other.

| Control | Range | Description |
|---------|-------|-------------|
| **Global Coupling** | 0–100% | Master amount for the entire coupling system |
| **Snare Buzz** | 0–100% | How hard a struck kick-category pad drives the resting snare-category pads |
| **Tom Resonance** | 0–100% | How hard a struck tom-category pad drives the other tom-category pads |
| **Coupling Delay** | 0.5–2.0 ms | Airborne travel time between drums: 0.5-2 ms is 17-69 cm at 345 m/s. It shifts when the sympathetic ring starts and how it lines up with the direct sound. It does not add room size: use a reverb for that. |

Per-pad **Coupling Amount** (in the Routing fieldset) controls each pad's individual participation. Disabled pads (Phase 8F) receive no coupling regardless of the matrix.

The receivers' answer passes through the coupling delay, then an energy limiter that caps the coupling level below -20 dBFS, and is mixed into the main bus. The receivers are driven only by the struck pads' own outputs, never by the coupling return, so there is no feedback loop.

---

## Master & Meter

![Master](images/master.png)

![Meter](images/meter.png)

| Control | Range | Description |
|---------|-------|-------------|
| **Master Gain** | -24 to +12 dB | Final stereo bus gain, applied after the main-bus limiter. **Main bus only** — aux buses 1–15 are pre-master |
| **Main-bus limiter** | fixed | True-peak limiter at -1 dBTP with 1 ms look-ahead (reported to the host as latency), after the voice sum and the coupling return and before Master Gain. It has no control |
| **Meter** | Peak | Output peak meter (left and right) for the main stereo bus, read after the master gain. The editor also shows the active voice count and the CPU load |

Default master gain is -6 dB so the kit hits peak ~-10 dBFS, leaving 6 dB of headroom for layering and bus processing.

---

## Factory Kits

20 factory kits ship with the plugin, organised into the four hardcoded browser subcategories.

### Acoustic (5)

| Kit | Character |
|-----|-----------|
| **Acoustic Studio Kit** | Mallet kick, wired snare, side stick, hi-hats, six toms, ride/crash. The reference acoustic kit |
| **Jazz Brushes** | Brush sweep + tap snare, soft mallet kick, ride-led cymbals, mid-pitched toms |
| **Rock Big Room** | Maxed punchy kick, snappy snare, big toms, bright cymbals, pronounced shell coupling |
| **Vintage Wood** | Wood-shell kick + rim-shot snare, smaller toms, woodblocks, cowbell. Tape-y drive throughout |
| **Orchestral** | Timpani toms with strong tension mod, bass drum, gongs, triangle, tubular bell, suspended cymbal roll |

### Electronic (5)

| Kit | Character |
|-----|-----------|
| **808 Electronic Kit** | Iconic 808 kick (boom-glide), 808 snares, hats, FM-bell perc, mallet toms with pitch sweep |
| **909 Drum Machine** | Tight 909 kick, snappy snare, sizzly hats, bright crash, clap |
| **LinnDrum CR-78** | Early-digital PCM-style hits + FM bell perc, cabasa, clave, dirty hats |
| **Modular West Coast** | Feedback kick, FM Plate snare, FM Bell perc, friction string drone, generative coupling |
| **Trap Modern** | Massive sub-808 kick (max tension mod), crispy layered snare, trap hat variants for fast rolls |

### Percussive (5)

| Kit | Character |
|-----|-----------|
| **Hand Drums** | Conga lo/hi/slap, bongo hi/lo, djembe bass/slap, cajón bass/slap, frame drum, shaker, wood block |
| **Latin Perc** | Claves, cowbells, agogos, timbales, cabasa, maracas, tambourine, triangle, guiro, vibraslap |
| **Tabla** | Bayan + dayan with strong tension-mod pitch bends, full bols (Tha, Na, Ge, Ka, Tete), tanpura drone |
| **World Metal** | Kalimba (8 pitches), mbira (4), bell tree, crotales, singing bowl, wood blocks, tingsha, temple bell |
| **Cajon and Frames** | Cajón bass/slap, snare side, frame drum, bodhran, dholak hi/lo, riq, pandeiro |

### Unnatural (5)

| Kit | Character |
|-----|-----------|
| **Experimental FX Kit** | FM kick with shell coupling, feedback snare, friction FX, metal hats with morph, inharmonic plate toms |
| **Glass Bell Garden** | 16 bell-bodied tones with metallic damping, graded fmRatio, friction-bowed sustains |
| **Drone and Sustain** | Friction strings + feedback drones with long decays for pad-like sustained tones |
| **Chaos Engine** | Maxed nonlinear coupling + tension mod + mode inject across 14 pads — intentionally chaotic |
| **Ghost Bones** | Sub-bell tones with very inharmonic mode stretch, sustain-dominant decay skew |

---

## Performance Notes

- **CPU budget**: the CPU tests hold a single voice under 1.25% of one core at 44.1 kHz and the 8-voice worst case under 12%.
- **Real-time safety**: Zero allocations on the audio thread. ExciterBank and BodyBank prepare every variant once at setup; switching an exciter or a body only re-arms the selected instance, so it never allocates, frees or builds a table on the audio thread.
- **Pluginval**: Strictness 5 verified on Windows.
- **macOS Audio Unit**: `auval -v aumu Mbrm KrAt` verified in CI.

---

## Cross-Platform

| Platform | Format | Install Path |
|----------|--------|--------------|
| Windows | VST3 | `C:\Program Files\Common Files\VST3\Krate Audio\Membrum\Membrum.vst3` |
| macOS | VST3 | `/Library/Audio/Plug-Ins/VST3/Membrum.vst3` |
| macOS | Audio Unit | `/Library/Audio/Plug-Ins/Components/Membrum.component` |
| Linux | VST3 | `~/.vst3/Membrum.vst3` |

---

## Tips & Tricks

- **Disable rather than delete**. The Phase 8F per-pad enable toggle silences a pad without losing its parameters, choke group, or output bus assignment. Useful for A/B-ing kit subsets without losing your work.
- **Macros first, knobs second**. The five macros are designed to walk through musically useful combinations. Sweep them first to find a sound you like, *then* dive into individual parameters to refine.
- **Acoustic mode for kit work, Extended for sound design**. The Acoustic mode hides ~70% of the parameters but keeps everything you need to shape natural drum sounds. Switch to Extended when you want to dial in air loading, head/shell coupling, mode stretch, etc.
- **Output Bus 1+ is a send**. Put the ride or crash on bus 1 to feed a separate reverb/EQ chain in your DAW as a parallel effect. The pad stays in the main mix too, and the aux copy is post-pan and pre-master, so at the default master gain it is 6 dB hotter than the pad's share of the main mix. For an aux-only pad, mute the main output in the DAW and rebuild the mix from the aux buses (the sympathetic coupling return lives on the main bus only, so it is lost with it).
- **Tension Modulation for natural toms**. Even at 0.2, the Phase 8E energy follower adds the classic "kerthump" pitch dip that distinguishes a real tom from a synthetic one. Combine with a short Pitch Envelope (~50 ms, ~+20 cents) for the iconic 808 boom-glide.
- **Coupling Delay is the airborne travel time between drums**. 0.5-2 ms is 17-69 cm at 345 m/s. It shifts when the sympathetic ring starts and how it lines up with the direct sound. It does not add room size: use a reverb for that.
- **Master Gain at -6 dB is intentional**. Don't push it back to 0 dB unless you're checking levels in isolation — the headroom matters once the kit is sitting in a busy mix with bus processing on top.
