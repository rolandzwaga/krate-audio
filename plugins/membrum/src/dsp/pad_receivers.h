#pragma once

// ==============================================================================
// PadReceiverBank -- cross-pad sympathetic coupling as a receiver model
// (fix plan T4.1: MB-004, MB-167, MB-168, MB-232, MB-233, MB-258)
// ==============================================================================
// In a drum kit every drum is a receiver whether or not it was struck: the
// sound field of the struck drum drives an idle drum's heads, and the idle
// drum answers at its OWN modes, strongest where the source spectrum
// coincides with them, and decays with its OWN damping (Fletcher & Rossing,
// The Physics of Musical Instruments, 2nd ed., 1998, §18.10; Rossing,
// "Acoustics of Drums", Physics Today 45(3), 1992: coupling through the
// enclosed air and the shell). A snare answers with wire buzz once its snare
// head passes a critical amplitude (F&R §18.13; Bilbao, Torin &
// Chatziioannou, "Numerical Modeling of Collisions in Musical Instruments",
// Acta Acustica 2012: the wires are launched by contact with the
// pressure-driven lower membrane).
//
// So every enabled pad that couples (Coupling Amount > 0) and that the
// category matrix routes to (a non-zero column of CouplingMatrix) owns
// kReceiverModes resonators at its first resting modes
// (DrumVoice::restModesForCoupling), each decaying at the pad's own per-mode
// rate. Receiver j is driven by
//     drive_j = globalGain x sum over sounding pads i of gain[i][j] x src_i
// with src_i the pre-pan voice output of pad i (VoicePool::sourceBuffers),
// gain[i][j] the CouplingMatrix entry (Snare Buzz on Kick -> Snare, Tom
// Resonance on Tom -> Tom, each scaled by both pads' Coupling Amount) and
// globalGain the Global Coupling knob. A Snare receiver also drives a band of
// wire noise through a critical-amplitude law.
//
// Real-time contract: prepare() allocates (setup thread); every other call is
// allocation-free and lock-free. configurePad() runs on the audio thread at a
// block boundary, never per sample.
// ==============================================================================

#include "drum_voice.h"
#include "level_calibration.h"
#include "noise_layer.h"
#include "pad_category.h"
#include "pad_config.h"
#include "pad_config_apply.h"

#include <krate/dsp/core/random.h>
#include <krate/dsp/primitives/one_pole.h>
#include <krate/dsp/primitives/smoother.h>
#include <krate/dsp/primitives/svf.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>

namespace Membrum {

class PadReceiverBank
{
public:
    /// Resonators per receiving pad: the pad's first resting modes.
    static constexpr int kReceiverModes = 4;
    static constexpr int kPads = kNumPads;  // 32

    /// Highest receiver mode, as a fraction of the sample rate.
    static constexpr float kMaxModeFraction = 0.45f;

    /// Receiver drive, in dB on top of the Global Coupling map (design
    /// value). No published level for sympathetic response in a kit was
    /// found (audit report, MB-232), so the drive is set by the level bars
    /// the coupling return has to meet. Without it (Global Coupling's -46 ..
    /// -26 dB times the matrix's 0.05, into unity-peak resonators) the
    /// audit's coupling-only measure (probe coupling:kick-added-energy:
    /// default kit, kick at velocity 1, coupling, buzz and tom at 1) reads
    /// about -73 dB re dry, under its -60.98 dB floor, and the kit-switch
    /// fade case (test_kit_switch_click.cpp) sees a coupling return of 1.9e-5
    /// against the 1e-3 it needs. At +38 dB that measure reads -35.3 dB (bar:
    /// -60.98 .. -20 dB), SC-002's cap (coupling return 40 dB under the kick
    /// peak) holds with 5.2 dB to spare, and the kit-switch case's coupling
    /// return is 1.8e-3.
    static constexpr float kDriveGainDb = 38.0f;

    /// Wire engagement (F&R §18.13): the snares sound only once the snare
    /// head's motion passes a critical amplitude; F&R give no value for this
    /// model, so both constants are design values. Wire amplitude =
    /// kWireGain x max(0, e - kWireCriticalAmplitude), with e the envelope of
    /// the receiver's tonal answer: past the critical amplitude the wire
    /// noise follows the head's own amplitude (gain 1). Measured in
    /// test_coupling_receivers.cpp (Global Coupling, Snare Buzz and every
    /// Coupling Amount at 1): a kick at velocity 1 raises the 4-8 kHz band by
    /// 61.5 dB (bar: at least 20 dB); a kick at velocity 0.05 raises it by
    /// 0.003 dB (bar: under 3 dB), the wires stay silent.
    static constexpr float kWireCriticalAmplitude = 1.0e-4f;
    static constexpr float kWireGain = 1.0f;
    /// Wire-noise band: the snare's own noise-layer cutoff
    /// (NoiseLayer::cutoffHzFromNorm), at this design Q.
    static constexpr float kWireBandQ = 0.7f;
    /// T9.23: above 48 kHz, the wire band's stand-in for the 48 kHz
    /// reference's band edge (see prepare()).
    static constexpr float kWireReferenceBandHz = 18700.0f;
    /// Envelope follower of the receiver's tonal answer (design values).
    static constexpr float kWireAttackSec = 0.001f;
    static constexpr float kWireReleaseSec = 0.020f;

    /// Global Coupling smoothing (the time SympatheticResonance used).
    static constexpr float kGlobalSmoothMs = 5.0f;

    /// Below this, a receiver with no drive is idle and its state is zeroed.
    static constexpr float kIdleFloor = 1.0e-9f;

    PadReceiverBank() : probe_(std::make_unique<DrumVoice>()) {}

    PadReceiverBank(const PadReceiverBank&)            = delete;
    PadReceiverBank& operator=(const PadReceiverBank&) = delete;
    PadReceiverBank(PadReceiverBank&&)                 = delete;
    PadReceiverBank& operator=(PadReceiverBank&&)      = delete;
    ~PadReceiverBank()                                 = default;

    /// Setup thread: sizes the block scratch, prepares the probe voice and
    /// the wire filters, and disables every receiver.
    void prepare(double sampleRate, int maxBlockSize)
    {
        sampleRate_   = sampleRate;
        maxBlock_     = std::max(maxBlockSize, 1);
        globalBuf_    = std::make_unique<float[]>(static_cast<std::size_t>(maxBlock_));
        driveBuf_     = std::make_unique<float[]>(static_cast<std::size_t>(maxBlock_));
        recvBuf_      = std::make_unique<float[]>(static_cast<std::size_t>(maxBlock_));
        probe_->prepare(sampleRate, kProbeVoiceId);
        smoother_.configure(kGlobalSmoothMs, static_cast<float>(sampleRate));
        smoother_.snapTo(0.0f);
        globalTarget_ = 0.0f;
        const float fs = static_cast<float>(sampleRate);
        wireAttack_  = std::exp(-1.0f / (kWireAttackSec * fs));
        wireRelease_ = std::exp(-1.0f / (kWireReleaseSec * fs));
        for (int p = 0; p < kPads; ++p)
        {
            auto& r = recv_[static_cast<std::size_t>(p)];
            r = Receiver{};
            r.wireFilter.prepare(sampleRate);
            r.wireFilter.setMode(Krate::DSP::SVFMode::Bandpass);
            r.wireFilter.setResonance(kWireBandQ);
            r.noiseSeed = static_cast<std::uint32_t>(p) + 1u;
        }
        // Block-rate T5.35 (BR-086): white noise through a band fixed in Hz
        // keeps a share of its power that falls as 1 / fs; the wire level is
        // brought to Membrum's 48 kHz level reference (ruling R12).
        // T9.23 (RULE-1210-OPEN-MEMBRUM-COUPLING-WIRE-BAND): matching the
        // band's TOTAL power to 48 kHz (T5.35's curve) moved 1.1 to 1.6 dB
        // (2-4 kHz, 88.2 to 192 kHz, measured in test_coupling_receivers.cpp)
        // of it out of the wire band into the band's upper skirt
        // above 24 kHz, which the 48 kHz reference does not have (its
        // bilinear band-pass falls to zero at 24 kHz). So the noise keeps the
        // 48 kHz power per Hz (amplitude sqrt(fs / 48 kHz)), and above 48 kHz
        // a one-pole low-pass stands in for the reference's warp: 18.7 kHz
        // matches its quadratic loss, (x / tan x)^2 = 1 - (2/3) x^2 with
        // x = pi f / 48 kHz, so 1 / (1 + (f / fl)^2) needs fl = 48 kHz /
        // (pi sqrt(2/3)).
        wireRateGain_ = sampleRate == kLevelCalibrationSampleRate
            ? 1.0f
            : static_cast<float>(std::sqrt(sampleRate / kLevelCalibrationSampleRate));
        wireReferenceBand_ = sampleRate > kLevelCalibrationSampleRate;
        for (auto& r : recv_)
        {
            r.wireLowpass.prepare(sampleRate);
            r.wireLowpass.setCutoff(kWireReferenceBandHz);
        }
        clock_ = 0u;
        prepared_ = true;
    }

    [[nodiscard]] bool isPrepared() const noexcept { return prepared_; }

    /// Clears every resonator, envelope and wire filter, and applies the
    /// current Global Coupling target at once. Configuration is kept.
    void reset() noexcept
    {
        for (auto& r : recv_)
            clearState(r);
        smoother_.snapTo(globalTarget_);
        clock_ = 0u;
    }

    /// Global Coupling: 0 bypasses; (0, 1] maps to -46 .. -26 dB, the map
    /// SympatheticResonance::setAmount used (written out here since Membrum
    /// no longer uses that engine), plus the receiver drive kDriveGainDb.
    /// Smoothed over kGlobalSmoothMs.
    void setGlobalAmount(float amount) noexcept
    {
        const float a = std::clamp(amount, 0.0f, 1.0f);
        globalTarget_ = a <= 0.0f
            ? 0.0f
            : std::pow(10.0f, (kDriveGainDb - 46.0f + 20.0f * a) / 20.0f);
        smoother_.setTarget(globalTarget_);
    }

    /// Bypassed: Global Coupling is 0 and its smoother has reached 0.
    [[nodiscard]] bool isBypassed() const noexcept
    {
        return globalTarget_ == 0.0f && smoother_.getCurrentValue() == 0.0f;
    }

    /// Makes pad `pad` a receiver at the resting modes of `cfg` (the pad's
    /// config with its macro offsets applied). A Snare-category receiver
    /// also gets its wire band. `panL` / `panR`: the pad's pan gains.
    void configurePad(int pad, const PadConfig& cfg, PadCategory category,
                      float panL, float panR) noexcept
    {
        if (!prepared_ || pad < 0 || pad >= kPads)
            return;
        auto& r = recv_[static_cast<std::size_t>(pad)];
        applyPadConfigToVoice(*probe_, cfg);
        std::array<float, kReceiverModes> f{};
        std::array<float, kReceiverModes> rad{};
        const float maxHz = kMaxModeFraction * static_cast<float>(sampleRate_);
        const int n = probe_->restModesForCoupling(f.data(), rad.data(), kReceiverModes, maxHz);
        const float fs = static_cast<float>(sampleRate_);
        for (int k = 0; k < kReceiverModes; ++k)
        {
            auto& m = r.modes[static_cast<std::size_t>(k)];
            if (k < n)
            {
                // Constant-peak-gain resonator (J. O. Smith III, Introduction
                // to Digital Filters, "Constant Peak-Gain Resonator"; Smith &
                // Angell, "A Constant-Gain Digital Resonator Tuned by a Single
                // Coefficient", Computer Music Journal 6(4), 1982):
                //   H(z) = (1 - R^2) / 2 x (1 - z^-2) / (1 - 2R cos(w) z^-1 + R^2 z^-2)
                // unity gain at resonance; R is the mode's own per-sample
                // amplitude decay (the bank's exp(-rate / fs)), so the
                // receiver rings with the pad's own T60 (F&R §18.10).
                const float R = std::clamp(rad[static_cast<std::size_t>(k)], 0.0f, 0.999999f);
                const float w = 2.0f * std::numbers::pi_v<float>
                              * f[static_cast<std::size_t>(k)] / fs;
                m.freqHz = f[static_cast<std::size_t>(k)];
                m.b0 = 0.5f * (1.0f - R * R);
                m.a1 = 2.0f * R * std::cos(w);
                m.a2 = R * R;
            }
            else
            {
                m = Mode{};
            }
        }
        r.numModes = n;
        r.panL = panL;
        r.panR = panR;
        const bool snare = category == PadCategory::Snare;
        if (snare && !r.wires)
            r.wireFilter.reset();
        r.wires = snare;
        if (snare)
            r.wireFilter.setCutoff(NoiseLayer::cutoffHzFromNorm(cfg.noiseLayerCutoff));
        r.enabled = n > 0;
        if (!r.enabled)
            clearState(r);
    }

    /// Pad `pad` stops receiving; its state is cleared.
    void disablePad(int pad) noexcept
    {
        if (pad < 0 || pad >= kPads)
            return;
        auto& r = recv_[static_cast<std::size_t>(pad)];
        r.enabled = false;
        r.numModes = 0;
        clearState(r);
    }

    /// Renders every receiver over `n` samples and ADDS the result to
    /// `outL` / `outR` (each receiver at its own pan). `srcByPad[i]` is pad
    /// i's pre-pan voice output for this block, valid where bit i of
    /// `activeSrcMask` is set; `gain` is CouplingMatrix::effectiveGainArray().
    /// A receiver with no drive whose state has decayed below kIdleFloor is
    /// skipped and zeroed, so no notes means no work and exact zeros.
    void process(const float* const* srcByPad, std::uint32_t activeSrcMask,
                 const float (&gain)[kPads][kPads], float* outL, float* outR,
                 int n) noexcept
    {
        if (!prepared_ || n <= 0)
            return;
        n = std::min(n, maxBlock_);
        float* g = globalBuf_.get();
        for (int s = 0; s < n; ++s)
            g[s] = smoother_.process();

        for (int j = 0; j < kPads; ++j)
        {
            auto& r = recv_[static_cast<std::size_t>(j)];
            if (!r.enabled)
                continue;

            // Drive: sum over the sounding sources routed to j.
            float* drive = driveBuf_.get();
            bool driven = false;
            if (activeSrcMask != 0u)
            {
                for (int i = 0; i < kPads; ++i)
                {
                    if ((activeSrcMask & (1u << static_cast<unsigned>(i))) == 0u)
                        continue;
                    const float gij = gain[i][j];
                    if (gij <= 0.0f)
                        continue;
                    const float* src = srcByPad[i];
                    if (!driven)
                    {
                        for (int s = 0; s < n; ++s)
                            drive[s] = gij * src[s];
                        driven = true;
                    }
                    else
                    {
                        for (int s = 0; s < n; ++s)
                            drive[s] += gij * src[s];
                    }
                }
            }

            if (!driven && isQuiet(r))
            {
                clearState(r);
                continue;
            }
            if (driven)
            {
                for (int s = 0; s < n; ++s)
                    drive[s] *= g[s];
            }

            // Tonal answer: the pad's own modes.
            float* y = recvBuf_.get();
            for (int s = 0; s < n; ++s)
                y[s] = 0.0f;
            for (int k = 0; k < r.numModes; ++k)
            {
                auto& m = r.modes[static_cast<std::size_t>(k)];
                float x1 = m.x1;
                float x2 = m.x2;
                float y1 = m.y1;
                float y2 = m.y2;
                for (int s = 0; s < n; ++s)
                {
                    const float x = driven ? drive[s] : 0.0f;
                    const float out = m.b0 * (x - x2) + m.a1 * y1 - m.a2 * y2;
                    x2 = x1;
                    x1 = x;
                    y2 = y1;
                    y1 = out;
                    y[s] += out;
                }
                m.x1 = x1;
                m.x2 = x2;
                m.y1 = y1;
                m.y2 = y2;
            }

            // Snare wires: noise in the snare's own band once the answer
            // passes the critical amplitude (F&R §18.13).
            // Block-rate T4.6 (BR-205, BR-082): the wire filter runs only on
            // audible wire samples (amp > 0) and is cleared when the wires
            // fall silent, and the noise is keyed to absolute time (a hash of
            // the bank's sample clock), so a call with zero drive before an
            // onset, a skipped quiet call, or an envelope that falls under
            // the critical amplitude one sample earlier in another partition
            // (float rounding) give the same wire samples.
            if (r.wires)
            {
                float env = r.wireEnv;
                bool audible = r.wireAudible;
                for (int s = 0; s < n; ++s)
                {
                    const float a = std::abs(y[s]);
                    const float c = a > env ? wireAttack_ : wireRelease_;
                    env = a + c * (env - a);
                    const float amp = kWireGain * wireRateGain_
                                    * std::max(0.0f, env - kWireCriticalAmplitude);
                    if (amp > 0.0f)
                    {
                        const float noise = wireNoiseAt(
                            r.noiseSeed, clock_ + static_cast<std::uint32_t>(s));
                        float band = r.wireFilter.process(noise);
                        if (wireReferenceBand_)
                            band = r.wireLowpass.process(band);
                        y[s] += amp * band;
                        audible = true;
                    }
                    else if (audible)
                    {
                        r.wireFilter.reset();
                        r.wireLowpass.reset();
                        audible = false;
                    }
                }
                r.wireEnv = env;
                r.wireAudible = audible;
            }

            for (int s = 0; s < n; ++s)
            {
                outL[s] += y[s] * r.panL;
                outR[s] += y[s] * r.panR;
            }
        }
        clock_ += static_cast<std::uint32_t>(n);
    }

    /// T4.6: advances the wire-noise clock over `n` samples the caller did
    /// not render through process() (the processor's idle skip, bypass), so
    /// the clock stays on absolute time.
    void advanceClock(int n) noexcept
    {
        if (n > 0)
            clock_ += static_cast<std::uint32_t>(n);
    }

    /// True while any receiver holds state above kIdleFloor.
    [[nodiscard]] bool isRinging() const noexcept
    {
        return std::ranges::any_of(
            recv_, [](const Receiver& r) { return r.enabled && !isQuiet(r); });
    }

    // ---- test accessors -------------------------------------------------
    [[nodiscard]] bool isPadReceiving(int pad) const noexcept
    {
        return pad >= 0 && pad < kPads && recv_[static_cast<std::size_t>(pad)].enabled;
    }
    [[nodiscard]] float modeFrequency(int pad, int k) const noexcept
    {
        if (pad < 0 || pad >= kPads || k < 0 || k >= kReceiverModes)
            return 0.0f;
        return recv_[static_cast<std::size_t>(pad)].modes[static_cast<std::size_t>(k)].freqHz;
    }

private:
    static constexpr std::uint32_t kProbeVoiceId = 0xC0u;

    struct Mode
    {
        float freqHz = 0.0f;
        float b0 = 0.0f;
        float a1 = 0.0f;
        float a2 = 0.0f;
        float x1 = 0.0f;
        float x2 = 0.0f;
        float y1 = 0.0f;
        float y2 = 0.0f;
    };

    struct Receiver
    {
        std::array<Mode, kReceiverModes> modes{};
        int   numModes = 0;
        bool  enabled  = false;
        bool  wires    = false;
        float panL     = 1.0f;
        float panR     = 1.0f;
        float wireEnv  = 0.0f;
        bool  wireAudible = false;  ///< T4.6: the wires sounded on the last sample
        Krate::DSP::SVF        wireFilter;
        std::uint32_t          noiseSeed = 1u;  ///< T4.6: the pad's wire-noise stream
        Krate::DSP::OnePoleLP  wireLowpass;  ///< T9.23: the reference band edge above 48 kHz
    };

    /// T4.6: the wire noise at absolute sample `t` of pad stream `seed`,
    /// uniform in [-1, 1) (the lowbias32 hash of Krate::DSP::deriveStreamSeed).
    [[nodiscard]] static float wireNoiseAt(std::uint32_t seed, std::uint32_t t) noexcept
    {
        constexpr float kToUnit = 2.3283064365386963e-10f;  // 2^-32
        return static_cast<float>(Krate::DSP::deriveStreamSeed(seed, t)) * kToUnit * 2.0f - 1.0f;
    }

    [[nodiscard]] static bool isQuiet(const Receiver& r) noexcept
    {
        float m = r.wireEnv;
        for (int k = 0; k < r.numModes; ++k)
        {
            const auto& md = r.modes[static_cast<std::size_t>(k)];
            m = std::max({m, std::abs(md.y1), std::abs(md.y2),
                          std::abs(md.x1), std::abs(md.x2)});
        }
        return m < kIdleFloor;
    }

    static void clearState(Receiver& r) noexcept
    {
        for (auto& m : r.modes)
        {
            m.x1 = 0.0f;
            m.x2 = 0.0f;
            m.y1 = 0.0f;
            m.y2 = 0.0f;
        }
        r.wireEnv = 0.0f;
        r.wireFilter.reset();
        r.wireLowpass.reset();
    }

    std::unique_ptr<DrumVoice> probe_;
    std::array<Receiver, kPads> recv_{};
    std::unique_ptr<float[]> globalBuf_;
    std::unique_ptr<float[]> driveBuf_;
    std::unique_ptr<float[]> recvBuf_;
    Krate::DSP::OnePoleSmoother smoother_;
    float  wireRateGain_ = 1.0f;         ///< T9.23: the 48 kHz noise power per Hz
    bool   wireReferenceBand_ = false;   ///< T9.23: wireLowpass runs (above 48 kHz)
    float  globalTarget_ = 0.0f;
    float  wireAttack_   = 0.0f;
    float  wireRelease_  = 0.0f;
    double sampleRate_   = 48000.0;
    int    maxBlock_     = 1;
    bool   prepared_     = false;
    std::uint32_t clock_ = 0u;  ///< T4.6: samples since prepare() (wire-noise time)
};

} // namespace Membrum
