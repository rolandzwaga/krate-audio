#pragma once

// ==============================================================================
// StrikeNormTable -- per-pad strike-normalisation gains (T1.6)
// ==============================================================================
// DrumVoice normalises a modal body (and the optional shell bank) to its
// -6 dBFS strike budget by rendering a canonical strike through the configured
// bank and measuring the peak (drum_voice.h, measuredStrikeOutputGain). That
// render is 30-100 ms of audio; doing it inside DrumVoice::noteOn on the audio
// thread cost up to 1.4-3.5 ms per hit, and the per-voice cache missed almost
// every time because slots rotate across pads (MB-003 / MB-036).
//
// This table holds the gains per PAD instead, keyed on the pad's whole
// PadConfig plus the sample rate, measured on a dedicated probe DrumVoice with
// a fixed voice id. A gain is therefore a pure function of (PadConfig, rate):
// it does not depend on the slot or on what played before.
//
// An FMImpulse pad's body gain depends on the note's velocity (T1.18, MB-260:
// its velocity moves the excitation spectrum), so such a pad holds one body
// gain per MIDI velocity step 1..127, all measured wherever the pad is
// measured; every other pad holds one gain measured at velocity 1.0. Inline,
// an FMImpulse pad measures only the velocity step the note-on needs.
//
// Each entry also carries the probe's tension reference (T4.14,
// StrikeNormGains::refEnergy) and the tone shaper's resonance make-up (T3.4,
// StrikeNormGains::resonance), per velocity step for an FMImpulse pad (the
// make-up measured on a coarse velocity grid and interpolated between, except
// for a step measured inline, which measures its own).
//
// An Impulse or Mallet pad's entry also carries its strike-level curve
// (T4.13, StrikeNormGains::levelCurve: the body's measured level on a grid of
// kStrikeLevelSteps velocities, which sets the level of the noise layer and of
// the click's direct path), measured
// with the gains. Inline, only the grid points the note-on's velocity needs
// are measured, once per config change, as for an FMImpulse velocity step.
//
// Fix plan T4.39: at a rate other than 48 kHz the level factor (T4.25) and the
// strike-level curve (T4.13), both ratios of two probes of the same body, are
// measured on a second probe voice prepared at 48 kHz
// (DrumVoice::kLevelReferenceRate) and handed to the host-rate probe
// (DrumVoice::setReferenceRateLevels), and so is the per-configuration gain of
// a modal body (its peak normalisation; FMImpulse keeps its own), which the
// host-rate probe plays at the bank's rate law (x 48 kHz / fs), and the String
// waveguide's whole gain, played unchanged (its level per unit strike does not
// scale with the rate). The host-rate probe still measures the tension reference, the shell
// gain and the resonance make-up. A pad then plays the levels it plays at
// 48 kHz at every rate; at 48 kHz nothing changes.
//
// When a gain is measured (at most once per pad per config change):
//   - prepare() (setup thread): every pad whose config or rate changed;
//   - the worker thread (startWorker(), started by Processor::setActive(true)):
//     every pad edited while processing runs;
//   - inline on the audio thread, only for a note-on that reaches an edited
//     pad before the worker has delivered (gainsForNoteOn).
//
// Threads: the audio thread owns the per-pad plain members and is the single
// producer of the request ring; the worker (or a test calling drainOnce()) is
// the single consumer and writes the result atomics. Each atomic has exactly
// one writer thread. No locks, no allocation after construction.
// ==============================================================================

#include "../dsp/drum_voice.h"
#include "../dsp/pad_config.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <thread>

namespace Membrum {

class StrikeNormTable
{
public:
    static constexpr std::uint32_t kProbeVoiceId = 0u;
    static constexpr std::uint32_t kRingSize     = 64u;
    /// Velocity-table size of a velocity-following (FMImpulse) pad: index =
    /// DrumVoice::strikeNormVelocityStep (1..127); index 0 is unused.
    static constexpr int kVelocitySteps = 128;
    using VelocityTable = std::array<float, kVelocitySteps>;

    /// T3.4 (MB-262, fourth ruling 2026-11-26, Q3): where an FMImpulse pad is
    /// measured in full (prepare(), the worker), its tone shaper resonance
    /// make-up is measured only on the velocity steps 1, 1 + spacing, ..., 127
    /// and interpolated between them (resonanceBetweenGridSteps), as T4.13's
    /// strike-level curve is: a resonance pass at every step cost +18.5 % kit
    /// prepare time. Chosen by measurement (48 kHz, Experimental FX 40 / 52 /
    /// 55 / 58 / 62, every velocity step x 4 hits in a VoicePool against the
    /// same pool at resonance 0): spacing 6 is the coarsest grid whose per-hit
    /// resonance error (median, 95th percentile, worst per pad, share within
    /// 0.5 dB) is nowhere worse than a make-up measured at every step.
    static constexpr int kResonanceGridSpacing = 6;
    static_assert((kVelocitySteps - 2) % kResonanceGridSpacing == 0,
                  "the resonance grid must end on velocity step 127");
    [[nodiscard]] static constexpr bool isResonanceGridStep(int k) noexcept
    {
        return (k - 1) % kResonanceGridSpacing == 0;
    }
    /// The make-up at velocity step `k` from the grid steps around it, `lo`
    /// at step 1 + ((k - 1) / spacing) * spacing and `hi` one spacing above
    /// (both > 0): linear in dB between them; `lo` on a grid step.
    [[nodiscard]] static float resonanceBetweenGridSteps(float lo, float hi, int k) noexcept;

    /// T4.39: a configuration's measurement at DrumVoice::kLevelReferenceRate
    /// (gains and make-up 0 for FMImpulse, whose gains are per velocity step:
    /// the host-rate probe keeps its own gains and takes each resonance grid
    /// step's 48 kHz make-up, measured per step; the String hands on its whole
    /// gain only, as configGain).
    using ReferenceLevels = RateReferenceLevels;

    StrikeNormTable();
    ~StrikeNormTable();

    StrikeNormTable(const StrikeNormTable&)            = delete;
    StrikeNormTable& operator=(const StrikeNormTable&) = delete;
    StrikeNormTable(StrikeNormTable&&)                 = delete;
    StrikeNormTable& operator=(StrikeNormTable&&)      = delete;

    /// Measure one config on `probe` (prepared at the target rate): a clean
    /// probe, the config, one note at `velocity`, the gains that note applied.
    /// Only an FMImpulse config's gain depends on the velocity (T1.18).
    /// `levelSteps` (DrumVoice::strikeLevelStepMask bits) are the points of
    /// an Impulse / Mallet config's strike-level curve measured too (T4.13).
    /// `resonance` false skips the tone shaper's resonance make-up (T3.4): it
    /// then reads 0 where it would be measured, 1 where there is none.
    /// `reference` (T4.39), when given, replaces the level factor and the
    /// strike-level points the probe would measure (measureReferenceLevels).
    /// Leaves the probe silent. Allocation-free; one compiled copy serves
    /// every thread.
    static StrikeNormGains measure(DrumVoice& probe, const PadConfig& cfg,
                                   float velocity = 1.0f,
                                   std::uint32_t levelSteps = 0u,
                                   bool resonance = true,
                                   const ReferenceLevels* reference = nullptr) noexcept;

    /// T4.39: the level factor, the strike-level points `levelSteps` and (for
    /// a modal body struck by any exciter but FMImpulse) the body and shell
    /// gains and the resonance make-up of `cfg`, measured on `refProbe`
    /// (prepared at DrumVoice::kLevelReferenceRate) with a velocity-1 probe
    /// note. Leaves the probe silent; allocation-free.
    static ReferenceLevels measureReferenceLevels(DrumVoice& refProbe, const PadConfig& cfg,
                                                  std::uint32_t levelSteps) noexcept;

    /// Setup thread (processing stopped): stops the worker, prepares the probe
    /// voices and measures every pad that is new, edited, or all of them when
    /// the rate changed.
    void prepare(double sampleRate, const std::array<PadConfig, kNumPads>& pads);

    /// Audio thread, once per block: notice edited pads, queue them for the
    /// worker, adopt the worker's results.
    void syncAll(const std::array<PadConfig, kNumPads>& pads) noexcept;

    /// Audio thread, at note-on: the pad's gains for `cfg` at `velocity`,
    /// measured inline only when no current measurement exists yet (for an
    /// FMImpulse pad: for this velocity step).
    [[nodiscard]] StrikeNormGains gainsForNoteOn(int pad, const PadConfig& cfg,
                                                 float velocity = 1.0f) noexcept;

    /// Consumer (worker thread, or a test with setManualConsumer(true)):
    /// measure every queued request that is still current. Returns whether a
    /// request was popped.
    bool drainOnce() noexcept;

    /// Setup / host thread; both idempotent. The destructor stops the worker.
    void startWorker();
    void stopWorker() noexcept;

    /// Test hook: queue requests without a worker thread (call drainOnce()
    /// yourself). Only while the worker is stopped.
    void setManualConsumer(bool on) noexcept;

    /// True once prepare() has measured the table.
    [[nodiscard]] bool isPrepared() const noexcept { return keyRate_ > 0.0; }

    [[nodiscard]] std::uint32_t inlineMeasureCount() const noexcept { return inlineMeasureCount_; }
    [[nodiscard]] std::uint32_t workerMeasureCount() const noexcept
    {
        return workerMeasureCount_.load(std::memory_order_relaxed);
    }

private:
    struct Request
    {
        int           pad    = 0;
        std::uint32_t ticket = 0;
        PadConfig     cfg{};
    };

    void syncPad(int p, const PadConfig& cfg) noexcept;
    [[nodiscard]] bool pushRequest(int p) noexcept;
    // Every gain of one config: `gains` at velocity 1.0 and, for an FMImpulse
    // config, `velTable` (body gain), `velRefTable` (tension reference,
    // T4.14), `velResTable` (resonance make-up, T3.4: measured on its
    // grid, interpolated between) and `velShellTable` (shell gain) at every velocity step. Stops early and returns false
    // once `stillCurrent()` reports the request superseded.
    // T4.39: `refProbe` (null at 48 kHz) measures the 48 kHz levels first.
    template <typename StillCurrent>
    static bool measureAll(DrumVoice& probe, DrumVoice* refProbe, const PadConfig& cfg,
                           StrikeNormGains& gains,
                           VelocityTable& velTable, VelocityTable& velRefTable,
                           VelocityTable& velResTable, VelocityTable& velShellTable,
                           const StillCurrent& stillCurrent) noexcept;

    // Allocated in the constructor (host thread).
    std::unique_ptr<DrumVoice>                    inlineProbe_;
    std::unique_ptr<DrumVoice>                    workerProbe_;
    // T4.39: the 48 kHz twins of the two probes, used at any other rate
    // (referenceRateProbes_).
    std::unique_ptr<DrumVoice>                    inlineRefProbe_;
    std::unique_ptr<DrumVoice>                    workerRefProbe_;
    bool                                          referenceRateProbes_ = false;
    std::unique_ptr<std::array<Request, kRingSize>> ring_;
    std::atomic<std::uint32_t>                    head_{0};  // consumer position
    std::atomic<std::uint32_t>                    tail_{0};  // producer position

    // Audio thread only.
    std::array<PadConfig, kNumPads>       keyCfg_{};
    std::array<std::uint32_t, kNumPads>   ticket_{};
    std::array<StrikeNormGains, kNumPads> gains_{};
    std::array<bool, kNumPads>            valid_{};
    std::array<bool, kNumPads>            retry_{};
    // T4.13: which strike-level curve points of gains_ are current (bit k =
    // levelCurve[k]); all of them once a full measurement is adopted.
    std::array<std::uint32_t, kNumPads>   levelSteps_{};
    // FMImpulse pads (T1.18): body gain, tension reference (T4.14),
    // resonance make-up (T3.4) and shell gain per velocity step, and which
    // steps hold a current measurement (all of them once valid_ is set). The
    // shell gain follows the step too: a per-pad shell played the gain of
    // whichever step was measured last (macOS CI, 0.0138 vs 0.0332).
    std::array<VelocityTable, kNumPads>                     velBody_{};
    std::array<VelocityTable, kNumPads>                     velRef_{};
    std::array<VelocityTable, kNumPads>                     velRes_{};
    std::array<VelocityTable, kNumPads>                     velShell_{};
    std::array<std::array<bool, kVelocitySteps>, kNumPads>  velValid_{};
    double                                keyRate_            = 0.0;
    std::uint32_t                         inlineMeasureCount_ = 0;

    // Audio thread writes, consumer reads.
    std::array<std::atomic<std::uint32_t>, kNumPads> latestTicket_{};
    // Consumer writes, audio thread reads.
    std::array<std::atomic<std::uint32_t>, kNumPads> resultTicket_{};
    std::array<std::atomic<float>, kNumPads>         resultBody_{};
    std::array<std::atomic<float>, kNumPads>         resultShell_{};
    std::array<std::atomic<float>, kNumPads>         resultRef_{};
    std::array<std::atomic<float>, kNumPads>         resultRes_{};
    std::array<std::array<std::atomic<float>, kStrikeLevelSteps>, kNumPads> resultLevel_{};
    std::array<std::array<std::atomic<float>, kVelocitySteps>, kNumPads> resultVelBody_{};
    std::array<std::array<std::atomic<float>, kVelocitySteps>, kNumPads> resultVelRef_{};
    std::array<std::array<std::atomic<float>, kVelocitySteps>, kNumPads> resultVelRes_{};
    std::array<std::array<std::atomic<float>, kVelocitySteps>, kNumPads> resultVelShell_{};
    std::atomic<std::uint32_t>                       workerMeasureCount_{0};

    // Worker lifecycle (setup / host thread).
    std::atomic<bool> consumerAttached_{false};
    std::atomic<bool> running_{false};
    std::thread       worker_;
};

} // namespace Membrum
