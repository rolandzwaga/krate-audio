// ==============================================================================
// Innexus: block size and sample rate (B1..B4 of specs/block-rate-audit/)
// ==============================================================================
// Innexus's permanent block-size and sample-rate test, built on the shared probe (tests/test_helpers/block_rate_probe.h):
// the render at any block size 1..8192 and at varying sizes nulls against the 512-sample render (B1); 44.1, 48, 88.2, 96,
// 176.4 and 192 kHz do the same thing in physical units (B2, B3: 44.1 kHz is the voicing reference); no crash, NaN,
// allocation or silence at any rate x block, zero-length blocks and live re-configuration work (B4). Rows that fail today
// are listed in plugins/innexus/tests/block_rate_baseline.txt (a failing row that is not listed fails the case, and so
// does a listed row that now passes: a fix deletes its rows).
//
// Innexus (harmonic analysis / resynthesis instrument): 1 event input, 1 stereo output, 1 stereo aux "Sidechain" input
// (not default-active). Without an analysis it is silent in Sample mode, so every Sample-mode scenario runs on an
// analysis injected through Processor::testInjectAnalysis (hooks.prepareInstance, right after initialize(), before the
// state): a 220 Hz, 24-partial source whose partial levels move over time (so the frame advance is audible), with or
// without residual frames (1024 / 512, kShortWindowConfig), described at a 44.1 kHz file rate or, for the file48-*
// scenarios, at a 48 kHz file rate (BR-069: a file rate other than 44.1 kHz). setState keeps an injected analysis unless
// the state carries residual frames; no state here does. The Sidechain scenarios feed a synthesised harmonic tone
// (band-limited, defined in time) on input bus 0 and run live (no injected analysis).
// Every scenario state is a ComponentState written by Innexus::writeComponentState with a FIXED instance ID: a fresh
// Processor draws its instance ID from std::random_device and getState writes it, so two fresh instances in the
// default state would never give byte-identical states. hooks.maskVolatileState zeroes those 8 ID bytes on both sides of
// every state comparison.
//
// Scenarios (FULL): default, parameter automation, dense events (8 voices), transport (tempo-synced modulator), residual,
// freeze + morph, memory capture / recall, evolution and blend over occupied memory slots, free modulators, ADSR, the
// physical model (each exciter x resonator), Sidechain in both latency modes, with feedback and with gaps, and the two
// file48-* scenarios. BROAD: mono, evolution random walk, S&H modulator, harmonic physics, detune / spread, the other
// physical-model combinations (bow oversampling, body and sympathetic resonance), a frozen Sidechain. Every factory
// preset as a BROAD scenario ([long], 8 batches) on top of the injected analysis.
//
// Cases: Innexus_BlockRate_<group>_<k>, tags [block-rate][innexus]. Per push: block-null, contract, reconfigure and
// state of the hand-written scenarios, and the rate check at 48 and 192 kHz. [long]: the preset sweeps and the remaining
// rates (88.2, 96, 176.4 kHz). Hidden: Innexus_BlockRate_ReferenceFingerprint ([.][block-rate][fingerprint]), every
// scenario and every factory preset at 44.1 kHz / 512, into $BLOCK_RATE_FINGERPRINT_DIR/innexus-fingerprint.csv.
// ==============================================================================

// Set by plugins/innexus/tests/CMakeLists.txt; the fallback lets a bare compile (tools/check-portability.js) parse the TU.
#ifndef INNEXUS_BLOCK_RATE_BASELINE
#define INNEXUS_BLOCK_RATE_BASELINE "block_rate_baseline.txt"
#endif

#include "controller/controller.h"
#include "dsp/dual_stft_config.h"
#include "dsp/sample_analysis.h"
#include "parameters/state_ranges.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "state/component_state.h"
#include "test_helpers/block_rate_probe.h"

#include <krate/dsp/processors/harmonic_snapshot.h>
#include <krate/dsp/processors/harmonic_types.h>
#include <krate/dsp/processors/residual_types.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace I = Innexus;
namespace T = Krate::TestSupport;
namespace D = Krate::TestSupport::BlockRateProbeDetail;
using Hooks = T::BlockRateHooks<I::Controller, I::Processor>;
using Steinberg::Vst::ParamID;

constexpr std::uint64_t kProbeInstanceId = 0x426C6B5261746531ull;  // fixed, so getState is comparable across instances
constexpr int kAnalysisFrames = 400;                                 // ~4.6 s of analysis
constexpr float kSourceF0 = 220.0f;

/// Which audio source a scenario plays. Harmonic / Residual / Harmonic48 inject an analysis (Residual: with residual
/// frames; Harmonic48: with residual frames, described at a 48 kHz file rate); Sidechain is live.
enum class Source { Harmonic, Residual, Harmonic48, Sidechain };

// ------------------------------------------------------------------------------
// Synthetic analysis (the integration tests' makeTestAnalysis, longer and moving)
// ------------------------------------------------------------------------------

/// One harmonic frame: @p partials harmonics of @p f0, level ~ 1 / k^tilt, each partial's level moving at 0.6 Hz.
Krate::DSP::HarmonicFrame makeFrame(float f0, int partials, double t, double tilt, double motion) {
    Krate::DSP::HarmonicFrame frame{};
    frame.f0 = f0;
    frame.f0Confidence = 0.9f;
    frame.numPartials = partials;
    frame.globalAmplitude = 0.5f;
    for (int p = 0; p < partials; ++p) {
        const int k = p + 1;
        auto& partial = frame.partials[static_cast<std::size_t>(p)];
        const double move = 1.0 + motion * std::sin(2.0 * std::numbers::pi * 0.6 * t + 0.5 * k);
        partial.harmonicIndex = k;
        partial.frequency = f0 * static_cast<float>(k);
        partial.amplitude = static_cast<float>(0.5 / std::pow(static_cast<double>(k), tilt) * move);
        partial.relativeFrequency = static_cast<float>(k);
        partial.inharmonicDeviation = 0.0f;
        partial.stability = 1.0f;
        partial.age = 10;
        partial.phase = 0.0f;
    }
    return frame;
}

Krate::DSP::ResidualFrame makeResidualFrame(int index) {
    Krate::DSP::ResidualFrame r{};
    for (std::size_t b = 0; b < Krate::DSP::kResidualBands; ++b)
        r.bandEnergies[b] = 0.012f * (1.0f - static_cast<float>(b) / 20.0f);
    r.totalEnergy = 0.05f;
    r.transientFlag = index % 43 == 0;
    return r;
}

/// A finished analysis as the background analyzer would publish it (ownership goes to the processor), described at
/// @p fileRate: the analyzer's hop is 512 samples of the file.
I::SampleAnalysis* makeAnalysis(bool withResidual, double fileRate) {
    const double hopSec = 512.0 / fileRate;
    auto* analysis = new I::SampleAnalysis();
    analysis->sampleRate = static_cast<float>(fileRate);
    analysis->hopTimeSec = static_cast<float>(hopSec);
    analysis->frames.reserve(static_cast<std::size_t>(kAnalysisFrames));
    for (int f = 0; f < kAnalysisFrames; ++f) analysis->frames.push_back(makeFrame(kSourceF0, 24, f * hopSec, 1.0, 0.35));
    analysis->totalFrames = analysis->frames.size();
    if (withResidual) {
        analysis->residualFrames.reserve(static_cast<std::size_t>(kAnalysisFrames));
        for (int f = 0; f < kAnalysisFrames; ++f) analysis->residualFrames.push_back(makeResidualFrame(f));
        analysis->analysisFFTSize = I::kShortWindowConfig.fftSize;
        analysis->analysisHopSize = I::kShortWindowConfig.hopSize;
    }
    return analysis;
}

// ------------------------------------------------------------------------------
// States and parameter values
// ------------------------------------------------------------------------------

/// A component state: a fresh processor's defaults (ComponentState{}), edited, written with the fixed instance ID.
std::string stateChunk(const std::function<void(I::ComponentState&)>& edit = {}) {
    auto s = std::make_unique<I::ComponentState>();
    if (edit) edit(*s);
    Steinberg::MemoryStream stream;
    REQUIRE(I::writeComponentState(*s, kProbeInstanceId, &stream) == Steinberg::kResultOk);
    return std::string(stream.getData(), static_cast<std::size_t>(stream.getSize()));
}

/// Memory slots 0..3 occupied by four distinct timbres (tilt 0.5 .. 2.6).
void occupySlots(I::ComponentState& s) {
    const double tilts[] = {0.5, 1.0, 1.8, 2.6};
    for (std::size_t k = 0; k < 4; ++k) {
        s.memorySlots[k].snapshot =
            Krate::DSP::captureSnapshot(makeFrame(kSourceF0, 24, 0.0, tilts[k], 0.0), makeResidualFrame(1));
        s.memorySlots[k].occupied = true;
    }
}

/// A list parameter: index -> normalized, through the registered step count.
double listNorm(ParamID id, int index) {
    static const std::vector<std::pair<ParamID, int>> steps = [] {
        std::vector<std::pair<ParamID, int>> out;
        Steinberg::Vst::HostApplication host;
        auto controller = Steinberg::owned(new I::Controller());
        REQUIRE(controller->initialize(&host) == Steinberg::kResultOk);
        for (Steinberg::int32 i = 0; i < controller->getParameterCount(); ++i) {
            Steinberg::Vst::ParameterInfo info{};
            controller->getParameterInfo(i, info);
            out.emplace_back(info.id, info.stepCount);
        }
        controller->terminate();
        return out;
    }();
    int stepCount = 0;
    for (const auto& [pid, count] : steps) {
        if (pid == id) stepCount = count;
    }
    INFO("parameter " << id << " is a registered list parameter");
    REQUIRE(stepCount > 0);
    return static_cast<double>(index) / static_cast<double>(stepCount);
}

double modRateNorm(double hzValue) { return I::kModRateHzRange.toNorm(static_cast<float>(hzValue)); }

/// A harmonic tone (6 partials of @p f0, 1/k) sounding in each [t0, t1) segment, 5 ms fades: the sidechain input.
T::ProbeScenario::InputFn harmonicTone(double f0, double amp, std::vector<std::pair<double, double>> segments) {
    return [=](int, int channel, double t) {
        double fade = 0.0;
        for (const auto& [t0, t1] : segments) {
            if (t >= t0 && t < t1) fade = std::min({1.0, (t - t0) / 0.005, (t1 - t) / 0.005});
        }
        if (fade <= 0.0) return 0.0f;
        double v = 0.0;
        for (int k = 1; k <= 6; ++k)
            v += std::sin(2.0 * std::numbers::pi * f0 * k * t + 0.3 * k * channel) / k;
        return static_cast<float>(amp * 0.4 * fade * v);
    };
}

// ------------------------------------------------------------------------------
// Hooks
// ------------------------------------------------------------------------------

Hooks makeHooks(Source source) {
    Hooks hooks;
    hooks.plugin = "innexus";
    hooks.presetDir = INNEXUS_RESOURCES_DIR "/presets";
    hooks.baselineFile = INNEXUS_BLOCK_RATE_BASELINE;
    hooks.hasFlushParam = true;
    hooks.flushParam = I::kMasterGainId;  // master gain to 0: audible from the flush on
    hooks.flushValue = 0.0;
    // The state ends with the display-bridge instance ID (kInstanceIdMarker + a random int64 per instance, little
    // endian): identity, not rate or block state. Zero the 8 ID bytes when the 12-byte trailer is there (BR-194).
    hooks.maskVolatileState = [](std::string& bytes) {
        if (bytes.size() < 12) return;
        const std::size_t m = bytes.size() - 12;
        const auto u = [&bytes](std::size_t i) { return static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[i])); };
        const std::uint32_t marker = u(m) | (u(m + 1) << 8) | (u(m + 2) << 16) | (u(m + 3) << 24);
        if (marker != static_cast<std::uint32_t>(I::kInstanceIdMarker)) return;
        std::fill(bytes.begin() + static_cast<std::ptrdiff_t>(m + 4), bytes.end(), '\0');
    };
    if (source == Source::Sidechain) {
        hooks.activateAllBuses = true;  // the aux "Sidechain" bus is not default-active
    } else {
        const bool withResidual = source != Source::Harmonic;
        const double fileRate = source == Source::Harmonic48 ? 48000.0 : 44100.0;
        hooks.prepareInstance = [withResidual, fileRate](I::Processor& proc) {
            proc.testInjectAnalysis(makeAnalysis(withResidual, fileRate));
        };
    }
    // A preset alone is silent: it is loaded on top of the injected analysis and plays a short phrase.
    hooks.presetScenario = [](const std::filesystem::path&) {
        T::ProbeScenario s;
        s.lasting(2.5).note(0.05, 48, 0.8f, 0.7).note(0.5, 55, 0.7f, 0.8).note(1.0, 60, 0.75f, 0.6);
        return s;
    };
    return hooks;
}

struct Def {
    T::ProbeScenario sc;
    Source source = Source::Harmonic;
};

// ------------------------------------------------------------------------------
// Scenarios
// ------------------------------------------------------------------------------

/// A physical-model scenario: exciter (0 Residual, 1 Impact, 2 Bow) x resonator (0 Modal, 1 Waveguide), mix full.
Def physicalModel(const std::string& key, int exciter, int resonator, bool broadTier, bool oversampleBow = false,
                  Source source = Source::Residual) {
    Def d;
    d.source = source;
    d.sc.named(key).lasting(2.5).state(stateChunk([=](I::ComponentState& c) {
        c.physModelMix = 1.0f;
        c.exciterType = static_cast<float>(exciter) / 2.0f;
        c.resonanceType = static_cast<float>(resonator);
        c.resonanceDecay = 0.8f;
        c.bowOversampling = oversampleBow ? 1.0f : 0.0f;
    }));
    d.sc.note(0.05, 57, 0.9f, 1.0).note(1.3, 52, 0.6f, 0.6).pitchedAt(0.0);
    if (broadTier) d.sc.broad();
    return d;
}

Def scenario(const std::string& key) {
    Def d;
    auto& s = d.sc;
    s.named(key);
    if (key == "default") {
        s.lasting(2.5).state(stateChunk()).note(0.1, 57, 0.8f, 1.5).pitchedAt(0.0);
    } else if (key == "automation") {
        // Every handling kind of processParameterChanges: smoothed continuous (harmonic / residual level, stereo
        // spread, morph-free), log-mapped time (release), a switch (Mod 1 enable, Freeze), type selectors (partial
        // count, harmonic filter), a tempo-sync toggle (Mod 1 Rate Sync, synced 1/8 -> free 2.5 Hz).
        d.source = Source::Residual;
        s.lasting(3.0)
            .state(stateChunk([](I::ComponentState& c) {
                c.mod1Depth = 1.0f;
                c.mod1Rate = static_cast<float>(modRateNorm(2.5));
            }))
            .note(0.05, 57, 0.8f, 2.75)
            .ramp(0.3, 1.0, I::kHarmonicLevelId, 0.5, 0.9)
            .param(0.7731, I::kPartialCountId, listNorm(I::kPartialCountId, 3))
            .ramp(1.0, 1.6, I::kStereoSpreadId, 0.0, 1.0)
            .param(1.1237, I::kHarmonicFilterTypeId, listNorm(I::kHarmonicFilterTypeId, 1))
            .param(1.3001, I::kMod1EnableId, 1.0)
            .param(1.8123, I::kMod1RateSyncId, 0.0)
            .param(2.0101, I::kFreezeId, 1.0)
            .ramp(2.05, 2.5, I::kResidualLevelId, 0.15, 0.6)
            .param(2.2219, I::kReleaseTimeId, 0.8)
            .param(2.4003, I::kFreezeId, 0.0)
            .param(2.6011, I::kMasterGainId, 0.6);
    } else if (key == "dense-events") {
        // 8 voices. Odd offsets; on 44.1 kHz / 512 block boundaries; note-on and note-off inside one block (2 ms);
        // ten notes overlapping (more than the voices).
        d.source = Source::Residual;
        s.lasting(2.0).state(stateChunk([](I::ComponentState& c) { c.voiceMode = 1.0f; }));
        const double blk = 512.0 / 44100.0;
        s.note(0.0123457, 48, 0.9f, 0.4)
            .note(20 * blk, 55, 0.7f, 0.3)
            .note(0.1013, 60, 0.6f, 0.002)
            .note(0.2229, 62, 0.5f, 0.25)
            .note(40 * blk, 64, 1.0f, 0.2)
            .note(40 * blk + 7.0 / 44100.0, 67, 0.4f, 0.0015);
        for (int k = 0; k < 10; ++k) s.note(0.6 + 0.0313 * k + k * 3.0 / 44100.0, 50 + 2 * k, 0.5f + 0.04f * k, 0.6);
        s.note(60 * blk, 57, 0.3f, 0.5).note(1.4899, 69, 0.9f, 0.003).note(1.5411, 45, 0.75f, 0.3);
    } else if (key == "dense-mono") {
        // Mono: overlapping notes (retrigger / steal) and a note-on and note-off in one block.
        s.broad().lasting(1.8).state(stateChunk());
        s.note(0.0501, 57, 0.8f, 0.3).note(0.2713, 60, 0.7f, 0.4).note(0.4401, 64, 0.9f, 0.002)
            .note(0.6007, 52, 0.6f, 0.5).note(0.8003, 55, 0.8f, 0.3).note(1.2011, 57, 0.7f, 0.3);
    } else if (key == "transport") {
        // Mod 2 synced at 1/8 (120 BPM: 4 Hz, 90 BPM: 3 Hz) on amplitude; tempo 120 -> 90 at 2.0 s, stop, play.
        s.lasting(4.0)
            .state(stateChunk([](I::ComponentState& c) {
                c.mod2Enable = 1.0f;
                c.mod2Depth = 1.0f;
                c.mod2RateSync = 1.0f;
                c.mod2NoteValue = 0.5f;  // index 10 of 20: 1/8
            }))
            .note(0.05, 57, 0.8f, 3.6)
            .startTempo(120.0)
            .tempo(2.0003, 90.0)
            .stop(3.0001)
            .play(3.2507)
            .isModulated(4.0, 0.3, 1.95);
    } else if (key == "residual") {
        // Residual resynthesis: level, brightness and transient emphasis automated, notes retriggered.
        d.source = Source::Residual;
        s.lasting(2.6)
            .state(stateChunk([](I::ComponentState& c) {
                c.residualLevel = 0.5f;
                c.transientEmphasis = 0.4f;
            }))
            .note(0.05, 57, 0.8f, 1.2)
            .ramp(0.4, 1.0, I::kResidualBrightnessId, 0.5, 0.9)
            .param(0.7007, I::kTransientEmphasisId, 0.9)
            .note(1.4, 52, 0.7f, 0.9)
            .param(1.6013, I::kResidualLevelId, 0.8)
            .pitchedAt(0.0);
    } else if (key == "file48-residual") {
        // BR-069: the residual resynthesis of an analysis described at a 48 kHz file rate (the host rate is varied by
        // the probe: 44.1 kHz is the reference, 48 kHz is file rate = host rate).
        d.source = Source::Harmonic48;
        s.lasting(2.6)
            .state(stateChunk([](I::ComponentState& c) { c.residualLevel = 0.5f; }))
            .note(0.05, 57, 0.8f, 1.2)
            .note(1.4, 52, 0.7f, 0.8)
            .pitchedAt(0.0);
    } else if (key == "freeze-morph") {
        // Freeze on, morph frozen -> live, freeze off; the analysis moves under it.
        d.source = Source::Residual;
        s.lasting(3.0)
            .state(stateChunk())
            .note(0.05, 57, 0.8f, 2.6)
            .param(0.5013, I::kFreezeId, 1.0)
            .ramp(0.8, 1.6, I::kMorphPositionId, 0.0, 1.0)
            .param(2.0011, I::kFreezeId, 0.0)
            .pitchedAt(0.0);
    } else if (key == "memory") {
        // Capture slot 1 and slot 2 at two moments, recall slot 1 (recall engages freeze), freeze off.
        s.lasting(2.8)
            .state(stateChunk())
            .note(0.05, 57, 0.8f, 2.5)
            .param(0.4007, I::kMemoryCaptureId, 1.0)
            .param(0.6, I::kMemorySlotId, listNorm(I::kMemorySlotId, 1))
            .param(0.9011, I::kMemoryCaptureId, 1.0)
            .param(1.2, I::kMemorySlotId, listNorm(I::kMemorySlotId, 0))
            .param(1.5003, I::kMemoryRecallId, 1.0)
            .param(2.2007, I::kFreezeId, 0.0);
    } else if (key == "evolution") {
        // Evolution (Cycle) across four occupied slots at 0.5 Hz, full depth.
        s.lasting(4.0)
            .state(stateChunk([](I::ComponentState& c) {
                occupySlots(c);
                c.evolutionEnable = 1.0f;
                c.evolutionSpeed = I::kEvolutionSpeedHzRange.toNorm(0.5f);
                c.evolutionDepth = 1.0f;
                c.evolutionMode = 0.0f;
            }))
            .note(0.05, 57, 0.8f, 3.6)
            .param(2.0007, I::kEvolutionSpeedId, I::kEvolutionSpeedHzRange.toNorm(1.5f))
            .isModulated(0.0, 0.5, 3.6);
    } else if (key == "evolution-walk") {
        // Random Walk: seeded, but draws per sample, so across rates only its statistics compare.
        s.broad()
            .lasting(3.0)
            .state(stateChunk([](I::ComponentState& c) {
                occupySlots(c);
                c.evolutionEnable = 1.0f;
                c.evolutionSpeed = I::kEvolutionSpeedHzRange.toNorm(2.0f);
                c.evolutionDepth = 1.0f;
                c.evolutionMode = 1.0f;  // index 2 of 2: Random Walk
            }))
            .note(0.05, 57, 0.8f, 2.7)
            .isStochastic();  // stochastic: EvolutionEngine, plugins/innexus/src/dsp/evolution_engine.h (Random Walk)
    } else if (key == "blend") {
        // Multi-source blend of slots and the live analysis; one weight ramped, the live weight stepped.
        s.lasting(2.6)
            .state(stateChunk([](I::ComponentState& c) {
                occupySlots(c);
                c.blendEnable = 1.0f;
                c.blendSlotWeights[0] = 1.0f;
                c.blendSlotWeights[1] = 0.5f;
                c.blendLiveWeight = 0.3f;
            }))
            .note(0.05, 57, 0.8f, 2.3)
            .ramp(0.5, 1.5, I::kBlendSlotWeight3Id, 0.0, 1.0)
            .param(1.7003, I::kBlendLiveWeightId, 1.0)
            .pitchedAt(0.0);
    } else if (key == "mod-free") {
        // Mod 1 free 3 Hz sine on amplitude, Mod 2 free 0.7 Hz triangle on frequency over partials 2..16.
        s.lasting(3.0)
            .state(stateChunk([](I::ComponentState& c) {
                c.mod1Enable = 1.0f;
                c.mod1Waveform = 0.0f;
                c.mod1RateSync = 0.0f;
                c.mod1Rate = static_cast<float>(modRateNorm(3.0));
                c.mod1Depth = 1.0f;
                c.mod1Target = 0.0f;
                c.mod2Enable = 1.0f;
                c.mod2Waveform = 0.25f;  // index 1 of 4: Triangle
                c.mod2RateSync = 0.0f;
                c.mod2Rate = static_cast<float>(modRateNorm(0.7));
                c.mod2Depth = 0.5f;
                c.mod2RangeStart = I::PartialRange::toNorm(2);
                c.mod2RangeEnd = I::PartialRange::toNorm(16);
                c.mod2Target = 0.5f;  // index 1 of 2: Frequency
            }))
            .note(0.05, 57, 0.8f, 2.6)
            .ramp(1.5, 2.0, I::kMod1RateId, modRateNorm(3.0), modRateNorm(6.0))
            .isModulated(3.0, 0.3, 1.45);
    } else if (key == "silence-mods") {
        // BR-057: the free modulators and the evolution engine through the silence between two notes. They stop at
        // the first reference-cell tick after the first note's release ends and resume at the second note, whatever
        // the block cut, so the second note's modulation phase is the same at every block size. The shortest release
        // (20 ms, freed at -120 dB after about 0.28 s) ends the first note well before the second.
        s.lasting(2.5)
            .state(stateChunk([](I::ComponentState& c) {
                c.releaseTimeMs = 20.0f;
                c.mod1Enable = 1.0f;
                c.mod1Waveform = 0.0f;
                c.mod1RateSync = 0.0f;
                c.mod1Rate = static_cast<float>(modRateNorm(2.0));
                c.mod1Depth = 1.0f;
                c.mod1Target = 0.0f;
                c.mod2Enable = 1.0f;
                c.mod2Waveform = 0.25f;  // index 1 of 4: Triangle
                c.mod2RateSync = 0.0f;
                c.mod2Rate = static_cast<float>(modRateNorm(0.7));
                c.mod2Depth = 0.5f;
                c.mod2RangeStart = I::PartialRange::toNorm(2);
                c.mod2RangeEnd = I::PartialRange::toNorm(16);
                c.mod2Target = 0.5f;  // index 1 of 2: Frequency
                occupySlots(c);
                c.evolutionEnable = 1.0f;
                c.evolutionSpeed = I::kEvolutionSpeedHzRange.toNorm(0.5f);
                c.evolutionDepth = 1.0f;
                c.evolutionMode = 0.0f;
            }))
            .note(0.05, 57, 0.8f, 0.6)
            .note(1.3007, 60, 0.8f, 0.8);
    } else if (key == "mod-sh") {
        // Mod 1 Random S&H at 5 Hz on pan.
        s.broad()
            .lasting(2.5)
            .state(stateChunk([](I::ComponentState& c) {
                c.mod1Enable = 1.0f;
                c.mod1Waveform = 1.0f;  // index 4 of 4: Random S&H
                c.mod1RateSync = 0.0f;
                c.mod1Rate = static_cast<float>(modRateNorm(5.0));
                c.mod1Depth = 1.0f;
                c.mod1Target = 1.0f;  // index 2 of 2: Pan
            }))
            .note(0.05, 57, 0.8f, 2.2);
    } else if (key == "adsr") {
        // The ADSR at full amount: attack 30 ms, decay 200 ms, sustain 0.5, release 300 ms, curved; a short note.
        s.lasting(2.6)
            .state(stateChunk([](I::ComponentState& c) {
                c.adsrAmount = 1.0f;
                c.adsrAttackMs = 30.0f;
                c.adsrDecayMs = 200.0f;
                c.adsrSustainLevel = 0.5f;
                c.adsrReleaseMs = 300.0f;
                c.adsrAttackCurve = 0.3f;
                c.adsrReleaseCurve = -0.4f;
            }))
            .note(0.1, 57, 0.8f, 1.0)
            .note(1.6, 64, 0.7f, 0.3)
            .param(1.3007, I::kAdsrTimeScaleId, 0.5)
            .pitchedAt(0.0);
    } else if (key == "physics") {
        s.broad()
            .lasting(2.6)
            .state(stateChunk())
            .note(0.05, 57, 0.8f, 2.2)
            .ramp(0.2, 1.0, I::kWarmthId, 0.0, 0.8)
            .param(0.6007, I::kCouplingId, 0.6)
            .ramp(1.1, 1.6, I::kStabilityId, 0.0, 0.7)
            .param(1.3003, I::kEntropyId, 0.5);
    } else if (key == "detune-spread") {
        s.broad()
            .lasting(2.4)
            .state(stateChunk([](I::ComponentState& c) { c.voiceMode = 1.0f; }))
            .note(0.05, 48, 0.8f, 2.0)
            .note(0.05, 55, 0.7f, 2.0)
            .note(0.0507, 60, 0.7f, 2.0)
            .note(0.0511, 64, 0.6f, 2.0)
            .ramp(0.3, 1.0, I::kDetuneSpreadId, 0.0, 1.0)
            .param(0.7003, I::kStereoSpreadId, 0.8);
    } else if (key == "pm-residual-modal") {
        return physicalModel(key, 0, 0, false);
    } else if (key == "pm-impact-waveguide") {
        return physicalModel(key, 1, 1, false);
    } else if (key == "pm-bow-modal") {
        return physicalModel(key, 2, 0, false);
    } else if (key == "pm-residual-waveguide") {
        return physicalModel(key, 0, 1, true);
    } else if (key == "pm-impact-modal") {
        return physicalModel(key, 1, 0, true);
    } else if (key == "pm-bow-waveguide") {
        return physicalModel(key, 2, 1, true);
    } else if (key == "pm-bow-oversampled") {
        return physicalModel(key, 2, 1, true, true);
    } else if (key == "file48-pm-modal") {
        // BR-069: as pm-impact-modal (Impact exciter, Modal resonator, full mix) on the 48 kHz analysis, FULL tier.
        return physicalModel(key, 1, 0, false, false, Source::Harmonic48);
    } else if (key == "body-sympathetic") {
        d.source = Source::Residual;
        s.broad()
            .lasting(2.6)
            .state(stateChunk([](I::ComponentState& c) {
                c.voiceMode = 0.5f;  // 4 voices
                c.physModelMix = 0.6f;
                c.exciterType = 0.5f;  // Impact
                c.bodyMix = 0.6f;
                c.bodyMaterial = 0.3f;
                c.sympatheticAmount = 0.5f;
            }))
            .note(0.05, 48, 0.9f, 1.0)
            .note(0.3007, 55, 0.7f, 1.0)
            .note(0.6011, 64, 0.8f, 1.0)
            .param(1.2003, I::kBodySizeId, 0.9);
    } else if (key == "sc-low" || key == "sc-high") {
        // Sidechain: a 196 Hz harmonic tone analysed live; Low Latency / High Precision; responsiveness stepped.
        d.source = Source::Sidechain;
        const bool high = key == "sc-high";
        s.lasting(2.8)
            .state(stateChunk([high](I::ComponentState& c) {
                c.inputSource = 1;
                c.latencyMode = high ? 1 : 0;
            }))
            .input(harmonicTone(196.0, 0.5, {{0.0, 2.2}}), 2.2)
            .note(0.05, 55, 0.8f, 2.3)
            .param(1.2003, I::kResponsivenessId, 0.9)
            .pitchedAt(0.0);
    } else if (key == "sc-feedback") {
        // Sidechain with the analysis feedback loop (output -> analysis input), amount stepped up.
        d.source = Source::Sidechain;
        s.lasting(2.8)
            .state(stateChunk([](I::ComponentState& c) {
                c.inputSource = 1;
                c.feedbackAmount = 0.5f;
                c.feedbackDecay = 0.2f;
            }))
            .input(harmonicTone(196.0, 0.5, {{0.0, 2.2}}), 2.2)
            .note(0.05, 55, 0.8f, 2.3)
            .param(1.2001, I::kAnalysisFeedbackId, 0.8);
    } else if (key == "sc-gap") {
        // Sidechain input with a gap under a held note: the confidence gate freezes, the spectral decay runs, then
        // the input returns.
        d.source = Source::Sidechain;
        s.lasting(3.0)
            .state(stateChunk([](I::ComponentState& c) { c.inputSource = 1; }))
            .input(harmonicTone(196.0, 0.5, {{0.0, 0.8}, {1.4, 2.0}}), 2.0)
            .note(0.05, 55, 0.8f, 2.4)
            .onsetAt(1.4);
    } else if (key == "sc-freeze") {
        // Sidechain frozen on a 196 Hz tone, the input moves to 262 Hz, morph frozen -> live.
        d.source = Source::Sidechain;
        s.broad()
            .lasting(2.6)
            .state(stateChunk([](I::ComponentState& c) { c.inputSource = 1; }))
            .input(
                [lo = harmonicTone(196.0, 0.5, {{0.0, 1.0}}), hi = harmonicTone(262.0, 0.5, {{1.0, 2.2}})](
                    int bus, int channel, double t) { return lo(bus, channel, t) + hi(bus, channel, t); },
                2.2)
            .note(0.05, 55, 0.8f, 2.3)
            .param(0.7007, I::kFreezeId, 1.0)
            .ramp(1.3, 1.9, I::kMorphPositionId, 0.0, 1.0);
    } else {
        FAIL("unknown scenario " << key);
    }
    return d;
}

// BROAD groups, one per source (a group shares one set of hooks).
const std::vector<std::string> kBroadHarmonic = {"dense-mono", "evolution-walk", "mod-sh", "physics", "detune-spread"};
const std::vector<std::string> kBroadResidual = {"pm-residual-waveguide", "pm-impact-modal", "pm-bow-waveguide",
                                                 "pm-bow-oversampled", "body-sympathetic"};
const std::vector<std::string> kBroadSidechain = {"sc-freeze"};
const std::vector<std::string> kFullKeys = {
    "default", "automation", "dense-events", "transport", "residual", "freeze-morph", "memory", "evolution", "blend",
    "mod-free", "adsr", "pm-residual-modal", "pm-impact-waveguide", "pm-bow-modal", "sc-low", "sc-high", "sc-feedback",
    "sc-gap", "file48-residual", "file48-pm-modal", "silence-mods"};

std::vector<T::ProbeScenario> scenarios(const std::vector<std::string>& keys, Source* sourceOut = nullptr) {
    std::vector<T::ProbeScenario> out;
    for (std::size_t i = 0; i < keys.size(); ++i) {
        Def d = scenario(keys[i]);
        if (sourceOut != nullptr) {
            if (i == 0) *sourceOut = d.source;
            else REQUIRE(d.source == *sourceOut);
        }
        out.push_back(std::move(d.sc));
    }
    return out;
}

// ---- One group of checks through the shared entry point ----
void run(const std::string& caseName, T::BlockRateCheck check, const std::vector<std::string>& keys,
         T::ProbeSlice slice = {}) {
    Source source = Source::Harmonic;
    std::vector<T::ProbeScenario> scs = scenarios(keys, &source);
    const Hooks hooks = makeHooks(source);
    T::checkBlockRateInvariance(
        hooks, T::BlockRateCase{.check = check, .scenarios = std::move(scs), .name = caseName, .slice = slice});
}

constexpr std::size_t kPresetBatches = 8;
void runPresets(const std::string& caseName, T::BlockRateCheck check, std::size_t batch, std::size_t batches) {
    const Hooks hooks = makeHooks(Source::Residual);
    T::checkBlockRateInvariance(hooks, T::BlockRateCase{.check = check,
                                                        .scenarios = T::factoryPresetScenarios(hooks, batch, batches),
                                                        .name = caseName});
}

/// The reference fingerprint of every scenario: one writeReferenceFingerprint pass per source (each source has its own
/// hooks: the injected analysis or the active sidechain bus), merged into innexus-fingerprint.csv.
void writeInnexusFingerprint() {
    const std::filesystem::path dir = D::readBlockRateEnvironment().fingerprintDir;
    if (dir.empty()) FAIL("BLOCK_RATE_FINGERPRINT_DIR is not set: name the directory the fingerprint CSV goes to");
    std::vector<std::string> all = kFullKeys;
    all.insert(all.end(), kBroadHarmonic.begin(), kBroadHarmonic.end());
    all.insert(all.end(), kBroadResidual.begin(), kBroadResidual.end());
    all.insert(all.end(), kBroadSidechain.begin(), kBroadSidechain.end());
    std::vector<std::vector<T::ProbeScenario>> bySource(4);
    for (const auto& k : all) {
        Def d = scenario(k);
        bySource[static_cast<std::size_t>(d.source)].push_back(std::move(d.sc));
    }
    for (auto& p : T::factoryPresetScenarios(makeHooks(Source::Residual), 0, 1))
        bySource[static_cast<std::size_t>(Source::Residual)].push_back(std::move(p));
    std::string merged;
    for (std::size_t i = 0; i < bySource.size(); ++i) {
        if (bySource[i].empty()) continue;
        const std::filesystem::path part = dir / ("innexus-part-" + std::to_string(i));
        T::writeReferenceFingerprint(makeHooks(static_cast<Source>(i)), bySource[i], part);
        std::ifstream in(part / "innexus-fingerprint.csv", std::ios::binary);
        REQUIRE(in.is_open());
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        in.close();
        if (!merged.empty()) text.erase(0, text.find('\n') + 1);  // one header
        merged += text;
        std::error_code ec;
        std::filesystem::remove_all(part, ec);
    }
    std::ofstream out(dir / "innexus-fingerprint.csv", std::ios::binary | std::ios::trunc);
    REQUIRE(out.is_open());
    out << merged;
}

}  // namespace

// One TEST_CASE per line (Catch2 names its functions by line). `name` is the case name of every baseline key.
#define BR_CASE(name, tags, ...)                                         \
    TEST_CASE("Innexus_BlockRate_" name, "[block-rate][innexus]" tags) { \
        const std::string caseName = "Innexus_BlockRate_" name;          \
        __VA_ARGS__;                                                     \
    }

// The hidden reference fingerprint: every scenario and every factory preset at 44.1 kHz / 512.
TEST_CASE("Innexus_BlockRate_ReferenceFingerprint", "[.][block-rate][fingerprint]") { writeInnexusFingerprint(); }

// ---- block-null (B1): every block plan against 512; events at their sample offsets ----
BR_CASE("Null_default_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"default"}, {0, 2}))
BR_CASE("Null_default_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"default"}, {1, 2}))
BR_CASE("Null_automation_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"automation"}, {0, 3}))
BR_CASE("Null_automation_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"automation"}, {1, 3}))
BR_CASE("Null_automation_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"automation"}, {2, 3}))
BR_CASE("Null_dense-events_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"dense-events"}, {0, 3}))
BR_CASE("Null_dense-events_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"dense-events"}, {1, 3}))
BR_CASE("Null_dense-events_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"dense-events"}, {2, 3}))
BR_CASE("Null_transport_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"transport"}, {0, 3}))
BR_CASE("Null_transport_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"transport"}, {1, 3}))
BR_CASE("Null_transport_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"transport"}, {2, 3}))
BR_CASE("Null_residual_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"residual"}, {0, 2}))
BR_CASE("Null_residual_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"residual"}, {1, 2}))
BR_CASE("Null_freeze-morph_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"freeze-morph"}, {0, 2}))
BR_CASE("Null_freeze-morph_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"freeze-morph"}, {1, 2}))
BR_CASE("Null_memory_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"memory"}, {0, 2}))
BR_CASE("Null_memory_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"memory"}, {1, 2}))
BR_CASE("Null_evolution_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"evolution"}, {0, 3}))
BR_CASE("Null_evolution_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"evolution"}, {1, 3}))
BR_CASE("Null_evolution_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"evolution"}, {2, 3}))
BR_CASE("Null_blend_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"blend"}, {0, 2}))
BR_CASE("Null_blend_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"blend"}, {1, 2}))
BR_CASE("Null_mod-free_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"mod-free"}, {0, 2}))
BR_CASE("Null_mod-free_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"mod-free"}, {1, 2}))
BR_CASE("Null_silence-mods_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"silence-mods"}, {0, 2}))
BR_CASE("Null_silence-mods_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"silence-mods"}, {1, 2}))
BR_CASE("Null_adsr_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"adsr"}, {0, 2}))
BR_CASE("Null_adsr_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"adsr"}, {1, 2}))
BR_CASE("Null_pm-residual-modal_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"pm-residual-modal"}, {0, 2}))
BR_CASE("Null_pm-residual-modal_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"pm-residual-modal"}, {1, 2}))
BR_CASE("Null_pm-impact-waveguide_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"pm-impact-waveguide"}, {0, 2}))
BR_CASE("Null_pm-impact-waveguide_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"pm-impact-waveguide"}, {1, 2}))
BR_CASE("Null_pm-bow-modal_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"pm-bow-modal"}, {0, 2}))
BR_CASE("Null_pm-bow-modal_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"pm-bow-modal"}, {1, 2}))
BR_CASE("Null_sc-low_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"sc-low"}, {0, 3}))
BR_CASE("Null_sc-low_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"sc-low"}, {1, 3}))
BR_CASE("Null_sc-low_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"sc-low"}, {2, 3}))
BR_CASE("Null_sc-high_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"sc-high"}, {0, 3}))
BR_CASE("Null_sc-high_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"sc-high"}, {1, 3}))
BR_CASE("Null_sc-high_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"sc-high"}, {2, 3}))
BR_CASE("Null_sc-feedback_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"sc-feedback"}, {0, 3}))
BR_CASE("Null_sc-feedback_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"sc-feedback"}, {1, 3}))
BR_CASE("Null_sc-feedback_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"sc-feedback"}, {2, 3}))
BR_CASE("Null_sc-gap_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"sc-gap"}, {0, 3}))
BR_CASE("Null_sc-gap_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"sc-gap"}, {1, 3}))
BR_CASE("Null_sc-gap_2", "", run(caseName, T::BlockRateCheck::BlockNull, {"sc-gap"}, {2, 3}))
BR_CASE("Null_file48-residual_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"file48-residual"}, {0, 2}))
BR_CASE("Null_file48-residual_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"file48-residual"}, {1, 2}))
BR_CASE("Null_file48-pm-modal_0", "", run(caseName, T::BlockRateCheck::BlockNull, {"file48-pm-modal"}, {0, 2}))
BR_CASE("Null_file48-pm-modal_1", "", run(caseName, T::BlockRateCheck::BlockNull, {"file48-pm-modal"}, {1, 2}))
BR_CASE("Null_dense-mono", "", run(caseName, T::BlockRateCheck::BlockNull, {"dense-mono"}))
BR_CASE("Null_evolution-walk", "", run(caseName, T::BlockRateCheck::BlockNull, {"evolution-walk"}))
BR_CASE("Null_mod-sh", "", run(caseName, T::BlockRateCheck::BlockNull, {"mod-sh"}))
BR_CASE("Null_physics", "", run(caseName, T::BlockRateCheck::BlockNull, {"physics"}))
BR_CASE("Null_detune-spread", "", run(caseName, T::BlockRateCheck::BlockNull, {"detune-spread"}))
BR_CASE("Null_pm-residual-waveguide", "", run(caseName, T::BlockRateCheck::BlockNull, {"pm-residual-waveguide"}))
BR_CASE("Null_pm-impact-modal", "", run(caseName, T::BlockRateCheck::BlockNull, {"pm-impact-modal"}))
BR_CASE("Null_pm-bow-waveguide", "", run(caseName, T::BlockRateCheck::BlockNull, {"pm-bow-waveguide"}))
BR_CASE("Null_pm-bow-oversampled", "", run(caseName, T::BlockRateCheck::BlockNull, {"pm-bow-oversampled"}))
BR_CASE("Null_body-sympathetic", "", run(caseName, T::BlockRateCheck::BlockNull, {"body-sympathetic"}))
BR_CASE("Null_sc-freeze", "", run(caseName, T::BlockRateCheck::BlockNull, {"sc-freeze"}))

// ---- contract (B4): every rate x block, zero-length blocks ----
BR_CASE("Contract_default_0", "", run(caseName, T::BlockRateCheck::Contract, {"default"}, {0, 3}))
BR_CASE("Contract_default_1", "", run(caseName, T::BlockRateCheck::Contract, {"default"}, {1, 3}))
BR_CASE("Contract_default_2", "", run(caseName, T::BlockRateCheck::Contract, {"default"}, {2, 3}))
BR_CASE("Contract_automation_0", "", run(caseName, T::BlockRateCheck::Contract, {"automation"}, {0, 3}))
BR_CASE("Contract_automation_1", "", run(caseName, T::BlockRateCheck::Contract, {"automation"}, {1, 3}))
BR_CASE("Contract_automation_2", "", run(caseName, T::BlockRateCheck::Contract, {"automation"}, {2, 3}))
BR_CASE("Contract_dense-events_0", "", run(caseName, T::BlockRateCheck::Contract, {"dense-events"}, {0, 3}))
BR_CASE("Contract_dense-events_1", "", run(caseName, T::BlockRateCheck::Contract, {"dense-events"}, {1, 3}))
BR_CASE("Contract_dense-events_2", "", run(caseName, T::BlockRateCheck::Contract, {"dense-events"}, {2, 3}))
BR_CASE("Contract_transport_0", "", run(caseName, T::BlockRateCheck::Contract, {"transport"}, {0, 2}))
BR_CASE("Contract_transport_1", "", run(caseName, T::BlockRateCheck::Contract, {"transport"}, {1, 2}))
BR_CASE("Contract_residual", "", run(caseName, T::BlockRateCheck::Contract, {"residual"}))
BR_CASE("Contract_freeze-morph", "", run(caseName, T::BlockRateCheck::Contract, {"freeze-morph"}))
BR_CASE("Contract_memory", "", run(caseName, T::BlockRateCheck::Contract, {"memory"}))
BR_CASE("Contract_evolution", "", run(caseName, T::BlockRateCheck::Contract, {"evolution"}))
BR_CASE("Contract_blend", "", run(caseName, T::BlockRateCheck::Contract, {"blend"}))
BR_CASE("Contract_mod-free", "", run(caseName, T::BlockRateCheck::Contract, {"mod-free"}))
BR_CASE("Contract_adsr", "", run(caseName, T::BlockRateCheck::Contract, {"adsr"}))
BR_CASE("Contract_pm-residual-modal", "", run(caseName, T::BlockRateCheck::Contract, {"pm-residual-modal"}))
BR_CASE("Contract_pm-impact-waveguide", "", run(caseName, T::BlockRateCheck::Contract, {"pm-impact-waveguide"}))
BR_CASE("Contract_pm-bow-modal_0", "", run(caseName, T::BlockRateCheck::Contract, {"pm-bow-modal"}, {0, 2}))
BR_CASE("Contract_pm-bow-modal_1", "", run(caseName, T::BlockRateCheck::Contract, {"pm-bow-modal"}, {1, 2}))
BR_CASE("Contract_sc-low_0", "", run(caseName, T::BlockRateCheck::Contract, {"sc-low"}, {0, 3}))
BR_CASE("Contract_sc-low_1", "", run(caseName, T::BlockRateCheck::Contract, {"sc-low"}, {1, 3}))
BR_CASE("Contract_sc-low_2", "", run(caseName, T::BlockRateCheck::Contract, {"sc-low"}, {2, 3}))
BR_CASE("Contract_sc-high_0", "", run(caseName, T::BlockRateCheck::Contract, {"sc-high"}, {0, 3}))
BR_CASE("Contract_sc-high_1", "", run(caseName, T::BlockRateCheck::Contract, {"sc-high"}, {1, 3}))
BR_CASE("Contract_sc-high_2", "", run(caseName, T::BlockRateCheck::Contract, {"sc-high"}, {2, 3}))
BR_CASE("Contract_sc-feedback_0", "", run(caseName, T::BlockRateCheck::Contract, {"sc-feedback"}, {0, 2}))
BR_CASE("Contract_sc-feedback_1", "", run(caseName, T::BlockRateCheck::Contract, {"sc-feedback"}, {1, 2}))
BR_CASE("Contract_sc-gap_0", "", run(caseName, T::BlockRateCheck::Contract, {"sc-gap"}, {0, 2}))
BR_CASE("Contract_sc-gap_1", "", run(caseName, T::BlockRateCheck::Contract, {"sc-gap"}, {1, 2}))
BR_CASE("Contract_file48-residual", "", run(caseName, T::BlockRateCheck::Contract, {"file48-residual"}))
BR_CASE("Contract_file48-pm-modal", "", run(caseName, T::BlockRateCheck::Contract, {"file48-pm-modal"}))

// ---- live re-configuration and state ----
BR_CASE("Reconfigure_default", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"default"}))
BR_CASE("Reconfigure_automation", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"automation"}))
BR_CASE("Reconfigure_dense-events", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"dense-events"}))
BR_CASE("Reconfigure_transport", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"transport"}))
BR_CASE("Reconfigure_residual", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"residual"}))
BR_CASE("Reconfigure_freeze-morph", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"freeze-morph"}))
BR_CASE("Reconfigure_memory", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"memory"}))
BR_CASE("Reconfigure_evolution", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"evolution"}))
BR_CASE("Reconfigure_blend", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"blend"}))
BR_CASE("Reconfigure_mod-free", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"mod-free"}))
BR_CASE("Reconfigure_adsr", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"adsr"}))
BR_CASE("Reconfigure_pm-residual-modal", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"pm-residual-modal"}))
BR_CASE("Reconfigure_pm-impact-waveguide", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"pm-impact-waveguide"}))
BR_CASE("Reconfigure_pm-bow-modal", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"pm-bow-modal"}))
BR_CASE("Reconfigure_sc-low", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"sc-low"}))
BR_CASE("Reconfigure_sc-high", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"sc-high"}))
BR_CASE("Reconfigure_sc-feedback", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"sc-feedback"}))
BR_CASE("Reconfigure_sc-gap", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"sc-gap"}))
BR_CASE("Reconfigure_file48-residual", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"file48-residual"}))
BR_CASE("Reconfigure_file48-pm-modal", "", run(caseName, T::BlockRateCheck::ReconfigureState, {"file48-pm-modal"}))
BR_CASE("State_broad-harmonic", "", run(caseName, T::BlockRateCheck::ReconfigureState, kBroadHarmonic))
BR_CASE("State_broad-residual", "", run(caseName, T::BlockRateCheck::ReconfigureState, kBroadResidual))
BR_CASE("State_broad-sidechain", "", run(caseName, T::BlockRateCheck::ReconfigureState, kBroadSidechain))

// ---- rates (B2, B3): 48 and 192 kHz per push, 88.2, 96 and 176.4 kHz [long] ----
BR_CASE("Rate_default_48k", "", run(caseName, T::BlockRateCheck::Rate, {"default"}, {0, 5}))
BR_CASE("Rate_default_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"default"}, {1, 5}))
BR_CASE("Rate_default_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"default"}, {2, 5}))
BR_CASE("Rate_default_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"default"}, {3, 5}))
BR_CASE("Rate_default_192k", "", run(caseName, T::BlockRateCheck::Rate, {"default"}, {4, 5}))
BR_CASE("Rate_automation_48k", "", run(caseName, T::BlockRateCheck::Rate, {"automation"}, {0, 5}))
BR_CASE("Rate_automation_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"automation"}, {1, 5}))
BR_CASE("Rate_automation_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"automation"}, {2, 5}))
BR_CASE("Rate_automation_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"automation"}, {3, 5}))
BR_CASE("Rate_automation_192k", "", run(caseName, T::BlockRateCheck::Rate, {"automation"}, {4, 5}))
BR_CASE("Rate_dense-events_48k", "", run(caseName, T::BlockRateCheck::Rate, {"dense-events"}, {0, 5}))
BR_CASE("Rate_dense-events_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"dense-events"}, {1, 5}))
BR_CASE("Rate_dense-events_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"dense-events"}, {2, 5}))
BR_CASE("Rate_dense-events_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"dense-events"}, {3, 5}))
BR_CASE("Rate_dense-events_192k", "", run(caseName, T::BlockRateCheck::Rate, {"dense-events"}, {4, 5}))
BR_CASE("Rate_transport_48k", "", run(caseName, T::BlockRateCheck::Rate, {"transport"}, {0, 5}))
BR_CASE("Rate_transport_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"transport"}, {1, 5}))
BR_CASE("Rate_transport_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"transport"}, {2, 5}))
BR_CASE("Rate_transport_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"transport"}, {3, 5}))
BR_CASE("Rate_transport_192k", "", run(caseName, T::BlockRateCheck::Rate, {"transport"}, {4, 5}))
BR_CASE("Rate_residual_48k", "", run(caseName, T::BlockRateCheck::Rate, {"residual"}, {0, 5}))
BR_CASE("Rate_residual_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"residual"}, {1, 5}))
BR_CASE("Rate_residual_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"residual"}, {2, 5}))
BR_CASE("Rate_residual_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"residual"}, {3, 5}))
BR_CASE("Rate_residual_192k", "", run(caseName, T::BlockRateCheck::Rate, {"residual"}, {4, 5}))
BR_CASE("Rate_freeze-morph_48k", "", run(caseName, T::BlockRateCheck::Rate, {"freeze-morph"}, {0, 5}))
BR_CASE("Rate_freeze-morph_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"freeze-morph"}, {1, 5}))
BR_CASE("Rate_freeze-morph_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"freeze-morph"}, {2, 5}))
BR_CASE("Rate_freeze-morph_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"freeze-morph"}, {3, 5}))
BR_CASE("Rate_freeze-morph_192k", "", run(caseName, T::BlockRateCheck::Rate, {"freeze-morph"}, {4, 5}))
BR_CASE("Rate_memory_48k", "", run(caseName, T::BlockRateCheck::Rate, {"memory"}, {0, 5}))
BR_CASE("Rate_memory_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"memory"}, {1, 5}))
BR_CASE("Rate_memory_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"memory"}, {2, 5}))
BR_CASE("Rate_memory_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"memory"}, {3, 5}))
BR_CASE("Rate_memory_192k", "", run(caseName, T::BlockRateCheck::Rate, {"memory"}, {4, 5}))
BR_CASE("Rate_evolution_48k", "", run(caseName, T::BlockRateCheck::Rate, {"evolution"}, {0, 5}))
BR_CASE("Rate_evolution_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"evolution"}, {1, 5}))
BR_CASE("Rate_evolution_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"evolution"}, {2, 5}))
BR_CASE("Rate_evolution_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"evolution"}, {3, 5}))
BR_CASE("Rate_evolution_192k", "", run(caseName, T::BlockRateCheck::Rate, {"evolution"}, {4, 5}))
BR_CASE("Rate_blend_48k", "", run(caseName, T::BlockRateCheck::Rate, {"blend"}, {0, 5}))
BR_CASE("Rate_blend_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"blend"}, {1, 5}))
BR_CASE("Rate_blend_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"blend"}, {2, 5}))
BR_CASE("Rate_blend_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"blend"}, {3, 5}))
BR_CASE("Rate_blend_192k", "", run(caseName, T::BlockRateCheck::Rate, {"blend"}, {4, 5}))
BR_CASE("Rate_mod-free_48k", "", run(caseName, T::BlockRateCheck::Rate, {"mod-free"}, {0, 5}))
BR_CASE("Rate_mod-free_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"mod-free"}, {1, 5}))
BR_CASE("Rate_mod-free_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"mod-free"}, {2, 5}))
BR_CASE("Rate_mod-free_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"mod-free"}, {3, 5}))
BR_CASE("Rate_mod-free_192k", "", run(caseName, T::BlockRateCheck::Rate, {"mod-free"}, {4, 5}))
BR_CASE("Rate_silence-mods_48k", "", run(caseName, T::BlockRateCheck::Rate, {"silence-mods"}, {0, 5}))
BR_CASE("Rate_silence-mods_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"silence-mods"}, {1, 5}))
BR_CASE("Rate_silence-mods_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"silence-mods"}, {2, 5}))
BR_CASE("Rate_silence-mods_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"silence-mods"}, {3, 5}))
BR_CASE("Rate_silence-mods_192k", "", run(caseName, T::BlockRateCheck::Rate, {"silence-mods"}, {4, 5}))
BR_CASE("Rate_adsr_48k", "", run(caseName, T::BlockRateCheck::Rate, {"adsr"}, {0, 5}))
BR_CASE("Rate_adsr_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"adsr"}, {1, 5}))
BR_CASE("Rate_adsr_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"adsr"}, {2, 5}))
BR_CASE("Rate_adsr_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"adsr"}, {3, 5}))
BR_CASE("Rate_adsr_192k", "", run(caseName, T::BlockRateCheck::Rate, {"adsr"}, {4, 5}))
BR_CASE("Rate_pm-residual-modal_48k", "", run(caseName, T::BlockRateCheck::Rate, {"pm-residual-modal"}, {0, 5}))
BR_CASE("Rate_pm-residual-modal_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"pm-residual-modal"}, {1, 5}))
BR_CASE("Rate_pm-residual-modal_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"pm-residual-modal"}, {2, 5}))
BR_CASE("Rate_pm-residual-modal_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"pm-residual-modal"}, {3, 5}))
BR_CASE("Rate_pm-residual-modal_192k", "", run(caseName, T::BlockRateCheck::Rate, {"pm-residual-modal"}, {4, 5}))
BR_CASE("Rate_pm-impact-waveguide_48k", "", run(caseName, T::BlockRateCheck::Rate, {"pm-impact-waveguide"}, {0, 5}))
BR_CASE("Rate_pm-impact-waveguide_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"pm-impact-waveguide"}, {1, 5}))
BR_CASE("Rate_pm-impact-waveguide_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"pm-impact-waveguide"}, {2, 5}))
BR_CASE("Rate_pm-impact-waveguide_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"pm-impact-waveguide"}, {3, 5}))
BR_CASE("Rate_pm-impact-waveguide_192k", "", run(caseName, T::BlockRateCheck::Rate, {"pm-impact-waveguide"}, {4, 5}))
BR_CASE("Rate_pm-bow-modal_48k", "", run(caseName, T::BlockRateCheck::Rate, {"pm-bow-modal"}, {0, 5}))
BR_CASE("Rate_pm-bow-modal_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"pm-bow-modal"}, {1, 5}))
BR_CASE("Rate_pm-bow-modal_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"pm-bow-modal"}, {2, 5}))
BR_CASE("Rate_pm-bow-modal_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"pm-bow-modal"}, {3, 5}))
BR_CASE("Rate_pm-bow-modal_192k", "", run(caseName, T::BlockRateCheck::Rate, {"pm-bow-modal"}, {4, 5}))
BR_CASE("Rate_sc-low_48k", "", run(caseName, T::BlockRateCheck::Rate, {"sc-low"}, {0, 5}))
BR_CASE("Rate_sc-low_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"sc-low"}, {1, 5}))
BR_CASE("Rate_sc-low_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"sc-low"}, {2, 5}))
BR_CASE("Rate_sc-low_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"sc-low"}, {3, 5}))
BR_CASE("Rate_sc-low_192k", "", run(caseName, T::BlockRateCheck::Rate, {"sc-low"}, {4, 5}))
BR_CASE("Rate_sc-high_48k", "", run(caseName, T::BlockRateCheck::Rate, {"sc-high"}, {0, 5}))
BR_CASE("Rate_sc-high_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"sc-high"}, {1, 5}))
BR_CASE("Rate_sc-high_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"sc-high"}, {2, 5}))
BR_CASE("Rate_sc-high_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"sc-high"}, {3, 5}))
BR_CASE("Rate_sc-high_192k", "", run(caseName, T::BlockRateCheck::Rate, {"sc-high"}, {4, 5}))
BR_CASE("Rate_sc-feedback_48k", "", run(caseName, T::BlockRateCheck::Rate, {"sc-feedback"}, {0, 5}))
BR_CASE("Rate_sc-feedback_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"sc-feedback"}, {1, 5}))
BR_CASE("Rate_sc-feedback_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"sc-feedback"}, {2, 5}))
BR_CASE("Rate_sc-feedback_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"sc-feedback"}, {3, 5}))
BR_CASE("Rate_sc-feedback_192k", "", run(caseName, T::BlockRateCheck::Rate, {"sc-feedback"}, {4, 5}))
BR_CASE("Rate_sc-gap_48k", "", run(caseName, T::BlockRateCheck::Rate, {"sc-gap"}, {0, 5}))
BR_CASE("Rate_sc-gap_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"sc-gap"}, {1, 5}))
BR_CASE("Rate_sc-gap_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"sc-gap"}, {2, 5}))
BR_CASE("Rate_sc-gap_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"sc-gap"}, {3, 5}))
BR_CASE("Rate_sc-gap_192k", "", run(caseName, T::BlockRateCheck::Rate, {"sc-gap"}, {4, 5}))
BR_CASE("Rate_file48-residual_48k", "", run(caseName, T::BlockRateCheck::Rate, {"file48-residual"}, {0, 5}))
BR_CASE("Rate_file48-residual_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"file48-residual"}, {1, 5}))
BR_CASE("Rate_file48-residual_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"file48-residual"}, {2, 5}))
BR_CASE("Rate_file48-residual_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"file48-residual"}, {3, 5}))
BR_CASE("Rate_file48-residual_192k", "", run(caseName, T::BlockRateCheck::Rate, {"file48-residual"}, {4, 5}))
BR_CASE("Rate_file48-pm-modal_48k", "", run(caseName, T::BlockRateCheck::Rate, {"file48-pm-modal"}, {0, 5}))
BR_CASE("Rate_file48-pm-modal_88k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"file48-pm-modal"}, {1, 5}))
BR_CASE("Rate_file48-pm-modal_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"file48-pm-modal"}, {2, 5}))
BR_CASE("Rate_file48-pm-modal_176k", "[long]", run(caseName, T::BlockRateCheck::Rate, {"file48-pm-modal"}, {3, 5}))
BR_CASE("Rate_file48-pm-modal_192k", "", run(caseName, T::BlockRateCheck::Rate, {"file48-pm-modal"}, {4, 5}))

// ---- BROAD groups (48, 96, 192 kHz) ----
BR_CASE("Rate_broad-harmonic_48k", "", run(caseName, T::BlockRateCheck::Rate, kBroadHarmonic, {0, 3}))
BR_CASE("Rate_broad-harmonic_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, kBroadHarmonic, {1, 3}))
BR_CASE("Rate_broad-harmonic_192k", "", run(caseName, T::BlockRateCheck::Rate, kBroadHarmonic, {2, 3}))
BR_CASE("Rate_broad-residual_48k", "", run(caseName, T::BlockRateCheck::Rate, kBroadResidual, {0, 3}))
BR_CASE("Rate_broad-residual_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, kBroadResidual, {1, 3}))
BR_CASE("Rate_broad-residual_192k", "", run(caseName, T::BlockRateCheck::Rate, kBroadResidual, {2, 3}))
BR_CASE("Rate_broad-sidechain_48k", "", run(caseName, T::BlockRateCheck::Rate, kBroadSidechain, {0, 3}))
BR_CASE("Rate_broad-sidechain_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, kBroadSidechain, {1, 3}))
BR_CASE("Rate_broad-sidechain_192k", "", run(caseName, T::BlockRateCheck::Rate, kBroadSidechain, {2, 3}))

// ---- every factory preset (BROAD), [long] ----
BR_CASE("Presets_Null_0", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 0, kPresetBatches))
BR_CASE("Presets_Null_1", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 1, kPresetBatches))
BR_CASE("Presets_Null_2", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 2, kPresetBatches))
BR_CASE("Presets_Null_3", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 3, kPresetBatches))
BR_CASE("Presets_Null_4", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 4, kPresetBatches))
BR_CASE("Presets_Null_5", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 5, kPresetBatches))
BR_CASE("Presets_Null_6", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 6, kPresetBatches))
BR_CASE("Presets_Null_7", "[long]", runPresets(caseName, T::BlockRateCheck::BlockNull, 7, kPresetBatches))
BR_CASE("Presets_Rate_0", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 0, kPresetBatches))
BR_CASE("Presets_Rate_1", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 1, kPresetBatches))
BR_CASE("Presets_Rate_2", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 2, kPresetBatches))
BR_CASE("Presets_Rate_3", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 3, kPresetBatches))
BR_CASE("Presets_Rate_4", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 4, kPresetBatches))
BR_CASE("Presets_Rate_5", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 5, kPresetBatches))
BR_CASE("Presets_Rate_6", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 6, kPresetBatches))
BR_CASE("Presets_Rate_7", "[long]", runPresets(caseName, T::BlockRateCheck::Rate, 7, kPresetBatches))
BR_CASE("Presets_State", "[long]", runPresets(caseName, T::BlockRateCheck::ReconfigureState, 0, 1))
