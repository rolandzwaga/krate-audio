// ==============================================================================
// Self-test of tests/test_helpers/block_rate_probe.h (specs/block-rate-audit T1.1, T1.2)
// ==============================================================================
// Three toy instruments, one gain parameter, stereo out, an event input and an
// event output that echoes the notes:
//   CLEAN  a sine per held note, gain applied per sample from sample-accurate
//          points (the LinearFromPreviousCall curve of design 2.3), events of a
//          zero-length call at offset 0 of the next call, phase increment and
//          envelope times from the sample rate;
//   BLOCKY the same, but the gain is read once per process() call, a note starts
//          at the start of its block and the echo is sent at offset 0;
//   RATEY  the same as CLEAN, but the phase increment assumes 44100 Hz and the
//          release is a fixed number of samples.
// The probe must find nothing in CLEAN, block-size defects (and no rate defect)
// in BLOCKY, and rate defects (pitch, release) and no block-size defect in RATEY.
// The baseline cases check the judgement of rows against a plugin's
// block_rate_baseline.txt, its record / shrink modes, and the reference
// fingerprint CSV that tools/compare-block-rate-fingerprints.js reads.
// The BlockRateProbe_Harness_* cases (T1.2) pin the harness corrections: each
// uses a toy that plants exactly what one correction must see (ToyKind below).
// ==============================================================================

#include "test_helpers/block_rate_probe.h"

#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include "public.sdk/source/vst/vsteditcontroller.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <numbers>
#include <sstream>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

using namespace Steinberg;
using namespace Steinberg::Vst;

constexpr ParamID kToyGainId = 0;
constexpr ParamID kToyModeId = 1;  // Discrete (stepCount 1): a ramp on it is refused
constexpr ParamID kToyBendId = 2;  // Continuous, the target of the pitch-bend controller: a ramp on it is refused

/// CLEAN, BLOCKY and RATEY are the T1.1 toys. The others (T1.2) each plant one defect a harness correction must see,
/// or one signal a corrected detector must read right; each is CLEAN apart from what its line says.
enum class ToyKind : std::uint8_t {
    Clean,
    Blocky,
    Ratey,
    StaleActivation,    // voices reset only in setupProcessing; a setState while inactive waits for the next setup
    SnapAfterSetState,  // a gain smoother from 1.0 that snaps to the gain on the first block after a setState
    RandomTrailer,      // getState appends 8 random bytes per instance (setState ignores them)
    MaxChunked,         // the gain is read once per chunk of maxSamplesPerBlock / 8 samples from the call start
    DropZeroEvents,     // ignores the events of a zero-length call
    LateBlocky,         // from 1.1 s on, the gain of a call is the previous call's last point
    EchoDelay,          // an effect: input into a 300 ms feedback delay (feedback 0.5)
    EchoDelayRatey,     // the same with the delay fixed at 13230 samples
    LevelLfo,           // the level moves with a 4 Hz sine (rate-correct)
    LevelAndPitchLfo,   // the level moves with an 8 Hz sine and the pitch (so the centroid) with a 2 Hz sine (T9.5)
    NoiseLevel,         // the level is seeded noise held per 5 ms (no LFO)
    LongTail,           // a 5 s release
    QuietAboveRef,      // the level is 20 dB lower at every rate above 44.1 kHz (T7.6)
    OwesNoteOffs        // after a re-activation, NoteOffs for the keys down at deactivation (owedVariant() says how)
};

/// How OwesNoteOffs sends what it owes (T6.22): the owed NoteOff at sample 0 the probe leaves out, and three sends it
/// must still count as mismatches.
enum class OwedVariant : std::uint8_t { AtZero, AtSampleOne, TwiceAtZero, PlusNotSounding };
OwedVariant& owedVariant() {
    static OwedVariant v = OwedVariant::AtZero;
    return v;
}

template <ToyKind K>
class BlockRateToyProcessor final : public AudioEffect {
    static constexpr bool kEcho = K == ToyKind::EchoDelay || K == ToyKind::EchoDelayRatey;

public:
    BlockRateToyProcessor() {
        static std::atomic<std::uint64_t> sequence{0x9E3779B97F4A7C15ull};
        std::uint64_t z = sequence.fetch_add(0x9E3779B97F4A7C15ull) + 0x2545F4914F6CDD1Dull;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        instanceId_ = z ^ (z >> 31);
    }

    tresult PLUGIN_API initialize(FUnknown* context) override {
        const tresult r = AudioEffect::initialize(context);
        if (r != kResultOk) return r;
        if constexpr (kEcho) addAudioInput(STR16("In"), SpeakerArr::kStereo);
        addAudioOutput(STR16("Out"), SpeakerArr::kStereo);
        addEventInput(STR16("Events"), 1);
        addEventOutput(STR16("Echo"), 1);
        return kResultOk;
    }
    tresult PLUGIN_API setupProcessing(ProcessSetup& setup) override {
        sampleRate_ = setup.sampleRate;
        maxBlock_ = setup.maxSamplesPerBlock;
        smoothCoef_ = 1.0 - std::exp(-1.0 / (0.02 * sampleRate_));
        if constexpr (kEcho) {
            delaySamples_ = K == ToyKind::EchoDelayRatey ? 13230 : static_cast<std::size_t>(std::llround(0.3 * sampleRate_));
            for (auto& line : delay_) line.assign(delaySamples_, 0.0);
        }
        if constexpr (K == ToyKind::StaleActivation) {
            voices_ = {};
            if (statePending_) {
                gain_ = pendingGain_;
                statePending_ = false;
            }
        }
        return AudioEffect::setupProcessing(setup);
    }
    tresult PLUGIN_API setActive(TBool state) override {
        active_ = state != 0;
        if constexpr (K == ToyKind::OwesNoteOffs) {
            if (!active_) {
                owedCount_ = 0;
                for (const auto& v : voices_)
                    if (v.active && v.stage != 2 && owedCount_ < owed_.size()) owed_[owedCount_++] = v.pitch;
            }
        }
        if constexpr (K != ToyKind::StaleActivation) voices_ = {};
        queued_ = 0;
        samplesSinceActivation_ = 0;
        smoothed_ = 1.0;
        if constexpr (kEcho) {
            for (auto& line : delay_) std::fill(line.begin(), line.end(), 0.0);
            writePos_ = 0;
        }
        return AudioEffect::setActive(state);
    }
    tresult PLUGIN_API canProcessSampleSize(int32 size) override {
        return size == kSample32 ? kResultTrue : kResultFalse;
    }
    tresult PLUGIN_API setState(IBStream* state) override {
        double g = 0.0;
        int32 got = 0;
        if (state == nullptr || state->read(&g, sizeof(g), &got) != kResultOk || got != sizeof(g)) return kResultFalse;
        if constexpr (K == ToyKind::StaleActivation) {
            if (!active_) {
                pendingGain_ = g;
                statePending_ = true;
                return kResultOk;
            }
        }
        gain_ = g;
        if constexpr (K == ToyKind::SnapAfterSetState) snapPending_ = true;
        return kResultOk;
    }
    tresult PLUGIN_API getState(IBStream* state) override {
        double g = gain_;
        int32 put = 0;
        if (state == nullptr || state->write(&g, sizeof(g), &put) != kResultOk) return kResultFalse;
        if constexpr (K == ToyKind::RandomTrailer) {
            std::uint64_t id = instanceId_;
            if (state->write(&id, sizeof(id), &put) != kResultOk) return kResultFalse;
        }
        return kResultOk;
    }

    tresult PLUGIN_API process(ProcessData& data) override {
        // Gain points of this call.
        np_ = 0;
        if (data.inputParameterChanges != nullptr) {
            for (int32 q = 0; q < data.inputParameterChanges->getParameterCount(); ++q) {
                IParamValueQueue* queue = data.inputParameterChanges->getParameterData(q);
                if (queue == nullptr || queue->getParameterId() != kToyGainId) continue;
                for (int32 p = 0; p < queue->getPointCount() && np_ < pts_.size(); ++p) {
                    int32 off = 0;
                    ParamValue v = 0.0;
                    if (queue->getPoint(p, off, v) == kResultTrue) pts_[np_++] = {off, v};
                }
            }
        }
        if constexpr (K == ToyKind::Blocky) {
            if (np_ > 0) gain_ = pts_[np_ - 1].second;  // once per call
        }
        const int32 numEvents = data.inputEvents != nullptr ? data.inputEvents->getEventCount() : 0;
        if (data.numSamples <= 0 || data.numOutputs < 1 || data.outputs[0].numChannels < 2) {
            if (np_ > 0) gain_ = pts_[np_ - 1].second;
            // The events of a zero-length call are played at offset 0 of the next call.
            if constexpr (K != ToyKind::DropZeroEvents) {
                for (int32 e = 0; e < numEvents && queued_ < queue_.size(); ++e) {
                    Event ev{};
                    if (data.inputEvents->getEvent(e, ev) == kResultOk) queue_[queued_++] = ev;
                }
            }
            return kResultOk;
        }
        const int32 n = data.numSamples;
        float* outL = data.outputs[0].channelBuffers32[0];
        float* outR = data.outputs[0].channelBuffers32[1];
        const bool snapNow = snapPending_;
        snapPending_ = false;
        const double callStartGain = gain_;
        int32 nextEvent = 0;
        std::size_t pi = 0;
        int32 prevOff = -1;
        double prevVal = gain_;
        double chunkGain = gain_;
        const int32 chunk = std::max<int32>(1, maxBlock_ / 8);
        if constexpr (K == ToyKind::OwesNoteOffs) {
            for (std::size_t k = 0; k < owedCount_ && data.outputEvents != nullptr; ++k) {
                Event off{};
                off.type = Event::kNoteOffEvent;
                off.sampleOffset = owedVariant() == OwedVariant::AtSampleOne ? 1 : 0;
                off.noteOff.pitch = static_cast<int16>(owed_[k]);
                data.outputEvents->addEvent(off);
                if (owedVariant() == OwedVariant::TwiceAtZero) data.outputEvents->addEvent(off);
                if (owedVariant() == OwedVariant::PlusNotSounding) {
                    off.noteOff.pitch = static_cast<int16>(owed_[k] + 1);
                    data.outputEvents->addEvent(off);
                }
            }
            owedCount_ = 0;
        }
        for (int32 i = 0; i < n; ++i) {
            if (i == 0) {
                for (std::size_t q = 0; q < queued_; ++q) handle(queue_[q], data, 0);
                queued_ = 0;
            }
            // Events due here (BLOCKY: every note-on at the block start).
            if constexpr (K == ToyKind::Blocky) {
                if (i == 0) {
                    for (int32 e = 0; e < numEvents; ++e) {
                        Event ev{};
                        if (data.inputEvents->getEvent(e, ev) == kResultOk && ev.type == Event::kNoteOnEvent) handle(ev, data, 0);
                    }
                }
            }
            while (nextEvent < numEvents) {
                Event ev{};
                data.inputEvents->getEvent(nextEvent, ev);
                if (ev.sampleOffset > i) break;
                ++nextEvent;
                if constexpr (K == ToyKind::Blocky) {
                    if (ev.type == Event::kNoteOnEvent) continue;
                }
                handle(ev, data, ev.sampleOffset);
            }
            // The curve (LinearFromPreviousCall, design 2.3): from the previous call's last value to the first point
            // (a point at offset 0 is a jump), linear between points, held after the last.
            while (pi < np_ && pts_[pi].first <= i) {
                prevOff = pts_[pi].first;
                prevVal = pts_[pi].second;
                ++pi;
            }
            double curve = prevVal;
            if (prevOff < 0 && np_ > 0) {
                curve = gain_ + (pts_[0].second - gain_) * static_cast<double>(i + 1) / static_cast<double>(pts_[0].first + 1);
            } else if (prevOff >= 0 && pi < np_) {
                const auto& nx = pts_[pi];
                curve = prevVal + (nx.second - prevVal) * static_cast<double>(i - prevOff) / static_cast<double>(nx.first - prevOff);
            }
            double g = curve;
            if constexpr (K == ToyKind::Blocky) {
                g = gain_;
            } else if constexpr (K == ToyKind::LateBlocky) {
                if (samplesSinceActivation_ + i >= static_cast<std::int64_t>(std::llround(1.1 * sampleRate_))) g = callStartGain;
            } else if constexpr (K == ToyKind::MaxChunked) {
                if (i % chunk == 0) chunkGain = curve;
                g = chunkGain;
            } else if constexpr (K == ToyKind::SnapAfterSetState) {
                if (i == 0 && snapNow) smoothed_ = curve;
                else smoothed_ += (curve - smoothed_) * smoothCoef_;
                g = smoothed_;
            }
            const double t = static_cast<double>(samplesSinceActivation_ + i) / sampleRate_;
            if constexpr (K == ToyKind::LevelLfo) {
                g *= 1.0 + 0.5 * std::sin(2.0 * std::numbers::pi * 4.0 * t);
            } else if constexpr (K == ToyKind::LevelAndPitchLfo) {
                g *= 1.0 + 0.5 * std::sin(2.0 * std::numbers::pi * 8.0 * t);
            } else if constexpr (K == ToyKind::NoiseLevel) {
                auto z = static_cast<std::uint64_t>(std::floor(t / 0.005)) * 0x9E3779B97F4A7C15ull + 0x2545F4914F6CDD1Dull;
                z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
                z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
                z ^= z >> 31;
                g *= 0.5 + static_cast<double>(z >> 11) * (1.0 / 9007199254740992.0);
            }
            if constexpr (K == ToyKind::QuietAboveRef) {
                if (sampleRate_ > 44100.0) g *= 0.1;
            }
            double sum = 0.0;
            for (auto& v : voices_) {
                if (!v.active) continue;
                sum += 0.25 * v.velocity * v.env * std::sin(v.phase);
                double f = 440.0 * std::pow(2.0, (v.pitch - 69) / 12.0);
                if constexpr (K == ToyKind::LevelAndPitchLfo) f *= 1.0 + 0.6 * std::sin(2.0 * std::numbers::pi * 2.0 * t);
                const double rate = K == ToyKind::Ratey ? 44100.0 : sampleRate_;
                v.phase += 2.0 * std::numbers::pi * f / rate;
                if (v.phase > 2.0 * std::numbers::pi) v.phase -= 2.0 * std::numbers::pi;
                if (v.stage == 0) {
                    v.env += 1.0 / (0.005 * sampleRate_);
                    if (v.env >= 1.0) {
                        v.env = 1.0;
                        v.stage = 1;
                    }
                } else if (v.stage == 2) {
                    double releaseSeconds = 0.05;
                    if constexpr (K == ToyKind::LongTail) releaseSeconds = 5.0;
                    v.env -= K == ToyKind::Ratey ? 1.0 / 2205.0 : 1.0 / (releaseSeconds * sampleRate_);
                    if (v.env <= 0.0) v.active = false;
                }
            }
            double l = g * sum;
            double r = l;
            if constexpr (kEcho) {
                const float* inL = data.numInputs > 0 ? data.inputs[0].channelBuffers32[0] : nullptr;
                const float* inR = data.numInputs > 0 ? data.inputs[0].channelBuffers32[1] : nullptr;
                const std::array<double, 2> in{inL != nullptr ? inL[i] : 0.0, inR != nullptr ? inR[i] : 0.0};
                std::array<double, 2> out{};
                for (std::size_t c = 0; c < 2; ++c) {
                    const double wet = delay_[c][writePos_];
                    delay_[c][writePos_] = in[c] + 0.5 * wet;
                    out[c] = in[c] + wet;
                }
                writePos_ = (writePos_ + 1) % delaySamples_;
                l += out[0];
                r += out[1];
            }
            outL[i] = static_cast<float>(l);
            outR[i] = static_cast<float>(r);
        }
        if constexpr (K != ToyKind::Blocky) {
            if (np_ > 0) gain_ = pts_[np_ - 1].second;
        }
        samplesSinceActivation_ += n;
        data.outputs[0].silenceFlags = 0;
        return kResultOk;
    }

private:
    struct Voice {
        bool active = false;
        int pitch = 0;
        double velocity = 0.0;
        double phase = 0.0;
        double env = 0.0;
        int stage = 0;  // 0 attack, 1 sustain, 2 release
    };

    void handle(Event ev, ProcessData& data, int32 echoOffset) {
        if (ev.type == Event::kNoteOnEvent) {
            Voice* slot = nullptr;
            for (auto& v : voices_)
                if (!v.active && slot == nullptr) slot = &v;
            if (slot == nullptr) slot = &voices_[0];
            *slot = Voice{true, ev.noteOn.pitch, ev.noteOn.velocity, 0.0, 0.0, 0};
        } else if (ev.type == Event::kNoteOffEvent) {
            for (auto& v : voices_)
                if (v.active && v.pitch == ev.noteOff.pitch && v.stage != 2) v.stage = 2;
        } else {
            return;
        }
        if (data.outputEvents != nullptr) {
            ev.sampleOffset = K == ToyKind::Blocky ? 0 : echoOffset;
            data.outputEvents->addEvent(ev);
        }
    }

    double sampleRate_ = 44100.0;
    int32 maxBlock_ = 512;
    double gain_ = 1.0;
    bool active_ = false;
    std::array<Voice, 8> voices_{};
    std::array<std::pair<int32, double>, 64> pts_{};
    std::size_t np_ = 0;
    std::array<Event, 64> queue_{};
    std::size_t queued_ = 0;
    std::int64_t samplesSinceActivation_ = 0;
    // StaleActivation
    bool statePending_ = false;
    double pendingGain_ = 1.0;
    // SnapAfterSetState
    bool snapPending_ = false;
    double smoothed_ = 1.0;
    double smoothCoef_ = 1.0;
    // RandomTrailer
    std::uint64_t instanceId_ = 0;
    // EchoDelay
    std::array<std::vector<double>, 2> delay_{};
    std::size_t delaySamples_ = 1;
    std::size_t writePos_ = 0;
    // OwesNoteOffs
    std::array<int, 8> owed_{};
    std::size_t owedCount_ = 0;
};

class BlockRateToyController final : public EditController, public IMidiMapping {
public:
    tresult PLUGIN_API initialize(FUnknown* context) override {
        const tresult r = EditController::initialize(context);
        if (r != kResultOk) return r;
        parameters.addParameter(STR16("Gain"), nullptr, 0, 1.0, ParameterInfo::kCanAutomate, kToyGainId);
        parameters.addParameter(STR16("Mode"), nullptr, 1, 0.0, ParameterInfo::kCanAutomate, kToyModeId);
        parameters.addParameter(STR16("Bend"), nullptr, 0, 0.5, ParameterInfo::kCanAutomate, kToyBendId);
        return kResultOk;
    }
    tresult PLUGIN_API setComponentState(IBStream* state) override {
        double g = 0.0;
        int32 got = 0;
        if (state == nullptr || state->read(&g, sizeof(g), &got) != kResultOk || got != sizeof(g)) return kResultFalse;
        return setParamNormalized(kToyGainId, g);
    }
    tresult PLUGIN_API getMidiControllerAssignment(int32 busIndex, int16 channel, CtrlNumber midiControllerNumber,
                                                   ParamID& id) override {
        if (busIndex != 0 || channel != 0 || midiControllerNumber != kPitchBend) return kResultFalse;
        id = kToyBendId;
        return kResultTrue;
    }

    OBJ_METHODS(BlockRateToyController, EditController)
    DEFINE_INTERFACES
        DEF_INTERFACE(IMidiMapping)
    END_DEFINE_INTERFACES(EditController)
    REFCOUNT_METHODS(EditController)
};

template <ToyKind K>
using ToyHooks = Krate::TestSupport::BlockRateHooks<BlockRateToyController, BlockRateToyProcessor<K>>;

Krate::TestSupport::ProbeScenario toyScenario() {
    Krate::TestSupport::ProbeScenario s;
    s.named("toy")
        .lasting(1.0)
        .note(0.0, 57, 0.8f, 0.6)
        .param(0.0, kToyGainId, 0.5)
        .ramp(0.1, 0.4, kToyGainId, 0.5, 1.0)
        .param(0.8, kToyGainId, 0.7)
        .pitchedAt(220.0);
    return s;
}

template <ToyKind K>
ToyHooks<K> toyHooks(const char* name) {
    ToyHooks<K> hooks;
    hooks.plugin = name;
    hooks.eventOutput = true;
    hooks.hasFlushParam = true;
    hooks.flushParam = kToyGainId;
    hooks.flushValue = 0.0;
    return hooks;
}

using Rows = std::vector<Krate::TestSupport::ProbeRow>;

/// Rows of `check` whose config is `config` (empty: any) and whose metric starts with `metricPrefix`.
std::vector<const Krate::TestSupport::ProbeRow*> rowsWhere(const Rows& rows, const std::string& check,
                                                         const std::string& config, const std::string& metricPrefix) {
    std::vector<const Krate::TestSupport::ProbeRow*> out;
    for (const auto& r : rows)
        if (r.check == check && (config.empty() || r.config == config) && r.metric.starts_with(metricPrefix)) out.push_back(&r);
    return out;
}
/// The pointers would outlive a temporary: keep the rows in a variable.
std::vector<const Krate::TestSupport::ProbeRow*> rowsWhere(Rows&&, const std::string&, const std::string&,
                                                         const std::string&) = delete;

void printRows(const char* what, const std::vector<const Krate::TestSupport::ProbeRow*>& rows) {
    for (const auto* r : rows) {
        std::printf("%s: %s | %s | %s | %s = %g | %s | %s\n", what, r->scenario.c_str(), r->check.c_str(), r->config.c_str(),
                    r->metric.c_str(), r->value, r->verdict.c_str(), r->detail.c_str());
    }
}

bool allOk(const std::vector<const Krate::TestSupport::ProbeRow*>& rows) {
    return std::ranges::all_of(rows, [](const Krate::TestSupport::ProbeRow* r) { return r->verdict == "ok"; });
}

bool allNa(const std::vector<const Krate::TestSupport::ProbeRow*>& rows) {
    return std::ranges::all_of(rows, [](const Krate::TestSupport::ProbeRow* r) {
        return r->verdict == "ok" && r->detail.starts_with("n/a: ");
    });
}

/// Notes held across the end of the render, a Continuous gain step, a note sounding at every move's cut.
Krate::TestSupport::ProbeScenario reconfigureScenario() {
    Krate::TestSupport::ProbeScenario s;
    s.named("reconfigure")
        .lasting(1.0)
        .note(0.05, 57, 0.8f, 0.5)
        .note(0.6, 60, 0.8f, 1.0)
        .param(0.3, kToyGainId, 0.6);
    return s;
}

/// The value in "first over bar at sample <n>" of a block-null detail; -1 when there is none.
long long firstOverSample(const std::string& detail) {
    const std::string tag = "first over bar at sample ";
    const auto at = detail.find(tag);
    if (at == std::string::npos) return -1;
    return std::strtoll(detail.c_str() + at + tag.size(), nullptr, 10);
}

template <ToyKind K>
std::vector<Krate::TestSupport::ProbeRow> runEveryCheck(const char* name) {
    const auto hooks = toyHooks<K>(name);
    const std::vector<Krate::TestSupport::ProbeScenario> scenarios{toyScenario()};
    std::vector<Krate::TestSupport::ProbeRow> rows;
    const auto append = [&rows](std::vector<Krate::TestSupport::ProbeRow> r) { rows.insert(rows.end(), r.begin(), r.end()); };
    append(Krate::TestSupport::runBlockNullChecks(hooks, scenarios, "selftest"));
    append(Krate::TestSupport::runEventOutChecks(hooks, scenarios, "selftest"));
    append(Krate::TestSupport::runContractChecks(hooks, scenarios, "selftest"));
    append(Krate::TestSupport::runRateChecks(hooks, scenarios, "selftest"));
    append(Krate::TestSupport::runReconfigureStateChecks(hooks, scenarios, "selftest"));
    return rows;
}

bool hasBadMetric(const std::vector<Krate::TestSupport::ProbeRow>& rows, const std::string& check, const std::string& prefix) {
    return std::ranges::any_of(rows, [&](const Krate::TestSupport::ProbeRow& r) {
        return r.check == check && r.verdict == "bad" && r.metric.starts_with(prefix);
    });
}

Krate::TestSupport::ProbeRow syntheticRow(const std::string& scenario, const std::string& config, const std::string& verdict) {
    Krate::TestSupport::ProbeRow r;
    r.plugin = "jt";
    r.scenario = scenario;
    r.check = "block-null";
    r.config = config;
    r.metric = "residual_peak_db";
    r.verdict = verdict;
    return r;
}

/// A fresh, empty directory under the system temp directory; removed when the object goes.
class TempDir {
public:
    explicit TempDir(const char* stem) {
        const auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = std::filesystem::temp_directory_path() / (std::string(stem) + "-" + std::to_string(tick));
        std::filesystem::create_directories(path_);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }
    [[nodiscard]] const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
};

std::vector<std::string> readLines(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line)) lines.push_back(line);
    return lines;
}

std::string readAll(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

void writeAll(const std::filesystem::path& file, const std::string& text) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << text;
}

/// Splits one CSV line (fields optionally in double quotes, "" inside quotes is a quote).
std::vector<std::string> csvFields(const std::string& line) {
    std::vector<std::string> out;
    std::string cur;
    bool quoted = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (quoted) {
            if (c == '"' && i + 1 < line.size() && line[i + 1] == '"') {
                cur += '"';
                ++i;
            } else if (c == '"') {
                quoted = false;
            } else {
                cur += c;
            }
        } else if (c == '"') {
            quoted = true;
        } else if (c == ',') {
            out.push_back(cur);
            cur.clear();
        } else {
            cur += c;
        }
    }
    out.push_back(cur);
    return out;
}

bool isNumber(const std::string& s) {
    if (s.empty()) return false;
    char* end = nullptr;
    const double v = std::strtod(s.c_str(), &end);
    return end == s.c_str() + s.size() && Krate::DSP::detail::isFinite(v);
}

// ---- T9.33: a stochastic toy (audio-rate noise judged on N-seed means) ----

/// Noise: seeded noise (256 partials, log-uniform 200 Hz..4 kHz, random phases: a function of time, so its spectrum is
///   the same at every rate) under a 5 ms attack / 50 ms release per note; the realisation depends on the rate (a
///   different one at each rate, as a per-sample generator draws) and on the salt of hooks.reseedNoise.
/// Offset: Noise, 0.8 dB louder at 192 kHz. Spread: Noise whose level is drawn per realisation in +-10 dB (no number
/// of seeds resolves its mean). Deaf: the salt changes nothing. SaltZeroMoves: salt 0 is not the default seed.
/// Bursts: Noise under three bursts per note (burstEnvelope), the loudest the second (a clap), over a bed at 0.2 x
///   Noise's envelope, which steadies the spectrum.
enum class NoiseToy : std::uint8_t { Noise, Offset, Spread, Deaf, SaltZeroMoves, Bursts };

template <NoiseToy V>
class StochasticToyProcessor final : public AudioEffect {
public:
    tresult PLUGIN_API initialize(FUnknown* context) override {
        const tresult r = AudioEffect::initialize(context);
        if (r != kResultOk) return r;
        addAudioOutput(STR16("Out"), SpeakerArr::kStereo);
        addEventInput(STR16("Events"), 1);
        return kResultOk;
    }
    tresult PLUGIN_API setupProcessing(ProcessSetup& setup) override {
        sampleRate_ = setup.sampleRate;
        return AudioEffect::setupProcessing(setup);
    }
    tresult PLUGIN_API setActive(TBool state) override {
        voices_ = {};
        build();
        return AudioEffect::setActive(state);
    }
    tresult PLUGIN_API canProcessSampleSize(int32 size) override { return size == kSample32 ? kResultTrue : kResultFalse; }
    tresult PLUGIN_API setState(IBStream*) override { return kResultOk; }
    tresult PLUGIN_API getState(IBStream* state) override {
        double g = 1.0;
        int32 put = 0;
        return state != nullptr && state->write(&g, sizeof(g), &put) == kResultOk ? kResultOk : kResultFalse;
    }
    /// hooks.reseedNoise.
    void setSaltForTest(std::uint32_t salt) {
        salt_ = V == NoiseToy::SaltZeroMoves ? salt + 1 : salt;
        build();
    }

    tresult PLUGIN_API process(ProcessData& data) override {
        const int32 numEvents = data.inputEvents != nullptr ? data.inputEvents->getEventCount() : 0;
        if (data.numSamples <= 0 || data.numOutputs < 1 || data.outputs[0].numChannels < 2) return kResultOk;
        float* outL = data.outputs[0].channelBuffers32[0];
        float* outR = data.outputs[0].channelBuffers32[1];
        int32 nextEvent = 0;
        for (int32 i = 0; i < data.numSamples; ++i) {
            while (nextEvent < numEvents) {
                Event ev{};
                data.inputEvents->getEvent(nextEvent, ev);
                if (ev.sampleOffset > i) break;
                ++nextEvent;
                if (ev.type == Event::kNoteOnEvent) voices_ = {true, 0, 0.0};
                if (ev.type == Event::kNoteOffEvent && voices_.active) voices_.stage = 1;
            }
            double bursts = 0.0;
            if (voices_.active) {
                if constexpr (V == NoiseToy::Bursts) bursts = burstEnvelope(static_cast<double>(voices_.age++) / sampleRate_);
                if (voices_.stage == 0) voices_.env = std::min(1.0, voices_.env + 1.0 / (0.005 * sampleRate_));
                else voices_.env -= 1.0 / (0.05 * sampleRate_);
                if (voices_.env <= 0.0) voices_ = {};
            }
            double x = 0.0;
            for (auto& p : partials_) {
                x += p.im;
                const double re = p.re * p.cosW - p.im * p.sinW;
                p.im = p.re * p.sinW + p.im * p.cosW;
                p.re = re;
            }
            const double gain = V == NoiseToy::Bursts ? 0.2 * voices_.env + bursts : voices_.env;
            const auto y = static_cast<float>(level_ * gain * x);
            outL[i] = y;
            outR[i] = y;
        }
        data.outputs[0].silenceFlags = 0;
        return kResultOk;
    }

private:
    struct Partial {
        double re, im, cosW, sinW;
    };
    struct Voice {
        bool active = false;
        int stage = 0;  // 0 attack / sustain, 1 release
        double env = 0.0;
        std::int64_t age = 0;  // samples since the note-on (Bursts)
    };
    /// Bursts: three bursts 12 ms apart at 0.7, 1.0 and 0.85, each a 2 ms linear rise and a 3 ms exponential decay.
    static double burstEnvelope(double u) {
        constexpr std::array<double, 3> kAt{0.0, 0.012, 0.024};
        constexpr std::array<double, 3> kGain{0.7, 1.0, 0.85};
        double e = 0.0;
        for (std::size_t b = 0; b < kAt.size(); ++b) {
            const double d = u - kAt[b];
            if (d < 0.0) continue;
            e += kGain[b] * (d < 0.002 ? d / 0.002 : std::exp(-(d - 0.002) / 0.003));
        }
        return e;
    }
    void build() {
        const std::uint32_t salt = V == NoiseToy::Deaf ? 0u : salt_;
        // splitmix64's finalizer over (rate, salt): xorshift is linear over GF(2), so a seed XOR-combined from the rate
        // and the salt gives every salt of one rate a common component, a bias of that rate's whole seed set.
        std::uint64_t s = static_cast<std::uint64_t>(sampleRate_) * 0x9E3779B97F4A7C15ull + salt * 0x2545F4914F6CDD1Dull + 1u;
        s = (s ^ (s >> 30)) * 0xBF58476D1CE4E5B9ull;
        s = (s ^ (s >> 27)) * 0x94D049BB133111EBull;
        s ^= s >> 31;
        const auto next = [&s] {
            s ^= s << 13;
            s ^= s >> 7;
            s ^= s << 17;
            return static_cast<double>(s >> 11) * (1.0 / 9007199254740992.0);
        };
        for (int k = 0; k < 8; ++k) next();
        constexpr int kPartials = 256;
        partials_.clear();
        for (int k = 0; k < kPartials; ++k) {
            const double f = 200.0 * std::pow(4000.0 / 200.0, next());
            const double ph = 2.0 * std::numbers::pi * next();
            const double w = 2.0 * std::numbers::pi * f / sampleRate_;
            partials_.push_back({std::cos(ph), std::sin(ph), std::cos(w), std::sin(w)});
        }
        level_ = 0.3 / std::sqrt(kPartials / 2.0);
        if constexpr (V == NoiseToy::Offset) {
            if (sampleRate_ > 191000.0) level_ *= std::pow(10.0, 0.8 / 20.0);
        }
        if constexpr (V == NoiseToy::Spread) level_ *= std::pow(10.0, (20.0 * next() - 10.0) / 20.0);
    }

    double sampleRate_ = 44100.0;
    std::uint32_t salt_ = 0;
    Voice voices_{};
    std::vector<Partial> partials_;
    double level_ = 0.0;
};

template <NoiseToy V>
using NoiseToyHooks = Krate::TestSupport::BlockRateHooks<BlockRateToyController, StochasticToyProcessor<V>>;

template <NoiseToy V>
NoiseToyHooks<V> noiseToyHooks(const char* name, bool withReseed = true) {
    NoiseToyHooks<V> hooks;
    hooks.plugin = name;
    if (withReseed) hooks.reseedNoise = [](StochasticToyProcessor<V>& p, std::uint32_t salt) { p.setSaltForTest(salt); };
    return hooks;
}

/// One noise note, 0.05..0.45 s; FULL (every rate). stochastic: the toy's flag, set by the caller.
Krate::TestSupport::ProbeScenario noiseScenario(const char* name) {
    Krate::TestSupport::ProbeScenario s;
    s.named(name).lasting(0.6).note(0.05, 69, 0.8f, 0.4);
    return s;
}

/// The bad rows of the rate check other than the seed rows.
std::vector<const Krate::TestSupport::ProbeRow*> badRateRows(const Rows& rows) {
    std::vector<const Krate::TestSupport::ProbeRow*> out;
    for (const auto& r : rows)
        if (r.check == "rate" && r.verdict == "bad") out.push_back(&r);
    return out;
}

}  // namespace

TEST_CASE("BlockRateProbe_SelfTest_Clean", "[block-rate][selftest]") {
    const auto rows = runEveryCheck<ToyKind::Clean>("selftest-clean");
    const std::size_t nonOk = Krate::TestSupport::countProbeRows(rows, "", "");
    std::printf("SELFTEST clean toy: %zu rows, %zu non-ok\n", rows.size(), nonOk);
    REQUIRE(rows.size() > 50u);
    REQUIRE(Krate::TestSupport::countProbeRows(rows, "block-null", "ok") > 0u);
    REQUIRE(Krate::TestSupport::countProbeRows(rows, "rate", "ok") > 0u);
    REQUIRE(nonOk == 0u);
}

TEST_CASE("BlockRateProbe_SelfTest_Blocky", "[block-rate][selftest]") {
    const auto rows = runEveryCheck<ToyKind::Blocky>("selftest-blocky");
    const std::size_t badNull = Krate::TestSupport::countProbeRows(rows, "block-null", "bad");
    const std::size_t badEvents = Krate::TestSupport::countProbeRows(rows, "event-out", "bad");
    const std::size_t badRate = Krate::TestSupport::countProbeRows(rows, "rate", "bad");
    std::printf("SELFTEST planted block defect: %zu bad block-null rows, %zu bad event-out rows, %zu bad rate rows\n",
                badNull, badEvents, badRate);
    REQUIRE(badNull > 0u);
    REQUIRE(badEvents > 0u);
    REQUIRE(badRate == 0u);
}

TEST_CASE("BlockRateProbe_SelfTest_Ratey", "[block-rate][selftest]") {
    const auto rows = runEveryCheck<ToyKind::Ratey>("selftest-ratey");
    const std::size_t badRate = Krate::TestSupport::countProbeRows(rows, "rate", "bad");
    const std::size_t badNull = Krate::TestSupport::countProbeRows(rows, "block-null", "bad");
    const bool pitch = hasBadMetric(rows, "rate", "pitch_cents");
    const bool release = hasBadMetric(rows, "rate", "release_ms");
    std::printf("SELFTEST planted rate defect: %zu bad rate rows (pitch %s, release %s), %zu bad block-null rows\n", badRate,
                pitch ? "seen" : "MISSED", release ? "seen" : "MISSED", badNull);
    REQUIRE(pitch);
    REQUIRE(release);
    REQUIRE(badNull == 0u);
}

TEST_CASE("BlockRateProbe_SelfTest_BaselineJudgement", "[block-rate][selftest]") {
    namespace TS = Krate::TestSupport;
    const std::string kCase = "jc";
    const std::string here = TS::BlockRateProbeDetail::kBaselineOsSuffix;
    const std::string foreign = here == "@windows" ? "@linux" : "@windows";

    const std::vector<TS::ProbeRow> rows{
        syntheticRow("s", "A", "bad"),         // unlisted -> unlisted
        syntheticRow("s", "B", "error"),       // unlisted -> unlisted
        syntheticRow("s", "C", "ok"),          // listed, now ok -> stale
        syntheticRow("s", "E", "bad"),         // listed -> tolerated
        syntheticRow("s", "F", "suspicious"),  // listed -> tolerated
        syntheticRow("s", "G", "suspicious"),  // unlisted -> allowed
        syntheticRow("s", "H", "bad"),         // listed only under another case -> unlisted
        syntheticRow("s", "I", "bad"),         // listed with a foreign OS suffix only -> unlisted
        syntheticRow("s", "J", "bad"),         // listed with this OS's suffix -> tolerated
        syntheticRow("s", "K", "ok"),          // duplicate key, worst bad, unlisted -> one unlisted
        syntheticRow("s", "K", "bad"),
        syntheticRow("s", "L", "bad"),         // duplicate key, worst bad, listed -> tolerated (not stale)
        syntheticRow("s", "L", "ok"),
        syntheticRow("a|b", "M", "bad"),       // '|' in the scenario -> '_' in the key, listed -> tolerated
        syntheticRow("c#d", "N", "bad"),       // '#' in the scenario -> '_' in the key, unlisted -> unlisted
    };
    const auto key = [&](const std::string& scenario, const std::string& config) {
        return TS::blockRateBaselineKey(kCase, syntheticRow(scenario, config, "bad"));
    };
    REQUIRE(key("a|b", "M") == "jc|a_b|block-null|M|residual_peak_db");
    REQUIRE(key("c#d", "N") == "jc|c_d|block-null|N|residual_peak_db");

    const std::vector<std::string> lines{
        "# a comment line",
        "",
        key("s", "C") + "  # BR-001",
        "jc|s|block-null|D|residual_peak_db  # listed, no row of this case has it",
        key("s", "E") + "  # BR-002",
        key("s", "F"),
        "other|s|block-null|H|residual_peak_db  # another case",
        "other|s|block-null|Z|residual_peak_db",
        key("s", "I") + " " + foreign + "  # fails on another OS only",
        key("s", "J") + " " + here + "  # fails on this OS only",
        key("s", "L"),
        "jc|a_b|block-null|M|residual_peak_db",
        "   ",
    };

    const TS::BaselineJudgement j = TS::judgeAgainstBaseline(rows, kCase, lines);
    std::vector<std::string> unlisted = j.unlistedKeys;
    std::sort(unlisted.begin(), unlisted.end());
    std::vector<std::string> stale = j.stale;
    std::sort(stale.begin(), stale.end());

    CHECK(j.rows == rows.size());
    CHECK(unlisted == std::vector<std::string>{key("c#d", "N"), key("s", "A"), key("s", "B"), key("s", "H"),
                                               key("s", "I"), key("s", "K")});
    CHECK(j.unlisted.size() == unlisted.size());
    CHECK(stale == std::vector<std::string>{key("s", "C"), "jc|s|block-null|D|residual_peak_db"});
    CHECK(j.tolerated == 5u);  // E, F, J, L, a|b
    // The rows `record` writes: every bad / error key (sorted, once each).
    CHECK(j.failingKeys == std::vector<std::string>{key("a|b", "M"), key("c#d", "N"), key("s", "A"), key("s", "B"),
                                                    key("s", "E"), key("s", "H"), key("s", "I"), key("s", "J"),
                                                    key("s", "K"), key("s", "L")});

    // An empty baseline: every failing key is unlisted, nothing is stale or tolerated.
    const TS::BaselineJudgement empty = TS::judgeAgainstBaseline(rows, kCase, {});
    CHECK(empty.unlistedKeys.size() == 10u);
    CHECK(empty.stale.empty());
    CHECK(empty.tolerated == 0u);

    // A listed key goes stale when every row reads at most kListedStaleFractionOfBar x its bar (value against bar,
    // not the verdict string); above that, a bad row, or a bar-less suspicious row keeps it tolerated.
    const auto barRow = [](const std::string& config, double value, double bar) {
        TS::ProbeRow r = syntheticRow("r", config, TS::BlockRateProbeDetail::verdictOf(std::fabs(value), bar));
        r.check = "rate";
        r.metric = "band_distance_db";
        r.value = value;
        r.bar = bar;
        return r;
    };
    const auto rateKey = [&](const std::string& config) { return TS::blockRateBaselineKey(kCase, barRow(config, 0.0, 1.0)); };
    const double staleAt = TS::BlockRateProbeDetail::kListedStaleFractionOfBar;
    const std::vector<TS::ProbeRow> barRows{
        barRow("P", 0.6 * 1.5, 1.5),   // listed, 0.6 x bar (suspicious) -> stale
        barRow("P", -0.2, 1.5),        //   and an ok row
        barRow("Q", -staleAt, 1.0),    // listed, exactly the stale fraction, negative -> stale
        barRow("R", 0.85 * 1.5, 1.5),  // listed, 0.85 x bar -> tolerated
        barRow("S", 0.6 * 1.5, 1.5),   // listed, one row 0.6 x bar, one 1.01 x bar (bad) -> tolerated
        barRow("S", 1.01 * 1.5, 1.5),
        [&] {                          // listed, bar-less suspicious row -> tolerated
            TS::ProbeRow r = barRow("T", 3.0, 0.0);
            r.verdict = "suspicious";
            return r;
        }(),
        [&] {                          // listed, suspicious with no value judged ("onset found at one rate only") -> tolerated
            TS::ProbeRow r = barRow("V", 0.0, 1.0);
            r.verdict = "suspicious";
            return r;
        }(),
        barRow("U", TS::BlockRateProbeDetail::kDeleteListedFractionOfBar * 1.5, 1.5),  // unlisted, 0.9 x bar -> allowed
    };
    REQUIRE(barRows[0].verdict == "suspicious");
    REQUIRE(barRows[3].verdict == "suspicious");
    REQUIRE(barRows[5].verdict == "bad");
    REQUIRE(barRows[8].verdict == "suspicious");
    const std::vector<std::string> barLines{rateKey("P") + "  # BR-010", rateKey("Q"), rateKey("R") + "  # BR-011 ruled 2026-12-02",
                                            rateKey("S"), rateKey("T"), rateKey("V")};
    const TS::BaselineJudgement b = TS::judgeAgainstBaseline(barRows, kCase, barLines);
    std::vector<std::string> barStale = b.stale;
    std::sort(barStale.begin(), barStale.end());
    CHECK(barStale == std::vector<std::string>{rateKey("P"), rateKey("Q")});
    CHECK(b.tolerated == 4u);  // R, S, T, V
    CHECK(b.unlistedKeys.empty());
    CHECK(b.failingKeys == std::vector<std::string>{rateKey("S")});
}

TEST_CASE("BlockRateProbe_SelfTest_BaselineModes", "[block-rate][selftest]") {
    namespace TS = Krate::TestSupport;
    const TempDir dir("krate-block-rate-baseline");
    auto hooks = toyHooks<ToyKind::Blocky>("selftest-blocky");
    hooks.baselineFile = dir.path() / "block_rate_baseline.txt";
    const std::filesystem::path lock = hooks.baselineFile.string() + ".lock";
    writeAll(hooks.baselineFile, "");

    const TS::BlockRateCase c{.check = TS::BlockRateCheck::BlockNull, .scenarios = {toyScenario()}, .name = "modes-null", .slice = {}};

    // record: one line per failing row, then the read-only judgement passes on that file.
    TS::checkBlockRateInvariance(hooks, c, TS::BlockRateBaselineMode::Record);
    REQUIRE_FALSE(std::filesystem::exists(lock));
    const std::string recorded = readAll(hooks.baselineFile);
    const std::vector<std::string> lines = readLines(hooks.baselineFile);
    std::printf("SELFTEST record: %zu baseline lines for the blocky toy's block-null case\n", lines.size());
    REQUIRE_FALSE(lines.empty());
    CHECK(recorded.find('\r') == std::string::npos);
    CHECK(std::is_sorted(lines.begin(), lines.end()));
    CHECK(std::adjacent_find(lines.begin(), lines.end()) == lines.end());
    for (const auto& l : lines) {
        INFO(l);
        CHECK(l.rfind("modes-null|toy|block-null|", 0) == 0);
        CHECK(l.ends_with("  # unassigned"));
    }
    TS::checkBlockRateInvariance(hooks, c, TS::BlockRateBaselineMode::ReadOnly);
    CHECK(readAll(hooks.baselineFile) == recorded);  // read-only never writes

    // shrink: removes exactly the stale line of this case, keeps another case's line, adds none.
    const std::string staleLine = "modes-null|toy|block-null|44.1k/999 vs 512|residual_peak_db  # unassigned";
    const std::string otherLine = "other-case|toy|block-null|44.1k/32 vs 512|residual_peak_db  # BR-999";
    std::string withExtras = recorded;
    withExtras += staleLine;
    withExtras += '\n';
    withExtras += otherLine;
    withExtras += '\n';
    writeAll(hooks.baselineFile, withExtras);
    TS::checkBlockRateInvariance(hooks, c, TS::BlockRateBaselineMode::Shrink);
    REQUIRE_FALSE(std::filesystem::exists(lock));
    std::vector<std::string> want = lines;
    want.push_back(otherLine);
    std::sort(want.begin(), want.end());
    CHECK(readLines(hooks.baselineFile) == want);
}

TEST_CASE("BlockRateProbe_SelfTest_Fingerprint", "[block-rate][selftest]") {
    namespace TS = Krate::TestSupport;
    const TempDir dir("krate-block-rate-fingerprint");
    const auto hooks = toyHooks<ToyKind::Clean>("selftest-clean");
    TS::writeReferenceFingerprint(hooks, {toyScenario()}, dir.path());

    const std::vector<std::string> lines = readLines(dir.path() / "selftest-clean-fingerprint.csv");
    REQUIRE(lines.size() == 2u);
    std::string header = "plugin,scenario,peak_db,rms_db,centroid_hz,tail_ms,latency_ms,pitch_hz";
    for (int b = 0; b < 24; ++b) {
        char name[16];
        std::snprintf(name, sizeof(name), ",band_%02d", b);
        header += name;
    }
    CHECK(lines[0] == header);
    const std::vector<std::string> f = csvFields(lines[1]);
    REQUIRE(f.size() == 8u + 24u);
    std::printf("SELFTEST fingerprint: %s\n", lines[1].c_str());
    CHECK(f[0] == "selftest-clean");
    CHECK(f[1] == "toy");
    CHECK(isNumber(f[2]));
    CHECK(isNumber(f[3]));
    CHECK(std::strtod(f[2].c_str(), nullptr) > -40.0);  // the toy plays at about -14 dBFS
    CHECK(isNumber(f[4]));
    CHECK(isNumber(f[6]));
    REQUIRE(isNumber(f[7]));  // one pitch window
    const double cents = 1200.0 * std::log2(std::strtod(f[7].c_str(), nullptr) / 220.0);
    CHECK(std::fabs(cents) < 3.0);
    for (std::size_t b = 0; b < 24; ++b) {
        INFO("band " << b << " = " << f[8 + b]);
        CHECK(isNumber(f[8 + b]));
    }
}

// ==============================================================================
// T1.2: the harness corrections, each pinned by a toy that plants what the correction must see
// ==============================================================================

TEST_CASE("BlockRateProbe_Harness_ReconfigureMoves", "[block-rate][selftest]") {
    namespace TS = Krate::TestSupport;
    const std::vector<TS::ProbeScenario> scenarios{reconfigureScenario()};
    const Rows stale = TS::runReconfigureStateChecks(toyHooks<ToyKind::StaleActivation>("harness-stale"), scenarios, "harness");
    const Rows clean = TS::runReconfigureStateChecks(toyHooks<ToyKind::Clean>("harness-clean"), scenarios, "harness");
    for (const char* config : {"44.1k/512 reactivate", "44.1k/512 setState after setup", "44.1k/512 keys held across deactivation"}) {
        const auto s = rowsWhere(stale, "reconfigure", config, "");
        const auto c = rowsWhere(clean, "reconfigure", config, "");
        printRows("stale", s);
        INFO(config);
        REQUIRE_FALSE(s.empty());
        CHECK(std::ranges::any_of(s, [](const TS::ProbeRow* r) { return r->verdict == "bad"; }));
        REQUIRE_FALSE(c.empty());
        CHECK(allOk(c));
    }
    const auto cleanReconfigure = rowsWhere(clean, "reconfigure", "", "");
    const auto cleanState = rowsWhere(clean, "state", "", "");
    printRows("clean", cleanReconfigure);
    printRows("clean", cleanState);
    // Four moves of rate or block, reactivate, setState after setup, keys held: audio, and the toy's output events.
    CHECK(rowsWhere(clean, "reconfigure", "", "residual_peak_db").size() == 7u);
    CHECK(rowsWhere(clean, "reconfigure", "", "mismatched_events").size() == 7u);
    CHECK(cleanState.size() == 5u);        // 44.1k vs 192k, and after each of the four rate / block moves
    CHECK(allOk(cleanReconfigure));
    CHECK(allOk(cleanState));
}

TEST_CASE("BlockRateProbe_Harness_OwedNoteOffs", "[block-rate][selftest]") {
    namespace TS = Krate::TestSupport;
    // reconfigureScenario leaves a key down at every cut (pitch 60 at the end of a whole render, 57 at the keys-held
    // cut): a re-activated OwesNoteOffs sends a NoteOff for it that a fresh instance does not (user ruling 2026-12-10).
    const std::vector<TS::ProbeScenario> scenarios{reconfigureScenario()};
    const auto hooks = toyHooks<ToyKind::OwesNoteOffs>("harness-owed");
    const auto eventRows = [&](OwedVariant v) {
        owedVariant() = v;
        Rows rows = TS::runReconfigureStateChecks(hooks, scenarios, "harness");
        owedVariant() = OwedVariant::AtZero;
        return rows;
    };
    {
        const Rows rows = eventRows(OwedVariant::AtZero);
        const auto ev = rowsWhere(rows, "reconfigure", "", "mismatched_events");
        printRows("owed at 0", ev);
        REQUIRE(ev.size() == 7u);
        CHECK(allOk(ev));
        CHECK(std::ranges::all_of(ev, [](const TS::ProbeRow* r) { return r->detail.starts_with("1 owed NoteOff"); }));
        const auto audio = rowsWhere(rows, "reconfigure", "", "residual_peak_db");
        CHECK(allOk(audio));
    }
    for (const OwedVariant v : {OwedVariant::AtSampleOne, OwedVariant::TwiceAtZero, OwedVariant::PlusNotSounding}) {
        const Rows rows = eventRows(v);
        const auto ev = rowsWhere(rows, "reconfigure", "", "mismatched_events");
        printRows("still counted", ev);
        INFO("variant " << static_cast<int>(v));
        REQUIRE(ev.size() == 7u);
        CHECK(std::ranges::all_of(ev, [](const TS::ProbeRow* r) { return r->verdict == "bad"; }));
    }
}

TEST_CASE("BlockRateProbe_Harness_FreshGetsSameState", "[block-rate][selftest]") {
    namespace TS = Krate::TestSupport;
    // toyScenario steps the gain at t = 0: a smoother that snaps after a setState and glides otherwise renders
    // differently unless the fresh reference received the same setState as the live instance (BR-229).
    const Rows rows = TS::runReconfigureStateChecks(toyHooks<ToyKind::SnapAfterSetState>("harness-snap"), {toyScenario()}, "harness");
    const auto reconfigure = rowsWhere(rows, "reconfigure", "", "");
    printRows("snap", reconfigure);
    REQUIRE(rowsWhere(rows, "reconfigure", "", "residual_peak_db").size() == 7u);
    CHECK(allOk(reconfigure));
}

TEST_CASE("BlockRateProbe_Harness_VolatileStateMask", "[block-rate][selftest]") {
    namespace TS = Krate::TestSupport;
    auto hooks = toyHooks<ToyKind::RandomTrailer>("harness-trailer");
    const Rows unmasked = TS::runReconfigureStateChecks(hooks, {toyScenario()}, "harness");
    hooks.maskVolatileState = [](std::string& bytes) {
        if (bytes.size() >= 16) std::fill(bytes.end() - 8, bytes.end(), '\0');
    };
    const Rows masked = TS::runReconfigureStateChecks(hooks, {toyScenario()}, "harness");
    const auto u = rowsWhere(unmasked, "state", "", "");
    const auto m = rowsWhere(masked, "state", "", "");
    printRows("unmasked", u);
    printRows("masked", m);
    REQUIRE_FALSE(u.empty());
    REQUIRE(m.size() == u.size());
    CHECK(std::ranges::all_of(u, [](const TS::ProbeRow* r) { return r->verdict == "bad"; }));
    CHECK(allOk(m));
}

TEST_CASE("BlockRateProbe_Harness_RateCutsAtItems", "[block-rate][selftest]") {
    namespace TS = Krate::TestSupport;
    // BLOCKY starts a note at the start of its block: at 512 the event lands 1.7 to 8.7 ms early, differently per rate.
    TS::ProbeScenario s;
    s.named("cuts").lasting(1.0).note(0.1, 57, 0.8f, 0.15).note(0.35, 60, 0.8f, 0.15).note(0.6, 64, 0.8f, 0.15);
    const Rows rows = TS::runRateChecks(toyHooks<ToyKind::Blocky>("harness-blocky"), {s}, "harness");
    const auto onsets = rowsWhere(rows, "rate", "", "onset_ms");
    const auto release = rowsWhere(rows, "rate", "", "release_ms");
    printRows("onset", onsets);
    printRows("release", release);
    REQUIRE(onsets.size() == 15u);  // three onsets at five rates
    REQUIRE_FALSE(release.empty());
    CHECK(allOk(onsets));
    CHECK(allOk(release));
}

TEST_CASE("BlockRateProbe_Harness_LowPitchEnvelope", "[block-rate][selftest]") {
    namespace TS = Krate::TestSupport;
    namespace D = TS::BlockRateProbeDetail;
    TS::ProbeScenario s;
    s.named("low").lasting(1.6).note(0.05, 33, 0.8f, 1.2).pitchedAt();  // A1, 55 Hz: a 110 Hz power ripple
    const auto hooks = toyHooks<ToyKind::Clean>("harness-low");
    // The trace over the sustain is flat once the window spans two periods of the fundamental.
    const D::Timeline tl = D::buildTimeline(s, D::kRefRate, {}, D::resolveParamInfo<BlockRateToyController>(""));
    const D::Render r = D::freshRender(hooks, s, tl, D::kRefRate, D::fixedPlan(512));
    const double w = D::envelopeWindowSeconds(s, true);
    const std::vector<double> tr = D::envelopeTrace(r, 0, w);
    double lo = 1e30;
    double hi = 0.0;
    for (auto k = static_cast<std::size_t>(0.3 * D::kTraceRate); k < static_cast<std::size_t>(1.0 * D::kTraceRate); ++k) {
        lo = std::min(lo, tr[k]);
        hi = std::max(hi, tr[k]);
    }
    const double ripple = hi > 0.0 ? (hi - lo) / hi : 1.0;
    std::printf("SELFTEST low pitch: window %.4f s, sustain ripple %.4f\n", w, ripple);
    CHECK(ripple < 0.05);
    const Rows rows = TS::runRateChecks(hooks, {s}, "harness");
    const auto attack = rowsWhere(rows, "rate", "", "attack_ms");
    const auto decay = rowsWhere(rows, "rate", "", "decay_ms");
    printRows("attack", attack);
    printRows("decay", decay);
    REQUIRE(attack.size() == 5u);
    CHECK(allOk(attack));
    CHECK(allOk(decay));
}

/// A 440 Hz tone with a 100 ms plateau: four Hann bursts of 100 ms, 50 ms apart (22 cycles: in phase), whose sum is
/// flat between 70 and 220 ms. Burst k's amplitude is 0.4 x (1 + tilt x k / 3).
static Krate::TestSupport::ProbeScenario plateauBurstScenario(double tilt) {
    namespace TS = Krate::TestSupport;
    std::vector<TS::ProbeScenario::InputFn> parts;
    parts.reserve(4);
    for (int k = 0; k < 4; ++k)
        parts.push_back(TS::ProbeSignals::toneBurst(440.0, 0.02 + 0.05 * k, 0.1, 0.4 * (1.0 + tilt * k / 3.0)));
    TS::ProbeScenario s;
    // The render ends before the toy's first echo (300 ms after the first burst).
    s.named("burst-decay")
        .lasting(0.31)
        .input([parts](int bus, int ch, double t) {
            float v = 0.0f;
            for (const auto& p : parts) v += p(bus, ch, t);
            return v;
        }, 0.27)
        .onsetAt(0.02);
    return s;
}

TEST_CASE("BlockRateProbe_Harness_BurstRippleDecay", "[block-rate][selftest]") {
    namespace TS = Krate::TestSupport;
    namespace D = TS::BlockRateProbeDetail;
    // RULE-1210: a 440 Hz tone's power ripples at 880 Hz (1.136 ms). Two renders whose levels differ by 0.01 dB (the
    // second rises by 0.01 dB across its plateau) must measure the same decay: its anchor is no ripple crest.
    const auto hooks = toyHooks<ToyKind::EchoDelay>("harness-burst-decay");
    const auto features = [&hooks](const TS::ProbeScenario& s) {
        const D::Timeline tl = D::buildTimeline(s, D::kRefRate, {}, D::resolveParamInfo<BlockRateToyController>(""));
        return D::extractFeatures(D::freshRender(hooks, s, tl, D::kRefRate, D::fixedPlan(512)), s);
    };
    const D::Features flat = features(plateauBurstScenario(0.0));
    const D::Features tilted = features(plateauBurstScenario(std::pow(10.0, 0.01 / 20.0) - 1.0));
    std::printf("SELFTEST plateau decay: peak %+.5f dB, decay %.4f ms (flat %.4f ms)\n", tilted.peakDb - flat.peakDb,
                tilted.decayMs, flat.decayMs);
    REQUIRE(flat.decayMs > 0.0);
    REQUIRE(tilted.decayMs > 0.0);
    REQUIRE(std::fabs(tilted.peakDb - flat.peakDb) <= 0.0101);
    CHECK(std::fabs(tilted.decayMs - flat.decayMs) < 0.1);
}

TEST_CASE("BlockRateProbe_Harness_BurstRippleOnsets", "[block-rate][selftest]") {
    namespace TS = Krate::TestSupport;
    namespace S = TS::ProbeSignals;
    namespace D = TS::BlockRateProbeDetail;
    // RULE-1210: a 1000 / 660 / 330 Hz burst phrase (Iterum's preset phrase), the input itself sampled at each rate.
    // The 660 and 330 Hz bursts rise slowly (3 s Hann), so their onsets are first crossings on rippled slopes; they
    // must agree across rates at eight phases of the ripple against the slope (the bursts shifted by 1/8 of 1.515 ms).
    constexpr double kLen = 3.0;
    constexpr int kVariants = 8;
    for (int variant = 0; variant < kVariants; ++variant) {
        const double d = 0.001515 * variant / kVariants;
        const auto b0 = S::toneBurst(1000.0, 0.05, 0.02, 0.5);
        const auto b1 = S::toneBurst(660.0, 0.10 + d, kLen, 0.35);
        const auto b2 = S::toneBurst(330.0, 0.15 + kLen + d, kLen, 0.4);
        TS::ProbeScenario s;
        s.named("burst-onsets")
            .lasting(0.4 + kLen + d)
            .input([b0, b1, b2](int bus, int ch, double t) { return b0(bus, ch, t) + b1(bus, ch, t) + b2(bus, ch, t); },
                   0.15 + 2.0 * kLen + d)
            .onsetAt(0.05)
            .onsetAt(0.10 + d)
            .onsetAt(0.15 + kLen + d);
        std::vector<std::pair<double, D::Features>> at;
        for (const double rate : {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
            D::Render r;
            r.sampleRate = rate;
            r.mainChannels = 2;
            const auto n = static_cast<std::size_t>(std::llround(s.duration * rate));
            r.channels.assign(2, std::vector<float>(n, 0.0f));
            for (std::size_t i = 0; i < n; ++i)
                for (std::size_t c = 0; c < 2; ++c)
                    r.channels[c][i] = s.inputSignal(0, static_cast<int>(c), static_cast<double>(i) / rate);
            at.emplace_back(rate, D::extractFeatures(r, s));
        }
        const auto& ref = at.front().second;
        REQUIRE(ref.onsetsMs.size() == 3u);
        for (std::size_t i = 1; i < at.size(); ++i) {
            const auto& f = at[i].second;
            REQUIRE(f.onsetsMs.size() == 3u);
            for (std::size_t k = 1; k < 3; ++k) {
                std::printf("SELFTEST burst onset[%zu] variant %d %.1f Hz: %+.4f ms (44.1k %.4f ms)\n", k, variant,
                            at[i].first, f.onsetsMs[k] - ref.onsetsMs[k], ref.onsetsMs[k]);
                INFO("variant " << variant << ", rate " << at[i].first << ", onset " << k);
                REQUIRE(ref.onsetsMs[k] >= 0.0);
                CHECK(std::fabs(f.onsetsMs[k] - ref.onsetsMs[k]) < 0.1);
            }
        }
    }
}

TEST_CASE("BlockRateProbe_Harness_Echoes", "[block-rate][selftest]") {
    namespace TS = Krate::TestSupport;
    namespace D = TS::BlockRateProbeDetail;
    TS::ProbeScenario s;
    s.named("echo").lasting(1.6).input(TS::ProbeSignals::toneBurst(1000.0, 0.1, 0.03, 0.5), 0.13).onsetAt(0.1).withEchoes(0.300);
    const auto hooks = toyHooks<ToyKind::EchoDelay>("harness-echo");
    {
        const D::Timeline tl = D::buildTimeline(s, D::kRefRate, {}, D::resolveParamInfo<BlockRateToyController>(""));
        const D::Features f = D::extractFeatures(D::freshRender(hooks, s, tl, D::kRefRate, D::fixedPlan(512)), s);
        std::string echoes;
        for (const double e : f.echoesMs) echoes += D::fmt(e, 6) + " ";
        std::printf("SELFTEST echoes at 44.1k: %s\n", echoes.c_str());
        REQUIRE(f.echoesMs.size() >= 3u);
        for (std::size_t k = 0; k < 3; ++k) CHECK(std::fabs(f.echoesMs[k] - 300.0 * static_cast<double>(k + 1)) <= 2.0);
    }
    const Rows rows = TS::runRateChecks(hooks, {s}, "harness");
    for (std::size_t k = 0; k < 3; ++k) {
        const auto e = rowsWhere(rows, "rate", "", "echo_ms[" + std::to_string(k) + "]");
        printRows("echo", e);
        INFO("echo " << k);
        CHECK(e.size() == 5u);
        CHECK(allOk(e));
    }
    const Rows ratey = TS::runRateChecks(toyHooks<ToyKind::EchoDelayRatey>("harness-echo-ratey"), {s}, "harness");
    const auto at96 = rowsWhere(ratey, "rate", "96k vs 44.1k", "echo_ms");
    printRows("ratey 96k", at96);
    CHECK(std::ranges::any_of(at96, [](const TS::ProbeRow* r) { return r->verdict == "bad"; }));
    // The delay unknown: no echo is judged.
    TS::ProbeScenario unknown = s;
    unknown.named("echo-unknown").withEchoes();
    const Rows unknownRows = TS::runRateChecks(hooks, {unknown}, "harness");
    const auto na = rowsWhere(unknownRows, "rate", "", "echo_ms");
    printRows("unknown delay", na);
    REQUIRE(na.size() == 5u);
    CHECK(allNa(na));
}

TEST_CASE("BlockRateProbe_Harness_ModulationStrength", "[block-rate][selftest]") {
    namespace TS = Krate::TestSupport;
    namespace D = TS::BlockRateProbeDetail;
    {
        std::vector<double> sine(1500);
        for (std::size_t i = 0; i < sine.size(); ++i)
            sine[i] = 1.0 + 0.5 * std::sin(2.0 * std::numbers::pi * 4.0 * static_cast<double>(i) / 1000.0);
        double strength = 0.0;
        const double hz = D::modulationRate(sine, 1000.0, &strength);
        std::printf("SELFTEST 4 Hz sine trace: %.4f Hz, strength %.4f\n", hz, strength);
        CHECK(strength >= 0.9);
        CHECK(std::fabs(hz - 4.0) <= 0.04);
        std::vector<double> white(1500);
        std::uint64_t z = 0x2545F4914F6CDD1Dull;
        for (auto& x : white) {
            z ^= z << 13; z ^= z >> 7; z ^= z << 17;
            x = static_cast<double>(z >> 11) * (1.0 / 9007199254740992.0);
        }
        double whiteStrength = 1.0;
        static_cast<void>(D::modulationRate(white, 1000.0, &whiteStrength));
        std::printf("SELFTEST white trace: strength %.4f\n", whiteStrength);
        CHECK(whiteStrength < 0.5);
    }
    TS::ProbeScenario lfo;
    lfo.named("lfo").lasting(2.0).note(0.05, 57, 0.8f, 1.9).pitchedAt(220.0).isModulated(4.0, 0.3, 1.8);
    const Rows lfoRows = TS::runRateChecks(toyHooks<ToyKind::LevelLfo>("harness-lfo"), {lfo}, "harness");
    const auto level = rowsWhere(lfoRows, "rate", "", "mod_rate_level_hz");
    printRows("lfo", level);
    std::vector<const TS::ProbeRow*> judged;
    std::vector<const TS::ProbeRow*> definition;
    for (const auto* r : level) {
        if (r->metric == "mod_rate_level_hz") judged.push_back(r);
        if (r->metric == "mod_rate_level_hz_vs_definition") definition.push_back(r);
    }
    REQUIRE(judged.size() == 5u);
    CHECK(allOk(judged));
    CHECK(std::ranges::none_of(judged, [](const TS::ProbeRow* r) { return r->detail.starts_with("n/a"); }));
    REQUIRE(definition.size() == 1u);
    CHECK(definition.front()->config == "44.1k vs definition");
    CHECK(definition.front()->verdict == "ok");
    TS::ProbeScenario noise = lfo;
    noise.named("noise").isModulated(0.0, 0.3, 1.8);
    const Rows noiseAll = TS::runRateChecks(toyHooks<ToyKind::NoiseLevel>("harness-noise"), {noise}, "harness");
    const auto noiseRows = rowsWhere(noiseAll, "rate", "", "mod_rate");
    printRows("noise", noiseRows);
    REQUIRE_FALSE(noiseRows.empty());
    CHECK(allNa(noiseRows));
}

TEST_CASE("BlockRateProbe_Harness_CentroidDefinitionRate", "[block-rate][selftest]") {
    // T9.5: the centroid trace is judged against its own declared rate: a level at 8 Hz and a centroid at 2 Hz, both
    // declared, both definition rows ok; with only the level rate declared the centroid row is judged against it.
    namespace TS = Krate::TestSupport;
    TS::ProbeScenario both;
    both.named("lfo2").lasting(2.0).note(0.05, 57, 0.8f, 1.9).pitchedAt(220.0).isModulated(8.0, 0.3, 1.8).centroidModulatedAt(2.0);
    const Rows rows = TS::runRateChecks(toyHooks<ToyKind::LevelAndPitchLfo>("harness-lfo2"), {both}, "harness");
    const auto levelDef = rowsWhere(rows, "rate", "44.1k vs definition", "mod_rate_level_hz_vs_definition");
    const auto centroidDef = rowsWhere(rows, "rate", "44.1k vs definition", "mod_rate_centroid_hz_vs_definition");
    printRows("level definition", levelDef);
    printRows("centroid definition", centroidDef);
    REQUIRE(levelDef.size() == 1u);
    REQUIRE(centroidDef.size() == 1u);
    CHECK(levelDef.front()->verdict == "ok");
    CHECK(centroidDef.front()->verdict == "ok");
    TS::ProbeScenario levelOnly = both;
    levelOnly.named("lfo2-level-only").centroidModulatedAt(0.0);
    const Rows rows2 = TS::runRateChecks(toyHooks<ToyKind::LevelAndPitchLfo>("harness-lfo2"), {levelOnly}, "harness");
    const auto centroidDef2 = rowsWhere(rows2, "rate", "44.1k vs definition", "mod_rate_centroid_hz_vs_definition");
    REQUIRE(centroidDef2.size() == 1u);
    CHECK(centroidDef2.front()->verdict == "bad");
}

TEST_CASE("BlockRateProbe_Harness_OnsetAndPeak", "[block-rate][selftest]") {
    namespace TS = Krate::TestSupport;
    namespace D = TS::BlockRateProbeDetail;
    {
        // A full-scale sine at fs/4, 45 degrees: every sample is +-0.7071 (-3.01 dBFS), the waveform peaks at 0 dBFS.
        D::Render r;
        r.sampleRate = 44100.0;
        r.mainChannels = 2;
        r.channels.assign(2, std::vector<float>(4410));
        for (std::size_t i = 0; i < 4410; ++i) {
            const double x = std::sin(0.5 * std::numbers::pi * static_cast<double>(i) + 0.25 * std::numbers::pi);
            r.channels[0][i] = r.channels[1][i] = static_cast<float>(x);
        }
        TS::ProbeScenario s;
        s.named("fs4").lasting(0.1).allowSilence();
        const D::Features f = D::extractFeatures(r, s);
        std::printf("SELFTEST true peak of the fs/4 sine: %.4f dBFS\n", f.peakDb);
        CHECK(std::fabs(f.peakDb) <= 0.1);
    }
    TS::ProbeScenario s;
    s.named("overlap").lasting(1.0).note(0.1, 57, 0.8f, 0.5).note(0.109, 64, 0.8f, 0.5).pitchedAt(220.0);
    const auto hooks = toyHooks<ToyKind::Clean>("harness-onset");
    for (const double sr : {44100.0, 96000.0}) {
        const D::Timeline tl = D::buildTimeline(s, sr, {}, D::resolveParamInfo<BlockRateToyController>(""));
        const D::Features f = D::extractFeatures(D::freshRender(hooks, s, tl, sr, D::cutPlan(512)), s);
        for (const double o : f.onsetsMs) {
            INFO(sr << " Hz onset " << o);
            CHECK((o <= D::kNa || o >= 0.0));
        }
    }
    const Rows rows = TS::runRateChecks(hooks, {s}, "harness");
    const auto onsets = rowsWhere(rows, "rate", "", "onset_ms");
    printRows("onset", onsets);
    REQUIRE_FALSE(onsets.empty());
    CHECK(std::ranges::none_of(onsets, [](const TS::ProbeRow* r) { return r->detail.find("found at one rate only") != std::string::npos; }));
    CHECK(allOk(onsets));
}

TEST_CASE("BlockRateProbe_Harness_FullLengthSmallBlocks", "[block-rate][selftest]") {
    namespace TS = Krate::TestSupport;
    // LATEBLOCKY is exact for 1.1 s; the step at 1.3 s comes a call late.
    TS::ProbeScenario s;
    s.named("late").lasting(2.0).note(0.05, 57, 0.8f, 1.8).param(1.3, kToyGainId, 0.2).pitchedAt(220.0);
    const Rows rows = TS::runBlockNullChecks(toyHooks<ToyKind::LateBlocky>("harness-late"), {s}, "harness");
    for (const char* config : {"44.1k/1 vs 512", "44.1k/2 vs 512"}) {
        const auto r = rowsWhere(rows, "block-null", config, "residual_peak_db");
        printRows("late", r);
        INFO(config);
        REQUIRE(r.size() == 1u);
        CHECK(r.front()->verdict == "bad");
        CHECK(firstOverSample(r.front()->detail) > std::llround(1.1 * 44100.0));
    }
}

TEST_CASE("BlockRateProbe_Harness_TailPastRender", "[block-rate][selftest]") {
    namespace TS = Krate::TestSupport;
    TS::ProbeScenario s;
    s.named("long-tail").lasting(2.0).note(0.1, 57, 0.8f, 0.5).pitchedAt(220.0);
    const Rows rows = TS::runRateChecks(toyHooks<ToyKind::LongTail>("harness-tail"), {s}, "harness");
    const auto tail = rowsWhere(rows, "rate", "", "tail_minus60_ms");
    printRows("tail", tail);
    REQUIRE(tail.size() == 5u);
    CHECK(allNa(tail));
}

// T9.3: tail_minus60_ms is read at sample resolution (interpolated between the 10 kHz trace samples), not at the trace
// step of 0.1 ms. Two exponential tails of about 1.8 ms whose -60 dB crossings differ by 0.03 ms straddle a trace step.
TEST_CASE("BlockRateProbe_Harness_TailResolution", "[block-rate][selftest]") {
    namespace TS = Krate::TestSupport;
    namespace D = TS::BlockRateProbeDetail;
    constexpr double sr = 44100.0;
    constexpr double noteEnd = 0.2;
    TS::ProbeScenario s;
    s.named("tail-res").lasting(0.4).note(0.1, 57, 0.8f, 0.1);
    s.envWindow = 1.0 / sr;
    const auto tailOf = [&](double tailMs) {
        const double tau = tailMs * 1e-3 / std::log(1000.0);
        D::Render r;
        r.sampleRate = sr;
        r.mainChannels = 1;
        std::vector<float> ch(static_cast<std::size_t>(0.4 * sr), 0.0f);
        for (std::size_t i = 0; i < ch.size(); ++i) {
            const double t = static_cast<double>(i) / sr;
            if (t >= 0.1 && t < noteEnd) ch[i] = 1.0f;
            else if (t >= noteEnd) ch[i] = static_cast<float>(std::exp(-(t - noteEnd) / tau));
        }
        r.channels.push_back(std::move(ch));
        return D::extractFeatures(r, s, true).tailMs;
    };
    const double a = tailOf(1.78);
    const double b = tailOf(1.81);
    INFO("tail A " << a << " ms, tail B " << b << " ms");
    CHECK(std::abs(b - a) < 0.05);
    CHECK(std::abs(a - 1.78) < 0.05);
    CHECK(std::abs(b - 1.81) < 0.05);
}

// T9.4 (RULE-1210-OPEN-MODULATED-RELEASE, ruling (a), 2026-12-11): a 220 Hz tone amplitude-modulated at 5 Hz, depth 1
// (the LFO keeps running), released with a decay that reaches -20 dB 300 ms after the note-off. Two renders whose
// note-offs lie 0.1 ms apart, on either side of the point where the raw trace's -20 dB crossing moves from this LFO
// trough to the next: for a scenario declared modulated, release_ms is read on the trace smoothed over one declared
// modulation period, so a trough does not decide it.
TEST_CASE("BlockRateProbe_Harness_ModulatedRelease", "[block-rate][selftest]") {
    namespace TS = Krate::TestSupport;
    namespace D = TS::BlockRateProbeDetail;
    constexpr double sr = 44100.0;
    constexpr double kOn = 0.1;
    constexpr double kLfoHz = 5.0;
    constexpr double kCarrierHz = 220.0;  // MIDI 57: the envelope window is two of its periods
    const auto releaseOf = [&](double noteOff) {
        TS::ProbeScenario s;
        s.named("mod-release").lasting(2.0).note(kOn, 57, 0.8f, noteOff - kOn).isModulated(kLfoHz, 0.3, noteOff);
        D::Render r;
        r.sampleRate = sr;
        r.mainChannels = 1;
        std::vector<float> ch(static_cast<std::size_t>(2.0 * sr), 0.0f);
        for (std::size_t i = 0; i < ch.size(); ++i) {
            const double t = static_cast<double>(i) / sr;
            if (t < kOn) continue;
            const double lfo = 0.5 * (1.0 - std::cos(2.0 * std::numbers::pi * kLfoHz * (t - kOn)));
            const double decay = t < noteOff ? 1.0 : std::pow(10.0, -(t - noteOff) / 0.3);
            ch[i] = static_cast<float>(0.5 * lfo * decay * std::sin(2.0 * std::numbers::pi * kCarrierHz * t));
        }
        r.channels.push_back(std::move(ch));
        return D::extractFeatures(r, s, true).releaseMs;
    };
    // On the raw trace the first note-off crosses -20 dB in this trough (7.9 ms), the second only near the next one
    // (203 ms): measured with today's definition on the audited probe.
    const double a = releaseOf(1.0965);
    const double b = releaseOf(1.0966);
    INFO("release A " << a << " ms, release B " << b << " ms");
    REQUIRE(a >= 0.0);
    REQUIRE(b >= 0.0);
    CHECK(std::abs(b - a) < 1.0);
}

// ---- T9.50 (RULE-1211-PROBE-CROSSING-STRADDLE): a crossing-time row is judged on the gap between the two renders'
// crossing bands (+-0.1 dB around the nominal level) when the level guard passes (the 20 ms smoothed envelopes agree
// within 0.25 dB rms over the metric's interval), else on the nominal difference. Renders built directly at 44.1 and
// 48 kHz: a tone of `hz` whose level follows the piecewise-linear dB envelope `points` (silent before the first point,
// the last level after the last point), plus `gainDb(t)`.
namespace {
using DbPoints = std::vector<std::pair<double, double>>;  // (s, dB)

double envelopeDb(const DbPoints& points, double t) {
    if (t < points.front().first) return -300.0;
    for (std::size_t i = 1; i < points.size(); ++i) {
        if (t < points[i].first) {
            const double u = (t - points[i - 1].first) / (points[i].first - points[i - 1].first);
            return points[i - 1].second + u * (points[i].second - points[i - 1].second);
        }
    }
    return points.back().second;
}

Krate::TestSupport::BlockRateProbeDetail::Render crossingRender(double rate, double seconds, double hz, const DbPoints& points,
                                                                const std::function<double(double)>& gainDb) {
    Krate::TestSupport::BlockRateProbeDetail::Render r;
    r.sampleRate = rate;
    r.mainChannels = 1;
    std::vector<float> ch(static_cast<std::size_t>(std::llround(seconds * rate)), 0.0f);
    for (std::size_t i = 0; i < ch.size(); ++i) {
        const double t = static_cast<double>(i) / rate;
        const double a = 0.5 * std::pow(10.0, (envelopeDb(points, t) + gainDb(t)) / 20.0);
        ch[i] = static_cast<float>(a * std::sin(2.0 * std::numbers::pi * hz * t));
    }
    r.channels.push_back(std::move(ch));
    return r;
}

struct CrossingCase {
    double nominal = 0.0;  // here - 44.1k (ms)
    double bar = 0.0;
    std::string nominalVerdict, judgedVerdict, detail;
};

/// The row `metric` of a 44.1 kHz render of `ref` against a 48 kHz render of `here` (gain `hereGainDb`).
CrossingCase crossingCase(const Krate::TestSupport::ProbeScenario& s, double hz, const DbPoints& ref, const DbPoints& here,
                          const std::function<double(double)>& hereGainDb, const std::string& metric) {
    namespace D = Krate::TestSupport::BlockRateProbeDetail;
    const auto none = [](double) { return 0.0; };
    const D::Features fr = D::extractFeatures(crossingRender(44100.0, s.duration, hz, ref, none), s, true);
    const D::Features f = D::extractFeatures(crossingRender(48000.0, s.duration, hz, here, hereGainDb), s, true);
    double a = -1.0;
    double b = -1.0;
    double bar = 1.0;
    if (metric == "release_ms") { a = fr.releaseMs; b = f.releaseMs; bar = std::max(0.02 * a, 1.0); }
    else if (metric == "decay_ms") { a = fr.decayMs; b = f.decayMs; bar = std::max(0.02 * a, 1.0); }
    else if (metric == "onset_ms[0]") { a = fr.onsetsMs.at(0); b = f.onsetsMs.at(0); }
    REQUIRE(a >= 0.0);
    REQUIRE(b >= 0.0);
    const D::CrossingJudgement j = D::judgeCrossing(fr, f, metric, b - a);
    CrossingCase c{.nominal = b - a,
                   .bar = bar,
                   .nominalVerdict = D::verdictOf(std::fabs(b - a), bar),
                   .judgedVerdict = D::verdictOf(std::fabs(j.value), bar),
                   .detail = j.detail};
    std::printf("SELFTEST crossing %s: nominal %+.4f ms (44.1k %.4f ms), bar %.4f ms, judged %+.4f -> %s; %s\n",
                metric.c_str(), c.nominal, a, bar, j.value, c.judgedVerdict.c_str(), j.detail.c_str());
    return c;
}

// A release that falls 19.5 dB in 10 ms, then 0.02 dB/ms through the -20 dB point, then fast: the release lasts about
// 35 ms (bar 1 ms) and a 0.05 dB level difference moves its crossing by 2.5 ms.
Krate::TestSupport::ProbeScenario crossingReleaseScenario() {
    Krate::TestSupport::ProbeScenario s;
    s.named("crossing-release").lasting(0.6).note(0.05, 60, 0.8f, 0.25);
    s.envWindow = 0.002;  // four periods of the 1 kHz tone's power ripple
    return s;
}
DbPoints crossingRelease(double delay) {
    return {{0.05, -120.0}, {0.055, 0.0}, {0.3 + delay, 0.0}, {0.31 + delay, -19.5}, {0.36 + delay, -20.5},
            {0.37 + delay, -60.0}, {0.38 + delay, -120.0}};
}
}  // namespace

TEST_CASE("BlockRateProbe_Harness_CrossingStraddle", "[block-rate][selftest]") {
    // The release part 0.05 dB higher at 48 kHz: the nominal crossing moves by 2.5 ms (above the bar), the bands overlap
    // and the level guard reads 0.05 dB: the same render, so the row is ok.
    const auto up = [](double t) { return t >= 0.3 ? 0.05 : 0.0; };
    const CrossingCase c = crossingCase(crossingReleaseScenario(), 1000.0, crossingRelease(0.0), crossingRelease(0.0), up,
                                        "release_ms");
    REQUIRE(c.nominalVerdict == "bad");
    CHECK(c.judgedVerdict == "ok");
}

TEST_CASE("BlockRateProbe_Harness_CrossingRealShift", "[block-rate][selftest]") {
    // The same release 3 ms (3 x its bar) later, the same level before note-off: the bands still overlap, but the level at
    // fixed times differs on the slopes, the guard fails and the row stays bad.
    const auto none = [](double) { return 0.0; };
    const CrossingCase c = crossingCase(crossingReleaseScenario(), 1000.0, crossingRelease(0.0), crossingRelease(0.003), none,
                                        "release_ms");
    REQUIRE(c.nominalVerdict == "bad");
    CHECK(c.judgedVerdict == "bad");
}

TEST_CASE("BlockRateProbe_Harness_CrossingLevelStep", "[block-rate][selftest]") {
    // A decay through 0.5 x peak at 0.02 dB/ms, then a long -10 dB shelf. At 48 kHz the decay is 0.05 dB higher (the
    // crossing moves by 2.5 ms, inside the bands) and the shelf 0.5 dB higher: a level change over the decay interval,
    // so the guard fails and the row stays bad.
    namespace TS = Krate::TestSupport;
    TS::ProbeScenario s;
    s.named("crossing-decay").lasting(0.6).note(0.05, 60, 0.8f, 0.4);
    s.envWindow = 0.002;
    const DbPoints env{{0.05, -120.0}, {0.055, 0.0}, {0.075, 0.0}, {0.085, -5.5}, {0.135, -6.5},
                       {0.14, -10.0}, {0.44, -10.0}, {0.45, -120.0}};
    const auto step = [](double t) {
        if (t < 0.075) return 0.0;
        return t < 0.137 ? 0.05 : 0.5;
    };
    const CrossingCase c = crossingCase(s, 1000.0, env, env, step, "decay_ms");
    REQUIRE(c.nominalVerdict == "bad");
    CHECK(c.judgedVerdict == "bad");
}

TEST_CASE("BlockRateProbe_Harness_CrossingOnset", "[block-rate][selftest]") {
    // A 330 Hz tone that jumps to -20.5 dB, rises at 0.05 dB/ms through -20 dB (10 % of the local peak), then to 0 dB.
    // A 0.1 dB higher rise moves the onset by 2 ms inside the bands (ok); the onset 3 ms later stays bad.
    namespace TS = Krate::TestSupport;
    TS::ProbeScenario s;
    s.named("crossing-onset").lasting(0.8).note(0.05, 60, 0.8f, 0.55);
    s.envWindow = 2.0 / 330.0;
    const auto onset = [](double delay) {
        return DbPoints{{0.05 + delay, -120.0}, {0.052 + delay, -20.5}, {0.072 + delay, -19.5}, {0.075 + delay, 0.0},
                        {0.6, 0.0}, {0.62, -120.0}};
    };
    const auto none = [](double) { return 0.0; };
    const auto up = [](double t) { return t < 0.073 ? 0.1 : 0.0; };
    const CrossingCase straddle = crossingCase(s, 330.0, onset(0.0), onset(0.0), up, "onset_ms[0]");
    REQUIRE(straddle.nominalVerdict == "bad");
    CHECK(straddle.judgedVerdict == "ok");
    const CrossingCase shift = crossingCase(s, 330.0, onset(0.0), onset(0.003), none, "onset_ms[0]");
    REQUIRE(shift.nominalVerdict == "bad");
    CHECK(shift.judgedVerdict == "bad");
}

// T7.6 (user ruling, 2026-12-10): release_ms and tail_minus60_ms are n/a when the level at note-off is below the
// audibility floor of -100 dBFS on the envelope trace. The toy's sustain is a sine of amplitude 0.2 x gain (RMS
// 0.1414 x gain): gain 2e-5 sits at -111 dBFS, gain 1e-4 at -97 dBFS.
TEST_CASE("BlockRateProbe_Harness_ReleaseFloor", "[block-rate][selftest]") {
    namespace TS = Krate::TestSupport;
    const auto scenario = [](const char* name, double gain) {
        TS::ProbeScenario s;
        s.named(name).lasting(1.0).param(0.0, kToyGainId, gain).note(0.05, 57, 0.8f, 0.5);
        return s;
    };
    const auto hasDetail = [](const std::vector<const TS::ProbeRow*>& rows, const std::string& text) {
        return std::ranges::all_of(rows, [&](const TS::ProbeRow* r) { return r->detail.find(text) != std::string::npos; });
    };
    SECTION("below the floor at every rate: release and tail are n/a") {
        const Rows rows = TS::runRateChecks(toyHooks<ToyKind::Clean>("harness-quiet"), {scenario("quiet-off", 2e-5)}, "harness");
        const auto release = rowsWhere(rows, "rate", "", "release_ms");
        const auto tail = rowsWhere(rows, "rate", "", "tail_minus60_ms");
        printRows("quiet release", release);
        printRows("quiet tail", tail);
        REQUIRE(release.size() == 5u);
        REQUIRE(tail.size() == 5u);
        CHECK(allNa(release));
        CHECK(allNa(tail));
        CHECK(hasDetail(release, "below -100 dBFS"));
        CHECK(hasDetail(tail, "below -100 dBFS"));
    }
    SECTION("just above the floor: both are measured and compared as before") {
        const Rows rows = TS::runRateChecks(toyHooks<ToyKind::Clean>("harness-audible"), {scenario("audible-off", 1e-4)}, "harness");
        const auto release = rowsWhere(rows, "rate", "", "release_ms");
        const auto tail = rowsWhere(rows, "rate", "", "tail_minus60_ms");
        printRows("audible release", release);
        printRows("audible tail", tail);
        REQUIRE(release.size() == 5u);
        REQUIRE(tail.size() == 5u);
        CHECK(allOk(release));
        CHECK(allOk(tail));
        CHECK(std::ranges::none_of(release, [](const TS::ProbeRow* r) { return r->detail.starts_with("n/a"); }));
        CHECK(std::ranges::none_of(tail, [](const TS::ProbeRow* r) { return r->detail.starts_with("n/a"); }));
        CHECK(hasDetail(release, "ms at 44.1k"));
        CHECK(hasDetail(tail, "ms at 44.1k"));
    }
    SECTION("above the floor at 44.1 kHz only: release and tail are suspicious, never a silent pass") {
        const Rows rows =
            TS::runRateChecks(toyHooks<ToyKind::QuietAboveRef>("harness-straddle"), {scenario("straddle-off", 1e-4)}, "harness");
        const auto release = rowsWhere(rows, "rate", "", "release_ms");
        const auto tail = rowsWhere(rows, "rate", "", "tail_minus60_ms");
        printRows("straddle release", release);
        printRows("straddle tail", tail);
        REQUIRE(release.size() == 5u);
        REQUIRE(tail.size() == 5u);
        const auto suspicious = [](const std::vector<const TS::ProbeRow*>& rs) {
            return std::ranges::all_of(rs, [](const TS::ProbeRow* r) { return r->verdict == "suspicious"; });
        };
        CHECK(suspicious(release));
        CHECK(suspicious(tail));
        CHECK(hasDetail(release, "level at note-off below -100 dBFS at one rate only"));
        CHECK(hasDetail(tail, "level at note-off below -100 dBFS at one rate only"));
    }
}

TEST_CASE("BlockRateProbe_Harness_HostModels", "[block-rate][selftest]") {
    namespace TS = Krate::TestSupport;
    namespace D = TS::BlockRateProbeDetail;
    const auto oneKnotRows = [](const Rows& rows) {
        std::vector<const TS::ProbeRow*> out;
        for (const auto& r : rows)
            if (r.config.ends_with(" @one-knot")) out.push_back(&r);
        return out;
    };
    Rows clean = TS::runBlockNullChecks(toyHooks<ToyKind::Clean>("harness-clean"), {toyScenario()}, "harness");
    const Rows cleanEvents = TS::runEventOutChecks(toyHooks<ToyKind::Clean>("harness-clean"), {toyScenario()}, "harness");
    clean.insert(clean.end(), cleanEvents.begin(), cleanEvents.end());
    const auto c = oneKnotRows(clean);
    printRows("clean one-knot", c);
    REQUIRE_FALSE(c.empty());
    CHECK(std::ranges::any_of(c, [](const TS::ProbeRow* r) { return r->config == "44.1k/512 vs 512 @one-knot"; }));
    CHECK(std::ranges::any_of(c, [](const TS::ProbeRow* r) { return r->check == "event-out"; }));
    CHECK(allOk(c));
    const Rows blocky = TS::runBlockNullChecks(toyHooks<ToyKind::Blocky>("harness-blocky"), {toyScenario()}, "harness");
    const auto b = oneKnotRows(blocky);
    REQUIRE_FALSE(b.empty());
    CHECK(std::ranges::any_of(b, [](const TS::ProbeRow* r) { return r->verdict == "bad"; }));

    // Ramps a host cannot deliver as a curve are refused, with the scenario and the ID named.
    const D::ParamInfo info = D::resolveParamInfo<BlockRateToyController>("");
    const D::MidiMap mm = D::resolveMidiMap<BlockRateToyController>({kPitchBend});
    TS::ProbeScenario discrete;
    discrete.named("ramp-discrete").ramp(0.1, 0.2, kToyModeId, 0.0, 1.0);
    TS::ProbeScenario controller;
    controller.named("ramp-controller").ramp(0.1, 0.2, kToyBendId, 0.5, 1.0);
    TS::ProbeScenario unknown;
    unknown.named("ramp-unregistered").ramp(0.1, 0.2, 77, 0.0, 1.0);
    const std::string d = D::timelineRefusal(discrete, info, mm);
    const std::string m = D::timelineRefusal(controller, info, mm);
    const std::string u = D::timelineRefusal(unknown, info, mm);
    std::printf("SELFTEST refusals: [%s] [%s] [%s]\n", d.c_str(), m.c_str(), u.c_str());
    CHECK(d.find("ramp-discrete") != std::string::npos);
    CHECK(d.find(std::to_string(kToyModeId)) != std::string::npos);
    CHECK(m.find("ramp-controller") != std::string::npos);
    CHECK(m.find(std::to_string(kToyBendId)) != std::string::npos);
    CHECK_FALSE(u.empty());
    CHECK(D::timelineRefusal(toyScenario(), info, mm).empty());
    // Without the MIDI map the controller target is still known from the parameter facts.
    CHECK_FALSE(D::timelineRefusal(controller, info, {}).empty());
}

TEST_CASE("BlockRateProbe_Harness_DeclaredMaximum", "[block-rate][selftest]") {
    namespace TS = Krate::TestSupport;
    const Rows chunkedRows = TS::runBlockNullChecks(toyHooks<ToyKind::MaxChunked>("harness-chunked"), {toyScenario()}, "harness");
    const Rows cleanRows = TS::runBlockNullChecks(toyHooks<ToyKind::Clean>("harness-clean"), {toyScenario()}, "harness");
    const auto chunked = rowsWhere(chunkedRows, "block-null", "44.1k/512 max8192 vs 512", "");
    const auto clean = rowsWhere(cleanRows, "block-null", "44.1k/512 max8192 vs 512", "");
    printRows("chunked", chunked);
    printRows("clean", clean);
    REQUIRE(chunked.size() == 1u);
    CHECK(chunked.front()->verdict == "bad");
    REQUIRE(clean.size() == 1u);
    CHECK(clean.front()->verdict == "ok");
}

TEST_CASE("BlockRateProbe_Harness_ZeroLengthEvents", "[block-rate][selftest]") {
    namespace TS = Krate::TestSupport;
    namespace D = TS::BlockRateProbeDetail;
    // The varying+zero plan's zero-length calls fall at the same positions in every scenario: put notes on them.
    TS::ProbeScenario probe;
    probe.named("probe").lasting(1.5).note(0.05, 57, 0.8f, 0.2);
    const auto clean = toyHooks<ToyKind::Clean>("harness-clean");
    const D::Timeline tl = D::buildTimeline(probe, D::kRefRate, {}, D::resolveParamInfo<BlockRateToyController>(""));
    const D::Render r = D::freshRender(clean, probe, tl, D::kRefRate, D::varyingPlan(true));
    TS::ProbeScenario s;
    s.named("zero-events").lasting(1.5);
    double last = -1.0;
    int pitch = 57;
    for (const std::int64_t pos : r.zeroCalls) {
        const double t = static_cast<double>(pos) / D::kRefRate;
        if (t < 0.02 || t > 1.2 || (last >= 0.0 && t - last < 0.2)) continue;
        s.note(t, pitch++, 0.8f, 0.1);
        last = t;
    }
    std::printf("SELFTEST zero-length calls: %zu, notes on them: %zu\n", r.zeroCalls.size(), s.notes.size());
    REQUIRE_FALSE(s.notes.empty());
    const Rows dropRows = TS::runBlockNullChecks(toyHooks<ToyKind::DropZeroEvents>("harness-drop"), {s}, "harness");
    const Rows keepRows = TS::runBlockNullChecks(clean, {s}, "harness");
    const auto dropped = rowsWhere(dropRows, "block-null", "44.1k/varying+zero vs 512", "");
    const auto kept = rowsWhere(keepRows, "block-null", "44.1k/varying+zero vs 512", "");
    printRows("drop", dropped);
    printRows("clean", kept);
    REQUIRE(dropped.size() == 1u);
    CHECK(dropped.front()->verdict == "bad");
    REQUIRE(kept.size() == 1u);
    CHECK(kept.front()->verdict == "ok");
}

// ---- T9.33: stochastic scenarios judged on N-seed means ----

TEST_CASE("BlockRateProbe_Stochastic_OneRenderFails", "[block-rate][selftest]") {
    // (a) A different noise realisation at each rate fails the level and spectrum rows on one render (the Membrum rows).
    namespace TS = Krate::TestSupport;
    const Rows rows = TS::runRateChecks(noiseToyHooks<NoiseToy::Noise>("stoch-one", false), {noiseScenario("noise")}, "stoch");
    const auto bad = badRateRows(rows);
    printRows("one render", bad);
    CHECK(std::ranges::any_of(bad, [](const TS::ProbeRow* r) {
        return r->metric == "band_distance_db" || r->metric == "rms_db" || r->metric == "peak_db";
    }));
}

TEST_CASE("BlockRateProbe_Stochastic_MeansPass", "[block-rate][selftest]") {
    // (b) The same noise declared stochastic, with the reseed hook: judged on N-seed means (N >= 16), every row passes,
    // the time rows (onset, attack, release) included.
    namespace TS = Krate::TestSupport;
    auto sc = noiseScenario("noise");
    sc.isStochastic();  // stochastic: StochasticToyProcessor, plugins/shared/tests/test_block_rate_probe.cpp
    const Rows rows = TS::runRateChecks(noiseToyHooks<NoiseToy::Noise>("stoch-means"), {sc}, "stoch");
    const auto seeds = rowsWhere(rows, "rate", "44.1k seeds", "stochastic_");
    printRows("seeds", seeds);
    REQUIRE(seeds.size() == 1u);
    CHECK(seeds.front()->metric == "stochastic_seeds");
    CHECK(seeds.front()->verdict == "ok");
    CHECK(seeds.front()->value >= 16.0);
    const auto bad = badRateRows(rows);
    printRows("means", bad);
    CHECK(bad.empty());
    CHECK_FALSE(rowsWhere(rows, "rate", "192k vs 44.1k", "attack_ms").empty());
    CHECK_FALSE(rowsWhere(rows, "rate", "192k vs 44.1k", "release_ms").empty());
    CHECK_FALSE(rowsWhere(rows, "rate", "192k vs 44.1k", "onset_ms").empty());
}

TEST_CASE("BlockRateProbe_Stochastic_MeansKeepARealShift", "[block-rate][selftest]") {
    // (c) 0.8 dB louder at 192 kHz: the means do not hide it.
    namespace TS = Krate::TestSupport;
    auto sc = noiseScenario("offset");
    sc.isStochastic();  // stochastic: StochasticToyProcessor, plugins/shared/tests/test_block_rate_probe.cpp
    const Rows rows = TS::runRateChecks(noiseToyHooks<NoiseToy::Offset>("stoch-offset"), {sc}, "stoch");
    const auto rms192 = rowsWhere(rows, "rate", "192k vs 44.1k", "rms_db");
    const auto rms48 = rowsWhere(rows, "rate", "48k vs 44.1k", "rms_db");
    printRows("offset", rms192);
    REQUIRE(rms192.size() == 1u);
    CHECK(rms192.front()->verdict == "bad");
    CHECK(std::fabs(rms192.front()->value - 0.8) < 0.25);
    REQUIRE(rms48.size() == 1u);
    CHECK(rms48.front()->verdict == "ok");
}

TEST_CASE("BlockRateProbe_Stochastic_FloorGrowsSeeds", "[block-rate][selftest]") {
    // (d) A seed spread no mean resolves: N doubles to 64, then a bad stochastic_floor row, never a pass.
    namespace TS = Krate::TestSupport;
    auto sc = noiseScenario("spread");
    sc.broad().isStochastic();  // stochastic: StochasticToyProcessor, plugins/shared/tests/test_block_rate_probe.cpp
    const Rows rows = TS::runRateChecks(noiseToyHooks<NoiseToy::Spread>("stoch-spread"), {sc}, "stoch");
    const auto floor = rowsWhere(rows, "rate", "44.1k seeds", "stochastic_");
    printRows("floor", floor);
    REQUIRE(floor.size() == 1u);
    CHECK(floor.front()->metric == "stochastic_floor");
    CHECK(floor.front()->verdict == "bad");
    CHECK(floor.front()->value == static_cast<double>(TS::kStochasticMaxSeeds));
    // A scenario that declares more seeds starts there.
    auto more = noiseScenario("noise-32");
    more.broad().isStochastic(32);  // stochastic: StochasticToyProcessor, plugins/shared/tests/test_block_rate_probe.cpp
    CHECK(more.stochasticSeeds == 32u);
    more.isStochastic(4);  // stochastic: StochasticToyProcessor, plugins/shared/tests/test_block_rate_probe.cpp
    CHECK(more.stochasticSeeds == TS::kStochasticMinSeeds);
}

TEST_CASE("BlockRateProbe_Stochastic_ReseedChangesNothing", "[block-rate][selftest]") {
    // (e) A reseed that changes no sample: an n/a stochastic_seeds row and today's one-render judgement (time rows
    // skipped). The same row for a plugin without the hook.
    namespace TS = Krate::TestSupport;
    auto sc = noiseScenario("deaf");
    sc.isStochastic();  // stochastic: StochasticToyProcessor, plugins/shared/tests/test_block_rate_probe.cpp
    for (const bool withHook : {true, false}) {
        const Rows rows = TS::runRateChecks(noiseToyHooks<NoiseToy::Deaf>("stoch-deaf", withHook), {sc}, "stoch");
        const auto seeds = rowsWhere(rows, "rate", "44.1k seeds", "stochastic_");
        printRows(withHook ? "deaf" : "no hook", seeds);
        REQUIRE(seeds.size() == 1u);
        CHECK(seeds.front()->metric == "stochastic_seeds");
        CHECK(allNa(seeds));
        CHECK(rowsWhere(rows, "rate", "192k vs 44.1k", "attack_ms").empty());
        CHECK_FALSE(rowsWhere(rows, "rate", "192k vs 44.1k", "rms_db").empty());
    }
}

TEST_CASE("BlockRateProbe_Stochastic_SaltZeroIsDefault", "[block-rate][selftest]") {
    // (f) Salt 0 renders bit-identically to a render without the hook; a hook whose salt 0 moves the seeds gets a bad
    // stochastic_salt0 row.
    namespace TS = Krate::TestSupport;
    namespace D = TS::BlockRateProbeDetail;
    auto sc = noiseScenario("salt0");
    sc.isStochastic();  // stochastic: StochasticToyProcessor, plugins/shared/tests/test_block_rate_probe.cpp
    const auto hooks = noiseToyHooks<NoiseToy::Noise>("stoch-salt0");
    const D::Timeline tl = D::buildTimeline(sc, D::kRefRate, {}, D::resolveParamInfo<BlockRateToyController>(""));
    const D::Render plain = D::freshRender(hooks, sc, tl, D::kRefRate, D::cutPlan(512));
    const D::Render salt0 = D::freshRender(hooks, sc.stateChunk, sc, tl, D::kRefRate, D::cutPlan(512), -1, nullptr, nullptr, 0);
    const D::Render salt1 = D::freshRender(hooks, sc.stateChunk, sc, tl, D::kRefRate, D::cutPlan(512), -1, nullptr, nullptr, 1);
    CHECK(salt0.channels == plain.channels);
    CHECK(salt1.channels != plain.channels);
    const Rows moves = TS::runRateChecks(noiseToyHooks<NoiseToy::SaltZeroMoves>("stoch-salt0-moves"), {sc}, "stoch");
    const auto salt0Rows = rowsWhere(moves, "rate", "44.1k seeds", "stochastic_salt0");
    REQUIRE(salt0Rows.size() == 1u);
    CHECK(salt0Rows.front()->verdict == "bad");
}

TEST_CASE("BlockRateProbe_Stochastic_FirstBurstAttack", "[block-rate][selftest]") {
    // Ruling run24-T9.33-r1: a stochastic scenario measures attack and decay on its first burst's peak, so a multi-burst
    // envelope whose bursts peak close together (a clap) cannot move the 90 % crossing from one burst to another. The
    // toy's three bursts sit 12 ms apart at 0.7 / 1.0 / 0.85: the overall maximum is the second burst.
    namespace TS = Krate::TestSupport;
    namespace D = TS::BlockRateProbeDetail;
    auto sc = noiseScenario("bursts");
    sc.isStochastic();  // stochastic: StochasticToyProcessor, plugins/shared/tests/test_block_rate_probe.cpp
    const auto hooks = noiseToyHooks<NoiseToy::Bursts>("stoch-bursts");
    // On the 44.1 kHz 16-seed means: the first burst's rise and peak; the same means read with the overall maximum (the
    // definition of a deterministic scenario) put the 90 % crossing and the peak on the second burst, 12 ms later.
    const D::Timeline tl = D::buildTimeline(sc, D::kRefRate, {}, D::resolveParamInfo<BlockRateToyController>(""));
    D::SeedSet set;
    for (std::int64_t salt = 0; salt < 16; ++salt)
        D::addToSeedSet(set, D::freshRender(hooks, sc.stateChunk, sc, tl, D::kRefRate, D::cutPlan(512), -1, nullptr, nullptr, salt),
                        sc, true);
    const D::Features burst = D::seedSetFeatures(set, sc, true);
    auto overallSc = sc;
    overallSc.stochastic = false;
    const D::Features overall = D::seedSetFeatures(set, overallSc, true);
    INFO("attack " << burst.attackMs << " ms (first burst), " << overall.attackMs << " ms (overall maximum); peak at "
                   << 1000.0 * burst.envPeakAt << " / " << 1000.0 * overall.envPeakAt << " ms; decay " << burst.decayMs
                   << " / " << overall.decayMs << " ms");
    CHECK(burst.attackMs > 0.0);
    CHECK(burst.attackMs < 7.0);
    CHECK(overall.attackMs > 10.0);
    CHECK(burst.envPeakAt < 0.058);
    CHECK(overall.envPeakAt > 0.060);
    CHECK(burst.decayMs > 0.0);
    // Judged at every rate on the means: every row passes, attack and decay included.
    const Rows rows = TS::runRateChecks(hooks, {sc}, "stoch");
    const auto bad = badRateRows(rows);
    printRows("bursts", bad);
    CHECK(bad.empty());
    for (const char* config : {"48k vs 44.1k", "192k vs 44.1k"}) {
        const auto attack = rowsWhere(rows, "rate", config, "attack_ms");
        const auto decay = rowsWhere(rows, "rate", config, "decay_ms");
        REQUIRE(attack.size() == 1u);
        REQUIRE(decay.size() == 1u);
        CHECK(attack.front()->verdict == "ok");
        CHECK(decay.front()->verdict == "ok");
    }
}

}} // namespace KRATE_UNITY_ID
