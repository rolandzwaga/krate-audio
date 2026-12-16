// ==============================================================================
// Innexus End-to-End Sample Load → Analysis → Resynthesis Tests
// ==============================================================================
// Verifies the full pipeline: WAV file on disk → SampleAnalyzer → Processor →
// pitched audio output. This catches bugs that unit tests miss because they
// inject synthetic SampleAnalysis data via testInjectAnalysis().
//
// Tests:
//   1. SampleAnalyzer produces valid harmonic frames from a sine-wave WAV
//   2. Resynthesized output contains energy at the expected frequency
//   3. Different MIDI notes produce different pitches (tuning)
//   4. Multi-harmonic sample analysis preserves harmonic structure
// ==============================================================================

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "processor/processor.h"
#include "plugin_ids.h"
#include "dsp/sample_analysis.h"
#include "dsp/sample_analyzer.h"

#include <krate/dsp/processors/harmonic_types.h>
#include <krate/dsp/core/midi_utils.h>

#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstevents.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <numeric>
#include <random>
#include <string>
#include <thread>
#include <vector>
#include "vst_param_changes.h"
#include "vst_event_list.h"

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Steinberg;
using namespace Steinberg::Vst;
using Catch::Approx;

namespace {

// =============================================================================
// WAV File Writer (minimal, 16-bit PCM mono)
// =============================================================================

struct WavHeader {
    char riff[4]       = {'R','I','F','F'};
    uint32_t fileSize  = 0;
    char wave[4]       = {'W','A','V','E'};
    char fmt[4]        = {'f','m','t',' '};
    uint32_t fmtSize   = 16;
    uint16_t audioFmt  = 1; // PCM
    uint16_t channels  = 1;
    uint32_t sampleRate = 44100;
    uint32_t byteRate  = 0;
    uint16_t blockAlign = 0;
    uint16_t bitsPerSample = 16;
    char data[4]       = {'d','a','t','a'};
    uint32_t dataSize  = 0;
};

// One folder per test process: sharded runs execute cases in parallel processes, and several cases write the same
// file name (sine_440Hz.wav), so a shared folder let one shard delete a file another shard still had open.
static std::filesystem::path tempTestDir()
{
    static const std::string run = std::to_string(std::random_device{}());
    auto dir = std::filesystem::temp_directory_path() / "innexus_tests" / run;
    std::filesystem::create_directories(dir);
    return dir;
}

static std::string writeSineWav(float frequency, float durationSec,
                                float amplitude = 0.8f,
                                uint32_t sampleRate = 44100)
{
    auto tempDir = tempTestDir();

    char filename[128];
    std::snprintf(filename, sizeof(filename), "sine_%.0fHz.wav", frequency);
    auto path = tempDir / filename;

    const auto numSamples = static_cast<size_t>(
        static_cast<float>(sampleRate) * durationSec);

    std::vector<int16_t> samples(numSamples);
    const float twoPiF = 2.0f * 3.14159265358979f * frequency;
    for (size_t i = 0; i < numSamples; ++i)
    {
        float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        float val = amplitude * std::sin(twoPiF * t);
        // Clamp and convert to int16
        samples[i] = static_cast<int16_t>(val * 32767.0f);
    }

    WavHeader hdr;
    hdr.sampleRate = sampleRate;
    hdr.channels = 1;
    hdr.bitsPerSample = 16;
    hdr.blockAlign = hdr.channels * (hdr.bitsPerSample / 8);
    hdr.byteRate = hdr.sampleRate * hdr.blockAlign;
    hdr.dataSize = static_cast<uint32_t>(numSamples * sizeof(int16_t));
    hdr.fileSize = 36 + hdr.dataSize;

    std::ofstream ofs(path, std::ios::binary);
    ofs.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    ofs.write(reinterpret_cast<const char*>(samples.data()),
              static_cast<std::streamsize>(numSamples * sizeof(int16_t)));
    ofs.close();

    return path.string();
}

/// Write a WAV containing multiple harmonics (fundamental + overtones)
static std::string writeHarmonicWav(float f0, int numHarmonics,
                                     float durationSec,
                                     float amplitude = 0.5f,
                                     uint32_t sampleRate = 44100)
{
    auto tempDir = tempTestDir();

    char filename[128];
    std::snprintf(filename, sizeof(filename), "harmonic_%.0fHz_%dh.wav",
                  f0, numHarmonics);
    auto path = tempDir / filename;

    const auto numSamples = static_cast<size_t>(
        static_cast<float>(sampleRate) * durationSec);

    std::vector<int16_t> samples(numSamples);
    for (size_t i = 0; i < numSamples; ++i)
    {
        float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        float val = 0.0f;
        for (int h = 1; h <= numHarmonics; ++h)
        {
            float hAmp = amplitude / static_cast<float>(h); // 1/n rolloff
            val += hAmp * std::sin(2.0f * 3.14159265358979f * f0 *
                                   static_cast<float>(h) * t);
        }
        // Clamp
        if (val > 1.0f) val = 1.0f;
        if (val < -1.0f) val = -1.0f;
        samples[i] = static_cast<int16_t>(val * 32767.0f);
    }

    WavHeader hdr;
    hdr.sampleRate = sampleRate;
    hdr.channels = 1;
    hdr.bitsPerSample = 16;
    hdr.blockAlign = hdr.channels * (hdr.bitsPerSample / 8);
    hdr.byteRate = hdr.sampleRate * hdr.blockAlign;
    hdr.dataSize = static_cast<uint32_t>(numSamples * sizeof(int16_t));
    hdr.fileSize = 36 + hdr.dataSize;

    std::ofstream ofs(path, std::ios::binary);
    ofs.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    ofs.write(reinterpret_cast<const char*>(samples.data()),
              static_cast<std::streamsize>(numSamples * sizeof(int16_t)));
    ofs.close();

    return path.string();
}

// =============================================================================
// Goertzel Algorithm — detect energy at a specific frequency
// =============================================================================

/// Returns the magnitude (linear) at the target frequency.
static float goertzelMagnitude(const float* signal, size_t length,
                               float targetFreq, float sampleRate)
{
    const float k = targetFreq * static_cast<float>(length) / sampleRate;
    const float omega = 2.0f * 3.14159265358979f * k / static_cast<float>(length);
    const float coeff = 2.0f * std::cos(omega);

    float s0 = 0.0f;
    float s1 = 0.0f;
    float s2 = 0.0f;

    for (size_t i = 0; i < length; ++i)
    {
        s0 = signal[i] + coeff * s1 - s2;
        s2 = s1;
        s1 = s0;
    }

    float power = s1 * s1 + s2 * s2 - coeff * s1 * s2;
    return std::sqrt(std::max(power, 0.0f)) / static_cast<float>(length);
}

/// Find the dominant frequency in a signal by scanning a frequency range.
static float findDominantFrequency(const float* signal, size_t length,
                                    float sampleRate,
                                    float minFreq = 60.0f,
                                    float maxFreq = 2000.0f,
                                    float step = 2.0f)
{
    float bestFreq = 0.0f;
    float bestMag = 0.0f;

    for (float f = minFreq; f <= maxFreq; f += step)
    {
        float mag = goertzelMagnitude(signal, length, f, sampleRate);
        if (mag > bestMag)
        {
            bestMag = mag;
            bestFreq = f;
        }
    }

    return bestFreq;
}

// =============================================================================
// Minimal IEventList for MIDI events
// =============================================================================

// IEventList mock consolidated into tests/test_helpers/vst_event_list.h
using TestEventList = Krate::Test::EventListNoteIdEqPitch;


// =============================================================================
// Minimal parameter change infrastructure for E2E tests
// =============================================================================

// Parameter-change mocks consolidated into tests/test_helpers/vst_param_changes.h
using E2EParamValueQueue = Krate::Test::ParamValueQueue;
using E2EParameterChanges = Krate::Test::ParameterChanges;




// =============================================================================
// Test Fixture: Processor + audio buffers
// =============================================================================

struct E2EFixture {
    Innexus::Processor processor;
    TestEventList events;
    E2EParameterChanges paramChanges;
    float outL[4096] = {};
    float outR[4096] = {};

    static constexpr double sampleRate = 44100.0;
    static constexpr int32 blockSize = 512;

    E2EFixture()
    {
        processor.initialize(nullptr);
        ProcessSetup setup{};
        setup.processMode = kRealtime;
        setup.symbolicSampleSize = kSample32;
        setup.maxSamplesPerBlock = blockSize;
        setup.sampleRate = sampleRate;
        processor.setupProcessing(setup);
        processor.setActive(true);
    }

    ~E2EFixture()
    {
        processor.setActive(false);
        processor.terminate();
    }

    /// Process one block and return the output.
    void processBlock()
    {
        ProcessData data{};
        data.symbolicSampleSize = kSample32;
        data.numSamples = blockSize;
        data.numInputs = 0;
        data.inputs = nullptr;

        AudioBusBuffers outBus{};
        outBus.numChannels = 2;
        float* outs[2] = {outL, outR};
        outBus.channelBuffers32 = outs;
        data.numOutputs = 1;
        data.outputs = &outBus;

        data.inputEvents = &events;
        data.outputEvents = nullptr;
        // Apply pending parameter changes if any
        data.inputParameterChanges = paramChanges.getParameterCount() > 0
            ? &paramChanges : nullptr;
        data.outputParameterChanges = nullptr;

        std::memset(outL, 0, sizeof(float) * static_cast<size_t>(blockSize));
        std::memset(outR, 0, sizeof(float) * static_cast<size_t>(blockSize));

        processor.process(data);
        events.clear();
        paramChanges.clear();
    }

    /// Process N blocks and accumulate output into a buffer.
    std::vector<float> processBlocks(int numBlocks)
    {
        std::vector<float> accumulated;
        accumulated.reserve(static_cast<size_t>(numBlocks * blockSize));
        for (int i = 0; i < numBlocks; ++i)
        {
            processBlock();
            for (int s = 0; s < blockSize; ++s)
                accumulated.push_back(outL[s]);
        }
        return accumulated;
    }

    float getMaxAmplitude()
    {
        float maxAmp = 0.0f;
        for (int s = 0; s < blockSize; ++s)
        {
            float a = std::abs(outL[s]);
            if (a > maxAmp) maxAmp = a;
        }
        return maxAmp;
    }
};

} // anonymous namespace

// =============================================================================
// TEST 1: SampleAnalyzer produces valid harmonic frames from a sine WAV
// =============================================================================

TEST_CASE("E2E: SampleAnalyzer extracts f0 from sine WAV",
          "[innexus][e2e][analyzer]")
{
    constexpr float kSineFreq = 440.0f;
    constexpr float kDuration = 1.0f; // 1 second

    // Step 1: Write a WAV file with a pure 440 Hz sine
    std::string wavPath = writeSineWav(kSineFreq, kDuration);
    REQUIRE(!wavPath.empty());
    REQUIRE(std::filesystem::exists(wavPath));

    // Step 2: Run the SampleAnalyzer
    Innexus::SampleAnalyzer analyzer;
    analyzer.startAnalysis(wavPath);

    // Wait for analysis (should take <1s for a 1s file)
    for (int i = 0; i < 100; ++i)
    {
        if (analyzer.isComplete()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    REQUIRE(analyzer.isComplete());

    auto result = analyzer.takeResult();
    REQUIRE(result != nullptr);

    // Step 3: Verify the analysis
    INFO("Total frames: " << result->totalFrames);
    REQUIRE(result->totalFrames > 0);
    REQUIRE(result->sampleRate == Approx(44100.0f));
    REQUIRE(result->hopTimeSec > 0.0f);

    // Check that most frames have a reasonable f0 near 440 Hz
    int framesWithGoodF0 = 0;
    for (size_t i = 0; i < result->frames.size(); ++i)
    {
        const auto& frame = result->frames[i];
        if (frame.f0Confidence > 0.5f &&
            frame.f0 > 400.0f && frame.f0 < 480.0f)
        {
            ++framesWithGoodF0;
        }
    }

    float goodRatio = static_cast<float>(framesWithGoodF0) /
                      static_cast<float>(result->frames.size());
    INFO("Frames with f0 near 440Hz: " << framesWithGoodF0
         << "/" << result->frames.size()
         << " (" << (goodRatio * 100.0f) << "%)");
    // At least 50% of frames should detect f0 correctly
    // (first/last frames may have onset/offset artifacts)
    REQUIRE(goodRatio > 0.5f);

    // Check that frames have at least 1 partial
    int framesWithPartials = 0;
    for (const auto& frame : result->frames)
    {
        if (frame.numPartials > 0 && frame.globalAmplitude > 0.001f)
            ++framesWithPartials;
    }
    INFO("Frames with partials: " << framesWithPartials);
    REQUIRE(framesWithPartials > 0);

    // Cleanup
    std::filesystem::remove(wavPath);
}

// =============================================================================
// TEST 2: Full pipeline — sine WAV → analyze → note-on → pitched output
// =============================================================================

TEST_CASE("E2E: Sine WAV produces pitched output matching MIDI note",
          "[innexus][e2e][resynthesis]")
{
    constexpr float kSineFreq = 440.0f;
    constexpr float kDuration = 1.0f;

    // Step 1: Generate and analyze a 440 Hz sine WAV
    std::string wavPath = writeSineWav(kSineFreq, kDuration);
    Innexus::SampleAnalyzer analyzer;
    analyzer.startAnalysis(wavPath);

    for (int i = 0; i < 100; ++i)
    {
        if (analyzer.isComplete()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    REQUIRE(analyzer.isComplete());

    auto analysis = analyzer.takeResult();
    REQUIRE(analysis != nullptr);
    REQUIRE(analysis->totalFrames > 0);

    // Step 2: Inject analysis into processor
    E2EFixture fix;
    fix.processor.testInjectAnalysis(analysis.release());

    // Step 3: Send MIDI note-on for A4 (note 69 = 440 Hz)
    fix.events.addNoteOn(69, 1.0f);

    // Process enough blocks for oscillators to settle (~50ms = ~4 blocks at 512)
    auto warmup = fix.processBlocks(4);

    // Process more blocks to capture steady-state output
    auto output = fix.processBlocks(16);

    // Step 4: Verify output has energy
    float maxAmp = *std::max_element(output.begin(), output.end(),
        [](float a, float b) { return std::abs(a) < std::abs(b); });
    maxAmp = std::abs(maxAmp);
    INFO("Max amplitude: " << maxAmp);
    REQUIRE(maxAmp > 0.01f); // Should have audible output

    // Step 5: Verify the dominant frequency is near 440 Hz
    float dominant = findDominantFrequency(
        output.data(), output.size(),
        static_cast<float>(E2EFixture::sampleRate));
    INFO("Dominant frequency: " << dominant << " Hz (expected ~440 Hz)");
    REQUIRE(dominant > 400.0f);
    REQUIRE(dominant < 480.0f);

    std::filesystem::remove(wavPath);
}

// =============================================================================
// TEST 3: Different MIDI notes produce different pitches (tuning)
// =============================================================================

TEST_CASE("E2E: Different MIDI notes produce different pitches",
          "[innexus][e2e][tuning]")
{
    constexpr float kSineFreq = 440.0f;
    constexpr float kDuration = 1.0f;

    // Analyze a 440 Hz sine WAV
    std::string wavPath = writeSineWav(kSineFreq, kDuration);
    Innexus::SampleAnalyzer analyzer;
    analyzer.startAnalysis(wavPath);

    for (int i = 0; i < 100; ++i)
    {
        if (analyzer.isComplete()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    REQUIRE(analyzer.isComplete());

    auto analysis = analyzer.takeResult();
    REQUIRE(analysis != nullptr);

    // We need to duplicate the analysis for two separate tests
    // since testInjectAnalysis takes ownership
    auto analysis2 = std::make_unique<Innexus::SampleAnalysis>(*analysis);

    // --- Test with A4 (note 69 = 440 Hz) ---
    // Disable residual so noise shaped at the analysis frequency (440 Hz)
    // doesn't interfere with pitch detection of transposed harmonics.
    float freqA4 = 0.0f;
    {
        E2EFixture fix;
        fix.processor.testInjectAnalysis(analysis.release());
        fix.paramChanges.addChange(Innexus::kResidualLevelId, 0.0);
        fix.events.addNoteOn(69, 1.0f); // A4
        fix.processBlocks(4); // warmup
        auto output = fix.processBlocks(16);
        freqA4 = findDominantFrequency(
            output.data(), output.size(),
            static_cast<float>(E2EFixture::sampleRate));
        INFO("A4 dominant freq: " << freqA4);
        REQUIRE(freqA4 > 400.0f);
        REQUIRE(freqA4 < 480.0f);
    }

    // --- Test with A3 (note 57 = 220 Hz) ---
    float freqA3 = 0.0f;
    {
        E2EFixture fix;
        fix.processor.testInjectAnalysis(analysis2.release());
        fix.paramChanges.addChange(Innexus::kResidualLevelId, 0.0);
        fix.events.addNoteOn(57, 1.0f); // A3
        fix.processBlocks(4); // warmup
        auto output = fix.processBlocks(16);
        freqA3 = findDominantFrequency(
            output.data(), output.size(),
            static_cast<float>(E2EFixture::sampleRate),
            100.0f, 1000.0f, 1.0f);
        INFO("A3 dominant freq: " << freqA3);
        REQUIRE(freqA3 > 190.0f);
        REQUIRE(freqA3 < 250.0f);
    }

    // The ratio should be close to 2:1 (octave)
    float ratio = freqA4 / freqA3;
    INFO("Frequency ratio A4/A3: " << ratio << " (expected ~2.0)");
    REQUIRE(ratio > 1.8f);
    REQUIRE(ratio < 2.2f);

    std::filesystem::remove(wavPath);
}

// =============================================================================
// TEST 4: Multi-harmonic WAV preserves harmonic structure
// =============================================================================

TEST_CASE("E2E: Multi-harmonic WAV analysis detects multiple partials",
          "[innexus][e2e][harmonics]")
{
    constexpr float kF0 = 220.0f;
    constexpr int kNumHarmonics = 8;
    constexpr float kDuration = 1.0f;

    std::string wavPath = writeHarmonicWav(kF0, kNumHarmonics, kDuration);
    Innexus::SampleAnalyzer analyzer;
    analyzer.startAnalysis(wavPath);

    for (int i = 0; i < 100; ++i)
    {
        if (analyzer.isComplete()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    REQUIRE(analyzer.isComplete());

    auto result = analyzer.takeResult();
    REQUIRE(result != nullptr);
    REQUIRE(result->totalFrames > 0);

    // Find a frame with good confidence in the middle of the file
    const auto& midFrame = result->frames[result->frames.size() / 2];
    INFO("Mid frame f0: " << midFrame.f0
         << " Hz, confidence: " << midFrame.f0Confidence
         << ", numPartials: " << midFrame.numPartials);

    // Should detect at least 3 partials for an 8-harmonic signal
    REQUIRE(midFrame.numPartials >= 3);

    // f0 should be near 220 Hz
    if (midFrame.f0Confidence > 0.3f)
    {
        REQUIRE(midFrame.f0 > 180.0f);
        REQUIRE(midFrame.f0 < 260.0f);
    }

    // Check that the first few partials have decreasing amplitude
    // (matches our 1/n rolloff in the test signal)
    if (midFrame.numPartials >= 3)
    {
        bool firstIsLoudest = midFrame.partials[0].amplitude >=
                              midFrame.partials[1].amplitude;
        INFO("Partial 1 amp: " << midFrame.partials[0].amplitude
             << ", Partial 2 amp: " << midFrame.partials[1].amplitude);
        CHECK(firstIsLoudest);
    }

    std::filesystem::remove(wavPath);
}


// =============================================================================
// TEST 6: Output is NOT noise — signal has clear spectral peaks
// =============================================================================

TEST_CASE("E2E: Resynthesized output is tonal (not noise)",
          "[innexus][e2e][quality]")
{
    constexpr float kSineFreq = 440.0f;

    std::string wavPath = writeSineWav(kSineFreq, 1.0f);
    Innexus::SampleAnalyzer analyzer;
    analyzer.startAnalysis(wavPath);

    for (int i = 0; i < 100; ++i)
    {
        if (analyzer.isComplete()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    REQUIRE(analyzer.isComplete());

    auto analysis = analyzer.takeResult();
    REQUIRE(analysis != nullptr);

    E2EFixture fix;
    fix.processor.testInjectAnalysis(analysis.release());
    fix.events.addNoteOn(69, 1.0f); // A4
    fix.processBlocks(4); // warmup
    auto output = fix.processBlocks(32); // ~370ms of audio

    float sr = static_cast<float>(E2EFixture::sampleRate);

    // Measure energy at the expected fundamental (440 Hz)
    float magAt440 = goertzelMagnitude(output.data(), output.size(), 440.0f, sr);

    // Measure energy at several off-frequencies (should be much lower)
    float magAt300 = goertzelMagnitude(output.data(), output.size(), 300.0f, sr);
    float magAt600 = goertzelMagnitude(output.data(), output.size(), 600.0f, sr);
    float magAt1000 = goertzelMagnitude(output.data(), output.size(), 1000.0f, sr);

    INFO("Magnitude at 440 Hz: " << magAt440);
    INFO("Magnitude at 300 Hz: " << magAt300);
    INFO("Magnitude at 600 Hz: " << magAt600);
    INFO("Magnitude at 1000 Hz: " << magAt1000);

    // For a pure sine analyzed and resynthesized, most energy should be at 440
    // The ratio of peak to off-frequency should be significant
    // (For noise, energy is roughly equal across frequencies)
    REQUIRE(magAt440 > 0.001f); // Non-trivial energy at fundamental
    REQUIRE(magAt440 > magAt300 * 2.0f); // At least 2x more than off-freq
    REQUIRE(magAt440 > magAt1000 * 2.0f);

    std::filesystem::remove(wavPath);
}

// =============================================================================
// TEST: Polyphonic sample (guitar chord) produces usable resynthesis
// =============================================================================
// Verifies that a polyphonic audio sample (guitar chord) can be analyzed and
// resynthesized at different MIDI pitches with correct pitch tracking and
// audible output.  The analyzer should find a real chord tone as F0 (not a
// false subharmonic) and assign all spectral peaks to that F0's harmonic
// series, producing a "chord-colored" timbre that pitch-shifts correctly.
// =============================================================================

TEST_CASE("E2E: Polyphonic sample produces pitched resynthesis",
          "[innexus][e2e][polyphonic][.real]")
{
    const char* wavPath = "C:/test/633815__argenisflores__guitar-note-sustained.wav";

    if (!std::filesystem::exists(wavPath))
    {
        WARN("Guitar chord sample not found at: " << wavPath << " -- skipping");
        return;
    }

    // --- Step 1: Analyze ---
    Innexus::SampleAnalyzer analyzer;
    analyzer.startAnalysis(wavPath);
    for (int i = 0; i < 300; ++i)
    {
        if (analyzer.isComplete()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    REQUIRE(analyzer.isComplete());

    auto analysis = analyzer.takeResult();
    REQUIRE(analysis != nullptr);
    REQUIRE(!analysis->frames.empty());

    // --- Step 2: Verify analysis quality ---
    // Find a strong frame in the middle of the file
    size_t midIdx = analysis->frames.size() / 2;
    const auto& midFrame = analysis->frames[midIdx];

    INFO("F0: " << midFrame.f0 << " Hz, confidence: " << midFrame.f0Confidence
         << ", numPartials: " << midFrame.numPartials
         << ", globalAmplitude: " << midFrame.globalAmplitude);

    // F0 must be a real musical pitch, not a false subharmonic.
    // Guitar fundamentals are typically 80-1200 Hz.  A subharmonic at 56 Hz
    // would indicate the analyzer fell into the YIN subharmonic trap.
    REQUIRE(midFrame.f0 > 80.0f);
    REQUIRE(midFrame.f0Confidence > 0.5f);
    REQUIRE(midFrame.numPartials >= 4);

    // The first partial's harmonic index should be low (1-3), not a high
    // number like 7 or 12 which indicates wrong F0 assignment.
    REQUIRE(midFrame.partials[0].harmonicIndex <= 4);

    // --- Step 3: Resynthesize at multiple MIDI notes ---
    struct NoteTest {
        int16_t midiNote;
        const char* name;
        float expectedHz;
    };
    NoteTest notes[] = {
        {60, "C4",  261.63f},
        {69, "A4",  440.00f},
        {72, "C5",  523.25f},
    };

    for (const auto& note : notes)
    {
        auto analysisCopy = std::make_unique<Innexus::SampleAnalysis>(*analysis);

        E2EFixture fix;
        fix.processor.testInjectAnalysis(analysisCopy.release());
        fix.events.addNoteOn(note.midiNote, 0.8f);

        fix.processBlocks(6); // warmup
        auto output = fix.processBlocks(32); // steady-state

        // Measure output level
        float rms = 0.0f;
        float maxOut = 0.0f;
        for (float s : output)
        {
            rms += s * s;
            float a = std::abs(s);
            if (a > maxOut) maxOut = a;
        }
        rms = std::sqrt(rms / static_cast<float>(output.size()));

        float rmsDb = (rms > 1e-10f) ? 20.0f * std::log10(rms) : -200.0f;

        // Measure energy at the expected fundamental and its 2nd harmonic.
        // For chord-colored timbres, the sum of fundamental + 2nd harmonic
        // is a better indicator than fundamental alone.
        float sr = static_cast<float>(E2EFixture::sampleRate);
        float magF1 = goertzelMagnitude(output.data(), output.size(),
                                         note.expectedHz, sr);
        float magF2 = goertzelMagnitude(output.data(), output.size(),
                                         note.expectedHz * 2.0f, sr);
        float magTarget = magF1 + magF2;

        INFO(note.name << ": RMS=" << rmsDb << " dBFS"
             << ", Goertzel@f1=" << magF1
             << ", Goertzel@f2=" << magF2);

        // SC-1: Output must be audible (RMS > -40 dBFS)
        CHECK(rms > 0.01f);

        // SC-2: The expected fundamental + 2nd harmonic must have energy
        // above the noise floor.  For chord-colored timbres the energy is
        // spread across many harmonics, so the threshold is relaxed.
        CHECK(magTarget > 0.0003f);
    }
}


// =============================================================================
// WI-24: the polyphonic-reanalysis heuristic treats high "noisiness" as
// evidence that the detected F0 is wrong (YIN locked onto a subharmonic of a
// chord). But noisiness is also high whenever the analysis window cannot
// resolve the harmonic spacing, which is precisely the low-F0 case -- and there
// it says nothing about whether F0 is correct.
//
// A 41 Hz tone was detected perfectly: median F0 41.00 Hz with an inter-quartile
// ratio of 0.000, i.e. rock stable. It was discarded anyway on noisiness 0.743,
// and the second pass overwrote every frame in the file with a 708 Hz
// multi-pitch estimate.
// =============================================================================

TEST_CASE("INNEXUS_LowF0_NotOverriddenByReanalysis: a stable low F0 survives (WI-24)",
          "[innexus][integration][sample_load][wi24]")
{
    constexpr float kF0 = 41.0f;

    std::string wavPath = writeHarmonicWav(kF0, 8, 2.0f);
    REQUIRE(!wavPath.empty());

    Innexus::SampleAnalyzer analyzer;
    analyzer.startAnalysis(wavPath);
    for (int i = 0; i < 300; ++i)
    {
        if (analyzer.isComplete()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    REQUIRE(analyzer.isComplete());

    auto result = analyzer.takeResult();
    REQUIRE(result != nullptr);
    REQUIRE(result->totalFrames > 0);

    const size_t lo = result->frames.size() / 4;
    const size_t hi = (result->frames.size() * 3) / 4;
    int confident = 0;
    int atFundamental = 0;
    for (size_t i = lo; i < hi; ++i)
    {
        const auto& f = result->frames[i];
        if (f.f0 <= 0.0f || f.f0Confidence <= 0.3f) continue;
        ++confident;
        if (std::abs(f.f0 - kF0) < 0.1f * kF0) ++atFundamental;
    }

    INFO("confident=" << confident << " atFundamental=" << atFundamental);
    REQUIRE(confident > 0);

    // The override replaced EVERY frame with one constant pitch unrelated to
    // the input, so before the fix this was 0 of 86. It is now 82 of 86.
    //
    // The remaining four frames read 82 Hz or 164 Hz -- exact octave multiples
    // of the fundamental, at high YIN confidence. Those are ordinary isolated
    // YIN octave errors that the subharmonic validator did not catch; they are
    // a separate pre-existing limitation, neither caused nor addressed here,
    // and deliberately not papered over by loosening the tolerance to admit
    // them.
    REQUIRE(atFundamental * 10 >= confident * 9);

    // Nothing may sit at the bogus reanalysis pitch.
    for (size_t i = lo; i < hi; ++i)
    {
        const auto& f = result->frames[i];
        INFO("frame " << i << " f0=" << f.f0);
        REQUIRE(std::abs(f.f0 - 708.0f) > 10.0f);
    }
}

}} // namespace KRATE_UNITY_ID
