# Experimental Oscillator Ideas for KrateDSP

A consolidated catalogue of unusual oscillator and sound-generation architectures for the KrateDSP library.

This document combines:
- The oscillator ideas in the original research notes.
- Additional ideas proposed during the follow-up discussion.
- Brief descriptions, implementation considerations, and useful controls.

It is an idea catalogue, not a claim that every item is absent from the current repository. Before implementation, compare each candidate with the current contents of `dsp/include/krate/dsp/processors` and with existing primitives elsewhere in the library.

## How to read this catalogue

The word *oscillator* is used broadly. Some entries are self-contained periodic generators; others are event-driven, state-driven, excitation-based, or complete source architectures that can be exposed through an oscillator-style interface.

A useful distinction is:

- **Phase-driven:** output is primarily indexed by a continuously advancing phase.
- **Event-driven:** state changes are triggered by clocks, crossings, or discrete events.
- **State-driven:** output emerges from the evolution of a dynamical system.
- **Trajectory-driven:** a moving point samples a geometric or multidimensional function.
- **Excitation/resonator-based:** an excitation drives a resonant system that produces pitched or quasi-pitched sound.

These categories are not mutually exclusive.

---

# 1. Ideas from the original notes

## 1.1 Novel Rectangle Generator (NRG)

**Family:** Recursive / circuit-inspired; event-driven
**Core idea:** A chain of stages triggers the next stage, with the final stage feeding back into the first. Unequal stage characteristics produce irregular timing and nonuniform pulse patterns.

**Potential controls**
- Number of stages
- Per-stage delay or threshold
- Feedback routing
- Stage asymmetry
- Pulse width
- Reset and initial state

**DSP considerations:** Treat this as a discrete event network rather than assuming it is a conventional bandlimited periodic oscillator. Bound event rates and provide deterministic reset behaviour. The precise historical NRG topology should be verified before implementing a circuit-faithful version.

## 1.2 Chaos-circuit oscillator

**Family:** Nonlinear dynamical systems; state-driven
**Core idea:** Generate audio-rate signals from nonlinear circuit-like dynamics. Examples include coupled nonlinear integrators, threshold elements, and feedback networks.

**Potential controls**
- Circuit topology
- Component or coefficient values
- Coupling strength
- Initial conditions
- Integration rate
- Output-variable selection

**DSP considerations:** Numerical integration method and sample-rate stability matter. Provide bounded operating regions and deterministic initial states. A generalized chaos engine may make individual attractors configurations rather than separate processors.

## 1.3 Karplus–Strong string oscillator

**Family:** Physical modelling; excitation/resonator-based
**Core idea:** Excite a short feedback delay line, commonly with noise or an impulse, and use filtering in the loop to model a plucked string.

**Potential controls**
- Fundamental frequency / delay length
- Excitation type and duration
- Feedback damping
- Dispersion
- Pick position
- Loop filtering

**DSP considerations:** Fractional delay is useful for accurate tuning. This is naturally an exciter-driven voice, though it can be maintained as a sustained or repeatedly excited oscillator-like source.

## 1.4 Pinging a resonant filter or VCA

**Family:** Resonant / accidental oscillator
**Core idea:** A short trigger excites a high-resonance filter, a self-oscillating filter, or a resonant VCA structure. The resonant element becomes the sound source.

**Potential controls**
- Resonance
- Trigger impulse shape
- Filter frequency
- Damping
- Feedback
- Excitation level

**DSP considerations:** This may be better represented as an excitation technique for a resonator/filter processor than as a standalone oscillator. Avoid unstable feedback and uncontrolled DC.

## 1.5 Polygonal synthesis / polygon oscillator

**Family:** Geometric synthesis; trajectory-driven
**Core idea:** Derive a waveform from a rotating polygon. The output may be based on radial distance, ray/edge intersection, perimeter position, or distance to the polygon boundary.

**Potential controls**
- Number of vertices
- Vertex positions
- Rotation
- Polygon irregularity
- Edge curvature
- Geometric mapping

**DSP considerations:** Several different algorithms fit this description. Define the mapping precisely; a polygon used as an XY trajectory is not the same as a polygon used as a waveshaping function.

## 1.6 Scanned synthesis

**Family:** Scanned / physical-model-based synthesis
**Core idea:** A low-frequency scan traverses a wavetable or physical model whose contents evolve over time. The scan converts slowly evolving spatial or modal states into an audio waveform.

**Potential controls**
- Scan frequency and trajectory
- Table or model dimensions
- Excitation
- Damping
- Boundary conditions
- Scan position and direction

**DSP considerations:** Separate the slow model-evolution rate from the audio-rate readout. Interpolation and anti-aliasing are important when the scan position changes rapidly.

## 1.7 Additive / partial-bank oscillator

**Family:** Spectral / additive synthesis; phase-driven
**Core idea:** Construct a waveform by summing many independently controlled sinusoidal partials. Partial frequencies need not be integer multiples of the fundamental.

**Potential controls**
- Partial count
- Frequency ratios
- Amplitudes
- Phases
- Spectral envelopes
- Randomisation
- Partial detuning

**DSP considerations:** Cost scales with the number of active partials. Use efficient oscillator recurrences, partial limits, and optional spectral precomputation where appropriate.

## 1.8 Feedback-loop oscillator

**Family:** Nonlinear feedback; state-driven
**Core idea:** Feed a signal through a network and back into itself. Filters, delays, nonlinearities, and gain determine whether the loop settles, oscillates, or becomes complex.

**Potential controls**
- Feedback gain
- Delay
- Filter topology
- Nonlinearity
- Input injection
- Feedback routing

**DSP considerations:** This is a broad architecture rather than one unique oscillator. Stability, DC management, denormal handling, and bounded output are central concerns.

## 1.9 Audio-rate envelope / LFO oscillator

**Family:** Modulator-as-source
**Core idea:** Run an envelope generator or LFO at audio rate and use its output as an audible signal. The source may have asymmetric slopes, stepped segments, nonlinear curves, or retrigger behaviour.

**Potential controls**
- Segment times
- Curve shapes
- Sustain level
- Retrigger mode
- Looping
- Cycle rate

**DSP considerations:** A useful design exposes the envelope shape and looping behaviour as oscillator parameters. Bandlimit discontinuities where practical.

---

# 2. Mathematical, recursive, and nonlinear oscillators

## 2.1 Rungler oscillator

**Family:** Digital / chaotic; event-driven
**Core idea:** Two oscillators interact with a shift register. One oscillator clocks the register while another supplies sampled data. Register contents form a stepped control signal that can modulate oscillator frequencies or other parameters.

**Potential controls**
- Shift-register length
- Clock frequency
- Data oscillator frequency
- Feedback depth
- Sampling threshold
- Register-output mapping
- Frequency-modulation amount

**DSP considerations:** A deterministic shift-register implementation is inexpensive. Make clocking, reset, and bit-order conventions explicit. A configurable 4–16-bit register is a useful starting range.

## 2.2 Cellular-automaton oscillator

**Family:** Discrete mathematics; state-driven
**Core idea:** Evolve a one-dimensional cellular automaton according to a configurable rule, then map its state to audio. Rules such as 30, 90, 110, and 150 offer different patterns.

**Potential controls**
- Automaton rule
- Cell count
- Generation rate
- Initial state
- Neighbourhood
- Scan rate
- State-to-amplitude mapping
- Generation-to-generation interpolation

**DSP considerations:** The automaton can evolve more slowly than the audio sample rate while its state is scanned at audio rate. Avoid abrupt state changes unless their aliasing is intentional.

## 2.3 Nonlinear feedback oscillator

**Family:** Nonlinear dynamical systems; state-driven
**Core idea:** Use a recurrence such as `y[n] = f(a*x[n] + b*y[n-1] + c*y[n-2])`, where `f` is a nonlinear function such as saturation, tanh, sine, folding, rectification, or a piecewise curve.

**Potential controls**
- Feedback coefficients
- Feedback delay
- Nonlinearity type
- Drive
- Input injection
- Asymmetry
- DC offset
- State reset

**DSP considerations:** Not every parameter combination produces a stable pitched oscillator. Investigate frequency-locked or phase-referenced configurations if predictable pitch tracking is required.

## 2.4 Rössler oscillator

**Family:** Continuous-time chaotic attractor; state-driven
**Core idea:** Numerically integrate the three-dimensional Rössler system:

```text
dx/dt = -y - z
dy/dt = x + a*y
dz/dt = b + z*(x - c)
```

Map one or more state variables to audio, modulation, or stereo output.

**Potential controls**
- Attractor parameters `a`, `b`, and `c`
- Integration step
- Initial conditions
- Output-variable selection
- Scaling and offset
- Cross-modulation

**DSP considerations:** This is most useful if the library does not already provide a configurable attractor engine. Otherwise, add it as another attractor configuration rather than duplicating infrastructure.

## 2.5 Coupled-map lattice oscillator

**Family:** Nonlinear discrete systems; state-driven
**Core idea:** Couple a collection of nonlinear maps, such as logistic maps, to neighbouring elements. Their spatially distributed states can be scanned or interpreted as partial amplitudes.

**Potential controls**
- Number of map elements
- Map function and parameters
- Neighbour coupling
- Boundary conditions
- Update rate
- Scan mode
- State mapping

**DSP considerations:** Update the lattice at a controlled sub-rate if necessary. The number of elements and coupling topology determine CPU cost.

## 2.6 Relaxation oscillator

**Family:** Circuit-inspired nonlinear oscillator; event-driven
**Core idea:** Model a capacitor charging and discharging between thresholds. Hysteresis and asymmetric charge/discharge rates create non-sinusoidal periodic waveforms.

**Potential controls**
- Upper and lower thresholds
- Charge rate
- Discharge rate
- Hysteresis
- Reset behaviour
- Pulse output
- Modulation input

**DSP considerations:** A discrete state machine can be efficient and robust. It is a good candidate for controllable asymmetry and hard-sync behaviour.

## 2.7 Pendulum oscillator

**Family:** Nonlinear mechanics; state-driven
**Core idea:** Use a nonlinear pendulum equation, optionally with damping, driving, or coupling between multiple pendulums. Derive audio from angular position or velocity.

**Potential controls**
- Natural frequency
- Damping
- Drive strength and frequency
- Initial angle
- Number of pendulums
- Coupling strength
- Output-variable selection

**DSP considerations:** The undriven pendulum is not inherently an audio oscillator at arbitrary pitch. A pitch-controlled implementation needs careful parameter mapping and numerical integration.

---

# 3. Vocal, formant, and speech-inspired oscillators

## 3.1 FOF oscillator

**Family:** Formant / granular pulse synthesis; phase- or event-driven
**Core idea:** Generate repeating, overlapping sinusoidal grains with shaped amplitude envelopes. Each grain contributes energy around a formant frequency. The grain repetition rate relates to the fundamental.

**Potential controls**
- Fundamental frequency
- Formant frequencies
- Formant bandwidths
- Formant amplitudes
- Grain duration
- Grain envelope
- Number of formants
- Formant modulation

**DSP considerations:** FOF is well suited to vowel-like and vocal-choir timbres. Define the grain envelope and overlap model carefully. Multiple formants can be summed efficiently.

## 3.2 VOSIM oscillator

**Family:** Vocal / pulse-burst synthesis; event-driven
**Core idea:** Generate repeating bursts of sinusoidal oscillations, with the number of cycles and decay shaping the spectrum. The burst repetition rate and internal sinusoidal frequency are distinct controls.

**Potential controls**
- Burst repetition frequency
- Internal sinusoidal frequency
- Number of cycles per burst
- Decay
- Burst amplitude
- Pulse shape
- Phase behaviour

**DSP considerations:** A compact implementation can produce a distinctive hollow or nasal timbre. Keep the pulse envelope and carrier frequency independently controllable.

## 3.3 Glottal-pulse oscillator

**Family:** Vocal physical modelling; phase-driven
**Core idea:** Generate a model of airflow through the glottis. The Liljencrants–Fant (LF) model is a useful reference, with opening, closing, and return phases.

**Potential controls**
- Fundamental frequency
- Open quotient
- Closing or speed quotient
- Return phase
- Pulse asymmetry
- Breathiness
- Spectral tilt

**DSP considerations:** This is a useful excitation source for vocal-tract resonators and formant processors as well as a standalone source.

## 3.4 Vowel-filter oscillator

**Family:** Source plus resonator bank
**Core idea:** Feed a periodic or noise-like excitation into parallel resonators representing vocal formants. Vowel configurations can be selected or interpolated.

**Potential controls**
- Excitation waveform
- Formant centre frequencies
- Formant bandwidths
- Formant gains
- Vowel morph
- Fundamental frequency
- Breathiness

**DSP considerations:** This may be better implemented as a reusable source/resonator combination than as a wholly separate oscillator. Avoid duplicating an existing formant-filter processor.

---

# 4. Geometric and spatial oscillators

## 4.1 Wave-terrain oscillator

**Family:** Geometric synthesis; trajectory-driven
**Core idea:** Represent a two-dimensional surface as a height function or table. A trajectory moves across the surface and its height becomes the audio output:

```text
output(t) = terrain(x(t), y(t))
```

**Potential controls**
- Terrain function or table
- X and Y frequencies
- Trajectory shape
- Trajectory rotation
- Terrain amplitude
- Surface complexity
- Morph between terrains

**DSP considerations:** Support circular, elliptical, Lissajous, and user-defined trajectories. A precomputed terrain table makes complex surfaces practical; interpolation and bandwidth control are important.

## 4.2 Lissajous oscillator

**Family:** Geometric synthesis; trajectory-driven
**Core idea:** Generate two oscillatory coordinates with independently controlled frequencies and phases. Use the resulting XY trajectory to sample a surface, drive a nonlinear mapping, or derive an audio signal.

**Potential controls**
- X/Y frequency
- Frequency ratio
- X/Y phase
- Amplitude ratio
- Rotation
- Trajectory distortion
- Surface or mapping function

**DSP considerations:** Simply outputting X and Y as stereo channels is not the same as generating a new mono waveform from the trajectory. Make the audio mapping an explicit part of the design.

## 4.3 Polygon oscillator

**Family:** Geometric synthesis; trajectory- or phase-driven
**Core idea:** Construct a regular or irregular polygon and derive a waveform from its geometry, for example through radial distance, ray intersection, perimeter position, or signed distance to the boundary.

**Potential controls**
- Vertex count
- Vertex positions
- Rotation
- Irregularity
- Edge curvature
- Mapping function
- Vertex modulation

**DSP considerations:** Choose and document a specific geometric mapping. Different mappings produce substantially different oscillator behaviours.

## 4.4 Fractal waveform oscillator

**Family:** Recursive mathematics; phase- or trajectory-driven
**Core idea:** Sample a recursive or fractal function to derive waveform amplitude. Candidate functions include Julia-set iterations, escape-time functions, iterated function systems, and recursive folding functions.

**Potential controls**
- Fractal family
- Iteration count
- Complex-plane parameters
- Zoom and offset
- Sampling trajectory
- Output mapping

**DSP considerations:** Unbounded per-sample iteration is too expensive. Prefer bounded iteration counts, lookup tables, or precomputed single-cycle waveforms with suitable anti-aliasing.

---

# 5. Physical and resonant oscillators

## 5.1 Modal oscillator

**Family:** Physical modelling / additive resonances; state-driven
**Core idea:** Construct a sound from a set of resonant modes with independently specified frequencies, amplitudes, phases, and decay characteristics. For a sustained oscillator, modes must be continuously maintained or appropriately excited.

**Potential controls**
- Mode count
- Fundamental frequency
- Inharmonicity
- Frequency distribution
- Amplitude distribution
- Decay or damping
- Spectral density
- Excitation model

**DSP considerations:** This can overlap with a modal resonator bank. Reuse existing resonator primitives if possible, and distinguish a sustained modal source from a decaying resonator response.

## 5.2 Coupled-string oscillator

**Family:** Physical modelling; waveguide-based
**Core idea:** Couple two or more string waveguides so that energy travels between them. Examples include strings coupled through a bridge or through a shared resonant body.

**Potential controls**
- String count
- Individual tuning
- Coupling strength
- Coupling location
- Damping
- Dispersion
- Nonlinear coupling

**DSP considerations:** This is more naturally a multi-line physical model than a simple oscillator. Stability and energy behaviour deserve particular attention.

## 5.3 Nonlinear membrane oscillator

**Family:** Physical modelling; two-dimensional resonator
**Core idea:** Model a vibrating membrane with two-dimensional modes. Circular membrane frequencies are related to Bessel-function zeros and are generally inharmonic.

**Potential controls**
- Membrane geometry
- Fundamental or tension
- Mode count
- Excitation position
- Damping
- Nonlinear stiffness or tension
- Output position

**DSP considerations:** A full two-dimensional physical simulation can be expensive. A modal approximation is likely more practical for a real-time DSP library.

## 5.4 Friction oscillator

**Family:** Nonlinear physical modelling; state-driven
**Core idea:** Model self-sustained stick-slip motion, such as a bowed string or squeaking/friction-driven object. A nonlinear friction law interacts with a resonant system to create oscillation.

**Potential controls**
- Friction curve
- Static and dynamic friction
- Relative velocity
- Bow or drive force
- Contact pressure
- Resonator characteristics
- Damping

**DSP considerations:** Nonlinear friction models can be numerically stiff and sensitive to integration details. A simplified stable model may be preferable to a full contact simulation.

## 5.5 Dispersion oscillator

**Family:** Physical modelling / waveguide
**Core idea:** Use frequency-dependent propagation delay in a waveguide to model stiff strings or other dispersive media. Different frequency components travel at different effective speeds.

**Potential controls**
- Fundamental frequency
- Dispersion amount
- Dispersion curve
- Damping
- Delay length
- Excitation
- Feedback

**DSP considerations:** This may be an extension of a Karplus–Strong or waveguide implementation rather than an independent oscillator. Fractional-delay and allpass dispersion structures are relevant.

---

# 6. Microsound, granular, and time-domain oscillators

## 6.1 Pulsar oscillator

**Family:** Microsound / granular synthesis; event-driven
**Core idea:** Generate a periodic train of pulses, each containing a waveform grain. The pulse repetition rate, internal grain waveform, grain duration, and envelope are independently controllable.

**Potential controls**
- Pulse repetition frequency
- Grain frequency or waveform
- Grain duration
- Grain envelope
- Grain amplitude
- Grain phase
- Pulse density
- Modulation

**DSP considerations:** The distinction between pulse repetition rate and internal grain pitch is central. This enables complex relationships between perceived pitch, rhythm, and timbre.

## 6.2 Waveset-manipulation oscillator

**Family:** Waveform-cycle manipulation; event-driven
**Core idea:** Segment a waveform into cycles or wavesets, commonly using zero crossings, and manipulate their order or playback.

**Potential controls**
- Source waveform
- Cycle detection threshold
- Repeat / skip
- Reverse
- Shuffle
- Cycle-rate changes
- Interpolation
- Transformation sequence

**DSP considerations:** This is closer to a waveform transformation engine than a conventional oscillator. Define behaviour for asymmetric cycles, DC offsets, and zero-crossing ambiguity.

## 6.3 Asynchronous oscillator bank

**Family:** Multi-oscillator / interference synthesis; phase-driven
**Core idea:** Combine oscillators with independently evolving frequencies, phases, and amplitudes. They need not be harmonically related or phase-locked.

**Potential controls**
- Oscillator count
- Frequency distribution
- Amplitude distribution
- Phase distribution
- Frequency drift
- Coupling or attraction/repulsion
- Stereo distribution

**DSP considerations:** This overlaps with additive and stochastic partial synthesis. Its distinguishing feature should be independent temporal evolution and optional interactions between oscillators.

## 6.4 Subharmonic oscillator

**Family:** Frequency division and synchronization
**Core idea:** Generate frequencies below an input or reference oscillator using integer division, cascaded dividers, injection locking, or nonlinear period multiplication.

**Potential controls**
- Division ratio
- Divider stages
- Input/reference frequency
- Synchronization strength
- Threshold
- Pulse width
- Phase reset

**DSP considerations:** Simple digital division is efficient but produces restricted waveform families. Injection locking and nonlinear period multiplication offer richer behaviour but are more complex.

## 6.5 Frequency-modulated delay-line oscillator

**Family:** Feedback delay synthesis; state-driven
**Core idea:** Place a delay line inside a feedback loop and modulate its delay time at audio rate. The delay participates in generating the sound rather than merely processing an external oscillator.

**Potential controls**
- Delay length
- Delay modulation rate and depth
- Feedback gain
- Feedback filtering
- Fractional-delay mode
- Nonlinearity
- Multiple delay-line routing

**DSP considerations:** Modulated delay interpolation, loop stability, and DC control are important. Avoid treating this as merely a chorus or delay effect.

---

# 7. Additional synthesis architectures

## 7.1 Complex oscillator (West Coast-inspired)

**Family:** Interacting oscillator architecture
**Core idea:** Combine two interacting oscillators, with one modulating the other through FM, AM, or other cross-modulation. Add wavefolding and internal feedback to create a self-contained complex sound source.

**Potential controls**
- Primary and modulation frequencies
- Frequency ratio
- Modulation index
- Wavefold amount
- Modulation routing
- Feedback
- Phase relationship

**DSP considerations:** This is an architecture combining established primitives rather than a single novel waveform algorithm. Its value is the integrated interaction and performance-oriented parameterisation.

## 7.2 Phase-distortion oscillator

**Family:** Phase modulation / waveshaping; phase-driven
**Core idea:** Distort the phase trajectory of a periodic waveform rather than directly distorting its amplitude. The classic Casio CZ approach is an important reference.

**Potential controls**
- Phase-distortion curve
- Distortion amount
- Curve asymmetry
- Breakpoint
- Modulation rate
- Waveform selection
- Morph between phase curves

**DSP considerations:** A phase accumulator followed by a configurable phase mapping is a practical basis. Bandlimiting is required when the mapping creates sharp phase changes.

## 7.3 Stochastic partial oscillator

**Family:** Probabilistic additive synthesis
**Core idea:** Generate partial frequencies, amplitudes, and phases from configurable probability distributions. The distributions can evolve over time, creating a changing spectrum.

**Potential controls**
- Partial count
- Frequency distribution
- Amplitude distribution
- Phase distribution
- Distribution spread
- Random seed
- Evolution rate
- Spectral envelope

**DSP considerations:** Deterministic seeding is important for repeatability. Distinguish this from a static random additive oscillator by providing controlled temporal evolution of the distributions.

---

# 8. Consolidated candidate list

The following table is a quick index of the ideas in this document. Priority is a subjective suggestion based on sonic distinctiveness and likely usefulness, not a measurement of implementation cost or repository novelty.

| Oscillator / architecture | Main family | Suggested priority |
|---|---|---|
| Novel Rectangle Generator (NRG) | Recursive / event-driven | Explore |
| Chaos-circuit oscillator | Nonlinear dynamics | Explore |
| Karplus–Strong | Physical modelling | Existing-technique reference |
| Pinging resonant filter / VCA | Resonant excitation | Explore |
| Polygonal synthesis | Geometric | High |
| Scanned synthesis | Scanned / physical model | High |
| Additive / partial-bank oscillator | Spectral | Existing-technique reference |
| Feedback-loop oscillator | Nonlinear feedback | High |
| Audio-rate envelope / LFO | Modulator-as-source | Explore |
| Rungler | Digital / chaotic | Very high |
| Cellular-automaton oscillator | Discrete mathematics | Very high |
| Nonlinear feedback oscillator | Nonlinear dynamics | Very high |
| Rössler oscillator | Chaotic attractor | Conditional |
| Coupled-map lattice | Nonlinear discrete systems | High |
| Relaxation oscillator | Circuit-inspired | High |
| Pendulum oscillator | Nonlinear mechanics | Explore |
| FOF | Formant synthesis | Very high |
| VOSIM | Vocal / pulse-burst | Very high |
| Glottal-pulse oscillator | Vocal physical model | High |
| Vowel-filter oscillator | Source plus resonators | High |
| Wave-terrain oscillator | Geometric | Very high |
| Lissajous oscillator | Geometric | High |
| Polygon oscillator | Geometric | High |
| Fractal waveform oscillator | Recursive mathematics | High |
| Modal oscillator | Physical / resonant | High |
| Coupled-string oscillator | Physical modelling | Explore |
| Nonlinear membrane oscillator | Physical modelling | High |
| Friction oscillator | Nonlinear physical modelling | Explore |
| Dispersion oscillator | Waveguide / physical modelling | High |
| Pulsar oscillator | Microsound | Very high |
| Waveset-manipulation oscillator | Time-domain manipulation | High |
| Asynchronous oscillator bank | Multi-oscillator | High |
| Subharmonic oscillator | Frequency division | High |
| Frequency-modulated delay-line oscillator | Feedback delay | High |
| Complex oscillator | Interacting oscillators | High |
| Phase-distortion oscillator | Phase shaping | Very high |
| Stochastic partial oscillator | Probabilistic additive | High |

---

# 9. Suggested first implementation batch

A diverse first batch would be:

1. **Wave terrain** — a distinctive geometric synthesis engine with many possible mappings and trajectories.
2. **FOF** — a well-defined formant synthesis method with clear musical applications.
3. **Rungler** — relatively inexpensive, deterministic, and sonically unusual.
4. **Pulsar** — a strong microsound technique with independent control of grain and repetition rates.
5. **VOSIM** — compact and complementary to FOF.
6. **Phase distortion** — relatively approachable and useful for a broad range of timbres.
7. **Cellular automaton** — a discrete, evolving source unlike conventional oscillators.
8. **Glottal pulse** — useful both standalone and as an excitation source for resonators.

This batch deliberately spans geometric, vocal, digital, microsound, and phase-domain approaches rather than adding several closely related waveform shapers.

---

# 10. Design and implementation checklist

For each candidate, establish the following before implementation:

- **Generation model:** phase-driven, event-driven, state-driven, trajectory-driven, or excitation/resonator-based.
- **Pitch semantics:** define what frequency or pitch means, especially when the source is chaotic, inharmonic, or multi-rate.
- **Synchronization:** define hard sync, phase reset, retrigger, and deterministic reset behaviour where applicable.
- **Bandlimiting:** identify discontinuities, nonlinearities, and time-varying operations that can alias.
- **Oversampling:** determine whether nonlinear or feedback paths need oversampling.
- **Stability:** bound feedback, state variables, integration steps, and output levels.
- **Determinism:** provide reproducible initial conditions and random seeds.
- **Modulation:** expose musically useful parameters without making unstable regions the accidental default.
- **CPU budget:** estimate worst-case cost, not just average cost.
- **Testing:** include frequency accuracy where meaningful, finite-output checks, reset reproducibility, parameter-boundary tests, and spectral/aliasing tests.
- **Reuse:** check whether existing oscillators, resonators, filters, delay lines, nonlinear processors, or modulation utilities can serve as building blocks.

## Final note

Not every entry should necessarily become a separate processor. Some are better represented as configurations of a generalized engine (for example, several attractors in a chaos engine, or several geometric mappings in a wave-terrain engine). Others, such as FOF, VOSIM, Pulsar, and the Rungler, have sufficiently distinct generation mechanisms to justify dedicated implementations.

The goal should be to expand the library's range of *sound-generation mechanisms*, not merely its count of oscillator classes.
