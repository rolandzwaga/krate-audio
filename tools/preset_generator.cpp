// ==============================================================================
// Factory Preset Generator for Iterum
// ==============================================================================
// Generates .vstpreset files for all delay modes with musically useful settings.
// Each preset's Comp chunk is what the shipped Iterum::Processor::getState()
// returns (state-path audit T4, route C); see "Definition -> Processor -> getState".
// ==============================================================================

#include "parameters/component_state_writer.h"  // ${CMAKE_SOURCE_DIR}/plugins/iterum/src
#include "processor/processor.h"

#include "public.sdk/source/common/memorystream.h"

#include <algorithm>
#include <iostream>
#include <fstream>
#include <iterator>
#include <memory>
#include <vector>
#include <string>
#include <filesystem>
#include <cstdint>
#include <cstring>

// ==============================================================================
// Delay Mode Enum
// ==============================================================================
enum class DelayMode : int {
    Granular = 0,
    Spectral = 1,
    Shimmer = 2,
    Tape = 3,
    BBD = 4,
    Digital = 5,
    PingPong = 6,
    Reverse = 7,
    MultiTap = 8,
    Freeze = 9
};

// ==============================================================================
// Parameter Structs (simplified - no atomics needed for generation)
// ==============================================================================

struct GranularPreset {
    float grainSize = 100.0f;      // 5-500ms
    float density = 10.0f;          // 1-50
    float delayTime = 200.0f;       // 0-5000ms
    float pitch = 0.0f;             // -24 to +24 semitones
    float pitchSpray = 0.0f;        // 0-24 semitones
    float positionSpray = 0.0f;     // 0-1
    float panSpray = 0.0f;          // 0-1
    float reverseProb = 0.0f;       // 0-1
    int freeze = 0;                 // 0/1
    float feedback = 0.0f;          // 0-1.2
    float dryWet = 0.5f;            // 0-1 (params file stores 0-1, not 0-100)
    int envelopeType = 1;           // 0-2
    int timeMode = 0;               // 0=Free, 1=Synced
    int noteValue = 10;             // 0-20 (default: 1/8 = index 10)
    float jitter = 0.0f;            // 0-1
    int pitchQuantMode = 0;         // 0-3
    float texture = 0.5f;           // 0-1
    float stereoWidth = 0.5f;       // 0-1
};

struct SpectralPreset {
    int fftSize = 1024;
    float baseDelay = 250.0f;
    float spread = 0.0f;
    int spreadDirection = 0;
    float feedback = 0.0f;
    float feedbackTilt = 0.0f;
    int freeze = 0;
    float diffusion = 0.0f;
    float dryWet = 0.5f;            // 0-1 (params file stores 0-1, not 0-100)
    int spreadCurve = 0;
    float stereoWidth = 0.0f;
    int timeMode = 0;
    int noteValue = 10;             // 0-20 (default: 1/8 = index 10)
};

struct ShimmerPreset {
    float delayTime = 500.0f;
    float pitchSemitones = 12.0f;
    float pitchCents = 0.0f;
    float shimmerMix = 1.0f;            // 0-1 (params file stores 0-1, not 0-100)
    float feedback = 0.5f;
    // Note: diffusionAmount removed from plugin - always write 1.0f for stream compatibility
    float diffusionSize = 50.0f;
    int filterEnabled = 0;
    float filterCutoff = 4000.0f;
    float dryWet = 0.5f;                // 0-1 (params file stores 0-1, not 0-100)
    int timeMode = 0;     // 0=Free, 1=Synced
    int noteValue = 10;   // 0-20 (default: 1/8 = index 10)
};

struct TapePreset {
    float motorSpeed = 1.0f;        // 0.5-2.0
    float motorInertia = 0.5f;      // 0-1
    float wear = 0.0f;              // 0-1
    float saturation = 0.0f;        // 0-1
    float age = 0.0f;               // 0-1
    int spliceEnabled = 0;
    float spliceIntensity = 0.5f;   // 0-1
    float feedback = 0.3f;          // 0-1.2
    float mix = 0.5f;               // 0-1 (params file stores 0-1, not 0-100)
    int head1Enabled = 1;
    float head1Level = 1.0f;
    float head1Pan = 0.0f;          // -1 to +1
    int head2Enabled = 0;
    float head2Level = 0.7f;
    float head2Pan = -0.5f;
    int head3Enabled = 0;
    float head3Level = 0.5f;
    float head3Pan = 0.5f;
    // Sync tail (tape_params.h saveTapeSyncParams, after every mode). Without the tail Tape loads on free time.
    int timeMode = 0;               // 0=Free, 1=Synced
    int noteValue = 10;             // 0-20 (default: 1/8 = index 10)
};

struct BBDPreset {
    float delayTime = 300.0f;       // 1-1000ms
    float feedback = 0.4f;          // 0-1.2
    float modulationDepth = 0.3f;   // 0-1
    float modulationRate = 0.5f;    // 0.1-10Hz
    float age = 0.3f;               // 0-1
    int era = 1;                    // 0-2 (70s, 80s, Modern)
    float mix = 0.5f;               // 0-1 (params file stores 0-1, not 0-100)
    int timeMode = 0;               // 0=Free, 1=Synced
    int noteValue = 10;             // 0-20 (default: 1/8 = index 10)
};

struct DigitalPreset {
    float delayTime = 500.0f;       // 1-10000ms
    int timeMode = 1;               // 0=Free, 1=Synced
    int noteValue = 10;             // 0-20 (default: 1/8 = index 10)
    float feedback = 0.4f;          // 0-1.2
    int limiterCharacter = 1;       // 0-2
    int era = 2;                    // 0-2
    float age = 0.0f;               // 0-1
    float modulationDepth = 0.0f;   // 0-1
    float modulationRate = 1.0f;    // 0.1-10Hz
    int modulationWaveform = 0;     // 0-2
    float mix = 0.5f;               // 0-1 (params file stores 0-1, not 0-100)
    float width = 100.0f;           // 0-200%
    float wavefoldAmount = 0.0f;    // 0-1 (0 = disabled)
    int wavefoldType = 0;           // 0-3
    float wavefoldSymmetry = 0.0f;  // -1 to +1
};

struct PingPongPreset {
    float delayTime = 500.0f;
    int timeMode = 1;
    int noteValue = 10;             // 0-20 (default: 1/8 = index 10)
    int lrRatio = 0;                // 0-6
    float feedback = 0.5f;
    float crossFeedback = 1.0f;
    float width = 100.0f;
    float modulationDepth = 0.0f;
    float modulationRate = 1.0f;
    float mix = 0.5f;               // 0-1
};

struct ReversePreset {
    float chunkSize = 500.0f;
    float crossfade = 0.5f;         // 0-1 (params file stores 0-1, not 0-100)
    int playbackMode = 0;           // 0-2
    float feedback = 0.0f;
    int filterEnabled = 0;
    float filterCutoff = 4000.0f;
    int filterType = 0;
    float dryWet = 0.5f;            // 0-1
    int timeMode = 0;               // 0=Free, 1=Synced
    int noteValue = 10;             // 0-20 (default: 1/8 = index 10)
};

struct MultiTapPreset {
    int noteValue = 2;              // 0-9 (note values for mathematical patterns)
    int noteModifier = 0;           // 0-2 (none, triplet, dotted)
    int timingPattern = 2;          // 0-19
    int spatialPattern = 2;         // 0-6
    int tapCount = 4;               // 2-16
    float feedback = 0.5f;          // 0-1.1
    float feedbackLPCutoff = 20000.0f;
    float feedbackHPCutoff = 20.0f;
    float morphTime = 500.0f;
    float dryWet = 0.5f;            // 0-1
    // Custom pattern data (spec 046) - 16 taps
    float customTimeRatios[16] = {
        1.0f/17, 2.0f/17, 3.0f/17, 4.0f/17, 5.0f/17, 6.0f/17, 7.0f/17, 8.0f/17,
        9.0f/17, 10.0f/17, 11.0f/17, 12.0f/17, 13.0f/17, 14.0f/17, 15.0f/17, 16.0f/17
    };
    float customLevels[16] = {
        1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
        1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f
    };
    int snapDivision = 14;          // 0-21 (off + 21 note values), default: 1/4
    // Pattern Length tail (multitap_params.h saveMultiTapLengthParams). Without the tail: Free.
    int customLength = 0;           // 0=Free, 1=1/8 ... 6=2/1
};

// Pattern Freeze mode (spec 069)
// All 24 pattern freeze parameters are saved to preset for full recall.
struct FreezePreset {
    // Core parameters
    float dryWet = 0.5f;            // 0-1
    int patternType = 0;            // 0=Euclidean, 1=GranularScatter, 2=HarmonicDrones, 3=NoiseBursts
    float sliceLengthMs = 200.0f;   // 10-2000ms
    int sliceMode = 0;              // 0=Fixed, 1=Variable

    // Euclidean parameters
    int euclideanSteps = 8;         // 2-32
    int euclideanHits = 3;          // 1-steps
    int euclideanRotation = 0;      // 0 to steps-1
    int patternRate = 10;           // note value index (0-20, default 1/8 = 10)

    // Granular parameters
    float granularDensity = 10.0f;      // 1-50 Hz
    float granularPositionJitter = 0.5f; // 0-1
    float granularSizeJitter = 0.25f;    // 0-1
    float granularGrainSize = 100.0f;    // 10-500ms

    // Drone parameters
    int droneVoiceCount = 2;        // 1-4
    int droneInterval = 5;          // 0-5 (Unison to Octave, default Octave)
    float droneDrift = 0.3f;        // 0-1
    float droneDriftRate = 0.5f;    // 0.1-2.0 Hz

    // Noise parameters
    int noiseColor = 1;             // 0-7 (White to Radio, default Pink)
    int noiseBurstRate = 10;        // note value index (0-20)
    int noiseFilterType = 0;        // 0=LowPass, 1=HighPass, 2=BandPass
    float noiseFilterCutoff = 2000.0f;  // 20-20000 Hz
    float noiseFilterSweep = 0.5f;  // 0-1

    // Envelope parameters
    float envelopeAttackMs = 10.0f;     // 0-500ms
    float envelopeReleaseMs = 100.0f;   // 0-2000ms
    int envelopeShape = 0;              // 0=Linear, 1=Exponential

    // Capture tail (freeze_params.h saveFreezeCaptureParams, the last fields of the stream). The defaults are what
    // a stream without the tail loads as: Hold off, Capture 1/1, Dry = Mix.
    int hold = 0;                       // 0=Off, 1=On
    int captureLength = 2;              // 0=1/4, 1=1/2, 2=1/1, 3=2/1
    int dryMode = 0;                    // 0=Mix (crossfade), 1=Insert (dry ducked only under a voice)
};

// ==============================================================================
// Preset Definition
// ==============================================================================

struct PresetDef {
    std::string name;
    std::string category;
    DelayMode mode;

    // Union-like storage for different preset types
    GranularPreset granular;
    SpectralPreset spectral;
    ShimmerPreset shimmer;
    TapePreset tape;
    BBDPreset bbd;
    DigitalPreset digital;
    PingPongPreset pingpong;
    ReversePreset reverse;
    MultiTapPreset multitap;
    FreezePreset freeze;

    float gain = 1.0f;  // global output gain, linear 0-2
};

// ==============================================================================
// Definition -> Processor -> getState (state-path audit T4, route C)
// ==============================================================================
// A definition is copied into the processor's own parameter packs (same names,
// same stored units, no conversion, no clamping), encoded by the processor's
// writer (Iterum::writeComponentState), loaded with Processor::setState, run for
// one block, and saved with Processor::getState. The generator writes no state.

/// Stores @p value into the atomic @p to, in the atomic's own type (an int32 flag becomes a bool, as on load).
template <typename Atomic, typename Value>
void put(Atomic& to, Value value) {
    to.store(static_cast<decltype(to.load())>(value), std::memory_order_relaxed);
}

void copyGranular(const GranularPreset& from, Iterum::GranularParams& to) {
    put(to.grainSize, from.grainSize);
    put(to.density, from.density);
    put(to.delayTime, from.delayTime);
    put(to.pitch, from.pitch);
    put(to.pitchSpray, from.pitchSpray);
    put(to.positionSpray, from.positionSpray);
    put(to.panSpray, from.panSpray);
    put(to.reverseProb, from.reverseProb);
    put(to.freeze, from.freeze);
    put(to.feedback, from.feedback);
    put(to.dryWet, from.dryWet);
    put(to.envelopeType, from.envelopeType);
    put(to.timeMode, from.timeMode);
    put(to.noteValue, from.noteValue);
    put(to.jitter, from.jitter);
    put(to.pitchQuantMode, from.pitchQuantMode);
    put(to.texture, from.texture);
    put(to.stereoWidth, from.stereoWidth);
}

void copySpectral(const SpectralPreset& from, Iterum::SpectralParams& to) {
    put(to.fftSize, from.fftSize);
    put(to.baseDelay, from.baseDelay);
    put(to.spread, from.spread);
    put(to.spreadDirection, from.spreadDirection);
    put(to.feedback, from.feedback);
    put(to.feedbackTilt, from.feedbackTilt);
    put(to.freeze, from.freeze);
    put(to.diffusion, from.diffusion);
    put(to.dryWet, from.dryWet);
    put(to.spreadCurve, from.spreadCurve);
    put(to.stereoWidth, from.stereoWidth);
    put(to.timeMode, from.timeMode);
    put(to.noteValue, from.noteValue);
}

void copyFreeze(const FreezePreset& from, Iterum::FreezeParams& to) {
    put(to.dryWet, from.dryWet);
    put(to.patternType, from.patternType);
    put(to.sliceLengthMs, from.sliceLengthMs);
    put(to.sliceMode, from.sliceMode);
    put(to.euclideanSteps, from.euclideanSteps);
    put(to.euclideanHits, from.euclideanHits);
    put(to.euclideanRotation, from.euclideanRotation);
    put(to.patternRate, from.patternRate);
    put(to.granularDensity, from.granularDensity);
    put(to.granularPositionJitter, from.granularPositionJitter);
    put(to.granularSizeJitter, from.granularSizeJitter);
    put(to.granularGrainSize, from.granularGrainSize);
    put(to.droneVoiceCount, from.droneVoiceCount);
    put(to.droneInterval, from.droneInterval);
    put(to.droneDrift, from.droneDrift);
    put(to.droneDriftRate, from.droneDriftRate);
    put(to.noiseColor, from.noiseColor);
    put(to.noiseBurstRate, from.noiseBurstRate);
    put(to.noiseFilterType, from.noiseFilterType);
    put(to.noiseFilterCutoff, from.noiseFilterCutoff);
    put(to.noiseFilterSweep, from.noiseFilterSweep);
    put(to.envelopeAttackMs, from.envelopeAttackMs);
    put(to.envelopeReleaseMs, from.envelopeReleaseMs);
    put(to.envelopeShape, from.envelopeShape);
    put(to.hold, from.hold);
    put(to.captureLength, from.captureLength);
    put(to.dryMode, from.dryMode);
}

void copyReverse(const ReversePreset& from, Iterum::ReverseParams& to) {
    put(to.chunkSize, from.chunkSize);
    put(to.timeMode, from.timeMode);
    put(to.noteValue, from.noteValue);
    put(to.crossfade, from.crossfade);
    put(to.playbackMode, from.playbackMode);
    put(to.feedback, from.feedback);
    put(to.filterEnabled, from.filterEnabled);
    put(to.filterCutoff, from.filterCutoff);
    put(to.filterType, from.filterType);
    put(to.dryWet, from.dryWet);
}

void copyShimmer(const ShimmerPreset& from, Iterum::ShimmerParams& to) {
    put(to.delayTime, from.delayTime);
    put(to.timeMode, from.timeMode);
    put(to.noteValue, from.noteValue);
    put(to.pitchSemitones, from.pitchSemitones);
    put(to.pitchCents, from.pitchCents);
    put(to.shimmerMix, from.shimmerMix);
    put(to.feedback, from.feedback);
    put(to.diffusionSize, from.diffusionSize);
    put(to.filterEnabled, from.filterEnabled);
    put(to.filterCutoff, from.filterCutoff);
    put(to.dryWet, from.dryWet);
}

void copyTape(const TapePreset& from, Iterum::TapeParams& to) {
    put(to.motorSpeed, from.motorSpeed);
    put(to.motorInertia, from.motorInertia);
    put(to.wear, from.wear);
    put(to.saturation, from.saturation);
    put(to.age, from.age);
    put(to.spliceEnabled, from.spliceEnabled);
    put(to.spliceIntensity, from.spliceIntensity);
    put(to.feedback, from.feedback);
    put(to.mix, from.mix);
    put(to.head1Enabled, from.head1Enabled);
    put(to.head2Enabled, from.head2Enabled);
    put(to.head3Enabled, from.head3Enabled);
    put(to.head1Level, from.head1Level);
    put(to.head2Level, from.head2Level);
    put(to.head3Level, from.head3Level);
    put(to.head1Pan, from.head1Pan);
    put(to.head2Pan, from.head2Pan);
    put(to.head3Pan, from.head3Pan);
    put(to.timeMode, from.timeMode);
    put(to.noteValue, from.noteValue);
}

void copyBBD(const BBDPreset& from, Iterum::BBDParams& to) {
    put(to.delayTime, from.delayTime);
    put(to.timeMode, from.timeMode);
    put(to.noteValue, from.noteValue);
    put(to.feedback, from.feedback);
    put(to.modulationDepth, from.modulationDepth);
    put(to.modulationRate, from.modulationRate);
    put(to.age, from.age);
    put(to.era, from.era);
    put(to.mix, from.mix);
}

void copyDigital(const DigitalPreset& from, Iterum::DigitalParams& to) {
    put(to.delayTime, from.delayTime);
    put(to.timeMode, from.timeMode);
    put(to.noteValue, from.noteValue);
    put(to.feedback, from.feedback);
    put(to.limiterCharacter, from.limiterCharacter);
    put(to.era, from.era);
    put(to.age, from.age);
    put(to.modulationDepth, from.modulationDepth);
    put(to.modulationRate, from.modulationRate);
    put(to.modulationWaveform, from.modulationWaveform);
    put(to.mix, from.mix);
    put(to.width, from.width);
    put(to.wavefoldAmount, from.wavefoldAmount);
    put(to.wavefoldType, from.wavefoldType);
    put(to.wavefoldSymmetry, from.wavefoldSymmetry);
}

void copyPingPong(const PingPongPreset& from, Iterum::PingPongParams& to) {
    put(to.delayTime, from.delayTime);
    put(to.timeMode, from.timeMode);
    put(to.noteValue, from.noteValue);
    put(to.lrRatio, from.lrRatio);
    put(to.feedback, from.feedback);
    put(to.crossFeedback, from.crossFeedback);
    put(to.width, from.width);
    put(to.modulationDepth, from.modulationDepth);
    put(to.modulationRate, from.modulationRate);
    put(to.mix, from.mix);
}

void copyMultiTap(const MultiTapPreset& from, Iterum::MultiTapParams& to) {
    put(to.noteValue, from.noteValue);
    put(to.noteModifier, from.noteModifier);
    put(to.timingPattern, from.timingPattern);
    put(to.spatialPattern, from.spatialPattern);
    put(to.tapCount, from.tapCount);
    put(to.feedback, from.feedback);
    put(to.feedbackLPCutoff, from.feedbackLPCutoff);
    put(to.feedbackHPCutoff, from.feedbackHPCutoff);
    put(to.morphTime, from.morphTime);
    put(to.dryWet, from.dryWet);
    for (size_t i = 0; i < std::size(from.customTimeRatios); ++i) {
        put(to.customTimeRatios[i], from.customTimeRatios[i]);
    }
    for (size_t i = 0; i < std::size(from.customLevels); ++i) {
        put(to.customLevels[i], from.customLevels[i]);
    }
    put(to.snapDivision, from.snapDivision);
    put(to.customLength, from.customLength);
}

/// The preset's component state: what the real Processor's getState returns after loading the definition.
bool buildComponentState(const PresetDef& preset, std::vector<uint8_t>& out, std::string& why) {
    using namespace Steinberg;
    out.clear();

    auto granular = std::make_unique<Iterum::GranularParams>();
    auto spectral = std::make_unique<Iterum::SpectralParams>();
    auto freeze = std::make_unique<Iterum::FreezeParams>();
    auto reverse = std::make_unique<Iterum::ReverseParams>();
    auto shimmer = std::make_unique<Iterum::ShimmerParams>();
    auto tape = std::make_unique<Iterum::TapeParams>();
    auto bbd = std::make_unique<Iterum::BBDParams>();
    auto digital = std::make_unique<Iterum::DigitalParams>();
    auto pingPong = std::make_unique<Iterum::PingPongParams>();
    auto multiTap = std::make_unique<Iterum::MultiTapParams>();
    copyGranular(preset.granular, *granular);
    copySpectral(preset.spectral, *spectral);
    copyFreeze(preset.freeze, *freeze);
    copyReverse(preset.reverse, *reverse);
    copyShimmer(preset.shimmer, *shimmer);
    copyTape(preset.tape, *tape);
    copyBBD(preset.bbd, *bbd);
    copyDigital(preset.digital, *digital);
    copyPingPong(preset.pingpong, *pingPong);
    copyMultiTap(preset.multitap, *multiTap);

    MemoryStream encoded;
    if (Iterum::writeComponentState({.gain = preset.gain,
                                     .mode = static_cast<int32>(preset.mode),
                                     .granular = *granular,
                                     .spectral = *spectral,
                                     .freeze = *freeze,
                                     .reverse = *reverse,
                                     .shimmer = *shimmer,
                                     .tape = *tape,
                                     .bbd = *bbd,
                                     .digital = *digital,
                                     .pingPong = *pingPong,
                                     .multiTap = *multiTap},
                                    &encoded) != kResultOk) {
        why = "writeComponentState failed";
        return false;
    }
    encoded.seek(0, IBStream::kIBSeekSet, nullptr);

    constexpr int32 kBlock = 256;
    Iterum::Processor processor;
    if (processor.initialize(nullptr) != kResultOk) {
        why = "Processor::initialize failed";
        return false;
    }
    Vst::ProcessSetup setup{};
    setup.processMode = Vst::kRealtime;
    setup.symbolicSampleSize = Vst::kSample32;
    setup.sampleRate = 48000.0;
    setup.maxSamplesPerBlock = kBlock;
    bool ok = processor.setupProcessing(setup) == kResultOk &&
              processor.setActive(static_cast<TBool>(true)) == kResultOk;
    if (ok && processor.setState(&encoded) != kResultOk) {
        why = "Processor::setState refused the definition";
        ok = false;
    }
    if (ok) {
        std::vector<float> inL(kBlock, 0.0f), inR(kBlock, 0.0f), outL(kBlock, 0.0f), outR(kBlock, 0.0f);
        float* inChannels[2] = {inL.data(), inR.data()};
        float* outChannels[2] = {outL.data(), outR.data()};
        Vst::AudioBusBuffers in{};
        in.numChannels = 2;
        in.channelBuffers32 = inChannels;
        Vst::AudioBusBuffers outBus{};
        outBus.numChannels = 2;
        outBus.channelBuffers32 = outChannels;
        Vst::ProcessData data{};
        data.processMode = Vst::kRealtime;
        data.symbolicSampleSize = Vst::kSample32;
        data.numSamples = kBlock;
        data.numInputs = 1;
        data.inputs = &in;
        data.numOutputs = 1;
        data.outputs = &outBus;
        if (processor.process(data) != kResultOk) {
            why = "Processor::process failed";
            ok = false;
        }
    }
    if (ok) {
        MemoryStream saved;
        if (processor.getState(&saved) != kResultOk) {
            why = "Processor::getState failed";
            ok = false;
        } else {
            const auto* bytes = reinterpret_cast<const uint8_t*>(saved.getData());
            out.assign(bytes, bytes + saved.getSize());
            // The processor may normalize a definition on load (a clamp, a forced mode); say so, never hide it.
            const auto* def = reinterpret_cast<const uint8_t*>(encoded.getData());
            const std::vector<uint8_t> asDefined(def, def + encoded.getSize());
            if (asDefined != out) {
                const auto at = std::mismatch(asDefined.begin(), asDefined.end(), out.begin(), out.end());
                std::cerr << "NOTE: " << preset.name << ": the processor changed the definition, first at byte "
                          << (at.first - asDefined.begin()) << std::endl;
            }
        }
    }
    processor.setActive(static_cast<TBool>(false));
    processor.terminate();
    return ok;
}

// ==============================================================================
// VST3 Preset File Format
// ==============================================================================
// Based on Steinberg VST3 SDK PresetFile implementation.
// Format (from SDK source):
//   Header (48 bytes):
//     - kChunkID "VST3" (4 bytes)
//     - kFormatVersion (4 bytes) = 1
//     - kClassID (32 bytes) = ASCII FUID
//     - listOffset (8 bytes) = offset to chunk list
//   Chunk data section (variable):
//     - Raw chunk data concatenated
//   Chunk list (at listOffset):
//     - Each entry: ChunkID (4) + offset (8) + size (8) = 20 bytes
// ==============================================================================

// Processor FUID from plugin_ids.h: FUID(0x12345678, 0x12345678, 0x12345678, 0x12345678)
// VST3 FUID format stores 4 uint32 values.
// As ASCII hex for preset file, each byte is 2 hex chars = 32 chars total.
// FUID(0x12345678, 0x12345678, 0x12345678, 0x12345678) as raw bytes (big-endian):
//   12345678 12345678 12345678 12345678
// But the actual plugin_ids.h shows placeholder values. The ASCII format is:
//   4 x uint32 printed as 8-char hex each = 32 chars
const char kClassIdAscii[33] = "12345678123456781234567812345678";  // 32 chars + null

void writeLE32(std::ofstream& f, uint32_t val) {
    f.write(reinterpret_cast<const char*>(&val), 4);
}

void writeLE64(std::ofstream& f, int64_t val) {
    f.write(reinterpret_cast<const char*>(&val), 8);
}

bool writeVstPreset(const std::filesystem::path& path,
                    const std::vector<uint8_t>& componentState,
                    const PresetDef& preset) {
    std::ofstream f(path, std::ios::binary);
    if (!f) {
        std::cerr << "Failed to create: " << path << std::endl;
        return false;
    }

    // Layout:
    // [0-3]   "VST3" magic
    // [4-7]   version = 1
    // [8-39]  class ID (32 ASCII chars)
    // [40-47] list offset (int64) -> points to chunk list
    // [48...] component state data
    // [48+N]  chunk list entries

    const int64_t kHeaderSize = 48;  // 4 + 4 + 32 + 8

    int64_t compDataOffset = kHeaderSize;
    int64_t compDataSize = static_cast<int64_t>(componentState.size());
    int64_t listOffset = compDataOffset + compDataSize;

    // === Write Header ===
    f.write("VST3", 4);              // Magic
    writeLE32(f, 1);                 // Version
    f.write(kClassIdAscii, 32);      // Class ID (32 ASCII hex chars)
    writeLE64(f, listOffset);        // Offset to chunk list

    // === Write Component State Data ===
    f.write(reinterpret_cast<const char*>(componentState.data()), compDataSize);

    // === Write Chunk List ===
    // Format: "List" header + entry count + entries
    // Each entry: ChunkID (4) + offset (8) + size (8)
    f.write("List", 4);              // Chunk list header ID
    writeLE32(f, 1);                 // Entry count = 1
    f.write("Comp", 4);              // Entry 1: Chunk ID (component state)
    writeLE64(f, compDataOffset);    // Entry 1: Data offset
    writeLE64(f, compDataSize);      // Entry 1: Data size

    f.close();
    return true;
}

// ==============================================================================
// Preset Definitions - 10 per mode
// ==============================================================================

std::vector<PresetDef> createAllPresets() {
    std::vector<PresetDef> presets;

    // =========================================================================
    // GRANULAR MODE (0) - Experimental, Vocals, Pads
    // =========================================================================
    {
        PresetDef p; p.mode = DelayMode::Granular; p.category = "Ambient";
        p.name = "Cloud Nine";
        p.granular = {150.0f, 20.0f, 300.0f, 0.0f, 2.0f, 0.3f, 0.5f, 0.1f, 0, 0.4f, 0.5f, 1, 1, 10, 0.2f, 0, 0.7f, 0.8f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Granular; p.category = "Drums";
        p.name = "Stutter Step";
        p.granular = {30.0f, 40.0f, 125.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0.2f, 0.5f, 0, 1, 10, 0.0f, 0, 0.3f, 0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Granular; p.category = "Experimental";
        p.name = "Frozen Moment";
        p.granular = {200.0f, 15.0f, 500.0f, 0.0f, 0.0f, 0.5f, 0.3f, 0.0f, 0, 0.8f, 0.5f, 1, 1, 10, 0.1f, 0, 0.8f, 0.6f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Granular; p.category = "Experimental";
        p.name = "Grain Storm";
        p.granular = {50.0f, 50.0f, 200.0f, -12.0f, 12.0f, 0.8f, 0.9f, 0.5f, 0, 0.6f, 0.5f, 2, 1, 10, 0.5f, 0, 0.4f, 1.0f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Granular; p.category = "Vocals";
        p.name = "Whisper Trail";
        p.granular = {80.0f, 8.0f, 400.0f, 0.0f, 0.5f, 0.1f, 0.2f, 0.0f, 0, 0.3f, 0.5f, 1, 1, 10, 0.05f, 0, 0.6f, 0.4f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Granular; p.category = "Experimental";
        p.name = "Time Warp";
        p.granular = {300.0f, 5.0f, 1000.0f, -24.0f, 0.0f, 0.2f, 0.0f, 0.3f, 0, 0.5f, 0.5f, 1, 1, 10, 0.0f, 0, 0.9f, 0.3f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Granular; p.category = "Rhythmic";
        p.name = "Grain Cascade";
        p.granular = {60.0f, 25.0f, 250.0f, 0.0f, 0.0f, 0.0f, 0.7f, 0.0f, 0, 0.45f, 0.5f, 0, 1, 10, 0.0f, 0, 0.5f, 0.7f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Granular; p.category = "Lo-Fi";
        p.name = "Lo-Fi Clouds";
        p.granular = {120.0f, 12.0f, 350.0f, 0.0f, 1.0f, 0.4f, 0.3f, 0.2f, 0, 0.35f, 0.5f, 1, 1, 10, 0.3f, 0, 0.8f, 0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Granular; p.category = "Experimental";
        p.name = "Micro Slice";
        p.granular = {10.0f, 50.0f, 100.0f, 0.0f, 3.0f, 0.0f, 0.4f, 0.0f, 0, 0.1f, 0.5f, 0, 1, 10, 0.0f, 0, 0.2f, 0.6f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Granular; p.category = "Ambient";
        p.name = "Ambient Drift";
        p.granular = {250.0f, 6.0f, 800.0f, 0.0f, 0.5f, 0.6f, 0.4f, 0.15f, 0, 0.55f, 0.5f, 1, 1, 10, 0.15f, 0, 0.85f, 0.7f};
        presets.push_back(p);
    }

    // =========================================================================
    // SPECTRAL MODE (1) - Pads, Experimental, Ambient
    // =========================================================================
    {
        PresetDef p; p.mode = DelayMode::Spectral; p.category = "Ambient";
        p.name = "Prism";
        p.spectral = {1024, 300.0f, 500.0f, 0, 0.3f, 0.0f, 0, 0.4f, 0.5f, 0, 0.6f, 1, 10};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Spectral; p.category = "Experimental";
        p.name = "Frequency Cascade";
        p.spectral = {2048, 200.0f, 800.0f, 1, 0.4f, 0.3f, 0, 0.3f, 0.5f, 1, 0.5f, 1, 10};
        // +2.66 dB: the Stereo Width fix (2026-11-13) left it 2.66 dB quieter
        p.gain = 1.3583f;
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Spectral; p.category = "Ambient";
        p.name = "Crystal Diffusion";
        p.spectral = {1024, 400.0f, 300.0f, 2, 0.25f, 0.0f, 0, 0.7f, 0.5f, 0, 0.4f, 1, 10};
        // +0.96 dB: the Stereo Width fix (2026-11-13) left it 0.96 dB quieter
        p.gain = 1.1169f;
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Spectral; p.category = "Experimental";
        p.name = "Spectral Freeze";
        p.spectral = {4096, 500.0f, 200.0f, 0, 0.6f, 0.0f, 1, 0.5f, 0.5f, 0, 0.3f, 1, 10};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Spectral; p.category = "Creative";
        p.name = "Resonant Sweep";
        p.spectral = {1024, 350.0f, 600.0f, 0, 0.7f, 0.5f, 0, 0.2f, 0.5f, 1, 0.5f, 1, 10};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Spectral; p.category = "Subtle";
        p.name = "Ghost Frequencies";
        p.spectral = {512, 250.0f, 100.0f, 0, 0.15f, 0.0f, 0, 0.1f, 0.5f, 0, 0.2f, 1, 10};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Spectral; p.category = "Experimental";
        p.name = "Rainbow Scatter";
        p.spectral = {2048, 300.0f, 1500.0f, 2, 0.35f, 0.0f, 0, 0.6f, 0.5f, 0, 1.0f, 1, 10};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Spectral; p.category = "Stereo";
        p.name = "Mono to Wide";
        p.spectral = {1024, 200.0f, 400.0f, 0, 0.2f, 0.0f, 0, 0.3f, 0.5f, 0, 1.0f, 1, 10};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Spectral; p.category = "Bass";
        p.name = "Low End Spread";
        p.spectral = {4096, 400.0f, 300.0f, 0, 0.3f, -0.6f, 0, 0.2f, 0.5f, 1, 0.3f, 1, 10};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Spectral; p.category = "Creative";
        p.name = "Treble Trail";
        p.spectral = {1024, 350.0f, 500.0f, 1, 0.4f, 0.7f, 0, 0.4f, 0.5f, 0, 0.5f, 1, 10};
        presets.push_back(p);
    }

    // =========================================================================
    // SHIMMER MODE (2) - Vocals, Ambient, Guitars
    // Note: diffusionAmount removed from struct - diffusion is always 100%
    // =========================================================================
    {
        PresetDef p; p.mode = DelayMode::Shimmer; p.category = "Ambient";
        p.name = "Heavenly";
        p.shimmer = {800.0f, 12.0f, 0.0f, 1.0f, 0.6f, 50.0f, 0, 4000.0f, 0.5f, 1, 16};  // 1/2
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Shimmer; p.category = "Dark";
        p.name = "Octave Below";
        p.shimmer = {600.0f, -12.0f, 0.0f, 1.0f, 0.5f, 60.0f, 0, 4000.0f, 0.5f, 1, 15};  // 1/2T
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Shimmer; p.category = "Creative";
        p.name = "Fifth Up";
        p.shimmer = {500.0f, 7.0f, 0.0f, 0.8f, 0.45f, 45.0f, 0, 4000.0f, 0.5f, 1, 13};  // 1/4
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Shimmer; p.category = "Ambient";
        p.name = "Cathedral";
        p.shimmer = {1500.0f, 12.0f, 0.0f, 1.0f, 0.75f, 70.0f, 0, 4000.0f, 0.5f, 1, 19};  // 1/1
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Shimmer; p.category = "Vocals";
        p.name = "Subtle Shine";
        p.shimmer = {400.0f, 12.0f, 0.0f, 0.4f, 0.3f, 40.0f, 0, 4000.0f, 0.5f, 1, 13};  // 1/4
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Shimmer; p.category = "Dark";
        p.name = "Dark Shimmer";
        p.shimmer = {700.0f, 12.0f, 0.0f, 1.0f, 0.55f, 55.0f, 1, 2000.0f, 0.5f, 1, 15};  // 1/2T
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Shimmer; p.category = "Bright";
        p.name = "Bright Stars";
        p.shimmer = {600.0f, 12.0f, 0.0f, 1.0f, 0.5f, 50.0f, 1, 8000.0f, 0.5f, 1, 15};  // 1/2T
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Shimmer; p.category = "Experimental";
        p.name = "Infinite Rise";
        p.shimmer = {1000.0f, 12.0f, 0.0f, 1.0f, 0.9f, 65.0f, 0, 4000.0f, 0.5f, 1, 16};  // 1/2
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Shimmer; p.category = "Creative";
        p.name = "Detune Wash";
        p.shimmer = {550.0f, 0.0f, 15.0f, 0.7f, 0.4f, 50.0f, 0, 4000.0f, 0.5f, 1, 13};  // 1/4
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Shimmer; p.category = "Vocals";
        p.name = "Vocal Halo";
        p.shimmer = {450.0f, 12.0f, 0.0f, 0.6f, 0.35f, 45.0f, 1, 6000.0f, 0.5f, 1, 13};  // 1/4
        presets.push_back(p);
    }

    // =========================================================================
    // TAPE MODE (3) - Drums, Bass, Vintage
    // =========================================================================
    {
        PresetDef p; p.mode = DelayMode::Tape; p.category = "Vintage";
        p.name = "Worn Cassette";
        p.tape = {0.98f, 0.6f, 0.7f, 0.4f, 0.8f, 0, 0.5f, 0.35f, 0.5f, 1, 1.0f, 0.0f, 0, 0.7f, -0.5f, 0, 0.5f, 0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Tape; p.category = "Clean";
        p.name = "Studio Reel";
        p.tape = {1.0f, 0.3f, 0.1f, 0.2f, 0.1f, 0, 0.5f, 0.4f, 0.5f, 1, 1.0f, 0.0f, 0, 0.7f, -0.5f, 0, 0.5f, 0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Tape; p.category = "Lo-Fi";
        p.name = "VHS Memory";
        p.tape = {0.95f, 0.7f, 0.85f, 0.5f, 0.9f, 1, 0.3f, 0.3f, 0.5f, 1, 1.0f, 0.0f, 0, 0.7f, -0.5f, 0, 0.5f, 0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Tape; p.category = "Classic";
        p.name = "Slapback Echo";
        p.tape = {1.0f, 0.2f, 0.15f, 0.25f, 0.2f, 0, 0.5f, 0.1f, 0.5f, 1, 1.0f, 0.0f, 0, 0.7f, -0.5f, 0, 0.5f, 0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Tape; p.category = "Warm";
        p.name = "Tape Saturation";
        p.tape = {1.0f, 0.4f, 0.3f, 0.7f, 0.4f, 0, 0.5f, 0.45f, 0.5f, 1, 1.0f, 0.0f, 0, 0.7f, -0.5f, 0, 0.5f, 0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Tape; p.category = "Experimental";
        p.name = "Splice Madness";
        p.tape = {0.9f, 0.5f, 0.5f, 0.3f, 0.6f, 1, 0.9f, 0.4f, 0.5f, 1, 1.0f, 0.0f, 1, 0.8f, -0.7f, 1, 0.6f, 0.7f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Tape; p.category = "Dub";
        p.name = "Vintage Dub";
        p.tape = {0.97f, 0.55f, 0.45f, 0.35f, 0.55f, 0, 0.5f, 0.65f, 0.5f, 1, 1.0f, 0.0f, 1, 0.7f, 0.6f, 0, 0.5f, -0.6f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Tape; p.category = "Drums";
        p.name = "Lo-Fi Groove";
        p.tape = {1.0f, 0.35f, 0.4f, 0.45f, 0.5f, 0, 0.5f, 0.25f, 0.5f, 1, 1.0f, 0.0f, 0, 0.7f, -0.5f, 0, 0.5f, 0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Tape; p.category = "Bass";
        p.name = "Warm Bass";
        p.tape = {1.0f, 0.4f, 0.2f, 0.5f, 0.3f, 0, 0.5f, 0.3f, 0.5f, 1, 1.0f, 0.0f, 0, 0.7f, -0.5f, 0, 0.5f, 0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Tape; p.category = "Vintage";
        p.name = "Old Radio";
        p.tape = {0.92f, 0.65f, 0.8f, 0.55f, 0.95f, 1, 0.2f, 0.2f, 0.5f, 1, 1.0f, 0.0f, 0, 0.7f, -0.5f, 0, 0.5f, 0.5f};
        presets.push_back(p);
    }

    // =========================================================================
    // BBD MODE (4) - Guitars, Synths, Vintage
    // =========================================================================
    {
        PresetDef p; p.mode = DelayMode::BBD; p.category = "Classic";
        p.name = "Classic Chorus";
        p.bbd = {20.0f, 0.0f, 0.5f, 0.8f, 0.2f, 1, 0.5f, 1, 4};  // 1/32 (chorus)
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::BBD; p.category = "Vintage";
        p.name = "Space Echo";
        p.bbd = {350.0f, 0.5f, 0.3f, 0.4f, 0.5f, 0, 0.5f, 1, 12};  // 1/4T
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::BBD; p.category = "Warm";
        p.name = "Analog Dreams";
        p.bbd = {280.0f, 0.45f, 0.4f, 0.6f, 0.4f, 1, 0.5f, 1, 10};  // 1/8
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::BBD; p.category = "Dark";
        p.name = "Dark Bucket";
        p.bbd = {400.0f, 0.55f, 0.25f, 0.3f, 0.7f, 0, 0.5f, 1, 13};  // 1/4
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::BBD; p.category = "Creative";
        p.name = "Vintage Flange";
        p.bbd = {8.0f, 0.3f, 0.7f, 0.2f, 0.3f, 0, 0.5f, 1, 4};  // 1/32 (flange)
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::BBD; p.category = "Clean";
        p.name = "Clean Repeat";
        p.bbd = {300.0f, 0.4f, 0.1f, 0.5f, 0.1f, 2, 0.5f, 1, 12};  // 1/4T
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::BBD; p.category = "Lo-Fi";
        p.name = "Murky Depths";
        p.bbd = {450.0f, 0.6f, 0.35f, 0.25f, 0.9f, 0, 0.5f, 1, 13};  // 1/4
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::BBD; p.category = "Stereo";
        p.name = "Subtle Widen";
        p.bbd = {25.0f, 0.0f, 0.3f, 1.2f, 0.15f, 1, 0.5f, 1, 4};  // 1/32 (widening)
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::BBD; p.category = "Drums";
        p.name = "Drum Pocket";
        p.bbd = {120.0f, 0.2f, 0.15f, 0.7f, 0.25f, 1, 0.5f, 1, 7};  // 1/16
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::BBD; p.category = "Synth";
        p.name = "Synth Lead";
        p.bbd = {220.0f, 0.35f, 0.25f, 0.5f, 0.35f, 1, 0.5f, 1, 10};  // 1/8
        presets.push_back(p);
    }

    // =========================================================================
    // DIGITAL MODE (5) - Clean, Precise, Versatile
    // =========================================================================
    {
        PresetDef p; p.mode = DelayMode::Digital; p.category = "Clean";
        p.name = "Crystal Clear";
        p.digital = {500.0f, 1, 10, 0.4f, 1, 2, 0.0f, 0.0f, 1.0f, 0, 0.5f, 100.0f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Digital; p.category = "Stereo";
        p.name = "Ping Pong Lite";
        p.digital = {375.0f, 1, 10, 0.35f, 1, 2, 0.0f, 0.0f, 1.0f, 0, 0.5f, 150.0f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Digital; p.category = "Ambient";
        p.name = "Long Tail";
        p.digital = {800.0f, 0, 10, 0.7f, 1, 2, 0.0f, 0.0f, 1.0f, 0, 0.5f, 100.0f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Digital; p.category = "Rhythmic";
        p.name = "Rhythmic Sync";
        p.digital = {500.0f, 1, 10, 0.45f, 1, 2, 0.0f, 0.0f, 1.0f, 0, 0.5f, 100.0f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Digital; p.category = "Classic";
        p.name = "Dotted Eighth";
        p.digital = {562.0f, 1, 11, 0.4f, 1, 2, 0.0f, 0.0f, 1.0f, 0, 0.5f, 100.0f};  // 1/8D
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Digital; p.category = "Subtle";
        p.name = "Subtle Room";
        p.digital = {80.0f, 0, 10, 0.15f, 1, 2, 0.0f, 0.0f, 1.0f, 0, 0.5f, 100.0f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Digital; p.category = "Creative";
        p.name = "Modulated Space";
        p.digital = {450.0f, 1, 10, 0.5f, 1, 2, 0.0f, 0.3f, 0.8f, 0, 0.5f, 120.0f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Digital; p.category = "Stereo";
        p.name = "Wide Stereo";
        p.digital = {400.0f, 1, 10, 0.35f, 1, 2, 0.0f, 0.0f, 1.0f, 0, 0.5f, 180.0f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Digital; p.category = "Vocals";
        p.name = "Clean Vocal";
        p.digital = {350.0f, 1, 10, 0.25f, 1, 2, 0.0f, 0.0f, 1.0f, 0, 0.5f, 100.0f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Digital; p.category = "Drums";
        p.name = "Precise Hit";
        p.digital = {125.0f, 1, 9, 0.2f, 1, 2, 0.0f, 0.0f, 1.0f, 0, 0.5f, 100.0f};  // 1/8T
        presets.push_back(p);
    }

    // =========================================================================
    // PINGPONG MODE (6) - Stereo Interest, Guitars, Movement
    // =========================================================================
    {
        PresetDef p; p.mode = DelayMode::PingPong; p.category = "Stereo";
        p.name = "Wide Pong";
        p.pingpong = {500.0f, 1, 10, 0, 0.5f, 1.0f, 200.0f, 0.0f, 1.0f, 0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::PingPong; p.category = "Subtle";
        p.name = "Subtle Bounce";
        p.pingpong = {375.0f, 1, 10, 0, 0.3f, 0.7f, 100.0f, 0.0f, 1.0f, 0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::PingPong; p.category = "Rhythmic";
        p.name = "Rhythmic Tennis";
        p.pingpong = {250.0f, 1, 9, 0, 0.45f, 1.0f, 150.0f, 0.0f, 1.0f, 0.5f};  // 1/8T
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::PingPong; p.category = "Ambient";
        p.name = "Slow Motion";
        p.pingpong = {1000.0f, 0, 10, 0, 0.6f, 1.0f, 180.0f, 0.0f, 1.0f, 0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::PingPong; p.category = "Creative";
        p.name = "Asymmetric";
        p.pingpong = {400.0f, 1, 10, 1, 0.4f, 0.8f, 140.0f, 0.0f, 1.0f, 0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::PingPong; p.category = "Creative";
        p.name = "Modulated Space";
        p.pingpong = {450.0f, 1, 10, 0, 0.5f, 1.0f, 160.0f, 0.4f, 0.6f, 0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::PingPong; p.category = "Drums";
        p.name = "Tight Pocket";
        p.pingpong = {125.0f, 1, 9, 0, 0.25f, 1.0f, 120.0f, 0.0f, 1.0f, 0.5f};  // 1/8T
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::PingPong; p.category = "Guitar";
        p.name = "Guitar Spread";
        p.pingpong = {375.0f, 1, 11, 0, 0.4f, 1.0f, 150.0f, 0.1f, 0.8f, 0.5f};  // 1/8D
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::PingPong; p.category = "Synth";
        p.name = "Synth Panorama";
        p.pingpong = {333.0f, 1, 10, 2, 0.55f, 1.0f, 180.0f, 0.2f, 0.5f, 0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::PingPong; p.category = "Vocals";
        p.name = "Vocal Depth";
        p.pingpong = {300.0f, 1, 10, 0, 0.3f, 0.6f, 80.0f, 0.0f, 1.0f, 0.5f};
        presets.push_back(p);
    }

    // =========================================================================
    // REVERSE MODE (7) - Experimental, Transitions, Ambient
    // =========================================================================
    {
        PresetDef p; p.mode = DelayMode::Reverse; p.category = "Ambient";
        p.name = "Ghostly";
        p.reverse = {400.0f, 0.6f, 0, 0.3f, 0, 4000.0f, 0, 0.5f, 1, 13};  // 1/4
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Reverse; p.category = "Classic";
        p.name = "Backward Glance";
        p.reverse = {500.0f, 0.5f, 0, 0.2f, 0, 4000.0f, 0, 0.5f, 1, 13};  // 1/4
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Reverse; p.category = "Creative";
        p.name = "Swell Up";
        p.reverse = {800.0f, 0.7f, 0, 0.4f, 0, 4000.0f, 0, 0.5f, 1, 16};  // 1/2
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Reverse; p.category = "Experimental";
        p.name = "Alternating Reality";
        p.reverse = {600.0f, 0.55f, 1, 0.35f, 0, 4000.0f, 0, 0.5f, 1, 15};  // 1/2T
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Reverse; p.category = "Experimental";
        p.name = "Random Chaos";
        p.reverse = {450.0f, 0.45f, 2, 0.25f, 0, 4000.0f, 0, 0.5f, 1, 13};  // 1/4
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Reverse; p.category = "Dark";
        p.name = "Filtered Ghost";
        p.reverse = {550.0f, 0.55f, 0, 0.4f, 1, 2500.0f, 0, 0.5f, 1, 13};  // 1/4
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Reverse; p.category = "Rhythmic";
        p.name = "Short Flip";
        p.reverse = {200.0f, 0.4f, 0, 0.15f, 0, 4000.0f, 0, 0.5f, 1, 10};  // 1/8
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Reverse; p.category = "Ambient";
        p.name = "Long Tail Reverse";
        p.reverse = {1200.0f, 0.65f, 0, 0.5f, 0, 4000.0f, 0, 0.5f, 1, 19};  // 1/1
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Reverse; p.category = "Drums";
        p.name = "Drum Reverse";
        p.reverse = {300.0f, 0.35f, 0, 0.1f, 0, 4000.0f, 0, 0.5f, 1, 12};  // 1/4T
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Reverse; p.category = "Vocals";
        p.name = "Vocal Spirit";
        p.reverse = {700.0f, 0.6f, 0, 0.35f, 1, 5000.0f, 0, 0.5f, 1, 15};  // 1/2T
        presets.push_back(p);
    }

    // =========================================================================
    // MULTITAP MODE (8) - Rhythmic Interest, Complex Delays
    // New struct: noteValue, noteModifier, timingPattern, spatialPattern, tapCount,
    //             feedback, lpCutoff, hpCutoff, morphTime, dryWet,
    //             customTimeRatios[16], customLevels[16], snapDivision
    // =========================================================================
    {
        PresetDef p; p.mode = DelayMode::MultiTap; p.category = "Rhythmic";
        p.name = "Cascading Echoes";
        p.multitap.noteValue = 2;           // Quarter
        p.multitap.noteModifier = 0;        // None
        p.multitap.timingPattern = 3;       // Eighth
        p.multitap.spatialPattern = 0;      // Cascade
        p.multitap.tapCount = 6;
        p.multitap.feedback = 0.4f;
        p.multitap.feedbackLPCutoff = 20000.0f;
        p.multitap.feedbackHPCutoff = 20.0f;
        p.multitap.morphTime = 500.0f;
        p.multitap.dryWet = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::MultiTap; p.category = "Creative";
        p.name = "Golden Ratio";
        p.multitap.noteValue = 2;           // Quarter
        p.multitap.noteModifier = 0;        // None
        p.multitap.timingPattern = 14;      // Golden Ratio
        p.multitap.spatialPattern = 2;      // Centered
        p.multitap.tapCount = 8;
        p.multitap.feedback = 0.45f;
        p.multitap.feedbackLPCutoff = 20000.0f;
        p.multitap.feedbackHPCutoff = 20.0f;
        p.multitap.morphTime = 500.0f;
        p.multitap.dryWet = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::MultiTap; p.category = "Creative";
        p.name = "Fibonacci Rhythm";
        p.multitap.noteValue = 2;           // Quarter
        p.multitap.noteModifier = 0;        // None
        p.multitap.timingPattern = 15;      // Fibonacci
        p.multitap.spatialPattern = 3;      // Widening
        p.multitap.tapCount = 5;
        p.multitap.feedback = 0.5f;
        p.multitap.feedbackLPCutoff = 20000.0f;
        p.multitap.feedbackHPCutoff = 20.0f;
        p.multitap.morphTime = 500.0f;
        p.multitap.dryWet = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::MultiTap; p.category = "Stereo";
        p.name = "Wide Taps";
        p.multitap.noteValue = 2;           // Quarter
        p.multitap.noteModifier = 1;        // Triplet
        p.multitap.timingPattern = 2;       // Quarter
        p.multitap.spatialPattern = 1;      // Alternating
        p.multitap.tapCount = 4;
        p.multitap.feedback = 0.35f;
        p.multitap.feedbackLPCutoff = 20000.0f;
        p.multitap.feedbackHPCutoff = 20.0f;
        p.multitap.morphTime = 500.0f;
        p.multitap.dryWet = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::MultiTap; p.category = "Drums";
        p.name = "Tight Pocket";
        p.multitap.noteValue = 4;           // 16th
        p.multitap.noteModifier = 0;        // None
        p.multitap.timingPattern = 4;       // 16th
        p.multitap.spatialPattern = 2;      // Centered
        p.multitap.tapCount = 3;
        p.multitap.feedback = 0.2f;
        p.multitap.feedbackLPCutoff = 15000.0f;
        p.multitap.feedbackHPCutoff = 100.0f;
        p.multitap.morphTime = 300.0f;
        p.multitap.dryWet = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::MultiTap; p.category = "Dub";
        p.name = "Dub Echoes";
        p.multitap.noteValue = 2;           // Quarter
        p.multitap.noteModifier = 0;        // None
        p.multitap.timingPattern = 2;       // Quarter
        p.multitap.spatialPattern = 0;      // Cascade
        p.multitap.tapCount = 4;
        p.multitap.feedback = 0.6f;
        p.multitap.feedbackLPCutoff = 8000.0f;
        p.multitap.feedbackHPCutoff = 80.0f;
        p.multitap.morphTime = 600.0f;
        p.multitap.dryWet = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::MultiTap; p.category = "Rhythmic";
        p.name = "Sixteenth Grid";
        p.multitap.noteValue = 4;           // 16th
        p.multitap.noteModifier = 0;        // None
        p.multitap.timingPattern = 4;       // 16th
        p.multitap.spatialPattern = 2;      // Centered
        p.multitap.tapCount = 8;
        p.multitap.feedback = 0.3f;
        p.multitap.feedbackLPCutoff = 20000.0f;
        p.multitap.feedbackHPCutoff = 20.0f;
        p.multitap.morphTime = 400.0f;
        p.multitap.dryWet = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::MultiTap; p.category = "Ambient";
        p.name = "Slow Buildup";
        p.multitap.noteValue = 1;           // Half
        p.multitap.noteModifier = 0;        // None
        p.multitap.timingPattern = 16;      // Exponential
        p.multitap.spatialPattern = 4;      // Decaying
        p.multitap.tapCount = 12;
        p.multitap.feedback = 0.55f;
        p.multitap.feedbackLPCutoff = 12000.0f;
        p.multitap.feedbackHPCutoff = 40.0f;
        p.multitap.morphTime = 800.0f;
        p.multitap.dryWet = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::MultiTap; p.category = "Stereo";
        p.name = "Alternating Stereo";
        p.multitap.noteValue = 2;           // Quarter
        p.multitap.noteModifier = 1;        // Triplet
        p.multitap.timingPattern = 3;       // Eighth
        p.multitap.spatialPattern = 1;      // Alternating
        p.multitap.tapCount = 6;
        p.multitap.feedback = 0.4f;
        p.multitap.feedbackLPCutoff = 20000.0f;
        p.multitap.feedbackHPCutoff = 20.0f;
        p.multitap.morphTime = 500.0f;
        p.multitap.dryWet = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::MultiTap; p.category = "Experimental";
        p.name = "Prime Numbers";
        p.multitap.noteValue = 2;           // Quarter
        p.multitap.noteModifier = 0;        // None
        p.multitap.timingPattern = 17;      // Primes
        p.multitap.spatialPattern = 2;      // Centered
        p.multitap.tapCount = 7;
        p.multitap.feedback = 0.45f;
        p.multitap.feedbackLPCutoff = 20000.0f;
        p.multitap.feedbackHPCutoff = 20.0f;
        p.multitap.morphTime = 500.0f;
        p.multitap.dryWet = 0.5f;
        presets.push_back(p);
    }

    // =========================================================================
    // FREEZE MODE (9) - Pattern Freeze (spec 069), redesigned for the capture engine of
    // specs/iterum-freeze/design.md (2026-10-29). Every preset sets Hold, Capture and Dry explicitly.
    // Pattern types: 0=Euclidean, 1=GranularScatter, 2=HarmonicDrones, 3=NoiseBursts
    // =========================================================================
    {
        // Tresillo stutter of the previous bar's downbeat over the live input
        PresetDef p; p.mode = DelayMode::Freeze; p.category = "Rhythmic";
        p.name = "Euclidean Pulse";
        p.freeze.dryWet = 1.0f;  // Insert at 100 %: each slice replaces the input while it plays
        p.freeze.dryMode = 1;  // Insert
        p.freeze.captureLength = 2;  // 1/1
        p.freeze.hold = 0;  // Off
        p.freeze.patternType = 0;  // Euclidean
        p.freeze.sliceLengthMs = 150.0f;
        p.freeze.sliceMode = 0;  // Fixed
        p.freeze.euclideanSteps = 8;
        p.freeze.euclideanHits = 3;
        p.freeze.euclideanRotation = 0;
        p.freeze.patternRate = 10;  // 1/8 note
        p.freeze.envelopeAttackMs = 5.0f;
        p.freeze.envelopeReleaseMs = 80.0f;
        p.freeze.envelopeShape = 0;  // Linear
        presets.push_back(p);
    }
    {
        // The held bar re-cut in short slices on a 12-of-32 grid, each slice from its own place in the bar
        PresetDef p; p.mode = DelayMode::Freeze; p.category = "Rhythmic";
        p.name = "Slice Machine";
        p.freeze.dryWet = 1.0f;
        p.freeze.dryMode = 1;  // Insert
        p.freeze.captureLength = 2;  // 1/1
        p.freeze.hold = 0;  // Off
        p.freeze.patternType = 0;  // Euclidean
        p.freeze.sliceLengthMs = 80.0f;
        p.freeze.sliceMode = 1;  // Variable
        p.freeze.euclideanSteps = 32;
        p.freeze.euclideanHits = 12;
        p.freeze.euclideanRotation = 5;
        p.freeze.patternRate = 4;  // 1/32 note
        p.freeze.envelopeAttackMs = 2.0f;
        p.freeze.envelopeReleaseMs = 30.0f;
        p.freeze.envelopeShape = 0;  // Linear
        presets.push_back(p);
    }
    {
        // Beat-repeat roll: every sixteenth replays the previous beat's downbeat
        PresetDef p; p.mode = DelayMode::Freeze; p.category = "Rhythmic";
        p.name = "Stutter Fill";
        p.freeze.dryWet = 1.0f;
        p.freeze.dryMode = 1;  // Insert
        p.freeze.captureLength = 0;  // 1/4: the window is the previous beat
        p.freeze.hold = 0;  // Off
        p.freeze.patternType = 0;  // Euclidean
        p.freeze.sliceLengthMs = 60.0f;
        p.freeze.sliceMode = 0;  // Fixed
        p.freeze.euclideanSteps = 4;
        p.freeze.euclideanHits = 4;
        p.freeze.euclideanRotation = 0;
        p.freeze.patternRate = 7;  // 1/16 note
        p.freeze.envelopeAttackMs = 1.0f;
        p.freeze.envelopeReleaseMs = 20.0f;
        p.freeze.envelopeShape = 0;  // Linear
        presets.push_back(p);
    }
    {
        // Quiet, sparse stutters under the dry
        PresetDef p; p.mode = DelayMode::Freeze; p.category = "Subtle";
        p.name = "Ghost Pattern";
        p.freeze.dryWet = 0.4f;
        p.freeze.dryMode = 1;  // Insert
        p.freeze.captureLength = 2;  // 1/1
        p.freeze.hold = 0;  // Off
        p.freeze.patternType = 0;  // Euclidean
        p.freeze.sliceLengthMs = 100.0f;
        p.freeze.sliceMode = 0;  // Fixed
        p.freeze.euclideanSteps = 16;
        p.freeze.euclideanHits = 5;
        p.freeze.euclideanRotation = 3;
        p.freeze.patternRate = 7;  // 1/16 note
        p.freeze.envelopeAttackMs = 20.0f;
        p.freeze.envelopeReleaseMs = 200.0f;
        p.freeze.envelopeShape = 1;  // Exponential
        presets.push_back(p);
    }
    {
        // A real freeze: Hold is on, so the first bar of music loops whole until Hold is released (wet only)
        PresetDef p; p.mode = DelayMode::Freeze; p.category = "Full";
        p.name = "Total Freeze";
        p.freeze.dryWet = 1.0f;
        p.freeze.dryMode = 0;  // Mix: wet only at 100 % (R10)
        p.freeze.captureLength = 2;  // 1/1
        p.freeze.hold = 1;  // On: waits for the first captured bar
        p.freeze.patternType = 0;  // Euclidean
        p.freeze.sliceLengthMs = 500.0f;
        p.freeze.sliceMode = 1;  // Variable: each quarter plays its own quarter
        p.freeze.euclideanSteps = 4;
        p.freeze.euclideanHits = 4;
        p.freeze.euclideanRotation = 0;
        p.freeze.patternRate = 13;  // 1/4 note
        p.freeze.envelopeAttackMs = 3.0f;
        p.freeze.envelopeReleaseMs = 50.0f;
        p.freeze.envelopeShape = 0;  // Linear
        presets.push_back(p);
    }
    {
        // Dense grain cloud that follows the held bar
        PresetDef p; p.mode = DelayMode::Freeze; p.category = "Ambient";
        p.name = "Granular Cloud";
        p.freeze.dryWet = 0.5f;
        p.freeze.dryMode = 1;  // Insert
        p.freeze.captureLength = 2;  // 1/1
        p.freeze.hold = 0;  // Off
        p.freeze.patternType = 1;  // GranularScatter
        p.freeze.sliceLengthMs = 300.0f;
        p.freeze.sliceMode = 1;  // Variable
        p.freeze.granularDensity = 15.0f;  // 15 grains/sec
        p.freeze.granularPositionJitter = 0.7f;
        p.freeze.granularSizeJitter = 0.4f;
        p.freeze.granularGrainSize = 120.0f;
        p.freeze.envelopeAttackMs = 25.0f;
        p.freeze.envelopeReleaseMs = 150.0f;
        p.freeze.envelopeShape = 0;  // Linear
        presets.push_back(p);
    }
    {
        // Sparse long grains from two bars of memory
        PresetDef p; p.mode = DelayMode::Freeze; p.category = "Ambient";
        p.name = "Scatter Drift";
        p.freeze.dryWet = 0.6f;
        p.freeze.dryMode = 1;  // Insert
        p.freeze.captureLength = 3;  // 2/1
        p.freeze.hold = 0;  // Off
        p.freeze.patternType = 1;  // GranularScatter
        p.freeze.sliceLengthMs = 400.0f;
        p.freeze.sliceMode = 1;  // Variable
        p.freeze.granularDensity = 6.0f;  // Sparse
        p.freeze.granularPositionJitter = 0.9f;
        p.freeze.granularSizeJitter = 0.6f;
        p.freeze.granularGrainSize = 200.0f;
        p.freeze.envelopeAttackMs = 40.0f;
        p.freeze.envelopeReleaseMs = 250.0f;
        p.freeze.envelopeShape = 1;  // Exponential
        presets.push_back(p);
    }
    {
        // Octave pad from the last two bars, following the music
        PresetDef p; p.mode = DelayMode::Freeze; p.category = "Drone";
        p.name = "Harmonic Bed";
        p.freeze.dryWet = 0.6f;
        p.freeze.dryMode = 0;  // Mix
        p.freeze.captureLength = 3;  // 2/1
        p.freeze.hold = 0;  // Off
        p.freeze.patternType = 2;  // HarmonicDrones
        p.freeze.sliceLengthMs = 500.0f;
        p.freeze.sliceMode = 0;  // Fixed
        p.freeze.droneVoiceCount = 3;
        p.freeze.droneInterval = 5;  // Octave
        p.freeze.droneDrift = 0.3f;
        p.freeze.droneDriftRate = 0.3f;
        p.freeze.envelopeAttackMs = 50.0f;
        p.freeze.envelopeReleaseMs = 300.0f;
        p.freeze.envelopeShape = 1;  // Exponential
        presets.push_back(p);
    }
    {
        // Held fifths pad: Hold is on, so the first bar becomes a sustained chord
        PresetDef p; p.mode = DelayMode::Freeze; p.category = "Parallel";
        p.name = "Fifths Drone";
        p.freeze.dryWet = 0.65f;
        p.freeze.dryMode = 0;  // Mix
        p.freeze.captureLength = 2;  // 1/1
        p.freeze.hold = 1;  // On: waits for the first captured bar
        p.freeze.patternType = 2;  // HarmonicDrones
        p.freeze.sliceLengthMs = 600.0f;
        p.freeze.sliceMode = 0;  // Fixed
        p.freeze.droneVoiceCount = 4;
        p.freeze.droneInterval = 4;  // Perfect Fifth
        p.freeze.droneDrift = 0.2f;
        p.freeze.droneDriftRate = 0.2f;  // Very slow
        p.freeze.envelopeAttackMs = 80.0f;
        p.freeze.envelopeReleaseMs = 400.0f;
        p.freeze.envelopeShape = 1;  // Exponential
        presets.push_back(p);
    }
    {
        // Pink noise bursts with a low-pass sweep over the held downbeat
        PresetDef p; p.mode = DelayMode::Freeze; p.category = "Experimental";
        p.name = "Noise Texture";
        p.freeze.dryWet = 0.45f;
        p.freeze.dryMode = 1;  // Insert
        p.freeze.captureLength = 2;  // 1/1
        p.freeze.hold = 0;  // Off
        p.freeze.patternType = 3;  // NoiseBursts
        p.freeze.sliceLengthMs = 200.0f;
        p.freeze.sliceMode = 0;  // Fixed
        p.freeze.noiseColor = 1;  // Pink
        p.freeze.noiseBurstRate = 10;  // 1/8 note
        p.freeze.noiseFilterType = 0;  // LowPass
        p.freeze.noiseFilterCutoff = 3000.0f;
        p.freeze.noiseFilterSweep = 0.6f;
        p.freeze.envelopeAttackMs = 15.0f;
        p.freeze.envelopeReleaseMs = 120.0f;
        p.freeze.envelopeShape = 0;  // Linear
        presets.push_back(p);
    }
    {
        // Sixteenth-note radio-static bursts through a band-pass
        PresetDef p; p.mode = DelayMode::Freeze; p.category = "Creative";
        p.name = "Radio Static";
        p.freeze.dryWet = 0.4f;
        p.freeze.dryMode = 1;  // Insert
        p.freeze.captureLength = 2;  // 1/1
        p.freeze.hold = 0;  // Off
        p.freeze.patternType = 3;  // NoiseBursts
        p.freeze.sliceLengthMs = 150.0f;
        p.freeze.sliceMode = 0;  // Fixed
        p.freeze.noiseColor = 7;  // Radio
        p.freeze.noiseBurstRate = 7;  // 1/16 note
        p.freeze.noiseFilterType = 2;  // BandPass
        p.freeze.noiseFilterCutoff = 5000.0f;
        p.freeze.noiseFilterSweep = 0.8f;
        p.freeze.envelopeAttackMs = 8.0f;
        p.freeze.envelopeReleaseMs = 60.0f;
        p.freeze.envelopeShape = 0;  // Linear
        presets.push_back(p);
    }

    return presets;
}

// ==============================================================================
// Main
// ==============================================================================

int main(int argc, char* argv[]) {
    std::filesystem::path outputDir = "plugins/iterum/resources/presets";

    if (argc > 1) {
        outputDir = argv[1];
    }

    // Create output directory
    std::filesystem::create_directories(outputDir);

    auto presets = createAllPresets();
    int successCount = 0;

    std::cout << "Generating " << presets.size() << " factory presets..." << std::endl;

    for (const auto& preset : presets) {
        // Build component state (the real Processor's getState)
        std::vector<uint8_t> state;
        std::string why;
        if (!buildComponentState(preset, state, why)) {
            std::cerr << "ERROR: " << preset.name << ": " << why << std::endl;
            continue;
        }

        // Mode subdirectory names (must match resources/presets/ structure)
        const char* modeNames[] = {
            "Granular", "Spectral", "Shimmer", "Tape", "BBD",
            "Digital", "PingPong", "Reverse", "MultiTap", "Freeze"
        };

        // Create mode subdirectory path
        auto modeDir = outputDir / modeNames[static_cast<int>(preset.mode)];
        std::filesystem::create_directories(modeDir);

        // Create filename: PresetName.vstpreset (clean name, no mode prefix)
        std::string filename;
        for (char c : preset.name) {
            if (c == ' ') filename += '_';
            else if (std::isalnum(c)) filename += c;
        }
        filename += ".vstpreset";

        auto path = modeDir / filename;

        if (writeVstPreset(path, state, preset)) {
            std::cout << "  Created: " << modeNames[static_cast<int>(preset.mode)] << "/" << filename << std::endl;
            successCount++;
        }
    }

    std::cout << "\nGenerated " << successCount << " of " << presets.size() << " presets." << std::endl;
    std::cout << "Output directory: " << std::filesystem::absolute(outputDir) << std::endl;

    return (successCount == static_cast<int>(presets.size())) ? 0 : 1;
}
