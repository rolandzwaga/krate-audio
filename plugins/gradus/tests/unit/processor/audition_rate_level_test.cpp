// ==============================================================================
// Block-rate T5.40 (BR-200): the audition voice sounds the same at every rate
// ==============================================================================
// B2 / B3: 44.1 kHz is the voicing reference; a saw voice at 48, 96 and 192 kHz
// keeps its level and its 24-band spectrum (40 Hz - 16 kHz, the block-rate
// probe's band function). Before T5.40 the PolyBLEP edge kernel was 4 samples
// wide at every rate, so its high-frequency roll-off moved up with the rate and
// the 12.47 kHz band read about +4.7 dB at 96 kHz. The sine voice (the preset
// phrase's waveform) is measured alone too: it attributes the BR-200 preset rows.
// ==============================================================================

#include "dsp/audition_voice.h"

#include "test_helpers/block_rate_probe.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

struct VoiceSpectrum {
    std::vector<double> bandsDb;
    double rmsDb = 0.0;
};

// One AuditionVoice per note (A2 and E3), decay 500 ms, volume 0.5, held 1 s. waveform: 0 sine, 1 saw.
VoiceSpectrum renderPair(double sampleRate, int waveform) {
    namespace D = Krate::TestSupport::BlockRateProbeDetail;
    constexpr std::array<float, 2> kNotesHz{110.0f, 164.81378f};  // A2, E3
    const auto n = static_cast<std::size_t>(sampleRate);           // 1 s
    std::vector<std::vector<float>> out(2, std::vector<float>(n, 0.0f));
    for (float hz : kNotesHz) {
        Gradus::AuditionVoice voice;
        voice.prepare(sampleRate);
        voice.setWaveform(waveform);
        voice.setDecay(500.0f);
        voice.setVolume(0.5f);
        voice.noteOn(hz, 100);
        voice.processBlock(out[0].data(), out[1].data(), n);
    }
    VoiceSpectrum s;
    s.bandsDb = D::bandEnergiesDb(D::energySpectrum(out, 2, sampleRate, 0, n));
    double sum = 0.0;
    for (const auto& ch : out)
        for (float v : ch) sum += static_cast<double>(v) * static_cast<double>(v);
    s.rmsDb = 10.0 * std::log10(sum / static_cast<double>(2 * n) + 1e-30);
    return s;
}

}  // namespace

TEST_CASE("Gradus_AuditionVoiceSpectrumMatches44k1", "[gradus][audition][sample_rate]") {
    namespace D = Krate::TestSupport::BlockRateProbeDetail;
    const auto top = static_cast<std::size_t>(D::kNumBands - 1);  // the band from 12.47 kHz

    // Saw (the audition scenario's waveform) is asserted. Sine (the preset phrase's) is printed only, as the
    // voice-alone ATTRIBUTION of the BR-200 preset rows.
    for (int waveform : {1, 0}) {
        const VoiceSpectrum ref = renderPair(44100.0, waveform);
        double refMax = ref.bandsDb[0];
        for (double v : ref.bandsDb) refMax = std::max(refMax, v);
        for (double sr : {48000.0, 96000.0, 192000.0}) {
            const VoiceSpectrum got = renderPair(sr, waveform);
            double s2 = 0.0;
            for (std::size_t b = 0; b < got.bandsDb.size(); ++b) {
                const double d = got.bandsDb[b] - ref.bandsDb[b];
                s2 += d * d;
            }
            const double dist = std::sqrt(s2 / static_cast<double>(D::kNumBands));
            const double topD = got.bandsDb[top] - ref.bandsDb[top];
            const double rmsD = got.rmsDb - ref.rmsDb;
            std::printf("%s %s %.1fk vs 44.1k: band_distance %.3f dB, 12.47 kHz band %+.3f dB "
                        "(%.1f dB below the strongest band at 44.1k), rms %+.3f dB\n",
                        waveform == 1 ? "AUDITION-VOICE" : "ATTRIBUTION voice-alone", waveform == 1 ? "saw" : "sine",
                        sr / 1000.0, dist, topD, refMax - ref.bandsDb[top], rmsD);
            if (waveform != 1) continue;
            INFO("rate " << sr << " Hz: band distance " << dist << " dB, top band " << topD << " dB, rms " << rmsD
                         << " dB");
            CHECK(dist <= 0.5);
            CHECK(std::fabs(topD) <= 1.0);
            CHECK(std::fabs(rmsD) <= 0.5);
        }
    }
}

}} // namespace KRATE_UNITY_ID
