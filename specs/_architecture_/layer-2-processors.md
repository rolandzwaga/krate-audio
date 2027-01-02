# Layer 2: DSP Processors

[← Back to Architecture Index](README.md)

**Location**: `dsp/include/krate/dsp/processors/` | **Dependencies**: Layers 0-1

---

## EnvelopeFollower
**Path:** [envelope_follower.h](../../dsp/include/krate/dsp/processors/envelope_follower.h) | **Since:** 0.0.10

Level detection for dynamics and modulation.

```cpp
enum class EnvelopeDetectionMode : uint8_t { Peak, RMS, Hilbert };

class EnvelopeFollower {
    void prepare(double sampleRate) noexcept;
    [[nodiscard]] float process(float input) noexcept;
    void setAttackTime(float ms) noexcept;
    void setReleaseTime(float ms) noexcept;
    void setDetectionMode(EnvelopeDetectionMode mode) noexcept;
};
```

---

## Saturation
**Path:** [saturation.h](../../dsp/include/krate/dsp/processors/saturation.h) | **Since:** 0.0.11

Multiple waveshaping algorithms with oversampling.

```cpp
enum class SaturationType : uint8_t { SoftClip, HardClip, Tape, Tube, Foldback };

class Saturation {
    void prepare(double sampleRate, size_t maxBlockSize) noexcept;
    void processBlock(float* buffer, size_t numSamples) noexcept;
    void setType(SaturationType type) noexcept;
    void setDrive(float dB) noexcept;
    void setOversamplingEnabled(bool enabled) noexcept;
};
```

---

## TubeStage
**Path:** [tube_stage.h](../../dsp/include/krate/dsp/processors/tube_stage.h) | **Since:** 0.10.0

Tube gain stage with configurable drive, bias, and saturation for warm, musical tube saturation.

```cpp
class TubeStage {
    static constexpr float kMinGainDb = -24.0f;
    static constexpr float kMaxGainDb = +24.0f;
    static constexpr float kDefaultSmoothingMs = 5.0f;
    static constexpr float kDCBlockerCutoffHz = 10.0f;

    void prepare(double sampleRate, size_t maxBlockSize) noexcept;
    void reset() noexcept;
    void process(float* buffer, size_t numSamples) noexcept;
    void setInputGain(float dB) noexcept;     // [-24, +24] dB
    void setOutputGain(float dB) noexcept;    // [-24, +24] dB
    void setBias(float bias) noexcept;        // [-1, +1] asymmetry
    void setSaturationAmount(float amount) noexcept;  // [0, 1] wet/dry mix
    [[nodiscard]] float getInputGain() const noexcept;
    [[nodiscard]] float getOutputGain() const noexcept;
    [[nodiscard]] float getBias() const noexcept;
    [[nodiscard]] float getSaturationAmount() const noexcept;
};
```

**Signal Chain:** Input -> [Input Gain] -> [Waveshaper (Tube)] -> [DC Blocker] -> [Output Gain] -> [Mix Blend]

**Dependencies:** Layer 0 (db_utils.h), Layer 1 (waveshaper.h, dc_blocker.h, smoother.h)

---

## DiodeClipper
**Path:** [diode_clipper.h](../../dsp/include/krate/dsp/processors/diode_clipper.h) | **Since:** 0.10.0

Configurable diode clipping circuit modeling with four diode types and three topologies.

**Use when:**
- Emulating analog diode clipping circuits (overdrive pedals, guitar amps)
- Need selectable diode character (Silicon, Germanium, LED, Schottky)
- Want topology control (Symmetric for odd harmonics, Asymmetric for even+odd)
- Building distortion effects with authentic analog character

**Note:** No internal oversampling - compose with Oversampler for anti-aliasing when needed.

```cpp
enum class DiodeType : uint8_t { Silicon, Germanium, LED, Schottky };
enum class ClipperTopology : uint8_t { Symmetric, Asymmetric, SoftHard };

class DiodeClipper {
    static constexpr float kMinDriveDb = -24.0f;
    static constexpr float kMaxDriveDb = +48.0f;
    static constexpr float kMinOutputDb = -24.0f;
    static constexpr float kMaxOutputDb = +24.0f;
    static constexpr float kMinVoltage = 0.05f;
    static constexpr float kMaxVoltage = 5.0f;
    static constexpr float kMinKnee = 0.5f;
    static constexpr float kMaxKnee = 20.0f;

    void prepare(double sampleRate, size_t maxBlockSize) noexcept;
    void reset() noexcept;
    void process(float* buffer, size_t numSamples) noexcept;
    [[nodiscard]] float processSample(float input) noexcept;

    void setDiodeType(DiodeType type) noexcept;          // Silicon, Germanium, LED, Schottky
    void setTopology(ClipperTopology topology) noexcept; // Symmetric, Asymmetric, SoftHard
    void setDrive(float dB) noexcept;                    // [-24, +48] dB input gain
    void setMix(float mix) noexcept;                     // [0, 1] dry/wet blend
    void setForwardVoltage(float voltage) noexcept;      // [0.05, 5.0] V threshold
    void setKneeSharpness(float knee) noexcept;          // [0.5, 20.0] transition sharpness
    void setOutputLevel(float dB) noexcept;              // [-24, +24] dB output gain

    [[nodiscard]] DiodeType getDiodeType() const noexcept;
    [[nodiscard]] ClipperTopology getTopology() const noexcept;
    [[nodiscard]] float getDrive() const noexcept;
    [[nodiscard]] float getMix() const noexcept;
    [[nodiscard]] float getForwardVoltage() const noexcept;
    [[nodiscard]] float getKneeSharpness() const noexcept;
    [[nodiscard]] float getOutputLevel() const noexcept;
    [[nodiscard]] constexpr size_t getLatency() const noexcept;  // Always 0
};
```

| DiodeType | Forward Voltage | Knee | Character |
|-----------|-----------------|------|-----------|
| Silicon | 0.6V | 5.0 | Classic overdrive |
| Germanium | 0.3V | 2.0 | Warm, vintage |
| LED | 1.8V | 15.0 | Aggressive, hard |
| Schottky | 0.2V | 1.5 | Subtle, early clipping |

| Topology | Harmonics | Use Case |
|----------|-----------|----------|
| Symmetric | Odd only | Classic distortion |
| Asymmetric | Even + Odd | Tube-like warmth |
| SoftHard | Even + Odd | Unique character |

**Signal Chain:** Input -> [Drive Gain] -> [Diode Clipping] -> [DC Blocker] -> [Output Gain] -> [Mix Blend]

**Dependencies:** Layer 0 (db_utils.h, sigmoid.h), Layer 1 (dc_blocker.h, smoother.h)

---

## WavefolderProcessor
**Path:** [wavefolder_processor.h](../../dsp/include/krate/dsp/processors/wavefolder_processor.h) | **Since:** 0.10.0

Full-featured wavefolding processor with four distinct models, symmetry control for even harmonics, DC blocking, and dry/wet mix. No internal oversampling (compose with Oversampler for anti-aliasing).

**Use when:**
- Creating wavefolding distortion effects (synthesizers, guitar effects)
- Need different harmonic flavors with single processor (triangle, sine, Buchla, Lockhart)
- Want even harmonic control via symmetry parameter (tube-like warmth)
- Building harmonic enhancement or exciter effects

**Note:** Model change is immediate (no smoothing), parameter changes (foldAmount, symmetry, mix) are smoothed over 5ms. Compose with Oversampler for anti-aliasing when needed.

```cpp
enum class WavefolderModel : uint8_t { Simple, Serge, Buchla259, Lockhart };
enum class BuchlaMode : uint8_t { Classic, Custom };

class WavefolderProcessor {
    static constexpr float kMinFoldAmount = 0.1f;
    static constexpr float kMaxFoldAmount = 10.0f;

    void prepare(double sampleRate, size_t maxBlockSize) noexcept;
    void reset() noexcept;
    void process(float* buffer, size_t numSamples) noexcept;

    void setModel(WavefolderModel model) noexcept;           // Simple, Serge, Buchla259, Lockhart
    void setBuchlaMode(BuchlaMode mode) noexcept;            // Classic (fixed), Custom (user-defined)
    void setBuchlaThresholds(const std::array<float, 5>& thresholds) noexcept;  // Custom mode
    void setBuchlaGains(const std::array<float, 5>& gains) noexcept;            // Custom mode
    void setFoldAmount(float amount) noexcept;               // [0.1, 10.0] intensity
    void setSymmetry(float symmetry) noexcept;               // [-1, +1] even harmonics
    void setMix(float mix) noexcept;                         // [0, 1] dry/wet (0 = bypass)

    [[nodiscard]] WavefolderModel getModel() const noexcept;
    [[nodiscard]] BuchlaMode getBuchlaMode() const noexcept;
    [[nodiscard]] float getFoldAmount() const noexcept;
    [[nodiscard]] float getSymmetry() const noexcept;
    [[nodiscard]] float getMix() const noexcept;
};
```

| Model | Output Bounds | Harmonics | Character |
|-------|---------------|-----------|-----------|
| Simple | Bounded | Dense odd | Guitar distortion, general |
| Serge | [-1, 1] | Sparse FM-like | Serge modular emulation |
| Buchla259 | Bounded | Complex | 5-stage parallel, Buchla style |
| Lockhart | tanh bounded | Even + Odd | Soft saturation, nulls |

| Symmetry | Effect |
|----------|--------|
| 0.0 | Odd harmonics only (30dB+ 2nd harmonic rejection) |
| +/-0.5 | Measurable even harmonics (2nd within 20dB of 3rd) |
| +/-1.0 | Maximum asymmetry (strong even harmonics) |

**Signal Chain:** Input -> [Symmetry DC Offset] -> [Wavefolder (model)] -> [DC Blocker] -> [Mix Blend] -> Output

**Dependencies:** Layer 0 (wavefold_math.h), Layer 1 (wavefolder.h, dc_blocker.h, smoother.h)

---

## TapeSaturator
**Path:** [tape_saturator.h](../../dsp/include/krate/dsp/processors/tape_saturator.h) | **Since:** 0.10.0

Tape saturation with Simple (tanh + pre/de-emphasis) and Hysteresis (Jiles-Atherton magnetic) models.

**Use when:**
- Creating tape delay effects with authentic saturation (TapeDelay, BBDDelay)
- Need tape-style HF compression (pre-emphasis boosts HF before saturation)
- Want magnetic hysteresis memory effects for unique saturation character
- Building lo-fi or vintage tape emulation effects

**Note:** No internal oversampling - compose with Oversampler for anti-aliasing when needed. Model switching uses 10ms crossfade to prevent clicks.

```cpp
enum class TapeModel : uint8_t { Simple, Hysteresis };
enum class HysteresisSolver : uint8_t { RK2, RK4, NR4, NR8 };

class TapeSaturator {
    static constexpr float kMinDriveDb = -24.0f;
    static constexpr float kMaxDriveDb = +24.0f;
    static constexpr float kDefaultSmoothingMs = 5.0f;
    static constexpr float kDCBlockerCutoffHz = 10.0f;
    static constexpr float kPreEmphasisFreqHz = 3000.0f;
    static constexpr float kPreEmphasisGainDb = 9.0f;
    static constexpr float kCrossfadeDurationMs = 10.0f;

    void prepare(double sampleRate, size_t maxBlockSize) noexcept;
    void reset() noexcept;
    void process(float* buffer, size_t numSamples) noexcept;

    void setModel(TapeModel model) noexcept;               // Simple, Hysteresis
    void setSolver(HysteresisSolver solver) noexcept;      // RK2, RK4, NR4, NR8
    void setDrive(float dB) noexcept;                      // [-24, +24] dB input gain
    void setSaturation(float amount) noexcept;             // [0, 1] saturation intensity
    void setBias(float bias) noexcept;                     // [-1, +1] asymmetry
    void setMix(float mix) noexcept;                       // [0, 1] dry/wet (0 = bypass)
    void setJAParams(float a, float alpha, float c,
                     float k, float Ms) noexcept;          // Expert J-A params

    [[nodiscard]] TapeModel getModel() const noexcept;
    [[nodiscard]] HysteresisSolver getSolver() const noexcept;
    [[nodiscard]] float getDrive() const noexcept;
    [[nodiscard]] float getSaturation() const noexcept;
    [[nodiscard]] float getBias() const noexcept;
    [[nodiscard]] float getMix() const noexcept;
    [[nodiscard]] float getJA_a() const noexcept;
    [[nodiscard]] float getJA_alpha() const noexcept;
    [[nodiscard]] float getJA_c() const noexcept;
    [[nodiscard]] float getJA_k() const noexcept;
    [[nodiscard]] float getJA_Ms() const noexcept;
};
```

| Model | CPU Budget | Saturation Type | Character |
|-------|------------|-----------------|-----------|
| Simple | < 0.3% | tanh + emphasis | Classic tape HF compression |
| Hysteresis/RK4 | < 1.5% | Jiles-Atherton | Magnetic memory effects |

| Solver | Speed | Accuracy | Use Case |
|--------|-------|----------|----------|
| RK2 | Fastest | Lower | Live performance |
| RK4 | Balanced | Good | Default, general use |
| NR4 | Slower | Higher | Mixing, mastering |
| NR8 | Slowest | Highest | Critical listening |

| Parameter | Default | Range | Effect |
|-----------|---------|-------|--------|
| drive | 0 dB | [-24, +24] | Input gain before saturation |
| saturation | 0.5 | [0, 1] | Linear (0) to full distortion (1) |
| bias | 0.0 | [-1, +1] | Asymmetry, even harmonics |
| mix | 1.0 | [0, 1] | Dry/wet blend |

**Signal Chain:**
- Simple: Input -> [Drive] -> [Pre-emphasis +9dB @ 3kHz] -> [tanh blend] -> [De-emphasis -9dB @ 3kHz] -> [DC Blocker] -> [Mix]
- Hysteresis: Input -> [Drive + Bias] -> [J-A Hysteresis] -> [DC Blocker] -> [Mix]

**Dependencies:** Layer 0 (db_utils.h, sigmoid.h, crossfade_utils.h), Layer 1 (biquad.h, dc_blocker.h, smoother.h)

---

## FuzzProcessor
**Path:** [fuzz_processor.h](../../dsp/include/krate/dsp/processors/fuzz_processor.h) | **Since:** 0.10.0

Fuzz Face style distortion with Germanium and Silicon transistor types, bias control for "dying battery" effects, and optional octave-up mode.

**Use when:**
- Creating classic fuzz pedal effects (Fuzz Face, Tone Bender emulation)
- Need selectable transistor character (Germanium warm/saggy, Silicon bright/tight)
- Want bias control for gating/dying battery effects
- Building guitar or synth fuzz effects with octave-up capability

**Note:** No internal oversampling - compose with Oversampler for anti-aliasing when needed. Type switching uses 5ms crossfade to prevent clicks.

```cpp
enum class FuzzType : uint8_t { Germanium, Silicon };

class FuzzProcessor {
    static constexpr float kMinVolumeDb = -24.0f;
    static constexpr float kMaxVolumeDb = +24.0f;
    static constexpr float kToneMinHz = 400.0f;
    static constexpr float kToneMaxHz = 8000.0f;

    void prepare(double sampleRate, size_t maxBlockSize) noexcept;
    void reset() noexcept;
    void process(float* buffer, size_t numSamples) noexcept;

    void setFuzzType(FuzzType type) noexcept;      // Germanium, Silicon
    void setFuzz(float amount) noexcept;           // [0, 1] saturation intensity
    void setVolume(float dB) noexcept;             // [-24, +24] dB output
    void setBias(float bias) noexcept;             // [0, 1] 0=dying battery, 1=normal
    void setTone(float tone) noexcept;             // [0, 1] dark to bright (400-8000Hz LP)
    void setOctaveUp(bool enabled) noexcept;       // Self-modulation octave effect

    [[nodiscard]] FuzzType getFuzzType() const noexcept;
    [[nodiscard]] float getFuzz() const noexcept;
    [[nodiscard]] float getVolume() const noexcept;
    [[nodiscard]] float getBias() const noexcept;
    [[nodiscard]] float getTone() const noexcept;
    [[nodiscard]] bool getOctaveUp() const noexcept;
};
```

| FuzzType | Harmonics | Clipping | Character |
|----------|-----------|----------|-----------|
| Germanium | Even + Odd | Soft (tube) | Warm, saggy, vintage |
| Silicon | Odd dominant | Hard (tanh) | Bright, tight, aggressive |

| Parameter | Default | Range | Effect |
|-----------|---------|-------|--------|
| fuzz | 0.5 | [0, 1] | Drive/saturation amount |
| volume | 0 dB | [-24, +24] | Output level |
| bias | 0.7 | [0, 1] | Gating (0=dying battery, 1=normal) |
| tone | 0.5 | [0, 1] | LP filter freq (400-8000Hz) |
| octaveUp | false | bool | Self-modulation for octave-up |

**Signal Chain:** Input -> [Octave-Up (opt)] -> [Drive] -> [Type Saturation + Sag (Ge only)] -> [Bias Gate] -> [DC Blocker] -> [Tone LP] -> [Volume] -> Output

**Dependencies:** Layer 0 (db_utils.h, sigmoid.h, crossfade_utils.h), Layer 1 (biquad.h, dc_blocker.h, smoother.h)

---

## DynamicsProcessor
**Path:** [dynamics_processor.h](../../dsp/include/krate/dsp/processors/dynamics_processor.h) | **Since:** 0.0.12

Compressor/limiter with soft knee, sidechain, lookahead.

```cpp
class DynamicsProcessor {
    void prepare(double sampleRate, size_t maxBlockSize) noexcept;
    void process(float* buffer, size_t numSamples) noexcept;
    void setThreshold(float dB) noexcept;
    void setRatio(float ratio) noexcept;
    void setKneeWidth(float dB) noexcept;
    void setAttackTime(float ms) noexcept;
    void setReleaseTime(float ms) noexcept;
    void setLookahead(float ms) noexcept;
    void setAutoMakeup(bool enabled) noexcept;
    void setSidechainEnabled(bool enabled) noexcept;
    void setSidechainCutoff(float hz) noexcept;
    [[nodiscard]] float getCurrentGainReduction() const noexcept;
    [[nodiscard]] size_t getLatency() const noexcept;
};
```

---

## DuckingProcessor
**Path:** [ducking_processor.h](../../dsp/include/krate/dsp/processors/ducking_processor.h) | **Since:** 0.0.13

Sidechain-triggered gain reduction.

```cpp
class DuckingProcessor {
    void prepare(double sampleRate, size_t maxBlockSize) noexcept;
    [[nodiscard]] float processSample(float main, float sidechain) noexcept;
    void setThreshold(float dB) noexcept;    // -60 to 0
    void setDepth(float dB) noexcept;        // -48 to 0
    void setAttackTime(float ms) noexcept;
    void setReleaseTime(float ms) noexcept;
    void setHoldTime(float ms) noexcept;
    void setRange(float dB) noexcept;        // Max attenuation limit
    [[nodiscard]] float getCurrentGainReduction() const noexcept;
};
```

---

## NoiseGenerator
**Path:** [noise_generator.h](../../dsp/include/krate/dsp/processors/noise_generator.h) | **Since:** 0.0.14

Multi-type noise for analog character.

```cpp
enum class NoiseType : uint8_t { White, Pink, TapeHiss, VinylCrackle, Asperity };

class NoiseGenerator {
    void prepare(float sampleRate, size_t maxBlockSize) noexcept;
    void processMix(const float* input, float* output, size_t numSamples) noexcept;
    void setNoiseLevel(NoiseType type, float dB) noexcept;
    void setNoiseEnabled(NoiseType type, bool enabled) noexcept;
    void setCrackleDensity(float perSecond) noexcept;
    void setSensitivity(float amount) noexcept;  // Signal-dependent noise
};
```

---

## PitchShifter
**Path:** [pitch_shifter.h](../../dsp/include/krate/dsp/processors/pitch_shifter.h) | **Since:** 0.0.15

Phase-vocoder pitch shifting with formant preservation option.

```cpp
class PitchShifter {
    void prepare(double sampleRate, size_t maxBlockSize, size_t fftSize = 2048) noexcept;
    void process(float* buffer, size_t numSamples) noexcept;
    void setPitchShift(float semitones) noexcept;
    void setFormantPreserve(bool enabled) noexcept;
    [[nodiscard]] size_t getLatency() const noexcept;
};
```

### Identity Phase Locking (PhaseVocoderPitchShifter)

**Path:** [pitch_shift_processor.h](../../dsp/include/krate/dsp/processors/pitch_shift_processor.h) | **Since:** 0.17.0 | **Spec:** [061-phase-locking](../061-phase-locking/spec.md)

The `PhaseVocoderPitchShifter` class (the internal engine used by `PitchShifter` in PhaseVocoder mode) implements identity phase locking based on Laroche & Dolson (1999). This algorithm preserves vertical phase coherence (phase relationships between adjacent frequency bins within a single STFT frame), dramatically reducing the "phasiness" artifact inherent in standard phase vocoders. Phase locking is enabled by default.

#### API

```cpp
class PhaseVocoderPitchShifter {
    // ... existing API ...

    // Phase locking control (since 0.17.0)
    void setPhaseLocking(bool enabled) noexcept;          // Toggle phase locking (default: true)
    [[nodiscard]] bool getPhaseLocking() const noexcept;  // Query current state
};
```

- `setPhaseLocking(bool)` -- Enable or disable identity phase locking at runtime. When disabled, behavior is identical to the pre-modification basic phase vocoder (per-bin phase accumulation). Safe to call between process calls; NOT safe to call concurrently with `processFrame()` from another thread.
- `getPhaseLocking()` -- Returns the current phase locking state. Read-only; safe from any thread if no concurrent write is in progress.

#### Algorithm: Identity Phase Locking (Laroche & Dolson, 1999)

The algorithm modifies the synthesis phase computation in `processFrame()` to preserve vertical phase coherence. It operates in three stages per STFT frame:

**Stage A -- Peak Detection** (analysis domain):
Scans `magnitude_[1..numBins-2]` for 3-point local maxima using strict inequality (`magnitude[k] > magnitude[k-1] AND magnitude[k] > magnitude[k+1]`). DC (bin 0) and Nyquist (bin numBins-1) are excluded. Detected peak indices are stored in `peakIndices_[]` (capped at `kMaxPeaks = 512`). Typical count: 20-100 peaks for music signals with a 4096-point FFT.

**Stage B -- Region-of-Influence Assignment** (analysis domain):
Assigns every analysis bin (0 to numBins-1) to its nearest detected peak. Boundaries between regions are placed at midpoints between adjacent peaks: `midpoint = (peak_i + peak_{i+1}) / 2` (integer division, which rounds toward the lower-frequency peak when equidistant). Single-peak case: all bins assigned to that peak. Zero-peaks case: falls back to basic per-bin phase accumulation.

**Stage C -- Region Shifting** (Laroche & Dolson, WASPAA 1999):
Each region moves as a whole, so its bins keep their relative magnitudes and phases -- hence "identity" phase locking. Per peak at bin `p`:

- Rotation: `peakRotation_[i] = wrapPhase(synthPhase_[p] + frequency_[p] * (pitchRatio - 1))`, the phase the frequency shift accumulates per hop. All rotations are computed before any region is written. In the locked path `synthPhase_[k]` holds the rotation of analysis bin `k`, not an output phase.
- Shift: `d` bins (the peak's true frequency times `pitchRatio - 1`), rounded to `sh` whole bins. The region is turned by `peakRotation_[i] + pi * (d - sh)`, which keeps the centre of the frame in phase when `sh` changes, and ADDED at `k + sh`. A bin below 0 Hz lands on its mirror image as its conjugate; bins above Nyquist are dropped.

#### New Member Variables

| Variable | Type | Size | Description |
|----------|------|------|-------------|
| `isPeak_` | `std::array<bool, kMaxBins>` | 4097 B | Per-analysis-bin peak flag |
| `peakIndices_` | `std::array<uint16_t, kMaxPeaks>` | 1024 B | Analysis-domain peak bin indices |
| `numPeaks_` | `std::size_t` | 8 B | Count of detected peaks in current frame |
| `regionPeak_` | `std::array<uint16_t, kMaxBins>` | 8194 B | Region-peak assignment per analysis bin |
| `phaseLockingEnabled_` | `bool` | 1 B | Phase locking toggle (default: enabled) |
| `peakRotation_` | `std::array<float, kMaxPeaksCapacity>` | 8192 B | This frame's rotation per peak |
| `wasLocked_` | `bool` | 1 B | Whether the previous frame shifted regions, for re-init |

**Constants:** `kMaxBins = 4097` (8192/2+1, max supported FFT), `kMaxPeaks = 512`.

**Total memory footprint:** ~13.3 KB per `PhaseVocoderPitchShifter` instance. The `uint16_t` element type for `peakIndices_` and `regionPeak_` (bin indices never exceed 4096) reduces combined array size from ~36 KB (`std::size_t`) to ~9 KB, improving cache behavior for the 4-voice HarmonizerEngine use case.

#### Formant Preservation Compatibility

In the locked path each bin gets `originalEnvelope_[target] / originalEnvelope_[source]` (clamped to 0.01 .. 100) while it is copied. Re-measuring an envelope on the shifted spectrum would fail there: the empty bins between the regions pull the cepstral mean down. Step 3 in `processFrame()` (original over re-measured envelope) serves the basic path only.

#### Toggle Behavior

A frame whose path differs from the previous one (a toggle, or a frame without peaks, which takes the basic path) starts from the phases of the input: rotation 0 in the locked path, `synthPhase_[k] = prevPhase_[k]` in the basic path. A brief single-frame artifact is acceptable.

#### Dependencies

Layer 0 (math_constants.h), Layer 1 (spectral_utils.h `wrapPhase()`, spectral_buffer.h, stft.h), Layer 2 peer (formant_preserver.h -- unchanged)

#### References

- Laroche, J. & Dolson, M. (1999). "Improved phase vocoder time-scale modification of audio." IEEE Trans. Speech Audio Processing, 7(3):323-332.
- Laroche, J. & Dolson, M. (1999). "New phase-vocoder techniques for pitch-shifting, harmonizing and other exotic effects." IEEE WASPAA.

### Transient-Aware Phase Reset (PhaseVocoderPitchShifter)

**Path:** [pitch_shift_processor.h](../../dsp/include/krate/dsp/processors/pitch_shift_processor.h) | **Since:** 0.18.0 | **Spec:** [062-spectral-transient-detector](../062-spectral-transient-detector/spec.md)

The `PhaseVocoderPitchShifter` integrates a `SpectralTransientDetector` (Layer 1) for transient-aware phase reset. When a transient is detected in the magnitude spectrum during `processFrame()`, synthesis phases are reset to match analysis phases (rotation 0 in the locked path, `synthPhase_[k] = prevPhase_[k]` in the basic one), preserving transient sharpness instead of smearing them across STFT frames. Phase reset is disabled by default to maintain backward compatibility.

#### API

```cpp
class PhaseVocoderPitchShifter {
    // ... existing API ...

    // Phase reset control (since 0.18.0)
    void setPhaseReset(bool enabled) noexcept;          // Toggle phase reset (default: false)
    [[nodiscard]] bool getPhaseReset() const noexcept;  // Query current state
};
```

The `PitchShiftProcessor` public API wrapper also exposes these methods:

```cpp
class PitchShiftProcessor {
    // ... existing API ...

    // Phase reset control (since 0.18.0)
    void setPhaseReset(bool enabled) noexcept;          // Delegates to PhaseVocoderPitchShifter
    [[nodiscard]] bool getPhaseReset() const noexcept;
};
```

- `setPhaseReset(bool)` -- Enable or disable transient-aware phase reset at runtime. When enabled, the detector runs on every frame and resets synthesis phases when a transient is detected. Safe to call between process calls; NOT safe to call concurrently with `processFrame()` from another thread.
- `getPhaseReset()` -- Returns the current phase reset state. Read-only; safe from any thread if no concurrent write is in progress.

#### Integration Point in processFrame()

Detection is **Step 1b-reset** in `processFrame()`, after magnitude extraction (Step 1a, formant envelope); the reset follows in **Step 1d**, after phase locking setup (Step 1c), where the path of the frame is known. This placement ensures:

1. The `magnitude_[]` array is already populated for `detect()` input
2. `prevPhase_[k]` already holds the current frame's analysis phase (updated before Step 1a)
3. Phase locking (if enabled) operates on the reset phases, combining both features correctly

```
processFrame() flow:
  Step 1a: Magnitude extraction + formant envelope
  Step 1b-reset: Transient detection
  Step 1c: Phase locking setup (peak detection, region assignment)
  Step 1d: Phase reset (transient, or the path changed)
  Step 2: Synthesis phase computation (basic or phase-locked)
  Step 3: Formant preservation (optional; basic path only)
```

#### New Member Variables

| Variable | Type | Description |
|----------|------|-------------|
| `transientDetector_` | `SpectralTransientDetector` | Layer 1 onset detector instance |
| `phaseResetEnabled_` | `bool` (default: `false`) | Phase reset toggle |

#### Independence from Phase Locking

Phase reset and phase locking are independently toggleable. Both can be enabled simultaneously without interference:

| Phase Reset | Phase Locking | Behavior |
|-------------|---------------|----------|
| OFF | OFF | Basic phase vocoder (per-bin accumulation) |
| OFF | ON | Phase-locked vocoder (Laroche & Dolson) |
| ON | OFF | Phase reset on transients, basic accumulation otherwise |
| ON | ON | Phase reset on transients, phase-locked accumulation otherwise |

#### Lifecycle

- `prepare()`: Calls `transientDetector_.prepare(kFFTSize / 2 + 1)` to allocate the detector's internal buffer
- `reset()`: Calls `transientDetector_.reset()` to clear detection state without reallocation

#### Dependencies

Layer 0 (math_constants.h), Layer 1 (spectral_transient_detector.h, spectral_utils.h, spectral_buffer.h, stft.h), Layer 2 peer (formant_preserver.h -- unchanged)

#### References

- Duxbury, C., Davies, M., & Sandler, M. (2002). "Separation of transient information in musical audio using multiresolution analysis techniques." Proc. DAFx.
- Roebel, A. (2003). "A new approach to transient processing in the phase vocoder." Proc. DAFx.

### Shared-Analysis External Spectrum Injection (PhaseVocoderPitchShifter)

**Path:** [pitch_shift_processor.h](../../dsp/include/krate/dsp/processors/pitch_shift_processor.h) | **Since:** 0.22.0 | **Spec:** [065-shared-analysis-fft-refactor](../065-shared-analysis-fft-refactor/spec.md)

The `PhaseVocoderPitchShifter` supports external analysis spectrum injection via `processWithSharedAnalysis()`. This allows a caller (e.g., `HarmonizerEngine`) that owns a shared forward FFT to inject a pre-computed analysis spectrum, bypassing the per-instance STFT entirely. The instance performs only synthesis (phase rotation, iFFT, OLA reconstruction) using the externally provided spectrum. Output samples are retrieved separately via `pullOutputSamples()`.

This pattern eliminates redundant forward FFT computation in multi-voice scenarios where all voices analyze the identical input signal (e.g., 4-voice harmonizer saves 75% of forward FFT cost).

#### API

```cpp
class PhaseVocoderPitchShifter {
    // ... existing API ...

    // Shared-analysis injection (since 0.22.0)
    void processWithSharedAnalysis(const SpectralBuffer& analysis,
                                   float pitchRatio) noexcept;

    // Unity-pitch passthrough for shared-analysis path (since 0.22.0)
    void synthesizePassthrough(const SpectralBuffer& analysis) noexcept;

    // Output retrieval from OLA buffer (since 0.22.0)
    std::size_t pullOutputSamples(float* output, std::size_t maxSamples) noexcept;
    [[nodiscard]] std::size_t outputSamplesAvailable() const noexcept;
};
```

- `processWithSharedAnalysis(analysis, pitchRatio)` -- Processes one analysis frame using the externally provided spectrum. Calls the internal `processFrame(analysis, synthesisSpectrum_, pitchRatio)` and then `ola_.synthesize(synthesisSpectrum_)`. Exactly one frame is added to the OLA buffer per call (FR-007). Does NOT apply unity-pitch bypass internally (FR-025: the caller is responsible for detecting unity pitch and routing to `synthesizePassthrough()` instead). Validates `analysis.numBins() == kFFTSize / 2 + 1` (2049); on mismatch, debug assert fires, release build silently returns without OLA write. Also returns silently if `prepare()` has not been called.
- `synthesizePassthrough(analysis)` -- For unity-pitch voices in the shared-analysis path: passes the analysis spectrum directly to the OLA synthesizer without phase rotation. Matches the behavior of the standard `process()` path's unity-pitch bypass.
- `pullOutputSamples(output, maxSamples)` -- Copies up to `maxSamples` from the internal OLA buffer into `output`. Returns the number of samples actually written. Returns 0 if OLA is not prepared or no samples are available.
- `outputSamplesAvailable()` -- Returns the number of samples ready in the OLA buffer.

#### processFrame() Refactored Signature

As part of this spec, `processFrame()` was refactored from a one-parameter private method reading/writing internal members to a three-parameter private method:

```cpp
// Before (0.21.0):
void processFrame(float pitchRatio) noexcept;  // read analysisSpectrum_, write synthesisSpectrum_

// After (0.22.0):
void processFrame(const SpectralBuffer& analysis, SpectralBuffer& synthesis,
                  float pitchRatio) noexcept;
```

The `analysis` parameter is a `const SpectralBuffer&` (enforcing read-only access at compile time). The `synthesis` parameter is a `SpectralBuffer&` (output, reset and populated during the call). This design:
- Eliminates ~11 MB/sec of unnecessary memory bandwidth (no spectrum copying)
- Enforces const-correctness: accidental writes to the shared spectrum are compile-time errors
- Keeps the analysis spectrum hot in L1 cache via shared read-only access across voices
- Enables future SIMD-across-voices and parallel voice processing (shared data is immutable)

The existing `process()` method calls `processFrame(analysisSpectrum_, synthesisSpectrum_, pitchRatio)` using internal members, maintaining exact backward compatibility.

#### When to Use This

Use `processWithSharedAnalysis()` when:
- A caller owns the forward FFT and wants to inject a pre-computed analysis spectrum
- Multiple instances need to analyze the identical input (shared FFT eliminates redundant computation)
- Frame-level timing is managed by the caller's STFT (not by the per-instance input buffering)

Do NOT use when:
- The instance processes a unique input signal (use the standard `process()` method)
- The caller does not own an STFT instance with matching FFT size and hop size

#### Usage Example

```cpp
// Caller owns the shared STFT and analysis spectrum
STFT sharedStft;
SpectralBuffer sharedSpectrum;
sharedStft.prepare(4096, 1024, WindowType::Hann);
sharedSpectrum.prepare(4096);

// Multiple PhaseVocoderPitchShifter instances (e.g., 4 harmony voices)
std::array<PhaseVocoderPitchShifter, 4> voices;
for (auto& v : voices) v.prepare(44100.0, 256);

// In process():
sharedStft.pushSamples(input, numSamples);
while (sharedStft.canAnalyze()) {
    sharedStft.analyze(sharedSpectrum);  // Forward FFT once

    for (int i = 0; i < 4; ++i) {
        float ratio = semitonesToRatio(voiceSemitones[i]);
        if (std::abs(ratio - 1.0f) < 0.0001f) {
            voices[i].synthesizePassthrough(sharedSpectrum);
        } else {
            voices[i].processWithSharedAnalysis(sharedSpectrum, ratio);
        }
    }
}

// Pull output from each voice's OLA buffer
for (int i = 0; i < 4; ++i) {
    std::size_t available = voices[i].outputSamplesAvailable();
    std::size_t toPull = std::min(numSamples, available);
    if (toPull > 0) {
        voices[i].pullOutputSamples(voiceOutput.data(), toPull);
    }
}
```

#### Degenerate Conditions

| Condition | Behavior |
|-----------|----------|
| `prepare()` not called | Silent no-op; no frame pushed to OLA |
| `analysis.numBins()` mismatch | Debug assert; release silent no-op |
| Unity pitch ratio (1.0) | NOT auto-bypassed; caller must route to `synthesizePassthrough()` |
| OLA priming period (before first complete frame) | `pullOutputSamples()` returns 0; caller zero-fills output |

#### Spectrum Lifetime Contract (FR-024)

Voices SHALL NOT retain references, pointers, or copies of the analysis spectrum outside of a `processFrame()` call. The analysis spectrum is valid only for the duration of the current frame processing call. No per-voice member variable stores a pointer or reference to the externally provided `SpectralBuffer`.

#### Dependencies

Layer 0 (math_constants.h), Layer 1 (spectral_utils.h `wrapPhase()`, spectral_buffer.h, stft.h, overlap_add), Layer 2 peer (formant_preserver.h, spectral_transient_detector.h -- both unchanged)

#### References

- Laroche, J. & Dolson, M. (1999). "New phase-vocoder techniques for pitch-shifting, harmonizing and other exotic effects." IEEE WASPAA. Describes shared-analysis harmonizer architecture.
- Smith, J.O. (CCRMA). "Constant-Overlap-Add (COLA) Constraint." Spectral Audio Signal Processing. COLA condition requiring per-voice OLA buffers.

### Shared-Analysis Delegation (PitchShiftProcessor)

**Path:** [pitch_shift_processor.h](../../dsp/include/krate/dsp/processors/pitch_shift_processor.h) | **Since:** 0.22.0 | **Spec:** [065-shared-analysis-fft-refactor](../065-shared-analysis-fft-refactor/spec.md)

The `PitchShiftProcessor` public API (pImpl wrapper around mode-specific pitch shifters) exposes shared-analysis delegation methods and compile-time FFT/hop size accessors. These methods delegate to the internal `PhaseVocoderPitchShifter` when in PhaseVocoder mode and are documented no-ops in all other modes.

#### API

```cpp
class PitchShiftProcessor {
    // ... existing API ...

    // Shared-analysis delegation (since 0.22.0)
    void processWithSharedAnalysis(const SpectralBuffer& analysis,
                                   float pitchRatio) noexcept;
    void synthesizePassthrough(const SpectralBuffer& analysis) noexcept;
    std::size_t pullSharedAnalysisOutput(float* output,
                                         std::size_t maxSamples) noexcept;
    [[nodiscard]] std::size_t sharedAnalysisSamplesAvailable() const noexcept;

    // FFT/hop size accessors (since 0.22.0)
    [[nodiscard]] static constexpr std::size_t getPhaseVocoderFFTSize() noexcept;  // returns 4096
    [[nodiscard]] static constexpr std::size_t getPhaseVocoderHopSize() noexcept;  // returns 1024
};
```

- `processWithSharedAnalysis(analysis, pitchRatio)` -- In PhaseVocoder mode: delegates to `PhaseVocoderPitchShifter::processWithSharedAnalysis()`. In Simple, Granular, or PitchSync modes: no-op (FR-009a). The no-op is observable through `pullSharedAnalysisOutput()` returning 0.
- `synthesizePassthrough(analysis)` -- In PhaseVocoder mode: delegates to `PhaseVocoderPitchShifter::synthesizePassthrough()`. In other modes: no-op.
- `pullSharedAnalysisOutput(output, maxSamples)` -- In PhaseVocoder mode: delegates to `PhaseVocoderPitchShifter::pullOutputSamples()`. In other modes: returns 0, output untouched.
- `sharedAnalysisSamplesAvailable()` -- In PhaseVocoder mode: delegates to `PhaseVocoderPitchShifter::outputSamplesAvailable()`. In other modes: returns 0.
- `getPhaseVocoderFFTSize()` -- Returns `PhaseVocoderPitchShifter::kFFTSize` (4096). Compile-time constant.
- `getPhaseVocoderHopSize()` -- Returns `PhaseVocoderPitchShifter::kHopSize` (1024). Compile-time constant.

Compile-time static assertions verify that these accessors match the underlying constants.

#### FR-009a No-Op Contract

When `processWithSharedAnalysis()` is called in any mode other than PhaseVocoder, the method returns immediately without invoking any DSP processing and without pushing a frame to the OLA buffer. The method has no output buffer parameter; the no-op is observable through `pullSharedAnalysisOutput()` returning 0 samples. This makes the no-op deterministically testable.

#### When to Use This

Use the `PitchShiftProcessor` shared-analysis methods when:
- You are `HarmonizerEngine` (or similar Layer 3 system) orchestrating multi-voice pitch shifting with a shared forward FFT
- You need mode-agnostic delegation: the shared-analysis call is safe in any mode (no-op for non-PhaseVocoder)

Use `getPhaseVocoderFFTSize()` and `getPhaseVocoderHopSize()` to configure a shared STFT instance with matching parameters.

---

## Diffuser
**Path:** [diffuser.h](../../dsp/include/krate/dsp/processors/diffuser.h) | **Since:** 0.0.16

Multi-stage allpass network for reverb density.

```cpp
class Diffuser {
    void prepare(double sampleRate) noexcept;
    [[nodiscard]] float process(float input) noexcept;
    void setDiffusion(float amount) noexcept;  // 0-1
    void setDecay(float time) noexcept;
};
```

---

## WowFlutter
**Path:** [wow_flutter.h](../../dsp/include/krate/dsp/processors/wow_flutter.h) | **Since:** 0.0.23

Tape transport modulation effects.

```cpp
class WowFlutter {
    void prepare(double sampleRate, size_t maxBlockSize) noexcept;
    void process(float* buffer, size_t numSamples) noexcept;
    void setWowDepth(float cents) noexcept;      // 0-50
    void setFlutterDepth(float cents) noexcept;  // 0-20
    void setWowRate(float hz) noexcept;          // 0.3-2
    void setFlutterRate(float hz) noexcept;      // 3-10
};
```

---

## TiltEQ
**Path:** [tilt_eq.h](../../dsp/include/krate/dsp/processors/tilt_eq.h) | **Since:** 0.0.40

Single-knob tonal shaping (bass/treble tilt).

```cpp
class TiltEQ {
    void prepare(double sampleRate) noexcept;
    void process(float* left, float* right, size_t numSamples) noexcept;
    void setTilt(float amount) noexcept;           // -1 (dark) to +1 (bright)
    void setCenterFrequency(float hz) noexcept;    // Pivot point
};
```

---

## BitcrusherProcessor
**Path:** [bitcrusher_processor.h](../../dsp/include/krate/dsp/processors/bitcrusher_processor.h) | **Since:** 0.10.0

Bitcrusher effect composing bit depth reduction, sample rate decimation, gain staging, dither gating, and configurable processing order.

**Use when:**
- Creating lo-fi effects with bit depth reduction and sample rate decimation
- Need drive/makeup gain staging for creative control
- Want dither with automatic gating to prevent noise during silence
- Building retro game audio or vintage digital emulation effects

**Note:** Bit depth and sample rate factor changes are immediate (no smoothing). Gain and mix parameters use 5ms smoothing for click-free automation.

```cpp
enum class ProcessingOrder : uint8_t { BitCrushFirst, SampleReduceFirst };

class BitcrusherProcessor {
    static constexpr float kMinBitDepth = 4.0f;
    static constexpr float kMaxBitDepth = 16.0f;
    static constexpr float kMinReductionFactor = 1.0f;
    static constexpr float kMaxReductionFactor = 8.0f;
    static constexpr float kMinGainDb = -24.0f;
    static constexpr float kMaxGainDb = +24.0f;
    static constexpr float kDefaultSmoothingMs = 5.0f;
    static constexpr float kDCBlockerCutoffHz = 10.0f;
    static constexpr float kDitherGateThresholdDb = -60.0f;

    void prepare(double sampleRate, size_t maxBlockSize) noexcept;
    void reset() noexcept;
    void process(float* buffer, size_t numSamples) noexcept;

    void setBitDepth(float bits) noexcept;                  // [4, 16] bits
    void setReductionFactor(float factor) noexcept;         // [1, 8] sample rate factor
    void setDitherAmount(float amount) noexcept;            // [0, 1] TPDF dither
    void setPreGain(float dB) noexcept;                     // [-24, +24] dB drive
    void setPostGain(float dB) noexcept;                    // [-24, +24] dB makeup
    void setMix(float mix) noexcept;                        // [0, 1] dry/wet
    void setProcessingOrder(ProcessingOrder order) noexcept;
    void setDitherGateEnabled(bool enabled) noexcept;

    [[nodiscard]] float getBitDepth() const noexcept;
    [[nodiscard]] float getReductionFactor() const noexcept;
    [[nodiscard]] float getDitherAmount() const noexcept;
    [[nodiscard]] float getPreGain() const noexcept;
    [[nodiscard]] float getPostGain() const noexcept;
    [[nodiscard]] float getMix() const noexcept;
    [[nodiscard]] ProcessingOrder getProcessingOrder() const noexcept;
    [[nodiscard]] bool isDitherGateEnabled() const noexcept;
    [[nodiscard]] constexpr size_t getLatency() const noexcept;  // Always 0
};
```

| Parameter | Default | Range | Smoothed | Effect |
|-----------|---------|-------|----------|--------|
| bitDepth | 16 | [4, 16] | No | Quantization levels (2^N) |
| reductionFactor | 1 | [1, 8] | No | Sample rate decimation |
| ditherAmount | 0 | [0, 1] | No | TPDF dither intensity |
| preGain | 0 dB | [-24, +24] | Yes (5ms) | Drive before crushing |
| postGain | 0 dB | [-24, +24] | Yes (5ms) | Makeup after crushing |
| mix | 1.0 | [0, 1] | Yes (5ms) | Dry/wet blend |
| processingOrder | BitCrushFirst | enum | No | Effect chain order |
| ditherGateEnabled | true | bool | No | Gate dither during silence |

**Signal Chain (BitCrushFirst):** Input -> [Store Dry] -> [Pre-Gain] -> [BitCrusher + Dither Gate] -> [SampleRateReducer] -> [Post-Gain] -> [DC Blocker] -> [Mix Blend] -> Output

**Signal Chain (SampleReduceFirst):** Input -> [Store Dry] -> [Pre-Gain] -> [SampleRateReducer] -> [BitCrusher + Dither Gate] -> [Post-Gain] -> [DC Blocker] -> [Mix Blend] -> Output

**Dependencies:** Layer 0 (db_utils.h), Layer 1 (bit_crusher.h, sample_rate_reducer.h, dc_blocker.h, smoother.h), Layer 2 peer (envelope_follower.h)

---

## CrossoverFilter
**Path:** [crossover_filter.h](../../dsp/include/krate/dsp/processors/crossover_filter.h) | **Since:** 0.12.0

Linkwitz-Riley crossover filters for phase-coherent multiband signal splitting. Outputs sum to perfectly flat frequency response.

**Use when:**
- Building multiband compressors, limiters, or dynamics processors
- Creating multiband saturation, distortion, or waveshaping effects
- Need bass management systems with sub/low/mid/high separation
- Want frequency-specific processing (e.g., high-frequency de-essing, low-frequency tightening)
- Implementing mastering-grade multiband processors

**Features:**
- Phase-coherent: LR4 low + high sum to an allpass (flat magnitude); `MultibandCrossover` bands sum flat within 0.1 dB with allpass compensation on
- LR4 characteristic: -6dB at crossover frequency, 24dB/octave slopes
- Click-free automation: configurable smoothing (default 5ms)
- Tracking modes: Efficient (0.1Hz hysteresis) or HighAccuracy (per-sample coefficient updates)
- Double precision: LR4 stages and compensation allpasses run as double TDF2 sections (`detail::BiquadSectionD`)
- `CrossoverLR4` setters are atomic; `MultibandCrossover` setters are plain (call them on the audio thread)

```cpp
enum class TrackingMode : uint8_t { Efficient, HighAccuracy };

struct CrossoverLR4Outputs { float low, high; };

class CrossoverLR4 {
    static constexpr float kMinFrequency = 20.0f;
    static constexpr float kMaxFrequencyRatio = 0.45f;
    static constexpr float kDefaultSmoothingMs = 5.0f;
    static constexpr float kDefaultFrequency = 1000.0f;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    [[nodiscard]] CrossoverLR4Outputs process(float input) noexcept;
    void processBlock(const float* input, float* low, float* high, size_t numSamples) noexcept;

    void setCrossoverFrequency(float hz) noexcept;  // [20, sampleRate*0.45]
    void setSmoothingTime(float ms) noexcept;       // Default 5ms
    void setTrackingMode(TrackingMode mode) noexcept;

    [[nodiscard]] float getCrossoverFrequency() const noexcept;  // target
    [[nodiscard]] float getCurrentFrequency() const noexcept;    // what the coefficients use (lags while gliding)
    [[nodiscard]] float getSmoothingTime() const noexcept;
    [[nodiscard]] TrackingMode getTrackingMode() const noexcept;
    [[nodiscard]] bool isPrepared() const noexcept;
};

// N-band split: MaxBands - 1 cascaded CrossoverLR4, runtime band count 1..MaxBands,
// optional D'Appolito allpass compensation (band k: AP(f_{k+1}) .. AP(f_{n-2}), Q exactly
// 1/sqrt(2), double precision, following each LR4's current frequency while it glides).
template <int MaxBands> class MultibandCrossover {
    void prepare(double sampleRate) noexcept;   // set-then-snap: no glide; keeps frequencies; clears state
    void reset() noexcept;
    void setActiveBands(int n) noexcept;        // 1..MaxBands; joining LR4s / allpasses start clean
    void setCrossoverFrequency(int i, float hz) noexcept;  // stored for every index; no order clamp
    [[nodiscard]] float getCrossoverFrequency(int i) const noexcept;
    void setAllpassCompensation(bool on) noexcept;          // default off
    void setSmoothingTime(float ms) noexcept;
    void process(float x, std::array<float, MaxBands>& bands) noexcept;
    [[nodiscard]] float processDryCompensation(float x) noexcept;  // AP(f0) .. AP(f_{n-2}); call after process()
};
```

Callers keep the crossover frequencies ascending (there is no order-dependent clamp); each is clamped to
[20 Hz, 0.45 * sampleRate] where it is applied. Users: `FractalDistortion` (Multiband, `MultibandCrossover<4>`,
compensation on) and Disrumpo's `CrossoverNetwork` (band policy over one `MultibandCrossover<4>`).
`Crossover3Way` / `Crossover4Way` were replaced by `MultibandCrossover` (crossover dedup, 2026-11-09).

| Class | Bands | Typical Use Case |
|-------|-------|------------------|
| CrossoverLR4 | 2 (Low/High) | Simple 2-way split (e.g. Profundum's BassStereoField side channel) |
| MultibandCrossover<N> | 1..N at runtime | Multiband processing with flat band sum and dry-path alignment |

| TrackingMode | Coefficient Updates | CPU Usage | Use Case |
|--------------|---------------------|-----------|----------|
| Efficient | When freq changes >= 0.1Hz | Lower | Most applications |
| HighAccuracy | Every sample during smoothing | Higher | Critical automation |

**Usage Example (2-way):**
```cpp
CrossoverLR4 crossover;
crossover.prepare(44100.0);
crossover.setCrossoverFrequency(1000.0f);

// In audio callback
auto [low, high] = crossover.process(inputSample);
// Process bands independently, then sum for flat output
float output = processedLow + processedHigh;
```

**Usage Example (3 bands, compensated):**
```cpp
MultibandCrossover<3> crossover;
crossover.setCrossoverFrequency(0, 300.0f);   // before prepare: prepare snaps there
crossover.setCrossoverFrequency(1, 3000.0f);
crossover.setAllpassCompensation(true);
crossover.prepare(44100.0);

// In audio callback, per sample
std::array<float, 3> bands{};
crossover.process(input, bands);
// Apply different processing to each band, then sum (flat within 0.1 dB when untouched)
```

**Topology (LR4 2-way):**
```
Input --> [Butterworth LP Q=0.7071] --> [Butterworth LP Q=0.7071] --> Low (-6dB @ crossover)
      \
       -> [Butterworth HP Q=0.7071] --> [Butterworth HP Q=0.7071] --> High (-6dB @ crossover)

Low + High = Flat (0dB across spectrum)
```

**Dependencies:** Layer 1 (biquad.h, smoother.h)

---

## FrequencyShifter
**Path:** [frequency_shifter.h](../../dsp/include/krate/dsp/processors/frequency_shifter.h) | **Since:** 0.13.0

Frequency shifter using Hilbert transform for single-sideband modulation. Shifts all frequencies by a constant Hz amount (not pitch shifting), creating inharmonic, metallic effects. Based on the Bode frequency shifter principle.

**Use when:**
- Creating inharmonic, metallic, bell-like textures
- Building Shepard tone / barber pole effects (with feedback)
- Need stereo widening with complementary frequency content
- Creating ring modulation effects (Both mode)
- Want animated modulation with LFO-controlled shift

**Unlike pitch shifting**, frequency shifting adds/subtracts a fixed Hz value:
- Pitch shift: 200Hz -> 400Hz, 400Hz -> 800Hz (preserves harmonics)
- Freq shift +100Hz: 200Hz -> 300Hz, 400Hz -> 500Hz (destroys harmonic relationship)

**Features:**
- Three direction modes: Up (upper sideband), Down (lower), Both (ring mod)
- LFO modulation of shift amount with configurable rate and depth
- Feedback path with tanh saturation for spiraling Shepard-tone effects
- Stereo mode: L=+shift, R=-shift for width
- Click-free parameter smoothing
- Quadrature oscillator with periodic renormalization (every 1024 samples)

```cpp
enum class ShiftDirection : uint8_t { Up, Down, Both };

class FrequencyShifter {
    static constexpr float kMaxShiftHz = 5000.0f;
    static constexpr float kMaxModDepthHz = 500.0f;
    static constexpr float kMaxFeedback = 0.99f;
    static constexpr float kMinModRate = 0.01f;
    static constexpr float kMaxModRate = 20.0f;
    static constexpr int kRenormInterval = 1024;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    [[nodiscard]] bool isPrepared() const noexcept;

    void setShiftAmount(float hz) noexcept;         // [-5000, +5000] Hz
    void setDirection(ShiftDirection dir) noexcept;
    void setModRate(float hz) noexcept;             // [0.01, 20] Hz
    void setModDepth(float hz) noexcept;            // [0, 500] Hz
    void setFeedback(float amount) noexcept;        // [0.0, 0.99]
    void setMix(float dryWet) noexcept;             // [0.0, 1.0]

    [[nodiscard]] float process(float input) noexcept;
    void processStereo(float& left, float& right) noexcept;

    [[nodiscard]] float getShiftAmount() const noexcept;
    [[nodiscard]] ShiftDirection getDirection() const noexcept;
    [[nodiscard]] float getModRate() const noexcept;
    [[nodiscard]] float getModDepth() const noexcept;
    [[nodiscard]] float getFeedback() const noexcept;
    [[nodiscard]] float getMix() const noexcept;
};
```

**SSB Formulas (I = in-phase, Q = quadrature from Hilbert, w = carrier freq):**
- Up: `output = I*cos(wt) - Q*sin(wt)` (upper sideband)
- Down: `output = I*cos(wt) + Q*sin(wt)` (lower sideband)
- Both: `output = I*cos(wt)` (ring modulation, Q terms cancel)

**Usage Example (Basic Frequency Shift):**
```cpp
FrequencyShifter shifter;
shifter.prepare(44100.0);
shifter.setShiftAmount(100.0f);        // +100Hz shift
shifter.setDirection(ShiftDirection::Up);
shifter.setFeedback(0.0f);
shifter.setMix(1.0f);

for (size_t i = 0; i < numSamples; ++i) {
    output[i] = shifter.process(input[i]);
}
```

**Usage Example (Shepard Tone / Spiraling Effect):**
```cpp
FrequencyShifter shifter;
shifter.prepare(44100.0);
shifter.setShiftAmount(50.0f);         // Small shift for slow spiral
shifter.setDirection(ShiftDirection::Up);
shifter.setFeedback(0.7f);             // High feedback for spiraling
shifter.setMix(1.0f);
```

**Usage Example (Stereo Widening):**
```cpp
FrequencyShifter shifter;
shifter.prepare(44100.0);
shifter.setShiftAmount(5.0f);          // Subtle shift for width
shifter.setDirection(ShiftDirection::Up);
shifter.setFeedback(0.0f);
shifter.setMix(0.5f);                  // Blend with dry

// Process stereo: L=+5Hz, R=-5Hz
for (size_t i = 0; i < numSamples; ++i) {
    shifter.processStereo(left[i], right[i]);
}
```

**Usage Example (LFO Modulated Shift):**
```cpp
shifter.setShiftAmount(50.0f);         // Base shift
shifter.setModRate(0.5f);              // 0.5Hz LFO
shifter.setModDepth(30.0f);            // +/-30Hz variation
// Effective shift oscillates between 20Hz and 80Hz
```

**Gotchas:**
- 5-sample latency from Hilbert transform (not compensated)
- Aliasing at extreme shifts (>Nyquist/2) - documented limitation, no oversampling
- Feedback >99% is clamped to prevent infinite sustain
- NaN/Inf input resets state and returns 0.0f
- prepare() is NOT real-time safe (LFO allocates wavetables)

**Dependencies:** Layer 0 (math_constants.h, db_utils.h), Layer 1 (hilbert_transform.h, lfo.h, smoother.h)

---

## FormantFilter
**Path:** [formant_filter.h](../../dsp/include/krate/dsp/processors/formant_filter.h) | **Since:** 0.13.0

Vocal formant filtering using 3 parallel bandpass filters (F1, F2, F3) for creating "talking" effects on non-vocal audio sources.

**Use when:**
- Creating vocal/talking wah effects on synths, guitars, or pads
- Need discrete vowel selection (A, E, I, O, U) for distinct vocal characters
- Want smooth vowel morphing for animated "talking" effects
- Building formant synthesizers or vocoders
- Need pitch-independent formant shift for voice character adjustment

**Features:**
- 5 discrete vowels using formant data from Csound (bass male voice)
- Continuous vowel morphing (0-4 position, interpolates between adjacent vowels)
- Formant frequency shift (+/-24 semitones) for pitch-independent character changes
- Gender parameter (-1 male to +1 female) for quick character adjustment
- Click-free automation with configurable smoothing (default 5ms)
- Parallel bandpass topology preserves natural formant characteristics

```cpp
class FormantFilter {
    static constexpr int kNumFormants = 3;
    static constexpr float kMinFrequency = 20.0f;
    static constexpr float kMaxFrequencyRatio = 0.45f;
    static constexpr float kMinQ = 0.5f;
    static constexpr float kMaxQ = 20.0f;
    static constexpr float kMinShift = -24.0f;
    static constexpr float kMaxShift = 24.0f;
    static constexpr float kMinGender = -1.0f;
    static constexpr float kMaxGender = 1.0f;
    static constexpr float kDefaultSmoothingMs = 5.0f;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    [[nodiscard]] float process(float input) noexcept;
    void processBlock(float* buffer, size_t numSamples) noexcept;

    void setVowel(Vowel vowel) noexcept;              // Discrete: A, E, I, O, U
    void setVowelMorph(float position) noexcept;       // Continuous: 0-4
    void setFormantShift(float semitones) noexcept;    // [-24, +24] semitones
    void setGender(float amount) noexcept;             // [-1, +1] male/female
    void setSmoothingTime(float ms) noexcept;          // Default 5ms

    [[nodiscard]] Vowel getVowel() const noexcept;
    [[nodiscard]] float getVowelMorph() const noexcept;
    [[nodiscard]] float getFormantShift() const noexcept;
    [[nodiscard]] float getGender() const noexcept;
    [[nodiscard]] float getSmoothingTime() const noexcept;
    [[nodiscard]] bool isInMorphMode() const noexcept;
    [[nodiscard]] bool isPrepared() const noexcept;
};
```

| Vowel | F1 (Hz) | F2 (Hz) | F3 (Hz) | Character |
|-------|---------|---------|---------|-----------|
| A | 600 | 1040 | 2250 | Open, "ah" as in father |
| E | 400 | 1620 | 2400 | Mid, "eh" as in bed |
| I | 250 | 1750 | 2600 | Close, "ee" as in see |
| O | 400 | 750 | 2400 | Back rounded, "oh" as in go |
| U | 350 | 600 | 2400 | Close back, "oo" as in boot |

| Parameter | Default | Range | Effect |
|-----------|---------|-------|--------|
| vowel | A | enum | Discrete vowel selection |
| vowelMorph | 0.0 | [0, 4] | Continuous position (0=A, 1=E, 2=I, 3=O, 4=U) |
| formantShift | 0 | [-24, +24] | Semitone shift (pow(2, semitones/12)) |
| gender | 0.0 | [-1, +1] | Scale factor (pow(2, gender*0.25)) |
| smoothingTime | 5ms | [0.1, 1000] | Parameter transition time |

**Usage Example (Basic vowel selection):**
```cpp
FormantFilter filter;
filter.prepare(44100.0);
filter.setVowel(Vowel::A);

// In audio callback
for (size_t i = 0; i < numSamples; ++i) {
    output[i] = filter.process(input[i]);
}
```

**Usage Example (Animated talking wah):**
```cpp
FormantFilter filter;
filter.prepare(44100.0);

// Modulate morph position with LFO for talking effect
float lfoPhase = 0.0f;
for (size_t i = 0; i < numSamples; ++i) {
    float morphPos = 2.0f + 2.0f * std::sin(lfoPhase);  // Sweep 0-4
    filter.setVowelMorph(morphPos);
    output[i] = filter.process(input[i]);
    lfoPhase += 2.0f * kPi * 0.5f / sampleRate;  // 0.5 Hz LFO
}
```

**Usage Example (Gender adjustment):**
```cpp
FormantFilter filter;
filter.prepare(44100.0);
filter.setVowel(Vowel::A);
filter.setGender(1.0f);   // Female character (+19% formant shift)
// or
filter.setGender(-1.0f);  // Male character (-17% formant shift)
```

**Topology:**
```
                 +-----------------+
                 | Bandpass F1     |
Input -------+-->| (600Hz, Q=10)   |---+
             |   +-----------------+   |
             |                         |
             |   +-----------------+   |
             +-->| Bandpass F2     |---+--> Sum --> Output
             |   | (1040Hz, Q=15)  |   |
             |   +-----------------+   |
             |                         |
             |   +-----------------+   |
             +-->| Bandpass F3     |---+
                 | (2250Hz, Q=20)  |
                 +-----------------+
```

**Dependencies:** Layer 0 (filter_tables.h), Layer 1 (biquad.h, smoother.h)

---

## FormantDistortion
**Path:** [formant_distortion.h](../../dsp/include/krate/dsp/processors/formant_distortion.h) | **Since:** 0.14.0

Composite processor combining vocal-tract resonances with waveshaping saturation for "talking distortion" effects.

**Use when:**
- Creating vocal-style distortion with distinct vowel character
- Need dynamic formant effects that respond to playing dynamics
- Building expressive saturation with "talking" quality
- Want to combine formant filtering with selectable distortion types
- Creating alien or robot-voice textures with formant shifting

**Features:**
- Vowel selection (A, E, I, O, U) with discrete and blend modes
- Continuous vowel morphing (0-4 position) for animated "talking" effects
- Formant shifting (+/-24 semitones) for character adjustment
- 9 distortion types: Tanh, Atan, Cubic, Quintic, ReciprocalSqrt, Erf, HardClip, Diode, Tube
- Envelope-controlled formant modulation for dynamic response
- DC blocking after asymmetric distortion
- Dry/wet mix control

```cpp
class FormantDistortion {
    static constexpr float kMinDrive = 0.5f;
    static constexpr float kMaxDrive = 20.0f;
    static constexpr float kMinShift = -24.0f;
    static constexpr float kMaxShift = 24.0f;
    static constexpr float kMinEnvModRange = 0.0f;
    static constexpr float kMaxEnvModRange = 24.0f;
    static constexpr float kDefaultEnvModRange = 12.0f;
    static constexpr float kDefaultSmoothingMs = 5.0f;

    void prepare(double sampleRate, size_t maxBlockSize) noexcept;
    void reset() noexcept;
    [[nodiscard]] float process(float sample) noexcept;
    void process(float* buffer, size_t numSamples) noexcept;

    // Vowel selection
    void setVowel(Vowel vowel) noexcept;           // Discrete: A, E, I, O, U
    void setVowelBlend(float blend) noexcept;      // Continuous: [0, 4]

    // Formant modification
    void setFormantShift(float semitones) noexcept; // [-24, +24] semitones

    // Distortion
    void setDistortionType(WaveshapeType type) noexcept;
    void setDrive(float drive) noexcept;           // [0.5, 20.0]

    // Envelope following
    void setEnvelopeFollowAmount(float amount) noexcept;  // [0, 1]
    void setEnvelopeModRange(float semitones) noexcept;   // [0, 24]
    void setEnvelopeAttack(float ms) noexcept;
    void setEnvelopeRelease(float ms) noexcept;

    // Smoothing and mix
    void setSmoothingTime(float ms) noexcept;
    void setMix(float mix) noexcept;               // [0, 1]

    // Getters
    [[nodiscard]] Vowel getVowel() const noexcept;
    [[nodiscard]] float getVowelBlend() const noexcept;
    [[nodiscard]] float getFormantShift() const noexcept;
    [[nodiscard]] WaveshapeType getDistortionType() const noexcept;
    [[nodiscard]] float getDrive() const noexcept;
    [[nodiscard]] float getEnvelopeFollowAmount() const noexcept;
    [[nodiscard]] float getEnvelopeModRange() const noexcept;
    [[nodiscard]] float getSmoothingTime() const noexcept;
    [[nodiscard]] float getMix() const noexcept;
};
```

**Signal Flow:**
```
                     +----------------+
                     | EnvelopeFollow |<--- Raw Input (tracking)
                     +--------+-------+
                              |
                              v
Input ---> FormantFilter <----+-----> Waveshaper ---> DCBlocker --+---> Output
           (vowel shape)     (shift)  (saturation)    (cleanup)   |
                                                                  v
                                                              Mix Stage
                                                                  ^
                                                                  |
Input ------------------------------------------------------> Dry Signal
```

| Parameter | Default | Range | Effect |
|-----------|---------|-------|--------|
| vowel | A | enum | Discrete vowel selection |
| vowelBlend | 0.0 | [0, 4] | Continuous position (0=A, 1=E, 2=I, 3=O, 4=U) |
| formantShift | 0 | [-24, +24] | Semitone shift applied to formants |
| drive | 1.0 | [0.5, 20] | Waveshaper drive multiplier |
| distortionType | Tanh | enum | Waveshaping algorithm |
| envelopeFollowAmount | 0.0 | [0, 1] | Envelope modulation depth |
| envelopeModRange | 12.0 | [0, 24] | Max envelope-driven shift (semitones) |
| mix | 1.0 | [0, 1] | Dry/wet blend |

**Envelope Modulation Formula:**
```
finalShift = staticShift + (envelope * modRange * amount)
```
Where envelope is [0, 1], modRange is semitones, and amount is [0, 1].

**Usage Example (Basic vowel distortion):**
```cpp
FormantDistortion fx;
fx.prepare(44100.0, 512);
fx.setVowel(Vowel::A);
fx.setDrive(3.0f);
fx.setDistortionType(WaveshapeType::Tanh);

// In audio callback
fx.process(buffer, numSamples);
```

**Usage Example (Dynamic wah-like effect):**
```cpp
FormantDistortion fx;
fx.prepare(44100.0, 512);
fx.setVowel(Vowel::A);
fx.setFormantShift(-6.0f);
fx.setEnvelopeFollowAmount(1.0f);
fx.setEnvelopeModRange(18.0f);
fx.setEnvelopeAttack(5.0f);
fx.setEnvelopeRelease(50.0f);

// Playing dynamics control formant sweep
fx.process(buffer, numSamples);
```

**Usage Example (Talking lead synth):**
```cpp
FormantDistortion fx;
fx.prepare(44100.0, 512);
fx.setDistortionType(WaveshapeType::Tube);
fx.setDrive(3.0f);
fx.setEnvelopeFollowAmount(0.5f);

// Automate vowelBlend from 0 to 4 for "aeiou" effect
for (size_t i = 0; i < numSamples; ++i) {
    fx.setVowelBlend(lfoValue);  // LFO sweeps 0-4
    output[i] = fx.process(input[i]);
}
```

**Gotchas:**
- setVowel() activates discrete mode, setVowelBlend() activates blend mode
- Both vowel values are stored independently; mode determines which is used
- Envelope tracks raw input (before any processing) for consistent response
- DC blocker removes offset from asymmetric distortion (Tube, Diode)
- reset() snaps mix smoother to target for immediate parameter response

**Performance:** < 0.5% CPU at 44.1kHz (Layer 2 processor budget)

**Dependencies:** Layer 0 (filter_tables.h), Layer 1 (waveshaper.h, dc_blocker.h, smoother.h), Layer 2 (formant_filter.h, envelope_follower.h)

---

## EnvelopeFilter
**Path:** [envelope_filter.h](../../dsp/include/krate/dsp/processors/envelope_filter.h) | **Since:** 0.13.0

Envelope-controlled filter (auto-wah) combining EnvelopeFollower with SVF for touch-sensitive filter effects.

**Use when:**
- Creating classic auto-wah effects for guitar or synth
- Need touch-sensitive filter sweeps that respond to playing dynamics
- Want multiple filter types (lowpass, bandpass, highpass) with envelope control
- Building funk-style touch wah or bass filter effects
- Need inverse wah (Down direction) for unique tonal effects

**Features:**
- Three filter types: Lowpass, Bandpass, Highpass (12dB/oct SVF)
- Two direction modes: Up (classic wah) and Down (inverse wah)
- Exponential frequency mapping for perceptually linear sweeps
- Sensitivity control for input level matching (-24 to +24 dB)
- Configurable attack/release for envelope response (0.1ms to 5000ms)
- Depth control for modulation amount
- Dry/wet mix for parallel filtering

```cpp
enum class Direction : uint8_t { Up, Down };
enum class FilterType : uint8_t { Lowpass, Bandpass, Highpass };

class EnvelopeFilter {
    static constexpr float kMinSensitivity = -24.0f;
    static constexpr float kMaxSensitivity = 24.0f;
    static constexpr float kMinFrequency = 20.0f;
    static constexpr float kMinResonance = 0.5f;
    static constexpr float kMaxResonance = 20.0f;
    static constexpr float kDefaultMinFrequency = 200.0f;
    static constexpr float kDefaultMaxFrequency = 2000.0f;
    static constexpr float kDefaultResonance = 8.0f;
    static constexpr float kDefaultAttackMs = 10.0f;
    static constexpr float kDefaultReleaseMs = 100.0f;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    [[nodiscard]] float process(float input) noexcept;
    void processBlock(float* buffer, size_t numSamples) noexcept;

    // Envelope parameters
    void setSensitivity(float dB) noexcept;        // [-24, +24] pre-gain for envelope
    void setAttack(float ms) noexcept;             // [0.1, 500] envelope attack
    void setRelease(float ms) noexcept;            // [1, 5000] envelope release
    void setDirection(Direction dir) noexcept;     // Up or Down

    // Filter parameters
    void setFilterType(FilterType type) noexcept;  // Lowpass, Bandpass, Highpass
    void setMinFrequency(float hz) noexcept;       // [20, maxFreq-1] sweep start
    void setMaxFrequency(float hz) noexcept;       // [minFreq+1, Nyquist*0.45] sweep end
    void setResonance(float q) noexcept;           // [0.5, 20.0] filter Q
    void setDepth(float amount) noexcept;          // [0, 1] modulation depth

    // Output
    void setMix(float dryWet) noexcept;            // [0, 1] dry/wet

    // Monitoring
    [[nodiscard]] float getCurrentCutoff() const noexcept;
    [[nodiscard]] float getCurrentEnvelope() const noexcept;

    // Getters for all parameters
    [[nodiscard]] float getSensitivity() const noexcept;
    [[nodiscard]] float getAttack() const noexcept;
    [[nodiscard]] float getRelease() const noexcept;
    [[nodiscard]] Direction getDirection() const noexcept;
    [[nodiscard]] FilterType getFilterType() const noexcept;
    [[nodiscard]] float getMinFrequency() const noexcept;
    [[nodiscard]] float getMaxFrequency() const noexcept;
    [[nodiscard]] float getResonance() const noexcept;
    [[nodiscard]] float getDepth() const noexcept;
    [[nodiscard]] float getMix() const noexcept;
    [[nodiscard]] bool isPrepared() const noexcept;
};
```

| Parameter | Default | Range | Effect |
|-----------|---------|-------|--------|
| sensitivity | 0 dB | [-24, +24] | Pre-gain for envelope detection only |
| attack | 10 ms | [0.1, 500] | Envelope attack time |
| release | 100 ms | [1, 5000] | Envelope release time |
| direction | Up | enum | Higher envelope = higher/lower cutoff |
| filterType | Lowpass | enum | Filter response type |
| minFrequency | 200 Hz | [20, maxFreq-1] | Sweep range minimum |
| maxFrequency | 2000 Hz | [minFreq+1, Nyquist*0.45] | Sweep range maximum |
| resonance | 8.0 | [0.5, 20.0] | Filter Q factor |
| depth | 1.0 | [0, 1] | Modulation amount |
| mix | 1.0 | [0, 1] | Dry/wet blend |

**Usage Example (Classic auto-wah):**
```cpp
EnvelopeFilter filter;
filter.prepare(44100.0);
filter.setFilterType(EnvelopeFilter::FilterType::Bandpass);
filter.setMinFrequency(200.0f);
filter.setMaxFrequency(2000.0f);
filter.setResonance(8.0f);
filter.setAttack(10.0f);
filter.setRelease(100.0f);

// In audio callback
for (size_t i = 0; i < numSamples; ++i) {
    output[i] = filter.process(input[i]);
}
```

**Usage Example (Inverse wah for bass):**
```cpp
EnvelopeFilter filter;
filter.prepare(44100.0);
filter.setDirection(EnvelopeFilter::Direction::Down);
filter.setFilterType(EnvelopeFilter::FilterType::Lowpass);
filter.setMinFrequency(100.0f);
filter.setMaxFrequency(1000.0f);
filter.setResonance(4.0f);
```

**Topology:**
```
                   +------------------+
Input --> +------->| Sensitivity Gain |---> EnvelopeFollower
          |        +------------------+              |
          |                                          v
          |                            +-----------------------+
          |                            | Exponential Mapping   |
          |                            | (minFreq to maxFreq)  |
          |                            +-----------------------+
          |                                          |
          |        +------------------+              v
          +------->|       SVF        |<--- Cutoff Frequency
                   | (LP/BP/HP @Q)    |
                   +------------------+
                            |
                            v
                   +------------------+
                   | Dry/Wet Mix      |---> Output
                   +------------------+
```

**Dependencies:** Layer 0 (db_utils.h), Layer 1 (svf.h), Layer 2 peer (envelope_follower.h)

---

## MultiStageEnvelopeFilter
**Path:** [multistage_env_filter.h](../../dsp/include/krate/dsp/processors/multistage_env_filter.h) | **Since:** 0.15.0

Complex envelope shapes beyond ADSR driving filter movement for evolving pads and textures. Supports up to 8 programmable stages with independent target frequency, transition time, and curve shape.

**Use when:**
- Creating filter sweeps with complex, evolving shapes (pads, ambient textures)
- Need rhythmic filter patterns via envelope looping
- Want expressive filter sweeps with velocity sensitivity
- Building filter animations with logarithmic/exponential curves
- Need programmatic multi-stage filter automation

**Differentiators from EnvelopeFilter:**
- EnvelopeFilter: Input amplitude-driven (auto-wah), single attack/release response
- MultiStageEnvelopeFilter: Programmable stages with independent targets, times, curves, looping

**Features:**
- Up to 8 programmable stages with target frequency, time (0-10000ms), and curve shape
- Three curve types per stage: logarithmic (curve=-1), linear (curve=0), exponential (curve=+1)
- Loopable envelope section (configurable loop start/end) for rhythmic patterns
- Velocity-sensitive modulation depth scaling
- Independent release time (not tied to stage times)
- Three filter types: Lowpass, Bandpass, Highpass (SVF 12dB/oct)
- Smooth transitions at loop points (no clicks)
- Real-time safe: all methods noexcept, zero allocations in process

```cpp
enum class EnvelopeState : uint8_t { Idle, Running, Releasing, Complete };

struct EnvelopeStage {
    float targetHz = 1000.0f;  // Target cutoff [1, sampleRate*0.45] Hz
    float timeMs = 100.0f;     // Transition time [0, 10000] ms
    float curve = 0.0f;        // Curve shape [-1 (log), 0 (linear), +1 (exp)]
};

class MultiStageEnvelopeFilter {
    static constexpr int kMaxStages = 8;
    static constexpr float kMinResonance = 0.1f;
    static constexpr float kMaxResonance = 30.0f;
    static constexpr float kMinFrequency = 1.0f;
    static constexpr float kMaxStageTimeMs = 10000.0f;
    static constexpr float kMaxReleaseTimeMs = 10000.0f;

    // Lifecycle
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    // Stage configuration
    void setNumStages(int stages) noexcept;              // [1, 8]
    void setStageTarget(int stage, float cutoffHz) noexcept;
    void setStageTime(int stage, float ms) noexcept;     // [0, 10000]
    void setStageCurve(int stage, float curve) noexcept; // [-1, +1]

    // Loop control
    void setLoop(bool enabled) noexcept;
    void setLoopStart(int stage) noexcept;
    void setLoopEnd(int stage) noexcept;

    // Filter settings
    void setResonance(float q) noexcept;                 // [0.1, 30.0]
    void setFilterType(SVFMode type) noexcept;           // Lowpass, Bandpass, Highpass
    void setBaseFrequency(float hz) noexcept;            // Starting frequency

    // Trigger & control
    void trigger() noexcept;                             // Start from stage 0
    void trigger(float velocity) noexcept;               // With velocity [0, 1]
    void release() noexcept;                             // Exit loop, decay to base
    void setReleaseTime(float ms) noexcept;              // [0, 10000]
    void setVelocitySensitivity(float amount) noexcept;  // [0, 1]

    // Processing
    [[nodiscard]] float process(float input) noexcept;
    void processBlock(float* buffer, size_t numSamples) noexcept;

    // State monitoring
    [[nodiscard]] float getCurrentCutoff() const noexcept;
    [[nodiscard]] int getCurrentStage() const noexcept;
    [[nodiscard]] float getEnvelopeValue() const noexcept;  // [0, 1] within stage
    [[nodiscard]] bool isComplete() const noexcept;
    [[nodiscard]] bool isRunning() const noexcept;
    [[nodiscard]] bool isPrepared() const noexcept;
};
```

| Parameter | Default | Range | Effect |
|-----------|---------|-------|--------|
| numStages | 1 | [1, 8] | Number of active stages |
| stageTarget | 1000 Hz | [1, sampleRate*0.45] | Target cutoff per stage |
| stageTime | 100 ms | [0, 10000] | Transition time per stage |
| stageCurve | 0.0 | [-1, +1] | Curve shape per stage |
| baseFrequency | 100 Hz | [1, sampleRate*0.45] | Starting/release frequency |
| resonance | 0.7071 | [0.1, 30] | Filter Q factor |
| releaseTime | 500 ms | [0, 10000] | Decay time after release() |
| velocitySensitivity | 0.0 | [0, 1] | How much velocity affects depth |

**Curve Shapes:**

| Curve | Value | Effect | Use Case |
|-------|-------|--------|----------|
| Logarithmic | -1.0 | Fast start, slow finish | Punchy attacks |
| Linear | 0.0 | Constant rate | Predictable sweeps |
| Exponential | +1.0 | Slow start, fast finish | Dramatic plunges |

**Usage Example (Basic 4-stage sweep):**
```cpp
MultiStageEnvelopeFilter filter;
filter.prepare(44100.0);

filter.setNumStages(4);
filter.setStageTarget(0, 200.0f);   // Stage 0: 200 Hz
filter.setStageTarget(1, 2000.0f);  // Stage 1: 2000 Hz
filter.setStageTarget(2, 500.0f);   // Stage 2: 500 Hz
filter.setStageTarget(3, 800.0f);   // Stage 3: 800 Hz
filter.setStageTime(0, 100.0f);
filter.setStageTime(1, 200.0f);
filter.setStageTime(2, 150.0f);
filter.setStageTime(3, 100.0f);
filter.setStageCurve(1, 1.0f);      // Exponential for stage 1

filter.trigger();

for (size_t i = 0; i < numSamples; ++i) {
    output[i] = filter.process(input[i]);
}
```

**Usage Example (Rhythmic looping):**
```cpp
MultiStageEnvelopeFilter filter;
filter.prepare(44100.0);

filter.setNumStages(4);
filter.setStageTarget(0, 500.0f);
filter.setStageTarget(1, 2000.0f);
filter.setStageTarget(2, 800.0f);
filter.setStageTarget(3, 1500.0f);
filter.setLoop(true);
filter.setLoopStart(1);
filter.setLoopEnd(3);

filter.trigger();
// Loops stages 1-3 indefinitely until release() called
```

**Usage Example (Velocity-sensitive):**
```cpp
MultiStageEnvelopeFilter filter;
filter.prepare(44100.0);
filter.setVelocitySensitivity(1.0f);  // Full sensitivity

// On MIDI note-on
filter.trigger(midiVelocity / 127.0f);  // velocity 64 = 50% depth
```

**Topology:**
```
trigger() --> [Stage State Machine] --> Cutoff Frequency
                      |
                      v
              [Curve Shaping]
                      |
                      v
Input ---------> [SVF Filter] ---------> Output
                      ^
                      |
              Cutoff (smoothed), Q, Mode
```

**Dependencies:** Layer 0 (db_utils.h), Layer 1 (svf.h, smoother.h)

---

## SidechainFilter
**Path:** [sidechain_filter.h](../../dsp/include/krate/dsp/processors/sidechain_filter.h) | **Since:** 0.14.0

Dynamically controls filter cutoff based on sidechain signal envelope for ducking/pumping effects.

**Use when:**
- External signal controls filter dynamics (kick drum ducking bass)
- Creating rhythmic pumping/ducking effects in electronic music
- Need auto-wah with hold time and lookahead features
- Building sidechain filter effects where one signal controls another's tonal character

**Differences from EnvelopeFilter:**
- External sidechain input (vs self-analysis only)
- Hold time to prevent chattering on decaying transients
- Lookahead for anticipating transients before they occur
- State machine (Idle/Active/Holding) for precise timing control

```cpp
enum class SidechainFilterState : uint8_t { Idle, Active, Holding };
enum class SidechainDirection : uint8_t { Up, Down };
enum class SidechainFilterMode : uint8_t { Lowpass, Bandpass, Highpass };

class SidechainFilter {
    static constexpr float kMinAttackMs = 0.1f;
    static constexpr float kMaxAttackMs = 500.0f;
    static constexpr float kMinReleaseMs = 1.0f;
    static constexpr float kMaxReleaseMs = 5000.0f;
    static constexpr float kMinThresholdDb = -60.0f;
    static constexpr float kMaxThresholdDb = 0.0f;
    static constexpr float kMinSensitivityDb = -24.0f;
    static constexpr float kMaxSensitivityDb = 24.0f;
    static constexpr float kMinCutoffHz = 20.0f;
    static constexpr float kMinResonance = 0.5f;
    static constexpr float kMaxResonance = 20.0f;
    static constexpr float kMinLookaheadMs = 0.0f;
    static constexpr float kMaxLookaheadMs = 50.0f;
    static constexpr float kMinHoldMs = 0.0f;
    static constexpr float kMaxHoldMs = 1000.0f;

    // Lifecycle
    void prepare(double sampleRate, size_t maxBlockSize) noexcept;
    void reset() noexcept;
    [[nodiscard]] size_t getLatency() const noexcept;  // Equals lookahead samples

    // Processing - External sidechain
    [[nodiscard]] float processSample(float mainInput, float sidechainInput) noexcept;
    void process(const float* mainInput, const float* sidechainInput,
                 float* output, size_t numSamples) noexcept;
    void process(float* mainInOut, const float* sidechainInput, size_t numSamples) noexcept;

    // Processing - Self-sidechain
    [[nodiscard]] float processSample(float input) noexcept;
    void process(float* buffer, size_t numSamples) noexcept;

    // Sidechain detection parameters
    void setAttackTime(float ms) noexcept;            // [0.1, 500]
    void setReleaseTime(float ms) noexcept;           // [1, 5000]
    void setThreshold(float dB) noexcept;             // [-60, 0] trigger threshold
    void setSensitivity(float dB) noexcept;           // [-24, +24] sidechain pre-gain

    // Filter response parameters
    void setDirection(SidechainDirection dir) noexcept;  // Up or Down
    void setMinCutoff(float hz) noexcept;             // [20, maxCutoff-1]
    void setMaxCutoff(float hz) noexcept;             // [minCutoff+1, Nyquist*0.45]
    void setResonance(float q) noexcept;              // [0.5, 20.0]
    void setFilterType(SidechainFilterMode type) noexcept;

    // Timing parameters
    void setLookahead(float ms) noexcept;             // [0, 50] adds latency
    void setHoldTime(float ms) noexcept;              // [0, 1000] delays release

    // Sidechain filter parameters
    void setSidechainFilterEnabled(bool enabled) noexcept;
    void setSidechainFilterCutoff(float hz) noexcept; // [20, 500] HP for sidechain

    // Monitoring
    [[nodiscard]] float getCurrentCutoff() const noexcept;
    [[nodiscard]] float getCurrentEnvelope() const noexcept;

    // Getters for all parameters...
};
```

| Parameter | Default | Range | Effect |
|-----------|---------|-------|--------|
| attackTime | 10 ms | [0.1, 500] | Envelope attack speed |
| releaseTime | 100 ms | [1, 5000] | Envelope release speed |
| threshold | -30 dB | [-60, 0] | Trigger level (dB domain comparison) |
| sensitivity | 0 dB | [-24, +24] | Sidechain pre-gain |
| direction | Down | enum | Up (louder=higher cutoff), Down (louder=lower cutoff) |
| minCutoff | 200 Hz | [20, max-1] | Sweep range minimum |
| maxCutoff | 2000 Hz | [min+1, Nyquist*0.45] | Sweep range maximum |
| resonance | 8.0 | [0.5, 20.0] | Filter Q factor |
| filterType | Lowpass | enum | LP/BP/HP response |
| lookahead | 0 ms | [0, 50] | Anticipate transients (adds latency) |
| holdTime | 0 ms | [0, 1000] | Delay release phase |

**Usage Example (Kick drum ducking bass):**
```cpp
SidechainFilter filter;
filter.prepare(48000.0, 512);
filter.setDirection(SidechainDirection::Down);  // Louder = lower cutoff
filter.setThreshold(-30.0f);
filter.setMinCutoff(200.0f);
filter.setMaxCutoff(4000.0f);
filter.setAttackTime(5.0f);
filter.setReleaseTime(200.0f);
filter.setHoldTime(20.0f);

// In audio callback
for (size_t i = 0; i < numSamples; ++i) {
    output[i] = filter.processSample(bassInput[i], kickInput[i]);
}
```

**Usage Example (Self-sidechain auto-wah with lookahead):**
```cpp
SidechainFilter filter;
filter.prepare(48000.0, 512);
filter.setDirection(SidechainDirection::Up);
filter.setLookahead(5.0f);  // 5ms lookahead
filter.setHoldTime(50.0f);

// Self-sidechain: input controls its own filtering
filter.process(buffer, numSamples);
```

**State Machine:**
```
                    +------------------+
                    |      Idle        |  Filter at resting position
                    | (below threshold)|
                    +--------+---------+
                             |
                    envelope > threshold
                             |
                             v
                    +------------------+
                    |     Active       |  Filter follows envelope
                    | (above threshold)|
                    +--------+---------+
                             |
                    envelope <= threshold
                             |
                             v
                    +------------------+
                    |    Holding       |  Filter frozen at last value
                    | (hold timer > 0) |  Re-trigger resets timer
                    +--------+---------+
                             |
                    hold timer expires
                             |
                             v
                    (back to Idle, release begins)
```

**Topology:**
```
Sidechain Input --> [HP Filter (opt)] --> [Sensitivity Gain] --> EnvelopeFollower
                                                                        |
                                                                        v
                                                              [Threshold Compare]
                                                                        |
                                                                        v
                                                               [State Machine]
                                                                        |
                                                                        v
                                                              [Log-space Mapping]
                                                                        |
                                                                        v
Main Input ---------> [Lookahead Delay] ---------------------> SVF <--- Cutoff
                                                                |
                                                                v
                                                             Output
```

**Dependencies:** Layer 0 (db_utils.h), Layer 1 (svf.h, delay_line.h, biquad.h, smoother.h), Layer 2 peer (envelope_follower.h)

---

## TransientAwareFilter
**Path:** [transient_filter.h](../../dsp/include/krate/dsp/processors/transient_filter.h) | **Since:** 0.14.0

Transient-triggered filter with dual envelope detection for dynamic tonal shaping of attacks.

**Use when:**
- Adding "snap" or "click" to drums/percussion by opening filter on transients
- Softening harsh synth attacks by closing filter on transients
- Creating rhythmic resonance "ping" effects on bass and plucked sounds
- Need attack-specific tonal shaping without affecting sustained portions

**Key Differentiator from EnvelopeFilter:**
- EnvelopeFilter: Responds to overall amplitude (auto-wah, touch-sensitive)
- TransientAwareFilter: Responds only to transients (attacks), sustained notes do NOT trigger

**Key Differentiator from SidechainFilter:**
- SidechainFilter: External sidechain input, lookahead, hold time
- TransientAwareFilter: Self-analysis only, level-independent detection

**Features:**
- Dual envelope transient detection (1ms fast, 50ms slow envelopes)
- Level-independent normalization (`diff / max(slowEnv, epsilon)`)
- Configurable sensitivity threshold (0.0-1.0)
- Bidirectional cutoff modulation (transient can be higher OR lower than idle)
- Resonance boost during transients with stability clamping (max Q=30)
- Exponential attack/decay response curves via OnePoleSmoother
- Log-space frequency interpolation for perceptual sweeps
- Three filter types: Lowpass, Bandpass, Highpass (SVF for modulation stability)

```cpp
enum class TransientFilterMode : uint8_t { Lowpass, Bandpass, Highpass };

class TransientAwareFilter {
    static constexpr float kFastEnvelopeAttackMs = 1.0f;
    static constexpr float kSlowEnvelopeAttackMs = 50.0f;
    static constexpr float kMinSensitivity = 0.0f;
    static constexpr float kMaxSensitivity = 1.0f;
    static constexpr float kMinAttackMs = 0.1f;
    static constexpr float kMaxAttackMs = 50.0f;
    static constexpr float kMinDecayMs = 1.0f;
    static constexpr float kMaxDecayMs = 1000.0f;
    static constexpr float kMinCutoffHz = 20.0f;
    static constexpr float kMinResonance = 0.5f;
    static constexpr float kMaxResonance = 20.0f;
    static constexpr float kMaxTotalResonance = 30.0f;

    // Lifecycle
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    [[nodiscard]] size_t getLatency() const noexcept;  // Always 0

    // Processing
    [[nodiscard]] float process(float input) noexcept;
    void processBlock(float* buffer, size_t numSamples) noexcept;

    // Transient detection parameters
    void setSensitivity(float sensitivity) noexcept;  // [0, 1] threshold control
    void setTransientAttack(float ms) noexcept;       // [0.1, 50] filter response speed
    void setTransientDecay(float ms) noexcept;        // [1, 1000] return to idle speed

    // Filter cutoff parameters
    void setIdleCutoff(float hz) noexcept;            // [20, Nyquist*0.45] at rest
    void setTransientCutoff(float hz) noexcept;       // [20, Nyquist*0.45] at peak

    // Filter resonance parameters
    void setIdleResonance(float q) noexcept;          // [0.5, 20.0] Q at rest
    void setTransientQBoost(float boost) noexcept;    // [0.0, 20.0] additional Q

    // Filter configuration
    void setFilterType(TransientFilterMode type) noexcept;

    // Monitoring (for UI)
    [[nodiscard]] float getCurrentCutoff() const noexcept;
    [[nodiscard]] float getCurrentResonance() const noexcept;
    [[nodiscard]] float getTransientLevel() const noexcept;  // [0, 1] detection level

    // Getters for all parameters...
    [[nodiscard]] bool isPrepared() const noexcept;
};
```

| Parameter | Default | Range | Effect |
|-----------|---------|-------|--------|
| sensitivity | 0.5 | [0, 1] | Detection threshold (higher = more sensitive) |
| transientAttack | 1.0 ms | [0.1, 50] | Filter response speed to transients |
| transientDecay | 50 ms | [1, 1000] | Return to idle speed |
| idleCutoff | 200 Hz | [20, Nyquist*0.45] | Cutoff at rest |
| transientCutoff | 4000 Hz | [20, Nyquist*0.45] | Cutoff at peak transient |
| idleResonance | 0.7071 | [0.5, 20] | Q at rest (Butterworth default) |
| transientQBoost | 0.0 | [0, 20] | Additional Q during transient |
| filterType | Lowpass | enum | LP/BP/HP response |

**Usage Example (Drum Attack Enhancement):**
```cpp
TransientAwareFilter filter;
filter.prepare(48000.0);
filter.setIdleCutoff(200.0f);         // Dark at rest
filter.setTransientCutoff(4000.0f);   // Bright on hits
filter.setSensitivity(0.5f);
filter.setTransientAttack(1.0f);
filter.setTransientDecay(50.0f);
filter.setFilterType(TransientFilterMode::Lowpass);

// In audio callback
for (size_t i = 0; i < numSamples; ++i) {
    output[i] = filter.process(input[i]);
}
```

**Usage Example (Synth Attack Softening):**
```cpp
TransientAwareFilter filter;
filter.prepare(48000.0);
filter.setIdleCutoff(8000.0f);        // Bright at rest
filter.setTransientCutoff(500.0f);    // Dark on attacks (inverse)
filter.setSensitivity(0.5f);
```

**Topology:**
```
                   +------------------+     +------------------+
Input ------------>| Fast Envelope    |---->|                  |
          |        | (1ms att/rel)    |     | Normalized Diff  |
          |        +------------------+     | = (fast-slow)    |
          |                                 |   / max(slow,e)  |
          |        +------------------+     |                  |
          +------->| Slow Envelope    |---->|                  |
          |        | (50ms att/rel)   |     +--------+---------+
          |        +------------------+              |
          |                                          v
          |                            +-------------------------+
          |                            | Threshold Compare       |
          |                            | (1.0 - sensitivity)     |
          |                            +-------------------------+
          |                                          |
          |                            +-------------------------+
          |                            | Response Smoother       |
          |                            | (attack/decay dynamic)  |
          |                            +-------------------------+
          |                                          |
          |                            +-------------------------+
          |                            | Log-space Freq Mapping  |
          |                            | + Linear Q Mapping      |
          |                            +-------------------------+
          |                                          |
          |        +------------------+              v
          +------->|       SVF        |<---- Cutoff + Resonance
                   | (LP/BP/HP)       |
                   +------------------+
                            |
                            v
                         Output
```

**Dependencies:** Layer 0 (db_utils.h), Layer 1 (svf.h, smoother.h), Layer 2 peer (envelope_follower.h)

---

## PitchTrackingFilter
**Path:** [pitch_tracking_filter.h](../../dsp/include/krate/dsp/processors/pitch_tracking_filter.h) | **Since:** 0.14.0

Pitch-tracking dynamic filter for harmonic-aware filtering where cutoff follows detected pitch.

**Use when:**
- Filter cutoff should follow input pitch for harmonic emphasis/suppression
- Creating resonant filters that track a musical relationship to the input fundamental
- Need harmonic-aware filtering that maintains consistent tonal character across different notes
- Building pitch-following auto-filter effects for synths or monophonic sources

**Key Differentiator from EnvelopeFilter:**
- EnvelopeFilter: Cutoff follows amplitude (touch-sensitive, auto-wah)
- PitchTrackingFilter: Cutoff follows detected pitch (harmonic tracking)

**Key Differentiator from TransientAwareFilter:**
- TransientAwareFilter: Responds to transients/attacks only
- PitchTrackingFilter: Continuously tracks pitch content

**Features:**
- Autocorrelation-based pitch detection via PitchDetector (50-1000Hz range)
- Configurable harmonic ratio (0.125-16x) for cutoff = pitch * ratio
- Semitone offset (-48 to +48) for creative detuning effects
- Confidence threshold for reliable pitch tracking
- Configurable tracking speed (1-500ms smoothing)
- Fallback cutoff with smooth transitions for unpitched material
- Three filter types: Lowpass, Bandpass, Highpass (SVF for modulation stability)
- Monitoring outputs: currentCutoff, detectedPitch, pitchConfidence

```cpp
enum class PitchTrackingFilterMode : uint8_t { Lowpass, Bandpass, Highpass };

class PitchTrackingFilter {
    static constexpr float kMinCutoffHz = 20.0f;
    static constexpr float kMinResonance = 0.5f;
    static constexpr float kMaxResonance = 30.0f;
    static constexpr float kMinTrackingMs = 1.0f;
    static constexpr float kMaxTrackingMs = 500.0f;
    static constexpr float kMinHarmonicRatio = 0.125f;
    static constexpr float kMaxHarmonicRatio = 16.0f;
    static constexpr float kMinSemitoneOffset = -48.0f;
    static constexpr float kMaxSemitoneOffset = 48.0f;
    static constexpr float kDefaultConfidenceThreshold = 0.5f;
    static constexpr float kDefaultTrackingMs = 50.0f;
    static constexpr float kDefaultHarmonicRatio = 1.0f;
    static constexpr float kDefaultFallbackCutoff = 1000.0f;
    static constexpr float kDefaultResonance = 0.7071067811865476f;  // Butterworth

    // Lifecycle
    void prepare(double sampleRate, size_t maxBlockSize) noexcept;
    void reset() noexcept;
    [[nodiscard]] size_t getLatency() const noexcept;  // ~256 samples (PitchDetector window)

    // Processing
    [[nodiscard]] float process(float input) noexcept;
    void processBlock(float* buffer, size_t numSamples) noexcept;

    // Pitch detection parameters
    void setDetectionRange(float minHz, float maxHz) noexcept;  // [50, 1000] Hz
    void setConfidenceThreshold(float threshold) noexcept;      // [0, 1]
    void setTrackingSpeed(float ms) noexcept;                   // [1, 500] ms

    // Filter-pitch relationship
    void setHarmonicRatio(float ratio) noexcept;                // [0.125, 16] cutoff multiplier
    void setSemitoneOffset(float semitones) noexcept;           // [-48, +48] semitones

    // Filter configuration
    void setResonance(float q) noexcept;                        // [0.5, 30]
    void setFilterType(PitchTrackingFilterMode type) noexcept;

    // Fallback behavior
    void setFallbackCutoff(float hz) noexcept;                  // [20, Nyquist*0.45]
    void setFallbackSmoothing(float ms) noexcept;               // [1, 500] ms

    // Monitoring
    [[nodiscard]] float getCurrentCutoff() const noexcept;
    [[nodiscard]] float getDetectedPitch() const noexcept;
    [[nodiscard]] float getPitchConfidence() const noexcept;

    // Getters for all parameters...
    [[nodiscard]] bool isPrepared() const noexcept;
};
```

| Parameter | Default | Range | Effect |
|-----------|---------|-------|--------|
| confidenceThreshold | 0.5 | [0, 1] | Minimum pitch confidence for tracking |
| trackingSpeed | 50 ms | [1, 500] | Smoothing time for cutoff changes |
| harmonicRatio | 1.0 | [0.125, 16] | Cutoff = pitch * ratio |
| semitoneOffset | 0 | [-48, +48] | Additional offset in semitones |
| resonance | 0.707 | [0.5, 30] | Filter Q factor (Butterworth default) |
| filterType | Lowpass | enum | LP/BP/HP response |
| fallbackCutoff | 1000 Hz | [20, Nyquist*0.45] | Cutoff when pitch uncertain |
| fallbackSmoothing | 50 ms | [1, 500] | Transition speed to/from fallback |
| detectionRange | 50-1000 Hz | [50, 1000] | Valid pitch detection range |

**Usage Example (Harmonic Filter Tracking):**
```cpp
PitchTrackingFilter filter;
filter.prepare(48000.0, 512);
filter.setHarmonicRatio(2.0f);       // Cutoff at 2nd harmonic (octave)
filter.setResonance(8.0f);           // Resonant peak
filter.setFilterType(PitchTrackingFilterMode::Lowpass);

// In audio callback
for (size_t i = 0; i < numSamples; ++i) {
    output[i] = filter.process(input[i]);
}
```

**Usage Example (Creative Semitone Offset):**
```cpp
PitchTrackingFilter filter;
filter.prepare(48000.0, 512);
filter.setHarmonicRatio(1.0f);       // Follow fundamental
filter.setSemitoneOffset(7.0f);      // Fifth up from fundamental
filter.setResonance(4.0f);

// Play a melody - cutoff stays a fifth above each note
filter.processBlock(buffer, numSamples);
```

**Usage Example (Robust Fallback for Mixed Material):**
```cpp
PitchTrackingFilter filter;
filter.prepare(48000.0, 512);
filter.setConfidenceThreshold(0.6f);  // Require good confidence
filter.setFallbackCutoff(1500.0f);    // Use 1.5kHz during uncertainty
filter.setFallbackSmoothing(100.0f);  // Smooth 100ms transitions

// Works with mixed pitched/unpitched material
filter.processBlock(buffer, numSamples);
```

**Topology:**
```
                   +------------------+
Input ------------>| PitchDetector    |---> Pitch (Hz) + Confidence
          |        | (autocorrelation)|
          |        +------------------+
          |                   |
          |                   v
          |        +------------------+     +-------------------+
          |        | Confidence Gate  |---->| Harmonic Calc     |
          |        | (threshold)      |     | cutoff = pitch *  |
          |        +------------------+     | ratio * 2^(s/12)  |
          |                   |             +-------------------+
          |                   |                       |
          |          (low confidence)                 v
          |                   |             +-------------------+
          |                   +------------>| Target Selection  |
          |                   |             | (tracking/fallback)|
          |                   v             +-------------------+
          |        +------------------+               |
          |        | Fallback Cutoff  |               v
          |        | (1000Hz default) |     +-------------------+
          |        +------------------+     | Cutoff Smoother   |
          |                                 +-------------------+
          |                                           |
          |        +------------------+               v
          +------->|       SVF        |<---- Cutoff Frequency
                   | (LP/BP/HP @ Q)   |
                   +------------------+
                            |
                            v
                         Output
```

**Dependencies:** Layer 0 (db_utils.h, pitch_utils.h), Layer 1 (pitch_detector.h, svf.h, smoother.h)

---

## NoteSelectiveFilter
**Path:** [note_selective_filter.h](../../dsp/include/krate/dsp/processors/note_selective_filter.h) | **Since:** 0.14.0

Note-selective dynamic filter that processes only audio matching specific note classes (C, C#, D, etc.), passing non-matching notes through dry.

**Use when:**
- Filtering only specific notes in a musical context (e.g., filter only root notes of a chord)
- Creating note-specific effects that apply processing to certain pitches while leaving others unchanged
- Building intelligent effects that respond to musical content rather than just amplitude/frequency

**Key Differentiator from PitchTrackingFilter:**
- PitchTrackingFilter: Cutoff follows detected pitch (filter moves with pitch)
- NoteSelectiveFilter: Applies filter only when detected pitch matches target notes (selective application)

**Features:**
- Note class selection via bitset (all 12 chromatic notes independently selectable)
- Configurable note tolerance (1-49 cents, default 49) for tuning variance
- Smooth crossfade transitions (0.5-50ms, default 5ms) for click-free state changes
- Filter always processes (stays hot) for instant response when note matches
- Block-rate pitch detection updates (~512 samples) for stability
- Three no-detection behaviors: Dry, Filtered, LastState
- Thread-safe parameter updates via atomics (FR-035)

```cpp
enum class NoDetectionMode : uint8_t { Dry, Filtered, LastState };

class NoteSelectiveFilter {
    static constexpr float kDefaultNoteTolerance = 49.0f;    // Cents
    static constexpr float kDefaultCrossfadeTimeMs = 5.0f;
    static constexpr float kMinCutoffHz = 20.0f;

    void prepare(double sampleRate, int maxBlockSize = 512) noexcept;
    void reset() noexcept;

    // Note selection
    void setTargetNotes(std::bitset<12> notes) noexcept;    // 0=C, 1=C#, ..., 11=B
    void setTargetNote(int noteClass, bool enabled) noexcept;
    void clearAllNotes() noexcept;
    void setAllNotes() noexcept;

    // Pitch matching
    void setNoteTolerance(float cents) noexcept;            // [1, 49]

    // Crossfade
    void setCrossfadeTime(float ms) noexcept;               // [0.5, 50]

    // Filter configuration
    void setCutoff(float hz) noexcept;                      // [20, Nyquist*0.45]
    void setResonance(float q) noexcept;                    // [0.1, 30]
    void setFilterType(SVFMode type) noexcept;              // All 8 SVF modes

    // No-detection behavior
    void setNoDetectionBehavior(NoDetectionMode mode) noexcept;
    void setConfidenceThreshold(float threshold) noexcept;  // [0, 1]
    void setDetectionRange(float minHz, float maxHz) noexcept;

    // Processing
    [[nodiscard]] float process(float input) noexcept;
    void processBlock(float* buffer, int numSamples) noexcept;

    // State query
    [[nodiscard]] int getDetectedNoteClass() const noexcept;    // -1 if no detection
    [[nodiscard]] bool isCurrentlyFiltering() const noexcept;
};
```

| Parameter | Default | Range | Description |
|-----------|---------|-------|-------------|
| targetNotes | none | bitset<12> | Which note classes to filter |
| noteTolerance | 49 | [1, 49] | Cents tolerance for pitch matching |
| crossfadeTime | 5 ms | [0.5, 50] | Transition time (99% settling) |
| cutoff | 1000 Hz | [20, Nyquist] | Filter cutoff frequency |
| resonance | 0.7071 | [0.1, 30] | Filter Q (0.7071 = Butterworth) |
| filterType | Lowpass | SVFMode | LP/HP/BP/Notch/Allpass/Peak/Shelves |
| noDetectionMode | Dry | enum | Behavior when no pitch detected |
| confidenceThreshold | 0.3 | [0, 1] | Minimum pitch detection confidence |

**Usage Example (Filter Root Notes Only):**
```cpp
NoteSelectiveFilter filter;
filter.prepare(48000.0, 512);

// Enable filtering for C and G (root and fifth)
filter.setTargetNote(0, true);   // C
filter.setTargetNote(7, true);   // G

filter.setCutoff(500.0f);
filter.setResonance(4.0f);
filter.setFilterType(SVFMode::Lowpass);

// In audio callback
for (size_t i = 0; i < numSamples; ++i) {
    output[i] = filter.process(input[i]);
}
```

**Usage Example (Tight Tolerance for Well-Tuned Input):**
```cpp
NoteSelectiveFilter filter;
filter.prepare(48000.0, 512);
filter.setTargetNote(9, true);   // A notes only
filter.setNoteTolerance(10.0f);  // Only ±10 cents (strict tuning)
filter.setCrossfadeTime(2.0f);   // Fast transitions
```

**Usage Example (Handle Unpitched Material):**
```cpp
NoteSelectiveFilter filter;
filter.prepare(48000.0, 512);
filter.setAllNotes();            // Filter all pitched content
filter.setNoDetectionBehavior(NoDetectionMode::Dry);  // Pass drums dry
filter.setConfidenceThreshold(0.5f);  // Require moderate confidence
```

**Topology:**
```
                   +------------------+
Input ------------>| PitchDetector    |---> Pitch (Hz) + Confidence
          |        | (autocorrelation)|
          |        +------------------+
          |                   |
          |                   v
          |        +------------------+     +-------------------+
          |        | Note Matching    |---->| Target Notes      |
          |        | (frequencyTo-    |     | (bitset<12>)      |
          |        |  NoteClass)      |     +-------------------+
          |        +------------------+
          |                   |
          |    +--- Match ----+---- No Match ---+
          |    |                                |
          |    v                                v
          |  Target: 1.0 (Filtered)        Target: 0.0 (Dry)
          |                   |
          |                   v
          |        +------------------+
          |        | OnePoleSmoother  | (crossfade)
          |        +------------------+
          |                   |
          |                   v
          |        +------------------+
          +------->|       SVF        |----> Filtered signal
          |        | (always active)  |
          |        +------------------+
          |                   |
          |                   v
          +-------> Dry/Filtered crossfade mix -----> Output
```

**Dependencies:** Layer 0 (db_utils.h, pitch_utils.h), Layer 1 (pitch_detector.h, svf.h, smoother.h)

---

## Phaser
**Path:** [phaser.h](../../dsp/include/krate/dsp/processors/phaser.h) | **Since:** 0.13.0

Classic phaser effect with cascaded first-order allpass filters and LFO modulation for creating sweeping notches and jets.

**Use when:**
- Creating classic phaser modulation effects on synths, guitars, or pads
- Need variable stage count (2-12) for subtle to intense phasing
- Want stereo processing with configurable LFO phase offset for width
- Building vintage phaser pedal emulations with feedback resonance
- Need tempo-synchronized modulation for rhythmic effects

**Features:**
- 2-12 cascaded allpass stages (even numbers only, N stages = N/2 notches)
- LFO waveform selection (Sine, Triangle, Square, Sawtooth)
- Exponential frequency mapping for perceptually even sweeps
- Bipolar feedback (-1 to +1) with tanh soft-clipping for resonance
- Stereo processing with 0-360 degree LFO phase offset
- Tempo sync with note value and modifier support
- Mix-before-feedback topology for classic phaser sound
- Parameter smoothing (5ms) for click-free automation

```cpp
class Phaser {
    static constexpr int kMaxStages = 12;
    static constexpr int kMinStages = 2;
    static constexpr int kDefaultStages = 4;
    static constexpr float kMinRate = 0.01f;
    static constexpr float kMaxRate = 20.0f;
    static constexpr float kMinCenterFreq = 100.0f;
    static constexpr float kMaxCenterFreq = 10000.0f;
    static constexpr float kSmoothingTimeMs = 5.0f;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    [[nodiscard]] float process(float input) noexcept;
    void processBlock(float* buffer, size_t numSamples) noexcept;
    void processStereo(float* left, float* right, size_t numSamples) noexcept;

    // Stage control
    void setNumStages(int stages) noexcept;         // [2, 12] even numbers
    [[nodiscard]] int getNumStages() const noexcept;

    // LFO parameters
    void setRate(float hz) noexcept;                // [0.01, 20] Hz
    void setDepth(float amount) noexcept;           // [0, 1] sweep range
    void setWaveform(Waveform waveform) noexcept;   // Sine, Triangle, Square, Sawtooth

    // Frequency control
    void setCenterFrequency(float hz) noexcept;     // [100, 10000] Hz

    // Feedback and mix
    void setFeedback(float amount) noexcept;        // [-1, +1] bipolar resonance
    void setMix(float dryWet) noexcept;             // [0, 1] dry/wet

    // Stereo
    void setStereoSpread(float degrees) noexcept;   // [0, 360] phase offset

    // Tempo sync
    void setTempoSync(bool enabled) noexcept;
    void setNoteValue(NoteValue value, NoteModifier modifier = NoteModifier::None) noexcept;
    void setTempo(float bpm) noexcept;

    // Getters for all parameters...
    [[nodiscard]] bool isPrepared() const noexcept;
};
```

| Parameter | Default | Range | Effect |
|-----------|---------|-------|--------|
| numStages | 4 | [2, 12] even | Number of notches = stages/2 |
| rate | 0.5 Hz | [0.01, 20] | LFO frequency (free-running) |
| depth | 0.5 | [0, 1] | Sweep range around center |
| centerFrequency | 1000 Hz | [100, 10000] | Sweep midpoint |
| feedback | 0.0 | [-1, +1] | Resonance/notch emphasis |
| mix | 0.5 | [0, 1] | Dry/wet blend |
| stereoSpread | 0 deg | [0, 360] | LFO phase offset L/R |
| waveform | Sine | enum | LFO shape |

**Usage Example (Basic phaser):**
```cpp
Phaser phaser;
phaser.prepare(44100.0);
phaser.setNumStages(4);       // Classic 4-stage phaser
phaser.setRate(0.5f);         // 0.5 Hz sweep
phaser.setDepth(0.8f);        // 80% depth
phaser.setFeedback(0.5f);     // 50% feedback for resonance
phaser.setMix(0.5f);          // 50/50 dry/wet

// In audio callback
for (size_t i = 0; i < numSamples; ++i) {
    output[i] = phaser.process(input[i]);
}
```

**Usage Example (Stereo with spread):**
```cpp
Phaser phaser;
phaser.prepare(44100.0);
phaser.setStereoSpread(180.0f);  // Inverted L/R modulation
phaser.setRate(1.0f);
phaser.setDepth(1.0f);

// Process stereo in-place
phaser.processStereo(left, right, numSamples);
```

**Usage Example (Tempo-synced):**
```cpp
Phaser phaser;
phaser.prepare(44100.0);
phaser.setTempoSync(true);
phaser.setTempo(120.0f);                          // 120 BPM
phaser.setNoteValue(NoteValue::Quarter);          // Quarter note = 2 Hz at 120 BPM
```

**Topology (mix-before-feedback):**
```
Input
  |
  +-- feedbackState * feedback (tanh soft-clipped) --->+
  |                                                    |
  v                                                    |
[Allpass Cascade (N stages)] ---> wet                  |
  |                                                    |
  v                                                    |
[Mix: dry * (1-mix) + wet * mix] ---> output           |
  |                                                    |
  +---------------------------------------------------+
  (feedbackState = output for next sample)
```

**Dependencies:** Layer 0 (db_utils.h, note_value.h), Layer 1 (allpass_1pole.h, lfo.h, smoother.h)

---

## Flanger
**Path:** [flanger.h](../../dsp/include/krate/dsp/processors/flanger.h) | **Since:** 0.16.0

Stereo modulated short-delay-line processor for comb-filter sweep (flanging) effects. Uses a modulated delay line (0.3-4.0ms) with feedback and LFO control to produce classic jet-engine sweeps, metallic tones, and through-zero flanging effects.

**Use when:**
- Creating classic flanging comb-filter sweep effects on synths, guitars, or pads
- Need a comb-filter sweep with bipolar feedback for resonance control
- Want stereo processing with configurable LFO phase offset for spatial width
- Building effects chains that need a mutually exclusive phaser/flanger modulation slot
- Need tempo-synchronized modulation for rhythmic flanging effects

**Note:** Ruinae uses this via `RuinaeEffectsChain` with the `ModulationType` selector; the crossfade mechanism mirrors the existing delay type crossfade.

**Features:**
- Modulated delay line with 0.3-4.0ms sweep range
- LFO waveform selection (Sine, Triangle via LFOWaveform)
- Bipolar feedback (-1 to +1) with tanh soft-clipping and 0.98 internal clamp
- True crossfade mix: `(1-mix)*dry + mix*wet` (distinct from Phaser's additive topology)
- Stereo processing with 0-360 degree LFO phase offset
- Tempo sync with note value and modifier support
- Parameter smoothing (5ms) for click-free automation on rate, depth, feedback, and mix
- Denormal flushing in feedback path

```cpp
class Flanger {
    static constexpr float kMinRate = 0.05f;
    static constexpr float kMaxRate = 5.0f;
    static constexpr float kDefaultRate = 0.5f;
    static constexpr float kMinDelayMs = 0.3f;
    static constexpr float kMaxDelayMs = 4.0f;
    static constexpr float kFeedbackClamp = 0.98f;
    static constexpr float kSmoothingTimeMs = 5.0f;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    [[nodiscard]] bool isPrepared() const noexcept;

    // Processing
    void processStereo(float* left, float* right, size_t numSamples) noexcept;

    // LFO parameters
    void setRate(float hz) noexcept;                // [0.05, 5] Hz
    void setDepth(float amount) noexcept;           // [0, 1] sweep range
    void setWaveform(LFOWaveform waveform) noexcept;

    // Feedback and mix
    void setFeedback(float amount) noexcept;        // [-1, +1] bipolar resonance
    void setMix(float dryWet) noexcept;             // [0, 1] true crossfade

    // Stereo
    void setStereoSpread(float degrees) noexcept;   // [0, 360] phase offset

    // Tempo sync
    void setTempoSync(bool enabled) noexcept;
    void setNoteValue(NoteValue value, NoteModifier modifier) noexcept;
    void setTempo(double bpm) noexcept;

    // Getters for all parameters...
    [[nodiscard]] float getRate() const noexcept;
    [[nodiscard]] float getDepth() const noexcept;
    [[nodiscard]] float getFeedback() const noexcept;
    [[nodiscard]] float getMix() const noexcept;
    [[nodiscard]] float getStereoSpread() const noexcept;
    [[nodiscard]] LFOWaveform getWaveform() const noexcept;
    [[nodiscard]] bool isTempoSyncEnabled() const noexcept;
};
```

| Parameter | Default | Range | Effect |
|-----------|---------|-------|--------|
| rate | 0.5 Hz | [0.05, 5] | LFO frequency (free-running) |
| depth | 0.5 | [0, 1] | Delay sweep range (0 = static comb, 1 = full sweep) |
| feedback | 0.0 | [-1, +1] | Resonance; positive = jet sweep, negative = metallic |
| mix | 0.5 | [0, 1] | True crossfade dry/wet blend |
| stereoSpread | 90 deg | [0, 360] | LFO phase offset L/R |
| waveform | Triangle | LFOWaveform | LFO shape |

**Usage Example (Basic flanger):**
```cpp
Flanger flanger;
flanger.prepare(44100.0);
flanger.setRate(0.5f);          // 0.5 Hz sweep
flanger.setDepth(0.8f);         // 80% depth
flanger.setFeedback(0.5f);      // 50% feedback for resonance
flanger.setMix(0.5f);           // 50/50 dry/wet

// Process stereo in-place
flanger.processStereo(left, right, numSamples);
```

**Usage Example (Stereo with spread):**
```cpp
Flanger flanger;
flanger.prepare(44100.0);
flanger.setStereoSpread(180.0f);  // Inverted L/R modulation
flanger.setRate(1.0f);
flanger.setDepth(1.0f);

flanger.processStereo(left, right, numSamples);
```

**Usage Example (Tempo-synced):**
```cpp
Flanger flanger;
flanger.prepare(44100.0);
flanger.setTempoSync(true);
flanger.setTempo(120.0);                                        // 120 BPM
flanger.setNoteValue(NoteValue::Quarter, NoteModifier::Plain);  // Quarter note
```

**Topology (true crossfade mix):**
```
Input
  |
  +-- tanh(feedback * feedbackState) --->+
  |                                      |
  v                                      |
[Delay Line (LFO-modulated)] ---> wet    |
  |                                      |
  v                                      |
feedbackState = flushDenormal(wet)       |
  |                                      |
  +--------------------------------------+
  |
[True Crossfade: (1-mix)*dry + mix*wet] ---> output
```

**Dependencies:** Layer 0 (db_utils.h, note_value.h), Layer 1 (delay_line.h, lfo.h, smoother.h)

---

## SpectralMorphFilter
**Path:** [spectral_morph_filter.h](../../dsp/include/krate/dsp/processors/spectral_morph_filter.h) | **Since:** 0.14.0

Spectral morphing processor that blends two audio signals by interpolating their magnitude spectra while providing phase source selection, spectral pitch shifting, and spectral tilt control.

**Use when:**
- Creating cross-synthesis effects between two audio sources (vocals/instruments)
- Need spectral "freeze" effects using snapshot mode for static textures
- Want vocoder-like spectral morphing with smooth parameter transitions
- Building hybrid/crossfade effects that blend timbres rather than waveforms
- Creating formant-shifted or "chipmunk/monster" effects via spectral shift

**Features:**
- Dual-input spectral morphing (FR-002) with magnitude interpolation
- Single-input snapshot mode (FR-003) for morphing with captured spectrum
- Phase source selection: A, B, or Blend (complex vector interpolation)
- Spectral pitch shift (+/-24 semitones) via bin rotation
- Spectral tilt (+/-12 dB/octave) with 1 kHz pivot for brightness control
- COLA-compliant overlap-add synthesis (50% overlap, sqrt-Hann window at analysis and synthesis)
- Parameter smoothing (50ms) for click-free automation
- Real-time safe processing (noexcept, pre-allocated buffers)

```cpp
enum class PhaseSource : uint8_t { A, B, Blend };

class SpectralMorphFilter {
    static constexpr std::size_t kMinFFTSize = 256;
    static constexpr std::size_t kMaxFFTSize = 4096;
    static constexpr std::size_t kDefaultFFTSize = 2048;
    static constexpr float kMinMorphAmount = 0.0f;
    static constexpr float kMaxMorphAmount = 1.0f;
    static constexpr float kMinSpectralShift = -24.0f;
    static constexpr float kMaxSpectralShift = +24.0f;
    static constexpr float kMinSpectralTilt = -12.0f;
    static constexpr float kMaxSpectralTilt = +12.0f;
    static constexpr float kTiltPivotHz = 1000.0f;
    static constexpr float kSmoothingTimeMs = 50.0f;

    void prepare(double sampleRate, std::size_t fftSize = kDefaultFFTSize) noexcept;
    void reset() noexcept;

    // Dual-input processing (cross-synthesis)
    void processBlock(const float* inputA, const float* inputB,
                      float* output, std::size_t numSamples) noexcept;

    // Single-input processing (snapshot mode)
    [[nodiscard]] float process(float input) noexcept;

    // Snapshot capture
    void captureSnapshot() noexcept;
    void setSnapshotFrameCount(std::size_t frames) noexcept;

    // Morphing parameters
    void setMorphAmount(float amount) noexcept;        // [0, 1]
    void setPhaseSource(PhaseSource source) noexcept;  // A, B, Blend
    void sourceWaveformChanged() noexcept;             // Blend: settle the polarity of the sources again

    // Spectral effects
    void setSpectralShift(float semitones) noexcept;   // [-24, +24]
    void setSpectralTilt(float dBPerOctave) noexcept;  // [-12, +12]

    // Query
    [[nodiscard]] std::size_t getLatencySamples() const noexcept;
    [[nodiscard]] std::size_t getFftSize() const noexcept;
    [[nodiscard]] float getMorphAmount() const noexcept;
    [[nodiscard]] PhaseSource getPhaseSource() const noexcept;
    [[nodiscard]] float getSpectralShift() const noexcept;
    [[nodiscard]] float getSpectralTilt() const noexcept;
    [[nodiscard]] bool hasSnapshot() const noexcept;
    [[nodiscard]] bool isPrepared() const noexcept;
};
```

| Parameter | Default | Range | Effect |
|-----------|---------|-------|--------|
| morphAmount | 0.0 | [0, 1] | Magnitude interpolation (0=A, 1=B) |
| phaseSource | A | enum | Phase from A, B, or complex blend |
| spectralShift | 0 | [-24, +24] | Semitone shift via bin rotation |
| spectralTilt | 0 | [-12, +12] | dB/octave with 1kHz pivot |
| snapshotFrameCount | 4 | [1, 16] | Frames to average for snapshot |

**Usage Example (Dual-input morphing):**
```cpp
SpectralMorphFilter filter;
filter.prepare(44100.0, 2048);
filter.setMorphAmount(0.5f);
filter.setPhaseSource(PhaseSource::A);

// In audio callback
filter.processBlock(inputA, inputB, output, blockSize);
```

**Usage Example (Snapshot mode):**
```cpp
SpectralMorphFilter filter;
filter.prepare(44100.0, 2048);

// Capture spectral fingerprint from current input
filter.captureSnapshot();
for (size_t i = 0; i < warmupSamples; ++i) {
    (void)filter.process(input[i]);  // Feed samples for capture
}

// Now morph live input against snapshot
filter.setMorphAmount(0.7f);
for (size_t i = 0; i < numSamples; ++i) {
    output[i] = filter.process(liveInput[i]);
}
```

**Usage Example (Spectral effects):**
```cpp
SpectralMorphFilter filter;
filter.prepare(44100.0, 2048);
filter.setMorphAmount(0.0f);          // Pure source A
filter.setSpectralShift(12.0f);       // +1 octave shift
filter.setSpectralTilt(6.0f);         // Boost highs +6dB/octave

// Creates "chipmunk" effect with brightness boost
filter.processBlock(input, nullptr, output, blockSize);
```

**Signal Flow:**
```
Input A ---> STFT Analyze ---+
                             |
                             v
                     +-----------------+
                     | Magnitude       |
                     | Interpolation   |<--- morphAmount
                     +-----------------+
                             |
Input B ---> STFT Analyze ---+
                             |
                             v
                     +-----------------+
                     | Phase Selection |<--- phaseSource
                     +-----------------+
                             |
                             v
                     +-----------------+
                     | Spectral Shift  |<--- spectralShift (semitones)
                     +-----------------+
                             |
                             v
                     +-----------------+
                     | Spectral Tilt   |<--- spectralTilt (dB/octave)
                     +-----------------+
                             |
                             v
                     +-----------------+
                     | Overlap-Add     |---> Output
                     | Synthesis       |
                     +-----------------+
```

**Performance:** < 50ms for two 1-second mono buffers at 44.1kHz (SC-001)

**Dependencies:** Layer 0 (math_constants.h, window_functions.h), Layer 1 (fft.h, stft.h, spectral_buffer.h, smoother.h)

---

## SpectralTilt
**Path:** [spectral_tilt.h](../../dsp/include/krate/dsp/processors/spectral_tilt.h) | **Since:** 0.14.0

IIR spectral tilt filter using a single high-shelf biquad for efficient brightness/darkness control with configurable pivot frequency.

**Use when:**
- Creating tonal shaping effects (brightness or darkness control)
- Need efficient spectral slope adjustment in feedback paths
- Want real-time parameter automation without clicks
- Building pre/post-emphasis filters
- Need lightweight alternative to FFT-based spectral tilt (SpectralMorphFilter)

**Features:**
- Configurable tilt amount (-12 to +12 dB/octave)
- Configurable pivot frequency (20 Hz to 20 kHz)
- Parameter smoothing (default 50ms) for click-free automation
- Gain limiting (+24 dB max, -48 dB min) for stability
- Zero latency (pure IIR implementation)
- Passthrough when not prepared

**Note:** This is a single high-shelf approximation that provides good accuracy (~1 dB) within 2-3 octaves of the pivot frequency. For precise frequency-domain tilt, use SpectralMorphFilter with its setSpectralTilt() method.

```cpp
class SpectralTilt {
    static constexpr float kMinTilt = -12.0f;
    static constexpr float kMaxTilt = +12.0f;
    static constexpr float kMinPivot = 20.0f;
    static constexpr float kMaxPivot = 20000.0f;
    static constexpr float kMinSmoothing = 1.0f;
    static constexpr float kMaxSmoothing = 500.0f;
    static constexpr float kDefaultSmoothing = 50.0f;
    static constexpr float kDefaultPivot = 1000.0f;
    static constexpr float kDefaultTilt = 0.0f;
    static constexpr float kMaxGainDb = +24.0f;
    static constexpr float kMinGainDb = -48.0f;

    void prepare(double sampleRate);
    void reset() noexcept;

    [[nodiscard]] float process(float input) noexcept;
    void processBlock(float* buffer, int numSamples) noexcept;

    void setTilt(float dBPerOctave);          // [-12, +12]
    void setPivotFrequency(float hz);          // [20, 20000]
    void setSmoothing(float ms);               // [1, 500]

    [[nodiscard]] float getTilt() const noexcept;
    [[nodiscard]] float getPivotFrequency() const noexcept;
    [[nodiscard]] float getSmoothing() const noexcept;
    [[nodiscard]] bool isPrepared() const noexcept;
};
```

| Parameter | Default | Range | Effect |
|-----------|---------|-------|--------|
| tilt | 0 | [-12, +12] dB/oct | Positive = brighter, Negative = darker |
| pivotFrequency | 1000 Hz | [20, 20000] | Pivot point (0 dB transition) |
| smoothing | 50 ms | [1, 500] | Parameter transition time |

**Usage Example (Brightness control):**
```cpp
SpectralTilt tilt;
tilt.prepare(44100.0);
tilt.setTilt(6.0f);              // +6 dB/octave brightness
tilt.setPivotFrequency(1000.0f); // Pivot at 1 kHz

// In audio callback
for (int i = 0; i < numSamples; ++i) {
    output[i] = tilt.process(input[i]);
}
```

**Usage Example (Block processing):**
```cpp
SpectralTilt tilt;
tilt.prepare(44100.0);
tilt.setTilt(-3.0f);  // Slight darkness
tilt.processBlock(buffer, blockSize);
```

**Topology:**
```
Input --> [OnePoleSmoother (tilt)] --+
      --> [OnePoleSmoother (pivot)] -+--> [Coefficient Calc] --> [High-Shelf Biquad] --> Output
```

**Dependencies:** Layer 0 (db_utils.h, math_constants.h), Layer 1 (biquad.h, smoother.h)

---

## SpectralDistortion
**Path:** [spectral_distortion.h](../../dsp/include/krate/dsp/processors/spectral_distortion.h) | **Since:** 0.14.0

Per-frequency-bin distortion in the spectral domain for "impossible" distortion effects.

**Use when:**
- Creating harmonic distortion on individual frequency bins
- Need frequency-selective saturation with independent band control
- Want lo-fi spectral magnitude quantization (spectral bitcrushing)
- Building effects that cannot exist in time-domain processing
- Need surgical phase-preserving distortion

**Features:**
- Four distortion modes: PerBinSaturate, MagnitudeOnly, BinSelective, SpectralBitcrush
- 9 waveshaping curves via Waveshaper primitive (Tanh, Atan, Cubic, etc.)
- Frequency-selective distortion with configurable low/mid/high bands
- DC/Nyquist bin exclusion by default (opt-in processing)
- Phase preservation mode for surgical processing
- Gap handling: Passthrough or UseGlobalDrive for unassigned bins
- Real-time safe (noexcept, allocation in prepare() only)

```cpp
enum class SpectralDistortionMode : uint8_t {
    PerBinSaturate,   // Per-bin waveshaping, natural phase evolution
    MagnitudeOnly,    // Per-bin waveshaping, exact phase preservation
    BinSelective,     // Per-band drive control with crossovers
    SpectralBitcrush  // Magnitude quantization, exact phase preservation
};

enum class GapBehavior : uint8_t {
    Passthrough,      // Unassigned bins pass through unmodified
    UseGlobalDrive    // Unassigned bins use global drive parameter
};

class SpectralDistortion {
    static constexpr size_t kMinFFTSize = 256;
    static constexpr size_t kMaxFFTSize = 8192;
    static constexpr size_t kDefaultFFTSize = 2048;
    static constexpr float kMinDrive = 0.0f;
    static constexpr float kMaxDrive = 10.0f;
    static constexpr float kMinBits = 1.0f;
    static constexpr float kMaxBits = 16.0f;

    void prepare(double sampleRate, size_t fftSize = kDefaultFFTSize) noexcept;
    void reset() noexcept;
    void processBlock(const float* input, float* output, size_t numSamples) noexcept;

    // Mode selection
    void setMode(SpectralDistortionMode mode) noexcept;
    [[nodiscard]] SpectralDistortionMode getMode() const noexcept;

    // Global parameters
    void setDrive(float drive) noexcept;           // [0, 10], 0 = bypass
    void setSaturationCurve(WaveshapeType curve) noexcept;
    void setProcessDCNyquist(bool enabled) noexcept;

    // Bin-selective parameters
    void setLowBand(float freqHz, float drive) noexcept;
    void setMidBand(float lowHz, float highHz, float drive) noexcept;
    void setHighBand(float freqHz, float drive) noexcept;
    void setGapBehavior(GapBehavior mode) noexcept;

    // SpectralBitcrush parameters
    void setMagnitudeBits(float bits) noexcept;    // [1, 16]

    // Query
    [[nodiscard]] size_t latency() const noexcept;  // Returns fftSize
    [[nodiscard]] size_t getFftSize() const noexcept;
    [[nodiscard]] size_t getNumBins() const noexcept;
    [[nodiscard]] bool isPrepared() const noexcept;
};
```

**Parameters:**

| Parameter | Default | Range | Description |
|-----------|---------|-------|-------------|
| mode | PerBinSaturate | enum | Processing mode |
| drive | 1.0 | [0, 10] | Global drive amount (0 = bypass) |
| saturationCurve | Tanh | WaveshapeType | Waveshaping algorithm |
| processDCNyquist | false | bool | Include DC/Nyquist bins |
| magnitudeBits | 16.0 | [1, 16] | Quantization depth for bitcrush |

**Usage Examples:**

```cpp
// Basic per-bin saturation
SpectralDistortion dist;
dist.prepare(44100.0, 2048);
dist.setMode(SpectralDistortionMode::PerBinSaturate);
dist.setDrive(3.0f);
dist.setSaturationCurve(WaveshapeType::Tanh);
dist.processBlock(input, output, numSamples);

// Frequency-selective distortion (bass crushing)
dist.setMode(SpectralDistortionMode::BinSelective);
dist.setLowBand(300.0f, 4.0f);        // Heavy saturation below 300Hz
dist.setMidBand(300.0f, 3000.0f, 2.0f); // Medium 300-3000Hz
dist.setHighBand(3000.0f, 1.0f);      // Clean above 3000Hz
dist.setGapBehavior(GapBehavior::Passthrough);

// Spectral bitcrushing (lo-fi effect)
dist.setMode(SpectralDistortionMode::SpectralBitcrush);
dist.setMagnitudeBits(4.0f);  // 16 quantization levels
```

**Signal Flow:**
```
Input -> [STFT Analysis] -> [Per-Bin Processing] -> [IFFT Synthesis] -> Output
                                   |
         +--------------+----------+-----------+--------------+
         |              |          |           |              |
    PerBinSaturate  MagnitudeOnly  BinSelective  SpectralBitcrush
```

**Dependencies:** Layer 0 (math_constants.h), Layer 1 (stft.h, spectral_buffer.h, spectral_utils.h, waveshaper.h)

---

## ResonatorBank
**Path:** [resonator_bank.h](../../dsp/include/krate/dsp/processors/resonator_bank.h) | **Since:** 0.14.0

Bank of 16 tuned resonant bandpass filters for physical modeling applications. Supports harmonic, inharmonic, and custom tuning modes with per-resonator control of frequency, decay, gain, and Q.

**Use when:**
- Creating physical modeling effects (marimba bars, bells, strings)
- Need tuned resonance added to percussive or noise sources
- Want harmonic series tuning (strings, flutes) or inharmonic (bells, bars)
- Building pitched percussion synthesizers
- Need spectral shaping via global tilt and damping controls

**Features:**
- 16 parallel bandpass resonators using Biquad filters
- Three tuning modes: Harmonic, Inharmonic, Custom frequencies
- Per-resonator control: frequency, decay (RT60), gain (dB), Q factor
- Global damping to scale all decay times proportionally
- Global spectral tilt for brightness/darkness control (-12 to +12 dB/octave)
- Exciter mix for dry/wet blend
- Trigger function for percussive excitation
- Parameter smoothing (20ms) for click-free automation
- Real-time safe (noexcept, no allocations in process)

```cpp
enum class TuningMode : uint8_t { Harmonic, Inharmonic, Custom };

class ResonatorBank {
    static constexpr size_t kMaxResonators = 16;
    static constexpr float kMinResonatorFrequency = 20.0f;
    static constexpr float kMaxResonatorFrequencyRatio = 0.45f;
    static constexpr float kMinResonatorQ = 0.1f;
    static constexpr float kMaxResonatorQ = 100.0f;
    static constexpr float kMinDecayTime = 0.001f;
    static constexpr float kMaxDecayTime = 30.0f;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    // Tuning configuration
    void setHarmonicSeries(float fundamentalHz, int numPartials) noexcept;
    void setInharmonicSeries(float baseHz, float inharmonicity) noexcept;
    void setCustomFrequencies(const float* frequencies, size_t count) noexcept;
    [[nodiscard]] TuningMode getTuningMode() const noexcept;
    [[nodiscard]] size_t getNumActiveResonators() const noexcept;

    // Per-resonator control
    void setFrequency(size_t index, float hz) noexcept;
    void setDecay(size_t index, float seconds) noexcept;
    void setGain(size_t index, float dB) noexcept;
    void setQ(size_t index, float q) noexcept;
    void setEnabled(size_t index, bool enabled) noexcept;
    [[nodiscard]] float getFrequency(size_t index) const noexcept;
    [[nodiscard]] float getDecay(size_t index) const noexcept;
    [[nodiscard]] float getGain(size_t index) const noexcept;
    [[nodiscard]] float getQ(size_t index) const noexcept;
    [[nodiscard]] bool isEnabled(size_t index) const noexcept;

    // Global controls
    void setDamping(float amount) noexcept;          // [0, 1] 0=full decay, 1=silent
    void setExciterMix(float amount) noexcept;       // [0, 1] 0=wet, 1=dry
    void setSpectralTilt(float dBPerOctave) noexcept; // [-12, +12]
    [[nodiscard]] float getDamping() const noexcept;
    [[nodiscard]] float getExciterMix() const noexcept;
    [[nodiscard]] float getSpectralTilt() const noexcept;

    // Trigger
    void trigger(float velocity = 1.0f) noexcept;

    // Processing
    [[nodiscard]] float process(float input) noexcept;
    void processBlock(float* buffer, size_t numSamples) noexcept;

    [[nodiscard]] bool isPrepared() const noexcept;
};
```

| Parameter | Default | Range | Effect |
|-----------|---------|-------|--------|
| frequency | 440 Hz | [20, sampleRate*0.45] | Center frequency per resonator |
| decay | 1.0 s | [0.001, 30] | RT60 decay time per resonator |
| gain | 0 dB | - | Output gain per resonator |
| Q | 10.0 | [0.1, 100] | Quality factor per resonator |
| damping | 0.0 | [0, 1] | Global decay scaling |
| exciterMix | 0.0 | [0, 1] | Dry/wet mix |
| spectralTilt | 0.0 | [-12, +12] | dB/octave with 1kHz pivot |

**Tuning Modes:**

| Mode | Formula | Use Case |
|------|---------|----------|
| Harmonic | f_n = f_0 * n | Strings, flutes, ideal resonators |
| Inharmonic | f_n = f_0 * n * sqrt(1 + B*n^2) | Bells, marimba bars, stiff strings |
| Custom | User-specified frequencies | Experimental tunings, specific instruments |

**Usage Example (Harmonic series):**
```cpp
ResonatorBank bank;
bank.prepare(44100.0);
bank.setHarmonicSeries(440.0f, 8);  // A4 with 8 partials
bank.setDamping(0.2f);               // Light damping

// In audio callback
for (size_t i = 0; i < numSamples; ++i) {
    output[i] = bank.process(input[i]);
}
```

**Usage Example (Percussive trigger):**
```cpp
ResonatorBank bank;
bank.prepare(44100.0);
bank.setInharmonicSeries(110.0f, 0.01f);  // Bell-like partials

// On MIDI note-on
bank.trigger(velocity / 127.0f);

// In audio callback
for (size_t i = 0; i < numSamples; ++i) {
    output[i] = bank.process(0.0f);  // No audio input needed
}
```

**Usage Example (Custom tuning):**
```cpp
ResonatorBank bank;
bank.prepare(44100.0);

// Gamelan-style tuning
std::array<float, 5> pelog = {293.0f, 329.0f, 349.0f, 415.0f, 466.0f};
bank.setCustomFrequencies(pelog.data(), pelog.size());
```

**Utility Functions:**

```cpp
// Convert RT60 decay time to filter Q
[[nodiscard]] float rt60ToQ(float frequency, float rt60Seconds) noexcept;

// Calculate inharmonic partial frequency
[[nodiscard]] float calculateInharmonicFrequency(
    float fundamental, int partial, float inharmonicity) noexcept;

// Calculate spectral tilt gain for a frequency
[[nodiscard]] float calculateTiltGain(
    float frequency, float tiltDbPerOctave) noexcept;
```

**Topology:**
```
                   +------------------------+
                   | Bandpass Resonator 0   |---+
                   +------------------------+   |
                                                |
Input ----+------->| Bandpass Resonator 1   |---+----> [Spectral Tilt] --> [Exciter Mix] --> Output
          |        +------------------------+   |
          |                   ...               |
          |        +------------------------+   |
          +------->| Bandpass Resonator 15  |---+
                   +------------------------+

Each resonator: Input -> [Biquad Bandpass @ freq, Q] -> [Gain] -> [Damping Scale] -> [Tilt Gain]
```

**Dependencies:** Layer 0 (db_utils.h, math_constants.h), Layer 1 (biquad.h, smoother.h)

---

## KarplusStrong
**Path:** [karplus_strong.h](../../dsp/include/krate/dsp/processors/karplus_strong.h) | **Since:** 0.14.0

Karplus-Strong plucked string synthesizer for realistic plucked and bowed string sounds. Implements the classic algorithm with extensions for tone shaping, inharmonicity, and continuous excitation.

**Use when:**
- Creating realistic plucked string sounds (guitar, harp, harpsichord, koto)
- Need sustained/bowed string sounds with infinite sustain capability
- Want piano-like inharmonicity for bell-like or metallic timbres
- Building physical modeling instruments or effects
- Need resonant string response to external audio (sympathetic resonance)

**Features:**
- Allpass fractional delay interpolation for pitch accuracy within 20 cents
- Noise burst excitation with configurable brightness filtering
- Pick position simulation via comb filtering
- Damping control for high-frequency loss (tone darkening)
- Decay time control (RT60) with feedback coefficient limiting
- Inharmonicity (stretch) via allpass dispersion for piano/bell character
- Continuous bowing mode for sustained tones
- Custom excitation signal injection for hybrid sounds
- DC blocking in feedback path
- External audio input for sympathetic resonance
- All methods noexcept for real-time safety

```cpp
class KarplusStrong {
    void prepare(double sampleRate, float minFrequency = 20.0f) noexcept;
    void reset() noexcept;

    // Pitch control
    void setFrequency(float hz) noexcept;           // [minFrequency, Nyquist*0.5]
    void setDecay(float seconds) noexcept;          // RT60 decay time
    void setDamping(float amount) noexcept;         // [0, 1] HF loss
    void setBrightness(float amount) noexcept;      // [0, 1] excitation spectrum
    void setPickPosition(float position) noexcept;  // [0, 1] comb filtering
    void setStretch(float amount) noexcept;         // [0, 1] inharmonicity

    // Excitation
    void pluck(float velocity = 1.0f) noexcept;     // Noise burst
    void bow(float pressure) noexcept;              // Continuous excitation
    void excite(const float* signal, size_t length) noexcept;  // Custom

    // Processing
    [[nodiscard]] float process(float input = 0.0f) noexcept;
    void processBlock(float* output, size_t numSamples) noexcept;
    void processBlock(const float* input, float* output, size_t numSamples) noexcept;
};
```

| Parameter | Default | Range | Effect |
|-----------|---------|-------|--------|
| frequency | 440 Hz | [minFreq, Nyquist*0.5] | Fundamental pitch |
| decay | 1.0 s | [0.001, 60] | RT60 decay time |
| damping | 0.3 | [0, 1] | 0=bright, 1=dark |
| brightness | 1.0 | [0, 1] | Excitation HF content |
| pickPosition | 0.0 | [0, 1] | 0=bridge, 0.5=middle, 1=nut |
| stretch | 0.0 | [0, 1] | 0=harmonic, 1=bell-like |

**Excitation Modes:**

| Mode | Method | Use Case |
|------|--------|----------|
| Pluck | pluck(velocity) | Guitar, harp, harpsichord |
| Bow | bow(pressure) | Sustained strings, drones |
| Custom | excite(signal, length) | Hybrid synthesis, special effects |

**Usage Example (Basic pluck):**
```cpp
KarplusStrong ks;
ks.prepare(44100.0, 20.0f);
ks.setFrequency(440.0f);
ks.setDecay(2.0f);
ks.setDamping(0.3f);

ks.pluck(1.0f);  // Full velocity pluck

// In audio callback
for (size_t i = 0; i < numSamples; ++i) {
    output[i] = ks.process();
}
```

**Usage Example (Sustained bowing):**
```cpp
KarplusStrong ks;
ks.prepare(44100.0, 20.0f);
ks.setFrequency(220.0f);

// In audio callback
for (size_t i = 0; i < numSamples; ++i) {
    ks.bow(0.5f);  // Continuous pressure
    output[i] = ks.process();
}
```

**Usage Example (Piano-like inharmonicity):**
```cpp
KarplusStrong ks;
ks.prepare(44100.0, 20.0f);
ks.setFrequency(440.0f);
ks.setStretch(0.3f);  // Moderate inharmonicity
ks.pluck(1.0f);
```

**Topology:**
```
Excitation (pluck/bow/excite) --> [TwoPoleLP brightness]
                                        |
                                        v
                                  (fills delay line with pick position comb)

Feedback loop:
DelayLine --> OnePoleLP --> Allpass1Pole --> DCBlocker2 --> * feedback --> DelayLine
(allpass)    (damping)     (stretch)        (DC block)
                                        |
                                        v
                                     Output
```

**Dependencies:** Layer 0 (random.h, db_utils.h), Layer 1 (delay_line.h, one_pole.h, two_pole_lp.h, allpass_1pole.h, dc_blocker.h)

---

### WaveguideResonator

**File:** `dsp/include/krate/dsp/processors/waveguide_resonator.h`

**Purpose:** Digital waveguide resonator for flute/pipe-like resonances with configurable end reflections, frequency-dependent loss, dispersion for inharmonicity, and excitation point control.

**When to use this:**
- For modeling blown/sustained pipe and flute resonances
- When you need configurable end reflections (open-open, closed-closed, open-closed)
- For resonant effects with frequency-dependent damping
- When inharmonicity via dispersion is desired (bell-like tones)
- Compare to KarplusStrong for plucked string synthesis

**Public API:**
```cpp
class WaveguideResonator {
public:
    // Lifecycle
    void prepare(double sampleRate, float maxDelaySeconds = 0.1f) noexcept;
    void reset() noexcept;

    // Frequency control (FR-001, FR-002)
    void setFrequency(float hz) noexcept;
    [[nodiscard]] float getFrequency() const noexcept;

    // End reflection control (FR-003, FR-004, FR-005)
    void setEndReflection(float left, float right) noexcept;
    [[nodiscard]] float getLeftReflection() const noexcept;
    [[nodiscard]] float getRightReflection() const noexcept;

    // Loss/damping control (FR-008, FR-009, FR-010)
    void setLoss(float amount) noexcept;
    [[nodiscard]] float getLoss() const noexcept;

    // Dispersion/inharmonicity control (FR-011, FR-012, FR-013)
    void setDispersion(float amount) noexcept;
    [[nodiscard]] float getDispersion() const noexcept;

    // Excitation point control (FR-014, FR-015, FR-016)
    void setExcitationPoint(float position) noexcept;
    [[nodiscard]] float getExcitationPoint() const noexcept;

    // Processing
    [[nodiscard]] float process(float input) noexcept;
    void processBlock(float* buffer, size_t numSamples) noexcept;
    void processBlock(const float* input, float* output, size_t numSamples) noexcept;
};
```

**Key Features:**
- **End Reflections:** Configurable reflection coefficients for left and right ends (-1 to +1)
  - Open-Open (-1, -1): All harmonics, flute-like
  - Closed-Closed (+1, +1): All harmonics, organ pipe
  - Open-Closed (-1, +1): Odd harmonics only, clarinet-like
- **Frequency-Dependent Loss:** OnePoleLP filters simulate air absorption (highs decay faster)
- **Dispersion:** Allpass filter introduces inharmonicity for bell-like tones
- **Excitation Point:** Position affects harmonic content via comb filtering effect

**Usage Example (Basic flute-like resonance):**
```cpp
WaveguideResonator waveguide;
waveguide.prepare(44100.0);

waveguide.setFrequency(440.0f);           // A4 pitch
waveguide.setEndReflection(-1.0f, -1.0f); // Open-open (flute)
waveguide.setLoss(0.1f);                  // Light damping
waveguide.setDispersion(0.0f);            // Pure harmonics
waveguide.setExcitationPoint(0.5f);       // Center excitation

// Excite with noise or impulse
for (size_t i = 0; i < numSamples; ++i) {
    output[i] = waveguide.process(input[i]);
}
```

**Usage Example (Clarinet-like odd harmonics):**
```cpp
WaveguideResonator waveguide;
waveguide.prepare(44100.0);

waveguide.setFrequency(440.0f);           // Set to 2x desired fundamental
waveguide.setEndReflection(-1.0f, +1.0f); // Open-closed (clarinet)
waveguide.setLoss(0.15f);
// Produces odd harmonics only (fundamental at 220 Hz)
```

**Usage Example (Bell-like inharmonic tone):**
```cpp
WaveguideResonator waveguide;
waveguide.prepare(44100.0);

waveguide.setFrequency(440.0f);
waveguide.setEndReflection(-1.0f, -1.0f);
waveguide.setDispersion(0.5f);  // Shifts partials away from harmonics
waveguide.setLoss(0.2f);
```

**Topology:**
```
Input --> [Excitation Point Distribution]
                    |
                    v
              [DelayLine]
                    |
                    v
          [OnePoleLP loss] --> [Allpass1Pole dispersion]
                    |
                    v
      * leftReflection_ * rightReflection_ (combined reflection)
                    |
                    v
          [Feedback to DelayLine]
                    |
                    v
    [Excitation Point Output Tap] --> Output
```

**Dependencies:** Layer 0 (none), Layer 1 (delay_line.h, one_pole.h, allpass_1pole.h, one_pole_smoother.h)

---

## ModalResonator
**Path:** [modal_resonator.h](../../dsp/include/krate/dsp/processors/modal_resonator.h) | **Since:** 0.14.0

Modal resonator modeling vibrating bodies as a sum of decaying sinusoidal modes for physically accurate resonance of complex bodies like bells, bars, and plates.

**Use when:**
- Creating physically accurate resonant bodies (bells, marimba bars, gongs, plates)
- Need independent T60 decay control per mode (not Q-based like ResonatorBank)
- Want material presets for quick timbre selection (Wood, Metal, Glass, Ceramic, Nylon)
- Building percussion synthesizers that respond to velocity
- Need strike excitation with energy accumulation for realistic percussion
- Require precise T60 decay timing (within 10%) for physical modeling

**Differentiators from ResonatorBank:**
- **Oscillator topology:** Two-pole decaying sinusoidal oscillators vs bandpass biquad filters
- **Decay accuracy:** T60 decay time accurate within 10% vs Q-based approximation
- **Strike behavior:** Energy accumulation (multiple strikes add energy) vs trigger impulse
- **Mode count:** 32 modes vs 16 resonators
- **Material presets:** Frequency-dependent decay based on physical material properties

**Features:**
- 32 parallel modes using impulse-invariant two-pole oscillators
- Per-mode control: frequency, T60 decay time, amplitude
- Material presets with frequency-dependent decay (R_k = b1 + b3*f^2)
- Size scaling (inverse frequency relationship for larger/smaller objects)
- Global damping (scales all decay times proportionally)
- Strike excitation with velocity scaling and energy accumulation
- Parameter smoothing (default 20ms) for click-free automation
- Real-time safe (noexcept, zero allocations in process)

```cpp
struct ModalData {
    float frequency;   // Mode frequency in Hz [20, sampleRate * 0.45]
    float t60;         // Decay time in seconds (RT60) [0.001, 30.0]
    float amplitude;   // Mode amplitude [0.0, 1.0]
};

enum class Material : uint8_t { Wood, Metal, Glass, Ceramic, Nylon };

class ModalResonator {
    static constexpr size_t kMaxModes = 32;
    static constexpr float kMinModeFrequency = 20.0f;
    static constexpr float kMaxModeFrequencyRatio = 0.45f;
    static constexpr float kMinModeDecay = 0.001f;
    static constexpr float kMaxModeDecay = 30.0f;
    static constexpr float kMinSizeScale = 0.1f;
    static constexpr float kMaxSizeScale = 10.0f;

    explicit ModalResonator(float smoothingTimeMs = 20.0f) noexcept;
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    // Per-mode control
    void setModeFrequency(int index, float hz) noexcept;
    void setModeDecay(int index, float t60Seconds) noexcept;
    void setModeAmplitude(int index, float amplitude) noexcept;
    void setModes(const ModalData* modes, int count) noexcept;

    // Material presets
    void setMaterial(Material mat) noexcept;

    // Global controls
    void setSize(float scale) noexcept;       // [0.1, 10.0] inverse freq scaling
    void setDamping(float amount) noexcept;   // [0.0, 1.0] decay reduction

    // Excitation
    void strike(float velocity = 1.0f) noexcept;

    // Processing
    [[nodiscard]] float process(float input) noexcept;
    void processBlock(float* buffer, int numSamples) noexcept;

    // Query
    [[nodiscard]] bool isPrepared() const noexcept;
    [[nodiscard]] int getNumActiveModes() const noexcept;
    [[nodiscard]] float getModeFrequency(int index) const noexcept;
    [[nodiscard]] float getModeDecay(int index) const noexcept;
    [[nodiscard]] float getModeAmplitude(int index) const noexcept;
    [[nodiscard]] bool isModeEnabled(int index) const noexcept;
    [[nodiscard]] float getSize() const noexcept;
    [[nodiscard]] float getDamping() const noexcept;
};
```

| Parameter | Default | Range | Effect |
|-----------|---------|-------|--------|
| frequency | 440 Hz | [20, sampleRate*0.45] | Mode center frequency |
| t60 | 1.0 s | [0.001, 30] | Time to decay by 60 dB |
| amplitude | 0.0 | [0, 1] | Mode output level |
| size | 1.0 | [0.1, 10] | Frequency scaling (2.0 = octave down) |
| damping | 0.0 | [0, 1] | Decay reduction (1.0 = instant silence) |

**Material Presets:**

| Material | b1 (Hz) | b3 (s) | Character |
|----------|---------|--------|-----------|
| Wood | 2.0 | 1e-7 | Warm, quick HF decay (marimba-like) |
| Metal | 0.3 | 1e-9 | Bright, sustained (bell-like) |
| Glass | 0.5 | 5e-8 | Bright, ringing (glass bowl-like) |
| Ceramic | 1.5 | 8e-8 | Warm/bright, medium (tile-like) |
| Nylon | 4.0 | 2e-7 | Dull, heavily damped (string-like) |

**Usage Example (Basic percussion):**
```cpp
ModalResonator resonator;
resonator.prepare(44100.0);
resonator.setMaterial(Material::Metal);

// Strike with velocity
resonator.strike(1.0f);

// In audio callback
for (int i = 0; i < numSamples; ++i) {
    output[i] = resonator.process(0.0f);
}
```

**Usage Example (Custom mode configuration):**
```cpp
ModalResonator resonator;
resonator.prepare(44100.0);

// Configure bell-like inharmonic partials
std::array<ModalData, 6> modes = {{
    {440.0f, 3.0f, 1.0f},      // Fundamental
    {687.0f, 2.5f, 0.8f},      // 1.56x (inharmonic)
    {1023.0f, 2.0f, 0.6f},     // 2.33x
    {1479.0f, 1.5f, 0.4f},     // 3.36x
    {2012.0f, 1.0f, 0.3f},     // 4.57x
    {2631.0f, 0.8f, 0.2f}      // 5.98x
}};
resonator.setModes(modes.data(), modes.size());

resonator.strike(0.8f);
```

**Usage Example (Size and damping control):**
```cpp
ModalResonator resonator;
resonator.prepare(44100.0);
resonator.setMaterial(Material::Wood);

// Make it sound like a larger instrument (lower pitch)
resonator.setSize(2.0f);  // Frequencies halved

// Add some dampening (like a muted marimba)
resonator.setDamping(0.3f);  // 30% decay reduction

resonator.strike(1.0f);
```

**Usage Example (Resonant filter effect):**
```cpp
ModalResonator resonator;
resonator.prepare(44100.0);

// Configure resonant modes
resonator.setModeFrequency(0, 440.0f);
resonator.setModeDecay(0, 0.5f);
resonator.setModeAmplitude(0, 1.0f);

// Process audio through the resonator (acts as filter)
for (int i = 0; i < numSamples; ++i) {
    output[i] = resonator.process(input[i]);
}
```

**Topology:**
```
                   +---------------------------+
strike(vel) ---+-->| Mode 0: y[n] = in*amp +   |---+
               |   | a1*y[n-1] - a2*y[n-2]     |   |
               |   +---------------------------+   |
               |                                   |
Input -----+---+-->| Mode 1: two-pole oscillator|---+---> Sum ---> Output
           |   |   +---------------------------+   |
           |   |              ...                  |
           |   |   +---------------------------+   |
           +---+-->| Mode 31: two-pole oscillator|--+
                   +---------------------------+

Each mode: y[n] = input * amplitude + 2*R*cos(theta)*y[n-1] - R^2*y[n-2]
where: R = exp(-6.91 / (T60 * sampleRate)), theta = 2*pi*freq/sampleRate
```

**Performance:** < 1% CPU @ 192kHz for 32 modes (target: 26.7 microseconds per 512-sample block)

**Dependencies:** Layer 0 (db_utils.h, math_constants.h), Layer 1 (smoother.h)

---

## ModalResonatorBank
**Path:** [modal_resonator_bank.h](../../dsp/include/krate/dsp/processors/modal_resonator_bank.h) | **Since:** Spec 127

Bank of up to 96 parallel damped coupled-form resonators for modal synthesis. Conforms to the `IResonator` interface (Spec 129), enabling interchangeable use with `WaveguideString` in the Innexus voice engine. Uses the Gordon-Smith damped coupled-form topology with SoA (Structure of Arrays) layout, Chaigne-Lambourg frequency-dependent damping (b3 coefficient), stiff-string/scatter inharmonicity warping, and transient emphasis excitation conditioning. Designed for physically-motivated resonance driven by analyzed harmonic content in the Innexus resynthesis pipeline.

```cpp
namespace Krate::DSP {

class ModalResonatorBank : public IResonator {
    static constexpr size_t kMaxModes = 96;

    // Lifecycle
    ModalResonatorBank() noexcept = default;
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    // Mode configuration - full reset with new mode set
    void setModes(const HarmonicFrame& frame,
                  float damping, float inharmonicity) noexcept;

    // Mode update - smooth coefficient transition for existing modes
    void updateModes(const HarmonicFrame& frame,
                     float damping, float inharmonicity) noexcept;

    // Processing
    [[nodiscard]] float processSample(float excitation) noexcept;
    [[nodiscard]] float processSample(float excitation, float decayScale) noexcept;
    void processBlock(const float* input, float* output,
                      size_t numSamples) noexcept;
    void processBlock(const float* input, float* output,
                      size_t numSamples, float decayScale) noexcept;

    // IResonator interface (Spec 129)
    void setFrequency(float f0) noexcept override;
    void setDecay(float t60) noexcept override;
    void setBrightness(float brightness) noexcept override;
    [[nodiscard]] float process(float excitation) noexcept override;
    [[nodiscard]] float getControlEnergy() const noexcept override;
    [[nodiscard]] float getPerceptualEnergy() const noexcept override;
    void silence() noexcept override;

    // Maintenance
    void flushSilentModes() noexcept;

    // Queries
    [[nodiscard]] int getNumActiveModes() const noexcept;
    [[nodiscard]] int getNumModes() const noexcept;           // Spec 140: total configured modes
    [[nodiscard]] float getModeFrequency(int k) const noexcept; // Spec 140: recovered from epsilon
    [[nodiscard]] bool isPrepared() const noexcept;
};

} // namespace Krate::DSP
```

**When to use:**
- Use when you need physically-motivated resonance driven by analyzed harmonic content
- Designed for 96-mode SIMD operation with SoA layout
- Modal synthesis of vibrating bodies driven by arbitrary excitation signals
- Innexus physical modelling path: residual signal drives the resonator bank to produce physically plausible textures

**Differentiators from existing alternatives:**
- **ModalResonator** (32-mode biquad, material presets): Uses impulse-invariant two-pole oscillators with T60 decay, strike-based excitation. Fixed material models (Wood, Metal, Glass, etc.). Designed for percussion synthesis.
- **ResonatorBank** (16 bandpass filters with Q control): Uses biquad bandpass topology. Q-based resonance control. Designed for spectral filtering/formant shaping.
- **ModalResonatorBank** (this class, 96-mode damped coupled-form): Uses Gordon-Smith coupled-form with frequency-dependent damping. Driven by HarmonicFrame partial data. Designed for analysis-driven physical modelling at scale with SIMD optimization.

**Key features:**
- **Gordon-Smith damped coupled-form**: `s_new = R * (s + eps * c) + gain * input`, `c_new = R * (c - eps * s_new)` -- amplitude-stable per-sample resonance
- **SoA layout**: All mode state stored in aligned `std::array<float, 96>` arrays for cache-line efficiency and SIMD readiness
- **Chaigne-Lambourg damping**: Frequency-dependent decay via `b3 * f^2` term -- higher modes decay faster, matching physical material behavior
- **Scatter inharmonicity**: Stiff-string frequency warping `f_n = n * f0 * sqrt(1 + B * n^2)` stretches upper partials for metallic/bell-like timbres
- **Transient emphasis**: Envelope follower boosts excitation transients for attack clarity
- **Mode culling**: Inactive modes (below silence threshold) are skipped in the inner loop
- **Coefficient smoothing**: 2ms one-pole smoothing on epsilon/radius/gain prevents clicks during mode transitions
- **Output safety**: `softClip()` applied to final output to prevent overflow
- **Mallet choke (decayScale overload)**: `processSample(excitation, decayScale)` applies a multiplicative decay scale (0.0-1.0) to all mode radii, enabling rapid damping for retrigger choke. When `decayScale < 1.0`, each mode's effective radius is reduced by `pow(radius, 1/decayScale)`, causing accelerated exponential decay while preserving relative damping between modes. The single-argument `processSample(excitation)` delegates to the two-argument overload with `decayScale = 1.0f` (no effect). Used by InnexusVoice choke envelope on note retrigger.

**Bowed-mode velocity taps (Spec 130):** 8 narrow bandpass filters (Q~50) extract velocity signals from the first 8 active modes for bow coupling. Activated via `setBowModeActive(bool)` and positioned via `setBowPosition(float)`. When active, `getFeedbackVelocity()` returns a harmonically-weighted sum of the 8 BPF outputs (weight = 1/n for mode n), enabling the `BowExciter` to receive frequency-aware feedback from modal resonance. BPF center frequencies track mode frequencies automatically on `setModes()`/`updateModes()`. Taps add ~224 bytes per instance (8 biquad states) and ~40 FLOPs/sample when active. Inactive by default (zero overhead when not bowing).

**Performance:** 96 modes per voice, ~5 FLOPs per mode per sample. Target: < 5% single core for 96 modes x 8 voices at 44.1 kHz.

**Mode frequency accessor (Spec 140):** `getModeFrequency(k)` recovers a mode's resonant frequency from the stored Gordon-Smith epsilon coefficient via `f = asin(eps * 0.5) * sampleRate / pi`. Used by Membrum's cross-pad coupling to probe the first N modes of a source pad's resonator and build a `SympatheticPartialInfo` for the coupling engine. Returns 0 for out-of-range indices or if the bank is not yet prepared. `getNumModes()` returns the currently configured mode count (distinct from `getNumActiveModes()` which counts non-silent modes).

**Dependencies:** Layer 0 (dsp_utils.h softClip, math_constants.h), Layer 2 (harmonic_types.h for HarmonicFrame/Partial/kMaxPartials, iresonator.h for IResonator interface)

---

## IResonator
**Path:** [iresonator.h](../../dsp/include/krate/dsp/processors/iresonator.h) | **Since:** Spec 129

Shared interface for interchangeable resonator types in the Innexus voice engine. Defines the contract that both `ModalResonatorBank` and `WaveguideString` implement, enabling the voice engine to switch between resonator types through a common API with click-free crossfade.

```cpp
namespace Krate::DSP {

class IResonator {
    virtual ~IResonator() = default;

    // Configuration
    virtual void prepare(double sampleRate) noexcept = 0;
    virtual void setFrequency(float f0) noexcept = 0;
    virtual void setDecay(float t60) noexcept = 0;
    virtual void setBrightness(float brightness) noexcept = 0;

    // Processing
    [[nodiscard]] virtual float process(float excitation) noexcept = 0;

    // Energy followers (dual EMA: 5ms control, 30ms perceptual)
    [[nodiscard]] virtual float getControlEnergy() const noexcept = 0;
    [[nodiscard]] virtual float getPerceptualEnergy() const noexcept = 0;

    // State management
    virtual void silence() noexcept = 0;

    // Phase 4 bow coupling readiness (default returns 0.0f)
    [[nodiscard]] virtual float getFeedbackVelocity() const noexcept;
};

} // namespace Krate::DSP
```

**When to use:**
- Any new resonator type in Innexus must implement this interface
- Voice engine uses `IResonator*` to address whichever resonator is active
- Crossfade logic uses `getPerceptualEnergy()` for gain matching between types
- Phase 4 bow model will use `getFeedbackVelocity()` for coupling

**Design decisions (FR-020 through FR-022):**
- **No noteOn/noteOff**: Voice engine owns note lifecycle; resonator just processes samples
- **No setParameter(int, float)**: Named setters preserve type safety
- **Energy at output tap**: Automatic perceptual scale via dual EMA followers
- **getFeedbackVelocity() default**: Returns 0.0f in Phase 3; waveguide overrides for Phase 4 bow readiness

**Dependencies:** None (pure interface)

---

## WaveguideString
**Path:** [waveguide_string.h](../../dsp/include/krate/dsp/processors/waveguide_string.h) | **Since:** Spec 129

Digital waveguide string resonator with Extended Karplus-Strong (EKS) foundations. Implements the `IResonator` interface. Uses a delay-line feedback loop with weighted one-zero loss filter, DC blocker, 4-section first-order allpass dispersion cascade (Fletcher inharmonicity), soft clipper for nonlinear stability, and shaped noise burst excitation with pick-position comb filter. Velocity wave convention for Phase 4 bow readiness.

```cpp
namespace Krate::DSP {

class WaveguideString : public IResonator {
    // Constants
    static constexpr int kMaxDispersionSections = 4;
    static constexpr size_t kMinDelaySamples = 4;
    static constexpr float kDefaultPickPosition = 0.13f;

    // Lifecycle
    WaveguideString() noexcept = default;
    void prepare(double sampleRate) noexcept override;

    // IResonator interface
    void setFrequency(float f0) noexcept override;
    void setDecay(float t60) noexcept override;
    void setBrightness(float brightness) noexcept override;
    [[nodiscard]] float process(float excitation) noexcept override;
    [[nodiscard]] float getControlEnergy() const noexcept override;
    [[nodiscard]] float getPerceptualEnergy() const noexcept override;
    void silence() noexcept override;
    [[nodiscard]] float getFeedbackVelocity() const noexcept override;

    // Waveguide-specific configuration
    void setStiffness(float stiffness) noexcept;    // [0, 1] -> B inharmonicity
    void setPickPosition(float position) noexcept;   // [0, 1] normalized position

    // Note lifecycle (voice engine calls these, not part of IResonator)
    void noteOn(float f0Hz, float velocity) noexcept;
    void prepareVoice(double sampleRate) noexcept;

    // Scattering junction (Phase 3: PluckJunction; Phase 4: BowJunction)
    struct ScatteringJunction { /* ... */ };
    struct PluckJunction : ScatteringJunction { /* ... */ };
};

} // namespace Krate::DSP
```

**Signal flow:**
```
excitation -> (+) -> soft clip -> [delay line] -> [dispersion x4]
               ^                                       |
               |<-- output (velocity wave)             v
               |                                 [tuning allpass]
               |                                       |
               v                                       v
               +---- DC blocker <---- loss filter <----+
```

**When to use:**
- Plucked/struck string timbres (guitar, harp, hammered dulcimer) in Innexus
- Alternative to ModalResonatorBank when wave-propagation character is desired
- Future bow model via BowJunction (Phase 4) for sustained string timbres

**Key features:**
- **Weighted one-zero loss filter**: Frequency-dependent damping controlled by brightness parameter
- **4-section allpass dispersion**: Fletcher inharmonicity `f_n = n * f0 * sqrt(1 + B * n^2)` for stiff-string partial stretching
- **Pick-position comb filter**: Spectral nulls at harmonics that are integer multiples of 1/beta
- **Stiffness frozen at note onset**: Dispersion coefficients locked per-note (FR-010)
- **Pick position frozen at note onset**: Comb filter applied to excitation only (FR-015)
- **Dual energy followers**: 5ms control + 30ms perceptual for crossfade gain matching
- **Soft clipper**: tanh nonlinearity prevents energy explosion
- **DC blocker**: 3.5 Hz in-loop highpass prevents DC accumulation. Positioned after the bow junction output (Spec 130, FR-021) so that DC offset from friction nonlinearity is removed before re-entering the delay line, while preserving the DC-free feedback velocity signal used by `BowExciter`
- **Log2-domain frequency smoothing**: Perceptually uniform pitch transitions (FR-033)

**Performance:** Single string per voice, < 50ms for 8 voices processing 1 second of audio at 44.1 kHz (SC-013).

**Dependencies:** Layer 0 (XorShift32, dsp_utils.h), Layer 1 (DelayLine, Biquad, DCBlocker, Smoother), Layer 2 (IResonator)

---

## ImpactExciter
**Path:** [impact_exciter.h](../../dsp/include/krate/dsp/processors/impact_exciter.h) | **Since:** Spec 128

Hybrid pulse+noise impact excitation burst generator for physical modelling. Produces short percussive attacks (mallet strikes, plucks) from MIDI note-on events. Output feeds ModalResonatorBank to create struck-object sounds.

```cpp
namespace Krate::DSP {

class ImpactExciter {
    // Lifecycle
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    // Trigger a new impact burst
    void trigger(float velocity, float hardness, float mass,
                 float brightness, float position, float f0Hz) noexcept;

    // Per-sample processing (returns 0.0 when inactive)
    [[nodiscard]] float process() noexcept;

    // Block convenience wrapper
    void processBlock(float* output, int numSamples) noexcept;

    // State queries
    [[nodiscard]] bool isActive() const noexcept;
};

} // namespace Krate::DSP
```

**Sub-systems:**
1. **Asymmetric pulse**: Raised-sine pulse with hardness-controlled gamma shaping
2. **Micro-bounce**: Secondary attenuated pulse for realistic mallet contact
3. **Noise texture**: XorShift32-driven white noise with one-pole pinking filter (b=0.9)
4. **Per-trigger variation**: Deterministic randomization of pulse width, bounce timing, noise mix
5. **Hardness SVF filter**: SVF lowpass controlled by brightness parameter
6. **Velocity coupling**: Amplitude and pulse-width scaling from MIDI velocity
7. **Strike position comb filter**: DelayLine-based `1 - z^(-D)` comb for tonal shaping
8. **Energy capping**: Exponential-decay accumulator prevents energy explosion on rapid retrigger

**When to use:**
- Physical modelling percussion: mallet, pluck, or struck-object excitation
- Any pipeline where ModalResonatorBank needs a percussive driving signal
- Innexus instrument physical model path (ExciterType::Impact)

**Design notes:**
- Non-copyable (owns SVF + DelayLine state)
- Per-voice instance: each voice holds its own ImpactExciter
- Early-out optimization: `process()` returns 0 immediately when no burst is active
- Comb filter skipped when position = 0.0 (default)

**Dependencies:** Layer 0 (XorShift32, dsp_utils.h), Layer 1 (SVF, DelayLine)

---

## BowExciter
**Path:** [bow_exciter.h](../../dsp/include/krate/dsp/processors/bow_exciter.h) | **Since:** Spec 130

STK power-law stick-slip friction exciter for continuous physical modelling. Models the interaction between a bow and a resonating body, producing sustained tones through friction-driven excitation. Takes continuous feedback velocity from a resonator (via `IResonator::getFeedbackVelocity()`) and outputs excitation force. Contains internal state for bow velocity, rosin character jitter (0.7 Hz LFO + filtered noise), bow hair low-pass filter (8 kHz), and energy-aware gain control.

```cpp
namespace Krate::DSP {

class BowExciter {
    // Constants
    static constexpr float kDefaultPressure = 0.3f;
    static constexpr float kDefaultSpeed = 0.5f;
    static constexpr float kDefaultPosition = 0.13f;
    static constexpr float kHairLpfCutoff = 8000.0f;   // Hz
    static constexpr float kRosinLfoRate = 0.7f;        // Hz
    static constexpr float kRosinLfoDepth = 0.003f;
    static constexpr float kRosinNoiseDepth = 0.001f;

    // Lifecycle
    BowExciter() noexcept = default;
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    // Note events
    void trigger(float velocity) noexcept;
    void release() noexcept;

    // Per-sample processing
    [[nodiscard]] float process(float feedbackVelocity) noexcept;

    // Parameter setters
    void setPressure(float pressure) noexcept;   // [0, 1] friction slope
    void setSpeed(float speed) noexcept;         // [0, 1] velocity ceiling
    void setPosition(float position) noexcept;   // [0, 1] bridge-to-fingerboard
    void setEnvelopeValue(float envelopeValue) noexcept;  // ADSR drives acceleration
    void setResonatorEnergy(float energy) noexcept;       // energy-aware gain

    // Queries
    [[nodiscard]] bool isActive() const noexcept;
    [[nodiscard]] bool isPrepared() const noexcept;
};

} // namespace Krate::DSP
```

**When to use:**
- Continuous bowed string or bar excitation (violin, cello, bowed metal)
- Any pipeline where a resonator with `getFeedbackVelocity()` needs sustained driving force
- Innexus instrument physical model path (`ExciterType::Bow`)
- Requires a resonator implementing `IResonator` with `getFeedbackVelocity()` for closed-loop feedback coupling

**Key features:**
- **STK power-law friction**: `reflCoeff = clamp(1/(x^4), 0.01, 0.98)` where `x = |deltaV * slope + offset| + 0.75` -- branchless per-sample friction computation (~4 muls + 1 fabs + 1 clamp)
- **Rosin character jitter**: 0.7 Hz sine LFO (depth 0.003) + highpass-filtered noise (depth 0.001, cutoff 200 Hz) prevents mechanical repetition
- **Bow hair low-pass filter**: 8 kHz OnePoleLP smooths friction output for realistic high-frequency rolloff
- **Energy-aware gain control**: EMA energy tracker compares resonator energy against velocity-derived target; reduces bow force when energy exceeds target to prevent runaway oscillation
- **ADSR-driven acceleration**: Envelope output is integrated (accumulated) to bow velocity -- envelope controls acceleration, not velocity directly
- **Position impedance**: `sin(pi * position)` geometric scaling of excitation force based on bow-to-bridge distance
- **Early-out optimization**: `process()` returns 0 immediately when bow is inactive

**Design notes:**
- Non-copyable, movable (owns LFO + OnePoleLP state)
- Per-voice instance: each InnexusVoice holds its own BowExciter
- Unified exciter interface: `process(float feedbackVelocity)` matches ImpactExciter and ResidualSynthesizer conventions (Spec 130, FR-015/FR-016)

**Performance:** ~4 muls + 1 fabs + 1 clamp per sample for friction core. Target: < 0.5% single core per voice at 44.1 kHz.

**Dependencies:** Layer 0 (XorShift32, dsp_utils.h), Layer 1 (OnePoleLP, LFO)

---

## BodyResonance
**Path:** [body_resonance.h](../../dsp/include/krate/dsp/processors/body_resonance.h) | **Since:** Spec 131

Hybrid modal bank + FDN post-resonator body coloring for instrument body simulation. Takes the output of a modal or waveguide resonator and applies the resonant character of an instrument body (violin, guitar, cello). Internal signal chain: coupling EQ (2 biquads) -> first-order crossover LP/HP split -> 8 parallel impulse-invariant modal biquads (LP path) + 4-line Hadamard FDN with Jot absorption filters (HP path) -> recombination -> 12 dB/oct radiation HPF -> dry/wet mix. Three parameters: body size (interpolates between violin/guitar/cello modal presets), material (wood vs metal damping character), and mix.

```cpp
namespace Krate::DSP {

class BodyResonance {
public:
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    [[nodiscard]] bool isPrepared() const noexcept;
    void setParams(float size, float material, float mix) noexcept;
    [[nodiscard]] float process(float input) noexcept;
    void processBlock(const float* input, float* output, size_t numSamples) noexcept;
};

} // namespace Krate::DSP
```

**When to use:**
- Post-resonator coloring stage in physical modelling instruments (e.g., after ModalResonatorBank or WaveguideString)
- Adding instrument body character (violin, guitar, cello) to synthesized excitation+resonator output
- Controlled body size/material sweeps with artifact-free parameter smoothing (pole/zero domain interpolation)

**Key design decisions:**
- **CrossoverFilter was NOT reused**: The existing `CrossoverLR4` provides 24 dB/oct (Linkwitz-Riley 4th order), but the body resonance spec requires a 6 dB/oct first-order crossover for the modal/FDN band split. A simple inline one-pole filter is used instead.
- **Header-only**: All implementation in the header for zero-cost integration
- **Energy passive**: Gain normalization ensures `sum(|gain_i|) <= 1.0` across all parameter settings
- **Impulse-invariant biquad design**: Modal bank uses R/theta pole placement for physically-informed resonance
- **Pole/zero domain smoothing**: Per-block exponential interpolation of (R, theta) pairs prevents zipper noise during parameter changes

**Performance:** ~8 biquad evaluations + 4-line FDN per sample. Target: < 0.5% single core per voice at 44.1 kHz.

**Dependencies:** Layer 0 (math_constants.h), Layer 1 (Biquad, OnePoleSmoother)

---

## StochasticFilter
**Path:** [stochastic_filter.h](../../dsp/include/krate/dsp/processors/stochastic_filter.h) | **Since:** 0.15.0

Filter with stochastically varying parameters (cutoff, Q, type) for experimental sound design and evolving textures.

**Use when:**
- Creating evolving pad textures with organic filter movement (Walk mode)
- Building glitch effects with sudden random filter changes (Jump mode)
- Need complex, non-repeating modulation patterns (Lorenz chaotic attractor)
- Want smooth, coherent random modulation (Perlin noise)
- Experimenting with random filter type switching

**Features:**
- Four random modulation modes: Walk (Brownian), Jump (discrete), Lorenz (chaotic), Perlin (coherent noise)
- Randomizable cutoff (octave-based range), resonance (Q), and filter type
- Independent enable/disable for each randomizable parameter
- Deterministic seeding for reproducible behavior
- Click-free transitions via parameter smoothing and parallel crossfade (type switching)
- Control-rate updates (32 samples) for CPU efficiency
- Uses TPT SVF for modulation stability

```cpp
enum class RandomMode : uint8_t { Walk, Jump, Lorenz, Perlin };

namespace FilterTypeMask {
    constexpr uint8_t Lowpass = 0x01, Highpass = 0x02, Bandpass = 0x04;
    constexpr uint8_t Notch = 0x08, Allpass = 0x10, Peak = 0x20;
    constexpr uint8_t LowShelf = 0x40, HighShelf = 0x80, All = 0xFF;
}

class StochasticFilter {
    static constexpr float kMinChangeRate = 0.01f;
    static constexpr float kMaxChangeRate = 100.0f;
    static constexpr float kDefaultChangeRate = 1.0f;
    static constexpr float kMinSmoothing = 0.0f;
    static constexpr float kMaxSmoothing = 1000.0f;
    static constexpr float kDefaultSmoothing = 50.0f;
    static constexpr float kMinOctaveRange = 0.0f;
    static constexpr float kMaxOctaveRange = 8.0f;
    static constexpr size_t kControlRateInterval = 32;

    void prepare(double sampleRate, size_t maxBlockSize) noexcept;
    void reset() noexcept;
    [[nodiscard]] float process(float input) noexcept;
    void processBlock(float* buffer, size_t numSamples) noexcept;

    // Mode selection
    void setMode(RandomMode mode) noexcept;
    [[nodiscard]] RandomMode getMode() const noexcept;

    // Randomization enable
    void setCutoffRandomEnabled(bool enabled) noexcept;
    void setResonanceRandomEnabled(bool enabled) noexcept;
    void setTypeRandomEnabled(bool enabled) noexcept;

    // Base parameters
    void setBaseCutoff(float hz) noexcept;
    void setBaseResonance(float q) noexcept;
    void setBaseFilterType(SVFMode type) noexcept;

    // Ranges
    void setCutoffOctaveRange(float octaves) noexcept;  // [0, 8]
    void setResonanceRange(float range) noexcept;       // [0, 1]
    void setEnabledFilterTypes(uint8_t mask) noexcept;  // FilterTypeMask bitmask

    // Control
    void setChangeRate(float hz) noexcept;              // [0.01, 100]
    void setSmoothingTime(float ms) noexcept;           // [0, 1000]
    void setSeed(uint32_t seed) noexcept;

    [[nodiscard]] bool isPrepared() const noexcept;
    [[nodiscard]] double sampleRate() const noexcept;
};
```

| Mode | Character | Use Case |
|------|-----------|----------|
| Walk | Smooth drift, bounded | Evolving pad textures |
| Jump | Discrete, sudden | Glitch effects, rhythmic chaos |
| Lorenz | Chaotic, non-repeating | Complex evolving modulation |
| Perlin | Smooth, band-limited | Organic coherent movement |

**Usage Example (Evolving pad with Walk mode):**
```cpp
StochasticFilter filter;
filter.prepare(44100.0, 512);
filter.setMode(RandomMode::Walk);
filter.setCutoffRandomEnabled(true);
filter.setBaseCutoff(1000.0f);
filter.setCutoffOctaveRange(2.0f);  // +/- 2 octaves
filter.setChangeRate(1.0f);         // 1 Hz drift rate
filter.setSeed(42);                 // Reproducible

// In audio callback
filter.processBlock(buffer, numSamples);
```

**Usage Example (Glitchy rhythm with Jump mode):**
```cpp
StochasticFilter filter;
filter.prepare(44100.0, 512);
filter.setMode(RandomMode::Jump);
filter.setCutoffRandomEnabled(true);
filter.setBaseCutoff(2000.0f);
filter.setCutoffOctaveRange(4.0f);
filter.setChangeRate(8.0f);         // 8 jumps per second
filter.setSmoothingTime(20.0f);     // Click-free

filter.processBlock(buffer, numSamples);
```

**Topology:**
```
                    +-------------------+
                    | Random Generator  |
                    | (Walk/Jump/Lorenz/|
                    |  Perlin based on  |
                    |  mode + seed)     |
                    +-------------------+
                            |
                    +-------v-------+
                    | Modulation    |
                    | Scaling       |
                    | (octave/range)|
                    +---------------+
                            |
                    +-------v-------+       +-------+
                    | Parameter     |<------| One-  |
                    | Smoother      |       | Pole  |
                    +---------------+       +-------+
                            |
                            v
Input -----> [FilterA (SVF)] --+---> Output
                               |
                  (when transitioning types)
                               |
             [FilterB (SVF)] --+
                  (crossfade)
```

**Performance:** < 0.5% CPU @ 44.1kHz stereo per instance (control-rate updates every 32 samples)

**Dependencies:** Layer 0 (random.h), Layer 1 (svf.h, smoother.h)

---

## SelfOscillatingFilter
**Path:** [self_oscillating_filter.h](../../dsp/include/krate/dsp/processors/self_oscillating_filter.h) | **Since:** 0.13.0

Melodically playable self-oscillating filter using LadderFilter for sine-wave generation from filter resonance.

**Use when:**
- Creating oscillator-like effects from filter resonance (analog synth technique)
- Need MIDI-controlled melodic filter (noteOn/noteOff with velocity)
- Building filter ping effects (transient excitation of resonant filter)
- Want configurable attack/release envelope for shaped oscillation
- Need glide/portamento for pitch sweeps between notes

**Do NOT use when:**
- You just need a standard filter (use LadderFilter or SVF directly)
- You need polyphony (this is monophonic - use multiple instances)
- You need precise waveform shape (this produces sine-like, not pure sine)

**Features:**
- Self-oscillation at resonance >= 0.95 (normalized 0-1 maps to LadderFilter 0-4)
- MIDI control: noteOn(midiNote, velocity), noteOff() with 12-TET tuning
- Configurable attack (0-20ms) and release (10-2000ms) envelope
- Glide/portamento (0-5000ms) with linear frequency ramp
- External input mixing for filter ping effects
- Wave shaping via soft saturation (tanh, 1x-3x gain)
- Output level control (-60 to +6 dB)
- DC blocking for clean output

```cpp
class SelfOscillatingFilter {
    // Constants
    static constexpr float kMinFrequency = 20.0f;
    static constexpr float kMaxFrequency = 20000.0f;
    static constexpr float kMinAttackMs = 0.0f;
    static constexpr float kMaxAttackMs = 20.0f;
    static constexpr float kMinReleaseMs = 10.0f;
    static constexpr float kMaxReleaseMs = 2000.0f;
    static constexpr float kMinGlideMs = 0.0f;
    static constexpr float kMaxGlideMs = 5000.0f;
    static constexpr float kMinLevelDb = -60.0f;
    static constexpr float kMaxLevelDb = 6.0f;

    // Lifecycle
    void prepare(double sampleRate, int maxBlockSize) noexcept;
    void reset() noexcept;

    // Processing (real-time safe, noexcept)
    [[nodiscard]] float process(float externalInput) noexcept;
    void processBlock(float* buffer, size_t numSamples) noexcept;

    // MIDI control
    void noteOn(int midiNote, int velocity) noexcept;  // velocity 0 = noteOff
    void noteOff() noexcept;

    // Parameters (smoothed for click-free changes)
    void setFrequency(float hz) noexcept;           // [20, 20000] or sampleRate*0.45
    void setResonance(float amount) noexcept;       // [0.0, 1.0], >= 0.95 for self-osc
    void setGlide(float ms) noexcept;               // [0, 5000] portamento time
    void setAttack(float ms) noexcept;              // [0, 20] envelope attack
    void setRelease(float ms) noexcept;             // [10, 2000] envelope release
    void setExternalMix(float mix) noexcept;        // [0, 1] 0=osc only, 1=ext only
    void setWaveShape(float amount) noexcept;       // [0, 1] soft saturation
    void setOscillationLevel(float dB) noexcept;    // [-60, +6] output level

    // Getters
    [[nodiscard]] float getFrequency() const noexcept;
    [[nodiscard]] float getResonance() const noexcept;
    [[nodiscard]] float getGlide() const noexcept;
    [[nodiscard]] float getAttack() const noexcept;
    [[nodiscard]] float getRelease() const noexcept;
    [[nodiscard]] float getExternalMix() const noexcept;
    [[nodiscard]] float getWaveShape() const noexcept;
    [[nodiscard]] float getOscillationLevel() const noexcept;
    [[nodiscard]] bool isOscillating() const noexcept;  // UI feedback
};
```

| Parameter | Default | Range | Effect |
|-----------|---------|-------|--------|
| frequency | 440 Hz | [20, 20000] | Oscillation/cutoff frequency |
| resonance | 1.0 | [0, 1] | >= 0.95 enables self-oscillation |
| glide | 0 ms | [0, 5000] | Portamento between notes |
| attack | 0 ms | [0, 20] | Envelope attack time |
| release | 500 ms | [10, 2000] | Envelope release time |
| externalMix | 0.0 | [0, 1] | Blend oscillation with external input |
| waveShape | 0.0 | [0, 1] | Soft saturation amount (tanh) |
| level | 0 dB | [-60, +6] | Output level |

**Usage Example (Pure oscillator):**
```cpp
SelfOscillatingFilter filter;
filter.prepare(44100.0, 512);
filter.setResonance(1.0f);  // Enable self-oscillation
filter.setFrequency(440.0f);

// Process as pure oscillator (no external input)
for (size_t i = 0; i < numSamples; ++i) {
    output[i] = filter.process(0.0f);
}
```

**Usage Example (MIDI-controlled melodic filter):**
```cpp
SelfOscillatingFilter filter;
filter.prepare(44100.0, 512);
filter.setResonance(1.0f);
filter.setGlide(50.0f);   // 50ms portamento
filter.setAttack(5.0f);   // 5ms attack
filter.setRelease(300.0f); // 300ms release

// On MIDI noteOn event
filter.noteOn(60, 100);  // C4, velocity 100

// In audio callback
for (size_t i = 0; i < numSamples; ++i) {
    output[i] = filter.process(0.0f);
}

// On MIDI noteOff event
filter.noteOff();
```

**Usage Example (Filter ping):**
```cpp
SelfOscillatingFilter filter;
filter.prepare(44100.0, 512);
filter.setResonance(0.9f);    // High but below self-oscillation
filter.setFrequency(1000.0f);
filter.setExternalMix(1.0f);  // Process external input

// Process transient audio (drum hits, etc.)
for (size_t i = 0; i < numSamples; ++i) {
    output[i] = filter.process(input[i]);
}
```

**Topology:**
```
                    +-------------+
   External Input ->| Mix Control |--+
                    +-------------+  |
                                     v
                    +-------------+  |  +-------------+
   (self-osc) ----->|   Ladder    |--+->|  DC Block   |
                    |   Filter    |     +-------------+
                    +-------------+            |
                           ^                   v
                           |            +-------------+
                    Cutoff (from glide) | Wave Shape  |
                    Resonance (fixed    +-------------+
                     at ~3.95 for osc)         |
                                               v
                                        +-------------+
                                        |  Envelope   |
                                        |    * Gain   |
                                        +-------------+
                                               |
                                               v
                                        +-------------+
                                        | Level Gain  |
                                        +-------------+
                                               |
                                               v
                                            Output
```

**Gotchas:**
- Resonance mapping: User 0-1 maps to LadderFilter 0-4 with special handling above 0.95
- Self-oscillation frequency may differ slightly from cutoff due to ladder topology phase shift
- Per-sample cutoff updates required for accurate pitch during glide (FR-004)
- DC blocker required after filter to remove oscillation DC offset

**Performance:** < 0.5% CPU @ 44.1kHz stereo (2 instances) per Layer 2 budget

**Dependencies:** Layer 0 (midi_utils.h, db_utils.h, fast_math.h), Layer 1 (ladder_filter.h, dc_blocker.h, smoother.h)

---

## SampleHoldFilter
**Path:** [sample_hold_filter.h](../../dsp/include/krate/dsp/processors/sample_hold_filter.h) | **Since:** 0.13.0

Sample & Hold filter processor that samples and holds filter parameters at configurable intervals, creating stepped modulation effects.

**Use when:**
- Creating rhythmic, stepped filter patterns synchronized to a clock
- Building audio-reactive filter effects that respond to transients (drum hits, etc.)
- Need random/generative stepped modulation with probability control
- Want multi-dimensional spatial modulation (cutoff + Q + pan sampling)
- Creating distinctive "stepped" sound moving in time with music

**Do NOT use when:**
- You need continuous/smooth filter modulation (use StochasticFilter with Walk mode)
- You only need basic filter without modulation (use SVF directly)
- You need complex LFO shapes (use ModulationMatrix with LFO)

**Features:**
- Three trigger modes: Clock (regular intervals), Audio (transient detection), Random (probability-based)
- Four sample sources per parameter: LFO, Random, Envelope, External
- Per-parameter independent source selection (cutoff from LFO, Q from Random, pan from Envelope)
- Stereo processing with symmetric pan offset formula for spatial modulation
- Slew limiting for smooth transitions (0-500ms) applied only to sampled values
- Sample-accurate timing across buffer boundaries
- Deterministic seeding for reproducible random sequences
- Real-time safe: all process methods noexcept, zero allocations

```cpp
enum class TriggerSource : uint8_t { Clock, Audio, Random };
enum class SampleSource : uint8_t { LFO, Random, Envelope, External };

class SampleHoldFilter {
    // Constants
    static constexpr float kMinHoldTimeMs = 0.1f;
    static constexpr float kMaxHoldTimeMs = 10000.0f;
    static constexpr float kMinSlewTimeMs = 0.0f;
    static constexpr float kMaxSlewTimeMs = 500.0f;
    static constexpr float kMinLFORate = 0.01f;
    static constexpr float kMaxLFORate = 20.0f;
    static constexpr float kMinCutoffOctaves = 0.0f;
    static constexpr float kMaxCutoffOctaves = 8.0f;
    static constexpr float kMinQRange = 0.0f;
    static constexpr float kMaxQRange = 1.0f;
    static constexpr float kMinPanOctaveRange = 0.0f;
    static constexpr float kMaxPanOctaveRange = 4.0f;
    static constexpr float kDefaultBaseQ = 0.707f;

    // Lifecycle
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    // Processing (real-time safe, noexcept)
    [[nodiscard]] float process(float input) noexcept;
    void processStereo(float& left, float& right) noexcept;
    void processBlock(float* buffer, size_t numSamples) noexcept;
    void processBlockStereo(float* left, float* right, size_t numSamples) noexcept;

    // Trigger configuration
    void setTriggerSource(TriggerSource source) noexcept;
    void setHoldTime(float ms) noexcept;              // [0.1, 10000]
    void setTransientThreshold(float threshold) noexcept;  // [0, 1] audio mode
    void setTriggerProbability(float probability) noexcept;  // [0, 1] random mode

    // Sample source configuration
    void setLFORate(float hz) noexcept;              // [0.01, 20]
    void setExternalValue(float value) noexcept;     // [0, 1] external source

    // Cutoff parameter
    void setCutoffSamplingEnabled(bool enabled) noexcept;
    void setCutoffSource(SampleSource source) noexcept;
    void setCutoffOctaveRange(float octaves) noexcept;  // [0, 8]

    // Q parameter
    void setQSamplingEnabled(bool enabled) noexcept;
    void setQSource(SampleSource source) noexcept;
    void setQRange(float range) noexcept;            // [0, 1]

    // Pan parameter (stereo)
    void setPanSamplingEnabled(bool enabled) noexcept;
    void setPanSource(SampleSource source) noexcept;
    void setPanOctaveRange(float octaves) noexcept;  // [0, 4]

    // Slew limiting
    void setSlewTime(float ms) noexcept;             // [0, 500]

    // Filter core
    void setFilterMode(SVFMode mode) noexcept;       // LP, HP, BP, Notch
    void setBaseCutoff(float hz) noexcept;           // [20, 20000]
    void setBaseQ(float q) noexcept;                 // [0.1, 30]

    // Reproducibility
    void setSeed(uint32_t seed) noexcept;

    // Getters for all parameters...
    [[nodiscard]] bool isPrepared() const noexcept;
    [[nodiscard]] double sampleRate() const noexcept;
};
```

| TriggerSource | Description | Use Case |
|---------------|-------------|----------|
| Clock | Regular intervals based on hold time | Rhythmic stepped patterns |
| Audio | Transient detection from input | Drum-reactive effects |
| Random | Probability-based at hold intervals | Generative/chaotic patterns |

| SampleSource | Output | Use Case |
|--------------|--------|----------|
| LFO | [-1, 1] direct | Predictable modulation shape |
| Random | [-1, 1] Xorshift32 | Chaotic/generative effects |
| Envelope | [0,1] -> [-1,1] | Input-following modulation |
| External | [0,1] -> [-1,1] | Host automation / CV input |

**Usage Example (Basic stepped filter):**
```cpp
SampleHoldFilter filter;
filter.prepare(44100.0);
filter.setTriggerSource(TriggerSource::Clock);
filter.setHoldTime(100.0f);  // 100ms intervals
filter.setCutoffSamplingEnabled(true);
filter.setCutoffSource(SampleSource::LFO);
filter.setLFORate(2.0f);     // 2Hz LFO
filter.setCutoffOctaveRange(2.0f);  // +/- 2 octaves
filter.setBaseCutoff(1000.0f);

for (size_t i = 0; i < numSamples; ++i) {
    output[i] = filter.process(input[i]);
}
```

**Usage Example (Audio-reactive stereo):**
```cpp
SampleHoldFilter filter;
filter.prepare(44100.0);
filter.setTriggerSource(TriggerSource::Audio);
filter.setTransientThreshold(0.3f);  // Trigger on drum hits
filter.setCutoffSamplingEnabled(true);
filter.setCutoffSource(SampleSource::Random);
filter.setPanSamplingEnabled(true);
filter.setPanSource(SampleSource::Random);
filter.setPanOctaveRange(1.0f);
filter.setSlewTime(10.0f);  // Smooth transitions
filter.setSeed(42);

filter.processBlockStereo(left, right, numSamples);
```

**Pan Formula:**
```
leftCutoff = baseCutoff * pow(2, -panValue * panOctaveRange)
rightCutoff = baseCutoff * pow(2, +panValue * panOctaveRange)
```
Where panValue is in [-1, 1] and panOctaveRange is [0, 4] octaves.

**Gotchas:**
- Hold time uses double precision for sample-accurate timing at high sample rates (192kHz)
- Audio mode uses EnvelopeFollower with DetectionMode::Peak, attack=0.1ms, release=50ms
- Slew applies ONLY to sampled modulation values; base parameter changes are instant
- Envelope and External sources output [0,1] which is converted to [-1,1] via `(value * 2) - 1`
- Random trigger mode evaluates probability at each hold interval using same Xorshift32 as sample source

**Performance:** < 0.5% CPU @ 44.1kHz stereo per Layer 2 budget

**Dependencies:** Layer 0 (random.h), Layer 1 (svf.h, lfo.h, smoother.h), Layer 2 (envelope_follower.h)

---

## AudioRateFilterFM
**Path:** [audio_rate_filter_fm.h](../../dsp/include/krate/dsp/processors/audio_rate_filter_fm.h) | **Since:** 0.13.0

Audio-rate filter frequency modulation processor that modulates SVF filter cutoff at audio rates (20Hz-20kHz) to create metallic, bell-like, ring modulation-style, and aggressive timbres.

**Use when:**
- Creating FM synthesis-style metallic or bell-like timbres from simple input signals
- Need sidechain-based timbral modulation between instruments
- Building chaotic/experimental feedback-based filtering effects
- Want precise control over modulation depth in musical octave units
- Need anti-aliased audio-rate filter modulation via configurable oversampling

**Features:**
- Three modulation sources: Internal wavetable oscillator, External (sidechain), Self (feedback)
- Four filter types: Lowpass, Highpass, Bandpass, Notch (12 dB/oct via SVF)
- Four internal oscillator waveforms: Sine, Triangle, Sawtooth, Square
- 2048-sample wavetables with linear interpolation for low THD
- FM depth in octaves (0-6) for intuitive musical control
- Per-sample cutoff updates for true audio-rate modulation
- Configurable oversampling (1x, 2x, 4x) for anti-aliasing
- Self-modulation with hard-clipping to [-1, +1] for bounded feedback
- NaN/Inf detection with automatic state reset

```cpp
class AudioRateFilterFM {
    static constexpr size_t kWavetableSize = 2048;
    static constexpr float kMinCutoff = 20.0f;
    static constexpr float kMinModFreq = 0.1f;
    static constexpr float kMaxModFreq = 20000.0f;
    static constexpr float kMinQ = 0.5f;
    static constexpr float kMaxQ = 20.0f;
    static constexpr float kMaxFMDepth = 6.0f;

    void prepare(double sampleRate, size_t maxBlockSize) noexcept;
    void reset() noexcept;
    [[nodiscard]] bool isPrepared() const noexcept;

    // Carrier filter
    void setCarrierCutoff(float hz) noexcept;       // [20, sr*0.495] Hz
    void setCarrierQ(float q) noexcept;             // [0.5, 20.0]
    void setFilterType(FMFilterType type) noexcept; // LP/HP/BP/Notch

    // Modulator
    void setModulatorSource(FMModSource source) noexcept;  // Internal/External/Self
    void setModulatorFrequency(float hz) noexcept;         // [0.1, 20000] Hz
    void setModulatorWaveform(FMWaveform waveform) noexcept; // Sine/Tri/Saw/Sqr

    // FM control
    void setFMDepth(float octaves) noexcept;        // [0.0, 6.0] octaves
    void setOversamplingFactor(int factor) noexcept; // 1, 2, or 4
    [[nodiscard]] size_t getLatency() const noexcept;

    // Processing
    [[nodiscard]] float process(float input, float externalMod = 0.0f) noexcept;
    void processBlock(float* buffer, const float* modulator, size_t numSamples) noexcept;
    void processBlock(float* buffer, size_t numSamples) noexcept;
};
```

**FM Formula:**
```
modulatedCutoff = carrierCutoff * 2^(modulator * fmDepth)
```
Where modulator is in [-1, +1] and fmDepth is in octaves [0, 6].

**Usage Example (Internal Oscillator FM):**
```cpp
AudioRateFilterFM fm;
fm.prepare(44100.0, 512);
fm.setModulatorSource(FMModSource::Internal);
fm.setModulatorFrequency(440.0f);      // 440 Hz modulator
fm.setModulatorWaveform(FMWaveform::Sine);
fm.setFMDepth(2.0f);                   // +/- 2 octaves
fm.setCarrierCutoff(1000.0f);
fm.setCarrierQ(8.0f);
fm.setFilterType(FMFilterType::Lowpass);
fm.setOversamplingFactor(2);           // 2x oversampling

fm.processBlock(buffer, numSamples);
```

**Usage Example (External Sidechain FM):**
```cpp
AudioRateFilterFM fm;
fm.prepare(44100.0, 512);
fm.setModulatorSource(FMModSource::External);
fm.setFMDepth(1.0f);                   // 1 octave depth
fm.setCarrierCutoff(2000.0f);
fm.setFilterType(FMFilterType::Bandpass);

// sidechainBuffer drives filter cutoff modulation
fm.processBlock(audioBuffer, sidechainBuffer, numSamples);
```

**Usage Example (Self-Modulation/Feedback FM):**
```cpp
AudioRateFilterFM fm;
fm.prepare(44100.0, 512);
fm.setModulatorSource(FMModSource::Self);
fm.setFMDepth(1.5f);                   // Moderate feedback depth
fm.setCarrierCutoff(1000.0f);
fm.setCarrierQ(12.0f);                 // High resonance for character
fm.setOversamplingFactor(4);           // 4x for chaotic stability

fm.processBlock(buffer, numSamples);
```

**Gotchas:**
- FM depth = 0 produces identical output to static SVF (useful for A/B testing)
- Self-modulation output is hard-clipped to [-1, +1] before use as modulator
- Oversampling factors other than 1, 2, 4 are clamped to nearest valid value
- External modulator nullptr is treated as 0.0 (no modulation)
- NaN/Inf input triggers state reset and returns 0.0f for that sample
- Phase continuity maintained when modulator frequency changes mid-stream
- Calling process() before prepare() returns input unchanged (safe bypass)

**Performance:** < 2ms per 512-sample block at 4x oversampling (SC-010)

**Dependencies:** Layer 0 (math_constants.h, db_utils.h), Layer 1 (svf.h, oversampler.h)

---

## TemporalDistortion
**Path:** [temporal_distortion.h](../../dsp/include/krate/dsp/processors/temporal_distortion.h) | **Since:** 0.14.0

Memory-based distortion processor where waveshaper drive changes based on signal history, creating dynamics-aware saturation that "feels alive" compared to static waveshaping.

**Use when:**
- Need dynamics-responsive saturation (guitar amp behavior where louder signals distort more)
- Want transient-reactive distortion (drums where attacks get sharper saturation)
- Creating expansion-style effects (quiet passages get more distortion)
- Adding analog-style hysteresis character (path-dependent processing)

```cpp
enum class TemporalMode : uint8_t {
    EnvelopeFollow,   // Drive increases with amplitude (tube amp behavior)
    InverseEnvelope,  // Drive increases as amplitude decreases (expansion)
    Derivative,       // Drive proportional to rate of change (transient emphasis)
    Hysteresis        // Drive depends on signal history (path-dependent)
};

class TemporalDistortion {
    static constexpr float kMinBaseDrive = 0.0f;
    static constexpr float kMaxBaseDrive = 10.0f;
    static constexpr float kReferenceLevel = 0.251189f;  // -12 dBFS RMS
    static constexpr float kMaxSafeDrive = 20.0f;        // InverseEnvelope cap

    void prepare(double sampleRate, size_t maxBlockSize) noexcept;
    void reset() noexcept;
    [[nodiscard]] float processSample(float x) noexcept;
    void processBlock(float* buffer, size_t numSamples) noexcept;

    // Mode selection
    void setMode(TemporalMode mode) noexcept;
    [[nodiscard]] TemporalMode getMode() const noexcept;

    // Core parameters
    void setBaseDrive(float drive) noexcept;         // [0, 10]
    void setDriveModulation(float amount) noexcept;  // [0, 1] - 0 = static waveshaping
    void setAttackTime(float ms) noexcept;           // [0.1, 500]
    void setReleaseTime(float ms) noexcept;          // [1, 5000]
    void setWaveshapeType(WaveshapeType type) noexcept;  // All 9 waveshape types

    // Hysteresis-specific
    void setHysteresisDepth(float depth) noexcept;   // [0, 1]
    void setHysteresisDecay(float ms) noexcept;      // [1, 500]

    [[nodiscard]] constexpr size_t getLatency() const noexcept;  // Always 0
};
```

**Temporal Modes:**
- **EnvelopeFollow:** Louder = more drive. At reference level (-12 dBFS), drive equals base drive. Classic dynamics-responsive behavior.
- **InverseEnvelope:** Quieter = more drive. Capped at 20.0 to prevent instability on silence. Useful for expansion-style effects.
- **Derivative:** Drive proportional to amplitude rate of change. Uses 10Hz highpass on envelope. Transients get more distortion.
- **Hysteresis:** Drive depends on recent signal trajectory. Memory state decays exponentially. Creates path-dependent analog character.

**Usage Example (Guitar Amp Behavior):**
```cpp
TemporalDistortion distortion;
distortion.prepare(44100.0, 512);
distortion.setMode(TemporalMode::EnvelopeFollow);
distortion.setBaseDrive(2.0f);
distortion.setDriveModulation(0.7f);
distortion.setAttackTime(10.0f);
distortion.setReleaseTime(100.0f);
distortion.setWaveshapeType(WaveshapeType::Tanh);

distortion.processBlock(buffer, numSamples);
// Loud passages saturate more, quiet passages stay cleaner
```

**Usage Example (Transient Enhancement):**
```cpp
TemporalDistortion distortion;
distortion.prepare(44100.0, 512);
distortion.setMode(TemporalMode::Derivative);
distortion.setBaseDrive(3.0f);
distortion.setDriveModulation(1.0f);
distortion.setAttackTime(1.0f);
distortion.setReleaseTime(50.0f);

distortion.processBlock(drumBuffer, numSamples);
// Transients get sharper, sustained portions stay smoother
```

**Gotchas:**
- Zero drive modulation produces static waveshaping (equivalent to direct Waveshaper use)
- Zero base drive outputs silence
- InverseEnvelope mode caps drive at 20.0 to prevent instability on near-silence
- Envelope floor (0.001) prevents divide-by-zero in InverseEnvelope mode
- Mode switching is artifact-free due to 5ms drive smoothing
- NaN/Inf input resets state and returns 0.0f
- Processing before prepare() returns input unchanged (safe bypass)

**Performance:** < 0.5% CPU at 44.1kHz stereo (SC-010)

**Dependencies:** Layer 1 (waveshaper.h, one_pole.h, smoother.h), Layer 2 (envelope_follower.h)

---

## AllpassSaturator
**Path:** [allpass_saturator.h](../../dsp/include/krate/dsp/processors/allpass_saturator.h) | **Since:** 0.14.0

Resonant distortion processor using allpass filters with saturation in feedback loops. Creates pitched, self-oscillating resonances that can be excited by input audio. Supports four topologies for different timbral characteristics.

**Use when:**
- Creating pitched, resonant distortion effects (singing drums, resonant overtones)
- Building Karplus-Strong string synthesis with harmonic richness
- Generating metallic, bell-like inharmonic tones
- Creating self-sustaining drones and evolving textures
- Need resonant feedback that can self-oscillate with saturation

**Features:**
- Four topologies: SingleAllpass (pitched), AllpassChain (metallic), KarplusStrong (strings), FeedbackMatrix (drones)
- 9 saturation curves via Waveshaper (Tanh, TanhFast, Atan, Cubic, Quintic, ReciprocalSqrt, Erf, HardClip, SoftClip)
- Soft clipping at +/-2.0 in feedback path for bounded self-oscillation
- 10ms parameter smoothing for click-free automation
- DC blocking after saturation
- Zero latency processing

```cpp
enum class NetworkTopology : uint8_t {
    SingleAllpass,   // Single allpass + saturator feedback loop
    AllpassChain,    // 4 cascaded allpasses at prime frequency ratios
    KarplusStrong,   // Delay + lowpass + saturator (string synthesis)
    FeedbackMatrix   // 4x4 Householder matrix of cross-fed saturators
};

class AllpassSaturator {
    // Lifecycle
    void prepare(double sampleRate, size_t maxBlockSize) noexcept;
    void reset() noexcept;
    [[nodiscard]] bool isPrepared() const noexcept;
    [[nodiscard]] double getSampleRate() const noexcept;

    // Topology selection
    void setTopology(NetworkTopology topology) noexcept;
    [[nodiscard]] NetworkTopology getTopology() const noexcept;

    // Frequency control (resonant pitch)
    void setFrequency(float hz) noexcept;              // [20, sampleRate * 0.45]
    [[nodiscard]] float getFrequency() const noexcept;

    // Feedback control (resonance intensity)
    void setFeedback(float feedback) noexcept;         // [0.0, 0.999]
    [[nodiscard]] float getFeedback() const noexcept;

    // Saturation control
    void setSaturationCurve(WaveshapeType type) noexcept;
    [[nodiscard]] WaveshapeType getSaturationCurve() const noexcept;
    void setDrive(float drive) noexcept;               // [0.1, 10.0]
    [[nodiscard]] float getDrive() const noexcept;

    // KarplusStrong decay (string sustain)
    void setDecay(float seconds) noexcept;             // [0.001, 60.0]
    [[nodiscard]] float getDecay() const noexcept;

    // Processing
    [[nodiscard]] float process(float input) noexcept;
    void processBlock(float* buffer, size_t numSamples) noexcept;
};
```

| Topology | Resonance Type | Use Case |
|----------|----------------|----------|
| SingleAllpass | Pitched at frequency | Adding singing quality to drums, pitched distortion |
| AllpassChain | Inharmonic (f, 1.5f, 2.33f, 3.67f) | Metallic, bell-like, gamelan tones |
| KarplusStrong | Plucked string decay | Guitar plucks, harpsichord, physical modeling |
| FeedbackMatrix | Dense, evolving | Ambient drones, self-sustaining textures |

| Parameter | Default | Range | Smoothed | Effect |
|-----------|---------|-------|----------|--------|
| topology | SingleAllpass | enum | No (resets state) | Network configuration |
| frequency | 440 Hz | [20, Nyquist*0.45] | Yes (10ms) | Resonant pitch |
| feedback | 0.5 | [0, 0.999] | Yes (10ms) | Resonance intensity (>0.9 = self-oscillation) |
| drive | 1.0 | [0.1, 10.0] | Yes (10ms) | Saturation intensity |
| saturationCurve | Tanh | WaveshapeType | No | Saturation algorithm |
| decay | 1.0 s | [0.001, 60.0] | No | KarplusStrong only - RT60 decay time |

**Usage Example (Pitched Resonant Distortion):**
```cpp
AllpassSaturator processor;
processor.prepare(44100.0, 512);
processor.setTopology(NetworkTopology::SingleAllpass);
processor.setFrequency(440.0f);   // A4
processor.setFeedback(0.85f);     // Strong resonance
processor.setDrive(2.0f);         // Moderate saturation

for (size_t i = 0; i < numSamples; ++i) {
    output[i] = processor.process(input[i]);
}
```

**Usage Example (Karplus-Strong String):**
```cpp
AllpassSaturator processor;
processor.prepare(44100.0, 512);
processor.setTopology(NetworkTopology::KarplusStrong);
processor.setFrequency(220.0f);   // A3 pitch
processor.setDecay(1.5f);         // 1.5 second decay
processor.setDrive(2.5f);         // Added harmonics

// Trigger with impulse/noise burst
output[0] = processor.process(1.0f);
for (size_t i = 1; i < 44100 * 2; ++i) {
    output[i] = processor.process(0.0f);  // Resonance sustains
}
```

**Usage Example (FeedbackMatrix Drone):**
```cpp
AllpassSaturator processor;
processor.prepare(44100.0, 512);
processor.setTopology(NetworkTopology::FeedbackMatrix);
processor.setFrequency(100.0f);   // Low base frequency
processor.setFeedback(0.95f);     // Near self-oscillation
processor.setDrive(3.0f);         // Rich saturation

// Brief input excites sustained drone
for (int i = 0; i < 100; ++i) {
    output[i] = processor.process(0.5f);  // Brief excitation
}
for (size_t i = 100; i < numSamples; ++i) {
    output[i] = processor.process(0.0f);  // Self-sustains
}
```

**Topology Signal Flows:**

SingleAllpass:
```
input -> [+] -> [allpass] -> [saturator] -> [soft clip] -> output
          ^                                      |
          |_______ feedback * gain _____________|
```

KarplusStrong:
```
input -> [delay] -> [saturator] -> [1-pole LP] -> [soft clip] -> output
           ^                                           |
           |__________ feedback ______________________|
```

AllpassChain:
```
input -> [+] -> [AP1] -> [AP2] -> [AP3] -> [AP4] -> [saturator] -> [soft clip] -> output
          ^      f      1.5f     2.33f    3.67f                          |
          |_________________________ feedback ___________________________|
```

FeedbackMatrix:
```
input -> [Stage 1] -+                +-> sum -> output
         [Stage 2] -+-> Householder -+
         [Stage 3] -+    Matrix      +-> feedback to stages
         [Stage 4] -+                |
              ^                      |
              |_________feedback_____|
```

**Gotchas:**
- Topology changes reset all internal state (may cause brief silence)
- Frequency is clamped to [20Hz, sampleRate * 0.45] to prevent aliasing
- Feedback > 0.9 enables self-oscillation (input excites, resonance sustains indefinitely)
- Decay parameter only affects KarplusStrong topology
- NaN/Inf input resets state and returns 0.0f
- Processing before prepare() returns input unchanged (safe bypass)

**Performance:** < 0.5% CPU at 44.1kHz mono (SC-005)

**Dependencies:** Layer 0 (math_constants.h, db_utils.h, sigmoid.h), Layer 1 (biquad.h, delay_line.h, waveshaper.h, dc_blocker.h, smoother.h, one_pole.h)

---

## GranularDistortion
**Path:** [granular_distortion.h](../../dsp/include/krate/dsp/processors/granular_distortion.h) | **Since:** 0.14.0

Time-windowed granular distortion processor with per-grain variation. Applies distortion in overlapping micro-grains (5-100ms) for evolving, textured destruction effects impossible with static waveshaping.

**Use when:**
- Creating evolving, organic distortion textures that change over time
- Building "crushed" sounds with rhythmic, grain-based movement
- Designing experimental sound design with per-grain algorithm variation
- Need different distortion intensities on successive grains (drive variation)
- Want temporal smearing via position jitter for diffused transients

**Features:**
- 64 simultaneous grains with voice stealing
- 9 distortion algorithms (Tanh, Atan, Cubic, Quintic, ReciprocalSqrt, Erf, HardClip, Diode, Tube)
- Per-grain drive randomization (0-100% variation)
- Per-grain algorithm randomization (optional)
- Position jitter for temporal smearing (0-50ms)
- Density control (1-8 overlapping grains)
- Click-free parameter automation via 10ms smoothing
- Hann window envelope for smooth grain onsets/offsets

```cpp
class GranularDistortion {
    // Lifecycle
    void prepare(double sampleRate, size_t maxBlockSize) noexcept;
    void reset() noexcept;
    [[nodiscard]] bool isPrepared() const noexcept;

    // Grain parameters
    void setGrainSize(float ms) noexcept;            // [5, 100] ms
    void setGrainDensity(float density) noexcept;    // [1, 8] overlapping grains

    // Distortion parameters
    void setDistortionType(WaveshapeType type) noexcept;
    void setDrive(float drive) noexcept;             // [1, 20]
    void setDriveVariation(float amount) noexcept;   // [0, 1]
    void setAlgorithmVariation(bool enabled) noexcept;

    // Position control
    void setPositionJitter(float ms) noexcept;       // [0, 50] ms

    // Mix control
    void setMix(float mix) noexcept;                 // [0, 1]

    // Query
    [[nodiscard]] size_t getActiveGrainCount() const noexcept;
    [[nodiscard]] static constexpr size_t getMaxGrains() noexcept;

    // Processing
    [[nodiscard]] float process(float input) noexcept;
    void process(float* buffer, size_t numSamples) noexcept;

    // Testing
    void seed(uint32_t seedValue) noexcept;
};
```

**Example Usage:**
```cpp
#include <krate/dsp/processors/granular_distortion.h>

GranularDistortion gd;
gd.prepare(44100.0, 512);

// Configure for evolving texture
gd.setGrainSize(50.0f);           // 50ms grains
gd.setGrainDensity(4.0f);         // ~4 overlapping grains
gd.setDrive(5.0f);                // Moderate drive
gd.setDriveVariation(0.5f);       // 50% drive variation
gd.setAlgorithmVariation(true);   // Random algorithms per grain
gd.setPositionJitter(10.0f);      // 10ms temporal smearing
gd.setMix(0.75f);                 // 75% wet

// Process audio
gd.process(buffer, numSamples);
```

**Signal Flow:**
```
input -> circular buffer -> grain trigger (scheduler)
                               |
                               v
              +---> grain N: read + envelope + waveshaper ---+
              |                                              |
              +---> grain N-1: read + envelope + waveshaper -+-> sum -> mix -> output
              |                                              |       (dry)
              +---> ...                                    --+
```

**Density Formula:**
```
grainsPerSecond = density * 1000 / grainSizeMs
```
With density=4 and grainSize=50ms: 80 grains/second

**Gotchas:**
- Mono-only design (FR-047). For stereo, use two instances with different seeds
- Position jitter is clamped to available buffer history at startup
- Algorithm variation cycles through all 9 waveshaper types randomly
- Diode algorithm is unbounded (can exceed [-1, 1]), others are bounded
- NaN/Inf input resets state and returns 0.0f
- Processing before prepare() may produce undefined output

**Performance:** < 0.5% CPU at 44.1kHz mono

**Memory:** ~143KB (32KB buffer + 64 waveshapers + 64 grain states + 8KB envelope table)

**Dependencies:** Layer 0 (grain_envelope.h, random.h, db_utils.h), Layer 1 (grain_pool.h, waveshaper.h, smoother.h), Layer 2 (grain_scheduler.h)

---

## FractalDistortion
**Path:** [fractal_distortion.h](../../dsp/include/krate/dsp/processors/fractal_distortion.h) | **Since:** 0.15.0

Recursive multi-scale distortion processor with self-similar harmonic structure. Applies fractal-inspired distortion where each iteration level contributes progressively smaller amplitude content, creating complex evolving harmonic structures impossible with single-stage saturation.

**Use when:**
- Creating evolving, layered distortion with self-similar harmonic structure
- Need frequency-aware distortion (Multiband mode: more harmonics on high frequencies)
- Want separate control over odd vs even harmonics (Harmonic mode)
- Building distortion that progressively changes character (Cascade mode)
- Creating chaotic, self-oscillating textures (Feedback mode)
- Need "Digital Destruction" aesthetic with intentional aliasing

**Features:**
- 5 processing modes (Residual, Multiband, Harmonic, Cascade, Feedback)
- 1-8 iteration levels with exponential amplitude scaling (scaleFactor^N)
- Per-level waveshaper selection (Cascade mode)
- Per-level highpass filtering (Frequency Decay)
- Cross-level feedback for chaotic textures (Feedback mode)
- Click-free parameter automation via 10ms smoothing
- DC blocking after asymmetric saturation
- NaN/Inf input handling (returns 0.0f and resets state)

```cpp
enum class FractalMode : uint8_t {
    Residual = 0,   // Classic residual-based recursion (default)
    Multiband = 1,  // Octave-band splitting with scaled iterations
    Harmonic = 2,   // Odd/even harmonic separation via Chebyshev
    Cascade = 3,    // Different waveshaper per level
    Feedback = 4    // Cross-level feedback for chaotic textures
};

class FractalDistortion {
    // Lifecycle
    void prepare(double sampleRate, size_t maxBlockSize) noexcept;
    void reset() noexcept;
    [[nodiscard]] bool isPrepared() const noexcept;

    // Mode selection
    void setMode(FractalMode mode) noexcept;
    [[nodiscard]] FractalMode getMode() const noexcept;

    // Core parameters
    void setIterations(int iterations) noexcept;     // [1, 8]
    void setScaleFactor(float scale) noexcept;       // [0.3, 0.9]
    void setDrive(float drive) noexcept;             // [1.0, 20.0]
    void setMix(float mix) noexcept;                 // [0.0, 1.0]
    void setFrequencyDecay(float decay) noexcept;    // [0.0, 1.0]

    // Multiband mode (FR-030 to FR-033)
    void setCrossoverFrequency(float hz) noexcept;
    void setBandIterationScale(float scale) noexcept;

    // Harmonic mode (FR-034 to FR-038)
    void setOddHarmonicCurve(WaveshapeType type) noexcept;
    void setEvenHarmonicCurve(WaveshapeType type) noexcept;

    // Cascade mode (FR-039 to FR-041)
    void setLevelWaveshaper(int level, WaveshapeType type) noexcept;
    [[nodiscard]] WaveshapeType getLevelWaveshaper(int level) const noexcept;

    // Feedback mode (FR-042 to FR-045)
    void setFeedbackAmount(float amount) noexcept;   // [0.0, 0.5]

    // Processing
    [[nodiscard]] float process(float input) noexcept;
    void process(float* buffer, size_t numSamples) noexcept;
};
```

**Example Usage:**
```cpp
#include <krate/dsp/processors/fractal_distortion.h>

FractalDistortion fractal;
fractal.prepare(44100.0, 512);

// Configure Residual mode (default)
fractal.setMode(FractalMode::Residual);
fractal.setIterations(4);      // 4 recursive levels
fractal.setScaleFactor(0.5f);  // Each level 50% of previous
fractal.setDrive(3.0f);        // Moderate drive
fractal.setMix(0.8f);          // 80% wet

// Optional: add brightness to deeper levels
fractal.setFrequencyDecay(0.5f);

// Process audio
fractal.process(buffer, numSamples);
```

**Residual Algorithm (default):**
```
level[N] = saturate((input - sum(level[0..N-1])) * scaleFactor^N * drive)
output = DC_block(sum(all_levels)) * mix + dry * (1-mix)
```

**Mode Characteristics:**
| Mode | Algorithm | Character |
|------|-----------|-----------|
| Residual | Iterative residual extraction | Complex, evolving harmonics |
| Multiband | 4-band compensated crossover (MultibandCrossover<4>) + per-band iterations | Frequency-aware distortion |
| Harmonic | Chebyshev odd/even separation | Independent odd/even control |
| Cascade | Per-level waveshaper selection | Progressive character change |
| Feedback | Previous output → current input | Chaotic, self-oscillating |

**Gotchas:**
- Mono-only design. For stereo, use two instances
- Aliasing is intentional ("Digital Destruction" aesthetic) - no internal oversampling
- Feedback mode capped at 0.5 to prevent runaway oscillation
- Multiband uses pseudo-octave spacing (1:4:16 ratios), not true octaves; its bands sum flat (allpass compensation), the crossovers snap on prepare and setCrossoverFrequency() moves them live
- Frequency decay at level 8 with decay=1.0 creates highpass at 1600Hz (200Hz × 8)
- Processing before prepare() returns unchanged input

**Performance:** < 0.5% CPU at 44.1kHz mono (8 iterations)

**Memory:** ~4KB (8 waveshapers + 8 Biquads + DC blocker + MultibandCrossover<4> + smoothers)

**Dependencies:** Layer 0 (sigmoid.h, db_utils.h), Layer 1 (waveshaper.h, biquad.h, dc_blocker.h, smoother.h, chebyshev_shaper.h), Layer 2 (crossover_filter.h)

---

## SyncOscillator
**Path:** [sync_oscillator.h](../../dsp/include/krate/dsp/processors/sync_oscillator.h) | **Since:** 0.16.0

Band-limited synchronized oscillator with three sync modes. Composes a lightweight master PhaseAccumulator with a slave phase tracker and MinBlepTable::Residual for anti-aliased sync output.

**Use when:**
- Classic hard sync timbral control is needed (bright, vocal sync lead sounds)
- Reverse sync wave-folding effect (smooth, analog-style soft sync)
- Phase advance for subtle detuning, ensemble chorusing, and gentle phase entrainment
- Any oscillator synchronization requiring band-limited discontinuity correction

```cpp
enum class SyncMode : uint8_t { Hard = 0, Reverse = 1, PhaseAdvance = 2 };

class SyncOscillator {
    // Lifecycle
    explicit SyncOscillator(const MinBlepTable* table = nullptr) noexcept;
    void prepare(double sampleRate) noexcept;    // NOT real-time safe
    void reset() noexcept;

    // Parameter setters
    void setMasterFrequency(float hz) noexcept;  // [0, sampleRate/2)
    void setSlaveFrequency(float hz) noexcept;   // [0, sampleRate/2)
    void setSlaveWaveform(OscWaveform waveform) noexcept;
    void setSyncMode(SyncMode mode) noexcept;
    void setSyncAmount(float amount) noexcept;    // [0, 1]
    void setSlavePulseWidth(float width) noexcept; // [0.01, 0.99]

    // Processing (real-time safe)
    [[nodiscard]] float process() noexcept;
    void processBlock(float* output, size_t numSamples) noexcept;
};
```

**Sync Modes:**

| Mode | Behavior | Correction | Sound Character |
|------|----------|------------|-----------------|
| Hard | Reset slave phase on master wrap | minBLEP (step) | Bright, vocal, classic sync lead |
| Reverse | Reverse slave direction on master wrap | 2-point polyBLAMP (derivative) | Warm, wavefolder-like, analog soft sync |
| PhaseAdvance | Nudge slave phase toward alignment | minBLEP (proportional) | Subtle detuning, ensemble, chorusing |

**SyncAmount (0.0 to 1.0):**
- 0.0 = No sync (slave runs freely)
- 1.0 = Full sync (hard reset / full reversal / complete phase advance)
- Intermediate = Smooth crossfade between free-running and synced behavior

**Architecture Notes:**
- The slave uses a PhaseAccumulator (not PolyBlepOscillator). The naive waveform is evaluated directly at each sample, and ALL step corrections (sync-induced, natural wraps, and the pulse edge of Square and Pulse; each with the sign of its direction of travel) go through the MinBLEP residual. This avoids PolyBLEP/minBLEP double-correction at slave phase wrap boundaries.
- Master oscillator is a lightweight PhaseAccumulator (no waveform output). Its sole purpose is providing timing for sync events.
- At integer frequency ratios (e.g., 1:1, 2:1), the slave naturally reaches the correct phase, making sync a no-op (clean pass-through).
- Master frequency clamped to sampleRate/2, ensuring at most one sync event per sample.

**Gotchas:**
- Mono-only design. For stereo, use two instances
- SyncAmount is NOT internally smoothed. Caller must smooth to avoid clicks
- The output is one sample late in every mode (the polyBLAMP of Reverse corrects the sample before a corner)
- Reverse sync at 1:1 ratio still toggles direction (not a pass-through)
- Constructor takes `const MinBlepTable*` (caller owns lifetime). Table must be prepared before `SyncOscillator::prepare()`
- NaN/Inf inputs sanitized to safe defaults (0.0 for frequencies)
- Output clamped to [-2.0, 2.0] with NaN replaced by 0.0

**Performance:** ~100-150 cycles/sample per voice (measured in Release build)

**Memory:** MinBlepTable shared across voices, plus one Residual buffer (16 floats) per instance

**Dependencies:** Layer 0 (phase_utils.h, math_constants.h, db_utils.h), Layer 1 (polyblep_oscillator.h for OscWaveform enum, minblep_table.h)

---

## SubOscillator
**Path:** [sub_oscillator.h](../../dsp/include/krate/dsp/processors/sub_oscillator.h) | **Since:** 0.17.0

Frequency-divided sub-oscillator that tracks a master oscillator via flip-flop division, replicating the classic analog sub-oscillator behavior found in Moog, Sequential, and Oberheim hardware synthesizers. Supports square (with minBLEP), sine, and triangle waveforms at one-octave (divide-by-2) or two-octave (divide-by-4) depths, with an equal-power mix control.

**Use when:**
- Adding analog-style sub-bass beneath a main oscillator (synth voice architecture)
- Classic sub-oscillator behavior with flip-flop frequency division
- Combining sub-bass with the main oscillator using equal-power crossfade
- Polyphonic sub-oscillators (up to 128 voices sharing one MinBlepTable)

```cpp
enum class SubOctave : uint8_t { OneOctave = 0, TwoOctaves = 1 };
enum class SubWaveform : uint8_t { Square = 0, Sine = 1, Triangle = 2 };

class SubOscillator {
    // Lifecycle
    explicit SubOscillator(const MinBlepTable* table = nullptr) noexcept;
    void prepare(double sampleRate) noexcept;    // NOT real-time safe
    void reset() noexcept;

    // Parameter setters
    void setOctave(SubOctave octave) noexcept;
    void setWaveform(SubWaveform waveform) noexcept;
    void setMix(float mix) noexcept;              // [0, 1], NaN/Inf ignored

    // Processing (real-time safe)
    [[nodiscard]] float process(bool masterPhaseWrapped,
                                float masterPhaseIncrement) noexcept;
    [[nodiscard]] float processMixed(float mainOutput,
                                     bool masterPhaseWrapped,
                                     float masterPhaseIncrement) noexcept;
};
```

**Integration with PolyBlepOscillator:**

```cpp
MinBlepTable table;
table.prepare(64, 8);

PolyBlepOscillator master;
master.prepare(44100.0);
master.setFrequency(440.0f);
master.setWaveform(OscWaveform::Sawtooth);

SubOscillator sub(&table);
sub.prepare(44100.0);
sub.setOctave(SubOctave::OneOctave);
sub.setWaveform(SubWaveform::Square);
sub.setMix(0.5f);

float phaseInc = 440.0f / 44100.0f;
for (int i = 0; i < numSamples; ++i) {
    float mainOut = master.process();
    output[i] = sub.processMixed(mainOut, master.phaseWrapped(), phaseInc);
}
```

**Waveforms:**

| Waveform | Generation Method | Band-Limiting | Sound Character |
|----------|-------------------|---------------|-----------------|
| Square | Flip-flop state (+1/-1) | minBLEP at toggle points | Classic analog sub, punchy |
| Sine | Phase accumulator + sin() | Inherently band-limited | Smooth, pure sub-bass |
| Triangle | Phase accumulator + piecewise linear | Inherently band-limited | Warm, rounded sub |

**Octave Division:**

| Mode | Division | Mechanism | Example (440 Hz master) |
|------|----------|-----------|-------------------------|
| OneOctave | /2 | Single flip-flop | 220 Hz output |
| TwoOctaves | /4 | Two-stage flip-flop chain | 110 Hz output |

**Architecture Notes:**
- The SubOscillator does NOT own a PolyBlepOscillator. It receives `masterPhaseWrapped` and `masterPhaseIncrement` as parameters to `process()`.
- The flip-flop toggle drives both the square waveform output AND the sine/triangle phase resynchronization (phase reset to 0 on rising edge).
- MinBLEP correction only applies to the Square waveform. Sine and triangle are smooth and do not need discontinuity correction.
- Mix parameter gains are cached at `setMix()` time using `equalPowerGains()`, not computed per-sample.
- Delta-phase tracking: sine/triangle frequency = `masterPhaseIncrement / octaveFactor`, providing zero-latency response to FM and pitch modulation.
- All flip-flop states initialized to false in constructor, `prepare()`, and `reset()` for deterministic rendering (DAW bounce consistency).

**Gotchas:**
- Mono-only design. For stereo, use two instances
- Mix parameter is NOT internally smoothed. Caller must smooth to avoid zipper noise
- Constructor takes `const MinBlepTable*` (caller owns lifetime). Table must be prepared before `SubOscillator::prepare()`
- NaN/Inf inputs to `setMix()` are ignored (previous value retained)
- Output clamped to [-2.0, 2.0] with NaN replaced by 0.0
- `phaseIncrement` parameter is a float (matching PolyBlepOscillator's `dt_` precision)

**Performance:** < 50 cycles/sample per voice (measured in Release build)

**Memory:** ~112 bytes per instance (standard table config: length=16). 128 instances = ~14 KB (fits in L1 cache).

**Dependencies:** Layer 0 (phase_utils.h, math_constants.h, crossfade_utils.h, db_utils.h), Layer 1 (minblep_table.h)

---

## FMOperator
**Path:** [fm_operator.h](../../dsp/include/krate/dsp/processors/fm_operator.h) | **Since:** 0.11.0

Single FM synthesis operator (oscillator + ratio + feedback + level), the fundamental building block for FM/PM synthesis. Uses phase modulation (Yamaha DX7-style) where the modulator output is added to the carrier's phase, not frequency.

**Use when:**
- Building FM/PM synthesis voices
- Need frequency-controllable sine oscillator with ratio multiplier
- Want self-modulation feedback for harmonic richness
- Chaining operators for FM algorithm topologies

```cpp
class FMOperator {
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    [[nodiscard]] float process(float phaseModInput = 0.0f) noexcept;
    void setFrequency(float hz) noexcept;
    void setRatio(float ratio) noexcept;      // [0, 16.0]
    void setFeedback(float amount) noexcept;  // [0, 1.0]
    void setLevel(float level) noexcept;      // [0, 1.0]
    [[nodiscard]] float getFrequency() const noexcept;
    [[nodiscard]] float getRatio() const noexcept;
    [[nodiscard]] float getFeedback() const noexcept;
    [[nodiscard]] float getLevel() const noexcept;
    [[nodiscard]] float lastRawOutput() const noexcept;
};
```

**Usage Example: Two-Operator FM Chain (Modulator -> Carrier)**

```cpp
// Create operators
FMOperator modulator;
FMOperator carrier;

// Initialize
modulator.prepare(44100.0);
carrier.prepare(44100.0);

// Configure modulator (2:1 ratio = one octave above base frequency)
modulator.setFrequency(440.0f);
modulator.setRatio(2.0f);       // 880 Hz
modulator.setFeedback(0.0f);    // No self-modulation
modulator.setLevel(0.5f);       // Modulation depth

// Configure carrier (1:1 ratio = base frequency)
carrier.setFrequency(440.0f);
carrier.setRatio(1.0f);         // 440 Hz
carrier.setFeedback(0.0f);      // No self-modulation
carrier.setLevel(1.0f);         // Full output

// Process audio
for (size_t i = 0; i < numSamples; ++i) {
    modulator.process();        // Advance modulator
    float pm = modulator.lastRawOutput() * modulator.getLevel();
    output[i] = carrier.process(pm);  // Apply modulation
}
```

**Signal Flow:**
1. effectiveFreq = frequency * ratio (Nyquist-clamped)
2. feedbackPM = tanh(previousRawOutput * feedbackAmount)
3. totalPM = phaseModInput + feedbackPM
4. rawOutput = sin(phase + totalPM)
5. output = rawOutput * level
6. return sanitize(output)

**Parameter Ranges:**

| Parameter | Range | Default | Notes |
|-----------|-------|---------|-------|
| frequency | [0, Nyquist) | 0 Hz | Base frequency in Hz |
| ratio | [0, 16.0] | 1.0 | Frequency multiplier |
| feedback | [0, 1.0] | 0.0 | Self-modulation intensity |
| level | [0, 1.0] | 0.0 | Output amplitude |

**Feedback Behavior:**

| Feedback | Character | THD |
|----------|-----------|-----|
| 0.0 | Pure sine | < 0.1% |
| 0.3-0.5 | Saw-like, added harmonics | 5-20% |
| 1.0 | Maximum richness, sawtooth-like | > 30% |

**Gotchas:**
- `prepare()` is NOT real-time safe (generates wavetable internally)
- `process()` returns 0.0 if `prepare()` has not been called
- NaN/Inf inputs to parameters are sanitized (frequency -> 0, others -> preserve previous)
- Output clamped to [-2.0, 2.0] with NaN replaced by 0.0
- Each instance owns ~90 KB for internal sine wavetable

**Performance:** < 0.5% CPU for 1 second of audio at 44.1 kHz (Layer 2 budget)

**Memory:** ~90 KB per instance (dominated by mipmapped sine wavetable)

**Dependencies:** Layer 0 (fast_math.h, db_utils.h, math_constants.h), Layer 1 (wavetable_oscillator.h, wavetable_generator.h)

---

## PhaseDistortionOscillator
**Path:** [phase_distortion_oscillator.h](../../dsp/include/krate/dsp/processors/phase_distortion_oscillator.h) | **Since:** 0.11.0

Casio CZ-style Phase Distortion oscillator implementing 8 waveform types with DCW (Digitally Controlled Wave) morphing. At distortion=0.0, all waveforms produce pure sine. At distortion=1.0, each produces its characteristic shape.

**Use when:**
- Need CZ-style phase distortion synthesis
- Want smooth morphing from sine to characteristic waveforms
- Building hybrid synthesis (PD oscillator as FM carrier)
- Need resonant filter-like timbres without actual filters

```cpp
enum class PDWaveform : uint8_t {
    Saw, Square, Pulse, DoubleSine, HalfSine,
    ResonantSaw, ResonantTriangle, ResonantTrapezoid
};

class PhaseDistortionOscillator {
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    [[nodiscard]] float process(float phaseModInput = 0.0f) noexcept;
    void processBlock(float* output, size_t numSamples) noexcept;
    void setFrequency(float hz) noexcept;
    void setWaveform(PDWaveform waveform) noexcept;
    void setDistortion(float amount) noexcept;  // [0, 1]
    void setMaxResonanceFactor(float factor) noexcept;  // [0, 16]
    [[nodiscard]] float getFrequency() const noexcept;
    [[nodiscard]] PDWaveform getWaveform() const noexcept;
    [[nodiscard]] float getDistortion() const noexcept;
    [[nodiscard]] double phase() const noexcept;
    [[nodiscard]] bool phaseWrapped() const noexcept;
    void resetPhase(double newPhase = 0.0) noexcept;
};
```

**Usage Example: Basic PD Waveform Generation**

```cpp
PhaseDistortionOscillator osc;
osc.prepare(44100.0);
osc.setFrequency(440.0f);
osc.setWaveform(PDWaveform::Saw);
osc.setDistortion(0.7f);  // 70% distortion

// Generate audio
for (size_t i = 0; i < numSamples; ++i) {
    output[i] = osc.process();
}
```

**Usage Example: PD Oscillator as FM Carrier**

```cpp
// Modulator: standard FM operator
FMOperator modulator;
modulator.prepare(44100.0);
modulator.setFrequency(440.0f);
modulator.setRatio(2.0f);
modulator.setLevel(0.3f);

// Carrier: PD oscillator for unique timbre
PhaseDistortionOscillator carrier;
carrier.prepare(44100.0);
carrier.setFrequency(440.0f);
carrier.setWaveform(PDWaveform::ResonantSaw);
carrier.setDistortion(0.5f);

// Process with phase modulation
for (size_t i = 0; i < numSamples; ++i) {
    modulator.process();
    float pm = modulator.lastRawOutput() * modulator.getLevel();
    output[i] = carrier.process(pm);
}
```

**Waveform Types:**

| Waveform | Technique | Character |
|----------|-----------|-----------|
| Saw | Two-segment phase transfer | Bright, harmonically rich |
| Square | Four-segment phase transfer | Hollow, odd harmonics |
| Pulse | Asymmetric duty cycle | Nasal, bright |
| DoubleSine | Phase doubling | Octave-doubled tone |
| HalfSine | Phase reflection | Half-wave rectified |
| ResonantSaw | Falling sawtooth window | Filter-like resonance |
| ResonantTriangle | Triangle window | Softer resonance |
| ResonantTrapezoid | Trapezoid window | Wide resonance |

**Parameter Ranges:**

| Parameter | Range | Default | Notes |
|-----------|-------|---------|-------|
| frequency | [0, Nyquist) | 440 Hz | Fundamental frequency |
| distortion | [0, 1] | 0.0 | DCW amount (0=sine) |
| waveform | enum | Saw | Waveform type |
| maxResonanceFactor | [0, 16] | 8.0 | Resonant peak multiplier |

**Key Behaviors:**
- distortion=0.0: All waveforms produce pure sine (THD < 0.5%)
- distortion=1.0: Full characteristic waveform shape
- Resonant waveforms: Peak frequency = fundamental * (1 + distortion * maxResonanceFactor)

**Gotchas:**
- `prepare()` is NOT real-time safe (generates cosine wavetable)
- `process()` returns 0.0 if `prepare()` has not been called
- NaN/Inf inputs to setFrequency() are sanitized to 0.0
- NaN/Inf inputs to setDistortion() preserve previous value
- Output clamped to [-2.0, 2.0] with NaN replaced by 0.0
- Each instance owns ~90 KB for internal cosine wavetable

**Performance:** < 0.5 ms for 1 second of audio at 44.1 kHz (Layer 2 budget)

**Memory:** ~90 KB per instance (dominated by mipmapped cosine wavetable)

**Dependencies:** Layer 0 (phase_utils.h, math_constants.h, db_utils.h, interpolation.h, wavetable_data.h), Layer 1 (wavetable_oscillator.h, wavetable_generator.h)

---

## AdditiveOscillator
**Path:** [additive_oscillator.h](../../dsp/include/krate/dsp/processors/additive_oscillator.h) | **Since:** 0.12.0

IFFT-based additive synthesis oscillator with up to 128 partials. Uses overlap-add resynthesis with Hann windowing at 75% overlap for efficient O(N log N) synthesis independent of partial count.

**Use when:**
- Building organ-like timbres with explicit harmonic control
- Creating bell/piano sounds with inharmonicity
- Need spectral morphing or resynthesis applications
- Want per-partial amplitude, frequency ratio, and phase control

```cpp
class AdditiveOscillator {
    static constexpr size_t kMaxPartials = 128;
    static constexpr size_t kMinFFTSize = 512;
    static constexpr size_t kMaxFFTSize = 4096;
    static constexpr size_t kDefaultFFTSize = 2048;

    void prepare(double sampleRate, size_t fftSize = kDefaultFFTSize) noexcept;
    void reset() noexcept;
    void startNote(double cycles) noexcept;           // reset() at a start phase, without the overlap-add's fade-in
    void processBlock(float* output, size_t numSamples) noexcept;

    // Fundamental frequency
    void setFundamental(float hz) noexcept;

    // Per-partial control (1-based indexing)
    void setPartialAmplitude(size_t partialNumber, float amplitude) noexcept;
    void setPartialFrequencyRatio(size_t partialNumber, float ratio) noexcept;
    void setPartialPhase(size_t partialNumber, float phase) noexcept;

    // Macro controls
    void setNumPartials(size_t count) noexcept;
    void setSpectralTilt(float tiltDb) noexcept;      // [-24, +12] dB/octave
    void setInharmonicity(float B) noexcept;          // [0, 0.1] bell-like stretching

    // Query
    [[nodiscard]] size_t latency() const noexcept;    // Returns FFT size
    [[nodiscard]] bool isPrepared() const noexcept;
    [[nodiscard]] double sampleRate() const noexcept;
    [[nodiscard]] size_t fftSize() const noexcept;
    [[nodiscard]] float fundamental() const noexcept;
    [[nodiscard]] size_t numPartials() const noexcept;
};
```

**Usage Example: Organ-like Harmonic Series**

```cpp
AdditiveOscillator osc;
osc.prepare(44100.0, 2048);
osc.setFundamental(261.63f);  // Middle C
osc.setNumPartials(8);

// Organ drawbar-like amplitudes
osc.setPartialAmplitude(1, 1.0f);   // 8'
osc.setPartialAmplitude(2, 0.5f);   // 4'
osc.setPartialAmplitude(3, 0.25f);  // 2 2/3'
osc.setPartialAmplitude(4, 0.125f); // 2'

osc.processBlock(output, 512);
```

**Usage Example: Bell-like Inharmonicity**

```cpp
AdditiveOscillator bell;
bell.prepare(44100.0);
bell.setFundamental(440.0f);
bell.setNumPartials(16);
bell.setInharmonicity(0.01f);  // Bell-like stretching
bell.setSpectralTilt(-6.0f);   // Natural high-frequency rolloff

// f_n = n * f1 * sqrt(1 + B * n^2)
// Partial 10 at B=0.01: 440 * 10 * sqrt(1.01) = 4622 Hz (vs 4400 harmonic)

bell.processBlock(output, 512);
```

**Parameter Ranges:**

| Parameter | Range | Default | Notes |
|-----------|-------|---------|-------|
| fundamental | [0, Nyquist) | 440 Hz | 0 produces silence |
| partialNumber | [1, 128] | - | 1-based indexing |
| amplitude | [0, 1] | 1.0 (partial 1) | Per-partial amplitude |
| ratio | (0, 64] | N (partial number) | Frequency multiplier |
| phase | [0, 1) | 0.0 | Applied at reset() |
| numPartials | [1, 128] | 1 | Active partial count |
| spectralTilt | [-24, +12] | 0 dB/oct | Brightness control |
| inharmonicity | [0, 0.1] | 0.0 | Piano-string formula |
| fftSize | 512, 1024, 2048, 4096 | 2048 | Set at prepare() |

**Key Behaviors:**
- Latency = FFT size (e.g., 2048 samples at default)
- Phase changes take effect at next reset(), not mid-playback
- Partials above Nyquist are automatically excluded
- Output sanitized to [-2, +2] with NaN/Inf replaced by 0
- Spectral tilt formula: amplitude *= pow(10, tiltDb * log2(n) / 20)
- Inharmonicity formula: f_n = n * f1 * sqrt(1 + B * n^2)

**Gotchas:**
- `prepare()` is NOT real-time safe (allocates FFT buffers, ~80 KB at FFT 2048)
- `processBlock()` outputs zeros if `prepare()` has not been called
- Fundamental = 0 produces silence (use for note-off)
- Out-of-range partial numbers (0, >128) are silently ignored
- NaN/Inf inputs to setters are sanitized to safe defaults

**Performance:** O(N log N) per FFT frame, independent of partial count

**Memory:** ~80 KB per instance at FFT size 2048 (FFT twiddles, spectrum buffer, output buffer)

**Dependencies:** Layer 0 (window_functions.h, phase_utils.h, math_constants.h, db_utils.h), Layer 1 (fft.h)

---

## ChaosOscillator
**Path:** [chaos_oscillator.h](../../dsp/include/krate/dsp/processors/chaos_oscillator.h) | **Since:** 0.11.0

Audio-rate chaos oscillator implementing 5 attractor types with RK4 adaptive substepping for numerical stability.

**Use when:**
- Need evolving, non-repetitive textures for experimental synthesis
- Want organic, unpredictable timbral movement
- Building chaos-based modulation or audio sources
- Require smooth, controllable chaotic behavior with approximate pitch tracking

**Attractor Types:**
- **Lorenz**: Smooth, flowing, three-lobe butterfly pattern (classic chaos)
- **Rossler**: Asymmetric single spiral, buzzy character
- **Chua**: Harsh double-scroll with abrupt transitions
- **Duffing**: Driven nonlinear oscillator, harmonically rich
- **VanDerPol**: Relaxation oscillations, pulse-like waveform

```cpp
enum class ChaosAttractor : uint8_t { Lorenz, Rossler, Chua, Duffing, VanDerPol };

class ChaosOscillator {
    // Lifecycle
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    // Parameter Setters
    void setAttractor(ChaosAttractor type) noexcept;  // Attractor model
    void setFrequency(float hz) noexcept;             // [0.1, 20000] Hz
    void setChaos(float amount) noexcept;             // [0, 1] normalized
    void setCoupling(float amount) noexcept;          // [0, 1] external coupling
    void setOutput(size_t axis) noexcept;             // 0=x, 1=y, 2=z

    // Processing
    [[nodiscard]] float process(float externalInput = 0.0f) noexcept;
    void processBlock(float* output, size_t numSamples, const float* extInput = nullptr) noexcept;

    // Getters
    [[nodiscard]] ChaosAttractor getAttractor() const noexcept;
    [[nodiscard]] float getFrequency() const noexcept;
    [[nodiscard]] float getChaos() const noexcept;
    [[nodiscard]] float getCoupling() const noexcept;
    [[nodiscard]] size_t getOutput() const noexcept;
    [[nodiscard]] bool isPrepared() const noexcept;
};
```

**Basic Usage:**
```cpp
ChaosOscillator osc;
osc.prepare(44100.0);
osc.setAttractor(ChaosAttractor::Lorenz);
osc.setFrequency(220.0f);
osc.setChaos(1.0f);  // Maximum chaos (rho=28 for Lorenz)

// Process single sample
float sample = osc.process();

// Process block
float buffer[512];
osc.processBlock(buffer, 512);

// With external coupling (modulation/synchronization)
osc.setCoupling(0.3f);
float extSignal[512] = { /* ... */ };
osc.processBlock(buffer, 512, extSignal);
```

**Parameter Ranges:**

| Parameter | Range | Default | Notes |
|-----------|-------|---------|-------|
| frequency | [0.1, 20000] Hz | 220 Hz | Approximate pitch tracking |
| chaos | [0, 1] | 1.0 | Maps to per-attractor range |
| coupling | [0, 1] | 0.0 | External input strength |
| output axis | [0, 2] | 0 (x) | Which state variable to output |

**Chaos Parameter Mapping:**

| Attractor | Parameter | Range at chaos=[0,1] |
|-----------|-----------|---------------------|
| Lorenz | rho | [20, 28] |
| Rossler | c | [4, 8] |
| Chua | alpha | [12, 18] |
| Duffing | A (drive) | [0.2, 0.5] |
| VanDerPol | mu | [0.5, 5.0] |

**Key Behaviors:**
- Output bounded to [-1, +1] via tanh soft-limiting
- DC blocked at 10 Hz to remove offset
- Automatic divergence detection and reset (within 1ms)
- RK4 integration with adaptive substepping for stability
- Each attractor has distinct spectral character (>20% centroid difference)
- External coupling adds to x-derivative for synchronization

**Distinction from ChaosModSource:**
- **ChaosOscillator**: Audio-rate, RK4 integration, 5 attractors, frequency control
- **ChaosModSource**: Control-rate, Euler integration, 4 attractors, rate control

**Gotchas:**
- `prepare()` must be called before processing
- Frequency is approximate due to chaotic nature (within 0.5-1.5x target)
- Attractor changes reset state to initial conditions
- Output axis for 2D systems (Duffing, VanDerPol): z outputs 0

**Performance:** <1% CPU per instance at 44.1kHz stereo

**Memory:** ~200 bytes per instance (no allocations, embedded DCBlocker)

**Dependencies:** Layer 0 (fast_math.h, db_utils.h, math_constants.h), Layer 1 (dc_blocker.h)

---

## FormantOscillator
**Path:** [formant_oscillator.h](../../dsp/include/krate/dsp/processors/formant_oscillator.h) | **Since:** 0.14.2

FOF (Fonction d'Onde Formantique) synthesis oscillator for vowel-like sound generation.

**Use when:**
- Generating vowel-like sounds directly (no input signal required)
- Creating vocal synthesis without external excitation
- Need smooth vowel morphing for evolving timbres
- Precise per-formant control for custom vocal sounds

**Distinction from FormantFilter:**
- **FormantOscillator**: Generates audio via FOF grain synthesis, no input needed
- **FormantFilter**: Applies 3 bandpass resonances to an existing signal

```cpp
class FormantOscillator {
    static constexpr size_t kNumFormants = 5;
    static constexpr size_t kGrainsPerFormant = 8;
    static constexpr float kMasterGain = 0.4f;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    [[nodiscard]] float process() noexcept;
    void processBlock(float* output, size_t numSamples) noexcept;

    // Fundamental control
    void setFundamental(float hz) noexcept;  // [20, 2000] Hz

    // Vowel selection
    void setVowel(Vowel vowel) noexcept;     // A, E, I, O, U
    void morphVowels(Vowel from, Vowel to, float mix) noexcept;
    void setMorphPosition(float position) noexcept;  // [0, 4]

    // Per-formant control
    void setFormantFrequency(size_t index, float hz) noexcept;
    void setFormantBandwidth(size_t index, float hz) noexcept;
    void setFormantAmplitude(size_t index, float amp) noexcept;
};
```

**Vowel Presets (Bass Male Voice):**

| Vowel | F1 (Hz) | F2 (Hz) | F3 (Hz) | F4 (Hz) | F5 (Hz) |
|-------|---------|---------|---------|---------|---------|
| A /a/ | 600 | 1040 | 2250 | 2450 | 2750 |
| E /e/ | 400 | 1620 | 2400 | 2800 | 3100 |
| I /i/ | 250 | 1750 | 2600 | 3050 | 3340 |
| O /o/ | 400 | 750 | 2400 | 2600 | 2900 |
| U /u/ | 350 | 600 | 2400 | 2675 | 2950 |

**FOF Grain Architecture:**
- 5 parallel formant generators (F1-F5)
- 8-grain fixed-size pool per formant (40 grains total)
- 3ms attack (half-cycle raised cosine)
- 20ms grain duration
- Exponential decay controlled by bandwidth

**Gotchas:**
- `prepare()` must be called before processing
- Output may briefly exceed 1.0 during peak grain alignment (max ~1.12)
- Spectral peaks are at harmonics nearest to formant frequencies
- Setting all formant amplitudes to 0 produces silence

**Performance:** <0.5% CPU per instance at 44.1kHz mono

**Memory:** ~2.5KB per instance (no allocations, fixed grain pools)

**Dependencies:** Layer 0 (phase_utils.h, filter_tables.h, math_constants.h)

---

## ParticleOscillator
**Path:** [particle_oscillator.h](../../dsp/include/krate/dsp/processors/particle_oscillator.h) | **Since:** 0.14.2

Particle/swarm synthesis oscillator generating complex textural timbres from up to 64 lightweight sine oscillators ("particles") with individual frequency scatter, drift, lifetime, and spawn behavior.

**Use when:**
- Generating dense granular cloud textures from overlapping sine grains
- Creating organic, living tones with evolving spectral content
- Need multi-voice oscillation with per-particle frequency drift
- Building particle/swarm synthesis with controllable spawn patterns
- Want textured timbres that evolve continuously (not static additive)

**Distinction from AdditiveOscillator:**
- **ParticleOscillator**: Stochastic, short-lived sine grains with drift and spawn scheduling
- **AdditiveOscillator**: Deterministic harmonic partials with IFFT-based resynthesis

```cpp
enum class SpawnMode : uint8_t { Regular, Random, Burst };

class ParticleOscillator {
    static constexpr size_t kMaxParticles = 64;
    static constexpr size_t kEnvTableSize = 256;
    static constexpr float kOutputClamp = 1.5f;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    [[nodiscard]] float process() noexcept;
    void processBlock(float* output, size_t numSamples) noexcept;

    // Frequency control
    void setFrequency(float centerHz) noexcept;           // [1, Nyquist) Hz
    void setFrequencyScatter(float semitones) noexcept;   // [0, 48] semitones

    // Population control
    void setDensity(float particles) noexcept;             // [1, 64] particles
    void setLifetime(float ms) noexcept;                   // [1, 10000] ms

    // Spawn behavior
    void setSpawnMode(SpawnMode mode) noexcept;            // Regular/Random/Burst
    void triggerBurst() noexcept;                          // Burst mode only
    void startBurstCycle() noexcept;                       // Burst mode: now and once per lifetime

    // Envelope and drift
    void setEnvelopeType(GrainEnvelopeType type) noexcept; // 6 types
    void setDriftAmount(float amount) noexcept;            // [0, 1]

    // Seeding and query
    void seed(uint32_t seedValue) noexcept;
    [[nodiscard]] bool isPrepared() const noexcept;
    [[nodiscard]] size_t activeParticleCount() const noexcept;
};
```

**Spawn Modes:**

| Mode | Behavior | Use Case |
|------|----------|----------|
| Regular | Evenly spaced intervals (lifetime/density) | Steady, predictable textures |
| Random | Poisson-distributed stochastic timing | Natural, organic clouds |
| Burst | All together: triggerBurst(), or once per lifetime after startBurstCycle() (Ruinae's notes) | Impact transients, unison swells |

**Envelope Types:** All 6 GrainEnvelopeType shapes (Hann, Trapezoid, Sine, Blackman, Linear, Exponential) are precomputed during prepare(). Switching is a zero-cost index swap.

**Normalization:** Output is normalized by 1/sqrt(density) for stable perceived loudness across all density settings. Hard clamp at [-1.5, +1.5] prevents downstream damage.

**Gotchas:**
- `prepare()` must be called before processing (outputs silence otherwise)
- `triggerBurst()` is a no-op in Regular and Random modes
- Scatter offsets are assigned at spawn time; changing scatter mid-stream affects only new particles
- Normalization uses target density (not active count) to avoid amplitude pumping
- Sine wavetable (2048 entries) is used instead of std::sin for performance

**Performance:** <2% CPU per instance at 44.1kHz mono with 64 particles (SC-003 target <0.5% on reference hardware)

**Memory:** ~10KB per instance (64 particles + 6 envelope tables + sine wavetable, no allocations)

**Dependencies:** Layer 0 (random.h, grain_envelope.h, pitch_utils.h, math_constants.h, db_utils.h)

---

## Rungler
**Path:** [rungler.h](../../dsp/include/krate/dsp/processors/rungler.h) | **Since:** 0.14.3

Benjolin-inspired chaotic stepped-voltage generator. Two cross-modulating triangle oscillators drive an N-bit shift register with XOR feedback, producing evolving stepped sequences via a 3-bit DAC. Five simultaneous outputs: osc1 triangle, osc2 triangle, rungler CV, PWM comparator, and mixed.

**Use when:**
- Generating chaotic, evolving stepped sequences for modulation
- Need a self-modulating oscillator system with edge-of-chaos behavior
- Want CV-like stepped waveforms with configurable smoothing
- Building generative patches that evolve over time without external modulation
- Need multiple correlated-but-different output signals from one source

**Distinction from ChaosOscillator:**
- **Rungler**: Shift-register based, produces stepped/quantized output, two triangle oscillators with cross-modulation, Benjolin-inspired
- **ChaosOscillator**: Continuous attractor-based (Lorenz, Rossler, etc.), smooth output, single oscillator with RK4 integration

```cpp
class Rungler : public ModulationSource {  // 042-ext-modulation-system
    struct Output {
        float osc1;    // Oscillator 1 triangle [-1, +1]
        float osc2;    // Oscillator 2 triangle [-1, +1]
        float rungler; // Rungler CV (filtered DAC) [0, +1]
        float pwm;     // PWM comparator [-1, +1]
        float mixed;   // (osc1 + osc2) * 0.5 [-1, +1]
    };

    static constexpr float kMinFrequency = 0.1f;
    static constexpr float kMaxFrequency = 20000.0f;
    static constexpr size_t kMinBits = 4;
    static constexpr size_t kMaxBits = 16;
    static constexpr size_t kDefaultBits = 8;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    void seed(uint32_t seedValue) noexcept;
    [[nodiscard]] Output process() noexcept;
    void processBlock(Output* output, size_t numSamples) noexcept;
    void processBlockMixed(float* output, size_t numSamples) noexcept;
    void processBlockRungler(float* output, size_t numSamples) noexcept;

    // ModulationSource interface (042-ext-modulation-system FR-017)
    [[nodiscard]] float getCurrentValue() const noexcept override;  // returns runglerCV_ [0, 1]
    [[nodiscard]] std::pair<float, float> getSourceRange() const noexcept override;  // {0.0, 1.0}

    // Parameter setters
    void setOsc1Frequency(float hz) noexcept;        // [0.1, 20000] Hz
    void setOsc2Frequency(float hz) noexcept;        // [0.1, 20000] Hz
    void setOsc1RunglerDepth(float depth) noexcept;  // [0, 1]
    void setOsc2RunglerDepth(float depth) noexcept;  // [0, 1]
    void setRunglerDepth(float depth) noexcept;      // Sets both [0, 1]
    void setFilterAmount(float amount) noexcept;     // [0, 1] CV smoothing
    void setRunglerBits(size_t bits) noexcept;       // [4, 16]
    void setLoopMode(bool loop) noexcept;            // Chaos vs loop
};
```

**Modes:**

| Mode | Data Input | Behavior |
|------|-----------|----------|
| Chaos (default) | Osc1 pulse XOR last bit | Evolving, non-repeating patterns |
| Loop | Last bit recycled | Fixed repeating pattern |

**Usage Example:**
```cpp
Rungler rungler;
rungler.prepare(44100.0);
rungler.setOsc1Frequency(200.0f);
rungler.setOsc2Frequency(300.0f);
rungler.setRunglerDepth(0.5f);        // Moderate cross-modulation
rungler.setFilterAmount(0.0f);        // Raw stepped output

auto out = rungler.process();
// out.osc1    -> triangle wave [-1, +1]
// out.rungler -> 8-level stepped CV [0, +1]
// out.mixed   -> (osc1 + osc2) * 0.5

// Deterministic output for tests:
rungler.seed(12345);
rungler.reset();
```

**Gotchas:**
- `prepare()` must be called before processing (outputs silence otherwise)
- Triangle oscillator increment is `4 * freq / sampleRate` (bipolar [-1, +1] traverses 4 units per cycle)
- NaN/Inf inputs to frequency setters are sanitized to defaults (200 Hz for osc1, 300 Hz for osc2)
- In loop mode, an all-zero register stays at zero DAC output (documented limitation)
- Shift register is seeded randomly on `prepare()`; call `seed()` + `reset()` for deterministic output
- Register length changes (`setRunglerBits()`) truncate the register immediately

**Performance:** <0.1% CPU per instance at 44.1kHz (well within 0.5% Layer 2 budget). Only simple arithmetic, no trig/FFT.

**Memory:** ~100 bytes per instance (no allocations, OnePoleLP filter state + oscillator phases + register)

**Dependencies:** Layer 0 (random.h, db_utils.h, modulation_source.h), Layer 1 (one_pole.h)

---

## FormantPreserver
**Path:** [formant_preserver.h](../../dsp/include/krate/dsp/processors/formant_preserver.h) | **Since:** 0.14.4

Cepstral spectral envelope extraction and reapplication for formant-preserving transformations. Separates the slowly-varying resonance structure (formants) from the fine harmonic structure using the cepstral method: log-magnitude -> IFFT -> low-pass lifter (Hann-windowed) -> FFT -> smoothed envelope.

**Use when:**
- Implementing formant-preserving pitch shift (keep vocal character while changing pitch)
- Shifting formant structure independently of pitch (vowel morphing, gender effects)
- Extracting a smooth spectral envelope from arbitrary magnitude spectra
- Any spectral transformation that needs to separate fine vs. coarse spectral structure

```cpp
class FormantPreserver {
    static constexpr float kMinMagnitude = 1e-10f;

    void prepare(std::size_t fftSize, double sampleRate) noexcept;
    void reset() noexcept;
    void extractEnvelope(const float* magnitudes, float* outputEnvelope) noexcept;
    void applyFormantPreservation(
        const float* shiftedMagnitudes,
        const float* originalEnvelope,
        const float* shiftedEnvelope,
        float* outputMagnitudes,
        std::size_t numBins) const noexcept;
};
```

**Gotchas:**
- `prepare()` takes `double sampleRate` (not float)
- Lifter cutoff is fixed at prepare-time: `lifterBins = 0.0015 * sampleRate` (~66 bins at 44.1kHz)
- Internal FFT adds ~16 KB memory overhead
- Envelopes may be unreliable for fundamentals below ~80 Hz (quefrency cutoff limitation)

**Performance:** Negligible when called once per STFT hop (only at frame boundaries).

**Memory:** ~70 KB at fftSize=2048 (internal FFT + work buffers + lifter window)

**Dependencies:** Layer 0 (math_constants.h, window_functions.h), Layer 1 (fft.h)

---

## SpectralFreezeOscillator
**Path:** [spectral_freeze_oscillator.h](../../dsp/include/krate/dsp/processors/spectral_freeze_oscillator.h) | **Since:** 0.14.4

Captures a single FFT frame from audio input and continuously resynthesizes it as a frozen spectral drone. Uses coherent per-bin phase advancement with IFFT overlap-add resynthesis (Hann synthesis window, 75% overlap). Supports three spectral manipulations: pitch shift via bin remapping, spectral tilt (brightness control), and formant shift via cepstral envelope.

**Use when:**
- Turning transient audio events into infinite sustain/drone textures
- Freezing and manipulating spectral snapshots for sound design
- Building pad/drone synthesizers from arbitrary audio input
- Need spectral manipulation (pitch, tilt, formant) on a frozen spectrum

```cpp
class SpectralFreezeOscillator {
    // Lifecycle
    void prepare(double sampleRate, size_t fftSize = 2048) noexcept;
    void reset() noexcept;
    [[nodiscard]] bool isPrepared() const noexcept;

    // Freeze/Unfreeze
    void freeze(const float* inputBlock, size_t blockSize) noexcept;
    void unfreeze() noexcept;
    [[nodiscard]] bool isFrozen() const noexcept;

    // Processing
    void processBlock(float* output, size_t numSamples) noexcept;

    // Parameters
    void setPitchShift(float semitones) noexcept;     // [-24, +24]
    void setSpectralTilt(float dbPerOctave) noexcept;  // [-24, +24]
    void setFormantShift(float semitones) noexcept;    // [-24, +24]
    [[nodiscard]] float getPitchShift() const noexcept;
    [[nodiscard]] float getSpectralTilt() const noexcept;
    [[nodiscard]] float getFormantShift() const noexcept;

    // Query
    [[nodiscard]] size_t getLatencySamples() const noexcept;
    [[nodiscard]] size_t getFftSize() const noexcept;
    [[nodiscard]] size_t getHopSize() const noexcept;
};
```

**Gotchas:**
- `freeze()` does NOT apply an analysis window (raw FFT capture prevents sidelobe beating)
- Output is quantized to FFT bin center frequencies (bin spacing = sampleRate / fftSize)
- Parameter changes take effect on synthesis frame boundaries (every hopSize samples)
- FFT size clamped to power-of-2 in [256, 8192]
- `processBlock()` outputs silence when not frozen or not prepared
- Unfreeze crossfades to silence over one hop duration (fftSize/4 samples)

**Performance:** <0.5% CPU single core @ 44.1kHz, 512 samples, 2048 FFT (SC-003).

**Memory:** ~90 KB without formant, ~170 KB with formant shift (for fftSize=2048).

**Dependencies:** Layer 0 (math_constants.h, window_functions.h, pitch_utils.h, db_utils.h), Layer 1 (fft.h, spectral_buffer.h, spectral_utils.h), Layer 2 (formant_preserver.h)

---

## MultiStageEnvelope (Multi-Stage Envelope Generator)
**Path:** [multi_stage_envelope.h](../../dsp/include/krate/dsp/processors/multi_stage_envelope.h) | **Since:** 0.16.0

Configurable multi-stage envelope generator (4-8 stages) with per-stage time/level/curve, sustain point selection, loop points for LFO-like behavior, and retrigger modes.

```cpp
struct EnvStageConfig {
    float targetLevel = 0.0f;     // [0.0, 1.0]
    float timeMs = 100.0f;       // [0.0, 10000.0]
    EnvCurve curve = EnvCurve::Exponential;
};

enum class MultiStageEnvState : uint8_t { Idle, Running, Sustaining, Releasing };

class MultiStageEnvelope {
    static constexpr int kMinStages = 4;
    static constexpr int kMaxStages = 8;
    static constexpr float kMaxStageTimeMs = 10000.0f;

    // Lifecycle
    void prepare(float sampleRate) noexcept;
    void reset() noexcept;
    void gate(bool on) noexcept;

    // Stage configuration
    void setNumStages(int count) noexcept;           // [4, 8]
    void setStageLevel(int stage, float level) noexcept;
    void setStageTime(int stage, float ms) noexcept;
    void setStageCurve(int stage, EnvCurve curve) noexcept;
    void setStage(int stage, float level, float ms, EnvCurve curve) noexcept;

    // Sustain and loop
    void setSustainPoint(int stage) noexcept;
    void setLoopEnabled(bool enabled) noexcept;
    void setLoopStart(int stage) noexcept;
    void setLoopEnd(int stage) noexcept;
    void setReleaseTime(float ms) noexcept;
    void setRetriggerMode(RetriggerMode mode) noexcept;

    // Processing
    [[nodiscard]] float process() noexcept;
    void processBlock(float* output, size_t numSamples) noexcept;

    // Queries
    [[nodiscard]] MultiStageEnvState getState() const noexcept;
    [[nodiscard]] bool isActive() const noexcept;
    [[nodiscard]] bool isReleasing() const noexcept;
    [[nodiscard]] float getOutput() const noexcept;
    [[nodiscard]] int getCurrentStage() const noexcept;
    [[nodiscard]] int getNumStages() const noexcept;
    [[nodiscard]] int getSustainPoint() const noexcept;
    [[nodiscard]] bool getLoopEnabled() const noexcept;
    [[nodiscard]] int getLoopStart() const noexcept;
    [[nodiscard]] int getLoopEnd() const noexcept;
};
```

**Curve algorithms per stage:**

| Curve | Algorithm | Per-sample cost |
|-------|-----------|----------------|
| Exponential | Normalized one-pole (EarLevel) mapped to actual range | 2 mul + 2 add |
| Linear | Phase-based interpolation | 1 mul + 1 add |
| Logarithmic | Quadratic phase mapping (phase^2 rising, 1-(1-phase)^2 falling) | 2 mul + 1 add |

**When to use:**
- Complex amplitude envelopes beyond ADSR (spit brass, dual-decay, delayed-attack)
- LFO-like cyclic modulation with complex waveshapes (via loop mode)
- MSEG-style modulation sources
- Korg Poly-800 DEG, Yamaha DX7, or Buchla 281 inspired envelope shapes

**When to use ADSREnvelope instead:**
- Standard ADSR envelope is sufficient
- Need velocity scaling (not included in MultiStageEnvelope)
- Per-stage curve control is not needed

**Performance:** ~2.35 ns/sample, 0.01% CPU at 44.1kHz (SC-003 target: <0.05%).

**Dependencies:** Layer 0 (db_utils.h), Layer 1 (envelope_utils.h)

---

## MonoHandler
**Path:** [mono_handler.h](../../dsp/include/krate/dsp/processors/mono_handler.h) | **Since:** 0.16.0

Monophonic note management with legato and portamento. Manages a 16-entry fixed-capacity note stack, implements three note priority algorithms (LastNote, LowNote, HighNote), provides legato mode for envelope retrigger suppression, and offers constant-time portamento that operates linearly in pitch space (semitones). Does not produce audio -- returns `MonoNoteEvent` instructions for the caller (synth voice) to act on.

```cpp
// Event descriptor returned by noteOn/noteOff
struct MonoNoteEvent {
    float frequency;    // Hz (12-TET, A4=440Hz)
    uint8_t velocity;   // 0-127
    bool retrigger;     // true = restart envelopes
    bool isNoteOn;      // true = note active
};

enum class MonoMode : uint8_t { LastNote, LowNote, HighNote };
enum class PortaMode : uint8_t { Always, LegatoOnly };

class MonoHandler {
    // Initialization
    void prepare(double sampleRate) noexcept;

    // Note events -- return MonoNoteEvent instructions
    [[nodiscard]] MonoNoteEvent noteOn(int note, int velocity) noexcept;
    [[nodiscard]] MonoNoteEvent noteOff(int note) noexcept;

    // Portamento -- call once per sample
    [[nodiscard]] float processPortamento() noexcept;
    [[nodiscard]] float getCurrentFrequency() const noexcept;

    // Configuration
    void setMode(MonoMode mode) noexcept;
    void setLegato(bool enabled) noexcept;
    void setPortamentoTime(float ms) noexcept;   // 0-10000 ms
    void setPortamentoMode(PortaMode mode) noexcept;

    // State
    [[nodiscard]] bool hasActiveNote() const noexcept;
    void reset() noexcept;
};
```

**Usage example:**

```cpp
MonoHandler mono;
mono.prepare(44100.0);
mono.setPortamentoTime(50.0f);
mono.setLegato(true);

// On MIDI note-on
auto event = mono.noteOn(60, 100);
if (event.retrigger) {
    envelope.trigger();
}

// Per-sample in audio callback
for (int i = 0; i < blockSize; ++i) {
    float freq = mono.processPortamento();
    oscillator.setFrequency(freq);
    output[i] = oscillator.process() * envelope.process();
}

// On MIDI note-off
auto offEvent = mono.noteOff(60);
if (!offEvent.isNoteOn) {
    envelope.release();
}
```

**When to use:**
- Mono synth voice where only one note sounds at a time
- Mono mode in a polyphonic synth engine (complementary to VoiceAllocator)
- Lead and bass synth patches requiring legato phrasing and portamento
- Classic mono synth emulation (Minimoog low-note, Korg MS-20 high-note, etc.)

**When to use VoiceAllocator instead:**
- Polyphonic voice management (multiple simultaneous notes)
- Voice stealing, unison, round-robin allocation

**Memory:** ~72 bytes per instance (16-entry note stack + portamento state). Real-time safe, single-threaded.

**Dependencies:** Layer 0 (midi_utils.h, pitch_utils.h, db_utils.h), Layer 1 (LinearRamp from smoother.h)

---

## NoteProcessor
**Path:** [note_processor.h](../../dsp/include/krate/dsp/processors/note_processor.h) | **Since:** 0.17.0

MIDI note processing with pitch bend smoothing and velocity curve mapping. Converts MIDI note numbers to frequencies using 12-TET with configurable A4 tuning (400-480 Hz), applies smoothed pitch bend with configurable range (0-24 semitones), and maps velocity through four curve types (Linear, Soft, Hard, Fixed) with multi-destination depth scaling (amplitude, filter, envelope time).

```cpp
struct VelocityOutput {
    float amplitude    = 0.0f;  // Velocity scaled for amplitude
    float filter       = 0.0f;  // Velocity scaled for filter cutoff
    float envelopeTime = 0.0f;  // Velocity scaled for envelope time
};

class NoteProcessor {
    // Initialization
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    // Pitch bend
    void setPitchBend(float bipolar) noexcept;
    [[nodiscard]] float processPitchBend() noexcept;
    [[nodiscard]] float getFrequency(uint8_t note) const noexcept;

    // Pitch bend configuration
    void setPitchBendRange(float semitones) noexcept;   // [0, 24], default 2
    void setSmoothingTime(float ms) noexcept;            // default 5ms

    // Tuning
    void setTuningReference(float hz) noexcept;          // [400, 480], default 440
    [[nodiscard]] float getTuningReference() const noexcept;

    // Velocity
    void setVelocityCurve(VelocityCurve curve) noexcept;
    [[nodiscard]] VelocityOutput mapVelocity(int velocity) const noexcept;
    void setAmplitudeVelocityDepth(float depth) noexcept;   // [0, 1], default 1.0
    void setFilterVelocityDepth(float depth) noexcept;      // [0, 1], default 0.0
    void setEnvelopeTimeVelocityDepth(float depth) noexcept; // [0, 1], default 0.0
};
```

**Usage example:**

```cpp
NoteProcessor noteProc;
noteProc.prepare(44100.0);
noteProc.setTuningReference(442.0f);
noteProc.setVelocityCurve(VelocityCurve::Soft);
noteProc.setAmplitudeVelocityDepth(1.0f);
noteProc.setFilterVelocityDepth(0.5f);

// Per note-on
VelocityOutput vel = noteProc.mapVelocity(100);

// Per audio block (once, shared by all voices)
noteProc.setPitchBend(0.5f);
noteProc.processPitchBend();

// Per voice
float freq = noteProc.getFrequency(69);
```

**When to use:**
- Polyphonic/monophonic synthesizers needing note-to-frequency conversion
- Any voice engine requiring smoothed pitch bend
- Instruments needing configurable velocity response curves
- Multi-destination velocity routing (amplitude + filter + envelope)

**Usage pattern:** prepare once, processPitchBend once per block, getFrequency per voice, mapVelocity per note-on.

**Memory:** ~60 bytes per instance (OnePoleSmoother + cached state). Real-time safe, single-threaded.

**Dependencies:** Layer 0 (midi_utils.h, pitch_utils.h, db_utils.h), Layer 1 (OnePoleSmoother from smoother.h)

---

## TranceGate
**Path:** [trance_gate.h](../../dsp/include/krate/dsp/processors/trance_gate.h) | **Since:** 0.10.0

Rhythmic energy shaper -- pattern-driven VCA that applies a repeating step pattern as multiplicative gain to audio. Provides click-free transitions via asymmetric one-pole smoothing, Euclidean pattern generation, depth-controlled mixing, tempo-synced and free-running modes, and per-voice/global clock modes. Designed for placement post-distortion, pre-VCA in the Ruinae voice chain.

```cpp
struct GateStep {
    float level{1.0f};  // 0.0 = silence, 1.0 = full volume
};

struct TranceGateParams {
    int numSteps{16};                                // [2, 32]
    float rateHz{4.0f};                              // Free-run Hz [0.1, 100.0]
    float depth{1.0f};                               // [0.0, 1.0]: 0 = bypass, 1 = full
    float attackMs{2.0f};                            // [1.0, 20.0] ms
    float releaseMs{10.0f};                          // [1.0, 50.0] ms
    float phaseOffset{0.0f};                         // [0.0, 1.0]
    bool tempoSync{true};                            // true = tempo, false = free-run
    NoteValue noteValue{NoteValue::Sixteenth};       // Step note value
    NoteModifier noteModifier{NoteModifier::None};   // Dotted/Triplet
    bool perVoice{true};                             // true = reset on noteOn
};

class TranceGate {
    static constexpr int kMaxSteps = 32;
    static constexpr int kMinSteps = 2;

    // Lifecycle
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    // Configuration
    void setParams(const TranceGateParams& params) noexcept;
    void setTempo(double bpm) noexcept;

    // Pattern Control
    void setStep(int index, float level) noexcept;
    void setPattern(const std::array<float, 32>& pattern, int numSteps) noexcept;
    void setEuclidean(int hits, int steps, int rotation = 0) noexcept;

    // Processing
    [[nodiscard]] float process(float input) noexcept;
    void processBlock(float* buffer, size_t numSamples) noexcept;      // mono
    void processBlock(float* left, float* right, size_t numSamples) noexcept; // stereo

    // Queries
    [[nodiscard]] float getGateValue() const noexcept;
    [[nodiscard]] int getCurrentStep() const noexcept;
};
```

**When to use:**
- Rhythmic amplitude gating (trance gate, sidechain-style pumping)
- Pattern-driven volume modulation with float-level steps (ghost notes, accents)
- Euclidean rhythm generation for polyrhythmic effects
- Any processor needing tempo-synced or free-running step patterns with click-free transitions
- Post-distortion, pre-VCA position in synthesizer voice chains

**Usage pattern:** prepare once, setParams/setTempo per block, process per sample or processBlock per block. Per-voice mode: call reset() on note-on. Global mode: continuous clock.

**Memory:** ~200 bytes per instance (32-float pattern array + 2 smoothers + timing state). Header-only, real-time safe, single-threaded.

**Dependencies:** Layer 0 (euclidean_pattern.h, note_value.h), Layer 1 (OnePoleSmoother from smoother.h)

---

## ArpeggiatorCore
**Path:** [arpeggiator_core.h](../../dsp/include/krate/dsp/processors/arpeggiator_core.h) | **Since:** 0.11.0

Arpeggiator timing and event generation. Composes HeldNoteBuffer + NoteSelector (Layer 1) with integer sample-accurate timing to produce ArpEvent sequences. Contains six `ArpLane<T>` members (velocity: `float`, gate: `float`, pitch: `int8_t`, modifier: `uint8_t`, ratchet: `uint8_t`, condition: `uint8_t`) that advance independently on each arp step, enabling polymetric lane patterns. The ratchet lane (Spec 074) stores per-step subdivision counts (1-4); when a step has ratchet count N > 1, `fireStep()` emits the first sub-step and initializes sub-step tracking state, then `processBlock()` emits the remaining N-1 sub-steps via a `NextEvent::SubStep` event type in the jump-ahead loop. Euclidean timing mode (Spec 075) adds a pre-fire gating check in `fireStep()` using the existing `EuclideanPattern` class (Layer 0) to determine which steps fire notes (hits) and which are silent (rests). Conditional trig system (Spec 076) adds per-step condition evaluation (probability, A:B ratios, First-loop-only, Fill/NotFill) between Euclidean gating and modifier evaluation, creating patterns that evolve over multiple loops. Spice/Dice variation overlay (Spec 077) adds four parallel overlay arrays blended with original lane values via a Spice knob (0-100%), and a Humanize system adds per-step random timing/velocity/gate offsets via a dedicated PRNG. Scale mode (Spec 084) adds an optional `ScaleHarmonizer` (Layer 0) that interprets pitch lane offsets as scale degree offsets instead of chromatic semitones when a non-Chromatic scale is active, and optionally quantizes incoming MIDI notes to the nearest scale note before they enter the held note pool. Sequencer Note lane (Spec 142, Gradus only) adds an optional 10th lane (`seqNoteLane_` + parallel `seqRestFlags_`) that holds a 32-step pitch/rest pattern; when `setSourceMode(SourceMode::Sequencer)` is active the lane provides the source pitch (transposed by `heldRoot - 60`) and bypasses the entire ArpMode/Octave/Markov/Euclidean/Pin/Range traversal — in Live mode the lane and its branch are completely inert (no state read, no advance), guaranteeing byte-identical MIDI for Ruinae and pre-feature Gradus presets. Header-only, zero heap allocation in all methods.

```cpp
enum class LatchMode : uint8_t { Off, Hold, Add };
enum class ArpRetriggerMode : uint8_t { Off, Note, Beat };

// Conditional trigger type (Spec 076)
enum class TrigCondition : uint8_t {
    Always = 0,       // Step fires unconditionally (default)
    Prob10, Prob25, Prob50, Prob75, Prob90,     // Probability (10/25/50/75/90%)
    Ratio_1_2, Ratio_2_2,                       // A:B ratios (mod 2)
    Ratio_1_3, Ratio_2_3, Ratio_3_3,            // A:B ratios (mod 3)
    Ratio_1_4, Ratio_2_4, Ratio_3_4, Ratio_4_4, // A:B ratios (mod 4)
    First,            // Fire only on first loop (loopCount == 0)
    Fill,             // Fire only when fill mode is active
    NotFill,          // Fire only when fill mode is NOT active
    kCount            // Sentinel (18). Not a valid condition.
};

// Per-step modifier bitmask flags (Spec 073)
enum ArpStepFlags : uint8_t {
    kStepActive = 0x01,  // Step produces a noteOn (cleared = Rest)
    kStepTie    = 0x02,  // Sustain previous note (suppress noteOff and noteOn)
    kStepSlide  = 0x04,  // Legato transition (suppress noteOff, emit legato noteOn)
    kStepAccent = 0x08   // Velocity boost by accentVelocity_ amount
};

struct ArpEvent {
    enum class Type : uint8_t { NoteOn, NoteOff };
    Type type{Type::NoteOn};
    uint8_t note{0};
    uint8_t velocity{0};
    int32_t sampleOffset{0};
    bool legato{false};   // true for slide/legato behavior (Spec 073)
};

class ArpeggiatorCore {
    static constexpr size_t kMaxEvents = 128;   // Increased from 64 for ratcheted Chord mode (Spec 074)
    static constexpr size_t kMaxPendingNoteOffs = 32;

    // Lifecycle
    void prepare(double sampleRate, size_t maxBlockSize) noexcept;
    void reset() noexcept;

    // MIDI Input
    void noteOn(uint8_t note, uint8_t velocity) noexcept;
    void noteOff(uint8_t note) noexcept;

    // Configuration
    void setEnabled(bool enabled) noexcept;
    void setMode(ArpMode mode) noexcept;
    void setOctaveRange(int octaves) noexcept;       // [1, 4]
    void setOctaveMode(OctaveMode mode) noexcept;
    void setTempoSync(bool sync) noexcept;
    void setNoteValue(NoteValue val, NoteModifier mod) noexcept;
    void setFreeRate(float hz) noexcept;              // [0.5, 50.0] Hz
    void setGateLength(float percent) noexcept;       // [1, 200] %
    void setSwing(float percent) noexcept;            // [0, 75] %
    void setLatchMode(LatchMode mode) noexcept;
    void setRetrigger(ArpRetriggerMode mode) noexcept;
    void setAccentVelocity(int amount) noexcept;      // [0, 127] (Spec 073)
    void setSlideTime(float ms) noexcept;             // [0.0, 500.0] ms (Spec 073)

    // Scale mode (Spec 084)
    void setScaleType(ScaleType type) noexcept;        // Delegates to scaleHarmonizer_.setScale()
    void setRootNote(int rootNote) noexcept;           // Delegates to scaleHarmonizer_.setKey()
    void setScaleQuantizeInput(bool enabled) noexcept; // Enable/disable input note quantization

    // Lane accessors (Spec 072)
    ArpLane<float>& velocityLane() noexcept;          // Per-step velocity scaling [0,1]
    ArpLane<float>& gateLane() noexcept;              // Per-step gate multiplier [0.01,2.0]
    ArpLane<int8_t>& pitchLane() noexcept;            // Per-step pitch offset [-24,+24] semitones or scale degrees (Spec 084)
    const ArpLane<float>& velocityLane() const noexcept;
    const ArpLane<float>& gateLane() const noexcept;
    const ArpLane<int8_t>& pitchLane() const noexcept;

    // Modifier lane accessor (Spec 073)
    ArpLane<uint8_t>& modifierLane() noexcept;        // Per-step bitmask flags (ArpStepFlags)
    const ArpLane<uint8_t>& modifierLane() const noexcept;

    // Ratchet lane accessor (Spec 074)
    ArpLane<uint8_t>& ratchetLane() noexcept;         // Per-step ratchet count [1-4]
    const ArpLane<uint8_t>& ratchetLane() const noexcept;

    // Condition lane accessor (Spec 076)
    ArpLane<uint8_t>& conditionLane() noexcept;       // Per-step TrigCondition enum [0-17]
    const ArpLane<uint8_t>& conditionLane() const noexcept;

    // Fill mode (Spec 076)
    void setFillActive(bool active) noexcept;         // Set fill mode toggle (real-time safe)
    [[nodiscard]] bool fillActive() const noexcept;   // Get current fill mode state

    // Spice/Dice & Humanize (Spec 077)
    void setSpice(float value) noexcept;              // Blend amount [0, 1], clamped
    [[nodiscard]] float spice() const noexcept;       // Get current Spice blend amount
    void setHumanize(float value) noexcept;           // Humanize amount [0, 1], clamped
    [[nodiscard]] float humanize() const noexcept;    // Get current Humanize amount
    void triggerDice() noexcept;                      // Generate new random overlay (128 PRNG calls)

    // Euclidean timing (Spec 075)
    void setEuclideanSteps(int steps) noexcept;       // [2, 32], re-clamps hits, regenerates pattern
    void setEuclideanHits(int hits) noexcept;         // [0, euclideanSteps_], regenerates pattern
    void setEuclideanRotation(int rotation) noexcept; // [0, 31], regenerates pattern
    void setEuclideanEnabled(bool enabled) noexcept;  // false->true resets position to 0
    [[nodiscard]] bool euclideanEnabled() const noexcept;
    [[nodiscard]] int euclideanHits() const noexcept;
    [[nodiscard]] int euclideanSteps() const noexcept;
    [[nodiscard]] int euclideanRotation() const noexcept;

    // Processing
    size_t processBlock(const BlockContext& ctx,
                        std::span<ArpEvent> outputEvents) noexcept;
};
```

**When to use:**
- MIDI arpeggiator with sample-accurate event timing (NoteOn/NoteOff at exact sample offsets)
- Tempo-synced or free-running rate arpeggio generation
- Three latch modes: Off (stop on release), Hold (sustain pattern, replace on new input), Add (accumulate notes)
- Three retrigger modes: Off (continue), Note (reset on noteOn), Beat (reset at bar boundaries)
- Swing timing for shuffle rhythms (0-75%)
- Gate length control (1-200%) including legato overlap at gate > 100%
- Chord mode support (NoteSelector returns multiple notes simultaneously)
- Per-step velocity shaping, gate length modulation, and pitch offset via independent lanes (Spec 072)
- Per-step ratcheting (1-4 sub-step retriggered repetitions) via independent ratchet lane (Spec 074)
- Euclidean timing mode for Bjorklund-algorithm rhythmic gating (E(k,n) patterns like tresillo, cinquillo, bossa nova) with rotation (Spec 075)
- Conditional triggers for evolving multi-loop patterns: probability (10/25/50/75/90%), A:B ratios (1:2 through 4:4), First-loop-only, Fill/NotFill performance toggle (Spec 076)
- Spice/Dice controlled randomization: non-destructive variation overlay on velocity, gate, ratchet, and condition lanes with blend knob (0-100%) (Spec 077)
- Humanize micro-timing: per-step random offsets for timing (+/-20ms), velocity (+/-15), and gate (+/-10%) for organic feel (Spec 077)
- Scale mode: pitch lane interprets step values as scale degree offsets (instead of semitone offsets) when a non-Chromatic scale is active, with optional input note quantization to snap out-of-key notes to the nearest scale note (Spec 084)

**Usage example:**

```cpp
ArpeggiatorCore arp;
arp.prepare(44100.0, 512);
arp.setEnabled(true);
arp.setMode(ArpMode::Up);
arp.setNoteValue(NoteValue::Eighth, NoteModifier::None);
arp.setGateLength(80.0f);
arp.noteOn(60, 100);
arp.noteOn(64, 100);

// Configure ratchet: step 0 = normal (1x), step 1 = double (2x)
arp.ratchetLane().setLength(2);
arp.ratchetLane().setStep(0, static_cast<uint8_t>(1));
arp.ratchetLane().setStep(1, static_cast<uint8_t>(2));

std::array<ArpEvent, 128> events;  // Must be >= kMaxEvents (128)
BlockContext ctx;
ctx.sampleRate = 44100.0;
ctx.blockSize = 512;
ctx.tempoBPM = 120.0;
ctx.isPlaying = true;
size_t count = arp.processBlock(ctx, events);
// events[0..count-1] contain sample-accurate NoteOn/NoteOff events
// Step 1 will produce 2 evenly-spaced noteOn/noteOff pairs within its duration

// Configure Euclidean timing: E(3,8) tresillo pattern (Spec 075)
arp.setEuclideanSteps(8);
arp.setEuclideanHits(3);
arp.setEuclideanRotation(0);
arp.setEuclideanEnabled(true);
// Steps 0, 3, 6 will fire noteOn; steps 1, 2, 4, 5, 7 are silent rests
// All lanes (velocity, gate, pitch, modifier, ratchet, condition) still advance on rest steps

// Configure conditional triggers: Prob50 on step 0, Fill on step 1 (Spec 076)
arp.conditionLane().setLength(2);
arp.conditionLane().setStep(0, static_cast<uint8_t>(TrigCondition::Prob50));
arp.conditionLane().setStep(1, static_cast<uint8_t>(TrigCondition::Fill));
arp.setFillActive(true);   // Fill-conditioned steps fire when fill is active
// Step 0 fires ~50% of the time; step 1 fires only when fill mode is ON

// Configure Spice/Dice: random variation overlay (Spec 077)
arp.triggerDice();         // Generate random overlay values for all 4 lanes
arp.setSpice(0.5f);        // 50% blend between original lane values and overlay
// velocity = lerp(original, overlay, 0.5), gate = lerp(original, overlay, 0.5)
// ratchet = round(lerp(original, overlay, 0.5)), condition = threshold at 50%

// Configure Humanize: per-step random offsets (Spec 077)
arp.setHumanize(0.3f);     // 30% humanize = +/-6ms timing, +/-4.5 velocity, +/-3% gate
// Both Spice and Humanize compose: Spice modifies lane-read values (macro variation),
// then Humanize adds per-step micro-offsets on top of the already-Spiced values
```

**Enumerations:**
- `LatchMode` (Off, Hold, Add) -- controls how the arp handles key release. Defined in `arpeggiator_core.h` for use by the Ruinae plugin parameter mapping.
- `ArpRetriggerMode` (Off, Note, Beat) -- controls when the arp pattern resets. Named distinctly from `RetriggerMode` in `envelope_utils.h` to prevent ODR violations.
- `ArpStepFlags` (kStepActive=0x01, kStepTie=0x02, kStepSlide=0x04, kStepAccent=0x08) -- per-step modifier bitmask flags (Spec 073). Underlying type is `uint8_t`. Flags are combinable via bitwise OR; priority evaluation order in `fireStep()` is Rest (Active not set) > Tie > Slide > Accent.
- `TrigCondition` (Always=0 through NotFill=17, kCount=18) -- per-step conditional trigger type (Spec 076). Underlying type is `uint8_t`. Values 0-17 are valid conditions; kCount (18) is a sentinel for bounds checking. Stored in `ArpLane<uint8_t>`. Always (0) is the default (unconditional fire).

**Lane integration (Spec 072):**
- `velocityLane_` (`ArpLane<float>`): Each step value scales note velocity via `velocity * velScale`, clamped to [1, 127]. Default step[0] = 1.0 (passthrough).
- `gateLane_` (`ArpLane<float>`): Each step value multiplies gate duration via `calculateGateDuration(float gateLaneValue)`, clamped to minimum 1 sample. Default step[0] = 1.0 (no change).
- `pitchLane_` (`ArpLane<int8_t>`): Each step value is added to the note number, clamped to [0, 127]. Default step[0] = 0 (no offset).
- `resetLanes()`: Private method that calls `reset()` on all six lanes (velocity, gate, pitch, modifier, ratchet, condition) and resets `tieActive_` state to `false`, clears ratchet sub-step state (`ratchetSubStepsRemaining_ = 0`, `ratchetSubStepCounter_ = 0`), resets `conditionLane_` position to 0 and `loopCount_` to 0 (Spec 076). The `fillActive_` flag and `conditionRng_` state are intentionally NOT reset (FR-022, FR-035). The overlay arrays (`velocityOverlay_`, `gateOverlay_`, `ratchetOverlay_`, `conditionOverlay_`), `spice_`, `humanize_`, `spiceDiceRng_`, and `humanizeRng_` are intentionally NOT reset -- they are generative state and user-controlled parameters that persist until explicitly changed (Spec 077, FR-025 through FR-029). Invoked from `reset()`, retrigger (Note mode on `noteOn()`), and transport-restart (Beat mode on bar boundary in `processBlock()`).
- `calculateGateDuration(float gateLaneValue = 1.0f)`: Extended signature multiplies the global gate formula by the lane value: `std::max(size_t{1}, static_cast<size_t>(static_cast<double>(stepDuration) * static_cast<double>(gatePct) / 100.0 * static_cast<double>(gateLaneValue)))`. When `gateLaneValue == 1.0f`, produces bit-identical results to the Phase 3 formula (SC-002).
- In `fireStep()`: velocity, gate, pitch, modifier, ratchet, and condition lanes each call `advance()` once per step tick. Chord mode applies the same lane values to all notes in the chord equally.

**Modifier lane integration (Spec 073):**
- `modifierLane_` (`ArpLane<uint8_t>`): Each step value is a bitmask of `ArpStepFlags`. Default step[0] = `kStepActive` (0x01, normal note output).
- Exposes accessor: `modifierLane()`; configuration setters: `setAccentVelocity(int)`, `setSlideTime(float)`.
- `ArpEvent` extended with `bool legato{false}` for slide/legato behavior. When a Slide step is evaluated in `fireStep()`, the emitted `ArpEvent` has `legato = true`, signaling the engine to apply portamento and suppress envelope retrigger.
- Modifier evaluation priority in `fireStep()`: Rest (kStepActive not set) > Tie (kStepTie) > Slide (kStepSlide) > Accent (kStepAccent). Rest suppresses noteOn and emits pending noteOffs. Tie sustains the previous note across steps. Slide emits a legato noteOn without preceding noteOff. Accent boosts velocity by `accentVelocity_` after velocity lane scaling.
- In `fireStep()`: modifier lane advances in both the normal path and the `result.count == 0` defensive branch (held buffer empty), ensuring all six lanes advance exactly once per arp step tick regardless of held note state.

**Ratchet lane integration (Spec 074):**
- `ratchetLane_` (`ArpLane<uint8_t>`): Each step value stores a subdivision count from 1 to 4. Default length = 1, default step[0] = 1 (no ratcheting). Cycles independently of all other lanes, participating in the polymetric lane system.
- Exposes const and non-const `ratchetLane()` accessors following the same pattern as `velocityLane()`, `gateLane()`, `pitchLane()`, and `modifierLane()`.
- **Constructor initialization**: `ratchetLane_.setStep(0, static_cast<uint8_t>(1))` -- ArpLane<uint8_t> zero-initializes steps to 0, which would be an invalid ratchet count. The constructor explicitly sets step 0 to 1.
- **Ratchet count clamping**: At the DSP read site in `fireStep()`, the ratchet value is always clamped via `std::max(uint8_t{1}, ratchetLane_.advance())`, providing defense-in-depth against invalid count 0.

**Ratchet sub-step state members (Spec 074 + Ratchet Swing):**
- `ratchetSubStepsRemaining_` (`uint8_t`, default 0): Number of sub-steps left to fire after the first one emitted by `fireStep()`. When 0, no ratchet sub-step processing occurs in `processBlock()`.
- `ratchetSubStepDurations_` (`std::array<size_t, 4>`, default {}): Per-sub-step durations in samples, computed by `computeSwungSubStepDurations()`. When swing is 50% (default), all entries equal `currentStepDuration_ / ratchetCount`. When swing > 50%, even-indexed sub-steps (long) get `round(pairDuration * swingRatio)` and odd-indexed sub-steps (short) get the complement. Replaces the former single `ratchetSubStepDuration_`.
- `ratchetSubStepCounter_` (`size_t`, default 0): Sample counter tracking progress within the current sub-step interval. Reset to 0 after each sub-step fires.
- `ratchetSubStepIndex_` (`uint8_t`, default 0): Index of the current sub-step being played (0-based). Incremented in `fireSubStep()` before emitting the noteOn. Reset to 0 alongside `ratchetSubStepsRemaining_` in all clear paths.
- `ratchetTotalSubSteps_` (`uint8_t`, default 0): Total sub-step count for the current step. Stored at initialization for reference.
- `ratchetNote_` (`uint8_t`, default 0): MIDI note number for single-note ratchet retriggering.
- `ratchetVelocity_` (`uint8_t`, default 0): Non-accented velocity for sub-steps 2..N. Stores the velocity BEFORE accent is applied (the first sub-step uses the accented velocity emitted directly from `fireStep()`).
- `ratchetGateDurations_` (`std::array<size_t, 4>`, default {}): Per-sub-step gate durations in samples, computed by `computeSwungSubStepDurations()`. Each entry is `max(1, subStepDuration[i] * gateLengthPercent_ / 100 * gateLaneValue)`, using the per-sub-step duration (not the uniform base). Replaces the former single `ratchetGateDuration_`.
- `ratchetIsLastSubStep_` (`bool`, default false): True when the sub-step about to fire is the final one. Used to conditionally apply Tie/Slide look-ahead: only the last sub-step checks the next step's modifier flags; intermediate sub-steps always schedule their gate noteOffs normally.
- `ratchetNotes_` (`std::array<uint8_t, 32>`, default {}): Chord mode MIDI note numbers for ratchet retriggering.
- `ratchetVelocities_` (`std::array<uint8_t, 32>`, default {}): Chord mode non-accented velocities for sub-steps 2..N.
- `ratchetNoteCount_` (`size_t`, default 0): Number of notes in chord mode ratcheting (1 for single note mode).
- `ratchetSwing_` (`float`, default 0.50f): Swing ratio stored as 0.50-0.75. Set via `setRatchetSwing(float percent)` which clamps the input to [50, 75] and divides by 100.

**`fireStep()` ratchet initialization pattern (Spec 074):**

The ratchet lane is advanced in `fireStep()` at the same call site as the other four lane advances (velocity, gate, pitch, modifier). The initialization follows this sequence:

1. **Lane advance**: `uint8_t ratchetCount = std::max(uint8_t{1}, ratchetLane_.advance())` -- advances the ratchet lane and clamps the returned value to minimum 1.
2. **Modifier evaluation happens FIRST**: Rest and Tie modifiers are evaluated before the ratchet initialization block. If the step is Rest (kStepActive not set) or Tie, `fireStep()` returns early without initializing any ratchet sub-step state. This ensures Rest and Tie suppress ratcheting entirely.
3. **Ratchet count 1 (identity)**: When `ratchetCount == 1`, the existing non-ratcheted code path executes unchanged, producing bit-identical output to pre-ratchet behavior.
4. **Ratchet count > 1 (subdivision)**: When `ratchetCount > 1` and the step is active (not Rest/Tie):
   - Call `computeSwungSubStepDurations(currentStepDuration_, ratchetCount, gateScale, gateOffsetRatio)` to fill `ratchetSubStepDurations_[]` and `ratchetGateDurations_[]` arrays with per-sub-step values (swing-aware)
   - Set `ratchetSubStepIndex_ = 0` and `ratchetTotalSubSteps_ = ratchetCount`
   - Emit the **first sub-step** noteOn with modifiers applied (Accent boosts velocity; Slide sets `legato = true`)
   - Store the **pre-accent** velocity in `ratchetVelocity_` (or `ratchetVelocities_[]` for chord mode) for subsequent sub-steps
   - Initialize all ratchet state: `ratchetSubStepsRemaining_ = ratchetCount - 1`, counter = 0, note/velocity stored
   - Set `ratchetIsLastSubStep_ = (ratchetSubStepsRemaining_ == 1)`
   - Schedule pending noteOff using `ratchetGateDurations_[0]` for the first sub-step (unless it is the last sub-step with Tie/Slide look-ahead suppression)
5. **Defensive branch (`result.count == 0`)**: When the held note buffer is empty, the ratchet lane still advances via `ratchetLane_.advance()` and `ratchetSubStepsRemaining_` is set to 0. The condition lane also advances via `conditionLane_.advance()` with loop count wrap detection (Spec 076), keeping all six lanes synchronized.

**`processBlock()` SubStep handler pattern (Spec 074):**

The `processBlock()` jump-ahead loop is extended with a `NextEvent::SubStep` event type. The local enum becomes:

```cpp
enum class NextEvent { BlockEnd, NoteOff, Step, SubStep, BarBoundary };
```

**Event priority rule**: `BarBoundary > NoteOff > Step > SubStep`. SubStep has the lowest priority. When SubStep coincides with BarBoundary, the bar boundary fires and clears sub-step state. When SubStep coincides with NoteOff, the NoteOff fires first (consistent with FR-021 ordering). When SubStep coincides with Step, the Step fires (a new step starts, overriding pending sub-steps).

**Sub-step distance calculation**: When `ratchetSubStepsRemaining_ > 0`, the loop computes `samplesUntilSubStep = ratchetSubStepDurations_[ratchetSubStepIndex_] - ratchetSubStepCounter_` and includes it in the minimum-jump calculation. The index selects the correct (swing-aware) duration for the current sub-step.

**Time advance**: After each jump, `ratchetSubStepCounter_ += jump` when `ratchetSubStepsRemaining_ > 0`.

**SubStep handler** (implemented as `fireSubStep()` private method):
1. `emitDuePendingNoteOffs(sampleOffset)` -- emit all pending noteOffs due at this sample offset BEFORE the noteOn (FR-021 ordering)
2. Emit noteOn(s) for ratcheted note(s) using stored `ratchetNote_`/`ratchetVelocity_` (single) or `ratchetNotes_`/`ratchetVelocities_`/`ratchetNoteCount_` (chord). Sub-steps after the first always use `legato = false`.
3. Update `currentArpNotes_`/`currentArpNoteCount_` tracking
4. Check `ratchetIsLastSubStep_` flag: if true, read the next step's modifier flags and suppress gate noteOff if next step is Tie or Slide (look-ahead). Intermediate sub-steps always schedule their gate noteOffs.
5. `addPendingNoteOff()` -- schedule the new gate noteOff at `ratchetGateDurations_[ratchetSubStepIndex_]` (unless suppressed by look-ahead)
6. Decrement `ratchetSubStepsRemaining_`, reset `ratchetSubStepCounter_ = 0`
7. Update `ratchetIsLastSubStep_ = (ratchetSubStepsRemaining_ == 1)` for the next sub-step

**NoteOff-coincident SubStep**: After processing a `NextEvent::NoteOff` event, the loop checks whether `ratchetSubStepCounter_ >= ratchetSubStepDuration_` and `ratchetSubStepsRemaining_ > 0`. If both are true, the SubStep handler fires at the same sample offset, following the pattern used when NoteOff and Step coincide in the existing implementation.

**State clearing**: Ratchet sub-step state (`ratchetSubStepsRemaining_`, `ratchetSubStepCounter_`) is cleared in three locations:
- `resetLanes()` (called from `reset()`, retrigger, bar boundary)
- `setEnabled(false)` (disable path, FR-026)
- Transport stop (`!ctx.isPlaying && wasPlaying_` path in `processBlock()`, FR-027)

**`kMaxEvents` update (Spec 074):**
- Increased from 64 to 128. Worst case: Chord mode with 16 held notes, ratchet count 4, produces 4 sub-steps x 16 notes x 2 events (NoteOn + NoteOff) = 128 events within a single step duration. The processor-side `arpEvents_` buffer in `processor.h` was already 128 elements; only the DSP constant needed updating.

**Euclidean timing integration (Spec 075):**

Euclidean timing mode adds a pre-fire gating check in `fireStep()` that determines which steps fire notes (hits) and which are silent (rests), using the Bjorklund algorithm via the existing `EuclideanPattern` class (Layer 0).

*Euclidean state members:*
- `euclideanEnabled_` (`bool`, default `false`): Whether Euclidean timing mode is active. When `false`, the arp behaves identically to Phase 6 (all steps fire).
- `euclideanHits_` (`int`, default 4): Number of pulses (k) in the E(k,n) pattern, range [0, 32]. A value of 0 produces an all-silent pattern; a value equal to `euclideanSteps_` produces an all-active pattern.
- `euclideanSteps_` (`int`, default 8): Number of steps (n) in the E(k,n) pattern, range [2, 32].
- `euclideanRotation_` (`int`, default 0): Rotation offset applied to the pattern, range [0, 31]. Different rotations of the same E(k,n) produce distinct rhythmic variants.
- `euclideanPosition_` (`size_t`, default 0): Current step position in the Euclidean pattern, range [0, euclideanSteps_-1]. Advances once per arp step tick, wrapping at `euclideanSteps_`.
- `euclideanPattern_` (`uint32_t`, default 0 as member initializer): Pre-computed bitmask from `EuclideanPattern::generate()`. The constructor calls `regenerateEuclideanPattern()` so the field holds E(4,8,0) at construction time.

*Private helper:*
- `regenerateEuclideanPattern()`: Calls `EuclideanPattern::generate(euclideanHits_, euclideanSteps_, euclideanRotation_)` and stores the result in `euclideanPattern_`. Called by all three parameter setters, the constructor, and `reset()`.

*Setter methods:*
- `setEuclideanSteps(int steps)`: Clamps steps to [EuclideanPattern::kMinSteps (2), EuclideanPattern::kMaxSteps (32)], re-clamps `euclideanHits_` to [0, new step count], calls `regenerateEuclideanPattern()`.
- `setEuclideanHits(int hits)`: Clamps hits to [0, `euclideanSteps_`], calls `regenerateEuclideanPattern()`.
- `setEuclideanRotation(int rotation)`: Clamps rotation to [0, EuclideanPattern::kMaxSteps - 1 (31)], calls `regenerateEuclideanPattern()`.
- `setEuclideanEnabled(bool enabled)`: When transitioning from disabled to enabled, resets `euclideanPosition_` to 0 but does NOT clear ratchet sub-step state (in-flight sub-steps complete normally). When transitioning from enabled to disabled, no cleanup is needed.

*Getter methods:*
- `euclideanEnabled()`, `euclideanHits()`, `euclideanSteps()`, `euclideanRotation()`: Return the current configuration values (not the bitmask). All are `[[nodiscard]] inline ... const noexcept`.

*Evaluation order in `fireStep()`:*
1. All lane advances (velocity, gate, pitch, modifier, ratchet, condition) -- unconditional on every step tick. Condition lane wrap detection: if `conditionLane_.currentStep() == 0` after advance, `++loopCount_` (Spec 076).
2. **Euclidean gating** -- if enabled, checks `EuclideanPattern::isHit()` at current position, advances position. If rest: emits noteOff for sounding notes, breaks tie chain (`tieActive_ = false`), increments swing counter, recalculates step duration, returns early. Condition is NOT evaluated on Euclidean rest steps; PRNG is NOT consumed.
3. **Condition evaluation** (Spec 076) -- calls `evaluateCondition(condValue)`. If condition fails: identical cleanup to Euclidean rest (cancel pending noteOffs, emit noteOff for sounding notes, `currentArpNoteCount_ = 0`, `tieActive_ = false`, increment swing counter, recalculate step duration, return early). If condition passes: proceeds to modifier evaluation.
4. Modifier priority chain (Rest > Tie > Slide > Accent)
5. Ratcheting

*Lifecycle integration:*
- `resetLanes()`: Resets `euclideanPosition_` to 0 (after ratchet state reset). Also resets `conditionLane_` position to 0 and `loopCount_` to 0 (Spec 076). `fillActive_` and `conditionRng_` are intentionally NOT reset. Overlay arrays, `spice_`, `humanize_`, `spiceDiceRng_`, and `humanizeRng_` are intentionally NOT reset (Spec 077, FR-025 through FR-029). Ensures retrigger (Note and Beat modes) and enable/disable transitions restart the Euclidean pattern and condition lane from step 0 without disturbing the user's generative state.
- `reset()`: Calls `resetLanes()` then `regenerateEuclideanPattern()` to regenerate the pattern from current parameters.
- Constructor: Calls `regenerateEuclideanPattern()` after member initialization so `euclideanPattern_` starts as E(4,8,0) rather than zero. Also calls `conditionLane_.setStep(0, static_cast<uint8_t>(TrigCondition::Always))` for explicit clarity (Spec 076).

*Defensive branch:*
- In the `result.count == 0` branch in `fireStep()` (held buffer empty), `euclideanPosition_` advances when Euclidean is enabled. The condition lane also advances with loop count wrap detection (Spec 076). All lane positions remain synchronized.

*Euclidean rest behavior:*
- No noteOn is emitted.
- A noteOff is emitted for any currently sounding note(s).
- The tie chain is broken (`tieActive_ = false`).
- Ratcheting is suppressed (ratchet count is discarded, no sub-steps fire).
- The step still consumes swing timing (swing counter advances, step duration recalculated).
- All lanes (velocity, gate, pitch, modifier, ratchet, condition) have already advanced before the Euclidean check.
- Condition evaluation is NOT performed; PRNG is NOT consumed (Spec 076).

*Euclidean hit behavior:*
- The step proceeds through condition evaluation, then modifier evaluation and ratcheting, exactly as if Euclidean were disabled.

**Conditional trig integration (Spec 076):**

The conditional trig system adds per-step condition evaluation between Euclidean gating and modifier evaluation, creating an Elektron-inspired three-layer gating chain: Euclidean (structural rhythm) -> Condition (evolutionary/probabilistic) -> Modifier (articulation overrides).

*New include:*
- `<krate/dsp/core/random.h>` -- for `Xorshift32` PRNG used by probability conditions.

*Condition state members:*
- `conditionLane_` (`ArpLane<uint8_t>`, default length 1, step[0] = 0 = TrigCondition::Always): Per-step condition values. Advances once per arp step tick alongside all other lanes. The lane wraps independently, creating polymetric conditional patterns when combined with lanes of different lengths.
- `loopCount_` (`size_t`, default 0): Condition lane cycle counter. Increments when `conditionLane_` wraps from its last step back to step 0 (detected by checking `conditionLane_.currentStep() == 0` after advance). Used by A:B ratio conditions (`loopCount_ % B == A - 1`) and the First condition (`loopCount_ == 0`). Reset to 0 by `resetLanes()`. NOT reset on lane length changes -- the counter continues uninterrupted across length changes.
- `fillActive_` (`bool`, default `false`): Fill mode performance toggle. Set by `setFillActive(bool)`, read by Fill and NotFill conditions. Intentionally NOT reset by `resetLanes()` or `reset()` -- it is a performance control (like a sustain pedal) that persists across resets. Not serialized in DSP state; the plugin parameter system drives it.
- `conditionRng_` (`Xorshift32`, seed 7919): Dedicated PRNG for probability condition evaluation. Seeded with a fixed prime (7919, distinct from NoteSelector's seed of 42) at construction time. Consumed once per step for probability conditions (Prob10/25/50/75/90). NOT consumed for non-probability conditions (Always, A:B, First, Fill, NotFill). Intentionally NOT reset by `resetLanes()` or `reset()` -- ensures non-repeating probability sequences across pattern restarts.

*Private helper:*
- `evaluateCondition(uint8_t condition) noexcept -> bool`: Evaluates a TrigCondition value and returns true if the step should fire. Implements an 18-way switch dispatch:
  - Always: return true
  - Prob10/25/50/75/90: `conditionRng_.nextUnipolar() < threshold` (thresholds: 0.10f, 0.25f, 0.50f, 0.75f, 0.90f)
  - Ratio_1_2 through Ratio_4_4: `loopCount_ % B == A - 1`
  - First: `loopCount_ == 0`
  - Fill: `fillActive_`
  - NotFill: `!fillActive_`
  - default (>= kCount): return true (defensive fallback for out-of-range values)

*Public methods:*
- `conditionLane()` (const + non-const): Access the condition lane for reading/writing step values. Follows the same pattern as all other lane accessors.
- `setFillActive(bool active) noexcept`: Set fill mode active state. Real-time safe, no side effects beyond storing the boolean.
- `fillActive() const noexcept`: Get current fill mode state.

*Condition-fail rest path:*
- Identical cleanup to Euclidean rest: cancel pending noteOffs for current notes, emit noteOff for all currently sounding notes, set `currentArpNoteCount_ = 0`, set `tieActive_ = false` (breaks tie chain), increment `swingStepCounter_`, recalculate `currentStepDuration_`, return early. Modifiers and ratcheting are NOT evaluated.

*Condition-pass behavior:*
- The step proceeds to modifier evaluation as normal. The condition is transparent -- it only gates whether the step enters the modifier evaluation pipeline. A condition-passing step with modifier Rest is still silent (modifier Rest still applies).

*Condition and chord mode:*
- In Chord mode, the condition applies uniformly to all chord notes. A condition pass fires all chord notes; a condition fail silences all.

*Loop count special cases:*
- Length-1 condition lane: wraps on every step, so `loopCount_` increments on every step. A:B ratios effectively operate per-step rather than per-loop (valid degenerate case).
- `loopCount_` uses `size_t` (64-bit). No overflow concern (would take ~11.7 billion years at maximum rate).

**Spice/Dice variation overlay integration (Spec 077):**

The Spice/Dice system adds controlled randomization via four parallel variation overlay arrays that blend with original lane values. The Dice trigger generates new random values; the Spice knob (0-100%) controls the blend ratio. At Spice 0%, the arp output is identical to Phase 8 behavior (overlay has no effect). At Spice 100%, overlay values completely replace original lane values.

*Spice/Dice state members:*
- `velocityOverlay_` (`std::array<float, 32>`, default all 1.0f): Random velocity scaling factors in [0.0, 1.0]. Identity value 1.0f at construction ensures Spice 0% passthrough.
- `gateOverlay_` (`std::array<float, 32>`, default all 1.0f): Random gate scaling factors in [0.0, 1.0]. Identity value 1.0f.
- `ratchetOverlay_` (`std::array<uint8_t, 32>`, default all 1): Random ratchet counts in [1, 4]. Identity value 1 (no subdivision).
- `conditionOverlay_` (`std::array<uint8_t, 32>`, default all 0 = TrigCondition::Always): Random TrigCondition values in [0, 17]. Identity value 0 (Always = unconditional fire).
- `spice_` (`float`, default 0.0f): Blend amount [0.0, 1.0]. Set by `setSpice(float)` with clamping.
- `spiceDiceRng_` (`Xorshift32`, seed 31337): Dedicated PRNG for overlay generation. Seeded with a fixed prime (31337, distinct from conditionRng_ seed 7919, humanizeRng_ seed 48271, and NoteSelector seed 42). Consumed only when `triggerDice()` is called (128 calls per trigger: 32 `nextUnipolar()` for velocity, 32 `nextUnipolar()` for gate, 32 `next() % 4 + 1` for ratchet, 32 `next() % kCount` for condition). Intentionally NOT reset by `resetLanes()` or `reset()` -- the PRNG state determines the next overlay generated.

*Public methods:*
- `setSpice(float value) noexcept`: Set Spice blend amount, clamped to [0.0, 1.0].
- `spice() const noexcept`: Get current Spice blend amount. `[[nodiscard]]`.
- `triggerDice() noexcept`: Generate new random overlay values for all four lanes using `spiceDiceRng_`. Real-time safe: no allocation, no exceptions, no I/O. Performs only 128 PRNG calls and array writes.

*Spice blend in `fireStep()`:*

The Spice blend block executes after all lane advances and before Euclidean gating. It uses overlay indices captured BEFORE lane advances (via `currentStep()`) to maintain per-lane polymetric correspondence:

```cpp
// Step 0: Capture overlay indices BEFORE lane advances
const size_t velStep = velocityLane_.currentStep();
const size_t gateStep = gateLane_.currentStep();
const size_t ratchetStep = ratchetLane_.currentStep();
const size_t condStep = conditionLane_.currentStep();

// Step 2: All lane advances (unchanged)
float velScale = velocityLane_.advance();
// ... (gate, pitch, modifier, ratchet, condition) ...

// Step 3: Spice blend (early-out at Spice == 0)
if (spice_ > 0.0f) {
    velScale = velScale + (velocityOverlay_[velStep] - velScale) * spice_;       // lerp
    gateScale = gateScale + (gateOverlay_[gateStep] - gateScale) * spice_;       // lerp
    float ratchetBlend = float(ratchetCount) + (float(ratchetOverlay_[ratchetStep])
                         - float(ratchetCount)) * spice_;
    ratchetCount = uint8_t(std::clamp(int(std::round(ratchetBlend)), 1, 4));     // round
    if (spice_ >= 0.5f) condValue = conditionOverlay_[condStep];                 // threshold
}
```

Blend formulas:
- Velocity/Gate: Linear interpolation `a + (b - a) * t` where a = original, b = overlay, t = spice.
- Ratchet: Lerp then `std::round()` (not truncation) then clamp to [1, 4].
- Condition: Threshold switch at spice >= 0.5 (discrete enum, not interpolable).

*Overlay state persistence:*
- Overlay arrays are preserved across `reset()` and `resetLanes()` -- they are generative state set by explicit Dice trigger, not playback state.
- `spice_` value is preserved across `reset()` and `resetLanes()` -- it is a user-controlled parameter.
- `spiceDiceRng_` is preserved across `reset()` and `resetLanes()` -- ensures next `triggerDice()` produces a different overlay.
- Overlay arrays are NOT serialized in plugin state (ephemeral per FR-030). On load, overlays revert to identity defaults. Only the Spice amount is serialized.

**Humanize system integration (Spec 077):**

The Humanize system adds per-step random micro-offsets to timing, velocity, and gate for organic feel. It is independent of Spice/Dice and composes additively: Spice modifies lane-read values (macro variation), then Humanize adds per-step offsets on top (micro variation).

*Humanize state members:*
- `humanize_` (`float`, default 0.0f): Humanize amount [0.0, 1.0]. Scales all three offset ranges linearly. At 0.0, offsets are zero (PRNG still consumed). Set by `setHumanize(float)` with clamping.
- `humanizeRng_` (`Xorshift32`, seed 48271): Dedicated PRNG for per-step random offsets. Seeded with a fixed prime (48271, distinct from conditionRng_ seed 7919, spiceDiceRng_ seed 31337, and NoteSelector seed 42). Consumed 3 values per step ALWAYS -- including Euclidean rests, condition fails, modifier Rests, Tie steps, and the defensive branch. Intentionally NOT reset by `resetLanes()` or `reset()` -- ensures non-repeating humanization across pattern restarts.

*Public methods:*
- `setHumanize(float value) noexcept`: Set Humanize amount, clamped to [0.0, 1.0].
- `humanize() const noexcept`: Get current Humanize amount. `[[nodiscard]]`.

*PRNG consumption contract:*
- `humanizeRng_` is consumed exactly 3 values per arp step, regardless of whether the step fires:
  - Call 1: `humanizeRng_.nextFloat()` -- timing offset (bipolar [-1, 1])
  - Call 2: `humanizeRng_.nextFloat()` -- velocity offset (bipolar [-1, 1])
  - Call 3: `humanizeRng_.nextFloat()` -- gate offset (bipolar [-1, 1])
- This contract is enforced at all 5 skip points in `fireStep()` (Euclidean rest, condition fail, modifier Rest, Tie with preceding note, Tie without preceding note) and in the defensive `result.count == 0` branch.
- The contract ensures the humanize sequence position depends only on total step count, not on which steps fire.

*Humanize offsets in `fireStep()`:*

Humanize offsets are computed after accent application and before note emission (FR-022 step 11-14):

```cpp
// Always consume 3 PRNG values (even at humanize_ == 0.0)
const float timingRand = humanizeRng_.nextFloat();    // [-1, 1]
const float velocityRand = humanizeRng_.nextFloat();  // [-1, 1]
const float gateRand = humanizeRng_.nextFloat();      // [-1, 1]

// Timing: +/-20ms at full humanize, post-clamped to [0, blockSize-1]
int32_t maxTimingOffset = int32_t(sampleRate_ * 0.020f);
int32_t timingOffset = int32_t(timingRand * float(maxTimingOffset) * humanize_);
int32_t humanizedOffset = std::clamp(sampleOffset + timingOffset, 0, int32_t(blockSize) - 1);

// Velocity: +/-15 at full humanize, post-clamped to [1, 127]
int velocityOffset = int(velocityRand * 15.0f * humanize_);

// Gate: +/-10% at full humanize, minimum 1 sample
float gateOffsetRatio = gateRand * 0.10f * humanize_;
```

*Ratcheted step humanize interaction:*
- Timing offset: Applied to first sub-step onset only. Subsequent sub-steps maintain their relative subdivision timing.
- Velocity offset: Applied to first sub-step only. Sub-steps 2..N use pre-accent velocities (per Phase 6 behavior).
- Gate offset: Applied to all sub-steps uniformly (same `gateOffsetRatio` for each sub-step gate calculation).

*Humanize state persistence:*
- `humanize_` value is preserved across `reset()` and `resetLanes()` -- user-controlled parameter.
- `humanizeRng_` is preserved across `reset()` and `resetLanes()` -- ensures non-repeating humanization across restarts.

**Updated `fireStep()` evaluation order (Spec 077, FR-022):**

The complete evaluation order after all Spec 071-077 changes:

0. **Capture overlay indices** (`velStep`, `gateStep`, `ratchetStep`, `condStep` via `currentStep()` before any advance)
1. NoteSelector advance (`selector_.advance()`)
2. All lane advances (velocity, gate, pitch, modifier, ratchet, condition)
3. **Spice blend** (velocity lerp, gate lerp, ratchet round, condition threshold) -- uses indices from step 0
4. Euclidean gating check (if rest: consume humanizeRng_ x3, return early)
5. Condition lane wrap detection and `loopCount_` increment
6. Condition evaluation using Spice-blended condValue (if fail: consume humanizeRng_ x3, return early)
7. Modifier evaluation -- Rest (consume humanizeRng_ x3, return early) > Tie (consume humanizeRng_ x3, return early) > Slide > Accent
8. Velocity scaling (using Spice-blended velScale)
9. Pre-accent velocity capture
10. Accent application
11. Pitch offset application
12. **Humanize PRNG consumption** (3 calls always: timing, velocity, gate)
13. **Humanize velocity offset** applied to all notes in result
14. Gate duration calculation (using Spice-blended gateScale)
15. **Humanize gate offset** applied to computed gate duration
16. **Humanize timing offset** applied to noteOn sample offset (post-clamped)
17. Note emission at humanized sample offset
18. Ratcheting (using Spice-blended ratchet count, humanized gate, humanized first-sub-step onset)

**PRNG seed inventory (4 distinct seeds):**

| PRNG | Seed | Purpose | Consumption Pattern |
|------|------|---------|-------------------|
| NoteSelector (Random/Walk modes) | 42 | Note selection randomization | Per NoteSelector advance |
| `conditionRng_` (Spec 076) | 7919 | Probability condition evaluation | Once per step for probability conditions only |
| `spiceDiceRng_` (Spec 077) | 31337 | Overlay generation via `triggerDice()` | 128 calls per Dice trigger |
| `humanizeRng_` (Spec 077) | 48271 | Per-step timing/velocity/gate offsets | 3 calls per step (always) |

All four seeds are distinct primes ensuring statistically independent sequences.

**Scale mode integration (Spec 084):**

Scale mode adds an optional musical scale constraint to the arpeggiator. When a non-Chromatic scale is active, the pitch lane interprets step values as scale degree offsets instead of chromatic semitone offsets, and incoming MIDI notes can optionally be quantized to the nearest scale note.

*Scale mode state members:*
- `scaleHarmonizer_` (`ScaleHarmonizer`): Layer 0 scale harmonizer instance. Stores the active scale type and root note. Default: Chromatic scale, root C (key=0). Used by `fireStep()` for degree-to-semitone conversion and by `noteOn()` for input quantization.
- `scaleQuantizeInput_` (`bool`, default `false`): When `true` and scale is non-Chromatic, incoming MIDI notes in `noteOn()` are snapped to the nearest scale note via `scaleHarmonizer_.quantizeToScale()` before entering the held note pool.

*Public setters:*
- `setScaleType(ScaleType type) noexcept`: Delegates to `scaleHarmonizer_.setScale(type)`. Does NOT reset arp state (unlike `setMode()`/`setRetrigger()`). Can be called unconditionally every block in `applyParamsToEngine()`.
- `setRootNote(int rootNote) noexcept`: Delegates to `scaleHarmonizer_.setKey(rootNote)`. Does NOT reset arp state. Can be called unconditionally every block.
- `setScaleQuantizeInput(bool enabled) noexcept`: Sets `scaleQuantizeInput_` directly. Does NOT reset arp state. Can be called unconditionally every block.

*Chromatic passthrough guarantee:*
When `scaleHarmonizer_.getScale() == ScaleType::Chromatic` (the default), all scale mode code paths are bypassed:
- `fireStep()`: Pitch offset is applied as a direct semitone addition (identical to pre-Spec-084 behavior).
- `noteOn()`: Notes pass through to the held note pool unchanged, regardless of `scaleQuantizeInput_`.
- Zero CPU overhead in Chromatic mode beyond the `getScale() != Chromatic` comparison.

*`fireStep()` scale-aware pitch offset (evaluation step 11):*

```cpp
for (size_t i = 0; i < result.count; ++i) {
    if (scaleHarmonizer_.getScale() != ScaleType::Chromatic && pitchOffset != 0) {
        // Scale mode: interpret pitchOffset as scale degrees
        auto interval = scaleHarmonizer_.calculate(
            static_cast<int>(result.notes[i]),
            static_cast<int>(pitchOffset));
        result.notes[i] = static_cast<uint8_t>(
            std::clamp(interval.targetNote, 0, 127));
    } else {
        // Chromatic mode or zero offset: direct semitone addition
        int offsetNote = static_cast<int>(result.notes[i]) +
                         static_cast<int>(pitchOffset);
        result.notes[i] = static_cast<uint8_t>(
            std::clamp(offsetNote, 0, 127));
    }
}
```

*`noteOn()` input quantization:*

Before `heldNotes_.noteOn()`, when `scaleQuantizeInput_` is `true` and scale is non-Chromatic, the input MIDI note is replaced by `scaleHarmonizer_.quantizeToScale(note)`, snapping out-of-key notes to the nearest scale note. The effective (possibly quantized) note is used for all subsequent latch/retrigger logic.

*Scale mode and other features:*
- Scale mode composes naturally with all existing features (Euclidean, conditions, ratchet, Spice/Dice, Humanize).
- The pitch offset conversion happens at evaluation step 11 (after accent, before humanize), so humanize velocity/gate offsets apply on top of scale-converted notes.
- Chord mode: all notes in a chord receive the same pitch offset conversion (each note is individually passed through `scaleHarmonizer_.calculate()`).

**Sequencer Note lane (Spec 142, Gradus only):**

Lane 10 — Sequencer Note — is the only Gradus-exclusive addition to `ArpeggiatorCore`. It bumps `kNumLanes` from 9 to 10 and is *conditionally inert* in Live mode so that Ruinae and pre-feature Gradus presets continue to produce byte-identical MIDI (SC-004, SC-004b).

- New enum: `enum class SourceMode : uint8_t { Live, Sequencer }` (default `Live`). Toggle via `void setSourceMode(SourceMode mode) noexcept`.
- New lane storage: `ArpLane<uint8_t> seqNoteLane_` holds 32 per-step MIDI pitches (defaults 60), plus a parallel `std::array<std::atomic<uint8_t>, 32> seqRestFlags_` (defaults 1 = rest) because `ArpLane` carries one value per step and the rest bit needs to live alongside it without changing the existing template.
- **Conditional-inert branch**: in `fireStep()` the lane-10 advance call is wrapped in `if (sourceMode_ == SourceMode::Sequencer) { advanceLaneBySpeed(seqNoteLane_, 9); }`. In Live mode the call is skipped entirely — `seqNoteLane_.currentStep()` stays at 0, no read of `seqRestFlags_` ever occurs, and emission falls through the unchanged held-note selector. This is what guarantees SC-004/SC-004b: Ruinae and v2 Gradus state never enter Seq mode, never touch the new lane, and produce bit-identical output.
- **Source-mode-aware `noteOff`**: in Seq mode `noteOff()` bypasses `LatchMode` entirely (`heldNotes_.remove(note); return;`) so that the transposition root reverts on physical key release regardless of `LatchMode::Hold` / `LatchMode::Add`. This is FR-022 (Latch ignored in Seq mode) implemented as a single early branch in the core rather than at the plugin level — Ruinae cannot accidentally toggle Latch behavior because it never reaches Seq mode.
- **Per-stage pitch clamp**: in Seq mode `fireStep()` computes `transposedPitch = clamp(programmedPitch + (heldRoot - 60), 0, 127)` where `heldRoot = heldNotes_.empty() ? 60 : heldNotes_.byInsertOrder().back().note`. This intermediate clamp matches Live mode's behavior — the existing pitch lane and global `kArpTranspose` stages each apply their own `[0,127]` clamp downstream, so the cumulative result is equivalent to a single combined clamp on the final emitted pitch (FR-024).
- **Base velocity**: `baseVelocity = heldNotes_.empty() ? 100 : heldNotes_.byInsertOrder().back().velocity` (FR-025a). The Velocity lane scales on top exactly as in Live mode (FR-020).
- **Lane-bounds audit (grilling-pass)**: the `kNumLanes` 9->10 bump also fixed a pre-existing bug at `consumePendingCurveTables` which hardcoded `for (size_t i = 0; i < 8; ++i)` and silently skipped lane 8's (MIDI delay) curve table. All per-lane storage arrays (`laneSpeedMultipliers_`, `laneSpeedCurveTables_`, swing/jitter arrays, retrigger reset loops) are now sized and iterated by `kNumLanes`.

**Memory:** ~1300 bytes per instance (HeldNoteBuffer + NoteSelector + 32-entry pending NoteOff array + timing state + 6 ArpLane instances + modifier config + ratchet sub-step state: 10 scalar members + 2 x 32-byte arrays + Euclidean state: 6 scalar members ~24 bytes + Condition state: conditionLane_ ~40 bytes + loopCount_ 8 bytes + fillActive_ 1 byte + conditionRng_ 4 bytes ~53 bytes + Spice/Dice state: velocityOverlay_ 128 bytes + gateOverlay_ 128 bytes + ratchetOverlay_ 32 bytes + conditionOverlay_ 32 bytes + spice_ 4 bytes + humanize_ 4 bytes + spiceDiceRng_ 4 bytes + humanizeRng_ 4 bytes ~336 bytes + Scale mode state: scaleHarmonizer_ ~16 bytes + scaleQuantizeInput_ 1 byte ~17 bytes). Header-only, real-time safe, single-threaded.

**Dependencies:** Layer 0 (block_context.h, note_value.h, euclidean_pattern.h, random.h, scale_harmonizer.h), Layer 1 (held_note_buffer.h: HeldNoteBuffer, NoteSelector, ArpMode, OctaveMode, ArpNoteResult; arp_lane.h: ArpLane)

---

## RingModulator
**Path:** [ring_modulator.h](../../dsp/include/krate/dsp/processors/ring_modulator.h) | **Since:** 0.18.0 | **Spec:** [085-ring-mod-distortion](../085-ring-mod-distortion/spec.md)

Four-quadrant ring modulator that multiplies an input signal by an internally generated carrier, producing sum and difference frequency sidebands. Implements `output[n] = input[n] * carrier[n] * amplitude`. Supports five carrier waveforms, two frequency modes (Free and Note Track), per-voice note frequency tracking, and a stereo spread API for forward compatibility.

**Use when:**
- Creating metallic, bell-like, or inharmonic timbres from pitched voices (ring modulation sidebands)
- Building a note-tracking ring modulator where carrier frequency scales proportionally with played pitch
- Need selectable carrier waveform density (Sine = fewest sidebands; Square/Sawtooth = dense harmonic series; Noise = broadband textural spread)
- Want stereo spatial movement via independent left/right carrier frequencies offset symmetrically around a center frequency
- Adding a ring modulator distortion slot to a synthesizer voice that already has a pre-allocated distortion switch pattern

**Note:** The sine carrier uses the Gordon-Smith magic circle phasor (2 muls + 2 adds per sample, amplitude-stable, no `std::sin`/`std::cos` in the hot path). This pattern is shared with `FrequencyShifter`. If a third class requires a standalone Gordon-Smith sine oscillator, extract to a Layer 0 or Layer 1 utility at that point (extraction threshold: 3 users). Non-sine tonal waveforms (Triangle, Sawtooth, Square) use `PolyBlepOscillator` for band-limited generation. The Noise carrier uses `NoiseOscillator` with fixed `NoiseColor::White`. Carrier frequency changes are smoothed via a one-pole smoother (5 ms time constant, `kSmoothingTimeMs`) to prevent zipper noise on automation and note transitions. The stereo `processBlock` overload is provided for forward compatibility; the current Ruinae voice pipeline is mono and uses the mono overload.

```cpp
enum class RingModCarrierWaveform : uint8_t { Sine, Triangle, Sawtooth, Square, Noise };
enum class RingModFreqMode : uint8_t { Free, NoteTrack };

class RingModulator {
    static constexpr float kMinFreqHz        = 0.1f;
    static constexpr float kMaxFreqHz        = 20000.0f;
    static constexpr float kMinRatio         = 0.25f;
    static constexpr float kMaxRatio         = 16.0f;
    static constexpr float kMaxSpreadOffsetHz = 50.0f;
    static constexpr float kSmoothingTimeMs  = 5.0f;
    static constexpr int   kRenormInterval   = 1024;  // Gordon-Smith periodic renormalization

    // Lifecycle
    void prepare(double sampleRate, size_t maxBlockSize) noexcept;
    void reset() noexcept;
    [[nodiscard]] bool isPrepared() const noexcept;

    // Carrier configuration
    void setCarrierWaveform(RingModCarrierWaveform wf) noexcept;  // Sine/Triangle/Sawtooth/Square/Noise
    void setFreqMode(RingModFreqMode mode) noexcept;              // Free / NoteTrack

    // Frequency control
    void setFrequency(float hz) noexcept;        // Free mode: [0.1, 20000] Hz
    void setNoteFrequency(float hz) noexcept;    // NoteTrack mode: current voice pitch (unclamped input)
    void setRatio(float ratio) noexcept;         // NoteTrack mode: [0.25, 16.0], default 2.0

    // Level and spread
    void setAmplitude(float amplitude) noexcept; // [0.0, 1.0] carrier level (drive)
    void setStereoSpread(float spread) noexcept; // [0.0, 1.0] L/R offset (+/-50 Hz max)

    // Processing
    void processBlock(float* buffer, size_t numSamples) noexcept;               // Mono
    void processBlock(float* left, float* right, size_t numSamples) noexcept;   // Stereo
};
```

| Carrier Waveform | Oscillator Backend | Sidebands per Input Harmonic | Character |
|------------------|--------------------|------------------------------|-----------|
| Sine | Gordon-Smith magic circle | 2 (sum + difference) | Clean, bell-like |
| Triangle | PolyBlepOscillator | Odd harmonics only | Softer than square, hollow |
| Sawtooth | PolyBlepOscillator | All harmonics | Dense, aggressive |
| Square | PolyBlepOscillator | Odd harmonics only | Buzzy, hollow |
| Noise | NoiseOscillator (White) | Broadband | Textural spread |

| Frequency Mode | Carrier Frequency Formula | Ratio Knob Visible |
|----------------|---------------------------|--------------------|
| Free | `freqHz_` (direct Hz, user-set) | No |
| NoteTrack | `clamp(noteFrequency_ * ratio_, kMinFreqHz, kMaxFreqHz)` | Yes |

| Parameter | Default | Range | Notes |
|-----------|---------|-------|-------|
| frequency | 440 Hz | [0.1, 20000] Hz | Logarithmic taper for UI/automation |
| freqMode | NoteTrack | Free / NoteTrack | Selects carrier frequency source |
| ratio | 2.0 | [0.25, 16.0] | Applied only in NoteTrack mode |
| waveform | Sine | Sine/Tri/Saw/Sq/Noise | Noise ignores frequency/ratio |
| amplitude | 1.0 | [0.0, 1.0] | Maps linearly from drive parameter |
| stereoSpread | 0.0 | [0.0, 1.0] | L = center - spread*50Hz, R = center + spread*50Hz |

**Signal Chain (mono):** Input -> [Carrier oscillator (freq-smoothed)] -> [Multiply * amplitude] -> Output

**Gordon-Smith phasor (inline, shared pattern with FrequencyShifter):**
```
epsilon = 2 * sin(pi * freq / sampleRate)
s += epsilon * c
c -= epsilon * s   // uses updated s
// Renormalize every kRenormInterval samples:
// norm = 2.0f - (s*s + c*c); s *= norm; c *= norm;
```
Initialize: `sinState = 0.0f, cosState = 1.0f` (zero output on first sample, click-free voice start).

**Usage Example (basic ring modulation):**
```cpp
RingModulator rm;
rm.prepare(44100.0, 512);
rm.setCarrierWaveform(RingModCarrierWaveform::Sine);
rm.setFreqMode(RingModFreqMode::Free);
rm.setFrequency(200.0f);   // 200 Hz carrier
rm.setAmplitude(1.0f);
rm.processBlock(buffer, numSamples);
// buffer now contains sidebands at (input +/- 200 Hz)
```

**Usage Example (note-tracking carrier):**
```cpp
rm.setFreqMode(RingModFreqMode::NoteTrack);
rm.setRatio(2.0f);           // Carrier = 2x the played note
rm.setNoteFrequency(440.0f); // Called on noteOn() and on every portamento update
rm.processBlock(buffer, numSamples);
// Carrier tracks 880 Hz; sidebands at 440 Hz and 1320 Hz
```

**Gotchas:**
- `setNoteFrequency()` does NOT clamp the raw input value; clamping to `[kMinFreqHz, kMaxFreqHz]` is applied inside `computeEffectiveFrequency()` to the product `noteFrequency_ * ratio_`. Pass raw voice pitch without pre-clamping.
- In NoteTrack mode, call `setNoteFrequency()` on BOTH `noteOn()` AND every portamento/glide frequency update tick; skipping the glide updates causes the carrier to jump to the target pitch rather than glide.
- Noise carrier ignores `setFrequency()`, `setNoteFrequency()`, and `setRatio()`. The noise source runs without a frequency parameter; `freqSmoother_` still ticks internally but is not applied to the noise oscillator.
- `prepare()` calls `snapTo()` on both smoothers after `configure()` so that re-preparing at a different sample rate produces no transient on the first `processBlock()` call.
- The stereo `processBlock` overload maintains two independent Gordon-Smith/PolyBLEP/Noise oscillator instances (`sinState_`/`cosState_` for left, `sinStateR_`/`cosStateR_` for right) and two smoothers (`freqSmoother_` and `freqSmootherR_`).

**Dependencies:** Layer 1 (polyblep_oscillator.h: PolyBlepOscillator, OscWaveform; noise_oscillator.h: NoiseOscillator; smoother.h: OnePoleSmoother)

---

## Harmonic Types (Shared Data Contracts)
**Path:** [harmonic_types.h](../../dsp/include/krate/dsp/processors/harmonic_types.h) | **Since:** 0.15.0

Core data types for the harmonic analysis-synthesis pipeline. These are the data contracts that flow between YinPitchDetector, PartialTracker, HarmonicModelBuilder, and HarmonicOscillatorBank.

```cpp
inline constexpr size_t kMaxPartials = 48;

struct F0Estimate {
    float frequency = 0.0f;    // Fundamental frequency in Hz (0 = unvoiced)
    float confidence = 0.0f;   // YIN confidence [0, 1]
    bool voiced = false;       // Whether a pitch was detected
};

struct Partial {
    int harmonicIndex = 0;         // 1-based harmonic number (1 = fundamental)
    float frequency = 0.0f;       // Absolute frequency in Hz
    float amplitude = 0.0f;       // Linear amplitude
    float phase = 0.0f;           // Phase in radians
    float relativeFrequency = 0.0f; // Ratio to F0 (e.g., 2.01 for slightly sharp 2nd harmonic)
    float inharmonicDeviation = 0.0f; // Cents deviation from perfect harmonic
    float stability = 0.0f;       // Track stability [0, 1]
    int age = 0;                   // Frames since track birth
};

struct HarmonicFrame {
    float f0 = 0.0f;                              // Fundamental frequency in Hz
    float f0Confidence = 0.0f;                     // YIN confidence
    std::array<Partial, kMaxPartials> partials{};  // Active partials
    int numPartials = 0;                           // Count of active partials
    float spectralCentroid = 0.0f;                 // Brightness metric (Hz)
    float brightness = 0.0f;                       // Normalized brightness [0, 1]
    float noisiness = 0.0f;                        // Noise floor estimate [0, 1]
    float globalAmplitude = 0.0f;                  // Overall amplitude scaling
};
```

**When to use:**
- `F0Estimate`: Return type from YinPitchDetector; input to PartialTracker and HarmonicModelBuilder
- `Partial`: Individual tracked partial within a spectral frame
- `HarmonicFrame`: Complete snapshot of harmonic state; output from HarmonicModelBuilder, input to HarmonicOscillatorBank
- Any new analysis-synthesis pipeline component that needs to exchange harmonic data

**Design notes:**
- Fixed-size `std::array<Partial, 48>` ensures zero heap allocation on audio thread
- All structs are aggregates with default member initializers (brace-initializable)
- `kMaxPartials = 48` is shared across the entire pipeline

---

## YinPitchDetector
**Path:** [yin_pitch_detector.h](../../dsp/include/krate/dsp/processors/yin_pitch_detector.h) | **Since:** 0.15.0

Monophonic pitch detection using the YIN algorithm with FFT-accelerated autocorrelation, cumulative mean normalized difference function (CMNDF), parabolic interpolation for sub-sample accuracy, and hysteresis-based pitch stabilization.

```cpp
class YinPitchDetector {
    // Construction - windowSize determines analysis resolution
    explicit YinPitchDetector(size_t windowSize = 2048,
                              float minF0 = 50.0f,
                              float maxF0 = 2000.0f,
                              float confidenceThreshold = 0.15f);

    // Lifecycle
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    // Analysis - returns F0Estimate for the given audio window
    [[nodiscard]] F0Estimate detect(const float* audioData, size_t numSamples) noexcept;
};
```

**When to use:**
- Any plugin needing monophonic pitch tracking (instrument tuners, pitch-correction, analysis-synthesis)
- Input to PartialTracker for harmonic-number assignment
- Pre-processing step for HarmonicModelBuilder pipeline

**Algorithm steps:**
1. FFT-accelerated autocorrelation of windowed audio
2. Difference function and CMNDF computation
3. Absolute threshold search on CMNDF for minimum below threshold
4. Parabolic interpolation for sub-bin F0 accuracy
5. Hysteresis band (5%) to suppress pitch jitter between frames

**Dependencies:** Layer 0 (dsp_utils.h), Layer 1 (fft.h for FFT-accelerated autocorrelation, spectral_utils.h for parabolicInterpolation)

---

## PartialTracker
**Path:** [partial_tracker.h](../../dsp/include/krate/dsp/processors/partial_tracker.h) | **Since:** 0.15.0

Spectral peak detection with harmonic assignment and frame-to-frame track continuity. Detects peaks in an STFT magnitude spectrum, maps them to harmonic indices using an F0 estimate, and maintains persistent tracks across frames with birth/death lifecycle management.

```cpp
class PartialTracker {
    static constexpr size_t kMaxPartials = 48;
    static constexpr int kGracePeriodFrames = 3;

    // Lifecycle
    void prepare(size_t fftSize, double sampleRate) noexcept;
    void reset() noexcept;

    // Analysis - processes one STFT frame
    void processFrame(const float* magnitudes, const float* phases,
                      size_t numBins, float f0Hz) noexcept;

    // Results
    [[nodiscard]] const std::array<Partial, kMaxPartials>& getPartials() const noexcept;
    [[nodiscard]] size_t getActiveCount() const noexcept;
};
```

**When to use:**
- Additive synthesis pipelines that need tracked partials from spectral data
- Spectral effects that need harmonic/inharmonic classification
- Any analysis chain producing `Partial` arrays for downstream consumption (e.g., HarmonicModelBuilder)

**Algorithm steps:**
1. Peak detection: local maxima in magnitude spectrum above noise floor
2. Parabolic interpolation for sub-bin frequency/amplitude refinement
3. Harmonic mapping: assign each peak to nearest harmonic of F0 (within tolerance)
4. Track matching: Hungarian-style nearest-frequency matching to previous frame's partials
5. Lifecycle management: birth (new peaks), continuation (matched), death (grace period expiry)

**Dependencies:** Layer 0 (dsp_utils.h, math_constants.h), Layer 1 (spectral_utils.h for parabolicInterpolation)

---

## HarmonicOscillatorBank
**Path:** [harmonic_oscillator_bank.h](../../dsp/include/krate/dsp/processors/harmonic_oscillator_bank.h) | **Since:** 0.15.0 | **Stereo/Detune extension:** M6 (120-creative-extensions)

48-oscillator additive synthesis bank using Gordon-Smith modified coupled form (MCF) oscillators with SoA (Structure of Arrays) layout for cache efficiency. Supports smooth frame crossfading, per-partial anti-aliasing, inharmonicity control, stereo partial spread, and detune spread.

```cpp
class HarmonicOscillatorBank {
    static constexpr float kDefaultCrossfadeTimeSec = 0.003f;  // 3ms frame crossfade
    static constexpr float kAmpSmoothTimeSec = 0.002f;        // 2ms amplitude smoothing
    static constexpr float kAntiAliasFadeStart = 0.8f;        // Fade begins at 80% Nyquist
    static constexpr float kOutputClamp = 2.0f;               // Hard output limiter
    static constexpr float kDetuneMaxCents = 15.0f;           // Max detune per partial at spread=1.0
    static constexpr float kFundamentalSpreadScale = 0.25f;   // Fundamental partial spread reduction

    // Lifecycle
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    // Frame loading - smooth crossfade from current state
    void loadFrame(const HarmonicFrame& frame, float targetPitch) noexcept;

    // Pitch control - sets target F0 for all partials
    void setTargetPitch(float pitchHz) noexcept;

    // Inharmonicity control [0, 1] - 0 = perfectly harmonic, 1 = full analyzed deviation
    void setInharmonicityAmount(float amount) noexcept;

    // Stereo Spread (M6: FR-006 to FR-013)
    void setStereoSpread(float spread) noexcept;              // [0, 1] odd left / even right
    void setDetuneSpread(float spread) noexcept;              // [0, 1] chorus-like detune
    [[nodiscard]] float getStereoSpread() const noexcept;
    [[nodiscard]] float getDetuneSpread() const noexcept;

    // External modulation hooks (M6: FR-026, FR-027)
    void applyPanOffsets(const std::array<float, kMaxPartials>& offsets) noexcept;
    void applyExternalFrequencyMultipliers(const std::array<float, kMaxPartials>& multipliers) noexcept;

    // Processing
    [[nodiscard]] float process() noexcept;                                      // Single mono sample
    void processBlock(float* output, size_t numSamples) noexcept;                // Mono block
    void processStereo(float& left, float& right) noexcept;                      // Single stereo sample
    void processStereoBlock(float* left, float* right, size_t numSamples) noexcept; // Stereo block

    // State queries
    [[nodiscard]] bool isPrepared() const noexcept;
    [[nodiscard]] float getTargetPitch() const noexcept;
    [[nodiscard]] int getActivePartials() const noexcept;
    [[nodiscard]] float getInharmonicityAmount() const noexcept;
    [[nodiscard]] bool isFrameLoaded() const noexcept;
};
```

**When to use:**
- Any additive synthesis scenario with up to 48 partials
- Resynthesis from analyzed harmonic frames (analysis-synthesis pipeline)
- MIDI-driven playback of extracted timbres with pitch transposition
- Stereo output with per-partial spatial positioning (use `processStereo()`)
- Chorus-like richness via per-partial detuning (use `setDetuneSpread()`)

**Key features:**
- **MCF oscillators**: Gordon-Smith modified coupled form (2 muls + 2 adds per sample per partial, amplitude-stable)
- **SoA layout**: All oscillator state stored in aligned `std::array<float, 48>` arrays for cache-line efficiency
- **Anti-aliasing**: Partials above 80% Nyquist are faded out; partials above Nyquist are silenced
- **Frame crossfade**: 3ms linear crossfade when loading new HarmonicFrame to avoid clicks
- **Amplitude smoothing**: 2ms one-pole smoothing on per-partial amplitudes
- **Periodic renormalization**: MCF oscillators renormalized every 16 samples to prevent amplitude drift
- **Stereo spread** (M6): Odd partials pan left, even partials pan right, with constant-power pan law. Fundamental (partial 1) uses 25% reduced spread for bass mono compatibility (FR-009). At spread=0, left==right (mono center, SC-010).
- **Detune spread** (M6): Per-partial frequency multiplier based on harmonic index. Odd partials detune positive, even negative. Fundamental is excluded (SC-005: < 1 cent deviation). Max 15 cents offset at spread=1.0.
- **External modulation hooks** (M6): `applyPanOffsets()` and `applyExternalFrequencyMultipliers()` allow harmonic modulators to animate per-partial pan and frequency on top of the base spread/detune values.

**Dependencies:** Layer 0 (math_constants.h, pitch_utils.h), harmonic_types.h (HarmonicFrame, Partial, kMaxPartials)

---

## ResidualFrame
**Path:** [residual_types.h](../../dsp/include/krate/dsp/processors/residual_types.h) | **Since:** M2 (116-residual-noise-model)

Per-frame representation of the stochastic (non-harmonic) component extracted during SMS (Sinusoidal + Noise Modeling) analysis. Produced by `ResidualAnalyzer` during offline sample analysis on the background thread. Consumed by `ResidualSynthesizer` during real-time playback on the audio thread. Time-aligned with `HarmonicFrame`: `residualFrames[i]` corresponds to `harmonicFrames[i]` for the same time position in the source sample.

```cpp
inline constexpr size_t kResidualBands = 16;

struct ResidualFrame {
    std::array<float, kResidualBands> bandEnergies{};  // Spectral envelope (RMS per band, log-spaced)
    float totalEnergy = 0.0f;                          // Overall residual energy (RMS of magnitude spectrum)
    bool transientFlag = false;                        // True if onset/transient detected in this frame
};

// Helpers
[[nodiscard]] const std::array<float, kResidualBands>& getResidualBandCenters() noexcept;
[[nodiscard]] const std::array<float, kResidualBands + 1>& getResidualBandEdges() noexcept;
```

**When to use:**
- Storing offline residual analysis results alongside `HarmonicFrame` sequences
- Feeding the `ResidualSynthesizer` for real-time noise resynthesis
- Serializing/deserializing residual data for state persistence (save/load)
- Morphing or snapshotting residual spectral envelopes (M4/M5 milestones)

**Key features:**
- **16 log-spaced bands**: Approximately ERB/Bark scale, from ~50 Hz to Nyquist, matching human auditory perception
- **Default-constructed silence**: All-zero fields represent no residual content
- **Transient flag**: Enables per-frame transient emphasis during resynthesis
- **Sample-rate independent**: Band centers/edges stored as normalized frequency ratios (0.0 to 1.0 of Nyquist)

**Dependencies:** Layer 0 (stdlib only: `<array>`, `<cstddef>`)

---

## ResidualAnalyzer
**Path:** [residual_analyzer.h](../../dsp/include/krate/dsp/processors/residual_analyzer.h) | **Since:** M2 (116-residual-noise-model)

Offline SMS spectral subtraction analysis. Extracts the residual (stochastic) component from an audio signal by subtracting resynthesized harmonics (from tracked `Partial` data) and characterizing the residual's spectral envelope and energy per frame. Operates on the background analysis thread only -- NOT real-time safe (uses `std::vector` allocations in `prepare()`).

```cpp
class ResidualAnalyzer {
    // Lifecycle
    void prepare(size_t fftSize, size_t hopSize, float sampleRate) noexcept;
    void reset() noexcept;

    // Analysis (background thread only)
    [[nodiscard]] ResidualFrame analyzeFrame(
        const float* originalAudio,
        size_t numSamples,
        const HarmonicFrame& frame) noexcept;

    // Query
    [[nodiscard]] bool isPrepared() const noexcept;
    [[nodiscard]] size_t fftSize() const noexcept;
    [[nodiscard]] size_t hopSize() const noexcept;
};
```

**When to use:**
- Background-thread sample analysis in the Innexus `SampleAnalyzer` pipeline
- Any SMS-style analysis where harmonic partials are known and the stochastic residual must be extracted
- Producing `ResidualFrame` sequences time-aligned with `HarmonicFrame` sequences

**Key constraint:** NOT real-time safe. All analysis is precomputed during sample loading on a background thread. Do not call `analyzeFrame()` from the audio thread.

**Algorithm (per frame):**
1. Resynthesize harmonic signal from tracked `Partial` frequencies, amplitudes, and phases (direct sinusoidal synthesis, not the streaming `HarmonicOscillatorBank`)
2. Subtract harmonics from original audio: `residual = original - harmonics`
3. Apply Hann window to residual, then forward FFT
4. Extract 16-band log-spaced spectral envelope (RMS per band)
5. Compute total residual energy (RMS of magnitude spectrum)
6. Detect transients via `SpectralTransientDetector` (spectral flux)
7. Clamp all energies to >= 0 and return `ResidualFrame`

**Dependencies:** Layer 0 (math_constants.h), Layer 1 (fft.h, spectral_buffer.h, spectral_transient_detector.h), Layer 2 (residual_types.h, harmonic_types.h)

---

## ResidualSynthesizer
**Path:** [residual_synthesizer.h](../../dsp/include/krate/dsp/processors/residual_synthesizer.h) | **Since:** M2 (116-residual-noise-model)

Real-time FFT-domain noise resynthesis from stored `ResidualFrame` data. Generates white noise, shapes it with the spectral envelope via FFT-domain multiplication, scales by frame energy, and outputs via overlap-add reconstruction. Operates on the audio thread -- fully real-time safe (all buffers pre-allocated in `prepare()`, zero allocations on audio thread).

```cpp
class ResidualSynthesizer {
    static constexpr uint32_t kPrngSeed = 12345;

    // Lifecycle
    void prepare(size_t fftSize, size_t hopSize, float sampleRate) noexcept;
    void reset() noexcept;

    // Frame loading (real-time safe)
    void loadFrame(
        const ResidualFrame& frame,
        float brightness = 0.0f,
        float transientEmphasis = 0.0f) noexcept;

    // Audio output (real-time safe)
    [[nodiscard]] float process() noexcept;               // Single sample
    void processBlock(float* output, size_t numSamples) noexcept; // Block

    // Query
    [[nodiscard]] bool isPrepared() const noexcept;
    [[nodiscard]] size_t fftSize() const noexcept;
    [[nodiscard]] size_t hopSize() const noexcept;
};
```

**When to use:**
- Audio-thread playback of residual (noise) component from analyzed samples
- Any scenario requiring FFT-domain spectral envelope shaping of white noise
- Real-time resynthesis from `ResidualFrame` data (precomputed or live)

**Key constraint:** Real-time safe. No memory allocations, no locks, no exceptions, no I/O on the audio thread. All buffers (`noiseBuffer_`, `envelopeBuffer_`, `outputBuffer_`, `spectralBuffer_`, `fft_`, `overlapAdd_`) are pre-allocated during `prepare()`.

**Algorithm (per frame via `loadFrame()`):**
1. Generate white noise (fftSize samples) from deterministic PRNG (Xorshift32, seed 12345)
2. Forward FFT the noise
3. Interpolate spectral envelope from 16 band energies to FFT-bin resolution
4. Apply brightness tilt (spectral tilt parameter)
5. Scale by frame energy with transient emphasis multiplier `(1.0 + transientEmphasis)`
6. Multiply noise spectrum by envelope, feed to `OverlapAdd` for reconstruction
7. Pull hop-size samples into output buffer for `process()`/`processBlock()`

**Key features:**
- **Deterministic output**: Fixed PRNG seed (12345) reset on `prepare()` ensures identical output across sessions
- **OverlapAdd with synthesis window**: Hann window prevents boundary discontinuities
- **Brightness tilt**: Spectral tilt parameter boosts high or low frequencies
- **Transient emphasis**: Boosts residual energy during detected transient frames

**Dependencies:** Layer 0 (random.h for Xorshift32), Layer 1 (fft.h, stft.h for OverlapAdd, spectral_buffer.h), Layer 2 (residual_types.h)

---

## SpectralCoringEstimator
**Path:** [spectral_coring_estimator.h](../../dsp/include/krate/dsp/processors/spectral_coring_estimator.h) | **Since:** 0.12.0

Lightweight residual estimation via spectral coring for live sidechain mode. Estimates the stochastic (noise) component by identifying harmonic bins in the STFT spectrum and measuring energy in the remaining inter-harmonic bins. Zero additional analysis latency compared to full subtraction-based residual extraction (ResidualAnalyzer).

```cpp
class SpectralCoringEstimator {
    // Lifecycle
    void prepare(size_t fftSize, float sampleRate);
    void reset();

    // Residual estimation (real-time safe, noexcept)
    [[nodiscard]] ResidualFrame estimateResidual(
        const SpectralBuffer& spectrum,
        const HarmonicFrame& frame) noexcept;

    // Query
    [[nodiscard]] bool isPrepared() const noexcept;
    [[nodiscard]] size_t fftSize() const noexcept;
};
```

**When to use:**
- Live sidechain mode where full subtraction-based residual extraction (ResidualAnalyzer) would add one frame of latency
- Any context where zero-latency residual estimation is needed
- Real-time residual estimation from STFT spectrum + HarmonicFrame without resynthesis/subtraction

**Algorithm:**
1. For each STFT bin (excluding DC), compute bin frequency from index and bin spacing
2. Check if the bin is within `coringBandwidthBins_` (1.5 bins) of any active partial frequency from the HarmonicFrame
3. If the bin is near a harmonic partial, skip it (coring); otherwise accumulate its squared magnitude into the corresponding residual band
4. Residual bands use the same 16-band layout as ResidualFrame (`getResidualBandEdges()`)
5. Take sqrt of accumulated energies to produce RMS-like band values
6. Transient flag is always false (spectral coring does not detect transients)

**Key features:**
- **Zero additional latency**: No resynthesis step; operates directly on current STFT frame
- **ResidualFrame compatible**: Output format matches ResidualAnalyzer, plugs directly into ResidualSynthesizer
- **Real-time safe**: No allocations, no locks, no exceptions. All state is POD members
- **Header-only**: Single header implementation, no .cpp file needed

**Dependencies:** Layer 0 (none directly), Layer 1 (spectral_buffer.h), Layer 2 (harmonic_types.h, residual_types.h)

---

## HarmonicFrameUtils (Frame Interpolation and Harmonic Mask Utilities)
**Path:** [harmonic_frame_utils.h](../../dsp/include/krate/dsp/processors/harmonic_frame_utils.h) | **Since:** M4 (118-musical-control-layer)

Inline free functions for interpolating between HarmonicFrame/ResidualFrame pairs and computing per-partial amplitude masks. Used by the Musical Control Layer (freeze/morph/filter pipeline) and designed for reuse by future milestones (M5 Harmonic Memory, P4 Evolution Engine, P5 Harmonic Modulators, P6 Multi-Source Blending).

```cpp
namespace Krate::DSP {

/// Interpolate between two HarmonicFrames (morph).
/// Lerps amplitudes, relativeFrequencies, and metadata (f0, brightness, etc.).
/// Phase is NOT interpolated (oscillator bank is phase-continuous).
/// Missing partials (unequal numPartials) treated as zero amplitude with
/// relativeFrequency defaulting to harmonicIndex.
inline HarmonicFrame lerpHarmonicFrame(
    const HarmonicFrame& a, const HarmonicFrame& b, float t) noexcept;

/// Interpolate between two ResidualFrames.
/// Per-band lerp of bandEnergies, lerp of totalEnergy.
/// transientFlag from dominant source (b when t > 0.5, a otherwise).
inline ResidualFrame lerpResidualFrame(
    const ResidualFrame& a, const ResidualFrame& b, float t) noexcept;

/// Compute per-partial amplitude mask for a harmonic filter type.
/// filterType: 0=AllPass, 1=OddOnly, 2=EvenOnly, 3=LowHarmonics, 4=HighHarmonics
/// Mask values: 1.0 = pass, 0.0 = attenuate.
/// Takes int (not enum) to keep shared DSP free of plugin-local types.
inline void computeHarmonicMask(
    int filterType,
    const std::array<Partial, kMaxPartials>& partials,
    int numPartials,
    std::array<float, kMaxPartials>& mask) noexcept;

/// Apply a pre-computed mask to a frame's partial amplitudes in-place.
/// Only modifies amplitude; all other partial fields are preserved.
inline void applyHarmonicMask(
    HarmonicFrame& frame,
    const std::array<float, kMaxPartials>& mask) noexcept;

} // namespace Krate::DSP
```

**When to use:**
- Timbral morphing between two HarmonicFrame snapshots (frozen vs live, or any two analysis frames)
- Residual morphing between two ResidualFrame snapshots (paired with harmonic morph)
- Selective harmonic filtering (odd/even harmonics, low/high emphasis, or all-pass bypass)
- Any future feature that needs per-partial amplitude masking or frame-to-frame interpolation

**Filter type details:**
- **AllPass (0)**: All mask values 1.0 (identity)
- **OddOnly (1)**: Odd harmonicIndex = 1.0, even = 0.0
- **EvenOnly (2)**: Even harmonicIndex = 1.0, odd = 0.0
- **LowHarmonics (3)**: `clamp(8.0 / harmonicIndex, 0.0, 1.0)` -- gradual rolloff above 8th harmonic
- **HighHarmonics (4)**: `clamp(harmonicIndex / 8.0, 0.0, 1.0)` -- gradual rolloff below 8th harmonic

**Key features:**
- **Real-time safe**: No allocations, no locks, no exceptions. All functions are `inline noexcept`
- **Header-only**: Single header, no .cpp file needed
- **Handles unequal partial counts**: `lerpHarmonicFrame` uses `max(a.numPartials, b.numPartials)` and treats missing partials as zero-amplitude
- **Phase-continuous**: Phase is not interpolated; the oscillator bank maintains phase continuity across frame transitions

**Dependencies:** Layer 2 (harmonic_types.h, residual_types.h)

---

## HarmonicSnapshot (Normalized Timbral Snapshot Storage)
**Path:** [harmonic_snapshot.h](../../dsp/include/krate/dsp/processors/harmonic_snapshot.h) | **Since:** M5 (119-harmonic-memory)

Defines the `HarmonicSnapshot` and `MemorySlot` data structures for the Harmonic Memory system, plus bidirectional conversion functions between `HarmonicSnapshot` and `HarmonicFrame`/`ResidualFrame`.

A `HarmonicSnapshot` stores a complete, self-contained representation of a timbral moment in normalized harmonic domain. Frequencies are stored as ratios relative to F0 (pitch-independent), amplitudes are L2-normalized (loudness-independent). Used for capture, recall, preset persistence, and future evolution/morphing between stored timbres.

```cpp
namespace Krate::DSP {

/// Normalized timbral snapshot for Harmonic Memory.
struct HarmonicSnapshot {
    float f0Reference;                              // Source F0 at capture (informational)
    int numPartials;                                // Active count (<= kMaxPartials)
    std::array<float, kMaxPartials> relativeFreqs;  // freq_n / F0 ratios
    std::array<float, kMaxPartials> normalizedAmps; // L2-normalized amplitudes
    std::array<float, kMaxPartials> phases;         // Radians at capture (forward compat)
    std::array<float, kMaxPartials> inharmonicDeviation; // relativeFreq - harmonicIndex
    std::array<float, kResidualBands> residualBands;     // Spectral envelope of residual
    float residualEnergy;                           // Overall residual level
    float globalAmplitude;                          // Source loudness (informational)
    float spectralCentroid;                         // Perceptual metadata
    float brightness;                               // Perceptual metadata
};

/// Memory slot pairing a HarmonicSnapshot with an occupancy flag
/// and per-slot ADSR envelope parameters (Spec 124).
struct MemorySlot {
    HarmonicSnapshot snapshot;
    bool occupied = false;

    // ADSR envelope parameters (Spec 124: FR-013, FR-014)
    float adsrAttackMs = 10.0f;        // Attack time in ms [1, 5000]
    float adsrDecayMs = 100.0f;        // Decay time in ms [1, 5000]
    float adsrSustainLevel = 1.0f;     // Sustain level [0, 1]
    float adsrReleaseMs = 100.0f;      // Release time in ms [1, 5000]
    float adsrAmount = 0.0f;           // Envelope amount [0, 1] (0 = bypass)
    float adsrTimeScale = 1.0f;        // Time scale multiplier [0.25, 4.0]
    float adsrAttackCurve = 0.0f;      // Attack curve amount [-1, +1]
    float adsrDecayCurve = 0.0f;       // Decay curve amount [-1, +1]
    float adsrReleaseCurve = 0.0f;     // Release curve amount [-1, +1]
};

/// Capture: extract snapshot from current HarmonicFrame + ResidualFrame.
/// L2-normalizes amplitudes. Real-time safe.
inline HarmonicSnapshot captureSnapshot(
    const HarmonicFrame& frame, const ResidualFrame& residual) noexcept;

/// Recall: reconstruct HarmonicFrame + ResidualFrame from a stored snapshot.
/// Sets f0Confidence=1, stability=1, age=1. Derives harmonicIndex from
/// relativeFreqs - inharmonicDeviation. Real-time safe.
inline void recallSnapshotToFrame(
    const HarmonicSnapshot& snap,
    HarmonicFrame& frame, ResidualFrame& residual) noexcept;

} // namespace Krate::DSP
```

**When to use:**
- Storing harmonic state for later playback (Harmonic Memory capture/recall)
- Persisting timbral data in plugin state (state v5+ serialization)
- Exporting/importing timbral presets as JSON
- Evolution Engine (M6) drifting between stored snapshots
- Multi-Source Blending (M6) combining stored and live timbres
- Per-slot ADSR envelope storage (Spec 124) for capture/recall/morph of amplitude envelopes

**Key design decisions:**
- **Normalized domain**: Frequencies as F0 ratios + L2-normalized amplitudes ensure pitch/loudness independence
- **Redundant storage**: Both `relativeFreqs` and `inharmonicDeviation` stored for clarity and fast playback access
- **Phases stored for forward compatibility**: Phase-reset-on-note-on mode deferred to future milestone; phases not read during M5 playback
- **Pre-allocated slots**: 8 `MemorySlot` instances as member variables in Processor (~6.8 KB total), zero heap allocation during capture/recall
- **L2 normalization guard**: Division-by-zero protected with `if (sumSquares > 0.0f)` check
- **ADSR defaults preserve backward compatibility** (Spec 124): `adsrAmount=0.0` means slots captured before Spec 124 have no envelope shaping when recalled. All 9 ADSR fields use value-initialization defaults that produce neutral behavior.
- **Geometric mean interpolation for time parameters** (Spec 124): When morphing or evolving between slots, ADSR time parameters (Attack, Decay, Release) use `exp((1-t)*log(a) + t*log(b))` for perceptually correct log-domain interpolation. Linear parameters (Sustain, Amount, TimeScale, curves) use standard `a*(1-t) + b*t`.

**Dependencies:** Layer 2 (harmonic_types.h, residual_types.h)

## Block size and sample rate (block-rate audit)

- **ArpeggiatorCore** (`arpeggiator_core.h`): reports the samples of the call it walked (`consumedSamples`) and defers note-ons that do not fit, so a host block cut anywhere renders the same notes; steps come from `MusicalStepClock`.
- **TruePeakLimiter::setLookaheadMs** (`true_peak_limiter.h`): look-ahead set in milliseconds, so the latency in samples follows the rate.
- Spectral stages (`spectral_delay.h`, `pitch_shift_processor.h`, `spectral_distortion.h`): FFT sizes and band edges derived through `rateScaledPow2` / `hzAtReferenceNyquist`; latency padded by `ReferenceLatencyPad`.
- `NoiseGenerator`, `pink_noise_filter.h`: one-pole poles through `onePolePoleAtRate`.
