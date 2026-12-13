// ==============================================================================
// Profundum Phase 6 (specs/profundum-phase6-mass-dynamics) - test-only probe
// ==============================================================================
// detail::MassDynamicsProbe: the friend of BassCompressor (and, from T010, of MassDynamics).
// tasks.md T007 writes the BassCompressor half; T010 appends the MassDynamics accessors; read-only
// after (tasks.md file map). Shared by several TUs, so it lives in one header (ODR; precedent
// dsp/tests/unit/systems/bass_character_stage_probe.h).
//
// Every function is static. The switches are the plan S5.1 probe fields: at their defaults the
// production path is untouched.
// ==============================================================================

#pragma once

#include <krate/dsp/systems/mass_dynamics.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace Krate::DSP::detail {

struct MassDynamicsProbe {
    // ---- BassCompressor (T007) ------------------------------------------------
    /// Fixed release in ms (SC-007 positive control); 0 = the D-5 rule. Takes effect at the next
    /// 32-sample control step (or at reset()).
    static void setFixedReleaseMs(BassCompressor& c, float ms) noexcept { c.probeFixedReleaseMs_ = ms; }
    /// Detector high-pass bypass (SC-006(c) positive control).
    static void setHpBypass(BassCompressor& c, bool on) noexcept { c.probeHpBypass_ = on; }
    /// The struck rectified feed (SC-006(e) negative control): max(|L|, |R|) of the unfiltered
    /// channels into the DynamicsProcessor's internal sidechain at the corner (applied at the next
    /// control step).
    static void setRectifiedFeed(BassCompressor& c, bool on) noexcept { c.probeRectifiedFeed_ = on; }
    /// Replace kAmountTable in the amount mapping (nullptr = kAmountTable). Applied at the next
    /// control step. The table must outlive its use.
    static void overrideAmountTable(BassCompressor& c, const std::array<BassCompressor::AmountRow, 5>* table) noexcept {
        c.probeTableOverride_ = table;
    }

    /// The DynamicsProcessor's parameters in effect (dynamics_processor.h getters).
    [[nodiscard]] static float threshold(const BassCompressor& c) noexcept { return c.dyn_.getThreshold(); }
    [[nodiscard]] static float ratio(const BassCompressor& c) noexcept { return c.dyn_.getRatio(); }
    [[nodiscard]] static float knee(const BassCompressor& c) noexcept { return c.dyn_.getKneeWidth(); }
    /// The latched makeup target (the makeup smoother's target), dB.
    [[nodiscard]] static float makeupTargetDb(const BassCompressor& c) noexcept { return c.makeupTargetDb_; }
    [[nodiscard]] static float releaseTimeInDynamics(const BassCompressor& c) noexcept { return c.dyn_.getReleaseTime(); }

    // ---- MassDynamics (T010; tasks.md deviation 4) ---------------------------------
    /// Non-const access to the composed stages (the chain's positive / negative controls; with the
    /// BassCompressor switches above, e.g. setFixedReleaseMs(compressor(md), 275.0f)).
    [[nodiscard]] static TransientShaper& shaper(MassDynamics& m) noexcept { return m.shaper_; }
    [[nodiscard]] static BassCompressor& compressor(MassDynamics& m) noexcept { return m.comp_; }

    // ---- block-rate T5.24 (BR-241, design 2.13) --------------------------------------
    /// One reading of the detector high-pass hp_[0] (a copy, with the coefficients in effect, from a reset
    /// state), driven at the sidechain's rate by a unit sine at hz for `seconds` (at least 2).
    struct HpSineReading {
        double sidechainRate = 0.0;
        double responseDb = -400.0;    ///< steady amplitude over whole cycles of the final second, dB re 1
        double firstSecondPeak = 0.0;  ///< max |y| over the first second
        double lastSecondPeak = 0.0;   ///< max |y| over the final second
        bool finite = true;            ///< every output sample finite
    };
    [[nodiscard]] static HpSineReading hpSine(const BassCompressor& c, double hz, double seconds) {
        auto hp = c.hp_[0];
        hp.reset();
        HpSineReading r;
        r.sidechainRate = c.scRate_;
        const double fs = c.scRate_;
        const auto n = static_cast<std::size_t>(std::llround(seconds * fs));
        const auto oneSecond = static_cast<std::size_t>(std::llround(fs));
        const double w = 2.0 * std::numbers::pi * hz / fs;
        const auto window = static_cast<std::size_t>(std::llround(std::floor(hz) * fs / hz));   // whole cycles
        const std::size_t lockStart = n - window;
        double si = 0.0;
        double co = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            const double phase = w * static_cast<double>(i);
            const double y = hp.process(static_cast<float>(std::sin(phase)));
            if (!detail::isFinite(static_cast<float>(y))) {
                r.finite = false;
                return r;
            }
            const double a = std::abs(y);
            if (i < oneSecond)
                r.firstSecondPeak = std::max(r.firstSecondPeak, a);
            if (i + oneSecond >= n)
                r.lastSecondPeak = std::max(r.lastSecondPeak, a);
            if (i >= lockStart) {
                si += y * std::sin(phase);
                co += y * std::cos(phase);
            }
        }
        const double amp = 2.0 * std::sqrt(si * si + co * co) / static_cast<double>(window);
        if (amp > 0.0)
            r.responseDb = 20.0 * std::log10(amp);
        return r;
    }
};

}  // namespace Krate::DSP::detail
