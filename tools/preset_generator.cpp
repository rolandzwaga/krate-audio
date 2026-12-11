// ==============================================================================
// Factory Preset Generator for Iterum
// ==============================================================================
// Generates .vstpreset files for all delay modes with musically useful settings.
// Each preset's Comp chunk is what the shipped Iterum::Processor::getState()
// returns (state-path audit T4, route C); see "Definition -> Processor -> getState".
// ==============================================================================

#include "parameters/component_state.h"  // ${CMAKE_SOURCE_DIR}/plugins/iterum/src
#include "processor/processor.h"

#include "public.sdk/source/common/memorystream.h"

#include <algorithm>
#include <exception>
#include <iostream>
#include <fstream>
#include <iterator>
#include <utility>
#include <vector>
#include <string>
#include <filesystem>
#include <cstdint>
#include <cstring>

// ==============================================================================
// Delay Mode Enum
// ==============================================================================
enum class DelayMode : std::uint8_t {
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
    float pitchSpray = 0.0f;        // 0-1 (x 24 semitones; a preset writes its semitones / 24)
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
    float motorSpeed = 500.0f;      // 20-2000ms (the delay time)
    float motorInertia = 300.0f;    // 100-1000ms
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
    // Sync tail (tape_params.h writeTapeSyncState, after every mode). Without the tail Tape loads on free time.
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
    // Pattern Length tail (multitap_params.h writeMultiTapLengthState). Without the tail: Free.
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

    // Capture tail (freeze_params.h writeFreezeCaptureState, the last fields of the stream). The defaults are what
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
    DelayMode mode = DelayMode::Granular;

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
// A definition is copied into the processor's ComponentState (same names, same
// stored units, no conversion, no clamping), encoded by the processor's writer
// (Iterum::writeComponentState), loaded with Processor::setState, run for
// one block, and saved with Processor::getState. The generator writes no state.

/// Stores @p value into @p to, in the field's own type (an int32 flag becomes a bool, as on load).
template <typename Field, typename Value>
static void put(Field& to, Value value) {
    to = static_cast<Field>(value);
}

static void copyGranular(const GranularPreset& from, Iterum::GranularState& to) {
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

static void copySpectral(const SpectralPreset& from, Iterum::SpectralState& to) {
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

static void copyFreeze(const FreezePreset& from, Iterum::FreezeState& to) {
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

static void copyReverse(const ReversePreset& from, Iterum::ReverseState& to) {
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

static void copyShimmer(const ShimmerPreset& from, Iterum::ShimmerState& to) {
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

static void copyTape(const TapePreset& from, Iterum::TapeState& to) {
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

static void copyBBD(const BBDPreset& from, Iterum::BBDState& to) {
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

static void copyDigital(const DigitalPreset& from, Iterum::DigitalState& to) {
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

static void copyPingPong(const PingPongPreset& from, Iterum::PingPongState& to) {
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

static void copyMultiTap(const MultiTapPreset& from, Iterum::MultiTapState& to) {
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
static bool buildComponentState(const PresetDef& preset, std::vector<uint8_t>& out, std::string& why) {
    using namespace Steinberg;
    out.clear();

    Iterum::ComponentState definition;
    definition.gain = preset.gain;
    definition.mode = static_cast<int32>(preset.mode);
    copyGranular(preset.granular, definition.granular);
    copySpectral(preset.spectral, definition.spectral);
    copyFreeze(preset.freeze, definition.freeze);
    copyReverse(preset.reverse, definition.reverse);
    copyShimmer(preset.shimmer, definition.shimmer);
    copyTape(preset.tape, definition.tape);
    copyBBD(preset.bbd, definition.bbd);
    copyDigital(preset.digital, definition.digital);
    copyPingPong(preset.pingpong, definition.pingPong);
    copyMultiTap(preset.multitap, definition.multiTap);

    MemoryStream encoded;
    if (Iterum::writeComponentState(definition, &encoded) != kResultOk) {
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
        std::vector<float> inL(kBlock, 0.0f);
        std::vector<float> inR(kBlock, 0.0f);
        std::vector<float> outL(kBlock, 0.0f);
        std::vector<float> outR(kBlock, 0.0f);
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
                          << (at.first - asDefined.begin()) << '\n';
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

static void writeLE32(std::ofstream& f, uint32_t val) {
    f.write(reinterpret_cast<const char*>(&val), 4);
}

static void writeLE64(std::ofstream& f, int64_t val) {
    f.write(reinterpret_cast<const char*>(&val), 8);
}

static bool writeVstPreset(const std::filesystem::path& path,
                    const std::vector<uint8_t>& componentState,
                    const PresetDef&  /*preset*/) {
    std::ofstream f(path, std::ios::binary);
    if (!f) {
        std::cerr << "Failed to create: " << path << '\n';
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

static std::vector<PresetDef> createAllPresets() {
    std::vector<PresetDef> presets;

    // =========================================================================
    // GRANULAR MODE (0) - Experimental, Vocals, Pads
    // =========================================================================
    {
        PresetDef p; p.mode = DelayMode::Granular; p.category = "Ambient";
        p.name = "Cloud Nine";
        p.granular = {.grainSize=150.0f, .density=20.0f, .delayTime=300.0f, .pitch=0.0f, .pitchSpray=2.0f / 24.0f, .positionSpray=0.3f, .panSpray=0.5f, .reverseProb=0.1f, .freeze=0, .feedback=0.4f, .dryWet=0.5f, .envelopeType=1, .timeMode=1, .noteValue=10, .jitter=0.2f, .pitchQuantMode=0, .texture=0.7f, .stereoWidth=0.8f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Granular; p.category = "Drums";
        p.name = "Stutter Step";
        p.granular = {.grainSize=30.0f, .density=40.0f, .delayTime=125.0f, .pitch=0.0f, .pitchSpray=0.0f, .positionSpray=0.0f, .panSpray=0.0f, .reverseProb=0.0f, .freeze=0, .feedback=0.2f, .dryWet=0.5f, .envelopeType=0, .timeMode=1, .noteValue=10, .jitter=0.0f, .pitchQuantMode=0, .texture=0.3f, .stereoWidth=0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Granular; p.category = "Experimental";
        p.name = "Frozen Moment";
        p.granular = {.grainSize=200.0f, .density=15.0f, .delayTime=500.0f, .pitch=0.0f, .pitchSpray=0.0f, .positionSpray=0.5f, .panSpray=0.3f, .reverseProb=0.0f, .freeze=0, .feedback=0.8f, .dryWet=0.5f, .envelopeType=1, .timeMode=1, .noteValue=10, .jitter=0.1f, .pitchQuantMode=0, .texture=0.8f, .stereoWidth=0.6f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Granular; p.category = "Experimental";
        p.name = "Grain Storm";
        p.granular = {.grainSize=50.0f, .density=50.0f, .delayTime=200.0f, .pitch=-12.0f, .pitchSpray=12.0f / 24.0f, .positionSpray=0.8f, .panSpray=0.9f, .reverseProb=0.5f, .freeze=0, .feedback=0.6f, .dryWet=0.5f, .envelopeType=2, .timeMode=1, .noteValue=10, .jitter=0.5f, .pitchQuantMode=0, .texture=0.4f, .stereoWidth=1.0f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Granular; p.category = "Vocals";
        p.name = "Whisper Trail";
        p.granular = {.grainSize=80.0f, .density=8.0f, .delayTime=400.0f, .pitch=0.0f, .pitchSpray=0.5f / 24.0f, .positionSpray=0.1f, .panSpray=0.2f, .reverseProb=0.0f, .freeze=0, .feedback=0.3f, .dryWet=0.5f, .envelopeType=1, .timeMode=1, .noteValue=10, .jitter=0.05f, .pitchQuantMode=0, .texture=0.6f, .stereoWidth=0.4f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Granular; p.category = "Experimental";
        p.name = "Time Warp";
        p.granular = {.grainSize=300.0f, .density=5.0f, .delayTime=1000.0f, .pitch=-24.0f, .pitchSpray=0.0f, .positionSpray=0.2f, .panSpray=0.0f, .reverseProb=0.3f, .freeze=0, .feedback=0.5f, .dryWet=0.5f, .envelopeType=1, .timeMode=1, .noteValue=10, .jitter=0.0f, .pitchQuantMode=0, .texture=0.9f, .stereoWidth=0.3f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Granular; p.category = "Rhythmic";
        p.name = "Grain Cascade";
        p.granular = {.grainSize=60.0f, .density=25.0f, .delayTime=250.0f, .pitch=0.0f, .pitchSpray=0.0f, .positionSpray=0.0f, .panSpray=0.7f, .reverseProb=0.0f, .freeze=0, .feedback=0.45f, .dryWet=0.5f, .envelopeType=0, .timeMode=1, .noteValue=10, .jitter=0.0f, .pitchQuantMode=0, .texture=0.5f, .stereoWidth=0.7f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Granular; p.category = "Lo-Fi";
        p.name = "Lo-Fi Clouds";
        p.granular = {.grainSize=120.0f, .density=12.0f, .delayTime=350.0f, .pitch=0.0f, .pitchSpray=1.0f / 24.0f, .positionSpray=0.4f, .panSpray=0.3f, .reverseProb=0.2f, .freeze=0, .feedback=0.35f, .dryWet=0.5f, .envelopeType=1, .timeMode=1, .noteValue=10, .jitter=0.3f, .pitchQuantMode=0, .texture=0.8f, .stereoWidth=0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Granular; p.category = "Experimental";
        p.name = "Micro Slice";
        p.granular = {.grainSize=10.0f, .density=50.0f, .delayTime=100.0f, .pitch=0.0f, .pitchSpray=3.0f / 24.0f, .positionSpray=0.0f, .panSpray=0.4f, .reverseProb=0.0f, .freeze=0, .feedback=0.1f, .dryWet=0.5f, .envelopeType=0, .timeMode=1, .noteValue=10, .jitter=0.0f, .pitchQuantMode=0, .texture=0.2f, .stereoWidth=0.6f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Granular; p.category = "Ambient";
        p.name = "Ambient Drift";
        p.granular = {.grainSize=250.0f, .density=6.0f, .delayTime=800.0f, .pitch=0.0f, .pitchSpray=0.5f / 24.0f, .positionSpray=0.6f, .panSpray=0.4f, .reverseProb=0.15f, .freeze=0, .feedback=0.55f, .dryWet=0.5f, .envelopeType=1, .timeMode=1, .noteValue=10, .jitter=0.15f, .pitchQuantMode=0, .texture=0.85f, .stereoWidth=0.7f};
        presets.push_back(p);
    }

    // =========================================================================
    // SPECTRAL MODE (1) - Pads, Experimental, Ambient
    // =========================================================================
    {
        PresetDef p; p.mode = DelayMode::Spectral; p.category = "Ambient";
        p.name = "Prism";
        p.spectral = {.fftSize=1024, .baseDelay=300.0f, .spread=500.0f, .spreadDirection=0, .feedback=0.3f, .feedbackTilt=0.0f, .freeze=0, .diffusion=0.4f, .dryWet=0.5f, .spreadCurve=0, .stereoWidth=0.6f, .timeMode=1, .noteValue=10};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Spectral; p.category = "Experimental";
        p.name = "Frequency Cascade";
        p.spectral = {.fftSize=2048, .baseDelay=200.0f, .spread=800.0f, .spreadDirection=1, .feedback=0.4f, .feedbackTilt=0.3f, .freeze=0, .diffusion=0.3f, .dryWet=0.5f, .spreadCurve=1, .stereoWidth=0.5f, .timeMode=1, .noteValue=10};
        // +2.66 dB: the Stereo Width fix (2026-11-13) left it 2.66 dB quieter
        p.gain = 1.3583f;
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Spectral; p.category = "Ambient";
        p.name = "Crystal Diffusion";
        p.spectral = {.fftSize=1024, .baseDelay=400.0f, .spread=300.0f, .spreadDirection=2, .feedback=0.25f, .feedbackTilt=0.0f, .freeze=0, .diffusion=0.7f, .dryWet=0.5f, .spreadCurve=0, .stereoWidth=0.4f, .timeMode=1, .noteValue=10};
        // +0.96 dB: the Stereo Width fix (2026-11-13) left it 0.96 dB quieter
        p.gain = 1.1169f;
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Spectral; p.category = "Experimental";
        p.name = "Spectral Freeze";
        p.spectral = {.fftSize=4096, .baseDelay=500.0f, .spread=200.0f, .spreadDirection=0, .feedback=0.6f, .feedbackTilt=0.0f, .freeze=1, .diffusion=0.5f, .dryWet=0.5f, .spreadCurve=0, .stereoWidth=0.3f, .timeMode=1, .noteValue=10};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Spectral; p.category = "Creative";
        p.name = "Resonant Sweep";
        p.spectral = {.fftSize=1024, .baseDelay=350.0f, .spread=600.0f, .spreadDirection=0, .feedback=0.7f, .feedbackTilt=0.5f, .freeze=0, .diffusion=0.2f, .dryWet=0.5f, .spreadCurve=1, .stereoWidth=0.5f, .timeMode=1, .noteValue=10};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Spectral; p.category = "Subtle";
        p.name = "Ghost Frequencies";
        p.spectral = {.fftSize=512, .baseDelay=250.0f, .spread=100.0f, .spreadDirection=0, .feedback=0.15f, .feedbackTilt=0.0f, .freeze=0, .diffusion=0.1f, .dryWet=0.5f, .spreadCurve=0, .stereoWidth=0.2f, .timeMode=1, .noteValue=10};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Spectral; p.category = "Experimental";
        p.name = "Rainbow Scatter";
        p.spectral = {.fftSize=2048, .baseDelay=300.0f, .spread=1500.0f, .spreadDirection=2, .feedback=0.35f, .feedbackTilt=0.0f, .freeze=0, .diffusion=0.6f, .dryWet=0.5f, .spreadCurve=0, .stereoWidth=1.0f, .timeMode=1, .noteValue=10};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Spectral; p.category = "Stereo";
        p.name = "Mono to Wide";
        p.spectral = {.fftSize=1024, .baseDelay=200.0f, .spread=400.0f, .spreadDirection=0, .feedback=0.2f, .feedbackTilt=0.0f, .freeze=0, .diffusion=0.3f, .dryWet=0.5f, .spreadCurve=0, .stereoWidth=1.0f, .timeMode=1, .noteValue=10};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Spectral; p.category = "Bass";
        p.name = "Low End Spread";
        p.spectral = {.fftSize=4096, .baseDelay=400.0f, .spread=300.0f, .spreadDirection=0, .feedback=0.3f, .feedbackTilt=-0.6f, .freeze=0, .diffusion=0.2f, .dryWet=0.5f, .spreadCurve=1, .stereoWidth=0.3f, .timeMode=1, .noteValue=10};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Spectral; p.category = "Creative";
        p.name = "Treble Trail";
        p.spectral = {.fftSize=1024, .baseDelay=350.0f, .spread=500.0f, .spreadDirection=1, .feedback=0.4f, .feedbackTilt=0.7f, .freeze=0, .diffusion=0.4f, .dryWet=0.5f, .spreadCurve=0, .stereoWidth=0.5f, .timeMode=1, .noteValue=10};
        presets.push_back(p);
    }

    // =========================================================================
    // SHIMMER MODE (2) - Vocals, Ambient, Guitars
    // Note: diffusionAmount removed from struct - diffusion is always 100%
    // =========================================================================
    {
        PresetDef p; p.mode = DelayMode::Shimmer; p.category = "Ambient";
        p.name = "Heavenly";
        p.shimmer = {.delayTime=800.0f, .pitchSemitones=12.0f, .pitchCents=0.0f, .shimmerMix=1.0f, .feedback=0.6f, .diffusionSize=50.0f, .filterEnabled=0, .filterCutoff=4000.0f, .dryWet=0.5f, .timeMode=1, .noteValue=16};  // 1/2
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Shimmer; p.category = "Dark";
        p.name = "Octave Below";
        p.shimmer = {.delayTime=600.0f, .pitchSemitones=-12.0f, .pitchCents=0.0f, .shimmerMix=1.0f, .feedback=0.5f, .diffusionSize=60.0f, .filterEnabled=0, .filterCutoff=4000.0f, .dryWet=0.5f, .timeMode=1, .noteValue=15};  // 1/2T
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Shimmer; p.category = "Creative";
        p.name = "Fifth Up";
        p.shimmer = {.delayTime=500.0f, .pitchSemitones=7.0f, .pitchCents=0.0f, .shimmerMix=0.8f, .feedback=0.45f, .diffusionSize=45.0f, .filterEnabled=0, .filterCutoff=4000.0f, .dryWet=0.5f, .timeMode=1, .noteValue=13};  // 1/4
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Shimmer; p.category = "Ambient";
        p.name = "Cathedral";
        p.shimmer = {.delayTime=1500.0f, .pitchSemitones=12.0f, .pitchCents=0.0f, .shimmerMix=1.0f, .feedback=0.75f, .diffusionSize=70.0f, .filterEnabled=0, .filterCutoff=4000.0f, .dryWet=0.5f, .timeMode=1, .noteValue=19};  // 1/1
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Shimmer; p.category = "Vocals";
        p.name = "Subtle Shine";
        p.shimmer = {.delayTime=400.0f, .pitchSemitones=12.0f, .pitchCents=0.0f, .shimmerMix=0.4f, .feedback=0.3f, .diffusionSize=40.0f, .filterEnabled=0, .filterCutoff=4000.0f, .dryWet=0.5f, .timeMode=1, .noteValue=13};  // 1/4
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Shimmer; p.category = "Dark";
        p.name = "Dark Shimmer";
        p.shimmer = {.delayTime=700.0f, .pitchSemitones=12.0f, .pitchCents=0.0f, .shimmerMix=1.0f, .feedback=0.55f, .diffusionSize=55.0f, .filterEnabled=1, .filterCutoff=2000.0f, .dryWet=0.5f, .timeMode=1, .noteValue=15};  // 1/2T
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Shimmer; p.category = "Bright";
        p.name = "Bright Stars";
        p.shimmer = {.delayTime=600.0f, .pitchSemitones=12.0f, .pitchCents=0.0f, .shimmerMix=1.0f, .feedback=0.5f, .diffusionSize=50.0f, .filterEnabled=1, .filterCutoff=8000.0f, .dryWet=0.5f, .timeMode=1, .noteValue=15};  // 1/2T
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Shimmer; p.category = "Experimental";
        p.name = "Infinite Rise";
        p.shimmer = {.delayTime=1000.0f, .pitchSemitones=12.0f, .pitchCents=0.0f, .shimmerMix=1.0f, .feedback=0.9f, .diffusionSize=65.0f, .filterEnabled=0, .filterCutoff=4000.0f, .dryWet=0.5f, .timeMode=1, .noteValue=16};  // 1/2
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Shimmer; p.category = "Creative";
        p.name = "Detune Wash";
        p.shimmer = {.delayTime=550.0f, .pitchSemitones=0.0f, .pitchCents=15.0f, .shimmerMix=0.7f, .feedback=0.4f, .diffusionSize=50.0f, .filterEnabled=0, .filterCutoff=4000.0f, .dryWet=0.5f, .timeMode=1, .noteValue=13};  // 1/4
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Shimmer; p.category = "Vocals";
        p.name = "Vocal Halo";
        p.shimmer = {.delayTime=450.0f, .pitchSemitones=12.0f, .pitchCents=0.0f, .shimmerMix=0.6f, .feedback=0.35f, .diffusionSize=45.0f, .filterEnabled=1, .filterCutoff=6000.0f, .dryWet=0.5f, .timeMode=1, .noteValue=13};  // 1/4
        presets.push_back(p);
    }

    // =========================================================================
    // TAPE MODE (3) - Drums, Bass, Vintage
    // =========================================================================
    {
        PresetDef p; p.mode = DelayMode::Tape; p.category = "Vintage";
        p.name = "Worn Cassette";
        p.tape = {.motorSpeed=400.0f, .motorInertia=640.0f, .wear=0.7f, .saturation=0.4f, .age=0.8f, .spliceEnabled=0, .spliceIntensity=0.5f, .feedback=0.35f, .mix=0.5f, .head1Enabled=1, .head1Level=1.0f, .head1Pan=0.0f, .head2Enabled=0, .head2Level=0.7f, .head2Pan=-0.5f, .head3Enabled=0, .head3Level=0.5f, .head3Pan=0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Tape; p.category = "Clean";
        p.name = "Studio Reel";
        p.tape = {.motorSpeed=500.0f, .motorInertia=370.0f, .wear=0.1f, .saturation=0.2f, .age=0.1f, .spliceEnabled=0, .spliceIntensity=0.5f, .feedback=0.4f, .mix=0.5f, .head1Enabled=1, .head1Level=1.0f, .head1Pan=0.0f, .head2Enabled=0, .head2Level=0.7f, .head2Pan=-0.5f, .head3Enabled=0, .head3Level=0.5f, .head3Pan=0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Tape; p.category = "Lo-Fi";
        p.name = "VHS Memory";
        p.tape = {.motorSpeed=450.0f, .motorInertia=730.0f, .wear=0.85f, .saturation=0.5f, .age=0.9f, .spliceEnabled=1, .spliceIntensity=0.3f, .feedback=0.3f, .mix=0.5f, .head1Enabled=1, .head1Level=1.0f, .head1Pan=0.0f, .head2Enabled=0, .head2Level=0.7f, .head2Pan=-0.5f, .head3Enabled=0, .head3Level=0.5f, .head3Pan=0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Tape; p.category = "Classic";
        p.name = "Slapback Echo";
        p.tape = {.motorSpeed=120.0f, .motorInertia=280.0f, .wear=0.15f, .saturation=0.25f, .age=0.2f, .spliceEnabled=0, .spliceIntensity=0.5f, .feedback=0.1f, .mix=0.5f, .head1Enabled=1, .head1Level=1.0f, .head1Pan=0.0f, .head2Enabled=0, .head2Level=0.7f, .head2Pan=-0.5f, .head3Enabled=0, .head3Level=0.5f, .head3Pan=0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Tape; p.category = "Warm";
        p.name = "Tape Saturation";
        p.tape = {.motorSpeed=333.0f, .motorInertia=460.0f, .wear=0.3f, .saturation=0.7f, .age=0.4f, .spliceEnabled=0, .spliceIntensity=0.5f, .feedback=0.45f, .mix=0.5f, .head1Enabled=1, .head1Level=1.0f, .head1Pan=0.0f, .head2Enabled=0, .head2Level=0.7f, .head2Pan=-0.5f, .head3Enabled=0, .head3Level=0.5f, .head3Pan=0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Tape; p.category = "Experimental";
        p.name = "Splice Madness";
        p.tape = {.motorSpeed=600.0f, .motorInertia=550.0f, .wear=0.5f, .saturation=0.3f, .age=0.6f, .spliceEnabled=1, .spliceIntensity=0.9f, .feedback=0.4f, .mix=0.5f, .head1Enabled=1, .head1Level=1.0f, .head1Pan=0.0f, .head2Enabled=1, .head2Level=0.8f, .head2Pan=-0.7f, .head3Enabled=1, .head3Level=0.6f, .head3Pan=0.7f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Tape; p.category = "Dub";
        p.name = "Vintage Dub";
        p.tape = {.motorSpeed=375.0f, .motorInertia=595.0f, .wear=0.45f, .saturation=0.35f, .age=0.55f, .spliceEnabled=0, .spliceIntensity=0.5f, .feedback=0.65f, .mix=0.5f, .head1Enabled=1, .head1Level=1.0f, .head1Pan=0.0f, .head2Enabled=1, .head2Level=0.7f, .head2Pan=0.6f, .head3Enabled=0, .head3Level=0.5f, .head3Pan=-0.6f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Tape; p.category = "Drums";
        p.name = "Lo-Fi Groove";
        p.tape = {.motorSpeed=250.0f, .motorInertia=415.0f, .wear=0.4f, .saturation=0.45f, .age=0.5f, .spliceEnabled=0, .spliceIntensity=0.5f, .feedback=0.25f, .mix=0.5f, .head1Enabled=1, .head1Level=1.0f, .head1Pan=0.0f, .head2Enabled=0, .head2Level=0.7f, .head2Pan=-0.5f, .head3Enabled=0, .head3Level=0.5f, .head3Pan=0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Tape; p.category = "Bass";
        p.name = "Warm Bass";
        p.tape = {.motorSpeed=300.0f, .motorInertia=460.0f, .wear=0.2f, .saturation=0.5f, .age=0.3f, .spliceEnabled=0, .spliceIntensity=0.5f, .feedback=0.3f, .mix=0.5f, .head1Enabled=1, .head1Level=1.0f, .head1Pan=0.0f, .head2Enabled=0, .head2Level=0.7f, .head2Pan=-0.5f, .head3Enabled=0, .head3Level=0.5f, .head3Pan=0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Tape; p.category = "Vintage";
        p.name = "Old Radio";
        p.tape = {.motorSpeed=280.0f, .motorInertia=685.0f, .wear=0.8f, .saturation=0.55f, .age=0.95f, .spliceEnabled=1, .spliceIntensity=0.2f, .feedback=0.2f, .mix=0.5f, .head1Enabled=1, .head1Level=1.0f, .head1Pan=0.0f, .head2Enabled=0, .head2Level=0.7f, .head2Pan=-0.5f, .head3Enabled=0, .head3Level=0.5f, .head3Pan=0.5f};
        presets.push_back(p);
    }

    // =========================================================================
    // BBD MODE (4) - Guitars, Synths, Vintage
    // =========================================================================
    {
        PresetDef p; p.mode = DelayMode::BBD; p.category = "Classic";
        p.name = "Classic Chorus";
        p.bbd = {.delayTime=20.0f, .feedback=0.0f, .modulationDepth=0.5f, .modulationRate=0.8f, .age=0.2f, .era=1, .mix=0.5f, .timeMode=1, .noteValue=4};  // 1/32 (chorus)
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::BBD; p.category = "Vintage";
        p.name = "Space Echo";
        p.bbd = {.delayTime=350.0f, .feedback=0.5f, .modulationDepth=0.3f, .modulationRate=0.4f, .age=0.5f, .era=0, .mix=0.5f, .timeMode=1, .noteValue=12};  // 1/4T
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::BBD; p.category = "Warm";
        p.name = "Analog Dreams";
        p.bbd = {.delayTime=280.0f, .feedback=0.45f, .modulationDepth=0.4f, .modulationRate=0.6f, .age=0.4f, .era=1, .mix=0.5f, .timeMode=1, .noteValue=10};  // 1/8
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::BBD; p.category = "Dark";
        p.name = "Dark Bucket";
        p.bbd = {.delayTime=400.0f, .feedback=0.55f, .modulationDepth=0.25f, .modulationRate=0.3f, .age=0.7f, .era=0, .mix=0.5f, .timeMode=1, .noteValue=13};  // 1/4
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::BBD; p.category = "Creative";
        p.name = "Vintage Flange";
        p.bbd = {.delayTime=8.0f, .feedback=0.3f, .modulationDepth=0.7f, .modulationRate=0.2f, .age=0.3f, .era=0, .mix=0.5f, .timeMode=1, .noteValue=4};  // 1/32 (flange)
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::BBD; p.category = "Clean";
        p.name = "Clean Repeat";
        p.bbd = {.delayTime=300.0f, .feedback=0.4f, .modulationDepth=0.1f, .modulationRate=0.5f, .age=0.1f, .era=2, .mix=0.5f, .timeMode=1, .noteValue=12};  // 1/4T
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::BBD; p.category = "Lo-Fi";
        p.name = "Murky Depths";
        p.bbd = {.delayTime=450.0f, .feedback=0.6f, .modulationDepth=0.35f, .modulationRate=0.25f, .age=0.9f, .era=0, .mix=0.5f, .timeMode=1, .noteValue=13};  // 1/4
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::BBD; p.category = "Stereo";
        p.name = "Subtle Widen";
        p.bbd = {.delayTime=25.0f, .feedback=0.0f, .modulationDepth=0.3f, .modulationRate=1.2f, .age=0.15f, .era=1, .mix=0.5f, .timeMode=1, .noteValue=4};  // 1/32 (widening)
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::BBD; p.category = "Drums";
        p.name = "Drum Pocket";
        p.bbd = {.delayTime=120.0f, .feedback=0.2f, .modulationDepth=0.15f, .modulationRate=0.7f, .age=0.25f, .era=1, .mix=0.5f, .timeMode=1, .noteValue=7};  // 1/16
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::BBD; p.category = "Synth";
        p.name = "Synth Lead";
        p.bbd = {.delayTime=220.0f, .feedback=0.35f, .modulationDepth=0.25f, .modulationRate=0.5f, .age=0.35f, .era=1, .mix=0.5f, .timeMode=1, .noteValue=10};  // 1/8
        presets.push_back(p);
    }

    // =========================================================================
    // DIGITAL MODE (5) - Clean, Precise, Versatile
    // =========================================================================
    {
        PresetDef p; p.mode = DelayMode::Digital; p.category = "Clean";
        p.name = "Crystal Clear";
        p.digital = {.delayTime=500.0f, .timeMode=1, .noteValue=10, .feedback=0.4f, .limiterCharacter=1, .era=2, .age=0.0f, .modulationDepth=0.0f, .modulationRate=1.0f, .modulationWaveform=0, .mix=0.5f, .width=100.0f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Digital; p.category = "Stereo";
        p.name = "Ping Pong Lite";
        p.digital = {.delayTime=375.0f, .timeMode=1, .noteValue=10, .feedback=0.35f, .limiterCharacter=1, .era=2, .age=0.0f, .modulationDepth=0.0f, .modulationRate=1.0f, .modulationWaveform=0, .mix=0.5f, .width=150.0f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Digital; p.category = "Ambient";
        p.name = "Long Tail";
        p.digital = {.delayTime=800.0f, .timeMode=0, .noteValue=10, .feedback=0.7f, .limiterCharacter=1, .era=2, .age=0.0f, .modulationDepth=0.0f, .modulationRate=1.0f, .modulationWaveform=0, .mix=0.5f, .width=100.0f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Digital; p.category = "Rhythmic";
        p.name = "Rhythmic Sync";
        p.digital = {.delayTime=500.0f, .timeMode=1, .noteValue=10, .feedback=0.45f, .limiterCharacter=1, .era=2, .age=0.0f, .modulationDepth=0.0f, .modulationRate=1.0f, .modulationWaveform=0, .mix=0.5f, .width=100.0f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Digital; p.category = "Classic";
        p.name = "Dotted Eighth";
        p.digital = {.delayTime=562.0f, .timeMode=1, .noteValue=11, .feedback=0.4f, .limiterCharacter=1, .era=2, .age=0.0f, .modulationDepth=0.0f, .modulationRate=1.0f, .modulationWaveform=0, .mix=0.5f, .width=100.0f};  // 1/8D
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Digital; p.category = "Subtle";
        p.name = "Subtle Room";
        p.digital = {.delayTime=80.0f, .timeMode=0, .noteValue=10, .feedback=0.15f, .limiterCharacter=1, .era=2, .age=0.0f, .modulationDepth=0.0f, .modulationRate=1.0f, .modulationWaveform=0, .mix=0.5f, .width=100.0f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Digital; p.category = "Creative";
        p.name = "Modulated Space";
        p.digital = {.delayTime=450.0f, .timeMode=1, .noteValue=10, .feedback=0.5f, .limiterCharacter=1, .era=2, .age=0.0f, .modulationDepth=0.3f, .modulationRate=0.8f, .modulationWaveform=0, .mix=0.5f, .width=120.0f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Digital; p.category = "Stereo";
        p.name = "Wide Stereo";
        p.digital = {.delayTime=400.0f, .timeMode=1, .noteValue=10, .feedback=0.35f, .limiterCharacter=1, .era=2, .age=0.0f, .modulationDepth=0.0f, .modulationRate=1.0f, .modulationWaveform=0, .mix=0.5f, .width=180.0f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Digital; p.category = "Vocals";
        p.name = "Clean Vocal";
        p.digital = {.delayTime=350.0f, .timeMode=1, .noteValue=10, .feedback=0.25f, .limiterCharacter=1, .era=2, .age=0.0f, .modulationDepth=0.0f, .modulationRate=1.0f, .modulationWaveform=0, .mix=0.5f, .width=100.0f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Digital; p.category = "Drums";
        p.name = "Precise Hit";
        p.digital = {.delayTime=125.0f, .timeMode=1, .noteValue=9, .feedback=0.2f, .limiterCharacter=1, .era=2, .age=0.0f, .modulationDepth=0.0f, .modulationRate=1.0f, .modulationWaveform=0, .mix=0.5f, .width=100.0f};  // 1/8T
        presets.push_back(p);
    }

    // =========================================================================
    // PINGPONG MODE (6) - Stereo Interest, Guitars, Movement
    // =========================================================================
    {
        PresetDef p; p.mode = DelayMode::PingPong; p.category = "Stereo";
        p.name = "Wide Pong";
        p.pingpong = {.delayTime=500.0f, .timeMode=1, .noteValue=10, .lrRatio=0, .feedback=0.5f, .crossFeedback=1.0f, .width=200.0f, .modulationDepth=0.0f, .modulationRate=1.0f, .mix=0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::PingPong; p.category = "Subtle";
        p.name = "Subtle Bounce";
        p.pingpong = {.delayTime=375.0f, .timeMode=1, .noteValue=10, .lrRatio=0, .feedback=0.3f, .crossFeedback=0.7f, .width=100.0f, .modulationDepth=0.0f, .modulationRate=1.0f, .mix=0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::PingPong; p.category = "Rhythmic";
        p.name = "Rhythmic Tennis";
        p.pingpong = {.delayTime=250.0f, .timeMode=1, .noteValue=9, .lrRatio=0, .feedback=0.45f, .crossFeedback=1.0f, .width=150.0f, .modulationDepth=0.0f, .modulationRate=1.0f, .mix=0.5f};  // 1/8T
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::PingPong; p.category = "Ambient";
        p.name = "Slow Motion";
        p.pingpong = {.delayTime=1000.0f, .timeMode=0, .noteValue=10, .lrRatio=0, .feedback=0.6f, .crossFeedback=1.0f, .width=180.0f, .modulationDepth=0.0f, .modulationRate=1.0f, .mix=0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::PingPong; p.category = "Creative";
        p.name = "Asymmetric";
        p.pingpong = {.delayTime=400.0f, .timeMode=1, .noteValue=10, .lrRatio=1, .feedback=0.4f, .crossFeedback=0.8f, .width=140.0f, .modulationDepth=0.0f, .modulationRate=1.0f, .mix=0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::PingPong; p.category = "Creative";
        p.name = "Modulated Space";
        p.pingpong = {.delayTime=450.0f, .timeMode=1, .noteValue=10, .lrRatio=0, .feedback=0.5f, .crossFeedback=1.0f, .width=160.0f, .modulationDepth=0.4f, .modulationRate=0.6f, .mix=0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::PingPong; p.category = "Drums";
        p.name = "Tight Pocket";
        p.pingpong = {.delayTime=125.0f, .timeMode=1, .noteValue=9, .lrRatio=0, .feedback=0.25f, .crossFeedback=1.0f, .width=120.0f, .modulationDepth=0.0f, .modulationRate=1.0f, .mix=0.5f};  // 1/8T
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::PingPong; p.category = "Guitar";
        p.name = "Guitar Spread";
        p.pingpong = {.delayTime=375.0f, .timeMode=1, .noteValue=11, .lrRatio=0, .feedback=0.4f, .crossFeedback=1.0f, .width=150.0f, .modulationDepth=0.1f, .modulationRate=0.8f, .mix=0.5f};  // 1/8D
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::PingPong; p.category = "Synth";
        p.name = "Synth Panorama";
        p.pingpong = {.delayTime=333.0f, .timeMode=1, .noteValue=10, .lrRatio=2, .feedback=0.55f, .crossFeedback=1.0f, .width=180.0f, .modulationDepth=0.2f, .modulationRate=0.5f, .mix=0.5f};
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::PingPong; p.category = "Vocals";
        p.name = "Vocal Depth";
        p.pingpong = {.delayTime=300.0f, .timeMode=1, .noteValue=10, .lrRatio=0, .feedback=0.3f, .crossFeedback=0.6f, .width=80.0f, .modulationDepth=0.0f, .modulationRate=1.0f, .mix=0.5f};
        presets.push_back(p);
    }

    // =========================================================================
    // REVERSE MODE (7) - Experimental, Transitions, Ambient
    // =========================================================================
    {
        PresetDef p; p.mode = DelayMode::Reverse; p.category = "Ambient";
        p.name = "Ghostly";
        p.reverse = {.chunkSize=400.0f, .crossfade=0.6f, .playbackMode=0, .feedback=0.3f, .filterEnabled=0, .filterCutoff=4000.0f, .filterType=0, .dryWet=0.5f, .timeMode=1, .noteValue=13};  // 1/4
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Reverse; p.category = "Classic";
        p.name = "Backward Glance";
        p.reverse = {.chunkSize=500.0f, .crossfade=0.5f, .playbackMode=0, .feedback=0.2f, .filterEnabled=0, .filterCutoff=4000.0f, .filterType=0, .dryWet=0.5f, .timeMode=1, .noteValue=13};  // 1/4
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Reverse; p.category = "Creative";
        p.name = "Swell Up";
        p.reverse = {.chunkSize=800.0f, .crossfade=0.7f, .playbackMode=0, .feedback=0.4f, .filterEnabled=0, .filterCutoff=4000.0f, .filterType=0, .dryWet=0.5f, .timeMode=1, .noteValue=16};  // 1/2
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Reverse; p.category = "Experimental";
        p.name = "Alternating Reality";
        p.reverse = {.chunkSize=600.0f, .crossfade=0.55f, .playbackMode=1, .feedback=0.35f, .filterEnabled=0, .filterCutoff=4000.0f, .filterType=0, .dryWet=0.5f, .timeMode=1, .noteValue=15};  // 1/2T
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Reverse; p.category = "Experimental";
        p.name = "Random Chaos";
        p.reverse = {.chunkSize=450.0f, .crossfade=0.45f, .playbackMode=2, .feedback=0.25f, .filterEnabled=0, .filterCutoff=4000.0f, .filterType=0, .dryWet=0.5f, .timeMode=1, .noteValue=13};  // 1/4
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Reverse; p.category = "Dark";
        p.name = "Filtered Ghost";
        p.reverse = {.chunkSize=550.0f, .crossfade=0.55f, .playbackMode=0, .feedback=0.4f, .filterEnabled=1, .filterCutoff=2500.0f, .filterType=0, .dryWet=0.5f, .timeMode=1, .noteValue=13};  // 1/4
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Reverse; p.category = "Rhythmic";
        p.name = "Short Flip";
        p.reverse = {.chunkSize=200.0f, .crossfade=0.4f, .playbackMode=0, .feedback=0.15f, .filterEnabled=0, .filterCutoff=4000.0f, .filterType=0, .dryWet=0.5f, .timeMode=1, .noteValue=10};  // 1/8
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Reverse; p.category = "Ambient";
        p.name = "Long Tail Reverse";
        p.reverse = {.chunkSize=1200.0f, .crossfade=0.65f, .playbackMode=0, .feedback=0.5f, .filterEnabled=0, .filterCutoff=4000.0f, .filterType=0, .dryWet=0.5f, .timeMode=1, .noteValue=19};  // 1/1
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Reverse; p.category = "Drums";
        p.name = "Drum Reverse";
        p.reverse = {.chunkSize=300.0f, .crossfade=0.35f, .playbackMode=0, .feedback=0.1f, .filterEnabled=0, .filterCutoff=4000.0f, .filterType=0, .dryWet=0.5f, .timeMode=1, .noteValue=12};  // 1/4T
        presets.push_back(p);
    }
    {
        PresetDef p; p.mode = DelayMode::Reverse; p.category = "Vocals";
        p.name = "Vocal Spirit";
        p.reverse = {.chunkSize=700.0f, .crossfade=0.6f, .playbackMode=0, .feedback=0.35f, .filterEnabled=1, .filterCutoff=5000.0f, .filterType=0, .dryWet=0.5f, .timeMode=1, .noteValue=15};  // 1/2T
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

static int run(int argc, char* argv[]) {
    std::filesystem::path outputDir = "plugins/iterum/resources/presets";

    if (argc > 1) {
        outputDir = argv[1];
    }

    // Create output directory
    std::filesystem::create_directories(outputDir);

    auto presets = createAllPresets();
    int successCount = 0;

    std::cout << "Generating " << presets.size() << " factory presets..." << '\n';

    for (const auto& preset : presets) {
        // Build component state (the real Processor's getState)
        std::vector<uint8_t> state;
        std::string why;
        if (!buildComponentState(preset, state, why)) {
            std::cerr << "ERROR: " << preset.name << ": " << why << '\n';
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
            std::cout << "  Created: " << modeNames[static_cast<int>(preset.mode)] << "/" << filename << '\n';
            successCount++;
        }
    }

    std::cout << "\nGenerated " << successCount << " of " << presets.size() << " presets." << '\n';
    std::cout << "Output directory: " << std::filesystem::absolute(outputDir) << '\n';

    return std::cmp_equal(successCount, presets.size()) ? 0 : 1;
}

// Every statement is inside try / catch (...); bugprone-exception-escape still reports the
// stream writes in the handlers as escaping (as tools/disrumpo_preset_generator.cpp).
// NOLINTNEXTLINE(bugprone-exception-escape)
int main(int argc, char* argv[]) {
    try {
        return run(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << '\n';
    } catch (...) {
        std::cerr << "ERROR: unknown exception" << '\n';
    }
    return 1;
}
