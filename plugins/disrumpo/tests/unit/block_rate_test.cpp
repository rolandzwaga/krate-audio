// ==============================================================================
// Disrumpo: block size and sample rate (B1..B4 of specs/block-rate-audit/)
// ==============================================================================
// Disrumpo's permanent block-size and sample-rate test, built on the shared probe (tests/test_helpers/block_rate_probe.h):
// the render at any block size 1..8192 and at varying sizes nulls against the 512-sample render (B1); 44.1, 48, 88.2, 96,
// 176.4 and 192 kHz do the same thing in physical units (B2, B3: 44.1 kHz is the voicing reference); no crash, NaN,
// allocation or silence at any rate x block, zero-length blocks and live re-configuration work (B4). Rows that fail today
// are listed in plugins/disrumpo/tests/block_rate_baseline.txt (a failing row that is not listed fails the case, and so
// does a listed row that now passes: a fix deletes its rows).
//
// Disrumpo (multi-band morphing distortion effect): 1 stereo audio input, 1 stereo audio output, 1 event input (MIDI CC
// for the host's MIDI learn only: the IMidiMapping answers only MIDI-learned assignments, so no scenario sends a MIDI CC).
// The reported latency follows the discrete settings (Oversample Max, latent node types such as Spectral) and can change
// inside process(). Bands run in chunks of at most BandProcessor::kMaxBlockSize = 2048 samples.
// Scenarios (FULL): the default patch fed tone bursts, a sweep and band noise; parameter automation (smoothed gains and
// mix, node drive, bypass / mute switches, a type selector, the sweep LFO tempo-sync toggle, a crossover ramp); a
// transport scenario (tempo change, stop, play) with the synced sweep LFO and a synced modulation LFO; band counts and
// crossover settings; every Oversample Max factor and switches between them mid-render; morph position automation in 2D;
// drive at its extremes; the sweep with its LFO, its envelope follower and the morph link; the modulation matrix (LFO,
// random, chaos, S&H, Rungler, envelope, transient, pitch follower, macro); LFOs routed to drive and tone, sources
// routed to the morph position, and a morph that switches the oversampling lane. BROAD: every distortion type and every
// factory preset.
// Every scenario's state chunk carries a fixed SharedDisplayBridge instance ID trailer (see withInstanceTrailer): without
// it two fresh processors write different random IDs and the state check would compare those instead of the patch. The
// hook's maskVolatileState blanks the same 8 bytes for the states a processor writes itself.
// The zero-length flush is Input Gain to its minimum (-24 dB into every band): no FULL scenario automates Input Gain
// inside the first second the contract check renders, so the flush is audible in each of them.
//
// Cases: Disrumpo_BlockRate_<group>_<k>, tags [block-rate][disrumpo]. Per push: block-null, contract, reconfigure and
// state of the hand-written scenarios, and the rate check at 48 and 192 kHz. [long]: the 26 type scenarios, the preset
// sweeps and the remaining rates (88.2, 96, 176.4 kHz). Hidden: Disrumpo_BlockRate_ReferenceFingerprint
// ([.][block-rate][fingerprint]), every scenario and every factory preset at 44.1 kHz / 512, into
// $BLOCK_RATE_FINGERPRINT_DIR/disrumpo-fingerprint.csv.
// ==============================================================================

// Set by plugins/disrumpo/tests/CMakeLists.txt; the fallback lets a bare compile (tools/check-portability.js) parse the TU.
#ifndef DISRUMPO_BLOCK_RATE_BASELINE
#define DISRUMPO_BLOCK_RATE_BASELINE "block_rate_baseline.txt"
#endif

#include "controller/controller.h"
#include "dsp/distortion_types.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "state/component_state.h"
#include "state_codec.h"
#include "test_helpers/block_rate_probe.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace Dis = Disrumpo;
namespace T = Krate::TestSupport;
namespace Sig = Krate::TestSupport::ProbeSignals;
using Hooks = T::BlockRateHooks<Dis::Controller, Dis::Processor>;
using InputFn = T::ProbeScenario::InputFn;
using Steinberg::Vst::ParamID;
using DT = Dis::DistortionType;
using NPT = Dis::NodeParamType;
using BPT = Dis::BandParamType;
using SPT = Dis::SweepParamType;
using MPT = Dis::ModParamType;

// ---- Normalized values, through the processor's own decoders (processor_params.cpp) ----

double listNorm(int index, int count) { return Dis::listIndexToNorm(index, count); }
double typeNorm(DT t) { return listNorm(static_cast<int>(t), Dis::kDistortionTypeCount); }
double bandCountNorm(int bands) { return listNorm(bands - 1, 4); }       // 1 + round(v * 3)
double activeNodesNorm(int nodes) { return listNorm(nodes - 1, 4); }     // normToListIndex(v, 4) + 1
double oversampleNorm(int index) { return listNorm(index, 4); }          // {1, 2, 4, 8}[round(v * 3)]
double morphModeNorm(Dis::MorphMode m) { return listNorm(static_cast<int>(m), Dis::kMorphModeCount); }
double linkNorm(Dis::MorphLinkMode m) { return listNorm(static_cast<int>(m), Dis::kMorphLinkModeCount); }
double gainNorm(double db) { return static_cast<double>(Dis::kGainDbRange.toNorm(static_cast<float>(db))); }
double crossoverNorm(double hz) { return Dis::crossoverHzToNormExact(static_cast<float>(hz)); }
double sweepFreqNorm(double hz) { return static_cast<double>(Dis::sweepFreqHzToNorm(static_cast<float>(hz))); }
double lfoRateNorm(double hz) { return static_cast<double>(Dis::lfoRateHzToNorm(static_cast<float>(hz))); }
double driveNorm(double drive) { return drive / 10.0; }                  // drive = v * 10
double sweepEnvAttackNorm(double ms) { return (ms - 1.0) / 99.0; }       // 1 + v * 99
double sweepEnvReleaseNorm(double ms) { return (ms - 10.0) / 490.0; }    // 10 + v * 490
double morphSmoothingNorm(double ms) { return ms / 500.0; }              // 0 + v * 500
double noteNorm(Krate::DSP::NoteValue note) {
    return listNorm(Dis::noteToStreamIndex(note, Krate::DSP::NoteModifier::None), Dis::kNoteValueCount);
}
double modSourceNorm(Krate::DSP::ModSource s) { return listNorm(static_cast<int>(s), Dis::kUIModSourceCount); }
double modDestNorm(std::uint32_t dest) { return static_cast<double>(dest) / static_cast<double>(Dis::ModDest::kTotalDestinations - 1); }
double modAmountNorm(double amount) { return (amount + 1.0) * 0.5; }    // v * 2 - 1

ParamID nodeId(int band, int node, NPT p) {
    return Dis::makeNodeParamId(static_cast<std::uint8_t>(band), static_cast<std::uint8_t>(node), p);
}
ParamID bandId(int band, BPT p) { return Dis::makeBandParamId(static_cast<std::uint8_t>(band), p); }
ParamID sweepId(SPT p) { return Dis::makeSweepParamId(p); }
ParamID modId(MPT p) { return Dis::makeModParamId(p); }
ParamID crossoverId(int index) { return Dis::makeCrossoverParamId(static_cast<std::uint8_t>(index)); }

/// One modulation routing: source, destination, amount (bipolar), linear curve.
void route(T::ProbeScenario& s, int slot, Krate::DSP::ModSource src, std::uint32_t dest, double amount) {
    const auto r = static_cast<std::uint8_t>(slot);
    s.param(0.0, Dis::makeRoutingParamId(r, 0), modSourceNorm(src))
        .param(0.0, Dis::makeRoutingParamId(r, 1), modDestNorm(dest))
        .param(0.0, Dis::makeRoutingParamId(r, 2), modAmountNorm(amount))
        .param(0.0, Dis::makeRoutingParamId(r, 3), 0.0);
}

// ---- State chunks ----

/// A fixed SharedDisplayBridge instance ID appended as the state's trailer ("KRAT" + int64, little-endian,
/// component_state.cpp:279-281, read in either order with "NPOS" by readTrailer). setState adopts it
/// (processor_state.cpp:242-256), so every instance of a scenario writes the same getState bytes.
std::string withInstanceTrailer(std::string chunk) {
    constexpr std::uint64_t kProbeInstanceId = 0x0042'524B'5052'4F42ull;
    const auto put = [&chunk](std::uint64_t v, int bytes) {
        for (int i = 0; i < bytes; ++i) chunk.push_back(static_cast<char>((v >> (8 * i)) & 0xFFu));
    };
    put(static_cast<std::uint32_t>(Dis::kInstanceIdMarker), 4);
    put(kProbeInstanceId, 8);
    return chunk;
}

/// A fresh processor's getState (its trailer carries that processor's ID, adopted by every later load).
const std::string& defaultChunk() {
    static const std::string chunk = [] {
        Steinberg::Vst::HostApplication host;
        auto proc = Steinberg::owned(new Dis::Processor());
        REQUIRE(proc->initialize(&host) == Steinberg::kResultOk);
        Steinberg::MemoryStream stream;
        REQUIRE(proc->getState(&stream) == Steinberg::kResultOk);
        std::string bytes(stream.getData(), static_cast<std::size_t>(stream.getSize()));
        proc->terminate();
        REQUIRE_FALSE(bytes.empty());
        return bytes;
    }();
    return chunk;
}

// ---- Input signals (band-limited, defined in time) ----

InputFn mix(std::vector<InputFn> parts) {
    return [all = std::move(parts)](int bus, int channel, double t) {
        float v = 0.0f;
        for (const auto& f : all) v += f(bus, channel, t);
        return v;
    };
}

/// A steady sine between t0 and t1, 5 ms fades.
InputFn gatedSine(double hz, double amp, double t0, double t1) {
    return [=](int, int, double t) {
        if (t < t0 || t >= t1) return 0.0f;
        const double fade = std::min({1.0, (t - t0) / 0.005, (t1 - t) / 0.005});
        return static_cast<float>(amp * fade * std::sin(2.0 * std::numbers::pi * hz * (t - t0)));
    };
}

/// A continuous bed: seeded band noise plus a 150 Hz sine, from t0 to t1.
InputFn bed(std::uint32_t seed, double t0, double t1) {
    return mix({Sig::bandNoise(seed, 0.2, t0, t1, 64, 40.0, 15000.0), gatedSine(150.0, 0.3, t0, t1)});
}

/// The phrase every factory preset gets: noise, then a tone burst.
InputFn presetPhrase() {
    return mix({Sig::bandNoise(7, 0.25, 0.05, 0.75, 64, 40.0, 15000.0), Sig::toneBurst(330.0, 0.9, 0.4, 0.5)});
}

// ---- Hooks ----

Hooks makeHooks() {
    Hooks hooks;
    hooks.plugin = "disrumpo";
    hooks.presetDir = DISRUMPO_RESOURCES_DIR "/presets";
    hooks.baselineFile = DISRUMPO_BLOCK_RATE_BASELINE;
    hooks.hasFlushParam = true;
    hooks.flushParam = Dis::kInputGainId;  // input gain to -24 dB: audible from the flush on, in every FULL scenario
    hooks.flushValue = 0.0;
    hooks.maskVolatileState = [](std::string& bytes) {
        // The state ends with the instance-ID trailer: kInstanceIdMarker + 8 bytes of ID (component_state.cpp).
        constexpr std::size_t kTrailer = 12;
        if (bytes.size() < kTrailer) return;
        const auto marker = static_cast<std::int32_t>(Dis::kInstanceIdMarker);
        std::int32_t at = 0;
        std::memcpy(&at, bytes.data() + bytes.size() - kTrailer, sizeof(at));
        if (at == marker) std::fill(bytes.end() - 8, bytes.end(), '\0');
    };
    hooks.presetScenario = [](const std::filesystem::path& path) {
        std::string chunk = Krate::TestSupport::ProcessAllocationDetail::componentChunkOf(path);
        INFO("preset " << path.string());
        REQUIRE_FALSE(chunk.empty());
        T::ProbeScenario s;
        s.lasting(2.0).input(presetPhrase(), 1.3).onsetAt(0.05).onsetAt(0.9);
        s.state(withInstanceTrailer(std::move(chunk)));
        return s;
    };
    return hooks;
}

// ---- Scenarios ----

/// One band through node 0 of band 0 (type, drive), so the whole spectrum meets that shaper.
void singleBand(T::ProbeScenario& s, DT type, double drive) {
    s.param(0.0, Dis::kBandCountId, bandCountNorm(1))
        .param(0.0, nodeId(0, 0, NPT::kNodeType), typeNorm(type))
        .param(0.0, nodeId(0, 0, NPT::kNodeDrive), driveNorm(drive));
}

/// Oversample Max fixed at {1x, 2x, 4x, 8x}[index], SineFold (recommends 8x) in one band.
T::ProbeScenario oversampleScenario(int index) {
    T::ProbeScenario s;
    s.named("os-" + std::to_string(1 << index) + "x").state(defaultChunk()).lasting(2.2);
    singleBand(s, DT::SineFold, 5.0);
    s.param(0.0, Dis::kOversampleMaxId, oversampleNorm(index))
        .input(mix({Sig::sweep(100.0, 12000.0, 0.05, 1.25, 0.4), Sig::toneBurst(1000.0, 1.4, 0.3, 0.5)}), 1.7)
        .onsetAt(1.4)
        .pitchWindow(1.48, 1.62, 1000.0);
    if (index == 1 || index == 2) s.broad();
    return s;
}

/// Every distortion type, BROAD: one band, drive 6, a sweep, a tone burst and noise.
T::ProbeScenario typeScenario(int t) {
    const auto type = static_cast<DT>(t);
    std::string name = Dis::getTypeName(type);
    for (auto& c : name)
        if (c == ' ' || c == '/') c = '_';
    T::ProbeScenario s;
    s.named("type-" + std::to_string(t) + "-" + name).state(defaultChunk()).broad().lasting(2.2);
    singleBand(s, type, 6.0);
    s.param(0.0, nodeId(0, 0, NPT::kNodeMix), 1.0)
        .input(mix({Sig::sweep(60.0, 12000.0, 0.05, 0.85, 0.4), Sig::toneBurst(440.0, 1.0, 0.3, 0.5),
                    Sig::bandNoise(11, 0.25, 1.4, 1.8, 64, 40.0, 15000.0)}),
               1.8)
        .onsetAt(1.0)
        .onsetAt(1.4)
        .pitchWindow(1.08, 1.22, type == DT::FullRectify ? 880.0 : 440.0);  // Full Rectify doubles the burst (BR-233)
    return s;
}

T::ProbeScenario scenario(const std::string& key) {
    using Krate::DSP::ModSource;
    using Krate::DSP::NoteValue;
    namespace MD = Dis::ModDest;
    T::ProbeScenario s;
    s.named(key).state(defaultChunk());
    if (key == "default-bursts") {
        // The default patch (4 bands, SoftClip drive 1): three tone bursts in three bands.
        s.lasting(2.0)
            .input(mix({Sig::toneBurst(220.0, 0.1, 0.3, 0.5), Sig::toneBurst(1000.0, 0.6, 0.3, 0.5),
                        Sig::toneBurst(3500.0, 1.1, 0.3, 0.5)}),
                   1.4)
            .onsetAt(0.1)
            .onsetAt(0.6)
            .onsetAt(1.1)
            .pitchWindow(0.18, 0.32, 220.0);
    } else if (key == "default-sweep") {
        s.lasting(2.0).input(Sig::sweep(40.0, 15000.0, 0.1, 1.6, 0.5), 1.6).onsetAt(0.1);
    } else if (key == "default-noise") {
        s.lasting(2.0).input(Sig::bandNoise(3, 0.3, 0.1, 1.5, 96, 40.0, 15000.0), 1.5).onsetAt(0.1);
    } else if (key == "automation") {
        // Every way processParameterChanges takes a parameter: smoothed continuous (input / output gain, mix),
        // a per-node value (drive), switches (bypass, mute), a type selector, a crossover, the sweep LFO's
        // tempo-sync toggle. Steps at odd offsets, ramps across many blocks.
        s.lasting(3.0)
            .input(bed(5, 0.0, 2.8), 2.8)
            .param(0.0, sweepId(SPT::kSweepEnable), 1.0)
            .param(0.0, sweepId(SPT::kSweepLFOEnable), 1.0)
            .param(0.0, sweepId(SPT::kSweepLFORate), lfoRateNorm(1.5))
            .param(0.0, sweepId(SPT::kSweepLFODepth), 0.5)
            .ramp(0.3, 0.9, Dis::kOutputGainId, gainNorm(0.0), gainNorm(-10.0))
            .param(0.4123, nodeId(0, 0, NPT::kNodeDrive), driveNorm(6.0))
            .param(0.4123, nodeId(2, 0, NPT::kNodeDrive), driveNorm(3.0))
            .ramp(0.5, 1.0, crossoverId(0), crossoverNorm(200.0), crossoverNorm(400.0))
            .param(0.7771, bandId(2, BPT::kBandMute), 1.0)
            .ramp(1.0, 1.6, Dis::kInputGainId, gainNorm(0.0), gainNorm(9.0))
            .param(1.2347, bandId(1, BPT::kBandBypass), 1.0)
            .param(1.3311, bandId(2, BPT::kBandMute), 0.0)
            .param(1.4999, bandId(3, BPT::kBandGain), (6.0 + 24.0) / 48.0)
            .param(1.7013, nodeId(0, 0, NPT::kNodeType), typeNorm(DT::Tube))
            .param(1.9001, bandId(1, BPT::kBandBypass), 0.0)
            .param(2.1003, sweepId(SPT::kSweepLFOSync), 1.0)
            .ramp(2.2, 2.6, Dis::kGlobalMixId, 1.0, 0.6);
    } else if (key == "transport") {
        // Sweep LFO synced at 1/8 (4 Hz at 120 BPM) and LFO 1 synced at 1/8 routed to band 0 gain;
        // tempo 120 -> 90 at 1.5 s, stop at 2.2 s, play at 2.5 s (LFO 1 retriggers on transport start).
        s.lasting(3.2)
            .input(bed(9, 0.0, 3.0), 3.0)
            .param(0.0, sweepId(SPT::kSweepEnable), 1.0)
            .param(0.0, sweepId(SPT::kSweepIntensity), 0.75)
            .param(0.0, sweepId(SPT::kSweepLFOEnable), 1.0)
            .param(0.0, sweepId(SPT::kSweepLFODepth), 1.0)
            .param(0.0, sweepId(SPT::kSweepLFOSync), 1.0)
            .param(0.0, sweepId(SPT::kSweepLFONoteValue), noteNorm(NoteValue::Eighth))
            .param(0.0, modId(MPT::kLFO1Sync), 1.0)
            .param(0.0, modId(MPT::kLFO1NoteValue), noteNorm(NoteValue::Eighth))
            .startTempo(120.0)
            .tempo(1.5003, 90.0)
            .stop(2.2001)
            .play(2.5007)
            .isModulated(4.0, 0.2, 1.45);
        route(s, 0, ModSource::LFO1, MD::bandParam(0, MD::kBandGain), 0.5);
    } else if (key == "band-count") {
        // 4 bands at 120 / 900 / 4500 Hz, a type per band; band count 4 -> 2 -> 1 -> 3, a crossover ramp and
        // step, a solo on and off.
        s.lasting(2.6)
            .input(bed(13, 0.0, 2.5), 2.5)
            .param(0.0, crossoverId(0), crossoverNorm(120.0))
            .param(0.0, crossoverId(1), crossoverNorm(900.0))
            .param(0.0, crossoverId(2), crossoverNorm(4500.0))
            .param(0.0, nodeId(0, 0, NPT::kNodeType), typeNorm(DT::Tube))
            .param(0.0, nodeId(1, 0, NPT::kNodeType), typeNorm(DT::HardClip))
            .param(0.0, nodeId(2, 0, NPT::kNodeType), typeNorm(DT::SineFold))
            .param(0.0, nodeId(3, 0, NPT::kNodeType), typeNorm(DT::Bitcrush))
            .param(0.0, nodeId(0, 0, NPT::kNodeDrive), driveNorm(5.0))
            .param(0.0, nodeId(1, 0, NPT::kNodeDrive), driveNorm(5.0))
            .param(0.0, nodeId(2, 0, NPT::kNodeDrive), driveNorm(5.0))
            .param(0.0, nodeId(3, 0, NPT::kNodeDrive), driveNorm(5.0))
            .param(0.5013, Dis::kBandCountId, bandCountNorm(2))
            .ramp(0.6, 0.95, crossoverId(0), crossoverNorm(120.0), crossoverNorm(300.0))
            .param(1.0021, Dis::kBandCountId, bandCountNorm(1))
            .param(1.5007, Dis::kBandCountId, bandCountNorm(3))
            .param(1.7011, crossoverId(1), crossoverNorm(2000.0))
            .param(2.0003, bandId(2, BPT::kBandSolo), 1.0)
            .param(2.3009, bandId(2, BPT::kBandSolo), 0.0);
    } else if (key == "os-1x") {
        return oversampleScenario(0);
    } else if (key == "os-2x") {
        return oversampleScenario(1);
    } else if (key == "os-4x") {
        return oversampleScenario(2);
    } else if (key == "os-8x") {
        return oversampleScenario(3);
    } else if (key == "os-switch") {
        // Oversample Max 8x -> 1x -> 4x -> 2x inside the render (the factor switches and the latency moves).
        s.lasting(2.5)
            .input(bed(17, 0.0, 2.4), 2.4)
            .param(0.0, Dis::kBandCountId, bandCountNorm(2))
            .param(0.0, crossoverId(0), crossoverNorm(600.0))
            .param(0.0, nodeId(0, 0, NPT::kNodeType), typeNorm(DT::Fuzz))
            .param(0.0, nodeId(0, 0, NPT::kNodeDrive), driveNorm(6.0))
            .param(0.0, nodeId(1, 0, NPT::kNodeType), typeNorm(DT::SineFold))
            .param(0.0, nodeId(1, 0, NPT::kNodeDrive), driveNorm(5.0))
            .param(0.0, Dis::kOversampleMaxId, oversampleNorm(3))
            .param(0.6037, Dis::kOversampleMaxId, oversampleNorm(0))
            .param(1.2011, Dis::kOversampleMaxId, oversampleNorm(2))
            .param(1.8003, Dis::kOversampleMaxId, oversampleNorm(1));
    } else if (key == "morph") {
        // One band, four nodes in 2D Planar: X ramp, Y ramp, then smoothing 100 ms and an X step.
        s.lasting(2.8)
            .input(mix({Sig::bandNoise(19, 0.15, 0.0, 2.6, 64, 40.0, 15000.0), gatedSine(220.0, 0.4, 0.0, 2.6)}), 2.6)
            .param(0.0, Dis::kBandCountId, bandCountNorm(1))
            .param(0.0, bandId(0, BPT::kBandActiveNodes), activeNodesNorm(4))
            .param(0.0, bandId(0, BPT::kBandMorphMode), morphModeNorm(Dis::MorphMode::Planar2D))
            .param(0.0, nodeId(0, 0, NPT::kNodeType), typeNorm(DT::SoftClip))
            .param(0.0, nodeId(0, 1, NPT::kNodeType), typeNorm(DT::SineFold))
            .param(0.0, nodeId(0, 2, NPT::kNodeType), typeNorm(DT::Bitcrush))
            .param(0.0, nodeId(0, 3, NPT::kNodeType), typeNorm(DT::Tube))
            .param(0.0, nodeId(0, 0, NPT::kNodeDrive), driveNorm(5.0))
            .param(0.0, nodeId(0, 1, NPT::kNodeDrive), driveNorm(5.0))
            .param(0.0, nodeId(0, 2, NPT::kNodeDrive), driveNorm(5.0))
            .param(0.0, nodeId(0, 3, NPT::kNodeDrive), driveNorm(5.0))
            .param(0.0, bandId(0, BPT::kBandMorphX), 0.0)
            .param(0.0, bandId(0, BPT::kBandMorphY), 0.0)
            .ramp(0.3, 1.3, bandId(0, BPT::kBandMorphX), 0.0, 1.0)
            .ramp(1.4, 2.0, bandId(0, BPT::kBandMorphY), 0.0, 1.0)
            .param(2.1003, bandId(0, BPT::kBandMorphSmoothing), morphSmoothingNorm(100.0))
            .param(2.2513, bandId(0, BPT::kBandMorphX), 0.2);
    } else if (key == "drive-extremes") {
        // One band: Hard Clip at drive 0, a step to drive 10, a switch to Fuzz at drive 10, a ramp back to 0.
        s.lasting(2.4).input(gatedSine(110.0, 0.5, 0.0, 2.2), 2.2);
        singleBand(s, DT::HardClip, 0.0);
        s.param(0.8011, nodeId(0, 0, NPT::kNodeDrive), 1.0)
            .param(1.3007, nodeId(0, 0, NPT::kNodeType), typeNorm(DT::Fuzz))
            .ramp(1.8, 2.1, nodeId(0, 0, NPT::kNodeDrive), 1.0, 0.0)
            .pitchWindow(0.2, 0.7, 110.0)
            .pitchWindow(0.9, 1.25, 110.0);
    } else if (key == "sweep-lfo") {
        // Sweep at 1 kHz, intensity 150 %, free LFO 2 Hz at full depth, falloff switched to Sharp at 1.2 s; the
        // global morph link (Sweep Freq) drives band 1's two nodes.
        s.lasting(2.5)
            .input(Sig::bandNoise(23, 0.3, 0.0, 2.4, 96, 40.0, 15000.0), 2.4)
            .param(0.0, sweepId(SPT::kSweepEnable), 1.0)
            .param(0.0, sweepId(SPT::kSweepFrequency), sweepFreqNorm(1000.0))
            .param(0.0, sweepId(SPT::kSweepIntensity), 0.75)
            .param(0.0, sweepId(SPT::kSweepLFOEnable), 1.0)
            .param(0.0, sweepId(SPT::kSweepLFORate), lfoRateNorm(2.0))
            .param(0.0, sweepId(SPT::kSweepLFODepth), 1.0)
            .param(0.0, sweepId(SPT::kSweepLFOWaveform), 0.0)
            .param(0.0, sweepId(SPT::kSweepMorphLink), linkNorm(Dis::MorphLinkMode::SweepFreq))
            .param(0.0, bandId(1, BPT::kBandActiveNodes), activeNodesNorm(2))
            .param(0.0, nodeId(1, 1, NPT::kNodeType), typeNorm(DT::HardClip))
            .param(0.0, nodeId(1, 1, NPT::kNodeDrive), driveNorm(8.0))
            .param(1.2001, sweepId(SPT::kSweepFalloff), 0.0)
            .isModulated(2.0, 0.3, 2.3);
    } else if (key == "sweep-env") {
        // Sweep envelope follower (attack 5 ms, release 150 ms, full sensitivity) driven by tone bursts.
        s.lasting(1.8)
            .input(mix({Sig::toneBurst(200.0, 0.1, 0.25, 0.5), Sig::toneBurst(800.0, 0.6, 0.25, 0.5),
                        Sig::toneBurst(2500.0, 1.1, 0.25, 0.5)}),
                   1.4)
            .param(0.0, sweepId(SPT::kSweepEnable), 1.0)
            .param(0.0, sweepId(SPT::kSweepFrequency), sweepFreqNorm(300.0))
            .param(0.0, sweepId(SPT::kSweepIntensity), 1.0)
            .param(0.0, sweepId(SPT::kSweepEnvEnable), 1.0)
            .param(0.0, sweepId(SPT::kSweepEnvAttack), sweepEnvAttackNorm(5.0))
            .param(0.0, sweepId(SPT::kSweepEnvRelease), sweepEnvReleaseNorm(150.0))
            .param(0.0, sweepId(SPT::kSweepEnvSensitivity), 1.0)
            .onsetAt(0.1)
            .onsetAt(0.6)
            .onsetAt(1.1);
    } else if (key == "mod-lfo") {
        // LFO 1 free at 3 Hz to band 0 gain (one band), the routing amount ramped from 0 to +1.
        s.lasting(2.5)
            .input(mix({gatedSine(150.0, 0.3, 0.0, 2.4), gatedSine(1200.0, 0.2, 0.0, 2.4)}), 2.4)
            .param(0.0, Dis::kBandCountId, bandCountNorm(1))
            .param(0.0, modId(MPT::kLFO1Rate), lfoRateNorm(3.0))
            .isModulated(3.0, 0.7, 2.3);
        route(s, 0, ModSource::LFO1, MD::bandParam(0, MD::kBandGain), 0.0);
        s.ramp(0.1, 0.6, Dis::makeRoutingParamId(0, 2), modAmountNorm(0.0), modAmountNorm(1.0));
    } else if (key == "mod-sources") {
        // The other sources, each to its own destination; Macro 1 ramped. Seeded, but free-running: compared
        // across rates on statistics (isStochastic), across block sizes sample by sample.
        s.lasting(2.5)
            .input(mix({Sig::toneBurst(300.0, 0.1, 0.3, 0.5), Sig::toneBurst(900.0, 0.7, 0.3, 0.5),
                        Sig::toneBurst(2000.0, 1.3, 0.3, 0.5), Sig::bandNoise(29, 0.15, 0.0, 2.3, 64, 40.0, 15000.0)}),
                   2.3)
            .param(0.0, sweepId(SPT::kSweepEnable), 1.0)
            .param(0.0, modId(MPT::kRandomRate), (6.0 - 0.1) / 49.9)
            .param(0.0, modId(MPT::kSampleHoldRate), (5.0 - 0.1) / 49.9)
            .param(0.0, modId(MPT::kChaosSpeed), (2.0 - 0.05) / 19.95)
            .ramp(0.5, 1.5, modId(MPT::kMacro1Value), 0.0, 1.0)
            .isStochastic();  // stochastic: ChaosModSource, dsp/include/krate/dsp/processors/chaos_mod_source.h (control-rate)
        route(s, 0, ModSource::Random, MD::bandParam(1, MD::kBandPan), 0.8);
        route(s, 1, ModSource::Chaos, MD::kSweepFrequency, 0.5);
        route(s, 2, ModSource::EnvFollower, MD::kGlobalMix, -0.5);
        route(s, 3, ModSource::SampleHold, MD::bandParam(2, MD::kBandGain), 0.7);
        route(s, 4, ModSource::Rungler, MD::bandParam(3, MD::kBandDrive), 0.6);
        route(s, 5, ModSource::Transient, MD::bandParam(0, MD::kBandDrive), 0.8);
        route(s, 6, ModSource::PitchFollower, MD::bandParam(0, MD::kBandTone), 0.5);
        route(s, 7, ModSource::Macro1, MD::bandParam(1, MD::kBandMorphX), 1.0);
        s.param(0.0, bandId(1, BPT::kBandActiveNodes), activeNodesNorm(2))
            .param(0.0, nodeId(1, 1, NPT::kNodeType), typeNorm(DT::Fuzz))
            .param(0.0, nodeId(1, 1, NPT::kNodeDrive), driveNorm(6.0));
    } else if (key == "mod-drive-tone") {
        // LFO 1 free at 2.3 Hz -> band 0 drive, LFO 2 free at 0.9 Hz -> band 0 tone, on a Tube node at drive 4; a node
        // tone step and ramp on bands 1 and 2, a node drive step on band 1.
        s.lasting(2.5)
            .input(bed(31, 0.0, 2.4), 2.4)
            .param(0.0, nodeId(0, 0, NPT::kNodeType), typeNorm(DT::Tube))
            .param(0.0, nodeId(0, 0, NPT::kNodeDrive), driveNorm(4.0))
            .param(0.0, modId(MPT::kLFO1Rate), lfoRateNorm(2.3))
            .param(0.0, modId(MPT::kLFO2Rate), lfoRateNorm(0.9))
            .param(0.6113, nodeId(1, 0, NPT::kNodeTone), (3000.0 - 200.0) / 7800.0)
            .ramp(1.0, 1.5, nodeId(2, 0, NPT::kNodeTone), (2000.0 - 200.0) / 7800.0, (6000.0 - 200.0) / 7800.0)
            .param(1.7013, nodeId(1, 0, NPT::kNodeDrive), driveNorm(7.0))
            .isModulated(2.3, 0.3, 2.3);
        route(s, 0, ModSource::LFO1, MD::bandParam(0, MD::kBandDrive), 0.7);
        route(s, 1, ModSource::LFO2, MD::bandParam(0, MD::kBandTone), 0.6);
    } else if (key == "mod-morph" || key == "morph-os") {
        // One band, four nodes in 2D Planar; Bitcrush, Tube, SoftClip, SineFold recommend 1x, 2x, 4x, 8x oversampling,
        // so the oversampling factor follows the morph position.
        s.param(0.0, Dis::kBandCountId, bandCountNorm(1))
            .param(0.0, bandId(0, BPT::kBandActiveNodes), activeNodesNorm(4))
            .param(0.0, bandId(0, BPT::kBandMorphMode), morphModeNorm(Dis::MorphMode::Planar2D))
            .param(0.0, nodeId(0, 0, NPT::kNodeType), typeNorm(DT::Bitcrush))
            .param(0.0, nodeId(0, 1, NPT::kNodeType), typeNorm(DT::Tube))
            .param(0.0, nodeId(0, 2, NPT::kNodeType), typeNorm(DT::SoftClip))
            .param(0.0, nodeId(0, 3, NPT::kNodeType), typeNorm(DT::SineFold))
            .param(0.0, nodeId(0, 0, NPT::kNodeDrive), driveNorm(5.0))
            .param(0.0, nodeId(0, 1, NPT::kNodeDrive), driveNorm(5.0))
            .param(0.0, nodeId(0, 2, NPT::kNodeDrive), driveNorm(5.0))
            .param(0.0, nodeId(0, 3, NPT::kNodeDrive), driveNorm(5.0));
        if (key == "mod-morph") {
            // Sample & Hold 5 Hz -> morph X, Random 3 Hz -> morph Y (seeded: statistics across rates).
            s.lasting(2.5)
                .input(mix({Sig::bandNoise(37, 0.15, 0.0, 2.4, 64, 40.0, 15000.0), gatedSine(220.0, 0.4, 0.0, 2.4)}), 2.4)
                .param(0.0, modId(MPT::kSampleHoldRate), (5.0 - 0.1) / 49.9)
                .param(0.0, modId(MPT::kRandomRate), (3.0 - 0.1) / 49.9)
                .isStochastic();  // stochastic: SampleHoldSource, dsp/include/krate/dsp/processors/sample_hold_source.h (control-rate, with RandomSource)
            route(s, 0, ModSource::SampleHold, MD::bandParam(0, MD::kBandMorphX), 0.9);
            route(s, 1, ModSource::Random, MD::bandParam(0, MD::kBandMorphY), 0.8);
        } else {
            // The lane switches are driven by the morph alone: X ramp, X step back, Y step.
            s.lasting(2.4)
                .input(bed(41, 0.0, 2.2), 2.2)
                .param(0.0, bandId(0, BPT::kBandMorphX), 0.0)
                .param(0.0, bandId(0, BPT::kBandMorphY), 0.0)
                .ramp(0.3, 1.3, bandId(0, BPT::kBandMorphX), 0.0, 1.0)
                .param(1.0009, bandId(0, BPT::kBandMorphY), 1.0)
                .param(1.6017, bandId(0, BPT::kBandMorphX), 0.1);
        }
    } else {
        FAIL("unknown scenario " << key);
    }
    return s;
}

std::vector<T::ProbeScenario> osBroad() { return {scenario("os-2x"), scenario("os-4x")}; }

const std::vector<std::string> kFullKeys = {"default-bursts", "default-sweep", "default-noise", "automation", "transport", "band-count", "os-1x", "os-8x", "os-switch", "morph", "drive-extremes", "sweep-lfo", "sweep-env", "mod-lfo", "mod-sources", "mod-drive-tone", "mod-morph", "morph-os"};

constexpr std::size_t kTypeGroups = 7;
std::vector<T::ProbeScenario> typeGroup(std::size_t group) {
    std::vector<T::ProbeScenario> out;
    for (int t = 0; t < Dis::kDistortionTypeCount; ++t)
        if (static_cast<std::size_t>(t) % kTypeGroups == group) out.push_back(typeScenario(t));
    return out;
}

std::vector<T::ProbeScenario> scenarios(const std::vector<std::string>& keys) {
    std::vector<T::ProbeScenario> out;
    for (const auto& k : keys) out.push_back(scenario(k));
    return out;
}

// ---- One group of checks through the shared entry point ----
void run(const std::string& caseName, T::BlockRateCheck check, std::vector<T::ProbeScenario> scenarios,
         T::ProbeSlice slice = {}) {
    const Hooks hooks = makeHooks();
    T::checkBlockRateInvariance(hooks, T::BlockRateCase{.check = check, .scenarios = std::move(scenarios),
                                                        .name = caseName, .slice = slice});
}
void runKey(const std::string& caseName, T::BlockRateCheck check, const std::string& key, T::ProbeSlice slice = {}) {
    run(caseName, check, {scenario(key)}, slice);
}
void runTypes(const std::string& caseName, T::BlockRateCheck check, std::size_t group, T::ProbeSlice slice = {}) {
    run(caseName, check, typeGroup(group), slice);
}
void runTypesAll(const std::string& caseName, T::BlockRateCheck check) {
    std::vector<T::ProbeScenario> all;
    for (std::size_t g = 0; g < kTypeGroups; ++g)
        for (auto& sc : typeGroup(g)) all.push_back(std::move(sc));
    run(caseName, check, std::move(all));
}
constexpr std::size_t kPresetBatches = 8;
void runPresets(const std::string& caseName, T::BlockRateCheck check, std::size_t batch, std::size_t batches) {
    const Hooks hooks = makeHooks();
    T::checkBlockRateInvariance(hooks, T::BlockRateCase{.check = check,
                                                        .scenarios = T::factoryPresetScenarios(hooks, batch, batches),
                                                        .name = caseName});
}

}  // namespace

// One TEST_CASE per line (Catch2 names its functions by line). `name` is the case name of every baseline key.
#define BR_CASE(name, tags, ...)                                          \
    TEST_CASE("Disrumpo_BlockRate_" name, "[block-rate][disrumpo]" tags) { \
        const std::string caseName = "Disrumpo_BlockRate_" name;          \
        __VA_ARGS__;                                                      \
    }

// The hidden reference fingerprint: every scenario and every factory preset at 44.1 kHz / 512.
TEST_CASE("Disrumpo_BlockRate_ReferenceFingerprint", "[.][block-rate][fingerprint]") {
    const Hooks hooks = makeHooks();
    std::vector<T::ProbeScenario> all = scenarios(kFullKeys);
    for (auto& s : osBroad()) all.push_back(std::move(s));
    for (std::size_t g = 0; g < kTypeGroups; ++g)
        for (auto& s : typeGroup(g)) all.push_back(std::move(s));
    for (auto& p : T::factoryPresetScenarios(hooks, 0, 1)) all.push_back(std::move(p));
    T::writeReferenceFingerprint(hooks, all);
}


// ---- block-null (B1): every block plan against 512 ----
BR_CASE("Null_default-bursts_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "default-bursts", {0, 3}))
BR_CASE("Null_default-bursts_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "default-bursts", {1, 3}))
BR_CASE("Null_default-bursts_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "default-bursts", {2, 3}))
BR_CASE("Null_default-sweep_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "default-sweep", {0, 3}))
BR_CASE("Null_default-sweep_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "default-sweep", {1, 3}))
BR_CASE("Null_default-sweep_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "default-sweep", {2, 3}))
BR_CASE("Null_default-noise_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "default-noise", {0, 3}))
BR_CASE("Null_default-noise_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "default-noise", {1, 3}))
BR_CASE("Null_default-noise_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "default-noise", {2, 3}))
BR_CASE("Null_automation_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "automation", {0, 3}))
BR_CASE("Null_automation_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "automation", {1, 3}))
BR_CASE("Null_automation_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "automation", {2, 3}))
BR_CASE("Null_transport_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "transport", {0, 3}))
BR_CASE("Null_transport_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "transport", {1, 3}))
BR_CASE("Null_transport_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "transport", {2, 3}))
BR_CASE("Null_band-count_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "band-count", {0, 3}))
BR_CASE("Null_band-count_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "band-count", {1, 3}))
BR_CASE("Null_band-count_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "band-count", {2, 3}))
BR_CASE("Null_os-1x_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "os-1x", {0, 3}))
BR_CASE("Null_os-1x_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "os-1x", {1, 3}))
BR_CASE("Null_os-1x_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "os-1x", {2, 3}))
BR_CASE("Null_os-8x_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "os-8x", {0, 3}))
BR_CASE("Null_os-8x_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "os-8x", {1, 3}))
BR_CASE("Null_os-8x_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "os-8x", {2, 3}))
BR_CASE("Null_os-switch_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "os-switch", {0, 3}))
BR_CASE("Null_os-switch_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "os-switch", {1, 3}))
BR_CASE("Null_os-switch_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "os-switch", {2, 3}))
BR_CASE("Null_morph_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "morph", {0, 3}))
BR_CASE("Null_morph_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "morph", {1, 3}))
BR_CASE("Null_morph_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "morph", {2, 3}))
BR_CASE("Null_drive-extremes_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "drive-extremes", {0, 3}))
BR_CASE("Null_drive-extremes_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "drive-extremes", {1, 3}))
BR_CASE("Null_drive-extremes_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "drive-extremes", {2, 3}))
BR_CASE("Null_sweep-lfo_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "sweep-lfo", {0, 3}))
BR_CASE("Null_sweep-lfo_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "sweep-lfo", {1, 3}))
BR_CASE("Null_sweep-lfo_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "sweep-lfo", {2, 3}))
BR_CASE("Null_sweep-env_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "sweep-env", {0, 3}))
BR_CASE("Null_sweep-env_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "sweep-env", {1, 3}))
BR_CASE("Null_sweep-env_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "sweep-env", {2, 3}))
BR_CASE("Null_mod-lfo_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "mod-lfo", {0, 3}))
BR_CASE("Null_mod-lfo_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "mod-lfo", {1, 3}))
BR_CASE("Null_mod-lfo_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "mod-lfo", {2, 3}))
BR_CASE("Null_mod-sources_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "mod-sources", {0, 3}))
BR_CASE("Null_mod-sources_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "mod-sources", {1, 3}))
BR_CASE("Null_mod-sources_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "mod-sources", {2, 3}))
BR_CASE("Null_mod-drive-tone_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "mod-drive-tone", {0, 3}))
BR_CASE("Null_mod-drive-tone_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "mod-drive-tone", {1, 3}))
BR_CASE("Null_mod-drive-tone_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "mod-drive-tone", {2, 3}))
BR_CASE("Null_mod-morph_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "mod-morph", {0, 3}))
BR_CASE("Null_mod-morph_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "mod-morph", {1, 3}))
BR_CASE("Null_mod-morph_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "mod-morph", {2, 3}))
BR_CASE("Null_morph-os_0", "", runKey(caseName, T::BlockRateCheck::BlockNull, "morph-os", {0, 3}))
BR_CASE("Null_morph-os_1", "", runKey(caseName, T::BlockRateCheck::BlockNull, "morph-os", {1, 3}))
BR_CASE("Null_morph-os_2", "", runKey(caseName, T::BlockRateCheck::BlockNull, "morph-os", {2, 3}))
BR_CASE("Null_os-2x-4x", "", run(caseName, T::BlockRateCheck::BlockNull, osBroad()))

// ---- contract (B4): every rate x block, zero-length blocks ----
BR_CASE("Contract_default-bursts_0", "", runKey(caseName, T::BlockRateCheck::Contract, "default-bursts", {0, 3}))
BR_CASE("Contract_default-bursts_1", "", runKey(caseName, T::BlockRateCheck::Contract, "default-bursts", {1, 3}))
BR_CASE("Contract_default-bursts_2", "", runKey(caseName, T::BlockRateCheck::Contract, "default-bursts", {2, 3}))
BR_CASE("Contract_default-sweep_0", "", runKey(caseName, T::BlockRateCheck::Contract, "default-sweep", {0, 3}))
BR_CASE("Contract_default-sweep_1", "", runKey(caseName, T::BlockRateCheck::Contract, "default-sweep", {1, 3}))
BR_CASE("Contract_default-sweep_2", "", runKey(caseName, T::BlockRateCheck::Contract, "default-sweep", {2, 3}))
BR_CASE("Contract_default-noise_0", "", runKey(caseName, T::BlockRateCheck::Contract, "default-noise", {0, 3}))
BR_CASE("Contract_default-noise_1", "", runKey(caseName, T::BlockRateCheck::Contract, "default-noise", {1, 3}))
BR_CASE("Contract_default-noise_2", "", runKey(caseName, T::BlockRateCheck::Contract, "default-noise", {2, 3}))
BR_CASE("Contract_automation_0", "", runKey(caseName, T::BlockRateCheck::Contract, "automation", {0, 3}))
BR_CASE("Contract_automation_1", "", runKey(caseName, T::BlockRateCheck::Contract, "automation", {1, 3}))
BR_CASE("Contract_automation_2", "", runKey(caseName, T::BlockRateCheck::Contract, "automation", {2, 3}))
BR_CASE("Contract_transport_0", "", runKey(caseName, T::BlockRateCheck::Contract, "transport", {0, 3}))
BR_CASE("Contract_transport_1", "", runKey(caseName, T::BlockRateCheck::Contract, "transport", {1, 3}))
BR_CASE("Contract_transport_2", "", runKey(caseName, T::BlockRateCheck::Contract, "transport", {2, 3}))
BR_CASE("Contract_band-count_0", "", runKey(caseName, T::BlockRateCheck::Contract, "band-count", {0, 3}))
BR_CASE("Contract_band-count_1", "", runKey(caseName, T::BlockRateCheck::Contract, "band-count", {1, 3}))
BR_CASE("Contract_band-count_2", "", runKey(caseName, T::BlockRateCheck::Contract, "band-count", {2, 3}))
BR_CASE("Contract_os-1x_0", "", runKey(caseName, T::BlockRateCheck::Contract, "os-1x", {0, 3}))
BR_CASE("Contract_os-1x_1", "", runKey(caseName, T::BlockRateCheck::Contract, "os-1x", {1, 3}))
BR_CASE("Contract_os-1x_2", "", runKey(caseName, T::BlockRateCheck::Contract, "os-1x", {2, 3}))
BR_CASE("Contract_os-8x_0", "", runKey(caseName, T::BlockRateCheck::Contract, "os-8x", {0, 3}))
BR_CASE("Contract_os-8x_1", "", runKey(caseName, T::BlockRateCheck::Contract, "os-8x", {1, 3}))
BR_CASE("Contract_os-8x_2", "", runKey(caseName, T::BlockRateCheck::Contract, "os-8x", {2, 3}))
BR_CASE("Contract_os-switch_0", "", runKey(caseName, T::BlockRateCheck::Contract, "os-switch", {0, 3}))
BR_CASE("Contract_os-switch_1", "", runKey(caseName, T::BlockRateCheck::Contract, "os-switch", {1, 3}))
BR_CASE("Contract_os-switch_2", "", runKey(caseName, T::BlockRateCheck::Contract, "os-switch", {2, 3}))
BR_CASE("Contract_morph_0", "", runKey(caseName, T::BlockRateCheck::Contract, "morph", {0, 3}))
BR_CASE("Contract_morph_1", "", runKey(caseName, T::BlockRateCheck::Contract, "morph", {1, 3}))
BR_CASE("Contract_morph_2", "", runKey(caseName, T::BlockRateCheck::Contract, "morph", {2, 3}))
BR_CASE("Contract_drive-extremes_0", "", runKey(caseName, T::BlockRateCheck::Contract, "drive-extremes", {0, 3}))
BR_CASE("Contract_drive-extremes_1", "", runKey(caseName, T::BlockRateCheck::Contract, "drive-extremes", {1, 3}))
BR_CASE("Contract_drive-extremes_2", "", runKey(caseName, T::BlockRateCheck::Contract, "drive-extremes", {2, 3}))
BR_CASE("Contract_sweep-lfo_0", "", runKey(caseName, T::BlockRateCheck::Contract, "sweep-lfo", {0, 3}))
BR_CASE("Contract_sweep-lfo_1", "", runKey(caseName, T::BlockRateCheck::Contract, "sweep-lfo", {1, 3}))
BR_CASE("Contract_sweep-lfo_2", "", runKey(caseName, T::BlockRateCheck::Contract, "sweep-lfo", {2, 3}))
BR_CASE("Contract_sweep-env_0", "", runKey(caseName, T::BlockRateCheck::Contract, "sweep-env", {0, 3}))
BR_CASE("Contract_sweep-env_1", "", runKey(caseName, T::BlockRateCheck::Contract, "sweep-env", {1, 3}))
BR_CASE("Contract_sweep-env_2", "", runKey(caseName, T::BlockRateCheck::Contract, "sweep-env", {2, 3}))
BR_CASE("Contract_mod-lfo_0", "", runKey(caseName, T::BlockRateCheck::Contract, "mod-lfo", {0, 3}))
BR_CASE("Contract_mod-lfo_1", "", runKey(caseName, T::BlockRateCheck::Contract, "mod-lfo", {1, 3}))
BR_CASE("Contract_mod-lfo_2", "", runKey(caseName, T::BlockRateCheck::Contract, "mod-lfo", {2, 3}))
BR_CASE("Contract_mod-sources_0", "", runKey(caseName, T::BlockRateCheck::Contract, "mod-sources", {0, 3}))
BR_CASE("Contract_mod-sources_1", "", runKey(caseName, T::BlockRateCheck::Contract, "mod-sources", {1, 3}))
BR_CASE("Contract_mod-sources_2", "", runKey(caseName, T::BlockRateCheck::Contract, "mod-sources", {2, 3}))
BR_CASE("Contract_mod-drive-tone_0", "", runKey(caseName, T::BlockRateCheck::Contract, "mod-drive-tone", {0, 3}))
BR_CASE("Contract_mod-drive-tone_1", "", runKey(caseName, T::BlockRateCheck::Contract, "mod-drive-tone", {1, 3}))
BR_CASE("Contract_mod-drive-tone_2", "", runKey(caseName, T::BlockRateCheck::Contract, "mod-drive-tone", {2, 3}))
BR_CASE("Contract_mod-morph_0", "", runKey(caseName, T::BlockRateCheck::Contract, "mod-morph", {0, 3}))
BR_CASE("Contract_mod-morph_1", "", runKey(caseName, T::BlockRateCheck::Contract, "mod-morph", {1, 3}))
BR_CASE("Contract_mod-morph_2", "", runKey(caseName, T::BlockRateCheck::Contract, "mod-morph", {2, 3}))
BR_CASE("Contract_morph-os_0", "", runKey(caseName, T::BlockRateCheck::Contract, "morph-os", {0, 3}))
BR_CASE("Contract_morph-os_1", "", runKey(caseName, T::BlockRateCheck::Contract, "morph-os", {1, 3}))
BR_CASE("Contract_morph-os_2", "", runKey(caseName, T::BlockRateCheck::Contract, "morph-os", {2, 3}))

// ---- live re-configuration and state ----
BR_CASE("Reconfigure_default-bursts", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "default-bursts"))
BR_CASE("Reconfigure_default-sweep", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "default-sweep"))
BR_CASE("Reconfigure_default-noise", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "default-noise"))
BR_CASE("Reconfigure_automation", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "automation"))
BR_CASE("Reconfigure_transport", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "transport"))
BR_CASE("Reconfigure_band-count", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "band-count"))
BR_CASE("Reconfigure_os-1x", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "os-1x"))
BR_CASE("Reconfigure_os-8x", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "os-8x"))
BR_CASE("Reconfigure_os-switch", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "os-switch"))
BR_CASE("Reconfigure_morph", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "morph"))
BR_CASE("Reconfigure_drive-extremes", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "drive-extremes"))
BR_CASE("Reconfigure_sweep-lfo", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "sweep-lfo"))
BR_CASE("Reconfigure_sweep-env", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "sweep-env"))
BR_CASE("Reconfigure_mod-lfo", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "mod-lfo"))
BR_CASE("Reconfigure_mod-sources", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "mod-sources"))
BR_CASE("Reconfigure_mod-drive-tone", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "mod-drive-tone"))
BR_CASE("Reconfigure_mod-morph", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "mod-morph"))
BR_CASE("Reconfigure_morph-os", "", runKey(caseName, T::BlockRateCheck::ReconfigureState, "morph-os"))
BR_CASE("State_os-2x-4x", "", run(caseName, T::BlockRateCheck::ReconfigureState, osBroad()))

// ---- rates (B2, B3): 48 and 192 kHz per push, 88.2, 96 and 176.4 kHz [long] ----
BR_CASE("Rate_default-bursts_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "default-bursts", {0, 5}))
BR_CASE("Rate_default-bursts_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "default-bursts", {1, 5}))
BR_CASE("Rate_default-bursts_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "default-bursts", {2, 5}))
BR_CASE("Rate_default-bursts_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "default-bursts", {3, 5}))
BR_CASE("Rate_default-bursts_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "default-bursts", {4, 5}))
BR_CASE("Rate_default-sweep_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "default-sweep", {0, 5}))
BR_CASE("Rate_default-sweep_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "default-sweep", {1, 5}))
BR_CASE("Rate_default-sweep_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "default-sweep", {2, 5}))
BR_CASE("Rate_default-sweep_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "default-sweep", {3, 5}))
BR_CASE("Rate_default-sweep_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "default-sweep", {4, 5}))
BR_CASE("Rate_default-noise_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "default-noise", {0, 5}))
BR_CASE("Rate_default-noise_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "default-noise", {1, 5}))
BR_CASE("Rate_default-noise_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "default-noise", {2, 5}))
BR_CASE("Rate_default-noise_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "default-noise", {3, 5}))
BR_CASE("Rate_default-noise_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "default-noise", {4, 5}))
BR_CASE("Rate_automation_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "automation", {0, 5}))
BR_CASE("Rate_automation_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "automation", {1, 5}))
BR_CASE("Rate_automation_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "automation", {2, 5}))
BR_CASE("Rate_automation_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "automation", {3, 5}))
BR_CASE("Rate_automation_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "automation", {4, 5}))
BR_CASE("Rate_transport_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "transport", {0, 5}))
BR_CASE("Rate_transport_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "transport", {1, 5}))
BR_CASE("Rate_transport_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "transport", {2, 5}))
BR_CASE("Rate_transport_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "transport", {3, 5}))
BR_CASE("Rate_transport_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "transport", {4, 5}))
BR_CASE("Rate_band-count_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "band-count", {0, 5}))
BR_CASE("Rate_band-count_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "band-count", {1, 5}))
BR_CASE("Rate_band-count_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "band-count", {2, 5}))
BR_CASE("Rate_band-count_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "band-count", {3, 5}))
BR_CASE("Rate_band-count_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "band-count", {4, 5}))
BR_CASE("Rate_os-1x_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "os-1x", {0, 5}))
BR_CASE("Rate_os-1x_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "os-1x", {1, 5}))
BR_CASE("Rate_os-1x_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "os-1x", {2, 5}))
BR_CASE("Rate_os-1x_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "os-1x", {3, 5}))
BR_CASE("Rate_os-1x_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "os-1x", {4, 5}))
BR_CASE("Rate_os-8x_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "os-8x", {0, 5}))
BR_CASE("Rate_os-8x_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "os-8x", {1, 5}))
BR_CASE("Rate_os-8x_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "os-8x", {2, 5}))
BR_CASE("Rate_os-8x_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "os-8x", {3, 5}))
BR_CASE("Rate_os-8x_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "os-8x", {4, 5}))
BR_CASE("Rate_os-switch_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "os-switch", {0, 5}))
BR_CASE("Rate_os-switch_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "os-switch", {1, 5}))
BR_CASE("Rate_os-switch_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "os-switch", {2, 5}))
BR_CASE("Rate_os-switch_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "os-switch", {3, 5}))
BR_CASE("Rate_os-switch_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "os-switch", {4, 5}))
BR_CASE("Rate_morph_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "morph", {0, 5}))
BR_CASE("Rate_morph_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "morph", {1, 5}))
BR_CASE("Rate_morph_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "morph", {2, 5}))
BR_CASE("Rate_morph_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "morph", {3, 5}))
BR_CASE("Rate_morph_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "morph", {4, 5}))
BR_CASE("Rate_drive-extremes_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "drive-extremes", {0, 5}))
BR_CASE("Rate_drive-extremes_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "drive-extremes", {1, 5}))
BR_CASE("Rate_drive-extremes_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "drive-extremes", {2, 5}))
BR_CASE("Rate_drive-extremes_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "drive-extremes", {3, 5}))
BR_CASE("Rate_drive-extremes_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "drive-extremes", {4, 5}))
BR_CASE("Rate_sweep-lfo_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "sweep-lfo", {0, 5}))
BR_CASE("Rate_sweep-lfo_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "sweep-lfo", {1, 5}))
BR_CASE("Rate_sweep-lfo_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "sweep-lfo", {2, 5}))
BR_CASE("Rate_sweep-lfo_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "sweep-lfo", {3, 5}))
BR_CASE("Rate_sweep-lfo_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "sweep-lfo", {4, 5}))
BR_CASE("Rate_sweep-env_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "sweep-env", {0, 5}))
BR_CASE("Rate_sweep-env_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "sweep-env", {1, 5}))
BR_CASE("Rate_sweep-env_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "sweep-env", {2, 5}))
BR_CASE("Rate_sweep-env_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "sweep-env", {3, 5}))
BR_CASE("Rate_sweep-env_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "sweep-env", {4, 5}))
BR_CASE("Rate_mod-lfo_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "mod-lfo", {0, 5}))
BR_CASE("Rate_mod-lfo_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "mod-lfo", {1, 5}))
BR_CASE("Rate_mod-lfo_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "mod-lfo", {2, 5}))
BR_CASE("Rate_mod-lfo_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "mod-lfo", {3, 5}))
BR_CASE("Rate_mod-lfo_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "mod-lfo", {4, 5}))
BR_CASE("Rate_mod-sources_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "mod-sources", {0, 5}))
BR_CASE("Rate_mod-sources_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "mod-sources", {1, 5}))
BR_CASE("Rate_mod-sources_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "mod-sources", {2, 5}))
BR_CASE("Rate_mod-sources_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "mod-sources", {3, 5}))
BR_CASE("Rate_mod-sources_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "mod-sources", {4, 5}))
BR_CASE("Rate_mod-drive-tone_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "mod-drive-tone", {0, 5}))
BR_CASE("Rate_mod-drive-tone_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "mod-drive-tone", {1, 5}))
BR_CASE("Rate_mod-drive-tone_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "mod-drive-tone", {2, 5}))
BR_CASE("Rate_mod-drive-tone_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "mod-drive-tone", {3, 5}))
BR_CASE("Rate_mod-drive-tone_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "mod-drive-tone", {4, 5}))
BR_CASE("Rate_mod-morph_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "mod-morph", {0, 5}))
BR_CASE("Rate_mod-morph_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "mod-morph", {1, 5}))
BR_CASE("Rate_mod-morph_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "mod-morph", {2, 5}))
BR_CASE("Rate_mod-morph_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "mod-morph", {3, 5}))
BR_CASE("Rate_mod-morph_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "mod-morph", {4, 5}))
BR_CASE("Rate_morph-os_48k", "", runKey(caseName, T::BlockRateCheck::Rate, "morph-os", {0, 5}))
BR_CASE("Rate_morph-os_88k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "morph-os", {1, 5}))
BR_CASE("Rate_morph-os_96k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "morph-os", {2, 5}))
BR_CASE("Rate_morph-os_176k", "[long]", runKey(caseName, T::BlockRateCheck::Rate, "morph-os", {3, 5}))
BR_CASE("Rate_morph-os_192k", "", runKey(caseName, T::BlockRateCheck::Rate, "morph-os", {4, 5}))
BR_CASE("Rate_os-2x-4x_48k", "", run(caseName, T::BlockRateCheck::Rate, osBroad(), {0, 3}))
BR_CASE("Rate_os-2x-4x_96k", "[long]", run(caseName, T::BlockRateCheck::Rate, osBroad(), {1, 3}))
BR_CASE("Rate_os-2x-4x_192k", "", run(caseName, T::BlockRateCheck::Rate, osBroad(), {2, 3}))

// ---- every distortion type (BROAD), [long] ----
BR_CASE("Types_Null_0", "[long]", runTypes(caseName, T::BlockRateCheck::BlockNull, 0))
BR_CASE("Types_Null_1", "[long]", runTypes(caseName, T::BlockRateCheck::BlockNull, 1))
BR_CASE("Types_Null_2", "[long]", runTypes(caseName, T::BlockRateCheck::BlockNull, 2))
BR_CASE("Types_Null_3", "[long]", runTypes(caseName, T::BlockRateCheck::BlockNull, 3))
BR_CASE("Types_Null_4", "[long]", runTypes(caseName, T::BlockRateCheck::BlockNull, 4))
BR_CASE("Types_Null_5", "[long]", runTypes(caseName, T::BlockRateCheck::BlockNull, 5))
BR_CASE("Types_Null_6", "[long]", runTypes(caseName, T::BlockRateCheck::BlockNull, 6))
BR_CASE("Types_Rate_0_48k", "[long]", runTypes(caseName, T::BlockRateCheck::Rate, 0, {0, 3}))
BR_CASE("Types_Rate_0_96k", "[long]", runTypes(caseName, T::BlockRateCheck::Rate, 0, {1, 3}))
BR_CASE("Types_Rate_0_192k", "[long]", runTypes(caseName, T::BlockRateCheck::Rate, 0, {2, 3}))
BR_CASE("Types_Rate_1_48k", "[long]", runTypes(caseName, T::BlockRateCheck::Rate, 1, {0, 3}))
BR_CASE("Types_Rate_1_96k", "[long]", runTypes(caseName, T::BlockRateCheck::Rate, 1, {1, 3}))
BR_CASE("Types_Rate_1_192k", "[long]", runTypes(caseName, T::BlockRateCheck::Rate, 1, {2, 3}))
BR_CASE("Types_Rate_2_48k", "[long]", runTypes(caseName, T::BlockRateCheck::Rate, 2, {0, 3}))
BR_CASE("Types_Rate_2_96k", "[long]", runTypes(caseName, T::BlockRateCheck::Rate, 2, {1, 3}))
BR_CASE("Types_Rate_2_192k", "[long]", runTypes(caseName, T::BlockRateCheck::Rate, 2, {2, 3}))
BR_CASE("Types_Rate_3_48k", "[long]", runTypes(caseName, T::BlockRateCheck::Rate, 3, {0, 3}))
BR_CASE("Types_Rate_3_96k", "[long]", runTypes(caseName, T::BlockRateCheck::Rate, 3, {1, 3}))
BR_CASE("Types_Rate_3_192k", "[long]", runTypes(caseName, T::BlockRateCheck::Rate, 3, {2, 3}))
BR_CASE("Types_Rate_4_48k", "[long]", runTypes(caseName, T::BlockRateCheck::Rate, 4, {0, 3}))
BR_CASE("Types_Rate_4_96k", "[long]", runTypes(caseName, T::BlockRateCheck::Rate, 4, {1, 3}))
BR_CASE("Types_Rate_4_192k", "[long]", runTypes(caseName, T::BlockRateCheck::Rate, 4, {2, 3}))
BR_CASE("Types_Rate_5_48k", "[long]", runTypes(caseName, T::BlockRateCheck::Rate, 5, {0, 3}))
BR_CASE("Types_Rate_5_96k", "[long]", runTypes(caseName, T::BlockRateCheck::Rate, 5, {1, 3}))
BR_CASE("Types_Rate_5_192k", "[long]", runTypes(caseName, T::BlockRateCheck::Rate, 5, {2, 3}))
BR_CASE("Types_Rate_6_48k", "[long]", runTypes(caseName, T::BlockRateCheck::Rate, 6, {0, 3}))
BR_CASE("Types_Rate_6_96k", "[long]", runTypes(caseName, T::BlockRateCheck::Rate, 6, {1, 3}))
BR_CASE("Types_Rate_6_192k", "[long]", runTypes(caseName, T::BlockRateCheck::Rate, 6, {2, 3}))
BR_CASE("Types_State", "[long]", runTypesAll(caseName, T::BlockRateCheck::ReconfigureState))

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
