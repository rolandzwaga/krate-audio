// ==============================================================================
// Innexus: physical-model pitch and envelope times across rates, attributed (T5.39, BR-190)
// ==============================================================================
// specs/block-rate-audit/tasks/T5.39.md. Every BR-190 row of plugins/innexus/tests/block_rate_baseline.txt is
// re-measured here at 44.1 kHz and at the row's rate, through the real Processor driven as the block-rate probe drives
// it (tests/test_helpers/block_rate_probe.h: the same Instance, timeline, 512-sample blocks and feature extraction,
// so a row's number here is the probe's number), on the injected analysis of block_rate_test.cpp.
//
// Each row is attributed to a stage, with numbers:
// - pitch: the frequency the voice SETS on its modal bank (getModeFrequency(0), the 220 Hz mode, read in the steady
//   part), the output pitch, and the same bank driven by the Impact exciter (an impulse-like burst through the voice's
//   own bank configuration). Bank when the set mode differs, bank resonance when the impact-driven bank differs, the
//   exciter when only the bowed voice differs; within 3 cents everywhere: the measurement.
// - release: the sample the processor applied the note-off at (from the voice's release gain and coefficient right
//   after the scheduled note-off), the voice release law's -20 dB time (releaseDecayCoeff), the ADSR's -20 dB time where
//   it drives the sound (the bow force, or an ADSR amount above 0), then variants of the scenario with one stage taken
//   out (modulators, ADSR, body / sympathetic, either path of the physical-model mix): the first variant that brings
//   the row inside the probe's bar names the stage it took out. Physical-model scenarios also render the Impact
//   exciter on the same resonator, which separates the resonator ring from the exciter.
// - decay: the variants, as for release.
// One "ATTRIBUTION <scenario> <metric> <rate>: <stage> | <numbers>" line per row. Assertions: B4 (process returns
// kResultOk, finite, not silent) and that every row of the table produced its line; the table is the record.
// ==============================================================================

#include "controller/controller.h"
#include "dsp/dual_stft_config.h"
#include "dsp/sample_analysis.h"
#include "parameters/state_ranges.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "state/component_state.h"
#include "test_helpers/block_rate_probe.h"

#include <krate/dsp/primitives/adsr_envelope.h>
#include <krate/dsp/primitives/biquad.h>
#include <krate/dsp/processors/bow_exciter.h>
#include <krate/dsp/processors/impact_exciter.h>
#include <krate/dsp/processors/modal_resonator_bank.h>
#include <krate/dsp/processors/harmonic_snapshot.h>
#include <krate/dsp/processors/harmonic_types.h>
#include <krate/dsp/processors/residual_types.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <memory>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

namespace I = Innexus;
namespace T = Krate::TestSupport;
namespace D = Krate::TestSupport::BlockRateProbeDetail;
using Hooks = T::BlockRateHooks<I::Controller, I::Processor>;

constexpr std::uint64_t kInstanceId = 0x426C6B5261746531ull;
constexpr int kAnalysisFrames = 400;
constexpr float kSourceF0 = 220.0f;
constexpr int kVoiceSlots = 8;          // Processor::kMaxVoices
constexpr Steinberg::int32 kBlock = 512;  // the probe's rate check renders 512-sample blocks
constexpr double kRefRate = 44100.0;

// ------------------------------------------------------------------------------
// The injected analysis and the states of block_rate_test.cpp (the rows were measured on them)
// ------------------------------------------------------------------------------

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

/// The analysis at a 44.1 kHz file rate (hop 512 samples of the file); ownership goes to the processor.
I::SampleAnalysis* makeAnalysis(bool withResidual) {
    const double hopSec = 512.0 / kRefRate;
    auto* analysis = new I::SampleAnalysis();
    analysis->sampleRate = static_cast<float>(kRefRate);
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

Hooks makeHooks(bool withResidual) {
    Hooks hooks;
    hooks.plugin = "innexus";
    hooks.prepareInstance = [withResidual](I::Processor& proc) { proc.testInjectAnalysis(makeAnalysis(withResidual)); };
    return hooks;
}

using StatePtr = std::shared_ptr<I::ComponentState>;
using Edit = std::function<void(I::ComponentState&)>;

std::string chunkOf(const I::ComponentState& s) {
    Steinberg::MemoryStream stream;
    REQUIRE(I::writeComponentState(s, kInstanceId, &stream) == Steinberg::kResultOk);
    return {stream.getData(), static_cast<std::size_t>(stream.getSize())};
}

StatePtr defaultsWith(const Edit& edit) {
    auto s = std::make_shared<I::ComponentState>();
    edit(*s);
    return s;
}

StatePtr presetState(const std::string& relative) {
    const std::filesystem::path path = std::filesystem::path(INNEXUS_RESOURCES_DIR "/presets") / relative;
    std::string chunk = T::ProcessAllocationDetail::componentChunkOf(path);
    INFO("preset " << path.string());
    REQUIRE_FALSE(chunk.empty());
    Steinberg::MemoryStream stream;
    Steinberg::int32 written = 0;
    stream.write(chunk.data(), static_cast<Steinberg::int32>(chunk.size()), &written);
    stream.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    auto s = std::make_shared<I::ComponentState>();
    REQUIRE(I::readComponentState(&stream, *s) == Steinberg::kResultOk);
    return s;
}

double modRateNorm(double hz) { return I::kModRateHzRange.toNorm(static_cast<float>(hz)); }

void occupySlots(I::ComponentState& s) {
    const double tilts[] = {0.5, 1.0, 1.8, 2.6};
    for (std::size_t k = 0; k < 4; ++k) {
        s.memorySlots[k].snapshot =
            Krate::DSP::captureSnapshot(makeFrame(kSourceF0, 24, 0.0, tilts[k], 0.0), makeResidualFrame(1));
        s.memorySlots[k].occupied = true;
    }
}

Edit physicalModel(int exciter, int resonator, bool oversampleBow = false) {
    return [=](I::ComponentState& c) {
        c.physModelMix = 1.0f;
        c.exciterType = static_cast<float>(exciter) / 2.0f;
        c.resonanceType = static_cast<float>(resonator);
        c.resonanceDecay = 0.8f;
        c.bowOversampling = oversampleBow ? 1.0f : 0.0f;
    };
}

// ------------------------------------------------------------------------------
// The table: one group per scenario, its rows, the variants that take one stage out
// ------------------------------------------------------------------------------

enum class Metric : std::uint8_t { Pitch, Release, Decay };

struct Row {
    Metric metric = Metric::Release;
    double rate = 48000.0;
};

struct Variant {
    std::string removes;  // the stage the edit takes out of the sound
    Edit edit;
};

struct Group {
    std::string key;
    bool residualSource = true;
    StatePtr state;
    T::ProbeScenario play;           // notes, transport and flags; the state chunk is set per variant
    std::vector<Row> rows;
    std::vector<Variant> variants;   // tried in order after the scenario as it is
    Edit companion;                  // physical model: the Impact exciter on the same resonator (empty: none)
    std::string remaining;           // the stage named when nothing else explains the row
};

T::ProbeScenario physicalModelPlay() {
    T::ProbeScenario s;
    s.lasting(2.5).note(0.05, 57, 0.9f, 1.0).note(1.3, 52, 0.6f, 0.6).pitchedAt(0.0);
    return s;
}

T::ProbeScenario presetPlay() {
    T::ProbeScenario s;
    s.lasting(2.5).note(0.05, 48, 0.8f, 0.7).note(0.5, 55, 0.7f, 0.8).note(1.0, 60, 0.75f, 0.6);
    return s;
}

Variant modsOff() {
    return {.removes = "modulators + evolution", .edit = [](I::ComponentState& c) {
                c.mod1Enable = 0.0f;
                c.mod2Enable = 0.0f;
                c.evolutionEnable = 0.0f;
            }};
}

/// The variants a preset's own settings allow, in the order they are tried.
std::vector<Variant> presetVariants(const I::ComponentState& c) {
    std::vector<Variant> v;
    if (c.mod1Enable > 0.5f || c.mod2Enable > 0.5f || c.evolutionEnable > 0.5f) v.push_back(modsOff());
    if (c.adsrAmount > 0.0f)
        v.push_back({.removes = "ADSR gain (adsrAmount)", .edit = [](I::ComponentState& s) { s.adsrAmount = 0.0f; }});
    if (c.bodyMix > 0.0f || c.sympatheticAmount > 0.0f) {
        v.push_back({.removes = "body + sympathetic resonance", .edit = [](I::ComponentState& s) {
                         s.bodyMix = 0.0f;
                         s.sympatheticAmount = 0.0f;
                     }});
    }
    if (c.physModelMix > 0.0f) {
        const char* exciters[] = {"Residual", "Impact", "Bow"};
        const std::string label = std::string("physical model (") +
                                  exciters[std::clamp(static_cast<int>(std::lround(c.exciterType * 2.0f)), 0, 2)] +
                                  " exciter, " + (c.resonanceType > 0.5f ? "WaveguideString" : "ModalResonatorBank") +
                                  "; mix 0)";
        v.push_back({.removes = label, .edit = [](I::ComponentState& s) { s.physModelMix = 0.0f; }});
    }
    if (c.physModelMix < 1.0f) {
        v.push_back(
            {.removes = "harmonic + residual path (mix 1)", .edit = [](I::ComponentState& s) { s.physModelMix = 1.0f; }});
    }
    return v;
}

Group makeGroup(std::string key, bool residualSource, StatePtr state, T::ProbeScenario play, std::vector<Row> rows,
                std::vector<Variant> variants, Edit companion, std::string remaining) {
    Group g;
    g.key = std::move(key);
    g.residualSource = residualSource;
    g.state = std::move(state);
    g.play = std::move(play);
    g.rows = std::move(rows);
    g.variants = std::move(variants);
    g.companion = std::move(companion);
    g.remaining = std::move(remaining);
    return g;
}

std::vector<Group> attributionTable() {
    std::vector<Group> g;
    const auto rows = [](Metric m, std::initializer_list<double> rates) {
        std::vector<Row> out;
        for (double r : rates) out.push_back({.metric = m, .rate = r});
        return out;
    };
    {
        Group pm = makeGroup("pm-bow-modal", true, defaultsWith(physicalModel(2, 0)), physicalModelPlay(), {}, {},
                 physicalModel(1, 0), "BowExciter driving the modal bank (the bowed coupling: friction and bow force)");
        pm.rows = rows(Metric::Pitch, {48000.0, 88200.0, 96000.0, 176400.0, 192000.0});
        const auto rel = rows(Metric::Release, {48000.0, 88200.0, 96000.0, 176400.0, 192000.0});
        pm.rows.insert(pm.rows.end(), rel.begin(), rel.end());
        g.push_back(std::move(pm));
    }
    g.push_back(makeGroup("pm-bow-waveguide", true, defaultsWith(physicalModel(2, 1)), physicalModelPlay(),
                 rows(Metric::Release, {48000.0, 96000.0, 192000.0}), {}, physicalModel(1, 1),
                 "BowExciter driving the waveguide (the bowed coupling: friction and bow force)"));
    g.push_back(makeGroup("pm-bow-oversampled", true, defaultsWith(physicalModel(2, 1, true)), physicalModelPlay(),
                 rows(Metric::Release, {48000.0, 96000.0, 192000.0}), {}, physicalModel(1, 1),
                 "BowExciter (oversampled) driving the waveguide (the bowed coupling: friction and bow force)"));
    g.push_back(makeGroup("pm-residual-modal", true, defaultsWith(physicalModel(0, 0)), physicalModelPlay(),
                 rows(Metric::Release, {176400.0, 192000.0}), {}, physicalModel(1, 0),
                 "residual exciter (ResidualSynthesizer) driving the modal bank"));
    {
        T::ProbeScenario s;
        s.lasting(3.0).note(0.05, 57, 0.8f, 2.6).ramp(1.5, 2.0, I::kMod1RateId, modRateNorm(3.0), modRateNorm(6.0));
        g.push_back(makeGroup("mod-free", false, defaultsWith([](I::ComponentState& c) {
                         c.mod1Enable = 1.0f;
                         c.mod1Waveform = 0.0f;
                         c.mod1RateSync = 0.0f;
                         c.mod1Rate = static_cast<float>(modRateNorm(3.0));
                         c.mod1Depth = 1.0f;
                         c.mod1Target = 0.0f;
                         c.mod2Enable = 1.0f;
                         c.mod2Waveform = 0.25f;
                         c.mod2RateSync = 0.0f;
                         c.mod2Rate = static_cast<float>(modRateNorm(0.7));
                         c.mod2Depth = 0.5f;
                         c.mod2RangeStart = I::PartialRange::toNorm(2);
                         c.mod2RangeEnd = I::PartialRange::toNorm(16);
                         c.mod2Target = 0.5f;
                     }),
                     s, rows(Metric::Release, {48000.0, 96000.0}), {modsOff()}, {}, "harmonic voice under the release law"));
    }
    {
        T::ProbeScenario s;
        s.lasting(2.5).note(0.05, 57, 0.8f, 0.6).note(1.3007, 60, 0.8f, 0.8);
        g.push_back(makeGroup("silence-mods", false, defaultsWith([](I::ComponentState& c) {
                         c.releaseTimeMs = 20.0f;
                         c.mod1Enable = 1.0f;
                         c.mod1Waveform = 0.0f;
                         c.mod1RateSync = 0.0f;
                         c.mod1Rate = static_cast<float>(modRateNorm(2.0));
                         c.mod1Depth = 1.0f;
                         c.mod1Target = 0.0f;
                         c.mod2Enable = 1.0f;
                         c.mod2Waveform = 0.25f;
                         c.mod2RateSync = 0.0f;
                         c.mod2Rate = static_cast<float>(modRateNorm(0.7));
                         c.mod2Depth = 0.5f;
                         c.mod2RangeStart = I::PartialRange::toNorm(2);
                         c.mod2RangeEnd = I::PartialRange::toNorm(16);
                         c.mod2Target = 0.5f;
                         occupySlots(c);
                         c.evolutionEnable = 1.0f;
                         c.evolutionSpeed = I::kEvolutionSpeedHzRange.toNorm(0.5f);
                         c.evolutionDepth = 1.0f;
                         c.evolutionMode = 0.0f;
                     }),
                     s, rows(Metric::Release, {48000.0}), {modsOff()}, {}, "harmonic voice under the release law"));
    }
    {
        T::ProbeScenario s;
        s.lasting(4.0).note(0.05, 57, 0.8f, 3.6).startTempo(120.0).tempo(2.0003, 90.0).stop(3.0001).play(3.2507);
        g.push_back(makeGroup("transport", false, defaultsWith([](I::ComponentState& c) {
                         c.mod2Enable = 1.0f;
                         c.mod2Depth = 1.0f;
                         c.mod2RateSync = 1.0f;
                         c.mod2NoteValue = 0.5f;
                     }),
                     s, rows(Metric::Release, {48000.0, 96000.0}), {modsOff()}, {}, "harmonic voice under the release law"));
    }
    const auto preset = [&](const std::string& key, const std::string& file, Metric m, std::initializer_list<double> rates) {
        StatePtr st = presetState(file);
        std::vector<Variant> variants = presetVariants(*st);
        g.push_back(makeGroup(key, true, st, presetPlay(), rows(m, rates), std::move(variants), {},
                     "the preset's voice as a whole (no single stage clears it)"));
    };
    preset("preset:Keys/Glass_Bells", "Keys/Glass_Bells.vstpreset", Metric::Decay, {48000.0});
    preset("preset:Found Sound/Chaos_Machine", "Found Sound/Chaos_Machine.vstpreset", Metric::Release, {48000.0, 192000.0});
    preset("preset:Strings/Plucked_Guitar", "Strings/Plucked_Guitar.vstpreset", Metric::Decay, {96000.0, 192000.0});
    return g;
}

// ------------------------------------------------------------------------------
// Rendering (the probe's Instance, timeline and 512-sample plan)
// ------------------------------------------------------------------------------

struct Prepared {
    T::ProbeScenario sc;
    D::ParamInfo info;
};

Prepared prepare(const Group& g, const Edit& edit) {
    I::ComponentState s = *g.state;
    if (edit) edit(s);
    Prepared p{.sc = g.play, .info = {}};
    p.sc.named(g.key).state(chunkOf(s));
    p.info = D::resolveParamInfo<I::Controller>(p.sc.stateChunk);
    return p;
}

D::Render renderOnce(const Hooks& hooks, const Prepared& p, double sr, std::int64_t maxSamples,
                     const std::function<void(const I::Processor&)>& inspect = {}) {
    const D::Timeline tl = D::buildTimeline(p.sc, sr, D::MidiMap{}, p.info);
    D::Instance<I::Controller, I::Processor> inst(hooks);
    REQUIRE(inst.loadState(p.sc.stateChunk));
    REQUIRE(inst.configure(sr, kBlock));
    D::Render r = inst.play(tl, p.sc, D::fixedPlan(kBlock), maxSamples);
    if (inspect) inspect(inst.processor());
    return r;
}

/// A full render, checked against B4, and its probe features.
D::Features fullRender(const Hooks& hooks, const Prepared& p, double sr, const std::string& what) {
    const D::Render r = renderOnce(hooks, p, sr, -1);
    INFO(what << " at " << D::rateLabel(sr));
    CHECK(r.processErrors == 0);
    CHECK(r.nonFinite == 0u);
    CHECK(r.peak() > 1e-4);
    return D::extractFeatures(r, p.sc);
}

int releasingVoices(const I::Processor& proc) {
    int n = 0;
    for (int v = 0; v < kVoiceSlots; ++v) {
        const auto& voice = proc.getVoiceForTest(v);
        if (voice.active && (voice.inRelease || voice.inAdsrRelease)) ++n;
    }
    return n;
}

struct ReleaseSnap {
    std::int64_t scheduled = -1;
    std::int64_t applied = -1;  // -1: not seen
    double law20Ms = -1.0;      // the voice release law (releaseDecayCoeff): -20 dB time
    double adsr20Ms = -1.0;     // the ADSR from the note-off on: -20 dB time (-1: it does not drive the sound)
};

/// The note-off of the last note as the processor applied it: renders that stop right before and right after it.
ReleaseSnap releaseSnap(const Hooks& hooks, const Prepared& p, double sr, bool adsrDrives) {
    ReleaseSnap s;
    s.scheduled = D::toSamples(D::playingEnd(p.sc), sr);
    int before = 0;
    (void)renderOnce(hooks, p, sr, s.scheduled, [&](const I::Processor& proc) { before = releasingVoices(proc); });
    (void)renderOnce(hooks, p, sr, s.scheduled + 1, [&](const I::Processor& proc) {
        const I::InnexusVoice* best = nullptr;
        for (int v = 0; v < kVoiceSlots; ++v) {
            const auto& voice = proc.getVoiceForTest(v);
            if (voice.active && voice.inRelease && (best == nullptr || voice.releaseGain > best->releaseGain)) best = &voice;
        }
        if (best != nullptr && best->releaseDecayCoeff > 0.0f && best->releaseDecayCoeff < 1.0f) {
            const double lc = std::log(static_cast<double>(best->releaseDecayCoeff));
            const std::int64_t k = std::llround(std::log(static_cast<double>(best->releaseGain)) / lc);
            s.applied = s.scheduled + 1 - k;
            s.law20Ms = 1000.0 * std::log(0.1) / lc / sr;
        } else if (releasingVoices(proc) > before) {
            s.applied = s.scheduled;
        }
        const I::InnexusVoice* src = best;
        for (int v = 0; v < kVoiceSlots && src == nullptr; ++v) {
            const auto& voice = proc.getVoiceForTest(v);
            if (voice.active && voice.inAdsrRelease) src = &voice;
        }
        if (adsrDrives && src != nullptr) {
            Krate::DSP::ADSREnvelope env = src->adsr;
            const double start = env.getOutput();
            if (start > 1e-6) {
                const auto limit = static_cast<std::int64_t>(10.0 * sr);
                for (std::int64_t n = 1; n <= limit; ++n) {
                    if (env.process() <= 0.1 * start) {
                        s.adsr20Ms = 1000.0 * static_cast<double>(n) / sr;
                        break;
                    }
                }
            }
        }
    });
    return s;
}

struct PitchSnap {
    double setHz = 0.0;   // getModeFrequency(0): the frequency the voice set on its bank
    double liveHz = 0.0;  // getLiveModeFrequency(0): the frequency the mode runs at
};

PitchSnap pitchSnap(const Hooks& hooks, const Prepared& p, double sr) {
    PitchSnap s;
    (void)renderOnce(hooks, p, sr, std::llround(0.6 * sr), [&](const I::Processor& proc) {
        for (int v = 0; v < kVoiceSlots; ++v) {
            const auto& voice = proc.getVoiceForTest(v);
            if (!voice.active || voice.inRelease || voice.inAdsrRelease) continue;
            s.setHz = voice.modalResonator.getModeFrequency(0);
            s.liveHz = voice.modalResonator.getLiveModeFrequency(0);
            break;
        }
    });
    return s;
}

// ------------------------------------------------------------------------------
// Attribution
// ------------------------------------------------------------------------------

double cents(double a, double b) { return a > 0.0 && b > 0.0 ? 1200.0 * std::log2(a / b) : 0.0; }
double timeBar(double ref) { return std::max(0.02 * ref, 1.0); }  // the probe's bar for a time row
bool timeWithin(double here, double ref) { return here >= 0.0 && ref >= 0.0 && std::fabs(here - ref) <= timeBar(ref); }
bool lawSame(double here, double ref) { return here >= 0.0 && ref >= 0.0 && std::fabs(here - ref) <= 0.02 * ref; }

double metricOf(const D::Features& f, Metric m) {
    switch (m) {
        case Metric::Pitch: return f.pitchHz.empty() ? 0.0 : f.pitchHz.front();
        case Metric::Release: return f.releaseMs;
        case Metric::Decay: return f.decayMs;
    }
    return 0.0;
}

const char* metricName(Metric m) {
    switch (m) {
        case Metric::Pitch: return "pitch_cents[0]";
        case Metric::Release: return "release_ms";
        case Metric::Decay: return "decay_ms";
    }
    return "";
}

/// The pitch stage (cents against the reference): the set mode, then the Impact-driven bank, then the voice's exciter.
std::string pitchStage(double dSet, double dImp, double dOut, const std::string& exciter, const char* within) {
    if (std::fabs(dSet) > 3.0) return "ModalResonatorBank (set mode frequency)";
    if (std::fabs(dImp) > 3.0) return "ModalResonatorBank (resonance)";
    if (std::fabs(dOut) > 3.0) return exciter;
    return within;
}

std::string ms(double v) { return v >= 0.0 ? D::fmt(v, 5) + " ms" : std::string("n/a"); }

/// One group: every variant at every rate the rows need, then one line per row.
void attribute(const Group& g, std::vector<std::string>& lines) {
    const Hooks hooks = makeHooks(g.residualSource);
    std::vector<double> rates{kRefRate};
    for (const Row& r : g.rows)
        if (std::find(rates.begin(), rates.end(), r.rate) == rates.end()) rates.push_back(r.rate);
    const auto rateIndex = [&rates](double sr) {
        return static_cast<std::size_t>(std::find(rates.begin(), rates.end(), sr) - rates.begin());
    };
    const bool wantsRelease = std::any_of(g.rows.begin(), g.rows.end(), [](const Row& r) { return r.metric == Metric::Release; });
    const bool wantsPitch = std::any_of(g.rows.begin(), g.rows.end(), [](const Row& r) { return r.metric == Metric::Pitch; });
    const bool adsrDrives = (g.state->physModelMix > 0.0f && g.state->exciterType > 0.75f) || g.state->adsrAmount > 0.0f;

    // The scenario as it is, then each variant; [variant][rate].
    std::vector<std::vector<D::Features>> feats;
    const Prepared asIs = prepare(g, {});
    feats.emplace_back();
    for (double sr : rates) feats.back().push_back(fullRender(hooks, asIs, sr, g.key));
    for (const Variant& v : g.variants) {
        const Prepared p = prepare(g, v.edit);
        feats.emplace_back();
        for (double sr : rates) feats.back().push_back(fullRender(hooks, p, sr, g.key + " without " + v.removes));
    }
    std::vector<D::Features> comp;
    if (g.companion) {
        const Prepared p = prepare(g, g.companion);
        for (double sr : rates) comp.push_back(fullRender(hooks, p, sr, g.key + " with the Impact exciter"));
    }
    std::vector<ReleaseSnap> rel;
    if (wantsRelease)
        for (double sr : rates) rel.push_back(releaseSnap(hooks, asIs, sr, adsrDrives));
    std::vector<PitchSnap> pit;
    if (wantsPitch)
        for (double sr : rates) pit.push_back(pitchSnap(hooks, asIs, sr));

    const auto emit = [&lines](const std::string& line) {
        std::printf("%s\n", line.c_str());
        std::fflush(stdout);
        lines.push_back(line);
    };

    if (wantsPitch) {  // B3: the 44.1 kHz pitch against the 220 Hz definition
        const double out = metricOf(feats[0][0], Metric::Pitch);
        const double imp = comp.empty() ? 0.0 : metricOf(comp[0], Metric::Pitch);
        const std::string stage = pitchStage(cents(pit[0].setHz, kSourceF0), cents(imp, kSourceF0), cents(out, kSourceF0),
                                             g.remaining, "within 3 cents (measurement)");
        emit("ATTRIBUTION " + g.key + " pitch_vs_definition 44.1k: " + stage + " | out " + D::fmt(out, 7) + " Hz = " +
             D::fmt(cents(out, kSourceF0), 4) + " cents off 220 Hz | mode set " + D::fmt(pit[0].setHz, 7) + " Hz, live " +
             D::fmt(pit[0].liveHz, 7) + " Hz | Impact exciter on the same bank " + D::fmt(imp, 7) + " Hz = " +
             D::fmt(cents(imp, kSourceF0), 4) + " cents");
    }

    for (const Row& row : g.rows) {
        const std::size_t i = rateIndex(row.rate);
        const std::string head = "ATTRIBUTION " + g.key + " " + metricName(row.metric) + " " + D::rateLabel(row.rate) + ": ";
        if (row.metric == Metric::Pitch) {
            const double out = metricOf(feats[0][i], Metric::Pitch);
            const double out0 = metricOf(feats[0][0], Metric::Pitch);
            const double imp = comp.empty() ? 0.0 : metricOf(comp[i], Metric::Pitch);
            const double imp0 = comp.empty() ? 0.0 : metricOf(comp[0], Metric::Pitch);
            const double dSet = cents(pit[i].setHz, pit[0].setHz);
            const double dImp = cents(imp, imp0);
            const double dOut = cents(out, out0);
            const std::string stage =
                pitchStage(dSet, dImp, dOut, g.remaining, "within 3 cents (measurement; row passes or is suspicious)");
            emit(head + stage + " | out " + D::fmt(out, 7) + " Hz vs " + D::fmt(out0, 7) + " Hz at 44.1k = " + D::fmt(dOut, 4) +
                 " cents (bar 3) | mode set " + D::fmt(pit[i].setHz, 7) + " vs " + D::fmt(pit[0].setHz, 7) + " Hz = " +
                 D::fmt(dSet, 4) + " cents, live " + D::fmt(pit[i].liveHz, 7) + " Hz | Impact exciter on the same bank " +
                 D::fmt(imp, 7) + " vs " + D::fmt(imp0, 7) + " Hz = " + D::fmt(dImp, 4) + " cents");
            continue;
        }
        const double out = metricOf(feats[0][i], row.metric);
        const double out0 = metricOf(feats[0][0], row.metric);
        std::string numbers = " | out " + ms(out) + " vs " + ms(out0) + " at 44.1k (bar " + D::fmt(timeBar(out0), 4) + " ms)";
        std::string stage;
        if (row.metric == Metric::Release) {
            const ReleaseSnap& r = rel[i];
            const ReleaseSnap& r0 = rel[0];
            // The release start in time, against 44.1 kHz's (a mono voice releases at an earlier note's note-off).
            const double at = r.applied >= 0 ? static_cast<double>(r.applied) / row.rate : -1.0;
            const double at0 = r0.applied >= 0 ? static_cast<double>(r0.applied) / kRefRate : -1.0;
            numbers += " | last note-off scheduled at sample " + std::to_string(r.scheduled) + ", release started at " +
                       (r.applied >= 0 ? std::to_string(r.applied) + " = " + D::fmt(1000.0 * at, 7) + " ms vs " +
                                             D::fmt(1000.0 * at0, 7) + " ms at 44.1k"
                                       : std::string("n/a")) +
                       " | release law -20 dB " + ms(r.law20Ms) + " vs " + ms(r0.law20Ms) + " | ADSR -20 dB " +
                       ms(r.adsr20Ms) + " vs " + ms(r0.adsr20Ms);
            if (at >= 0.0 && at0 >= 0.0 && std::fabs(at - at0) > 1.0 / row.rate)
                stage = "note-off sample offset (BR-185, T3.32)";
            else if (r.law20Ms >= 0.0 && !lawSame(r.law20Ms, r0.law20Ms)) stage = "Processor::updateReleaseDecayCoeff";
            else if (r.adsr20Ms >= 0.0 && !lawSame(r.adsr20Ms, r0.adsr20Ms)) stage = "ADSREnvelope (release from the note-off)";
        }
        for (std::size_t v = 0; v < g.variants.size(); ++v) {
            const double a = metricOf(feats[v + 1][i], row.metric);
            const double a0 = metricOf(feats[v + 1][0], row.metric);
            numbers += " | without " + g.variants[v].removes + ": " + ms(a) + " vs " + ms(a0);
            if (stage.empty() && timeWithin(a, a0)) stage = g.variants[v].removes;
        }
        if (!comp.empty()) {
            const double a = metricOf(comp[i], row.metric);
            const double a0 = metricOf(comp[0], row.metric);
            numbers += " | Impact exciter on the same resonator: " + ms(a) + " vs " + ms(a0);
            if (stage.empty() && !timeWithin(a, a0)) stage = "the resonator ring (it differs under the Impact exciter too)";
        }
        if (stage.empty()) stage = g.remaining;
        if (timeWithin(out, out0)) {
            stage.insert(0, "within the bar now (");
            stage += ")";
        }
        std::string line = head;
        line += stage;
        line += numbers;
        emit(line);
    }
}

/// T9.4: the mod-free scenario's amplitude-LFO phase at the note-off, read off the probe's envelope trace: a sinusoid
/// at the LFO rate the ramp ends on (6 Hz), with an offset and a linear trend, least-squares fitted over the 0.5 s
/// before the note-off; the phase is the time (ms) from the last level crest to the note-off.
double modFreePhaseMsAtNoteOff(const Hooks& hooks, const Prepared& p, double sr, double lfoHz) {
    const D::Render r = renderOnce(hooks, p, sr, -1);
    const std::vector<double> tr =
        D::envelopeTrace(r, std::min<std::size_t>(r.latency, r.length()), D::envelopeWindowSeconds(p.sc, true));
    const double tOff = D::playingEnd(p.sc);
    const double w = 2.0 * std::numbers::pi * lfoHz;
    // Normal equations of [cos, sin, 1, t] (t re the note-off).
    double a[4][5] = {};
    const auto k0 = static_cast<std::size_t>((tOff - 0.5) * D::kTraceRate);
    const auto k1 = std::min(tr.size(), static_cast<std::size_t>(tOff * D::kTraceRate));
    for (std::size_t k = k0; k < k1; ++k) {
        const double t = static_cast<double>(k) / D::kTraceRate - tOff;
        const double basis[4] = {std::cos(w * t), std::sin(w * t), 1.0, t};
        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 4; ++j) a[i][j] += basis[i] * basis[j];
            a[i][4] += basis[i] * tr[k];
        }
    }
    for (int c = 0; c < 4; ++c) {  // Gauss-Jordan (the matrix is well conditioned over 3 LFO periods)
        for (int i = 0; i < 4; ++i) {
            if (i == c) continue;
            const double m = a[i][c] / a[c][c];
            for (int j = c; j < 5; ++j) a[i][j] -= m * a[c][j];
        }
    }
    const double cosCoef = a[0][4] / a[0][0];
    const double sinCoef = a[1][4] / a[1][1];
    const double periodMs = 1000.0 / lfoHz;
    // Crest at t = atan2(sin, cos) / w (mod the period); the last one at or before the note-off.
    const double crestMs = 1000.0 * std::atan2(sinCoef, cosCoef) / w;
    return std::fmod(std::fmod(-crestMs, periodMs) + periodMs, periodMs);
}

}  // namespace

TEST_CASE("Innexus_PhysicalModelRateAttribution", "[innexus][sample_rate][attribution]") {
    const std::vector<Group> table = attributionTable();
    std::size_t expected = 0;
    for (const Group& g : table) {
        expected += g.rows.size();
        if (std::any_of(g.rows.begin(), g.rows.end(), [](const Row& r) { return r.metric == Metric::Pitch; })) ++expected;
    }
    std::vector<std::string> lines;
    for (const Group& g : table) attribute(g, lines);
    INFO("one ATTRIBUTION line per row of the table");
    REQUIRE(lines.size() == expected);
    SECTION("mod-free: the amplitude LFO's phase at the note-off per rate (T9.4)") {
        const auto it = std::find_if(table.begin(), table.end(), [](const Group& g) { return g.key == "mod-free"; });
        REQUIRE(it != table.end());
        const Hooks hooks = makeHooks(it->residualSource);
        const Prepared asIs = prepare(*it, {});
        constexpr double kLfoHz = 6.0;  // Mod 1 at the end of its 3 -> 6 Hz ramp
        const double periodMs = 1000.0 / kLfoHz;
        const double ref = modFreePhaseMsAtNoteOff(hooks, asIs, kRefRate, kLfoHz);
        for (double sr : {kRefRate, 48000.0, 96000.0}) {
            const double ph = sr == kRefRate ? ref : modFreePhaseMsAtNoteOff(hooks, asIs, sr, kLfoHz);
            const double d = std::remainder(ph - ref, periodMs);
            std::printf("LFO-PHASE mod-free %s: %s ms after the last level crest at the note-off (period %s ms), %s ms "
                        "against 44.1k\n",
                        D::rateLabel(sr).c_str(), D::fmt(ph, 5).c_str(), D::fmt(periodMs, 5).c_str(),
                        D::fmt(d, 4).c_str());
            std::fflush(stdout);
        }
    }
}

// ==============================================================================
// T9.27 (RULE-1210-OPEN-INNEXUS-EXCITER-INTO-MODAL): the Impact and Bow exciters into the modal bank, top band
// ==============================================================================
// specs/block-rate-audit/tasks/T9.27.md. pm-impact-modal and pm-bow-modal at 44.1 / 96 / 192 kHz: the probe's top band
// (12.47 to 16 kHz) of the full render, then the voice's exciter-into-modal chain alone (InnexusVoice::prepare,
// Processor::handleNoteOn and the Impact / Bow branch of Processor::render, on the injected 220 Hz frame) in four
// variants: as the voice runs it; the drive into the bank scaled by 44100 / fs as the Residual exciter's is; the
// exciter output low-passed at 20 kHz (4th-order Butterworth); the bank without its modes at or above 22.05 kHz. One
// "TOPBAND <scenario> <what> <rate>: ..." line per measurement. Assertion: pm-impact-modal's full-render top band at
// 96 and 192 kHz within 1.5 dB of 44.1 kHz's (the probe's band bar).
namespace {

constexpr std::size_t kTopBand = static_cast<std::size_t>(D::kNumBands - 1);  // from 12.47 kHz
constexpr double kChainSeconds = 0.9;

enum class ChainVariant : std::uint8_t { AsIs, DriveScaled, ExciterLowpassed, HighModesRemoved };

const char* chainVariantName(ChainVariant v) {
    switch (v) {
        case ChainVariant::AsIs: return "chain as the voice runs it";
        case ChainVariant::DriveScaled: return "chain, drive x 44100/fs";
        case ChainVariant::ExciterLowpassed: return "chain, exciter low-passed at 20 kHz";
        case ChainVariant::HighModesRemoved: return "chain, modes >= 22.05 kHz removed";
    }
    return "";
}

struct ChainResult {
    std::vector<double> bandsDb;
    int modesRemoved = 0;
    float highestModeHz = 0.0f;
};

/// The exciter (1 Impact, 2 Bow) into the modal bank, configured as the voice configures them for the physical-model
/// state of the scenario, kChainSeconds from the note-on (velocity 0.9, note 57 = the frame's 220 Hz).
ChainResult renderChain(int exciter, double sr, ChainVariant variant) {
    I::ComponentState c;
    physicalModel(exciter, 0)(c);
    const Krate::DSP::HarmonicFrame frame = makeFrame(kSourceF0, 24, 0.0, 1.0, 0.35);
    ChainResult res;
    std::array<float, Krate::DSP::kMaxPartials> freqs{};
    std::array<float, Krate::DSP::kMaxPartials> amps{};
    int n = 0;
    for (int k = 0; k < frame.numPartials; ++k) {
        const auto& p = frame.partials[static_cast<std::size_t>(k)];
        if (variant == ChainVariant::HighModesRemoved && p.frequency >= 0.5 * kRefRate) {
            ++res.modesRemoved;
            continue;
        }
        freqs[static_cast<std::size_t>(n)] = p.frequency;
        amps[static_cast<std::size_t>(n)] = p.amplitude;
        ++n;
    }
    auto bank = std::make_unique<Krate::DSP::ModalResonatorBank>();
    bank->prepare(sr);
    bank->setDynamicsEnabled(I::InnexusVoice::kPhysicalModelDynamics);
    bank->setRateInvariantExcitation(true, kRefRate);
    bank->setModes(freqs.data(), amps.data(), n, c.resonanceDecay, c.resonanceBrightness, c.resonanceStretch,
                   c.resonanceScatter);
    for (int k = 0; k < bank->getNumModes(); ++k) res.highestModeHz = std::max(res.highestModeHz, bank->getModeFrequency(k));

    auto impact = std::make_unique<Krate::DSP::ImpactExciter>();
    auto bow = std::make_unique<Krate::DSP::BowExciter>();
    Krate::DSP::ADSREnvelope adsr;
    constexpr float kVelocity = 0.9f;
    if (exciter == 1) {
        impact->prepare(sr, 0);
        impact->trigger(kVelocity, c.impactHardness, c.impactMass, c.impactBrightness * 2.0f - 1.0f, c.impactPosition,
                        kSourceF0);
    } else {
        bow->prepare(sr);
        bow->setOversamplingEnabled(false);
        bow->setPressure(c.bowPressure);
        bow->setSpeed(c.bowSpeed);
        bow->setPosition(c.bowPosition);
        bow->trigger(kVelocity);
        adsr.prepare(static_cast<float>(sr));
        adsr.setRetriggerMode(Krate::DSP::RetriggerMode::Hard);
        adsr.gate(true);
        bank->setBowModeActive(true);
        bank->setBowPosition(c.bowPosition);
    }
    std::array<Krate::DSP::Biquad, 2> lowpass;
    for (std::size_t s = 0; s < lowpass.size(); ++s)
        lowpass[s].configure(Krate::DSP::FilterType::Lowpass, 20000.0f, Krate::DSP::butterworthQ(s, lowpass.size()), 0.0f,
                             static_cast<float>(sr));
    const float drive = variant == ChainVariant::DriveScaled ? static_cast<float>(kRefRate / sr) : 1.0f;

    std::vector<float> out(static_cast<std::size_t>(std::llround(kChainSeconds * sr)));
    for (float& y : out) {
        float x = 0.0f;
        if (exciter == 1) {
            x = impact->process(bank->getFeedbackVelocity());
        } else {
            bow->setEnvelopeValue(adsr.process());
            bow->setResonatorEnergy(bank->getControlEnergy());
            x = bow->process(bank->getFeedbackVelocity());
        }
        if (variant == ChainVariant::ExciterLowpassed) x = lowpass[1].process(lowpass[0].process(x));
        y = bank->processSample(x * drive, 1.0f);
    }
    const std::vector<std::vector<float>> chans{out};
    res.bandsDb = D::bandEnergiesDb(D::energySpectrum(chans, 1, sr, 0, out.size()));
    return res;
}

double strongestBand(const std::vector<double>& bands) { return *std::max_element(bands.begin(), bands.end()); }

}  // namespace

TEST_CASE("Innexus_ExciterIntoModalTopBand", "[innexus][sample_rate][attribution]") {
    const std::vector<double> rates{kRefRate, 96000.0, 192000.0};
    const auto emit = [](const std::string& line) {
        std::printf("%s\n", line.c_str());
        std::fflush(stdout);
    };
    std::vector<double> impactTop;  // pm-impact-modal's full-render top band per rate
    for (const int exciter : {1, 2}) {
        const std::string key = exciter == 1 ? "pm-impact-modal" : "pm-bow-modal";
        const Group g = makeGroup(key, true, defaultsWith(physicalModel(exciter, 0)), physicalModelPlay(), {}, {}, {}, "");
        const Hooks hooks = makeHooks(true);
        const Prepared p = prepare(g, {});
        std::vector<D::Features> full;
        for (double sr : rates) full.push_back(fullRender(hooks, p, sr, key));
        for (std::size_t i = 0; i < rates.size(); ++i) {
            const double top = full[i].bandsDb[kTopBand];
            emit("TOPBAND " + key + " full render " + D::rateLabel(rates[i]) + ": top band " + D::fmt(top, 5) + " dB (" +
                 D::fmt(top - full[0].bandsDb[kTopBand], 4) + " dB re 44.1k), strongest band " +
                 D::fmt(strongestBand(full[i].bandsDb), 5) + " dB, peak " + D::fmt(full[i].peakDb, 4) + " dBFS (" +
                 D::fmt(full[i].peakDb - full[0].peakDb, 4) + " re 44.1k), rms " + D::fmt(full[i].rmsDb, 4) + " dBFS (" +
                 D::fmt(full[i].rmsDb - full[0].rmsDb, 4) + " re 44.1k)");
            if (exciter == 1) impactTop.push_back(top);
        }
        for (const ChainVariant v : {ChainVariant::AsIs, ChainVariant::DriveScaled, ChainVariant::ExciterLowpassed,
                                     ChainVariant::HighModesRemoved}) {
            std::vector<ChainResult> chain;
            for (double sr : rates) chain.push_back(renderChain(exciter, sr, v));
            for (std::size_t i = 0; i < rates.size(); ++i) {
                const double top = chain[i].bandsDb[kTopBand];
                const double strong = strongestBand(chain[i].bandsDb);
                const double top0 = chain[0].bandsDb[kTopBand];
                const double strong0 = strongestBand(chain[0].bandsDb);
                emit("TOPBAND " + key + " " + chainVariantName(v) + " " + D::rateLabel(rates[i]) + ": top band " +
                     D::fmt(top, 5) + " dB (" + D::fmt(top - top0, 4) + " dB re 44.1k), strongest band " + D::fmt(strong, 5) +
                     " dB (" + D::fmt(strong - strong0, 4) + " re 44.1k), top re strongest " +
                     D::fmt((top - strong) - (top0 - strong0), 4) + " dB re 44.1k | modes removed " +
                     std::to_string(chain[i].modesRemoved) + ", highest mode " + D::fmt(chain[i].highestModeHz, 6) + " Hz");
            }
        }
    }
    REQUIRE(impactTop.size() == rates.size());
    for (std::size_t i = 1; i < rates.size(); ++i) {
        INFO("pm-impact-modal top band (12.47 kHz up) at " << D::rateLabel(rates[i]) << ": " << impactTop[i] << " dB vs "
                                                           << impactTop[0] << " dB at 44.1k (bar 1.5 dB)");
        CHECK(std::fabs(impactTop[i] - impactTop[0]) <= 1.5);
    }
}

}} // namespace KRATE_UNITY_ID
