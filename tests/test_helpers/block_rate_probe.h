#pragma once

// ==============================================================================
// Block-rate probe: a plugin's real Processor measured across host block sizes
// and sample rates (specs/block-rate-audit/, the user's bars B1..B4 of 2026-12-02)
// ==============================================================================
// A SCENARIO is a deterministic piece of playing declared in TIME (seconds): an
// initial state, notes, parameter steps and ramps, MIDI controllers (resolved
// through the controller's IMidiMapping), transport, and for an effect or a
// sidechain an input signal given as a function of time. The harness converts
// every time to an absolute sample position with std::llround and hands each
// host block the events and parameter points inside it at their sample offsets.
//
// Parameter delivery (shared-design 2.3 and section 7). Every parameter is
// classified from the plugin's controller (resolveParamInfo): Discrete
// (stepCount > 0), Controller (the target of an IMidiMapping controller) or
// Continuous (the rest).
//   - a STEP on a Continuous ID at an offset above 0 is two points in its block:
//     the curve's held value one sample earlier, then the new value. A step at
//     offset 0, and every step on a Discrete or Controller ID, is one point;
//   - a RAMP (Continuous IDs only: buildTimeline refuses a ramp on a Discrete, a
//     Controller or an unregistered ID, timelineRefusal) is delivered by one of
//     two host models (ProbeHostModel): BlockEdgeKnots, a knot at the first and
//     at the last sample of every block it covers plus its two ends (the model
//     of every check), and OneKnotPerBlock, one knot at the last sample of every
//     covered block plus its two ends (the block-null and event-out checks run
//     every plan of a scenario with a ramp under both; the second's rows carry
//     " @one-knot"). Its start point gets the held value one sample earlier, as
//     a step does. A plugin that runs the curve linearly from the previous
//     call's value to the first point (LinearFromPreviousCall) renders the exact
//     ramp under both models at every block size;
//   - a zero-length block ("varying+zero" plan, the contract flush) carries the
//     steps and the events due at that sample (offset 0) instead of the next
//     block.
// The rate check cuts its blocks at every event, step, ramp start and ramp end
// (BlockPlan::cutAtItems), so every item arrives at offset 0 and a rate row
// measures rate behaviour, not where an event fell in its block.
// Transport: a block is cut at every tempo change / play / stop, as a host that
// splits its buffers at tempo-map events does, so transport is sample-accurate
// in every plan. ProcessContext is kept current per block (projectTimeMusic,
// barPositionMusic, projectTimeSamples, continousTimeSamples, tempo, playing).
//
// Checks (one measuring function per group; each returns its rows):
//   runBlockNullChecks        determinism (two fresh 44.1 kHz / 512 renders, -120 dB)
//                             + block-null (B1: every block plan vs 512, -80 dB)
//   runEventOutChecks         output events of every plan vs the 512 run, exactly
//   runContractChecks         B4 at every rate x block size, zero-length flush
//   runRateChecks             B2 / B3: each rate vs 44.1 kHz, physical features
//   runReconfigureStateChecks live re-configuration (rate / block moves, a
//                             re-activation, setState between setup and
//                             activation, keys held across a deactivation) vs a
//                             fresh instance given the same setState calls;
//                             getState identical at 44.1 and 192 kHz and after
//                             each move (hooks.maskVolatileState on both sides)
// Every measurement is one row
//   plugin,scenario,check,config,metric,value,unit,bar,verdict,detail
// with verdict ok | suspicious (inside the bar, beyond half of it) | bad | error.
// The measuring functions assert nothing about the plugin. They REQUIRE only
// that the harness worked: the reference render is finite and not silent
// (unless the scenario allows silence) and every scenario item could be delivered.
//
// The one function a plugin's tests call is checkBlockRateInvariance(hooks,
// BlockRateCase{check, scenarios, name, slice}). It runs one group, keys every
// row as <case>|<scenario>|<check>|<config>|<metric> ('|' and '#' in a field
// become '_') and judges the rows against the plugin's baseline file
// (hooks.baselineFile, plugins/<p>/tests/block_rate_baseline.txt): one key per
// line, sorted, an optional " @windows" / " @linux" / " @macos" (the line then
// applies on that OS only) and an optional "  # <comment>" (the finding that
// explains the row, "# unassigned" when none does). The case fails on a bad or
// error row whose key is not listed, and on a listed key of the case whose rows
// all read at most 0.8 x their bar (value against bar; ok rows count) or that no
// row has (stale: remove the line). A listed key with a bad or error row, a row
// above 0.8 x its bar, or a suspicious row with no bar (no value judged against
// one) stays tolerated; unlisted suspicious rows are allowed. Each failing row prints as
//   PROBE <plugin> | <scenario> | <check> | <config> | <metric> = <value> | bar <bar> | <verdict> | <detail>
// each stale key as "STALE <key>", and every case prints one summary line
//   BLOCK-RATE <plugin> <case>: <n> rows, <a> tolerated by the baseline, <u> unlisted failing, <s> stale
// writeReferenceFingerprint renders every scenario at 44.1 kHz / 512 and writes
// <dir>/<plugin>-fingerprint.csv (level, 24 bands, centroid, tail, latency,
// pitch) for tools/compare-block-rate-fingerprints.js.
//
// Environment (read in one place, readBlockRateEnvironment; every function that
// reads it has an overload taking the value explicitly):
//   BLOCK_RATE_BASELINE=shrink|record  rewrite the baseline file: shrink removes
//                             the case's stale lines and never adds one; record
//                             replaces the case's lines with its failing rows
//                             (used once per plugin). Unset: read only.
//   BLOCK_RATE_ROWS_DIR       write every row to <dir>/<plugin>-<case>.csv (one
//                             file per case; the first write in a process
//                             truncates it). Unset: no CSV.
//   BLOCK_RATE_PRINT_ROWS=1   print every non-ok row as it is measured.
//   BLOCK_RATE_FINGERPRINT_DIR the directory writeReferenceFingerprint writes to.
//
// Usage (a plugin's test TU; tests/test_helpers must be on the include path):
//   Krate::TestSupport::BlockRateHooks<My::Controller, My::Processor> hooks;
//   hooks.plugin = "myplugin";
//   hooks.baselineFile = MY_BLOCK_RATE_BASELINE;  // a compile definition of the test target
//   ProbeScenario s; s.named("default").lasting(2.0).note(0.1, 48, 0.8f, 1.0).pitchedAt(130.81);
//   checkBlockRateInvariance(hooks, {.check = BlockRateCheck::BlockNull, .scenarios = {s}, .name = "default-null"});
// ==============================================================================

#include "process_allocation_probe.h"

#include <krate/dsp/core/db_utils.h>

#include "pluginterfaces/vst/ivstmidicontrollers.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <numbers>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <typeinfo>
#include <utility>
#include <vector>

namespace Krate::TestSupport {

// ------------------------------------------------------------------------------
// Scenario (time units) and hooks
// ------------------------------------------------------------------------------

/// FULL: every block size, every rate, contract, reconfigure, state.
/// BROAD: block sizes 32, 2048, varying; rates 48, 96, 192 kHz; state; no contract, no reconfigure.
enum class ProbeTier { Full, Broad };

/// How a host delivers a ramp on a Continuous parameter (shared-design section 7, rule 1).
/// BlockEdgeKnots: a knot at the first and at the last sample of every block the ramp covers, plus its two ends.
/// OneKnotPerBlock: one knot per covered block at its last sample (or the ramp's end inside it), plus the ramp's start.
enum class ProbeHostModel { BlockEdgeKnots, OneKnotPerBlock };

/// The tone-burst frequencies ProbeSignals::toneBurst made on this thread since the last ProbeScenario::input(), which
/// takes them into ProbeScenario::burstHz (RULE-1210).
inline std::vector<double>& pendingToneBurstHz() {
    thread_local std::vector<double> hz;
    return hz;
}

/// A stochastic scenario's rate rows are means over N noise seeds per rate (T9.33): N starts here (T5.45's 16) and
/// doubles while the two-set floor at the reference rate exceeds half a bar, up to kStochasticMaxSeeds.
inline constexpr std::size_t kStochasticMinSeeds = 16;
inline constexpr std::size_t kStochasticMaxSeeds = 64;

struct ProbeScenario {
    struct Note {
        double time = 0.0;
        double length = 0.5;
        Steinberg::int16 pitch = 60;
        float velocity = 0.8f;
    };
    struct Step {
        double time = 0.0;
        Steinberg::Vst::ParamID id = 0;
        double value = 0.0;
    };
    struct Ramp {
        double t0 = 0.0;
        double t1 = 0.0;
        Steinberg::Vst::ParamID id = 0;
        double from = 0.0;
        double to = 0.0;
    };
    struct Midi {
        double time = 0.0;
        Steinberg::Vst::CtrlNumber controller = 0;
        double value = 0.0;  // normalized, as the mapped parameter takes it
    };
    enum class TransportKind { Tempo, Play, Stop };
    struct Transport {
        double time = 0.0;
        TransportKind kind = TransportKind::Tempo;
        double bpm = 120.0;
    };
    struct PitchWindow {
        double t0 = 0.0;
        double t1 = 0.0;
        double expectHz = 0.0;
    };
    /// bus index, channel index, time in seconds -> sample value. Band-limited below 16 kHz.
    using InputFn = std::function<float(int bus, int channel, double t)>;

    std::string name;
    ProbeTier tier = ProbeTier::Full;
    double duration = 2.0;
    std::filesystem::path presetFile;  // empty: the processor's default state
    std::string stateChunk;            // component state bytes (filled from presetFile, or set directly)
    std::vector<Note> notes;
    std::vector<Step> steps;
    std::vector<Ramp> ramps;
    std::vector<Midi> midi;
    std::vector<Transport> transport;
    double initialTempo = 120.0;
    bool initiallyPlaying = true;
    InputFn inputSignal;
    double inputEnd = -1.0;  // end of the input (s), the tail reference of an effect; < 0: none
    bool pitched = false;
    bool stochastic = false;
    std::size_t stochasticSeeds = kStochasticMinSeeds;  // the N of the N-seed means (isStochastic)
    bool silentAllowed = false;
    bool modulated = false;
    double modFrom = -1.0;  // modulation analysis window (s); < 0: derived from the notes
    double modTo = -1.0;
    double expectModHz = 0.0;  // the modulation rate the definition gives (parameter display), 0: none
    double expectCentroidModHz = 0.0;  // the centroid trace's defined rate when it differs from expectModHz, 0: expectModHz
    bool echoes = false;       // an effect's echo times after the first onset
    double echoDelay = 0.0;    // the expected echo spacing (s); 0: unknown (withEchoes() without a delay)
    double envWindow = -1.0;   // envelope trace window (s); < 0: derived (envelopeWindowSeconds)
    std::vector<PitchWindow> pitchWindows;
    std::vector<double> extraOnsets;  // onset times the notes do not give (input bursts)
    std::vector<double> burstHz;      // the tone bursts of the input (Hz), taken by input() from toneBurst

    // ---- builder ----
    ProbeScenario& named(std::string n) { name = std::move(n); return *this; }
    ProbeScenario& lasting(double seconds) { duration = seconds; return *this; }
    ProbeScenario& broad() { tier = ProbeTier::Broad; return *this; }
    ProbeScenario& full() { tier = ProbeTier::Full; return *this; }
    ProbeScenario& preset(std::filesystem::path p) { presetFile = std::move(p); return *this; }
    ProbeScenario& defaultState() { presetFile.clear(); stateChunk.clear(); return *this; }
    ProbeScenario& state(std::string bytes) { stateChunk = std::move(bytes); return *this; }
    ProbeScenario& note(double t, int pitch, float velocity, double length) {
        notes.push_back({t, length, static_cast<Steinberg::int16>(pitch), velocity});
        return *this;
    }
    ProbeScenario& param(double t, Steinberg::Vst::ParamID id, double normalized) {
        steps.push_back({t, id, normalized});
        return *this;
    }
    ProbeScenario& ramp(double t0, double t1, Steinberg::Vst::ParamID id, double from, double to) {
        ramps.push_back({t0, t1, id, from, to});
        return *this;
    }
    ProbeScenario& midiController(double t, Steinberg::Vst::CtrlNumber cc, double normalized) {
        midi.push_back({t, cc, normalized});
        return *this;
    }
    ProbeScenario& tempo(double t, double bpm) { transport.push_back({t, TransportKind::Tempo, bpm}); return *this; }
    ProbeScenario& play(double t) { transport.push_back({t, TransportKind::Play, 0.0}); return *this; }
    ProbeScenario& stop(double t) { transport.push_back({t, TransportKind::Stop, 0.0}); return *this; }
    ProbeScenario& startTempo(double bpm) { initialTempo = bpm; return *this; }
    ProbeScenario& startStopped() { initiallyPlaying = false; return *this; }
    /// The input signal. The tone bursts ProbeSignals::toneBurst made since the last input() call on this thread are its
    /// bursts (burstHz), so build each input's bursts right before passing it here.
    ProbeScenario& input(InputFn fn, double endSeconds = -1.0) {
        inputSignal = std::move(fn);
        inputEnd = endSeconds;
        burstHz = std::move(pendingToneBurstHz());
        pendingToneBurstHz().clear();
        return *this;
    }
    /// Pitched: the fundamental (Hz) the first note should sound; 0 takes the MIDI pitch of the first note.
    ProbeScenario& pitchedAt(double hz = 0.0) {
        pitched = true;
        if (pitchWindows.empty()) pitchWindows.push_back({-1.0, -1.0, hz});
        else pitchWindows.front().expectHz = hz;
        return *this;
    }
    /// An extra pitch measurement window (glides, drops); also makes the scenario pitched.
    ProbeScenario& pitchWindow(double t0, double t1, double expectHz) {
        pitched = true;
        pitchWindows.push_back({t0, t1, expectHz});
        return *this;
    }
    /// The scenario carries an audio-rate noise source that cannot match sample for sample (T9.33): with
    /// BlockRateHooks::reseedNoise its rate rows are judged on N-seed means (runRateChecks). Every call names its source
    /// in a comment, "// stochastic: <class>, <file>" (tools/lint-block-rate-probe.js). `seeds` may raise N, never
    /// lower it below kStochasticMinSeeds.
    ProbeScenario& isStochastic(std::size_t seeds = kStochasticMinSeeds) {
        stochastic = true;
        stochasticSeeds = std::max(seeds, kStochasticMinSeeds);
        return *this;
    }
    ProbeScenario& allowSilence() { silentAllowed = true; return *this; }
    ProbeScenario& isModulated(double expectHz = 0.0, double from = -1.0, double to = -1.0) {
        modulated = true;
        expectModHz = expectHz;
        modFrom = from;
        modTo = to;
        return *this;
    }
    /// The centroid trace repeats at a rate other than the level trace's (e.g. a step pattern longer than one step).
    ProbeScenario& centroidModulatedAt(double hz) { expectCentroidModHz = hz; return *this; }
    /// Echo times with the delay unknown: no echo rows are judged (one n/a row per rate).
    ProbeScenario& withEchoes() { echoes = true; echoDelay = 0.0; return *this; }
    /// Echo times searched around k x delaySeconds after the dry burst's peak (k = 1..4).
    ProbeScenario& withEchoes(double delaySeconds) { echoes = true; echoDelay = delaySeconds; return *this; }
    /// The envelope trace's RMS window (s), overriding the one derived from the pitches.
    ProbeScenario& envelopeWindow(double seconds) { envWindow = seconds; return *this; }
    ProbeScenario& onsetAt(double t) { extraOnsets.push_back(t); return *this; }

    [[nodiscard]] bool automates() const { return !steps.empty() || !ramps.empty() || !midi.empty(); }
};

template <typename Controller, typename Processor>
struct BlockRateHooks {
    /// Row and file prefix ("profundum").
    std::string plugin;
    /// Optional: run on every fresh processor right after initialize() (Innexus injects an analysis here).
    std::function<void(Processor&)> prepareInstance;
    /// The plugin has an event output bus whose events are its product (Gradus): runEventOutChecks compares them.
    bool eventOutput = false;
    /// true: every audio bus is activated (a sidechain input); false: each bus's kDefaultActive flag.
    bool activateAllBuses = false;
    /// Factory presets (every .vstpreset below it, sorted by path) for factoryPresetScenarios().
    std::filesystem::path presetDir;
    /// Optional: the presets whose Comp chunk is a component state.
    std::function<bool(const std::filesystem::path&)> presetFilter;
    /// Optional: the playing each preset gets (its notes, length, flags). Default: one note 48 at 0.05 s for 1 s,
    /// 2 s long. factoryPresetScenarios sets the name, the preset file and the BROAD tier afterwards.
    std::function<ProbeScenario(const std::filesystem::path&)> presetScenario;
    /// The parameter change a zero-length block carries in the contract check (it must be audible afterwards,
    /// e.g. output gain to 0). Unset (hasFlushParam false): the flush rows are skipped.
    bool hasFlushParam = false;
    Steinberg::Vst::ParamID flushParam = 0;
    double flushValue = 0.0;
    /// Where the CSV rows go (env BLOCK_RATE_ROWS_DIR overrides). Empty and no environment: no CSV is written.
    std::filesystem::path rowsDir;
    /// The plugin's baseline (plugins/<p>/tests/block_rate_baseline.txt), set from a compile definition of its test
    /// target. checkBlockRateInvariance requires it to exist; an empty file is valid.
    std::filesystem::path baselineFile;
    /// Optional: blanks the bytes of a getState image that are not rate or block state (an instance ID). Applied to
    /// both sides of every state byte comparison.
    std::function<void(std::string&)> maskVolatileState;
    /// false: note numbers select pads or samples, not pitches (the envelope window ignores them).
    bool notesArePitches = true;
    /// Optional (T9.33): varies the AUDIO-RATE noise seeds of a fresh processor by `salt`, after its state load and
    /// configuration, before its first block. Never a control-rate draw, never a Seed parameter. Salt 0 is the plugin's
    /// default seeds: a salt-0 render is bit-identical to one without the hook (runRateChecks checks it). Set: the
    /// rate rows of a stochastic scenario are judged on N-seed means.
    std::function<void(Processor&, std::uint32_t salt)> reseedNoise;
};

/// One CSV row.
struct ProbeRow {
    std::string plugin, scenario, check, config, metric;
    double value = 0.0;
    std::string unit;
    double bar = 0.0;
    std::string verdict;  // ok | suspicious | bad | error
    std::string detail;
};

/// Splits one entry's configurations over several TEST_CASEs: configuration i runs when i % parts == part.
struct ProbeSlice {
    std::size_t part = 0;
    std::size_t parts = 1;
};

/// Counts rows of `check` (empty: any) with `verdict` (empty: any non-ok).
inline std::size_t countProbeRows(const std::vector<ProbeRow>& rows, const std::string& check,
                                  const std::string& verdict) {
    std::size_t n = 0;
    for (const auto& r : rows) {
        if (!check.empty() && r.check != check) continue;
        const bool match = verdict.empty() ? r.verdict != "ok" : r.verdict == verdict;
        if (match) ++n;
    }
    return n;
}

// ------------------------------------------------------------------------------
// Band-limited input signals, defined in time (rate-independent)
// ------------------------------------------------------------------------------
namespace ProbeSignals {

/// A sine on every bus and channel.
inline ProbeScenario::InputFn sine(double hz, double amp) {
    return [=](int, int, double t) { return static_cast<float>(amp * std::sin(2.0 * std::numbers::pi * hz * t)); };
}

/// A logarithmic sweep f0 -> f1 between t0 and t1 (silence outside), Hann-faded over 5 ms at both ends.
inline ProbeScenario::InputFn sweep(double f0, double f1, double t0, double t1, double amp) {
    return [=](int, int, double t) {
        if (t < t0 || t >= t1) return 0.0f;
        const double T = t1 - t0;
        const double k = std::log(f1 / f0);
        const double ph = 2.0 * std::numbers::pi * f0 * T / k * (std::exp((t - t0) / T * k) - 1.0);
        const double fade = std::min({1.0, (t - t0) / 0.005, (t1 - t) / 0.005});
        return static_cast<float>(amp * fade * std::sin(ph));
    };
}

/// A Hann-windowed tone burst of `len` seconds at `t0`. Its frequency goes to the next ProbeScenario::input() call on
/// this thread, whose envelope window then cancels the burst's power ripple (envelopeWindowSeconds).
inline ProbeScenario::InputFn toneBurst(double hz, double t0, double len, double amp) {
    pendingToneBurstHz().push_back(hz);
    return [=](int, int, double t) {
        if (t < t0 || t >= t0 + len) return 0.0f;
        const double w = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * (t - t0) / len);
        return static_cast<float>(amp * w * std::sin(2.0 * std::numbers::pi * hz * (t - t0)));
    };
}

/// Seeded "noise": a sum of `partials` sines with seeded log-uniform frequencies in [fLo, fHi] and seeded phases,
/// different per channel. A function of time, so it is the same signal at every rate (and band-limited).
inline ProbeScenario::InputFn bandNoise(std::uint32_t seed, double amp, double t0 = 0.0, double t1 = 1e9,
                                        int partials = 96, double fLo = 40.0, double fHi = 15000.0) {
    struct Partial { double f, ph; };
    auto table = std::make_shared<std::vector<std::vector<Partial>>>(2);
    std::uint64_t s = seed * 0x9E3779B97F4A7C15ull + 1u;
    const auto next = [&s] {
        s ^= s << 13; s ^= s >> 7; s ^= s << 17;
        return static_cast<double>(s >> 11) * (1.0 / 9007199254740992.0);
    };
    for (auto& ch : *table) {
        for (int i = 0; i < partials; ++i) ch.push_back({fLo * std::pow(fHi / fLo, next()), 2.0 * std::numbers::pi * next()});
    }
    const double norm = amp / std::sqrt(static_cast<double>(partials) / 2.0);
    return [=](int, int channel, double t) {
        if (t < t0 || t >= t1) return 0.0f;
        double v = 0.0;
        for (const auto& p : (*table)[static_cast<std::size_t>(channel & 1)]) v += std::sin(2.0 * std::numbers::pi * p.f * t + p.ph);
        const double fade = std::min({1.0, (t - t0) / 0.005, (t1 - t) / 0.005});
        return static_cast<float>(norm * fade * v);
    };
}

}  // namespace ProbeSignals

namespace BlockRateProbeDetail {

namespace AD = ProcessAllocationDetail;

// ---- Bars ----
inline constexpr double kNullBarDb = -80.0;        // B1
inline constexpr double kDeterminismBarDb = -120.0;
inline constexpr double kNullBarLinear = 1e-4;     // |a - b| <= 1e-4 x peak
inline constexpr double kRefRate = 44100.0;

inline double toDb(double lin) { return lin > 1e-30 ? 20.0 * std::log10(lin) : -600.0; }

inline std::string fmt(double v, int prec = 6) {
    char b[64];
    std::snprintf(b, sizeof(b), "%.*g", prec, v);
    return b;
}

// ---- Parameter changes that grow (the harness is not allocation-probed) ----
class Queue final : public Steinberg::Vst::IParamValueQueue {
public:
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID, void** obj) override {
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
    Steinberg::Vst::ParamID PLUGIN_API getParameterId() override { return id; }
    Steinberg::int32 PLUGIN_API getPointCount() override { return static_cast<Steinberg::int32>(points.size()); }
    Steinberg::tresult PLUGIN_API getPoint(Steinberg::int32 index, Steinberg::int32& offset,
                                           Steinberg::Vst::ParamValue& value) override {
        if (index < 0 || index >= getPointCount()) return Steinberg::kResultFalse;
        offset = points[static_cast<std::size_t>(index)].first;
        value = points[static_cast<std::size_t>(index)].second;
        return Steinberg::kResultTrue;
    }
    Steinberg::tresult PLUGIN_API addPoint(Steinberg::int32 offset, Steinberg::Vst::ParamValue value,
                                           Steinberg::int32& index) override {
        index = getPointCount();
        points.emplace_back(offset, value);
        return Steinberg::kResultTrue;
    }
    Steinberg::Vst::ParamID id = 0;
    std::vector<std::pair<Steinberg::int32, double>> points;
};

class Changes final : public Steinberg::Vst::IParameterChanges {
public:
    Changes() { queues_.reserve(64); }
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID, void** obj) override {
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
    Steinberg::int32 PLUGIN_API getParameterCount() override { return count_; }
    Steinberg::Vst::IParamValueQueue* PLUGIN_API getParameterData(Steinberg::int32 index) override {
        return index >= 0 && index < count_ ? queues_[static_cast<std::size_t>(index)].get() : nullptr;
    }
    Steinberg::Vst::IParamValueQueue* PLUGIN_API addParameterData(const Steinberg::Vst::ParamID& id,
                                                                  Steinberg::int32& index) override {
        for (Steinberg::int32 i = 0; i < count_; ++i) {
            if (queues_[static_cast<std::size_t>(i)]->id == id) {
                index = i;
                return queues_[static_cast<std::size_t>(i)].get();
            }
        }
        if (static_cast<std::size_t>(count_) == queues_.size()) queues_.push_back(std::make_unique<Queue>());
        Queue* q = queues_[static_cast<std::size_t>(count_)].get();
        q->id = id;
        q->points.clear();
        index = count_++;
        return q;
    }
    void clear() { count_ = 0; }

private:
    std::vector<std::unique_ptr<Queue>> queues_;
    Steinberg::int32 count_ = 0;
};

// ---- Timeline: the scenario in samples at one rate ----
struct TimedEvent {
    std::int64_t pos = 0;
    int order = 0;  // note-offs (0) before note-ons (1) at one position
    Steinberg::Vst::Event e{};
};
struct TimedStep {
    std::int64_t pos = 0;
    Steinberg::Vst::ParamID id = 0;
    double value = 0.0;
    bool twoPoint = false;  // Continuous: at an offset above 0, `held` goes one sample earlier
    double held = 0.0;      // the curve's value at pos - 1
};
struct TimedRamp {
    std::int64_t p0 = 0, p1 = 0;
    Steinberg::Vst::ParamID id = 0;
    double from = 0.0, to = 0.0;
    bool twoPointStart = false;  // at an offset above 0, `held` goes one sample before the start point
    double held = 0.0;           // the curve's value at p0 - 1
    [[nodiscard]] double at(std::int64_t x) const {
        if (p1 <= p0) return to;
        return from + (to - from) * static_cast<double>(x - p0) / static_cast<double>(p1 - p0);
    }
};
struct TimedTransport {
    std::int64_t pos = 0;
    ProbeScenario::TransportKind kind = ProbeScenario::TransportKind::Tempo;
    double bpm = 120.0;
};
struct Landmark {
    std::int64_t pos = 0;
    std::string what;
};
struct Timeline {
    double sampleRate = 44100.0;
    std::int64_t length = 0;
    std::vector<TimedEvent> events;
    std::vector<TimedStep> steps;
    std::vector<TimedRamp> ramps;
    std::vector<TimedTransport> transport;
    std::vector<Landmark> landmarks;  // sorted by pos
};

inline std::int64_t toSamples(double t, double sr) { return std::llround(t * sr); }

using MidiMap = std::vector<std::pair<Steinberg::Vst::CtrlNumber, Steinberg::Vst::ParamID>>;

/// One registered parameter as the controller reports it after the scenario's state (resolveParamInfo).
struct ParamFacts {
    Steinberg::Vst::ParamID id = 0;
    Steinberg::int32 stepCount = 0;  // > 0: Discrete
    double initial = 0.0;            // getParamNormalized after setComponentState
    bool controller = false;         // the target of an IMidiMapping controller (bus 0, channel 0)
};
using ParamInfo = std::vector<ParamFacts>;

inline const ParamFacts* findParam(const ParamInfo& info, Steinberg::Vst::ParamID id) {
    for (const auto& p : info)
        if (p.id == id) return &p;
    return nullptr;
}

/// Why the scenario cannot be delivered as the host models define it (empty: deliverable). A ramp on a Discrete ID
/// (stepCount > 0), on a Controller ID (the target of a MIDI controller) or on an ID the controller does not register
/// is refused (design 7, rule 3; design 2.3 "Limit"): no host delivers such a ramp as one curve.
inline std::string timelineRefusal(const ProbeScenario& sc, const ParamInfo& info, const MidiMap& midiMap) {
    for (const auto& r : sc.ramps) {
        const std::string what = "scenario " + sc.name + ": a ramp on param " + std::to_string(r.id);
        const ParamFacts* p = findParam(info, r.id);
        if (p == nullptr) return what + ", which the controller does not register";
        if (p->stepCount > 0) return what + ", a Discrete parameter (stepCount " + std::to_string(p->stepCount) + ")";
        bool mapped = p->controller;
        for (const auto& [cc, pid] : midiMap)
            if (pid == r.id) mapped = true;
        if (mapped) return what + ", a Controller parameter (the target of a MIDI controller); send it as lone points";
    }
    return {};
}

inline Timeline buildTimeline(const ProbeScenario& sc, double sr, const MidiMap& midiMap, const ParamInfo& info) {
    using namespace Steinberg::Vst;
    {
        const std::string refusal = timelineRefusal(sc, info, midiMap);
        INFO(refusal);
        REQUIRE(refusal.empty());
    }
    // Continuous: registered, stepCount 0, not the target of a MIDI controller (design 2.3).
    const auto continuous = [&](ParamID id) {
        const ParamFacts* p = findParam(info, id);
        if (p == nullptr || p->stepCount > 0 || p->controller) return false;
        return std::none_of(midiMap.begin(), midiMap.end(), [id](const auto& m) { return m.second == id; });
    };
    // The scenario's curve on `id` at sample x: the latest step or ramp starting at or before x (a step after a ramp
    // at one position), a ramp holding its `to` after its end; the controller's value where nothing touched it yet.
    const auto curveAt = [&](ParamID id, std::int64_t x) {
        const ParamFacts* p = findParam(info, id);
        double v = p != nullptr ? p->initial : 0.0;
        std::int64_t latest = -1;
        for (const auto& r : sc.ramps) {
            if (r.id != id) continue;
            const TimedRamp tr{toSamples(r.t0, sr), toSamples(r.t1, sr), r.id, r.from, r.to};
            if (tr.p0 > x || tr.p0 < latest) continue;
            latest = tr.p0;
            v = tr.at(std::min(x, tr.p1));
        }
        for (const auto& s : sc.steps) {
            if (s.id != id) continue;
            const auto p0 = toSamples(s.time, sr);
            if (p0 > x || p0 < latest) continue;
            latest = p0;
            v = s.value;
        }
        return v;
    };
    Timeline tl;
    tl.sampleRate = sr;
    tl.length = toSamples(sc.duration, sr);
    for (const auto& n : sc.notes) {
        TimedEvent on;
        on.pos = toSamples(n.time, sr);
        on.order = 1;
        on.e.type = Event::kNoteOnEvent;
        on.e.noteOn.pitch = n.pitch;
        on.e.noteOn.velocity = n.velocity;
        on.e.noteOn.noteId = -1;
        TimedEvent off;
        off.pos = std::max(on.pos + 1, toSamples(n.time + n.length, sr));
        off.order = 0;
        off.e.type = Event::kNoteOffEvent;
        off.e.noteOff.pitch = n.pitch;
        off.e.noteOff.velocity = 0.0f;
        off.e.noteOff.noteId = -1;
        if (on.pos < tl.length) {
            tl.events.push_back(on);
            tl.landmarks.push_back({on.pos, "note-on " + std::to_string(n.pitch)});
        }
        if (off.pos < tl.length) {
            tl.events.push_back(off);
            tl.landmarks.push_back({off.pos, "note-off " + std::to_string(n.pitch)});
        }
    }
    std::stable_sort(tl.events.begin(), tl.events.end(), [](const TimedEvent& a, const TimedEvent& b) {
        return a.pos != b.pos ? a.pos < b.pos : a.order < b.order;
    });
    for (const auto& s : sc.steps) {
        const auto p = toSamples(s.time, sr);
        const bool two = continuous(s.id);
        tl.steps.push_back({p, s.id, s.value, two, two ? curveAt(s.id, p - 1) : 0.0});
        tl.landmarks.push_back({p, "step param " + std::to_string(s.id) + "=" + fmt(s.value, 4)});
    }
    for (const auto& m : sc.midi) {
        ParamID id = 0;
        bool found = false;
        for (const auto& [cc, pid] : midiMap) {
            if (cc == m.controller) {
                id = pid;
                found = true;
            }
        }
        INFO("scenario " << sc.name << ": MIDI controller " << m.controller << " has no IMidiMapping assignment");
        REQUIRE(found);
        const auto p = toSamples(m.time, sr);
        tl.steps.push_back({p, id, m.value, false, 0.0});  // a MIDI controller: one lone point per message
        tl.landmarks.push_back({p, "midi cc " + std::to_string(m.controller) + "=" + fmt(m.value, 4)});
    }
    std::stable_sort(tl.steps.begin(), tl.steps.end(), [](const TimedStep& a, const TimedStep& b) { return a.pos < b.pos; });
    for (const auto& r : sc.ramps) {
        TimedRamp tr{toSamples(r.t0, sr), toSamples(r.t1, sr), r.id, r.from, r.to};
        tr.twoPointStart = continuous(r.id);
        tr.held = curveAt(r.id, tr.p0 - 1);
        tl.ramps.push_back(tr);
        tl.landmarks.push_back({tr.p0, "ramp param " + std::to_string(r.id) + " start"});
        tl.landmarks.push_back({tr.p1, "ramp param " + std::to_string(r.id) + " end"});
    }
    for (const auto& t : sc.transport) {
        const auto p = toSamples(t.time, sr);
        tl.transport.push_back({p, t.kind, t.bpm});
        const char* k = t.kind == ProbeScenario::TransportKind::Tempo ? "tempo"
                        : t.kind == ProbeScenario::TransportKind::Play ? "play" : "stop";
        tl.landmarks.push_back({p, std::string("transport ") + k});
    }
    std::stable_sort(tl.transport.begin(), tl.transport.end(),
                     [](const TimedTransport& a, const TimedTransport& b) { return a.pos < b.pos; });
    std::stable_sort(tl.landmarks.begin(), tl.landmarks.end(),
                     [](const Landmark& a, const Landmark& b) { return a.pos < b.pos; });
    return tl;
}

inline std::string nearestLandmark(const Timeline& tl, std::int64_t pos) {
    const Landmark* best = nullptr;
    for (const auto& l : tl.landmarks) {
        if (best == nullptr || std::llabs(l.pos - pos) < std::llabs(best->pos - pos)) best = &l;
    }
    if (best == nullptr) return "no scenario item";
    return "nearest " + best->what + " at " + std::to_string(best->pos) + " (" +
           std::to_string(pos - best->pos) + " samples)";
}

// ---- Block plans ----
struct BlockPlan {
    std::string name;
    Steinberg::int32 block = 512;
    Steinberg::int32 maxDeclared = 512;
    bool varying = false;
    bool zeros = false;
    /// true: a block also ends at every event, step, ramp start and ramp end inside it, so every item arrives at
    /// offset 0 of a block (the rate check: rate behaviour without the block-start quantisation of the events).
    bool cutAtItems = false;
    ProbeHostModel hostModel = ProbeHostModel::BlockEdgeKnots;
};
inline BlockPlan fixedPlan(Steinberg::int32 n) { return {std::to_string(n), n, n, false, false}; }
inline BlockPlan varyingPlan(bool zeros) { return {zeros ? "varying+zero" : "varying", 2048, 2048, true, zeros}; }
inline BlockPlan maxOverActualPlan() { return {"max>actual", 64, 8192, false, false}; }
/// The 512 plan with a declared maximum of 8192 (design 7, rule 4: a cap or a buffer taken from ProcessSetup).
inline BlockPlan declaredMaximumPlan() { return {"512 max8192", 512, 8192, false, false}; }
/// A fixed plan cut at every scenario item (cutAtItems).
inline BlockPlan cutPlan(Steinberg::int32 n) {
    BlockPlan p = fixedPlan(n);
    p.cutAtItems = true;
    return p;
}
/// The same plan under the one-knot-per-block host model.
inline BlockPlan oneKnot(BlockPlan p) {
    p.hostModel = ProbeHostModel::OneKnotPerBlock;
    return p;
}
/// What a row config ends in for the plan's host model: "" or " @one-knot".
inline std::string hostModelSuffix(const BlockPlan& p) {
    return p.hostModel == ProbeHostModel::OneKnotPerBlock ? " @one-knot" : "";
}

/// The flush the contract check sends: a parameter change at the first block start >= pos, in a zero-length
/// block (asZeroBlock) or at offset 0 of that block.
struct FlushSpec {
    std::int64_t pos = 0;
    Steinberg::Vst::ParamID id = 0;
    double value = 0.0;
    bool asZeroBlock = true;
};

struct OutEvent {
    std::int64_t pos = 0;
    Steinberg::uint16 type = 0;
    int pitch = -1;
    float velocity = 0.0f;
    int channel = 0;  // keys the owed NoteOffs of a re-activation (T6.22); not part of the comparison
    bool operator==(const OutEvent& o) const {
        return pos == o.pos && type == o.type && pitch == o.pitch && velocity == o.velocity;
    }
};

struct Render {
    double sampleRate = 44100.0;
    std::vector<std::vector<float>> channels;  // every channel of every output bus
    std::size_t mainChannels = 0;              // the first bus's channel count
    std::vector<OutEvent> events;
    std::vector<std::int64_t> blockStarts;
    std::vector<std::int64_t> zeroCalls;  // the positions of the zero-length calls
    int processErrors = 0;
    Steinberg::tresult firstError = Steinberg::kResultOk;
    std::size_t nonFinite = 0;
    Steinberg::uint32 latency = 0;
    Steinberg::uint32 tail = 0;
    bool setupRefused = false;
    bool stateRefused = false;
    [[nodiscard]] std::size_t length() const { return channels.empty() ? 0 : channels.front().size(); }
    [[nodiscard]] double peak() const {
        double p = 0.0;
        for (const auto& c : channels)
            for (float x : c) p = std::max(p, std::fabs(static_cast<double>(x)));
        return p;
    }
    [[nodiscard]] double rms() const {
        double s = 0.0;
        std::size_t n = 0;
        for (const auto& c : channels) {
            for (float x : c) s += static_cast<double>(x) * x;
            n += c.size();
        }
        return n > 0 ? std::sqrt(s / static_cast<double>(n)) : 0.0;
    }
};

/// A real Processor driven as a host drives it.
template <typename Controller, typename Processor>
class Instance {
public:
    explicit Instance(const BlockRateHooks<Controller, Processor>& hooks) : hooks_(hooks) {
        using namespace Steinberg::Vst;
        proc_ = Steinberg::owned(new Processor());
        REQUIRE(proc_->initialize(&host_) == Steinberg::kResultOk);
        connection_ = Steinberg::FUnknownPtr<IConnectionPoint>(proc_->unknownCast());
        if (connection_) connection_->connect(&sink_);
        audio_ = Steinberg::FUnknownPtr<IAudioProcessor>(proc_->unknownCast());
        REQUIRE(audio_);
        if (hooks_.prepareInstance) hooks_.prepareInstance(*proc_);
        for (const BusDirection dir : {kInput, kOutput}) {
            for (Steinberg::int32 b = 0; b < proc_->getBusCount(kAudio, dir); ++b) {
                BusInfo info{};
                proc_->getBusInfo(kAudio, dir, b, info);
                proc_->activateBus(kAudio, dir, b, hooks_.activateAllBuses || (info.flags & BusInfo::kDefaultActive) != 0);
            }
            for (Steinberg::int32 b = 0; b < proc_->getBusCount(kEvent, dir); ++b) proc_->activateBus(kEvent, dir, b, true);
        }
    }
    Instance(const Instance&) = delete;
    Instance& operator=(const Instance&) = delete;
    ~Instance() {
        deactivate();
        if (connection_) connection_->disconnect(&sink_);
        proc_->terminate();
    }

    Processor& processor() { return *proc_; }

    bool loadState(const std::string& chunk) {
        if (chunk.empty()) return true;
        Steinberg::MemoryStream stream;
        Steinberg::int32 written = 0;
        stream.write(const_cast<char*>(chunk.data()), static_cast<Steinberg::int32>(chunk.size()), &written);
        stream.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
        return proc_->setState(&stream) == Steinberg::kResultOk;
    }

    std::string saveState() {
        Steinberg::MemoryStream stream;
        if (proc_->getState(&stream) != Steinberg::kResultOk) return {};
        return std::string(stream.getData(), static_cast<std::size_t>(stream.getSize()));
    }

    /// setupProcessing and the bus buffers, no activation (the instance must be inactive). false: refused.
    bool setup(double sr, Steinberg::int32 maxBlock) {
        using namespace Steinberg::Vst;
        REQUIRE_FALSE(active_);
        ProcessSetup ps{kRealtime, kSample32, maxBlock, sr};
        if (audio_->setupProcessing(ps) != Steinberg::kResultOk) return false;
        sampleRate_ = sr;
        maxBlock_ = maxBlock;
        buildBuses(kInput, inBuses_, inBuffers_);
        buildBuses(kOutput, outBuses_, outBuffers_);
        return true;
    }

    /// setActive(true) + setProcessing(true), with the last setup's configuration.
    void activate() {
        REQUIRE_FALSE(active_);
        REQUIRE(proc_->setActive(true) == Steinberg::kResultOk);
        audio_->setProcessing(true);
        active_ = true;
    }

    /// deactivate + setup + activate. false: setupProcessing refused the configuration.
    bool configure(double sr, Steinberg::int32 maxBlock) {
        deactivate();
        if (!setup(sr, maxBlock)) return false;
        activate();
        return true;
    }

    void deactivate() {
        if (!active_) return;
        audio_->setProcessing(false);
        proc_->setActive(false);
        active_ = false;
    }

    /// Plays the timeline from sample 0 with a fresh transport; renders tl.length samples (or maxSamples).
    Render play(const Timeline& tl, const ProbeScenario& sc, const BlockPlan& plan, std::int64_t maxSamples = -1,
                const FlushSpec* flush = nullptr) {
        using namespace Steinberg;
        using namespace Steinberg::Vst;
        REQUIRE(active_);
        Render r;
        r.sampleRate = sampleRate_;
        r.latency = audio_->getLatencySamples();
        r.tail = audio_->getTailSamples();
        const std::int64_t total = maxSamples >= 0 ? std::min(maxSamples, tl.length) : tl.length;
        for (const auto& bus : outBuses_) {
            for (std::size_t c = 0; c < bus.channels.size(); ++c) r.channels.emplace_back(static_cast<std::size_t>(total), 0.0f);
        }
        r.mainChannels = outBuses_.empty() ? 0 : outBuses_.front().channels.size();

        // The input signal of the whole render, computed once.
        std::vector<std::vector<std::vector<float>>> input(inBuses_.size());
        for (std::size_t b = 0; b < inBuses_.size(); ++b) {
            input[b].assign(inBuses_[b].channels.size(), std::vector<float>(static_cast<std::size_t>(total), 0.0f));
            if (!sc.inputSignal) continue;
            for (std::size_t c = 0; c < inBuses_[b].channels.size(); ++c) {
                for (std::int64_t i = 0; i < total; ++i) {
                    input[b][c][static_cast<std::size_t>(i)] =
                        sc.inputSignal(static_cast<int>(b), static_cast<int>(c), static_cast<double>(i) / sampleRate_);
                }
            }
        }

        AD::Events inEvents(8192);
        AD::Events outEvents(8192);
        Changes inChanges;
        Changes outChanges;
        ProcessContext ctx{};
        ctx.sampleRate = sampleRate_;
        ctx.tempo = sc.initialTempo;
        ctx.timeSigNumerator = 4;
        ctx.timeSigDenominator = 4;
        bool playing = sc.initiallyPlaying;
        double musicPos = 0.0;
        std::int64_t songSamples = 0;

        ProcessData data{};
        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numInputs = static_cast<int32>(inBuffers_.size());
        data.numOutputs = static_cast<int32>(outBuffers_.size());
        data.inputs = inBuffers_.empty() ? nullptr : inBuffers_.data();
        data.outputs = outBuffers_.empty() ? nullptr : outBuffers_.data();
        data.inputParameterChanges = &inChanges;
        data.outputParameterChanges = &outChanges;
        data.inputEvents = &inEvents;
        data.outputEvents = &outEvents;
        data.processContext = &ctx;

        std::uint64_t rng = 0x2545F4914F6CDD1Dull;
        const auto nextRand = [&rng] {
            rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17;
            return rng;
        };
        std::size_t evNext = 0, stepNext = 0, trNext = 0;
        bool flushed = flush == nullptr;

        struct Pt { ParamID id; int32 offset; double value; int order; };
        std::vector<Pt> pts;

        const auto runCall = [&](std::int64_t s, int32 n) {
            // Transport due at s (cuts guarantee none falls strictly inside the block).
            while (trNext < tl.transport.size() && tl.transport[trNext].pos <= s) {
                const auto& t = tl.transport[trNext++];
                if (t.kind == ProbeScenario::TransportKind::Tempo) ctx.tempo = t.bpm;
                else playing = t.kind == ProbeScenario::TransportKind::Play;
            }
            ctx.state = ProcessContext::kTempoValid | ProcessContext::kTimeSigValid | ProcessContext::kProjectTimeMusicValid |
                        ProcessContext::kBarPositionValid | ProcessContext::kContTimeValid |
                        (playing ? static_cast<Steinberg::uint32>(ProcessContext::kPlaying) : 0u);
            ctx.projectTimeMusic = musicPos;
            ctx.barPositionMusic = std::floor(musicPos / 4.0) * 4.0;
            ctx.projectTimeSamples = songSamples;
            ctx.continousTimeSamples = s;

            for (auto& bus : inBuses_) {
                for (auto& ch : bus.channels) std::fill(ch.begin(), ch.end(), 0.0f);
            }
            for (std::size_t b = 0; b < inBuses_.size(); ++b) {
                for (std::size_t c = 0; c < inBuses_[b].channels.size(); ++c) {
                    std::copy_n(input[b][c].begin() + s, n, inBuses_[b].channels[c].begin());
                }
                inBuffers_[b].silenceFlags = 0;
            }
            for (auto& bus : outBuses_) {
                for (auto& ch : bus.channels) std::fill(ch.begin(), ch.end(), 0.0f);
            }
            for (auto& buf : outBuffers_) buf.silenceFlags = 0;

            inEvents.clear();
            outEvents.clear();
            inChanges.clear();
            outChanges.clear();
            pts.clear();
            int order = 0;
            if (n > 0) {
                while (evNext < tl.events.size() && tl.events[evNext].pos < s + n) {
                    Event e = tl.events[evNext].e;
                    e.sampleOffset = static_cast<int32>(tl.events[evNext].pos - s);
                    REQUIRE(inEvents.addEvent(e) == kResultTrue);
                    ++evNext;
                }
                for (const auto& rp : tl.ramps) {
                    const std::int64_t e = s + n - 1;
                    if (rp.p1 < s || rp.p0 > e) continue;
                    // BlockEdgeKnots: a knot on the first sample of every covered block. OneKnotPerBlock: none.
                    if (s > rp.p0 && plan.hostModel == ProbeHostModel::BlockEdgeKnots)
                        pts.push_back({rp.id, 0, rp.at(s), order++});
                    if (rp.p0 >= s) {
                        const auto off = static_cast<int32>(rp.p0 - s);
                        if (rp.twoPointStart && off > 0) pts.push_back({rp.id, off - 1, rp.held, order++});
                        pts.push_back({rp.id, off, rp.from, order++});
                    }
                    if (rp.p1 <= e) pts.push_back({rp.id, static_cast<int32>(rp.p1 - s), rp.to, order++});
                    else pts.push_back({rp.id, static_cast<int32>(n - 1), rp.at(e), order++});
                }
                while (stepNext < tl.steps.size() && tl.steps[stepNext].pos < s + n) {
                    const auto& st = tl.steps[stepNext++];
                    const auto off = static_cast<int32>(std::max<std::int64_t>(0, st.pos - s));
                    // A step on a Continuous ID: the held value one sample earlier, so the curve is a step in every plan.
                    if (st.twoPoint && off > 0) pts.push_back({st.id, off - 1, st.held, order++});
                    pts.push_back({st.id, off, st.value, order++});
                }
            } else {
                // A zero-length call carries the steps and the events due here, as offset 0 of the next call would.
                while (evNext < tl.events.size() && tl.events[evNext].pos <= s) {
                    Event e = tl.events[evNext].e;
                    e.sampleOffset = 0;
                    REQUIRE(inEvents.addEvent(e) == kResultTrue);
                    ++evNext;
                }
                while (stepNext < tl.steps.size() && tl.steps[stepNext].pos <= s) {
                    const auto& st = tl.steps[stepNext++];
                    pts.push_back({st.id, 0, st.value, order++});
                }
            }
            if (!flushed && s >= flush->pos && (n == 0) == flush->asZeroBlock) {
                pts.push_back({flush->id, 0, flush->value, order++});
                flushed = true;
            }
            std::stable_sort(pts.begin(), pts.end(), [](const Pt& a, const Pt& b) {
                return a.id != b.id ? a.id < b.id : (a.offset != b.offset ? a.offset < b.offset : a.order < b.order);
            });
            for (std::size_t i = 0; i < pts.size(); ++i) {
                // Equal offsets in one queue: the later item (a step after a ramp point) wins.
                if (i + 1 < pts.size() && pts[i + 1].id == pts[i].id && pts[i + 1].offset == pts[i].offset) continue;
                int32 qi = 0;
                IParamValueQueue* q = inChanges.addParameterData(pts[i].id, qi);
                int32 pi = 0;
                q->addPoint(pts[i].offset, pts[i].value, pi);
            }

            data.numSamples = n;
            const tresult res = audio_->process(data);
            if (res != kResultOk) {
                if (r.processErrors == 0) r.firstError = res;
                ++r.processErrors;
            }
            if (n == 0) r.zeroCalls.push_back(s);
            if (n > 0) {
                r.blockStarts.push_back(s);
                std::size_t ch = 0;
                for (const auto& bus : outBuses_) {
                    for (const auto& c : bus.channels) {
                        auto& dst = r.channels[ch++];
                        for (int32 i = 0; i < n; ++i) {
                            const float x = c[static_cast<std::size_t>(i)];
                            if (!Krate::DSP::detail::isFinite(x)) ++r.nonFinite;
                            dst[static_cast<std::size_t>(s + i)] = x;
                        }
                    }
                }
            }
            for (int32 i = 0; i < outEvents.getEventCount(); ++i) {
                Event e{};
                outEvents.getEvent(i, e);
                OutEvent o;
                o.pos = s + e.sampleOffset;
                o.type = e.type;
                if (e.type == Event::kNoteOnEvent) {
                    o.pitch = e.noteOn.pitch;
                    o.velocity = e.noteOn.velocity;
                    o.channel = e.noteOn.channel;
                } else if (e.type == Event::kNoteOffEvent) {
                    o.pitch = e.noteOff.pitch;
                    o.velocity = e.noteOff.velocity;
                    o.channel = e.noteOff.channel;
                }
                r.events.push_back(o);
            }
            if (n > 0 && playing) {
                musicPos += static_cast<double>(n) / sampleRate_ * ctx.tempo / 60.0;
                songSamples += n;
            }
        };

        std::int64_t s = 0;
        while (s < total) {
            int32 n = plan.block;
            if (plan.varying) {
                // log-uniform in [1, 2048]
                const double u = static_cast<double>(nextRand() >> 11) * (1.0 / 9007199254740992.0);
                n = static_cast<int32>(std::clamp<double>(std::floor(std::exp(u * std::log(2049.0))), 1.0, 2048.0));
            }
            n = static_cast<int32>(std::min<std::int64_t>(n, total - s));
            for (std::size_t t = trNext; t < tl.transport.size(); ++t) {
                if (tl.transport[t].pos > s && tl.transport[t].pos < s + n) {
                    n = static_cast<int32>(tl.transport[t].pos - s);
                    break;
                }
            }
            if (plan.cutAtItems) {
                // Every event, step, ramp start and ramp end inside the block starts the next one.
                const auto cutAt = [&](std::int64_t p) {
                    if (p > s && p < s + n) n = static_cast<int32>(p - s);
                };
                for (std::size_t k = evNext; k < tl.events.size() && tl.events[k].pos < s + n; ++k) cutAt(tl.events[k].pos);
                for (std::size_t k = stepNext; k < tl.steps.size() && tl.steps[k].pos < s + n; ++k) cutAt(tl.steps[k].pos);
                for (const auto& rp : tl.ramps) {
                    cutAt(rp.p0);
                    cutAt(rp.p1);
                }
            }
            if (plan.zeros && (nextRand() & 3u) == 0u) runCall(s, 0);
            if (!flushed && flush->asZeroBlock && s >= flush->pos) runCall(s, 0);
            runCall(s, n);
            s += n;
        }
        return r;
    }

private:
    void buildBuses(Steinberg::Vst::BusDirection dir, std::vector<AD::AudioBus>& buses,
                    std::vector<Steinberg::Vst::AudioBusBuffers>& buffers) {
        using namespace Steinberg::Vst;
        const Steinberg::int32 count = proc_->getBusCount(kAudio, dir);
        buses.assign(static_cast<std::size_t>(count), {});
        buffers.assign(static_cast<std::size_t>(count), {});
        for (Steinberg::int32 b = 0; b < count; ++b) {
            SpeakerArrangement arrangement = 0;
            audio_->getBusArrangement(dir, b, arrangement);
            const Steinberg::int32 channels = SpeakerArr::getChannelCount(arrangement);
            auto& bus = buses[static_cast<std::size_t>(b)];
            bus.channels.assign(static_cast<std::size_t>(channels), std::vector<float>(static_cast<std::size_t>(maxBlock_)));
            bus.pointers.clear();
            for (auto& ch : bus.channels) bus.pointers.push_back(ch.data());
            auto& buf = buffers[static_cast<std::size_t>(b)];
            buf.numChannels = channels;
            buf.silenceFlags = 0;
            buf.channelBuffers32 = bus.pointers.empty() ? nullptr : bus.pointers.data();
        }
    }

    const BlockRateHooks<Controller, Processor>& hooks_;
    Steinberg::Vst::HostApplication host_;
    AD::SinkConnection sink_;
    Steinberg::IPtr<Processor> proc_;
    Steinberg::FUnknownPtr<Steinberg::Vst::IConnectionPoint> connection_;
    Steinberg::FUnknownPtr<Steinberg::Vst::IAudioProcessor> audio_;
    std::vector<AD::AudioBus> inBuses_, outBuses_;
    std::vector<Steinberg::Vst::AudioBusBuffers> inBuffers_, outBuffers_;
    double sampleRate_ = 44100.0;
    Steinberg::int32 maxBlock_ = 512;
    bool active_ = false;
};

/// The controller side: the IMidiMapping assignments (bus 0, channel 0) of every controller number.
template <typename Controller>
MidiMap resolveMidiMap(const std::vector<Steinberg::Vst::CtrlNumber>& wanted) {
    using namespace Steinberg::Vst;
    MidiMap map;
    if (wanted.empty()) return map;
    HostApplication host;
    auto controller = Steinberg::owned(new Controller());
    REQUIRE(controller->initialize(&host) == Steinberg::kResultOk);
    if (Steinberg::FUnknownPtr<IMidiMapping> mapping(controller->unknownCast()); mapping) {
        for (const CtrlNumber cc : wanted) {
            ParamID id = 0;
            if (mapping->getMidiControllerAssignment(0, 0, cc, id) == Steinberg::kResultTrue) map.emplace_back(cc, id);
        }
    }
    controller->terminate();
    return map;
}

/// The per-ID facts of every registered parameter: a fresh controller, initialised, given the scenario's state
/// chunk through setComponentState (when the chunk is not empty), then asked for each parameter's step count and
/// value and for every controller number's IMidiMapping assignment.
template <typename Controller>
ParamInfo resolveParamInfo(const std::string& stateChunk) {
    using namespace Steinberg::Vst;
    ParamInfo info;
    HostApplication host;
    auto controller = Steinberg::owned(new Controller());
    REQUIRE(controller->initialize(&host) == Steinberg::kResultOk);
    if (!stateChunk.empty()) {
        Steinberg::MemoryStream stream;
        Steinberg::int32 written = 0;
        stream.write(const_cast<char*>(stateChunk.data()), static_cast<Steinberg::int32>(stateChunk.size()), &written);
        stream.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
        INFO("the controller's setComponentState with the scenario's state chunk");
        REQUIRE(controller->setComponentState(&stream) == Steinberg::kResultOk);
    }
    const Steinberg::int32 count = controller->getParameterCount();
    for (Steinberg::int32 i = 0; i < count; ++i) {
        ParameterInfo pi{};
        if (controller->getParameterInfo(i, pi) != Steinberg::kResultOk) continue;
        info.push_back({pi.id, pi.stepCount, controller->getParamNormalized(pi.id), false});
    }
    if (Steinberg::FUnknownPtr<IMidiMapping> mapping(controller->unknownCast()); mapping) {
        for (CtrlNumber cc = 0; cc < kCountCtrlNumber; ++cc) {
            ParamID id = 0;
            if (mapping->getMidiControllerAssignment(0, 0, cc, id) != Steinberg::kResultTrue) continue;
            for (auto& p : info)
                if (p.id == id) p.controller = true;
        }
    }
    controller->terminate();
    return info;
}

inline MidiMap midiMapFor(const std::vector<ProbeScenario>& scenarios,
                          const std::function<MidiMap(const std::vector<Steinberg::Vst::CtrlNumber>&)>& resolve) {
    std::vector<Steinberg::Vst::CtrlNumber> wanted;
    for (const auto& sc : scenarios)
        for (const auto& m : sc.midi)
            if (std::find(wanted.begin(), wanted.end(), m.controller) == wanted.end()) wanted.push_back(m.controller);
    return resolve(wanted);
}

// ---- Environment: the only place the probe reads it ----
struct BlockRateEnvironment {
    std::string baselineMode;              // BLOCK_RATE_BASELINE: "", "shrink" or "record"
    std::filesystem::path rowsDir;         // BLOCK_RATE_ROWS_DIR
    bool printRows = false;                // BLOCK_RATE_PRINT_ROWS=1
    std::filesystem::path fingerprintDir;  // BLOCK_RATE_FINGERPRINT_DIR
};

inline BlockRateEnvironment readBlockRateEnvironment() {
    const auto get = [](const char* name) {
        const char* v = std::getenv(name);
        return v != nullptr ? std::string(v) : std::string();
    };
    BlockRateEnvironment env;
    env.baselineMode = get("BLOCK_RATE_BASELINE");
    env.rowsDir = get("BLOCK_RATE_ROWS_DIR");
    env.printRows = get("BLOCK_RATE_PRINT_ROWS") == "1";
    env.fingerprintDir = get("BLOCK_RATE_FINGERPRINT_DIR");
    return env;
}

inline void printProbeRow(const ProbeRow& row) {
    std::printf("PROBE %s | %s | %s | %s | %s = %s | bar %s | %s | %s\n", row.plugin.c_str(), row.scenario.c_str(),
                row.check.c_str(), row.config.c_str(), row.metric.c_str(), fmt(row.value).c_str(), fmt(row.bar).c_str(),
                row.verdict.c_str(), row.detail.c_str());
    std::fflush(stdout);
}

/// A CSV text field: in double quotes, a quote doubled, a newline as a space.
inline std::string csvQuote(const std::string& s) {
    std::string o = "\"";
    for (char c : s) {
        if (c == '"') o += "\"\"";
        else if (c == '\n') o += ' ';
        else o += c;
    }
    return o + "\"";
}

// ---- Rows ----
class RowSink {
public:
    RowSink(std::string plugin, std::filesystem::path dir, std::string caseName)
        : plugin_(std::move(plugin)) {
        const BlockRateEnvironment env = readBlockRateEnvironment();
        print_ = env.printRows;
        if (!env.rowsDir.empty()) dir = env.rowsDir;
        if (dir.empty()) return;  // no CSV
        std::string safe;
        for (char c : caseName) safe.push_back(std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '-' || c == '_' ? c : '_');
        path_ = dir / (plugin_ + "-" + safe + ".csv");
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
    }
    void add(ProbeRow row) {
        row.plugin = plugin_;
        if (print_ && row.verdict != "ok") printProbeRow(row);
        rows_.push_back(std::move(row));
    }
    std::vector<ProbeRow> finish() {
        if (path_.empty()) return std::move(rows_);
        static std::set<std::string> opened;  // the first write of a file in this process truncates it
        const bool fresh = opened.insert(path_.string()).second;
        std::ofstream out(path_, fresh ? std::ios::trunc : std::ios::app);
        if (fresh) out << "plugin,scenario,check,config,metric,value,unit,bar,verdict,detail\n";
        const auto q = csvQuote;
        for (const auto& r : rows_) {
            out << q(r.plugin) << ',' << q(r.scenario) << ',' << q(r.check) << ',' << q(r.config) << ',' << q(r.metric)
                << ',' << fmt(r.value, 8) << ',' << q(r.unit) << ',' << fmt(r.bar, 8) << ',' << r.verdict << ','
                << q(r.detail) << '\n';
        }
        return std::move(rows_);
    }

private:
    std::string plugin_;
    std::filesystem::path path_;
    std::vector<ProbeRow> rows_;
    bool print_ = false;
};

// ---- Null comparison ----
struct NullResult {
    double refPeak = 0.0;
    double residualPeakDb = -600.0;  // re the reference peak
    double residualRmsDb = -600.0;   // re the reference peak
    std::int64_t firstOver = -1;     // first sample over the bar (-1: none)
    std::size_t firstOverChannel = 0;
    std::size_t compared = 0;
};

inline NullResult compareRenders(const Render& ref, const Render& got, std::size_t maxSamples, double barLinear) {
    NullResult nr;
    nr.refPeak = ref.peak();
    const std::size_t n = std::min({ref.length(), got.length(), maxSamples});
    nr.compared = n;
    const double limit = barLinear * nr.refPeak;
    double maxDiff = 0.0, sum = 0.0;
    std::size_t count = 0;
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t c = 0; c < std::min(ref.channels.size(), got.channels.size()); ++c) {
            const double d = std::fabs(static_cast<double>(ref.channels[c][i]) - static_cast<double>(got.channels[c][i]));
            if (!(d <= limit) && nr.firstOver < 0) {
                nr.firstOver = static_cast<std::int64_t>(i);
                nr.firstOverChannel = c;
            }
            if (!(d <= maxDiff)) maxDiff = Krate::DSP::detail::isFinite(d) ? d : 1e30;
            sum += Krate::DSP::detail::isFinite(d) ? d * d : 1e60;
            ++count;
        }
    }
    if (nr.refPeak > 0.0) {
        nr.residualPeakDb = toDb(maxDiff / nr.refPeak);
        nr.residualRmsDb = toDb(std::sqrt(sum / static_cast<double>(std::max<std::size_t>(count, 1))) / nr.refPeak);
    } else {
        nr.residualPeakDb = maxDiff > 0.0 ? 600.0 : -600.0;
        nr.residualRmsDb = nr.residualPeakDb;
    }
    return nr;
}

inline std::string nullDetail(const NullResult& nr, const Timeline& tl, const Render& got) {
    std::ostringstream d;
    d << "rms " << fmt(nr.residualRmsDb, 4) << " dB; ";
    if (nr.firstOver < 0) {
        d << "no sample over the bar in " << nr.compared << " samples";
        return d.str();
    }
    d << "first over bar at sample " << nr.firstOver << " (" << fmt(static_cast<double>(nr.firstOver) / tl.sampleRate, 5)
      << " s, ch " << nr.firstOverChannel << "); " << nearestLandmark(tl, nr.firstOver);
    const auto it = std::upper_bound(got.blockStarts.begin(), got.blockStarts.end(), nr.firstOver);
    if (it != got.blockStarts.begin()) d << "; " << (nr.firstOver - *(it - 1)) << " samples into its block";
    return d.str();
}

// ---- Spectral analysis: one long radix-2 transform (Krate::DSP::FFT stops at 8192 points; octave_band_energy.h's
//      transform is local to its function and returns octave bands only) ----
inline void fftInPlace(std::vector<std::complex<double>>& a) {
    const std::size_t n = a.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const double ang = -2.0 * std::numbers::pi / static_cast<double>(len);
        const std::complex<double> wl(std::cos(ang), std::sin(ang));
        for (std::size_t i = 0; i < n; i += len) {
            std::complex<double> w(1.0, 0.0);
            for (std::size_t k = 0; k < len / 2; ++k) {
                const auto u = a[i + k];
                const auto v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

inline std::size_t pow2AtLeast(std::size_t n) {
    std::size_t p = 1;
    while (p < n) p <<= 1;
    return p;
}

inline constexpr int kNumBands = 24;
inline constexpr double kBandLoHz = 40.0;
inline constexpr double kBandHiHz = 16000.0;

/// Continuous-time power spectrum (energy per bin, sum over channels) of x[from, to), zero-padded to at least 1 s.
struct Spectrum {
    double df = 1.0;
    std::vector<double> energy;  // bins 0..n/2
};
inline Spectrum energySpectrum(const std::vector<std::vector<float>>& chans, std::size_t channelCount, double sr,
                               std::size_t from, std::size_t to) {
    Spectrum sp;
    const std::size_t len = to > from ? to - from : 0;
    const std::size_t n = pow2AtLeast(std::max<std::size_t>({len, static_cast<std::size_t>(sr), 2}));
    sp.df = sr / static_cast<double>(n);
    sp.energy.assign(n / 2 + 1, 0.0);
    std::vector<std::complex<double>> a(n);
    for (std::size_t c = 0; c < channelCount && c < chans.size(); ++c) {
        std::fill(a.begin(), a.end(), std::complex<double>{});
        for (std::size_t i = 0; i < len; ++i) a[i] = chans[c][from + i];
        fftInPlace(a);
        for (std::size_t k = 1; k < n / 2; ++k) sp.energy[k] += 2.0 * std::norm(a[k]) / static_cast<double>(n) / sr;
    }
    return sp;
}

inline std::vector<double> bandEnergiesDb(const Spectrum& sp) {
    std::vector<double> e(kNumBands, 0.0);
    const double ratio = std::pow(kBandHiHz / kBandLoHz, 1.0 / kNumBands);
    for (std::size_t k = 1; k < sp.energy.size(); ++k) {
        const double f = static_cast<double>(k) * sp.df;
        if (f < kBandLoHz || f >= kBandHiHz) continue;
        const int b = std::min(kNumBands - 1, static_cast<int>(std::floor(std::log(f / kBandLoHz) / std::log(ratio))));
        e[static_cast<std::size_t>(b)] += sp.energy[k];
    }
    // A band more than 60 dB below the strongest band reads as -60 dB: it is masked by that band, and what it holds is
    // the analysis floor and leakage (a block staircase, a window edge), not the sound.
    double mx = 0.0;
    for (double v : e) mx = std::max(mx, v);
    std::vector<double> db(kNumBands);
    for (int b = 0; b < kNumBands; ++b) db[static_cast<std::size_t>(b)] = 10.0 * std::log10(std::max(e[static_cast<std::size_t>(b)], mx * 1e-6 + 1e-300));
    return db;
}

/// Power-weighted centroid in [20 Hz, 16 kHz].
inline double centroidHz(const Spectrum& sp) {
    double num = 0.0, den = 0.0;
    for (std::size_t k = 1; k < sp.energy.size(); ++k) {
        const double f = static_cast<double>(k) * sp.df;
        if (f < 20.0 || f > kBandHiHz) continue;
        num += f * sp.energy[k];
        den += sp.energy[k];
    }
    return den > 0.0 ? num / den : 0.0;
}

/// The strongest component of x (sampled at fs) in [lo, hi] Hz, Hann-windowed, zero-padded x8, Gaussian (log-parabolic)
/// peak interpolation. atEdge: the maximum sits on the search edge. strength: the share of the search range's energy
/// in the peak's Hann main lobe (+-2 unpadded bins): about 1 for one sinusoid, small for noise (BR-204).
inline double peakFrequency(const std::vector<double>& x, double fs, double lo, double hi, bool& atEdge, double* strength = nullptr) {
    atEdge = false;
    const std::size_t len = x.size();
    if (len < 8) return 0.0;
    const std::size_t n = pow2AtLeast(len * 8);
    std::vector<std::complex<double>> a(n);
    for (std::size_t i = 0; i < len; ++i) {
        const double w = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(len - 1));
        a[i] = x[i] * w;
    }
    fftInPlace(a);
    const double df = fs / static_cast<double>(n);
    const auto kLo = static_cast<std::size_t>(std::max(1.0, std::ceil(lo / df)));
    const auto kHi = static_cast<std::size_t>(std::min(static_cast<double>(n / 2 - 2), std::floor(hi / df)));
    if (kHi <= kLo + 2) return 0.0;
    std::size_t best = kLo;
    double total = 0.0;
    for (std::size_t k = kLo; k <= kHi; ++k) {
        total += std::norm(a[k]);
        if (std::abs(a[k]) > std::abs(a[best])) best = k;
    }
    if (strength != nullptr) {
        const auto lobe = static_cast<std::size_t>(std::ceil(2.0 * static_cast<double>(n) / static_cast<double>(len)));
        double inLobe = 0.0;
        for (std::size_t k = best > kLo + lobe ? best - lobe : kLo; k <= std::min(kHi, best + lobe); ++k) inLobe += std::norm(a[k]);
        *strength = total > 0.0 ? inLobe / total : 0.0;
    }
    if (best == kLo || best == kHi) atEdge = true;
    const double m0 = std::log(std::abs(a[best - 1]) + 1e-300);
    const double m1 = std::log(std::abs(a[best]) + 1e-300);
    const double m2 = std::log(std::abs(a[best + 1]) + 1e-300);
    const double den = m0 - 2.0 * m1 + m2;
    const double delta = den != 0.0 ? 0.5 * (m0 - m2) / den : 0.0;
    return (static_cast<double>(best) + std::clamp(delta, -1.0, 1.0)) * df;
}

/// Envelope trace on a fixed 10 kHz time grid (rate-independent): RMS over 2 ms of the mean channel power. The window
/// keeps its fractional length in samples (the last sample weighted by the fraction), so a window of whole ripple
/// periods cancels the ripple at every rate (RULE-1210).
inline constexpr double kTraceRate = 10000.0;
inline std::vector<double> envelopeTrace(const Render& r, std::size_t latency, double windowSeconds = 0.002) {
    const double sr = r.sampleRate;
    const std::size_t chans = std::max<std::size_t>(1, r.mainChannels);
    const std::size_t n = r.length() > latency ? r.length() - latency : 0;
    const double Wf = std::max(1.0, windowSeconds * sr);
    const auto W = static_cast<std::size_t>(Wf);
    const double frac = Wf - static_cast<double>(W);
    std::vector<double> p(n, 0.0);
    double acc = 0.0;
    std::vector<double> inst(n, 0.0);
    for (std::size_t i = 0; i < n; ++i) {
        double v = 0.0;
        for (std::size_t c = 0; c < chans && c < r.channels.size(); ++c) {
            const double x = r.channels[c][i + latency];
            v += x * x;
        }
        inst[i] = v / static_cast<double>(chans);
        acc += inst[i];
        if (i >= W) acc -= inst[i - W];
        const double edge = i >= W ? frac * inst[i - W] : 0.0;
        p[i] = std::sqrt(std::max(0.0, (acc + edge) / Wf));
    }
    const auto m = static_cast<std::size_t>(static_cast<double>(n) / sr * kTraceRate);
    std::vector<double> trace(m, 0.0);
    for (std::size_t k = 0; k < m; ++k) {
        const double pos = static_cast<double>(k) / kTraceRate * sr;
        const auto i0 = static_cast<std::size_t>(pos);
        const double f = pos - static_cast<double>(i0);
        trace[k] = i0 + 1 < n ? p[i0] * (1.0 - f) + p[i0 + 1] * f : (i0 < n ? p[i0] : 0.0);
    }
    return trace;
}

/// First time (s) in [t0, t1) at which the trace rises to >= level (linear interpolation); < 0 if never.
inline double firstRise(const std::vector<double>& tr, double t0, double t1, double level) {
    const auto k0 = static_cast<std::size_t>(std::max(0.0, std::ceil(t0 * kTraceRate)));
    const auto k1 = std::min(tr.size(), static_cast<std::size_t>(std::max(0.0, t1 * kTraceRate)));
    for (std::size_t k = k0; k < k1; ++k) {
        if (tr[k] >= level) {
            if (k == k0 || tr[k] == tr[k - 1]) return static_cast<double>(k) / kTraceRate;
            const double f = (level - tr[k - 1]) / (tr[k] - tr[k - 1]);
            return (static_cast<double>(k - 1) + f) / kTraceRate;
        }
    }
    return -1.0;
}
/// First time (s) in [t0, t1) at which the trace falls to <= level; < 0 if never.
inline double firstFall(const std::vector<double>& tr, double t0, double t1, double level) {
    const auto k0 = static_cast<std::size_t>(std::max(0.0, std::ceil(t0 * kTraceRate)));
    const auto k1 = std::min(tr.size(), static_cast<std::size_t>(std::max(0.0, t1 * kTraceRate)));
    for (std::size_t k = k0; k < k1; ++k) {
        if (tr[k] <= level) {
            if (k == k0 || tr[k] == tr[k - 1]) return static_cast<double>(k) / kTraceRate;
            const double f = (tr[k - 1] - level) / (tr[k - 1] - tr[k]);
            return (static_cast<double>(k - 1) + f) / kTraceRate;
        }
    }
    return -1.0;
}
inline double maxIn(const std::vector<double>& tr, double t0, double t1, double* at = nullptr) {
    const auto k0 = static_cast<std::size_t>(std::max(0.0, t0 * kTraceRate));
    const auto k1 = std::min(tr.size(), static_cast<std::size_t>(std::max(0.0, t1 * kTraceRate)));
    double m = 0.0;
    for (std::size_t k = k0; k < k1; ++k) {
        if (tr[k] > m) {
            m = tr[k];
            if (at != nullptr) *at = static_cast<double>(k) / kTraceRate;
        }
    }
    return m;
}
/// The peak of the first burst in [t0, t1) (T9.33): from the first sample at or above half of `pk` (the trace's maximum
/// over the interval), the running maximum until the trace falls below half of it (that burst is over) or t1. On a
/// one-burst envelope it is pk and *at the time maxIn gives. *at: its time (s).
inline double firstBurstPeak(const std::vector<double>& tr, double t0, double t1, double pk, double* at) {
    const auto k0 = static_cast<std::size_t>(std::max(0.0, t0 * kTraceRate));
    const auto k1 = std::min(tr.size(), static_cast<std::size_t>(std::max(0.0, t1 * kTraceRate)));
    std::size_t k = k0;
    while (k < k1 && tr[k] < 0.5 * pk) ++k;
    double m = 0.0;
    for (; k < k1; ++k) {
        if (tr[k] > m) {
            m = tr[k];
            *at = static_cast<double>(k) / kTraceRate;
        } else if (tr[k] < 0.5 * m) {
            break;
        }
    }
    return m;
}

/// Dominant rate (Hz, 0.2 .. 40) of a control trace sampled at `fs`, linearly detrended.
inline double modulationRate(std::vector<double> x, double fs, double* strength) {
    const std::size_t n = x.size();
    if (n < 16) return 0.0;
    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i);
        sx += t; sy += x[i]; sxx += t * t; sxy += t * x[i];
    }
    const double dn = static_cast<double>(n);
    const double slope = (dn * sxy - sx * sy) / std::max(1e-30, dn * sxx - sx * sx);
    const double icpt = (sy - slope * sx) / dn;
    for (std::size_t i = 0; i < n; ++i) x[i] -= icpt + slope * static_cast<double>(i);
    bool edge = false;
    return peakFrequency(x, fs, 0.2, std::min(40.0, fs * 0.4), edge, strength);
}

/// The true peak of x[from, to): the larger of the sample peak and a 4x interpolation (three fractional phases of a
/// Hann-windowed sinc, 32 taps each, unit gain at DC), computed in double. A single transient's peak falls between
/// samples, differently at each rate (BR-210).
inline double truePeak(const std::vector<float>& x, std::size_t from, std::size_t to) {
    constexpr int kTaps = 32;
    constexpr int kHalf = kTaps / 2;
    static const std::array<std::array<double, kTaps>, 3> table = [] {
        std::array<std::array<double, kTaps>, 3> t{};
        for (int ph = 1; ph <= 3; ++ph) {
            const double frac = ph / 4.0;
            double sum = 0.0;
            for (int j = 0; j < kTaps; ++j) {
                const double u = static_cast<double>(j - (kHalf - 1)) - frac;  // tap offsets -15..16 around i + frac
                const double sinc = std::sin(std::numbers::pi * u) / (std::numbers::pi * u);
                const double w = 0.5 + 0.5 * std::cos(std::numbers::pi * u / kHalf);
                t[static_cast<std::size_t>(ph - 1)][static_cast<std::size_t>(j)] = sinc * w;
                sum += sinc * w;
            }
            for (auto& c : t[static_cast<std::size_t>(ph - 1)]) c /= sum;
        }
        return t;
    }();
    double pk = 0.0;
    for (std::size_t i = from; i < to; ++i) {
        pk = std::max(pk, std::fabs(static_cast<double>(x[i])));
        // Between samples only where the kernel has full support: zero padding at a render's edge would add the
        // overshoot of an abrupt start that the signal does not have.
        if (i < from + (kHalf - 1) || i + kHalf >= to) continue;
        const std::size_t base = i - (kHalf - 1);
        for (const auto& phase : table) {
            double v = 0.0;
            for (std::size_t j = 0; j < static_cast<std::size_t>(kTaps); ++j) v += phase[j] * static_cast<double>(x[base + j]);
            pk = std::max(pk, std::fabs(v));
        }
    }
    return pk;
}

// ---- Crossing bands and the level guard (T9.50, RULE-1211-PROBE-CROSSING-STRADDLE, user ruling 2026-12-11) ----
// A crossing time on a slow or rippled slope moves by more than its bar for a level difference of a few hundredths of a
// dB. So each crossing a time row is built from also carries its time range over the levels within +-kCrossingBandDb
// of its nominal level, and a row is judged on the gap between the two renders' ranges, but only when an independent
// level guard passes: the two envelope traces, smoothed by a centred power boxcar (guardWindowSeconds), agree within
// kLevelGuardDb rms over the metric's interval. A real time shift on a slope, or a level change over the interval,
// fails the guard, and the row is judged on its nominal difference.
inline constexpr double kCrossingBandDb = 0.1;
inline constexpr double kLevelGuardDb = 0.25;

struct CrossingBand {
    double lo = 0.0, hi = -1.0;   // the crossing time (ms) over the band; lo > hi: none
    double from = 0.0, to = 0.0;  // the level guard's interval (s)
    double floorDb = -30.0;       // the guard reads where the 44.1 kHz smoothed level is above this re its maximum
};

/// [lo, hi] (s) of a crossing time over the levels level / g .. level x g (g: kCrossingBandDb). `at(level)` is the
/// crossing time (s), < 0 when there is none; `rising`: a higher level crosses later. An edge without a crossing: the
/// nominal time alone.
template <typename At>
std::pair<double, double> crossingRange(const At& at, double level, bool rising) {
    const double g = std::pow(10.0, kCrossingBandDb / 20.0);
    const double a = at(level / g);
    const double b = at(level * g);
    if (a < 0.0 || b < 0.0) {
        const double m = at(level);
        return {m, m};
    }
    return rising ? std::pair{a, b} : std::pair{b, a};
}

// ---- Per-render features (B2) ----
struct Features {
    double latencyMs = 0.0;
    double peakDb = -600.0, rmsDb = -600.0;  // peakDb: the true peak (truePeak)
    std::vector<double> onsetsMs;  // per onset, re its scheduled time; kNa: not found, kNaGated: sound before the event
    double attackMs = -1.0, decayMs = -1.0, releaseMs = -1.0, tailMs = -1.0;
    double envPeakAt = -1.0;  // the trace peak (s) of the first onset, whose level scales attack and decay
    bool tailBeyond = false;
    double offLevel = -1.0;  // the trace level at the end of the playing; -1: the playing ends outside the render
    double modWindowSec = 0.0;  // the modulation analysis window (s); 0: not analysed
    double modLevelHz = 0.0, modLevelStrength = 0.0, modCentroidHz = 0.0, modCentroidStrength = 0.0;
    std::vector<double> echoesMs;
    std::vector<double> bandsDb;
    double centroid = 0.0;
    double correlation = 1.0;
    bool hasCorrelation = false;
    std::vector<double> pitchHz;  // per window; 0: n/a
    std::vector<bool> pitchEdge;
    std::map<std::string, CrossingBand> bands;  // per crossing-time metric (attack_ms, ..., onset_ms[k]), T9.50
    std::vector<double> trace;                  // the envelope trace (kTraceRate) the level guard smooths
    double guardWindowSec = 0.02;               // the level guard's smoothing window (guardWindowSeconds)
};

inline constexpr double kNa = -1e9;
inline constexpr double kNaGated = -2e9;  // an onset with sound above its threshold in the 5 ms before the event
inline constexpr double kModStrengthFloor = 0.5;  // a modulation rate below this main-lobe share is not a rate
// The audibility floor of the release and tail measurement (user ruling, 2026-12-10, T7.6): -100 dBFS on the envelope
// trace. Below it at note-off, release (-20 dB under it) and tail (-60 dB under it) measure float rounding and flush
// thresholds, not sound, so both are n/a.
inline constexpr double kReleaseFloor = 1e-5;

inline double midiHz(int pitch) { return 440.0 * std::pow(2.0, (pitch - 69) / 12.0); }

/// The scenario's onset times (s): note-ons and extra onsets, sorted.
inline std::vector<double> onsetTimes(const ProbeScenario& sc) {
    std::vector<double> t;
    for (const auto& n : sc.notes) t.push_back(n.time);
    for (double x : sc.extraOnsets) t.push_back(x);
    std::sort(t.begin(), t.end());
    t.erase(std::unique(t.begin(), t.end()), t.end());
    return t;
}
/// The end of the playing (s): the last note-off, or the input end.
inline double playingEnd(const ProbeScenario& sc) {
    double e = -1.0;
    for (const auto& n : sc.notes) e = std::max(e, n.time + n.length);
    if (sc.inputEnd >= 0.0) e = std::max(e, sc.inputEnd);
    return e;
}
/// The resolved pitch windows: a window with t0 < 0 takes the first note's sustain, expectHz 0 its MIDI pitch.
inline std::vector<ProbeScenario::PitchWindow> pitchWindowsOf(const ProbeScenario& sc) {
    std::vector<ProbeScenario::PitchWindow> w = sc.pitchWindows;
    for (auto& pw : w) {
        if (!sc.notes.empty()) {
            const auto& n = sc.notes.front();
            if (pw.t0 < 0.0) {
                pw.t0 = n.time + std::min(0.3, 0.4 * n.length);
                pw.t1 = n.time + n.length - 0.02;
            }
            if (pw.expectHz <= 0.0) pw.expectHz = midiHz(n.pitch);
        }
    }
    return w;
}

/// The envelope trace's RMS window (s): the scenario's override, else two periods of the lowest fundamental the
/// scenario names (its pitch windows' expected Hz, its input's tone bursts and, when notes are pitches, its notes),
/// clamped to [2, 50] ms; 2 ms when it names none. Two periods of the fundamental are four periods of its power ripple,
/// which then cancels (BR-217): a 2 ms window kept 0.61 of a 130.8 Hz note's ripple and snapped crossings to its crests;
/// it nulled only multiples of 500 Hz, so a 440 Hz burst's decay and a 330 Hz burst's onset snapped too (RULE-1210).
inline double envelopeWindowSeconds(const ProbeScenario& sc, bool notesArePitches) {
    if (sc.envWindow > 0.0) return sc.envWindow;
    double fLow = 0.0;
    const auto take = [&fLow](double hz) {
        if (hz > 0.0 && (fLow <= 0.0 || hz < fLow)) fLow = hz;
    };
    if (sc.pitched)
        for (const auto& pw : pitchWindowsOf(sc)) take(pw.expectHz);
    for (const double hz : sc.burstHz) take(hz);
    if (notesArePitches)
        for (const auto& n : sc.notes) take(midiHz(n.pitch));
    if (fLow <= 0.0) return 0.002;
    return std::clamp(2.0 / fLow, 0.002, 0.05);
}

/// The level guard's smoothing window (s), T9.50: 20 ms (T9.2's level classification measure), 4 ms when the
/// scenario's notes trigger hits rather than pitches (notesArePitches false: a note number selects a pad), whose hits
/// last a few ms.
inline double guardWindowSeconds(const ProbeScenario& sc, bool notesArePitches) {
    return !notesArePitches && !sc.notes.empty() ? 0.004 : 0.02;
}

/// The level, spectrum and envelope trace of one render, or their power means over a set of renders (T9.33).
struct FeatureMeans {
    double meanSquare = 0.0;    // x^2 over every sample of every main channel
    Spectrum spectrum;          // energySpectrum
    std::vector<double> trace;  // envelopeTrace (RMS on the 10 kHz grid)
};

/// collect: receives this render's level, spectrum and trace. means: level, spectrum and trace are taken from it
/// instead of the render (a stochastic scenario's power means; the render then only gives its rate and latency).
inline Features extractFeatures(const Render& r, const ProbeScenario& sc, bool notesArePitches = true,
                                const FeatureMeans* means = nullptr, FeatureMeans* collect = nullptr) {
    Features f;
    const double sr = r.sampleRate;
    const std::size_t lat = std::min<std::size_t>(r.latency, r.length());
    f.latencyMs = 1000.0 * static_cast<double>(r.latency) / sr;
    const std::size_t n = r.length() - lat;
    const std::size_t chans = std::max<std::size_t>(1, r.mainChannels);
    // Level.
    {
        double pk = 0.0, s = 0.0;
        for (std::size_t c = 0; c < chans && c < r.channels.size(); ++c) {
            for (std::size_t i = 0; i < n; ++i) {
                const double x = r.channels[c][i + lat];
                s += x * x;
            }
            pk = std::max(pk, truePeak(r.channels[c], lat, lat + n));
        }
        f.peakDb = toDb(pk);
        const double ms = means != nullptr ? means->meanSquare : s / static_cast<double>(std::max<std::size_t>(1, n * chans));
        if (collect != nullptr) collect->meanSquare = ms;
        f.rmsDb = toDb(std::sqrt(ms));
    }
    // Spectrum, bands, centroid.
    {
        std::vector<std::vector<float>> shifted;
        for (std::size_t c = 0; c < chans && c < r.channels.size(); ++c)
            shifted.emplace_back(r.channels[c].begin() + static_cast<std::ptrdiff_t>(lat), r.channels[c].end());
        const Spectrum sp = means != nullptr ? means->spectrum : energySpectrum(shifted, shifted.size(), sr, 0, n);
        if (collect != nullptr) collect->spectrum = sp;
        f.bandsDb = bandEnergiesDb(sp);
        f.centroid = centroidHz(sp);
        if (shifted.size() >= 2) {
            double sxy = 0, sxx = 0, syy = 0, mx = 0, my = 0;
            for (std::size_t i = 0; i < n; ++i) { mx += shifted[0][i]; my += shifted[1][i]; }
            mx /= static_cast<double>(std::max<std::size_t>(1, n));
            my /= static_cast<double>(std::max<std::size_t>(1, n));
            for (std::size_t i = 0; i < n; ++i) {
                const double a = shifted[0][i] - mx, b = shifted[1][i] - my;
                sxy += a * b; sxx += a * a; syy += b * b;
            }
            f.hasCorrelation = sxx > 0.0 && syy > 0.0;
            f.correlation = f.hasCorrelation ? sxy / std::sqrt(sxx * syy) : 1.0;
        }
    }
    const std::vector<double> tr = means != nullptr ? means->trace : envelopeTrace(r, lat, envelopeWindowSeconds(sc, notesArePitches));
    if (collect != nullptr) collect->trace = tr;
    const double dur = static_cast<double>(tr.size()) / kTraceRate;
    const std::vector<double> onsets = onsetTimes(sc);
    // Onsets: the first rise, from the event on, to 10 % of the local peak (the next 200 ms). Gated (kNaGated) when the
    // trace is at or above that threshold anywhere in the 5 ms before the event: another sound is still there (BR-210,
    // BR-231).
    for (std::size_t k = 0; k < onsets.size(); ++k) {
        const double t = onsets[k];
        const double tNext = k + 1 < onsets.size() ? onsets[k + 1] : dur;
        const double pk = maxIn(tr, t, std::min(t + 0.2, tNext));
        const double thr = 0.1 * pk;
        const double before = maxIn(tr, std::max(0.0, t - 0.005), t);
        double v = kNa;
        if (pk > 1e-7) {
            if (before >= thr) {
                v = kNaGated;
            } else {
                const double x = firstRise(tr, t, std::min(t + 0.2, tNext), thr);
                if (x >= 0.0) {
                    v = 1000.0 * (x - t);
                    const auto onr = crossingRange(
                        [&](double lv) { return firstRise(tr, t, std::min(t + 0.2, tNext), std::min(lv, pk)); }, thr, true);
                    f.bands["onset_ms[" + std::to_string(k) + "]"] = {1000.0 * (onr.first - t), 1000.0 * (onr.second - t), t,
                                                                      t + 0.2, -30.0};
                }
            }
        }
        f.onsetsMs.push_back(v);
    }
    const double end = playingEnd(sc);
    // Attack / decay of the first onset.
    if (!onsets.empty()) {
        const double t = onsets.front();
        double noteEnd = dur;
        if (!sc.notes.empty()) noteEnd = std::min(dur, sc.notes.front().time + sc.notes.front().length);
        if (onsets.size() > 1) noteEnd = std::min(noteEnd, onsets[1]);
        double pkAt = t;
        double pk = maxIn(tr, t, noteEnd, &pkAt);
        // A stochastic scenario (T9.33) measures attack and decay on its first burst's peak: on a multi-burst envelope
        // (a clap) whose bursts peak close together, the overall maximum, and the 90 % crossing with it, moves between
        // bursts from one realisation or rate to the next (28.1 ms against 1.7 ms, run 24). One burst: the same peak.
        if (sc.stochastic && pk > 1e-7) pk = firstBurstPeak(tr, t, noteEnd, pk, &pkAt);
        if (pk > 1e-7) {
            f.envPeakAt = pkAt;
            const double a10 = firstRise(tr, t - 0.005, noteEnd, 0.1 * pk);
            const double a90 = firstRise(tr, t - 0.005, noteEnd, 0.9 * pk);
            const auto rise = [&](double lv) { return firstRise(tr, t - 0.005, noteEnd, std::min(lv, pk)); };
            const auto a10r = crossingRange(rise, 0.1 * pk, true);
            const auto a90r = crossingRange(rise, 0.9 * pk, true);
            if (a10 >= 0.0 && a90 >= a10) {
                f.attackMs = 1000.0 * (a90 - a10);
                f.bands["attack_ms"] = {1000.0 * (a90r.first - a10r.second), 1000.0 * (a90r.second - a10r.first), t,
                                        noteEnd, -30.0};
            }
            // Decay runs from the rise through 0.9 x peak, not from the peak itself: on a flat top a sub-ripple level
            // difference moves the argmax by whole ripple periods or across the plateau (RULE-1210).
            if (a90 >= 0.0) {
                const double d = firstFall(tr, a90, noteEnd, 0.5 * pk);
                if (d >= 0.0) {
                    f.decayMs = 1000.0 * (d - a90);
                    const auto dr = crossingRange([&](double lv) { return firstFall(tr, a90, noteEnd, lv); }, 0.5 * pk, false);
                    f.bands["decay_ms"] = {1000.0 * (dr.first - a90r.second), 1000.0 * (dr.second - a90r.first), t, noteEnd,
                                           -30.0};
                }
            }
        }
    }
    // Release (-20 dB re the level at the end of the playing) and tail (-60 dB, last time above); neither below the
    // audibility floor (kReleaseFloor) at the end of the playing.
    if (end >= 0.0 && end < dur) {
        const auto kEnd = static_cast<std::size_t>(end * kTraceRate);
        const double eOff = kEnd < tr.size() ? tr[kEnd] : 0.0;
        f.offLevel = eOff;
        if (eOff >= kReleaseFloor) {
            const double rel = firstFall(tr, end, dur, 0.1 * eOff);
            if (rel >= 0.0) {
                f.releaseMs = 1000.0 * (rel - end);
                const auto rr = crossingRange([&](double lv) { return firstFall(tr, end, dur, lv); }, 0.1 * eOff, false);
                f.bands["release_ms"] = {1000.0 * (rr.first - end), 1000.0 * (rr.second - end), end, dur, -30.0};
            }
            const auto lastAbove = [&](double level) {
                std::size_t last = kEnd;
                for (std::size_t k = kEnd; k < tr.size(); ++k)
                    if (tr[k] >= level) last = k;
                return last;
            };
            // The crossing is interpolated between the last trace sample at or above the level and the next one, so
            // the tail resolves far finer than the 0.1 ms trace step (RULE-1210-OPEN-TAIL-RESOLUTION).
            const auto tailAt = [&](double level) {
                const std::size_t last = lastAbove(level);
                double lastAt = static_cast<double>(last);
                if (last + 1 < tr.size() && tr[last] > tr[last + 1]) lastAt += (tr[last] - level) / (tr[last] - tr[last + 1]);
                return lastAt / kTraceRate;
            };
            f.tailBeyond = lastAbove(1e-3 * eOff) + 1 >= tr.size();
            f.tailMs = 1000.0 * (tailAt(1e-3 * eOff) - end);
            const auto tlr = crossingRange(tailAt, 1e-3 * eOff, false);
            f.bands["tail_minus60_ms"] = {1000.0 * (tlr.first - end), 1000.0 * (tlr.second - end), end, dur, -60.0};
        }
    }
    // Modulation rate of the level and of the spectral centroid.
    if (sc.modulated) {
        double m0 = sc.modFrom, m1 = sc.modTo;
        if (m0 < 0.0) m0 = onsets.empty() ? 0.2 : onsets.front() + 0.2;
        if (m1 < 0.0) m1 = end > m0 ? end : dur;
        m1 = std::min(m1, dur);
        if (m1 - m0 >= 0.5) {
            f.modWindowSec = m1 - m0;
            std::vector<double> lvl;
            for (double t = m0; t < m1; t += 0.001) lvl.push_back(tr[std::min(tr.size() - 1, static_cast<std::size_t>(t * kTraceRate))]);
            f.modLevelHz = modulationRate(lvl, 1000.0, &f.modLevelStrength);
            // Centroid trace: 20 ms frames, 5 ms hop.
            std::vector<double> cen;
            const auto frame = static_cast<std::size_t>(std::llround(0.02 * sr));
            for (double t = m0; t + 0.02 < m1; t += 0.005) {
                const auto i0 = lat + static_cast<std::size_t>(std::llround(t * sr));
                if (i0 + frame > r.length()) break;
                std::vector<std::complex<double>> a(pow2AtLeast(frame));
                std::vector<double> e(a.size() / 2 + 1, 0.0);
                for (std::size_t c = 0; c < chans && c < r.channels.size(); ++c) {
                    std::fill(a.begin(), a.end(), std::complex<double>{});
                    for (std::size_t i = 0; i < frame; ++i) {
                        const double w = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(frame - 1));
                        a[i] = r.channels[c][i0 + i] * w;
                    }
                    fftInPlace(a);
                    for (std::size_t k = 1; k < e.size(); ++k) e[k] += std::norm(a[k]);
                }
                const double df = sr / static_cast<double>(a.size());
                double num = 0.0, den = 0.0;
                for (std::size_t k = 1; k < e.size(); ++k) {
                    const double fr = static_cast<double>(k) * df;
                    if (fr < 20.0 || fr > kBandHiHz) continue;
                    num += fr * e[k];
                    den += e[k];
                }
                cen.push_back(den > 0.0 ? num / den : (cen.empty() ? 0.0 : cen.back()));
            }
            f.modCentroidHz = modulationRate(cen, 200.0, &f.modCentroidStrength);
        }
    }
    // Release of a modulated scenario (user ruling (a), 2026-12-11, RULE-1210-OPEN-MODULATED-RELEASE): read on the trace
    // smoothed over one modulation period (the declared rate, else the measured level rate when it is a rate), a
    // centred RMS of the trace, both the level at the end of the playing and the -20 dB crossing; an amplitude-
    // modulation trough then cannot decide the crossing. Tail and the audibility floor stay on the raw trace.
    if (sc.modulated && f.offLevel >= kReleaseFloor) {
        double modHz = sc.expectModHz;
        if (modHz <= 0.0 && f.modLevelStrength >= kModStrengthFloor) modHz = f.modLevelHz;
        if (modHz > 0.0) {
            const std::size_t m = tr.size();
            std::vector<double> cum(m + 1, 0.0);  // cum[j]: sum of tr^2 over [0, j)
            for (std::size_t k = 0; k < m; ++k) cum[k + 1] = cum[k] + tr[k] * tr[k];
            // Integral of tr^2 (sample k spans [k - 0.5, k + 0.5)) from -0.5 to x, x clamped to the trace.
            const auto integral = [&](double x) {
                x = std::clamp(x, -0.5, static_cast<double>(m) - 0.5);
                const auto j = std::min(m - 1, static_cast<std::size_t>(x + 0.5));
                return cum[j] + (x + 0.5 - static_cast<double>(j)) * tr[j] * tr[j];
            };
            const double half = 0.5 * kTraceRate / modHz;
            std::vector<double> smooth(m, 0.0);
            for (std::size_t k = 0; k < m; ++k) {
                const double x = static_cast<double>(k);
                const double lo = std::max(-0.5, x - half), hi = std::min(static_cast<double>(m) - 0.5, x + half);
                smooth[k] = std::sqrt(std::max(0.0, (integral(hi) - integral(lo)) / std::max(1e-12, hi - lo)));
            }
            const auto kEnd = static_cast<std::size_t>(end * kTraceRate);
            const double eOffSmooth = kEnd < m ? smooth[kEnd] : 0.0;
            const double rel = firstFall(smooth, end, dur, 0.1 * eOffSmooth);
            f.releaseMs = rel >= 0.0 ? 1000.0 * (rel - end) : -1.0;
            f.bands.erase("release_ms");
            if (rel >= 0.0) {
                const auto rr =
                    crossingRange([&](double lv) { return firstFall(smooth, end, dur, lv); }, 0.1 * eOffSmooth, false);
                f.bands["release_ms"] = {1000.0 * (rr.first - end), 1000.0 * (rr.second - end), end, dur, -30.0};
            }
        }
    }
    // Echo times, from the declared delay d (BR-218): the dry burst's trace peak tp in [t0, t0 + min(d / 2, 0.2 s));
    // echo k (1..4) is the trace maximum in tp + k d +- max(10 ms, d / 4), accepted when it is at least 5 % of the dry
    // peak and not on the window's edge; the first echo not accepted ends the list. No declared delay: none.
    if (sc.echoes && sc.echoDelay > 0.0 && !onsets.empty()) {
        const double t0 = onsets.front();
        const double d = sc.echoDelay;
        double tp = t0;
        const double dry = maxIn(tr, t0, t0 + std::min(0.5 * d, 0.2), &tp);
        for (int k = 1; k <= 4 && dry > 1e-7; ++k) {
            const double half = std::max(0.01, 0.25 * d);
            const double lo = tp + k * d - half;
            const double hi = tp + k * d + half;
            if (hi > dur) break;
            double at = lo;
            const double m = maxIn(tr, lo, hi, &at);
            const auto k0 = static_cast<std::int64_t>(std::max(0.0, lo * kTraceRate));
            const auto k1 = static_cast<std::int64_t>(std::min(static_cast<double>(tr.size()), hi * kTraceRate));
            const auto kAt = std::llround(at * kTraceRate);
            if (m < 0.05 * dry || kAt <= k0 || kAt >= k1 - 1) break;
            f.echoesMs.push_back(1000.0 * (at - tp));
        }
    }
    // Pitch per window.
    if (sc.pitched) {
        for (const auto& pw : pitchWindowsOf(sc)) {
            double hz = 0.0;
            bool edge = false;
            if (pw.t1 - pw.t0 >= 0.05 && pw.expectHz > 0.0) {
                const auto i0 = lat + static_cast<std::size_t>(std::llround(pw.t0 * sr));
                const auto i1 = std::min(r.length(), lat + static_cast<std::size_t>(std::llround(pw.t1 * sr)));
                if (i1 > i0 + 8) {
                    std::vector<double> mono(i1 - i0, 0.0);
                    for (std::size_t c = 0; c < chans && c < r.channels.size(); ++c)
                        for (std::size_t i = i0; i < i1; ++i) mono[i - i0] += r.channels[c][i] / static_cast<double>(chans);
                    hz = peakFrequency(mono, sr, pw.expectHz * std::pow(2.0, -0.5), pw.expectHz * std::pow(2.0, 0.5), edge);
                }
            }
            f.pitchHz.push_back(hz);
            f.pitchEdge.push_back(edge);
        }
    }
    f.trace = tr;
    f.guardWindowSec = guardWindowSeconds(sc, notesArePitches);
    return f;
}

inline std::string rateLabel(double sr) {
    const double k = sr / 1000.0;
    return fmt(k, 4) + "k";
}

inline std::string verdictOf(double absDiff, double bar) {
    if (!(absDiff <= bar)) return "bad";
    if (absDiff > 0.5 * bar) return "suspicious";
    return "ok";
}

/// The trace smoothed by a centred boxcar of its power, `window` s wide (T9.2's level classification measure): sample k
/// is the RMS of samples k - W/2 + 1 .. k + W/2, zero outside the trace.
inline std::vector<double> powerSmoothed(const std::vector<double>& tr, double window) {
    const std::size_t w = std::max<std::size_t>(2, static_cast<std::size_t>(std::llround(window * kTraceRate)));
    const std::size_t h = w / 2;
    std::vector<double> cum(tr.size() + 1, 0.0);
    for (std::size_t k = 0; k < tr.size(); ++k) cum[k + 1] = cum[k] + tr[k] * tr[k];
    std::vector<double> out(tr.size(), 0.0);
    for (std::size_t k = 0; k < tr.size(); ++k) {
        const std::size_t lo = k + 1 >= h ? k + 1 - h : 0;
        const std::size_t hi = std::min(tr.size(), k + h + 1);
        out[k] = std::sqrt(std::max(0.0, cum[hi] - cum[lo]) / static_cast<double>(w));
    }
    return out;
}

/// The level guard of a crossing-time row (T9.50): the RMS (dB) of the difference between the two renders' smoothed
/// traces (powerSmoothed, `window` s), read every 1 ms over the band's interval wherever the 44.1 kHz smoothed level
/// is above the band's floor re its maximum over the interval. < 0: no reading above the floor.
inline double levelGuardDb(const Features& fr, const Features& f, const CrossingBand& band, double window) {
    const std::vector<double> sa = powerSmoothed(fr.trace, window);
    const std::vector<double> sb = powerSmoothed(f.trace, window);
    const auto k0 = static_cast<std::size_t>(std::max(0.0, std::ceil(band.from * kTraceRate)));
    const std::size_t k1 = std::min(sa.size(), static_cast<std::size_t>(std::max(0.0, std::ceil(band.to * kTraceRate))));
    double mx = 0.0;
    for (std::size_t k = k0; k < k1; ++k) mx = std::max(mx, sa[k]);
    const double floor = mx * std::pow(10.0, band.floorDb / 20.0);
    const auto step = static_cast<std::size_t>(std::llround(0.001 * kTraceRate));
    double s = 0.0;
    int n = 0;
    for (std::size_t k = k0; k < std::min(k1, sb.size()); k += step) {
        if (!(sa[k] > 0.0) || sa[k] < floor) continue;
        const double d = 20.0 * std::log10(std::max(sb[k], 1e-12) / sa[k]);
        s += d * d;
        ++n;
    }
    return n > 0 ? std::sqrt(s / n) : -1.0;
}

struct CrossingJudgement {
    double value = 0.0;  // what the row's verdict reads (ms)
    std::string detail;  // appended to the row's detail; empty when the metric has no band
};

/// The judged value of a crossing-time row (T9.50): the gap between the two renders' crossing bands (0 when they
/// overlap), signed as the nominal difference, when the level guard passes (at most kLevelGuardDb); otherwise, and for
/// a metric without a band at either rate, the nominal difference (here - 44.1k).
inline CrossingJudgement judgeCrossing(const Features& fr, const Features& f, const std::string& metric, double nominal) {
    const auto ia = fr.bands.find(metric);
    const auto ib = f.bands.find(metric);
    if (ia == fr.bands.end() || ib == f.bands.end()) return {nominal, {}};
    const CrossingBand& a = ia->second;
    const CrossingBand& b = ib->second;
    if (a.lo > a.hi || b.lo > b.hi) return {nominal, {}};
    const double gap = a.hi < b.lo ? b.lo - a.hi : b.hi < a.lo ? a.lo - b.hi : 0.0;
    const double guard = levelGuardDb(fr, f, a, fr.guardWindowSec);
    std::string d = "; nominal difference " + fmt(nominal, 5) + " ms; +-" + fmt(kCrossingBandDb, 2) + " dB band [" +
                    fmt(b.lo, 5) + ", " + fmt(b.hi, 5) + "] ms here, [" + fmt(a.lo, 5) + ", " + fmt(a.hi, 5) +
                    "] ms at 44.1k, gap " + fmt(gap, 5) + " ms; level guard ";
    CrossingJudgement j{nominal, {}};
    if (guard < 0.0) {
        d += "n/a (no level above the floor): judged on the nominal difference";
    } else {
        d += fmt(guard, 3) + " dB rms (" + fmt(1000.0 * fr.guardWindowSec, 3) + " ms smoothing)";
        if (guard <= kLevelGuardDb) {
            d += ", judged on the gap";
            j.value = nominal < 0.0 && gap > 0.0 ? -gap : gap;
        } else {
            d += " > " + fmt(kLevelGuardDb, 3) + " dB: judged on the nominal difference";
        }
    }
    j.detail = d;
    return j;
}

// ---- Stochastic scenarios: N-seed means (T9.33) ----
/// Sums over a set of renders of one scenario at one rate (salts of hooks.reseedNoise): the power sums of level,
/// spectrum and envelope trace, and the per-render peak (dB), correlation, pitch and centroid modulation, whose means
/// are judged. Two sets of the same rate add up (mergeSeedSets).
struct SeedSet {
    std::size_t count = 0;
    double sampleRate = 0.0;
    Steinberg::uint32 latency = 0;
    double meanSquareSum = 0.0;
    Spectrum spectrumSum;               // energy summed over the renders
    std::vector<double> traceSquareSum;  // trace^2 summed over the renders
    double peakDbSum = 0.0;
    double correlationSum = 0.0;
    std::size_t correlationCount = 0;
    std::vector<double> pitchSum;
    std::vector<std::size_t> pitchCount;
    std::vector<bool> pitchEdge;
    double modCentroidHzSum = 0.0, modCentroidStrengthSum = 0.0;
};

inline void mergeSeedSets(SeedSet& a, const SeedSet& b) {
    if (b.count == 0) return;
    if (a.count == 0) {
        a = b;
        return;
    }
    REQUIRE(a.spectrumSum.energy.size() == b.spectrumSum.energy.size());
    REQUIRE(a.traceSquareSum.size() == b.traceSquareSum.size());
    REQUIRE(a.pitchSum.size() == b.pitchSum.size());
    a.count += b.count;
    a.meanSquareSum += b.meanSquareSum;
    for (std::size_t k = 0; k < a.spectrumSum.energy.size(); ++k) a.spectrumSum.energy[k] += b.spectrumSum.energy[k];
    for (std::size_t k = 0; k < a.traceSquareSum.size(); ++k) a.traceSquareSum[k] += b.traceSquareSum[k];
    a.peakDbSum += b.peakDbSum;
    a.correlationSum += b.correlationSum;
    a.correlationCount += b.correlationCount;
    for (std::size_t k = 0; k < a.pitchSum.size(); ++k) {
        a.pitchSum[k] += b.pitchSum[k];
        a.pitchCount[k] += b.pitchCount[k];
        a.pitchEdge[k] = a.pitchEdge[k] || b.pitchEdge[k];
    }
    a.modCentroidHzSum += b.modCentroidHzSum;
    a.modCentroidStrengthSum += b.modCentroidStrengthSum;
}

inline void addToSeedSet(SeedSet& set, const Render& r, const ProbeScenario& sc, bool notesArePitches) {
    FeatureMeans one;
    const Features f = extractFeatures(r, sc, notesArePitches, nullptr, &one);
    SeedSet s;
    s.count = 1;
    s.sampleRate = r.sampleRate;
    s.latency = r.latency;
    s.meanSquareSum = one.meanSquare;
    s.spectrumSum = std::move(one.spectrum);
    s.traceSquareSum.resize(one.trace.size());
    for (std::size_t k = 0; k < one.trace.size(); ++k) s.traceSquareSum[k] = one.trace[k] * one.trace[k];
    s.peakDbSum = f.peakDb;
    if (f.hasCorrelation) {
        s.correlationSum = f.correlation;
        s.correlationCount = 1;
    }
    for (std::size_t k = 0; k < f.pitchHz.size(); ++k) {
        const bool found = f.pitchHz[k] > 0.0;
        s.pitchSum.push_back(found ? f.pitchHz[k] : 0.0);
        s.pitchCount.push_back(found ? 1 : 0);
        s.pitchEdge.push_back(found && f.pitchEdge[k]);
    }
    s.modCentroidHzSum = f.modCentroidHz;
    s.modCentroidStrengthSum = f.modCentroidStrength;
    mergeSeedSets(set, s);
}

/// The features judged for a seed set: rms and band energies as power means, the centroid from the power-mean
/// spectrum, onset / attack / decay / release / tail / level modulation from the power-mean envelope trace, peak_db
/// as the mean of the per-render peaks in dB, correlation, pitch and the centroid modulation as the mean of the
/// per-render values.
inline Features seedSetFeatures(const SeedSet& set, const ProbeScenario& sc, bool notesArePitches) {
    REQUIRE(set.count > 0u);
    const auto n = static_cast<double>(set.count);
    FeatureMeans m;
    m.meanSquare = set.meanSquareSum / n;
    m.spectrum.df = set.spectrumSum.df;
    m.spectrum.energy = set.spectrumSum.energy;
    for (double& e : m.spectrum.energy) e /= n;
    m.trace.resize(set.traceSquareSum.size());
    for (std::size_t k = 0; k < m.trace.size(); ++k) m.trace[k] = std::sqrt(set.traceSquareSum[k] / n);
    Render stub;  // no samples: only the rate and the latency
    stub.sampleRate = set.sampleRate;
    stub.latency = set.latency;
    Features f = extractFeatures(stub, sc, notesArePitches, &m);
    f.peakDb = set.peakDbSum / n;
    f.hasCorrelation = set.correlationCount > 0;
    f.correlation = f.hasCorrelation ? set.correlationSum / static_cast<double>(set.correlationCount) : 1.0;
    f.pitchHz.assign(set.pitchSum.size(), 0.0);
    f.pitchEdge = set.pitchEdge;
    for (std::size_t k = 0; k < set.pitchSum.size(); ++k)
        if (set.pitchCount[k] > 0) f.pitchHz[k] = set.pitchSum[k] / static_cast<double>(set.pitchCount[k]);
    f.modCentroidHz = set.modCentroidHzSum / n;
    f.modCentroidStrength = set.modCentroidStrengthSum / n;
    return f;
}

/// A stochastic scenario's 44.1 kHz side (T9.33): whether it is judged on means, the N the two-set floor settled on,
/// the reference seed set and its features, and the "44.1k seeds" rows every rate case of the scenario repeats.
struct StochasticReference {
    bool byMeans = false;
    std::size_t seeds = 0;
    SeedSet refSet;
    Features frMeans;
    std::vector<ProbeRow> rows;
};

/// FNV-1a over every sample's bits and the channel lengths: the cache key of a render (StochasticReference).
inline std::uint64_t renderHash(const Render& r) {
    std::uint64_t h = 0xCBF29CE484222325ull;
    const auto mix = [&h](std::uint64_t v) {
        for (int b = 0; b < 8; ++b) {
            h ^= (v >> (8 * b)) & 0xFFu;
            h *= 0x100000001B3ull;
        }
    };
    for (const auto& ch : r.channels) {
        mix(ch.size());
        for (const float x : ch) {
            std::uint32_t bits = 0;
            std::memcpy(&bits, &x, sizeof(bits));
            mix(bits);
        }
    }
    return h;
}

// Cross-OS hysteresis for listed lines (T9.1 ruling (d), run 21, 2026-12-11): a listed key goes stale only when every
// row reads at most kListedStaleFractionOfBar x its bar, and T9.1 deleted the lines whose rows all read at most
// kDeleteListedFractionOfBar x bar on Windows. A deleted line fails on another OS only if that OS reads more than 10 %
// of the bar higher; a kept line goes stale there only if it reads more than 10 % of the bar lower. No bar moves.
inline constexpr double kListedStaleFractionOfBar = 0.8;
inline constexpr double kDeleteListedFractionOfBar = 0.9;

}  // namespace BlockRateProbeDetail

// ------------------------------------------------------------------------------
// Scenario lists
// ------------------------------------------------------------------------------

/// Every factory preset of hooks.presetDir as a BROAD scenario (preset i runs when i % batchCount == batch).
template <typename Controller, typename Processor>
std::vector<ProbeScenario> factoryPresetScenarios(const BlockRateHooks<Controller, Processor>& hooks, std::size_t batch,
                                                  std::size_t batchCount) {
    std::vector<std::filesystem::path> files;
    REQUIRE(std::filesystem::is_directory(hooks.presetDir));
    for (const auto& entry : std::filesystem::recursive_directory_iterator(hooks.presetDir)) {
        if (entry.is_regular_file() && entry.path().extension() == ".vstpreset") files.push_back(entry.path());
    }
    std::sort(files.begin(), files.end());
    REQUIRE_FALSE(files.empty());
    std::vector<ProbeScenario> out;
    for (std::size_t i = 0; i < files.size(); ++i) {
        if (i % batchCount != batch) continue;
        if (hooks.presetFilter && !hooks.presetFilter(files[i])) continue;
        ProbeScenario s;
        if (hooks.presetScenario) {
            s = hooks.presetScenario(files[i]);
        } else {
            s.lasting(2.0).note(0.05, 48, 0.8f, 1.0);
        }
        s.name = "preset:" + std::filesystem::relative(files[i], hooks.presetDir).replace_extension().generic_string();
        s.presetFile = files[i];
        s.tier = ProbeTier::Broad;
        out.push_back(std::move(s));
    }
    return out;
}

namespace BlockRateProbeDetail {

/// Loads the scenario's state chunk from its preset file when it has none yet.
inline ProbeScenario withState(ProbeScenario sc) {
    if (sc.stateChunk.empty() && !sc.presetFile.empty()) {
        sc.stateChunk = ProcessAllocationDetail::componentChunkOf(sc.presetFile);
        INFO("preset " << sc.presetFile.string());
        REQUIRE_FALSE(sc.stateChunk.empty());
    }
    return sc;
}

/// One fresh instance: the state `chunk` (empty: none), configuration, playing. stateAfterSetup: getState after the
/// configuration, before playing (the reconfigure check's state comparison). salt >= 0: hooks.reseedNoise(salt) runs
/// after the configuration, before the first block (T9.33).
template <typename Controller, typename Processor>
Render freshRender(const BlockRateHooks<Controller, Processor>& hooks, const std::string& chunk, const ProbeScenario& sc,
                   const Timeline& tl, double sr, const BlockPlan& plan, std::int64_t maxSamples = -1,
                   const FlushSpec* flush = nullptr, std::string* stateAfterSetup = nullptr, std::int64_t salt = -1) {
    Instance<Controller, Processor> inst(hooks);
    Render r;
    r.sampleRate = sr;
    if (!inst.loadState(chunk)) {
        r.stateRefused = true;
        return r;
    }
    if (!inst.configure(sr, plan.maxDeclared)) {
        r.setupRefused = true;
        return r;
    }
    if (stateAfterSetup != nullptr) *stateAfterSetup = inst.saveState();
    if (salt >= 0 && hooks.reseedNoise) hooks.reseedNoise(inst.processor(), static_cast<std::uint32_t>(salt));
    return inst.play(tl, sc, plan, maxSamples, flush);
}

/// One fresh instance with the scenario's own state chunk.
template <typename Controller, typename Processor>
Render freshRender(const BlockRateHooks<Controller, Processor>& hooks, const ProbeScenario& sc, const Timeline& tl,
                   double sr, const BlockPlan& plan, std::int64_t maxSamples = -1, const FlushSpec* flush = nullptr) {
    return freshRender(hooks, sc.stateChunk, sc, tl, sr, plan, maxSamples, flush);
}

/// The number of differing bytes (a length difference counts its extra bytes) and the first differing byte.
inline std::size_t stateDifference(const std::string& a, const std::string& b, std::size_t& firstDiff) {
    std::size_t diff = a.size() > b.size() ? a.size() - b.size() : b.size() - a.size();
    firstDiff = std::string::npos;
    for (std::size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
        if (a[i] != b[i]) {
            ++diff;
            if (firstDiff == std::string::npos) firstDiff = i;
        }
    }
    if (firstDiff == std::string::npos && a.size() != b.size()) firstDiff = std::min(a.size(), b.size());
    return diff;
}

/// Output events against the reference's: the mismatch count (same count, type, pitch, velocity, absolute position)
/// and the first mismatch described.
inline std::pair<std::size_t, std::string> compareEvents(const std::vector<OutEvent>& want, const std::vector<OutEvent>& got,
                                                         const std::string& gotName, const Timeline& tl) {
    std::size_t mismatches = 0;
    std::string first;
    const std::size_t n = std::max(want.size(), got.size());
    for (std::size_t k = 0; k < n; ++k) {
        const bool same = k < want.size() && k < got.size() && want[k] == got[k];
        if (same) continue;
        ++mismatches;
        if (first.empty()) {
            std::ostringstream d;
            d << "first mismatch #" << k << ": 512 ";
            if (k < want.size()) d << "type " << want[k].type << " pitch " << want[k].pitch << " vel " << want[k].velocity << " at " << want[k].pos;
            else d << "none";
            d << ", " << gotName << " ";
            if (k < got.size()) d << "type " << got[k].type << " pitch " << got[k].pitch << " vel " << got[k].velocity << " at " << got[k].pos;
            else d << "none";
            d << "; " << nearestLandmark(tl, k < want.size() ? want[k].pos : got[k].pos);
            first = d.str();
        }
    }
    const std::string detail = std::to_string(want.size()) + " events at 512, " + std::to_string(got.size()) + " at " +
                               gotName + (first.empty() ? "" : "; " + first);
    return {mismatches, detail};
}

/// The (channel, pitch) keys a render's own output events leave sounding at its end: more NoteOns (velocity > 0) than
/// NoteOffs (or NoteOns of velocity 0) for that key.
inline std::vector<std::pair<int, int>> soundingAtEnd(const std::vector<OutEvent>& events) {
    std::map<std::pair<int, int>, int> open;
    for (const auto& e : events) {
        const bool on = e.type == Steinberg::Vst::Event::kNoteOnEvent && e.velocity > 0.0f;
        const bool off = e.type == Steinberg::Vst::Event::kNoteOffEvent || (e.type == Steinberg::Vst::Event::kNoteOnEvent && !on);
        int& n = open[{e.channel, e.pitch}];
        if (on) ++n;
        else if (off && n > 0) --n;
    }
    std::vector<std::pair<int, int>> keys;
    for (const auto& [key, n] : open)
        if (n > 0) keys.push_back(key);
    return keys;
}

/// Leaves out of `events` the NoteOffs at sample 0 for exactly the keys in `owed`, each key at most once: the NoteOffs a
/// re-activated instance owes for the keys that were down when it was deactivated (user ruling 2026-12-10, T6.22). Any
/// other event, a NoteOff later than sample 0, a second one for the same key and one for a key not sounding stay.
/// Returns how many it left out.
inline std::size_t dropOwedNoteOffs(std::vector<OutEvent>& events, std::vector<std::pair<int, int>> owed) {
    std::vector<OutEvent> kept;
    kept.reserve(events.size());
    for (const auto& e : events) {
        if (e.pos == 0 && e.type == Steinberg::Vst::Event::kNoteOffEvent) {
            const auto it = std::find(owed.begin(), owed.end(), std::pair<int, int>{e.channel, e.pitch});
            if (it != owed.end()) {
                owed.erase(it);
                continue;
            }
        }
        kept.push_back(e);
    }
    const std::size_t dropped = events.size() - kept.size();
    events = std::move(kept);
    return dropped;
}

inline void requireUsableReference(const Render& ref, const ProbeScenario& sc, const std::string& what) {
    INFO("scenario " << sc.name << ": " << what << " (" << ref.sampleRate << " Hz)");
    REQUIRE_FALSE(ref.stateRefused);
    REQUIRE_FALSE(ref.setupRefused);
    REQUIRE(ref.nonFinite == 0u);
    if (!sc.silentAllowed) REQUIRE(ref.peak() > 1e-6);
}

}  // namespace BlockRateProbeDetail

// ------------------------------------------------------------------------------
// Entry functions
// ------------------------------------------------------------------------------

/// Determinism + block-null (B1). FULL: every block plan at 44.1 kHz (the 512 plan with a declared maximum of 8192
/// among them), plus 32 / 2048 at 96 and 192 kHz. BROAD: 32, 2048, varying at 44.1 kHz. A scenario with a ramp runs
/// every configuration again, and 44.1k/512, under the one-knot host model (" @one-knot"), against the same reference.
/// Every plan renders the whole scenario.
template <typename Controller, typename Processor>
std::vector<ProbeRow> runBlockNullChecks(const BlockRateHooks<Controller, Processor>& hooks,
                                         const std::vector<ProbeScenario>& scenarios, const std::string& caseName,
                                         ProbeSlice slice = {}) {
    namespace D = BlockRateProbeDetail;
    D::RowSink sink(hooks.plugin, hooks.rowsDir, caseName);
    const D::MidiMap mm = D::midiMapFor(scenarios, D::resolveMidiMap<Controller>);
    for (const auto& raw : scenarios) {
        const ProbeScenario sc = D::withState(raw);
        const D::ParamInfo info = D::resolveParamInfo<Controller>(sc.stateChunk);
        struct Cfg { double sr; D::BlockPlan plan; };
        std::vector<Cfg> cfgs;
        if (sc.tier == ProbeTier::Full) {
            for (const int n : {1, 2, 16, 32, 64, 128, 256, 1024, 2048, 4096, 8192, 100, 127, 441, 480, 1000, 1021})
                cfgs.push_back({D::kRefRate, D::fixedPlan(n)});
            cfgs.push_back({D::kRefRate, D::varyingPlan(false)});
            cfgs.push_back({D::kRefRate, D::varyingPlan(true)});
            cfgs.push_back({D::kRefRate, D::maxOverActualPlan()});
            cfgs.push_back({D::kRefRate, D::declaredMaximumPlan()});
            for (const double sr : {96000.0, 192000.0})
                for (const int n : {32, 2048}) cfgs.push_back({sr, D::fixedPlan(n)});
        } else {
            cfgs.push_back({D::kRefRate, D::fixedPlan(32)});
            cfgs.push_back({D::kRefRate, D::fixedPlan(2048)});
            cfgs.push_back({D::kRefRate, D::varyingPlan(false)});
        }
        // A ramp: every configuration again under the one-knot host model, plus its 512 plan (same reference).
        if (!sc.ramps.empty()) {
            const std::size_t edge = cfgs.size();
            for (std::size_t i = 0; i < edge; ++i) cfgs.push_back({cfgs[i].sr, D::oneKnot(cfgs[i].plan)});
            cfgs.push_back({D::kRefRate, D::oneKnot(D::fixedPlan(512))});
        }
        // Determinism: two fresh 44.1 kHz / 512 renders.
        const D::Timeline tl44 = D::buildTimeline(sc, D::kRefRate, mm, info);
        const D::Render ref44 = D::freshRender(hooks, sc, tl44, D::kRefRate, D::fixedPlan(512));
        D::requireUsableReference(ref44, sc, "reference render 512");
        bool repeatable = true;
        {
            const D::Render again = D::freshRender(hooks, sc, tl44, D::kRefRate, D::fixedPlan(512));
            const auto nr = D::compareRenders(ref44, again, again.length(), 1e-6);
            repeatable = nr.residualPeakDb <= D::kDeterminismBarDb;
            if (slice.part == 0) {
                sink.add({"", sc.name, "determinism", "44.1k/512 x2", "residual_peak_db", nr.residualPeakDb, "dB",
                          D::kDeterminismBarDb, repeatable ? "ok" : "bad", D::nullDetail(nr, tl44, again)});
            }
        }
        std::vector<std::pair<double, D::Render>> refs;
        refs.emplace_back(D::kRefRate, ref44);
        for (std::size_t i = 0; i < cfgs.size(); ++i) {
            if (i % slice.parts != slice.part) continue;
            const auto& cfg = cfgs[i];
            const D::Timeline tl = cfg.sr == D::kRefRate ? tl44 : D::buildTimeline(sc, cfg.sr, mm, info);
            const D::Render* ref = nullptr;
            for (const auto& [rate, rr] : refs)
                if (rate == cfg.sr) ref = &rr;
            if (ref == nullptr) {
                refs.emplace_back(cfg.sr, D::freshRender(hooks, sc, tl, cfg.sr, D::fixedPlan(512)));
                ref = &refs.back().second;
                D::requireUsableReference(*ref, sc, "reference render 512");
            }
            // Every plan, blocks of 1 and 2 included, renders the whole scenario (BR-227).
            const D::Render got = D::freshRender(hooks, sc, tl, cfg.sr, cfg.plan);
            const std::string config = D::rateLabel(cfg.sr) + "/" + cfg.plan.name + " vs 512" + D::hostModelSuffix(cfg.plan);
            if (got.setupRefused || got.stateRefused) {
                sink.add({"", sc.name, "block-null", config, "residual_peak_db", 0.0, "dB", D::kNullBarDb, "bad",
                          got.setupRefused ? "setupProcessing refused" : "setState refused"});
                continue;
            }
            const auto nr = D::compareRenders(*ref, got, got.length(), D::kNullBarLinear);
            std::string verdict = nr.residualPeakDb <= D::kNullBarDb ? "ok" : "bad";
            std::string detail = D::nullDetail(nr, tl, got);
            if (got.processErrors > 0) {
                verdict = "bad";
                detail += "; process() failed " + std::to_string(got.processErrors) + "x";
            }
            if (got.nonFinite > 0) {
                verdict = "bad";
                detail += "; " + std::to_string(got.nonFinite) + " non-finite samples";
            }
            if (!repeatable && verdict == "bad") {
                verdict = "error";
                detail = "not repeatable (determinism row), cause unknown; " + detail;
            }
            sink.add({"", sc.name, "block-null", config, "residual_peak_db", nr.residualPeakDb, "dB", D::kNullBarDb,
                      verdict, detail});
        }
    }
    return sink.finish();
}

/// Output events of every block plan against the 512 run (same count, type, pitch, velocity, absolute position).
template <typename Controller, typename Processor>
std::vector<ProbeRow> runEventOutChecks(const BlockRateHooks<Controller, Processor>& hooks,
                                        const std::vector<ProbeScenario>& scenarios, const std::string& caseName,
                                        ProbeSlice slice = {}) {
    namespace D = BlockRateProbeDetail;
    D::RowSink sink(hooks.plugin, hooks.rowsDir, caseName);
    const D::MidiMap mm = D::midiMapFor(scenarios, D::resolveMidiMap<Controller>);
    for (const auto& raw : scenarios) {
        const ProbeScenario sc = D::withState(raw);
        const D::ParamInfo info = D::resolveParamInfo<Controller>(sc.stateChunk);
        std::vector<D::BlockPlan> plans;
        if (sc.tier == ProbeTier::Full) {
            for (const int n : {1, 2, 16, 32, 64, 128, 256, 1024, 2048, 4096, 8192, 100, 127, 441, 480, 1000, 1021})
                plans.push_back(D::fixedPlan(n));
            plans.push_back(D::varyingPlan(false));
            plans.push_back(D::varyingPlan(true));
            plans.push_back(D::maxOverActualPlan());
            plans.push_back(D::declaredMaximumPlan());
        } else {
            plans = {D::fixedPlan(32), D::fixedPlan(2048), D::varyingPlan(false)};
        }
        // A ramp: every plan again under the one-knot host model, plus its 512 plan (same reference).
        if (!sc.ramps.empty()) {
            const std::size_t edge = plans.size();
            for (std::size_t i = 0; i < edge; ++i) plans.push_back(D::oneKnot(plans[i]));
            plans.push_back(D::oneKnot(D::fixedPlan(512)));
        }
        const D::Timeline tl = D::buildTimeline(sc, D::kRefRate, mm, info);
        const D::Render ref = D::freshRender(hooks, sc, tl, D::kRefRate, D::fixedPlan(512));
        INFO("scenario " << sc.name << ": reference event render");
        REQUIRE_FALSE(ref.stateRefused);
        REQUIRE_FALSE(ref.setupRefused);
        REQUIRE((sc.silentAllowed || !ref.events.empty()));
        for (std::size_t i = 0; i < plans.size(); ++i) {
            if (i % slice.parts != slice.part) continue;
            const auto& plan = plans[i];
            // Every plan, blocks of 1 and 2 included, renders the whole scenario (BR-227).
            const D::Render got = D::freshRender(hooks, sc, tl, D::kRefRate, plan);
            const auto [mismatches, detail] = D::compareEvents(ref.events, got.events, plan.name, tl);
            sink.add({"", sc.name, "event-out", "44.1k/" + plan.name + " vs 512" + D::hostModelSuffix(plan),
                      "mismatched_events", static_cast<double>(mismatches), "events", 0.0, mismatches == 0 ? "ok" : "bad",
                      detail});
        }
    }
    return sink.finish();
}

/// B4 at every rate x block size (1, 32, 512, 8192, 16384; the first second of the scenario), and the zero-length
/// flush at 32 and 512. FULL scenarios only. The configuration list is rate-major, so a slice of 6 parts is one rate
/// per part.
template <typename Controller, typename Processor>
std::vector<ProbeRow> runContractChecks(const BlockRateHooks<Controller, Processor>& hooks,
                                        const std::vector<ProbeScenario>& scenarios, const std::string& caseName,
                                        ProbeSlice slice = {}) {
    namespace D = BlockRateProbeDetail;
    D::RowSink sink(hooks.plugin, hooks.rowsDir, caseName);
    const D::MidiMap mm = D::midiMapFor(scenarios, D::resolveMidiMap<Controller>);
    const std::array<double, 6> rates{44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};
    const std::array<int, 5> blocks{1, 32, 512, 8192, 16384};
    for (const auto& raw : scenarios) {
        if (raw.tier != ProbeTier::Full) continue;
        const ProbeScenario sc = D::withState(raw);
        const D::ParamInfo info = D::resolveParamInfo<Controller>(sc.stateChunk);
        const double seconds = std::min(1.0, sc.duration);
        const D::Timeline tl44 = D::buildTimeline(sc, D::kRefRate, mm, info);
        const D::Render ref = D::freshRender(hooks, sc, tl44, D::kRefRate, D::fixedPlan(512), std::llround(seconds * D::kRefRate));
        D::requireUsableReference(ref, sc, "contract reference 44.1k/512");
        const double refRms = ref.rms();
        std::size_t idx = 0;
        for (const double sr : rates) {
            const D::Timeline tl = D::buildTimeline(sc, sr, mm, info);
            const std::int64_t len = std::llround(seconds * sr);
            for (const int block : blocks) {
                if (idx++ % slice.parts != slice.part) continue;
                const std::string config = D::rateLabel(sr) + "/" + std::to_string(block);
                const bool outside = block > 8192;  // outside the ruled range: suspicious at worst
                const auto soften = [outside](const std::string& v) { return outside && v == "bad" ? std::string("suspicious") : v; };
                const D::Render got = D::freshRender(hooks, sc, tl, sr, D::fixedPlan(block), len);
                if (got.setupRefused || got.stateRefused) {
                    sink.add({"", sc.name, "contract", config, "setup", 1.0, "", 0.0, soften("bad"),
                              got.setupRefused ? "setupProcessing refused" : "setState refused"});
                    continue;
                }
                sink.add({"", sc.name, "contract", config, "process_failures", static_cast<double>(got.processErrors), "calls",
                          0.0, soften(got.processErrors == 0 ? "ok" : "bad"),
                          got.processErrors == 0 ? "" : "first result " + std::to_string(got.firstError)});
                sink.add({"", sc.name, "contract", config, "non_finite_samples", static_cast<double>(got.nonFinite), "samples",
                          0.0, got.nonFinite == 0 ? "ok" : "bad", ""});
                const double rmsDb = D::toDb(got.rms());
                const double refDb = D::toDb(refRms);
                const bool silent = refDb > -90.0 && rmsDb < refDb - 40.0;
                sink.add({"", sc.name, "contract", config, "rms_db_re_44k1_512", rmsDb - refDb, "dB", -40.0,
                          soften(silent ? "bad" : "ok"),
                          "rms " + D::fmt(rmsDb, 4) + " dBFS, reference " + D::fmt(refDb, 4) + " dBFS"});
                if (hooks.hasFlushParam && (block == 32 || block == 512)) {
                    D::FlushSpec zero{len / 2, hooks.flushParam, hooks.flushValue, true};
                    D::FlushSpec inBlock = zero;
                    inBlock.asZeroBlock = false;
                    const D::Render a = got;
                    const D::Render b = D::freshRender(hooks, sc, tl, sr, D::fixedPlan(block), len, &zero);
                    const D::Render c = D::freshRender(hooks, sc, tl, sr, D::fixedPlan(block), len, &inBlock);
                    const auto applied = D::compareRenders(c, b, b.length(), D::kNullBarLinear);
                    const auto audible = D::compareRenders(a, b, b.length(), D::kNullBarLinear);
                    std::string v = applied.residualPeakDb <= D::kNullBarDb ? "ok" : "bad";
                    std::string detail = "zero-length flush of param " + std::to_string(hooks.flushParam) + "=" +
                                         D::fmt(hooks.flushValue, 4) + " vs the same change at offset 0 of the next block; " +
                                         D::nullDetail(applied, tl, b);
                    if (b.processErrors > 0) {
                        v = "bad";
                        detail += "; process() failed " + std::to_string(b.processErrors) + "x";
                    }
                    sink.add({"", sc.name, "contract", config, "zero_block_flush_null_db", applied.residualPeakDb, "dB",
                              D::kNullBarDb, soften(v), detail});
                    const bool heard = audible.residualPeakDb > -60.0;
                    sink.add({"", sc.name, "contract", config, "zero_block_flush_audible_db", audible.residualPeakDb, "dB",
                              -60.0, heard ? "ok" : "error",
                              heard ? "the flushed change alters the render" : "the flush parameter is not audible in this scenario (non-vacuity)"});
                }
            }
        }
    }
    return sink.finish();
}

/// B2 / B3 at block 512 cut at every scenario item (cutPlan): each rate against 44.1 kHz. FULL: 48, 88.2, 96, 176.4,
/// 192 kHz. BROAD: 48, 96, 192 kHz. A measurement the signal cannot support is written as an "n/a: " row (value 0,
/// verdict ok, the rule in its detail): a modulation rate below the strength floor or with fewer than two cycles in
/// its window, an onset gated by sound before its event, attack / decay measured from envelope peaks of different
/// events, a tail past the render, echoes of an undeclared delay, a release or tail from a level at note-off below
/// -100 dBFS at both rates (at one rate only: a suspicious row).
template <typename Controller, typename Processor>
std::vector<ProbeRow> runRateChecks(const BlockRateHooks<Controller, Processor>& hooks,
                                    const std::vector<ProbeScenario>& scenarios, const std::string& caseName,
                                    ProbeSlice slice = {}) {
    namespace D = BlockRateProbeDetail;
    D::RowSink sink(hooks.plugin, hooks.rowsDir, caseName);
    const D::MidiMap mm = D::midiMapFor(scenarios, D::resolveMidiMap<Controller>);
    for (const auto& raw : scenarios) {
        const ProbeScenario sc = D::withState(raw);
        const D::ParamInfo info = D::resolveParamInfo<Controller>(sc.stateChunk);
        std::vector<double> rates = sc.tier == ProbeTier::Full ? std::vector<double>{48000.0, 88200.0, 96000.0, 176400.0, 192000.0}
                                                               : std::vector<double>{48000.0, 96000.0, 192000.0};
        const D::Timeline tl44 = D::buildTimeline(sc, D::kRefRate, mm, info);
        const D::Render ref = D::freshRender(hooks, sc, tl44, D::kRefRate, D::cutPlan(512));
        D::requireUsableReference(ref, sc, "rate reference 44.1k/512");
        const D::Features fr = D::extractFeatures(ref, sc, hooks.notesArePitches);
        const auto windows = D::pitchWindowsOf(sc);
        // A modulation rate is a measurement only with a main-lobe share of at least the floor and two cycles in the
        // analysis window (BR-204, BR-219, BR-226). Empty: it is one; else the rule it fails.
        const auto modRule = [](double hz, double strength, double window) -> std::string {
            if (strength < D::kModStrengthFloor) return "strength below " + D::fmt(D::kModStrengthFloor, 2);
            if (hz * window < 2.0) return "fewer than two cycles in the " + D::fmt(window, 3) + " s window";
            return {};
        };
        // B3: a rate defined in Hz is judged against its definition, once per scenario.
        if (sc.modulated && sc.expectModHz > 0.0 && slice.part == 0) {
            const auto defRow = [&](const std::string& metric, double hz, double strength, double defined) {
                if (hz <= 0.0 || !modRule(hz, strength, fr.modWindowSec).empty()) return;
                const double bar = 0.02 * defined;
                sink.add({"", sc.name, "rate", "44.1k vs definition", metric, hz - defined, "Hz", bar,
                          D::verdictOf(std::fabs(hz - defined), bar),
                          D::fmt(hz, 5) + " Hz at 44.1k (strength " + D::fmt(strength, 3) + "), definition " +
                              D::fmt(defined, 5) + " Hz"});
            };
            defRow("mod_rate_level_hz_vs_definition", fr.modLevelHz, fr.modLevelStrength, sc.expectModHz);
            defRow("mod_rate_centroid_hz_vs_definition", fr.modCentroidHz, fr.modCentroidStrength,
                   sc.expectCentroidModHz > 0.0 ? sc.expectCentroidModHz : sc.expectModHz);
        }
        // The rows of one rate's features (got) against the reference's (ref44), through `emit`. timeRows: the onset,
        // attack, decay, release, echo, correlation and pitch rows are judged (one render of a stochastic scenario
        // skips them: a different realisation at each rate).
        const auto judge = [&](const D::Features& ref44, const D::Features& got, const std::string& config,
                               const std::string& latencyDetail, bool timeRows, const std::function<void(ProbeRow)>& emit) {
            const auto add = [&](const std::string& metric, double value, const std::string& unit, double bar,
                                 const std::string& detail, double judged = -1.0) {
                const double a = judged >= 0.0 ? judged : std::fabs(value);
                emit({"", sc.name, "rate", config, metric, value, unit, bar, D::verdictOf(a, bar), detail});
            };
            const auto na = [&](const std::string& metric, const std::string& unit, const std::string& why) {
                emit({"", sc.name, "rate", config, metric, 0.0, unit, 0.0, "ok", "n/a: " + why});
            };
            const auto timeRow = [&](const std::string& metric, double atRef, double here, double pct, bool sorted) {
                if (atRef < 0.0 && here < 0.0) return;
                if (atRef < 0.0 || here < 0.0) {
                    emit({"", sc.name, "rate", config, metric, here, "ms", 0.0, "suspicious",
                          "measured at one rate only: " + D::fmt(atRef, 5) + " ms at 44.1k, " + D::fmt(here, 5) + " ms here"});
                    return;
                }
                const double bar = sorted ? std::max(pct * atRef, 1.0) : pct * atRef;
                // A crossing-time metric is judged over its level band under the level guard (T9.50).
                const D::CrossingJudgement j = D::judgeCrossing(ref44, got, metric, here - atRef);
                add(metric, j.value, "ms", bar,
                    D::fmt(here, 5) + " ms here, " + D::fmt(atRef, 5) + " ms at 44.1k" + j.detail);
            };
            // Release and tail when the level at note-off is below the audibility floor (T7.6): n/a when it is at both
            // rates; suspicious when at one rate only, since an audible level at note-off at one rate and none at the
            // other is itself a difference between the rates.
            const bool quiet44 = ref44.offLevel >= 0.0 && ref44.offLevel < D::kReleaseFloor;
            const bool quietHere = got.offLevel >= 0.0 && got.offLevel < D::kReleaseFloor;
            const auto floorRow = [&](const std::string& metric) {
                const std::string levels = D::fmt(D::toDb(got.offLevel), 4) + " dBFS here, " +
                                           D::fmt(D::toDb(ref44.offLevel), 4) + " dBFS at 44.1k";
                if (quiet44 && quietHere)
                    na(metric, "ms", "level at note-off below -100 dBFS (" + levels + ")");
                else
                    emit({"", sc.name, "rate", config, metric, 0.0, "ms", 0.0, "suspicious",
                          "level at note-off below -100 dBFS at one rate only: " + levels});
            };
            add("latency_ms", got.latencyMs - ref44.latencyMs, "ms", 0.1, latencyDetail);
            add("peak_db", got.peakDb - ref44.peakDb, "dB", 0.5, D::fmt(got.peakDb, 4) + " dBFS here, " + D::fmt(ref44.peakDb, 4) + " at 44.1k");
            add("rms_db", got.rmsDb - ref44.rmsDb, "dB", 0.5, D::fmt(got.rmsDb, 4) + " dBFS here, " + D::fmt(ref44.rmsDb, 4) + " at 44.1k");
            {
                double s2 = 0.0;
                int worst = 0;
                double worstD = 0.0;
                for (int b = 0; b < D::kNumBands; ++b) {
                    const double d = got.bandsDb[static_cast<std::size_t>(b)] - ref44.bandsDb[static_cast<std::size_t>(b)];
                    s2 += d * d;
                    if (std::fabs(d) > std::fabs(worstD)) { worstD = d; worst = b; }
                }
                const double dist = std::sqrt(s2 / D::kNumBands);
                const double lo = D::kBandLoHz * std::pow(D::kBandHiHz / D::kBandLoHz, static_cast<double>(worst) / D::kNumBands);
                add("band_distance_db", dist, "dB", 1.5,
                    "worst band from " + D::fmt(lo, 4) + " Hz: " + D::fmt(worstD, 4) + " dB");
            }
            add("centroid_pct", ref44.centroid > 0.0 ? 100.0 * (got.centroid - ref44.centroid) / ref44.centroid : 0.0, "%", 5.0,
                D::fmt(got.centroid, 5) + " Hz here, " + D::fmt(ref44.centroid, 5) + " Hz at 44.1k");
            if (quiet44 || quietHere) {
                floorRow("tail_minus60_ms");
            } else if (ref44.tailMs >= 0.0 || got.tailMs >= 0.0) {
                // A tail that outlasts the render at either rate measures the render length, not the tail (BR-225).
                if (got.tailBeyond || ref44.tailBeyond) {
                    na("tail_minus60_ms", "ms",
                       "the tail outlasts the render (" + D::fmt(got.tailMs, 5) + " ms here, " + D::fmt(ref44.tailMs, 5) + " ms at 44.1k)");
                    emit({"", sc.name, "rate", config, "tail_beyond_render", 1.0, "", 0.0, "ok",
                          "the tail outlasts the render at one rate at least"});
                } else {
                    timeRow("tail_minus60_ms", ref44.tailMs, got.tailMs, 0.10, false);
                }
            }
            if (sc.modulated) {
                const auto modRow = [&](const std::string& metric, double atRef, double here, double sRef, double sHere) {
                    if (atRef <= 0.0 || here <= 0.0) return;
                    std::string why = modRule(here, sHere, got.modWindowSec);
                    if (why.empty()) why = modRule(atRef, sRef, ref44.modWindowSec);
                    if (!why.empty()) {
                        na(metric, "Hz", why + ", strength " + D::fmt(sHere, 3) + " here / " + D::fmt(sRef, 3) + " at 44.1k, rate " +
                                             D::fmt(here, 5) + " / " + D::fmt(atRef, 5) + " Hz");
                        return;
                    }
                    std::string d = D::fmt(here, 5) + " Hz here (strength " + D::fmt(sHere, 3) + "), " + D::fmt(atRef, 5) +
                                    " Hz at 44.1k (strength " + D::fmt(sRef, 3) + ")";
                    if (sc.expectModHz > 0.0) d += "; definition " + D::fmt(sc.expectModHz, 5) + " Hz";
                    add(metric, here - atRef, "Hz", 0.02 * atRef, d);
                };
                modRow("mod_rate_level_hz", ref44.modLevelHz, got.modLevelHz, ref44.modLevelStrength, got.modLevelStrength);
                modRow("mod_rate_centroid_hz", ref44.modCentroidHz, got.modCentroidHz, ref44.modCentroidStrength,
                       got.modCentroidStrength);
            }
            if (timeRows) {
                for (std::size_t k = 0; k < got.onsetsMs.size() && k < ref44.onsetsMs.size(); ++k) {
                    const std::string metric = "onset_ms[" + std::to_string(k) + "]";
                    if (got.onsetsMs[k] == D::kNaGated || ref44.onsetsMs[k] == D::kNaGated) {
                        na(metric, "ms", "sound above the onset threshold before the event");
                        continue;
                    }
                    if (got.onsetsMs[k] <= D::kNa && ref44.onsetsMs[k] <= D::kNa) continue;
                    if (got.onsetsMs[k] <= D::kNa || ref44.onsetsMs[k] <= D::kNa) {
                        emit({"", sc.name, "rate", config, metric, 0.0, "ms", 1.0, "suspicious", "onset found at one rate only"});
                        continue;
                    }
                    const D::CrossingJudgement j =
                        D::judgeCrossing(ref44, got, metric, got.onsetsMs[k] - ref44.onsetsMs[k]);
                    add(metric, j.value, "ms", 1.0,
                        D::fmt(got.onsetsMs[k], 4) + " ms after the event here, " + D::fmt(ref44.onsetsMs[k], 4) +
                            " ms at 44.1k" + j.detail);
                }
                // Attack and decay are measured from the envelope peak of the first onset; two renders whose peaks lie
                // more than 10 ms apart measured different events.
                if (got.envPeakAt >= 0.0 && ref44.envPeakAt >= 0.0 && std::fabs(got.envPeakAt - ref44.envPeakAt) > 0.010) {
                    const std::string why = "the envelope peak belongs to different events (" + D::fmt(1000.0 * got.envPeakAt, 5) +
                                            " ms vs " + D::fmt(1000.0 * ref44.envPeakAt, 5) + " ms)";
                    if (got.attackMs >= 0.0 || ref44.attackMs >= 0.0) na("attack_ms", "ms", why);
                    if (got.decayMs >= 0.0 || ref44.decayMs >= 0.0) na("decay_ms", "ms", why);
                } else {
                    timeRow("attack_ms", ref44.attackMs, got.attackMs, 0.02, true);
                    timeRow("decay_ms", ref44.decayMs, got.decayMs, 0.02, true);
                }
                if (quiet44 || quietHere)
                    floorRow("release_ms");
                else
                    timeRow("release_ms", ref44.releaseMs, got.releaseMs, 0.02, true);
                if (sc.echoes && sc.echoDelay <= 0.0) {
                    na("echo_ms", "ms", "no expected delay declared");
                } else {
                    for (std::size_t k = 0; k < got.echoesMs.size() && k < ref44.echoesMs.size(); ++k)
                        timeRow("echo_ms[" + std::to_string(k) + "]", ref44.echoesMs[k], got.echoesMs[k], 0.02, true);
                }
                if (got.hasCorrelation || ref44.hasCorrelation)
                    add("correlation", got.correlation - ref44.correlation, "", 0.05,
                        D::fmt(got.correlation, 4) + " here, " + D::fmt(ref44.correlation, 4) + " at 44.1k");
                for (std::size_t k = 0; k < got.pitchHz.size() && k < ref44.pitchHz.size(); ++k) {
                    if (got.pitchHz[k] <= 0.0 || ref44.pitchHz[k] <= 0.0) continue;
                    const double cents = 1200.0 * std::log2(got.pitchHz[k] / ref44.pitchHz[k]);
                    const double expect = k < windows.size() ? windows[k].expectHz : 0.0;
                    std::string d = D::fmt(got.pitchHz[k], 7) + " Hz here, " + D::fmt(ref44.pitchHz[k], 7) + " Hz at 44.1k";
                    if (expect > 0.0)
                        d += "; definition " + D::fmt(expect, 6) + " Hz (44.1k is " +
                             D::fmt(1200.0 * std::log2(ref44.pitchHz[k] / expect), 4) + " cents off it)";
                    if (got.pitchEdge[k] || ref44.pitchEdge[k]) d += "; peak on the search edge (+-6 st)";
                    add("pitch_cents[" + std::to_string(k) + "]", cents, "cents", 3.0, d);
                }
            }
        };
        const auto emitToSink = [&sink](ProbeRow row) { sink.add(std::move(row)); };
        const auto latencyDetail = [](Steinberg::uint32 here, double hereMs, Steinberg::uint32 at44, double at44Ms) {
            return std::to_string(here) + " samples = " + D::fmt(hereMs, 4) + " ms here, " + std::to_string(at44) +
                   " samples = " + D::fmt(at44Ms, 4) + " ms at 44.1k";
        };
        // A render the rate rows cannot use: one bad "render" row.
        const auto renderFailed = [&](const D::Render& got, const std::string& config) {
            if (!(got.setupRefused || got.stateRefused || got.nonFinite > 0 || got.processErrors > 0)) return false;
            sink.add({"", sc.name, "rate", config, "render", 1.0, "", 0.0, "bad",
                      got.setupRefused ? "setupProcessing refused" : got.stateRefused ? "setState refused"
                      : got.nonFinite > 0 ? std::to_string(got.nonFinite) + " non-finite samples"
                                          : "process() failed " + std::to_string(got.processErrors) + "x"});
            return true;
        };
        const auto seeded = [&](const D::Timeline& tl, double sr, std::uint32_t salt) {
            return D::freshRender(hooks, sc.stateChunk, sc, tl, sr, D::cutPlan(512), -1, nullptr, nullptr,
                                  static_cast<std::int64_t>(salt));
        };
        // A stochastic scenario (audio-rate noise) on a plugin with reseedNoise is judged on N-seed means (T9.33):
        // salts 0..N-1 at every rate against the same salts at 44.1 kHz. The resolution of the means is the same metric
        // between that set and a disjoint one at 44.1 kHz (salts N..2N-1); above half of any bar, N doubles, up to
        // kStochasticMaxSeeds, beyond which a bad stochastic_floor row says the mean cannot resolve the bar. A
        // scenario whose salt 1 renders bit-identically to salt 0 has no audio-rate noise: it is judged on one render.
        // The 44.1 kHz side (the seed sets, the two-set floor and its rows) is rendered once per process and shared by
        // every rate case of the scenario (ruling run24-T9.33-r1). The key holds the reference render's hash: a
        // scenario that renders differently never reuses another's sets.
        static std::map<std::string, D::StochasticReference> stochasticCache;
        static const D::StochasticReference kNotStochastic;
        const D::StochasticReference* stoch = &kNotStochastic;
        if (sc.stochastic) {
            const std::string key = std::string(typeid(Processor).name()) + "\n" + hooks.plugin + "\n" + sc.name + "\n" +
                                    (hooks.reseedNoise ? "1" : "0") + (hooks.notesArePitches ? "1" : "0") + "\n" +
                                    std::to_string(sc.stochasticSeeds) + "\n" + std::to_string(D::renderHash(ref));
            auto it = stochasticCache.find(key);
            if (it == stochasticCache.end()) {
                D::StochasticReference st;
                const std::string seedConfig = "44.1k seeds";
                if (!hooks.reseedNoise) {
                    st.rows.push_back({"", sc.name, "rate", seedConfig, "stochastic_seeds", 0.0, "", 0.0, "ok",
                                       "n/a: the plugin has no reseedNoise hook: judged on one render"});
                } else {
                    const D::Render r0 = seeded(tl44, D::kRefRate, 0);
                    const D::Render r1 = seeded(tl44, D::kRefRate, 1);
                    if (r0.channels != ref.channels) {
                        st.rows.push_back({"", sc.name, "rate", seedConfig, "stochastic_salt0", 1.0, "", 0.0, "bad",
                                           "reseedNoise(0) changed the render: salt 0 must be the plugin's default seeds"});
                    }
                    if (r1.channels == r0.channels) {
                        st.rows.push_back({"", sc.name, "rate", seedConfig, "stochastic_seeds", 0.0, "", 0.0, "ok",
                                           "n/a: reseed changes no sample: not audio-rate noise"});
                    } else {
                        st.byMeans = true;
                        st.seeds = sc.stochasticSeeds;
                        D::addToSeedSet(st.refSet, r0, sc, hooks.notesArePitches);
                        D::addToSeedSet(st.refSet, r1, sc, hooks.notesArePitches);
                        for (std::size_t salt = 2; salt < st.seeds; ++salt)
                            D::addToSeedSet(st.refSet, seeded(tl44, D::kRefRate, static_cast<std::uint32_t>(salt)), sc,
                                            hooks.notesArePitches);
                        std::vector<ProbeRow> unresolved;
                        for (;;) {
                            D::SeedSet second;
                            for (std::size_t salt = st.seeds; salt < 2 * st.seeds; ++salt)
                                D::addToSeedSet(second, seeded(tl44, D::kRefRate, static_cast<std::uint32_t>(salt)), sc,
                                                hooks.notesArePitches);
                            unresolved.clear();
                            const D::Features fa = D::seedSetFeatures(st.refSet, sc, hooks.notesArePitches);
                            const D::Features fb = D::seedSetFeatures(second, sc, hooks.notesArePitches);
                            judge(fa, fb, "44.1k two-set floor", {}, true, [&unresolved](ProbeRow row) {
                                if (row.bar > 0.0 && row.verdict != "ok") unresolved.push_back(std::move(row));
                            });
                            if (unresolved.empty() || st.seeds >= kStochasticMaxSeeds) break;
                            D::mergeSeedSets(st.refSet, second);  // salts 0..2N-1: the next N's first set
                            st.seeds *= 2;
                        }
                        st.frMeans = D::seedSetFeatures(st.refSet, sc, hooks.notesArePitches);
                        std::string floorDetail;
                        for (const auto& row : unresolved)
                            floorDetail += (floorDetail.empty() ? "" : "; ") + row.metric + " " + D::fmt(row.value, 4) +
                                           " " + row.unit + " (bar " + D::fmt(row.bar, 4) + ")";
                        if (unresolved.empty()) {
                            st.rows.push_back({"", sc.name, "rate", seedConfig, "stochastic_seeds",
                                               static_cast<double>(st.seeds), "", 0.0, "ok",
                                               "judged on " + std::to_string(st.seeds) +
                                                   "-seed means; the two-set floor at 44.1k is within half of every bar"});
                        } else {
                            st.rows.push_back({"", sc.name, "rate", seedConfig, "stochastic_floor",
                                               static_cast<double>(st.seeds), "", 0.0, "bad",
                                               "the seed spread at the reference rate exceeds half the bar; the mean "
                                               "cannot resolve it (" +
                                                   std::to_string(st.seeds) + " seeds: " + floorDetail + ")"});
                        }
                    }
                }
                it = stochasticCache.emplace(key, std::move(st)).first;
            }
            stoch = &it->second;
            for (const auto& row : stoch->rows) sink.add(row);
        }
        const bool byMeans = stoch->byMeans;
        const std::size_t seeds = stoch->seeds;
        const D::SeedSet& refSet = stoch->refSet;
        const D::Features& frMeans = stoch->frMeans;
        for (std::size_t ri = 0; ri < rates.size(); ++ri) {
            if (ri % slice.parts != slice.part) continue;
            const double sr = rates[ri];
            const D::Timeline tl = D::buildTimeline(sc, sr, mm, info);
            const std::string config = D::rateLabel(sr) + " vs 44.1k";
            if (byMeans) {
                D::SeedSet set;
                bool failed = false;
                for (std::size_t salt = 0; salt < seeds && !failed; ++salt) {
                    const D::Render got = seeded(tl, sr, static_cast<std::uint32_t>(salt));
                    failed = renderFailed(got, config);
                    if (!failed) D::addToSeedSet(set, got, sc, hooks.notesArePitches);
                }
                if (failed) continue;
                const D::Features f = D::seedSetFeatures(set, sc, hooks.notesArePitches);
                judge(frMeans, f,
                      config, latencyDetail(set.latency, f.latencyMs, refSet.latency, frMeans.latencyMs) + "; " +
                                  std::to_string(seeds) + "-seed means",
                      true, emitToSink);
                continue;
            }
            const D::Render got = D::freshRender(hooks, sc, tl, sr, D::cutPlan(512));
            if (renderFailed(got, config)) continue;
            const D::Features f = D::extractFeatures(got, sc, hooks.notesArePitches);
            judge(fr, f, config, latencyDetail(got.latency, f.latencyMs, ref.latency, fr.latencyMs), !sc.stochastic,
                  emitToSink);
        }
    }
    return sink.finish();
}

/// Re-configuration of a live instance against a fresh instance at the same final configuration that received the same
/// setState calls (BR-229), FULL scenarios: four rate / block moves (each also compares getState after the second
/// configuration), and at 44.1 kHz / 512 a re-activation without setupProcessing, a setState between setupProcessing
/// and activation, and (scenarios with notes) keys held across a deactivation (BR-133). Every tier: getState after
/// setState identical at 44.1 and 192 kHz. A scenario that automates parameters gets its initial state again before
/// the second render (the live instance's parameters are where the first pass left them); the fresh reference then
/// loads that state too. hooks.maskVolatileState is applied to both sides of every state comparison (BR-194).
template <typename Controller, typename Processor>
std::vector<ProbeRow> runReconfigureStateChecks(const BlockRateHooks<Controller, Processor>& hooks,
                                                const std::vector<ProbeScenario>& scenarios, const std::string& caseName,
                                                ProbeSlice slice = {}) {
    namespace D = BlockRateProbeDetail;
    D::RowSink sink(hooks.plugin, hooks.rowsDir, caseName);
    const D::MidiMap mm = D::midiMapFor(scenarios, D::resolveMidiMap<Controller>);
    struct Move { double sr0; int b0; double sr1; int b1; };
    const std::array<Move, 4> moves{{{44100.0, 512, 96000.0, 64}, {192000.0, 64, 44100.0, 512},
                                     {44100.0, 64, 44100.0, 8192}, {44100.0, 8192, 44100.0, 32}}};
    const auto masked = [&hooks](std::string bytes) {
        if (hooks.maskVolatileState) hooks.maskVolatileState(bytes);
        return bytes;
    };
    const auto stateRow = [&](const std::string& scenario, const std::string& config, const std::string& a,
                              const std::string& b, const std::string& aName, const std::string& bName) {
        std::size_t firstDiff = std::string::npos;
        const std::size_t diff = D::stateDifference(masked(a), masked(b), firstDiff);
        sink.add({"", scenario, "state", config, "differing_state_bytes", static_cast<double>(diff), "bytes", 0.0,
                  diff == 0 ? "ok" : "bad",
                  std::to_string(a.size()) + " bytes " + aName + ", " + std::to_string(b.size()) + " " + bName +
                      (firstDiff == std::string::npos ? "" : "; first difference at byte " + std::to_string(firstDiff))});
    };
    std::size_t idx = 0;
    for (const auto& raw : scenarios) {
        const ProbeScenario sc = D::withState(raw);
        const D::ParamInfo info = D::resolveParamInfo<Controller>(sc.stateChunk);
        // State: byte-identical getState after setState at 44.1 and at 192 kHz.
        if (idx++ % slice.parts == slice.part) {
            std::string s44, s192;
            for (const double sr : {44100.0, 192000.0}) {
                D::Instance<Controller, Processor> inst(hooks);
                REQUIRE(inst.loadState(sc.stateChunk));
                REQUIRE(inst.configure(sr, 512));
                (sr == 44100.0 ? s44 : s192) = inst.saveState();
            }
            stateRow(sc.name, "44.1k vs 192k", s44, s192, "at 44.1k", "at 192k");
        }
        if (sc.tier != ProbeTier::Full) continue;
        // The state the live instance gets again before its second render, and what the fresh reference loads then.
        std::string initial = sc.stateChunk;
        if (initial.empty()) {
            D::Instance<Controller, Processor> inst(hooks);
            initial = inst.saveState();
        }
        const bool reload = sc.automates();
        const std::string& reloaded = reload ? initial : sc.stateChunk;
        const std::string reloadNote = reload ? "state re-applied (the scenario automates parameters); " : "";
        // One reconfigure row (and, with an event output, its events) of a live render against its fresh reference.
        // `owed`: the keys sounding on the live instance when it was deactivated (its own output before the cut); their
        // NoteOffs at sample 0 of the live render are left out of the event comparison (D::dropOwedNoteOffs).
        const auto judge = [&](const std::string& config, const D::Render& live, const D::Render& fresh,
                               const D::Timeline& tl, const std::string& note, const std::vector<std::pair<int, int>>& owed) {
            const auto nr = D::compareRenders(fresh, live, live.length(), D::kNullBarLinear);
            sink.add({"", sc.name, "reconfigure", config, "residual_peak_db", nr.residualPeakDb, "dB", D::kNullBarDb,
                      nr.residualPeakDb <= D::kNullBarDb ? "ok" : "bad", note + D::nullDetail(nr, tl, live)});
            if (hooks.eventOutput) {
                std::vector<D::OutEvent> liveEvents = live.events;
                const std::size_t leftOut = D::dropOwedNoteOffs(liveEvents, owed);
                const auto [mismatches, detail] = D::compareEvents(fresh.events, liveEvents, "the live instance", tl);
                const std::string owedNote =
                    leftOut == 0 ? "" : std::to_string(leftOut) + " owed NoteOff(s) at sample 0 left out (keys down at deactivation); ";
                sink.add({"", sc.name, "reconfigure", config, "mismatched_events", static_cast<double>(mismatches), "events",
                          0.0, mismatches == 0 ? "ok" : "bad", owedNote + detail});
            }
        };
        for (const auto& mv : moves) {
            if (idx++ % slice.parts != slice.part) continue;
            const std::string config = D::rateLabel(mv.sr0) + "/" + std::to_string(mv.b0) + " -> " + D::rateLabel(mv.sr1) +
                                       "/" + std::to_string(mv.b1);
            const D::Timeline tl0 = D::buildTimeline(sc, mv.sr0, mm, info);
            const D::Timeline tl1 = D::buildTimeline(sc, mv.sr1, mm, info);
            D::Render live;
            std::string liveState;
            std::vector<std::pair<int, int>> owed;
            {
                D::Instance<Controller, Processor> inst(hooks);
                REQUIRE(inst.loadState(sc.stateChunk));
                REQUIRE(inst.configure(mv.sr0, mv.b0));
                owed = D::soundingAtEnd(inst.play(tl0, sc, D::fixedPlan(mv.b0)).events);
                inst.deactivate();
                if (reload) REQUIRE(inst.loadState(initial));
                if (!inst.configure(mv.sr1, mv.b1)) {
                    sink.add({"", sc.name, "reconfigure", config, "residual_peak_db", 0.0, "dB", D::kNullBarDb, "bad",
                              "setupProcessing refused the second configuration"});
                    continue;
                }
                liveState = inst.saveState();
                live = inst.play(tl1, sc, D::fixedPlan(mv.b1));
            }
            std::string freshState;
            const D::Render fresh = D::freshRender(hooks, reloaded, sc, tl1, mv.sr1, D::fixedPlan(mv.b1), -1, nullptr, &freshState);
            D::requireUsableReference(fresh, sc, "reconfigure fresh reference");
            stateRow(sc.name, "after " + config, liveState, freshState, "live", "fresh");
            judge(config, live, fresh, tl1, reloadNote, owed);
        }
        const double sr = D::kRefRate;
        const D::BlockPlan plan = D::fixedPlan(512);
        const D::Timeline tl = D::buildTimeline(sc, sr, mm, info);
        // (5) Re-activation without setupProcessing.
        if (idx++ % slice.parts == slice.part) {
            D::Render live;
            std::vector<std::pair<int, int>> owed;
            {
                D::Instance<Controller, Processor> inst(hooks);
                REQUIRE(inst.loadState(sc.stateChunk));
                REQUIRE(inst.configure(sr, plan.maxDeclared));
                owed = D::soundingAtEnd(inst.play(tl, sc, plan).events);
                inst.deactivate();
                if (reload) REQUIRE(inst.loadState(initial));
                inst.activate();
                live = inst.play(tl, sc, plan);
            }
            const D::Render fresh = D::freshRender(hooks, reloaded, sc, tl, sr, plan);
            D::requireUsableReference(fresh, sc, "reconfigure fresh reference");
            judge("44.1k/512 reactivate", live, fresh, tl, reloadNote, owed);
        }
        // (6) setState between setupProcessing and activation.
        if (idx++ % slice.parts == slice.part) {
            D::Render live;
            bool setupOk = true;
            std::vector<std::pair<int, int>> owed;
            {
                D::Instance<Controller, Processor> inst(hooks);
                REQUIRE(inst.loadState(sc.stateChunk));
                REQUIRE(inst.configure(sr, plan.maxDeclared));
                owed = D::soundingAtEnd(inst.play(tl, sc, plan).events);
                inst.deactivate();
                setupOk = inst.setup(sr, plan.maxDeclared);
                if (setupOk) {
                    REQUIRE(inst.loadState(initial));
                    inst.activate();
                    live = inst.play(tl, sc, plan);
                }
            }
            if (!setupOk) {
                sink.add({"", sc.name, "reconfigure", "44.1k/512 setState after setup", "residual_peak_db", 0.0, "dB",
                          D::kNullBarDb, "bad", "setupProcessing refused the second setup"});
            } else {
                const D::Render fresh = D::freshRender(hooks, initial, sc, tl, sr, plan);
                D::requireUsableReference(fresh, sc, "reconfigure fresh reference");
                judge("44.1k/512 setState after setup", live, fresh, tl, "state loaded after setupProcessing, before setActive; ",
                      owed);
            }
        }
        // (7) Keys held across a deactivation: play to a cut where the first note is down, deactivate, activate, then
        // the scenario without its notes, steps, ramps and controllers; a fresh instance renders that stripped playing.
        if (!sc.notes.empty() && idx++ % slice.parts == slice.part) {
            const auto first = std::min_element(sc.notes.begin(), sc.notes.end(),
                                                [](const ProbeScenario::Note& a, const ProbeScenario::Note& b) { return a.time < b.time; });
            const double tCut = first->time + std::min(0.5 * first->length, 0.1);
            ProbeScenario stripped = sc;
            stripped.notes.clear();
            stripped.steps.clear();
            stripped.ramps.clear();
            stripped.midi.clear();
            stripped.silentAllowed = true;  // no notes: an instrument is silent, as it must be
            const D::Timeline tlStripped = D::buildTimeline(stripped, sr, mm, info);
            const std::int64_t len = std::llround(std::min(1.0, sc.duration) * sr);
            D::Render live;
            std::vector<std::pair<int, int>> owed;
            {
                D::Instance<Controller, Processor> inst(hooks);
                REQUIRE(inst.loadState(sc.stateChunk));
                REQUIRE(inst.configure(sr, plan.maxDeclared));
                owed = D::soundingAtEnd(inst.play(tl, sc, plan, D::toSamples(tCut, sr)).events);
                inst.deactivate();
                if (reload) REQUIRE(inst.loadState(initial));
                inst.activate();
                live = inst.play(tlStripped, stripped, plan, len);
            }
            const D::Render fresh = D::freshRender(hooks, reloaded, stripped, tlStripped, sr, plan, len);
            D::requireUsableReference(fresh, stripped, "reconfigure fresh reference");
            judge("44.1k/512 keys held across deactivation", live, fresh, tlStripped,
                  reloadNote + "deactivated at " + D::fmt(tCut, 4) + " s with a key down; ", owed);
        }
    }
    return sink.finish();
}

// ------------------------------------------------------------------------------
// checkBlockRateInvariance: one group of checks judged against the plugin's baseline
// ------------------------------------------------------------------------------

enum class BlockRateCheck { BlockNull, EventOut, Contract, Rate, ReconfigureState };

struct BlockRateCase {
    BlockRateCheck check = BlockRateCheck::BlockNull;
    std::vector<ProbeScenario> scenarios;
    std::string name;  // the case name: CSV file name and the <case> field of every baseline key
    ProbeSlice slice{};
};

/// What checkBlockRateInvariance does with the baseline file (env BLOCK_RATE_BASELINE: unset, shrink, record).
enum class BlockRateBaselineMode { ReadOnly, Shrink, Record };

namespace BlockRateProbeDetail {

#if defined(_WIN32)
inline constexpr const char* kBaselineOsSuffix = "@windows";
#elif defined(__APPLE__)
inline constexpr const char* kBaselineOsSuffix = "@macos";
#else
inline constexpr const char* kBaselineOsSuffix = "@linux";
#endif

/// A key field: '|' and '#' (and line breaks) become '_', so no name can break the line format.
inline std::string keyField(const std::string& s) {
    std::string o = s;
    for (char& c : o)
        if (c == '|' || c == '#' || c == '\n' || c == '\r') c = '_';
    return o;
}

inline std::string trimmed(const std::string& s) {
    const auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return {};
    const auto e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

/// One key line of a baseline file: <key>[ @windows| @linux| @macos][  # <comment>].
struct BaselineLine {
    std::string key;
    std::string os;       // "", "@windows", "@linux" or "@macos"
    std::string comment;  // without the '#'
    [[nodiscard]] std::string caseField() const { return key.substr(0, key.find('|')); }
    [[nodiscard]] bool appliesHere() const { return os.empty() || os == kBaselineOsSuffix; }
    [[nodiscard]] std::string text() const {
        std::string t = key;
        if (!os.empty()) t += " " + os;
        if (!comment.empty()) t += "  # " + comment;
        return t;
    }
};

/// false for a blank line and a comment line (first character '#').
inline bool parseBaselineLine(const std::string& raw, BaselineLine& out) {
    std::string body = trimmed(raw);
    if (body.empty() || body.front() == '#') return false;
    out = {};
    if (const auto hash = body.find('#'); hash != std::string::npos) {
        out.comment = trimmed(body.substr(hash + 1));
        body = trimmed(body.substr(0, hash));
    }
    for (const char* os : {"@windows", "@linux", "@macos"}) {
        const std::string suffix = std::string(" ") + os;
        if (body.size() > suffix.size() && body.compare(body.size() - suffix.size(), suffix.size(), suffix) == 0) {
            out.os = os;
            body = trimmed(body.substr(0, body.size() - suffix.size()));
            break;
        }
    }
    out.key = body;
    return true;
}

/// error > bad > suspicious > ok (an unknown verdict counts as error).
inline int verdictRank(const std::string& v) {
    if (v == "ok") return 0;
    if (v == "suspicious") return 1;
    if (v == "bad") return 2;
    return 3;
}

/// True when a row lets a listed key go stale: ok, or suspicious by its value against its bar (verdictOf) and at most
/// kListedStaleFractionOfBar x the bar. A suspicious row with no bar or no judged value keeps its key listed.
inline bool rowLetsListedKeyGoStale(const ProbeRow& r) {
    if (r.verdict == "ok") return true;
    if (r.verdict != "suspicious") return false;
    const double a = std::fabs(r.value);
    return verdictOf(a, r.bar) == "suspicious" && a <= kListedStaleFractionOfBar * r.bar;
}

}  // namespace BlockRateProbeDetail

/// The baseline key of a row: <case>|<scenario>|<check>|<config>|<metric>.
inline std::string blockRateBaselineKey(const std::string& caseName, const ProbeRow& row) {
    namespace D = BlockRateProbeDetail;
    return D::keyField(caseName) + "|" + D::keyField(row.scenario) + "|" + D::keyField(row.check) + "|" +
           D::keyField(row.config) + "|" + D::keyField(row.metric);
}

/// The rows of one case against the baseline lines that apply to it (its <case> field, this OS or no OS).
struct BaselineJudgement {
    std::size_t rows = 0;                  // rows of the case
    std::size_t tolerated = 0;             // listed keys not stale: a row bad, error, bar-less suspicious or above 0.8 x bar
    std::vector<ProbeRow> unlisted;        // the worst row of each bad / error key the baseline does not list
    std::vector<std::string> unlistedKeys;
    std::vector<std::string> stale;        // listed keys whose rows all read at most 0.8 x bar, or that no row has
    std::vector<std::string> failingKeys;  // every bad / error key, sorted: what BLOCK_RATE_BASELINE=record writes
};

/// Pure: judges without failing a case. A key on several rows counts with its worst verdict.
inline BaselineJudgement judgeAgainstBaseline(const std::vector<ProbeRow>& rows, const std::string& caseName,
                                              const std::vector<std::string>& baselineLines) {
    namespace D = BlockRateProbeDetail;
    BaselineJudgement j;
    j.rows = rows.size();
    const std::string caseField = D::keyField(caseName);
    std::set<std::string> listed;
    for (const auto& raw : baselineLines) {
        D::BaselineLine l;
        if (D::parseBaselineLine(raw, l) && l.appliesHere() && l.caseField() == caseField) listed.insert(l.key);
    }
    std::map<std::string, const ProbeRow*> worst;
    std::set<std::string> keepsListed;  // keys with a row that keeps a listed line (rowLetsListedKeyGoStale is false)
    for (const auto& r : rows) {
        const std::string key = blockRateBaselineKey(caseName, r);
        const auto [it, inserted] = worst.emplace(key, &r);
        if (!inserted && D::verdictRank(r.verdict) > D::verdictRank(it->second->verdict)) it->second = &r;
        if (!D::rowLetsListedKeyGoStale(r)) keepsListed.insert(key);
    }
    for (const auto& [key, row] : worst) {
        const int rank = D::verdictRank(row->verdict);
        const bool isListed = listed.count(key) != 0;
        if (rank >= 2) j.failingKeys.push_back(key);
        if (isListed) {
            if (keepsListed.count(key) == 0) j.stale.push_back(key);
            else ++j.tolerated;
        } else if (rank >= 2) {
            j.unlisted.push_back(*row);
            j.unlistedKeys.push_back(key);
        }
    }
    for (const auto& key : listed)
        if (worst.count(key) == 0) j.stale.push_back(key);
    return j;
}

namespace BlockRateProbeDetail {

inline std::vector<std::string> readBaselineLines(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    INFO("baseline " << file.string());
    REQUIRE(in.is_open());
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    return lines;
}

/// Writes the lines sorted and de-duplicated with '\n' endings: the comment lines first, in their order, then one
/// line per (key, OS), the first one's comment kept. Blank lines go.
inline void writeBaselineLines(const std::filesystem::path& file, const std::vector<std::string>& lines) {
    std::vector<std::string> comments;
    std::vector<std::string> keys;
    std::set<std::pair<std::string, std::string>> seen;
    for (const auto& raw : lines) {
        BaselineLine l;
        if (!parseBaselineLine(raw, l)) {
            if (const std::string t = trimmed(raw); !t.empty()) comments.push_back(t);
            continue;
        }
        if (seen.insert({l.key, l.os}).second) keys.push_back(l.text());
    }
    std::sort(keys.begin(), keys.end());
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    INFO("baseline " << file.string());
    REQUIRE(out.is_open());
    for (const auto& c : comments) out << c << '\n';
    for (const auto& k : keys) out << k << '\n';
    out.flush();
    REQUIRE(out.good());
}

/// The lines after shrink (this case's stale lines removed) or record (this case's lines replaced by one line per
/// failing key, an existing line kept with its comment, a new one "# unassigned"). Lines of other cases and lines
/// for another OS are kept as they are.
inline std::vector<std::string> rewriteBaselineForCase(const std::vector<std::string>& lines, const std::string& caseName,
                                                       const BaselineJudgement& j, BlockRateBaselineMode mode) {
    const std::string caseField = keyField(caseName);
    const std::set<std::string> stale(j.stale.begin(), j.stale.end());
    const std::set<std::string> failing(j.failingKeys.begin(), j.failingKeys.end());
    std::set<std::string> kept;
    std::vector<std::string> out;
    for (const auto& raw : lines) {
        BaselineLine l;
        if (!parseBaselineLine(raw, l) || !l.appliesHere() || l.caseField() != caseField) {
            out.push_back(raw);
        } else if (mode == BlockRateBaselineMode::Shrink) {
            if (stale.count(l.key) == 0) out.push_back(raw);
        } else if (failing.count(l.key) != 0) {
            out.push_back(raw);
            kept.insert(l.key);
        }
    }
    if (mode == BlockRateBaselineMode::Record) {
        for (const auto& key : j.failingKeys)
            if (kept.count(key) == 0) out.push_back(key + "  # unassigned");
    }
    return out;
}

/// Exclusive access to a baseline file across processes (gate shards run in parallel): the directory <file>.lock,
/// created atomically; retried every 50 ms for up to 60 s.
class BaselineLock {
public:
    explicit BaselineLock(const std::filesystem::path& baseline) : path_(baseline) {
        path_ += ".lock";
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
        for (;;) {
            std::error_code ec;
            if (std::filesystem::create_directory(path_, ec)) return;
            if (std::chrono::steady_clock::now() >= deadline) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        FAIL("could not take the baseline lock " << path_.string()
                                                 << " within 60 s; if no test is running, remove that directory");
    }
    BaselineLock(const BaselineLock&) = delete;
    BaselineLock& operator=(const BaselineLock&) = delete;
    ~BaselineLock() {
        std::error_code ec;
        std::filesystem::remove(path_, ec);
    }

private:
    std::filesystem::path path_;
};

}  // namespace BlockRateProbeDetail

/// Runs one group of checks and judges its rows against hooks.baselineFile (see the banner). `mode` is explicit here;
/// the two-argument form takes it from BLOCK_RATE_BASELINE.
template <typename Controller, typename Processor>
void checkBlockRateInvariance(const BlockRateHooks<Controller, Processor>& hooks, const BlockRateCase& c,
                              BlockRateBaselineMode mode) {
    namespace D = BlockRateProbeDetail;
    INFO("block-rate case " << c.name << ", baseline " << hooks.baselineFile.string());
    REQUIRE_FALSE(hooks.baselineFile.empty());
    REQUIRE(std::filesystem::is_regular_file(hooks.baselineFile));
    std::vector<ProbeRow> rows;
    switch (c.check) {
        case BlockRateCheck::BlockNull: rows = runBlockNullChecks(hooks, c.scenarios, c.name, c.slice); break;
        case BlockRateCheck::EventOut: rows = runEventOutChecks(hooks, c.scenarios, c.name, c.slice); break;
        case BlockRateCheck::Contract: rows = runContractChecks(hooks, c.scenarios, c.name, c.slice); break;
        case BlockRateCheck::Rate: rows = runRateChecks(hooks, c.scenarios, c.name, c.slice); break;
        case BlockRateCheck::ReconfigureState: rows = runReconfigureStateChecks(hooks, c.scenarios, c.name, c.slice); break;
    }
    std::vector<std::string> lines;
    if (mode == BlockRateBaselineMode::ReadOnly) {
        lines = D::readBaselineLines(hooks.baselineFile);
    } else {
        const D::BaselineLock lock(hooks.baselineFile);
        lines = D::readBaselineLines(hooks.baselineFile);
        lines = D::rewriteBaselineForCase(lines, c.name, judgeAgainstBaseline(rows, c.name, lines), mode);
        D::writeBaselineLines(hooks.baselineFile, lines);
    }
    const BaselineJudgement j = judgeAgainstBaseline(rows, c.name, lines);
    for (const auto& r : j.unlisted) D::printProbeRow(r);
    for (const auto& key : j.stale) std::printf("STALE %s  (listed, but no row of the case fails: remove the line)\n", key.c_str());
    std::printf("BLOCK-RATE %s %s: %zu rows, %zu tolerated by the baseline, %zu unlisted failing, %zu stale\n",
                hooks.plugin.c_str(), c.name.c_str(), j.rows, j.tolerated, j.unlisted.size(), j.stale.size());
    std::fflush(stdout);
    // The keys go into the message too: a CI annotation carries the message, not the printed rows.
    std::string keys;
    for (const auto& key : j.unlistedKeys) keys += "\nunlisted " + key;
    for (const auto& key : j.stale) keys += "\nstale " + key;
    INFO(j.unlisted.size() << " failing rows the baseline does not list, " << j.stale.size() << " stale baseline lines"
                           << keys);
    REQUIRE((j.unlisted.empty() && j.stale.empty()));
}

template <typename Controller, typename Processor>
void checkBlockRateInvariance(const BlockRateHooks<Controller, Processor>& hooks, const BlockRateCase& c) {
    const std::string mode = BlockRateProbeDetail::readBlockRateEnvironment().baselineMode;
    if (mode.empty()) {
        checkBlockRateInvariance(hooks, c, BlockRateBaselineMode::ReadOnly);
    } else if (mode == "shrink") {
        checkBlockRateInvariance(hooks, c, BlockRateBaselineMode::Shrink);
    } else if (mode == "record") {
        checkBlockRateInvariance(hooks, c, BlockRateBaselineMode::Record);
    } else {
        FAIL("BLOCK_RATE_BASELINE=" << mode << ": the modes are shrink and record (unset: read only)");
    }
}

/// Hidden fingerprint case body: every scenario (its state loaded) on a fresh instance at 44.1 kHz / 512, one CSV row
/// each, written to <dir>/<plugin>-fingerprint.csv. The two-argument form takes `dir` from BLOCK_RATE_FINGERPRINT_DIR.
template <typename Controller, typename Processor>
void writeReferenceFingerprint(const BlockRateHooks<Controller, Processor>& hooks,
                               const std::vector<ProbeScenario>& scenarios, const std::filesystem::path& dir) {
    namespace D = BlockRateProbeDetail;
    REQUIRE_FALSE(dir.empty());
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const std::filesystem::path file = dir / (hooks.plugin + "-fingerprint.csv");
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    INFO("fingerprint " << file.string());
    REQUIRE(out.is_open());
    out << "plugin,scenario,peak_db,rms_db,centroid_hz,tail_ms,latency_ms,pitch_hz";
    for (int b = 0; b < D::kNumBands; ++b) {
        char name[16];
        std::snprintf(name, sizeof(name), ",band_%02d", b);
        out << name;
    }
    out << '\n';
    const D::MidiMap mm = D::midiMapFor(scenarios, D::resolveMidiMap<Controller>);
    for (const auto& raw : scenarios) {
        const ProbeScenario sc = D::withState(raw);
        const D::ParamInfo info = D::resolveParamInfo<Controller>(sc.stateChunk);
        const D::Timeline tl = D::buildTimeline(sc, D::kRefRate, mm, info);
        const D::Render r = D::freshRender(hooks, sc, tl, D::kRefRate, D::fixedPlan(512));
        D::requireUsableReference(r, sc, "reference fingerprint 44.1k/512");
        const D::Features f = D::extractFeatures(r, sc, hooks.notesArePitches);
        std::string pitch;
        for (std::size_t k = 0; k < f.pitchHz.size(); ++k) pitch += (k > 0 ? ";" : "") + D::fmt(f.pitchHz[k], 8);
        const bool tailMeasured = f.tailMs >= 0.0 && !f.tailBeyond;
        out << D::csvQuote(hooks.plugin) << ',' << D::csvQuote(sc.name) << ',' << D::fmt(f.peakDb, 8) << ','
            << D::fmt(f.rmsDb, 8) << ',' << D::fmt(f.centroid, 8) << ','
            << (tailMeasured ? D::fmt(f.tailMs, 8) : std::string("n/a")) << ',' << D::fmt(f.latencyMs, 8) << ','
            << D::csvQuote(pitch);
        for (const double band : f.bandsDb) out << ',' << D::fmt(band, 8);
        out << '\n';
    }
    out.flush();
    REQUIRE(out.good());
    std::printf("FINGERPRINT %s: %zu scenarios in %s\n", hooks.plugin.c_str(), scenarios.size(), file.string().c_str());
    std::fflush(stdout);
}

template <typename Controller, typename Processor>
void writeReferenceFingerprint(const BlockRateHooks<Controller, Processor>& hooks,
                               const std::vector<ProbeScenario>& scenarios) {
    const std::filesystem::path dir = BlockRateProbeDetail::readBlockRateEnvironment().fingerprintDir;
    if (dir.empty()) FAIL("BLOCK_RATE_FINGERPRINT_DIR is not set: name the directory the fingerprint CSV goes to");
    writeReferenceFingerprint(hooks, scenarios, dir);
}

}  // namespace Krate::TestSupport
