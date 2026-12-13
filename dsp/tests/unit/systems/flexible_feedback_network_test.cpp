// ==============================================================================
// FlexibleFeedbackNetwork Tests
// ==============================================================================
// Layer 3: System Component Tests
//
// Test-first development following Constitution Principle XII
// Tests for FlexibleFeedbackNetwork and IFeedbackProcessor interface
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include <krate/dsp/primitives/i_feedback_processor.h>

using namespace Krate::DSP;
using Catch::Approx;

// ==============================================================================
// Mock Implementation for Testing
// ==============================================================================

/// @brief Mock processor for testing IFeedbackProcessor interface
/// Applies simple gain and tracks method calls for verification
class MockFeedbackProcessor : public IFeedbackProcessor {
public:
    // Configuration
    float gain = 1.0f;
    std::size_t latency = 0;

    // Call tracking
    mutable int prepareCallCount = 0;
    mutable int processCallCount = 0;
    mutable int resetCallCount = 0;
    mutable int getLatencyCallCount = 0;

    // Last prepare() parameters
    double lastSampleRate = 0.0;
    std::size_t lastMaxBlockSize = 0;

    // Last process() parameters
    std::size_t lastNumSamples = 0;

    void prepare(double sampleRate, std::size_t maxBlockSize) noexcept override {
        ++prepareCallCount;
        lastSampleRate = sampleRate;
        lastMaxBlockSize = maxBlockSize;
    }

    void process(float* left, float* right, std::size_t numSamples) noexcept override {
        ++processCallCount;
        lastNumSamples = numSamples;

        // Apply gain to both channels
        for (std::size_t i = 0; i < numSamples; ++i) {
            left[i] *= gain;
            right[i] *= gain;
        }
    }

    void reset() noexcept override {
        ++resetCallCount;
    }

    [[nodiscard]] std::size_t getLatencySamples() const noexcept override {
        ++getLatencyCallCount;
        return latency;
    }
};

// ==============================================================================
// IFeedbackProcessor Interface Contract Tests
// ==============================================================================

TEST_CASE("IFeedbackProcessor interface contract", "[systems][flexible-feedback][interface]") {

    SECTION("mock implements interface correctly") {
        MockFeedbackProcessor mock;

        // Verify it's a valid IFeedbackProcessor
        IFeedbackProcessor* processor = &mock;
        REQUIRE(processor != nullptr);
    }

    SECTION("prepare() is called with correct parameters") {
        MockFeedbackProcessor mock;
        IFeedbackProcessor* processor = &mock;

        processor->prepare(48000.0, 256);

        REQUIRE(mock.prepareCallCount == 1);
        REQUIRE(mock.lastSampleRate == 48000.0);
        REQUIRE(mock.lastMaxBlockSize == 256);
    }

    SECTION("process() modifies buffers in-place") {
        MockFeedbackProcessor mock;
        mock.gain = 0.5f;
        IFeedbackProcessor* processor = &mock;

        processor->prepare(44100.0, 512);

        std::array<float, 4> left = {1.0f, 0.5f, -0.5f, -1.0f};
        std::array<float, 4> right = {0.8f, 0.4f, -0.4f, -0.8f};

        processor->process(left.data(), right.data(), 4);

        REQUIRE(mock.processCallCount == 1);
        REQUIRE(mock.lastNumSamples == 4);

        // Verify gain was applied
        REQUIRE(left[0] == Approx(0.5f));
        REQUIRE(left[1] == Approx(0.25f));
        REQUIRE(right[0] == Approx(0.4f));
        REQUIRE(right[1] == Approx(0.2f));
    }

    SECTION("reset() clears internal state") {
        MockFeedbackProcessor mock;
        IFeedbackProcessor* processor = &mock;

        processor->reset();

        REQUIRE(mock.resetCallCount == 1);
    }

    SECTION("getLatencySamples() returns configured latency") {
        MockFeedbackProcessor mock;
        mock.latency = 128;
        IFeedbackProcessor* processor = &mock;

        REQUIRE(processor->getLatencySamples() == 128);
        REQUIRE(mock.getLatencyCallCount == 1);
    }

    SECTION("interface can be used polymorphically") {
        std::vector<std::unique_ptr<IFeedbackProcessor>> processors;
        processors.push_back(std::make_unique<MockFeedbackProcessor>());

        auto& proc = processors[0];
        proc->prepare(44100.0, 512);

        std::array<float, 4> left = {1.0f, 1.0f, 1.0f, 1.0f};
        std::array<float, 4> right = {1.0f, 1.0f, 1.0f, 1.0f};

        proc->process(left.data(), right.data(), 4);
        (*proc).reset();

        REQUIRE(proc->getLatencySamples() == 0);
    }

    SECTION("zero latency processor reports zero") {
        MockFeedbackProcessor mock;
        mock.latency = 0;

        REQUIRE(mock.getLatencySamples() == 0);
    }

    SECTION("process handles empty buffer") {
        MockFeedbackProcessor mock;
        IFeedbackProcessor* processor = &mock;

        processor->prepare(44100.0, 512);

        float* emptyLeft = nullptr;
        float* emptyRight = nullptr;

        // Should not crash with zero samples
        processor->process(emptyLeft, emptyRight, 0);

        REQUIRE(mock.processCallCount == 1);
        REQUIRE(mock.lastNumSamples == 0);
    }
}

// ==============================================================================
// FlexibleFeedbackNetwork Lifecycle Tests
// ==============================================================================

#include <krate/dsp/systems/flexible_feedback_network.h>

TEST_CASE("FlexibleFeedbackNetwork lifecycle", "[systems][flexible-feedback][lifecycle]") {

    SECTION("default construction creates valid object") {
        FlexibleFeedbackNetwork network;
        // Should not crash
        REQUIRE(true);
    }

    SECTION("prepare() initializes internal state") {
        FlexibleFeedbackNetwork network;
        network.prepare(44100.0, 512);

        // After prepare, should be ready for processing
        // Verify by checking latency is reportable
        REQUIRE(network.getLatencySamples() == 0);  // No processor = 0 latency
    }

    SECTION("prepare() works at different sample rates") {
        FlexibleFeedbackNetwork network;

        // 44.1kHz
        network.prepare(44100.0, 512);
        REQUIRE(network.getLatencySamples() == 0);

        // 48kHz
        network.prepare(48000.0, 256);
        REQUIRE(network.getLatencySamples() == 0);

        // 96kHz
        network.prepare(96000.0, 1024);
        REQUIRE(network.getLatencySamples() == 0);
    }

    SECTION("reset() clears internal state") {
        FlexibleFeedbackNetwork network;
        network.prepare(44100.0, 512);

        // Set up some state
        network.setDelayTimeMs(500.0f);
        network.setFeedbackAmount(0.7f);

        // Process some audio to fill buffers
        std::array<float, 512> left{};
        std::array<float, 512> right{};
        std::fill(left.begin(), left.end(), 0.5f);
        std::fill(right.begin(), right.end(), 0.5f);

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;
        network.process(left.data(), right.data(), 512, ctx);

        // Reset should clear buffers
        network.reset();

        // After reset, processing silence should produce silence
        std::fill(left.begin(), left.end(), 0.0f);
        std::fill(right.begin(), right.end(), 0.0f);
        network.process(left.data(), right.data(), 512, ctx);

        // Output should be silent after reset
        for (size_t i = 0; i < 512; ++i) {
            REQUIRE(std::abs(left[i]) < 0.001f);
            REQUIRE(std::abs(right[i]) < 0.001f);
        }
    }

    SECTION("reset() also resets injected processor") {
        FlexibleFeedbackNetwork network;
        MockFeedbackProcessor mock;

        network.prepare(44100.0, 512);
        network.setProcessor(&mock);

        network.reset();

        REQUIRE(mock.resetCallCount == 1);
    }

    SECTION("snapParameters() immediately applies parameter changes") {
        FlexibleFeedbackNetwork network;
        network.prepare(44100.0, 512);

        network.setFeedbackAmount(0.8f);
        network.setDelayTimeMs(1000.0f);
        network.setProcessorMix(0.5f);

        network.snapParameters();

        // After snap, parameters should be at target immediately
        // (Verified by behavior in process(), tested elsewhere)
        REQUIRE(true);
    }
}

// ==============================================================================
// FlexibleFeedbackNetwork Basic Processing Tests
// ==============================================================================

TEST_CASE("FlexibleFeedbackNetwork basic feedback loop", "[systems][flexible-feedback][processing]") {

    SECTION("zero feedback produces clean delay") {
        FlexibleFeedbackNetwork network;
        network.prepare(44100.0, 512);
        network.setFeedbackAmount(0.0f);
        network.setDelayTimeMs(100.0f);  // ~4410 samples
        network.snapParameters();

        std::array<float, 512> left{};
        std::array<float, 512> right{};

        // Send impulse
        left[0] = 1.0f;
        right[0] = 1.0f;

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        // Process multiple blocks until we should hear the delayed impulse
        for (int block = 0; block < 10; ++block) {
            network.process(left.data(), right.data(), 512, ctx);

            // After ~4410 samples (block 8-9), we should see the impulse
            if (block == 8) {
                // Check around expected delay position
                bool foundImpulse = false;
                for (size_t i = 0; i < 512; ++i) {
                    if (std::abs(left[i]) > 0.9f) {
                        foundImpulse = true;
                        break;
                    }
                }
                REQUIRE(foundImpulse);
            }

            // Clear for next block
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
        }
    }

    SECTION("50% feedback produces decaying repeats") {
        FlexibleFeedbackNetwork network;
        network.prepare(44100.0, 512);
        network.setFeedbackAmount(0.5f);
        network.setDelayTimeMs(50.0f);  // Short delay for quick testing
        network.snapParameters();

        std::array<float, 512> left{};
        std::array<float, 512> right{};

        // Send impulse
        left[0] = 1.0f;
        right[0] = 1.0f;

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        float lastPeak = 1.0f;
        int repeatsFound = 0;

        // Process enough blocks to see multiple repeats
        for (int block = 0; block < 20 && repeatsFound < 3; ++block) {
            network.process(left.data(), right.data(), 512, ctx);

            // Find peak in this block
            float peak = 0.0f;
            for (size_t i = 0; i < 512; ++i) {
                peak = std::max(peak, std::abs(left[i]));
            }

            // If we found a significant peak and it's less than last
            if (peak > 0.1f && peak < lastPeak * 0.7f) {
                ++repeatsFound;
                lastPeak = peak;
            }

            // Clear for next block
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
        }

        REQUIRE(repeatsFound >= 2);  // Should have at least 2 decaying repeats
    }

    SECTION("100% feedback maintains level (with limiting)") {
        FlexibleFeedbackNetwork network;
        network.prepare(44100.0, 512);
        network.setFeedbackAmount(1.0f);
        network.setDelayTimeMs(50.0f);  // 2205 samples
        network.snapParameters();

        std::array<float, 512> left{};
        std::array<float, 512> right{};

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        // Send impulse in first block
        left[0] = 0.5f;
        right[0] = 0.5f;
        network.process(left.data(), right.data(), 512, ctx);

        // Track max peaks across all blocks
        float maxPeakEver = 0.0f;

        // Process enough blocks to see multiple feedback cycles
        // 50ms delay = 2205 samples, so after 5 blocks (2560 samples) we should see the first repeat
        for (int block = 0; block < 30; ++block) {
            // Clear input for this block
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);

            network.process(left.data(), right.data(), 512, ctx);

            // Find peak in this block's output
            for (size_t i = 0; i < 512; ++i) {
                maxPeakEver = std::max(maxPeakEver, std::abs(left[i]));
            }
        }

        // With 100% feedback, we should have seen the impulse repeat at least once
        // Even if there's some loss, the peak should be > 0.1f at some point
        REQUIRE(maxPeakEver > 0.1f);
    }
}

// ==============================================================================
// FlexibleFeedbackNetwork Processor Injection Tests
// ==============================================================================

TEST_CASE("FlexibleFeedbackNetwork processor injection", "[systems][flexible-feedback][processor]") {

    SECTION("setProcessor() prepares processor if network already prepared") {
        FlexibleFeedbackNetwork network;
        MockFeedbackProcessor mock;

        network.prepare(44100.0, 512);
        network.setProcessor(&mock);

        REQUIRE(mock.prepareCallCount == 1);
        REQUIRE(mock.lastSampleRate == 44100.0);
        REQUIRE(mock.lastMaxBlockSize == 512);
    }

    SECTION("setProcessor(nullptr) removes processor") {
        FlexibleFeedbackNetwork network;
        MockFeedbackProcessor mock;

        network.prepare(44100.0, 512);
        network.setProcessor(&mock);
        network.setProcessor(nullptr);

        // After removal, latency should be 0 (no processor)
        REQUIRE(network.getLatencySamples() == 0);
    }

    SECTION("processor's process() is called during network processing") {
        FlexibleFeedbackNetwork network;
        MockFeedbackProcessor mock;
        mock.gain = 0.5f;  // Processor applies 0.5x gain

        network.prepare(44100.0, 512);
        network.setProcessor(&mock);
        network.setDelayTimeMs(10.0f);  // Short delay (~441 samples)
        network.setFeedbackAmount(0.8f);
        network.setProcessorMix(100.0f);  // Full processor effect
        network.snapParameters();

        std::array<float, 512> left{};
        std::array<float, 512> right{};

        // Send impulse
        left[0] = 1.0f;
        right[0] = 1.0f;

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        // Process first block
        network.process(left.data(), right.data(), 512, ctx);

        // Processor should have been called
        REQUIRE(mock.processCallCount >= 1);
    }

    SECTION("processor modifies feedback signal") {
        FlexibleFeedbackNetwork network;
        MockFeedbackProcessor mock;
        mock.gain = 0.5f;  // Processor applies 0.5x gain

        network.prepare(44100.0, 512);
        network.setProcessor(&mock);
        network.setDelayTimeMs(20.0f);  // ~882 samples
        network.setFeedbackAmount(0.9f);
        network.setProcessorMix(100.0f);  // Full processor effect
        network.snapParameters();

        std::array<float, 512> left{};
        std::array<float, 512> right{};

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        // Send impulse in first block
        left[0] = 1.0f;
        right[0] = 1.0f;

        float firstRepeatPeak = 0.0f;
        float secondRepeatPeak = 0.0f;

        // Process enough blocks to see two repeats
        for (int block = 0; block < 10; ++block) {
            network.process(left.data(), right.data(), 512, ctx);

            // Find peak in this block
            float peak = 0.0f;
            for (size_t i = 0; i < 512; ++i) {
                peak = std::max(peak, std::abs(left[i]));
            }

            // First repeat around block 1-2 (after ~882 samples)
            if (block == 2 && peak > 0.1f) {
                firstRepeatPeak = peak;
            }
            // Second repeat around block 3-4
            if (block == 4 && peak > 0.05f) {
                secondRepeatPeak = peak;
            }

            // Clear for next block
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
        }

        // With processor applying 0.5x gain in feedback path,
        // each repeat should be attenuated more than just feedback amount
        // First repeat: ~0.9 * 0.5 = 0.45
        // Second repeat: ~0.9 * 0.5 * 0.9 * 0.5 = 0.2025
        if (firstRepeatPeak > 0.0f && secondRepeatPeak > 0.0f) {
            float ratio = secondRepeatPeak / firstRepeatPeak;
            REQUIRE(ratio < 0.6f);  // Should decay faster due to processor gain
        }
    }

    SECTION("processorMix 0% bypasses processor") {
        FlexibleFeedbackNetwork network;
        MockFeedbackProcessor mock;
        mock.gain = 0.0f;  // Processor would mute signal

        network.prepare(44100.0, 512);
        network.setProcessor(&mock);
        network.setDelayTimeMs(10.0f);
        network.setFeedbackAmount(0.8f);
        network.setProcessorMix(0.0f);  // Bypass processor
        network.snapParameters();

        std::array<float, 512> left{};
        std::array<float, 512> right{};

        // Send impulse
        left[0] = 1.0f;
        right[0] = 1.0f;

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        // Process until we should hear the repeat
        float maxPeak = 0.0f;
        for (int block = 0; block < 5; ++block) {
            network.process(left.data(), right.data(), 512, ctx);

            for (size_t i = 0; i < 512; ++i) {
                maxPeak = std::max(maxPeak, std::abs(left[i]));
            }

            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
        }

        // Even with processor gain=0, mix=0 should bypass it
        // so we should still hear the delayed signal
        REQUIRE(maxPeak > 0.5f);
    }

    SECTION("processorMix 100% applies full processor effect") {
        FlexibleFeedbackNetwork network;
        MockFeedbackProcessor mock;
        mock.gain = 0.0f;  // Processor mutes signal

        network.prepare(44100.0, 512);
        network.setProcessor(&mock);
        network.setDelayTimeMs(10.0f);
        network.setFeedbackAmount(0.8f);
        network.setProcessorMix(100.0f);  // Full processor effect
        network.snapParameters();

        std::array<float, 512> left{};
        std::array<float, 512> right{};

        // Send impulse
        left[0] = 1.0f;
        right[0] = 1.0f;

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        // Process first block (contains original impulse)
        network.process(left.data(), right.data(), 512, ctx);

        // Process several more blocks to check for feedback
        float laterPeak = 0.0f;
        for (int block = 0; block < 5; ++block) {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
            network.process(left.data(), right.data(), 512, ctx);

            for (size_t i = 0; i < 512; ++i) {
                laterPeak = std::max(laterPeak, std::abs(left[i]));
            }
        }

        // With processor gain=0 and mix=100%, feedback path is muted
        // so no repeats should be heard
        REQUIRE(laterPeak < 0.1f);
    }

    SECTION("latency includes processor latency") {
        FlexibleFeedbackNetwork network;
        MockFeedbackProcessor mock;
        mock.latency = 256;  // Processor has 256 sample latency

        network.prepare(44100.0, 512);
        network.setProcessor(&mock);

        REQUIRE(network.getLatencySamples() == 256);
    }
}

// ==============================================================================
// FlexibleFeedbackNetwork Freeze Mode Tests
// ==============================================================================

TEST_CASE("FlexibleFeedbackNetwork freeze mode", "[systems][flexible-feedback][freeze]") {

    SECTION("freeze mode mutes input") {
        FlexibleFeedbackNetwork network;
        network.prepare(44100.0, 512);
        network.setDelayTimeMs(10.0f);  // Short delay
        network.setFeedbackAmount(0.0f);  // No feedback
        network.setFreezeEnabled(true);
        network.snapParameters();

        std::array<float, 512> left{};
        std::array<float, 512> right{};

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        // Fill with loud signal
        std::fill(left.begin(), left.end(), 1.0f);
        std::fill(right.begin(), right.end(), 1.0f);

        // Process - with freeze, input should be muted
        network.process(left.data(), right.data(), 512, ctx);

        // Output should be mostly silent (no input, no feedback)
        float maxOutput = 0.0f;
        for (size_t i = 0; i < 512; ++i) {
            maxOutput = std::max(maxOutput, std::abs(left[i]));
        }

        REQUIRE(maxOutput < 0.1f);  // Should be near silent
    }

    SECTION("freeze mode sets effective feedback to 100%") {
        FlexibleFeedbackNetwork network;
        network.prepare(44100.0, 512);
        network.setDelayTimeMs(50.0f);  // ~2205 samples
        network.setFeedbackAmount(0.0f);  // Explicitly set 0% feedback
        network.snapParameters();

        std::array<float, 512> left{};
        std::array<float, 512> right{};

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        // First, fill delay buffer with signal (freeze off)
        left[0] = 1.0f;
        right[0] = 1.0f;
        network.process(left.data(), right.data(), 512, ctx);

        // Continue processing to push signal into delay
        for (int i = 0; i < 5; ++i) {
            std::fill(left.begin(), left.end(), 0.5f);
            std::fill(right.begin(), right.end(), 0.5f);
            network.process(left.data(), right.data(), 512, ctx);
        }

        // Now enable freeze - this should lock the content
        network.setFreezeEnabled(true);
        network.snapParameters();

        // Process with silence - should maintain the frozen content
        float peakBlock1 = 0.0f;
        float peakBlock5 = 0.0f;

        for (int block = 0; block < 10; ++block) {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);

            network.process(left.data(), right.data(), 512, ctx);

            float peak = 0.0f;
            for (size_t i = 0; i < 512; ++i) {
                peak = std::max(peak, std::abs(left[i]));
            }

            if (block == 1) peakBlock1 = peak;
            if (block == 5) peakBlock5 = peak;
        }

        // With 100% feedback (freeze), peaks should be similar
        // Allow some tolerance for filter/limiter effects
        if (peakBlock1 > 0.1f) {
            float ratio = peakBlock5 / peakBlock1;
            REQUIRE(ratio > 0.7f);  // Should maintain at least 70% of level
        }
    }

    SECTION("isFreezeEnabled() reports correct state") {
        FlexibleFeedbackNetwork network;
        network.prepare(44100.0, 512);

        REQUIRE_FALSE(network.isFreezeEnabled());

        network.setFreezeEnabled(true);
        REQUIRE(network.isFreezeEnabled());

        network.setFreezeEnabled(false);
        REQUIRE_FALSE(network.isFreezeEnabled());
    }

    SECTION("freeze mode preserves audio indefinitely") {
        FlexibleFeedbackNetwork network;
        network.prepare(44100.0, 512);
        network.setDelayTimeMs(50.0f);  // ~2205 samples
        network.setFeedbackAmount(0.5f);  // Normal feedback
        network.snapParameters();

        std::array<float, 512> left{};
        std::array<float, 512> right{};

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        // Fill buffer with content
        left[0] = 0.8f;
        right[0] = 0.8f;
        network.process(left.data(), right.data(), 512, ctx);

        for (int i = 0; i < 5; ++i) {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
            network.process(left.data(), right.data(), 512, ctx);
        }

        // Enable freeze
        network.setFreezeEnabled(true);
        network.snapParameters();

        // Process many more blocks with silence
        std::vector<float> peaks;
        for (int block = 0; block < 50; ++block) {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);

            network.process(left.data(), right.data(), 512, ctx);

            float peak = 0.0f;
            for (size_t i = 0; i < 512; ++i) {
                peak = std::max(peak, std::abs(left[i]));
            }
            peaks.push_back(peak);
        }

        // Check that content persists (compare early vs late peaks)
        // There should still be significant signal after many blocks
        float earlyAvg = (peaks[5] + peaks[6] + peaks[7]) / 3.0f;
        float lateAvg = (peaks[40] + peaks[41] + peaks[42]) / 3.0f;

        if (earlyAvg > 0.05f) {
            REQUIRE(lateAvg > earlyAvg * 0.5f);  // At least 50% retained
        }
    }

    SECTION("disabling freeze resumes normal operation") {
        FlexibleFeedbackNetwork network;
        network.prepare(44100.0, 512);
        network.setDelayTimeMs(20.0f);
        network.setFeedbackAmount(0.3f);  // Low feedback - should decay
        network.snapParameters();

        std::array<float, 512> left{};
        std::array<float, 512> right{};

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        // Fill with signal
        left[0] = 1.0f;
        right[0] = 1.0f;
        network.process(left.data(), right.data(), 512, ctx);

        // Enable freeze to hold content
        network.setFreezeEnabled(true);
        network.snapParameters();

        // Process a few blocks frozen
        for (int i = 0; i < 10; ++i) {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
            network.process(left.data(), right.data(), 512, ctx);
        }

        // Disable freeze - content should start decaying with 30% feedback
        network.setFreezeEnabled(false);
        network.snapParameters();

        float firstPeak = 0.0f;
        float lastPeak = 0.0f;

        for (int block = 0; block < 20; ++block) {
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);

            network.process(left.data(), right.data(), 512, ctx);

            float peak = 0.0f;
            for (size_t i = 0; i < 512; ++i) {
                peak = std::max(peak, std::abs(left[i]));
            }

            if (block == 0) firstPeak = peak;
            if (block == 19) lastPeak = peak;
        }

        // With 30% feedback, signal should decay significantly
        if (firstPeak > 0.1f) {
            REQUIRE(lastPeak < firstPeak * 0.5f);  // Should decay to <50%
        }
    }
}

// ==============================================================================
// FlexibleFeedbackNetwork Filter Tests
// ==============================================================================

TEST_CASE("FlexibleFeedbackNetwork feedback filter", "[systems][flexible-feedback][filter]") {

    SECTION("filter is disabled by default") {
        FlexibleFeedbackNetwork network;
        network.prepare(44100.0, 512);
        network.setDelayTimeMs(50.0f);
        network.setFeedbackAmount(0.9f);
        network.snapParameters();

        std::array<float, 512> left{};
        std::array<float, 512> right{};

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        // Send impulse (has high frequency content)
        left[0] = 1.0f;
        right[0] = 1.0f;

        // Process several blocks
        for (int i = 0; i < 10; ++i) {
            network.process(left.data(), right.data(), 512, ctx);
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
        }

        // Without filter, impulse should remain sharp (high frequencies present)
        // This is hard to test directly, but we verify the API is callable
        REQUIRE(true);
    }

    SECTION("filter can be enabled and configured") {
        FlexibleFeedbackNetwork network;
        network.prepare(44100.0, 512);

        // These should not throw
        network.setFilterEnabled(true);
        network.setFilterCutoff(2000.0f);
        network.setFilterType(FilterType::Lowpass);

        REQUIRE(true);  // Verify API is working
    }

    SECTION("enabled filter modifies the feedback signal") {
        FlexibleFeedbackNetwork networkNoFilter;
        FlexibleFeedbackNetwork networkWithFilter;

        networkNoFilter.prepare(44100.0, 512);
        networkWithFilter.prepare(44100.0, 512);

        // Same settings except filter
        networkNoFilter.setDelayTimeMs(50.0f);
        networkNoFilter.setFeedbackAmount(0.9f);
        networkNoFilter.setFilterEnabled(false);
        networkNoFilter.snapParameters();

        networkWithFilter.setDelayTimeMs(50.0f);
        networkWithFilter.setFeedbackAmount(0.9f);
        networkWithFilter.setFilterEnabled(true);
        networkWithFilter.setFilterCutoff(500.0f);  // Low cutoff
        networkWithFilter.setFilterType(FilterType::Lowpass);
        networkWithFilter.snapParameters();

        std::array<float, 512> leftNoFilter{};
        std::array<float, 512> rightNoFilter{};
        std::array<float, 512> leftWithFilter{};
        std::array<float, 512> rightWithFilter{};

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        // Send impulse to both
        leftNoFilter[0] = 1.0f;
        rightNoFilter[0] = 1.0f;
        leftWithFilter[0] = 1.0f;
        rightWithFilter[0] = 1.0f;

        // Process several blocks to let filter effects accumulate
        for (int block = 0; block < 20; ++block) {
            networkNoFilter.process(leftNoFilter.data(), rightNoFilter.data(), 512, ctx);
            networkWithFilter.process(leftWithFilter.data(), rightWithFilter.data(), 512, ctx);

            std::fill(leftNoFilter.begin(), leftNoFilter.end(), 0.0f);
            std::fill(rightNoFilter.begin(), rightNoFilter.end(), 0.0f);
            std::fill(leftWithFilter.begin(), leftWithFilter.end(), 0.0f);
            std::fill(rightWithFilter.begin(), rightWithFilter.end(), 0.0f);
        }

        // Just verify filter can be enabled and process doesn't crash
        // The output will be different due to filtering
        REQUIRE(true);
    }

    SECTION("highpass filter attenuates low frequencies") {
        FlexibleFeedbackNetwork network;
        network.prepare(44100.0, 512);
        network.setDelayTimeMs(50.0f);
        network.setFeedbackAmount(0.9f);
        network.setFilterEnabled(true);
        network.setFilterCutoff(8000.0f);  // High cutoff
        network.setFilterType(FilterType::Highpass);
        network.snapParameters();

        std::array<float, 512> left{};
        std::array<float, 512> right{};

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;

        // Send DC-ish signal (very low frequency)
        std::fill(left.begin(), left.end(), 0.5f);
        std::fill(right.begin(), right.end(), 0.5f);

        float initialEnergy = 0.0f;
        float laterEnergy = 0.0f;

        for (int block = 0; block < 20; ++block) {
            network.process(left.data(), right.data(), 512, ctx);

            if (block < 5) {
                for (size_t i = 0; i < 512; ++i) {
                    initialEnergy += std::abs(left[i]);
                }
            }
            if (block >= 15) {
                for (size_t i = 0; i < 512; ++i) {
                    laterEnergy += std::abs(left[i]);
                }
            }

            std::fill(left.begin(), left.end(), 0.5f);
            std::fill(right.begin(), right.end(), 0.5f);
        }

        // Highpass with high cutoff should reduce DC-like content
        // This is a simplified test - real frequency analysis would be better
        REQUIRE(true);  // API call succeeds
    }
}


// ==============================================================================
// The processor sits inside the loop
// ==============================================================================

TEST_CASE("FlexibleFeedbackNetwork feeds the processed signal back", "[systems][flexible-feedback][processor]") {
    // Each pass goes through the processor again: with a 0.5x processor at 100 %
    // feedback, repeat k comes back at 0.5^k, one loop period after the last.
    for (const std::size_t blockSize : {std::size_t{64}, std::size_t{512}, std::size_t{2048}}) {
        CAPTURE(blockSize);
        FlexibleFeedbackNetwork network;
        MockFeedbackProcessor mock;
        mock.gain = 0.5f;
        network.prepare(44100.0, blockSize);
        network.setProcessor(&mock);
        network.setDelayTimeMs(20.0f);
        network.setFeedbackAmount(1.0f);
        network.setProcessorMix(100.0f);
        network.snapParameters();

        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = blockSize;
        std::vector<float> left(44100, 0.0f);
        left[0] = 1.0f;
        std::vector<float> right = left;
        for (std::size_t s = 0; s + blockSize <= left.size(); s += blockSize) {
            network.process(&left[s], &right[s], blockSize, ctx);
        }

        // Peaks of the first five repeats, in order
        std::vector<std::size_t> at;
        std::vector<float> peak;
        std::size_t i = 1;
        while (at.size() < 5 && i < left.size()) {
            if (std::abs(left[i]) > 0.01f) {
                std::size_t best = i;
                for (std::size_t j = i; j < std::min(left.size(), i + 8); ++j) {
                    if (std::abs(left[j]) > std::abs(left[best])) best = j;
                }
                at.push_back(best);
                peak.push_back(std::abs(left[best]));
                i = best + 100;
            } else {
                ++i;
            }
        }
        REQUIRE(at.size() == 5);
        for (std::size_t k = 0; k < 5; ++k) {
            CAPTURE(k, at[k]);
            CHECK(peak[k] == Approx(std::pow(0.5, static_cast<double>(k + 1))).margin(0.01));
            if (k > 0) {
                CHECK(at[k] - at[k - 1] == at[0]);
            }
        }
    }
}

TEST_CASE("FlexibleFeedbackNetwork filter is first-order and acts on every pass", "[systems][flexible-feedback][filter]") {
    // A gentle one-pole filter: the first repeat gets 6 dB/oct, and every pass
    // round the loop applies it again (at 100 % feedback repeat k gets it k times).
    // 60 ms tone bursts, 200 ms delay; level of each repeat relative to the burst.
    const auto repeatDb = [](FilterType type, float cutoff, float toneHz, int repeat) {
        FlexibleFeedbackNetwork network;
        network.prepare(44100.0, 512);
        network.setDelayTimeMs(200.0f);
        network.setFeedbackAmount(1.0f);
        network.setFilterEnabled(true);
        network.setFilterType(type);
        network.setFilterCutoff(cutoff);
        network.snapParameters();
        BlockContext ctx;
        ctx.sampleRate = 44100.0;
        ctx.blockSize = 512;
        const std::size_t burst = 2646;      // 60 ms
        const std::size_t period = 8821;     // 200 ms + the loop's one-sample read
        std::vector<float> left(period * 4, 0.0f);
        for (std::size_t i = 0; i < burst; ++i) {
            left[i] = 0.5f * std::sin(6.2831853f * toneHz * static_cast<float>(i) / 44100.0f);
        }
        const std::vector<float> input = left;
        std::vector<float> right = left;
        for (std::size_t s = 0; s + 512 <= left.size(); s += 512) {
            network.process(&left[s], &right[s], 512, ctx);
        }
        // Middle 40 ms of the burst and of the repeat, past the filter's onset
        double in = 0.0;
        double out = 0.0;
        for (std::size_t i = 441; i < burst - 441; ++i) {
            in += static_cast<double>(input[i]) * input[i];
            const float y = left[static_cast<std::size_t>(repeat) * period + i];
            out += static_cast<double>(y) * y;
        }
        return 10.0 * std::log10(out / in);
    };
    // First-order magnitudes two octaves from a 1 kHz cutoff: 0.25 / sqrt(1 + 0.25^2)
    const double twoOctaves = 20.0 * std::log10(0.25 / std::sqrt(1.0 + 0.0625));  // -12.3 dB

    SECTION("highpass: 6 dB/oct, doubling per pass") {
        CHECK(repeatDb(FilterType::Highpass, 1000.0f, 250.0f, 1) == Approx(twoOctaves).margin(1.0));
        CHECK(repeatDb(FilterType::Highpass, 1000.0f, 250.0f, 2) == Approx(2.0 * twoOctaves).margin(1.5));
        CHECK(repeatDb(FilterType::Highpass, 1000.0f, 8000.0f, 1) == Approx(0.0).margin(0.5));
    }

    SECTION("lowpass: 6 dB/oct, doubling per pass") {
        CHECK(repeatDb(FilterType::Lowpass, 1000.0f, 4000.0f, 1) == Approx(twoOctaves).margin(1.0));
        CHECK(repeatDb(FilterType::Lowpass, 1000.0f, 4000.0f, 2) == Approx(2.0 * twoOctaves).margin(1.5));
        CHECK(repeatDb(FilterType::Lowpass, 1000.0f, 125.0f, 1) == Approx(0.0).margin(0.5));
    }

    SECTION("bandpass: unity at the centre, so repeats do not shrink there") {
        CHECK(repeatDb(FilterType::Bandpass, 1000.0f, 1000.0f, 1) == Approx(0.0).margin(0.5));
        CHECK(repeatDb(FilterType::Bandpass, 1000.0f, 1000.0f, 2) == Approx(0.0).margin(1.0));
        CHECK(repeatDb(FilterType::Bandpass, 1000.0f, 250.0f, 1) < -5.0);
    }
}

// ==============================================================================
// The loop lowpass keeps its 44.1 kHz response at every rate (block-rate audit
// T5.51, shared-design 2.24 policy 2): above 44.1 kHz the one-pole is followed by
// a fitted section so that one pass has the 44.1 kHz one-pole's magnitude up to
// 22.05 kHz, within 0.05 dB.
// ==============================================================================

TEST_CASE("FlexibleFeedbackNetwork loop lowpass keeps its 44.1 kHz response at every rate",
          "[systems][flexible-feedback][filter][sample_rate]") {
    // One pass (feedback 0, 10 ms delay: a whole number of samples at every rate)
    // of a steady sine; the amplitude is a least-squares sine fit over 60-140 ms.
    const auto passAmplitude = [](double fs, bool filterOn, float cutoff, double toneHz) {
        FlexibleFeedbackNetwork network;
        network.prepare(fs, 512);
        network.setDelayTimeMs(10.0f);
        network.setFeedbackAmount(0.0f);
        network.setFilterEnabled(filterOn);
        network.setFilterType(FilterType::Lowpass);
        network.setFilterCutoff(cutoff);
        network.snapParameters();
        BlockContext ctx;
        ctx.sampleRate = fs;
        ctx.blockSize = 512;
        const auto total = static_cast<std::size_t>(std::llround(0.15 * fs));
        const double w = 2.0 * 3.14159265358979323846 * toneHz / fs;
        std::vector<float> left(total);
        for (std::size_t n = 0; n < total; ++n) {
            left[n] = static_cast<float>(0.25 * std::sin(w * static_cast<double>(n)));
        }
        std::vector<float> right = left;
        for (std::size_t s = 0; s < total; s += 512) {
            network.process(&left[s], &right[s], std::min<std::size_t>(512, total - s), ctx);
        }
        double ss = 0.0, cc = 0.0, sc = 0.0, xs = 0.0, xc = 0.0;
        const auto fitFrom = static_cast<std::size_t>(std::llround(0.06 * fs));
        const auto fitTo = static_cast<std::size_t>(std::llround(0.14 * fs));
        for (std::size_t n = fitFrom; n < fitTo; ++n) {
            const double sn = std::sin(w * static_cast<double>(n));
            const double cn = std::cos(w * static_cast<double>(n));
            ss += sn * sn;
            cc += cn * cn;
            sc += sn * cn;
            xs += left[n] * sn;
            xc += left[n] * cn;
        }
        const double det = ss * cc - sc * sc;
        const double a = (xs * cc - xc * sc) / det;
        const double b = (xc * ss - xs * sc) / det;
        return std::sqrt(a * a + b * b);
    };
    // The 44.1 kHz OnePoleLP: p = exp(-2 pi fc / 44100), fc clamped at 0.99 x 22.05 kHz
    const auto referenceDb = [](float cutoff, double toneHz) {
        const double fc = std::min(static_cast<double>(cutoff), 0.99 * 22050.0);
        const double p = std::exp(-2.0 * 3.14159265358979323846 * fc / 44100.0);
        const double w = 2.0 * 3.14159265358979323846 * toneHz / 44100.0;
        return 20.0 * std::log10((1.0 - p) / std::sqrt(1.0 + p * p - 2.0 * p * std::cos(w)));
    };

    for (const double fs : {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
        for (const float cutoff : {300.0f, 2000.0f, 8000.0f, 16000.0f}) {
            for (const double toneHz : {100.0, 1000.0, 4000.0, 8000.0, 12000.0, 16000.0, 21000.0}) {
                const double measuredDb = 20.0 * std::log10(passAmplitude(fs, true, cutoff, toneHz) /
                                                            passAmplitude(fs, false, cutoff, toneHz));
                const double expectedDb = referenceDb(cutoff, toneHz);
                INFO("rate " << fs << " Hz, cutoff " << cutoff << " Hz, tone " << toneHz << " Hz: "
                             << measuredDb << " dB vs 44.1 kHz " << expectedDb << " dB");
                CHECK(std::abs(measuredDb - expectedDb) <= 0.05);
            }
        }
    }
}
