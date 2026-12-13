// ==============================================================================
// Layer 3: System Component - CharacterProcessor
// ==============================================================================
// Applies analog character/coloration to audio signal with multiple modes:
// - Tape: Saturation, wow/flutter, hiss, high-frequency rolloff
// - BBD: Bandwidth limiting, clock noise, soft saturation
// - DigitalVintage: Bit depth and sample rate reduction
// - Clean: Unity gain passthrough
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in process)
// - Principle III: Modern C++ (C++20, RAII)
// - Principle IX: Layer 3 (composes Layer 0-2 components)
// - Principle X: DSP Constraints (crossfade transitions, parameter smoothing)
// - Principle XII: Test-First Development
//
// Reference: specs/021-character-processor/spec.md
// ==============================================================================

#pragma once

#include <krate/dsp/primitives/lfo.h>
#include <krate/dsp/primitives/smoother.h>
#include <krate/dsp/primitives/biquad.h>
#include <krate/dsp/primitives/bit_crusher.h>
#include <krate/dsp/primitives/sample_rate_reducer.h>
#include <krate/dsp/primitives/oversampler.h>
#include <krate/dsp/primitives/streaming_resampler.h>
#include <krate/dsp/processors/saturation_processor.h>
#include <krate/dsp/processors/noise_generator.h>
#include <krate/dsp/processors/multimode_filter.h>
#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/crossfade_utils.h>
#include <krate/dsp/core/control_clock.h>
#include <krate/dsp/core/rate_reference.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <array>
#include <vector>


namespace Krate::DSP {

// =============================================================================
// CharacterMode Enumeration
// =============================================================================

/// @brief Character mode selection
///
/// Each mode provides distinct analog character:
/// - Clean: Transparent passthrough (bypass)
/// - Tape: Warm saturation, wow/flutter, hiss, HF rolloff
/// - BBD: Bucket-brigade delay character with bandwidth limiting
/// - DigitalVintage: Lo-fi bit reduction and sample rate reduction
enum class CharacterMode : uint8_t {
    Clean = 0,        ///< Unity gain passthrough
    Tape = 1,         ///< Tape machine emulation
    BBD = 2,          ///< Bucket-brigade device emulation
    DigitalVintage = 3 ///< Early digital/sampler character
};

// =============================================================================
// CharacterProcessor Class
// =============================================================================

/// @brief Layer 3 System Component - Analog character processor
///
/// Composes Layer 1-2 DSP components to provide four distinct character modes.
/// Features 50ms equal-power crossfade between modes for click-free transitions.
///
/// @par Constitution Compliance
/// - Principle II: Real-Time Safety (noexcept, no allocations in process)
/// - Principle III: Modern C++ (C++20, RAII)
/// - Principle IX: Layer 3 (composes Layer 0-2 components)
/// - Principle X: DSP Constraints (crossfade, smoothing)
///
/// @par Usage
/// @code
/// CharacterProcessor character;
/// character.prepare(44100.0, 512);
/// character.setMode(CharacterMode::Tape);
/// character.setTapeSaturation(0.5f);
///
/// // In process callback
/// character.process(buffer, numSamples);
/// @endcode
class CharacterProcessor {
public:
    // =========================================================================
    // Constants
    // =========================================================================

    static constexpr float kCrossfadeTimeMs = 50.0f;     ///< Mode crossfade time
    static constexpr float kSmoothingTimeMs = 20.0f;     ///< Parameter smoothing time
    static constexpr float kDefaultTapeSaturation = 0.3f;
    static constexpr float kDefaultTapeHissLevel = -60.0f;
    static constexpr float kDefaultTapeRolloff = 12000.0f;
    static constexpr float kDefaultWowRate = 0.5f;
    static constexpr float kDefaultWowDepth = 0.0f;
    static constexpr float kDefaultFlutterRate = 5.0f;
    static constexpr float kDefaultFlutterDepth = 0.0f;
    static constexpr float kDefaultBBDBandwidth = 10000.0f;
    static constexpr float kDefaultBBDSaturation = 0.2f;
    static constexpr float kDefaultBBDClockNoise = -70.0f;
    static constexpr float kDefaultDigitalBitDepth = 16.0f;
    static constexpr float kDefaultDigitalSampleRateReduction = 1.0f;
    static constexpr float kDefaultDigitalDither = 0.5f;
    static constexpr std::uint32_t kTapeHissRightSeed = 0x2545F491u;  ///< right channel hiss RNG seed
    static constexpr std::uint32_t kTapeHissLeftSeed = 0x9E3779B9u;   ///< left channel hiss RNG seed
    /// BBD clock noise RNG seed, ONE for both channels: the clock noise stays identical in L and R
    static constexpr std::uint32_t kBbdClockNoiseSeed = 0x6A09E667u;
    static constexpr size_t kTapeDriveGridSamples = 512;  ///< samples per tape drive smoother step
    /// Digital Vintage away from 44.1 kHz (T9.42): the input's first sample lands within this many 44.1 kHz
    /// samples of the 44.1 kHz grid; at most kDigitalZeros.size() - 1 zeros are fed in to get there
    static constexpr double kDigitalGridTolerance = 0.02;
    static constexpr std::array<float, 64> kDigitalZeros{};
    static constexpr float kDigitalAntiAliasQ = 0.707f;  ///< Butterworth Q of the anti-alias low-pass
    /// The tape saturation smoother took two steps per 512-sample cell before the drive cell existed (one on the left
    /// pass, one on the right). Its one step per cell is configured with the time divided by this, which squares the
    /// coefficient and so keeps the glide pace of the 44.1 kHz / 512 render.
    static constexpr int kTapeDriveStepsPerCellBefore = 2;

    // =========================================================================
    // Lifecycle
    // =========================================================================

    /// @brief Default constructor
    CharacterProcessor() noexcept = default;

    /// @brief Prepare for processing
    /// @param sampleRate Audio sample rate in Hz
    /// @param maxBlockSize Maximum samples per process call
    void prepare(double sampleRate, size_t maxBlockSize) noexcept {
        sampleRate_ = sampleRate;
        maxBlockSize_ = maxBlockSize;

        // Calculate crossfade increment (samples to reach 1.0)
        crossfadeSamples_ = static_cast<size_t>(sampleRate_ * kCrossfadeTimeMs / 1000.0);
        crossfadeSamples_ = std::max<size_t>(crossfadeSamples_, 1);
        crossfadeIncrement_ = 1.0f / static_cast<float>(crossfadeSamples_);

        // Prepare sub-components
        // Tape mode components - saturation runs at 2x sample rate for anti-aliasing
        for (size_t ch = 0; ch < 2; ++ch) {
            tapeOversampler_[ch].prepare(sampleRate, maxBlockSize,
                                         OversamplingQuality::Economy, OversamplingMode::ZeroLatency);
            tapeSaturation_[ch].prepare(sampleRate * 2.0, maxBlockSize * 2);  // 2x oversampled rate
            tapeSaturation_[ch].setType(SaturationType::Tape);
            tapeSaturation_[ch].setMix(1.0f);
        }

        // The noise generators are prepared by restoreConstructionSettings() below.
        // Set floor to 0dB so tape hiss is constant (not signal-dependent)
        // Real tape hiss is present even during silence
        tapeHiss_.setTapeHissParams(0.0f, 0.0f);
        // Seeded, so reset() restores one hiss sequence whatever was rendered before (BR-159)
        tapeHiss_.setSeed(kTapeHissLeftSeed);
        tapeHissR_.setTapeHissParams(0.0f, 0.0f);
        // Its own sequence, so the channels' hiss stays uncorrelated
        tapeHissR_.setSeed(kTapeHissRightSeed);

        for (auto& rolloff : tapeRolloff_) {
            rolloff.prepare(sampleRate, maxBlockSize);
            rolloff.setType(FilterType::Lowpass);
            rolloff.setResonance(0.707f);
        }

        wowLfo_.prepare(sampleRate);
        wowLfo_.setWaveform(Waveform::Sine);

        flutterLfo_.prepare(sampleRate);
        flutterLfo_.setWaveform(Waveform::Sine);

        // BBD mode components (separate L/R for proper stereo processing)
        bbdSaturationL_.prepare(sampleRate, maxBlockSize);
        bbdSaturationL_.setType(SaturationType::Tape);
        bbdSaturationL_.setMix(1.0f);
        bbdSaturationR_.prepare(sampleRate, maxBlockSize);
        bbdSaturationR_.setType(SaturationType::Tape);
        bbdSaturationR_.setMix(1.0f);

        bbdBandwidthL_.prepare(sampleRate, maxBlockSize);
        bbdBandwidthL_.setType(FilterType::Lowpass);
        bbdBandwidthL_.setResonance(0.707f);
        bbdBandwidthL_.setSlope(FilterSlope::Slope24dB); // Steeper rolloff
        bbdBandwidthR_.prepare(sampleRate, maxBlockSize);
        bbdBandwidthR_.setType(FilterType::Lowpass);
        bbdBandwidthR_.setResonance(0.707f);
        bbdBandwidthR_.setSlope(FilterSlope::Slope24dB); // Steeper rolloff

        // Seeded, so reset() restores one clock noise sequence whatever was rendered before (BR-159); the same
        // seed on both channels keeps the clock noise identical in L and R, as it was
        bbdClockNoise_.setSeed(kBbdClockNoiseSeed);
        bbdClockNoiseR_.setSeed(kBbdClockNoiseSeed);

        // Digital vintage runs at 44.1 kHz at every other host rate, between a down / up StreamingResampler
        // pair in its low-latency mode (block-rate audit T9.42, shared-design 2.24 policy 3; about 0.8 ms
        // round trip at every host rate, T9.64), with the anti-alias low-pass: its reducer's hold images fold back
        // around 22.05 kHz, the era's designed aliasing, so they fold where they do at 44.1 kHz. At 44.1 kHz
        // the reducer and the crusher run at the host rate, as before.
        digitalAtHostRate_ = (sampleRate == kVoicingReferenceRateHz);
        const double digitalRate = digitalAtHostRate_ ? sampleRate : kVoicingReferenceRateHz;
        digitalPrimeSamples_ = 0;
        digitalWarmupSamples_ = 0;
        if (!digitalAtHostRate_) {
            for (size_t ch = 0; ch < 2; ++ch) {
                digitalDown_[ch].prepare(sampleRate, kVoicingReferenceRateHz, maxBlockSize,
                                         StreamingResampler::Latency::Low);
            }
            const size_t referenceBlock = digitalDown_[0].maxOutputSamples(maxBlockSize);
            digitalReference_.assign(referenceBlock, 0.0f);
            for (size_t ch = 0; ch < 2; ++ch) {
                digitalUp_[ch].prepare(kVoicingReferenceRateHz, sampleRate, referenceBlock,
                                       StreamingResampler::Latency::Low);
                // One chunk's outputs plus what earlier chunks produced ahead
                digitalFifo_[ch].assign(digitalUp_[ch].maxOutputSamples(referenceBlock) + maxBlockSize, 0.0f);
            }
            // The 44.1 kHz samples land on the 44.1 kHz render's grid: reset() feeds the down resampler the fewest
            // zeros that put the input's first sample within kDigitalGridTolerance of a 44.1 kHz sample (and drops
            // as many outputs, so the latency stays the round trip's), and the reducer and crusher start their
            // clocks on that sample, as they do on the first sample at 44.1 kHz
            const double ratio = sampleRate / kVoicingReferenceRateHz;
            const double downAtReference = digitalDown_[0].latencySamples();
            for (size_t p = 0; p < kDigitalZeros.size(); ++p) {
                const double at = downAtReference + static_cast<double>(p) / ratio;
                if (std::abs(at - std::round(at)) <= kDigitalGridTolerance) {
                    digitalPrimeSamples_ = p;
                    break;
                }
            }
            digitalWarmupSamples_ = static_cast<size_t>(
                std::llround(downAtReference + static_cast<double>(digitalPrimeSamples_) / ratio));
        }

        // Digital vintage components (separate L/R for proper stereo)
        bitCrusherL_.prepare(digitalRate);
        bitCrusherR_.prepare(digitalRate);
        // Use different RNG seed for right channel so dither is uncorrelated between channels
        bitCrusherR_.setSeed(0x87654321u);
        digitalRate_ = digitalRate;
        configureDigitalAntiAlias();

        // The reduction factor runs against the 44.1 kHz voicing reference (BR-011, BR-163): the identity
        // here, since the reducer runs at 44.1 kHz at every host rate
        sampleRateReducerL_.setReferenceRate(kVoicingReferenceRateHz);
        sampleRateReducerR_.setReferenceRate(kVoicingReferenceRateHz);
        sampleRateReducerL_.prepare(digitalRate);
        sampleRateReducerR_.prepare(digitalRate);

        // Parameter smoothers. Both saturation smoothers step once per drive cell, a cell of
        // kTapeDriveGridSamples at 44.1 kHz defined in time (block-rate audit T2.15, design 2.8), so
        // their coefficients are the 44.1 kHz ones and the glide lasts the same seconds at every rate.
        tapeSaturationSmoother_.configure(kSmoothingTimeMs / static_cast<float>(kTapeDriveStepsPerCellBefore),
                                          static_cast<float>(kVoicingReferenceRateHz));
        bbdSaturationSmoother_.configure(kSmoothingTimeMs, static_cast<float>(kVoicingReferenceRateHz));
        driveCell_.prepare(ControlClock::referenceTime(kTapeDriveGridSamples, sampleRate));

        // Every value a setter writes, from its construction value (block-rate design 2.20)
        restoreConstructionSettings();

        // Allocate work buffers
        workBufferL_.resize(maxBlockSize);
        workBufferR_.resize(maxBlockSize);
        previousModeBufferL_.resize(maxBlockSize);
        previousModeBufferR_.resize(maxBlockSize);
        tapeModulation_.resize(maxBlockSize);
        noiseBuffer_.resize(maxBlockSize);
        noiseBufferR_.resize(maxBlockSize);

        reset();
    }

    /// @brief Return every member a setter writes (the mode, the tape, BBD and digital settings) to its
    /// construction value, as prepare() leaves it: an owner that calls this on a used processor and then applies
    /// its parameters renders what a fresh one renders (block-rate design 2.20, T6.21). No allocation, so an
    /// owner may call it from its own reset(). reset() keeps the values the setters wrote: BBDDelay and
    /// DigitalDelay set theirs once and reset on activation. Call after prepare(), then reset() to land the
    /// mode and the saturation gain smoothers.
    void restoreConstructionSettings() noexcept {
        currentMode_ = CharacterMode::Clean;
        previousMode_ = CharacterMode::Clean;
        crossfadePosition_ = 1.0f;

        // Prepared again (allocation-free): their level smoothers start from 0 and fade the noise in, as on a
        // fresh processor; their reset() leaves the smoothers where the last render left them. The seeds and
        // the tape hiss floor that prepare() set stay latched.
        tapeHiss_.prepare(static_cast<float>(sampleRate_), maxBlockSize_);
        tapeHissR_.prepare(static_cast<float>(sampleRate_), maxBlockSize_);
        // Right channel clock noise: an independent smoother for balanced stereo
        bbdClockNoise_.prepare(static_cast<float>(sampleRate_), maxBlockSize_);
        bbdClockNoiseR_.prepare(static_cast<float>(sampleRate_), maxBlockSize_);

        tapeHiss_.setNoiseEnabled(NoiseType::TapeHiss, true);
        tapeHiss_.setNoiseLevel(NoiseType::TapeHiss, kDefaultTapeHissLevel);
        tapeHissR_.setNoiseEnabled(NoiseType::TapeHiss, true);
        tapeHissR_.setNoiseLevel(NoiseType::TapeHiss, kDefaultTapeHissLevel);
        for (auto& rolloff : tapeRolloff_) {
            rolloff.setCutoff(kDefaultTapeRolloff);
        }
        wowLfo_.setFrequency(kDefaultWowRate);
        flutterLfo_.setFrequency(kDefaultFlutterRate);
        wowDepth_ = kDefaultWowDepth;
        flutterDepth_ = kDefaultFlutterDepth;

        bbdBandwidthL_.setCutoff(kDefaultBBDBandwidth);
        bbdBandwidthR_.setCutoff(kDefaultBBDBandwidth);
        bbdClockNoise_.setNoiseEnabled(NoiseType::RadioStatic, true); // High-frequency noise
        bbdClockNoise_.setNoiseLevel(NoiseType::RadioStatic, kDefaultBBDClockNoise);
        bbdClockNoiseR_.setNoiseEnabled(NoiseType::RadioStatic, true);
        bbdClockNoiseR_.setNoiseLevel(NoiseType::RadioStatic, kDefaultBBDClockNoise);

        bitCrusherL_.setBitDepth(kDefaultDigitalBitDepth);
        bitCrusherL_.setDither(kDefaultDigitalDither);
        bitCrusherR_.setBitDepth(kDefaultDigitalBitDepth);
        bitCrusherR_.setDither(kDefaultDigitalDither);
        sampleRateReducerL_.setReductionFactor(kDefaultDigitalSampleRateReduction);
        sampleRateReducerR_.setReductionFactor(kDefaultDigitalSampleRateReduction);

        tapeSaturationSmoother_.setTarget(kDefaultTapeSaturation);
        tapeSaturationSmoother_.snapTo(kDefaultTapeSaturation);
        bbdSaturationSmoother_.setTarget(kDefaultBBDSaturation);
        bbdSaturationSmoother_.snapTo(kDefaultBBDSaturation);
        tapeDriveCellValue_ = kDefaultTapeSaturation;
        bbdSatCellValue_ = kDefaultBBDSaturation;
        // The drive the snapped amount gives, before reset() lands the saturation gain smoothers on it, so a
        // fresh object starts from the same drive as a reset one
        for (size_t ch = 0; ch < 2; ++ch) {
            updateTapeDrive(ch, kDefaultTapeSaturation);
        }
    }

    /// @brief Reset internal state
    void reset() noexcept {
        crossfadePosition_ = 1.0f; // Not crossfading
        previousMode_ = currentMode_;

        for (size_t ch = 0; ch < 2; ++ch) {
            tapeSaturation_[ch].reset();
            tapeOversampler_[ch].reset();
            tapeRolloff_[ch].reset();
        }
        tapeHiss_.reset();
        tapeHissR_.reset();
        driveCell_.reset();
        driveCellStart_ = false;
        wowLfo_.reset();
        flutterLfo_.reset();

        bbdSaturationL_.reset();
        bbdSaturationR_.reset();
        bbdBandwidthL_.reset();
        bbdBandwidthR_.reset();
        bbdClockNoise_.reset();
        bbdClockNoiseR_.reset();

        bitCrusherL_.reset();
        bitCrusherR_.reset();
        sampleRateReducerL_.reset();
        sampleRateReducerR_.reset();
        for (size_t ch = 0; ch < 2; ++ch) {
            digitalAntiAlias_[ch].reset();
            digitalDown_[ch].reset();
            digitalUp_[ch].reset();
            std::fill(digitalFifo_[ch].begin(), digitalFifo_[ch].end(), 0.0f);
            digitalFifoCount_[ch] = 0;
            digitalWarmup_[ch] = digitalWarmupSamples_;
            digitalDrop_[ch] = 0;
            if (!digitalAtHostRate_ && digitalPrimeSamples_ > 0) {
                // The grid-aligning zeros (see prepare()), taken through the island; their outputs are dropped
                digitalDrop_[ch] = digitalPrimeSamples_;
                for (size_t done = 0; done < digitalPrimeSamples_;) {
                    const size_t piece = std::min(digitalPrimeSamples_ - done, maxBlockSize_);
                    runDigitalIsland(ch, kDigitalZeros.data(), piece);
                    done += piece;
                }
            }
        }

        std::fill(workBufferL_.begin(), workBufferL_.end(), 0.0f);
        std::fill(workBufferR_.begin(), workBufferR_.end(), 0.0f);
        std::fill(previousModeBufferL_.begin(), previousModeBufferL_.end(), 0.0f);
        std::fill(previousModeBufferR_.begin(), previousModeBufferR_.end(), 0.0f);
        std::fill(noiseBuffer_.begin(), noiseBuffer_.end(), 0.0f);
        std::fill(noiseBufferR_.begin(), noiseBufferR_.end(), 0.0f);
    }

    // =========================================================================
    // Processing
    // =========================================================================

    /// @brief Process mono audio in-place
    /// @param buffer Audio buffer (modified in-place)
    /// @param numSamples Number of samples to process
    void process(float* buffer, size_t numSamples) noexcept {
        if (numSamples == 0) return;

        // Process in chunks of maxBlockSize_ for safety, cut at the drive cell's ticks
        size_t offset = 0;
        while (offset < numSamples) {
            const size_t chunkSize = nextChunkSize(numSamples - offset);
            stepDriveCell();
            processChunk(buffer + offset, chunkSize);
            driveCell_.advance(chunkSize);
            offset += chunkSize;
        }
    }

private:
    /// @brief The next chunk: at most maxBlockSize_, ending at the next drive cell tick at the latest
    [[nodiscard]] size_t nextChunkSize(size_t remaining) const noexcept {
        const size_t toTick = driveCell_.atTick() ? driveCell_.interval() : driveCell_.samplesToNextTick();
        return std::min({remaining, maxBlockSize_, toTick});
    }

    /// @brief At a chunk that starts on a drive cell tick, step each saturation smoother ONCE for the
    ///        cell; every channel pass (and both mode passes of a crossfade) reads the stored cell values
    void stepDriveCell() noexcept {
        driveCellStart_ = driveCell_.atTick();
        if (driveCellStart_) {
            tapeDriveCellValue_ = tapeSaturationSmoother_.process();
            bbdSatCellValue_ = bbdSaturationSmoother_.process();
        }
    }

    /// @brief Process a single chunk (must be <= maxBlockSize_)
    void processChunk(float* buffer, size_t numSamples) noexcept {
        // Handle NaN inputs
        for (size_t i = 0; i < numSamples; ++i) {
            if (!detail::isFinite(buffer[i])) {
                buffer[i] = 0.0f;
            }
        }

        // At 44.1 kHz the Digital Vintage anti-alias low-pass filters the whole input, both halves of a mode
        // crossfade included, as DigitalDelay's own filter did ahead of this processor; elsewhere it runs inside
        // the 44.1 kHz island (runDigitalIsland)
        if (digitalAtHostRate_) {
            applyDigitalAntiAlias(isRightChannel_ ? 1 : 0, buffer, numSamples);
        }

        // If crossfading, process both modes and blend
        if (isCrossfading()) {
            // Copy input for previous mode processing
            std::copy(buffer, buffer + numSamples, previousModeBufferL_.data());

            // Process current mode
            processMode(buffer, numSamples, currentMode_);

            // Process previous mode
            processMode(previousModeBufferL_.data(), numSamples, previousMode_);

            // Crossfade between modes (equal power) using Layer 0 utility
            for (size_t i = 0; i < numSamples; ++i) {
                float fadeOut;
                float fadeIn;
                equalPowerGains(crossfadePosition_, fadeOut, fadeIn);

                buffer[i] = previousModeBufferL_[i] * fadeOut + buffer[i] * fadeIn;

                crossfadePosition_ += crossfadeIncrement_;
                if (crossfadePosition_ >= 1.0f) {
                    crossfadePosition_ = 1.0f;
                    break;
                }
            }
        } else {
            processMode(buffer, numSamples, currentMode_);
        }
    }

public:

    /// @brief Process stereo audio in-place
    /// @param left Left channel buffer (modified in-place)
    /// @param right Right channel buffer (modified in-place)
    /// @param numSamples Number of samples per channel
    void processStereo(float* left, float* right, size_t numSamples) noexcept {
        // Chunk by chunk, left then right, so both channels see the same chunk of every shared clock: the mode
        // crossfade position is rewound for the right pass, the tape wow / flutter is advanced on the left pass and
        // reused on the right, and the saturation smoothers step once per drive cell before the left pass (chunks
        // are cut at the cell's ticks). The noise generators stay independent per channel.
        size_t offset = 0;
        while (offset < numSamples) {
            const size_t chunkSize = nextChunkSize(numSamples - offset);
            stepDriveCell();
            const float crossfadeStart = crossfadePosition_;
            isRightChannel_ = false;
            processChunk(left + offset, chunkSize);
            const float crossfadeEnd = crossfadePosition_;
            crossfadePosition_ = crossfadeStart;
            isRightChannel_ = true;
            processChunk(right + offset, chunkSize);
            crossfadePosition_ = crossfadeEnd;
            driveCell_.advance(chunkSize);
            offset += chunkSize;
        }
        isRightChannel_ = false;  // Reset to default
    }

    // =========================================================================
    // Mode Selection
    // =========================================================================

    /// @brief Set the character mode
    /// @param mode New mode to switch to
    void setMode(CharacterMode mode) noexcept {
        if (mode != currentMode_) {
            previousMode_ = currentMode_;
            currentMode_ = mode;
            crossfadePosition_ = 0.0f; // Start crossfade
        }
    }

    /// @brief Get current mode
    [[nodiscard]] CharacterMode getMode() const noexcept {
        return currentMode_;
    }

    /// @brief Check if currently crossfading between modes
    [[nodiscard]] bool isCrossfading() const noexcept {
        return crossfadePosition_ < 1.0f;
    }

    /// @brief Get sample rate
    [[nodiscard]] double getSampleRate() const noexcept {
        return sampleRate_;
    }

    // =========================================================================
    // Tape Mode Parameters
    // =========================================================================

    /// @brief Set tape saturation amount [0, 1]
    void setTapeSaturation(float amount) noexcept {
        amount = std::clamp(amount, 0.0f, 1.0f);
        tapeSaturationSmoother_.setTarget(amount);
    }

    /// @brief Set tape hiss level in dB
    void setTapeHissLevel(float levelDb) noexcept {
        tapeHiss_.setNoiseLevel(NoiseType::TapeHiss, levelDb);
        tapeHissR_.setNoiseLevel(NoiseType::TapeHiss, levelDb);
    }

    /// @brief Turn the tape hiss on or off (both channels). prepare() turns it on.
    void setTapeHissEnabled(bool enabled) noexcept {
        tapeHiss_.setNoiseEnabled(NoiseType::TapeHiss, enabled);
        tapeHissR_.setNoiseEnabled(NoiseType::TapeHiss, enabled);
    }

    /// @brief Set tape high-frequency rolloff frequency
    void setTapeRolloffFreq(float freqHz) noexcept {
        for (auto& rolloff : tapeRolloff_) {
            rolloff.setCutoff(freqHz);
        }
    }

    /// @brief Set wow modulation rate (Hz)
    void setTapeWowRate(float rateHz) noexcept {
        wowLfo_.setFrequency(rateHz);
    }

    /// @brief Set wow modulation depth [0, 1]
    void setTapeWowDepth(float depth) noexcept {
        wowDepth_ = std::clamp(depth, 0.0f, 1.0f);
    }

    /// @brief Set flutter modulation rate (Hz)
    void setTapeFlutterRate(float rateHz) noexcept {
        flutterLfo_.setFrequency(rateHz);
    }

    /// @brief Set flutter modulation depth [0, 1]
    void setTapeFlutterDepth(float depth) noexcept {
        flutterDepth_ = std::clamp(depth, 0.0f, 1.0f);
    }

    // =========================================================================
    // BBD Mode Parameters
    // =========================================================================

    /// @brief Set BBD bandwidth limit (Hz)
    void setBBDBandwidth(float freqHz) noexcept {
        bbdBandwidthL_.setCutoff(freqHz);
        bbdBandwidthR_.setCutoff(freqHz);
    }

    /// @brief Set BBD saturation amount [0, 1]
    void setBBDSaturation(float amount) noexcept {
        amount = std::clamp(amount, 0.0f, 1.0f);
        bbdSaturationSmoother_.setTarget(amount);
    }

    /// @brief Set BBD clock noise level in dB
    void setBBDClockNoiseLevel(float levelDb) noexcept {
        bbdClockNoise_.setNoiseLevel(NoiseType::RadioStatic, levelDb);
        bbdClockNoiseR_.setNoiseLevel(NoiseType::RadioStatic, levelDb);
    }

    /// @brief Samples before the BBD bandwidth filters' next coefficient tick, 0 at a tick (the left and right
    ///        filters are prepared and fed identically, so their grids agree). A caller that sets the bandwidth
    ///        at these ticks gets a bandwidth that does not depend on its call lengths (block-rate audit T2.24).
    [[nodiscard]] std::size_t samplesToNextBBDBandwidthTick() const noexcept {
        return bbdBandwidthL_.samplesToNextCoefficientTick();
    }

    /// @brief The interval of the BBD bandwidth filters' coefficient grid, in samples
    [[nodiscard]] std::size_t bbdBandwidthTickInterval() const noexcept {
        return bbdBandwidthL_.coefficientTickInterval();
    }

    // =========================================================================
    // Digital Vintage Mode Parameters
    // =========================================================================

    /// @brief Set bit depth [4, 16]
    void setDigitalBitDepth(float bits) noexcept {
        bitCrusherL_.setBitDepth(bits);
        bitCrusherR_.setBitDepth(bits);
    }

    /// @brief Set sample rate reduction factor [1, 8]
    void setDigitalSampleRateReduction(float factor) noexcept {
        sampleRateReducerL_.setReductionFactor(factor);
        sampleRateReducerR_.setReductionFactor(factor);
    }

    /// @brief Set dither amount [0, 1]
    void setDigitalDitherAmount(float amount) noexcept {
        bitCrusherL_.setDither(amount);
        bitCrusherR_.setDither(amount);
    }

    /// @brief Digital Vintage's anti-alias low-pass (an emulated ADC's Nyquist filter, Q 0.707) ahead of the
    ///        reducer, at the reducer's 44.1 kHz rate at every host rate (T9.42); @p cutoffHz 0 (the default) is off.
    ///        At 44.1 kHz it filters the whole input while on, whatever the mode (its owner turns it off with
    ///        Digital Vintage); elsewhere only Digital Vintage's 44.1 kHz island
    void setDigitalAntiAliasCutoff(float cutoffHz) noexcept {
        if (cutoffHz > 0.0f && cutoffHz != digitalAntiAliasHz_) {
            digitalAntiAliasHz_ = cutoffHz;
            configureDigitalAntiAlias();
        }
        digitalAntiAliasOn_ = cutoffHz > 0.0f;
    }

    /// @brief Host samples by which Digital Vintage's output lags its input: the 44.1 kHz resampling round
    /// trip away from 44.1 kHz (generally fractional, about 0.8 ms), 0 at 44.1 kHz. The other modes add none.
    [[nodiscard]] double getDigitalVintageLatencySamples() const noexcept {
        if (digitalAtHostRate_) return 0.0;
        return digitalDown_[0].latencySamples() * sampleRate_ / kVoicingReferenceRateHz +
               digitalUp_[0].latencySamples();
    }

private:
    // =========================================================================
    // Private Methods
    // =========================================================================

    /// @brief Process audio through a specific mode
    void processMode(float* buffer, size_t numSamples, CharacterMode mode) noexcept {
        switch (mode) {
            case CharacterMode::Clean:
                processClean(buffer, numSamples);
                break;
            case CharacterMode::Tape:
                processTape(buffer, numSamples);
                break;
            case CharacterMode::BBD:
                processBBD(buffer, numSamples);
                break;
            case CharacterMode::DigitalVintage:
                processDigitalVintage(buffer, numSamples);
                break;
        }
    }

    /// @brief Process Clean mode (passthrough)
    static void processClean(const float* buffer, size_t numSamples) noexcept {
        // Unity gain passthrough - no processing
        (void)buffer;
        (void)numSamples;
    }

    /// @brief Set channel @p ch's tape saturation drive and makeup gain from a
    ///        saturation amount [0, 1]
    void updateTapeDrive(size_t ch, float satAmount) noexcept {
        // Map saturation amount [0, 1] to drive for THD range ~0.1% to ~5%
        //
        // Empirically calibrated drive range (iteratively tuned):
        // - At 0% saturation: -17dB drive → THD ~0.1%
        // - At 100% saturation: +24dB drive → THD ~5%
        //
        // THD measured at 0.5 amplitude test signal through tanh saturation.
        // Note: THD growth slows at high drive due to tanh compression and
        // the saturation processor's DC blocker attenuating harmonics.
        const float driveDb = -17.0f + satAmount * 41.0f;  // -17dB to +24dB (41dB span)
        tapeSaturation_[ch].setInputGain(driveDb);

        // Apply makeup gain to maintain roughly unity output level
        // At low saturation: need full compensation for attenuation
        // At high saturation: tanh compresses heavily, need less makeup
        float makeupDb = -driveDb * (1.0f - satAmount * 0.75f);
        makeupDb = std::clamp(makeupDb, -10.0f, 18.0f);
        tapeSaturation_[ch].setOutputGain(makeupDb);
    }

    /// @brief Process Tape mode
    void processTape(float* buffer, size_t numSamples) noexcept {
        // One tape transport moves both channels: the wow / flutter curve is computed on the left pass and reused on
        // the right (processStereo runs left then right per chunk); the saturation amount is the drive cell's
        const size_t ch = isRightChannel_ ? 1 : 0;
        if (!isRightChannel_) {
            for (size_t i = 0; i < numSamples; ++i) {
                const float wow = wowLfo_.process() * wowDepth_ * 0.02f;          // Max 2% variation
                const float flutter = flutterLfo_.process() * flutterDepth_ * 0.01f;  // Max 1% variation
                tapeModulation_[i] = 1.0f + wow + flutter;
            }
        }
        // Apply wow/flutter modulation to amplitude (simplified)
        for (size_t i = 0; i < numSamples; ++i) {
            buffer[i] *= tapeModulation_[i];
        }

        // The saturation drive takes the drive cell's value at the start of each
        // cell (chunks never cross a cell tick), the same value on both
        // channels: stepped per channel pass, its glide depended on the
        // caller's buffer size and gave L and R different drive (BR-156).
        if (driveCellStart_) {
            updateTapeDrive(ch, tapeDriveCellValue_);
        }

        // Apply saturation with 2x oversampling for anti-aliasing
        // The oversampler upsamples, calls the callback at 2x rate, then downsamples
        tapeOversampler_[ch].process(buffer, numSamples, [this, ch](float* upsampled, size_t n) {
            tapeSaturation_[ch].process(upsampled, n);
        });

        // Apply high-frequency rolloff
        tapeRolloff_[ch].process(buffer, numSamples);

        // Generate and add hiss, one generator per channel: a shared one
        // gave each channel alternate stretches of one sequence, cut where
        // the caller's buffers ended (R-150).
        NoiseGenerator& hiss = isRightChannel_ ? tapeHissR_ : tapeHiss_;
        hiss.process(noiseBuffer_.data(), numSamples);
        for (size_t i = 0; i < numSamples; ++i) {
            buffer[i] += noiseBuffer_[i];
        }
    }

    /// @brief Process BBD mode
    void processBBD(float* buffer, size_t numSamples) noexcept {
        // The saturation amount steps once per drive cell, not per call (BR-122), and L and R read the same value
        const float satAmount = bbdSatCellValue_;
        float driveDb = satAmount * 12.0f; // 0-12dB drive (softer than tape)

        // Use separate L/R instances for proper stereo (each has independent state)
        if (isRightChannel_) {
            // Apply bandwidth limiting first
            bbdBandwidthR_.process(buffer, numSamples);

            // Apply soft saturation
            bbdSaturationR_.setInputGain(driveDb);
            bbdSaturationR_.process(buffer, numSamples);

            // Add clock noise
            bbdClockNoiseR_.process(noiseBufferR_.data(), numSamples);
            for (size_t i = 0; i < numSamples; ++i) {
                buffer[i] += noiseBufferR_[i];
            }
        } else {
            // Apply bandwidth limiting first
            bbdBandwidthL_.process(buffer, numSamples);

            // Apply soft saturation
            bbdSaturationL_.setInputGain(driveDb);
            bbdSaturationL_.process(buffer, numSamples);

            // Add clock noise
            bbdClockNoise_.process(noiseBuffer_.data(), numSamples);
            for (size_t i = 0; i < numSamples; ++i) {
                buffer[i] += noiseBuffer_[i];
            }
        }
    }

    /// @brief Process Digital Vintage mode
    void processDigitalVintage(float* buffer, size_t numSamples) noexcept {
        // Use separate L/R instances for proper stereo (each has independent state)
        const size_t ch = isRightChannel_ ? 1 : 0;
        if (digitalAtHostRate_) {
            // Apply sample rate reduction first (creates aliasing), then bit crushing
            (isRightChannel_ ? sampleRateReducerR_ : sampleRateReducerL_).process(buffer, numSamples);
            (isRightChannel_ ? bitCrusherR_ : bitCrusherL_).process(buffer, numSamples);
            return;
        }
        // Down to 44.1 kHz, reduce and crush there, back up; the outputs come from the FIFO, which always
        // holds at least as many samples as have gone in (latency: getDigitalVintageLatencySamples())
        runDigitalIsland(ch, buffer, numSamples);
        std::vector<float>& fifo = digitalFifo_[ch];
        size_t& count = digitalFifoCount_[ch];
        const size_t take = std::min(numSamples, count);
        std::copy_n(fifo.begin(), take, buffer);
        std::fill(buffer + take, buffer + numSamples, 0.0f);
        std::copy(fifo.begin() + static_cast<std::ptrdiff_t>(take), fifo.begin() + static_cast<std::ptrdiff_t>(count),
                  fifo.begin());
        count -= take;
    }

    /// @brief @p numSamples host-rate samples of channel @p ch down to 44.1 kHz, through the anti-alias low-pass,
    ///        the reducer and the crusher (from the first sample on the 44.1 kHz grid on) and back up into the
    ///        channel's FIFO, less the outputs of the grid-aligning zeros reset() fed in
    void runDigitalIsland(size_t ch, const float* in, size_t numSamples) noexcept {
        const size_t atReference =
            digitalDown_[ch].process(in, numSamples, digitalReference_.data(), digitalReference_.size());
        const size_t warm = std::min(digitalWarmup_[ch], atReference);
        std::fill_n(digitalReference_.begin(), warm, 0.0f);
        digitalWarmup_[ch] -= warm;
        applyDigitalAntiAlias(ch, digitalReference_.data() + warm, atReference - warm);
        (ch == 1 ? sampleRateReducerR_ : sampleRateReducerL_).process(digitalReference_.data() + warm, atReference - warm);
        (ch == 1 ? bitCrusherR_ : bitCrusherL_).process(digitalReference_.data() + warm, atReference - warm);
        std::vector<float>& fifo = digitalFifo_[ch];
        size_t& count = digitalFifoCount_[ch];
        count += digitalUp_[ch].process(digitalReference_.data(), atReference, fifo.data() + count, fifo.size() - count);
        const size_t drop = std::min(digitalDrop_[ch], count);
        if (drop > 0) {
            std::copy(fifo.begin() + static_cast<std::ptrdiff_t>(drop), fifo.begin() + static_cast<std::ptrdiff_t>(count),
                      fifo.begin());
            count -= drop;
            digitalDrop_[ch] -= drop;
        }
    }

    /// @brief Channel @p ch's anti-alias low-pass over @p numSamples at the reducer's rate, when it is on
    void applyDigitalAntiAlias(size_t ch, float* buffer, size_t numSamples) noexcept {
        if (!digitalAntiAliasOn_) return;
        for (size_t i = 0; i < numSamples; ++i) {
            buffer[i] = digitalAntiAlias_[ch].process(buffer[i]);
        }
    }

    /// @brief Both channels' anti-alias low-passes at digitalAntiAliasHz_ and the reducer's rate (once both are set)
    void configureDigitalAntiAlias() noexcept {
        if (digitalAntiAliasHz_ <= 0.0f || digitalRate_ <= 0.0) return;
        for (auto& filter : digitalAntiAlias_) {
            filter.configure(FilterType::Lowpass, digitalAntiAliasHz_, kDigitalAntiAliasQ, 0.0f,
                             static_cast<float>(digitalRate_));
        }
    }

    // =========================================================================
    // Private Data
    // =========================================================================

    // Configuration
    double sampleRate_ = 44100.0;
    size_t maxBlockSize_ = 512;

    // Mode state
    CharacterMode currentMode_ = CharacterMode::Clean;
    CharacterMode previousMode_ = CharacterMode::Clean;

    // Crossfade state
    float crossfadePosition_ = 1.0f; // 1.0 = not crossfading
    float crossfadeIncrement_ = 0.0f;
    size_t crossfadeSamples_ = 2205; // 50ms at 44.1kHz

    // Tape mode components ([0] left, [1] right: independent filter and oversampler state per channel)
    std::array<SaturationProcessor, 2> tapeSaturation_;
    std::array<Oversampler<2, 1>, 2> tapeOversampler_;  ///< 2x oversamplers for tape saturation anti-aliasing
    NoiseGenerator tapeHiss_;   ///< Left channel hiss
    NoiseGenerator tapeHissR_;  ///< Right channel hiss (own seed)
    std::array<MultimodeFilter, 2> tapeRolloff_;
    std::vector<float> tapeModulation_;  ///< wow / flutter gain per frame, computed on the left pass
    LFO wowLfo_;
    LFO flutterLfo_;
    float wowDepth_ = kDefaultWowDepth;
    float flutterDepth_ = kDefaultFlutterDepth;

    // BBD mode components (separate L/R for independent state)
    SaturationProcessor bbdSaturationL_;
    SaturationProcessor bbdSaturationR_;
    MultimodeFilter bbdBandwidthL_;
    MultimodeFilter bbdBandwidthR_;
    NoiseGenerator bbdClockNoise_;      ///< Left channel clock noise
    NoiseGenerator bbdClockNoiseR_;     ///< Right channel clock noise (independent smoother)

    // Digital vintage components (separate L/R for independent state)
    BitCrusher bitCrusherL_;
    BitCrusher bitCrusherR_;
    SampleRateReducer sampleRateReducerL_;
    SampleRateReducer sampleRateReducerR_;
    // Away from 44.1 kHz: host rate -> 44.1 kHz -> reducer, crusher -> host rate, per channel (T9.42)
    bool digitalAtHostRate_ = true;
    std::array<StreamingResampler, 2> digitalDown_;
    std::array<StreamingResampler, 2> digitalUp_;
    std::vector<float> digitalReference_;          ///< one chunk at 44.1 kHz (the channels take turns)
    std::array<std::vector<float>, 2> digitalFifo_;  ///< per channel, host-rate outputs produced ahead
    std::array<size_t, 2> digitalFifoCount_{};
    size_t digitalPrimeSamples_ = 0;   ///< zeros reset() feeds in to land on the 44.1 kHz grid
    size_t digitalWarmupSamples_ = 0;  ///< 44.1 kHz samples before the input's first sample
    std::array<size_t, 2> digitalWarmup_{};  ///< per channel, 44.1 kHz samples left before the reducer's clock starts
    std::array<size_t, 2> digitalDrop_{};    ///< per channel, priming outputs still to drop
    // Digital Vintage's anti-alias low-pass (setDigitalAntiAliasCutoff), per channel at the reducer's rate
    std::array<Biquad, 2> digitalAntiAlias_;
    double digitalRate_ = 0.0;  ///< the reducer's rate: 44.1 kHz at every host rate
    float digitalAntiAliasHz_ = 0.0f;
    bool digitalAntiAliasOn_ = false;

    // Parameter smoothers
    OnePoleSmoother tapeSaturationSmoother_;
    OnePoleSmoother bbdSaturationSmoother_;

    // Drive cell: one saturation smoother step per cell of kTapeDriveGridSamples at 44.1 kHz (defined in time),
    // on an absolute grid that survives every call; serves Tape and BBD
    ControlClock driveCell_;
    float tapeDriveCellValue_ = kDefaultTapeSaturation;  ///< tape saturation amount of the current cell
    float bbdSatCellValue_ = kDefaultBBDSaturation;      ///< BBD saturation amount of the current cell
    bool driveCellStart_ = false;                        ///< the current chunk starts on a cell tick

    // Work buffers
    std::vector<float> workBufferL_;
    std::vector<float> workBufferR_;
    std::vector<float> previousModeBufferL_;
    std::vector<float> previousModeBufferR_;
    std::vector<float> noiseBuffer_;
    std::vector<float> noiseBufferR_;    ///< Right channel noise buffer

    // Channel tracking for stereo processing
    bool isRightChannel_ = false;        ///< Used to select correct noise generator
};

} // namespace Krate::DSP

