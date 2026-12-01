#pragma once
// ==============================================================================
// Membrum processor test rig (T8.1, MB-140)
// ==============================================================================
// THE RULE: processor-level fixtures use kMaxOutputBuses (16) stereo buses.
// A VST3 host passes every declared bus, so production runs the multi-bus
// VoicePool::processBlock overload; a fixture that passes a single output bus
// runs the mono overload, which no host does. A mono rig (numBuses = 1) is used
// only to compare against the multi-bus one.
//
// Ported from the audit's kit-quality probe
// (specs/membrum-audit/probes/audit_quality_probes.cpp.txt); the arithmetic of
// the feature extraction is kept exactly so the report's baselines stay
// comparable. Aux buses stay inactive unless a rig asks for them
// (Processor::activateBus), as in a host that has not enabled them.
// ==============================================================================

#include "processor/processor.h"
#include "plugin_ids.h"
#include "dsp/pad_config.h"
#include "state/state_codec.h"

#include "vst_event_list.h"
#include "vst_param_changes.h"

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/primitives/fft.h>

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/vstpresetfile.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace Membrum::TestRig {

constexpr int kNumBands = 24;

// ------------------------------------------------------------------------------
// OutputBuses: the host's output bus array. Bus 0 uses the caller's main
// buffers; buses 1..numBuses-1 own their storage (maxBlock samples per channel).
// ------------------------------------------------------------------------------
struct OutputBuses
{
    OutputBuses() = default;
    OutputBuses(float* mainL, float* mainR, int maxBlock, int numBuses = Membrum::kMaxOutputBuses)
    {
        bind(mainL, mainR, maxBlock, numBuses);
    }
    OutputBuses(const OutputBuses&) = delete;
    OutputBuses& operator=(const OutputBuses&) = delete;

    // For a fixture that learns its main buffers in its constructor body.
    void bind(float* mainL, float* mainR, int maxBlock, int numBuses = Membrum::kMaxOutputBuses)
    {
        numBuses_ = std::clamp(numBuses, 1, Membrum::kMaxOutputBuses);
        maxBlock_ = maxBlock;
        auxStorage_.assign(static_cast<std::size_t>(numBuses_ - 1) * 2u * static_cast<std::size_t>(maxBlock), 0.0f);
        chans_[0] = mainL;
        chans_[1] = mainR;
        for (int b = 1; b < numBuses_; ++b)
        {
            const auto base = static_cast<std::size_t>(b - 1) * 2u * static_cast<std::size_t>(maxBlock);
            chans_[static_cast<std::size_t>(b) * 2u] = auxStorage_.data() + base;
            chans_[static_cast<std::size_t>(b) * 2u + 1u] = auxStorage_.data() + base + static_cast<std::size_t>(maxBlock);
        }
        for (int b = 0; b < numBuses_; ++b)
        {
            auto& bb = buses_[static_cast<std::size_t>(b)];
            bb.numChannels = 2;
            bb.channelBuffers32 = &chans_[static_cast<std::size_t>(b) * 2u];
            bb.silenceFlags = 0;
        }
    }

    void attach(Steinberg::Vst::ProcessData& data)
    {
        data.numOutputs = numBuses_;
        data.outputs = buses_.data();
    }

    // Zero every aux bus; the main bus is the caller's buffer and is cleared by the caller.
    void clear(int numSamples)
    {
        const auto n = static_cast<std::size_t>(std::min(numSamples, maxBlock_));
        for (int b = 1; b < numBuses_; ++b)
        {
            std::fill_n(chans_[static_cast<std::size_t>(b) * 2u], n, 0.0f);
            std::fill_n(chans_[static_cast<std::size_t>(b) * 2u + 1u], n, 0.0f);
        }
    }

    [[nodiscard]] int numBuses() const { return numBuses_; }
    // The main bus's descriptor (a test of the silence flags reads and clears it).
    [[nodiscard]] Steinberg::Vst::AudioBusBuffers& main() { return buses_[0]; }
    [[nodiscard]] const float* auxChannel(int bus, int channel) const
    {
        return chans_[static_cast<std::size_t>(bus) * 2u + static_cast<std::size_t>(channel)];
    }

private:
    int numBuses_ = 1;
    int maxBlock_ = 0;
    std::vector<float> auxStorage_;
    std::array<float*, static_cast<std::size_t>(Membrum::kMaxOutputBuses) * 2u> chans_{};
    std::array<Steinberg::Vst::AudioBusBuffers, static_cast<std::size_t>(Membrum::kMaxOutputBuses)> buses_{};
};

// ------------------------------------------------------------------------------
// ProcessorRig: one Processor behind numBuses stereo output buses.
// ------------------------------------------------------------------------------
struct ProcessorRig
{
    std::unique_ptr<Membrum::Processor> proc;
    int blockSize;
    int numBuses;
    std::vector<float> mainBuf;
    OutputBuses buses;
    Steinberg::Vst::ProcessData data{};
    Krate::Test::EventList events;
    Krate::Test::ParameterChanges params;

    explicit ProcessorRig(double sampleRate = 48000.0, int blockSize_ = 256,
                          int numBuses_ = Membrum::kMaxOutputBuses, bool activateAux = false)
        : proc(std::make_unique<Membrum::Processor>())
        , blockSize(blockSize_)
        , numBuses(numBuses_)
        , mainBuf(static_cast<std::size_t>(blockSize_) * 2u, 0.0f)
        , buses(mainBuf.data(), mainBuf.data() + blockSize_, blockSize_, numBuses_)
    {
        using namespace Steinberg::Vst;
        proc->initialize(nullptr);
        if (activateAux)
            for (int b = 1; b < buses.numBuses(); ++b)
                proc->activateBus(kAudio, kOutput, b, true);
        ProcessSetup s{};
        s.processMode = kRealtime;
        s.symbolicSampleSize = kSample32;
        s.maxSamplesPerBlock = blockSize;
        s.sampleRate = sampleRate;
        proc->setupProcessing(s);
        proc->setActive(true);

        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numSamples = blockSize;
        buses.attach(data);
        data.numInputs = 0;
        data.inputs = nullptr;
        data.inputParameterChanges = &params;
        data.outputParameterChanges = nullptr;
        data.inputEvents = &events;
        data.outputEvents = nullptr;
        data.processContext = nullptr;
    }
    ~ProcessorRig()
    {
        proc->setActive(false);
        proc->terminate();
    }
    ProcessorRig(const ProcessorRig&) = delete;
    ProcessorRig& operator=(const ProcessorRig&) = delete;

    float* mainL() { return mainBuf.data(); }
    float* mainR() { return mainBuf.data() + blockSize; }
};

enum class RigEventKind { On, Off, Param };
struct RigEvent
{
    int at = 0;
    RigEventKind kind = RigEventKind::On;
    int pitch = 0;
    float vel = 0.0f;
    Steinberg::Vst::ParamID id = 0;
    double value = 0.0;
};

inline RigEvent onAt(int at, int pitch, float vel)
{
    RigEvent e;
    e.at = at;
    e.kind = RigEventKind::On;
    e.pitch = pitch;
    e.vel = vel;
    return e;
}
inline RigEvent offAt(int at, int pitch)
{
    RigEvent e;
    e.at = at;
    e.kind = RigEventKind::Off;
    e.pitch = pitch;
    return e;
}
inline RigEvent paramAt(int at, Steinberg::Vst::ParamID id, double v)
{
    RigEvent e;
    e.at = at;
    e.kind = RigEventKind::Param;
    e.id = id;
    e.value = v;
    return e;
}

struct RigRender
{
    std::vector<float> L, R;
    std::array<double, static_cast<std::size_t>(Membrum::kMaxOutputBuses)> auxEnergy{};
    int nonFinite = 0;
};

// Render numSamples through the rig's main bus. Events are applied at their
// sample offsets; earlyStop ends the render after 16 quiet blocks past the last event.
inline RigRender render(ProcessorRig& rig, std::vector<RigEvent> evs, int numSamples, bool earlyStop = true)
{
    RigRender r;
    r.L.assign(static_cast<std::size_t>(numSamples), 0.0f);
    r.R.assign(static_cast<std::size_t>(numSamples), 0.0f);
    std::stable_sort(evs.begin(), evs.end(), [](const RigEvent& a, const RigEvent& b) { return a.at < b.at; });
    int lastEv = 0;
    for (const auto& e : evs)
        lastEv = std::max(lastEv, e.at);
    std::size_t next = 0;
    int quietBlocks = 0;
    for (int b = 0; b < numSamples; b += rig.blockSize)
    {
        const int ns = std::min(rig.blockSize, numSamples - b);
        rig.events.clear();
        rig.params.clear();
        while (next < evs.size() && evs[next].at < b + ns)
        {
            const auto& e = evs[next];
            const int off = std::max(0, e.at - b);
            if (e.kind == RigEventKind::On)
                rig.events.addNoteOn(static_cast<Steinberg::int16>(e.pitch), e.vel, off);
            else if (e.kind == RigEventKind::Off)
                rig.events.addNoteOff(static_cast<Steinberg::int16>(e.pitch), off);
            else
                rig.params.addChange(e.id, e.value);
            ++next;
        }
        std::fill(rig.mainBuf.begin(), rig.mainBuf.end(), 0.0f);
        rig.buses.clear(ns);
        rig.data.numSamples = ns;
        rig.proc->process(rig.data);
        float blockPeak = 0.0f;
        const float* l = rig.mainL();
        const float* rr = rig.mainR();
        for (int s = 0; s < ns; ++s)
        {
            const float a = l[s];
            const float c = rr[s];
            if (!Krate::DSP::detail::isFinite(a))
                ++r.nonFinite;
            if (!Krate::DSP::detail::isFinite(c))
                ++r.nonFinite;
            r.L[static_cast<std::size_t>(b + s)] = a;
            r.R[static_cast<std::size_t>(b + s)] = c;
            blockPeak = std::max(blockPeak, std::max(std::abs(a), std::abs(c)));
        }
        for (int bus = 1; bus < rig.buses.numBuses(); ++bus)
        {
            const float* al = rig.buses.auxChannel(bus, 0);
            const float* ar = rig.buses.auxChannel(bus, 1);
            double e = 0.0;
            for (int s = 0; s < ns; ++s)
                e += static_cast<double>(al[s]) * al[s] + static_cast<double>(ar[s]) * ar[s];
            r.auxEnergy[static_cast<std::size_t>(bus)] += e;
        }
        if (earlyStop && b >= lastEv)
        {
            if (!rig.proc->voicePoolForTest().isAnyVoiceActive() && blockPeak < 1e-8f)
                ++quietBlocks;
            else
                quietBlocks = 0;
            if (quietBlocks >= 16)
                break;
        }
    }
    return r;
}

// ------------------------------------------------------------------------------
// Feature extraction (the probe's Feat / analyse / bandDist)
// ------------------------------------------------------------------------------
struct HitFeatures
{
    double peakDb = -160.0;
    double rms500Db = -160.0;
    double dc = 0.0;
    int nonFinite = 0;
    double decayS = 0.0;
    bool decayOver = false;
    double centroidHz = 0.0;
    std::array<double, kNumBands> bands{};
    [[nodiscard]] bool silent() const { return peakDb < -100.0; }
};

namespace detail {

inline double toDb(double lin) { return lin > 1e-8 ? 20.0 * std::log10(lin) : -160.0; }

// Average spectrum (magnitude or power) of x[0, len) with zero-padded Hann frames.
// fillLen (default len) is how far into x a frame reads real samples: frames start as for
// len, but a fillLen > len fills them with the signal past len instead of zeros (the
// "untruncated" reading, T8.4).
inline std::vector<double> avgSpectrum(const std::vector<float>& x, int len, int fftSize, int hop, bool power,
                                       int fillLen = -1)
{
    Krate::DSP::FFT fft;
    fft.prepare(static_cast<std::size_t>(fftSize));
    std::vector<float> win(static_cast<std::size_t>(fftSize));
    for (int i = 0; i < fftSize; ++i)
        win[static_cast<std::size_t>(i)] = 0.5f * (1.0f - std::cos(2.0f * 3.14159265358979f * static_cast<float>(i)
                                                                    / static_cast<float>(fftSize)));
    std::vector<float> frame(static_cast<std::size_t>(fftSize));
    std::vector<Krate::DSP::Complex> spec(static_cast<std::size_t>(fftSize / 2 + 1));
    std::vector<double> acc(static_cast<std::size_t>(fftSize / 2 + 1), 0.0);
    const int n = std::min(len, static_cast<int>(x.size()));
    const int nFill = fillLen < 0 ? n : std::min(std::max(fillLen, n), static_cast<int>(x.size()));
    int frames = 0;
    for (int start = -fftSize / 2; start < n - fftSize / 2 + hop; start += hop)
    {
        for (int i = 0; i < fftSize; ++i)
        {
            const int idx = start + i;
            float v = (idx >= 0 && idx < nFill) ? x[static_cast<std::size_t>(idx)] : 0.0f;
            if (!Krate::DSP::detail::isFinite(v))
                v = 0.0f;
            frame[static_cast<std::size_t>(i)] = v * win[static_cast<std::size_t>(i)];
        }
        fft.forward(frame.data(), spec.data());
        for (std::size_t k = 0; k < spec.size(); ++k)
        {
            const double m = spec[k].magnitude();
            acc[k] += power ? m * m : m;
        }
        ++frames;
    }
    if (frames > 0)
        for (double& a : acc)
            a /= static_cast<double>(frames);
    return acc;
}

} // namespace detail

// untruncatedCentroid (default false = the probe's reading): the 200 ms centroid uses the same
// frames but they read the real signal past 200 ms instead of zeros. The zeroed edge leaks
// across a 160 -> 50 Hz kick's spectrum and dominates its centroid (Acoustic Studio Kit 36:
// 0.401 truncated, 1.131 untruncated); the velocity-timbre tests (T8.4) use the untruncated one.
inline HitFeatures analyseHit(const std::vector<float>& L, const std::vector<float>& R, double sampleRate,
                              bool useL, int nonFinite, bool untruncatedCentroid = false)
{
    HitFeatures f;
    f.nonFinite = nonFinite;
    const std::size_t n = L.size();
    std::vector<float> mono(n);
    double peak = 0.0;
    for (std::size_t i = 0; i < n; ++i)
    {
        float l = L[i];
        float r = R[i];
        if (!Krate::DSP::detail::isFinite(l))
            l = 0.0f;
        if (!Krate::DSP::detail::isFinite(r))
            r = 0.0f;
        mono[i] = useL ? l : 0.5f * (l + r);
        peak = std::max(peak, static_cast<double>(std::max(std::abs(l), std::abs(r))));
    }
    f.peakDb = detail::toDb(peak);

    const std::size_t n500 = std::min(n, static_cast<std::size_t>(sampleRate * 0.5));
    double ss = 0.0;
    double sum = 0.0;
    for (std::size_t i = 0; i < n; ++i)
    {
        if (i < n500)
            ss += static_cast<double>(mono[i]) * mono[i];
        sum += mono[i];
    }
    f.rms500Db = detail::toDb(std::sqrt(ss / static_cast<double>(std::max<std::size_t>(1, n500))));
    f.dc = sum / static_cast<double>(std::max<std::size_t>(1, n));

    // Decay: 10 ms RMS frames, last frame above max - 60 dB.
    const std::size_t fl = static_cast<std::size_t>(sampleRate * 0.01);
    const std::size_t nFrames = fl > 0 ? n / fl : 0;
    std::vector<double> fr(nFrames, 0.0);
    double maxR = 0.0;
    for (std::size_t k = 0; k < nFrames; ++k)
    {
        double e = 0.0;
        for (std::size_t i = 0; i < fl; ++i)
        {
            const double v = mono[k * fl + i];
            e += v * v;
        }
        fr[k] = std::sqrt(e / static_cast<double>(fl));
        maxR = std::max(maxR, fr[k]);
    }
    if (maxR > 0.0 && nFrames > 0)
    {
        const double th = maxR * 1e-3;
        std::size_t last = 0;
        for (std::size_t k = 0; k < nFrames; ++k)
            if (fr[k] > th)
                last = k;
        f.decayS = static_cast<double>(last + 1) * 0.01;
        f.decayOver = (last + 1 == nFrames);
    }

    if (!f.silent())
    {
        // Centroid over the first 200 ms.
        const int n200 = static_cast<int>(sampleRate * 0.2);
        const auto mag = detail::avgSpectrum(mono, n200, 4096, 1024, false,
                                              untruncatedCentroid ? static_cast<int>(mono.size()) : n200);
        const double binHz = sampleRate / 4096.0;
        double num = 0.0;
        double den = 0.0;
        for (std::size_t k = 1; k < mag.size(); ++k)
        {
            num += static_cast<double>(k) * binHz * mag[k];
            den += mag[k];
        }
        f.centroidHz = den > 0.0 ? num / den : 0.0;

        // 24 bands 40 Hz..16 kHz over the first 1 s.
        const auto pw = detail::avgSpectrum(mono, static_cast<int>(sampleRate), 8192, 2048, true);
        const double binHz2 = sampleRate / 8192.0;
        std::array<double, kNumBands + 1> edges{};
        for (int b = 0; b <= kNumBands; ++b)
            edges[static_cast<std::size_t>(b)] = 40.0 * std::pow(400.0, static_cast<double>(b) / kNumBands);
        std::array<double, kNumBands> e{};
        for (std::size_t k = 1; k < pw.size(); ++k)
        {
            const double fq = static_cast<double>(k) * binHz2;
            for (int b = 0; b < kNumBands; ++b)
                if (fq >= edges[static_cast<std::size_t>(b)] && fq < edges[static_cast<std::size_t>(b + 1)])
                {
                    e[static_cast<std::size_t>(b)] += pw[k];
                    break;
                }
        }
        double mx = -400.0;
        for (int b = 0; b < kNumBands; ++b)
        {
            const double db = 10.0 * std::log10(e[static_cast<std::size_t>(b)] + 1e-30);
            f.bands[static_cast<std::size_t>(b)] = db;
            mx = std::max(mx, db);
        }
        for (auto& v : f.bands)
            v = std::max(v - mx, -80.0);
    }
    else
    {
        for (auto& v : f.bands)
            v = -80.0;
    }
    return f;
}

// RMS over the 24 bands of (a - b) in dB.
inline double bandDistanceDb(const HitFeatures& a, const HitFeatures& b)
{
    double s = 0.0;
    for (int i = 0; i < kNumBands; ++i)
    {
        const double d = a.bands[static_cast<std::size_t>(i)] - b.bands[static_cast<std::size_t>(i)];
        s += d * d;
    }
    return std::sqrt(s / kNumBands);
}

// ------------------------------------------------------------------------------
// Factory kits
// ------------------------------------------------------------------------------
struct KitRef
{
    const char* category;
    const char* name;
};

inline constexpr std::array<KitRef, 20> kFactoryKits{{
    {"Acoustic", "Acoustic Studio Kit"}, {"Acoustic", "Jazz Brushes"}, {"Acoustic", "Orchestral"},
    {"Acoustic", "Rock Big Room"}, {"Acoustic", "Vintage Wood"},
    {"Electronic", "808 Electronic Kit"}, {"Electronic", "909 Drum Machine"}, {"Electronic", "LinnDrum CR-78"},
    {"Electronic", "Modular West Coast"}, {"Electronic", "Trap Modern"},
    {"Percussive", "Cajon and Frames"}, {"Percussive", "Hand Drums"}, {"Percussive", "Latin Perc"},
    {"Percussive", "Tabla"}, {"Percussive", "World Metal"},
    {"Unnatural", "Chaos Engine"}, {"Unnatural", "Drone and Sustain"}, {"Unnatural", "Experimental FX Kit"},
    {"Unnatural", "Ghost Bones"}, {"Unnatural", "Glass Bell Garden"},
}};

struct FactoryKit
{
    std::string category;
    std::string name;
    std::vector<std::uint8_t> comp; // the preset's component-state chunk
    Membrum::State::KitSnapshot snap;
    bool ok = false;
};

// Reads "<MEMBRUM_RESOURCES_DIR>/presets/Kit Presets/<category>/<name>.vstpreset".
// Needs the MEMBRUM_RESOURCES_DIR compile definition of membrum_tests.
inline FactoryKit loadFactoryKit(int index)
{
    using namespace Steinberg;
    using namespace Steinberg::Vst;
    FactoryKit k;
    k.category = kFactoryKits[static_cast<std::size_t>(index)].category;
    k.name = kFactoryKits[static_cast<std::size_t>(index)].name;
    const auto path = std::filesystem::path(MEMBRUM_RESOURCES_DIR) / "presets" / "Kit Presets" / k.category
                      / (k.name + ".vstpreset");
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return k;
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (bytes.empty())
        return k;
    auto presetStream = owned(new MemoryStream(bytes.data(), static_cast<TSize>(bytes.size())));
    presetStream->seek(0, IBStream::kIBSeekSet, nullptr);
    PresetFile pf(presetStream);
    if (!pf.readChunkList())
        return k;
    const auto* compEntry = pf.getEntry(kComponentState);
    if (!compEntry)
        return k;
    k.comp.resize(static_cast<std::size_t>(compEntry->size));
    presetStream->seek(compEntry->offset, IBStream::kIBSeekSet, nullptr);
    int32 got = 0;
    presetStream->read(k.comp.data(), static_cast<int32>(k.comp.size()), &got);
    if (got != static_cast<int32>(k.comp.size()))
        return k;
    MemoryStream ms;
    int32 w = 0;
    ms.write(k.comp.data(), static_cast<int32>(k.comp.size()), &w);
    ms.seek(0, IBStream::kIBSeekSet, nullptr);
    k.ok = (Membrum::State::readComponentState(&ms, k.snap) == kResultOk);
    return k;
}

// setActive(false), setState(kit), setActive(true): resets the voices and the bus limiter.
inline void loadKitInto(ProcessorRig& rig, const FactoryKit& k)
{
    using namespace Steinberg;
    rig.proc->setActive(false);
    MemoryStream ms;
    int32 w = 0;
    ms.write(const_cast<std::uint8_t*>(k.comp.data()), static_cast<int32>(k.comp.size()), &w);
    ms.seek(0, IBStream::kIBSeekSet, nullptr);
    rig.proc->setState(&ms);
    rig.proc->setActive(true);
}

// Load the kit, hit `note` at sample 0, optionally release at noteOffAt (< 0 = none).
inline RigRender hitPad(ProcessorRig& rig, const FactoryKit& k, int note, float velocity, int numSamples,
                        int noteOffAt)
{
    loadKitInto(rig, k);
    std::vector<RigEvent> evs{onAt(0, note, velocity)};
    if (noteOffAt >= 0)
        evs.push_back(offAt(noteOffAt, note));
    return render(rig, evs, numSamples);
}

} // namespace Membrum::TestRig
