// ==============================================================================
// Feedback pads are not chaotic at shipped settings (T4.30, MB-278)
// ==============================================================================
// MB-278: a change that only altered how MSVC /fp:fast compiled the modal bank's
//   coefficient path (same arithmetic text) moved 21 Feedback factory pads;
//   Modular West Coast 36 (Feedback / Membrane) by +19 % centroid. The loop's
//   long-term output depended on the last bit, so a Feedback pad also renders
//   differently on macOS (-ffast-math -ffp-contract=fast) and Linux.
//
// The case renders every enabled Feedback pad of the 20 factory kits twice in one
// binary, the second time with the velocity moved by one ulp (up, then down),
// and requires the same sound: every one of 24 log bands (40 Hz - 16 kHz, power
// over the first second, relative to the loudest band, floored at -80 dB)
// within 0.5 dB, and the spectral centroid of the first 200 ms within 2 %.
//
// Harness (the audit kit-quality probe's metrics, specs/membrum-audit/probes/):
// one heap DrumVoice per render, 48 kHz, blocks of 256, 2 s, the pad's PadConfig
// from the factory .vstpreset through State::readComponentState, State::applyPadSnapshot
// and applyPadConfigToVoice, velocity 100/127.
// ==============================================================================

#include <catch2/catch_test_macros.hpp>

#include "dsp/drum_voice.h"
#include "dsp/pad_config.h"
#include "dsp/pad_config_apply.h"
#include "state/state_codec.h"

#include <krate/dsp/primitives/fft.h>

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/vstpresetfile.h"
#include "pluginterfaces/base/ibstream.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

constexpr double kSR      = 48000.0;
constexpr int    kBS      = 256;
constexpr double kSeconds = 2.0;
constexpr int    kBands   = 24;

bool loadKitFile(const std::filesystem::path& path, Membrum::State::KitSnapshot& snap)
{
    using namespace Steinberg;
    using namespace Steinberg::Vst;
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return false;
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                                    std::istreambuf_iterator<char>());
    auto ps = owned(new MemoryStream(bytes.data(), static_cast<TSize>(bytes.size())));
    ps->seek(0, IBStream::kIBSeekSet, nullptr);
    PresetFile pf(ps);
    if (!pf.readChunkList())
        return false;
    const auto* e = pf.getEntry(kComponentState);
    if (e == nullptr)
        return false;
    std::vector<std::uint8_t> comp(static_cast<std::size_t>(e->size));
    ps->seek(e->offset, IBStream::kIBSeekSet, nullptr);
    int32 got = 0;
    ps->read(comp.data(), static_cast<int32>(comp.size()), &got);
    MemoryStream ms;
    int32 w = 0;
    ms.write(comp.data(), static_cast<int32>(comp.size()), &w);
    ms.seek(0, IBStream::kIBSeekSet, nullptr);
    return Membrum::State::readComponentState(&ms, snap) == kResultOk;
}

struct FeedbackPad
{
    std::string        kit;
    int                note = 0;
    Membrum::PadConfig cfg;
};

std::vector<FeedbackPad> factoryFeedbackPads()
{
    std::vector<FeedbackPad> out;
    const auto root =
        std::filesystem::path(MEMBRUM_RESOURCES_DIR) / "presets" / "Kit Presets";
    std::vector<std::filesystem::path> files;
    for (const auto& cat : std::filesystem::directory_iterator(root))
        for (const auto& f : std::filesystem::directory_iterator(cat.path()))
            if (f.path().extension() == ".vstpreset")
                files.push_back(f.path());
    std::sort(files.begin(), files.end());
    for (const auto& p : files)
    {
        Membrum::State::KitSnapshot snap;
        REQUIRE(loadKitFile(p, snap));
        for (int i = 0; i < Membrum::kNumPads; ++i)
        {
            Membrum::PadConfig cfg;
            Membrum::State::applyPadSnapshot(snap.pads[static_cast<std::size_t>(i)], cfg);
            if (cfg.exciterType == Membrum::ExciterType::Feedback && cfg.enabled > 0.5f)
                out.push_back({p.stem().string(), 36 + i, cfg});
        }
    }
    return out;
}

std::vector<float> render(const Membrum::PadConfig& cfg, float velocity)
{
    auto v = std::make_unique<Membrum::DrumVoice>();
    v->prepare(kSR, 0u);
    Membrum::applyPadConfigToVoice(*v, cfg);
    v->noteOn(velocity);
    const int total = static_cast<int>(kSeconds * kSR);
    std::vector<float> y(static_cast<std::size_t>(total), 0.0f);
    for (int off = 0; off < total; off += kBS)
        v->processBlock(y.data() + off, std::min(kBS, total - off));
    return y;
}

// Hann-windowed average spectrum (magnitude or power) of the first `len`
// samples, frames centred from -fftSize/2.
std::vector<double> averageSpectrum(const std::vector<float>& x, int len, int fftSize,
                                    int hop, bool power)
{
    Krate::DSP::FFT fft;
    fft.prepare(static_cast<std::size_t>(fftSize));
    std::vector<float> win(static_cast<std::size_t>(fftSize));
    for (int i = 0; i < fftSize; ++i)
        win[static_cast<std::size_t>(i)] = static_cast<float>(
            0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * i / fftSize));
    std::vector<float> frame(static_cast<std::size_t>(fftSize));
    std::vector<Krate::DSP::Complex> spec(static_cast<std::size_t>(fftSize / 2 + 1));
    std::vector<double> acc(spec.size(), 0.0);
    const int n = std::min(len, static_cast<int>(x.size()));
    int frames = 0;
    for (int start = -fftSize / 2; start < n - fftSize / 2 + hop; start += hop)
    {
        for (int i = 0; i < fftSize; ++i)
        {
            const int idx = start + i;
            frame[static_cast<std::size_t>(i)] =
                ((idx >= 0 && idx < n) ? x[static_cast<std::size_t>(idx)] : 0.0f) *
                win[static_cast<std::size_t>(i)];
        }
        fft.forward(frame.data(), spec.data());
        for (std::size_t k = 0; k < spec.size(); ++k)
        {
            const double m = spec[k].magnitude();
            acc[k] += power ? m * m : m;
        }
        ++frames;
    }
    for (double& a : acc)
        a /= std::max(frames, 1);
    return acc;
}

struct Features
{
    double                     centroid = 0.0;
    std::array<double, kBands> bands{};
};

Features analyse(const std::vector<float>& y)
{
    Features f;
    {
        constexpr int kN = 4096;
        const auto mag = averageSpectrum(y, static_cast<int>(0.2 * kSR), kN, 1024, false);
        double num = 0.0, den = 0.0;
        for (std::size_t k = 1; k < mag.size(); ++k)
        {
            num += static_cast<double>(k) * (kSR / kN) * mag[k];
            den += mag[k];
        }
        f.centroid = den > 0.0 ? num / den : 0.0;
    }
    constexpr int kN = 8192;
    const auto pw = averageSpectrum(y, static_cast<int>(kSR), kN, 2048, true);
    std::array<double, kBands + 1> edges{};
    for (int b = 0; b <= kBands; ++b)
        edges[static_cast<std::size_t>(b)] = 40.0 * std::pow(400.0, b / double(kBands));
    std::array<double, kBands> e{};
    for (std::size_t k = 1; k < pw.size(); ++k)
    {
        const double fq = static_cast<double>(k) * (kSR / kN);
        for (int b = 0; b < kBands; ++b)
            if (fq >= edges[static_cast<std::size_t>(b)] &&
                fq < edges[static_cast<std::size_t>(b + 1)])
            {
                e[static_cast<std::size_t>(b)] += pw[k];
                break;
            }
    }
    double loudest = -400.0;
    for (int b = 0; b < kBands; ++b)
    {
        f.bands[static_cast<std::size_t>(b)] =
            10.0 * std::log10(e[static_cast<std::size_t>(b)] + 1e-30);
        loudest = std::max(loudest, f.bands[static_cast<std::size_t>(b)]);
    }
    for (auto& v : f.bands)
        v = std::max(v - loudest, -80.0);
    return f;
}

} // namespace

TEST_CASE("Feedback exciter: a one-ulp velocity change leaves every Feedback factory pad's sound unchanged (MB-278)",
          "[feedback_exciter][determinism]")
{
    const auto pads = factoryFeedbackPads();
    REQUIRE(pads.size() >= 20);

    const float v = 100.0f / 127.0f;
    const float perturbed[] = {std::nextafter(v, 2.0f), std::nextafter(v, 0.0f)};
    for (const auto& pad : pads)
    {
        const auto a = render(pad.cfg, v);
        const Features fa = analyse(a);
        for (float vp : perturbed)
        {
            const auto b = render(pad.cfg, vp);
            const Features fb = analyse(b);
            double bandDiff = 0.0;
            for (int k = 0; k < kBands; ++k)
                bandDiff = std::max(bandDiff, std::fabs(fa.bands[static_cast<std::size_t>(k)] -
                                                        fb.bands[static_cast<std::size_t>(k)]));
            const double centroidDiffPct =
                100.0 * std::fabs(fb.centroid / std::max(fa.centroid, 1e-9) - 1.0);
            // Where the two renders part (first sample 60 dB under the peak).
            float peak = 0.0f;
            for (float s : a)
                peak = std::max(peak, std::fabs(s));
            double partSec = -1.0;
            for (std::size_t i = 0; i < a.size(); ++i)
                if (std::fabs(a[i] - b[i]) > 1e-3f * peak)
                {
                    partSec = static_cast<double>(i) / kSR;
                    break;
                }
            INFO(pad.kit << " " << pad.note << " (amount " << pad.cfg.feedbackAmount
                 << "), velocity " << v << " vs " << vp << ": worst band " << bandDiff
                 << " dB, centroid " << fa.centroid << " vs " << fb.centroid << " Hz ("
                 << centroidDiffPct << " %), renders part at " << partSec << " s");
            CHECK(bandDiff <= 0.5);
            CHECK(centroidDiffPct <= 2.0);
        }
    }
}

}} // namespace KRATE_UNITY_ID
