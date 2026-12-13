// ==============================================================================
// Layer 4: User Feature - MultiTapDelay
// ==============================================================================
// Rhythmic multi-tap delay with 25 preset patterns (14 rhythmic, 5 mathematical,
// 6 spatial/level), pattern morphing, and per-tap modulation.
//
// Composes:
// - TapManager (Layer 3): 16-tap delay management
// - FeedbackNetwork (Layer 3): Master feedback with filtering and limiting
// - ModulationMatrix (Layer 3): Per-tap parameter modulation (optional)
// - OnePoleSmoother (Layer 1): Pattern morphing and parameter smoothing
//
// Feature: 028-multi-tap
// Layer: 4 (User Feature)
// Reference: specs/028-multi-tap/spec.md
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in process)
// - Principle III: Modern C++ (C++20, RAII, span)
// - Principle IX: Layer 4 (composes only from Layer 0-3)
// - Principle X: DSP Constraints (parameter smoothing, click-free)
// - Principle XII: Test-First Development
// ==============================================================================

#pragma once

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/control_clock.h>
#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/note_value.h>
#include <krate/dsp/core/math_constants.h>
#include <krate/dsp/primitives/smoother.h>
#include <krate/dsp/systems/delay_engine.h>
#include <krate/dsp/systems/tap_manager.h>
#include <krate/dsp/systems/feedback_network.h>
#include <krate/dsp/systems/modulation_matrix.h>
#include <krate/dsp/core/audio_constants.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>


namespace Krate::DSP {

// =============================================================================
// TimingPattern Enumeration (FR-002, FR-002a)
// =============================================================================

/// @brief Preset timing patterns for multi-tap delay
///
/// Provides 20 timing pattern options:
/// - 14 rhythmic patterns (basic notes, dotted, triplet variants)
/// - 5 mathematical patterns (golden ratio, fibonacci, exponential, etc.)
/// - 1 custom pattern for user-defined timing
enum class TimingPattern : uint8_t {
    // Rhythmic patterns - basic note values (FR-002)
    WholeNote = 0,
    HalfNote,
    QuarterNote,
    EighthNote,
    SixteenthNote,
    ThirtySecondNote,

    // Rhythmic patterns - dotted variants (FR-002)
    DottedHalf,
    DottedQuarter,
    DottedEighth,
    DottedSixteenth,

    // Rhythmic patterns - triplet variants (FR-002)
    TripletHalf,
    TripletQuarter,
    TripletEighth,
    TripletSixteenth,

    // Mathematical patterns (FR-002a)
    GoldenRatio,      ///< Each tap = previous × 1.618
    Fibonacci,        ///< Taps follow 1, 1, 2, 3, 5, 8... sequence
    Exponential,      ///< Taps at 1×, 2×, 4×, 8×... base time
    PrimeNumbers,     ///< Taps at 2×, 3×, 5×, 7×, 11×... base time
    LinearSpread,     ///< Equal spacing from min to max time

    // Custom pattern (FR-003)
    Custom            ///< User-defined time ratios
};

// =============================================================================
// CustomLength: the span the Custom pattern's time ratios cover
// =============================================================================
// Tap i of the Custom pattern plays at clamp(ratio_i x span, kMinDelayMs, maxDelay). Free is the legacy 5000 ms
// axis, independent of tempo; the synced lengths are a number of quarter-note beats at the block's tempo
// (specs/iterum-tap-editor/design.md 2.1, 2.5). Shared with the plugin's tap editor, so the two cannot drift.

enum class CustomLength : uint8_t { Free = 0, N8, N4, N2, N1, N2x1 };

inline constexpr size_t kCustomLengthCount = 6;

/// The legacy Free span: a literal, not the prepared maximum delay.
inline constexpr float kCustomFreeLengthMs = 5000.0f;

/// Quarter-note beats of each synced length (index 0, Free, is not a beat count).
inline constexpr float kCustomLengthBeats[kCustomLengthCount] = {0.0f, 0.5f, 1.0f, 2.0f, 4.0f, 8.0f};

/// The span of @p length in milliseconds at @p bpm (clamped to the tempo-sync range); Free is 5000 ms.
[[nodiscard]] inline float customLengthSpanMs(CustomLength length, double bpm) noexcept {
    const auto index = static_cast<size_t>(length);
    if (length == CustomLength::Free || index >= kCustomLengthCount) return kCustomFreeLengthMs;
    const double clampedBpm = std::clamp(bpm, kMinTempoSyncBPM, kMaxTempoSyncBPM);
    return static_cast<float>(static_cast<double>(kCustomLengthBeats[index]) * 60000.0 / clampedBpm);
}

// =============================================================================
// SpatialPattern Enumeration (FR-002b)
// =============================================================================

/// @brief Preset spatial/level patterns for multi-tap delay
///
/// Controls pan and level distribution across taps.
enum class SpatialPattern : uint8_t {
    Cascade = 0,      ///< Pan sweeps L→R across taps
    Alternating,      ///< Pan alternates L, R, L, R...
    Centered,         ///< All taps center pan
    WideningStereo,   ///< Pan spreads progressively wider
    DecayingLevel,    ///< Each tap -3dB from previous
    FlatLevel,        ///< All taps equal level
    Custom            ///< User-defined pan/level
};

// =============================================================================
// TapConfiguration Structure (FR-004)
// =============================================================================

/// @brief Runtime configuration for a single delay tap
///
/// Stores all configurable parameters for one tap.
struct TapConfiguration {
    bool enabled = false;           ///< Tap produces output
    float timeMs = 0.0f;            ///< Delay time in milliseconds
    float levelDb = 0.0f;           ///< Output level in dB [-96, +6]
    float pan = 0.0f;               ///< Pan position [-100, +100] (L to R)
    TapFilterMode filterMode = TapFilterMode::Bypass;  ///< Filter type
    float filterCutoff = 1000.0f;   ///< Filter cutoff in Hz [20, 20000]
    bool muted = false;             ///< Temporary mute (no output)
};

// =============================================================================
// MultiTapDelay Class (FR-001 to FR-030)
// =============================================================================

/// @brief Layer 4 User Feature - Multi-Tap Delay
///
/// Rhythmic multi-tap delay with preset patterns, pattern morphing, and
/// per-tap modulation. Composes TapManager for core tap functionality,
/// FeedbackNetwork for master feedback, and optionally ModulationMatrix
/// for per-tap modulation.
///
/// @par User Controls
/// - Timing Patterns: 14 rhythmic + 5 mathematical + custom (FR-002, FR-002a)
/// - Spatial Patterns: 6 presets for pan/level distribution (FR-002b)
/// - Per-Tap Control: Time, level, pan, filter per tap (FR-004, FR-011-FR-015)
/// - Master Feedback: 0-110% with LP/HP filtering (FR-016-FR-020)
/// - Pattern Morphing: Smooth transitions 50-2000ms (FR-025, FR-026)
/// - Modulation: Per-tap parameter modulation via matrix (FR-021-FR-023)
///
/// @par Constitution Compliance
/// - Principle II: Real-Time Safety (noexcept, no allocations in process)
/// - Principle IX: Layer 4 composes from Layer 0-3 only
/// - Principle XII: Test-First Development
///
/// @par Usage
/// @code
/// MultiTapDelay delay;
/// delay.prepare(44100.0, 512, 5000.0f);
/// delay.setTempo(120.0f);
/// delay.loadTimingPattern(TimingPattern::DottedEighth, 4);
/// delay.applySpatialPattern(SpatialPattern::Cascade);
///
/// // In process callback
/// delay.process(left, right, numSamples, ctx);
/// @endcode
class MultiTapDelay {
public:
    // =========================================================================
    // Constants
    // =========================================================================

    static constexpr size_t kMinTaps = 2;             ///< Minimum taps (FR-001)
    static constexpr size_t kMaxTaps = 16;            ///< Maximum taps (FR-001)
    static constexpr float kMinDelayMs = 1.0f;        ///< Minimum delay (FR-006)
    static constexpr float kMaxDelayMs = 5000.0f;     ///< Maximum delay (FR-006)
    static constexpr float kDefaultDelayMs = 500.0f;  ///< Default base time
    static constexpr float kMinFeedback = 0.0f;       ///< Minimum feedback (FR-016)
    static constexpr float kMaxFeedback = 1.1f;       ///< Maximum feedback 110% (FR-016)
    static constexpr float kMinMorphTimeMs = 50.0f;   ///< Minimum morph time (FR-026)
    static constexpr float kMaxMorphTimeMs = 2000.0f; ///< Maximum morph time (FR-026)
    static constexpr float kSmoothingTimeMs = 20.0f;  ///< Parameter smoothing (FR-010)
    static constexpr float kMinTempo = 20.0f;         ///< Minimum tempo BPM
    static constexpr float kMaxTempo = 300.0f;        ///< Maximum tempo BPM

    // =========================================================================
    // Construction / Destruction
    // =========================================================================

    MultiTapDelay() noexcept = default;
    ~MultiTapDelay() = default;

    // Non-copyable, movable
    MultiTapDelay(const MultiTapDelay&) = delete;
    MultiTapDelay& operator=(const MultiTapDelay&) = delete;
    MultiTapDelay(MultiTapDelay&&) noexcept = default;
    MultiTapDelay& operator=(MultiTapDelay&&) noexcept = default;

    // =========================================================================
    // Lifecycle Methods (FR-030)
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

        // Prepare Layer 3 components
        tapManager_.prepare(static_cast<float>(sampleRate), maxBlockSize, maxDelayMs_);
        feedbackNetwork_.prepare(sampleRate, maxBlockSize, maxDelayMs_);

        // Configure the feedback network: a comb over the tap sum, one pattern period long (process()), whose output
        // is the loop's filtered signal, so every repeat of the pattern is filtered once more than the one before
        feedbackNetwork_.setFeedbackAmount(feedbackAmount_);
        feedbackNetwork_.setOutputProcessed(true);
        feedbackNetwork_.setFilterType(FilterType::Lowpass);
        feedbackNetwork_.setFilterCutoff(feedbackLPCutoff_);
        feedbackNetwork_.setFilterEnabled(feedbackLPCutoff_ < kMaxFilterCutoff);
        feedbackNetwork_.setHighpassCutoff(feedbackHPCutoff_);
        feedbackNetwork_.setHighpassEnabled(feedbackHPCutoff_ > kMinFilterCutoff);
        feedbackNetwork_.setSaturationEnabled(true);  // Required for >100% feedback safety

        // Configure smoothers
        morphSmoother_.configure(kSmoothingTimeMs, static_cast<float>(sampleRate));
        dryWetSmoother_.configure(kSmoothingTimeMs, static_cast<float>(sampleRate));
        feedbackSendSmoother_.configure(kSmoothingTimeMs, static_cast<float>(sampleRate));

        // Initialize smoothers
        dryWetSmoother_.snapTo(dryWetMix_ * 0.01f);
        morphSmoother_.snapTo(0.0f);
        feedbackSendSmoother_.snapTo(feedbackAmount_);

        // The pattern morph advances once per reference cell (block-rate audit design 2.9)
        morphCell_.prepare(ControlClock::referenceTime(512, sampleRate));

        prepared_ = true;
    }

    /// @brief Reset all internal state
    /// @post Delay lines cleared, smoothers snapped to current values
    void reset() noexcept {
        tapManager_.reset();
        feedbackNetwork_.reset();

        // Snap smoothers
        dryWetSmoother_.snapTo(dryWetMix_ * 0.01f);
        morphSmoother_.snapTo(0.0f);
        feedbackSendSmoother_.snapTo(feedbackAmount_);
        morphing_ = false;
        morphCell_.reset();
    }

    /// @brief Snap all smoothers for immediate parameter application
    void snapParameters() noexcept {
        dryWetSmoother_.snapTo(dryWetMix_ * 0.01f);
        feedbackSendSmoother_.snapTo(feedbackAmount_);

        // Snap TapManager internal smoothers via reset
        // Note: We don't want to clear delay lines, just snap smoothers
    }

    /// @brief Check if prepared for processing
    [[nodiscard]] bool isPrepared() const noexcept {
        return prepared_;
    }

    // =========================================================================
    // Timing Pattern Control (FR-002, FR-002a)
    // =========================================================================

    /// @brief Load a preset timing pattern
    /// @param pattern Pattern type
    /// @param tapCount Number of taps [2, 16]
    void loadTimingPattern(TimingPattern pattern, size_t tapCount) noexcept {
        tapCount = std::clamp(tapCount, kMinTaps, kMaxTaps);
        currentTimingPattern_ = pattern;
        activeTapCount_ = tapCount;

        applyTimingPattern(pattern, tapCount);
    }

    /// @brief Get current timing pattern
    [[nodiscard]] TimingPattern getTimingPattern() const noexcept {
        return currentTimingPattern_;
    }

    /// @brief Get number of active taps
    [[nodiscard]] size_t getActiveTapCount() const noexcept {
        return activeTapCount_;
    }

    // =========================================================================
    // Spatial Pattern Control (FR-002b)
    // =========================================================================

    /// @brief Apply a spatial (pan/level) pattern
    /// @param pattern Spatial pattern type
    void applySpatialPattern(SpatialPattern pattern) noexcept {
        currentSpatialPattern_ = pattern;
        applySpatialPatternInternal(pattern, activeTapCount_);
    }

    /// @brief Get current spatial pattern
    [[nodiscard]] SpatialPattern getSpatialPattern() const noexcept {
        return currentSpatialPattern_;
    }

    // =========================================================================
    // Custom Pattern Control (FR-003)
    // =========================================================================

    /// @brief Set custom timing pattern from user-defined time ratios
    /// @param timeRatios Array of time multipliers relative to base time
    /// @note Sets pattern type to Custom. Tap count = ratios size (clamped to 2-16)
    void setCustomTimingPattern(std::span<float> timeRatios) noexcept {
        currentTimingPattern_ = TimingPattern::Custom;
        size_t count = std::clamp(timeRatios.size(), kMinTaps, kMaxTaps);
        activeTapCount_ = count;

        // Store custom ratios
        for (size_t i = 0; i < count && i < kMaxTaps; ++i) {
            customTimeRatios_[i] = timeRatios[i];
        }

        // Apply custom pattern
        applyCustomTimingPattern();
    }

    /// @brief Set single custom time ratio (for UI editor)
    /// @param tapIndex Tap index [0, 15]
    /// @param ratio Time ratio 0.0-1.0 (ratio of the Custom Length's span)
    /// @note Stores only; process() applies the Custom pattern once per block.
    void setCustomTimeRatio(size_t tapIndex, float ratio) noexcept {
        if (tapIndex < kMaxTaps) {
            customTimeRatios_[tapIndex] = std::clamp(ratio, 0.0f, 1.0f);
        }
    }

    /// @brief Get custom time ratio for a tap
    /// @param tapIndex Tap index [0, 15]
    [[nodiscard]] float getCustomTimeRatio(size_t tapIndex) const noexcept {
        return (tapIndex < kMaxTaps) ? customTimeRatios_[tapIndex] : 0.0f;
    }

    /// @brief Set single custom level ratio (for UI editor)
    /// @param tapIndex Tap index [0, 15]
    /// @param level Level ratio 0.0-1.0 (linear gain)
    /// @note Stores only; process() applies the Custom pattern once per block.
    void setCustomLevelRatio(size_t tapIndex, float level) noexcept {
        if (tapIndex < kMaxTaps) {
            customLevels_[tapIndex] = std::clamp(level, 0.0f, 1.0f);
        }
    }

    /// @brief Get custom level ratio for a tap
    /// @param tapIndex Tap index [0, 15]
    [[nodiscard]] float getCustomLevelRatio(size_t tapIndex) const noexcept {
        return (tapIndex < kMaxTaps) ? customLevels_[tapIndex] : 1.0f;
    }

    /// @brief Set the span the custom time ratios cover
    /// @note Stores only; process() applies the Custom pattern once per block.
    void setCustomLength(CustomLength length) noexcept {
        customLength_ = (static_cast<size_t>(length) < kCustomLengthCount) ? length : CustomLength::Free;
    }

    /// @brief Get the span the custom time ratios cover
    [[nodiscard]] CustomLength getCustomLength() const noexcept {
        return customLength_;
    }

    /// @brief Set base delay time for patterns
    /// @param ms Base time in milliseconds [1, 5000]
    void setBaseTimeMs(float ms) noexcept {
        baseTimeMs_ = std::clamp(ms, kMinDelayMs, maxDelayMs_);

        // Reapply current pattern with new base time (Custom is applied once per block by process())
        if (currentTimingPattern_ != TimingPattern::Custom) {
            applyTimingPattern(currentTimingPattern_, activeTapCount_);
        }
    }

    /// @brief Get base delay time
    [[nodiscard]] float getBaseTimeMs() const noexcept {
        return baseTimeMs_;
    }

    // =========================================================================
    // Per-Tap Control (FR-004, FR-011-FR-015)
    // =========================================================================

    /// @brief Get tap delay time
    /// @param tapIndex Tap index [0, 15]
    [[nodiscard]] float getTapTimeMs(size_t tapIndex) const noexcept {
        return tapManager_.getTapTimeMs(tapIndex);
    }

    /// @brief Set tap level in dB
    /// @param tapIndex Tap index [0, 15]
    /// @param levelDb Level [-96, +6]
    void setTapLevelDb(size_t tapIndex, float levelDb) noexcept {
        tapManager_.setTapLevelDb(tapIndex, levelDb);
    }

    /// @brief Get tap level in dB
    [[nodiscard]] float getTapLevelDb(size_t tapIndex) const noexcept {
        return tapManager_.getTapLevelDb(tapIndex);
    }

    /// @brief Set tap pan position
    /// @param tapIndex Tap index [0, 15]
    /// @param pan Pan [-100, +100] (L to R)
    void setTapPan(size_t tapIndex, float pan) noexcept {
        tapManager_.setTapPan(tapIndex, pan);
    }

    /// @brief Get tap pan position
    [[nodiscard]] float getTapPan(size_t tapIndex) const noexcept {
        return tapManager_.getTapPan(tapIndex);
    }

    /// @brief Set tap filter mode
    /// @param tapIndex Tap index [0, 15]
    /// @param mode Filter mode (Bypass, Lowpass, Highpass)
    void setTapFilterMode(size_t tapIndex, TapFilterMode mode) noexcept {
        tapManager_.setTapFilterMode(tapIndex, mode);
    }

    /// @brief Get tap filter mode
    /// @param tapIndex Tap index [0, 15]
    /// @return Current filter mode, or TapFilterMode::Bypass if out-of-range
    [[nodiscard]] TapFilterMode getTapFilterMode(size_t tapIndex) const noexcept {
        return tapManager_.getTapFilterMode(tapIndex);
    }

    /// @brief Set tap filter cutoff
    /// @param tapIndex Tap index [0, 15]
    /// @param cutoffHz Cutoff frequency [20, 20000]
    void setTapFilterCutoff(size_t tapIndex, float cutoffHz) noexcept {
        tapManager_.setTapFilterCutoff(tapIndex, cutoffHz);
    }

    /// @brief Get tap filter cutoff frequency
    /// @param tapIndex Tap index [0, 15]
    /// @return Current cutoff in Hz, or kDefaultFilterCutoff if out-of-range
    [[nodiscard]] float getTapFilterCutoff(size_t tapIndex) const noexcept {
        return tapManager_.getTapFilterCutoff(tapIndex);
    }

    /// @brief Get tap filter Q factor
    /// @param tapIndex Tap index [0, 15]
    /// @return Current Q factor, or kDefaultFilterQ if out-of-range
    [[nodiscard]] float getTapFilterQ(size_t tapIndex) const noexcept {
        return tapManager_.getTapFilterQ(tapIndex);
    }

    /// @brief Set tap mute state
    /// @param tapIndex Tap index [0, 15]
    /// @param muted true to mute tap
    void setTapMuted(size_t tapIndex, bool muted) noexcept {
        if (tapIndex < kMaxTaps) {
            tapManager_.setTapEnabled(tapIndex, !muted);
        }
    }

    // =========================================================================
    // Tempo Control (FR-007, FR-008)
    // =========================================================================

    /// @brief Set tempo for pattern calculation
    /// @param bpm Beats per minute [20, 300]
    void setTempo(float bpm) noexcept {
        bpm_ = std::clamp(bpm, kMinTempo, kMaxTempo);
        tapManager_.setTempo(bpm_);
    }

    /// @brief Get current tempo
    [[nodiscard]] float getTempo() const noexcept {
        return bpm_;
    }

    // =========================================================================
    // Note Value Control (for mathematical patterns)
    // =========================================================================

    /// @brief Set note value for mathematical patterns
    /// @param note Note value (Quarter, Eighth, etc.)
    /// @param modifier Optional modifier (None, Triplet, Dotted)
    /// @note Only affects mathematical patterns (GoldenRatio and above).
    ///       Rhythmic patterns (0-13) derive timing from pattern name + tempo.
    void setNoteValue(NoteValue note, NoteModifier modifier = NoteModifier::None) noexcept {
        noteValue_ = note;
        noteModifier_ = modifier;
    }

    /// @brief Get current note value
    [[nodiscard]] NoteValue getNoteValue() const noexcept {
        return noteValue_;
    }

    // =========================================================================
    // Master Feedback Control (FR-016-FR-020)
    // =========================================================================

    /// @brief Set master feedback amount
    /// @param amount Feedback [0, 1.1] (110% max)
    void setFeedbackAmount(float amount) noexcept {
        feedbackAmount_ = std::clamp(amount, kMinFeedback, kMaxFeedback);
        feedbackNetwork_.setFeedbackAmount(feedbackAmount_);
        feedbackSendSmoother_.setTarget(feedbackAmount_);
    }

    /// @brief Get master feedback amount
    [[nodiscard]] float getFeedbackAmount() const noexcept {
        return feedbackAmount_;
    }

    /// @brief Set feedback lowpass filter cutoff
    /// @param cutoffHz Cutoff [20, 20000]
    void setFeedbackLPCutoff(float cutoffHz) noexcept {
        feedbackLPCutoff_ = std::clamp(cutoffHz, kMinFilterCutoff, kMaxFilterCutoff);
        feedbackNetwork_.setFilterType(FilterType::Lowpass);
        feedbackNetwork_.setFilterCutoff(feedbackLPCutoff_);
        feedbackNetwork_.setFilterEnabled(feedbackLPCutoff_ < kMaxFilterCutoff);  // fully open = off
    }

    /// @brief Get feedback lowpass cutoff
    [[nodiscard]] float getFeedbackLPCutoff() const noexcept {
        return feedbackLPCutoff_;
    }

    /// @brief Set feedback highpass filter cutoff
    /// @param cutoffHz Cutoff [20, 20000]
    void setFeedbackHPCutoff(float cutoffHz) noexcept {
        feedbackHPCutoff_ = std::clamp(cutoffHz, kMinFilterCutoff, kMaxFilterCutoff);
        feedbackNetwork_.setHighpassCutoff(feedbackHPCutoff_);
        feedbackNetwork_.setHighpassEnabled(feedbackHPCutoff_ > kMinFilterCutoff);  // fully open = off
    }

    /// @brief Get feedback highpass cutoff
    [[nodiscard]] float getFeedbackHPCutoff() const noexcept {
        return feedbackHPCutoff_;
    }

    // =========================================================================
    // Pattern Morphing (FR-025, FR-026)
    // =========================================================================

    /// @brief Morph to a new timing pattern
    /// @param pattern Target pattern
    /// @param morphTimeMs Transition time in ms [50, 2000]
    void morphToPattern(TimingPattern pattern, float morphTimeMs) noexcept {
        morphTimeMs = std::clamp(morphTimeMs, kMinMorphTimeMs, kMaxMorphTimeMs);

        // Store target pattern and start morph
        targetTimingPattern_ = pattern;
        morphTimeMs_ = morphTimeMs;
        morphing_ = true;

        // Store current tap times as morph start
        for (size_t i = 0; i < activeTapCount_; ++i) {
            morphStartTimes_[i] = tapManager_.getTapTimeMs(i);
        }

        // Calculate target times
        calculatePatternTimes(pattern, activeTapCount_, morphTargetTimes_.data());

        // Configure morph smoother
        morphSmoother_.configure(morphTimeMs, static_cast<float>(sampleRate_));
        morphSmoother_.setTarget(1.0f);
    }

    /// @brief Check if pattern morphing is in progress
    [[nodiscard]] bool isMorphing() const noexcept {
        return morphing_;
    }

    /// @brief Set morph time
    /// @param ms Morph time [50, 2000]
    void setMorphTime(float ms) noexcept {
        morphTimeMs_ = std::clamp(ms, kMinMorphTimeMs, kMaxMorphTimeMs);
    }

    /// @brief Get morph time
    [[nodiscard]] float getMorphTime() const noexcept {
        return morphTimeMs_;
    }

    // =========================================================================
    // Modulation (FR-021-FR-023)
    // =========================================================================

    /// @brief Connect a modulation matrix for per-tap modulation
    /// @param matrix Pointer to modulation matrix (nullptr to disconnect)
    void setModulationMatrix(ModulationMatrix* matrix) noexcept {
        modMatrix_ = matrix;
    }

    // =========================================================================
    // Output Control (FR-028)
    // =========================================================================

    /// @brief Set dry/wet mix
    /// @param mixPercent Mix [0, 100]
    void setDryWetMix(float mixPercent) noexcept {
        dryWetMix_ = std::clamp(mixPercent, 0.0f, 100.0f);
        dryWetSmoother_.setTarget(dryWetMix_ * 0.01f);
    }

    /// @brief Get dry/wet mix
    [[nodiscard]] float getDryWetMix() const noexcept {
        return dryWetMix_;
    }

    // =========================================================================
    // Processing (FR-005, FR-028)
    // =========================================================================

    /// @brief Process stereo audio in-place
    /// @param left Left channel buffer (modified in-place)
    /// @param right Right channel buffer (modified in-place)
    /// @param numSamples Number of samples per channel
    /// @param ctx Block context with tempo/transport info
    void process(float* left, float* right, size_t numSamples,
                 const BlockContext& ctx) noexcept {
        if (!prepared_ || numSamples == 0) return;

        // The Custom pattern's synced span follows the host tempo in every transport state
        if (ctx.tempoBPM > 0.0) {
            customTempoBPM_ = ctx.tempoBPM;
        }

        // Rhythmic tempo follows the host tempo in every transport state, so the
        // pattern calculator (which uses the reported tempo) and the DSP agree
        if (ctx.tempoBPM > 0.0) {
            const float newTempo = static_cast<float>(ctx.tempoBPM);
            const bool tempoChanged = std::abs(newTempo - bpm_) > 0.1f;

            if (tempoChanged) {
                setTempo(newTempo);

                // Reapply rhythmic patterns when tempo changes (they use tempo for timing)
                if (currentTimingPattern_ != TimingPattern::Custom &&
                    currentTimingPattern_ != TimingPattern::LinearSpread) {
                    applyTimingPattern(currentTimingPattern_, activeTapCount_);
                }
            }
        }

        // For mathematical patterns, update base time from note value and tempo
        // Mathematical patterns: GoldenRatio (14), Fibonacci (15), Exponential (16),
        //                        PrimeNumbers (17), LinearSpread (18), Custom (19)
        // Rhythmic patterns (0-13) use tempo-derived timing from pattern name directly.
        // This runs regardless of isPlaying so Note Value changes work when DAW is stopped.
        if (currentTimingPattern_ >= TimingPattern::GoldenRatio && ctx.tempoBPM > 0.0) {
            float syncedBaseTime = noteToDelayMs(noteValue_, noteModifier_, ctx.tempoBPM);
            // Clamp to valid range
            syncedBaseTime = std::clamp(syncedBaseTime, kMinDelayMs, maxDelayMs_);
            // Update base time if different (avoid unnecessary pattern recalc)
            if (std::abs(syncedBaseTime - baseTimeMs_) > 0.1f) {
                setBaseTimeMs(syncedBaseTime);
            }
        }

        // The morph advances through a whole reference cell at each cell tick and the taps take the cell-end position
        // for the cell (block-rate audit design 2.9), so the taps move at the same absolute samples however the host
        // cuts its blocks. A tick on the call's first sample is taken here, before the per-call Custom and modulation
        // work below, in the order a 512-sample call at 44.1 kHz has always had; ticks inside the call are taken in
        // the piece loop.
        if (morphing_ && morphCell_.atTick()) {
            updateMorph(morphCell_.interval());
        }

        // Custom: apply the stored ratios, levels and length once per block, after the morph (so the block a morph
        // into Custom completes in also gets the custom levels) and after the caller's applySpatialPattern (so the
        // custom levels win over Decaying / Flat)
        if (currentTimingPattern_ == TimingPattern::Custom && !morphing_) {
            applyCustomTimingPattern();
        }

        // Apply modulation if connected
        if (modMatrix_) {
            applyModulation();
        }

        // Cut at the reference cell's ticks, then in chunks no longer than the dry buffer (a longer block used to
        // read its dry signal modulo 8192) or the prepared block size
        const size_t chunk = std::max<size_t>(1, std::min(kMaxDryBufferSize, maxBlockSize_));
        morphCell_.forEachPiece(numSamples, [&](size_t pieceOffset, size_t pieceLength, bool startsOnTick) {
            if (startsOnTick && pieceOffset > 0 && morphing_) {
                updateMorph(morphCell_.interval());
                // The cell a morph into Custom completes in gets the custom levels at once
                if (!morphing_ && currentTimingPattern_ == TimingPattern::Custom) {
                    applyCustomTimingPattern();
                }
            }
            for (size_t offset = 0; offset < pieceLength; offset += chunk) {
                processChunk(left + pieceOffset + offset, right + pieceOffset + offset,
                             std::min(chunk, pieceLength - offset), ctx);
            }
        });
    }

private:
    /// @brief One chunk of process(): taps, feedback, dry/wet mix (@p numSamples <= the dry buffer and block size)
    void processChunk(float* left, float* right, size_t numSamples, const BlockContext& ctx) noexcept {
        // Store dry signal
        std::copy_n(left, numSamples, dryBufferL_.begin());
        std::copy_n(right, numSamples, dryBufferR_.begin());

        // Process through TapManager (generates wet signal: the tap sum)
        tapManager_.process(left, right, left, right, numSamples);

        // Feedback (spec 028 US3.1, FR-020): the tap sum re-enters a comb one pattern period long, so the whole
        // pattern repeats, each generation at the Feedback level of the one before and filtered once more (LP / HP
        // Cutoff, saturation above 100 %). The network's output is its filtered loop signal; the send carries the
        // Feedback level so the first repeat sits at Feedback x the taps.
        feedbackNetwork_.setDelayTimeMs(repeatPeriodMs());
        for (size_t i = 0; i < numSamples; ++i) {
            const float send = feedbackSendSmoother_.process();
            feedbackBufferL_[i] = left[i] * send;
            feedbackBufferR_[i] = right[i] * send;
        }
        feedbackNetwork_.process(feedbackBufferL_.data(), feedbackBufferR_.data(), numSamples, ctx);
        for (size_t i = 0; i < numSamples; ++i) {
            left[i] += feedbackBufferL_[i];
            right[i] += feedbackBufferR_[i];
        }

        // Mix dry/wet
        for (size_t i = 0; i < numSamples; ++i) {
            const float wetMix = dryWetSmoother_.process();
            const float dryMix = 1.0f - wetMix;
            left[i] = dryBufferL_[i] * dryMix + left[i] * wetMix;
            right[i] = dryBufferR_[i] * dryMix + right[i] * wetMix;
        }
    }

    /// @brief How long the pattern takes before it repeats: the Custom pattern's span, else its latest tap
    [[nodiscard]] float repeatPeriodMs() const noexcept {
        float period = 0.0f;
        if (currentTimingPattern_ == TimingPattern::Custom) {
            period = customSpanMs();
        } else {
            for (size_t i = 0; i < activeTapCount_; ++i) {
                period = std::max(period, tapManager_.getTapTimeMs(i));
            }
        }
        return std::clamp(period, kMinDelayMs, maxDelayMs_);
    }
    // =========================================================================
    // Internal Helpers
    // =========================================================================

    /// @brief Apply timing pattern to TapManager
    /// @note Preset patterns (0-13) ALWAYS derive timing from pattern name + tempo
    ///       Mathematical patterns (14-19) use baseTimeMs_ (from Note Value + tempo)
    void applyTimingPattern(TimingPattern pattern, size_t tapCount) noexcept {
        // Start with baseTimeMs_ which is calculated from noteValue + tempo in process()
        // for mathematical patterns. Preset patterns override this with tempo-derived timing.
        float patternBaseTime = baseTimeMs_;

        // Preset patterns ALWAYS use tempo-derived timing (that's their purpose)
        // Only mathematical patterns (GoldenRatio and above) use baseTimeMs_
        if (bpm_ > 0.0f) {
            const float quarterNoteMs = 60000.0f / bpm_;

            switch (pattern) {
                // Basic note values - each defines its own timing
                case TimingPattern::WholeNote:
                    patternBaseTime = quarterNoteMs * 4.0f;
                    break;
                case TimingPattern::HalfNote:
                    patternBaseTime = quarterNoteMs * 2.0f;
                    break;
                case TimingPattern::QuarterNote:
                    patternBaseTime = quarterNoteMs;
                    break;
                case TimingPattern::EighthNote:
                    patternBaseTime = quarterNoteMs * 0.5f;
                    break;
                case TimingPattern::SixteenthNote:
                    patternBaseTime = quarterNoteMs * 0.25f;
                    break;
                case TimingPattern::ThirtySecondNote:
                    patternBaseTime = quarterNoteMs * 0.125f;
                    break;

                // Dotted variants - note value × 1.5
                case TimingPattern::DottedHalf:
                    patternBaseTime = quarterNoteMs * 2.0f * 1.5f;  // 3 quarters
                    break;
                case TimingPattern::DottedQuarter:
                    patternBaseTime = quarterNoteMs * 1.5f;
                    break;
                case TimingPattern::DottedEighth:
                    patternBaseTime = quarterNoteMs * 0.5f * 1.5f;  // 0.75 quarter
                    break;
                case TimingPattern::DottedSixteenth:
                    patternBaseTime = quarterNoteMs * 0.25f * 1.5f;
                    break;

                // Triplet variants - note value × (2/3)
                case TimingPattern::TripletHalf:
                    patternBaseTime = quarterNoteMs * 2.0f * (2.0f / 3.0f);
                    break;
                case TimingPattern::TripletQuarter:
                    patternBaseTime = quarterNoteMs * (2.0f / 3.0f);
                    break;
                case TimingPattern::TripletEighth:
                    patternBaseTime = quarterNoteMs * 0.5f * (2.0f / 3.0f);
                    break;
                case TimingPattern::TripletSixteenth:
                    patternBaseTime = quarterNoteMs * 0.25f * (2.0f / 3.0f);
                    break;

                // Mathematical patterns always use baseTimeMs_
                default:
                    break;
            }
        }

        // Clamp to valid range
        patternBaseTime = std::clamp(patternBaseTime, kMinDelayMs, maxDelayMs_);

        // Apply pattern with calculated base time
        switch (pattern) {
            // Rhythmic patterns use even spacing
            case TimingPattern::WholeNote:
            case TimingPattern::HalfNote:
            case TimingPattern::QuarterNote:
            case TimingPattern::EighthNote:
            case TimingPattern::SixteenthNote:
            case TimingPattern::ThirtySecondNote:
            // Dotted patterns use even spacing (base time already includes dotted multiplier)
            case TimingPattern::DottedHalf:
            case TimingPattern::DottedQuarter:
            case TimingPattern::DottedEighth:
            case TimingPattern::DottedSixteenth:
            // Triplet patterns use even spacing (base time already includes triplet multiplier)
            case TimingPattern::TripletHalf:
            case TimingPattern::TripletQuarter:
            case TimingPattern::TripletEighth:
            case TimingPattern::TripletSixteenth:
                tapManager_.loadPatternWithBaseTime(TapPattern::QuarterNote, tapCount, patternBaseTime);
                break;

            // Mathematical patterns use baseTimeMs_
            case TimingPattern::GoldenRatio:
                tapManager_.loadPatternWithBaseTime(TapPattern::GoldenRatio, tapCount, baseTimeMs_);
                break;
            case TimingPattern::Fibonacci:
                tapManager_.loadPatternWithBaseTime(TapPattern::Fibonacci, tapCount, baseTimeMs_);
                break;

            // Layer 4 extension patterns (manually apply with baseTimeMs_)
            case TimingPattern::Exponential:
                applyExponentialPattern(tapCount);
                break;
            case TimingPattern::PrimeNumbers:
                applyPrimeNumbersPattern(tapCount);
                break;
            case TimingPattern::LinearSpread:
                applyLinearSpreadPattern(tapCount);
                break;

            case TimingPattern::Custom:
                applyCustomTimingPattern();
                break;

            default:
                break;
        }
    }

    /// @brief Apply exponential pattern (1×, 2×, 4×, 8×... base time)
    void applyExponentialPattern(size_t tapCount) noexcept {
        for (size_t i = 0; i < tapCount; ++i) {
            float multiplier = std::pow(2.0f, static_cast<float>(i));
            float timeMs = std::min(baseTimeMs_ * multiplier, maxDelayMs_);
            tapManager_.setTapEnabled(i, true);
            tapManager_.setTapTimeMs(i, timeMs);
            tapManager_.setTapLevelDb(i, -3.0f * static_cast<float>(i));
        }
        // Disable remaining taps
        for (size_t i = tapCount; i < kMaxTaps; ++i) {
            tapManager_.setTapEnabled(i, false);
        }
    }

    /// @brief Apply prime numbers pattern (2×, 3×, 5×, 7×, 11×... base time)
    void applyPrimeNumbersPattern(size_t tapCount) noexcept {
        // Prime number multipliers (scaled by 0.25 to fit reasonable delay range)
        static constexpr std::array<float, 16> primeRatios = {
            0.5f, 0.75f, 1.25f, 1.75f, 2.75f, 3.25f, 4.25f, 4.75f,
            5.75f, 7.25f, 7.75f, 9.25f, 10.25f, 10.75f, 11.75f, 13.25f
        };
        for (size_t i = 0; i < tapCount; ++i) {
            float timeMs = std::min(baseTimeMs_ * primeRatios[i], maxDelayMs_);
            tapManager_.setTapEnabled(i, true);
            tapManager_.setTapTimeMs(i, timeMs);
            tapManager_.setTapLevelDb(i, -3.0f * static_cast<float>(i));
        }
        for (size_t i = tapCount; i < kMaxTaps; ++i) {
            tapManager_.setTapEnabled(i, false);
        }
    }

    /// @brief Apply linear spread pattern (equal spacing from min to max)
    void applyLinearSpreadPattern(size_t tapCount) noexcept {
        const float minTime = baseTimeMs_;
        const float maxTime = std::min(baseTimeMs_ * static_cast<float>(tapCount), maxDelayMs_);
        const float step = (maxTime - minTime) / static_cast<float>(tapCount - 1);

        for (size_t i = 0; i < tapCount; ++i) {
            float timeMs = minTime + step * static_cast<float>(i);
            tapManager_.setTapEnabled(i, true);
            tapManager_.setTapTimeMs(i, timeMs);
            tapManager_.setTapLevelDb(i, -3.0f * static_cast<float>(i));
        }
        for (size_t i = tapCount; i < kMaxTaps; ++i) {
            tapManager_.setTapEnabled(i, false);
        }
    }

    /// @brief Apply custom timing pattern from stored ratios and levels
    void applyCustomTimingPattern() noexcept {
        const float span = customSpanMs();
        for (size_t i = 0; i < activeTapCount_; ++i) {
            // Apply time: ratio is 0-1 representing position in the Custom Length's span
            float timeMs = std::clamp(span * customTimeRatios_[i], kMinDelayMs, maxDelayMs_);
            tapManager_.setTapEnabled(i, true);
            tapManager_.setTapTimeMs(i, timeMs);

            // Apply level: convert 0-1 linear gain to dB
            // 0.0 = -infinity (use -96dB), 1.0 = 0dB
            float level = customLevels_[i];
            float levelDb = (level > 0.001f) ? gainToDb(level) : -96.0f;
            tapManager_.setTapLevelDb(i, std::clamp(levelDb, -96.0f, 6.0f));
        }
        for (size_t i = activeTapCount_; i < kMaxTaps; ++i) {
            tapManager_.setTapEnabled(i, false);
        }
    }

    /// @brief The Custom pattern's span in ms: 5000 in Free, the Length's beats at the last block's tempo otherwise
    [[nodiscard]] float customSpanMs() const noexcept {
        return customLengthSpanMs(customLength_, customTempoBPM_);
    }

    /// @brief Apply spatial pattern to taps
    void applySpatialPatternInternal(SpatialPattern pattern, size_t tapCount) noexcept {
        switch (pattern) {
            case SpatialPattern::Cascade:
                applyCascadePattern(tapCount);
                break;
            case SpatialPattern::Alternating:
                applyAlternatingPattern(tapCount);
                break;
            case SpatialPattern::Centered:
                applyCenteredPattern(tapCount);
                break;
            case SpatialPattern::WideningStereo:
                applyWideningStereoPattern(tapCount);
                break;
            case SpatialPattern::DecayingLevel:
                applyDecayingLevelPattern(tapCount);
                break;
            case SpatialPattern::FlatLevel:
                applyFlatLevelPattern(tapCount);
                break;
            case SpatialPattern::Custom:
            default:
                break;
        }
    }

    void applyCascadePattern(size_t tapCount) noexcept {
        // Pan sweeps from full left to full right
        for (size_t i = 0; i < tapCount; ++i) {
            float pan = -100.0f + 200.0f * static_cast<float>(i) / static_cast<float>(tapCount - 1);
            tapManager_.setTapPan(i, pan);
        }
    }

    void applyAlternatingPattern(size_t tapCount) noexcept {
        // Pan alternates L, R, L, R...
        for (size_t i = 0; i < tapCount; ++i) {
            float pan = (i % 2 == 0) ? -100.0f : 100.0f;
            tapManager_.setTapPan(i, pan);
        }
    }

    void applyCenteredPattern(size_t tapCount) noexcept {
        // All taps center pan
        for (size_t i = 0; i < tapCount; ++i) {
            tapManager_.setTapPan(i, 0.0f);
        }
    }

    void applyWideningStereoPattern(size_t tapCount) noexcept {
        // Pan spreads progressively wider from center
        for (size_t i = 0; i < tapCount; ++i) {
            float width = 100.0f * static_cast<float>(i) / static_cast<float>(tapCount - 1);
            float pan = (i % 2 == 0) ? -width : width;
            tapManager_.setTapPan(i, pan);
        }
    }

    void applyDecayingLevelPattern(size_t tapCount) noexcept {
        // Each tap -3dB from previous
        for (size_t i = 0; i < tapCount; ++i) {
            tapManager_.setTapLevelDb(i, -3.0f * static_cast<float>(i));
        }
    }

    void applyFlatLevelPattern(size_t tapCount) noexcept {
        // All taps equal level
        for (size_t i = 0; i < tapCount; ++i) {
            tapManager_.setTapLevelDb(i, 0.0f);
        }
    }

    /// @brief Calculate pattern times for morphing target
    /// @note Uses baseTimeMs_ as the fundamental unit
    void calculatePatternTimes(TimingPattern pattern, size_t tapCount, float* times) noexcept {
        // Calculate base time same as applyTimingPattern
        float patternBaseTime = baseTimeMs_;

        // Preset patterns ALWAYS use tempo-derived timing (same as applyTimingPattern)
        if (bpm_ > 0.0f) {
            const float quarterNoteMs = 60000.0f / bpm_;

            switch (pattern) {
                case TimingPattern::WholeNote:
                    patternBaseTime = quarterNoteMs * 4.0f;
                    break;
                case TimingPattern::HalfNote:
                    patternBaseTime = quarterNoteMs * 2.0f;
                    break;
                case TimingPattern::QuarterNote:
                    patternBaseTime = quarterNoteMs;
                    break;
                case TimingPattern::EighthNote:
                    patternBaseTime = quarterNoteMs * 0.5f;
                    break;
                case TimingPattern::SixteenthNote:
                    patternBaseTime = quarterNoteMs * 0.25f;
                    break;
                case TimingPattern::ThirtySecondNote:
                    patternBaseTime = quarterNoteMs * 0.125f;
                    break;
                case TimingPattern::DottedHalf:
                    patternBaseTime = quarterNoteMs * 2.0f * 1.5f;
                    break;
                case TimingPattern::DottedQuarter:
                    patternBaseTime = quarterNoteMs * 1.5f;
                    break;
                case TimingPattern::DottedEighth:
                    patternBaseTime = quarterNoteMs * 0.5f * 1.5f;
                    break;
                case TimingPattern::DottedSixteenth:
                    patternBaseTime = quarterNoteMs * 0.25f * 1.5f;
                    break;
                case TimingPattern::TripletHalf:
                    patternBaseTime = quarterNoteMs * 2.0f * (2.0f / 3.0f);
                    break;
                case TimingPattern::TripletQuarter:
                    patternBaseTime = quarterNoteMs * (2.0f / 3.0f);
                    break;
                case TimingPattern::TripletEighth:
                    patternBaseTime = quarterNoteMs * 0.5f * (2.0f / 3.0f);
                    break;
                case TimingPattern::TripletSixteenth:
                    patternBaseTime = quarterNoteMs * 0.25f * (2.0f / 3.0f);
                    break;
                default:
                    // Mathematical patterns use baseTimeMs_
                    break;
            }
        }

        patternBaseTime = std::clamp(patternBaseTime, kMinDelayMs, maxDelayMs_);

        for (size_t i = 0; i < tapCount; ++i) {
            const size_t n = i + 1;
            float timeMs = 0.0f;

            switch (pattern) {
                // All rhythmic patterns use even spacing with tempo-derived base time
                case TimingPattern::WholeNote:
                case TimingPattern::HalfNote:
                case TimingPattern::QuarterNote:
                case TimingPattern::EighthNote:
                case TimingPattern::SixteenthNote:
                case TimingPattern::ThirtySecondNote:
                case TimingPattern::DottedHalf:
                case TimingPattern::DottedQuarter:
                case TimingPattern::DottedEighth:
                case TimingPattern::DottedSixteenth:
                case TimingPattern::TripletHalf:
                case TimingPattern::TripletQuarter:
                case TimingPattern::TripletEighth:
                case TimingPattern::TripletSixteenth:
                    timeMs = static_cast<float>(n) * patternBaseTime;
                    break;

                // Mathematical patterns use baseTimeMs_
                case TimingPattern::GoldenRatio:
                    timeMs = (i == 0) ? baseTimeMs_ : times[i - 1] * kGoldenRatio;
                    break;
                case TimingPattern::Exponential:
                    timeMs = baseTimeMs_ * std::pow(2.0f, static_cast<float>(i));
                    break;

                // Custom glides to the custom shape, never toward 0 ms
                case TimingPattern::Custom:
                    timeMs = std::clamp(customSpanMs() * customTimeRatios_[i], kMinDelayMs, maxDelayMs_);
                    break;

                default:
                    timeMs = static_cast<float>(n) * baseTimeMs_;
                    break;
            }

            times[i] = std::min(timeMs, maxDelayMs_);
        }
    }

    /// @brief Update pattern morph progress
    void updateMorph(size_t numSamples) noexcept {
        for (size_t s = 0; s < numSamples; ++s) {
            const float previousProgress = morphSmoother_.getCurrentValue();
            float morphProgress = morphSmoother_.process();

            // Near the end of a long morph at a high rate the per-sample step shrinks to one float ulp of 1.0 or
            // less: it is then rounded by up to 2x (the morph ends early) and below half an ulp it stalls short of
            // 0.999 for good (176.4 / 192 kHz). From there the rest of the cell is advanced in closed form
            // (coefficient^n). At 44.1 and 48 kHz every step is at least two ulps, so this never runs there.
            constexpr float kOneUlpBelowOne = std::numeric_limits<float>::epsilon() * 0.5f;
            const bool stalled = morphProgress - previousProgress <= kOneUlpBelowOne && morphProgress < 0.999f;
            if (stalled) {
                morphSmoother_.advanceSamples(numSamples - s - 1);
                morphProgress = morphSmoother_.getCurrentValue();
            }

            // Check if morph is complete
            if (morphProgress >= 0.999f) {
                morphing_ = false;
                currentTimingPattern_ = targetTimingPattern_;
                // Snap to target times
                for (size_t i = 0; i < activeTapCount_; ++i) {
                    tapManager_.setTapTimeMs(i, morphTargetTimes_[i]);
                }
                return;
            }

            // Interpolate tap times
            for (size_t i = 0; i < activeTapCount_; ++i) {
                float time = morphStartTimes_[i] + morphProgress *
                            (morphTargetTimes_[i] - morphStartTimes_[i]);
                tapManager_.setTapTimeMs(i, time);
            }
            if (stalled) {
                return;  // the rest of the cell was advanced above
            }
        }
    }

    /// @brief Apply modulation from connected matrix
    void applyModulation() noexcept {
        if (!modMatrix_) return;

        modMatrix_->process(1); // Process for 1 sample to update modulation values

        // Apply modulation to per-tap parameters
        // Modulation destination IDs: time (0-15), level (16-31), pan (32-47), cutoff (48-63)
        for (size_t i = 0; i < activeTapCount_; ++i) {
            // Time modulation (±10% of base time)
            float timeMod = modMatrix_->getCurrentModulation(static_cast<uint8_t>(i));
            if (std::abs(timeMod) > 0.0f) {
                float baseTime = tapManager_.getTapTimeMs(i);
                float modTime = baseTime * (1.0f + timeMod * 0.1f);
                tapManager_.setTapTimeMs(i, std::clamp(modTime, kMinDelayMs, maxDelayMs_));
            }

            // Level modulation
            float levelMod = modMatrix_->getCurrentModulation(static_cast<uint8_t>(16 + i));
            if (std::abs(levelMod) > 0.0f) {
                float baseLevel = tapManager_.getTapLevelDb(i);
                tapManager_.setTapLevelDb(i, baseLevel + levelMod * 12.0f);
            }

            // Pan modulation
            float panMod = modMatrix_->getCurrentModulation(static_cast<uint8_t>(32 + i));
            if (std::abs(panMod) > 0.0f) {
                float basePan = tapManager_.getTapPan(i);
                tapManager_.setTapPan(i, std::clamp(basePan + panMod * 100.0f, -100.0f, 100.0f));
            }

            // Cutoff modulation (±2 octaves)
            float cutoffMod = modMatrix_->getCurrentModulation(static_cast<uint8_t>(48 + i));
            if (std::abs(cutoffMod) > 0.0f) {
                float baseCutoff = tapManager_.getTapFilterCutoff(i);
                float modCutoff = baseCutoff * std::pow(2.0f, cutoffMod * 2.0f);
                tapManager_.setTapFilterCutoff(i, modCutoff);  // setter clamps to [20, 20000] Hz
            }
        }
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
    TapManager tapManager_;
    FeedbackNetwork feedbackNetwork_;
    ModulationMatrix* modMatrix_ = nullptr;  // Not owned

    // Pattern state
    TimingPattern currentTimingPattern_ = TimingPattern::QuarterNote;
    TimingPattern targetTimingPattern_ = TimingPattern::QuarterNote;
    SpatialPattern currentSpatialPattern_ = SpatialPattern::Centered;
    size_t activeTapCount_ = 4;
    float baseTimeMs_ = kDefaultDelayMs;
    float bpm_ = 120.0f;

    // Note value state (for mathematical patterns)
    NoteValue noteValue_ = NoteValue::Eighth; ///< Base note value
    NoteModifier noteModifier_ = NoteModifier::None; ///< Note modifier

    // Custom pattern storage
    std::array<float, kMaxTaps> customTimeRatios_ = {};
    std::array<float, kMaxTaps> customLevels_ = {
        1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
        1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f
    };
    CustomLength customLength_ = CustomLength::Free;  ///< The owner pushes its Length parameter
    double customTempoBPM_ = 120.0;                   ///< Until the first block with ctx.tempoBPM > 0

    // Morphing state
    bool morphing_ = false;
    float morphTimeMs_ = 500.0f;
    std::array<float, kMaxTaps> morphStartTimes_ = {};
    std::array<float, kMaxTaps> morphTargetTimes_ = {};
    OnePoleSmoother morphSmoother_;
    ControlClock morphCell_;  ///< The reference cell the morph advances on (block-rate audit design 2.9)

    // Feedback parameters
    float feedbackAmount_ = 0.5f;
    float feedbackLPCutoff_ = kMaxAudioFreqHz;
    float feedbackHPCutoff_ = 20.0f;
    OnePoleSmoother feedbackSendSmoother_;  ///< The level the tap sum enters the feedback comb at

    // Output parameters
    float dryWetMix_ = 50.0f;
    OnePoleSmoother dryWetSmoother_;

    // Dry signal buffer
    static constexpr size_t kMaxDryBufferSize = 8192;
    std::array<float, kMaxDryBufferSize> dryBufferL_ = {};
    std::array<float, kMaxDryBufferSize> dryBufferR_ = {};
    std::array<float, kMaxDryBufferSize> feedbackBufferL_ = {};  ///< The send into the feedback comb
    std::array<float, kMaxDryBufferSize> feedbackBufferR_ = {};
};

} // namespace Krate::DSP

