// ==============================================================================
// Layer 4: User Feature - BBDDelay
// ==============================================================================
// Classic bucket-brigade device (BBD) delay emulation.
// Emulates vintage analog delays (Boss DM-2, EHX Memory Man, Roland Dimension D).
//
// Composes:
// - FeedbackNetwork (Layer 3): Delay with feedback path, filtering and saturation
// - CharacterProcessor (Layer 3): BBD character (bandwidth limiting, clock noise)
// - LFO (Layer 1): Triangle modulation for chorus effect
//
// Unique BBD behaviors:
// - Bandwidth inversely proportional to delay time (clock physics)
// - Compander artifacts (pumping/breathing)
// - Clock noise proportional to delay time
// - Era selection for different chip models
//
// Feature: 025-bbd-delay
// Layer: 4 (User Feature)
// Reference: specs/025-bbd-delay/spec.md
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in process)
// - Principle III: Modern C++ (C++20, RAII)
// - Principle IX: Layer 4 (composes only from Layer 0-3)
// - Principle X: DSP Constraints (parameter smoothing, click-free)
// - Principle XII: Test-First Development
// ==============================================================================

#pragma once

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/note_value.h>
#include <krate/dsp/core/rate_reference.h>
#include <krate/dsp/primitives/lfo.h>
#include <krate/dsp/primitives/smoother.h>
#include <krate/dsp/processors/saturation_processor.h>
#include <krate/dsp/systems/character_processor.h>
#include <krate/dsp/systems/feedback_network.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>


namespace Krate::DSP {

// =============================================================================
// BBDChipModel Enumeration (FR-024 to FR-029)
// =============================================================================

/// @brief BBD chip model selection for era-based character
///
/// Each chip model provides distinct tonal characteristics based on
/// historical BBD IC behavior.
enum class BBDChipModel : uint8_t {
    MN3005 = 0,   ///< Panasonic 4096-stage (Memory Man, DM-2) - clean, quiet
    MN3007 = 1,   ///< Panasonic 1024-stage chorus/short-delay chip - dark at long times
    MN3205 = 2,   ///< Panasonic 4096-stage low-voltage - less headroom, breaks up earlier
    SAD1024 = 3   ///< Reticon 1024-stage 1970s chip - dark, noisy, gritty
};

// =============================================================================
// BBDDelay Class (FR-001 to FR-041)
// =============================================================================

/// @brief Layer 4 User Feature - Classic BBD Delay Emulation
///
/// Emulates vintage bucket-brigade device delays (Boss DM-2, EHX Memory Man).
/// Composes Layer 3 components: FeedbackNetwork, CharacterProcessor.
///
/// @par User Controls
/// - Time: Delay time 20-1000ms with bandwidth tracking (FR-001 to FR-004)
/// - Feedback: Echo repeats 0-120% with soft limiting (FR-005 to FR-008)
/// - Modulation: Triangle LFO depth 0-100% (FR-009 to FR-013)
/// - Modulation Rate: LFO speed 0.1-10 Hz
/// - Age: Degradation artifacts 0-100% (FR-019 to FR-023)
/// - Era: Chip model selection (FR-024 to FR-029)
/// - Mix: Dry/wet balance (FR-036 to FR-038)
///
/// @par BBD-Specific Behaviors
/// - Bandwidth inversely proportional to delay time (FR-014 to FR-018)
/// - Compander artifacts (attack softening, release pumping) (FR-030 to FR-032)
/// - Clock noise proportional to delay time (FR-033 to FR-035)
///
/// @par Constitution Compliance
/// - Principle II: Real-Time Safety (noexcept, no allocations in process)
/// - Principle IX: Layer 4 composes from Layer 0-3 only
/// - Principle XII: Test-First Development
///
/// @par Usage
/// @code
/// BBDDelay delay;
/// delay.prepare(44100.0, 512, 1000.0f);
/// delay.setTime(300.0f);       // 300ms delay
/// delay.setFeedback(0.5f);     // 50% feedback
/// delay.setModulation(0.3f);   // 30% modulation
/// delay.setEra(BBDChipModel::MN3005);
///
/// // In process callback
/// delay.process(left, right, numSamples);
/// @endcode
class BBDDelay {
public:
    // =========================================================================
    // Constants
    // =========================================================================

    static constexpr float kMinDelayMs = 20.0f;       ///< Minimum delay (FR-002)
    static constexpr float kMaxDelayMs = 1000.0f;     ///< Maximum delay (FR-002)
    static constexpr float kDefaultDelayMs = 300.0f;  ///< Default delay (FR-004)
    static constexpr float kDefaultFeedback = 0.4f;   ///< Default feedback (FR-008)
    static constexpr float kDefaultMix = 0.5f;        ///< Default mix (FR-038)
    static constexpr float kDefaultAge = 0.2f;        ///< Default age (FR-023)
    static constexpr float kDefaultModRate = 0.5f;    ///< Default mod rate Hz (FR-013)
    static constexpr float kSmoothingTimeMs = 20.0f;  ///< Parameter smoothing
    static constexpr size_t kMaxDryBufferSize = 8192; ///< Max samples for dry buffer

    // Bandwidth tracking constants (FR-014 to FR-018)
    static constexpr float kMinBandwidthHz = 300.0f;   ///< Floor for a slow clock (FR-016)
    static constexpr float kMaxBandwidthHz = 15000.0f; ///< Ceiling for a fast clock (FR-015)

    // Era: a BBD passes N stages in N / 2 clock periods, so a delay D needs a
    // clock of N / (2 D) and the chip passes audio up to half of it. The stage
    // count is what sets the chips apart: at 300 ms a 4096-stage chip clocks at
    // 6.8 kHz (3.4 kHz bandwidth), a 1024-stage chip at 1.7 kHz (850 Hz).
    // Drive is the saturation amount (0.1 = 1.2 dB, 0.9 = 10.8 dB into the
    // saturator); noise is added to the clock-noise level. Makeup takes back the
    // level the extra drive adds, so a dirtier chip is rougher, not louder
    // (matched to MN3005 on a chord below 1 kHz).
    struct ChipSpec {
        float stages;
        float drive;
        float noiseDb;
        float makeupDb;
    };
    static constexpr ChipSpec kMN3005Spec{.stages = 4096.0f, .drive = 0.10f, .noiseDb = 0.0f, .makeupDb = 0.0f};    ///< Clean, quiet
    static constexpr ChipSpec kMN3007Spec{.stages = 1024.0f, .drive = 0.15f, .noiseDb = 2.0f, .makeupDb = -0.3f};   ///< Short chip, clean
    static constexpr ChipSpec kMN3205Spec{.stages = 4096.0f, .drive = 0.70f, .noiseDb = 4.0f, .makeupDb = -3.1f};   ///< Low headroom
    static constexpr ChipSpec kSAD1024Spec{.stages = 1024.0f, .drive = 0.90f, .noiseDb = 12.0f, .makeupDb = -4.0f}; ///< Dirty and hissy

    // =========================================================================
    // Construction / Destruction
    // =========================================================================

    BBDDelay() noexcept = default;
    ~BBDDelay() = default;

    // Non-copyable, movable
    BBDDelay(const BBDDelay&) = delete;
    BBDDelay& operator=(const BBDDelay&) = delete;
    BBDDelay(BBDDelay&&) noexcept = default;
    BBDDelay& operator=(BBDDelay&&) noexcept = default;

    // =========================================================================
    // Lifecycle Methods (FR-039 to FR-041)
    // =========================================================================

    /// @brief Prepare for processing (allocates memory)
    /// @param sampleRate Audio sample rate in Hz
    /// @param maxBlockSize Maximum samples per process() call
    /// @param maxDelayMs Maximum delay time in milliseconds
    /// @post Ready for process() calls
    void prepare(double sampleRate, size_t maxBlockSize, float maxDelayMs) noexcept {
        sampleRate_ = sampleRate;
        maxBlockSize_ = maxBlockSize;
        maxDelayMs_ = std::min(maxDelayMs, kMaxDelayMs);

        // Compander one-poles keep their 44.1 kHz time constants (BR-164);
        // onePoleCoeffAtRate returns the 44.1 kHz value there through a branch.
        compAttackCoeff_ = static_cast<float>(onePoleCoeffAtRate(kCompAttackCoeffAt44k1, sampleRate));
        compReleaseCoeff_ = static_cast<float>(onePoleCoeffAtRate(kCompReleaseCoeffAt44k1, sampleRate));
        expAttackCoeff_ = static_cast<float>(onePoleCoeffAtRate(kExpAttackCoeffAt44k1, sampleRate));
        expReleaseCoeff_ = static_cast<float>(onePoleCoeffAtRate(kExpReleaseCoeffAt44k1, sampleRate));

        // Prepare FeedbackNetwork
        feedbackNetwork_.prepare(sampleRate, maxBlockSize, maxDelayMs_);
        feedbackNetwork_.setFilterEnabled(true);
        feedbackNetwork_.setFilterType(FilterType::Lowpass);
        // Enable saturation for smooth feedback transitions (prevents distortion when
        // rapidly changing from high feedback to lower values)
        feedbackNetwork_.setSaturationEnabled(true);
        feedbackNetwork_.setSaturationType(SaturationType::Tape);  // Tape uses tanh
        feedbackNetwork_.setSaturationDrive(0.0f);  // Transparent until needed

        // Prepare CharacterProcessor (restoreConstructionSettings() puts it in BBD mode)
        character_.prepare(sampleRate, maxBlockSize);

        // Prepare modulation LFO (triangle waveform per FR-011)
        modulationLfo_.prepare(sampleRate);
        modulationLfo_.setWaveform(Waveform::Triangle);

        // Prepare smoothers
        timeSmoother_.configure(kSmoothingTimeMs, static_cast<float>(sampleRate));
        feedbackSmoother_.configure(kSmoothingTimeMs, static_cast<float>(sampleRate));
        mixSmoother_.configure(kSmoothingTimeMs, static_cast<float>(sampleRate));
        modulationDepthSmoother_.configure(kSmoothingTimeMs, static_cast<float>(sampleRate));
        ageSmoother_.configure(kSmoothingTimeMs, static_cast<float>(sampleRate));
        makeupSmoother_.configure(kSmoothingTimeMs, static_cast<float>(sampleRate));

        // Every value a setter writes, from its construction value, with the smoothers on it
        restoreConstructionSettings();

        prepared_ = true;
    }

    /// @brief Reset all internal state
    /// @post Delay lines cleared; every value a setter writes back at its construction value, so the owner's
    /// next parameter set glides from there as on a fresh delay (block-rate T9.9, design 2.20)
    void reset() noexcept {
        if (prepared_) {
            restoreConstructionSettings();
        }
        feedbackNetwork_.reset();
        character_.reset();
        modulationLfo_.reset();

        // Reset compander state
        compressorEnvelope_ = 0.0f;
        expanderEnvelope_ = 0.0f;
    }

    /// @brief Jump to the values the setters last wrote, without a glide: the time, feedback, mix, modulation
    /// depth, age and chip makeup smoothers. reset() returns to the construction state; snapParameters() after
    /// the setters starts the render on them. Nothing else changes. No allocation.
    void snapParameters() noexcept {
        timeSmoother_.snapTo(delayTimeMs_);
        feedbackSmoother_.snapTo(feedback_);
        mixSmoother_.snapTo(mix_);
        modulationDepthSmoother_.snapTo(modulationDepth_);
        ageSmoother_.snapTo(age_);
        makeupSmoother_.snapTo(dbToGain(chipSpec().makeupDb));
    }

    /// @brief Check if prepared for processing
    [[nodiscard]] bool isPrepared() const noexcept {
        return prepared_;
    }

    /// @brief The compander's one-pole coefficients at the prepared rate (y += a (x - y))
    struct CompanderCoefficients {
        float compAttack;
        float compRelease;
        float expAttack;
        float expRelease;
    };

    /// @brief The compander's coefficients at the prepared rate (BR-164)
    [[nodiscard]] CompanderCoefficients companderCoefficients() const noexcept {
        return {.compAttack = compAttackCoeff_, .compRelease = compReleaseCoeff_, .expAttack = expAttackCoeff_, .expRelease = expReleaseCoeff_};
    }

    // =========================================================================
    // Time Control (FR-001 to FR-004)
    // =========================================================================

    /// @brief Set delay time
    /// @param ms Delay time in milliseconds [20, 1000]
    void setTime(float ms) noexcept {
        ms = std::clamp(ms, kMinDelayMs, maxDelayMs_);
        delayTimeMs_ = ms;
        timeSmoother_.setTarget(ms);
        updateBandwidth();
    }

    /// @brief Get current delay time
    [[nodiscard]] float getTime() const noexcept {
        return delayTimeMs_;
    }

    // =========================================================================
    // Feedback Control (FR-005 to FR-008)
    // =========================================================================

    /// @brief Set feedback amount
    /// @param amount Feedback [0, 1.2] (>1.0 enables self-oscillation)
    void setFeedback(float amount) noexcept {
        feedback_ = std::clamp(amount, 0.0f, 1.2f);
        feedbackSmoother_.setTarget(feedback_);
    }

    /// @brief Get current feedback amount
    [[nodiscard]] float getFeedback() const noexcept {
        return feedback_;
    }

    // =========================================================================
    // Modulation Control (FR-009 to FR-013)
    // =========================================================================

    /// @brief Set modulation depth
    /// @param depth Modulation depth [0, 1]
    void setModulation(float depth) noexcept {
        modulationDepth_ = std::clamp(depth, 0.0f, 1.0f);
        modulationDepthSmoother_.setTarget(modulationDepth_);
    }

    /// @brief Get modulation depth
    [[nodiscard]] float getModulation() const noexcept {
        return modulationDepth_;
    }

    /// @brief Set modulation rate
    /// @param rateHz Rate in Hz [0.1, 10]
    void setModulationRate(float rateHz) noexcept {
        rateHz = std::clamp(rateHz, 0.1f, 10.0f);
        modulationRate_ = rateHz;
        modulationLfo_.setFrequency(rateHz);
    }

    /// @brief Get modulation rate
    [[nodiscard]] float getModulationRate() const noexcept {
        return modulationRate_;
    }

    // =========================================================================
    // Age / Degradation Control (FR-019 to FR-023)
    // =========================================================================

    /// @brief Set age/degradation amount
    /// @param amount Age [0, 1] - controls noise, bandwidth reduction, compander
    void setAge(float amount) noexcept {
        age_ = std::clamp(amount, 0.0f, 1.0f);
        ageSmoother_.setTarget(age_);
        updateBandwidth();
        updateClockNoise();
    }

    /// @brief Get age amount
    [[nodiscard]] float getAge() const noexcept {
        return age_;
    }

    // =========================================================================
    // Era / Chip Model Control (FR-024 to FR-029)
    // =========================================================================

    /// @brief Set BBD chip model
    /// @param model Chip model for character selection
    void setEra(BBDChipModel model) noexcept {
        era_ = model;
        applyEraCharacteristics();
        updateBandwidth();
        updateClockNoise();
    }

    /// @brief Get current chip model
    [[nodiscard]] BBDChipModel getEra() const noexcept {
        return era_;
    }

    // =========================================================================
    // Mix and Output (FR-036 to FR-038)
    // =========================================================================

    /// @brief Set dry/wet mix
    /// @param amount Mix [0, 1] (0 = dry, 1 = wet)
    void setMix(float amount) noexcept {
        mix_ = std::clamp(amount, 0.0f, 1.0f);
        mixSmoother_.setTarget(mix_);
    }

    /// @brief Get mix amount
    [[nodiscard]] float getMix() const noexcept {
        return mix_;
    }

    // =========================================================================
    // Tempo Sync Control (spec 043)
    // =========================================================================

    /// @brief Set time mode (Free or Synced)
    /// @param mode TimeMode::Free uses setTime(), TimeMode::Synced uses tempo
    void setTimeMode(TimeMode mode) noexcept {
        timeMode_ = mode;
    }

    /// @brief Get current time mode
    [[nodiscard]] TimeMode getTimeMode() const noexcept {
        return timeMode_;
    }

    /// @brief Set note value for tempo sync
    /// @param note Note value (Quarter, Eighth, etc.)
    /// @param modifier Optional modifier (None, Triplet, Dotted)
    void setNoteValue(NoteValue note, NoteModifier modifier = NoteModifier::None) noexcept {
        noteValue_ = note;
        noteModifier_ = modifier;
    }

    /// @brief Get current note value
    [[nodiscard]] NoteValue getNoteValue() const noexcept {
        return noteValue_;
    }

    // =========================================================================
    // Processing
    // =========================================================================

    /// @brief Process stereo audio in-place (without tempo sync)
    /// @param left Left channel buffer (modified in-place)
    /// @param right Right channel buffer (modified in-place)
    /// @param numSamples Number of samples per channel
    /// @pre prepare() has been called
    /// @note noexcept, allocation-free (FR-039, FR-040)
    void process(float* left, float* right, size_t numSamples) noexcept {
        // Create default BlockContext and delegate
        BlockContext ctx{
            .sampleRate = sampleRate_,
            .blockSize = numSamples,
            .tempoBPM = 120.0,  // Default tempo when not provided
            .isPlaying = true
        };
        process(left, right, numSamples, ctx);
    }

    /// @brief Process stereo audio in-place with tempo sync
    /// @param left Left channel buffer (modified in-place)
    /// @param right Right channel buffer (modified in-place)
    /// @param numSamples Number of samples per channel
    /// @param ctx Block context with tempo information
    /// @pre prepare() has been called
    /// @note noexcept, allocation-free (FR-039, FR-040)
    void process(float* left, float* right, size_t numSamples, const BlockContext& ctx) noexcept {
        if (!prepared_ || numSamples == 0) return;

        // Calculate effective delay time based on time mode
        float effectiveDelayMs = delayTimeMs_;
        if (timeMode_ == TimeMode::Synced && ctx.tempoBPM > 0.0) {
            // Calculate delay from note value and tempo
            effectiveDelayMs = noteToDelayMs(noteValue_, noteModifier_, ctx.tempoBPM);
            // Clamp to valid range
            effectiveDelayMs = std::clamp(effectiveDelayMs, kMinDelayMs, maxDelayMs_);
            // Update the smoother target for smooth transition
            timeSmoother_.setTarget(effectiveDelayMs);
            // The loop filter and clock noise follow the synced time. The character bandwidth is left to
            // the bandwidth ticks below: set here, once per call, it moved the filter's target at the
            // caller's block boundaries (block-rate audit T2.24)
            syncedDelayMs_ = effectiveDelayMs;
            feedbackNetwork_.setFilterCutoff(calculateBandwidth(effectiveDelayMs));
            updateClockNoise();
        }

        // Pieces on the grid of the BBD bandwidth filter (its clock is the only source of that grid): the
        // delay time, feedback and modulation reach the network per sample, the bandwidth at each tick from
        // the delay at that sample, and the character stage runs over the piece. Nothing depends on how the
        // caller cuts its buffer into calls (BR-001, BR-155)
        size_t start = 0;
        while (start < numSamples) {
            const size_t toTick = character_.samplesToNextBBDBandwidthTick();
            const bool atTick = (toTick == 0);
            const size_t length = std::min(
                {numSamples - start, atTick ? character_.bbdBandwidthTickInterval() : toTick, kMaxDryBufferSize});
            float* pieceL = left + start;
            float* pieceR = right + start;

            for (size_t i = 0; i < length; ++i) {
                // Store dry samples for the mix (a piece is at most one bandwidth tick and kMaxDryBufferSize long)
                dryBufferL_[i] = pieceL[i];
                dryBufferR_[i] = pieceR[i];

                // Get smoothed parameters
                const float currentDelayMs = timeSmoother_.process();
                const float currentFeedback = feedbackSmoother_.process();
                const float currentModDepth = modulationDepthSmoother_.process();
                const float currentAge = ageSmoother_.process();

                // Calculate modulated delay time (FR-012)
                float modulatedDelay = currentDelayMs;
                if (currentModDepth > 0.0f) {
                    // Triangle LFO modulates delay time
                    float lfoValue = modulationLfo_.process();
                    // Modulation depth maps to +/- 5% of delay time at 100%
                    float modAmount = lfoValue * currentModDepth * 0.05f * currentDelayMs;
                    modulatedDelay = std::clamp(currentDelayMs + modAmount,
                                                kMinDelayMs, maxDelayMs_);
                } else {
                    (void)modulationLfo_.process(); // Keep LFO running even when depth is 0
                }

                // Update bandwidth based on the delay time at the tick (FR-014 to FR-018)
                if (i == 0 && atTick) {
                    updateBandwidthForDelay(modulatedDelay);
                }

                // Apply compander compression stage (FR-030)
                float compressedL = pieceL[i];
                float compressedR = pieceR[i];
                if (currentAge > 0.0f) {
                    applyCompression(compressedL, compressedR, currentAge);
                }

                // Feedback network for this sample, with this sample's delay and feedback (handles delay +
                // feedback loop + saturation)
                feedbackNetwork_.processSample(compressedL, compressedR, modulatedDelay, currentFeedback, ctx);
                pieceL[i] = compressedL;
                pieceR[i] = compressedR;
            }

            // Process through CharacterProcessor (BBD mode)
            character_.processStereo(pieceL, pieceR, length);

            // Apply compander expansion and mix
            for (size_t i = 0; i < length; ++i) {
                const float currentMix = mixSmoother_.process();
                const float currentAge = ageSmoother_.getCurrentValue();
                const float makeup = makeupSmoother_.process();

                // Apply expansion stage (FR-030)
                float expandedL = pieceL[i] * makeup;
                float expandedR = pieceR[i] * makeup;
                if (currentAge > 0.0f) {
                    applyExpansion(expandedL, expandedR, currentAge);
                }

                // Dry/wet mix
                const float wetMix = currentMix;
                const float dryMix = 1.0f - wetMix;

                // Mix dry (from buffer) and wet signals
                const float dryL = dryBufferL_[i];
                const float dryR = dryBufferR_[i];

                pieceL[i] = dryL * dryMix + expandedL * wetMix;
                pieceR[i] = dryR * dryMix + expandedR * wetMix;
            }

            start += length;
        }
    }

    /// @brief Process mono audio in-place
    /// @param buffer Mono buffer (modified in-place)
    /// @param numSamples Number of samples
    void process(float* buffer, size_t numSamples) noexcept {
        if (!prepared_ || numSamples == 0) return;

        // For mono, process as dual mono
        process(buffer, buffer, numSamples);
    }

private:
    // =========================================================================
    // Internal Helpers
    // =========================================================================

    /// @brief Stage count, drive and noise of the selected chip
    [[nodiscard]] const ChipSpec& chipSpec() const noexcept {
        switch (era_) {
            case BBDChipModel::MN3007: return kMN3007Spec;
            case BBDChipModel::MN3205: return kMN3205Spec;
            case BBDChipModel::SAD1024: return kSAD1024Spec;
            case BBDChipModel::MN3005:
            default: return kMN3005Spec;
        }
    }

    /// @brief Return every member a setter writes to its construction value and apply it to the prepared
    /// LFO, CharacterProcessor (BBD mode) and loop filter, with the smoothers on it, so a re-prepared or
    /// re-activated delay glides to its owner's parameters as a fresh one does (block-rate design 2.20, T9.9;
    /// RULE-1210, BR-159). prepare() and reset() only. No allocation.
    void restoreConstructionSettings() noexcept {
        delayTimeMs_ = kDefaultDelayMs;
        syncedDelayMs_ = kDefaultDelayMs;
        feedback_ = kDefaultFeedback;
        modulationDepth_ = 0.0f;
        modulationRate_ = kDefaultModRate;
        age_ = kDefaultAge;
        mix_ = kDefaultMix;
        era_ = BBDChipModel::MN3005;
        timeMode_ = TimeMode::Free;
        noteValue_ = NoteValue::Eighth;
        noteModifier_ = NoteModifier::None;

        modulationLfo_.setFrequency(kDefaultModRate);

        // The character's own defaults (clock noise level included), then BBD mode
        character_.restoreConstructionSettings();
        character_.setMode(CharacterMode::BBD);

        timeSmoother_.snapTo(delayTimeMs_);
        feedbackSmoother_.snapTo(feedback_);
        mixSmoother_.snapTo(mix_);
        modulationDepthSmoother_.snapTo(modulationDepth_);
        ageSmoother_.snapTo(age_);

        // The era's drive and makeup, and the bandwidth of the construction delay
        applyEraCharacteristics();
        makeupSmoother_.snapTo(dbToGain(chipSpec().makeupDb));
        updateBandwidth();
    }

    /// @brief Apply era-specific characteristics to processors
    void applyEraCharacteristics() noexcept {
        character_.setBBDSaturation(chipSpec().drive);
        makeupSmoother_.setTarget(dbToGain(chipSpec().makeupDb));
    }

    /// @brief Delay the chip is clocked for: the synced time when synced
    [[nodiscard]] float effectiveDelayMs() const noexcept {
        return (timeMode_ == TimeMode::Synced) ? syncedDelayMs_ : delayTimeMs_;
    }

    /// @brief Calculate bandwidth for given delay time (FR-014 to FR-018)
    [[nodiscard]] float calculateBandwidth(float delayMs) const noexcept {
        // The clock that moves audio through every stage in delayMs, and its
        // Nyquist frequency: longer delay or fewer stages = slower clock = darker.
        if (delayMs <= 0.0f) return kMaxBandwidthHz;

        const float clockHz = chipSpec().stages / (2.0f * delayMs * 0.001f);
        const float ageFactor = 1.0f - (age_ * 0.3f); // Age reduces bandwidth by up to 30%

        return std::clamp(0.5f * clockHz * ageFactor, kMinBandwidthHz, kMaxBandwidthHz);
    }

    /// @brief Update bandwidth based on current settings
    void updateBandwidth() noexcept {
        float bandwidth = calculateBandwidth(effectiveDelayMs());
        character_.setBBDBandwidth(bandwidth);
        feedbackNetwork_.setFilterCutoff(bandwidth);
    }

    /// @brief Update bandwidth for specific delay time (per-sample)
    void updateBandwidthForDelay(float delayMs) noexcept {
        float bandwidth = calculateBandwidth(delayMs);
        character_.setBBDBandwidth(bandwidth);
    }

    /// @brief Update clock noise level (FR-033 to FR-035)
    void updateClockNoise() noexcept {
        // Clock noise is higher at longer delays (lower clock frequency)
        // and scales with Age parameter
        // Base noise level: -70dB at short delay, -50dB at long delay
        float delayRatio = (effectiveDelayMs() - kMinDelayMs) / (kMaxDelayMs - kMinDelayMs);
        delayRatio = std::clamp(delayRatio, 0.0f, 1.0f);
        float baseNoiseDb = -70.0f + delayRatio * 20.0f;

        // Apply age and chip
        float noiseDb = baseNoiseDb + (age_ * 15.0f) + chipSpec().noiseDb;

        character_.setBBDClockNoiseLevel(std::clamp(noiseDb, -80.0f, -30.0f));
    }

    /// @brief Apply compressor stage (FR-030)
    void applyCompression(float& left, float& right, float age) noexcept {
        // Simple envelope-based compression
        float inputLevel = std::max(std::abs(left), std::abs(right));

        // Update envelope with fast attack, slow release
        if (inputLevel > compressorEnvelope_) {
            compressorEnvelope_ += compAttackCoeff_ * (inputLevel - compressorEnvelope_);
        } else {
            compressorEnvelope_ += compReleaseCoeff_ * (inputLevel - compressorEnvelope_);
        }

        // Apply compression scaled by age
        float compRatio = 1.0f + age * 0.5f; // Up to 1.5:1 ratio
        float threshold = 0.3f;

        if (compressorEnvelope_ > threshold) {
            float reduction = 1.0f - (1.0f - 1.0f/compRatio) *
                              (compressorEnvelope_ - threshold) / compressorEnvelope_;
            reduction = std::max(reduction, 0.5f);
            left *= reduction;
            right *= reduction;
        }
    }

    /// @brief Apply expander stage (FR-030)
    void applyExpansion(float& left, float& right, float age) noexcept {
        // Simple envelope-based expansion (inverse of compression)
        float inputLevel = std::max(std::abs(left), std::abs(right));

        // Update envelope with slow attack, fast release (creates pumping)
        if (inputLevel > expanderEnvelope_) {
            expanderEnvelope_ += expAttackCoeff_ * (inputLevel - expanderEnvelope_);
        } else {
            expanderEnvelope_ += expReleaseCoeff_ * (inputLevel - expanderEnvelope_);
        }

        // Apply expansion scaled by age
        float expansion = 1.0f + age * expanderEnvelope_ * 0.3f;
        expansion = std::clamp(expansion, 1.0f, 1.5f);

        left *= expansion;
        right *= expansion;
    }

    // =========================================================================
    // Member Variables
    // =========================================================================

    // Configuration
    double sampleRate_ = 44100.0;
    size_t maxBlockSize_ = 512;
    float maxDelayMs_ = kMaxDelayMs;
    bool prepared_ = false;

    // Layer 3 components
    FeedbackNetwork feedbackNetwork_;
    CharacterProcessor character_;

    // Modulation LFO (Layer 1)
    LFO modulationLfo_;

    // Parameters
    float delayTimeMs_ = kDefaultDelayMs;   ///< Delay time (FR-001)
    float syncedDelayMs_ = kDefaultDelayMs; ///< Delay of the note value, when synced
    float feedback_ = kDefaultFeedback;      ///< Feedback amount (FR-005)
    float modulationDepth_ = 0.0f;           ///< Modulation depth (FR-009)
    float modulationRate_ = kDefaultModRate; ///< Modulation rate (FR-010)
    float age_ = kDefaultAge;                ///< Age/degradation (FR-019)
    float mix_ = kDefaultMix;                ///< Dry/wet mix (FR-036)
    BBDChipModel era_ = BBDChipModel::MN3005; ///< Chip model (FR-029)

    // Tempo sync state (spec 043)
    TimeMode timeMode_ = TimeMode::Free;     ///< Free (ms) or Synced (tempo)
    NoteValue noteValue_ = NoteValue::Eighth; ///< Base note value
    NoteModifier noteModifier_ = NoteModifier::None; ///< Note modifier

    // Smoothers
    OnePoleSmoother timeSmoother_;
    OnePoleSmoother feedbackSmoother_;
    OnePoleSmoother mixSmoother_;
    OnePoleSmoother modulationDepthSmoother_;
    OnePoleSmoother ageSmoother_;
    OnePoleSmoother makeupSmoother_;  ///< Chip makeup gain (linear)

    // Compander state (FR-030 to FR-032)
    float compressorEnvelope_ = 0.0f;
    float expanderEnvelope_ = 0.0f;

    // Compander one-pole coefficients voiced at 44.1 kHz (BR-164) and their
    // values at the prepared rate (same time constants in ms)
    static constexpr float kCompAttackCoeffAt44k1 = 0.01f;    ///< 2.26 ms
    static constexpr float kCompReleaseCoeffAt44k1 = 0.0001f; ///< 227 ms
    static constexpr float kExpAttackCoeffAt44k1 = 0.0001f;   ///< 227 ms
    static constexpr float kExpReleaseCoeffAt44k1 = 0.001f;   ///< 22.7 ms
    float compAttackCoeff_ = kCompAttackCoeffAt44k1;
    float compReleaseCoeff_ = kCompReleaseCoeffAt44k1;
    float expAttackCoeff_ = kExpAttackCoeffAt44k1;
    float expReleaseCoeff_ = kExpReleaseCoeffAt44k1;

    // Dry signal buffer for mixing (avoid allocation in process)
    std::array<float, kMaxDryBufferSize> dryBufferL_ = {};
    std::array<float, kMaxDryBufferSize> dryBufferR_ = {};
};

} // namespace Krate::DSP

