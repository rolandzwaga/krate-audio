// ==============================================================================
// Factory Preset Generator for Innexus (v2)
// ==============================================================================
// Each preset's Comp chunk is what the shipped Innexus::Processor::getState()
// returns, minus the 12-byte instance-ID trailer (state-path audit T4, route C;
// a factory preset names no instance). A definition (tools/innexus_preset_format.h,
// in the state stream's units) is copied into an Innexus::ComponentState,
// encoded by the processor's own writer (Innexus::writeComponentState), loaded
// with Processor::setState, run for one block, and saved with getState. The
// generator writes no state and clamps nothing.
// Every preset is designed to showcase multiple Innexus features working together.
// ==============================================================================

#include "innexus_preset_format.h"

#include "processor/component_state.h"  // ${CMAKE_SOURCE_DIR}/plugins/innexus/src
#include "processor/processor.h"

#include "public.sdk/source/common/memorystream.h"

#include <iostream>
#include <memory>
#include <vector>
#include <fstream>
#include <string>
#include <filesystem>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <algorithm>

using namespace InnexusFormat;

// Satisfies moduleinit.cpp's `extern void* moduleHandle;` (the stub defines only GetPluginFactory).
// NOLINTNEXTLINE(misc-use-internal-linkage,cppcoreguidelines-avoid-non-const-global-variables)
void* moduleHandle = nullptr;

// ==============================================================================
// Constants
// ==============================================================================

// kProcessorUID(0xE1F2A3B4, 0x5C6D7E8F, 0x9A0B1C2D, 0x3E4F5A6B)
const char kClassIdAscii[33] = "E1F2A3B45C6D7E8F9A0B1C2D3E4F5A6B";

// ==============================================================================
// VST3 Preset File Writer
// ==============================================================================

void writeLE32(std::ofstream& f, uint32_t val) {
    f.write(reinterpret_cast<const char*>(&val), 4);
}

void writeLE64(std::ofstream& f, int64_t val) {
    f.write(reinterpret_cast<const char*>(&val), 8);
}

bool writeVstPreset(const std::filesystem::path& path,
                    const std::vector<uint8_t>& componentState) {
    std::ofstream f(path, std::ios::binary);
    if (!f) {
        std::cerr << "Failed to create: " << path << std::endl;
        return false;
    }

    const int64_t kHeaderSize = 48;
    int64_t compDataOffset = kHeaderSize;
    int64_t compDataSize = static_cast<int64_t>(componentState.size());
    int64_t listOffset = compDataOffset + compDataSize;

    f.write("VST3", 4);
    writeLE32(f, 1);
    f.write(kClassIdAscii, 32);
    writeLE64(f, listOffset);

    f.write(reinterpret_cast<const char*>(componentState.data()), compDataSize);

    f.write("List", 4);
    writeLE32(f, 1);
    f.write("Comp", 4);
    writeLE64(f, compDataOffset);
    writeLE64(f, compDataSize);

    f.close();
    return true;
}

// ==============================================================================
// Preset Definition
// ==============================================================================

struct PresetDef {
    std::string name;
    std::string category;
    InnexusPresetState state;
};

// ==============================================================================
// Normalized value helpers
// ==============================================================================

// Evolution mode
static constexpr float kEvoCycle = 0.0f;
static constexpr float kEvoPingPong = 0.5f;
static constexpr float kEvoRandomWalk = 1.0f;

// Modulator waveform
static constexpr float kWaveSine = 0.0f;
static constexpr float kWaveTri = 0.25f;
static constexpr float kWaveSquare = 0.5f;
static constexpr float kWaveSaw = 0.75f;
static constexpr float kWaveRSH = 1.0f;

// Modulator target
static constexpr float kTargetAmp = 0.0f;
static constexpr float kTargetFreq = 0.5f;
static constexpr float kTargetPan = 1.0f;

// Harmonic filter type
static constexpr int32_t kFilterAllPass = 0;
static constexpr int32_t kFilterOddOnly = 1;
static constexpr int32_t kFilterEvenOnly = 2;
static constexpr int32_t kFilterLowPartials = 3;
static constexpr int32_t kFilterHighPartials = 4;

// Exciter type
static constexpr float kExciterResidual = 0.0f;
static constexpr float kExciterImpact = 0.5f;
static constexpr float kExciterBow = 1.0f;

// Resonance type
static constexpr float kResonanceModal = 0.0f;
static constexpr float kResonanceWaveguide = 1.0f;

// Voice mode
static constexpr float kVoiceMono = 0.0f;
static constexpr float kVoice4 = 0.5f;
static constexpr float kVoice8 = 1.0f;

// ==============================================================================
// Preset Definitions by Category
// ==============================================================================

std::vector<PresetDef> createAllPresets() {
    std::vector<PresetDef> presets;

    // ========================================================================
    // Voice — vocal analysis/resynthesis presets
    // ========================================================================
    {
        PresetDef p;
        p.name = "Choir Sustain";
        p.category = "Voice";
        auto& s = p.state;
        s.releaseTimeMs = 400.0f;
        s.harmonicLevelPlain = 1.2f;
        s.residualLevelPlain = 0.5f;
        s.brightnessPlain = 0.15f;
        s.warmth = 0.55f;
        s.coupling = 0.35f;
        s.stereoSpread = 0.5f;
        s.detuneSpread = 0.12f;
        s.voiceMode = kVoice4;
        s.sympatheticAmount = 0.2f;
        s.sympatheticDecay = 0.6f;
        s.mod1Enable = 1.0f;
        s.mod1Waveform = kWaveTri;
        s.mod1Rate = 0.3562801f;  // authored as normalizeModRate(0.15f)
        s.mod1Depth = 0.12f;
        s.mod1RangeStart = 0.0f;  // authored as normalizeRange(1)
        s.mod1RangeEnd = 0.24210528f;  // authored as normalizeRange(24)
        s.mod1Target = kTargetPan;
        s.adsrAttackMs = 80.0f;
        s.adsrDecayMs = 200.0f;
        s.adsrSustainLevel = 0.85f;
        s.adsrReleaseMs = 500.0f;
        s.adsrAmount = 0.6f;
        s.adsrAttackCurve = 0.3f;
        s.partialCount = 2.0f / 3.0f; // 80 partials
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Ethereal Soprano";
        p.category = "Voice";
        auto& s = p.state;
        s.releaseTimeMs = 600.0f;
        s.harmonicLevelPlain = 1.1f;
        s.residualLevelPlain = 0.15f;
        s.brightnessPlain = 0.5f;
        s.warmth = 0.45f;
        s.stereoSpread = 0.7f;
        s.detuneSpread = 0.18f;
        s.mod1Enable = 1.0f;
        s.mod1Waveform = kWaveSine;
        s.mod1RateSync = 0.0f; // free
        s.mod1Rate = 0.27357823f;  // authored as normalizeModRate(0.08f)
        s.mod1Depth = 0.2f;
        s.mod1Target = kTargetPan;
        s.mod2Enable = 1.0f;
        s.mod2Waveform = kWaveTri;
        s.mod2RateSync = 0.0f;
        s.mod2Rate = 0.423486f;  // authored as normalizeModRate(0.25f)
        s.mod2Depth = 0.08f;
        s.mod2RangeStart = 0.073684216f;  // authored as normalizeRange(8)
        s.mod2RangeEnd = 0.49473685f;  // authored as normalizeRange(48)
        s.mod2Target = kTargetFreq;
        s.sympatheticAmount = 0.15f;
        s.sympatheticDecay = 0.7f;
        s.bodySize = 0.6f;
        s.bodyMaterial = 0.7f;
        s.bodyMix = 0.15f;
        s.adsrAttackMs = 120.0f;
        s.adsrDecayMs = 300.0f;
        s.adsrSustainLevel = 0.9f;
        s.adsrReleaseMs = 800.0f;
        s.adsrAmount = 0.5f;
        s.adsrAttackCurve = 0.4f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Speech Texture";
        p.category = "Voice";
        auto& s = p.state;
        s.releaseTimeMs = 60.0f;
        s.harmonicLevelPlain = 0.8f;
        s.residualLevelPlain = 1.2f;
        s.transientEmphasisPlain = 0.9f;
        s.responsiveness = 0.85f;
        s.entropy = 0.2f;
        s.warmth = 0.2f;
        s.physModelMix = 0.3f;
        s.exciterType = kExciterResidual;
        s.resonanceDecay = 0.33460543f;  // authored as normalizeResDecay(0.08f)
        s.resonanceBrightness = 0.65f;
        s.bodySize = 0.35f;
        s.bodyMaterial = 0.6f;
        s.bodyMix = 0.25f;
        s.adsrAttackMs = 5.0f;
        s.adsrDecayMs = 50.0f;
        s.adsrSustainLevel = 0.7f;
        s.adsrReleaseMs = 80.0f;
        s.adsrAmount = 0.8f;
        s.adsrAttackCurve = -0.3f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Formant Shimmer";
        p.category = "Voice";
        auto& s = p.state;
        s.releaseTimeMs = 250.0f;
        s.harmonicLevelPlain = 1.3f;
        s.residualLevelPlain = 0.35f;
        s.brightnessPlain = 0.4f;
        s.harmonicFilterType = kFilterOddOnly;
        s.warmth = 0.35f;
        s.coupling = 0.2f;
        s.stereoSpread = 0.45f;
        s.mod1Enable = 1.0f;
        s.mod1Waveform = kWaveSine;
        s.mod1RateSync = 0.0f;
        s.mod1Rate = 0.7264218f;  // authored as normalizeModRate(2.5f)
        s.mod1Depth = 0.2f;
        s.mod1RangeStart = 0.0f;  // authored as normalizeRange(1)
        s.mod1RangeEnd = 0.15789475f;  // authored as normalizeRange(16)
        s.mod1Target = kTargetAmp;
        s.mod2Enable = 1.0f;
        s.mod2Waveform = kWaveTri;
        s.mod2RateSync = 0.0f;
        s.mod2Rate = 0.48532122f;  // authored as normalizeModRate(0.4f)
        s.mod2Depth = 0.15f;
        s.mod2RangeStart = 0.15789475f;  // authored as normalizeRange(16)
        s.mod2RangeEnd = 0.66315794f;  // authored as normalizeRange(64)
        s.mod2Target = kTargetPan;
        s.voiceMode = kVoice4;
        s.adsrAmount = 0.4f;
        s.adsrAttackMs = 40.0f;
        s.adsrReleaseMs = 350.0f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Vocal Drone";
        p.category = "Voice";
        auto& s = p.state;
        s.releaseTimeMs = 2000.0f;
        s.harmonicLevelPlain = 1.0f;
        s.residualLevelPlain = 0.2f;
        s.brightnessPlain = -0.15f;
        s.freeze = 1;
        s.warmth = 0.65f;
        s.coupling = 0.5f;
        s.stability = 0.6f;
        s.entropy = 0.05f;
        s.stereoSpread = 0.65f;
        s.detuneSpread = 0.22f;
        s.feedbackAmount = 0.25f;
        s.feedbackDecay = 0.4f;
        s.physModelMix = 0.2f;
        s.resonanceDecay = 0.85255855f;  // authored as normalizeResDecay(2.0f)
        s.resonanceBrightness = 0.4f;
        s.resonanceStretch = 0.15f;
        s.sympatheticAmount = 0.3f;
        s.sympatheticDecay = 0.8f;
        s.mod1Enable = 1.0f;
        s.mod1Waveform = kWaveSine;
        s.mod1RateSync = 0.0f;
        s.mod1Rate = 0.14453708f;  // authored as normalizeModRate(0.03f)
        s.mod1Depth = 0.15f;
        s.mod1Target = kTargetAmp;
        s.partialCount = 1.0f; // 96 partials
        presets.push_back(p);
    }

    // ========================================================================
    // Strings — bowed, plucked, and ensemble string textures
    // ========================================================================
    {
        PresetDef p;
        p.name = "Bowed Cello";
        p.category = "Strings";
        auto& s = p.state;
        s.releaseTimeMs = 350.0f;
        s.inharmonicityAmount = 0.85f;
        s.harmonicLevelPlain = 1.1f;
        s.residualLevelPlain = 0.4f;
        s.brightnessPlain = -0.2f;
        s.warmth = 0.7f;
        s.coupling = 0.45f;
        s.stability = 0.35f;
        s.exciterType = kExciterBow;
        s.physModelMix = 0.6f;
        s.resonanceType = kResonanceWaveguide;
        s.resonanceDecay = 0.80626726f;  // authored as normalizeResDecay(1.5f)
        s.resonanceBrightness = 0.4f;
        s.waveguideStiffness = 0.15f;
        s.waveguidePickPosition = 0.2f;
        s.bowPressure = 0.45f;
        s.bowSpeed = 0.55f;
        s.bowPosition = 0.18f;
        s.bodySize = 0.75f;
        s.bodyMaterial = 0.55f;
        s.bodyMix = 0.4f;
        s.sympatheticAmount = 0.25f;
        s.sympatheticDecay = 0.65f;
        s.adsrAttackMs = 150.0f;
        s.adsrDecayMs = 200.0f;
        s.adsrSustainLevel = 0.9f;
        s.adsrReleaseMs = 400.0f;
        s.adsrAmount = 0.7f;
        s.adsrAttackCurve = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Plucked Guitar";
        p.category = "Strings";
        auto& s = p.state;
        s.releaseTimeMs = 120.0f;
        s.inharmonicityAmount = 0.9f;
        s.harmonicLevelPlain = 1.0f;
        s.residualLevelPlain = 0.6f;
        s.transientEmphasisPlain = 0.7f;
        s.exciterType = kExciterImpact;
        s.physModelMix = 0.7f;
        s.resonanceType = kResonanceWaveguide;
        s.resonanceDecay = 0.7051171f;  // authored as normalizeResDecay(0.8f)
        s.resonanceBrightness = 0.55f;
        s.waveguideStiffness = 0.1f;
        s.waveguidePickPosition = 0.13f;
        s.impactHardness = 0.4f;
        s.impactMass = 0.2f;
        s.impactBrightness = 0.55f;
        s.impactPosition = 0.15f;
        s.bodySize = 0.6f;
        s.bodyMaterial = 0.5f;
        s.bodyMix = 0.35f;
        s.sympatheticAmount = 0.3f;
        s.sympatheticDecay = 0.5f;
        s.voiceMode = kVoice4;
        s.adsrAttackMs = 3.0f;
        s.adsrDecayMs = 300.0f;
        s.adsrSustainLevel = 0.3f;
        s.adsrReleaseMs = 200.0f;
        s.adsrAmount = 0.85f;
        s.adsrDecayCurve = -0.4f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "String Ensemble";
        p.category = "Strings";
        auto& s = p.state;
        s.releaseTimeMs = 500.0f;
        s.harmonicLevelPlain = 1.2f;
        s.residualLevelPlain = 0.4f;
        s.warmth = 0.55f;
        s.coupling = 0.35f;
        s.stereoSpread = 0.75f;
        s.detuneSpread = 0.2f;
        s.voiceMode = kVoice8;
        s.exciterType = kExciterBow;
        s.physModelMix = 0.4f;
        s.resonanceType = kResonanceWaveguide;
        s.resonanceDecay = 0.770361f;  // authored as normalizeResDecay(1.2f)
        s.resonanceBrightness = 0.45f;
        s.waveguideStiffness = 0.08f;
        s.bowPressure = 0.35f;
        s.bowSpeed = 0.5f;
        s.bowPosition = 0.22f;
        s.bodySize = 0.7f;
        s.bodyMaterial = 0.5f;
        s.bodyMix = 0.3f;
        s.sympatheticAmount = 0.35f;
        s.sympatheticDecay = 0.7f;
        s.mod1Enable = 1.0f;
        s.mod1Waveform = kWaveSine;
        s.mod1RateSync = 0.0f;
        s.mod1Rate = 0.32692257f;  // authored as normalizeModRate(0.12f)
        s.mod1Depth = 0.1f;
        s.mod1Target = kTargetPan;
        s.adsrAttackMs = 200.0f;
        s.adsrSustainLevel = 0.9f;
        s.adsrReleaseMs = 600.0f;
        s.adsrAmount = 0.5f;
        s.adsrAttackCurve = 0.6f;
        s.partialCount = 2.0f / 3.0f; // 80
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Sitar Drone";
        p.category = "Strings";
        auto& s = p.state;
        s.releaseTimeMs = 800.0f;
        s.inharmonicityAmount = 0.7f;
        s.harmonicLevelPlain = 1.3f;
        s.residualLevelPlain = 0.5f;
        s.brightnessPlain = 0.3f;
        s.exciterType = kExciterImpact;
        s.physModelMix = 0.5f;
        s.resonanceType = kResonanceWaveguide;
        s.resonanceDecay = 0.88846487f;  // authored as normalizeResDecay(2.5f)
        s.resonanceBrightness = 0.7f;
        s.resonanceStretch = 0.25f;
        s.waveguideStiffness = 0.3f;
        s.waveguidePickPosition = 0.08f;
        s.impactHardness = 0.55f;
        s.impactMass = 0.15f;
        s.impactPosition = 0.1f;
        s.bodySize = 0.55f;
        s.bodyMaterial = 0.6f;
        s.bodyMix = 0.4f;
        s.sympatheticAmount = 0.5f;
        s.sympatheticDecay = 0.8f;
        s.warmth = 0.4f;
        s.coupling = 0.6f;
        s.stability = 0.3f;
        s.stereoSpread = 0.4f;
        s.partialCount = 1.0f; // 96
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Piano Harmonics";
        p.category = "Strings";
        auto& s = p.state;
        s.releaseTimeMs = 200.0f;
        s.inharmonicityAmount = 0.8f;
        s.harmonicLevelPlain = 1.4f;
        s.residualLevelPlain = 0.3f;
        s.brightnessPlain = 0.35f;
        s.harmonicFilterType = kFilterHighPartials;
        s.exciterType = kExciterImpact;
        s.physModelMix = 0.5f;
        s.resonanceDecay = 0.83560485f;  // authored as normalizeResDecay(1.8f)
        s.resonanceBrightness = 0.6f;
        s.resonanceStretch = 0.2f;
        s.impactHardness = 0.7f;
        s.impactMass = 0.4f;
        s.impactBrightness = 0.6f;
        s.impactPosition = 0.12f;
        s.bodySize = 0.85f;
        s.bodyMaterial = 0.45f;
        s.bodyMix = 0.35f;
        s.sympatheticAmount = 0.4f;
        s.sympatheticDecay = 0.75f;
        s.coupling = 0.55f;
        s.stability = 0.4f;
        s.voiceMode = kVoice8;
        s.stereoSpread = 0.35f;
        s.adsrAttackMs = 2.0f;
        s.adsrDecayMs = 800.0f;
        s.adsrSustainLevel = 0.15f;
        s.adsrReleaseMs = 500.0f;
        s.adsrAmount = 0.9f;
        s.adsrDecayCurve = -0.5f;
        presets.push_back(p);
    }

    // ========================================================================
    // Keys — keyboard/mallet instrument textures
    // ========================================================================
    {
        PresetDef p;
        p.name = "Struck Marimba";
        p.category = "Keys";
        auto& s = p.state;
        s.releaseTimeMs = 80.0f;
        s.inharmonicityAmount = 0.6f;
        s.harmonicLevelPlain = 1.0f;
        s.residualLevelPlain = 0.5f;
        s.transientEmphasisPlain = 0.8f;
        s.exciterType = kExciterImpact;
        s.physModelMix = 0.75f;
        s.resonanceDecay = 0.6588259f;  // authored as normalizeResDecay(0.6f)
        s.resonanceBrightness = 0.5f;
        s.resonanceScatter = 0.15f;
        s.impactHardness = 0.35f;
        s.impactMass = 0.45f;
        s.impactBrightness = 0.45f;
        s.impactPosition = 0.5f;
        s.bodySize = 0.5f;
        s.bodyMaterial = 0.55f;
        s.bodyMix = 0.5f;
        s.voiceMode = kVoice8;
        s.warmth = 0.3f;
        s.coupling = 0.4f;
        s.adsrAttackMs = 1.0f;
        s.adsrDecayMs = 400.0f;
        s.adsrSustainLevel = 0.1f;
        s.adsrReleaseMs = 150.0f;
        s.adsrAmount = 0.95f;
        s.adsrDecayCurve = -0.6f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Electric Piano";
        p.category = "Keys";
        auto& s = p.state;
        s.releaseTimeMs = 180.0f;
        s.harmonicLevelPlain = 1.2f;
        s.residualLevelPlain = 0.4f;
        s.brightnessPlain = 0.25f;
        s.warmth = 0.5f;
        s.stereoSpread = 0.35f;
        s.exciterType = kExciterImpact;
        s.physModelMix = 0.45f;
        s.resonanceDecay = 0.7240697f;  // authored as normalizeResDecay(0.9f)
        s.resonanceBrightness = 0.55f;
        s.impactHardness = 0.6f;
        s.impactMass = 0.35f;
        s.impactBrightness = 0.55f;
        s.bodySize = 0.4f;
        s.bodyMaterial = 0.35f;
        s.bodyMix = 0.2f;
        s.voiceMode = kVoice8;
        s.mod1Enable = 1.0f;
        s.mod1Waveform = kWaveSine;
        s.mod1RateSync = 0.0f;
        s.mod1Rate = 0.8122438f;  // authored as normalizeModRate(4.8f)
        s.mod1Depth = 0.08f;
        s.mod1RangeStart = 0.0f;  // authored as normalizeRange(1)
        s.mod1RangeEnd = 0.073684216f;  // authored as normalizeRange(8)
        s.mod1Target = kTargetAmp;
        s.adsrAttackMs = 2.0f;
        s.adsrDecayMs = 600.0f;
        s.adsrSustainLevel = 0.25f;
        s.adsrReleaseMs = 250.0f;
        s.adsrAmount = 0.85f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Music Box";
        p.category = "Keys";
        auto& s = p.state;
        s.releaseTimeMs = 250.0f;
        s.inharmonicityAmount = 0.5f;
        s.harmonicLevelPlain = 1.4f;
        s.residualLevelPlain = 0.2f;
        s.brightnessPlain = 0.7f;
        s.harmonicFilterType = kFilterHighPartials;
        s.exciterType = kExciterImpact;
        s.physModelMix = 0.6f;
        s.resonanceDecay = 0.80626726f;  // authored as normalizeResDecay(1.5f)
        s.resonanceBrightness = 0.75f;
        s.resonanceStretch = 0.3f;
        s.impactHardness = 0.8f;
        s.impactMass = 0.1f;
        s.impactBrightness = 0.7f;
        s.impactPosition = 0.05f;
        s.bodySize = 0.25f;
        s.bodyMaterial = 0.3f;
        s.bodyMix = 0.3f;
        s.sympatheticAmount = 0.35f;
        s.sympatheticDecay = 0.6f;
        s.stereoSpread = 0.5f;
        s.detuneSpread = 0.06f;
        s.voiceMode = kVoice8;
        s.coupling = 0.3f;
        s.adsrAttackMs = 1.0f;
        s.adsrDecayMs = 1200.0f;
        s.adsrSustainLevel = 0.05f;
        s.adsrReleaseMs = 400.0f;
        s.adsrAmount = 0.9f;
        s.adsrDecayCurve = -0.3f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Glass Bells";
        p.category = "Keys";
        auto& s = p.state;
        s.releaseTimeMs = 400.0f;
        s.inharmonicityAmount = 0.4f;
        s.harmonicLevelPlain = 1.5f;
        s.residualLevelPlain = 0.15f;
        s.brightnessPlain = 0.6f;
        s.exciterType = kExciterImpact;
        s.physModelMix = 0.8f;
        s.resonanceDecay = 0.85255855f;  // authored as normalizeResDecay(2.0f)
        s.resonanceBrightness = 0.7f;
        s.resonanceStretch = 0.4f;
        s.resonanceScatter = 0.2f;
        s.impactHardness = 0.9f;
        s.impactMass = 0.15f;
        s.impactBrightness = 0.65f;
        s.impactPosition = 0.3f;
        s.bodySize = 0.3f;
        s.bodyMaterial = 0.2f;
        s.bodyMix = 0.25f;
        s.stereoSpread = 0.6f;
        s.coupling = 0.7f;
        s.warmth = 0.15f;
        s.voiceMode = kVoice4;
        s.adsrAttackMs = 1.0f;
        s.adsrDecayMs = 2000.0f;
        s.adsrSustainLevel = 0.0f;
        s.adsrReleaseMs = 600.0f;
        s.adsrAmount = 1.0f;
        s.adsrDecayCurve = -0.4f;
        s.partialCount = 1.0f; // 96
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Hollow Organ";
        p.category = "Keys";
        auto& s = p.state;
        s.releaseTimeMs = 50.0f;
        s.harmonicLevelPlain = 1.4f;
        s.residualLevelPlain = 0.15f;
        s.harmonicFilterType = kFilterOddOnly;
        s.warmth = 0.35f;
        s.coupling = 0.2f;
        s.voiceMode = kVoice8;
        s.stereoSpread = 0.3f;
        s.detuneSpread = 0.04f;
        s.mod1Enable = 1.0f;
        s.mod1Waveform = kWaveSine;
        s.mod1RateSync = 0.0f;
        s.mod1Rate = 0.8416013f;  // authored as normalizeModRate(6.0f)
        s.mod1Depth = 0.06f;
        s.mod1Target = kTargetFreq;
        s.adsrAttackMs = 20.0f;
        s.adsrDecayMs = 50.0f;
        s.adsrSustainLevel = 1.0f;
        s.adsrReleaseMs = 60.0f;
        s.adsrAmount = 0.6f;
        presets.push_back(p);
    }

    // ========================================================================
    // Brass & Winds — wind instrument textures
    // ========================================================================
    {
        PresetDef p;
        p.name = "Brass Section";
        p.category = "Brass and Winds";
        auto& s = p.state;
        s.releaseTimeMs = 120.0f;
        s.harmonicLevelPlain = 1.3f;
        s.residualLevelPlain = 0.5f;
        s.brightnessPlain = 0.35f;
        s.warmth = 0.55f;
        s.coupling = 0.4f;
        s.exciterType = kExciterBow;
        s.physModelMix = 0.35f;
        s.resonanceDecay = 0.54729074f;  // authored as normalizeResDecay(0.3f)
        s.resonanceBrightness = 0.6f;
        s.bowPressure = 0.5f;
        s.bowSpeed = 0.65f;
        s.bowPosition = 0.25f;
        s.bodySize = 0.5f;
        s.bodyMaterial = 0.3f;
        s.bodyMix = 0.3f;
        s.voiceMode = kVoice4;
        s.stereoSpread = 0.4f;
        s.detuneSpread = 0.05f;
        s.adsrAttackMs = 30.0f;
        s.adsrDecayMs = 100.0f;
        s.adsrSustainLevel = 0.85f;
        s.adsrReleaseMs = 150.0f;
        s.adsrAmount = 0.7f;
        s.adsrAttackCurve = 0.3f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Breathy Flute";
        p.category = "Brass and Winds";
        auto& s = p.state;
        s.releaseTimeMs = 100.0f;
        s.harmonicLevelPlain = 0.9f;
        s.residualLevelPlain = 1.1f;
        s.brightnessPlain = 0.25f;
        s.warmth = 0.3f;
        s.physModelMix = 0.25f;
        s.resonanceDecay = 0.43575558f;  // authored as normalizeResDecay(0.15f)
        s.resonanceBrightness = 0.5f;
        s.bodySize = 0.3f;
        s.bodyMaterial = 0.6f;
        s.bodyMix = 0.2f;
        s.mod1Enable = 1.0f;
        s.mod1Waveform = kWaveSine;
        s.mod1RateSync = 0.0f;
        s.mod1Rate = 0.8301538f;  // authored as normalizeModRate(5.5f)
        s.mod1Depth = 0.06f;
        s.mod1RangeStart = 0.0f;  // authored as normalizeRange(1)
        s.mod1RangeEnd = 0.03157895f;  // authored as normalizeRange(4)
        s.mod1Target = kTargetFreq;
        s.adsrAttackMs = 60.0f;
        s.adsrSustainLevel = 0.9f;
        s.adsrReleaseMs = 120.0f;
        s.adsrAmount = 0.6f;
        s.adsrAttackCurve = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Clarinet Reed";
        p.category = "Brass and Winds";
        auto& s = p.state;
        s.releaseTimeMs = 80.0f;
        s.harmonicLevelPlain = 1.2f;
        s.residualLevelPlain = 0.7f;
        s.harmonicFilterType = kFilterOddOnly;
        s.warmth = 0.4f;
        s.entropy = 0.1f;
        s.exciterType = kExciterBow;
        s.physModelMix = 0.3f;
        s.resonanceDecay = 0.48204684f;  // authored as normalizeResDecay(0.2f)
        s.resonanceBrightness = 0.45f;
        s.bowPressure = 0.4f;
        s.bowSpeed = 0.6f;
        s.bowPosition = 0.3f;
        s.bodySize = 0.35f;
        s.bodyMaterial = 0.55f;
        s.bodyMix = 0.25f;
        s.voiceMode = kVoice4;
        s.adsrAttackMs = 25.0f;
        s.adsrSustainLevel = 0.95f;
        s.adsrReleaseMs = 100.0f;
        s.adsrAmount = 0.65f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Horn Swell";
        p.category = "Brass and Winds";
        auto& s = p.state;
        s.releaseTimeMs = 250.0f;
        s.harmonicLevelPlain = 1.2f;
        s.residualLevelPlain = 0.45f;
        s.brightnessPlain = 0.15f;
        s.warmth = 0.65f;
        s.coupling = 0.5f;
        s.stereoSpread = 0.35f;
        s.exciterType = kExciterBow;
        s.physModelMix = 0.3f;
        s.resonanceDecay = 0.593582f;  // authored as normalizeResDecay(0.4f)
        s.resonanceBrightness = 0.5f;
        s.bowPressure = 0.55f;
        s.bowSpeed = 0.5f;
        s.bowPosition = 0.22f;
        s.bodySize = 0.55f;
        s.bodyMaterial = 0.35f;
        s.bodyMix = 0.25f;
        s.sympatheticAmount = 0.15f;
        s.sympatheticDecay = 0.5f;
        s.voiceMode = kVoice4;
        s.evolutionEnable = 1.0f;
        s.evolutionSpeed = 0.30102998f;  // authored as normalizeEvoSpeed(0.08f)
        s.evolutionDepth = 0.2f;
        s.evolutionMode = kEvoPingPong;
        s.adsrAttackMs = 200.0f;
        s.adsrDecayMs = 150.0f;
        s.adsrSustainLevel = 0.85f;
        s.adsrReleaseMs = 300.0f;
        s.adsrAmount = 0.75f;
        s.adsrAttackCurve = 0.7f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Didgeridoo";
        p.category = "Brass and Winds";
        auto& s = p.state;
        s.releaseTimeMs = 400.0f;
        s.harmonicLevelPlain = 1.0f;
        s.residualLevelPlain = 0.9f;
        s.brightnessPlain = -0.3f;
        s.harmonicFilterType = kFilterLowPartials;
        s.warmth = 0.7f;
        s.coupling = 0.6f;
        s.stability = 0.4f;
        s.exciterType = kExciterBow;
        s.physModelMix = 0.4f;
        s.resonanceDecay = 0.6294883f;  // authored as normalizeResDecay(0.5f)
        s.resonanceBrightness = 0.3f;
        s.bowPressure = 0.6f;
        s.bowSpeed = 0.35f;
        s.bowPosition = 0.35f;
        s.bodySize = 0.9f;
        s.bodyMaterial = 0.55f;
        s.bodyMix = 0.45f;
        s.feedbackAmount = 0.2f;
        s.feedbackDecay = 0.35f;
        s.mod1Enable = 1.0f;
        s.mod1Waveform = kWaveSine;
        s.mod1RateSync = 0.0f;
        s.mod1Rate = 0.44747284f;  // authored as normalizeModRate(0.3f)
        s.mod1Depth = 0.15f;
        s.mod1RangeStart = 0.0f;  // authored as normalizeRange(1)
        s.mod1RangeEnd = 0.05263158f;  // authored as normalizeRange(6)
        s.mod1Target = kTargetAmp;
        s.adsrAttackMs = 50.0f;
        s.adsrSustainLevel = 0.95f;
        s.adsrReleaseMs = 500.0f;
        s.adsrAmount = 0.5f;
        s.partialCount = 2.0f / 3.0f;
        presets.push_back(p);
    }

    // ========================================================================
    // Drums & Perc — percussive and transient-heavy textures
    // ========================================================================
    {
        PresetDef p;
        p.name = "Struck Metal";
        p.category = "Drums and Perc";
        auto& s = p.state;
        s.releaseTimeMs = 300.0f;
        s.inharmonicityAmount = 0.4f;
        s.harmonicLevelPlain = 1.3f;
        s.residualLevelPlain = 0.5f;
        s.brightnessPlain = 0.6f;
        s.transientEmphasisPlain = 0.5f;
        s.exciterType = kExciterImpact;
        s.physModelMix = 0.85f;
        s.resonanceDecay = 0.80626726f;  // authored as normalizeResDecay(1.5f)
        s.resonanceBrightness = 0.7f;
        s.resonanceStretch = 0.5f;
        s.resonanceScatter = 0.3f;
        s.impactHardness = 0.75f;
        s.impactMass = 0.5f;
        s.impactBrightness = 0.6f;
        s.impactPosition = 0.35f;
        s.bodySize = 0.4f;
        s.bodyMaterial = 0.15f;
        s.bodyMix = 0.3f;
        s.coupling = 0.65f;
        s.sympatheticAmount = 0.2f;
        s.sympatheticDecay = 0.5f;
        s.voiceMode = kVoice4;
        s.adsrAttackMs = 1.0f;
        s.adsrDecayMs = 1500.0f;
        s.adsrSustainLevel = 0.0f;
        s.adsrReleaseMs = 300.0f;
        s.adsrAmount = 1.0f;
        s.adsrDecayCurve = -0.5f;
        s.partialCount = 1.0f; // 96
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Tuned Drum";
        p.category = "Drums and Perc";
        auto& s = p.state;
        s.releaseTimeMs = 100.0f;
        s.inharmonicityAmount = 0.3f;
        s.harmonicLevelPlain = 1.1f;
        s.residualLevelPlain = 0.9f;
        s.transientEmphasisPlain = 1.0f;
        s.exciterType = kExciterImpact;
        s.physModelMix = 0.7f;
        s.resonanceDecay = 0.51795316f;  // authored as normalizeResDecay(0.25f)
        s.resonanceBrightness = 0.45f;
        s.impactHardness = 0.5f;
        s.impactMass = 0.6f;
        s.impactBrightness = 0.45f;
        s.impactPosition = 0.45f;
        s.bodySize = 0.55f;
        s.bodyMaterial = 0.7f;
        s.bodyMix = 0.45f;
        s.warmth = 0.35f;
        s.voiceMode = kVoice4;
        s.adsrAttackMs = 1.0f;
        s.adsrDecayMs = 250.0f;
        s.adsrSustainLevel = 0.0f;
        s.adsrReleaseMs = 100.0f;
        s.adsrAmount = 1.0f;
        s.adsrAttackCurve = -0.5f;
        s.adsrDecayCurve = -0.7f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Gamelan Gong";
        p.category = "Drums and Perc";
        auto& s = p.state;
        s.releaseTimeMs = 500.0f;
        s.inharmonicityAmount = 0.35f;
        s.harmonicLevelPlain = 1.5f;
        s.residualLevelPlain = 0.3f;
        s.brightnessPlain = 0.4f;
        s.exciterType = kExciterImpact;
        s.physModelMix = 0.9f;
        s.resonanceDecay = 0.91780245f;  // authored as normalizeResDecay(3.0f)
        s.resonanceBrightness = 0.55f;
        s.resonanceStretch = 0.35f;
        s.resonanceScatter = 0.25f;
        s.impactHardness = 0.6f;
        s.impactMass = 0.7f;
        s.impactBrightness = 0.5f;
        s.impactPosition = 0.4f;
        s.bodySize = 0.8f;
        s.bodyMaterial = 0.25f;
        s.bodyMix = 0.4f;
        s.coupling = 0.75f;
        s.warmth = 0.25f;
        s.sympatheticAmount = 0.4f;
        s.sympatheticDecay = 0.85f;
        s.stereoSpread = 0.45f;
        s.voiceMode = kVoice4;
        s.adsrAttackMs = 1.0f;
        s.adsrDecayMs = 3000.0f;
        s.adsrSustainLevel = 0.0f;
        s.adsrAmount = 1.0f;
        s.adsrDecayCurve = -0.3f;
        s.partialCount = 1.0f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Wood Block";
        p.category = "Drums and Perc";
        auto& s = p.state;
        s.releaseTimeMs = 40.0f;
        s.inharmonicityAmount = 0.5f;
        s.harmonicLevelPlain = 0.9f;
        s.residualLevelPlain = 1.0f;
        s.transientEmphasisPlain = 1.2f;
        s.exciterType = kExciterImpact;
        s.physModelMix = 0.8f;
        s.resonanceDecay = 0.28831413f;  // authored as normalizeResDecay(0.06f)
        s.resonanceBrightness = 0.5f;
        s.resonanceScatter = 0.1f;
        s.impactHardness = 0.65f;
        s.impactMass = 0.3f;
        s.impactBrightness = 0.5f;
        s.impactPosition = 0.4f;
        s.bodySize = 0.2f;
        s.bodyMaterial = 0.65f;
        s.bodyMix = 0.55f;
        s.warmth = 0.25f;
        s.voiceMode = kVoice4;
        s.adsrAttackMs = 1.0f;
        s.adsrDecayMs = 80.0f;
        s.adsrSustainLevel = 0.0f;
        s.adsrReleaseMs = 40.0f;
        s.adsrAmount = 1.0f;
        s.adsrDecayCurve = -0.8f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Cymbal Wash";
        p.category = "Drums and Perc";
        auto& s = p.state;
        s.releaseTimeMs = 800.0f;
        s.inharmonicityAmount = 0.2f;
        s.harmonicLevelPlain = 0.7f;
        s.residualLevelPlain = 1.4f;
        s.brightnessPlain = 0.45f;
        s.exciterType = kExciterImpact;
        s.physModelMix = 0.6f;
        s.resonanceDecay = 0.85255855f;  // authored as normalizeResDecay(2.0f)
        s.resonanceBrightness = 0.7f;
        s.resonanceStretch = 0.6f;
        s.resonanceScatter = 0.45f;
        s.impactHardness = 0.5f;
        s.impactMass = 0.25f;
        s.impactBrightness = 0.6f;
        s.impactPosition = 0.2f;
        s.bodySize = 0.5f;
        s.bodyMaterial = 0.2f;
        s.bodyMix = 0.25f;
        s.coupling = 0.5f;
        s.entropy = 0.15f;
        s.stereoSpread = 0.55f;
        s.sympatheticAmount = 0.15f;
        s.sympatheticDecay = 0.4f;
        s.mod1Enable = 1.0f;
        s.mod1Waveform = kWaveSine;
        s.mod1RateSync = 0.0f;
        s.mod1Rate = 0.30293575f;  // authored as normalizeModRate(0.1f)
        s.mod1Depth = 0.1f;
        s.mod1Target = kTargetPan;
        s.adsrAttackMs = 1.0f;
        s.adsrDecayMs = 2500.0f;
        s.adsrSustainLevel = 0.0f;
        s.adsrReleaseMs = 500.0f;
        s.adsrAmount = 0.85f;
        s.adsrDecayCurve = -0.2f;
        s.partialCount = 1.0f;
        presets.push_back(p);
    }

    // ========================================================================
    // Pads & Drones — sustained, evolving textures
    // ========================================================================
    {
        PresetDef p;
        p.name = "Frozen Cathedral";
        p.category = "Pads and Drones";
        auto& s = p.state;
        s.releaseTimeMs = 2000.0f;
        s.harmonicLevelPlain = 1.1f;
        s.residualLevelPlain = 0.2f;
        s.brightnessPlain = 0.2f;
        s.freeze = 1;
        s.warmth = 0.6f;
        s.coupling = 0.5f;
        s.stability = 0.5f;
        s.entropy = 0.05f;
        s.stereoSpread = 0.85f;
        s.detuneSpread = 0.2f;
        s.physModelMix = 0.2f;
        s.resonanceDecay = 0.91780245f;  // authored as normalizeResDecay(3.0f)
        s.resonanceBrightness = 0.4f;
        s.bodySize = 0.9f;
        s.bodyMaterial = 0.5f;
        s.bodyMix = 0.25f;
        s.sympatheticAmount = 0.35f;
        s.sympatheticDecay = 0.9f;
        s.voiceMode = kVoice4;
        s.mod1Enable = 1.0f;
        s.mod1Waveform = kWaveSine;
        s.mod1RateSync = 0.0f;
        s.mod1Rate = 0.18238549f;  // authored as normalizeModRate(0.04f)
        s.mod1Depth = 0.15f;
        s.mod1Target = kTargetAmp;
        s.mod2Enable = 1.0f;
        s.mod2Waveform = kWaveTri;
        s.mod2RateSync = 0.0f;
        s.mod2Rate = 0.25601038f;  // authored as normalizeModRate(0.07f)
        s.mod2Depth = 0.12f;
        s.mod2RangeStart = 0.11578948f;  // authored as normalizeRange(12)
        s.mod2RangeEnd = 0.66315794f;  // authored as normalizeRange(64)
        s.mod2Target = kTargetPan;
        s.partialCount = 1.0f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Evolving Texture";
        p.category = "Pads and Drones";
        auto& s = p.state;
        s.releaseTimeMs = 1500.0f;
        s.harmonicLevelPlain = 1.15f;
        s.residualLevelPlain = 0.5f;
        s.warmth = 0.45f;
        s.entropy = 0.12f;
        s.stereoSpread = 0.65f;
        s.detuneSpread = 0.18f;
        s.evolutionEnable = 1.0f;
        s.evolutionSpeed = 0.35972708f;  // authored as normalizeEvoSpeed(0.12f)
        s.evolutionDepth = 0.65f;
        s.evolutionMode = kEvoRandomWalk;
        s.physModelMix = 0.15f;
        s.resonanceDecay = 0.7410234f;  // authored as normalizeResDecay(1.0f)
        s.bodySize = 0.6f;
        s.bodyMix = 0.15f;
        s.sympatheticAmount = 0.2f;
        s.sympatheticDecay = 0.7f;
        s.voiceMode = kVoice4;
        s.mod1Enable = 1.0f;
        s.mod1Waveform = kWaveTri;
        s.mod1RateSync = 0.0f;
        s.mod1Rate = 0.3802669f;  // authored as normalizeModRate(0.18f)
        s.mod1Depth = 0.12f;
        s.mod1RangeStart = 0.05263158f;  // authored as normalizeRange(6)
        s.mod1RangeEnd = 0.3263158f;  // authored as normalizeRange(32)
        s.mod1Target = kTargetAmp;
        s.mod2Enable = 1.0f;
        s.mod2Waveform = kWaveSine;
        s.mod2RateSync = 0.0f;
        s.mod2Rate = 0.44747284f;  // authored as normalizeModRate(0.3f)
        s.mod2Depth = 0.08f;
        s.mod2Target = kTargetPan;
        s.adsrAttackMs = 300.0f;
        s.adsrSustainLevel = 0.9f;
        s.adsrReleaseMs = 1000.0f;
        s.adsrAmount = 0.4f;
        s.adsrAttackCurve = 0.6f;
        s.partialCount = 2.0f / 3.0f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Feedback Drone";
        p.category = "Pads and Drones";
        auto& s = p.state;
        s.releaseTimeMs = 3000.0f;
        s.harmonicLevelPlain = 1.2f;
        s.residualLevelPlain = 0.4f;
        s.brightnessPlain = -0.15f;
        s.harmonicFilterType = kFilterLowPartials;
        s.warmth = 0.75f;
        s.coupling = 0.6f;
        s.stability = 0.55f;
        s.entropy = 0.08f;
        s.stereoSpread = 0.55f;
        s.feedbackAmount = 0.4f;
        s.feedbackDecay = 0.45f;
        s.physModelMix = 0.25f;
        s.resonanceDecay = 0.88846487f;  // authored as normalizeResDecay(2.5f)
        s.resonanceBrightness = 0.35f;
        s.bodySize = 0.8f;
        s.bodyMaterial = 0.5f;
        s.bodyMix = 0.2f;
        s.sympatheticAmount = 0.3f;
        s.sympatheticDecay = 0.85f;
        s.mod1Enable = 1.0f;
        s.mod1Waveform = kWaveSine;
        s.mod1RateSync = 0.0f;
        s.mod1Rate = 0.12055025f;  // authored as normalizeModRate(0.025f)
        s.mod1Depth = 0.18f;
        s.mod1Target = kTargetAmp;
        s.partialCount = 1.0f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Crystalline Bed";
        p.category = "Pads and Drones";
        auto& s = p.state;
        s.releaseTimeMs = 2500.0f;
        s.harmonicLevelPlain = 1.4f;
        s.residualLevelPlain = 0.1f;
        s.brightnessPlain = 0.6f;
        s.harmonicFilterType = kFilterHighPartials;
        s.stereoSpread = 0.9f;
        s.detuneSpread = 0.25f;
        s.exciterType = kExciterImpact;
        s.physModelMix = 0.5f;
        s.resonanceDecay = 0.942607f;  // authored as normalizeResDecay(3.5f)
        s.resonanceBrightness = 0.75f;
        s.resonanceStretch = 0.3f;
        s.impactHardness = 0.85f;
        s.impactMass = 0.1f;
        s.bodySize = 0.35f;
        s.bodyMaterial = 0.25f;
        s.bodyMix = 0.2f;
        s.coupling = 0.5f;
        s.sympatheticAmount = 0.4f;
        s.sympatheticDecay = 0.9f;
        s.voiceMode = kVoice4;
        s.mod1Enable = 1.0f;
        s.mod1Waveform = kWaveSine;
        s.mod1RateSync = 0.0f;
        s.mod1Rate = 0.211743f;  // authored as normalizeModRate(0.05f)
        s.mod1Depth = 0.1f;
        s.mod1Target = kTargetFreq;
        s.mod2Enable = 1.0f;
        s.mod2Waveform = kWaveTri;
        s.mod2RateSync = 0.0f;
        s.mod2Rate = 0.27357823f;  // authored as normalizeModRate(0.08f)
        s.mod2Depth = 0.15f;
        s.mod2Target = kTargetPan;
        s.partialCount = 1.0f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Bowed Ambient";
        p.category = "Pads and Drones";
        auto& s = p.state;
        s.releaseTimeMs = 2000.0f;
        s.harmonicLevelPlain = 1.0f;
        s.residualLevelPlain = 0.3f;
        s.brightnessPlain = -0.1f;
        s.warmth = 0.5f;
        s.coupling = 0.4f;
        s.stability = 0.45f;
        s.stereoSpread = 0.7f;
        s.detuneSpread = 0.15f;
        s.exciterType = kExciterBow;
        s.physModelMix = 0.5f;
        s.resonanceType = kResonanceWaveguide;
        s.resonanceDecay = 0.88846487f;  // authored as normalizeResDecay(2.5f)
        s.resonanceBrightness = 0.4f;
        s.waveguideStiffness = 0.1f;
        s.bowPressure = 0.2f;
        s.bowSpeed = 0.35f;
        s.bowPosition = 0.25f;
        s.bodySize = 0.75f;
        s.bodyMaterial = 0.55f;
        s.bodyMix = 0.3f;
        s.sympatheticAmount = 0.35f;
        s.sympatheticDecay = 0.85f;
        s.voiceMode = kVoice4;
        s.mod1Enable = 1.0f;
        s.mod1Waveform = kWaveSine;
        s.mod1RateSync = 0.0f;
        s.mod1Rate = 0.23572983f;  // authored as normalizeModRate(0.06f)
        s.mod1Depth = 0.12f;
        s.mod1Target = kTargetAmp;
        s.mod2Enable = 1.0f;
        s.mod2Waveform = kWaveTri;
        s.mod2RateSync = 0.0f;
        s.mod2Rate = 0.30293575f;  // authored as normalizeModRate(0.1f)
        s.mod2Depth = 0.1f;
        s.mod2RangeStart = 0.073684216f;  // authored as normalizeRange(8)
        s.mod2RangeEnd = 0.49473685f;  // authored as normalizeRange(48)
        s.mod2Target = kTargetPan;
        s.adsrAttackMs = 500.0f;
        s.adsrSustainLevel = 0.95f;
        s.adsrReleaseMs = 1500.0f;
        s.adsrAmount = 0.45f;
        s.adsrAttackCurve = 0.7f;
        s.partialCount = 2.0f / 3.0f;
        presets.push_back(p);
    }

    // ========================================================================
    // Found Sound — experimental/textural presets
    // ========================================================================
    {
        PresetDef p;
        p.name = "Chaos Machine";
        p.category = "Found Sound";
        auto& s = p.state;
        s.releaseTimeMs = 150.0f;
        s.inharmonicityAmount = 0.15f;
        s.harmonicLevelPlain = 1.2f;
        s.residualLevelPlain = 0.8f;
        s.entropy = 0.45f;
        s.coupling = 0.7f;
        s.stability = 0.1f;
        s.warmth = 0.2f;
        s.feedbackAmount = 0.55f;
        s.feedbackDecay = 0.35f;
        s.exciterType = kExciterImpact;
        s.physModelMix = 0.6f;
        s.resonanceDecay = 0.593582f;  // authored as normalizeResDecay(0.4f)
        s.resonanceBrightness = 0.65f;
        s.resonanceStretch = 0.6f;
        s.resonanceScatter = 0.5f;
        s.impactHardness = 0.7f;
        s.impactMass = 0.3f;
        s.impactBrightness = 0.6f;
        s.bodySize = 0.3f;
        s.bodyMaterial = 0.2f;
        s.bodyMix = 0.35f;
        s.mod1Enable = 1.0f;
        s.mod1Waveform = kWaveRSH;
        s.mod1RateSync = 0.0f;
        s.mod1Rate = 0.77068913f;  // authored as normalizeModRate(3.5f)
        s.mod1Depth = 0.3f;
        s.mod1Target = kTargetFreq;
        s.mod2Enable = 1.0f;
        s.mod2Waveform = kWaveSquare;
        s.mod2RateSync = 0.0f;
        s.mod2Rate = 0.6832027f;  // authored as normalizeModRate(1.8f)
        s.mod2Depth = 0.25f;
        s.mod2RangeStart = 0.0f;  // authored as normalizeRange(1)
        s.mod2RangeEnd = 0.3263158f;  // authored as normalizeRange(32)
        s.mod2Target = kTargetAmp;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Industrial Reson";
        p.category = "Found Sound";
        auto& s = p.state;
        s.releaseTimeMs = 200.0f;
        s.inharmonicityAmount = 0.25f;
        s.harmonicLevelPlain = 1.3f;
        s.residualLevelPlain = 1.0f;
        s.transientEmphasisPlain = 0.7f;
        s.entropy = 0.3f;
        s.coupling = 0.55f;
        s.exciterType = kExciterImpact;
        s.physModelMix = 0.7f;
        s.resonanceDecay = 0.6588259f;  // authored as normalizeResDecay(0.6f)
        s.resonanceBrightness = 0.6f;
        s.resonanceStretch = 0.45f;
        s.resonanceScatter = 0.4f;
        s.impactHardness = 0.8f;
        s.impactMass = 0.55f;
        s.impactBrightness = 0.55f;
        s.impactPosition = 0.25f;
        s.bodySize = 0.45f;
        s.bodyMaterial = 0.15f;
        s.bodyMix = 0.35f;
        s.stereoSpread = 0.4f;
        s.mod1Enable = 1.0f;
        s.mod1Waveform = kWaveSaw;
        s.mod1RateSync = 0.0f;
        s.mod1Rate = 0.576514f;  // authored as normalizeModRate(0.8f)
        s.mod1Depth = 0.2f;
        s.mod1RangeStart = 0.03157895f;  // authored as normalizeRange(4)
        s.mod1RangeEnd = 0.49473685f;  // authored as normalizeRange(48)
        s.mod1Target = kTargetAmp;
        s.adsrAttackMs = 2.0f;
        s.adsrDecayMs = 500.0f;
        s.adsrSustainLevel = 0.2f;
        s.adsrReleaseMs = 200.0f;
        s.adsrAmount = 0.8f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Bowed Glass";
        p.category = "Found Sound";
        auto& s = p.state;
        s.releaseTimeMs = 600.0f;
        s.inharmonicityAmount = 0.45f;
        s.harmonicLevelPlain = 1.4f;
        s.residualLevelPlain = 0.25f;
        s.brightnessPlain = 0.45f;
        s.harmonicFilterType = kFilterEvenOnly;
        s.exciterType = kExciterBow;
        s.physModelMix = 0.7f;
        s.resonanceDecay = 0.85255855f;  // authored as normalizeResDecay(2.0f)
        s.resonanceBrightness = 0.65f;
        s.resonanceStretch = 0.35f;
        s.bowPressure = 0.25f;
        s.bowSpeed = 0.4f;
        s.bowPosition = 0.1f;
        s.bodySize = 0.25f;
        s.bodyMaterial = 0.2f;
        s.bodyMix = 0.3f;
        s.coupling = 0.75f;
        s.warmth = 0.15f;
        s.stereoSpread = 0.5f;
        s.sympatheticAmount = 0.3f;
        s.sympatheticDecay = 0.7f;
        s.mod1Enable = 1.0f;
        s.mod1Waveform = kWaveSine;
        s.mod1RateSync = 0.0f;
        s.mod1Rate = 0.3562801f;  // authored as normalizeModRate(0.15f)
        s.mod1Depth = 0.1f;
        s.mod1Target = kTargetPan;
        s.partialCount = 1.0f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Alien Transmission";
        p.category = "Found Sound";
        auto& s = p.state;
        s.releaseTimeMs = 400.0f;
        s.inharmonicityAmount = 0.1f;
        s.harmonicLevelPlain = 1.1f;
        s.residualLevelPlain = 0.6f;
        s.brightnessPlain = 0.3f;
        s.warmth = 0.3f;
        s.stability = 0.7f;
        s.entropy = 0.2f;
        s.feedbackAmount = 0.35f;
        s.feedbackDecay = 0.5f;
        s.exciterType = kExciterBow;
        s.physModelMix = 0.4f;
        s.resonanceType = kResonanceWaveguide;
        s.resonanceDecay = 0.7410234f;  // authored as normalizeResDecay(1.0f)
        s.resonanceBrightness = 0.55f;
        s.waveguideStiffness = 0.5f;
        s.waveguidePickPosition = 0.35f;
        s.bowPressure = 0.6f;
        s.bowSpeed = 0.3f;
        s.bowPosition = 0.05f;
        s.stereoSpread = 0.7f;
        s.detuneSpread = 0.3f;
        s.mod1Enable = 1.0f;
        s.mod1Waveform = kWaveRSH;
        s.mod1RateSync = 0.0f;
        s.mod1Rate = 0.5386656f;  // authored as normalizeModRate(0.6f)
        s.mod1Depth = 0.25f;
        s.mod1Target = kTargetFreq;
        s.mod2Enable = 1.0f;
        s.mod2Waveform = kWaveSaw;
        s.mod2RateSync = 0.0f;
        s.mod2Rate = 0.3941285f;  // authored as normalizeModRate(0.2f)
        s.mod2Depth = 0.2f;
        s.mod2Target = kTargetAmp;
        s.evolutionEnable = 1.0f;
        s.evolutionSpeed = 0.30102998f;  // authored as normalizeEvoSpeed(0.08f)
        s.evolutionDepth = 0.7f;
        s.evolutionMode = kEvoRandomWalk;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Object Study";
        p.category = "Found Sound";
        auto& s = p.state;
        s.releaseTimeMs = 180.0f;
        s.inharmonicityAmount = 0.35f;
        s.harmonicLevelPlain = 1.1f;
        s.residualLevelPlain = 1.1f;
        s.transientEmphasisPlain = 0.9f;
        s.brightnessPlain = 0.1f;
        s.warmth = 0.3f;
        s.stability = 0.25f;
        s.entropy = 0.15f;
        s.exciterType = kExciterImpact;
        s.physModelMix = 0.55f;
        s.resonanceDecay = 0.5720953f;  // authored as normalizeResDecay(0.35f)
        s.resonanceBrightness = 0.55f;
        s.resonanceStretch = 0.2f;
        s.resonanceScatter = 0.2f;
        s.impactHardness = 0.55f;
        s.impactMass = 0.4f;
        s.impactBrightness = 0.5f;
        s.impactPosition = 0.3f;
        s.bodySize = 0.45f;
        s.bodyMaterial = 0.45f;
        s.bodyMix = 0.4f;
        s.sympatheticAmount = 0.2f;
        s.sympatheticDecay = 0.45f;
        s.stereoSpread = 0.35f;
        s.voiceMode = kVoice4;
        s.feedbackAmount = 0.15f;
        s.feedbackDecay = 0.3f;
        s.adsrAttackMs = 1.0f;
        s.adsrDecayMs = 400.0f;
        s.adsrSustainLevel = 0.1f;
        s.adsrReleaseMs = 200.0f;
        s.adsrAmount = 0.9f;
        s.adsrDecayCurve = -0.4f;
        presets.push_back(p);
    }

    // ========================================================================
    // Presets that shipped without a definition (decoded from the shipped files by the processor:
    // getState(setState(v1 preset)); state-path audit T4, user ruling 2026-11-30)
    // ========================================================================
    {
        PresetDef p;
        p.name = "Flute Breath";
        p.category = "Brass and Winds";
        auto& s = p.state;
        s.masterGain = 0.5f;
        s.residualLevelPlain = 1.4f;
        s.brightnessPlain = 0.29999995f;
        s.responsiveness = 0.6f;
        s.warmth = 0.3f;
        s.resonanceDecay = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Reed Buzz";
        p.category = "Brass and Winds";
        auto& s = p.state;
        s.releaseTimeMs = 80.0f;
        s.masterGain = 0.5f;
        s.harmonicLevelPlain = 1.4f;
        s.residualLevelPlain = 1.0f;
        s.brightnessPlain = 0.20000005f;
        s.harmonicFilterType = 1;
        s.responsiveness = 0.7f;
        s.warmth = 0.4f;
        s.entropy = 0.1f;
        s.resonanceDecay = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Woodwind Choir";
        p.category = "Brass and Winds";
        auto& s = p.state;
        s.releaseTimeMs = 250.0f;
        s.masterGain = 0.5f;
        s.harmonicLevelPlain = 1.3f;
        s.residualLevelPlain = 0.8f;
        s.brightnessPlain = 0.100000024f;
        s.stereoSpread = 0.5f;
        s.detuneSpread = 0.12f;
        s.warmth = 0.5f;
        s.resonanceDecay = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Metallic Ring";
        p.category = "Drums and Perc";
        auto& s = p.state;
        s.releaseTimeMs = 300.0f;
        s.inharmonicityAmount = 0.5f;
        s.masterGain = 0.5f;
        s.harmonicLevelPlain = 1.8f;
        s.residualLevelPlain = 0.4f;
        s.brightnessPlain = 0.70000005f;
        s.responsiveness = 0.6f;
        s.coupling = 0.6f;
        s.resonanceDecay = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Noise Burst";
        p.category = "Drums and Perc";
        auto& s = p.state;
        s.releaseTimeMs = 40.0f;
        s.masterGain = 0.5f;
        s.harmonicLevelPlain = 0.3f;
        s.residualLevelPlain = 2.0f;
        s.transientEmphasisPlain = 1.5f;
        s.responsiveness = 1.0f;
        s.entropy = 0.3f;
        s.resonanceDecay = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Tonal Percussion";
        p.category = "Drums and Perc";
        auto& s = p.state;
        s.releaseTimeMs = 60.0f;
        s.masterGain = 0.5f;
        s.residualLevelPlain = 1.6f;
        s.transientEmphasisPlain = 1.2f;
        s.responsiveness = 0.9f;
        s.stability = 0.3f;
        s.resonanceDecay = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Field Recording";
        p.category = "Found Sound";
        auto& s = p.state;
        s.releaseTimeMs = 500.0f;
        s.inharmonicityAmount = 0.2f;
        s.masterGain = 0.5f;
        s.harmonicLevelPlain = 0.8f;
        s.residualLevelPlain = 1.8f;
        s.brightnessPlain = -0.100000024f;
        s.stereoSpread = 0.6f;
        s.mod1Enable = 1.0f;
        s.mod1Waveform = 1.0f;
        s.mod1Rate = 0.5146787f;
        s.mod1Depth = 0.2f;
        s.entropy = 0.2f;
        s.resonanceDecay = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Glass Resonance";
        p.category = "Found Sound";
        auto& s = p.state;
        s.releaseTimeMs = 400.0f;
        s.inharmonicityAmount = 0.5f;
        s.masterGain = 0.5f;
        s.harmonicLevelPlain = 1.8f;
        s.residualLevelPlain = 0.4f;
        s.brightnessPlain = 0.5f;
        s.harmonicFilterType = 2;
        s.responsiveness = 0.4f;
        s.stereoSpread = 0.4f;
        s.warmth = 0.2f;
        s.coupling = 0.8f;
        s.resonanceDecay = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Mallet Bright";
        p.category = "Keys";
        auto& s = p.state;
        s.inharmonicityAmount = 0.6f;
        s.masterGain = 0.5f;
        s.harmonicLevelPlain = 1.4f;
        s.residualLevelPlain = 0.8f;
        s.brightnessPlain = 0.6f;
        s.transientEmphasisPlain = 0.7f;
        s.responsiveness = 0.7f;
        s.resonanceDecay = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Organ Sustain";
        p.category = "Keys";
        auto& s = p.state;
        s.releaseTimeMs = 60.0f;
        s.masterGain = 0.5f;
        s.harmonicLevelPlain = 1.8f;
        s.residualLevelPlain = 0.2f;
        s.harmonicFilterType = 1;
        s.responsiveness = 0.7f;
        s.warmth = 0.3f;
        s.resonanceDecay = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Piano Attack";
        p.category = "Keys";
        auto& s = p.state;
        s.releaseTimeMs = 80.0f;
        s.inharmonicityAmount = 0.85f;
        s.masterGain = 0.5f;
        s.harmonicLevelPlain = 1.2f;
        s.residualLevelPlain = 1.2f;
        s.transientEmphasisPlain = 1.0f;
        s.responsiveness = 0.8f;
        s.coupling = 0.6f;
        s.stability = 0.5f;
        s.resonanceDecay = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Ambient Wash";
        p.category = "Pads and Drones";
        auto& s = p.state;
        s.releaseTimeMs = 2000.0f;
        s.masterGain = 0.5f;
        s.harmonicLevelPlain = 1.2f;
        s.residualLevelPlain = 0.8f;
        s.brightnessPlain = -0.19999999f;
        s.responsiveness = 0.2f;
        s.stereoSpread = 0.8f;
        s.mod1Enable = 1.0f;
        s.mod1Rate = 0.30293575f;
        s.mod1Depth = 0.2f;
        s.mod1Target = 1.0f;
        s.warmth = 0.7f;
        s.resonanceDecay = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Drone Engine";
        p.category = "Pads and Drones";
        auto& s = p.state;
        s.releaseTimeMs = 3000.0f;
        s.masterGain = 0.5f;
        s.harmonicLevelPlain = 1.6f;
        s.residualLevelPlain = 0.6f;
        s.freeze = 1;
        s.harmonicFilterType = 3;
        s.responsiveness = 0.1f;
        s.stereoSpread = 0.5f;
        s.warmth = 0.8f;
        s.coupling = 0.6f;
        s.stability = 0.5f;
        s.feedbackAmount = 0.4f;
        s.feedbackDecay = 0.5f;
        s.resonanceDecay = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Frozen Pad";
        p.category = "Pads and Drones";
        auto& s = p.state;
        s.releaseTimeMs = 1000.0f;
        s.masterGain = 0.5f;
        s.harmonicLevelPlain = 1.4f;
        s.freeze = 1;
        s.responsiveness = 0.2f;
        s.stereoSpread = 0.7f;
        s.evolutionEnable = 1.0f;
        s.evolutionSpeed = 0.15904042f;
        s.evolutionDepth = 0.4f;
        s.detuneSpread = 0.15f;
        s.warmth = 0.5f;
        s.resonanceDecay = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Bowed Sustain";
        p.category = "Strings";
        auto& s = p.state;
        s.releaseTimeMs = 250.0f;
        s.inharmonicityAmount = 0.8f;
        s.masterGain = 0.5f;
        s.harmonicLevelPlain = 1.4f;
        s.residualLevelPlain = 0.8f;
        s.brightnessPlain = 0.100000024f;
        s.warmth = 0.7f;
        s.coupling = 0.4f;
        s.resonanceDecay = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Cello Warmth";
        p.category = "Strings";
        auto& s = p.state;
        s.releaseTimeMs = 300.0f;
        s.masterGain = 0.5f;
        s.harmonicLevelPlain = 1.3f;
        s.residualLevelPlain = 0.9f;
        s.brightnessPlain = -0.3f;
        s.responsiveness = 0.4f;
        s.warmth = 0.8f;
        s.coupling = 0.5f;
        s.stability = 0.4f;
        s.resonanceDecay = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Guitar Harmonics";
        p.category = "Strings";
        auto& s = p.state;
        s.releaseTimeMs = 120.0f;
        s.inharmonicityAmount = 0.7f;
        s.masterGain = 0.5f;
        s.harmonicLevelPlain = 1.8f;
        s.brightnessPlain = 0.39999998f;
        s.harmonicFilterType = 4;
        s.responsiveness = 0.6f;
        s.resonanceDecay = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Plucked Decay";
        p.category = "Strings";
        auto& s = p.state;
        s.releaseTimeMs = 150.0f;
        s.inharmonicityAmount = 0.9f;
        s.masterGain = 0.5f;
        s.harmonicLevelPlain = 1.2f;
        s.residualLevelPlain = 1.0f;
        s.transientEmphasisPlain = 0.6f;
        s.responsiveness = 0.7f;
        s.coupling = 0.5f;
        s.stability = 0.3f;
        s.resonanceDecay = 0.5f;
        presets.push_back(p);
    }
    {
        PresetDef p;
        p.name = "Vocal Freeze";
        p.category = "Voice";
        auto& s = p.state;
        s.releaseTimeMs = 500.0f;
        s.masterGain = 0.5f;
        s.harmonicLevelPlain = 1.2f;
        s.freeze = 1;
        s.responsiveness = 0.3f;
        s.stereoSpread = 0.5f;
        s.evolutionEnable = 1.0f;
        s.evolutionSpeed = 0.30102998f;
        s.evolutionDepth = 0.3f;
        s.evolutionMode = 0.5f;
        s.warmth = 0.4f;
        s.resonanceDecay = 0.5f;
        presets.push_back(p);
    }

    return presets;
}

// ==============================================================================
// Main
// ==============================================================================

// ==============================================================================
// Definition -> Processor -> getState
// ==============================================================================

/// Copies a definition into the processor's state snapshot: the same names, the same (stream) units, no conversion.
/// No sample path, no residual frames, no occupied memory slot (each slot keeps its default ADSR).
void copyDefinition(const InnexusPresetState& d, Innexus::ComponentState& s) {
    s.releaseTimeMs = d.releaseTimeMs;
    s.inharmonicityAmount = d.inharmonicityAmount;
    s.masterGain = d.masterGain;
    s.bypass = d.bypass;
    s.filePath = d.filePath;
    s.harmonicLevelPlain = d.harmonicLevelPlain;
    s.residualLevelPlain = d.residualLevelPlain;
    s.brightnessPlain = d.brightnessPlain;
    s.transientEmphasisPlain = d.transientEmphasisPlain;
    s.inputSource = d.inputSource;
    s.latencyMode = d.latencyMode;
    s.freeze = d.freeze;
    s.morphPosition = d.morphPosition;
    s.harmonicFilterType = d.harmonicFilterType;
    s.responsiveness = d.responsiveness;
    s.selectedSlot = d.selectedSlot;
    s.stereoSpread = d.stereoSpread;
    s.evolutionEnable = d.evolutionEnable;
    s.evolutionSpeed = d.evolutionSpeed;
    s.evolutionDepth = d.evolutionDepth;
    s.evolutionMode = d.evolutionMode;
    s.mod1Enable = d.mod1Enable;
    s.mod1Waveform = d.mod1Waveform;
    s.mod1Rate = d.mod1Rate;
    s.mod1Depth = d.mod1Depth;
    s.mod1RangeStart = d.mod1RangeStart;
    s.mod1RangeEnd = d.mod1RangeEnd;
    s.mod1Target = d.mod1Target;
    s.mod2Enable = d.mod2Enable;
    s.mod2Waveform = d.mod2Waveform;
    s.mod2Rate = d.mod2Rate;
    s.mod2Depth = d.mod2Depth;
    s.mod2RangeStart = d.mod2RangeStart;
    s.mod2RangeEnd = d.mod2RangeEnd;
    s.mod2Target = d.mod2Target;
    s.detuneSpread = d.detuneSpread;
    s.blendEnable = d.blendEnable;
    for (size_t i = 0; i < s.blendSlotWeights.size(); ++i) s.blendSlotWeights[i] = d.blendSlotWeights[i];
    s.blendLiveWeight = d.blendLiveWeight;
    s.warmth = d.warmth;
    s.coupling = d.coupling;
    s.stability = d.stability;
    s.entropy = d.entropy;
    s.feedbackAmount = d.feedbackAmount;
    s.feedbackDecay = d.feedbackDecay;
    s.adsrAttackMs = d.adsrAttackMs;
    s.adsrDecayMs = d.adsrDecayMs;
    s.adsrSustainLevel = d.adsrSustainLevel;
    s.adsrReleaseMs = d.adsrReleaseMs;
    s.adsrAmount = d.adsrAmount;
    s.adsrTimeScale = d.adsrTimeScale;
    s.adsrAttackCurve = d.adsrAttackCurve;
    s.adsrDecayCurve = d.adsrDecayCurve;
    s.adsrReleaseCurve = d.adsrReleaseCurve;
    s.partialCount = d.partialCount;
    s.mod1RateSync = d.mod1RateSync;
    s.mod1NoteValue = d.mod1NoteValue;
    s.mod2RateSync = d.mod2RateSync;
    s.mod2NoteValue = d.mod2NoteValue;
    s.voiceMode = d.voiceMode;
    s.physModelMix = d.physModelMix;
    s.resonanceDecay = d.resonanceDecay;
    s.resonanceBrightness = d.resonanceBrightness;
    s.resonanceStretch = d.resonanceStretch;
    s.resonanceScatter = d.resonanceScatter;
    s.exciterType = d.exciterType;
    s.impactHardness = d.impactHardness;
    s.impactMass = d.impactMass;
    s.impactBrightness = d.impactBrightness;
    s.impactPosition = d.impactPosition;
    s.resonanceType = d.resonanceType;
    s.waveguideStiffness = d.waveguideStiffness;
    s.waveguidePickPosition = d.waveguidePickPosition;
    s.bowPressure = d.bowPressure;
    s.bowSpeed = d.bowSpeed;
    s.bowPosition = d.bowPosition;
    s.bowOversampling = d.bowOversampling;
    s.bodySize = d.bodySize;
    s.bodyMaterial = d.bodyMaterial;
    s.bodyMix = d.bodyMix;
    s.sympatheticAmount = d.sympatheticAmount;
    s.sympatheticDecay = d.sympatheticDecay;
}

/// The preset's component state: what the real Processor's getState returns after loading the definition, with the
/// instance-ID trailer cut off. A NOTE says when the processor changed the definition on the way.
bool buildComponentState(const InnexusPresetState& definition, const std::string& key, std::vector<uint8_t>& out,
                         std::string& why) {
    using namespace Steinberg;
    out.clear();

    auto state = std::make_unique<Innexus::ComponentState>();
    copyDefinition(definition, *state);
    MemoryStream encoded;
    if (Innexus::writeComponentState(*state, 0, &encoded) != kResultOk) {
        why = "writeComponentState failed";
        return false;
    }
    encoded.seek(0, IBStream::kIBSeekSet, nullptr);

    constexpr int32 kBlock = 256;
    auto processor = std::make_unique<Innexus::Processor>();
    if (processor->initialize(nullptr) != kResultOk) {
        why = "Processor::initialize failed";
        return false;
    }
    Vst::ProcessSetup setup{};
    setup.processMode = Vst::kRealtime;
    setup.symbolicSampleSize = Vst::kSample32;
    setup.sampleRate = 48000.0;
    setup.maxSamplesPerBlock = kBlock;
    bool ok = processor->setupProcessing(setup) == kResultOk &&
              processor->setActive(static_cast<TBool>(true)) == kResultOk;
    if (ok && processor->setState(&encoded) != kResultOk) {
        why = "Processor::setState refused the definition";
        ok = false;
    }
    if (ok) {
        std::vector<float> left(kBlock, 0.0f), right(kBlock, 0.0f);
        float* channels[2] = {left.data(), right.data()};
        Vst::AudioBusBuffers bus{};
        bus.numChannels = 2;
        bus.channelBuffers32 = channels;
        Vst::ProcessData data{};
        data.processMode = Vst::kRealtime;
        data.symbolicSampleSize = Vst::kSample32;
        data.numSamples = kBlock;
        data.numOutputs = 1;
        data.outputs = &bus;
        if (processor->process(data) != kResultOk) {
            why = "Processor::process failed";
            ok = false;
        }
    }
    if (ok) {
        MemoryStream saved;
        if (processor->getState(&saved) != kResultOk) {
            why = "Processor::getState failed";
            ok = false;
        } else {
            const auto* bytes = reinterpret_cast<const uint8_t*>(saved.getData());
            out.assign(bytes, bytes + saved.getSize());
            // Cut the instance-ID trailer (marker + int64, the stream's last 12 bytes)
            constexpr size_t kTrailer = 12;
            int32_t marker = 0;
            if (out.size() >= kTrailer) std::memcpy(&marker, out.data() + out.size() - kTrailer, sizeof(marker));
            if (marker != Innexus::kInstanceIdMarker) {
                why = "getState did not end with the instance-ID trailer";
                ok = false;
            } else {
                out.resize(out.size() - kTrailer);
                const auto* def = reinterpret_cast<const uint8_t*>(encoded.getData());
                const std::vector<uint8_t> asDefined(def, def + encoded.getSize() - kTrailer);
                if (asDefined != out) {
                    const auto at = std::mismatch(asDefined.begin(), asDefined.end(), out.begin(), out.end());
                    std::cerr << "NOTE: " << key << ": the processor changed the definition, first at byte "
                              << (at.first - asDefined.begin()) << std::endl;
                }
            }
        }
    }
    processor->setActive(static_cast<TBool>(false));
    processor->terminate();
    return ok;
}

int main(int argc, char* argv[]) {
    std::filesystem::path outputDir = "plugins/innexus/resources/presets";

    if (argc > 1) {
        outputDir = argv[1];
    }

    std::filesystem::create_directories(outputDir);

    auto presets = createAllPresets();
    int successCount = 0;

    std::cout << "Generating " << presets.size()
              << " Innexus factory presets (v2)..." << std::endl;

    for (const auto& preset : presets) {
        std::vector<uint8_t> stateData;
        std::string why;
        if (!buildComponentState(preset.state, preset.category + "/" + preset.name, stateData, why)) {
            std::cerr << "ERROR: " << preset.category << "/" << preset.name << ": " << why << std::endl;
            continue;
        }

        auto categoryDir = outputDir / preset.category;
        std::filesystem::create_directories(categoryDir);

        std::string filename;
        for (char c : preset.name) {
            if (c == ' ')
                filename += '_';
            else if (c == '/')
                filename += '-';
            else if (std::isalnum(static_cast<unsigned char>(c)) || c == '-' ||
                     c == '(' || c == ')')
                filename += c;
        }
        filename += ".vstpreset";

        auto path = categoryDir / filename;

        if (writeVstPreset(path, stateData)) {
            std::cout << "  Created: " << preset.category << "/"
                      << filename << " (" << stateData.size() << " bytes)"
                      << std::endl;
            successCount++;
        }
    }

    std::cout << "\nGenerated " << successCount << " of " << presets.size()
              << " presets." << std::endl;
    std::cout << "Output directory: " << std::filesystem::absolute(outputDir)
              << std::endl;

    return (successCount == static_cast<int>(presets.size())) ? 0 : 1;
}
