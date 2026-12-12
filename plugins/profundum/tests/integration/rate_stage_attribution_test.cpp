// ==============================================================================
// Profundum: stage-by-stage sample-rate attribution (block-rate audit T5.43: BR-228, BR-242, BR-230)
// ==============================================================================
// The rate rows of the three findings (plugins/profundum/tests/block_rate_baseline.txt, labels BR-228 / BR-242 /
// BR-230) re-measured through the engine observer's taps, in signal order:
//   voice  core -> char -> anchor (each x gAmp x gD, as the engine sums them), then
//   engine sum -> dyn (MassDynamics) -> field (BassStereoField) -> dc (output DC blockers) -> out (TruePeakLimiter),
//   proc   the processor output (the probe's own render).
// Every render is the probe's rate render (tests/test_helpers/block_rate_probe.h: freshRender, 512-sample blocks) of the
// probe's scenario, and every metric is the probe's (extractFeatures, the bars of runRateChecks), so the `proc` tap reads
// what the baseline row reads. Per remaining row the case prints
//   ATTRIBUTION <subject> <metric> <rate>: <the first tap in signal order whose value breaks the row's bar>
// or STALE when the processor output passes it (the row is to be deleted), and for a row that first breaks at a voice
// tap one more pass with each existing seam (forceLinearCore, anchorDetached). The cases assert B4 only (finite, not
// silent, every engine and voice tap delivered); the printed table is the record (fix-plan T5.43).
// Profundum_DropSecondNoteGateTime decides BR-230: the second note's gate (its NoteOnCore record) at every rate.
// ==============================================================================

#ifndef PROFUNDUM_BLOCK_RATE_BASELINE
#define PROFUNDUM_BLOCK_RATE_BASELINE "block_rate_baseline.txt"
#endif

#include "controller/controller.h"
#include "parameters/sound_param_table.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "test_helpers/block_rate_probe.h"

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/systems/profundum_engine_observer.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <iostream>
#include <map>
#include <numbers>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace P = Profundum;
namespace T = Krate::TestSupport;
namespace D = Krate::TestSupport::BlockRateProbeDetail;
namespace K = Krate::DSP;
using Hooks = T::BlockRateHooks<P::Controller, P::Processor>;

constexpr int kB0 = 23;  // 30.87 Hz
constexpr int kE1 = 28;  // 41.20 Hz
constexpr int kA1 = 33;  // 55.00 Hz
constexpr double kDropSecondNoteAt = 1.3;
constexpr double kOnsetBarMs = 1.0;  // B2: onsets within 1 ms
constexpr std::array<double, 6> kRates{44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0};

double hz(int midi) { return 440.0 * std::pow(2.0, (midi - 69) / 12.0); }

double plainNorm(Steinberg::Vst::ParamID id, double plain) {
    const P::SoundParamRow* row = P::soundRowOf(id);
    REQUIRE(row != nullptr);
    return P::normalizedFromPlain(P::lawOf(row->leaf), plain);
}

// A list parameter: index -> normalized, through the registered step count (block_rate_test.cpp listNorm).
double listNorm(Steinberg::Vst::ParamID id, int index) {
    static const D::ParamInfo info = D::resolveParamInfo<P::Controller>(std::string{});
    const D::ParamFacts* p = D::findParam(info, id);
    INFO("parameter " << id << " is a registered list parameter");
    REQUIRE(p != nullptr);
    REQUIRE(p->stepCount > 0);
    return static_cast<double>(index) / static_cast<double>(p->stepCount);
}

// The scenarios of plugins/profundum/tests/unit/block_rate_test.cpp this task re-measures, as that file defines them.
T::ProbeScenario scenarioOf(const std::string& subject) {
    T::ProbeScenario s;
    if (subject == "default") {
        s.named(subject).lasting(2.5).note(0.1, kA1, 0.8f, 1.2).pitchedAt(hz(kA1));
    } else if (subject == "drop") {
        s.named(subject)
            .lasting(2.0)
            .param(0.0, P::kDropAmountId, plainNorm(P::kDropAmountId, 12.0))
            .param(0.0, P::kDropTimeId, plainNorm(P::kDropTimeId, 80.0))
            .note(0.1, kA1, 0.9f, 1.0)
            .note(kDropSecondNoteAt, kE1, 0.6f, 0.4)
            .pitchWindow(0.4, 1.05, hz(kA1));
    } else if (subject.starts_with("preset:")) {
        // makeHooks().presetScenario and factoryPresetScenarios of block_rate_test.cpp.
        const std::string rel = subject.substr(7);
        s.lasting(2.0).note(0.05, kA1, 0.8f, 0.8);
        s.name = subject;
        s.presetFile = std::filesystem::path(PROFUNDUM_RESOURCES_DIR "/presets") / (rel + ".vstpreset");
        s.tier = T::ProbeTier::Broad;
        REQUIRE(std::filesystem::is_regular_file(s.presetFile));
    } else if (subject == "low-A1") {  // T9.31: the tail scenarios
        s.named(subject).broad().lasting(2.0).note(0.05, kA1, 0.8f, 1.4).pitchedAt(hz(kA1));
    } else if (subject == "hot") {
        s.named(subject)
            .lasting(2.0)
            .param(0.0, P::kOutputGainId, 1.0)
            .param(0.0, P::kMacroCleanViolentId, 1.0)
            .param(0.0, P::kMassId, 1.0)
            .note(0.05, kA1, 1.0f, 1.4)
            .pitchedAt(hz(kA1));
    } else if (subject == "stereo-field") {
        s.named(subject)
            .lasting(3.0)
            .note(0.05, kA1, 0.8f, 2.5)
            .param(0.0, P::kFieldImageModeId, listNorm(P::kFieldImageModeId, 2))
            .param(0.0, P::kFieldSpreadId, 1.0)
            .param(0.0, P::kFieldMotionDepthId, 1.0)
            .param(0.0, P::kFieldMotionSourceId, listNorm(P::kFieldMotionSourceId, 1))
            .param(0.0, P::kFieldMotionRateId, 0.5)
            .isModulated(0.0, 0.4, 2.5);
    } else if (subject == "anchor") {
        s.named(subject)
            .lasting(1.8)
            .param(0.0, P::kAnchorLevelId, 1.0)
            .param(0.0, P::kAnchorPunchBoostId, 1.0)
            .note(0.05, kB0, 1.0f, 0.4)
            .note(0.8, kB0, 0.7f, 0.4)
            .pitchedAt(hz(kB0));
    } else {
        FAIL("no scenario for " << subject);
    }
    return D::withState(s);
}

// ---- the taps ----

// The taps in signal order (indices into StageRun::tap).
constexpr std::size_t kCore = 0;
constexpr std::size_t kChar = 1;
constexpr std::size_t kAnchor = 2;
constexpr std::size_t kSum = 3;
constexpr std::size_t kDyn = 4;
constexpr std::size_t kField = 5;
constexpr std::size_t kDc = 6;
constexpr std::size_t kOut = 7;
constexpr std::size_t kProc = 8;
constexpr std::size_t kTapCount = 9;
constexpr std::array<const char*, kTapCount> kTapNames{"core", "char", "anchor", "sum", "dyn", "field", "dc", "out", "proc"};
bool isVoiceTap(std::size_t t) { return t <= kAnchor; }

/// Copies the observer's taps into per-sample streams indexed by the engine's sample position. Test-side only: it
/// allocates in the callbacks, which run inside process() of a test instance.
class RateStageCapture final : public K::ProfundumEngineObserver {
public:
    explicit RateStageCapture(std::size_t expected) {
        for (auto& tap : taps_)
            for (auto& ch : tap) ch.reserve(expected);
        gAmp_.reserve(expected);
    }
    void onCall(const K::ProfundumCallRecord& c) noexcept override {
        if (c.call == K::ProfundumCall::NoteOnCore || c.call == K::ProfundumCall::AmpEnv ||
            c.call == K::ProfundumCall::DropSetters)
            calls_.push_back(c);
    }
    void onVoiceChunk(const K::ProfundumVoiceTaps& t) noexcept override {
        grow(static_cast<std::size_t>(t.sample) + t.n);
        ++voiceChunks_;
        for (std::size_t i = 0; i < t.n; ++i) {
            const auto k = static_cast<std::size_t>(t.sample) + i;
            const float ga = t.gAmp[i];
            const float gd = t.gD[i];
            add(kCore, k, (t.coreL[i] * ga) * gd, (t.coreR[i] * ga) * gd);
            add(kChar, k, (t.charL[i] * ga) * gd, (t.charR[i] * ga) * gd);
            add(kAnchor, k, (t.anchorL[i] * ga) * gd, (t.anchorR[i] * ga) * gd);
            gAmp_[k] = std::max(gAmp_[k], ga);
        }
    }
    void onEngineChunk(const K::ProfundumEngineTaps& t) noexcept override {
        grow(static_cast<std::size_t>(t.sample) + t.n);
        if (!haveBase_) {
            base_ = static_cast<std::size_t>(t.sample);
            haveBase_ = true;
        }
        engineSamples_ += t.n;
        for (std::size_t i = 0; i < t.n; ++i) {
            const auto k = static_cast<std::size_t>(t.sample) + i;
            add(kSum, k, t.sumL[i], t.sumR[i]);
            add(kDyn, k, t.dynL[i], t.dynR[i]);
            add(kField, k, t.fieldL[i], t.fieldR[i]);
            add(kDc, k, t.dcL[i], t.dcR[i]);
            add(kOut, k, t.outL[i], t.outR[i]);
        }
    }

    /// The tap as a render of the processor's length; the limiter output carries the processor's latency.
    [[nodiscard]] D::Render tapRender(std::size_t tap, const D::Render& proc) const {
        if (tap == kProc) return proc;
        D::Render r;
        r.sampleRate = proc.sampleRate;
        r.mainChannels = 2;
        r.latency = tap == kOut ? proc.latency : 0;
        for (const auto& src : taps_[tap]) r.channels.push_back(shifted(src, proc.length()));
        return r;
    }
    /// The voice amplitude gain (the largest over the voices), mono.
    [[nodiscard]] D::Render gainRender(const D::Render& proc) const {
        D::Render r;
        r.sampleRate = proc.sampleRate;
        r.mainChannels = 1;
        r.channels.push_back(shifted(gAmp_, proc.length()));
        return r;
    }
    [[nodiscard]] const std::vector<K::ProfundumCallRecord>& calls() const { return calls_; }
    [[nodiscard]] std::size_t base() const { return base_; }
    [[nodiscard]] std::size_t engineSamples() const { return engineSamples_; }
    [[nodiscard]] std::size_t voiceChunks() const { return voiceChunks_; }

private:
    void grow(std::size_t n) {
        if (gAmp_.size() >= n) return;
        for (auto& tap : taps_)
            for (auto& ch : tap) ch.resize(n, 0.0f);
        gAmp_.resize(n, 0.0f);
    }
    void add(std::size_t tap, std::size_t k, float l, float r) {
        taps_[tap][0][k] += l;
        taps_[tap][1][k] += r;
    }
    [[nodiscard]] std::vector<float> shifted(const std::vector<float>& src, std::size_t length) const {
        std::vector<float> out(length, 0.0f);
        for (std::size_t i = 0; i < length && base_ + i < src.size(); ++i) out[i] = src[base_ + i];
        return out;
    }

    std::array<std::array<std::vector<float>, 2>, kOut + 1> taps_{};
    std::vector<float> gAmp_;
    std::vector<K::ProfundumCallRecord> calls_;
    std::size_t base_ = 0;
    bool haveBase_ = false;
    std::size_t engineSamples_ = 0;
    std::size_t voiceChunks_ = 0;
};

struct StageRun {
    double sampleRate = 0.0;
    std::array<D::Features, kTapCount> tap{};
    D::Features gain;
    std::vector<K::ProfundumCallRecord> calls;  // sample re the first rendered sample
};

std::string seamName(const K::ProfundumEngineSeams& s) {
    if (s.forceLinearCore) return "forceLinearCore";
    if (s.anchorDetached) return "anchorDetached";
    return "none";
}

/// One probe rate render (512-sample blocks) of `sc` at `sr` with the observer attached; asserts B4.
StageRun renderStages(const T::ProbeScenario& sc, double sr, const K::ProfundumEngineSeams& seams, bool features) {
    const D::MidiMap mm = D::midiMapFor({sc}, D::resolveMidiMap<P::Controller>);
    const D::ParamInfo info = D::resolveParamInfo<P::Controller>(sc.stateChunk);
    const D::Timeline tl = D::buildTimeline(sc, sr, mm, info);
    RateStageCapture cap(static_cast<std::size_t>(sc.duration * sr) + 8192);
    Hooks hooks;
    hooks.plugin = "profundum";
    hooks.prepareInstance = [&](P::Processor& p) {
        p.setEngineSeamsForTest(seams);
        p.setEngineObserverForTest(&cap);
    };
    const D::Render got = D::freshRender(hooks, sc, tl, sr, D::cutPlan(512));

    INFO(sc.name << " at " << D::rateLabel(sr) << ", seam " << seamName(seams));
    REQUIRE_FALSE(got.setupRefused);
    REQUIRE_FALSE(got.stateRefused);
    REQUIRE(got.processErrors == 0);
    REQUIRE(got.nonFinite == std::size_t{0});
    REQUIRE(got.peak() > 1e-4);                     // not silent
    REQUIRE(cap.engineSamples() >= got.length());   // every engine chunk delivered
    REQUIRE(cap.voiceChunks() > std::size_t{0});    // the voice taps delivered

    StageRun run;
    run.sampleRate = sr;
    for (const auto& c : cap.calls()) {
        if (c.sample < cap.base()) continue;
        auto rel = c;
        rel.sample -= cap.base();
        run.calls.push_back(rel);
    }
    if (features) {
        for (std::size_t t = 0; t < kTapCount; ++t) {
            const D::Render r = cap.tapRender(t, got);
            std::size_t nonFinite = 0;
            for (const auto& ch : r.channels)
                for (float x : ch) nonFinite += K::detail::isFinite(x) ? 0 : 1;
            INFO("tap " << kTapNames[t]);
            REQUIRE(nonFinite == std::size_t{0});
            run.tap[t] = D::extractFeatures(r, sc);
        }
        run.gain = D::extractFeatures(cap.gainRender(got), sc);
    }
    return run;
}

// ---- the probe's metrics and bars (runRateChecks) ----

struct Judged {
    bool measured = false;
    double value = 0.0;
    double bar = 0.0;
    std::string verdict = "ok";
    std::string detail;
    [[nodiscard]] bool bad() const { return measured && verdict == "bad"; }
};

Judged judge(const std::string& metric, const D::Features& f, const D::Features& fr) {
    Judged j;
    const auto set = [&j](double v, double bar, std::string detail) {
        j.measured = true;
        j.value = v;
        j.bar = bar;
        j.verdict = D::verdictOf(std::fabs(v), bar);
        j.detail = std::move(detail);
    };
    const auto timeRow = [&](double ref44, double here, double pct, bool sorted) {
        if (ref44 < 0.0 && here < 0.0) {
            j.detail = "n/a";
            return;
        }
        if (ref44 < 0.0 || here < 0.0) {
            j.measured = true;
            j.value = here;
            j.verdict = "suspicious";
            j.detail = "one rate only: " + D::fmt(here, 5) + " vs " + D::fmt(ref44, 5) + " ms";
            return;
        }
        const double bar = sorted ? std::max(pct * ref44, 1.0) : pct * ref44;
        set(here - ref44, bar, D::fmt(here, 5) + " vs " + D::fmt(ref44, 5) + " ms");
    };
    if (metric == "rms_db") {
        set(f.rmsDb - fr.rmsDb, 0.5, D::fmt(f.rmsDb, 4) + " vs " + D::fmt(fr.rmsDb, 4) + " dBFS");
    } else if (metric == "peak_db") {
        set(f.peakDb - fr.peakDb, 0.5, D::fmt(f.peakDb, 4) + " vs " + D::fmt(fr.peakDb, 4) + " dBFS");
    } else if (metric == "band_distance_db") {
        double s2 = 0.0;
        double worstD = 0.0;
        int worst = 0;
        for (int b = 0; b < D::kNumBands; ++b) {
            const double d = f.bandsDb[static_cast<std::size_t>(b)] - fr.bandsDb[static_cast<std::size_t>(b)];
            s2 += d * d;
            if (std::fabs(d) > std::fabs(worstD)) {
                worstD = d;
                worst = b;
            }
        }
        const double lo = D::kBandLoHz * std::pow(D::kBandHiHz / D::kBandLoHz, static_cast<double>(worst) / D::kNumBands);
        set(std::sqrt(s2 / D::kNumBands), 1.5, "worst " + D::fmt(lo, 4) + " Hz " + D::fmt(worstD, 4) + " dB");
    } else if (metric == "centroid_pct") {
        set(fr.centroid > 0.0 ? 100.0 * (f.centroid - fr.centroid) / fr.centroid : 0.0, 5.0,
            D::fmt(f.centroid, 5) + " vs " + D::fmt(fr.centroid, 5) + " Hz");
    } else if (metric == "correlation") {
        if (f.hasCorrelation || fr.hasCorrelation)
            set(f.correlation - fr.correlation, 0.05, D::fmt(f.correlation, 4) + " vs " + D::fmt(fr.correlation, 4));
        else
            j.detail = "n/a";
    } else if (metric == "attack_ms" || metric == "decay_ms") {
        if (f.envPeakAt >= 0.0 && fr.envPeakAt >= 0.0 && std::fabs(f.envPeakAt - fr.envPeakAt) > 0.010)
            j.detail = "n/a: envelope peaks of different events";
        else if (metric == "attack_ms")
            timeRow(fr.attackMs, f.attackMs, 0.02, true);
        else
            timeRow(fr.decayMs, f.decayMs, 0.02, true);
    } else if (metric == "release_ms") {
        timeRow(fr.releaseMs, f.releaseMs, 0.02, true);
    } else if (metric == "tail_minus60_ms") {
        if (f.tailBeyond || fr.tailBeyond)
            j.detail = "n/a: tail beyond the render";
        else
            timeRow(fr.tailMs, f.tailMs, 0.10, false);
    } else {
        FAIL("metric " << metric << " is not attributed by this case");
    }
    return j;
}

// ---- the baseline rows of the three findings ----

struct FindingRow {
    std::string subject;
    std::string metric;
    double rate = 0.0;
    std::string label;
};

std::vector<FindingRow> findingRows() {
    std::vector<FindingRow> rows;
    for (const auto& raw : D::readBaselineLines(PROFUNDUM_BLOCK_RATE_BASELINE)) {
        D::BaselineLine line;
        if (!D::parseBaselineLine(raw, line) || !line.appliesHere()) continue;
        if (line.comment.find("BR-228") == std::string::npos && line.comment.find("BR-242") == std::string::npos &&
            line.comment.find("BR-230") == std::string::npos)
            continue;
        std::vector<std::string> fields;
        std::size_t from = 0;
        for (std::size_t bar = line.key.find('|'); bar != std::string::npos; bar = line.key.find('|', from)) {
            fields.push_back(line.key.substr(from, bar - from));
            from = bar + 1;
        }
        fields.push_back(line.key.substr(from));
        INFO("baseline line " << raw);
        REQUIRE(fields.size() == std::size_t{5});
        REQUIRE(fields[2] == "rate");
        FindingRow row{.subject = fields[1], .metric = fields[4], .rate = 0.0, .label = line.comment};
        for (double sr : kRates)
            if (D::rateLabel(sr) + " vs 44.1k" == fields[3]) row.rate = sr;
        REQUIRE(row.rate > 0.0);
        rows.push_back(row);
    }
    return rows;
}

void printTable(const std::string& subject, const StageRun& run, const StageRun& ref, bool withGain) {
    for (std::size_t t = 0; t < kTapCount; ++t) {
        std::cout << "TABLE " << subject << " " << D::rateLabel(run.sampleRate) << " " << kTapNames[t] << ":";
        for (const char* m : {"rms_db", "band_distance_db", "centroid_pct", "correlation", "attack_ms", "decay_ms",
                              "release_ms"}) {
            const Judged j = judge(m, run.tap[t], ref.tap[t]);
            std::cout << " " << m << "=";
            if (j.measured)
                std::cout << D::fmt(j.value, 4) << (j.bad() ? "!" : "") << " (" << j.detail << ")";
            else
                std::cout << j.detail;
        }
        std::cout << "\n";
    }
    if (withGain) {
        const Judged j = judge("release_ms", run.gain, ref.gain);
        std::cout << "TABLE " << subject << " " << D::rateLabel(run.sampleRate) << " gAmp: release_ms="
                  << (j.measured ? D::fmt(j.value, 4) + (j.bad() ? "!" : "") + " (" + j.detail + ")" : j.detail) << "\n";
    }
    std::cout.flush();
}

/// The first tap in signal order whose value breaks the row's bar; kTapCount: none.
std::size_t firstBreaking(const std::string& metric, const StageRun& run, const StageRun& ref) {
    for (std::size_t t = 0; t < kTapCount; ++t)
        if (judge(metric, run.tap[t], ref.tap[t]).bad()) return t;
    return kTapCount;
}

/// Re-measures every row of `subjects` (and the extra rates the brief names for the table), prints the table, the
/// ATTRIBUTION / STALE line per row and the seam passes.
void attribute(const std::vector<std::string>& subjects, const std::map<std::string, std::vector<double>>& extraRates,
               bool onlyListed) {
    const std::vector<FindingRow> rows = findingRows();
    for (const auto& subject : subjects) {
        std::vector<FindingRow> mine;
        for (const auto& r : rows)
            if (r.subject == subject) mine.push_back(r);
        if (onlyListed && mine.empty()) continue;
        std::vector<double> rates;
        rates.reserve(mine.size() + 3);
        for (const auto& r : mine) rates.push_back(r.rate);
        if (const auto it = extraRates.find(subject); it != extraRates.end())
            rates.insert(rates.end(), it->second.begin(), it->second.end());
        std::sort(rates.begin(), rates.end());
        rates.erase(std::unique(rates.begin(), rates.end()), rates.end());

        const T::ProbeScenario sc = scenarioOf(subject);
        const bool withGain = subject == "preset:Resonant/Slow Swell";
        const StageRun ref = renderStages(sc, D::kRefRate, {}, true);
        std::map<double, StageRun> runs;
        std::vector<const FindingRow*> voiceRows;
        for (double sr : rates) {
            runs.emplace(sr, renderStages(sc, sr, {}, true));
            printTable(subject, runs.at(sr), ref, withGain);
        }
        for (const auto& row : mine) {
            const StageRun& run = runs.at(row.rate);
            const Judged atProc = judge(row.metric, run.tap[kProc], ref.tap[kProc]);
            std::cout << "ATTRIBUTION " << subject << " " << row.metric << " " << D::rateLabel(row.rate) << ": ";
            if (atProc.verdict == "ok") {
                std::cout << "STALE (proc " << (atProc.measured ? D::fmt(atProc.value, 4) : std::string("n/a")) << " "
                          << atProc.detail << ", bar " << D::fmt(atProc.bar, 3) << ")  # " << row.label << "\n";
                continue;
            }
            const std::size_t t = firstBreaking(row.metric, run, ref);
            const Judged at = judge(row.metric, run.tap[t < kTapCount ? t : kProc], ref.tap[t < kTapCount ? t : kProc]);
            std::cout << (t < kTapCount ? std::string(kTapNames[t]) : "none breaks (proc " + atProc.verdict + ")") << " ("
                      << D::fmt(at.value, 4) << " " << at.detail << ", bar " << D::fmt(at.bar, 3) << "; proc "
                      << D::fmt(atProc.value, 4) << ")  # " << row.label << "\n";
            if (t < kTapCount && isVoiceTap(t)) voiceRows.push_back(&row);
        }
        std::cout.flush();
        if (voiceRows.empty()) continue;
        for (const bool linearCore : {true, false}) {
            K::ProfundumEngineSeams seams;
            seams.forceLinearCore = linearCore;
            seams.anchorDetached = !linearCore;
            const StageRun sref = renderStages(sc, D::kRefRate, seams, true);
            std::map<double, StageRun> sruns;
            for (const FindingRow* row : voiceRows) {
                if (!sruns.contains(row->rate)) sruns.emplace(row->rate, renderStages(sc, row->rate, seams, true));
                const StageRun& run = sruns.at(row->rate);
                const std::size_t t = firstBreaking(row->metric, run, sref);
                std::cout << "SEAM " << seamName(seams) << " " << subject << " " << row->metric << " "
                          << D::rateLabel(row->rate) << ": first " << (t < kTapCount ? kTapNames[t] : "none") << " |";
                for (std::size_t k : {kCore, kChar, kAnchor, kSum, kProc}) {
                    const Judged j = judge(row->metric, run.tap[k], sref.tap[k]);
                    std::cout << " " << kTapNames[k] << "=" << (j.measured ? D::fmt(j.value, 4) : j.detail)
                              << (j.bad() ? "!" : "");
                }
                std::cout << "\n";
            }
            std::cout.flush();
        }
    }
}

// ---- T9.31 (RULE-1210-OPEN-PROFUNDUM-RATE-ATTRIBUTION): stage-removal variants ----

/// Every rate row of the baseline (any label) that `keep` accepts.
std::vector<FindingRow> rateRowsWhere(const std::function<bool(const FindingRow&)>& keep) {
    std::vector<FindingRow> rows;
    for (const auto& raw : D::readBaselineLines(PROFUNDUM_BLOCK_RATE_BASELINE)) {
        D::BaselineLine line;
        if (!D::parseBaselineLine(raw, line) || !line.appliesHere()) continue;
        std::vector<std::string> fields;
        std::size_t from = 0;
        for (std::size_t bar = line.key.find('|'); bar != std::string::npos; bar = line.key.find('|', from)) {
            fields.push_back(line.key.substr(from, bar - from));
            from = bar + 1;
        }
        fields.push_back(line.key.substr(from));
        if (fields.size() != std::size_t{5} || fields[2] != "rate") continue;
        FindingRow row{.subject = fields[1], .metric = fields[4], .rate = 0.0, .label = line.comment};
        for (double sr : kRates)
            if (D::rateLabel(sr) + " vs 44.1k" == fields[3]) row.rate = sr;
        INFO("baseline line " << raw);
        REQUIRE(row.rate > 0.0);
        if (keep(row)) rows.push_back(row);
    }
    return rows;
}

using VariantValues = std::vector<std::pair<Steinberg::Vst::ParamID, double>>;  // normalized

/// One stage removed: values written into both morph endpoints of the scenario's state, and the engine seams.
struct StageVariant {
    std::string name;
    VariantValues values;
    K::ProfundumEngineSeams seams{};
};

VariantValues joined(std::initializer_list<VariantValues> parts) {
    VariantValues out;
    for (const auto& p : parts) out.insert(out.end(), p.begin(), p.end());
    return out;
}
VariantValues charOff() { return {{P::kCharacterAmountId, plainNorm(P::kCharacterAmountId, 0.0)}}; }
VariantValues foldOff() { return {{P::kFoldAmountId, plainNorm(P::kFoldAmountId, 0.0)}}; }
VariantValues crushToTube() { return {{P::kCharacterId, 0.0}}; }  // list index 0: Tube, the same Amount
VariantValues motionOff() {
    return {{P::kMotionAmountId, plainNorm(P::kMotionAmountId, 0.0)},
            {P::kMorphModSourceId, 0.0},  // Off
            {P::kFieldMotionDepthId, plainNorm(P::kFieldMotionDepthId, 0.0)}};
}
VariantValues dynNeutral() {
    return {{P::kDynamicsTransientAttackId, plainNorm(P::kDynamicsTransientAttackId, 0.0)},
            {P::kDynamicsTransientSustainId, plainNorm(P::kDynamicsTransientSustainId, 0.0)}};
}
VariantValues fieldSolid() {
    return {{P::kFieldImageModeId, 0.0},  // SOLID
            {P::kFieldSpreadId, plainNorm(P::kFieldSpreadId, 0.0)},
            {P::kFieldMotionDepthId, plainNorm(P::kFieldMotionDepthId, 0.0)}};
}
VariantValues dropOff() { return {{P::kDropAmountId, plainNorm(P::kDropAmountId, 0.0)}}; }
VariantValues anchorOff() { return {{P::kAnchorLevelId, plainNorm(P::kAnchorLevelId, 0.0)}}; }
K::ProfundumEngineSeams linearCore() {  // the core's excitation mix 0 (profundum_voice.h, forceLinearCore)
    K::ProfundumEngineSeams s;
    s.forceLinearCore = true;
    return s;
}
K::ProfundumEngineSeams detachedAnchor() {
    K::ProfundumEngineSeams s;
    s.anchorDetached = true;
    return s;
}

/// The scenario's state with `values` in both morph endpoints, written by the real Processor (its getState, the one
/// writer): Edit Target A, the values, Edit Target B, the values again (an Edit Target step re-delivers equal values,
/// processor.cpp Processor::retargets), then the Edit Target the state had.
std::string variantState(const T::ProbeScenario& sc, const VariantValues& values) {
    const D::ParamInfo before = D::resolveParamInfo<P::Controller>(sc.stateChunk);
    const D::ParamFacts* target = D::findParam(before, P::kMorphEditTargetId);
    REQUIRE(target != nullptr);
    T::ProbeScenario e;
    e.named(sc.name + " (variant state)").lasting(0.25);
    e.stateChunk = sc.stateChunk;
    e.param(0.0, P::kMorphEditTargetId, 0.0);
    for (const auto& [id, v] : values) e.param(0.05, id, v);
    e.param(0.1, P::kMorphEditTargetId, 1.0);
    for (const auto& [id, v] : values) e.param(0.15, id, v);
    e.param(0.2, P::kMorphEditTargetId, target->initial);
    const D::MidiMap mm = D::midiMapFor({e}, D::resolveMidiMap<P::Controller>);
    const D::Timeline tl = D::buildTimeline(e, D::kRefRate, mm, before);
    Hooks hooks;
    hooks.plugin = "profundum";
    D::Instance<P::Controller, P::Processor> inst(hooks);
    REQUIRE(inst.loadState(e.stateChunk));
    REQUIRE(inst.configure(D::kRefRate, 512));
    const D::Render r = inst.play(tl, e, D::cutPlan(512));
    REQUIRE(r.processErrors == 0);
    std::string out = inst.saveState();
    REQUIRE_FALSE(out.empty());
    // The endpoint the restored Edit Target shows holds every value.
    const D::ParamInfo after = D::resolveParamInfo<P::Controller>(out);
    for (const auto& [id, v] : values) {
        const D::ParamFacts* p = D::findParam(after, id);
        INFO("variant value of parameter " << id);
        REQUIRE(p != nullptr);
        CHECK(std::fabs(p->initial - v) < 1e-4);
    }
    return out;
}

T::ProbeScenario withVariant(const T::ProbeScenario& sc, const StageVariant& v) {
    if (v.values.empty()) return sc;
    T::ProbeScenario out = sc;
    // The variant's values hold for the whole render: the scenario's own points on those IDs are dropped.
    std::erase_if(out.steps, [&v](const auto& s) {
        return std::any_of(v.values.begin(), v.values.end(), [&s](const auto& kv) { return kv.first == s.id; });
    });
    out.stateChunk = variantState(sc, v.values);
    return out;
}

std::string shown(const Judged& j) { return j.measured ? D::fmt(j.value, 4) + (j.bad() ? "!" : "") : j.detail; }

/// Every row of `rows` re-measured under each variant (the first: nothing removed). The first variant prints the
/// ATTRIBUTION / STALE line per row; every variant prints one VARIANT line per row: the row's metric at the processor
/// output, the first tap in signal order that breaks the bar, and the metric at every tap. Returns the ATTRIBUTION lines.
std::size_t attributeVariants(const std::string& group, const std::vector<FindingRow>& rows,
                              const std::vector<StageVariant>& variants) {
    REQUIRE_FALSE(variants.empty());
    std::vector<std::string> subjects;
    for (const auto& r : rows)
        if (std::find(subjects.begin(), subjects.end(), r.subject) == subjects.end()) subjects.push_back(r.subject);
    std::size_t lines = 0;
    for (const auto& subject : subjects) {
        std::vector<const FindingRow*> mine;
        std::vector<double> rates;
        for (const auto& r : rows) {
            if (r.subject != subject) continue;
            mine.push_back(&r);
            rates.push_back(r.rate);
        }
        std::sort(rates.begin(), rates.end());
        rates.erase(std::unique(rates.begin(), rates.end()), rates.end());
        const T::ProbeScenario sc = scenarioOf(subject);
        for (std::size_t vi = 0; vi < variants.size(); ++vi) {
            const StageVariant& v = variants[vi];
            const T::ProbeScenario vsc = withVariant(sc, v);
            const StageRun ref = renderStages(vsc, D::kRefRate, v.seams, true);
            std::map<double, StageRun> runs;
            for (double sr : rates) runs.emplace(sr, renderStages(vsc, sr, v.seams, true));
            if (vi == 0) {
                // The limiter's input (dc) and output (out) levels: its gain reduction at each rate.
                for (const StageRun* run : std::array<const StageRun*, 3>{&ref, &runs.begin()->second,
                                                                          &runs.rbegin()->second}) {
                    const D::Features& in = run->tap[kDc];
                    const D::Features& out = run->tap[kOut];
                    std::cout << "LEVELS " << group << " " << subject << " " << D::rateLabel(run->sampleRate)
                              << ": dc peak " << D::fmt(in.peakDb, 4) << " rms " << D::fmt(in.rmsDb, 4) << " | out peak "
                              << D::fmt(out.peakDb, 4) << " rms " << D::fmt(out.rmsDb, 4) << " | limiter rms "
                              << D::fmt(out.rmsDb - in.rmsDb, 4) << " dB\n";
                }
            }
            for (const FindingRow* row : mine) {
                const StageRun& run = runs.at(row->rate);
                const Judged atProc = judge(row->metric, run.tap[kProc], ref.tap[kProc]);
                const std::size_t first = firstBreaking(row->metric, run, ref);
                const std::string where = subject + " " + row->metric + " " + D::rateLabel(row->rate);
                if (vi == 0) {
                    std::cout << "ATTRIBUTION " << group << " " << where << ": ";
                    if (atProc.verdict == "ok")
                        std::cout << "STALE";
                    else
                        std::cout << (first < kTapCount ? std::string(kTapNames[first]) : "none breaks (" + atProc.verdict + ")");
                    std::cout << " (proc " << shown(atProc) << " " << atProc.detail << ", bar " << D::fmt(atProc.bar, 3)
                              << ")  # " << row->label << "\n";
                    ++lines;
                }
                std::cout << "VARIANT " << group << " " << v.name << " " << where << ": proc " << shown(atProc) << " ("
                          << atProc.detail << "), first " << (first < kTapCount ? kTapNames[first] : "none") << " |";
                for (std::size_t t = 0; t < kProc; ++t)
                    std::cout << " " << kTapNames[t] << "=" << shown(judge(row->metric, run.tap[t], ref.tap[t]));
                std::cout << "\n";
            }
            std::cout.flush();
        }
    }
    return lines;
}

/// Every tap of one probe rate render (renderStages' render, 512-sample blocks) as a mono signal ((L + R) / 2).
std::array<std::vector<float>, kTapCount> tapMonos(const T::ProbeScenario& sc, double sr,
                                                   const K::ProfundumEngineSeams& seams) {
    const D::MidiMap mm = D::midiMapFor({sc}, D::resolveMidiMap<P::Controller>);
    const D::ParamInfo info = D::resolveParamInfo<P::Controller>(sc.stateChunk);
    const D::Timeline tl = D::buildTimeline(sc, sr, mm, info);
    RateStageCapture cap(static_cast<std::size_t>(sc.duration * sr) + 8192);
    Hooks hooks;
    hooks.plugin = "profundum";
    hooks.prepareInstance = [&](P::Processor& p) {
        p.setEngineSeamsForTest(seams);
        p.setEngineObserverForTest(&cap);
    };
    const D::Render got = D::freshRender(hooks, sc, tl, sr, D::cutPlan(512));
    REQUIRE(got.processErrors == 0);
    REQUIRE(got.nonFinite == std::size_t{0});
    std::array<std::vector<float>, kTapCount> out;
    for (std::size_t t = 0; t < kTapCount; ++t) {
        const D::Render r = cap.tapRender(t, got);
        REQUIRE(r.channels.size() >= std::size_t{2});
        out[t].assign(r.length(), 0.0f);
        for (std::size_t i = 0; i < r.length(); ++i) out[t][i] = 0.5f * (r.channels[0][i] + r.channels[1][i]);
    }
    return out;
}

/// The energy of x over [t0, t0 + 0.5 s) (Hann) from 20 Hz to 16 kHz on the DFT grid of the window (2 Hz), split
/// into the harmonics of f0 (within 5 Hz of k f0) and the rest: the inharmonic share in dB (inharmonic - harmonic).
/// A harmonic source's aliases land between its harmonics (fs mod f0 != 0 at every rate for A1).
double inharmonicShareDb(const std::vector<float>& x, double sr, double f0, double t0) {
    constexpr double kWindow = 0.5;
    const auto n0 = static_cast<std::size_t>(std::llround(t0 * sr));
    const auto n = static_cast<std::size_t>(std::llround(kWindow * sr));
    REQUIRE(n0 + n <= x.size());
    std::vector<double> w(n);
    for (std::size_t i = 0; i < n; ++i)
        w[i] = static_cast<double>(x[n0 + i]) *
               (0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(n)));
    double harmonic = 0.0;
    double inharmonic = 0.0;
    for (double f = 20.0; f < 16000.0; f += 1.0 / kWindow) {
        const double c = 2.0 * std::cos(2.0 * std::numbers::pi * f / sr);
        double s1 = 0.0;
        double s2 = 0.0;
        for (const double v : w) {
            const double s = v + c * s1 - s2;
            s2 = s1;
            s1 = s;
        }
        const double p = s1 * s1 + s2 * s2 - c * s1 * s2;
        const double k = std::round(f / f0);
        if (k >= 1.0 && std::fabs(f - k * f0) <= 5.0)
            harmonic += p;
        else
            inharmonic += p;
    }
    REQUIRE(harmonic > 0.0);
    return 10.0 * std::log10(std::max(inharmonic, 1e-300) / harmonic);
}

double meanOver(const std::vector<float>& x, double sr, double t0, double t1) {
    const auto a = static_cast<std::size_t>(std::llround(t0 * sr));
    const auto b = std::min(x.size(), static_cast<std::size_t>(std::llround(t1 * sr)));
    REQUIRE(a < b);
    double s = 0.0;
    for (std::size_t i = a; i < b; ++i) s += static_cast<double>(x[i]);
    return s / static_cast<double>(b - a);
}

std::string dbOf(double v) { return D::fmt(20.0 * std::log10(std::max(std::fabs(v), 1e-12)), 4); }

/// The variants of the presets whose Character is Crush (Punch Anchor, Envelope Restart): the brief's drive / fold off,
/// each nonlinear stage alone, and the Crush algorithm swapped for Tube at the same Amount.
std::vector<StageVariant> crushVariants() {
    return {{.name = "none"},
            {.name = "fold-off", .values = foldOff()},
            {.name = "char-off", .values = charOff()},
            {.name = "crush-to-tube", .values = crushToTube()},
            {.name = "excitation-off", .seams = linearCore()},
            {.name = "motion-morph-off", .values = motionOff()},
            {.name = "excitation-alone", .values = joined({foldOff(), charOff()})},
            {.name = "excitation-alone-drive-min",  // Excitation Drive 0: -12 dB (profundum_core.h excitationDriveLaw)
             .values = joined({foldOff(), charOff(), {{P::kCoreExcitationDriveId, 0.0}}})},
            {.name = "fold-alone", .values = charOff(), .seams = linearCore()},
            {.name = "crush-alone", .values = foldOff(), .seams = linearCore()},
            {.name = "fold-char-excitation-off", .values = joined({foldOff(), charOff()}), .seams = linearCore()},
            {.name = "fold-char-excitation-off-shape-hollow",
             .values = joined({foldOff(), charOff(), {{P::kFoldShapeId, 0.5}}}),  // SHAPE 0.5: HOLLOW, linear
             .seams = linearCore()}};
}

/// The core and Character taps' inharmonic share (aliases between the harmonics of A1) at 44.1 / 48 / 96 / 192 kHz,
/// with the core's excitation on and off, over 0.3 - 0.8 s of the held note.
void printAliasShares(const std::string& group, const std::string& subject) {
    const T::ProbeScenario sc = scenarioOf(subject);
    for (const StageVariant& v : {StageVariant{.name = "none"}, StageVariant{.name = "excitation-off", .seams = linearCore()},
                                  StageVariant{.name = "excitation-alone", .values = joined({foldOff(), charOff()})}}) {
        const T::ProbeScenario vsc = withVariant(sc, v);
        for (double sr : {44100.0, 48000.0, 96000.0, 192000.0}) {
            const auto taps = tapMonos(vsc, sr, v.seams);
            std::cout << "ALIAS " << group << " " << v.name << " " << subject << " " << D::rateLabel(sr)
                      << ": inharmonic share core " << D::fmt(inharmonicShareDb(taps[kCore], sr, hz(kA1), 0.3), 4)
                      << " dB, char " << D::fmt(inharmonicShareDb(taps[kChar], sr, hz(kA1), 0.3), 4) << " dB, proc "
                      << D::fmt(inharmonicShareDb(taps[kProc], sr, hz(kA1), 0.3), 4) << " dB\n";
            std::cout.flush();
        }
    }
}

/// The mean (DC) of every tap over the second half of the scenario's last note, and the dc tap's mean over the first
/// 100 ms after it: the DC the output DC blocker turns into its tail.
void printDcLevels(const std::string& group, const std::vector<FindingRow>& rows) {
    std::vector<std::string> subjects;
    for (const auto& r : rows)
        if (std::find(subjects.begin(), subjects.end(), r.subject) == subjects.end()) subjects.push_back(r.subject);
    for (const auto& subject : subjects) {
        const T::ProbeScenario sc = scenarioOf(subject);
        REQUIRE_FALSE(sc.notes.empty());
        const double t0 = sc.notes.back().time + 0.5 * sc.notes.back().length;
        const double t1 = sc.notes.back().time + sc.notes.back().length;
        for (double sr : kRates) {
            const auto taps = tapMonos(sc, sr, {});
            std::cout << "DCLEVEL " << group << " " << subject << " " << D::rateLabel(sr) << ": mean dBFS over "
                      << D::fmt(t0, 3) << "-" << D::fmt(t1, 3) << " s:";
            for (std::size_t t = 0; t < kProc; ++t) std::cout << " " << kTapNames[t] << "=" << dbOf(meanOver(taps[t], sr, t0, t1));
            std::cout << " | dc after note-off " << dbOf(meanOver(taps[kDc], sr, t1, t1 + 0.1)) << "\n";
            // The field and dc taps from the note-off on: the largest |x| per 10 ms, in dB re the tap's peak.
            for (const std::size_t t : {kField, kDc}) {
                double peak = 0.0;
                for (const float x : taps[t]) peak = std::max(peak, std::fabs(static_cast<double>(x)));
                REQUIRE(peak > 0.0);
                std::cout << "TAILTRACE " << group << " " << subject << " " << D::rateLabel(sr) << " " << kTapNames[t] << ":";
                for (int k = 0; k < 25; ++k) {
                    const auto a = static_cast<std::size_t>(std::llround((t1 + 0.01 * k) * sr));
                    const auto b = std::min(taps[t].size(), static_cast<std::size_t>(std::llround((t1 + 0.01 * (k + 1)) * sr)));
                    double m = 0.0;
                    for (std::size_t i = a; i < b; ++i) m = std::max(m, std::fabs(static_cast<double>(taps[t][i])));
                    std::cout << " " << dbOf(m / peak);
                }
                // Where the sound stops: the last non-zero sample after the note-off and its value re the peak.
                std::size_t last = 0;
                for (auto i = static_cast<std::size_t>(std::llround(t1 * sr)); i < taps[t].size(); ++i)
                    if (taps[t][i] != 0.0f) last = i;
                std::cout << " | last non-zero at +" << D::fmt(1000.0 * (static_cast<double>(last) / sr - t1), 5)
                          << " ms, " << dbOf(static_cast<double>(taps[t][last]) / peak) << " dB\n";
            }
            std::cout.flush();
        }
    }
}

/// The variants of the envelope-time rows: the motion and morph modulators off (the brief), the transient shaper
/// neutral, and every nonlinear stage off (fold, Character, the core's excitation).
std::vector<StageVariant> envelopeVariants() {
    return {{.name = "none"},
            {.name = "motion-morph-off", .values = motionOff()},
            {.name = "dyn-neutral", .values = dynNeutral()},
            {.name = "ceiling-0dbtp", .values = {{P::kOutputCeilingId, 1.0}}},  // the limiter works less
            {.name = "fold-char-excitation-off", .values = joined({foldOff(), charOff()}), .seams = linearCore()}};
}

bool isEnvelopeMetric(const std::string& m) { return m == "attack_ms" || m == "decay_ms" || m == "release_ms"; }

// The envelope-time sub-groups: G3a the "dropped pitch" presets (fix-plan T9.31), G3b the window-dominated rest.
constexpr std::array<std::string_view, 5> kDroppedPitchPresets{"preset:Kicks/Rebound Kick", "preset:Kicks/Techno Kick",
                                                               "preset:Plucked/Slow Fall", "preset:Plucked/Rebound",
                                                               "preset:Kicks/Sub Boom"};
constexpr std::array<std::string_view, 4> kWindowPresetsFirst{"preset:Animated/Tidal Fold", "preset:Harmonic/Dark To Bright",
                                                              "preset:Driven/Poly Ignition", "preset:Harmonic/Wide Harmonics"};
// Not in this task's envelope groups: Pressure Front (the split-sum group, T9.30), Punch Anchor and Envelope Restart
// (their own cases, every row).
constexpr std::array<std::string_view, 3> kEnvelopeExcluded{"preset:Harmonic/Pressure Front", "preset:Plucked/Punch Anchor",
                                                            "preset:Harmonic/Envelope Restart"};

template <std::size_t N>
bool listed(const std::array<std::string_view, N>& list, std::string_view s) {
    return std::find(list.begin(), list.end(), s) != list.end();
}

void runEnvelopeGroup(const std::string& group, const std::function<bool(const std::string&)>& inGroup) {
    const std::vector<FindingRow> rows = rateRowsWhere([&](const FindingRow& r) {
        return r.subject.starts_with("preset:") && isEnvelopeMetric(r.metric) && !listed(kEnvelopeExcluded, r.subject) &&
               inGroup(r.subject);
    });
    CHECK(attributeVariants(group, rows, envelopeVariants()) == rows.size());
}

}  // namespace

// BR-230 (VERIFY-FIRST): the drop scenario's second note (E1 at 1.3 s) opens its gate at the same time after the event
// at every rate. Measured on the unchanged code (T5.43): the NoteOnCore record lands within the bar at every rate, so the
// onset row is not a late gate (BR-230 refuted); the bar is kept as a guard.
TEST_CASE("Profundum_DropSecondNoteGateTime", "[profundum][sample_rate][attribution]") {
    const T::ProbeScenario sc = scenarioOf("drop");
    double gate44 = 0.0;
    for (double sr : {44100.0, 96000.0, 176400.0, 192000.0}) {
        const StageRun run = renderStages(sc, sr, {}, false);
        const auto event = static_cast<std::uint64_t>(D::toSamples(kDropSecondNoteAt, sr));
        // The engine renders in chunks of at most 32 samples; a record carries its chunk's start.
        const std::uint64_t from = event >= 32 ? event - 32 : 0;
        const K::ProfundumCallRecord* noteOn = nullptr;
        for (const auto& c : run.calls)
            if (c.call == K::ProfundumCall::NoteOnCore && c.sample >= from) {
                noteOn = &c;
                break;
            }
        INFO("rate " << D::rateLabel(sr));
        REQUIRE(noteOn != nullptr);
        const auto msAfter = [&](std::uint64_t s) {
            return 1000.0 * (static_cast<double>(s) - static_cast<double>(event)) / sr;
        };
        const auto firstOf = [&](K::ProfundumCall call) -> std::string {
            for (const auto& c : run.calls)
                if (c.call == call && c.voice == noteOn->voice && c.sample >= from) return D::fmt(msAfter(c.sample), 4);
            return "none";
        };
        const double gate = msAfter(noteOn->sample);
        std::cout << "GATE drop " << D::rateLabel(sr) << ": NoteOnCore " << D::fmt(gate, 4) << " ms after the event (voice "
                  << int{noteOn->voice} << "), AmpEnv " << firstOf(K::ProfundumCall::AmpEnv) << " ms, DropSetters "
                  << firstOf(K::ProfundumCall::DropSetters) << " ms\n";
        std::cout.flush();
        if (sr == D::kRefRate) gate44 = gate;
        CHECK(std::fabs(gate - gate44) <= kOnsetBarMs);
    }
}

// The per-stage table for the subjects the brief names (Pressure Front, Punch Anchor, Envelope Restart, Gravity Well,
// Slow Swell, default, drop) at 96 and 192 kHz (and 176.4 kHz for drop) plus every rate a remaining row names.
TEST_CASE("Profundum_RateStageAttribution", "[profundum][sample_rate][attribution]") {
    const std::vector<std::string> subjects{"preset:Harmonic/Pressure Front", "preset:Plucked/Punch Anchor",
                                            "preset:Harmonic/Envelope Restart", "preset:Resonant/Gravity Well",
                                            "preset:Resonant/Slow Swell", "default", "drop"};
    std::map<std::string, std::vector<double>> extra;
    for (const auto& s : subjects) extra[s] = {96000.0, 192000.0};
    extra["drop"].push_back(176400.0);
    attribute(subjects, extra, false);
}

// Every other remaining row of the three findings (the BR-228 presets), attributed the same way; [long]: one render per
// preset and rate.
TEST_CASE("Profundum_RateStageAttribution_AllRows", "[profundum][sample_rate][attribution][long]") {
    const std::vector<std::string> covered{"preset:Harmonic/Pressure Front", "preset:Plucked/Punch Anchor",
                                           "preset:Harmonic/Envelope Restart", "preset:Resonant/Gravity Well",
                                           "preset:Resonant/Slow Swell", "default", "drop"};
    std::vector<std::string> subjects;
    for (const auto& r : findingRows())
        if (std::find(covered.begin(), covered.end(), r.subject) == covered.end() &&
            std::find(subjects.begin(), subjects.end(), r.subject) == subjects.end())
            subjects.push_back(r.subject);
    attribute(subjects, {}, true);
}

// ---- T9.31 (RULE-1210-OPEN-PROFUNDUM-RATE-ATTRIBUTION): the sub-groups with stages removed ----
// Each case re-measures every listed rate row of its sub-group (any label) with nothing removed and under each
// stage-removal variant (StageVariant: values written into both morph endpoints by the Processor, plus engine seams),
// and prints ATTRIBUTION / STALE and VARIANT lines. They assert B4 (renderStages) and that every row in scope produced
// its ATTRIBUTION line; the printed lines are the record. [long]: one render per subject, rate and variant.

TEST_CASE("Profundum_RateStageRemoval_EnvelopeRestart", "[profundum][sample_rate][attribution][long]") {
    const auto rows = rateRowsWhere([](const FindingRow& r) { return r.subject == "preset:Harmonic/Envelope Restart"; });
    CHECK(attributeVariants("envelope-restart", rows, crushVariants()) == rows.size());
    printAliasShares("envelope-restart", "preset:Harmonic/Envelope Restart");
}

TEST_CASE("Profundum_RateStageRemoval_PunchAnchor", "[profundum][sample_rate][attribution][long]") {
    const auto rows = rateRowsWhere([](const FindingRow& r) { return r.subject == "preset:Plucked/Punch Anchor"; });
    CHECK(attributeVariants("punch-anchor", rows, crushVariants()) == rows.size());
    printAliasShares("punch-anchor", "preset:Plucked/Punch Anchor");
}

TEST_CASE("Profundum_RateStageRemoval_EnvelopeDroppedPitch", "[profundum][sample_rate][attribution][long]") {
    runEnvelopeGroup("envelope-dropped-pitch", [](const std::string& s) { return listed(kDroppedPitchPresets, s); });
}

TEST_CASE("Profundum_RateStageRemoval_EnvelopeWindowFirst", "[profundum][sample_rate][attribution][long]") {
    runEnvelopeGroup("envelope-window", [](const std::string& s) { return listed(kWindowPresetsFirst, s); });
}

TEST_CASE("Profundum_RateStageRemoval_EnvelopeWindowRest", "[profundum][sample_rate][attribution][long]") {
    runEnvelopeGroup("envelope-window", [](const std::string& s) {
        return !listed(kDroppedPitchPresets, s) && !listed(kWindowPresetsFirst, s);
    });
}

// The 44.1 kHz tail outlier: the dynamics, the stereo field, the Anchor and the nonlinear stages removed in turn.
TEST_CASE("Profundum_RateStageRemoval_Tail", "[profundum][sample_rate][attribution][long]") {
    const auto rows = rateRowsWhere([](const FindingRow& r) { return r.metric == "tail_minus60_ms"; });
    const std::vector<StageVariant> variants{
        {.name = "none"},
        {.name = "dyn-neutral", .values = dynNeutral()},
        {.name = "field-solid", .values = fieldSolid()},
        {.name = "anchor-detached", .seams = detachedAnchor()},
        {.name = "fold-char-excitation-off", .values = joined({foldOff(), charOff()}), .seams = linearCore()}};
    CHECK(attributeVariants("tail", rows, variants) == rows.size());
    printDcLevels("tail", rows);
}

// The drop scenario: the drop, the Character and fold, the core's excitation removed in turn, and the bank alone.
TEST_CASE("Profundum_RateStageRemoval_Drop", "[profundum][sample_rate][attribution][long]") {
    const auto rows = rateRowsWhere([](const FindingRow& r) { return r.subject == "drop"; });
    K::ProfundumEngineSeams alone = linearCore();
    alone.anchorDetached = true;
    const std::vector<StageVariant> variants{
        {.name = "none"},
        {.name = "drop-off", .values = dropOff()},
        {.name = "lock-bypassed", .values = {{P::kAnchorModeId, listNorm(P::kAnchorModeId, 1)}}},  // Follow
        {.name = "drop-on-anchor-off", .values = anchorOff(), .seams = detachedAnchor()},
        {.name = "fold-char-off", .values = joined({foldOff(), charOff()})},
        {.name = "excitation-off", .seams = linearCore()},
        {.name = "bank-alone", .values = joined({foldOff(), charOff(), anchorOff()}), .seams = alone}};
    CHECK(attributeVariants("drop", rows, variants) == rows.size());
}
